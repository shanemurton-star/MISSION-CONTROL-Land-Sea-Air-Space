import datetime
import json
import os
import ssl
import time
import urllib.parse
import urllib.request
from .base import Favorites, FeedProvider

# SportsTracker league/index -> TheSportsDB team ID. Indexes match main/main.c.
# Keep provider-specific identifiers in the backend so firmware favorites remain stable.
DEFAULT_TEAM_IDS = {
    ("NFL", 0): "134946",   # Arizona Cardinals
    ("NFL", 1): "134942",   # Atlanta Falcons
    ("NFL", 2): "134922",   # Baltimore Ravens
    ("NFL", 3): "134918",   # Buffalo Bills
    ("NFL", 4): "134943",   # Carolina Panthers
    ("NFL", 5): "134938",   # Chicago Bears
    ("NFL", 6): "134923",   # Cincinnati Bengals
    ("NFL", 7): "134924",   # Cleveland Browns
    ("NFL", 8): "134934",   # Dallas Cowboys
    ("NFL", 9): "134930",   # Denver Broncos
    ("NFL", 10): "134939",  # Detroit Lions
    ("NFL", 11): "134940",  # Green Bay Packers
    ("NFL", 12): "134926",  # Houston Texans
    ("NFL", 13): "134927",  # Indianapolis Colts
    ("NFL", 14): "134928",  # Jacksonville Jaguars
    ("NFL", 15): "134931",  # Kansas City Chiefs
    ("NFL", 16): "134932",  # Las Vegas Raiders
    ("NFL", 17): "135908",  # Los Angeles Chargers
    ("NFL", 18): "135907",  # Los Angeles Rams
    ("NFL", 19): "134919",  # Miami Dolphins
    ("NFL", 20): "134941",  # Minnesota Vikings
    ("NFL", 21): "134920",  # New England Patriots
    ("NFL", 22): "134944",  # New Orleans Saints
    ("NFL", 23): "134935",  # New York Giants
    ("NFL", 24): "134921",  # New York Jets
    ("NFL", 25): "134936",  # Philadelphia Eagles
    ("NFL", 26): "134925",  # Pittsburgh Steelers
    ("NFL", 27): "134948",  # San Francisco 49ers
    ("NFL", 28): "134949",  # Seattle Seahawks
    ("NFL", 29): "134945",  # Tampa Bay Buccaneers
    ("NFL", 30): "134929",  # Tennessee Titans
    ("NFL", 31): "134937",  # Washington Commanders
    ("NHL", 0): "134846",   # Anaheim Ducks
    ("NHL", 1): "134830",   # Boston Bruins
    ("NHL", 2): "134831",   # Buffalo Sabres
    ("NHL", 3): "134848",   # Calgary Flames
    ("NHL", 4): "134838",   # Carolina Hurricanes
    ("NHL", 5): "134854",   # Chicago Blackhawks
    ("NHL", 6): "134855",   # Colorado Avalanche
    ("NHL", 7): "134839",   # Columbus Blue Jackets
    ("NHL", 8): "134856",   # Dallas Stars
    ("NHL", 9): "134832",   # Detroit Red Wings
    ("NHL", 10): "134849",  # Edmonton Oilers
    ("NHL", 11): "134833",  # Florida Panthers
    ("NHL", 12): "134852",  # Los Angeles Kings
    ("NHL", 13): "134857",  # Minnesota Wild
    ("NHL", 14): "134834",  # Montreal Canadiens
    ("NHL", 15): "134858",  # Nashville Predators
    ("NHL", 16): "134840",  # New Jersey Devils
    ("NHL", 17): "134841",  # New York Islanders
    ("NHL", 18): "134842",  # New York Rangers
    ("NHL", 19): "134835",  # Ottawa Senators
    ("NHL", 20): "134843",  # Philadelphia Flyers
    ("NHL", 21): "134844",  # Pittsburgh Penguins
    ("NHL", 22): "134853",  # San Jose Sharks
    ("NHL", 23): "140082",  # Seattle Kraken
    ("NHL", 24): "134859",  # St. Louis Blues
    ("NHL", 25): "134836",  # Tampa Bay Lightning
    ("NHL", 26): "134837",  # Toronto Maple Leafs
    ("NHL", 27): "148494",  # Utah Mammoth
    ("NHL", 28): "134850",  # Vancouver Canucks
    ("NHL", 29): "135913",  # Vegas Golden Knights
    ("NHL", 30): "134845",  # Washington Capitals
    ("NHL", 31): "134851",  # Winnipeg Jets
}

