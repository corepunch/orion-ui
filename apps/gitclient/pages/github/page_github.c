// GitHub page — hosts the issues and pull-request table views.
// The database adaptor (github_database_proc) lives in datasource/github_database_proc.c.

#include "page_github.h"

// ──────────────────────────────────────────────────────────────────────────────
// Page window proc — captures outlets on evCreate.
// ──────────────────────────────────────────────────────────────────────────────

result_t page_github_proc(window_t *win, uint32_t msg,
                           uint32_t wparam, void *lparam) {
  (void)wparam; (void)lparam;
  if (msg != evCreate) return false;

  gc_state_t *gc = g_gc;
  if (!gc) return false;
  gc->github_page_win = win;

  gc->github_issues_win = get_window_item(win, ID_GITHUB_PAGE_ISSUES);
  gc->github_pulls_win  = get_window_item(win, ID_GITHUB_PAGE_PULLS);

  if (gc->github_issues_win && gc->github_db)
    send_message(gc->github_issues_win, evSetDatabase, 0, gc->github_db);
  if (gc->github_pulls_win && gc->github_db)
    send_message(gc->github_pulls_win, evSetDatabase, 0, gc->github_db);

  if (gc->github_issues_win)
    send_message(gc->github_issues_win, edSetPlaceholder, 0, (void *)ui_tr("Open a repository first."));
  if (gc->github_pulls_win)
    send_message(gc->github_pulls_win, edSetPlaceholder, 0, (void *)ui_tr("Open a repository first."));

  return true;
}

// ──────────────────────────────────────────────────────────────────────────────
// Refresh — reload gh data and repopulate the table views.
// ──────────────────────────────────────────────────────────────────────────────

void page_github_refresh(void) {
  gc_state_t *gc = g_gc;
  if (!gc || !gc->github_db) return;

  if (!gc->repo) {
    send_db_message(gc->github_db, dbLoad, 0, NULL);
    if (gc->github_issues_win)
      send_message(gc->github_issues_win, edSetPlaceholder, 0, (void *)ui_tr("Open a repository first."));
    if (gc->github_pulls_win)
      send_message(gc->github_pulls_win, edSetPlaceholder, 0, (void *)ui_tr("Open a repository first."));
  } else {
    send_db_message(gc->github_db, dbLoad, 0, gc->repo);
    bool issues_ok = false, pulls_ok = false;
    if (!github_database_load_status(gc->github_db, &issues_ok, &pulls_ok))
      issues_ok = pulls_ok = false;
    if (gc->github_issues_win)
      send_message(gc->github_issues_win, edSetPlaceholder, 0,
                   (void *)ui_tr(issues_ok ? "No open issues" : "Could not load GitHub data. Check your connection and sign in with gh auth login."));
    if (gc->github_pulls_win)
      send_message(gc->github_pulls_win, edSetPlaceholder, 0,
                   (void *)ui_tr(pulls_ok ? "No open pull requests" : "Could not load GitHub data. Check your connection and sign in with gh auth login."));
  }

  if (gc->github_issues_win) send_message(gc->github_issues_win, tvRefresh, 0, NULL);
  if (gc->github_pulls_win)  send_message(gc->github_pulls_win,  tvRefresh, 0, NULL);
}

void page_github_focus(bool pulls) {
  gc_state_t *gc = g_gc;
  window_t *page = gc ? gc->github_page_win : NULL;
  if (!page || !page_show_closed_views(page)) return;

  window_t *table = pulls ? gc->github_pulls_win : gc->github_issues_win;
  window_t *panel = table ? table->parent : NULL;
  window_t *tabs = panel ? panel->parent : NULL;
  if (!table || !tabs || !is_window(tabs)) return;

  int count = (int)send_message(tabs, tcGetCount, 0, NULL);
  for (int i = 0; i < count; i++) {
    if ((window_t *)send_message(tabs, tcGetPage, (uint32_t)i, NULL) != panel) continue;
    if (send_message(tabs, tcSetSelection, (uint32_t)i, NULL)) set_focus(table);
    return;
  }
}

// ──────────────────────────────────────────────────────────────────────────────
// Event delegation — no complex routing needed yet.
// ──────────────────────────────────────────────────────────────────────────────

bool page_github_handle(window_t *main_win, uint32_t msg,
                         uint32_t wparam, void *lparam) {
  (void)main_win; (void)msg; (void)wparam; (void)lparam;
  return false;
}
