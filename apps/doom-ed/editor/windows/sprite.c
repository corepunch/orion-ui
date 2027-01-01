#include <string.h>
#include <stdio.h>
#include <math.h>

#include <orion/user/user.h>
#include <orion/user/messages.h>
#include <orion/user/draw.h>

#include <mapview/sprites.h>
#include <mapview/map.h>

// External functions from game code
extern sprite_t *find_sprite(const char *name);
extern mapside_texture_t const *get_flat_texture(const char *name);
extern mapside_texture_t const *get_texture(const char *name);

// Helper function to fit sprite in target rect
irect16_t fit_sprite(sprite_t const *spr, irect16_t const *target) {
  float scale = fminf(1, fminf(((float)target->w) / spr->width,
                               ((float)target->h) / spr->height));
  return (irect16_t) {
    target->x+(target->w-spr->width*scale)/2,
    target->y+(target->h-spr->height*scale)/2,
    spr->width * scale,
    spr->height * scale
  };
}

// Sprite control window procedure
result_t win_sprite(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  sprite_t *spr;
  mapside_texture_t const *tex;
  switch (msg) {
    case evPaint: {
      irect16_t client = get_client_rect(win);
      fill_rect(g_ui_runtime.focused == win ? get_sys_color(brSelectionTop) : get_sys_color(brControlBg), R(client.x-2, client.y-2, client.w+4, client.h+4));
      draw_button(client, 1, 1, true);
      if (!*win->title) return false;
      if ((spr = find_sprite(win->title))) {
        irect16_t r = fit_sprite(spr, &client);
        draw_rect(sprite_texture(spr), r);
      } else if ((tex = get_flat_texture(win->title))||(tex = get_texture(win->title))) {
        float scale = fminf(1, fminf(((float)client.w) / tex->width,
                                     ((float)client.h) / tex->height));
        draw_rect(tex->texture, R(client.x+(client.w-tex->width*scale)/2,
                  client.y+(client.h-tex->height*scale)/2,
                  tex->width * scale,
                  tex->height * scale));
      }
      return true;
    }
    case evLeftButtonUp:
      send_message(win->parent, evCommand, MAKEDWORD(win->id, btnClicked), NULL);
      return true;
  }
  return false;
}
