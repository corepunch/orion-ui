#ifndef __GITCLIENT_H__
#define __GITCLIENT_H__

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include <orion/ui.h>
#include "components/diff_view.h"
#include "gc_launch.h"
#include <orion/user/accel.h>

#include "build/generated/apps/gitclient/gitclient.h"

#ifndef GITCLIENT_DEBUG
#define GITCLIENT_DEBUG 0
#endif

#if GITCLIENT_DEBUG
#define GC_LOG(...) do { fprintf(stderr, "[gitclient] " __VA_ARGS__); fputc('\n', stderr); axLog("[gitclient] " __VA_ARGS__); } while (0)
#else
#define GC_LOG(...) ((void)0)
#endif

static const char *gc_status_label(char c) {
  switch (c) {
    case 'M': return "Modified";
    case 'A': return "Added";
    case 'D': return "Deleted";
    case 'R': return "Renamed";
    case 'C': return "Copied";
    case 'U': return "Conflicted";
    case '?': return "Untracked";
    case 'T': return "Type changed";
    default:  return "";
  }
}

#define SCREEN_W 1024
#define SCREEN_H 768
#define evGitOpDone (evUser + 500)
#define evOpenRepo  (evUser + 501)
#define evRepoLoaded      (evUser + 503)   // lparam = git_repo_snapshot_t* (owned by the receiver)
#define evSyncStatusLoaded (evUser + 504)  // lparam = git_sync_result_t* (owned by the receiver)
#define evWorkspaceLoaded (evUser + 502)   // lparam = git_workspace_result_t* (owned by the receiver; NULL = the load failed)

typedef struct { char hash[41]; char author[64]; char date[20]; char subject[256]; } git_commit_t;
typedef struct {
  char path[512]; char orig_path[512]; char status; char index_status; char worktree_status;
  bool staged; bool untracked; bool conflicted;
} git_file_status_t;
typedef struct {
  char head[256]; char upstream[256]; char remote[256];
  int ahead, behind; bool detached, initial, gone, dirty;
} git_sync_status_t;
typedef struct {
  char name[256]; char hash[41]; char activity[32]; char kind[16];
  bool is_current; bool is_remote; bool is_default; bool is_remote_only;
} git_branch_t;
typedef struct { char name[256]; char hash[41]; char date[20]; } git_tag_t;
typedef struct { char ref[64]; char message[512]; char branch[256]; } git_stash_t;
typedef struct git_repo_s git_repo_t;

// A multi-step git operation the checkout is in the middle of (.git/rebase-merge, MERGE_HEAD, ...).
typedef enum { GIT_OP_NONE, GIT_OP_REBASE, GIT_OP_MERGE, GIT_OP_CHERRY_PICK, GIT_OP_REVERT } git_op_kind_t;
typedef struct {
  git_op_kind_t kind;
  int step, steps;              // rebase: the commit being replayed and how many there are (0 when unknown)
  char branch[96];              // rebase: the branch being rebased
  char onto[96];                // rebase: what it is rebased onto; merge: what is merged in
  char subject[160];            // the commit that stopped (rebase, cherry-pick, revert) or the merge message
} git_operation_t;

#define GC_MAX_WORKTREES 16
#define GC_MAX_CHECKOUTS 128
#define GC_WORKSPACE_MAGIC "gitclient-workspace 1"
typedef struct {
  char path[512], branch[96];
  bool linked, bare, prunable, detached;
} git_worktree_t;
typedef struct {
  char path[512], root[512], repo[96], dir[96], branch[96], upstream[96], subject[160], when[32];
  int staged, unstaged, untracked, conflicts, ahead, behind, stashes;
  int worktrees;
  bool linked, detached, no_upstream, gone, missing, initial, prunable;
} git_summary_t;
static inline bool gc_checkout_needs_attention(const git_summary_t *t) {
  return t->missing || t->conflicts || t->staged || t->unstaged || t->untracked || t->ahead || t->behind
      || t->no_upstream || t->gone || t->prunable;
}

// A launch target that ran: its tab in the Overview's terminal pane (gc_run.c).
#define GC_MAX_RUNS 16
typedef struct {
  char checkout[512], target[64];
  window_t *tab, *term;   // the tab page and its TerminalView
  bool stopping;          // Stop was asked: a second Stop kills, the exit shows no failure
} gc_run_t;

