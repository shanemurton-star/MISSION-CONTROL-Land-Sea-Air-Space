#!/usr/bin/env python3
"""SportsTracker development gateway with replaceable provider adapters."""

import json
import os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from providers import CachedProvider, MockProvider, TheSportsDbProvider
from providers.base import Favorites


def make_provider():
    name = os.getenv("SPORTSTRACKER_PROVIDER", "mock").lower()
    if name == "mock":
        return MockProvider()
    if name == "thesportsdb":
        ttl = int(os.getenv("SPORTSTRACKER_CACHE_TTL", "900"))
        stale = int(os.getenv("SPORTSTRACKER_CACHE_STALE", "86400"))
        return CachedProvider(TheSportsDbProvider(), ttl, stale)
    raise SystemExit(f"Unknown SPORTSTRACKER_PROVIDER: {name}")


PROVIDER = make_provider()


class Handler(BaseHTTPRequestHandler):
    def send_json(self, status, payload):
        body = json.dumps(payload, separators=(",", ":")).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path.startswith("/scenario/"):
            scenario = self.path.removeprefix("/scenario/")
            if not PROVIDER.set_scenario(scenario):
                self.send_json(400, {"error": "scenario unsupported by active provider"})
            else:
                self.send_json(200, {"provider": PROVIDER.name, "scenario": scenario})
            return
        if self.path == "/health":
            payload = {"status": "ok", "provider": PROVIDER.name}
            if hasattr(PROVIDER, "status"):
                payload["cache"] = PROVIDER.status()
            self.send_json(200, payload)
            return
        if self.path != "/v1/feed":
            self.send_error(404)
            return
        try:
            favorites = Favorites.from_header(
                self.headers.get("X-SportsTracker-Favorites", ""))
            self.send_json(200, PROVIDER.fetch(favorites))
        except ValueError as error:
            self.send_json(400, {"error": str(error)})
        except Exception as error:
            print(f"provider error: {error}")
            self.send_json(502, {"error": "upstream provider unavailable"})

    def log_message(self, fmt, *args):
        print("feed:", fmt % args)


if __name__ == "__main__":
    print(f"SportsTracker feed: http://0.0.0.0:8088/v1/feed ({PROVIDER.name})")
    ThreadingHTTPServer(("0.0.0.0", 8088), Handler).serve_forever()
