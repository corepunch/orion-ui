#ifndef __UI_PAGER_H__
#define __UI_PAGER_H__

#include <orion/user/animation.h>

// Reusable one-dimensional paging gesture state. Consumers own page preparation,
// drawing and completion callbacks; this type decides drag progress and snap target.
typedef struct {
  float progress;
  int direction;
  bool allowed;
  ui_anim_t snap;
} ui_pager_t;

void ui_pager_drag(ui_pager_t *pager, int direction, float distance, bool allowed);
// Distance in pages, velocity in pages per second, projection in seconds.
bool ui_pager_release_target(const ui_pager_t *pager, float velocity, float projection);
void ui_pager_snap(ui_pager_t *pager, float target, float velocity);
bool ui_pager_step(ui_pager_t *pager);
float ui_pager_distance(const ui_pager_t *pager);

#endif