#define GC_MAX_BRANCHES 256
#define GC_MAX_COMMITS 1024
#define GC_MAX_FILES 4096
#define GC_MAX_DIFF_SIZE 262144
#define GC_MAX_TAGS 256
#define GC_MAX_RECENT_REPOS 24

#define ID_DB_BRANCHES TABLE_BRANCHES
#define ID_DB_COMMITS TABLE_COMMITS
#define ID_DB_FILES TABLE_FILES
#define ID_DB_DIFF TABLE_DIFF
#define ID_DB_TAGS TABLE_TAGS
#define ID_DB_STASH TABLE_STASH
#define ID_DB_REMOTES TABLE_REMOTES
#define ID_DB_WORKTREES TABLE_WORKTREES
#define ID_DB_BRANCHES_ID 0
#define ID_DB_BRANCHES_NAME 1
#define ID_DB_BRANCHES_HASH 2
#define ID_DB_BRANCHES_IS_CURRENT 3
#define ID_DB_BRANCHES_IS_REMOTE 4
#define ID_DB_BRANCHES_ACTIVITY 5
#define ID_DB_BRANCHES_KIND 6
#define ID_DB_COMMITS_ID 0
#define ID_DB_COMMITS_BRANCH_ID 1
#define ID_DB_COMMITS_HASH 2
#define ID_DB_COMMITS_AUTHOR 3
#define ID_DB_COMMITS_DATE 4
#define ID_DB_COMMITS_SUBJECT 5
#define ID_DB_FILES_ID 0
#define ID_DB_FILES_COMMIT_ID 1
#define ID_DB_FILES_PATH 2
#define ID_DB_FILES_STATUS 3
#define ID_DB_FILES_STAGED 4
#define ID_DB_DIFF_ID 0
#define ID_DB_DIFF_CONTENT 1
#define ID_DB_TAGS_ID 0
#define ID_DB_TAGS_NAME 1
#define ID_DB_TAGS_HASH 2
#define ID_DB_TAGS_DATE 3
#define ID_DB_STASH_ID 0
#define ID_DB_STASH_REF 1
#define ID_DB_STASH_MESSAGE 2
#define ID_DB_STASH_BRANCH 3
#define ID_DB_REMOTES_ID 0
#define ID_DB_REMOTES_NAME 1
#define ID_DB_REMOTES_URL 2
#define ID_DB_WORKTREES_ID 0
#define ID_DB_WORKTREES_NAME 1
#define ID_DB_WORKTREES_PATH 2
#define ID_DB_WORKTREES_BRANCH 3
#define ID_DB_WORKTREES_STATUS 4
#define ID_DB_WORKTREES_IS_CURRENT 5
#define ID_DB_WORKTREES_IS_LINKED 6
#define ID_DB_WORKTREES_IS_DETACHED 7
#define ID_DB_WORKTREES_IS_PRUNABLE 8

enum {
  GC_COL_BRANCH_ID, GC_COL_BRANCH_NAME, GC_COL_BRANCH_HASH,
  GC_COL_BRANCH_IS_CURRENT, GC_COL_BRANCH_IS_REMOTE,
  GC_COL_BRANCH_ACTIVITY, GC_COL_BRANCH_KIND,   // in the record's field order: field_text_from_meta counts from GC_COL_BRANCH_ID
  GC_COL_COMMIT_ID, GC_COL_COMMIT_BRANCH_ID, GC_COL_COMMIT_HASH,
  GC_COL_COMMIT_AUTHOR, GC_COL_COMMIT_DATE, GC_COL_COMMIT_SUBJECT,
  GC_COL_FILE_ID, GC_COL_FILE_COMMIT_ID, GC_COL_FILE_PATH,
  GC_COL_FILE_STATUS, GC_COL_FILE_STAGED,
  GC_COL_DIFF_ID, GC_COL_DIFF_CONTENT,
  GC_COL_TAG_ID, GC_COL_TAG_NAME, GC_COL_TAG_HASH, GC_COL_TAG_DATE,
  GC_COL_STASH_ID, GC_COL_STASH_REF, GC_COL_STASH_MESSAGE, GC_COL_STASH_BRANCH,
  GC_COL_REMOTE_ID, GC_COL_REMOTE_NAME, GC_COL_REMOTE_URL,
  GC_COL_ISSUE_ID, GC_COL_ISSUE_NUMBER, GC_COL_ISSUE_TITLE,
  GC_COL_ISSUE_STATE, GC_COL_ISSUE_AUTHOR, GC_COL_ISSUE_CREATED_AT,
  GC_COL_PULL_ID, GC_COL_PULL_NUMBER, GC_COL_PULL_TITLE,
  GC_COL_PULL_STATE, GC_COL_PULL_AUTHOR, GC_COL_PULL_BASE,
  GC_COL_WORKTREE_ID, GC_COL_WORKTREE_NAME, GC_COL_WORKTREE_PATH, GC_COL_WORKTREE_BRANCH,
  GC_COL_WORKTREE_STATUS, GC_COL_WORKTREE_IS_CURRENT, GC_COL_WORKTREE_IS_LINKED,
  GC_COL_WORKTREE_IS_DETACHED, GC_COL_WORKTREE_IS_PRUNABLE,
};

