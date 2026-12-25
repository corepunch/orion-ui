// commdlg/filepicker.c — generic modal file-picker dialog.
//
// Implements get_open_filename() and get_save_filename(), both analogous to
// the WinAPI GetOpenFileName / GetSaveFileName functions.  Internally uses
// win_filelist for directory browsing, win_textedit for the filename input,
// and (when multiple filters are provided) win_combobox for filter selection.
//
// Double-clicking a file in open mode immediately accepts without requiring
// a click on the Open button (WinAPI / Explorer behaviour).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "commdlg.h"
#include "filepicker_path.h"
#include <orion/commctl/commctl.h>
#include <orion/user/user.h>
#include <orion/user/messages.h>

// ---------------------------------------------------------------------------
// Layout constants
// ---------------------------------------------------------------------------

#define FP_BTN_H      BUTTON_HEIGHT
#define FP_EDIT_H     CONTROL_HEIGHT
#define FP_COMBO_H    BUTTON_HEIGHT
#define FP_WIN_W      (FP_LIST_W + FP_PAD * 2)
#define FP_CTRL_X     (FP_PAD + FP_LABEL_W + 2)
#define FP_CTRL_W     (FP_WIN_W - FP_CTRL_X - FP_PAD)
#define FP_FILTER_Y   (FP_FILE_Y + FP_EDIT_H + FP_ROW_GAP)
#define FP_BTN_Y      (FP_FILTER_Y + FP_COMBO_H + FP_ROW_GAP)

// Vertical positions of each row (relative to client-area origin)
#define FP_LIST_Y     FP_PAD
#define FP_FILE_Y     (FP_LIST_Y + FP_LIST_H + FP_ROW_GAP)

enum {
  FP_ID_TOOL_UP = 1,
  FP_ID_TOOL_NEW_FOLDER,
  FP_ID_LOC_COMBO,
  FP_ID_FILE_LIST,
  FP_ID_FILE_EDIT,
  FP_ID_FILTER_COMBO,
  FP_ID_OK,
  FP_ID_CANCEL,
  FP_ID_NEWFOLDER_EDIT = 100,
  FP_ID_NEWFOLDER_OK,
  FP_ID_NEWFOLDER_CANCEL,
  FP_MSG_SYNC_ACCEPT = evUser + 520,
};

// Toolbar items: "Location:" label + path combobox + separator + icon buttons
static const toolbar_item_t kFilePickerItems[] = {
  { TOOLBAR_ITEM_LABEL,    0,                     NULL,            54, 0, "Location:", NULL },
  { TOOLBAR_ITEM_COMBOBOX, FP_ID_LOC_COMBO,       NULL,           180, 0, NULL,        NULL },
  { TOOLBAR_ITEM_SEPARATOR, 0,                    NULL,             0, 0, NULL,        NULL },
  { TOOLBAR_ITEM_BUTTON,   FP_ID_TOOL_UP,         "arrow-bend-left-up", 0, 0, NULL, "Up one folder" },
  { TOOLBAR_ITEM_BUTTON,   FP_ID_TOOL_NEW_FOLDER, "folder-plus",   0, 0, NULL, "Create new folder" },
};

typedef struct {
  char name[256];
} fp_newfolder_state_t;

static const form_ctrl_def_t kNewFolderNameRow[] = {
  {
    .class_name = "Label",
    .id = FP_ID_NEWFOLDER_EDIT + 1000,
    .size = {72, CONTROL_HEIGHT},
    .text = "Folder name:",
    .name = "label_name",
    .h_align = LAYOUT_ALIGN_START,
    .v_align = LAYOUT_ALIGN_CENTER,
  },
  {
    .class_name = "TextBox",
    .id = FP_ID_NEWFOLDER_EDIT,
    .size = {150, CONTROL_HEIGHT},
    .text = "",
    .name = "edit_name",
    .flags = WINDOW_FLEXSPACE,
    .h_align = LAYOUT_ALIGN_STRETCH,
    .v_align = LAYOUT_ALIGN_CENTER,
  },
};

static const form_ctrl_def_t kNewFolderActions[] = {
  {
    .class_name = "Space",
    .name = "flex",
    .h_align = LAYOUT_ALIGN_STRETCH,
  },
  {
    .class_name = "Button",
    .id = FP_ID_NEWFOLDER_OK,
    .size = {54, BUTTON_HEIGHT},
    .flags = BUTTON_DEFAULT,
    .text = "OK",
    .name = "ok",
    .h_align = LAYOUT_ALIGN_START,
  },
  {
    .class_name = "Button",
    .id = FP_ID_NEWFOLDER_CANCEL,
    .size = {60, BUTTON_HEIGHT},
    .text = "Cancel",
    .name = "cancel",
    .h_align = LAYOUT_ALIGN_START,
  },
};

