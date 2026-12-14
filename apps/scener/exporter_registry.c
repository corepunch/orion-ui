#include "exporter_registry.h"
#include <orion/kernel/kernel.h>
#include <platform/platform.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Exporter discovery: every shared library in the search directories that exports
   scener_get_exporter() and matches the ABI is registered under its id. A library that
   fails to load is reported on stderr and skipped; it never stops the others. */

#define EXPORTER_MAX 32
#ifdef _WIN32
#  define PLUGIN_PATH_SEPARATOR ';'
#else
#  define PLUGIN_PATH_SEPARATOR ':'
#endif

typedef struct { void *lib; const scener_exporter_t *exporter; char path[1024]; } exporter_entry_t;

static exporter_entry_t g_exporters[EXPORTER_MAX];
static int g_nexporters;
static bool g_exporters_loaded;

static bool plugin_has_extension(const char *name, const char *ext) {
  size_t n = strlen(name), e = strlen(ext);
  if (n < e) return false;
  for (size_t i = 0; i < e; i++) if (tolower((unsigned char)name[n - e + i]) != ext[i]) return false;
  return true;
}

static bool exporter_valid(const char *path, const scener_exporter_t *x) {
  if (!x->id || !x->id[0] || !x->short_desc || !x->extensions || !x->extensions[0] || !x->export_scene) {
    fprintf(stderr, "exporter: %s describes no id, extension or export function\n", path);
    return false;
  }
  if (x->abi != SCENER_EXPORTER_ABI) {
    fprintf(stderr, "exporter: %s (%s) was built for ABI %u, this scener uses %u\n", path, x->id, (unsigned)x->abi, SCENER_EXPORTER_ABI);
    return false;
  }
  for (int i = 0; i < g_nexporters; i++) if (!strcmp(g_exporters[i].exporter->id, x->id)) {
    fprintf(stderr, "exporter: %s repeats id \"%s\" already provided by %s\n", path, x->id, g_exporters[i].path);
    return false;
  }
  return true;
}

static void exporter_load_file(const char *path) {
  if (g_nexporters >= EXPORTER_MAX) { fprintf(stderr, "exporter: limit of %d reached, ignoring %s\n", EXPORTER_MAX, path); return; }
  void *lib = axDynlibOpen(path);
  if (!lib) { const char *why = axDynlibError(); fprintf(stderr, "exporter: cannot load %s: %s\n", path, why ? why : "unknown error"); return; }
  scener_get_exporter_fn get = (scener_get_exporter_fn)axDynlibSym(lib, "scener_get_exporter");
  const scener_exporter_t *x = get ? get() : NULL;
  if (!x) { fprintf(stderr, "exporter: %s exports no scener_get_exporter\n", path); axDynlibClose(lib); return; }
  if (!exporter_valid(path, x)) { axDynlibClose(lib); return; }
  exporter_entry_t *e = &g_exporters[g_nexporters++];
  e->lib = lib; e->exporter = x; snprintf(e->path, sizeof(e->path), "%s", path);
}

typedef struct { const char *dir; void (*load)(const char *); } plugin_scan_t;

static bool_t plugin_scan_entry(const AXdirent *entry, void *userdata) {
  const plugin_scan_t *scan = userdata;
  if (entry->is_directory || entry->is_hidden || !plugin_has_extension(entry->name, AX_DYNLIB_EXT)) return true;
  char path[1024];
  snprintf(path, sizeof(path), "%s/%s", scan->dir, entry->name);
  scan->load(path);
  return true;
}

static void plugin_scan_dir(const char *dir,void (*load)(const char *)) {
  if (!dir || !dir[0] || !axPathExists(dir)) return;
  plugin_scan_t scan = { dir,load };
  axListDir(dir, plugin_scan_entry, &scan);
}