#define gc_main_window_form gitclient_main_window_form
#define gc_overview_page_form gitclient_overview_page_form
#define gc_terminal_tab_form gitclient_terminal_tab_form
#define gc_changes_page_form gitclient_changes_page_form
#define gc_history_page_form gitclient_history_page_form
#define gc_github_page_form gitclient_github_page_form
#define gc_commit_dialog_form gitclient_commit_dialog_form
#define gc_new_branch_dialog_form gitclient_new_branch_dialog_form
#define gc_clone_dialog_form gitclient_clone_dialog_form
#define gc_remote_dialog_form gitclient_remote_dialog_form
#define gc_search_dialog_form gitclient_search_dialog_form
#define gc_create_tag_dialog_form gitclient_create_tag_dialog_form
#define gc_push_pull_dialog_form gitclient_push_pull_dialog_form
#define gc_branch_rename_dialog_form gitclient_branch_rename_dialog_form
#define gc_database_schema gitclient_database_schema
#define gc_database_api gitclient_database_api

enum { GC_TAB_OVERVIEW, GC_TAB_CHANGES, GC_TAB_HISTORY, GC_TAB_GITHUB, GC_TAB_AGENTS };
typedef enum { GIT_OP_FETCH, GIT_OP_PULL, GIT_OP_PUSH, GIT_OP_CLONE, GIT_OP_GENERIC } git_op_t;
typedef struct { git_op_t op; bool success; char output[4096]; } git_async_result_t;

typedef struct {
  git_repo_t *repo;
  char repo_path[512];
  database_t *changes_db;
  database_t *history_db;
  database_t *github_db;
  int selected_commit;
  int selected_file;
  char clone_path[512];
  char recent_repos[GC_MAX_RECENT_REPOS][512];
  int recent_repo_count;
  window_t *main_win;
  window_t *menubar_win;
  window_t *chrome_win;
  window_t *toolbar_win;
  window_t *overview_page_win;
  window_t *filter_win;
  window_t *checkouts_win;
  window_t *targets_win;
  window_t *run_button_win;
  window_t *terminal_button_win;
  window_t *save_launch_button_win;
  window_t *terminal_tabs_win;
  bool terminal_shown;
  gc_run_t runs[GC_MAX_RUNS];
  int run_count;
  database_t *workspace_db;
  struct gc_agents_s *agents;
  window_t *agents_page_win;
  database_t *agent_queue_db;
  bool attention_only;
  window_t *changes_page_win;
  window_t *history_page_win;
  window_t *github_page_win;
  window_t *files_win;
  window_t *diff_win;
  window_t *changes_files_win;
  window_t *changes_diff_win;
  window_t *branches_win;
  window_t *tags_win;
  window_t *stash_win;
  window_t *log_win;
  window_t *history_files_win;
  window_t *history_diff_win;
  window_t *github_issues_win;
  window_t *github_pulls_win;
  accel_table_t *accel;
  hinstance_t hinstance;
  bool history_mode;
  int tab;
  git_summary_t checkouts[GC_MAX_CHECKOUTS];
  int checkout_count;
  bool fetching_all;
  bool repo_loading, repo_stale;           // a repository load is running / a refresh was asked for while it ran
  bool sync_loading, sync_stale;           // same for the branch/ahead/behind status
  bool sync_loads;                         // run the loads on the calling thread (tests, scripting)
  unsigned repo_generation;                // bumped whenever another repository is opened; stale results are dropped
  git_sync_status_t sync;                  // last status read for gc->repo
  bool sync_valid;
  git_operation_t op;                      // the rebase, merge or pick in progress (kind GIT_OP_NONE when none)
  bool overview_loading, overview_stale;   // a background load is running / the workspace changed while it ran
  bool ephemeral;
  char workspace[GC_MAX_RECENT_REPOS][512];
  int workspace_count;
  char workspace_file[512];
  bool workspace_dirty;
  window_t *worktrees_win;
  int worktree_count;
  bool worktree_syncing;
  bool diff_cache_valid;
  bool split_diff;   // View > Side-by-Side Diff, for this session
  int last_diff_commit;
  int last_diff_file;
  char last_diff_path[512];
  bool last_diff_staged;
  bool last_diff_untracked;
} gc_state_t;

