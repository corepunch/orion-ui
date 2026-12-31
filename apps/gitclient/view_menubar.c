// Menu bar and command dispatch — uses generated menus from gitclient.orion.

#include "gitclient.h"
#include "pages/changes/page_changes.h"
#include "pages/github/page_github.h"
#include "gc_agents.h"
#include "gc_actions.h"
#include <orion/gem.h>
#include <orion/user/toolbar.h>

// A command can appear on multiple tabs and in Quick Access. Keep the
// checked bit when changing availability and avoid redundant repaints.
void gc_enable_command(uint16_t id, bool enabled) {
  gc_state_t *gc = g_gc;
  if (!gc || !gc->chrome_win) return;
  window_t *ribbon = app_chrome_ribbon(gc->chrome_win);
  int state = ribbon ? (int)send_message(ribbon, rbGetState, id, NULL) : -1;
  if (state >= 0 && ((state & TBSTATE_DISABLED) != 0) == enabled)
    send_message(ribbon, rbSetState, id, (void *)(uintptr_t)(enabled ? state & ~TBSTATE_DISABLED : state | TBSTATE_DISABLED));
  toolbar_state_t *toolbar = gc->toolbar_win ? toolbar_get_state(gc->toolbar_win) : NULL;
  for (int i = 0; toolbar && i < toolbar->item_count; i++) {
    if (toolbar->items[i].ident != id) continue;
    if (((toolbar->items[i].state & TBSTATE_DISABLED) != 0) == enabled)
      send_message(gc->toolbar_win, tbEnableItem, id, (void *)(uintptr_t)enabled);
    break;
  }
}

// Take a copy before opening a modal dialog. A refresh may replace its row.
static bool gc_selected_branch(db_branch_t *out) {
  window_t *list = g_gc ? g_gc->branches_win : NULL;
  const db_branch_t *branch = list ? (const db_branch_t *)send_message(list, tvGetSelectedRecord, 0, NULL) : NULL;
  if (!branch || !branch->name[0]) return false;
  *out = *branch;
  return true;
}

void gc_update_selection_commands(void) {
  gc_state_t *gc = g_gc;
  if (!gc || !gc->chrome_win) return;
  if (gc->tab == GC_TAB_CHANGES) {
    const db_file_t *file = gc->repo && gc->changes_files_win ?
      (const db_file_t *)send_message(gc->changes_files_win, tvGetSelectedRecord, 0, NULL) : NULL;
    bool conflict = file && file->status[0] == 'U';
    gc_enable_command(ID_FILES_STAGE, file && !file->staged && !conflict);
    gc_enable_command(ID_FILES_UNSTAGE, file && file->staged);
    gc_enable_command(ID_FILES_DISCARD, file && !conflict);
    gc_enable_command(ID_FILES_REVEAL, file && file->status[0] != 'D');
    gc_enable_command(ID_FILES_USE_MINE, conflict);
    gc_enable_command(ID_FILES_USE_THEIRS, conflict);
    gc_enable_command(ID_FILES_MARK_RESOLVED, conflict);
  } else if (gc->tab == GC_TAB_HISTORY) {
    db_branch_t branch;
    bool selected = gc->repo && gc_selected_branch(&branch);
    bool other = selected && !branch.is_current;
    gc_enable_command(ID_BRANCH_RENAME, selected && !branch.is_remote);
    gc_enable_command(ID_BRANCH_DELETE, other && !branch.is_remote);
    gc_enable_command(ID_BRANCH_MERGE, other);
    gc_enable_command(ID_BRANCH_REBASE, other);
    gc_enable_command(ID_TAG_DELETE, gc->repo && gc->tags_win && send_message(gc->tags_win, tvGetSelectedRecord, 0, NULL));
  }
}

result_t gc_menubar_proc(window_t *win, uint32_t msg,
                         uint32_t wparam, void *lparam) {
  if (msg == evCommand &&
      (HIWORD(wparam) == kMenuBarNotificationItemClick ||
       HIWORD(wparam) == kAcceleratorNotification)) {
    (void)gc_execute_action(LOWORD(wparam));
    return true;
  }
  return win_menubar(win, msg, wparam, lparam);
}