static void plugin_scan(const char *kind,const char *env,void (*load)(const char *)) {
  bool local = !env;
  while (env && *env) {
    const char *end = strchr(env, PLUGIN_PATH_SEPARATOR);
    size_t n = end ? (size_t)(end - env) : strlen(env);
    char dir[1024];
    if (n && n < sizeof(dir)) { memcpy(dir, env, n); dir[n] = 0; plugin_scan_dir(dir,load); }
    env = end ? end + 1 : NULL;
  }
  char dir[1024];
  const char *exe = ui_get_exe_dir(), *lib = axLibDirectory(), *settings = axSettingsDirectory();
#ifdef __APPLE__
  if (*exe && snprintf(dir, sizeof(dir), "%s/../PlugIns%s", exe, !strcmp(kind,"exporters") ? "" : "/generators") < (int)sizeof(dir)) plugin_scan_dir(dir,load);
#endif
  if (*exe && snprintf(dir, sizeof(dir), "%s/../lib/scener/%s", exe,kind) < (int)sizeof(dir)) plugin_scan_dir(dir,load);
  if (local && *exe && snprintf(dir, sizeof(dir), "%s/../%s", exe,kind) < (int)sizeof(dir)) plugin_scan_dir(dir,load);
  if (lib && snprintf(dir, sizeof(dir), "%s/%s", lib,kind) < (int)sizeof(dir)) plugin_scan_dir(dir,load);
  if (settings && snprintf(dir, sizeof(dir), "%s/%s", settings,kind) < (int)sizeof(dir)) plugin_scan_dir(dir,load);
}

void exporter_registry_load(void) {
  if (g_exporters_loaded) return;
  g_exporters_loaded = true;
  plugin_scan("exporters",getenv("SCENER_EXPORTER_PATH"),exporter_load_file);
}

int exporter_registry_count(void) { return g_nexporters; }
const scener_exporter_t *exporter_registry_at(int i, const char **path) {
  if (i < 0 || i >= g_nexporters) return NULL;
  if (path) *path = g_exporters[i].path;
  return g_exporters[i].exporter;
}

const scener_exporter_t *exporter_registry_find(const char *id) {
  for (int i = 0; i < g_nexporters; i++) if (!strcmp(g_exporters[i].exporter->id, id)) return g_exporters[i].exporter;
  return NULL;
}

const scener_exporter_t *exporter_registry_for_file(const char *file) {
  for (int i = 0; i < g_nexporters; i++)
    for (const char *const *ext = g_exporters[i].exporter->extensions; *ext; ext++)
      if (plugin_has_extension(file, *ext)) return g_exporters[i].exporter;
  return NULL;
}

#include "generator_registry.h"

#define GENERATOR_MAX 32
static const scener_generator_t *generators[GENERATOR_MAX];
static int ngenerators;

static void generator_load_file(const char *path){
	void *lib=axDynlibOpen(path);
	if(!lib){ fprintf(stderr,"generator: cannot load %s\n",path); return; }
	scener_get_generator_fn get=(scener_get_generator_fn)axDynlibSym(lib,"scener_get_generator");
	const scener_generator_t *g=get?get():NULL;
	if(!g || g->abi!=SCENER_GENERATOR_ABI || !g->id || !*g->id || !g->build || ngenerators==GENERATOR_MAX){
		fprintf(stderr,"generator: invalid plugin or capacity exceeded: %s\n",path);
		axDynlibClose(lib);
		return;
	}
	for(int i=0;i<ngenerators;i++) if(!strcmp(generators[i]->id,g->id)){
		fprintf(stderr,"generator: duplicate id %s at %s\n",g->id,path);
		axDynlibClose(lib);
		return;
	}
	generators[ngenerators++]=g;
}

const scener_generator_t *generator_registry_find(const char *id){
	static bool loaded;
	if(!loaded){
		loaded=true;
		plugin_scan("generators",getenv("SCENER_GENERATOR_PATH"),generator_load_file);
	}
	for(int i=0;i<ngenerators;i++) if(!strcmp(generators[i]->id,id)) return generators[i];
	return NULL;
}
