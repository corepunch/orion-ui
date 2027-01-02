#ifndef SCENER_PLUGIN_REGISTRY_H
#define SCENER_PLUGIN_REGISTRY_H
#include <scener/exporter.h>
#include <scener/generator.h>
#include <scener/model.h>
#include <scener/panel.h>

/* The plugins of every library found. The first call loads them. The result is the struct of that kind, or NULL. */
const void *plugin_at(scener_kind_t kind, int index, const char **path); /* path may be NULL */
const void *plugin_find(scener_kind_t kind, const char *id);
const scener_exporter_t *plugin_exporter_for(const char *file); /* by its extension */
#endif
