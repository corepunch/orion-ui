#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include <orion/user/user.h>
#include <orion/user/messages.h>
#include <orion/user/draw.h>
#include <orion/user/svg_icon_loader.h>
#include <orion/user/rect.h>
#include <orion/user/theme.h>
#include <orion/user/ui_style.h>
#include "commctl.h"

// Helper function (will be moved to ui/user/window.c later)
extern window_t *get_root_window(window_t *window);

// For BUTTON_AUTORADIO: clear all checked siblings then mark this one checked.
static void autoradio_select(window_t *win) {
  if (win->parent) {
    toolbar_state_t *tb = window_toolbar_state(win->parent);
    for (window_t *sib = win->parent->children; sib; sib = sib->next) {
      if (sib != win && (sib->flags & BUTTON_AUTORADIO) && sib->value) {
        sib->value = false;
        invalidate_window(sib);
      }
    }
    for (window_t *sib = tb ? tb->children : NULL; sib; sib = sib->next) {
      if (sib != win && (sib->flags & BUTTON_AUTORADIO) && sib->value) {
        sib->value = false;
        invalidate_window(sib);
      }
    }
  }
  win->value = true;
  invalidate_window(win);
}

// Optional per-button extras, allocated on first use.
typedef struct {
  char     icon[64];
  char     tooltip[96];
  uint8_t  ink;          // BUTTON_COMMANDLINK text role from color=; 0 = brTextNormal
} button_extras_t;

static button_extras_t *button_extras(window_t *win, bool create) {
  if (!win->userdata && create) win->userdata = calloc(1, sizeof(button_extras_t));
  return win->userdata;
}

#define BUTTON_ICON_GAP  6
#define BUTTON_TEXT_ICON 16   // an icon beside a caption is text-sized

// A button with both an icon and a caption shows the icon before the text.
static int button_icon_width(window_t *win) {
  button_extras_t *x = button_extras(win, false);
  return x && x->icon[0] && win->title[0] ? BUTTON_TEXT_ICON + BUTTON_ICON_GAP : 0;
}

static int button_square_size(window_t *win) {
  return ui_px(ui_selector(win, "Button"), "--button-square-size");
}

static int button_min_height(window_t *win) {
  return ui_px(ui_selector(win, "Button"), "--button-min-height");
}

static int command_link_height(const window_t *win) {
  return MAX(text_char_height(ui_selector(win, "Button")), ui_px(ui_selector(win, "CommandLink"), "--bullet-size")) + ui_px(ui_selector(win, "CommandLink"), "padding-top") * 2;
}

// Button control window procedure (text label buttons).
// The box a button's label is laid out in: its frame less the sheet's padding.
static irect16_t button_content(const window_t *win, irect16_t local) {
  const char *button = ui_selector(win, "Button");
  irect16_t r = rect_inset_xy(local, ui_px(button, "padding-left"), 0);
  return rect_trim_bottom(rect_trim_top(r, ui_px(button, "padding-top")), ui_px(button, "padding-bottom"));
}