static const form_ctrl_def_t kNewFolderChildren[] = {
  {
    .class_name = "StackView",
    .name = "name_row",
    .flags = WINDOW_STACK_HORIZONTAL,
    .layout_spacing = 6,
    .h_align = LAYOUT_ALIGN_STRETCH,
    .v_align = LAYOUT_ALIGN_START,
    .children = kNewFolderNameRow,
    .child_count = ARRAY_LEN(kNewFolderNameRow),
  },
  {
    .class_name = "StackView",
    .name = "actions",
    .flags = WINDOW_STACK_HORIZONTAL,
    .layout_spacing = 6,
    .h_align = LAYOUT_ALIGN_STRETCH,
    .v_align = LAYOUT_ALIGN_START,
    .children = kNewFolderActions,
    .child_count = ARRAY_LEN(kNewFolderActions),
  },
};

static const form_def_t kNewFolderForm = {
  .name = "Create Folder",
  .flags = WINDOW_AUTO_LAYOUT,
  .width = 244,
  .height = 58,
  .layout_spacing = 8,
  .padding = {8, 8, 8, 8},
  .children = kNewFolderChildren,
  .child_count = ARRAY_LEN(kNewFolderChildren),
};

// File and Filter share one grid so the labels size together and the inputs
// share their left and right edges (see imageeditor.orion's image_resize).
static const form_ctrl_def_t kFilePickerFieldLabels[] = {
  { .class_name = "Label", .text = "File:",   .name = "lbl_file",   .v_align = LAYOUT_ALIGN_CENTER },
  { .class_name = "Label", .text = "Filter:", .name = "lbl_filter", .v_align = LAYOUT_ALIGN_CENTER },
};

static const form_ctrl_def_t kFilePickerFieldInputs[] = {
  { .class_name = "TextBox",  .id = FP_ID_FILE_EDIT,    .text = "", .name = "edit_file",    .h_align = LAYOUT_ALIGN_STRETCH },
  { .class_name = "ComboBox", .id = FP_ID_FILTER_COMBO, .text = "", .name = "combo_filter", .h_align = LAYOUT_ALIGN_STRETCH },
};

static const form_ctrl_def_t kFilePickerFieldColumns[] = {
  { .class_name = "Column", .name = "labels", .size = {-1, 0}, .layout_spacing = FP_ROW_GAP,
    .children = kFilePickerFieldLabels, .child_count = ARRAY_LEN(kFilePickerFieldLabels) },
  { .class_name = "Column", .name = "inputs", .layout_spacing = FP_ROW_GAP,
    .children = kFilePickerFieldInputs, .child_count = ARRAY_LEN(kFilePickerFieldInputs) },
};

static const form_ctrl_def_t kFilePickerActions[] = {
  {
    .class_name = "Space",
    .name = "actions_flex",
    .h_align = LAYOUT_ALIGN_STRETCH,
  },
  {
    .class_name = "Button",
    .id = FP_ID_OK,
    .size = {FP_BTN_W, FP_BTN_H},
    .flags = BUTTON_DEFAULT,
    .text = "Open",
    .name = "btn_ok",
    .h_align = LAYOUT_ALIGN_START,
  },
  {
    .class_name = "Button",
    .id = FP_ID_CANCEL,
    .size = {FP_BTN_W, FP_BTN_H},
    .text = "Cancel",
    .name = "btn_cancel",
    .h_align = LAYOUT_ALIGN_START,
  },
};

static const form_ctrl_def_t kFilePickerChildren[] = {
  {
    .class_name = "FileList",
    .id = FP_ID_FILE_LIST,
    .size = {FP_WIN_W - FP_PAD * 2, FP_LIST_H + FP_PAD},
    .text = "",
    .name = "file_list",
    .flags = WINDOW_NOTITLE | WINDOW_VSCROLL | WINDOW_FLEXSPACE,
    .h_align = LAYOUT_ALIGN_STRETCH,
    .v_align = LAYOUT_ALIGN_STRETCH,
  },
  {
    .class_name = "GridView",
    .name = "fields",
    .layout_spacing = 6,
    .h_align = LAYOUT_ALIGN_STRETCH,
    .v_align = LAYOUT_ALIGN_START,
    .children = kFilePickerFieldColumns,
    .child_count = ARRAY_LEN(kFilePickerFieldColumns),
  },
  {
    .class_name = "StackView",
    .name = "actions",
    .flags = WINDOW_STACK_HORIZONTAL,
    .layout_spacing = 4,
    .h_align = LAYOUT_ALIGN_STRETCH,
    .v_align = LAYOUT_ALIGN_START,
    .children = kFilePickerActions,
    .child_count = ARRAY_LEN(kFilePickerActions),
  },
};

