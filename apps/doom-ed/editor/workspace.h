#ifndef __EDITOR_WORKSPACE_H__
#define __EDITOR_WORKSPACE_H__

#include <mapview/map.h>
#include <orion/user/accel.h>

// One application frame owns the menu, the toolbar, the docked panes and every world.
bool create_workspace(hinstance_t instance);
window_t *workspace_frame(void);
window_t *workspace_menubar(void);
// Letters, digits and Tab are commands only while a world being built has the keyboard.
accel_table_t *workspace_accelerators(void);
// Bring the menu, the toolbar and the panes up to date with the current world.
void sync_workspace(void);
// The same after the current message. Painting must not change the layout.
void post_workspace_sync(void);
// The small floor plan belongs to the world it shows.
void create_overview(window_t *world);

// The Inspector shows what is selected in Plan. Every kind of object has its own pane.
bool create_inspector(window_t *frame);
void sync_inspector(const game_t *game, bool visible);
bool inspector_visible(void);
// Changes whenever the selected object does.
uint32_t selection_state(const game_t *game);

bool create_palette(window_t *frame);
void sync_palette(bool visible);

#endif
