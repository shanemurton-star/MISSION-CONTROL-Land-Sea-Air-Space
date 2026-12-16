#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SPORTS_DATA_MAX_GAMES 8U
#define SPORTS_DATA_MAX_STORIES 8U
#define SPORTS_DATA_NAME_LENGTH 40U
#define SPORTS_DATA_CLOCK_LENGTH 24U
#define SPORTS_DATA_DETAIL_LENGTH 96U
#define SPORTS_DATA_HEADLINE_LENGTH 128U
#define SPORTS_DATA_STALE_AFTER_SECONDS 300U

typedef enum {
    SPORTS_GAME_SCHEDULED,
    SPORTS_GAME_LIVE,
    SPORTS_GAME_FINAL,
} sports_game_status_t;

typedef struct {
    char id[32];
    char league[12];
    char away_team[SPORTS_DATA_NAME_LENGTH];
    char home_team[SPORTS_DATA_NAME_LENGTH];
    int16_t away_score;
    int16_t home_score;
    sports_game_status_t status;
    char clock[SPORTS_DATA_CLOCK_LENGTH];
    char detail[SPORTS_DATA_DETAIL_LENGTH];
    bool involves_favorite;
    int64_t starts_at_utc;
} sports_game_t;

typedef struct {
    char id[32];
    char team[SPORTS_DATA_NAME_LENGTH];
    char headline[SPORTS_DATA_HEADLINE_LENGTH];
    int64_t published_at_utc;
} sports_story_t;

typedef struct {
    uint32_t schema_version;
    int64_t fetched_at_utc;
    sports_game_t games[SPORTS_DATA_MAX_GAMES];
    size_t game_count;
    sports_story_t stories[SPORTS_DATA_MAX_STORIES];
    size_t story_count;
} sports_snapshot_t;

typedef enum {
    SPORTS_VIEW_DASHBOARD,
    SPORTS_VIEW_LIVE_GAME,
    SPORTS_VIEW_OFFLINE,
} sports_view_mode_t;

typedef struct {
    sports_view_mode_t mode;
    size_t primary_game_index;
    bool data_is_stale;
} sports_view_decision_t;

bool sports_data_validate(const sports_snapshot_t *snapshot);
sports_view_decision_t sports_data_choose_view(const sports_snapshot_t *snapshot,
                                                int64_t now_utc,
                                                bool network_available);
void sports_data_make_preview(sports_snapshot_t *snapshot);
