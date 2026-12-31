// Changes page — staged/unstaged file list, inline commit panel, diff view.

#include "page_changes.h"
#include "../../gc_actions.h"
#include <ctype.h>

// The bar above Changes while a rebase, merge or pick is stopped: what it is, where it is, what is left.
static void page_changes_update_operation(int conflicts) {
  gc_state_t *gc = g_gc;
  window_t *bar = gc->changes_page_win ? get_window_item(gc->changes_page_win, ID_CHANGES_PAGE_OPERATION_BAR) : NULL;
  if (!bar) return;
  const git_operation_t *op = &gc->op;
  bool on = gc->repo && op->kind != GIT_OP_NONE;
  if (window_has_state(bar, WINDOW_STATE_VISIBLE) != on) {
    show_window(bar, on);
    window_layout_sync(gc->changes_page_win);
  }
  if (!on) return;
  char title[400] = {0}, detail[400] = {0};
  switch (op->kind) {
    case GIT_OP_REBASE:
      if (op->branch[0]) snprintf(title, sizeof(title), ui_tr("Rebasing %s onto %s"), op->branch, op->onto);
      else snprintf(title, sizeof(title), ui_tr("Rebasing onto %s"), op->onto);
      if (op->steps > 0 && op->subject[0]) snprintf(detail, sizeof(detail), ui_tr("Commit %d of %d: %s"), op->step, op->steps, op->subject);
      else if (op->steps > 0) snprintf(detail, sizeof(detail), ui_tr("Commit %d of %d"), op->step, op->steps);
      break;
    case GIT_OP_MERGE:
      if (gc->sync.head[0]) snprintf(title, sizeof(title), ui_tr("Merging %s into %s"), op->onto, gc->sync.head);
      else snprintf(title, sizeof(title), ui_tr("Merging %s"), op->onto);
      snprintf(detail, sizeof(detail), "%s", op->subject);
      break;
    case GIT_OP_CHERRY_PICK: snprintf(title, sizeof(title), "%s", ui_tr("Cherry-picking a commit")); snprintf(detail, sizeof(detail), "%s", op->subject); break;
    case GIT_OP_REVERT:      snprintf(title, sizeof(title), "%s", ui_tr("Reverting a commit"));      snprintf(detail, sizeof(detail), "%s", op->subject); break;
    case GIT_OP_NONE: break;
  }
  set_window_item_text(bar, ID_CHANGES_PAGE_OPERATION_TITLE, "%s", title);
  set_window_item_text(bar, ID_CHANGES_PAGE_OPERATION_DETAIL, "%s", detail);
  window_t *badge = get_window_item(bar, ID_CHANGES_PAGE_OPERATION_STATE);
  if (badge) {
    char text[64];
    if (conflicts == 1) snprintf(text, sizeof(text), "%s", ui_tr("1 conflict"));
    else if (conflicts) snprintf(text, sizeof(text), ui_tr("%d conflicts"), conflicts);
    else snprintf(text, sizeof(text), "%s", ui_tr("Ready to continue"));
    set_window_title(badge, text);
    send_message(badge, btnSetIconName, 0, (void *)(conflicts ? "gc-x-circle" : "gc-check-circle"));
    send_message(badge, bdSetColor, conflicts ? brTextError : brTextSuccess, NULL);
  }
  window_t *cont = get_window_item(bar, ID_BRANCH_CONTINUE), *skip = get_window_item(bar, ID_BRANCH_SKIP);
  if (cont) {
    enable_window(cont, conflicts == 0);
    send_message(cont, btnSetTooltip, 0, (void *)ui_tr(conflicts ? "Resolve every conflicted file first: use a version or edit it, then Mark Resolved" : "Go on with the next step"));
  }
  if (skip) show_window(skip, op->kind != GIT_OP_MERGE);
  window_layout_sync(bar);
}