#ifndef BUILD_AS_GEM
result_t gc_ribbon_proc(window_t *win, uint32_t msg,
                        uint32_t wparam, void *lparam) {
  if (msg == evCommand &&
      (HIWORD(wparam) == btnClicked || HIWORD(wparam) == kMenuBarNotificationItemClick ||
       HIWORD(wparam) == kAcceleratorNotification)) {
    (void)gc_execute_action(LOWORD(wparam));
    return true;
  }
  return win_ribbon(win, msg, wparam, lparam);
}
#endif

result_t gc_toolbar_proc(window_t *win, uint32_t msg,
                        uint32_t wparam, void *lparam) {
  (void)lparam;
  if (msg == evCommand && HIWORD(wparam) == btnClicked) {
    (void)gc_execute_action(LOWORD(wparam));
    return true;
  }
  return false;
}

void gc_create_menubar(void) {
  gc_state_t *gc = g_gc;
  if (!gc) return;

#ifdef BUILD_AS_GEM
  // The shell owns the menu row; contribute menus to it and dock only the toolbar.
  gc->menubar_win = set_app_menu(gc_menubar_proc, kGCMenus, kGCMenuCount,
                                 gc_handle_command, gc->hinstance);
  gc->chrome_win  = create_application_chrome("Git Client Chrome", NULL, NULL, 0,
                                              gc_toolbar_proc, &gitclient_application_toolbar,
                                              gc->hinstance);
#else
  gc->chrome_win  = create_ribbon_chrome("Git Client Chrome", gc_ribbon_proc, &gitclient_ribbon,
                                         gc_toolbar_proc, gc->hinstance);
  gc->menubar_win = app_chrome_ribbon(gc->chrome_win);
  if (!gc->menubar_win)
    gc->menubar_win = set_app_menu(gc_menubar_proc, kGCMenus, kGCMenuCount,
                                   gc_handle_command, gc->hinstance);
#endif
  gc->toolbar_win = app_chrome_toolbar(gc->chrome_win);

  gc->accel = load_accelerators(gitclient_default_accels,
                                gitclient_default_accel_count);
  if (gc->menubar_win && gc->accel)
    send_message(gc->menubar_win, kMenuBarMessageSetAccelerators,
                 0, gc->accel);
#ifndef BUILD_AS_GEM
  // Every menu goes to the operating system's menu bar where it has one; the ribbon keeps the rest.
  if (gc->menubar_win)
    send_message(gc->menubar_win, kMenuBarMessageSetMenus, kGCMenuCount, (void *)kGCMenus);
#endif
}

