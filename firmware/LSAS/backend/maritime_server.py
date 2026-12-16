#!/usr/bin/env python3
"""MissionControl regional AIS gateway.

Keeps the AIS provider credential off embedded clients, maintains a bounded
in-memory vessel picture, and exposes a compact polling feed for the panel.
"""

from __future__ import annotations

import json
import io
import math
import os
import ssl
import sqlite3
import threading
import time
from dataclasses import asdict, dataclass, field
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any
from urllib.parse import parse_qs, urlparse
from urllib.request import Request, urlopen

from websockets.sync.client import connect
import certifi
from PIL import Image

AIS_URL = "wss://stream.aisstream.io/v0/stream"
# Focused boxes reduce irrelevant inland traffic while covering all five lakes.
GREAT_LAKES_REGIONS = [
    [[49.10, -92.60], [46.10, -84.10]],  # Superior
    [[46.30, -88.30], [41.50, -84.40]],  # Michigan
    [[46.60, -84.90], [42.90, -79.40]],  # Huron + St. Clair
    [[43.30, -83.60], [41.20, -78.40]],  # Detroit River + Erie
    [[44.40, -80.00], [42.90, -75.70]],  # Lake America / Ontario
]
MAX_VESSELS = 500
STALE_SECONDS = 30 * 60
MAX_TRACK_POINTS = 8
HISTORY_SAMPLE_SECONDS = 60
HISTORY_RETENTION_DAYS = 30
HISTORY_DB = Path(__file__).with_name("maritime_history.sqlite3")
_history_lock = threading.Lock()
_history_last_sample: dict[int, int] = {}
_metrics_lock = threading.Lock()
_metrics_cache: dict[str, Any] = {}
_metrics_cached_at = 0.0
WATERWAY_APPROACHES = [
    ("soo", 46.35, 46.62, -84.52, -84.15),
    ("welland", 42.82, 43.32, -79.36, -78.98),
    ("st_lawrence", 44.65, 45.25, -76.05, -74.30),
]
DETROIT_CAMERA_THUMBNAIL = "https://i.ytimg.com/vi/nhEL83_UPpo/maxresdefault_live.jpg"
CAMERA_CACHE_SECONDS = 15
_camera_lock = threading.Lock()
_camera_frame: bytes = b""
_camera_fetched_at = 0.0
WATER_LEVEL_STATIONS = {
    "soo": ("9076070", "S.W. Pier"),
    "welland": ("9063012", "Niagara Intake"),
    "st_lawrence": ("8311030", "Ogdensburg"),
}
WATERWAY_WEATHER_POINTS = {
    "soo": (46.50, -84.35),
    "welland": (42.94, -78.73),  # Nearby US observation coverage at Buffalo/Niagara.
    "st_lawrence": (44.99, -74.79),
}
_water_level_lock = threading.Lock()
_water_levels: dict[str, dict[str, Any]] = {}


def initialize_history() -> None:
    with sqlite3.connect(HISTORY_DB) as database:
        database.execute("""
            CREATE TABLE IF NOT EXISTS vessel_sightings (
                mmsi INTEGER NOT NULL,
                observed_at INTEGER NOT NULL,
                name TEXT NOT NULL,
                latitude REAL NOT NULL,
                longitude REAL NOT NULL,
                speed_knots REAL NOT NULL,
                course REAL NOT NULL,
                region TEXT NOT NULL,
                checkpoint TEXT NOT NULL,
                PRIMARY KEY (mmsi, observed_at)
            )
        """)
        database.execute("CREATE INDEX IF NOT EXISTS sightings_time ON vessel_sightings(observed_at)")
        database.execute("""
            CREATE TABLE IF NOT EXISTS vessel_catalog (
                mmsi INTEGER PRIMARY KEY,
                name TEXT NOT NULL,
                call_sign TEXT NOT NULL,
                imo INTEGER NOT NULL,
                ship_type INTEGER NOT NULL,
                length_m INTEGER NOT NULL,
                beam_m INTEGER NOT NULL,
                draft_m REAL NOT NULL,
                last_seen INTEGER NOT NULL
            )
        """)
        database.execute("CREATE INDEX IF NOT EXISTS vessel_catalog_name ON vessel_catalog(name)")
        database.execute("""
            CREATE TABLE IF NOT EXISTS passage_events (
                mmsi INTEGER NOT NULL,
                observed_at INTEGER NOT NULL,
                name TEXT NOT NULL,
                checkpoint TEXT NOT NULL,
                direction TEXT NOT NULL,
                latitude REAL NOT NULL,
                longitude REAL NOT NULL,
                PRIMARY KEY (mmsi, checkpoint, observed_at)
            )
        """)
        database.execute("CREATE INDEX IF NOT EXISTS passages_vessel_time "
                         "ON passage_events(mmsi, observed_at)")
        cutoff = int(time.time()) - HISTORY_RETENTION_DAYS * 86400
        database.execute("DELETE FROM vessel_sightings WHERE observed_at < ?", (cutoff,))
        database.execute("DELETE FROM passage_events WHERE observed_at < ?", (cutoff,))