void page_changes_update_commit(void) {
  gc_state_t *gc = g_gc;
  if (!gc || !gc->main_win) return;
  int count = 0, staged = 0, conflicts = 0;
  result_node_t *rows = gc->changes_db ? (result_node_t *)send_db_message(
    gc->changes_db, dbFetch, MAKEDWORD(ID_DB_FILES, 0), NULL) : NULL;
  for (result_node_t *n = rows; n; n = n->next) {
    const db_file_t *file = *(db_file_t **)n->data;
    count++; staged += file->staged; conflicts += file->status[0] == 'U';
  }
  free_result_list(rows);
  page_changes_update_operation(conflicts);
  if (gc->changes_files_win && !count)
    send_message(gc->changes_files_win, edSetPlaceholder, 0,
                 (void *)ui_tr(!gc->repo ? "Open a repository first." : gc->repo_loading ? "Loading..." : "No local changes"));
  window_t *all = get_window_item(gc->main_win, ID_CHANGES_PAGE_STAGE_ALL);
  window_t *commit = get_window_item(gc->main_win, ID_CHANGES_PAGE_COMMIT_NOW);
  window_t *summary = get_window_item(gc->main_win, ID_CHANGES_PAGE_COMMIT_SUMMARY);
  char text[512] = {0};
  if (summary) send_message(summary, edGetText, sizeof(text), text);
  bool have_summary = false;
  for (const unsigned char *p = (const unsigned char *)text; *p; p++)
    if (!isspace(*p)) { have_summary = true; break; }
  if (all) {
    set_window_item_text(gc->main_win, ID_CHANGES_PAGE_STAGE_ALL, ui_tr(count == 1 ? "%d changed file" : "%d changed files"), count);
    send_message(all, btnSetCheck, count && staged == count ? btnStateChecked : btnStateUnchecked, NULL);
    enable_window(all, gc->repo && count > 0);
    invalidate_window(all);
  }
  bool can_commit = gc->repo && staged > 0 && !conflicts && have_summary;
  gc_enable_command(ID_COMMIT_COMMIT_NOW, can_commit);
  gc_enable_command(ID_FILES_STAGE_ALL, gc->repo && count > staged);
  gc_enable_command(ID_FILES_UNSTAGE_ALL, gc->repo && staged > 0);
  gc_enable_command(ID_COMMIT_STASH, gc->repo && count && !conflicts);
  window_t *stash = get_window_item(gc->main_win, ID_CHANGES_PAGE_STASH_INLINE);
  if (stash) enable_window(stash, gc->repo && count && !conflicts);
  bool operation = gc->repo && gc->op.kind != GIT_OP_NONE;
  gc_enable_command(ID_BRANCH_CONTINUE, operation && !conflicts);
  gc_enable_command(ID_BRANCH_SKIP, operation && gc->op.kind != GIT_OP_MERGE);
  gc_enable_command(ID_BRANCH_ABORT, operation);
  if (commit) {
    const char *tip = !gc->repo ? "Open a repository to commit" : conflicts ? "Resolve conflicts before committing" :
                      !staged ? "Select one or more files to commit" : !have_summary ? "Enter a commit summary" : "Commit staged changes";
    send_message(commit, btnSetTooltip, 0, (void *)ui_tr(tip));
    enable_window(commit, can_commit);
  }
}

// Commits the staged files with the summary and description, as the Commit button and Ctrl+Enter do.
bool page_changes_commit(void) {
  gc_state_t *gc = g_gc;
  window_t *main_win = gc ? gc->main_win : NULL;
  if (!main_win) return false;
  page_changes_update_commit();
  window_t *commit = get_window_item(main_win, ID_CHANGES_PAGE_COMMIT_NOW);
  if (!commit || window_has_state(commit, WINDOW_STATE_DISABLED)) return false;
  char summary[512] = {0}, desc[2048] = {0}, message[2600] = {0};
  window_t *sw = get_window_item(main_win, ID_CHANGES_PAGE_COMMIT_SUMMARY);
  window_t *dw = get_window_item(main_win, ID_CHANGES_PAGE_COMMIT_DESCRIPTION);
  if (sw) send_message(sw, edGetText, sizeof(summary), summary);
  if (dw) send_message(dw, edGetText, sizeof(desc),    desc);
  if (!summary[0]) {
    message_box(main_win, ui_tr("Enter a commit summary."), ui_tr("Commit"), MB_OK);
    return false;
  }
  char identity_name[128], identity_email[256];
  if (!git_get_identity(gc->repo, identity_name, sizeof(identity_name), identity_email, sizeof(identity_email))) {
    gc_show_identity_dialog(main_win);
    return false;
  }
  snprintf(message, sizeof(message), "%s%s%s", summary, desc[0] ? "\n\n" : "", desc);
  if (!gc_commit(message, false)) {
    message_box(main_win, ui_tr("Commit failed. Check staged files and Git identity."), ui_tr("Commit"), MB_OK);
    return false;
  }
  if (sw) send_message(sw, edSetText, 0, "");
  if (dw) send_message(dw, edSetText, 0, "");
  gc_refresh_all();
  return true;
}

// ──────────────────────────────────────────────────────────────────────────────
// Window proc — captures outlets on evCreate, otherwise transparent to parent.
// ──────────────────────────────────────────────────────────────────────────────

