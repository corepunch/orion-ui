#include "scener.h"
#include <orion/user/draw.h>

#define KEY_SETTINGS_FILE "scener-shortcuts-v1"
enum { COMMANDS = scener_default_accel_count, ROWS = COMMANDS + FLY_COUNT };
typedef struct { uint8_t key, flags; } shortcut_t;
static shortcut_t shortcuts[ROWS];
static bool shortcuts_changed;
static const uint8_t fly_defaults[] = { 'W', 'S', 'A', 'D', 'E', 'Q', AX_KEY_SHIFT };
static const char *const fly_names[] = {
  "Fly forward", "Fly backward", "Fly left", "Fly right", "Fly up", "Fly down", "Fly faster"
};
static bool shortcut_key(unsigned key) {
  return (key >= AX_KEY_SPACE && key <= AX_KEY_BACKSLASH) || key == ']' || key == '`' ||
         (key >= AX_KEY_F1 && key <= AX_KEY_F12) ||
         (key >= AX_KEY_UPARROW && key <= AX_KEY_RIGHTARROW) ||
         (key >= AX_KEY_INS && key <= AX_KEY_END) ||
         key == AX_KEY_TAB || key == AX_KEY_ENTER || key == AX_KEY_BACKSPACE;
}

static bool speed_key(unsigned key) {
  return key == AX_KEY_SHIFT || key == AX_KEY_CTRL || key == AX_KEY_ALT;
}

static void reset_shortcuts(void) {
  for (int i = 0; i < COMMANDS; i++)
    shortcuts[i] = (shortcut_t){scener_default_accels[i].key, scener_default_accels[i].fVirt};
  for (int i = 0; i < FLY_COUNT; i++)
    shortcuts[COMMANDS + i] = (shortcut_t){fly_defaults[i], FVIRTKEY};
}

uint16_t scener_fly_key(int action) {
  return shortcuts[COMMANDS + action].key ? shortcuts[COMMANDS + action].key : fly_defaults[action];
}

static int conflict(int row, shortcut_t value) {
  for (int i = row < COMMANDS ? 0 : COMMANDS; i < (row < COMMANDS ? COMMANDS : ROWS); i++)
    if (i != row && shortcuts[i].key == value.key && shortcuts[i].flags == value.flags) return i;
  return -1;
}

static void load_shortcuts(void) {
  size_t size;
  if (axSettingsLoad(KEY_SETTINGS_FILE, shortcuts, sizeof shortcuts, &size) && size == sizeof shortcuts) {
    for (int i = 0; i < ROWS; i++) {
      shortcut_t s = shortcuts[i];
      if (!(i == COMMANDS + FLY_FAST ? speed_key(s.key) : shortcut_key(s.key)) ||
          (s.flags & ~(SCENER_ACCEL_SHIFT | FCONTROL | FALT)) != FVIRTKEY ||
          (i >= COMMANDS && s.flags != FVIRTKEY) || conflict(i, s) >= 0) {
        reset_shortcuts();
        return;
      }
    }
  } else reset_shortcuts();
}

bool scener_install_shortcuts(void) {
  if (!shortcuts[0].key) load_shortcuts();
  accel_t all[COMMANDS], navigation[COMMANDS];
  int count = 0;
  for (int i = 0; i < COMMANDS; i++) {
    all[i] = (accel_t){ shortcuts[i].flags, shortcuts[i].key, scener_default_accels[i].cmd };
    /* Keep unmodified movement and the speed modifier free during fly mode. */
    if (!(scener_default_accels[i].fVirt & FCONTROL)) continue;
    uint32_t mods = accel_modifiers(&all[i]);
    uint32_t fast = scener_fly_key(FLY_FAST) == AX_KEY_SHIFT ? AX_MOD_SHIFT :
                    scener_fly_key(FLY_FAST) == AX_KEY_ALT ? AX_MOD_ALT : AX_MOD_CTRL;
    if (mods && mods != fast) navigation[count++] = all[i];
  }
  accel_table_t *normal = load_accelerators(all, COMMANDS);
  accel_table_t *drag = count ? load_accelerators(navigation, count) : NULL;
  if (!normal || (count && !drag)) {
    free_accelerators(normal);
    free_accelerators(drag);
    return false;
  }
  if (g_app->menubar_win)
    send_message(g_app->menubar_win, kMenuBarMessageSetAccelerators, 0, normal);
  free_accelerators(g_app->accel);
  free_accelerators(g_app->navigation_accel);
  g_app->accel = normal;
  g_app->navigation_accel = drag;
  return true;
}

static void action_name(int row, char *out, size_t size) {
  if (row >= COMMANDS) {
    snprintf(out, size, "%s", fly_names[row - COMMANDS]);
    return;
  }
  for (int m = 0; m < kNumMenus; m++)
    for (int j = 0; j < kMenus[m].item_count; j++) {
      const menu_item_t *item = &kMenus[m].items[j];
      if (item->id != scener_default_accels[row].cmd) continue;
      snprintf(out, size, "%.*s", (int)strcspn(item->label, "\t"), item->label);
      return;
    }
  out[0] = 0;
}

typedef struct {
  int recording;
} shortcut_list_t;

static void shortcut_row(window_t *list, int row, bool add) {
  shortcut_list_t *state = list->userdata;
  char name[64], text[48];
  action_name(row, name, sizeof name);
  accel_t a = { shortcuts[row].flags, shortcuts[row].key, 0 };
  accel_format(&a, text, sizeof text);
  reportview_item_t item = { .text=name, .color=get_sys_color(brTextNormal),
    .subitems={state->recording == row ? "Press keys..." : text}, .subitem_count=1 };
  send_message(list, add ? RVM_ADDITEM : RVM_SETITEMDATA, row, &item);
}