def record_history(vessel: "Vessel") -> None:
    if not vessel.latitude or not vessel.longitude:
        return
    with _history_lock:
        previous = _history_last_sample.get(vessel.mmsi, 0)
        if vessel.updated_at_utc - previous < HISTORY_SAMPLE_SECONDS:
            return
        _history_last_sample[vessel.mmsi] = vessel.updated_at_utc
        with sqlite3.connect(HISTORY_DB, timeout=5) as database:
            database.execute(
                "INSERT INTO vessel_catalog VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?) "
                "ON CONFLICT(mmsi) DO UPDATE SET "
                "name=CASE WHEN excluded.name!='UNKNOWN VESSEL' THEN excluded.name ELSE name END, "
                "call_sign=CASE WHEN excluded.call_sign!='' THEN excluded.call_sign ELSE call_sign END, "
                "imo=CASE WHEN excluded.imo!=0 THEN excluded.imo ELSE imo END, "
                "ship_type=CASE WHEN excluded.ship_type!=0 THEN excluded.ship_type ELSE ship_type END, "
                "length_m=CASE WHEN excluded.length_m!=0 THEN excluded.length_m ELSE length_m END, "
                "beam_m=CASE WHEN excluded.beam_m!=0 THEN excluded.beam_m ELSE beam_m END, "
                "draft_m=CASE WHEN excluded.draft_m!=0 THEN excluded.draft_m ELSE draft_m END, "
                "last_seen=excluded.last_seen",
                (vessel.mmsi, vessel.name, vessel.call_sign, vessel.imo, vessel.ship_type,
                 vessel.length_m, vessel.beam_m, vessel.draft_m, vessel.updated_at_utc))
            database.execute(
                "INSERT OR IGNORE INTO vessel_sightings VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                (vessel.mmsi, vessel.updated_at_utc, vessel.name, vessel.latitude,
                 vessel.longitude, vessel.speed_knots, vessel.course, vessel.region,
                 vessel.next_checkpoint))
            checkpoint = checkpoint_at_position(vessel)
            if checkpoint:
                prior = database.execute(
                    "SELECT max(observed_at) FROM passage_events WHERE mmsi=? AND checkpoint=?",
                    (vessel.mmsi, checkpoint)).fetchone()[0]
                if prior is None or vessel.updated_at_utc - int(prior) >= 7200:
                    if 45 <= vessel.course < 135: direction = "EASTBOUND"
                    elif 225 <= vessel.course < 315: direction = "WESTBOUND"
                    elif vessel.course < 45 or vessel.course >= 315: direction = "UPBOUND"
                    else: direction = "DOWNBOUND"
                    database.execute(
                        "INSERT INTO passage_events VALUES (?, ?, ?, ?, ?, ?, ?)",
                        (vessel.mmsi, vessel.updated_at_utc, vessel.name, checkpoint,
                         direction, vessel.latitude, vessel.longitude))


def history_track(mmsi: int, limit: int = 48) -> list[list[float]]:
    if not HISTORY_DB.exists():
        return []
    with sqlite3.connect(HISTORY_DB, timeout=5) as database:
        rows = database.execute(
            "SELECT observed_at, latitude, longitude FROM vessel_sightings "
            "WHERE mmsi=? ORDER BY observed_at DESC LIMIT ?", (mmsi, limit)).fetchall()
    return [[float(observed), round(latitude, 5), round(longitude, 5)]
            for observed, latitude, longitude in reversed(rows)]


def recent_passages(mmsi: int, limit: int = 4) -> list[dict[str, Any]]:
    if not HISTORY_DB.exists():
        return []
    with sqlite3.connect(HISTORY_DB, timeout=5) as database:
        rows = database.execute(
            "SELECT observed_at, checkpoint, direction FROM passage_events "
            "WHERE mmsi=? ORDER BY observed_at DESC LIMIT ?", (mmsi, limit)).fetchall()
    return [{"observed_at": observed, "checkpoint": checkpoint, "direction": direction}
            for observed, checkpoint, direction in rows]


def passage_board(limit: int = 8) -> list[dict[str, Any]]:
    if not HISTORY_DB.exists():
        return []
    with sqlite3.connect(HISTORY_DB, timeout=5) as database:
        rows = database.execute(
            "SELECT mmsi, observed_at, name, checkpoint, direction FROM passage_events "
            "ORDER BY observed_at DESC LIMIT ?", (limit,)).fetchall()
    return [{"mmsi": mmsi, "observed_at": observed, "name": name,
             "checkpoint": checkpoint, "direction": direction}
            for mmsi, observed, name, checkpoint, direction in rows]


