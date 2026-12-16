"""Thread-safe cache decorator for rate-limited sports data providers."""

import copy
import threading
import time

from .base import Favorites, FeedProvider, LEAGUES


class CachedProvider(FeedProvider):
    """Cache feeds per favorites selection and serve stale data on upstream errors."""

    def __init__(self, provider: FeedProvider, ttl_seconds: int = 900,
                 stale_seconds: int = 86400):
        if ttl_seconds < 1 or stale_seconds < ttl_seconds:
            raise ValueError("cache durations must satisfy 1 <= ttl <= stale")
        self.provider = provider
        self.name = provider.name
        self.ttl_seconds = ttl_seconds
        self.stale_seconds = stale_seconds
        self._entries = {}
        self._lock = threading.Lock()
        self._hits = 0
        self._misses = 0
        self._stale_hits = 0

    @staticmethod
    def _key(favorites: Favorites) -> tuple[int, ...]:
        return tuple(favorites.masks.get(league, 0) for league in LEAGUES)

    def fetch(self, favorites: Favorites) -> dict:
        key = self._key(favorites)
        now = time.monotonic()

        # Keep the lock through the upstream call. This intentionally coalesces
        # simultaneous panel requests and prevents a free-tier request burst.
        with self._lock:
            entry = self._entries.get(key)
            if entry and now - entry[0] <= self.ttl_seconds:
                self._hits += 1
                return copy.deepcopy(entry[1])

            self._misses += 1
            try:
                payload = self.provider.fetch(favorites)
            except Exception:
                if entry and now - entry[0] <= self.stale_seconds:
                    self._stale_hits += 1
                    return copy.deepcopy(entry[1])
                raise

            self._entries[key] = (time.monotonic(), copy.deepcopy(payload))
            return payload

    def status(self) -> dict:
        with self._lock:
            return {"entries": len(self._entries), "hits": self._hits,
                    "misses": self._misses, "stale_hits": self._stale_hits,
                    "ttl_seconds": self.ttl_seconds,
                    "stale_seconds": self.stale_seconds}

    def set_scenario(self, scenario: str) -> bool:
        return self.provider.set_scenario(scenario)