static void record_row(window_t *list, int row) {
  shortcut_list_t *state = list->userdata;
  int previous = state->recording;
  state->recording = row;
  if (previous >= 0 && previous != row) shortcut_row(list, previous, false);
  if (row >= 0) shortcut_row(list, row, false);
  const char *hint = "Click an action or press Enter to change its shortcut.";
  if (row == COMMANDS + FLY_FAST) hint = "Press Shift, Control or Alt. Esc cancels.";
  else if (row >= COMMANDS) hint = "Press one movement key. Esc cancels.";
  else if (row >= 0) hint = "Press a key combination. Esc cancels.";
  set_window_item_text(get_root_window(list), ID_VIEWPORT_NAVIGATION_HINT, "%s", hint);
}

static void capture_shortcut(window_t *list, int row, unsigned key, uint32_t mods) {
  window_t *dialog = get_root_window(list);
  shortcut_t value = { key, FVIRTKEY };
  if (key == AX_KEY_ESCAPE) {
    record_row(list, -1);
    return;
  }
  if (row == COMMANDS + FLY_FAST) {
    if (!speed_key(key)) return;
  } else {
    if (speed_key(key)) return;
    if (!shortcut_key(key)) {
      set_window_item_text(dialog, ID_VIEWPORT_NAVIGATION_HINT, "Unsupported key. Try another or press Esc.");
      return;
    }
    if (row >= COMMANDS && (mods & (AX_MOD_SHIFT | AX_MOD_CTRL | AX_MOD_ALT | AX_MOD_CMD))) {
      set_window_item_text(dialog, ID_VIEWPORT_NAVIGATION_HINT, "Use a movement key without modifiers.");
      return;
    }
    if (mods & AX_MOD_SHIFT) value.flags |= SCENER_ACCEL_SHIFT;
    if (mods & AX_MOD_ALT) value.flags |= FALT;
#ifdef __APPLE__
    if (mods & AX_MOD_CTRL) {
      set_window_item_text(dialog, ID_VIEWPORT_NAVIGATION_HINT, "Use Command instead of Control on Mac.");
      return;
    }
    if (mods & AX_MOD_CMD) value.flags |= FCONTROL;
#else
    if (mods & AX_MOD_CMD) return;
    if (mods & AX_MOD_CTRL) value.flags |= FCONTROL;
#endif
  }
  int other = conflict(row, value);
  if (other >= 0) {
    char name[64];
    action_name(other, name, sizeof name);
    set_window_item_text(dialog, ID_VIEWPORT_NAVIGATION_HINT, "Already assigned to %s. Try again.", name);
    return;
  }
  shortcuts[row] = value;
  shortcuts_changed = true;
  record_row(list, -1);
}

/* Subclass the report control only while this dialog exists. It owns hit testing,
   scrolling and selection. Its activation notification starts key capture. */
static result_t shortcut_list_proc(window_t *list, uint32_t msg, uint32_t wp, void *lp) {
  shortcut_list_t *state = list->userdata;
  if (msg == evDestroy) {
    free(state);
    list->userdata = NULL;
  } else if (state && state->recording >= 0) {
    switch (msg) {
      case evKillFocus:
      case evLeftButtonDown:
        record_row(list, -1);
        break;
      case evTextInput:
        return true;
      case evModifiersChanged:
        if (state->recording == COMMANDS + FLY_FAST) {
          unsigned key = wp == AX_MOD_SHIFT ? AX_KEY_SHIFT : wp == AX_MOD_CTRL ? AX_KEY_CTRL :
                         wp == AX_MOD_ALT ? AX_KEY_ALT : 0;
          if (key) capture_shortcut(list, state->recording, key, wp);
        }
        return true;
      case evKeyDown:
        capture_shortcut(list, state->recording, wp, ui_get_mod_state());
        return true;
    }
  }
  return win_reportview(list, msg, wp, lp);
}

bool scener_shortcut_event(window_t *win, uint32_t msg, uint32_t wp, void *lp) {
  window_t *list = get_window_item(win, ID_VIEWPORT_NAVIGATION_SHORTCUTS);
  if (msg == evCreate) {
    if (!shortcuts[0].key) reset_shortcuts();
    shortcut_list_t *state = allocate_window_data(list, sizeof *state);
    state->recording = -1;
    scener_binding_list(list, shortcut_list_proc, "Shortcut", 215);
    for (int i = 0; i < ROWS; i++) shortcut_row(list, i, true);
    send_message(list, RVM_SETSELECTION, 0, NULL);
    record_row(list, -1);
    return true;
  }
  if (lp == list && HIWORD(wp) == RVN_DBLCLK && LOWORD(wp) < ROWS) {
    set_focus(list);
    record_row(list, LOWORD(wp));
    return true;
  }
  if (LOWORD(wp) == ID_VIEWPORT_NAVIGATION_RESET && HIWORD(wp) == btnClicked) {
    record_row(list, -1);
    reset_shortcuts();
    shortcuts_changed = true;
    for (int i = 0; i < ROWS; i++) shortcut_row(list, i, false);
  }
  return false;
}

void scener_apply_shortcuts(void) {
  if (!shortcuts_changed) return;
  if (!scener_install_shortcuts() || !axSettingsSave(KEY_SETTINGS_FILE, shortcuts, sizeof shortcuts))
    fprintf(stderr, "Scener could not apply or save keyboard shortcuts.\n");
  else shortcuts_changed = false;
}