def passage_count_24h() -> int:
    if not HISTORY_DB.exists():
        return 0
    cutoff = int(time.time()) - 86400
    with sqlite3.connect(HISTORY_DB, timeout=5) as database:
        return int(database.execute(
            "SELECT count(*) FROM passage_events WHERE observed_at>=?", (cutoff,)).fetchone()[0])


def historical_fleet_profile(mmsi: int) -> dict[str, Any] | None:
    if not HISTORY_DB.exists():
        return None
    with sqlite3.connect(HISTORY_DB, timeout=5) as database:
        row = database.execute(
            "SELECT observed_at, name, latitude, longitude, speed_knots, course, region, checkpoint "
            "FROM vessel_sightings WHERE mmsi=? ORDER BY observed_at DESC LIMIT 1", (mmsi,)).fetchone()
    if not row:
        return None
    observed, name, latitude, longitude, speed, course, region, checkpoint = row
    return {"mmsi": mmsi, "live": False, "updated_at_utc": observed, "name": name,
            "latitude": latitude, "longitude": longitude, "speed_knots": speed,
            "course": course, "region": region, "last_checkpoint": checkpoint or ""}


def search_vessel_catalog(query: str, limit: int = 12) -> list[dict[str, Any]]:
    """Search every vessel retained by the gateway, not only the live AIS window."""
    query = query.strip()[:48]
    if not query or not HISTORY_DB.exists():
        return []
    like = f"%{query}%"
    numeric = int(query) if query.isdigit() else -1
    with sqlite3.connect(HISTORY_DB, timeout=5) as database:
        rows = database.execute(
            "SELECT c.mmsi,c.name,c.call_sign,c.imo,c.ship_type,c.length_m,c.beam_m,"
            "c.draft_m,c.last_seen,s.latitude,s.longitude,s.region "
            "FROM vessel_catalog c LEFT JOIN vessel_sightings s ON s.rowid=("
            "SELECT rowid FROM vessel_sightings WHERE mmsi=c.mmsi ORDER BY observed_at DESC LIMIT 1) "
            "WHERE c.name LIKE ? COLLATE NOCASE OR c.call_sign LIKE ? COLLATE NOCASE "
            "OR c.mmsi=? OR c.imo=? ORDER BY c.last_seen DESC LIMIT ?",
            (like, like, numeric, numeric, max(1, min(limit, 20)))).fetchall()
    keys = ("mmsi", "name", "call_sign", "imo", "ship_type", "length_m", "beam_m",
            "draft_m", "updated_at_utc", "latitude", "longitude", "region")
    return [dict(zip(keys, row)) for row in rows]


def database_metrics() -> dict[str, Any]:
    global _metrics_cache, _metrics_cached_at
    with _metrics_lock:
        now = time.time()
        if _metrics_cache and now - _metrics_cached_at < 30:
            return dict(_metrics_cache)
        with sqlite3.connect(HISTORY_DB, timeout=5) as database:
            sightings = int(database.execute("SELECT count(*) FROM vessel_sightings").fetchone()[0])
            vessels = int(database.execute("SELECT count(DISTINCT mmsi) FROM vessel_sightings").fetchone()[0])
            passages = int(database.execute("SELECT count(*) FROM passage_events").fetchone()[0])
        _metrics_cache = {"stored_sightings": sightings, "stored_vessels": vessels,
                          "stored_passages": passages,
                          "database_bytes": HISTORY_DB.stat().st_size if HISTORY_DB.exists() else 0}
        _metrics_cached_at = now
        return dict(_metrics_cache)


def update_water_levels() -> None:
    tls = ssl.create_default_context(cafile=certifi.where())
    updated: dict[str, dict[str, Any]] = {}
    for waterway, (station, fallback_name) in WATER_LEVEL_STATIONS.items():
        url = ("https://api.tidesandcurrents.noaa.gov/api/prod/datagetter?"
               f"product=water_level&application=MissionControl&date=latest&datum=IGLD&"
               f"station={station}&time_zone=gmt&units=metric&format=json")
        try:
            request = Request(url, headers={"User-Agent": "MissionControl/1.0"})
            with urlopen(request, timeout=15, context=tls) as response:
                payload = json.loads(response.read(64 * 1024))
            sample = (payload.get("data") or [{}])[0]
            metadata = payload.get("metadata") or {}
            if not math.isfinite(float(sample["v"])):
                raise ValueError("Non-finite water level")
            updated[waterway] = {
                "station_id": station,
                "station_name": metadata.get("name") or fallback_name,
                "level_m_igld85": float(sample["v"]),
                "observed_utc": sample.get("t", ""),
                "level_observed_at_utc": int(datetime.fromisoformat(sample["t"]).replace(tzinfo=timezone.utc).timestamp()),
                "valid": True,
            }
        except Exception as error:
            print(f"water-level {station}: {error}", flush=True)
            updated[waterway] = {"station_id": station, "station_name": fallback_name,
                                 "valid": False}
        try:
            updated[waterway].update(fetch_nws_conditions(*WATERWAY_WEATHER_POINTS[waterway]))
        except Exception as error:
            print(f"waterway-weather {waterway}: {error}", flush=True)
            updated[waterway]["conditions_valid"] = False
    with _water_level_lock:
        _water_levels.update(updated)


