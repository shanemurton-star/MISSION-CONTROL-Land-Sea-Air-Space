from abc import ABC, abstractmethod
from dataclasses import dataclass

LEAGUES = ("NFL", "NHL", "MLB", "NBA", "MLS", "NCAA")

@dataclass(frozen=True)
class Favorites:
    masks: dict[str, int]

    @classmethod
    def from_header(cls, value: str) -> "Favorites":
        if not value.startswith("v1;"):
            raise ValueError("favorites header must use v1")
        parsed = {league: 0 for league in LEAGUES}
        for group in value.split(";")[1:]:
            league, encoded = group.split("=", 1)
            if league not in parsed or len(encoded) != 8:
                raise ValueError("invalid favorites group")
            parsed[league] = int(encoded, 16)
        return cls(parsed)

    def selected(self, league: str, index: int) -> bool:
        return bool(self.masks.get(league, 0) & (1 << index))

    @property
    def count(self) -> int:
        return sum(mask.bit_count() for mask in self.masks.values())

class FeedProvider(ABC):
    name: str

    @abstractmethod
    def fetch(self, favorites: Favorites) -> dict:
        """Return a schema_version=1 SportsTracker feed."""

    def set_scenario(self, scenario: str) -> bool:
        return False