extern gc_state_t *g_gc;

lresult_t gitclient_db(database_t *db, uint32_t msg, uint32_t wparam, void *lparam);
lresult_t changes_database_proc(database_t *db, uint32_t msg, uint32_t wparam, void *lparam);
lresult_t github_database_proc(database_t *db, uint32_t msg, uint32_t wparam, void *lparam);

bool gc_stage_file(const char *path);
bool gc_unstage_file(const char *path);
bool gc_stage_all(void);
bool gc_unstage_all(void);
bool gc_sync(void);
bool gc_undo_commit(void);
bool gc_commit(const char *message, bool amend);
bool gc_create_branch(const char *name, const char *from, bool checkout);
bool gc_checkout_branch(const char *name);
bool gc_delete_branch(const char *name);
int  gc_delete_merged_branches(void);
bool gc_prune_remote(const char *remote);
bool gc_reload_history_log(const char *ref);
bool gc_merge_branch(const char *name, char *err, size_t err_n);
bool gc_rebase_onto(const char *branch, char *err, size_t err_n);
bool gc_rebase_onto_default(char *onto, size_t onto_n, char *err, size_t err_n);   // onto = the base it used
bool gc_operation_continue(char *err, size_t err_n);
bool gc_operation_skip(char *err, size_t err_n);
bool gc_operation_abort(char *err, size_t err_n);
bool gc_rename_branch(const char *old_name, const char *new_name);
bool gc_discard_file(const char *path);
bool gc_discard_all(void);
bool gc_stage_lines(const char *path, const struct gc_diff_state_s *diff);   // the index takes exactly the included lines
bool gc_conflict_use_version(const char *path, bool mine, char *err, size_t err_n);
bool gc_conflict_mark_resolved(const char *path, char *err, size_t err_n);
bool gc_create_tag(const char *name, const char *ref);
bool gc_delete_tag(const char *name);
void gc_push_tags(void);
bool gc_stash_drop(const char *ref);
bool gc_stash_branch(const char *name, const char *ref);
bool gc_clone_repo(const char *url, const char *path);
bool gc_init_repo(const char *path);
bool gc_add_remote(const char *name, const char *url);
bool gc_remove_remote(const char *name);
bool gc_set_remote_url(const char *name, const char *url);
void gc_stash(void);
void gc_stash_pop(void);

