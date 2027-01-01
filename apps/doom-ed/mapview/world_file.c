#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <unistd.h>
#else
#include <io.h>
#endif
#include <mapview/world_file.h>
#include <editor/resident.h>
#include <orion/user/file.h>
#include <math.h>

enum { VERSION = 4, SOURCE_LIMIT = 32768, ALL_SOURCES_LIMIT = 4 * 1024 * 1024 };
_Static_assert(sizeof(float) == 4, "World coordinates require binary32");

// All versions use little-endian fields and a trailing FNV-1a checksum.
// Keep a single streaming codec for both directions, without structure padding.
typedef struct {
  FILE *file;
  uint32_t hash;
  bool reading, failed;
  uint16_t script_size, version;
} stream_t;

static void bytes(stream_t *s, void *data, size_t n) {
  if (s->failed) return;
  if ((s->reading ? fread(data, 1, n, s->file) : fwrite(data, 1, n, s->file)) != n) {
    s->failed = true;
    return;
  }
  const uint8_t *p = data;
  for (size_t i = 0; i < n; i++) s->hash = (s->hash ^ p[i]) * UINT32_C(16777619);
}

static void word(stream_t *s, void *field) {
  uint16_t value;
  memcpy(&value, field, 2);
  uint8_t b[] = {value, value >> 8};
  bytes(s, b, 2);
  if (s->reading) {
    value = b[0] | (uint16_t)b[1] << 8;
    memcpy(field, &value, 2);
  }
}

static void dword(stream_t *s, void *field) {
  uint32_t value;
  memcpy(&value, field, 4);
  uint8_t b[] = {value, value >> 8, value >> 16, value >> 24};
  bytes(s, b, 4);
  if (s->reading) {
    value = b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    memcpy(field, &value, 4);
  }
}

static bool known_profile(const char *name) {
  return name && (!strcmp(name, "Doom II") || !strcmp(name, "Hexen") || !strcmp(name, "Strife"));
}

static bool header(stream_t *s, game_t *game, char name[8], uint16_t *residents) {
  map_data_t *map = &game->map;
  char magic[8] = "ORWORLD";
  uint16_t version = s->version;
  uint8_t format = map->format, length = (uint8_t)strlen(name);
  if (map->format != MAP_FORMAT_DOOM && map->format != MAP_FORMAT_HEXEN) return false;
  bytes(s, magic, 8);
  word(s, &version);
  bytes(s, &format, 1);
  bytes(s, &length, 1);
  if (s->failed || memcmp(magic, "ORWORLD", 8) || (version < 1 || version > VERSION) ||
      format > MAP_FORMAT_HEXEN || !length || length > 7) return false;
  s->version = version;
  map->format = (map_format_t)format;
  int *counts[] = {&map->num_vertices, &map->num_linedefs, &map->num_sidedefs,
                   &map->num_sectors, &map->num_things};
  for (size_t i = 0; i < ARRAY_LEN(counts); i++) {
    if (*counts[i] < 0 || *counts[i] > UINT16_MAX) return false;
    uint16_t count = *counts[i];
    word(s, &count);
    *counts[i] = count;
  }
  word(s, residents);
  dword(s, &game->player.x);
  dword(s, &game->player.y);
  dword(s, &game->player.angle);
  bytes(s, name, length);
  if (version >= 2) {
    word(s, &game->inventory.apples);
    word(s, &game->inventory.pies);
  }
  if (version >= 3) {
    size_t n = game->inventory_source ? strlen(game->inventory_source) : 0;
    if (n > SOURCE_LIMIT) return false;
    s->script_size = n;
    word(s, &s->script_size);
    bytes(s, &game->inventory.selected, 1);
    bytes(s, &game->inventory.fullness, 1);
    if (s->script_size > SOURCE_LIMIT || game->inventory.selected > 1 || game->inventory.fullness > 10)
      return false;
  }
  if (version >= 4) {
    dword(s, &game->hunger_elapsed_ms);
    if (game->hunger_elapsed_ms > MAX_INTERVAL_SECONDS * 1000u) return false;
  }
  return !s->failed && *residents <= map->num_things && length == strlen(name) &&
         known_profile(name) && isfinite(game->player.angle) &&
         game->player.x >= INT16_MIN && game->player.x <= INT16_MAX &&
         game->player.y >= INT16_MIN && game->player.y <= INT16_MAX;
}