result_t win_button(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evDestroy:
      free(win->userdata);
      win->userdata = NULL;
      return true;
    case evGetTooltipText: {
      button_extras_t *x = button_extras(win, false);
      if (!x || !x->tooltip[0] || !lparam) return false;
      snprintf(lparam, 256, "%s", x->tooltip);
      return true;
    }
    case btnSetIconName:
    case btnSetTooltip: {
      button_extras_t *x = button_extras(win, true);
      if (!x) {
        fprintf(stderr, "[button] extras allocation failed win=%u\n", win->id);
        fflush(stderr);
        return false;
      }
      if (msg == btnSetIconName) snprintf(x->icon, sizeof(x->icon), "%s", lparam ? (const char *)lparam : "");
      else snprintf(x->tooltip, sizeof(x->tooltip), "%s", lparam ? (const char *)lparam : "");
      invalidate_window(win);
      return true;
    }
    case evCreate:
      win->flags |= WINDOW_DRAWS_DISABLED;
      if (win->flags & BUTTON_COMMANDLINK) {
        const form_ctrl_def_t *cd = lparam && (uintptr_t)lparam > 0x1000 ? (const form_ctrl_def_t *)lparam : NULL;
        if (cd && cd->color_set && cd->color < brCount) {
          button_extras_t *x = button_extras(win, true);
          if (!x) {
            fprintf(stderr, "[button] extras allocation failed win=%u\n", win->id);
            fflush(stderr);
            return false;
          }
          x->ink = cd->color;
        }
        win->frame.h = command_link_height(win);
        if ((win->flags & LABEL_COLLAPSE_EMPTY) && !win->title[0]) win->frame = R(0, 0, 0, 0);
        return true;
      }
      win->frame.w = MAX(win->frame.w, text_strwidth(ui_selector(win, "Button"), win->title) + MAX(BUTTON_PADDING, (control_predefined_height(win->flags) + 1) / 2) * 2);
      control_apply_predefined_height(win, "button");
      win->frame.h = MAX(win->frame.h, button_min_height(win));
      return true;
    case evMeasure: {
      layout_measure_t *m = (layout_measure_t *)lparam;
      if (m && (win->flags & BUTTON_COMMANDLINK)) {
        m->desired_w = ui_px(ui_selector(win, "CommandLink"), "--bullet-size") + ui_px(ui_selector(win, "CommandLink"), "gap") + text_strwidth(ui_selector(win, "Button"), win->title);
        if (m->avail_w > 0) m->desired_w = MIN(m->desired_w, m->avail_w);   // long text ellipsizes
        m->desired_h = command_link_height(win);
      } else if (m && button_square_size(win) > 0) {
        m->desired_w = m->desired_h = button_square_size(win);
      } else if (m) {
        m->desired_w = MAX(win->frame.w, text_strwidth(ui_selector(win, "Button"), win->title) + MAX(BUTTON_PADDING, (control_predefined_height(win->flags) + 1) / 2) * 2 +
                                         button_icon_width(win));
        m->desired_h = MAX(control_predefined_height(win->flags), button_min_height(win));
      }
      return true;
    }
    case evArrange: {
      layout_arrange_t *a = (layout_arrange_t *)lparam;
      if ((win->flags & BUTTON_COMMANDLINK) || button_square_size(win) > 0 || button_min_height(win) > 0) return false;
      if (a) {
        control_arrange_predefined_height(win, a);
      }
      return true;
    }
    case evPaint: {
      ctrl_state_t state = CTRL_NORMAL;
      if (window_has_state(win, WINDOW_STATE_PRESSED)) state |= CTRL_PRESSED;
      if ((win->flags & BUTTON_PUSHLIKE) && win->value) state |= CTRL_SELECTED;
      if (window_has_state(win, WINDOW_STATE_HOVERED))  state |= CTRL_HOVER;
      if (window_is_disabled(win)) state |= CTRL_DISABLED;
      if (g_ui_runtime.focused == win)                  state |= CTRL_FOCUSED;
      if (win->flags & BUTTON_DEFAULT)                  state |= CTRL_DEFAULT;
      irect16_t local = {0, 0, win->frame.w, win->frame.h};
      button_extras_t *x = button_extras(win, false);
      if (win->flags & BUTTON_COMMANDLINK) {
        draw_command_link(local, win->title, state, get_sys_color(x && x->ink ? (sys_color_idx_t)x->ink : brTextNormal));
        return true;
      }
      theme_draw_in(win, THEME_PART_BUTTON, local, state);
      int icon_w = button_icon_width(win);
      if (x && x->icon[0]) {
        sysicon_resolved_t glyph;
        int size = MIN(icon_w ? BUTTON_TEXT_ICON : SYSICON_SIZE, MIN(local.w, local.h) - 4);
        if (size > 0 && sysicon_resolve_size(x->icon, size, &glyph)) {
          irect16_t at = rect_center(local, icon_w ? icon_w + text_strwidth(ui_selector(win, "Button"), win->title) : glyph.w, glyph.h);
          at.w = glyph.w;
          draw_sprite_region((int)glyph.tex, at, UV_RECT(glyph.u0, glyph.v0, glyph.u1, glyph.v1),
                             theme_foreground_in(win, THEME_PART_BUTTON, state), 0);
        }
        if (!icon_w) return true;
      }
      irect16_t content = button_content(win, local);
      irect16_t label = rect_center(content, text_strwidth(ui_selector(win, "Button"), win->title) + icon_w, text_char_height(ui_selector(win, "Button")));
      label = rect_trim_left(label, icon_w);
      theme_draw_button_label(win, label, win->title, state);
      return true;
    }
    case evMouseMove:
      track_mouse(win);
      if (!window_has_state(win, WINDOW_STATE_HOVERED)) {
        window_set_state(win, WINDOW_STATE_HOVERED, true);
        invalidate_window(win);
      }
      return false;
    case evMouseLeave:
      window_set_state(win, WINDOW_STATE_HOVERED, false);
      invalidate_window(win);
      return false;
    case evLeftButtonDown:
      window_set_state(win, WINDOW_STATE_PRESSED, true);
      invalidate_window(win);
      return true;
    case evLeftButtonUp:
      window_set_state(win, WINDOW_STATE_PRESSED, false);
      if (win->flags & BUTTON_AUTORADIO)
        autoradio_select(win);
      // Invalidate BEFORE sending the command: send_message may trigger
      // end_dialog → destroy_window(win), freeing 'win'. Reading win->parent
      // in get_root_window() on freed memory causes SIGSEGV on macOS.
      invalidate_window(win);
      send_message(get_root_window(win), evCommand, MAKEDWORD(win->id, btnClicked), win);
      return true;
    case evKeyDown:
      if (wparam == AX_KEY_ENTER || wparam == AX_KEY_SPACE) {
        window_set_state(win, WINDOW_STATE_PRESSED, true);
        invalidate_window(win);
        return true;
      }
      return false;
    case evKeyUp:
      if (wparam == AX_KEY_ENTER || wparam == AX_KEY_SPACE) {
        window_set_state(win, WINDOW_STATE_PRESSED, false);
        if (win->flags & BUTTON_AUTORADIO)
          autoradio_select(win);
        // Same ordering fix as evLeftButtonUp.
        invalidate_window(win);
        send_message(get_root_window(win), evCommand, MAKEDWORD(win->id, btnClicked), win);
        return true;
      } else {
        return false;
      }
    case btnSetCheck: {
      bool checked = (wparam == btnStateChecked);
      if ((win->flags & BUTTON_AUTORADIO) && checked)
        autoradio_select(win);
      else {
        win->value = checked;
        invalidate_window(win);
      }
      return true;
    }
    case btnGetCheck:
      return win->value ? btnStateChecked : btnStateUnchecked;
  }
  return false;
}

