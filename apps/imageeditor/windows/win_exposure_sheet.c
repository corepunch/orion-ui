#include "imageeditor.h"
#include "anim/animation_db.h"
#include <errno.h>

typedef struct { canvas_doc_t *doc; uint32_t bank_cel; bool refreshing; } exposure_view_state_t;

// Only the primary action on the visible tab may receive Enter.
// find_default_button does not skip hidden pages.
static void exposure_sheet_primary(window_t *win) {
  window_t *tabs = get_window_item(win, ID_EXPOSURE_SHEET_TABS);
  window_t *apply = get_window_item(win, ID_EXPOSURE_SHEET_APPLY);
  window_t *insert = get_window_item(win, ID_EXPOSURE_SHEET_INSERT);
  bool bank = send_message(tabs, tcGetSelection, 0, NULL) == 1;
  apply->flags = (apply->flags & ~BUTTON_DEFAULT) | (bank ? 0 : BUTTON_DEFAULT);
  insert->flags = (insert->flags & ~BUTTON_DEFAULT) | (bank ? BUTTON_DEFAULT : 0);
  invalidate_window(apply); invalidate_window(insert);
}

static void exposure_sheet_select_drawing(window_t *win, uint32_t cel) {
  exposure_view_state_t *st = win->userdata;
  anim_frame_t *drawing = anim_find_cel(st->doc->anim, cel);
  st->bank_cel = drawing ? cel : 0;
  set_window_item_text(win, ID_EXPOSURE_SHEET_NAME, "%s", drawing ? drawing->name : "");
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_RENAME), drawing != NULL);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_USE), drawing != NULL);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_INSERT), drawing != NULL);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_DELETE_CEL), drawing && !anim_cel_uses(st->doc->anim, cel));
}

static bool exposure_number(window_t *win, uint32_t id, int max, int *value) {
  window_t *edit = get_window_item(win, id);
  if (!edit || !*edit->title) return false;
  char *end; errno = 0;
  long parsed = strtol(edit->title, &end, 10);
  if (errno || *end || parsed < 1 || parsed > max) return false;
  *value = parsed;
  return true;
}

static void exposure_sheet_sync_fields(window_t *win, canvas_doc_t *doc) {
  anim_exposure_t *row = &doc->anim->frames[doc->anim->active_frame];
  set_window_item_text(win, ID_EXPOSURE_SHEET_CEL, "%u", row->cel->id);
  set_window_item_text(win, ID_EXPOSURE_SHEET_DURATION, "%d", row->delay_ms);
  set_window_item_text(win, ID_EXPOSURE_SHEET_NOTE, "%s", row->note);
}

static void exposure_sheet_refresh(window_t *win, canvas_doc_t *doc) {
  exposure_view_state_t *st = win->userdata;
  st->refreshing = true;
  anim_timeline_t *tl = doc->anim;
  uint64_t duration = 0;
  for (int i = 0; i < tl->frame_count; i++) duration += tl->frames[i].delay_ms;
  char drawings[24], exposures[24], fps[24], seconds[24];
  ui_format_number(tl->cel_count, 0, drawings, sizeof(drawings));
  ui_format_number(tl->frame_count, 0, exposures, sizeof(exposures));
  ui_format_number(tl->fps, 0, fps, sizeof(fps));
  ui_format_number(duration / 1000.0, 3, seconds, sizeof(seconds));
  set_window_item_text(win, ID_EXPOSURE_SHEET_SUMMARY, ui_tr("%s drawings · %s exposures · %s FPS · %s s"),
    drawings, exposures, fps, seconds);
  window_t *bank = get_window_item(win, ID_EXPOSURE_SHEET_BANK), *sheet = get_window_item(win, ID_EXPOSURE_SHEET_SHEET);
  send_message(bank, tvRefresh, 0, NULL); send_message(sheet, tvRefresh, 0, NULL);
  send_message(sheet, RVM_SETSELECTION, tl->active_frame, NULL);
  uint32_t selected = tl->frames[tl->active_frame].cel->id;
  if (send_message(get_window_item(win, ID_EXPOSURE_SHEET_TABS), tcGetSelection, 0, NULL) == 1 &&
      anim_find_cel(tl, st->bank_cel)) selected = st->bank_cel;
  for (int i = 0; i < tl->cel_count; i++) if (tl->bank[i]->id == selected)
    send_message(bank, RVM_SETSELECTION, i, NULL);
  exposure_sheet_sync_fields(win, doc);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_UNIQUE), anim_cel_uses(tl, tl->frames[tl->active_frame].cel->id) > 1);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_REMOVE), tl->frame_count > 1);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_UP), tl->active_frame > 0);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_DOWN), tl->active_frame + 1 < tl->frame_count);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_UNDO), doc->undo.count > 0);
  enable_window(get_window_item(win, ID_EXPOSURE_SHEET_REDO), doc->redo.count > 0);
  exposure_sheet_select_drawing(win, selected);
  exposure_sheet_primary(win);
  st->refreshing = false;
}

