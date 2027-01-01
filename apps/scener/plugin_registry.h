#ifndef SCENER_PLUGIN_REGISTRY_H
#define SCENER_PLUGIN_REGISTRY_H
#include "model_plugin.h"
#include "panel.h"
const scener_model_plugin_t *model_plugin_find(const char *id);
const scener_panel_t *panel_plugin_at(int index); /* NULL past the last */
#endif