static bool geometry(stream_t *s, map_data_t *m) {
  if (s->reading) {
    m->vertices = calloc(m->num_vertices, sizeof(*m->vertices));
    m->linedefs = calloc(m->num_linedefs, sizeof(*m->linedefs));
    m->sidedefs = calloc(m->num_sidedefs, sizeof(*m->sidedefs));
    m->sectors = calloc(m->num_sectors, sizeof(*m->sectors));
    m->things = calloc(m->num_things, sizeof(*m->things));
  }
  if ((m->num_vertices && !m->vertices) || (m->num_linedefs && !m->linedefs) ||
      (m->num_sidedefs && !m->sidedefs) || (m->num_sectors && !m->sectors) ||
      (m->num_things && !m->things)) return false;
  for (int i = 0; i < m->num_vertices; i++) {
    word(s, &m->vertices[i].x);
    word(s, &m->vertices[i].y);
  }
  for (int i = 0; i < m->num_linedefs; i++) {
    maplinedef_t *l = &m->linedefs[i];
    word(s, &l->start); word(s, &l->end); word(s, &l->flags);
    word(s, &l->special); word(s, &l->tag);
    word(s, &l->sidenum[0]); word(s, &l->sidenum[1]);
    bytes(s, l->args, 5);
    if (s->failed || l->start >= m->num_vertices || l->end >= m->num_vertices) return false;
    for (int j = 0; j < 2; j++)
      if (l->sidenum[j] != UINT16_MAX && l->sidenum[j] >= m->num_sidedefs) return false;
  }
  for (int i = 0; i < m->num_sidedefs; i++) {
    mapsidedef_t *side = &m->sidedefs[i];
    word(s, &side->textureoffset); word(s, &side->rowoffset);
    bytes(s, side->toptexture, 8); bytes(s, side->bottomtexture, 8); bytes(s, side->midtexture, 8);
    word(s, &side->sector);
    if (s->failed || side->sector >= m->num_sectors) return false;
  }
  for (int i = 0; i < m->num_sectors; i++) {
    mapsector_t *sector = &m->sectors[i];
    word(s, &sector->floorheight); word(s, &sector->ceilingheight);
    bytes(s, sector->floorpic, 8); bytes(s, sector->ceilingpic, 8);
    word(s, &sector->lightlevel); word(s, &sector->special); word(s, &sector->tag);
  }
  for (int i = 0; i < m->num_things; i++) {
    mapthing_t *t = &m->things[i];
    word(s, &t->tid); word(s, &t->x); word(s, &t->y); word(s, &t->height);
    word(s, &t->angle); word(s, &t->type); word(s, &t->options);
    bytes(s, &t->special, 1); bytes(s, t->args, 5);
    if (s->reading) t->sector_index = -1;
  }
  return !s->failed;
}

static bool body(stream_t *s, game_t *game, uint16_t count) {
  // Check the minimum payload before allocating from untrusted record counts.
  if (s->reading) {
    const map_data_t *m = &game->map;
    long required = 4L * m->num_vertices + 19L * m->num_linedefs + 30L * m->num_sidedefs +
                    26L * m->num_sectors + 20L * m->num_things + 4L * count + 4 + s->script_size;
    long offset = ftell(s->file);
    if (offset < 0 || fseek(s->file, 0, SEEK_END)) return false;
    long length = ftell(s->file);
    if (length < offset || length - offset < required + count ||
        length - offset > required + ALL_SOURCES_LIMIT + (s->version >= 4 ? 4L * count : 0) || fseek(s->file, offset, SEEK_SET)) return false;
  }
  if (s->script_size) {
#ifndef DOOM_ED_LUA
    return false;
#else
    if (s->reading) game->inventory_source = calloc((size_t)s->script_size + 1, 1);
    if (!game->inventory_source) return false;
    bytes(s, game->inventory_source, s->script_size);
    if (s->failed || memchr(game->inventory_source, 0, s->script_size)) return false;
#endif
  }
  if (!geometry(s, &game->map)) return false;
#ifdef DOOM_ED_LUA
  resident_t **next = &game->residents;
  size_t available = ALL_SOURCES_LIMIT;
  uint8_t *seen = count ? calloc((game->map.num_things + 7) / 8, 1) : NULL;
  if (count && !seen) return false;
  for (; count; count--) {
    if (s->reading) *next = calloc(1, sizeof(**next));
    resident_t *r = *next;
    if (!r || (!s->reading && (!r->source || r->index < 0 || r->index >= game->map.num_things))) break;
    size_t n = s->reading ? 0 : strlen(r->source);
    if (n > SOURCE_LIMIT) break;
    uint16_t index = r->index, length = n;
    word(s, &index); word(s, &length);
    if (s->failed || index >= game->map.num_things || !length || length > SOURCE_LIMIT ||
        length > available || (seen[index / 8] & (1u << (index % 8)))) break;
    seen[index / 8] |= 1u << (index % 8);
    available -= length;
    if (s->reading) {
      r->index = index;
      r->source = calloc(length + 1, 1);
      if (!r->source) break;
    }
    if (s->version >= 4 && game->map.things[index].type == THING_PICKED_TREE) {
      // Only elapsed play time goes on disk. A newly loaded clock starts at zero.
      uint32_t age = game->growth_clock_ms - r->picked_at_ms;
      dword(s, &age);
      if (s->failed || age > MAX_INTERVAL_SECONDS * 1000u) break;
      if (s->reading) r->picked_at_ms = game->growth_clock_ms - age;
    }
    bytes(s, r->source, length);
    if (s->failed || memchr(r->source, 0, length)) break;
    next = &r->next;
  }
  free(seen);
  if (count || *next) return false;
#else
  if (count) return false;
#endif
  uint32_t hash = s->hash, stored = hash;
  dword(s, &stored);
  return !s->failed && stored == hash &&
         (!s->reading || (fgetc(s->file) == EOF && !ferror(s->file)));
}