def fetch_nws_conditions(latitude: float, longitude: float) -> dict[str, Any]:
    tls = ssl.create_default_context(cafile=certifi.where())
    headers = {"User-Agent": "MissionControl/1.0 (personal Great Lakes panel)",
               "Accept": "application/geo+json"}
    point_url = f"https://api.weather.gov/points/{latitude:.4f},{longitude:.4f}/stations"
    with urlopen(Request(point_url, headers=headers), timeout=15, context=tls) as response:
        stations = json.loads(response.read(128 * 1024))
    features = stations.get("features") or []
    if not features:
        raise ValueError("no NWS observation station")
    observation_url = features[0]["id"].rstrip("/") + "/observations/latest"
    with urlopen(Request(observation_url, headers=headers), timeout=15, context=tls) as response:
        properties = json.loads(response.read(128 * 1024)).get("properties") or {}
    def value(name: str) -> float | None:
        raw = (properties.get(name) or {}).get("value")
        return float(raw) if raw is not None else None
    temperature = value("temperature")
    wind_kmh = value("windSpeed")
    return {
        "conditions_valid": temperature is not None or wind_kmh is not None,
        "temperature_c": temperature,
        "wind_knots": round(wind_kmh / 1.852, 1) if wind_kmh is not None else None,
        "wind_direction_deg": value("windDirection"),
        "conditions": properties.get("textDescription") or "Observation available",
        "conditions_station": features[0].get("properties", {}).get("stationIdentifier", "NWS"),
    }


def water_level_forever() -> None:
    while True:
        update_water_levels()
        time.sleep(600)


def waterway_levels_snapshot() -> list[dict[str, Any]]:
    with _water_level_lock:
        return [{"waterway": name, **data} for name, data in _water_levels.items()]


def detroit_camera_frame() -> bytes:
    """Return a panel-sized current frame from the public Dossin live feed."""
    global _camera_frame, _camera_fetched_at
    with _camera_lock:
        now = time.time()
        if _camera_frame and now - _camera_fetched_at < CAMERA_CACHE_SECONDS:
            return _camera_frame
        request = Request(DETROIT_CAMERA_THUMBNAIL,
                          headers={"User-Agent": "MissionControl/1.0"})
        tls = ssl.create_default_context(cafile=certifi.where())
        with urlopen(request, timeout=10, context=tls) as response:
            source = response.read(512 * 1024)
        with Image.open(io.BytesIO(source)) as image:
            image = image.convert("RGB")
            image.thumbnail((800, 450), Image.Resampling.LANCZOS)
            output = io.BytesIO()
            image.save(output, "JPEG", quality=72, optimize=True)
            _camera_frame = output.getvalue()
        _camera_fetched_at = now
        return _camera_frame


def load_local_environment() -> None:
    path = Path(__file__).with_name(".env")
    if not path.exists():
        return
    for raw_line in path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        name, value = line.split("=", 1)
        os.environ.setdefault(name.strip(), value.strip())


@dataclass
class Vessel:
    mmsi: int
    name: str = "UNKNOWN VESSEL"
    call_sign: str = ""
    latitude: float = 0.0
    longitude: float = 0.0
    speed_knots: float = 0.0
    course: float = 0.0
    heading: int = 511
    destination: str = ""
    ship_type: int = 0
    length_m: int = 0
    beam_m: int = 0
    draft_m: float = 0.0
    updated_at_utc: int = 0
    position_received_at_utc: int = 0
    imo: int = 0
    navigation_status: int = 15
    rate_of_turn: float = 0.0
    region: str = "other"
    movement: str = "unknown"
    next_checkpoint: str = ""
    checkpoint_eta_minutes: int = -1
    track: list[list[float]] = field(default_factory=list)


def vessel_payload(vessel: Vessel, include_track: bool = False) -> dict[str, Any]:
    payload = asdict(vessel)
    if not include_track:
        payload.pop("track", None)
    return payload


def waterway_index(vessel: Vessel) -> int | None:
    """Return the approach zone index used by the panel, if any."""
    for index, (_, min_lat, max_lat, min_lon, max_lon) in enumerate(WATERWAY_APPROACHES):
        if min_lat <= vessel.latitude <= max_lat and min_lon <= vessel.longitude <= max_lon:
            return index
    return None


