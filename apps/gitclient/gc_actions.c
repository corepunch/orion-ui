// Canonical action dispatch for gitclient.

#include "gc_actions.h"

static const char *gc_action_name(uint16_t id) {
  for (int i = 0; i < gitclient_action_meta_count; i++)
    if (gitclient_action_meta[i].id == id) return gitclient_action_meta[i].name;
  return "(unknown)";
}

static bool gc_action_has_handler(uint16_t id) {
  switch (id) {
    case ID_FILE_OPEN_REPO: case ID_FILE_OPEN_WORKSPACE: case ID_FILE_SAVE_WORKSPACE:
    case ID_FILE_REPOSITORIES: case ID_FILE_REMOVE_REPO: case ID_FILE_NEW_REPO:
    case ID_FILE_CLONE: case ID_FILE_QUIT: case ID_FILE_OPEN_CHECKOUT:
    case ID_GITHUB_ISSUES: case ID_GITHUB_PULLS:
    case ID_REPO_REFRESH: case ID_REPO_SEARCH: case ID_REPO_IDENTITY:
    case ID_REPO_TERMINAL:
    case ID_VIEW_WINDOW_MODE: case ID_VIEW_OVERVIEW: case ID_VIEW_CHANGES: case ID_VIEW_HISTORY: case ID_VIEW_GITHUB: case ID_VIEW_AGENTS:
    case ID_AGENTS_START_BATCH: case ID_AGENTS_OUTPUT: case ID_AGENTS_STOP: case ID_AGENTS_RUN_REVIEWED:
    case ID_VIEW_NEXT_PANE: case ID_VIEW_NEXT_TAB: case ID_VIEW_MOVE_TAB:
    case ID_VIEW_CLOSE_TAB: case ID_VIEW_SHOW_CLOSED_VIEWS:
    case ID_VIEW_SPLIT_LEFT: case ID_VIEW_SPLIT_RIGHT: case ID_VIEW_SPLIT_UP: case ID_VIEW_SPLIT_DOWN:
    case ID_VIEW_ALL_COMMITS: case ID_VIEW_REFLOG: case ID_VIEW_WORKTREES: case ID_VIEW_SPLIT_DIFF:
    case ID_BRANCH_NEW: case ID_BRANCH_CHECKOUT: case ID_BRANCH_MERGE:
    case ID_BRANCH_REBASE: case ID_BRANCH_REBASE_DEFAULT: case ID_BRANCH_CONTINUE: case ID_BRANCH_SKIP: case ID_BRANCH_ABORT:
    case ID_BRANCH_DELETE: case ID_BRANCH_DELETE_MERGED: case ID_BRANCH_RENAME:
    case ID_COMMIT_COMMIT: case ID_COMMIT_COMMIT_NOW: case ID_COMMIT_AMEND: case ID_COMMIT_UNDO:
    case ID_COMMIT_STASH: case ID_COMMIT_STASH_POP: case ID_COMMIT_STASH_DROP:
    case ID_COMMIT_DISCARD:
    case ID_FILES_STAGE: case ID_FILES_UNSTAGE: case ID_FILES_STAGE_ALL:
    case ID_FILES_UNSTAGE_ALL: case ID_FILES_REVEAL: case ID_FILES_DISCARD:
    case ID_FILES_USE_MINE: case ID_FILES_USE_THEIRS: case ID_FILES_MARK_RESOLVED:
    case ID_REMOTE_SYNC: case ID_REMOTE_FETCH: case ID_REMOTE_FETCH_ALL: case ID_REMOTE_PULL:
    case ID_REMOTE_PUSH: case ID_REMOTE_MANAGE: case ID_REMOTE_PRUNE:
    case ID_TAG_CREATE: case ID_TAG_DELETE: case ID_TAG_PUSH:
    case ID_HELP_TOPICS: case ID_HELP_TUTORIAL_CHANGES: case ID_HELP_TUTORIAL_HISTORY: case ID_HELP_ABOUT:
      return true;
    default:
      return false;
  }
}

bool gc_action_handler_for(uint16_t id, const char **name) {
  if (!gc_action_has_handler(id)) return false;
  if (name) *name = gc_action_name(id);
  return true;
}

gc_action_result_t gc_execute_action(uint16_t id) {
  if (!gc_action_handler_for(id, NULL)) return GC_ACTION_UNAVAILABLE;
  gc_handle_command_impl(id);
  return GC_ACTION_DONE;
}

// Compatibility entry point used by Orion's menu callback API.
void gc_handle_command(uint16_t id) {
  (void)gc_execute_action(id);
}