static const form_def_t kFilePickerForm = {
  .name = "File Picker",
  .width = FP_WIN_W,
  .height = FP_BTN_Y + FP_BTN_H + FP_PAD,
  .flags = (0) | WINDOW_AUTO_LAYOUT,
  .layout_spacing = FP_ROW_GAP,
  .padding = {FP_PAD, FP_PAD, FP_PAD, FP_PAD},
  .children = kFilePickerChildren,
  .child_count = ARRAY_LEN(kFilePickerChildren),
};

// ---------------------------------------------------------------------------
// Internal types
// ---------------------------------------------------------------------------

typedef struct {
  char description[128];
  char extension[32];   // e.g. ".png"; empty string means "all files"
} fp_filter_t;

typedef struct {
  bool            save_mode;
  bool            pick_folder;  // OFN_PICKFOLDER: select a directory, not a file
  bool            accepted;
  window_t       *list_win;
  window_t       *edit_win;
  window_t       *filter_combo;   // NULL when only 0–1 filters
  window_t       *ok_win;
  window_t       *location_combo; // toolbar path combobox
  char            loc_paths[FP_MAX_LOC_DEPTH][512]; // full paths per breadcrumb
  int             loc_count;      // number of breadcrumb entries
  openfilename_t *ofn;
  fp_filter_t     filters[FP_MAX_FILTERS];
  int             num_filters;
  int             active_filter;  // 0-based
} fp_state_t;

static void fp_sync_accept_button(fp_state_t *ps) {
  bool enable;

  if (!ps || !ps->ok_win) return;

  if (ps->pick_folder) {
    // In folder-pick mode the current directory is always a valid selection.
    enable = true;
  } else {
    if (!ps->edit_win) return;
    enable = ps->edit_win->title[0] != '\0';
  }
  enable_window(ps->ok_win, enable);
  if (enable)
    ps->ok_win->flags |= BUTTON_DEFAULT;
  else
    ps->ok_win->flags &= ~BUTTON_DEFAULT;
  invalidate_window(ps->ok_win);
}

static void fp_clear_edit(fp_state_t *ps) {
  if (!ps || !ps->edit_win) return;
  set_window_item_text(get_root_window(ps->edit_win), FP_ID_FILE_EDIT, "%s", "");
}

static void fp_edit_watch_hook(window_t *win, uint32_t msg,
                               uint32_t wparam, void *lparam, void *userdata) {
  fp_state_t *ps = (fp_state_t *)userdata;

  if (!ps || win != ps->edit_win) return;

  if (msg == evTextInput) {
    post_message(get_root_window(win), FP_MSG_SYNC_ACCEPT, 0, NULL);
  } else if (msg == evKeyDown && wparam == AX_KEY_BACKSPACE) {
    post_message(get_root_window(win), FP_MSG_SYNC_ACCEPT, 0, NULL);
  }
}

static result_t fp_newfolder_proc(window_t *win, uint32_t msg,
                                  uint32_t wparam, void *lparam) {
  fp_newfolder_state_t *st = (fp_newfolder_state_t *)win->userdata;

  switch (msg) {
    case evCreate: {
      st = (fp_newfolder_state_t *)lparam;
      win->userdata = st;
      if (st) {
        set_window_item_text(win, FP_ID_NEWFOLDER_EDIT, "%s", st->name);
      }
      window_t *edit = get_window_item(win, FP_ID_NEWFOLDER_EDIT);
      if (edit) set_focus(edit);
      return true;
    }

    case evCommand:
      if (HIWORD(wparam) == btnClicked) {
        window_t *src = (window_t *)lparam;
        if (!src) return true;
        if (src->id == FP_ID_NEWFOLDER_OK) {
          dialog_pull(win, st,
                      &(ctrl_binding_t){
                        .ctrl_id = FP_ID_NEWFOLDER_EDIT,
                        .command = 0,
                        .getter = edGetText,
                        .offset = offsetof(fp_newfolder_state_t, name),
                        .wparam = sizeof(st->name),
                      },
                      1);
          end_dialog(win, 1);
          return true;
        }
        if (src->id == FP_ID_NEWFOLDER_CANCEL) {
          end_dialog(win, 0);
          return true;
        }
      }
      return false;

    default:
      return false;
  }
}