// -------------------------------------------------------------------------
// Toolbar button
// -------------------------------------------------------------------------

// Internal data owned by each toolbar button.
typedef struct {
  bitmap_strip_t strip;        // private copy of the strip descriptor (btnSetImage)
  int            index;        // which icon in the strip (btnSetImage)
  char           icon_name[64]; // SVG base name (btnSetIconName); takes priority over strip
} toolbar_button_data_t;

// Toolbar button window procedure.
// Renders an icon from a bitmap_strip_t at a given index.
// Set via btnSetImage: wparam = icon index; lparam = bitmap_strip_t*.
result_t win_toolbar_button(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evDestroy:
      if (win->userdata) {
        free(win->userdata);
        win->userdata = NULL;
      }
      return true;
    case evPaint: {
      ctrl_state_t state = CTRL_NORMAL;
      if (window_has_state(win, WINDOW_STATE_PRESSED)) state |= CTRL_PRESSED;
      if ((win->flags & BUTTON_PUSHLIKE) && win->value) state |= CTRL_SELECTED;
      if (window_has_state(win, WINDOW_STATE_HOVERED)) state |= CTRL_HOVER;
      if (window_is_disabled(win)) state |= CTRL_DISABLED;
      if (g_ui_runtime.focused == win) state |= CTRL_FOCUSED;
      irect16_t local = {0, 0, win->frame.w, win->frame.h};
      theme_draw_in(win, THEME_PART_TOOLBAR_BUTTON, local, state);
      int px = (state & CTRL_PRESSED) && !(state & CTRL_DISABLED) ? ui_px(ui_selector(win, "Button"), "--press-offset") : 0;
      toolbar_button_data_t *bd = (toolbar_button_data_t *)win->userdata;
      bool drew_icon = false;
      if (bd && bd->icon_name[0]) {
        sysicon_resolved_t res;
        if (sysicon_resolve(bd->icon_name, &res)) {
          irect16_t ic = rect_offset(rect_center(local, res.w, res.h), px, px);
          draw_sprite_region((int)res.tex, R(ic.x, ic.y, res.w, res.h),
                             UV_RECT(res.u0, res.v0, res.u1, res.v1), 0xFFFFFFFF, 0);
          drew_icon = true;
        }
      } else if (bd && bd->strip.cols > 0) {
        bitmap_strip_t *s = &bd->strip;
        int col = bd->index % s->cols;
        int row = bd->index / s->cols;
        float u0 = (float)(col * s->icon_w) / (float)s->sheet_w;
        float v0 = (float)(row * s->icon_h) / (float)s->sheet_h;
        float u1 = u0 + (float)s->icon_w / (float)s->sheet_w;
        float v1 = v0 + (float)s->icon_h / (float)s->sheet_h;
        irect16_t ic = rect_offset(rect_center(local, s->icon_w, s->icon_h), px, px);
        draw_sprite_region((int)s->tex, R(ic.x, ic.y, s->icon_w, s->icon_h),
                           UV_RECT(u0, v0, u1, v1), 0xFFFFFFFF, 0);
        drew_icon = true;
      }
      if (!drew_icon) {
        // Fallback: draw text label when no image has been set.
        theme_draw_button_label(win, button_content(win, local), win->title, state);
      }
      return true;
    }
    case evLeftButtonDown:
      window_set_state(win, WINDOW_STATE_PRESSED, true);
      invalidate_window(win);
      return true;
    case evLeftButtonUp:
      window_set_state(win, WINDOW_STATE_PRESSED, false);
      if (win->flags & BUTTON_AUTORADIO)
        autoradio_select(win);
      // Invalidate BEFORE sending the command: send_message may trigger
      // end_dialog → destroy_window(win), freeing 'win'. Reading win->parent
      // in get_root_window() on freed memory causes SIGSEGV on macOS.
      invalidate_window(win);
      send_message(win->parent ? win->parent : win, evCommand, MAKEDWORD(win->id, btnClicked), win);
      return true;
    case evKeyDown:
      if (wparam == AX_KEY_ENTER || wparam == AX_KEY_SPACE) {
        window_set_state(win, WINDOW_STATE_PRESSED, true);
        invalidate_window(win);
        return true;
      }
      return false;
    case evKeyUp:
      if (wparam == AX_KEY_ENTER || wparam == AX_KEY_SPACE) {
        window_set_state(win, WINDOW_STATE_PRESSED, false);
        if (win->flags & BUTTON_AUTORADIO)
          autoradio_select(win);
        // Same ordering fix as evLeftButtonUp.
        invalidate_window(win);
        send_message(win->parent ? win->parent : win, evCommand, MAKEDWORD(win->id, btnClicked), win);
        return true;
      }
      return false;
    case evMouseMove:
      track_mouse(win);
      if (!window_has_state(win, WINDOW_STATE_HOVERED)) {
        window_set_state(win, WINDOW_STATE_HOVERED, true);
        invalidate_window(win);
      }
      return false;
    case evMouseLeave:
      window_set_state(win, WINDOW_STATE_HOVERED, false);
      invalidate_window(win);
      return false;
    case btnSetCheck: {
      bool checked = (wparam == btnStateChecked);
      if ((win->flags & BUTTON_AUTORADIO) && checked)
        autoradio_select(win);
      else {
        win->value = checked;
        invalidate_window(win);
      }
      return true;
    }
    case btnGetCheck:
      return win->value ? btnStateChecked : btnStateUnchecked;
    case btnSetImage: {
      if (lparam) {
        bitmap_strip_t *src = (bitmap_strip_t *)lparam;
        toolbar_button_data_t *bd = calloc(1, sizeof(toolbar_button_data_t));
        if (!bd) return false;
        memcpy(&bd->strip, src, sizeof(bitmap_strip_t));
        bd->index = (int)(uint32_t)wparam;
        if (win->userdata) free(win->userdata);
        win->userdata = bd;
      } else {
        if (win->userdata) free(win->userdata);
        win->userdata = NULL;
      }
      invalidate_window(win);
      return true;
    }
    case btnSetIconName: {
      const char *name = (const char *)lparam;
      toolbar_button_data_t *bd = (toolbar_button_data_t *)win->userdata;
      if (!bd) {
        bd = calloc(1, sizeof(toolbar_button_data_t));
        if (!bd) return false;
        win->userdata = bd;
      }
      if (name && name[0])
        strncpy(bd->icon_name, name, sizeof(bd->icon_name) - 1);
      else
        bd->icon_name[0] = '\0';
      invalidate_window(win);
      return true;
    }
  }
  return false;
}

