#include <string.h>
#include "sports_data.h"

#define SPORTS_DATA_SCHEMA_VERSION 1U

static bool terminated(const char *text, size_t capacity)
{
    return text && memchr(text, '\0', capacity) != NULL;
}

bool sports_data_validate(const sports_snapshot_t *snapshot)
{
    if (!snapshot || snapshot->schema_version != SPORTS_DATA_SCHEMA_VERSION ||
        snapshot->game_count > SPORTS_DATA_MAX_GAMES ||
        snapshot->story_count > SPORTS_DATA_MAX_STORIES) return false;
    for (size_t i = 0; i < snapshot->game_count; ++i) {
        const sports_game_t *game = &snapshot->games[i];
        if (!terminated(game->id, sizeof(game->id)) ||
            !terminated(game->league, sizeof(game->league)) ||
            !terminated(game->away_team, sizeof(game->away_team)) ||
            !terminated(game->home_team, sizeof(game->home_team)) ||
            !terminated(game->clock, sizeof(game->clock)) ||
            !terminated(game->detail, sizeof(game->detail)) ||
            game->status > SPORTS_GAME_FINAL || game->away_score < 0 ||
            game->home_score < 0) return false;
    }
    for (size_t i = 0; i < snapshot->story_count; ++i) {
        const sports_story_t *story = &snapshot->stories[i];
        if (!terminated(story->id, sizeof(story->id)) ||
            !terminated(story->team, sizeof(story->team)) ||
            !terminated(story->headline, sizeof(story->headline))) return false;
    }
    return true;
}

sports_view_decision_t sports_data_choose_view(const sports_snapshot_t *snapshot,
                                                int64_t now_utc,
                                                bool network_available)
{
    sports_view_decision_t result = {
        .mode = SPORTS_VIEW_OFFLINE,
        .primary_game_index = SIZE_MAX,
        .data_is_stale = true,
    };
    if (!sports_data_validate(snapshot)) return result;
    int64_t age = now_utc >= snapshot->fetched_at_utc
        ? now_utc - snapshot->fetched_at_utc : 0;
    result.data_is_stale = age > SPORTS_DATA_STALE_AFTER_SECONDS;
    result.mode = (!network_available && result.data_is_stale)
        ? SPORTS_VIEW_OFFLINE : SPORTS_VIEW_DASHBOARD;
    for (size_t i = 0; i < snapshot->game_count; ++i) {
        if (snapshot->games[i].involves_favorite &&
            snapshot->games[i].status == SPORTS_GAME_LIVE) {
            result.mode = SPORTS_VIEW_LIVE_GAME;
            result.primary_game_index = i;
            break;
        }
    }
    return result;
}

void sports_data_make_preview(sports_snapshot_t *snapshot)
{
    if (!snapshot) return;
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->schema_version = SPORTS_DATA_SCHEMA_VERSION;
    snapshot->game_count = 1;
    sports_game_t *game = &snapshot->games[0];
    strlcpy(game->id, "preview-game", sizeof(game->id));
    strlcpy(game->league, "DEMO", sizeof(game->league));
    strlcpy(game->away_team, "AWAY", sizeof(game->away_team));
    strlcpy(game->home_team, "HOME", sizeof(game->home_team));
    game->away_score = 21;
    game->home_score = 24;
    game->status = SPORTS_GAME_LIVE;
    strlcpy(game->clock, "4TH  2:14", sizeof(game->clock));
    strlcpy(game->detail, "1st & 10 at the home 42", sizeof(game->detail));
    game->involves_favorite = true;
    snapshot->story_count = 1;
    strlcpy(snapshot->stories[0].id, "preview-story", sizeof(snapshot->stories[0].id));
    strlcpy(snapshot->stories[0].team, "YOUR TEAM", sizeof(snapshot->stories[0].team));
    strlcpy(snapshot->stories[0].headline,
            "Personalized headlines will appear here throughout the day.",
            sizeof(snapshot->stories[0].headline));
}