// ---------------------------------------------------------------------------
// Filter parsing
// ---------------------------------------------------------------------------

// Parse a WinAPI-style double-NUL-terminated filter string into entries.
// Each entry is a (description, pattern) pair, e.g.:
//   "PNG Files\0*.png\0All Files\0*.*\0"
// The extension field is filled with ".ext" for "*.ext", "" for "*.*".
static int fp_parse_filters(const char *raw, fp_filter_t *out, int max) {
  if (!raw || !raw[0]) return 0;
  int count = 0;
  const char *p = raw;
  while (*p && count < max) {
    // Description string
    strncpy(out[count].description, p, sizeof(out[count].description) - 1);
    out[count].description[sizeof(out[count].description) - 1] = '\0';
    p += strlen(p) + 1;
    if (!*p) break;  // malformed — no pattern

    // Pattern string, e.g. "*.png" or "*.*" or "*.png;*.jpg"
    const char *pattern = p;
    p += strlen(p) + 1;

    // Extract first extension from patterns like "*.png" or "*.png;*.jpg"
    // "*.ext" → ".ext", "*.*" → "" (all files)
    const char *star = strchr(pattern, '*');
    if (star && star[1] == '.') {
      const char *dot = star + 1;
      // Find end of this extension (semicolon separates multiple patterns)
      const char *end = strpbrk(dot, ";");
      if (!end) end = dot + strlen(dot);
      if (dot[1] == '*') {
        // ".*" means all files
        out[count].extension[0] = '\0';
      } else {
        size_t len = (size_t)(end - dot);
        if (len >= sizeof(out[count].extension))
          len = sizeof(out[count].extension) - 1;
        strncpy(out[count].extension, dot, len);
        out[count].extension[len] = '\0';
      }
    } else {
      out[count].extension[0] = '\0';  // unknown pattern → show all
    }

    count++;
  }
  return count;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Populate the location combobox with breadcrumbs for the given absolute path.
// Each breadcrumb entry stores the full path in ps->loc_paths[] for navigation.
static void fp_sync_location_combo(fp_state_t *ps, const char *path) {
  if (!ps->location_combo || !path || !path[0]) return;
  send_message(ps->location_combo, cbClear, 0, NULL);
  ps->loc_count = 0;

  // Root is always the first entry
  strncpy(ps->loc_paths[0], "/", sizeof(ps->loc_paths[0]) - 1);
  ps->loc_paths[0][sizeof(ps->loc_paths[0]) - 1] = '\0';
  send_message(ps->location_combo, cbAddString, 0, "/");
  ps->loc_count = 1;

  // Walk path components, building accumulated paths
  const char *p = path;
  if (*p == '/') p++;
  char acc[512] = "/";
  int sel = 0;  // index of current (deepest) directory
  while (*p && ps->loc_count < FP_MAX_LOC_DEPTH) {
    const char *slash = strchr(p, '/');
    size_t len = slash ? (size_t)(slash - p) : strlen(p);
    if (len == 0) {
      if (slash) p++;
      break;
    }

    // Append component to accumulated path
    if (strlen(acc) > 1)
      strncat(acc, "/", sizeof(acc) - strlen(acc) - 1);
    size_t avail = sizeof(acc) - strlen(acc) - 1;
    strncat(acc, p, len < avail ? len : avail);
    acc[sizeof(acc) - 1] = '\0';

    strncpy(ps->loc_paths[ps->loc_count], acc, sizeof(ps->loc_paths[0]) - 1);
    ps->loc_paths[ps->loc_count][sizeof(ps->loc_paths[0]) - 1] = '\0';

    // Display the component name (last segment) in the combobox
    char display[64] = {0};
    size_t dlen = len < sizeof(display) - 1 ? len : sizeof(display) - 1;
    strncpy(display, p, dlen);
    send_message(ps->location_combo, cbAddString, 0, display);
    sel = ps->loc_count++;

    p += len;
    if (*p == '/') p++;
  }

  send_message(ps->location_combo, cbSetCurrentSelection,
               (uint32_t)sel, NULL);
  invalidate_window(ps->location_combo);
}

// Apply the currently selected extension filter to the filelist.
static void fp_apply_filter(fp_state_t *ps) {
  if (!ps->list_win) return;
  const char *ext = (ps->active_filter >= 0 && ps->active_filter < ps->num_filters)
                    ? ps->filters[ps->active_filter].extension
                    : "";
  send_message(ps->list_win, FLM_SETFILTER, 0, (void *)(ext[0] ? ext : NULL));
}

// Populate the filename edit box with the basename of a path.
static void fp_set_edit_from_path(fp_state_t *ps, const char *path) {
  const char *base = strrchr(path, '/');
  base = base ? base + 1 : path;
  set_window_item_text(get_root_window(ps->edit_win), FP_ID_FILE_EDIT, "%s", base);
  fp_sync_accept_button(ps);
}

static void fp_get_current_dir(fp_state_t *ps, char *out, size_t out_sz) {
  if (!out || out_sz == 0) return;
  out[0] = '\0';
  send_message(ps->list_win, FLM_GETPATH, (uint32_t)out_sz, out);
}

static void fp_navigate_to_parent(fp_state_t *ps) {
  char curpath[512] = {0};
  fp_get_current_dir(ps, curpath, sizeof(curpath));
  if (!curpath[0] || strcmp(curpath, "/") == 0) return;

  char *slash = strrchr(curpath, '/');
  if (slash && slash != curpath) {
    *slash = '\0';
  } else {
    curpath[0] = '/';
    curpath[1] = '\0';
  }

  send_message(ps->list_win, FLM_SETPATH, 0, curpath);
  fp_sync_location_combo(ps, curpath);
}

static bool fp_prompt_new_folder(window_t *parent, char *out, size_t out_sz) {
  fp_newfolder_state_t st = {{0}};
  uint32_t result;

  if (!out || out_sz == 0) return false;

  result = show_dialog_from_form(&kNewFolderForm, ui_tr("Create Folder"), parent,
                                 fp_newfolder_proc, &st);
  if (result == 0 || !st.name[0]) return false;

  strncpy(out, st.name, out_sz - 1);
  out[out_sz - 1] = '\0';
  return true;
}

static void fp_create_folder(window_t *win, fp_state_t *ps) {
  char curpath[512] = {0};
  char name[256] = {0};
  char full[768] = {0};

  if (!ps || !ps->list_win) return;
  fp_get_current_dir(ps, curpath, sizeof(curpath));
  if (!curpath[0]) return;

  if (!fp_prompt_new_folder(win, name, sizeof(name))) return;

  if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || strchr(name, '/')) {
    message_box(win, ui_tr("Enter a valid folder name."), ui_tr("Create Folder"), MB_OK);
    return;
  }

  if (strcmp(curpath, "/") == 0)
    snprintf(full, sizeof(full), "/%s", name);
  else
    snprintf(full, sizeof(full), "%s/%s", curpath, name);

  if (!axMkDir(full)) {
    char text[320];
    snprintf(text, sizeof(text), "%s\n%.200s", ui_tr("Could not create folder:"), full);
    message_box(win, text, ui_tr("Create Folder"), MB_OK);
    return;
  }

  send_message(ps->list_win, FLM_SETPATH, 0, full);
}