git_repo_t *git_repo_open(const char *path);
void git_repo_close(git_repo_t *repo);
bool git_repo_valid(git_repo_t *repo);
const char *git_repo_path(git_repo_t *repo);
bool git_repo_init_path(const char *path);
int  git_get_log(git_repo_t *repo, git_commit_t *out, int max);
int  git_get_log_ref(git_repo_t *repo, const char *ref, git_commit_t *out, int max);
int  git_get_status(git_repo_t *repo, git_file_status_t *out, int max);
bool git_get_sync_status(git_repo_t *repo, git_sync_status_t *out);
bool git_get_identity(git_repo_t *repo, char *name, int name_sz, char *email, int email_sz);
bool git_set_identity(git_repo_t *repo, const char *name, const char *email, bool global);
bool git_get_diff(git_repo_t *repo, const char *path, bool staged, char *buf, int buf_sz);
int  git_get_branches(git_repo_t *repo, git_branch_t *out, int max);
bool git_current_branch(git_repo_t *repo, char *buf, int buf_sz);
bool git_default_branch(git_repo_t *repo, char *buf, int buf_sz);
bool git_get_operation(git_repo_t *repo, git_operation_t *out);
bool git_rebase_base(git_repo_t *repo, char *buf, int buf_sz);   // the default branch's upstream when it has one, else the branch
bool git_prune_remote(git_repo_t *repo, const char *remote);
int  git_delete_merged_branches(git_repo_t *repo);
int  git_get_remotes(git_repo_t *repo, char (*out)[256], int max);
bool git_get_remote_url(git_repo_t *repo, const char *name, char *buf, int buf_sz);
int  git_get_tags(git_repo_t *repo, git_tag_t *out, int max);
int  git_get_stash(git_repo_t *repo, git_stash_t *out, int max);
int  git_worktree_list(const char *path, git_worktree_t *out, int max);
void git_worktree_label(const git_worktree_t *wt, char *out, size_t n);
bool git_path_absolute(const char *in, char *out, size_t n);
bool git_locate(const char *path, char *checkout, size_t checkout_n, char *main_root, size_t main_n);
bool git_get_summary(const char *path, const char *repo_name, bool linked, git_summary_t *out);
int  git_workspace_checkouts(char (*roots)[512], int root_count, git_summary_t *out, int max);
typedef struct { int count; git_summary_t rows[GC_MAX_CHECKOUTS]; } git_workspace_result_t;

// Everything the Changes and History databases show, read with git only (no UI state), so a worker thread can fill it.
#define GC_DB_LOAD_SNAPSHOT 1   // dbLoad wparam: lparam is a git_repo_snapshot_t instead of a git_repo_t
enum { GIT_SNAP_FILES = 1, GIT_SNAP_HISTORY = 2, GIT_SNAP_SYNC = 4, GIT_SNAP_ALL = 7 };
typedef struct {
  git_repo_t *repo;            // set by the UI thread before the databases apply it
  char path[512];
  unsigned generation;         // the open-repository generation this was started for
  int parts;
  git_sync_status_t sync;
  git_operation_t op;             // read with GIT_SNAP_FILES
  git_file_status_t files[256];   int file_count;
  git_branch_t branches[256];     int branch_count;
  git_commit_t commits[500];      int commit_count; int commit_branch;   // log of the current branch (-1 = none)
  git_tag_t tags[256];            int tag_count;
  git_stash_t stash[64];          int stash_count;
  char remotes[16][256];          char remote_urls[16][512]; int remote_count;
  git_worktree_t worktrees[GC_MAX_WORKTREES]; int worktree_count;
} git_repo_snapshot_t;
typedef struct { unsigned generation; char path[512]; git_sync_status_t sync; } git_sync_result_t;
git_repo_snapshot_t *git_repo_snapshot_read(const char *path, int parts, unsigned generation);   // heap; NULL on allocation failure
bool git_repo_snapshot_async(const char *path, int parts, unsigned generation, window_t *notify_win);
bool git_sync_status_async(const char *path, unsigned generation, window_t *notify_win);
bool git_workspace_checkouts_async(char (*roots)[512], int root_count, window_t *notify_win);
bool git_fetch_all_async(char (*roots)[512], int count, window_t *notify_win);
bool git_run_async(git_repo_t *repo, git_op_t op, const char *args[], window_t *notify_win);
bool git_run_sync(git_repo_t *repo, const char *args[], char *buf, int buf_sz);
bool git_run_sync_noedit(git_repo_t *repo, const char *args[], char *buf, int buf_sz);   // GIT_EDITOR=true: never waits on an editor
void git_async_result_free(git_async_result_t *r);

void gc_create_menubar(void);
void gc_enable_command(uint16_t id, bool enabled);
void gc_update_selection_commands(void);
void gc_handle_command(uint16_t id);
void gc_handle_command_impl(uint16_t id);
result_t gc_menubar_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t gc_toolbar_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