result_t win_space(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)wparam;
  switch (msg) {
    case evCreate:
      return true;
    case evMeasure: {
      layout_measure_t *m = (layout_measure_t *)lparam;
      if (m) {
        // A flexible spacer is a spring: no intrinsic size (1 px; measure treats 0 as "use the frame"),
        // it takes what the container leaves. Measuring its previous arranged frame would feed the
        // layout back into itself.
        bool spring = (win->flags & WINDOW_FLEXSPACE) != 0;
        m->desired_w = spring ? 1 : MAX(0, win->frame.w);
        m->desired_h = spring ? 1 : MAX(0, win->frame.h);
      }
      return true;
    }
    case evArrange: {
      layout_arrange_t *a = (layout_arrange_t *)lparam;
      if (a) {
        win->frame = a->rect;
      }
      return true;
    }
    case evDestroy:
      return true;
    default:
      return false;
  }
}

void ui_press_init(ui_press_t *press) {
  *press = (ui_press_t){0};
  ui_anim_set(&press->scale, 1);
}

static void button_motion_press(window_t *win, ui_press_t *press, const char *style) {
  float pressed = ui_number(style, "--press-scale");
  window_set_state(win, WINDOW_STATE_PRESSED, true);
  press->release_pending = press->click_pending = false;
  ui_anim_retarget(&press->scale, pressed > 0 ? pressed : 1, UI_CURVE_PRESS);
  request_animate(win);
}