MAX_TEAM_REQUESTS = 8

class TheSportsDbProvider(FeedProvider):
    name = "thesportsdb"

    def __init__(self):
        self.api_key = os.getenv("THESPORTSDB_API_KEY", "123")
        self.base_url = "https://www.thesportsdb.com/api/v1/json"
        self.team_ids = dict(DEFAULT_TEAM_IDS)
        ca_file = os.getenv("SPORTSTRACKER_CA_FILE")
        if not ca_file and os.path.isfile("/etc/ssl/cert.pem"):
            ca_file = "/etc/ssl/cert.pem"
        self.tls_context = ssl.create_default_context(cafile=ca_file)

    def _request(self, endpoint: str, query: dict[str, str]) -> dict:
        url = f"{self.base_url}/{self.api_key}/{endpoint}?{urllib.parse.urlencode(query)}"
        request = urllib.request.Request(url, headers={"User-Agent": "SportsTracker-development/1"})
        with urllib.request.urlopen(request, timeout=10,
                                    context=self.tls_context) as response:
            data = response.read(256 * 1024 + 1)
            if response.status != 200 or len(data) > 256 * 1024:
                raise RuntimeError("invalid TheSportsDB response")
            return json.loads(data)

    @staticmethod
    def _event(raw: dict, league: str) -> dict:
        status_text = (raw.get("strStatus") or raw.get("strProgress") or "").lower()
        status = 2 if "final" in status_text or raw.get("intHomeScore") is not None else 0
        timestamp = raw.get("strTimestamp") or ""
        try:
            starts = int(datetime.datetime.fromisoformat(timestamp.replace("Z", "+00:00")).timestamp())
        except (ValueError, TypeError):
            starts = 0
        return {"id": f"tsdb-{raw.get('idEvent', 'unknown')}", "league": league,
                "away_team": raw.get("strAwayTeam") or "Away",
                "home_team": raw.get("strHomeTeam") or "Home",
                "away_score": int(raw.get("intAwayScore") or 0),
                "home_score": int(raw.get("intHomeScore") or 0), "status": status,
                "clock": ("FINAL" if status == 2 else (raw.get("strTime") or raw.get("dateEvent") or "UPCOMING"))[:23],
                "detail": "Free TheSportsDB schedule/result data",
                "involves_favorite": 1, "starts_at_utc": starts}

    def fetch(self, favorites: Favorites) -> dict:
        now = int(time.time())
        games, mapped, queried = [], 0, 0
        for (league, index), provider_id in self.team_ids.items():
            if not favorites.selected(league, index):
                continue
            mapped += 1
            if queried >= MAX_TEAM_REQUESTS:
                continue
            queried += 1
            payload = self._request("eventsnext.php", {"id": provider_id})
            for raw in payload.get("events") or []:
                games.append(self._event(raw, league))
                break
        if not games:
            games.append({"id": "tsdb-no-event", "league": "INFO",
                          "away_team": "No event", "home_team": "Scheduled",
                          "away_score": 0, "home_score": 0, "status": 0,
                          "clock": "CHECK LATER",
                          "detail": "No mapped favorite has an upcoming free-tier event",
                          "involves_favorite": 0, "starts_at_utc": 0})
        return {"schema_version": 1, "fetched_at_utc": now, "games": games[:8],
                "stories": [{"id": "tsdb-status", "team": "SportsTracker",
                             "headline": f"TheSportsDB free: {mapped} mapped, {queried} checked; {len(games)} event(s) loaded",
                             "published_at_utc": now}]}