static bool failure(char *error, size_t cap, const char *message) {
  if (cap && error) snprintf(error, cap, "%s", message);
  return false;
}

bool world_profile(const char *path, char *out, size_t cap) {
  if (!path || !out || !cap) return false;
  out[0] = 0;
  stream_t s = {fopen(path, "rb"), UINT32_C(2166136261), true, false, 0, 0};
  if (!s.file) return false;
  game_t game = {0};
  uint16_t count = 0;
  char name[8] = {0};
  bool ok = header(&s, &game, name, &count) && strlen(name) < cap;
  fclose(s.file);
  if (ok) strcpy(out, name);
  return ok;
}

bool world_load(const char *path, const char *profile, game_t *empty, char *error, size_t cap) {
  if (error && cap) *error = 0;
  if (!path || !empty || !known_profile(profile)) return failure(error, cap, "Invalid project profile");
  stream_t s = {fopen(path, "rb"), UINT32_C(2166136261), true, false, 0, 0};
  if (!s.file) return failure(error, cap, "Cannot open project");
  game_t game = {0};
  char name[8] = {0};
  uint16_t count = 0;
  bool valid = header(&s, &game, name, &count);
  bool mismatch = valid && strcmp(name, profile);
  bool ok = valid && !mismatch && body(&s, &game, count);
  fclose(s.file);
  if (ok) {
    *empty = game;
    return true;
  }
  free(game.inventory_source);
  free(game.map.vertices); free(game.map.linedefs); free(game.map.sidedefs);
  free(game.map.sectors); free(game.map.things);
#ifdef DOOM_ED_LUA
  while (game.residents) {
    resident_t *r = game.residents;
    game.residents = r->next;
    free(r->source);
    free(r);
  }
#endif
  return failure(error, cap, mismatch ? "Project requires a different game profile" : "Invalid or unsupported world project");
}

bool world_save(const char *path, const char *profile, const game_t *game, char *error, size_t cap) {
  if (error && cap) *error = 0;
  if (!path || !*path || !game || !known_profile(profile)) return failure(error, cap, "Invalid project path or profile");
  // Keep the original format for worlds without player progress.
  uint16_t version = game->inventory.apples || game->inventory.pies ? 2 : 1;
  if (game->inventory_source || game->inventory.fullness || game->inventory.selected) version = 3;
  if (game->hunger_elapsed_ms) version = VERSION;
  uint16_t count = 0;
#ifdef DOOM_ED_LUA
  for (const resident_t *r = game->residents; r; r = r->next) {
    if (count >= game->map.num_things || count == UINT16_MAX) return failure(error, cap, "Invalid resident list");
    if (r->index >= 0 && r->index < game->map.num_things && game->map.things &&
        game->map.things[r->index].type == THING_PICKED_TREE && r->picked_at_ms != game->growth_clock_ms)
      version = VERSION;
    count++;
  }
#endif
  size_t length = strlen(path);
  if (length > 4096) return failure(error, cap, "Project path too long");
  char *temp = malloc(length + 16);
  if (!temp) return failure(error, cap, "Out of memory");
  snprintf(temp, length + 16, "%s.tmp.XXXXXX", path);
#ifdef _WIN32
  FILE *file = !_mktemp_s(temp, length + 16) ? fopen(temp, "wbx") : NULL;
#else
  int fd = mkstemp(temp);
  FILE *file = fd >= 0 ? fdopen(fd, "wb") : NULL;
  if (!file && fd >= 0) { close(fd); remove(temp); }
#endif
  bool ok = false;
  if (file) {
    game_t copy = *game;
    stream_t s = {file, UINT32_C(2166136261), false, false, 0, version};
    char name[8];
    strcpy(name, profile);
    ok = header(&s, &copy, name, &count) && body(&s, &copy, count) && !fflush(file);
#ifdef _WIN32
    if (ok && _commit(_fileno(file))) ok = false;
#else
    if (ok && fsync(fileno(file))) ok = false;
#endif
    if (fclose(file)) ok = false;
    if (ok) ok = file_replace(temp, path);
    if (!ok) remove(temp);
  }
  free(temp);
  return ok || failure(error, cap, "Cannot save world. Check map references and folder permissions.");
}
