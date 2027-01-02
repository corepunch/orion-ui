#include "plugin_registry.h"
#include <orion/kernel/kernel.h>
#include <platform/platform.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Opens every shared library in the search directories and registers the plugins it lists. Whatever cannot be used is named on
   stderr and skipped; it never stops the others. */

#define PLUGINS_MAX 128
#define PLUGIN_ID_CAPACITY 64
#ifdef _WIN32
#  define PLUGIN_PATH_SEPARATOR ';'
#else
#  define PLUGIN_PATH_SEPARATOR ':'
#endif

typedef struct { scener_kind_t kind; const scener_plugin_t *plugin; char path[1024]; } plugin_entry_t;
static plugin_entry_t plugin_entries[PLUGINS_MAX];
static int nplugin_entries;

/* What is wrong with a plugin of each kind, besides its version and id. */
static const char *exporter_fault(const void *plugin) {
  const scener_exporter_t *x = plugin;
  return x->short_desc && x->extensions && x->extensions[0] && x->export_scene ? NULL : "describes no extension or export function";
}
static const char *generator_fault(const void *plugin) { return ((const scener_generator_t *)plugin)->build ? NULL : "describes no build function"; }
static const char *model_fault(const void *plugin) { return ((const scener_model_plugin_t *)plugin)->build ? NULL : "describes no build function"; }
static const char *panel_fault(const void *plugin) {
  const scener_panel_t *p = plugin;
  if (p->ui != SCENER_PANEL_UI) return "was built with another Orion; rebuild it";
  return p->title && p->title[0] && p->create ? NULL : "describes no title or create function";
}

static const struct { const char *name; uint32_t abi; const char *(*fault)(const void *plugin); } plugin_kinds[SCENER_KINDS] = {
  [SCENER_EXPORTER] = { "exporter", SCENER_EXPORTER_ABI, exporter_fault },
  [SCENER_GENERATOR] = { "generator", SCENER_GENERATOR_ABI, generator_fault },
  [SCENER_MODEL] = { "model plugin", SCENER_MODEL_ABI, model_fault },
  [SCENER_PANEL] = { "panel", SCENER_PANEL_ABI, panel_fault },
};

static bool plugin_refuse(const char *kind, const char *path, const char *format, ...) {
  va_list args;
  va_start(args, format);
  fprintf(stderr, "%s: %s ", kind, path);
  vfprintf(stderr, format, args);
  fputc('\n', stderr);
  va_end(args);
  return false;
}

static const plugin_entry_t *plugin_entry(scener_kind_t kind, const char *id) {
  for (int i = 0; i < nplugin_entries; i++) if (plugin_entries[i].kind == kind && !strcmp(plugin_entries[i].plugin->id, id)) return &plugin_entries[i];
  return NULL;
}

/* The version comes first in every struct whatever its version, so it is read before anything else. */
static bool plugin_add(const char *path, const scener_class_t *c) {
  if ((unsigned)c->kind >= SCENER_KINDS) return plugin_refuse("plugin", path, "has a plugin of an unknown kind, %d", (int)c->kind);
  const char *kind = plugin_kinds[c->kind].name;
  const uint32_t abi = plugin_kinds[c->kind].abi;
  const scener_plugin_t *p = c->plugin;
  if (!p) return plugin_refuse(kind, path, "describes nothing");
  if (p->abi != abi) return plugin_refuse(kind, path, "was built for ABI %u, this scener uses %u; rebuild it", (unsigned)p->abi, (unsigned)abi);
  if (!p->id || !p->id[0] || strlen(p->id) >= PLUGIN_ID_CAPACITY) return plugin_refuse(kind, path, "describes no id");
  const char *fault = plugin_kinds[c->kind].fault(p);
  if (fault) return plugin_refuse(kind, path, "(%s) %s", p->id, fault);
  const plugin_entry_t *twin = plugin_entry(c->kind, p->id);
  if (twin) return plugin_refuse(kind, path, "repeats the id \"%s\" of %s", p->id, twin->path);
  if (nplugin_entries == PLUGINS_MAX) return plugin_refuse(kind, path, "is one too many; the limit is %d", PLUGINS_MAX);
  plugin_entry_t *e = &plugin_entries[nplugin_entries++];
  e->kind = c->kind;
  e->plugin = p;
  snprintf(e->path, sizeof(e->path), "%s", path);
  return true;
}

