#ifndef SCENER_PLUGIN_REGISTRY_H
#define SCENER_PLUGIN_REGISTRY_H
#include <scener/model.h>
#include <scener/panel.h>
const scener_model_plugin_t *model_plugin_find(const char *id);
const scener_panel_t *panel_plugin_at(int index); /* NULL past the last */
#endif