def snapshot_order(vessel: Vessel) -> tuple[Any, ...]:
    """Keep approach traffic ahead of the rolling lake-wide AIS sample.

    Approach traffic uses a deterministic order so a new position report does
    not reshuffle the traffic board every few seconds. Other lake traffic is
    still ordered by freshness for the regional maps.
    """
    zone = waterway_index(vessel)
    if zone is not None:
        return (0, zone, vessel.name.upper(), vessel.mmsi)
    return (1, 0, -vessel.updated_at_utc, vessel.mmsi)


class VesselStore:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._vessels: dict[int, Vessel] = {}
        self.connected = False
        self.last_error = "starting"
        self.messages = 0
        self.last_message_utc = 0

    def ingest(self, event: dict[str, Any]) -> None:
        metadata = event.get("MetaData") or {}
        mmsi = int(metadata.get("MMSI") or 0)
        if not mmsi:
            return
        message_type = str(event.get("MessageType") or "")
        body = (event.get("Message") or {}).get(message_type) or {}
        now = int(time.time())
        history_vessel = None
        with self._lock:
            vessel = self._vessels.setdefault(mmsi, Vessel(mmsi=mmsi))
            name = str(metadata.get("ShipName") or body.get("Name") or "").strip()
            if name:
                vessel.name = name
            latitude = metadata.get("latitude", metadata.get("Latitude"))
            longitude = metadata.get("longitude", metadata.get("Longitude"))
            position_report = message_type in {"PositionReport", "StandardClassBPositionReport", "ExtendedClassBPositionReport"}
            valid_position = (position_report and body.get("Valid") is not False and
                    latitude is not None and longitude is not None and
                    math.isfinite(float(latitude)) and math.isfinite(float(longitude)) and
                    -90 <= float(latitude) <= 90 and -180 <= float(longitude) <= 180)
            if valid_position:
                vessel.latitude = float(latitude)
                vessel.longitude = float(longitude)
                vessel.position_received_at_utc = now
            if valid_position:
                vessel.speed_knots = number(body, "Sog", vessel.speed_knots)
                vessel.course = number(body, "Cog", vessel.course)
                vessel.heading = int(number(body, "TrueHeading", vessel.heading))
                vessel.navigation_status = int(number(body, "NavigationalStatus",
                                                       vessel.navigation_status))
                vessel.rate_of_turn = number(body, "RateOfTurn", vessel.rate_of_turn)
            if message_type in {"ShipStaticData", "StaticDataReport"}:
                vessel.call_sign = clean(body.get("CallSign"), vessel.call_sign)
                vessel.destination = clean(body.get("Destination"), vessel.destination)
                vessel.ship_type = int(number(body, "Type", vessel.ship_type))
                vessel.draft_m = number(body, "MaximumStaticDraught", vessel.draft_m)
                vessel.imo = int(number(body, "ImoNumber", vessel.imo))
                dimension = body.get("Dimension") or {}
                vessel.length_m = int(number(dimension, "A", 0) + number(dimension, "B", 0))
                vessel.beam_m = int(number(dimension, "C", 0) + number(dimension, "D", 0))
            vessel.updated_at_utc = now
            vessel.region = classify_region(vessel.latitude, vessel.longitude)
            vessel.movement = movement_status(vessel.navigation_status, vessel.speed_knots)
            update_track(vessel, now)
            add_passage_context(vessel)
            if valid_position:
                history_vessel = Vessel(**asdict(vessel))
            self.messages += 1
            self.last_message_utc = now
            self._prune(now)
        if history_vessel is not None:
            record_history(history_vessel)

    def _prune(self, now: int) -> None:
        stale = [mmsi for mmsi, vessel in self._vessels.items()
                 if now - vessel.updated_at_utc > STALE_SECONDS]
        for mmsi in stale:
            self._vessels.pop(mmsi, None)
        if len(self._vessels) > MAX_VESSELS:
            oldest = sorted(self._vessels.values(), key=lambda item: item.updated_at_utc)
            for vessel in oldest[:len(self._vessels) - MAX_VESSELS]:
                self._vessels.pop(vessel.mmsi, None)

    def snapshot(self, requested_region: str = "detroit",
                 favorite_mmsi: list[int] | None = None) -> dict[str, Any]:
        with self._lock:
            self._prune(int(time.time()))
            all_vessels = list(self._vessels.values())
            counts: dict[str, int] = {}
            for vessel in all_vessels:
                counts[vessel.region] = counts.get(vessel.region, 0) + 1
            if requested_region not in {"all", "great-lakes"}:
                all_vessels = [item for item in all_vessels
                               if region_matches(item, requested_region)]
            vessels = sorted(all_vessels, key=snapshot_order)[:80]
            live_fleet = {}
            for mmsi in favorite_mmsi or []:
                live = self._vessels.get(mmsi)
                if live:
                    live_fleet[mmsi] = {**vessel_payload(live), "live": True,
                                        "last_checkpoint": live.next_checkpoint}
            payload = {
                "schema_version": 1,
                "generated_at_utc": int(time.time()),
                "region": requested_region,
                "provider": "aisstream",
                "connected": self.connected,
                "region_counts": counts,
                "vessel_count": len(vessels),
                "vessels": [vessel_payload(vessel) for vessel in vessels],
                "waterways": waterway_levels_snapshot(),
                "passages": passage_board(),
                "passage_count_24h": passage_count_24h(),
                "gateway": {"messages": self.messages,
                            "active_vessels": len(self._vessels),
                            "last_message_utc": self.last_message_utc,
                            **database_metrics()},
            }
        payload["fleet"] = [live_fleet.get(mmsi) or historical_fleet_profile(mmsi) or
                            {"mmsi": mmsi, "live": False}
                            for mmsi in favorite_mmsi or []]
        return payload

    def vessel_detail(self, mmsi: int) -> dict[str, Any] | None:
        with self._lock:
            vessel = self._vessels.get(mmsi)
            payload = vessel_payload(vessel, include_track=True) if vessel else None
        if payload is not None:
            persisted = history_track(mmsi)
            payload["track"] = persisted or payload["track"]
            payload["history_hours"] = round(
                (payload["track"][-1][0] - payload["track"][0][0]) / 3600, 1
            ) if len(payload["track"]) > 1 else 0
            payload["passage_timeline"] = passage_timeline(vessel)
            payload["recent_passages"] = recent_passages(mmsi)
            payload["camera"] = matched_camera(vessel)
        return payload