static const char *fp_expected_extension(const fp_state_t *ps) {
  if (!ps || ps->active_filter < 0 || ps->active_filter >= ps->num_filters)
    return "";
  return ps->filters[ps->active_filter].extension;
}

static bool fp_normalize_save_path(fp_state_t *ps, char *path, size_t path_sz) {
  char dir[512] = {0}, file[512] = {0};
  if (!ps || !path || path_sz == 0 || !ps->edit_win) return false;
  if (!fp_complete_filename(ps->edit_win->title, fp_expected_extension(ps), file, sizeof(file))) return false;
  fp_get_current_dir(ps, dir, sizeof(dir));
  if (!fp_save_full_path(dir, file, path, path_sz)) return false;
  if (strcmp(file, ps->edit_win->title))
    set_window_item_text(get_root_window(ps->edit_win), FP_ID_FILE_EDIT, "%s", file);
  return true;
}

static bool fp_confirm_overwrite(window_t *win, const char *path, uint32_t flags) {
  char text[320];

  if (!path || !axPathExists(path)) return true;
  if (flags & OFN_NOREPLACE) {
    message_box(win, ui_tr("The output could not be saved. Choose a new filename; existing files are never replaced."), ui_tr("Confirm Save As"), MB_OK);
    return false;
  }

  snprintf(text, sizeof(text), "%s\n%s\n\n%s", ui_tr("File already exists:"), path, ui_tr("Do you want to replace it?"));
  return message_box(win, text, ui_tr("Confirm Save As"), MB_YESNO) == IDYES;
}