/* A library stays open while one of its plugins is in use. */
static void plugin_load(const char *path) {
  void *lib = axDynlibOpen(path);
  if (!lib) { const char *why = axDynlibError(); plugin_refuse("plugin", path, "cannot load: %s", why ? why : "unknown error"); return; }
  const scener_library_t *(*get)(void) = (const scener_library_t *(*)(void))axDynlibSym(lib, "scener_get_library");
  const scener_library_t *library = get ? get() : NULL;
  bool used = false;
  if (!library) plugin_refuse("plugin", path, "exports no scener_get_library");
  else if (library->abi != SCENER_LIBRARY_ABI) plugin_refuse("plugin", path, "was built for library ABI %u, this scener uses %u; rebuild it", (unsigned)library->abi, SCENER_LIBRARY_ABI);
  else for (uint32_t i = 0; i < library->count; i++) used |= plugin_add(path, &library->classes[i]);
  if (!used) axDynlibClose(lib);
}

static bool plugin_has_extension(const char *name, const char *ext) {
  size_t n = strlen(name), e = strlen(ext);
  if (n < e) return false;
  for (size_t i = 0; i < e; i++) if (tolower((unsigned char)name[n - e + i]) != ext[i]) return false;
  return true;
}

static bool_t plugin_scan_entry(const AXdirent *entry, void *userdata) {
  const char *dir = userdata;
  if (entry->is_directory || entry->is_hidden || !plugin_has_extension(entry->name, AX_DYNLIB_EXT)) return true;
  char path[1024];
  snprintf(path, sizeof(path), "%s/%s", dir, entry->name);
  plugin_load(path);
  return true;
}

static void plugin_scan_dir(const char *dir) {
  if (!dir || !dir[0] || !axPathExists(dir)) return;
  axListDir(dir, plugin_scan_entry, (void *)dir);
}

static void plugin_scan_under(const char *base, const char *folder) {
  char dir[1024];
  if (base && *base && snprintf(dir, sizeof(dir), "%s/%s", base, folder) < (int)sizeof(dir)) plugin_scan_dir(dir);
}

static void plugin_scan(const char *env) {
  const char *exe = ui_get_exe_dir();
  const bool local = !env;
  while (env && *env) {
    const char *end = strchr(env, PLUGIN_PATH_SEPARATOR);
    size_t n = end ? (size_t)(end - env) : strlen(env);
    char dir[1024];
    if (n && n < sizeof(dir)) { memcpy(dir, env, n); dir[n] = 0; plugin_scan_dir(dir); }
    env = end ? end + 1 : NULL;
  }
#ifdef __APPLE__
  plugin_scan_under(exe, "../PlugIns");
#endif
  plugin_scan_under(exe, "../lib/scener/plugins");
  if (local) plugin_scan_under(exe, "../scener-plugins"); /* a build tree; not "plugins", which is PlugIns where case is ignored */
  plugin_scan_under(axLibDirectory(), "plugins");
  plugin_scan_under(axSettingsDirectory(), "plugins");
}

static void plugins_load(void) {
  static bool loaded;
  if (loaded) return;
  loaded = true;
  plugin_scan(getenv("SCENER_PLUGIN_PATH"));
}

const void *plugin_at(scener_kind_t kind, int index, const char **path) {
  plugins_load();
  for (int i = 0; i < nplugin_entries; i++) if (plugin_entries[i].kind == kind && !index--) {
    if (path) *path = plugin_entries[i].path;
    return plugin_entries[i].plugin;
  }
  return NULL;
}

const void *plugin_find(scener_kind_t kind, const char *id) {
  plugins_load();
  const plugin_entry_t *e = plugin_entry(kind, id);
  return e ? e->plugin : NULL;
}

const scener_exporter_t *plugin_exporter_for(const char *file) {
  const scener_exporter_t *x;
  for (int i = 0; (x = plugin_at(SCENER_EXPORTER, i, NULL)); i++)
    for (const char *const *ext = x->extensions; *ext; ext++) if (plugin_has_extension(file, *ext)) return x;
  return NULL;
}