result_t gc_main_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
void gc_open_repo(const char *path);
void gc_open_checkout(const char *checkout, bool known);   // an already located checkout; returns before git has been read
void gc_apply_snapshot(git_repo_snapshot_t *snap);
void gc_render_status(void);
void gc_add_repo(const char *path);
void gc_update_title(void);
const char *gc_repo_display_name(const git_repo_t *repo);
bool gc_handle_open_file(const char *path);
int  gc_fill_worktree_combo(window_t *combo, const char *select_path, char (*paths)[512], int max);
void gc_refresh_all(void);       // reads the repository on a worker thread; pages update when it posts evRepoLoaded
void gc_refresh_all_sync(void);  // same, on the calling thread (tests)
void gc_repo_loaded(git_repo_snapshot_t *snap);
void gc_sync_status_loaded(git_sync_result_t *res);
void gc_show_search_dialog(window_t *parent);
void gc_show_worktrees_dialog(window_t *parent);
void gc_show_reflog_dialog(window_t *parent);
void gc_update_status(void);
void gc_set_view_mode(int tab);
bool gc_pane_command(uint16_t id);
void gc_overview_refresh(void);        // reads every checkout on a worker thread; rows update when it posts evWorkspaceLoaded
void gc_overview_refresh_sync(void);   // same, on the calling thread (tests)
void gc_overview_loaded(git_workspace_result_t *res);
void gc_overview_open(const char *path);
void gc_overview_open_selected(void);
bool gc_overview_remove_selected(void);
database_t *gc_workspace_db_create(void);
void gc_overview_fetch_all(void);
void gc_overview_status(char *out, size_t n);
bool gc_overview_handle_command(uint32_t wparam, void *lparam);
bool gc_run_start(const char *checkout, const char *target, const char *command);
bool gc_run_stop(const char *checkout, const char *target);
bool gc_run_is_running(const char *checkout, const char *target);
bool gc_run_result(const char *checkout, const char *target, int *exit_code);
bool gc_run_reveal(const char *checkout, const char *target);
void gc_run_show_terminal(bool show);
void gc_run_sync_targets(void);
bool gc_run_handle_command(uint32_t wparam, void *lparam);
void gc_diff_set_text(window_t *win, const char *text);   // plain unified diff; the view parses it
void gc_diff_set_split(bool split);                       // every diff view: old and new side by side, or unified
result_t gc_page_overview_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
void gc_recent_load(void);
void gc_recent_save(void);
void gc_recent_add(const char *path);
#if defined(GITCLIENT_APP_STORE) && defined(__APPLE__)
bool gc_store_configure_git(void);
bool gc_store_access_ensure(const char *path);
bool gc_store_access_restore(const char *path);
bool gc_store_access_authorize(const char *path);
void gc_store_access_prune(char (*paths)[512], int count);
void gc_store_access_shutdown(void);
#endif
bool gc_workspace_file_is(const char *path);
int  gc_workspace_read(const char *file, char (*out)[512], int max);
bool gc_workspace_write(const char *file, char (*paths)[512], int count);
bool gc_workspace_add(const char *path);
bool gc_workspace_remove(const char *path);
bool gc_workspace_open(const char *file, bool confirm);
bool gc_workspace_save(const char *file);
bool gc_workspace_unsaved(void);
void gc_show_repositories_dialog(window_t *parent);
void gc_show_create_repo_dialog(window_t *parent);
void gc_show_identity_dialog(window_t *parent);
void gc_diff_refresh(void);
void gc_diff_invalidate(void);
result_t page_changes_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
bool page_changes_handle(window_t *main_win, uint32_t msg, uint32_t wparam, void *lparam);
result_t page_history_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
bool page_history_handle(window_t *main_win, uint32_t msg, uint32_t wparam, void *lparam);
result_t page_github_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
bool page_github_handle(window_t *main_win, uint32_t msg, uint32_t wparam, void *lparam);
void page_github_refresh(void);
bool gc_show_commit_dialog(window_t *parent, bool amend);
bool gc_show_new_branch_dialog(window_t *parent);
bool gc_show_switch_branch_dialog(window_t *parent);
bool gc_show_rename_branch_dialog(window_t *parent, const char *cur_name);
void gc_show_create_tag_dialog(window_t *parent);
void gc_show_push_pull_dialog(window_t *parent, git_op_t op);
void gc_show_clone_dialog(window_t *parent);
void gc_show_remote_dialog(window_t *parent);
void gc_show_about_dialog(window_t *parent);

#endif
