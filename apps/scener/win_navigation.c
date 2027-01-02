#include "scener.h"
#include <orion/user/draw.h>

#define NAV_SETTINGS_FILE "scener-navigation-v1"

static const char *const navigation_actions[] = { "None", "Orbit", "Pan", "Zoom", "Fly" };
/* Within each button group the modifier order is plain, Shift, Ctrl, both. */
static const uint8_t navigation_defaults[] = {
  NAV_ORBIT, NAV_PAN, NAV_ZOOM, NAV_ZOOM,
  NAV_FLY, NAV_FLY, NAV_FLY, NAV_FLY,
  NAV_ORBIT, NAV_PAN, NAV_ZOOM, NAV_ZOOM
};
static uint8_t navigation_bindings[sizeof navigation_defaults];
static bool navigation_customized;

int scener_navigation_binding(int gesture) {
  if ((unsigned)gesture >= ARRAY_LEN(navigation_defaults)) return NAV_NONE;
  return navigation_customized ? navigation_bindings[gesture] : navigation_defaults[gesture];
}

void scener_navigation_bindings_init(void) {
  size_t size = 0;
  navigation_customized = false;
  if (!axSettingsLoad(NAV_SETTINGS_FILE, navigation_bindings, sizeof navigation_bindings, &size) ||
      size != sizeof navigation_bindings) return;
  for (size_t i = 0; i < size; i++)
    if (navigation_bindings[i] > NAV_FLY) return;
  navigation_customized = true;
}

int scener_navigation_gesture(uint32_t msg, uint32_t mods) {
  int base;
  if (msg == evMiddleButtonDown) base = 0;
  else if (msg == evRightButtonDown) base = 4;
  else if (msg == evLeftButtonDown && (mods & AX_MOD_ALT)) base = 8;
  else return -1;
  return base + !!(mods & AX_MOD_SHIFT) + 2 * !!(mods & AX_MOD_CTRL);
}

void scener_binding_list(window_t *list, winproc_t proc, const char *title, int width) {
  list->proc = proc;
  reportview_column_t columns[] = {{"Action", width}, {title, 0}};
  send_message(list, RVM_SETVIEWMODE, RVM_VIEW_REPORT, NULL);
  send_message(list, RVM_SETEXTENDEDSTYLE, RVS_EX_ONECLICK, (void *)(uintptr_t)RVS_EX_ONECLICK);
  send_message(list, RVM_SETCOLUMNTITLESVISIBLE, 1, NULL);
  for (int i = 0; i < 2; i++) send_message(list, RVM_ADDCOLUMN, 0, &columns[i]);
}

typedef struct {
  uint8_t action;
  int8_t gesture;
} mouse_row_t;

typedef struct {
  /* Each action with no bindings still needs a selectable row. */
  mouse_row_t rows[ARRAY_LEN(navigation_defaults) + NAV_FLY];
  int count, recording, pending;
  bool adding;
} mouse_list_t;

static void mouse_row(window_t *list, int row, bool add) {
  static const char *const buttons[] = {"Middle", "Right", "Alt + Left"};
  mouse_list_t *state = list->userdata;
  mouse_row_t item = state->rows[row];
  int g = item.gesture;
  char text[48];
  if (state->recording == row) g = state->pending;
  if (g < 0) snprintf(text, sizeof text, "%s", state->recording == row ? "Drag now..." : "Unassigned");
  else snprintf(text, sizeof text, "%s%s%s drag", g & 2 ? "Ctrl + " : "", g & 1 ? "Shift + " : "", buttons[g / 4]);
  reportview_item_t data = { .text=navigation_actions[item.action], .color=get_sys_color(brTextNormal),
    .subitems={text}, .subitem_count=1 };
  send_message(list, add ? RVM_ADDITEM : RVM_SETITEMDATA, row, &data);
}

static void mouse_record(window_t *list, int row, bool adding) {
  mouse_list_t *state = list->userdata;
  int old = state->recording;
  state->recording = row;
  state->pending = -1;
  state->adding = adding;
  if (old >= 0) mouse_row(list, old, false);
  if (row >= 0) {
    set_focus(list);
    set_capture(list);
    mouse_row(list, row, false);
  } else if (g_ui_runtime.captured == list) set_capture(NULL);
  set_window_item_text(get_root_window(list), ID_VIEWPORT_NAVIGATION_MOUSE_HINT, "%s",
      row < 0 ? "Click a row or press Enter to change its gesture." :
      "Drag Middle, Right or Alt + Left. Esc cancels.");
}

static void mouse_rows(window_t *list, int action, int gesture) {
  mouse_list_t *state = list->userdata;
  int selected = 0;
  state->count = 0;
  send_message(list, RVM_CLEAR, 0, NULL);
  for (int a = NAV_ORBIT; a <= NAV_FLY; a++) {
    int first = state->count;
    for (int g = 0; g < (int)ARRAY_LEN(navigation_defaults); g++) {
      if (scener_navigation_binding(g) != a) continue;
      if (a == action && g == gesture) selected = state->count;
      state->rows[state->count++] = (mouse_row_t){a, g};
    }
    if (first == state->count) state->rows[state->count++] = (mouse_row_t){a, -1};
    if (a == action && gesture < 0) selected = first;
  }
  for (int i = 0; i < state->count; i++) mouse_row(list, i, true);
  send_message(list, RVM_SETSELECTION, selected, NULL);
}