def classify_region(lat: float, lon: float) -> str:
    if 42.05 <= lat <= 42.58 and -83.30 <= lon <= -82.65:
        return "detroit"
    if 46.1 <= lat <= 49.2 and -92.7 <= lon <= -84.0:
        return "superior"
    if 41.5 <= lat <= 46.3 and -88.4 <= lon <= -84.4:
        return "michigan"
    if 42.8 <= lat <= 46.7 and -84.9 <= lon <= -79.3:
        return "huron"
    if 41.2 <= lat <= 43.3 and -83.6 <= lon <= -78.3:
        return "erie"
    if 42.9 <= lat <= 44.5 and -80.1 <= lon <= -75.6:
        return "america"
    return "other"


def region_matches(vessel: Vessel, requested: str) -> bool:
    aliases = {"ontario": "america", "lake-america": "america",
               "lake-ontario": "america"}
    requested = aliases.get(requested, requested)
    return vessel.region == requested


def movement_status(nav_status: int, speed: float) -> str:
    if nav_status == 1:
        return "anchored"
    if nav_status == 5:
        return "moored"
    if nav_status in {2, 6}:
        return "restricted"
    if speed >= 1.0:
        return "underway"
    return "stopped"


def update_track(vessel: Vessel, now: int) -> None:
    if not vessel.latitude or not vessel.longitude:
        return
    point = [float(now), round(vessel.latitude, 5), round(vessel.longitude, 5)]
    if vessel.track:
        previous = vessel.track[-1]
        if now - int(previous[0]) < 20 and abs(previous[1] - point[1]) < 0.0002 \
                and abs(previous[2] - point[2]) < 0.0002:
            return
    vessel.track.append(point)
    del vessel.track[:-MAX_TRACK_POINTS]


DETROIT_CHECKPOINTS = [
    ("Lake St. Clair entrance", 42.50, -82.82),
    ("Belle Isle", 42.35, -82.97),
    ("Downtown Detroit", 42.32, -83.04),
    ("Ambassador Bridge", 42.31, -83.07),
    ("Fighting Island", 42.18, -83.12),
    ("Lake Erie entrance", 42.06, -83.14),
]

PASSAGE_ROUTES = {
    "detroit": DETROIT_CHECKPOINTS,
    "superior": [
        ("Duluth entry", 46.78, -92.09), ("Whitefish Point", 46.77, -84.96),
        ("Soo Locks", 46.50, -84.35),
    ],
    "huron": [
        ("Soo Locks", 46.50, -84.35), ("Mackinac passage", 45.82, -84.73),
        ("Blue Water Bridge", 42.99, -82.42), ("Lake St. Clair", 42.55, -82.65),
    ],
    "erie": [
        ("Detroit River", 42.06, -83.14), ("Pelee Passage", 41.76, -82.68),
        ("Cleveland approach", 41.50, -81.70), ("Welland Canal", 42.94, -79.22),
    ],
    "america": [
        ("Welland Canal", 43.15, -79.19), ("Toronto approach", 43.62, -79.35),
        ("Thousand Islands", 44.34, -76.00), ("St. Lawrence Seaway", 44.99, -74.79),
    ],
}


