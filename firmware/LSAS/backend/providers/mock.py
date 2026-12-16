import time
from .base import Favorites, FeedProvider

class MockProvider(FeedProvider):
    name = "mock"
    scenarios = {"upcoming", "live", "multi", "final"}

    def __init__(self):
        self.scenario = "live"

    @staticmethod
    def _game(game_id, league, away, home, away_score, home_score,
              status, clock, detail, now):
        return {"id": game_id, "league": league, "away_team": away,
                "home_team": home, "away_score": away_score,
                "home_score": home_score, "status": status, "clock": clock,
                "detail": detail, "involves_favorite": 1,
                "starts_at_utc": now + (3600 if status == 0 else -7200)}

    def set_scenario(self, scenario: str) -> bool:
        if scenario not in self.scenarios:
            return False
        self.scenario = scenario
        return True

    def fetch(self, favorites: Favorites) -> dict:
        now = int(time.time())
        if self.scenario == "upcoming":
            games = [self._game("demo-001", "NFL", "Chicago Bears", "Detroit Lions",
                                0, 0, 0, "SUN 1:00 PM", "Kickoff in 1 hour", now)]
        elif self.scenario == "final":
            games = [self._game("demo-001", "NFL", "Chicago Bears", "Detroit Lions",
                                20, 31, 2, "FINAL", "Detroit wins 31-20", now)]
        else:
            games = [self._game("demo-001", "NFL", "Chicago Bears", "Detroit Lions",
                                17, 24, 1, "4TH  2:14", "1st & 10 at the Detroit 42", now)]
            if self.scenario == "multi":
                games.append(self._game("demo-002", "NHL", "Boston Bruins",
                                        "Detroit Red Wings", 2, 3, 1, "3RD  8:06",
                                        "Detroit power play", now))
        return {"schema_version": 1, "fetched_at_utc": now, "games": games,
                "stories": [{"id": "demo-story-001", "team": "SportsTracker",
                             "headline": f"Mock {self.scenario} scenario personalized for {favorites.count} selected team(s)",
                             "published_at_utc": now - 60}]}