static void mouse_assign(window_t *list, int row, int gesture, bool adding) {
  mouse_list_t *state = list->userdata;
  mouse_row_t item = state->rows[row];
  mouse_record(list, -1, false);
  if (!navigation_customized) memcpy(navigation_bindings, navigation_defaults, sizeof navigation_defaults);
  navigation_customized = true;
  if (!adding && item.gesture >= 0)
    navigation_bindings[item.gesture] = gesture < 0 ? NAV_NONE : navigation_bindings[gesture];
  if (gesture >= 0) navigation_bindings[gesture] = item.action;
  mouse_rows(list, item.action, gesture);
}

static result_t mouse_list_proc(window_t *list, uint32_t msg, uint32_t wp, void *lp) {
  mouse_list_t *state = list->userdata;
  if (msg == evDestroy) {
    free(state);
    list->userdata = NULL;
  } else if (state && state->recording >= 0) {
    int row = state->recording;
    if (msg == evPointerCancel || msg == evKillFocus || (msg == evKeyDown && wp == AX_KEY_ESCAPE)) {
      mouse_record(list, -1, false);
      if (msg != evKillFocus) return true;
    } else if (msg == evKeyDown || msg == evLeftButtonDoubleClick || msg == evMouseMove) {
      return true;
    } else if (msg == evLeftButtonDown || msg == evMiddleButtonDown || msg == evRightButtonDown) {
      if (state->pending >= 0) return true;
      int g = scener_navigation_gesture(msg, ui_get_mod_state());
      if (g < 0) {
        mouse_record(list, -1, false);
        return win_reportview(list, msg, wp, lp);
      }
      state->pending = g;
      mouse_row(list, row, false);
      int owner = scener_navigation_binding(g);
      bool swap = !state->adding && state->rows[row].gesture >= 0;
      const char *hint = !owner || owner == state->rows[row].action ? "Release to assign. Esc cancels." :
          swap ? "Release to swap with %s. Esc cancels." : "Release to take from %s. Esc cancels.";
      set_window_item_text(get_root_window(list), ID_VIEWPORT_NAVIGATION_MOUSE_HINT, hint, navigation_actions[owner]);
      return true;
    } else if (msg == evLeftButtonUp || msg == evMiddleButtonUp || msg == evRightButtonUp) {
      int g = state->pending;
      if (g >= 0 && msg == (g < 4 ? evMiddleButtonUp : g < 8 ? evRightButtonUp : evLeftButtonUp))
        mouse_assign(list, row, g, state->adding);
      return true;
    }
  }
  return win_reportview(list, msg, wp, lp);
}

result_t scener_navigation_proc(window_t *win, uint32_t msg, uint32_t wp, void *lp) {
  window_t *list = get_window_item(win, ID_VIEWPORT_NAVIGATION_BINDINGS);
  if (msg == evCreate) {
    scener_shortcut_event(win, msg, wp, lp);
    mouse_list_t *state = allocate_window_data(list, sizeof *state);
    state->recording = -1;
    scener_binding_list(list, mouse_list_proc, "Gesture", 125);
    mouse_rows(list, NAV_ORBIT, -1);
    mouse_record(list, -1, false);
    return true;
  }
  if (msg == evClose || (msg == evCommand && LOWORD(wp) == ID_VIEWPORT_NAVIGATION_CLOSE)) {
    end_dialog(win, 0);
    return true;
  }
  if (msg != evCommand) return false;
  if (scener_shortcut_event(win, msg, wp, lp)) return true;
  mouse_list_t *state = list->userdata;
  int id = LOWORD(wp), code = HIWORD(wp);
  if (id == ID_VIEWPORT_NAVIGATION_RESET && code == btnClicked) {
    mouse_record(list, -1, false);
    memcpy(navigation_bindings, navigation_defaults, sizeof navigation_defaults);
    navigation_customized = true;
    mouse_rows(list, NAV_ORBIT, -1);
    return true;
  }
  int row = lp == list ? id : send_message(list, RVM_GETSELECTION, 0, NULL);
  if (row < 0 || row >= state->count) return false;
  if (lp == list && code == RVN_DBLCLK) mouse_record(list, row, false);
  else if (id == ID_VIEWPORT_NAVIGATION_ADD_GESTURE && code == btnClicked) mouse_record(list, row, true);
  else if ((lp == list && code == RVN_DELETE) ||
           (id == ID_VIEWPORT_NAVIGATION_REMOVE_GESTURE && code == btnClicked))
    mouse_assign(list, row, -1, false);
  else return false;
  return true;
}

void scener_show_navigation(void) {
  uint8_t previous[sizeof navigation_bindings];
  memcpy(previous, navigation_customized ? navigation_bindings : navigation_defaults, sizeof previous);
  show_dialog_from_form_ex(&scener_viewport_navigation_form, "Viewport Navigation",
      g_app->chrome_win, WINDOW_DIALOG | WINDOW_NOTRAYBUTTON | WINDOW_NORESIZE,
      scener_navigation_proc, NULL);
  scener_apply_shortcuts();
  if (navigation_customized && memcmp(previous, navigation_bindings, sizeof previous) &&
      !axSettingsSave(NAV_SETTINGS_FILE, navigation_bindings, sizeof navigation_bindings))
    fprintf(stderr, "Scener could not save viewport bindings for the next session.\n");
}
