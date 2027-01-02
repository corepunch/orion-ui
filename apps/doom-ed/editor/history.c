#include <editor/editor.h>
#include <editor/resident.h>

// Whole-map snapshots keep every tool undoable without per-tool inverse operations.
enum { MAX_STEPS = 100, MAX_BYTES = 64 * 1024 * 1024 };

typedef struct {
  int thing;
  uint32_t picked_at_ms;
  char *source;
} snapshot_script_t;

typedef struct {
  mapvertex_t *vertices;
  maplinedef_t *linedefs;
  mapsidedef_t *sidedefs;
  mapsector_t *sectors;
  mapthing_t *things;
  int num_vertices, num_linedefs, num_sidedefs, num_sectors, num_things;
  inventory_t inventory;
#ifdef DOOM_ED_LUA
  uint32_t hunger_elapsed_ms, growth_clock_ms, growth_wait_ms;
#endif
  snapshot_script_t *scripts;
  int num_scripts;
  size_t bytes;
} snapshot_t;

struct history_s {
  snapshot_t steps[MAX_STEPS];   // [0, undo) can be undone, [undo, undo + redo) can be redone
  snapshot_t pending;
  int undo, redo, depth;
  int saved;   // Value of undo when the world was last saved. Negative once that state is unreachable.
  uint32_t tag;
};

static void free_snapshot(snapshot_t *s) {
  free(s->vertices); free(s->linedefs); free(s->sidedefs); free(s->sectors); free(s->things);
  for (int i = 0; i < s->num_scripts; i++) free(s->scripts[i].source);
  free(s->scripts);
  *s = (snapshot_t){0};
}

static bool copy_array(void **to, const void *from, int count, size_t size, size_t *bytes) {
  *to = NULL;
  if (!count) return true;
  if (!(*to = malloc(count * size))) return false;
  memcpy(*to, from, count * size);
  *bytes += count * size;
  return true;
}