def checkpoint_at_position(vessel: Vessel) -> str:
    checkpoints = PASSAGE_ROUTES.get(vessel.region, [])
    if vessel.region == "detroit":
        checkpoints = DETROIT_CHECKPOINTS
    closest = min(checkpoints,
                  key=lambda item: distance_nm(vessel.latitude, vessel.longitude,
                                               item[1], item[2]), default=None)
    if closest and distance_nm(vessel.latitude, vessel.longitude, closest[1], closest[2]) <= 0.7:
        return closest[0]
    return ""


def passage_timeline(vessel: Vessel) -> list[dict[str, Any]]:
    route = PASSAGE_ROUTES.get(vessel.region, [])
    if not route:
        return []
    closest_index = min(range(len(route)), key=lambda i: distance_nm(
        vessel.latitude, vessel.longitude, route[i][1], route[i][2]))
    choices: list[tuple[float, int]] = []
    if closest_index + 1 < len(route):
        choices.append((course_difference(vessel.course, bearing_to(
            vessel.latitude, vessel.longitude, route[closest_index + 1][1],
            route[closest_index + 1][2])), 1))
    if closest_index > 0:
        choices.append((course_difference(vessel.course, bearing_to(
            vessel.latitude, vessel.longitude, route[closest_index - 1][1],
            route[closest_index - 1][2])), -1))
    direction = min(choices, default=(0, 1))[1]
    prediction_speed = predictive_speed_knots(vessel)
    timeline = []
    for index, (name, latitude, longitude) in enumerate(route):
        miles = distance_nm(vessel.latitude, vessel.longitude, latitude, longitude)
        relative = (index - closest_index) * direction
        status = "current" if index == closest_index and miles <= 1.0 else \
                 ("upcoming" if relative >= 0 else "passed")
        eta = round(miles / prediction_speed * 60) if prediction_speed >= 1.0 and status != "passed" else -1
        timeline.append({"name": name, "distance_nm": round(miles, 1),
                         "eta_minutes": min(999, eta) if eta >= 0 else -1,
                         "status": status, "route_order": relative,
                         "prediction_speed_knots": round(prediction_speed, 1)})
    passed = [item for item in timeline if item["status"] == "passed"]
    visible = [max(passed, key=lambda item: item["route_order"])] if passed else []
    visible += sorted((item for item in timeline if item["status"] != "passed"),
                      key=lambda item: item["route_order"])[:4 - len(visible)]
    return visible[:4]


def matched_camera(vessel: Vessel) -> dict[str, Any] | None:
    distance = distance_nm(vessel.latitude, vessel.longitude, 42.33461, -82.98545)
    if distance > 15:
        return None
    return {"id": "dossin", "name": "Dossin Great Lakes Museum",
            "distance_nm": round(distance, 1), "frame_path": "/v1/camera/detroit.jpg"}


def distance_nm(lat1: float, lon1: float, lat2: float, lon2: float) -> float:
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dlat, dlon = p2 - p1, math.radians(lon2 - lon1)
    a = math.sin(dlat / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dlon / 2) ** 2
    return 3440.065 * 2 * math.atan2(math.sqrt(a), math.sqrt(1 - a))


def bearing_to(lat1: float, lon1: float, lat2: float, lon2: float) -> float:
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dlon = math.radians(lon2 - lon1)
    y = math.sin(dlon) * math.cos(p2)
    x = math.cos(p1) * math.sin(p2) - math.sin(p1) * math.cos(p2) * math.cos(dlon)
    return (math.degrees(math.atan2(y, x)) + 360) % 360


def course_difference(course: float, bearing: float) -> float:
    return abs((course - bearing + 180) % 360 - 180)


def predictive_speed_knots(vessel: Vessel) -> float:
    """Return a stable ETA speed based on recent motion, not one noisy SOG."""
    segment_speeds: list[float] = []
    for previous, current in zip(vessel.track[-9:-1], vessel.track[-8:]):
        seconds = float(current[0]) - float(previous[0])
        if seconds <= 5 or seconds > 1800:
            continue
        miles = distance_nm(float(previous[1]), float(previous[2]),
                            float(current[1]), float(current[2]))
        speed = miles / (seconds / 3600)
        if 0 <= speed <= 35:
            segment_speeds.append(speed)
    if not segment_speeds:
        return vessel.speed_knots
    segment_speeds.sort()
    middle = len(segment_speeds) // 2
    median = segment_speeds[middle] if len(segment_speeds) % 2 else \
        (segment_speeds[middle - 1] + segment_speeds[middle]) / 2
    return max(0.0, median * 0.7 + vessel.speed_knots * 0.3)