static void button_motion_release(window_t *win, ui_press_t *press, bool click) {
  window_set_state(win, WINDOW_STATE_PRESSED, false);
  press->click_pending = click;
  press->release_pending = press->scale.running;
  if (!press->release_pending) ui_anim_retarget(&press->scale, 1, UI_CURVE_RELEASE);
  request_animate(win);
}

// Scales the cached button about its centre; at rest the visual is the identity again.
static void button_motion_scale(window_t *win, float scale) {
  float w = win->frame.w, h = win->frame.h;
  window_visual_t visual = {{w * (1 - scale) / 2, h * (1 - scale) / 2, w * scale, h * scale}, {0, 0, w, h}, 1};
  window_set_visual(win, scale == 1 ? NULL : &visual);
  invalidate_window(win);
}

static void button_motion_animate(window_t *win, ui_press_t *press) {
  bool rising = press->scale.to == 1;
  float scale = ui_anim_step(&press->scale);
  if (!press->scale.running && press->release_pending) {
    press->release_pending = false;
    ui_anim_retarget(&press->scale, 1, UI_CURVE_RELEASE);
  }
  button_motion_scale(win, scale);
  if (press->scale.running) request_animate(win);
  if (press->click_pending && rising && (scale >= .995f || !press->scale.running)) {
    press->click_pending = false;
    send_message(get_root_window(win), evCommand, MAKEDWORD(win->id, btnClicked), win);
  }
}

result_t button_press_event(window_t *win, ui_press_t *press, const char *style, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evAnimate:
      button_motion_animate(win, press);
      return true;
    case evLeftButtonDown:
      button_motion_press(win, press, style);
      return true;
    case evLeftButtonUp:
      // A cancelled press arrives outside the button and springs back without a click.
      button_motion_release(win, press, rect_contains_point(get_client_rect(win),
                                                    (ipoint16_t){(int16_t)LOWORD(wparam), (int16_t)HIWORD(wparam)}));
      return true;
    case evKeyDown:
      if (wparam != AX_KEY_ENTER && wparam != AX_KEY_SPACE) return win_button(win, msg, wparam, lparam);
      button_motion_press(win, press, style);
      return true;
    case evKeyUp:
      if (wparam != AX_KEY_ENTER && wparam != AX_KEY_SPACE) return win_button(win, msg, wparam, lparam);
      button_motion_release(win, press, true);
      return true;
    default:
      return win_button(win, msg, wparam, lparam);
  }
}