static result_t exposure_sheet_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  exposure_view_state_t *st = win->userdata;
  canvas_doc_t *doc = st ? st->doc : NULL;
  switch (msg) {
    case evCreate:
      st = allocate_window_data(win, sizeof(*st));
      if (!st) return false;
      st->doc = doc = lparam;
      exposure_sheet_refresh(win, doc);
      return true;
    case evPaint: return false;
    case evDestroy: return true;
    case evCommand: {
      window_t *src = lparam;
      uint32_t notification = HIWORD(wparam);
      if (!doc || !src) return false;
      if (notification == tcnSelChange && src->id == ID_EXPOSURE_SHEET_TABS) {
        exposure_sheet_primary(win);
        set_window_item_text(win, ID_EXPOSURE_SHEET_STATUS, "%s", ui_tr("Changes apply immediately."));
        return true;
      }
      if (notification == RVN_SELCHANGE) {
        if (st->refreshing) return true;
        if (src->id == ID_EXPOSURE_SHEET_SHEET) {
          if (cmd_frame_select(doc, LOWORD(wparam))) exposure_sheet_refresh(win, doc);
        } else if (src->id == ID_EXPOSURE_SHEET_BANK) {
          const animation_row_t *row = (void *)send_message(src, tvGetSelectedRecord, 0, NULL);
          if (row) {
            exposure_sheet_select_drawing(win, (uint32_t)row->cel);
            set_window_item_text(win, ID_EXPOSURE_SHEET_STATUS, ui_tr("Exposures using this drawing: %d"), row->uses);
          }
        }
        return true;
      }
      if (notification != btnClicked) return false;
      if (src->id == ID_EXPOSURE_SHEET_CLOSE) { end_dialog(win, 1); return true; }
      int cel = 0, delay = 0, index = doc->anim->active_frame;
      bool valid_cel = exposure_number(win, ID_EXPOSURE_SHEET_CEL, INT32_MAX, &cel);
      bool ok = true;
      switch (src->id) {
        case ID_EXPOSURE_SHEET_APPLY:
          ok = valid_cel && exposure_number(win, ID_EXPOSURE_SHEET_DURATION, 65535, &delay) &&
            cmd_exposure_edit(doc, cel, delay, get_window_item(win, ID_EXPOSURE_SHEET_NOTE)->title);
          break;
        case ID_EXPOSURE_SHEET_USE:
          if (!anim_find_cel(doc->anim, st->bank_cel)) return false;
          // Choose a drawing for the pending row edit, without changing the
          // document. Apply Row also retains the pending duration and note.
          set_window_item_text(win, ID_EXPOSURE_SHEET_CEL, "%u", st->bank_cel);
          send_message(get_window_item(win, ID_EXPOSURE_SHEET_TABS), tcSetSelection, 0, NULL);
          exposure_sheet_primary(win);
          set_window_item_text(win, ID_EXPOSURE_SHEET_STATUS, "%s", ui_tr("Choose Apply Row to replace the current exposure."));
          return true;
        case ID_EXPOSURE_SHEET_INSERT:
          ok = st->bank_cel && cmd_frame_reuse(doc, st->bank_cel);
          break;
        case ID_EXPOSURE_SHEET_UNIQUE: ok = cmd_frame_unique(doc); break;
        case ID_EXPOSURE_SHEET_REMOVE:
          ok = doc->anim->frame_count > 1;
          if (ok) cmd_frame_delete(doc);
          break;
        case ID_EXPOSURE_SHEET_UP:
          ok = index > 0;
          if (ok) cmd_frame_move(doc, index, index - 1);
          break;
        case ID_EXPOSURE_SHEET_DOWN:
          ok = index + 1 < doc->anim->frame_count;
          if (ok) cmd_frame_move(doc, index, index + 1);
          break;
        case ID_EXPOSURE_SHEET_NEW: cmd_frame_add(doc, false); break;
        case ID_EXPOSURE_SHEET_RENAME:
          ok = st->bank_cel && cmd_cel_rename(doc, st->bank_cel, get_window_item(win, ID_EXPOSURE_SHEET_NAME)->title);
          break;
        case ID_EXPOSURE_SHEET_DELETE_CEL:
          ok = st->bank_cel && cmd_cel_delete(doc, st->bank_cel);
          break;
        case ID_EXPOSURE_SHEET_UNDO: cmd_undo(doc); break;
        case ID_EXPOSURE_SHEET_REDO: cmd_redo(doc); break;
        default: return false;
      }
      if (ok) exposure_sheet_refresh(win, doc);
      const char *status = ok ? ui_tr("Changes applied.") :
        src->id == ID_EXPOSURE_SHEET_DELETE_CEL ? ui_tr("Only unused drawings can be deleted.") :
        ui_tr("Use an existing cel and 1–65535 ms.");
      set_window_item_text(win, ID_EXPOSURE_SHEET_STATUS, "%s", status);
      return true;
    }
    default: return false;
  }
}

static form_def_t exposure_sheet_dialog_form(void) {
  form_def_t form = imageeditor_exposure_sheet_form;
  int sw = ui_get_system_metrics(kSystemMetricScreenWidth), sh = ui_get_system_metrics(kSystemMetricScreenHeight);
#ifdef AX_PLATFORM_TOUCH
  // Default mobile controls are 40px high. Give the tables room above
  // the buttons, and keep the modal within the safe screen bounds.
  form.height = 660;
#endif
  if (sw > 0) form.width = MIN(form.width, MAX(1, sw - 24));
  if (sh > 0) form.height = MIN(form.height, MAX(1, sh - 48));
  return form;
}

void show_exposure_sheet(window_t *parent, canvas_doc_t *doc) {
  if (!IMAGEEDITOR_BW || !doc || !doc->anim || doc->command.before) return;
  anim_stop_playback(doc);
  animation_db_state_t binding = {.doc = doc};
  database_t *db = animation_db_bind(&binding);
  if (!db) return;
  form_def_t form = exposure_sheet_dialog_form();
  show_dialog_from_form_ex(&form, "Cel Bank & Exposure Sheet", parent,
    WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, exposure_sheet_proc, doc);
  animation_db_unbind(db);
}
