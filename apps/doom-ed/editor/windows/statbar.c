#include <mapview/map.h>
#include <mapview/sprites.h>

result_t win_statbar(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  const char *bar = find_lump_num("H2BAR") >= 0 ? "H2BAR" : "STBAR";
  if (msg == evCreate && find_lump_num(bar) >= 0) load_sprite(bar);
  if (msg == evPaint) {
    sprite_t *sprite = find_sprite(bar);
    if (sprite) draw_sprite(bar, 0, VGA_HEGHT - sprite->height, 1, 1);
  }
  return false;
}