void gc_handle_command_impl(uint16_t id) {
  gc_state_t *gc = g_gc;
  if (!gc) return;

  GC_LOG("gc_handle_command: id=%d", (int)id);

  switch (id) {
    case ID_VIEW_NEXT_PANE: case ID_VIEW_NEXT_TAB: case ID_VIEW_MOVE_TAB:
    case ID_VIEW_CLOSE_TAB: case ID_VIEW_SHOW_CLOSED_VIEWS:
    case ID_VIEW_SPLIT_LEFT: case ID_VIEW_SPLIT_RIGHT: case ID_VIEW_SPLIT_UP: case ID_VIEW_SPLIT_DOWN:
      gc_pane_command(id);
      break;
    case ID_VIEW_WINDOW_MODE:
      if (window_is_maximized(gc->main_win)) restore_window(gc->main_win);
      else maximize_window(gc->main_win);
      break;
    case ID_VIEW_OVERVIEW:
      gc_set_view_mode(GC_TAB_OVERVIEW);
      break;
    case ID_VIEW_CHANGES: gc_set_view_mode(GC_TAB_CHANGES); break;
    case ID_VIEW_HISTORY: gc_set_view_mode(GC_TAB_HISTORY); break;
    case ID_VIEW_GITHUB:  gc_set_view_mode(GC_TAB_GITHUB);  break;
    case ID_VIEW_AGENTS:  gc_set_view_mode(GC_TAB_AGENTS);  break;
    case ID_GITHUB_ISSUES: case ID_GITHUB_PULLS:
      if (gc->tab != GC_TAB_GITHUB) gc_set_view_mode(GC_TAB_GITHUB);
      page_github_focus(id == ID_GITHUB_PULLS);
      break;
    case ID_AGENTS_START_BATCH: case ID_AGENTS_OUTPUT: case ID_AGENTS_STOP: case ID_AGENTS_RUN_REVIEWED:
      gc_agents_action(id);
      break;
    case ID_VIEW_ALL_COMMITS:
      gc_set_view_mode(GC_TAB_HISTORY);
      if (!gc_reload_history_log("--all"))
        message_box(gc->main_win, ui_tr("Could not load the full commit graph."), ui_tr("All Commits"), MB_OK);
      break;
    case ID_VIEW_REFLOG:
      gc_show_reflog_dialog(gc->main_win);
      break;
    case ID_VIEW_WORKTREES:
      gc_show_worktrees_dialog(gc->main_win);
      break;
    case ID_VIEW_SPLIT_DIFF:
      gc_diff_set_split(!gc->split_diff);
      break;
    case ID_FILE_OPEN_REPO: {
      char path[512] = {0};
      openfilename_t ofn = {0};
      ofn.lStructSize = sizeof(ofn);
      ofn.lpstrFile   = path;
      ofn.nMaxFile    = sizeof(path);
      ofn.Flags       = OFN_PICKFOLDER;
      if (get_folder_name(&ofn))
        gc_add_repo(path);
      break;
    }
    case ID_FILE_OPEN_WORKSPACE: {
      char path[512] = {0};
      openfilename_t ofn = {0};
      ofn.lStructSize  = sizeof(ofn);
      ofn.hwndOwner    = gc->main_win;
      ofn.lpstrFile    = path;
      ofn.nMaxFile     = sizeof(path);
      ofn.lpstrFilter  = "Git Client Workspace\0*.gitworkspace\0All Files\0*.*\0";
      ofn.nFilterIndex = 1;
      ofn.Flags        = OFN_FILEMUSTEXIST;
      if (get_open_filename(&ofn)) gc_workspace_open(path, true);
      break;
    }
    case ID_FILE_SAVE_WORKSPACE: {
      if (gc->workspace_file[0]) {
        if (!gc_workspace_save(gc->workspace_file))
          message_box(gc->main_win, ui_tr("Could not save the workspace."), ui_tr("Save Workspace"), MB_OK);
        break;
      }
      char path[512];
      snprintf(path, sizeof(path), "workspace.gitworkspace");
      openfilename_t ofn = {0};
      ofn.lStructSize  = sizeof(ofn);
      ofn.hwndOwner    = gc->main_win;
      ofn.lpstrFile    = path;
      ofn.nMaxFile     = sizeof(path);
      ofn.lpstrFilter  = "Git Client Workspace\0*.gitworkspace\0All Files\0*.*\0";
      ofn.nFilterIndex = 1;
      ofn.Flags        = OFN_OVERWRITEPROMPT;
      if (!get_save_filename(&ofn)) break;
      const char *base = path;
      for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
      if (!strchr(base, '.')) {
        size_t len = strlen(path);
        if (len + strlen(".gitworkspace") >= sizeof(path)) {
          message_box(gc->main_win, ui_tr("Could not save the workspace."), ui_tr("Save Workspace"), MB_OK);
          break;
        }
        memcpy(path + len, ".gitworkspace", strlen(".gitworkspace") + 1);
      }
      if (!gc_workspace_save(path))
        message_box(gc->main_win, ui_tr("Could not save the workspace."), ui_tr("Save Workspace"), MB_OK);
      break;
    }
    case ID_FILE_CLONE:
      if (gc->main_win) gc_show_clone_dialog(gc->main_win);
      break;
    case ID_FILE_REPOSITORIES:
      gc_show_repositories_dialog(gc->main_win);
      break;
    case ID_FILE_OPEN_CHECKOUT:
    case ID_FILE_REMOVE_REPO:
      if (gc->tab != GC_TAB_OVERVIEW) { gc_set_view_mode(GC_TAB_OVERVIEW); break; }
      if (id == ID_FILE_OPEN_CHECKOUT) gc_overview_open_selected();
      else gc_overview_remove_selected();
      break;
    case ID_FILE_NEW_REPO:
      gc_show_create_repo_dialog(gc->main_win);
      break;
    case ID_FILE_QUIT:
      ui_request_quit();
      break;
    case ID_REPO_REFRESH:
      gc_refresh_all();
      break;
    case ID_REPO_SEARCH:
      if (gc->main_win) gc_show_search_dialog(gc->main_win);
      break;
    case ID_REPO_IDENTITY:
      gc_show_identity_dialog(gc->main_win);
      break;
    case ID_REPO_TERMINAL:
      if (gc->repo) {
        char cmd[600];
#ifdef __APPLE__
        snprintf(cmd, sizeof(cmd), "open -a Terminal \"%s\"", git_repo_path(gc->repo));
#else
        snprintf(cmd, sizeof(cmd), "xterm -e 'cd \"%s\" && bash' &", git_repo_path(gc->repo));
#endif
        (void)system(cmd);
      }
      break;
    case ID_BRANCH_NEW:
      if (gc->main_win) gc_show_new_branch_dialog(gc->main_win);
      break;
    case ID_BRANCH_CHECKOUT:
      gc_show_switch_branch_dialog(gc->main_win);
      break;
    case ID_BRANCH_MERGE:
    case ID_BRANCH_REBASE:
    case ID_BRANCH_REBASE_DEFAULT: {
      char name[256] = {0}, err[700] = {0};
      const char *title = ui_tr(id == ID_BRANCH_MERGE ? "Merge" : "Rebase");
      bool ok;
      if (id == ID_BRANCH_REBASE_DEFAULT) ok = gc_rebase_onto_default(name, sizeof(name), err, sizeof(err));
      else {
        db_branch_t branch;
        if (gc->tab != GC_TAB_HISTORY || !gc_selected_branch(&branch) || branch.is_current) {
          gc_set_view_mode(GC_TAB_HISTORY);
          message_box(gc->main_win, ui_tr("Select a branch in History first."), title, MB_OK);
          break;
        }
        ok = id == ID_BRANCH_MERGE ? gc_merge_branch(branch.name, err, sizeof(err)) : gc_rebase_onto(branch.name, err, sizeof(err));
      }
      gc_refresh_all();
      git_operation_t op;
      if (!ok && git_get_operation(gc->repo, &op) && op.kind != GIT_OP_NONE) gc_set_view_mode(GC_TAB_CHANGES);   // stopped: resolve there
      else if (!ok) message_box(gc->main_win, err[0] ? err : ui_tr("The operation failed."), title, MB_OK);
      break;
    }
    case ID_BRANCH_CONTINUE:
    case ID_BRANCH_SKIP:
    case ID_BRANCH_ABORT: {
      git_operation_t op;
      if (!gc->repo || !git_get_operation(gc->repo, &op) || op.kind == GIT_OP_NONE) {
        message_box(gc->main_win, ui_tr("No rebase, merge or cherry-pick is in progress."), ui_tr("Continue"), MB_OK);
        break;
      }
      char prompt[700], err[700] = {0};
      if (id == ID_BRANCH_SKIP) {
        if (op.kind == GIT_OP_MERGE) { message_box(gc->main_win, ui_tr("A merge has no commit to skip. Continue or abort it."), ui_tr("Skip Commit"), MB_OK); break; }
        if (op.subject[0]) snprintf(prompt, sizeof(prompt), ui_tr("Leave out \"%s\" and go on with the next commit?"), op.subject);
        else snprintf(prompt, sizeof(prompt), "%s", ui_tr("Leave out this commit and go on with the next one?"));
        if (message_box(gc->main_win, prompt, ui_tr("Skip Commit"), MB_YESNO) != IDYES) break;
      }
      if (id == ID_BRANCH_ABORT) {
        const char *what = op.kind == GIT_OP_REBASE ? ui_tr("Abort the rebase and put the branch back as it was before?") :
                           op.kind == GIT_OP_MERGE  ? ui_tr("Abort the merge and put the branch back as it was before?") :
                                                      ui_tr("Abort and put the branch back as it was before?");
        if (message_box(gc->main_win, what, ui_tr("Abort"), MB_YESNO) != IDYES) break;
      }
      bool ok = id == ID_BRANCH_CONTINUE ? gc_operation_continue(err, sizeof(err)) :
                id == ID_BRANCH_SKIP     ? gc_operation_skip(err, sizeof(err)) : gc_operation_abort(err, sizeof(err));
      gc_refresh_all();
      git_operation_t after;
      bool stopped_again = !ok && git_get_operation(gc->repo, &after) && after.kind != GIT_OP_NONE && after.step != op.step;
      if (!ok && !stopped_again)
        message_box(gc->main_win, err[0] ? err : ui_tr("The operation failed."),
                    ui_tr(id == ID_BRANCH_CONTINUE ? "Continue" : id == ID_BRANCH_SKIP ? "Skip Commit" : "Abort"), MB_OK);
      break;
    }
    case ID_BRANCH_RENAME:
    case ID_BRANCH_DELETE: {
      db_branch_t branch;
      const char *title = ui_tr(id == ID_BRANCH_RENAME ? "Rename Branch" : "Delete");
      if (gc->tab != GC_TAB_HISTORY || !gc_selected_branch(&branch) || branch.is_remote) {
        gc_set_view_mode(GC_TAB_HISTORY);
        message_box(gc->main_win, ui_tr("Select a local branch in History first."), title, MB_OK);
        break;
      }
      if (id == ID_BRANCH_RENAME) {
        gc_show_rename_branch_dialog(gc->main_win, branch.name);
        break;
      }
      if (branch.is_current) {
        message_box(gc->main_win, ui_tr("Cannot delete the current branch."), title, MB_OK);
        break;
      }
      char prompt[512];
      snprintf(prompt, sizeof(prompt), ui_tr("Delete local branch \"%s\"?"), branch.name);
      if (message_box(gc->main_win, prompt, title, MB_YESNO) != IDYES) break;
      if (gc_delete_branch(branch.name)) gc_refresh_all();
      else message_box(gc->main_win, ui_tr("Git refused to delete this branch. Check that it is merged and not in use by another worktree."), title, MB_OK);
      break;
    }
    case ID_BRANCH_DELETE_MERGED: {
      if (!gc->repo) break;
      if (message_box(gc->main_win,
            "Delete local branches already merged into the default branch?\n"
            "The current branch and main/master are kept.",
            "Delete Merged", MB_YESNO) != IDYES)
        break;
      int n = gc_delete_merged_branches();
      if (n < 0)
        message_box(gc->main_win, ui_tr("Could not determine the default branch (origin/HEAD, main or master)."), ui_tr("Delete Merged"), MB_OK);
      else {
        char msg[128];
        if (n == 1) snprintf(msg, sizeof(msg), "%s", ui_tr("Deleted 1 merged branch."));
        else snprintf(msg, sizeof(msg), ui_tr("Deleted %d merged branches."), n);
        message_box(gc->main_win, msg, ui_tr("Delete Merged"), MB_OK);
        gc_refresh_all();
      }
      break;
    }
    case ID_TAG_CREATE:
      if (gc->main_win) gc_show_create_tag_dialog(gc->main_win);
      break;
    case ID_TAG_DELETE: {
      if (!gc->repo || !gc->tags_win) break;
      int sel = (int)send_message(gc->tags_win, RVM_GETSELECTION, 0, NULL);
      if (sel < 0) {
        message_box(gc->main_win, ui_tr("No tag selected."), ui_tr("Delete Tag"), MB_OK);
        break;
      }
      result_node_t *rows = (result_node_t *)send_db_message(
        gc->history_db, dbFetch, MAKEDWORD(ID_DB_TAGS, 0), (void *)(intptr_t)0);
      int row = 0;
      const char *tag_name = NULL;
      for (result_node_t *n = rows; n; n = n->next, row++) {
        if (row == sel) {
          db_tag_t *tag = *(db_tag_t **)n->data;
          tag_name = tag ? tag->name : NULL;
          break;
        }
      }
      if (!tag_name) { free_result_list(rows); break; }
      char msg[320];
      snprintf(msg, sizeof(msg), ui_tr("Delete tag \"%s\"?"), tag_name);
      if (message_box(gc->main_win, msg, ui_tr("Delete Tag"), MB_YESNO) == IDYES) {
        if (!gc_delete_tag(tag_name))
          message_box(gc->main_win, ui_tr("Failed to delete tag."), ui_tr("Delete Tag"), MB_OK);
        else gc_refresh_all();
      }
      free_result_list(rows);
      break;
    }
    case ID_TAG_PUSH:
      gc_push_tags();
      break;
    case ID_COMMIT_COMMIT: {   // the commit box on Changes is the one place to write a commit
      if (!gc->main_win) break;
      gc_set_view_mode(GC_TAB_CHANGES);
      window_t *summary = get_window_item(gc->main_win, ID_CHANGES_PAGE_COMMIT_SUMMARY);
      if (summary) set_focus(summary);
      break;
    }
    case ID_COMMIT_COMMIT_NOW:
      if (!gc->main_win) break;
      if (gc->tab != GC_TAB_CHANGES) gc_set_view_mode(GC_TAB_CHANGES);
      if (!page_changes_commit()) {
        window_t *summary = get_window_item(gc->main_win, ID_CHANGES_PAGE_COMMIT_SUMMARY);
        if (summary) set_focus(summary);
      }
      break;
    case ID_COMMIT_AMEND:
      if (gc->main_win) gc_show_commit_dialog(gc->main_win, true);
      break;
    case ID_COMMIT_UNDO: {
      git_sync_status_t st = {0};
      git_get_sync_status(gc->repo, &st);
      char prompt[256];
      snprintf(prompt, sizeof(prompt), "%s", st.ahead == 0 && st.upstream[0]
               ? ui_tr("Undo the last commit and keep its changes staged?\nThe commit may already be published.")
               : ui_tr("Undo the last commit and keep its changes staged?"));
      if (message_box(gc->main_win, prompt, ui_tr("Undo Commit"), MB_YESNO) == IDYES) {
        if (gc_undo_commit()) gc_refresh_all();
        else message_box(gc->main_win, ui_tr("Undo failed."), ui_tr("Undo Commit"), MB_OK);
      }
      break;
    }
    case ID_COMMIT_STASH:
      gc_stash();
      gc_refresh_all();
      break;
    case ID_COMMIT_STASH_POP:
      gc_stash_pop();
      gc_refresh_all();
      break;
    case ID_COMMIT_DISCARD:
      if (message_box(gc->main_win,
                       ui_tr("Discard all uncommitted changes?\nThey are kept as a stash named \"Discarded changes\", so Pop Stash brings them back."),
                       ui_tr("Discard Changes"), MB_YESNO) == IDYES) {
        gc_discard_all();
        gc_refresh_all();
      }
      break;
    case ID_FILES_STAGE:
    case ID_FILES_UNSTAGE:
    case ID_FILES_DISCARD: {
      if (gc->tab != GC_TAB_CHANGES) { gc_set_view_mode(GC_TAB_CHANGES); break; }
      db_file_t *file = gc->files_win ? (db_file_t *)(intptr_t)send_message(
        gc->files_win, tvGetSelectedRecord, 0, NULL) : NULL;
      if (!file) { message_box(gc->main_win, ui_tr("No file selected."), ui_tr("File"), MB_OK); break; }
      if (id == ID_FILES_DISCARD) {
        char prompt[640]; snprintf(prompt, sizeof(prompt),
          ui_tr("Discard the uncommitted changes to \"%s\"?\nThey are kept as a stash, so Pop Stash brings them back."), file->path);
        if (message_box(gc->main_win, prompt, ui_tr("Discard File"), MB_YESNO) != IDYES) break;
      }
      bool ok = id == ID_FILES_STAGE   ? gc_stage_file(file->path) :
                id == ID_FILES_UNSTAGE ? gc_unstage_file(file->path) :
                                         gc_discard_file(file->path);
      if (ok) gc_refresh_all();
      else message_box(gc->main_win, ui_tr("Operation failed."), ui_tr("File"), MB_OK);
      break;
    }
    case ID_FILES_STAGE_ALL:
    case ID_FILES_UNSTAGE_ALL: {
      bool ok = id == ID_FILES_STAGE_ALL ? gc_stage_all() : gc_unstage_all();
      if (ok) gc_refresh_all();
      else message_box(gc->main_win, ui_tr("Operation failed."), ui_tr("Files"), MB_OK);
      break;
    }
    case ID_FILES_USE_MINE:
    case ID_FILES_USE_THEIRS:
    case ID_FILES_MARK_RESOLVED: {
      db_file_t *file = gc->changes_files_win ? (db_file_t *)(intptr_t)send_message(
        gc->changes_files_win, tvGetSelectedRecord, 0, NULL) : NULL;
      const char *title = ui_tr("Resolve Conflict");
      if (!file || file->status[0] != 'U') { message_box(gc->main_win, ui_tr("Select a conflicted file in Changes first."), title, MB_OK); break; }
      char err[700] = {0};
      bool ok = id == ID_FILES_MARK_RESOLVED ? gc_conflict_mark_resolved(file->path, err, sizeof(err))
                                             : gc_conflict_use_version(file->path, id == ID_FILES_USE_MINE, err, sizeof(err));
      if (!ok) message_box(gc->main_win, err[0] ? err : ui_tr("The operation failed."), title, MB_OK);
      gc_refresh_all();
      break;
    }
    case ID_FILES_REVEAL: {
      db_file_t *file = gc->files_win ? (db_file_t *)(intptr_t)send_message(
        gc->files_win, tvGetSelectedRecord, 0, NULL) : NULL;
      if (!file || strchr(gc->repo_path, '"') || strchr(file->path, '"')) break;
      char full[1100], cmd[1300]; snprintf(full, sizeof(full), "%s/%s", gc->repo_path, file->path);
#ifdef __APPLE__
      snprintf(cmd, sizeof(cmd), "open -R \"%s\"", full);
#elif defined(_WIN32)
      snprintf(cmd, sizeof(cmd), "explorer /select,\"%s\"", full);
#else
      char *slash = strrchr(full, '/'); if (slash) *slash = 0;
      snprintf(cmd, sizeof(cmd), "xdg-open \"%s\"", full);
#endif
      (void)system(cmd); break;
    }
    case ID_COMMIT_STASH_DROP: {
      db_stash_t *stash = gc->stash_win ? (db_stash_t *)(intptr_t)send_message(
        gc->stash_win, tvGetSelectedRecord, 0, NULL) : NULL;
      if (!stash) { message_box(gc->main_win, ui_tr("No stash selected."), ui_tr("Drop Stash"), MB_OK); break; }
      char prompt[160]; snprintf(prompt, sizeof(prompt), ui_tr("Drop %s?"), stash->ref);
      if (message_box(gc->main_win, prompt, ui_tr("Drop Stash"), MB_YESNO) == IDYES) {
        if (gc_stash_drop(stash->ref)) gc_refresh_all();
        else message_box(gc->main_win, ui_tr("Drop failed."), ui_tr("Drop Stash"), MB_OK);
      }
      break;
    }
    case ID_REMOTE_SYNC:
      if (gc_sync()) gc_refresh_all();
      else message_box(gc->main_win,
        ui_tr("Sync failed. Check the remote, upstream, and working tree."), ui_tr("Sync"), MB_OK);
      break;
    case ID_REMOTE_FETCH_ALL: gc_overview_fetch_all(); break;
    case ID_REMOTE_FETCH:
      if (gc->main_win) gc_show_push_pull_dialog(gc->main_win, GIT_OP_FETCH);
      break;
    case ID_REMOTE_PULL:
      if (gc->main_win) gc_show_push_pull_dialog(gc->main_win, GIT_OP_PULL);
      break;
    case ID_REMOTE_PUSH:
      if (gc->main_win) gc_show_push_pull_dialog(gc->main_win, GIT_OP_PUSH);
      break;
    case ID_REMOTE_MANAGE:
      if (gc->main_win) gc_show_remote_dialog(gc->main_win);
      break;
    case ID_REMOTE_PRUNE:
      if (!gc->repo) break;
      if (gc_prune_remote(NULL)) {
        message_box(gc->main_win, ui_tr("Pruned stale remote-tracking branches."), ui_tr("Prune"), MB_OK);
        gc_refresh_all();
      } else {
        message_box(gc->main_win, ui_tr("Prune failed. Add a remote first."), ui_tr("Prune"), MB_OK);
      }
      break;
    case ID_HELP_TOPICS: {
      char path[4096];
      int n = snprintf(path, sizeof(path), "%s/../share/gitclient/gitclient.ohlp", ui_get_exe_dir());
      if (n > 0 && (size_t)n < sizeof(path)) help_open(gc->main_win, path, NULL);
      break;
    }
    case ID_HELP_TUTORIAL_CHANGES:
    case ID_HELP_TUTORIAL_HISTORY:
      if (!gc->repo) {
        message_box(gc->main_win, ui_tr("Open a repository to start this tutorial."), ui_tr("Tutorials"), MB_OK);
      } else if (id == ID_HELP_TUTORIAL_CHANGES) {
        gc_set_view_mode(GC_TAB_CHANGES);
        tutorial_start(gc->main_win, &gitclient_review_changes_tutorial);
      } else {
        gc_set_view_mode(GC_TAB_HISTORY);
        tutorial_start(gc->main_win, &gitclient_explore_history_tutorial);
      }
      break;
    case ID_HELP_ABOUT:
      gc_show_about_dialog(gc->main_win);
      break;
    default:
      break;
  }
}