#define COPY(TO, FROM, ARRAY) \
  ((TO)->num_##ARRAY = (FROM)->num_##ARRAY, \
   copy_array((void **)&(TO)->ARRAY, (FROM)->ARRAY, (FROM)->num_##ARRAY, sizeof(*(FROM)->ARRAY), &bytes))

static bool take_snapshot(const game_t *game, snapshot_t *s) {
  const map_data_t *map = &game->map;
  size_t bytes = sizeof(*s);
  *s = (snapshot_t){.inventory = game->inventory};
#ifdef DOOM_ED_LUA
  s->hunger_elapsed_ms = game->hunger_elapsed_ms;
  s->growth_clock_ms = game->growth_clock_ms;
  s->growth_wait_ms = game->growth_wait_ms;
#endif
  bool ok = COPY(s, map, vertices) && COPY(s, map, linedefs) && COPY(s, map, sidedefs) &&
            COPY(s, map, sectors) && COPY(s, map, things);
#ifdef DOOM_ED_LUA
  int count = 0;
  for (const resident_t *r = game->residents; r; r = r->next) count++;
  if (ok && count) ok = (s->scripts = calloc(count, sizeof(*s->scripts))) != NULL;
  for (const resident_t *r = game->residents; ok && r; r = r->next) {
    snapshot_script_t *script = &s->scripts[s->num_scripts++];
    script->thing = r->index;
    script->picked_at_ms = r->picked_at_ms;
    ok = (script->source = strdup(r->source)) != NULL;
    if (ok) bytes += strlen(r->source) + 1;
  }
#endif
  s->bytes = bytes;
  if (!ok) free_snapshot(s);
  return ok;
}

#define SAME(A, B, ARRAY) ((A)->num_##ARRAY == (B)->num_##ARRAY && (!(A)->num_##ARRAY || \
  !memcmp((A)->ARRAY, (B)->ARRAY, (A)->num_##ARRAY * sizeof(*(A)->ARRAY))))

static bool unchanged(const game_t *game, const snapshot_t *s) {
  const map_data_t *map = &game->map;
  if (!SAME(map, s, vertices) || !SAME(map, s, linedefs) || !SAME(map, s, sidedefs) ||
      !SAME(map, s, sectors) || !SAME(map, s, things) ||
      memcmp(&game->inventory, &s->inventory, sizeof(s->inventory))) return false;
#ifdef DOOM_ED_LUA
  int i = 0;
  for (const resident_t *r = game->residents; r; r = r->next, i++)
    if (i >= s->num_scripts || r->index != s->scripts[i].thing ||
        strcmp(r->source, s->scripts[i].source)) return false;
  return i == s->num_scripts;
#else
  return true;
#endif
}

// Takes ownership of the snapshot arrays. Scripts are recompiled on their next use.
static bool restore_snapshot(game_t *game, snapshot_t *s) {
  map_data_t *map = &game->map;
#ifdef DOOM_ED_LUA
  resident_t *list = NULL;
  for (int i = s->num_scripts; i-- > 0;) {
    resident_t *r = calloc(1, sizeof(*r));
    if (!r) {
      while (list) { resident_t *next = list->next; free(list); list = next; }
      return false;
    }
    *r = (resident_t){.index = s->scripts[i].thing, .picked_at_ms = s->scripts[i].picked_at_ms,
                      .source = s->scripts[i].source, .next = list};
    list = r;
  }
  free_residents(game);
  game->residents = list;
  game->hunger_elapsed_ms = s->hunger_elapsed_ms;
  game->growth_clock_ms = s->growth_clock_ms;
  game->growth_wait_ms = s->growth_wait_ms;
  game->target = NULL;
  game->target_valid = false;
  for (int i = 0; i < s->num_scripts; i++) s->scripts[i].source = NULL;
#endif
#define MOVE(ARRAY) free(map->ARRAY); map->ARRAY = s->ARRAY; map->num_##ARRAY = s->num_##ARRAY; s->ARRAY = NULL
  MOVE(vertices); MOVE(linedefs); MOVE(sidedefs); MOVE(sectors); MOVE(things);
#undef MOVE
  game->inventory = s->inventory;
  free_snapshot(s);

  editor_state_t *editor = &game->state;
  editor->selected = editor->hover = (editor_selection_t){0};
  editor->drawing = editor->dragging = editor->drawing_room = false;
  editor->move_thing = 0;
  game->player.sector = -1;
  rebuild_map(game);
  return true;
}

void rebuild_map(game_t *game) {
  build_wall_vertex_buffer(&game->map);
  build_floor_vertex_buffer(&game->map);
}

static void forget(history_t *h, int first, int count) {
  for (int i = first; i < first + count; i++) free_snapshot(&h->steps[i]);
}

static void forget_oldest(history_t *h) {
  free_snapshot(&h->steps[0]);
  h->undo--;
  h->saved--;
  memmove(h->steps, h->steps + 1, h->undo * sizeof(*h->steps));
  h->steps[h->undo] = (snapshot_t){0};
}

bool edit_begin(game_t *game) {
  if (!game->history && !(game->history = calloc(1, sizeof(*game->history)))) return false;
  history_t *h = game->history;
  if (h->depth++ || take_snapshot(game, &h->pending)) return true;
  fprintf(stderr, "Cannot record an undo step\n");
  return false;
}

bool edit_commit(game_t *game, uint32_t tag) {
  history_t *h = game->history;
  if (!h || !h->depth || --h->depth) return false;
  if (!h->pending.bytes) return false;
  if (unchanged(game, &h->pending)) {
    free_snapshot(&h->pending);
    return false;
  }
  forget(h, h->undo, h->redo);
  h->redo = 0;
  if (h->saved > h->undo) h->saved = -1;
  if (tag && tag == h->tag && h->undo && h->undo != h->saved) {
    free_snapshot(&h->pending);   // The step already holds the state before the first change.
    return true;
  }
  h->tag = tag;
  size_t total = h->pending.bytes;
  for (int i = 0; i < h->undo; i++) total += h->steps[i].bytes;
  while (h->undo && (h->undo == MAX_STEPS || total > MAX_BYTES)) {
    total -= h->steps[0].bytes;
    forget_oldest(h);
  }
  h->steps[h->undo++] = h->pending;
  h->pending = (snapshot_t){0};
  return true;
}

void edit_cancel(game_t *game) {
  history_t *h = game->history;
  if (!h || !h->depth) return;
  h->depth = 0;
  if (h->pending.bytes) restore_snapshot(game, &h->pending);
  free_snapshot(&h->pending);
}

bool play_gathered(const game_t *game) {
  const history_t *h = game->history;
  if (!h || !h->pending.bytes) return false;
  game_t before = *game;
  before.map.num_sectors = h->pending.num_sectors;
  before.map.sectors = h->pending.sectors;
  before.inventory.selected = h->pending.inventory.selected;
  before.inventory.fullness = h->pending.inventory.fullness;   // Eating also spends an item.
  return !unchanged(&before, &h->pending);
}

// Doors and lifts return to their places. Anything else Play changed becomes one undo step.
void keep_gathered(game_t *game) {
  snapshot_t *before = &game->history->pending;
  if (game->map.num_sectors == before->num_sectors)
    memcpy(game->map.sectors, before->sectors, before->num_sectors * sizeof(*before->sectors));
  game->history->depth = 1;
  edit_commit(game, 0);
  rebuild_map(game);
}

bool world_changed(const game_t *game) {
  return game->inventory_changed || (game->history && game->history->saved != game->history->undo);
}

void mark_saved(game_t *game) {
  game->inventory_changed = false;
  if (game->history) game->history->saved = game->history->undo;
}

void edit_end_merge(game_t *game) {
  if (game->history) game->history->tag = 0;
}

bool can_undo(const game_t *game) { return game->history && !game->history->depth && game->history->undo; }
bool can_redo(const game_t *game) { return game->history && !game->history->depth && game->history->redo; }

// Undo and redo swap the current state with the neighbouring step.
static bool swap_step(game_t *game, int index) {
  history_t *h = game->history;
  snapshot_t current;
  if (!take_snapshot(game, &current)) return false;
  if (!restore_snapshot(game, &h->steps[index])) {
    free_snapshot(&current);
    return false;
  }
  h->steps[index] = current;
  h->tag = 0;
  return true;
}

bool undo_edit(game_t *game) {
  if (!can_undo(game) || !swap_step(game, game->history->undo - 1)) return false;
  game->history->undo--;
  game->history->redo++;
  return true;
}

bool redo_edit(game_t *game) {
  if (!can_redo(game) || !swap_step(game, game->history->undo)) return false;
  game->history->undo++;
  game->history->redo--;
  return true;
}

void free_history(game_t *game) {
  history_t *h = game->history;
  if (!h) return;
  forget(h, 0, h->undo + h->redo);
  free_snapshot(&h->pending);
  free(h);
  game->history = NULL;
}