// Build the full path from the selected filelist item or the edit box + cwd.
// In folder-pick mode returns the current directory.
// Returns false when the result would be empty.
static bool fp_build_path(fp_state_t *ps, char *out, size_t out_sz) {
  if (ps->pick_folder) {
    fp_get_current_dir(ps, out, out_sz);
    return out[0] != '\0';
  }

  const char *fname = ps->edit_win ? ps->edit_win->title : NULL;
  if (!fname || !fname[0]) return false;

  if (ps->save_mode) {
    return fp_normalize_save_path(ps, out, out_sz);
  }

  // Try the selected item's full path first (set by single-click).
  char selected[512] = {0};
  send_message(ps->list_win, FLM_GETSELECTEDPATH, sizeof(selected), selected);
  if (selected[0]) {
    strncpy(out, selected, out_sz - 1);
    out[out_sz - 1] = '\0';
    return true;
  }

  // Otherwise the edit-box text: a typed absolute path stands on its own,
  // a name is in the current directory.
  if (fp_path_absolute(fname)) {
    snprintf(out, out_sz, "%s", fname);
    return true;
  }
  char curpath[512] = {0};
  send_message(ps->list_win, FLM_GETPATH, sizeof(curpath), curpath);
  snprintf(out, out_sz, "%s/%s", curpath, fname);
  return true;
}

// Accept the dialog with the full path of 'item' (double-click shortcut).
static void fp_accept_item(window_t *win, fp_state_t *ps,
                            const fileitem_t *item) {
  if (!item || !item->path) return;
  strncpy(ps->ofn->lpstrFile, item->path, ps->ofn->nMaxFile - 1);
  ps->ofn->lpstrFile[ps->ofn->nMaxFile - 1] = '\0';
  ps->accepted = true;
  end_dialog(win, 1);
}

// ---------------------------------------------------------------------------
// Dialog window procedure
// ---------------------------------------------------------------------------

