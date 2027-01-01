#include <orion/user/pager.h>
#include <math.h>

static const float pager_resistance = .55f;

void ui_pager_drag(ui_pager_t *p, int direction, float distance, bool allowed) {
  p->direction = direction;
  p->allowed = allowed;
  p->progress = allowed ? fminf(fmaxf(distance, 0), 1) : 1 - 1 / (fmaxf(distance, 0) * pager_resistance + 1);
}

bool ui_pager_release_target(const ui_pager_t *p, float velocity, float projection) {
  return p->allowed && p->progress + velocity * projection > .5f;
}

void ui_pager_snap(ui_pager_t *p, float target, float velocity) {
  ui_anim_start(&p->snap, p->progress, target, velocity, UI_CURVE_PAGING);
}

bool ui_pager_step(ui_pager_t *p) {
  if (!p->snap.running) return false;
  p->progress = fminf(1, fmaxf(0, ui_anim_step(&p->snap)));
  return true;
}

float ui_pager_distance(const ui_pager_t *p) {
  if (p->allowed) return p->progress;
  return p->progress < 1 ? (1 / (1 - p->progress) - 1) / pager_resistance : 0;
}
