#include <editor/editor.h>
#include <mapview/sprites.h>

#include <profiles/catalog.h>

#define GROUP(code, color, label) {code, color, label},
#define THING(...)
static const ed_thinggroup_t hexen_groups[] = {
#include <profiles/hexen.def>
};
static const ed_thinggroup_t doom_groups[] = {
#include <profiles/doom2.def>
};
static const ed_thinggroup_t strife_groups[] = {
#include <profiles/strife.def>
};
#undef GROUP
#undef THING

#define GROUP(...)
#define THING(...) {__VA_ARGS__},
static const ed_thing_t hexen_things[] = {
#include <profiles/hexen.def>
};
static const ed_thing_t doom_things[] = {
#include <profiles/doom2.def>
};
static const ed_thing_t strife_things[] = {
#include <profiles/strife.def>
};
#undef GROUP
#undef THING

typedef struct {
  const char *name;
  const ed_thinggroup_t *groups;
  const ed_thing_t *things;
  int group_count, count;
} thing_catalog_t;

#define CATALOG(name, game) {name, game##_groups, game##_things, ARRAY_LEN(game##_groups), ARRAY_LEN(game##_things)}
static const thing_catalog_t doom = CATALOG("Doom II", doom);
static const thing_catalog_t hexen = CATALOG("Hexen", hexen);
static const thing_catalog_t strife = CATALOG("Strife", strife);
#undef CATALOG
static const thing_catalog_t *catalog = &doom;
enum { MAX_CATALOG = MAX(ARRAY_LEN(hexen_things), MAX(ARRAY_LEN(doom_things), ARRAY_LEN(strife_things))) };
static uint16_t by_type[MAX_CATALOG];

static int compare_type(const void *a, const void *b) {
  return catalog->things[*(const uint16_t *)a].doomednum - catalog->things[*(const uint16_t *)b].doomednum;
}

const char *thing_catalog_name(void) {
  return catalog->name;
}

const char *select_thing_catalog(void) {
  if (find_lump_num("SCRIPT00") >= 0 || find_lump_num("ENDSTRF") >= 0) catalog = &strife;
  else if (find_lump_num("BEHAVIOR") >= 0) catalog = &hexen;
  else catalog = &doom;
  for (int i = 0; i < catalog->count; i++) by_type[i] = i;
  qsort(by_type, catalog->count, sizeof(*by_type), compare_type);
  return catalog->name;
}

static const char *tree_name(uint16_t type) {
  if (type == THING_APPLE_TREE) return "Apple tree";
  if (type == THING_PICKED_TREE) return "Picked tree";
  if (type == THING_CHERRY_TREE) return "Cherry tree";
  return NULL;
}

static const ed_thing_t *find_thing(uint16_t type) {
  int lo = 0, hi = catalog->count;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    const ed_thing_t *item = &catalog->things[by_type[mid]];
    if (item->doomednum == type) return item;
    if (item->doomednum < type) lo = mid + 1;
    else hi = mid;
  }
  return NULL;
}

const char *thing_sprite_name(uint16_t type) {
  const char *tree = tree_name(type);
  const ed_thing_t *item = tree ? NULL : find_thing(type);
  return item ? item->sprite : tree;
}

const char *thing_name(uint16_t type) {
  const char *tree = tree_name(type);
  const ed_thing_t *item = tree ? NULL : find_thing(type);
  return item ? item->name : tree;
}

uint16_t catalog_thing(int i, char *group) {
  if (i >= catalog->count) return 0;
  *group = catalog->things[i].code1;
  return catalog->things[i].doomednum;
}
