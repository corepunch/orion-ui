#include <editor/editor.h>
#include <apps/doom-ed/inspectors.h>
#include <stdarg.h>

void inspector_field(window_t *win, uint32_t id, const char *format, ...) {
  window_t *item = get_window_item(win, id);
  if (!item || (item == g_ui_runtime.focused && window_has_state(item, WINDOW_STATE_EDITING))) return;
  char value[sizeof(item->title)];
  va_list args;
  va_start(args, format);
  vsnprintf(value, sizeof(value), format, args);
  va_end(args);
  if (strcmp(item->title, value)) set_window_item_text(win, id, "%s", value);
}

static const uint32_t mode_commands[EditModeCount] = {
  [EditModeSelect] = ID_INSPECTOR_SELECT,
  [EditModeVertices] = ID_INSPECTOR_VERTICES,
  [EditModeThings] = ID_INSPECTOR_THINGS,
  [EditModeSounds] = ID_INSPECTOR_SOUNDS,
  [EditModeRoom] = ID_INSPECTOR_ROOM,
  [EditModeDoor] = ID_INSPECTOR_DOOR,
};

void sync_inspector_mode(int mode) {
  if (mode >= 0 && mode < EditModeCount && mode_commands[mode])
    send_message(g_inspector, tbCheckButton, mode_commands[mode], (void *)1);
}

static result_t inspector_form_proc(window_t *win, uint32_t msg, uint32_t wparam,
                                    void *lparam) {
  if (msg == evCommand) return send_message(win->parent, msg, wparam, lparam);
  return false;
}

void create_inspector_form(window_t *win, const form_def_t *form) {
  irect16_t client = get_client_rect(win);
  form_def_t embedded = *form;
  embedded.width = client.w;
  embedded.height = client.h;
  embedded.flags |= WINDOW_FLEXSPACE;
  window_t *content = create_window_from_form(&embedded, 0, 0, win,
                                             inspector_form_proc, 0, NULL);
  if (!content) return;
  content->layout.layout_fixed_w = 0;
  content->layout.layout_fixed_h = 0;
  send_message(win, evResize, 0, NULL);
}

bool inspector_mode_command(window_t *win, uint32_t command) {
  if (g_game && g_game->playing && command != MAKEDWORD(ID_INSPECTOR_PLAY, btnClicked)) {
    sync_inspector_mode(g_game->state.sel_mode);
    return true;   // Anything changed now would be lost when Play stops.
  }
  if (HIWORD(command) != btnClicked) return false;
  switch (LOWORD(command)) {
    case ID_INSPECTOR_UNDO:   editor_command(g_game, CommandUndo);   return true;
    case ID_INSPECTOR_REDO:   editor_command(g_game, CommandRedo);   return true;
    case ID_INSPECTOR_DELETE: editor_command(g_game, CommandDelete); return true;
    case ID_INSPECTOR_PLAY:   editor_command(g_game, CommandPlay);   return true;
  }
  for (int mode = 0; mode < EditModeCount; mode++) {
    if (!mode_commands[mode] || LOWORD(command) != mode_commands[mode]) continue;
    editor_state_t *editor = get_editor();
    if (editor) {
      if (mode == EditModeSounds) {
        uint16_t sound = select_thing_type(win, 's');
        if (sound == UINT16_MAX) {
          sync_inspector_mode(editor->sel_mode);
          return true;
        }
        editor->selected_thing_type = sound;
        mode = EditModeThings;
      }
      set_selection_mode(editor, mode);
      invalidate_window(win);
    }
    return true;
  }
  return false;
}

result_t win_dummy(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: {
      editor_state_t *editor = get_editor();
      int mode = editor ? editor->sel_mode : EditModeSelect;
      if (mode >= 0 && mode < EditModeCount && mode_commands[mode])
        if (mode == EditModeSounds) {
        uint16_t sound = select_thing_type(win, 's');
        if (sound == UINT16_MAX) {
          sync_inspector_mode(editor->sel_mode);
          return true;
        }
        editor->selected_thing_type = sound;
        mode = EditModeThings;
      }
      return true;
    }
    case evPaint: {
      editor_state_t *editor = get_editor();
      int mode = editor ? editor->sel_mode : EditModeSelect;
      const char *text = mode == EditModeRoom ? "Drag on the map to draw a room." :
                         mode == EditModeDoor ? "Click a wall between two rooms." : "Nothing selected";
      draw_text("Text", ui_tr(text), 4, 4, get_sys_color(brTextNormal));
      draw_text("Text", ui_tr("Tab: 3D view     F5: Play"), 4, 24, get_sys_color(brTextNormal));
      return true;
    }
    case evCommand:
      return inspector_mode_command(win, wparam);
    default:
      return false;
  }
}

window_t *create_inspector(hinstance_t instance, int x, int y) {
  return create_window_from_form(&inspectors_inspector_form, x, y, NULL,
                                 win_dummy, instance, NULL);
}