static result_t fp_proc(window_t *win, uint32_t msg,
                         uint32_t wparam, void *lparam) {
  fp_state_t *ps = (fp_state_t *)win->userdata;

  switch (msg) {

    // ------------------------------------------------------------------
    case evCreate: {
      ps = (fp_state_t *)lparam;
      win->userdata = ps;
      ps->pick_folder = !!(ps->ofn->Flags & OFN_PICKFOLDER);
      send_message(win, tbSetItems,
                   sizeof(kFilePickerItems) / sizeof(kFilePickerItems[0]),
                   (void *)kFilePickerItems);

      // Locate the path combobox in the newly-created toolbar children
      toolbar_state_t *tb = window_toolbar_state(win);
      for (window_t *tc = tb ? tb->children : NULL; tc; tc = tc->next) {
        if ((int)tc->id == FP_ID_LOC_COMBO) {
          ps->location_combo = tc;
          break;
        }
      }

      ps->list_win = get_window_item(win, FP_ID_FILE_LIST);
      ps->edit_win = get_window_item(win, FP_ID_FILE_EDIT);
      ps->filter_combo = get_window_item(win, FP_ID_FILTER_COMBO);
      ps->ok_win = get_window_item(win, FP_ID_OK);

      if (ps->edit_win && ps->ofn->lpstrFile && ps->ofn->lpstrFile[0]) {
        const char *base = strrchr(ps->ofn->lpstrFile, '/');
        base = base ? base + 1 : ps->ofn->lpstrFile;
        set_window_item_text(win, FP_ID_FILE_EDIT, "%s", base);
      }

      if (ps->filter_combo) {
        for (int i = 0; i < ps->num_filters; i++) {
          send_message(ps->filter_combo, cbAddString,
                       0, (void *)ui_tr(ps->filters[i].description));
        }
        if (ps->num_filters > 0) {
          send_message(ps->filter_combo, cbSetCurrentSelection,
                       (uint32_t)ps->active_filter, NULL);
          enable_window(ps->filter_combo, true);
        } else {
          enable_window(ps->filter_combo, false);
        }
      }

      // Apply the initial filter
      fp_apply_filter(ps);

      // Pre-fill the edit box with any path already in the buffer.
      // Navigate to the pre-filled directory; the basename is copied into the
      // edit_win below, after it's created.
      if (ps->ofn->lpstrFile && ps->ofn->lpstrFile[0]) {
        const char *slash = strrchr(ps->ofn->lpstrFile, '/');
        if (slash) {
          char dir[512];
          size_t dlen = (size_t)(slash - ps->ofn->lpstrFile);
          if (dlen >= sizeof(dir)) dlen = sizeof(dir) - 1;
          strncpy(dir, ps->ofn->lpstrFile, dlen);
          dir[dlen] = '\0';
          send_message(ps->list_win, FLM_SETPATH, 0, dir);
        }
      }

      set_window_item_text(win, FP_ID_OK, "%s",
          ui_tr(ps->pick_folder ? "Select" : (ps->save_mode ? "Save" : "Open")));
      register_window_hook(evTextInput, fp_edit_watch_hook, ps);
      register_window_hook(evKeyDown, fp_edit_watch_hook, ps);
      fp_sync_accept_button(ps);

      // Sync the location combobox with the filelist's initial directory
      {
        char init_path[512] = {0};
        send_message(ps->list_win, FLM_GETPATH, sizeof(init_path), init_path);
        if (init_path[0])
          fp_sync_location_combo(ps, init_path);
      }

      return true;
    }

    case evDestroy:
      deregister_window_hook(evTextInput, fp_edit_watch_hook, ps);
      deregister_window_hook(evKeyDown, fp_edit_watch_hook, ps);
      return false;

    case FP_MSG_SYNC_ACCEPT:
      fp_sync_accept_button(ps);
      return true;

    // ------------------------------------------------------------------
    case evCommand: {
      uint16_t code = HIWORD(wparam);

      // Single-click on a file — populate the filename edit box.
      if (code == FLN_SELCHANGE) {
        const fileitem_t *item = (const fileitem_t *)lparam;
        if (item && !item->is_directory && item->path)
          fp_set_edit_from_path(ps, item->path);
        return true;
      }

      // Directory navigation — clear filename, sync accept, update location bar.
      if (code == FLN_NAVDIR) {
        fp_clear_edit(ps);
        fp_sync_accept_button(ps);
        fp_sync_location_combo(ps, (const char *)lparam);
        return true;
      }

      // Double-click on a file — populate edit box AND immediately accept
      // (open mode only; in save mode just populate, matching Explorer UX).
      if (code == FLN_FILEOPEN) {
        const fileitem_t *item = (const fileitem_t *)lparam;
        if (item && item->path) {
          fp_set_edit_from_path(ps, item->path);
          if (!ps->save_mode) {
            fp_accept_item(win, ps, item);
          }
        }
        return true;
      }

      // Location combobox selection — navigate to chosen breadcrumb.
      if (code == cbSelectionChange && ps->location_combo &&
          (window_t *)lparam == ps->location_combo) {
        int sel = (int)send_message(ps->location_combo,
                                    cbGetCurrentSelection, 0, NULL);
        if (sel >= 0 && sel < ps->loc_count) {
          char target[512];  // loc_paths is rewritten by the sync below
          snprintf(target, sizeof(target), "%s", ps->loc_paths[sel]);
          send_message(ps->list_win, FLM_SETPATH, 0, target);
          fp_sync_location_combo(ps, target);
        }
        return true;
      }

      // Filter combobox selection changed
      if (code == cbSelectionChange && ps->filter_combo &&
          (window_t *)lparam == ps->filter_combo) {
        int sel = (int)send_message(ps->filter_combo,
                                    cbGetCurrentSelection, 0, NULL);
        if (sel >= 0 && sel < ps->num_filters) {
          ps->active_filter = sel;
          fp_apply_filter(ps);
        }
        return true;
      }

      if (code == edUpdate && ps->edit_win &&
          (window_t *)lparam == ps->edit_win) {
        fp_sync_accept_button(ps);
        return false;
      }

      // Button click
      if (code == btnClicked) {
        window_t *btn = (window_t *)lparam;
        if (!btn) return true;
        if (LOWORD(wparam) == FP_ID_TOOL_UP) { fp_navigate_to_parent(ps); return true; }
        if (LOWORD(wparam) == FP_ID_TOOL_NEW_FOLDER) { fp_create_folder(win, ps); return true; }

        if (btn->id == FP_ID_CANCEL) {
          end_dialog(win, 0);
          return true;
        }

        if (btn->id != FP_ID_OK)
          return true;

        // OK / Open / Save
        char full[600] = {0};
        if (!fp_build_path(ps, full, sizeof(full))) return true;

        if (strlen(full) >= ps->ofn->nMaxFile) return true;
        if (ps->save_mode && !fp_confirm_overwrite(win, full, ps->ofn->Flags)) return true;

        strncpy(ps->ofn->lpstrFile, full, ps->ofn->nMaxFile - 1);
        ps->ofn->lpstrFile[ps->ofn->nMaxFile - 1] = '\0';
        ps->accepted = true;
        end_dialog(win, 1);
        return true;
      }

      return false;
    }

    default:
      return false;
  }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

static bool fp_run_native(openfilename_t *ofn, bool save_mode, const char *title) {
  size_t size = 1;
  for (const char *p = ofn->lpstrFilter; p && *p;) {
    size += strlen(ui_tr(p)) + 1;
    p += strlen(p) + 1;
    size += strlen(p) + 1;
    if (*p) p += strlen(p) + 1;
  }
  char *filters = calloc(size, 1);
  if (!filters) {
    fprintf(stderr, "[fp] native file dialog: filter allocation failed size=%zu\n", size);
    fflush(stderr);
    return false;
  }
  char *out = filters;
  for (const char *p = ofn->lpstrFilter; p && *p;) {
    const char *label = ui_tr(p);
    strcpy(out, label); out += strlen(label) + 1;
    p += strlen(p) + 1;
    strcpy(out, p); out += strlen(p) + 1;
    if (*p) p += strlen(p) + 1;
  }
  AXopenfilename native = { .lpstrFile = ofn->lpstrFile, .nMaxFile = ofn->nMaxFile,
    .lpstrFilter = filters, .lpstrTitle = title,
    .Flags = ((ofn->Flags & OFN_FILEMUSTEXIST) ? AX_OFN_FILEMUSTEXIST : 0) |
             ((ofn->Flags & OFN_PATHMUSTEXIST) ? AX_OFN_PATHMUSTEXIST : 0),
    .nFilterIndex = ofn->nFilterIndex > 0 ? (uint32_t)ofn->nFilterIndex : 0 };
  bool accepted = (ofn->Flags & OFN_PICKFOLDER) ? axGetFolderName(&native) :
    save_mode ? axGetSaveFileName(&native) : axGetOpenFileName(&native);
  free(filters);
  // Native panels can grant access, but an app requesting a new file never
  // accepts an already existing destination. The writer must also use an
  // atomic no-replace operation to handle a file appearing after the picker.
  if (accepted && save_mode && (ofn->Flags & OFN_NOREPLACE) && axPathExists(ofn->lpstrFile)) {
    message_box(ofn->hwndOwner, ui_tr("The output could not be saved. Choose a new filename; existing files are never replaced."), ui_tr("Confirm Save As"), MB_OK);
    return false;
  }
  return accepted;
}

static bool fp_run(openfilename_t *ofn, bool save_mode,
                   const char *title) {
  if (!ofn || !ofn->lpstrFile || !ofn->nMaxFile || !memchr(ofn->lpstrFile, 0, ofn->nMaxFile)) {
    fprintf(stderr, "[fp] file dialog rejected request=%p buffer=%p size=%u\n",
      (void *)ofn, ofn ? (void *)ofn->lpstrFile : NULL, ofn ? ofn->nMaxFile : 0);
    fflush(stderr);
    return false;
  }
#ifdef AX_PLATFORM_IOS
  bool native = !(ofn->Flags & OFN_PICKFOLDER);
#else
  bool native = axFileDialogsRequireNative();
#endif
  if (native) return fp_run_native(ofn, save_mode, title);
  flags_t flags = WINDOW_DIALOG | WINDOW_NOTRAYBUTTON | WINDOW_TOOLBAR;

  fp_state_t ps = {0};
  ps.save_mode     = save_mode;
  ps.ofn           = ofn;
  ps.num_filters   = fp_parse_filters(ofn->lpstrFilter,
                                      ps.filters, FP_MAX_FILTERS);
  ps.active_filter = (ofn->nFilterIndex >= 1 &&
                      ofn->nFilterIndex <= ps.num_filters)
                     ? ofn->nFilterIndex - 1 : 0;

  uint32_t result = show_dialog_from_form_ex(&kFilePickerForm, title,
      ofn->hwndOwner,
      flags,
      fp_proc, &ps);

  return result != 0 && ps.accepted;
}

bool get_open_filename(openfilename_t *ofn) {
  return fp_run(ofn, false, ui_tr("Open File"));
}

bool get_open_image_filename(openfilename_t *ofn) {
#ifdef AX_PLATFORM_IOS
  if (!ofn) { fprintf(stderr, "[fp] photo open rejected: null request\n"); fflush(stderr); return false; }
  AXopenfilename native = { .lpstrFile = ofn->lpstrFile, .nMaxFile = ofn->nMaxFile,
                           .lpstrFilter = ofn->lpstrFilter };
  return axGetOpenImageName(&native);
#else
  return fp_run(ofn, false, "Open Picture");
#endif
}

bool get_save_filename(openfilename_t *ofn) {
  return fp_run(ofn, true, ui_tr("Save File"));
}

bool get_folder_name(openfilename_t *ofn) {
  if (ofn) ofn->Flags |= OFN_PICKFOLDER;
  return fp_run(ofn, false, ui_tr("Select Folder"));
}
