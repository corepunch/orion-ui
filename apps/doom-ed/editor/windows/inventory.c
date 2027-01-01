#ifdef DOOM_ED_LUA
#include <editor/resident.h>
#include <mapview/gl_compat.h>
#include <orion/user/draw.h>

enum { CELL = 62, GAP = 5, ACTION = 138 };
static GLuint icons[2];

// 16 x 16 pixel art, uploaded once for both the empty and occupied states.
static const char food[2][16][17] = {
  {
    "        #   ##",
    "       #b##gg#",
    "       #b#GG#",
    "    ### b###",
    "  ##rrr##rrr##",
    " #rppprrrrroor#",
    " #pwwprrroooor#",
    "#rpwprrrooooor#",
    "#rpprooooooood#",
    "#rrooooooooddd#",
    " #roooooooddd#",
    " #roooooodddd#",
    "  #ooodddddd#",
    "  #ddddd#ddd#",
    "   ##### ###",
    ""
  },
  {
    "       w   w",
    "      w   w",
    "       w   w",
    "      ######",
    "   ###yyYyyy###",
    "  #yYyybYybYyyY#",
    " #yYybbYybbYyYy#",
    "#YyyyYyyYyyyYya#",
    "#aYYyYyYyYYYaa#",
    "#baaaaaaaaaaab#",
    "#ydrrdodrrdodby#",
    " #yYyyyyyyyYya#",
    " #baaaaaaaaaab#",
    "  ##bbbbbbbb##",
    "    ########",
    ""
  }
};

static GLuint food_icon(int slot) {
  if (icons[slot]) return icons[slot];
  const char *keys = "#bgGrpwodyYa";
  static const uint32_t palette[] = {
    0x271724, 0x824020, 0xa2df42, 0x499135, 0xff4d32, 0xff9281,
    0xffefc6, 0xe22528, 0x981532, 0xffbe55, 0xffe590, 0xd17a31
  };
  uint8_t rgba[16][16][4] = {0};
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 16 && food[slot][y][x]; x++) {
      const char *key = strchr(keys, food[slot][y][x]);
      if (!key) continue;
      uint32_t c = palette[key - keys];
      uint8_t *pixel = rgba[y][x];
      pixel[0] = c >> 16;
      pixel[1] = c >> 8;
      pixel[2] = c;
      pixel[3] = 255;
    }
  }
  R_GpuGenTextures(1, &icons[slot]);
  R_GpuBindTexture(GL_TEXTURE_2D, icons[slot]);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  R_GpuTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  return icons[slot];
}

void cleanup_inventory(void) {
  R_GpuDeleteTextures(2, icons);
  icons[0] = icons[1] = 0;
}

static irect16_t part(irect16_t client, int i) {
  int width = 2 * (CELL + GAP) + ACTION;
  return R((client.w - width) / 2 + i * (CELL + GAP), client.h - CELL - 14,
           i == 2 ? ACTION : CELL, CELL);
}

bool inventory_click(game_t *game, irect16_t client, int x, int y) {
  for (int i = 0; i < 3; i++) {
    if (!rect_contains_point(part(client, i), (ipoint16_t){x, y})) continue;
    if (i == 2) use_inventory_item(game);
    else {
      game->inventory.selected = i;
      game->notice[0] = 0;
    }
    return true;
  }
  return false;
}

void draw_inventory(game_t *game, irect16_t client) {
  const inventory_t *bag = &game->inventory;
  uint32_t gold = 0xff65ccff, ink = 0xff181617, white = 0xffefefef;
  for (int i = 0; i < 2; i++) {
    irect16_t r = part(client, i);
    bool selected = bag->selected == i;
    unsigned count = i ? bag->pies : bag->apples;
    fill_rect(selected ? gold : 0xff797576, r);
    fill_rect(ink, rect_inset(r, selected ? 3 : 1));
    fill_rect(selected ? 0xff383c49 : 0xff302e30, rect_inset(r, 5));
    draw_rect_ex(food_icon(i), R(r.x + 7, r.y + 7, 48, 48), 0, count ? 1.f : .22f);
    draw_text("Text", i ? "2" : "1", r.x + 6, r.y + 4, selected ? gold : white);
    if (count) {
      char n[8];
      snprintf(n, sizeof(n), "%u", count);
      int w = text_strwidth("Text", n);
      fill_rect(ink, R(r.x + CELL - w - 12, r.y + CELL - 22, w + 8, 18));
      draw_text("Text", n, r.x + CELL - w - 8, r.y + CELL - 21, white);
    }
  }
  irect16_t action = part(client, 2);
  fill_rect(ink, action);
  fill_rect(0xff302e30, rect_inset(action, 2));
  draw_text("Text", bag->selected ? "Пирог" : "Яблоко", action.x + 10, action.y + 5, white);
  char level[8];
  snprintf(level, sizeof(level), "%u/10", (unsigned)bag->fullness);
  draw_text("Text", level, action.x + ACTION - 10 - text_strwidth("Text", level), action.y + 5, gold);
  bool available = bag->selected ? bag->pies : bag->apples;
  draw_text("Text", available ? "F   Съесть" : "Нет в рюкзаке", action.x + 10, action.y + 23,
            available ? gold : 0xffb5b5b5);
  for (int i = 0; i < 10; i++)
    fill_rect(i < bag->fullness ? gold : 0xff585556, R(action.x + 10 + i * 12, action.y + 46, 10, 7));
  if (game->notice[0] && (int32_t)(game->notice_until - (uint32_t)axGetMilliseconds()) <= 0)
    game->notice[0] = 0;
  if (game->notice[0]) {
    int w = text_strwidth("Text", game->notice);
    fill_rect(ink, R((client.w - w) / 2 - 10, action.y - 69, w + 20, 26));
    draw_text("Text", game->notice, (client.w - w) / 2, action.y - 64, gold);
  }
}
#endif
