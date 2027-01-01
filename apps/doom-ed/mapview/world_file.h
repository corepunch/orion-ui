#pragma once
#include <mapview/map.h>

// The profile identifies external game resources. The project embeds no WAD lumps.
bool world_profile(const char *path, char *out, size_t cap);
bool world_save(const char *path, const char *profile, const game_t *game, char *error, size_t cap);
// On success the caller owns the map and residents, and must rebuild derived data.
bool world_load(const char *path, const char *profile, game_t *empty, char *error, size_t cap);