def add_passage_context(vessel: Vessel) -> None:
    vessel.next_checkpoint = ""
    vessel.checkpoint_eta_minutes = -1
    route = PASSAGE_ROUTES.get(vessel.region, [])
    prediction_speed = predictive_speed_knots(vessel)
    if not route or prediction_speed < 1.0:
        return
    candidates = [item for item in route if course_difference(vessel.course, bearing_to(
        vessel.latitude, vessel.longitude, item[1], item[2])) <= 75]
    if not candidates:
        return
    checkpoint = min(candidates,
                     key=lambda item: distance_nm(vessel.latitude, vessel.longitude,
                                                  item[1], item[2]))
    miles = distance_nm(vessel.latitude, vessel.longitude, checkpoint[1], checkpoint[2])
    vessel.next_checkpoint = checkpoint[0]
    vessel.checkpoint_eta_minutes = min(999, round(miles / prediction_speed * 60))


def number(container: dict[str, Any], key: str, default: float) -> float:
    try:
        value = container.get(key)
        return default if value is None else float(value)
    except (TypeError, ValueError):
        return default


def clean(value: Any, default: str = "") -> str:
    text = str(value or "").strip()
    return text or default


STORE = VesselStore()


def collect_forever(api_key: str) -> None:
    delay = 2
    while True:
        try:
            tls = ssl.create_default_context(cafile=certifi.where())
            with connect(AIS_URL, compression="deflate", open_timeout=15,
                         ssl=tls) as socket:
                socket.send(json.dumps({
                    "APIKey": api_key,
                    "BoundingBoxes": GREAT_LAKES_REGIONS,
                    "FilterMessageTypes": ["PositionReport", "StandardClassBPositionReport",
                                           "ExtendedClassBPositionReport", "ShipStaticData",
                                           "StaticDataReport"],
                }))
                STORE.connected = True
                STORE.last_error = ""
                delay = 2
                for raw_message in socket:
                    STORE.ingest(json.loads(raw_message))
        except Exception as error:  # Keep the local device feed alive during provider outages.
            STORE.connected = False
            STORE.last_error = f"{type(error).__name__}: {error}"
            print(f"AIS connection lost: {STORE.last_error}; retrying in {delay}s", flush=True)
            time.sleep(delay)
            delay = min(delay * 2, 60)


class Handler(BaseHTTPRequestHandler):
    def send_json(self, status: int, payload: dict[str, Any]) -> None:
        body = json.dumps(payload, separators=(",", ":")).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def send_jpeg(self, body: bytes) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "image/jpeg")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:
        parsed = urlparse(self.path)
        if parsed.path == "/health":
            self.send_json(200, {"status": "ok", "ais_connected": STORE.connected,
                                 "messages": STORE.messages, "error": STORE.last_error})
        elif parsed.path == "/v1/maritime":
            query = parse_qs(parsed.query)
            region = query.get("region", ["detroit"])[0].lower()
            raw_favorites = query.get("favorites", [""])[0].split(",")
            favorites = []
            for raw in raw_favorites[:12]:
                try:
                    mmsi = int(raw)
                    if mmsi > 0: favorites.append(mmsi)
                except ValueError:
                    pass
            self.send_json(200, STORE.snapshot(region, favorites))
        elif parsed.path.startswith("/v1/vessel/"):
            try:
                mmsi = int(parsed.path.rsplit("/", 1)[1])
            except ValueError:
                self.send_error(400)
                return
            vessel = STORE.vessel_detail(mmsi)
            if vessel is None:
                self.send_error(404)
            else:
                self.send_json(200, {"schema_version": 1, "vessel": vessel})
        elif parsed.path == "/v1/vessels/search":
            query = parse_qs(parsed.query).get("q", [""])[0]
            self.send_json(200, {"schema_version": 1, "query": query,
                                 "results": search_vessel_catalog(query)})
        elif parsed.path == "/v1/camera/detroit.jpg":
            try:
                self.send_jpeg(detroit_camera_frame())
            except Exception as error:
                print(f"camera: {error}", flush=True)
                self.send_error(502, "Camera frame unavailable")
        else:
            self.send_error(404)

    def log_message(self, fmt: str, *args: Any) -> None:
        print("maritime:", fmt % args)


def main() -> None:
    load_local_environment()
    initialize_history()
    api_key = os.getenv("AISSTREAM_API_KEY", "").strip()
    if not api_key or api_key == "replace_with_your_private_key":
        raise SystemExit("Set AISSTREAM_API_KEY in backend/.env; never put it in firmware.")
    port = int(os.getenv("MARITIME_PORT", "8089"))
    threading.Thread(target=collect_forever, args=(api_key,), daemon=True).start()
    threading.Thread(target=water_level_forever, daemon=True).start()
    print(f"MissionControl maritime feed: http://0.0.0.0:{port}/v1/maritime", flush=True)
    ThreadingHTTPServer(("0.0.0.0", port), Handler).serve_forever()


if __name__ == "__main__":
    main()