result_t page_changes_proc(window_t *win, uint32_t msg,
                            uint32_t wparam, void *lparam) {
  (void)wparam; (void)lparam;
  if (msg != evCreate) return false;

  gc_state_t *gc = g_gc;
  if (!gc) return false;
  gc->changes_page_win = win;

  gc->changes_files_win = get_window_item(win, ID_CHANGES_PAGE_CHANGES_FILES);
  gc->changes_diff_win  = get_window_item(win, ID_CHANGES_PAGE_CHANGES_DIFF);

  // Rebind the files tableview to changes_db (the form default is history_db).
  if (gc->changes_files_win && gc->changes_db)
    send_message(gc->changes_files_win, evSetDatabase, 0, gc->changes_db);

  page_changes_update_commit();

  return true;
}

// ──────────────────────────────────────────────────────────────────────────────
// Event delegation — called from gc_main_proc when tab 0 is active.
// ──────────────────────────────────────────────────────────────────────────────

bool page_changes_handle(window_t *main_win, uint32_t msg,
                          uint32_t wparam, void *lparam) {
  if (msg != evCommand) return false;
  gc_state_t *gc = g_gc;
  if (!gc) return false;

  uint16_t code = (uint16_t)HIWORD(wparam);
  uint16_t id   = (uint16_t)LOWORD(wparam);
  window_t *src = (window_t *)lparam;

  if ((code == ednChange || code == edUpdate) && id == ID_CHANGES_PAGE_COMMIT_SUMMARY) {
    page_changes_update_commit();
    return true;
  }

  if (code == RVN_SELCHANGE) {
    if (src != gc->changes_files_win) return false;
    int sel = (int)(int16_t)LOWORD(wparam);
    if (sel != gc->selected_file) {
      gc->selected_commit = -1;
      gc->files_win = gc->changes_files_win;
      gc->diff_win  = gc->changes_diff_win;
      gc->selected_file = sel;
      gc_diff_refresh();
    }
    return true;
  }

  if (code == RVN_ITEMCHECK) {
    if (src != gc->changes_files_win) return false;
    int row = (int)(int16_t)LOWORD(wparam);
    db_file_t *file = (db_file_t *)(intptr_t)send_message(
      gc->changes_files_win, tvGetRecord, (uint32_t)row, NULL);
    bool checked = ReportView_GetCheckState(gc->changes_files_win, row);

    if (file) {
      bool ok = checked ? gc_stage_file(file->path) : gc_unstage_file(file->path);
      if (!ok) message_box(main_win, ui_tr("Operation failed."), ui_tr("File"), MB_OK);
      gc_refresh_all();
    }
    return true;
  }

  if (code == RVN_DBLCLK) {
    if (src != gc->changes_files_win) return false;
    int idx = (int)(int16_t)LOWORD(wparam);
    if (gc->selected_commit < 0 && gc->repo && idx >= 0) {
      result_node_t *files = (result_node_t *)send_db_message(
        gc->changes_db, dbFetch, MAKEDWORD(ID_DB_FILES, 0), (void *)(intptr_t)0);
      result_node_t *node = files;
      for (int i = 0; i < idx && node; i++) node = node->next;
      if (node) {
        db_file_t *f = *(db_file_t **)node->data;
        if (f->staged) gc_unstage_file(f->path);
        else           gc_stage_file(f->path);
      }
      free_result_list(files);
      gc_refresh_all();
    }
    return true;
  }

  if (code == GC_DIFF_LINES_TOGGLED) {
    gc_diff_state_t *st = src ? (gc_diff_state_t *)src->userdata : NULL;
    if (st && st->hunk_path[0] && !gc_stage_lines(st->hunk_path, st))
      message_box(main_win, ui_tr("Could not update the staged lines."), ui_tr("Stage Lines"), MB_OK);
    gc_diff_invalidate();
    gc_refresh_all();
    return true;
  }

  if (code == btnClicked && (id == ID_BRANCH_CONTINUE || id == ID_BRANCH_SKIP || id == ID_BRANCH_ABORT)) {
    (void)gc_execute_action(id);
    return true;
  }

  if (code == btnClicked || code == 0) {
    if (id == ID_CHANGES_PAGE_STAGE_ALL) {
      bool checked = send_message(src, btnGetCheck, 0, NULL) == btnStateChecked;
      if (!(checked ? gc_stage_all() : gc_unstage_all()))
        message_box(main_win, ui_tr("Could not update staged files."), ui_tr("Stage Files"), MB_OK);
      gc_refresh_all();
      return true;
    }
    if (id == ID_CHANGES_PAGE_COMMIT_NOW) {
      page_changes_commit();
      return true;
    }

    if (id == ID_CHANGES_PAGE_STASH_INLINE) {
      gc_stash();
      gc_refresh_all();
      return true;
    }
  }

  return false;
}
