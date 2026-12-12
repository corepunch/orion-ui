#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include <orion/ui.h>
#include <orion/user/user.h>
#include <orion/user/messages.h>
#include <orion/user/draw.h>
#include <orion/user/theme.h>
#include <orion/user/toolbar.h>
#include "commctl_internal.h"

// Forward declare list control procedure  
extern result_t win_list(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
extern result_t win_button(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

// Helper functions (will be moved to ui/user/window.c later)
extern window_t *get_root_window(window_t *window);
extern int titlebar_height(window_t const *win);
extern void show_window(window_t *win, bool visible);

// Open the dropdown list popup for 'win' (combobox).
static void open_dropdown(window_t *win) {
  if (!win)
    return;

  combobox_state_t *state = (combobox_state_t *)win->userdata;
  if (!state || !state->texts || win->cursor_pos == 0)
    return;

  // Determine the screen-absolute position of the combobox label.
  // Toolbar children have toolbar-band-relative frame.x/y; regular body
  // children have root-client-relative frames.
  int abs_x, abs_y;
  bool is_toolbar_child = false;
  if (win->parent) {
    toolbar_state_t *tb = window_toolbar_state(win->parent);
    for (window_t *tc = tb ? tb->children : NULL; tc; tc = tc->next) {
      if (tc == win) { is_toolbar_child = true; break; }
    }
  }
  if (is_toolbar_child) {
    window_t *parent = win->parent;
    int parent_title_h = toolbar_content_offset(parent);
    abs_x = window_screen_x(parent) + win->frame.x;
    abs_y = window_screen_y(parent) + parent_title_h + win->frame.y;
  } else {
    // Walk parent chain to compute absolute screen position
    abs_x = win->frame.x;
    abs_y = win->frame.y;
    
    for (window_t *p = win->parent; p; p = p->parent) {
      int title_h = titlebar_height(p);
      abs_x += p->frame.x;
      abs_y += p->frame.y + title_h;
    }
  }
  int visible_items = MIN((int)win->cursor_pos, COMBOBOX_DROPDOWN_MAX_VISIBLE);
  result_t sel = send_message(win, cbGetCurrentSelection, 0, NULL);
  int selected = sel == (result_t)kComboBoxError ? 0 : (int)sel;
  int width = win->frame.w;
  int screen_w = ui_get_system_metrics(kSystemMetricScreenWidth);
  int screen_h = ui_get_system_metrics(kSystemMetricScreenHeight);
  int height = visible_items * POPUP_ITEM_HEIGHT + MENU_START_Y * 2;
  if (screen_h > 0) height = MIN(height, screen_h);
  if (screen_w > 0) width = MIN(width, screen_w);
  int scroll = MAX(0, selected - visible_items + 1) * POPUP_ITEM_HEIGHT;
  int font_h = text_char_height(ui_selector(win, "ComboBox"));
  int label_y = abs_y + (win->frame.h - font_h) / 2 - (POPUP_ITEM_HEIGHT - font_h) / 2;
  int popup_y = label_y - MENU_START_Y - selected * POPUP_ITEM_HEIGHT + scroll;
  irect16_t rect = {abs_x, popup_y, width, height};
  if (screen_w > 0) rect.x = MAX(0, MIN(rect.x, screen_w - width));
  if (screen_h > 0) rect.y = MAX(0, MIN(rect.y, screen_h - height));
  scroll = MAX(0, MIN(rect.y + MENU_START_Y + selected * POPUP_ITEM_HEIGHT - label_y,
                     MENU_START_Y * 2 + (int)win->cursor_pos * POPUP_ITEM_HEIGHT - height));
  window_t *list = create_window("", WINDOW_NOTITLE|WINDOW_NORESIZE|WINDOW_VSCROLL|WINDOW_ALWAYSONTOP|WINDOW_NOTRAYBUTTON, &rect, NULL, win_list, win->hinstance, NULL);
  if (!list)
    return;
  list->userdata = win;

  list->vscroll.pos = scroll;
  send_message(list, lstSetItem, (uint32_t)selected, NULL);
  // c. Popup open: the popup steals mouse events, so the combobox button will
  // not receive evMouseLeave naturally.  Clear the hover flag before the popup
  // becomes visible so the button does not stay highlighted while the list is open.
  if (g_ui_runtime.tracked == win) {
    track_mouse(NULL);  /* sends evMouseLeave → clears WINDOW_STATE_HOVERED */
  } else if (window_has_state(win, WINDOW_STATE_HOVERED)) {
    window_set_state(win, WINDOW_STATE_HOVERED, false);
    invalidate_window(win);
  }
  show_window(list, true);
  set_capture(list);
  set_focus(list);
}

// Helper: Populate combobox from database using combobox_params_t
static void cb_populate_from_database(window_t *win, const combobox_params_t *params,
                                      const char *master_value, int retained_value) {
  if (!params || !params->display_field || !params->value_field) {
    return;
  }
  
  // If db is NULL, try to get it from window (set via evSetDatabase)
  database_t *db = params->db;
  if (!db) {
    // Database pointer not set - will need to be set via message later
    return;
  }
  
  // Fetch all records from source table
  result_node_t *results = (result_node_t *)send_db_message(db, dbFetch,
    MAKEDWORD(params->table_id, 0), (void *)0);
  
  if (!results) {
    return;
  }
  
  combobox_state_t *state = (combobox_state_t *)win->userdata;
  if (!state) {
    free_result_list(results);
    return;
  }
  
  // Allocate values array if not already allocated
  if (!state->values) {
    state->values = calloc(MAX_COMBOBOX_STRINGS, sizeof(int));
    if (!state->values) {
      fprintf(stderr, "[combobox] unable to allocate values win=%u\n", win->id); fflush(stderr);
      free_result_list(results);
      return;
    }
  }
  
  // Add each record to combobox
  char display_buf[256];
  int count = 0;
  for (result_node_t *node = results; node && count < MAX_COMBOBOX_STRINGS; node = node->next) {
    display_buf[0] = '\0';
    
    // Extract display field text using DDX-style field interrogation
    // CRITICAL: dbFetch stores pointers in node->data (db_author_t **), not structs.
    // Example: *(db_author_t **)node->data = &ctx->authors[i];
    // So we must dereference to get the actual record pointer.
    void *record = *(void **)node->data;
    bool success = db_get_field_text(db, params->table_id, record,
                                     params->display_field,
                                     display_buf, sizeof(display_buf));
    
    if (success && display_buf[0] != '\0') {
      char value_buf[64] = {0};
      db_get_field_text(db, params->table_id, record, params->value_field, value_buf, sizeof(value_buf));
      int value = atoi(value_buf);
      bool static_filter = params->filter_value && params->filter_value[0] &&
        (!params->master_id || master_value);
      if (params->filter_field && params->filter_field[0] && (master_value || static_filter) &&
          (!retained_value || value != retained_value)) {
        char filter_buf[64] = {0};
        if (!db_get_field_text(db, params->table_id, record,
                               params->filter_field,
                               filter_buf, sizeof(filter_buf)) ||
            ((!master_value || !master_value[0] || strcmp(filter_buf, master_value)) &&
             (!static_filter || strcmp(filter_buf, params->filter_value))))
          continue;
      }
      send_message(win, cbAddString, 0, display_buf);
      state->values[count] = value;
      count++;
    }
  }
  
  free_result_list(results);
}

static int cb_selection(window_t *win, combobox_state_t *state) {
  if (!state) return kComboBoxError;
  int index = state->selection;
  if (index >= 0 && (uint32_t)index < win->cursor_pos &&
      !strcmp(state->texts[index], win->title)) return index;
  for (uint32_t i = 0; i < win->cursor_pos; i++)
    if (!strcmp(state->texts[i], win->title)) return (int)i;
  return kComboBoxError;
}

// Combobox control window procedure
result_t win_combobox(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  combobox_state_t *state = (combobox_state_t *)win->userdata;
  combobox_string_t *texts = state ? state->texts : NULL;
  
  switch (msg) {
    case evCreate: {
      control_apply_predefined_height(win, "combobox");
      win->frame.w = MAX(win->frame.w, text_strwidth(ui_selector(win, "ComboBox"), win->title)+16);
      
      // Allocate state
      state = (combobox_state_t *)calloc(1, sizeof(combobox_state_t));
      if (!state) return false;
      state->texts = (combobox_string_t *)malloc(sizeof(combobox_string_t) * MAX_COMBOBOX_STRINGS);
      if (!state->texts) {
        free(state);
        return false;
      }
      win->userdata = state;
      state->selection = kComboBoxError;
      texts = state->texts;
      
      // Check if created from form with combobox_params_t
      if ((uintptr_t)lparam > 0x1000) {
        form_ctrl_def_t *cd = (form_ctrl_def_t *)lparam;
        if (cd->lparam) {
          combobox_params_t *params = (combobox_params_t *)cd->lparam;
          // Copy params to state
          state->params = *params;
          
          // Try to get database if params has db name info.
          // When unavailable at create time, the parent later propagates
          // evSetDatabase through the child tree.
          cb_populate_from_database(win, &state->params, NULL, 0);
        }
      }
      
      return true;
    }
    case evMeasure: {
      layout_measure_t *m = (layout_measure_t *)lparam;
      if (m) {
        int text_w = text_strwidth(ui_selector(win, "ComboBox"), win->title) + TEXTEDIT_PADDING_HORZ * 2
                     + COMBOBOX_ICON_SIZE + COMBOBOX_ICON_PADDING;
        m->desired_w = MAX(win->frame.w > 0 ? win->frame.w : 60, text_w);
        m->desired_h = control_predefined_height(win->flags);
      }
      return true;
    }
    case evArrange:
      return control_arrange_predefined_height(win, (layout_arrange_t *)lparam);
    case evDestroy:
      if (state) {
        free(state->texts);
        free(state->values);
        free(state);
      }
      return true;
    case evPaint:
      {
        irect16_t local = {0, 0, win->frame.w, win->frame.h};
        bool show_pressed = window_has_state(win, WINDOW_STATE_PRESSED) ||
                            ((win->flags & BUTTON_PUSHLIKE) && win->value);
        ctrl_state_t state = CTRL_NORMAL;
        if (show_pressed)                                 state |= CTRL_PRESSED;
        if (window_has_state(win, WINDOW_STATE_HOVERED))  state |= CTRL_HOVER;
        if (window_is_disabled(win)) state |= CTRL_DISABLED;
        if (g_ui_runtime.focused == win)                  state |= CTRL_FOCUSED;
        theme_draw_combobox(win, local, win->title, state);
      }
      return true;
    case evLeftButtonUp:
      // Do not forward button-up to win_button() to avoid sending btnClicked
      // to the parent when opening a dropdown.
      window_set_state(win, WINDOW_STATE_PRESSED, false);
      invalidate_window(win);
      open_dropdown(win);
      return true;
    case evKeyDown: {
      uint32_t key = wparam;
      if (key == AX_KEY_SPACE || key == AX_KEY_ENTER || key == AX_KEY_KP_ENTER) {
        open_dropdown(win);
        return true;
      }
      if (key == AX_KEY_UPARROW) {
        result_t sel = send_message(win, cbGetCurrentSelection, 0, NULL);
        if (sel != (result_t)kComboBoxError && sel > 0) {
          send_message(win, cbSetCurrentSelection, (uint32_t)(sel - 1), NULL);
          invalidate_window(win);
          send_message(get_root_window(win), evCommand, MAKEDWORD(win->id, cbSelectionChange), win);
        }
        return true;
      }
      if (key == AX_KEY_DOWNARROW) {
        result_t sel = send_message(win, cbGetCurrentSelection, 0, NULL);
        if (sel == (result_t)kComboBoxError && win->cursor_pos > 0) {
          send_message(win, cbSetCurrentSelection, 0, NULL);
          invalidate_window(win);
          send_message(get_root_window(win), evCommand, MAKEDWORD(win->id, cbSelectionChange), win);
        } else if (sel != (result_t)kComboBoxError && (uint32_t)(sel + 1) < win->cursor_pos) {
          send_message(win, cbSetCurrentSelection, (uint32_t)(sel + 1), NULL);
          invalidate_window(win);
          send_message(get_root_window(win), evCommand, MAKEDWORD(win->id, cbSelectionChange), win);
        }
        return true;
      }
      return false;
    }
    case evKeyUp:
      /* Consume Space/Enter key-up to prevent win_button's handler from
         sending a spurious btnClicked to the parent. */
      if (wparam == AX_KEY_SPACE || wparam == AX_KEY_ENTER || wparam == AX_KEY_KP_ENTER)
        return true;
      return win_button(win, msg, wparam, lparam);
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
    case cbClear:
      if (!state) return false;
      state->selection = kComboBoxError;
      win->cursor_pos = 0;
      win->title[0] = '\0';
      return true;
    case cbAddString:
      if (state && lparam && win->cursor_pos < MAX_COMBOBOX_STRINGS) {
        uint32_t index = win->cursor_pos++;
        snprintf(texts[index], sizeof(texts[index]), "%s", (const char *)lparam);
        return send_message(win, cbSetCurrentSelection, index, NULL);
      } else {
        return false;
      }
    case cbGetListBoxText:
      if (wparam < win->cursor_pos) {
        strcpy(lparam, texts[wparam]);
        return true;
      } else {
        return false;
      }
    case cbSetCurrentSelection:
      if (state && wparam < win->cursor_pos) {
        state->selection = (int)wparam;
        strncpy(win->title, texts[wparam], sizeof(win->title));
        win->title[sizeof(win->title) - 1] = '\0';
        return true;
      } else {
        return false;
      }
    case edSetText:   // selects the item with this text (CB_SELECTSTRING), so a DDX_TEXT binding round-trips
      for (uint32_t i = 0; lparam && i < win->cursor_pos; i++) {
        if (strncmp(texts[i], (const char *)lparam, sizeof(combobox_string_t))) continue;
        send_message(win, cbSetCurrentSelection, i, NULL);
        invalidate_window(win);
        return true;
      }
      if (lparam && ((const char *)lparam)[0]) {
        fprintf(stderr, "[combobox] set text rejected win=%u text=\"%s\": no such item among %u\n",
                win->id, (const char *)lparam, (unsigned)win->cursor_pos);
        fflush(stderr);
      }
      return false;
    case edGetText:   // wparam = buffer size, lparam = buffer: the selected item's text
      if (lparam && wparam) snprintf((char *)lparam, wparam, "%s", win->title);
      return (result_t)strlen(win->title);
    case cbGetCurrentSelection:
    case cbGetCurrentValue: {
      int selection = cb_selection(win, state);
      int value = msg == cbGetCurrentSelection || selection == kComboBoxError ? selection :
        state->values ? state->values[selection] : kComboBoxError;
      if (lparam) *(int *)lparam = value;
      return (result_t)value;
    }
    case cbSetCurrentValue:
      if (!state) return false;
      state->selection = kComboBoxError;
      win->title[0] = '\0';
      for (uint32_t i = 0; state->values && i < win->cursor_pos; i++) {
        if (state->values[i] != (int)wparam) continue;
        send_message(win, cbSetCurrentSelection, i, NULL);
        break;
      }
      invalidate_window(win);
      return true;
    case cbSetSource:
      if (!state) return false;
      state->params.table_id = (int)wparam;
      if (lparam) state->params.db = (database_t *)lparam;
      state->params.filter_field = state->params.filter_value = NULL;
      state->params.master_id = 0;
      send_message(win, cbClear, 0, NULL);
      cb_populate_from_database(win, &state->params, NULL, 0);
      invalidate_window(win);
      return true;
    case cbSyncMaster: {
      if (!state || !state->params.master_id || (wparam && wparam != state->params.master_id)) return false;
      window_t *master = get_window_item((window_t *)lparam, state->params.master_id);
      if (!master || !window_is_class(master, "ComboBox")) {
        fprintf(stderr, "[combobox] invalid master win=%u master=%u\n", win->id, state->params.master_id);
        fflush(stderr);
        return false;
      }
      int master_value = (int)send_message(master, cbGetCurrentValue, 0, NULL);
      char filter[32] = "";
      if (master_value > 0) snprintf(filter, sizeof(filter), "%d", master_value);
      int selected = (int)send_message(win, cbGetCurrentValue, 0, NULL);
      send_message(win, cbClear, 0, NULL);
      cb_populate_from_database(win, &state->params, filter, !wparam && selected > 0 ? selected : 0);
      send_message(win, cbSetCurrentValue, (uint32_t)selected, NULL);
      return true;
    }
    case evSetDatabase:
      // Set database pointer and populate combobox
      if (state && lparam) {
        state->params.db = (database_t *)lparam;
        // Clear existing items
        send_message(win, cbClear, 0, NULL);
        // Populate from database
        cb_populate_from_database(win, &state->params, NULL, 0);
        invalidate_window(win);
      }
      return true;
    // win_button keeps its extras in userdata, which here is combobox_state_t:
    // never let it read or write them.
    case evGetTooltipText:
      if (!state || !state->tooltip[0] || !lparam) return false;
      snprintf(lparam, 256, "%s", state->tooltip);
      return true;
    case btnSetTooltip:
      if (state) {
        snprintf(state->tooltip, sizeof(state->tooltip), "%s", lparam ? (const char *)lparam : "");
        return true;
      }
      fprintf(stderr, "[combobox] tooltip unavailable win=%u: missing state\n", win->id);
      fflush(stderr);
      return false;
    case btnSetIconName:
      fprintf(stderr, "[combobox] button message rejected win=%u msg=%u: combobox has no button extras\n", win->id, msg);
      fflush(stderr);
      return false;
    default:
      return win_button(win, msg, wparam, lparam);
  }
}
