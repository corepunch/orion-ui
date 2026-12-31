// apps/gitclient/tests/gitclient_backend_test.c — headless unit tests for the git client
// backend (apps/gitclient/git_backend.c).
//
// Creates a real git repository in a temporary directory, makes commits and
// branches, then exercises every public git_* API without touching any UI code.
//
// Build: see Makefile (GITCLIENT_TEST_BINS target).
// Run:   build/bin/test_gitclient_backend_test

#include "test_framework.h"
#include "gitclient_test_helpers.h"
#include "apps/gitclient/gitclient.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ── Application state stub ────────────────────────────────────────────────────
// gitclient.h declares g_gc as extern.  The async worker calls post_message
// which references g_gc, but these synchronous tests never exercise async
// operations so the stub is never dereferenced through that path.
static gc_state_t g_stub_state;
gc_state_t *g_gc = &g_stub_state;

// ── Temporary test repository ─────────────────────────────────────────────────

static char s_repo[256] = {0};

// Fixtures in this suite create only a handful of records.  Keep test buffers
// small: production maxima (especially GC_MAX_FILES) can exceed Windows' stack.
#define GCT_MAX_RECORDS 8
#define GCT_DIFF_SIZE   4096

// Returns the default initial branch name (main or master) set by git init.
static const char *detect_default_branch(void) {
    // After setup we always checkout an explicit "main" or "master"; just check
    // which one exists in the test repo.
    char path[512];
    snprintf(path, sizeof(path), "%s/.git/refs/heads/main", s_repo);
    struct stat st;
    return (stat(path, &st) == 0) ? "main" : "master";
}

static bool setup_test_repo(void) {
    if (!gct_make_temp_dir(s_repo, sizeof(s_repo), "orion_gcbe")) {
        printf("[setup] failed to create temp dir\n");
        return false;
    }

    // git init — prefer -b main (git >= 2.28); fall back to plain init.
    if (!gct_git(s_repo, "init -b main")) {
        if (!gct_git(s_repo, "init")) {
            printf("[setup] git init failed — is git in PATH?\n");
            return false;
        }
        // Create 'main' on older git; ignore failure (may already be named main).
        gct_git(s_repo, "checkout -b main");
    }

    if (!gct_git(s_repo, "config user.email ci@test") ||
        !gct_git(s_repo, "config user.name CI")) {
        printf("[setup] git config failed\n");
        return false;
    }

    // First commit: file1.txt
    char file_path[512];
    snprintf(file_path, sizeof(file_path), "%s/file1.txt", s_repo);
    if (!gct_write_file(file_path, "hello\n") ||
        !gct_git(s_repo, "add file1.txt") ||
        !gct_git(s_repo, "commit -m \"Initial commit\"")) {
        printf("[setup] first commit failed\n");
        return false;
    }

    // Second commit: file2.txt
    snprintf(file_path, sizeof(file_path), "%s/file2.txt", s_repo);
    if (!gct_write_file(file_path, "world\n") ||
        !gct_git(s_repo, "add file2.txt") ||
        !gct_git(s_repo, "commit -m \"Add file2\"")) {
        printf("[setup] second commit failed\n");
        return false;
    }

    // Feature branch: feature.txt
    snprintf(file_path, sizeof(file_path), "%s/feature.txt", s_repo);
    if (!gct_git(s_repo, "checkout -b feature") ||
        !gct_write_file(file_path, "feat\n") ||
        !gct_git(s_repo, "add feature.txt") ||
        !gct_git(s_repo, "commit -m \"Feature commit\"")) {
        printf("[setup] feature branch failed\n");
        return false;
    }

    // Return to the default branch (main or master).
    if (!gct_git(s_repo, "checkout main") &&
        !gct_git(s_repo, "checkout master")) {
        printf("[setup] failed to checkout default branch\n");
        return false;
    }
    return true;
}

static void teardown_test_repo(void) {
    if (s_repo[0]) {
        gct_remove_dir(s_repo);
        s_repo[0] = '\0';
    }
}

// ── Tests ─────────────────────────────────────────────────────────────────────

void test_gc_open_invalid_path(void) {
    TEST("git_repo_open: non-git directory returns NULL");
    git_repo_t *r = git_repo_open("/tmp");
    ASSERT_NULL(r);
    PASS();
}

void test_gc_open_nonexistent_path(void) {
    TEST("git_repo_open: non-existent path returns NULL");
    git_repo_t *r = git_repo_open("/tmp/orion_no_such_dir_12345");
    ASSERT_NULL(r);
    PASS();
}

void test_gc_open_valid_repo(void) {
    TEST("git_repo_open: valid repo opens successfully");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);
    ASSERT_TRUE(git_repo_valid(r));
    ASSERT_STR_EQUAL(git_repo_path(r), s_repo);
    git_repo_close(r);
    PASS();
}

void test_gc_current_branch_main(void) {
    TEST("git_current_branch: returns the expected branch name");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    char branch[128] = {0};
    bool ok = git_current_branch(r, branch, sizeof(branch));
    ASSERT_TRUE(ok);
    ASSERT_TRUE(branch[0] != '\0');

    const char *expected = detect_default_branch();
    ASSERT_STR_EQUAL(branch, expected);

    git_repo_close(r);
    PASS();
}

void test_gc_branches_count(void) {
    TEST("git_get_branches: at least 2 local branches (main + feature)");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_branch_t branches[GCT_MAX_RECORDS];
    int n = git_get_branches(r, branches, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 2);

    git_repo_close(r);
    PASS();
}

void test_gc_branches_names(void) {
    TEST("git_get_branches: list contains the default branch and 'feature'");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_branch_t branches[GCT_MAX_RECORDS];
    int n = git_get_branches(r, branches, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 2);

    const char *def = detect_default_branch();
    bool found_main    = false;
    bool found_feature = false;

    for (int i = 0; i < n; i++) {
        if (strcmp(branches[i].name, def) == 0)
            found_main = true;
        if (strcmp(branches[i].name, "feature") == 0)
            found_feature = true;
    }

    ASSERT_TRUE(found_main);
    ASSERT_TRUE(found_feature);

    git_repo_close(r);
    PASS();
}

void test_gc_branches_current_flag(void) {
    TEST("git_get_branches: exactly one branch has is_current == true");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_branch_t branches[GCT_MAX_RECORDS];
    int n = git_get_branches(r, branches, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 1);

    int current_count = 0;
    for (int i = 0; i < n; i++) {
        if (branches[i].is_current)
            current_count++;
    }
    ASSERT_EQUAL(current_count, 1);

    // The current branch must be the default one (we checked it out in setup).
    const char *def = detect_default_branch();
    for (int i = 0; i < n; i++) {
        if (branches[i].is_current) {
            ASSERT_STR_EQUAL(branches[i].name, def);
            break;
        }
    }

    git_repo_close(r);
    PASS();
}

void test_gc_delete_branch_safety(void) {
    TEST("gc_delete_branch: deletes merged branches and preserves refused branches");
    git_repo_t *repo = git_repo_open(s_repo);
    ASSERT_NOT_NULL(repo);
    g_stub_state.repo = repo;

    // The setup's feature branch has a commit that is not reachable from main.
    ASSERT_FALSE(gc_delete_branch("feature"));
    ASSERT_TRUE(gct_git(s_repo, "show-ref --verify --quiet refs/heads/feature"));

    // A branch pointing at the current commit is safe to remove.
    ASSERT_TRUE(gct_git(s_repo, "branch merged-test"));
    ASSERT_TRUE(gc_delete_branch("merged-test"));
    ASSERT_FALSE(gct_git(s_repo, "show-ref --verify --quiet refs/heads/merged-test"));

    // Git itself refuses to remove the checked-out branch; preserve it too.
    const char *current = detect_default_branch();
    ASSERT_FALSE(gc_delete_branch(current));
    ASSERT_TRUE(gct_git(s_repo, "show-ref --verify --quiet refs/heads/main") ||
                gct_git(s_repo, "show-ref --verify --quiet refs/heads/master"));

    g_stub_state.repo = NULL;
    git_repo_close(repo);
    PASS();
}

void test_gc_log_count(void) {
    TEST("git_get_log: main branch has exactly 2 commits");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_commit_t commits[GCT_MAX_RECORDS];
    int n = git_get_log(r, commits, GCT_MAX_RECORDS);
    ASSERT_EQUAL(n, 2);

    git_repo_close(r);
    PASS();
}

void test_gc_log_subjects(void) {
    TEST("git_get_log: commits are ordered newest-first with correct subjects");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_commit_t commits[GCT_MAX_RECORDS];
    int n = git_get_log(r, commits, GCT_MAX_RECORDS);
    ASSERT_EQUAL(n, 2);

    ASSERT_STR_EQUAL(commits[0].subject, "Add file2");
    ASSERT_STR_EQUAL(commits[1].subject, "Initial commit");

    git_repo_close(r);
    PASS();
}

void test_gc_log_fields_populated(void) {
    TEST("git_get_log: commits have non-empty hash, author, date, subject");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_commit_t commits[GCT_MAX_RECORDS];
    int n = git_get_log(r, commits, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 1);

    ASSERT_TRUE(commits[0].hash[0]    != '\0');
    ASSERT_TRUE(commits[0].author[0]  != '\0');
    ASSERT_TRUE(commits[0].date[0]    != '\0');
    ASSERT_TRUE(commits[0].subject[0] != '\0');

    ASSERT_STR_EQUAL(commits[0].author, "CI");

    git_repo_close(r);
    PASS();
}

void test_gc_log_hash_format(void) {
    TEST("git_get_log: commit hash is 40 lowercase hex characters");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_commit_t commits[GCT_MAX_RECORDS];
    int n = git_get_log(r, commits, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 1);

    ASSERT_EQUAL((int)strlen(commits[0].hash), 40);
    for (int i = 0; i < 40; i++) {
        char c = commits[0].hash[i];
        ASSERT_TRUE((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
    }

    git_repo_close(r);
    PASS();
}

void test_gc_log_feature_branch(void) {
    TEST("git_get_log: feature branch has 3 commits (inherits from main)");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_commit_t commits[GCT_MAX_RECORDS];
    int n = git_get_log_ref(r, "feature", commits, GCT_MAX_RECORDS);
    ASSERT_EQUAL(n, 3);
    ASSERT_STR_EQUAL(commits[0].subject, "Feature commit");

    git_repo_close(r);

    PASS();
}

void test_gc_status_clean(void) {
    TEST("git_get_status: clean repo returns 0 files");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_file_status_t files[GCT_MAX_RECORDS];
    int n = git_get_status(r, files, GCT_MAX_RECORDS);
    ASSERT_EQUAL(n, 0);

    git_repo_close(r);
    PASS();
}

void test_gc_status_modified_file(void) {
    TEST("git_get_status: modified unstaged file appears with status 'M'");

    char file_path[512];
    snprintf(file_path, sizeof(file_path), "%s/file1.txt", s_repo);
    ASSERT_TRUE(gct_append_file(file_path, "modified\n"));

    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_file_status_t files[GCT_MAX_RECORDS];
    int n = git_get_status(r, files, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 1);

    bool found = false;
    for (int i = 0; i < n; i++) {
        if (strcmp(files[i].path, "file1.txt") == 0) {
            ASSERT_EQUAL(files[i].status, 'M');
            ASSERT_FALSE(files[i].staged);
            found = true;
            break;
        }
    }
    ASSERT_TRUE(found);

    git_repo_close(r);

    // Restore.
    ASSERT_TRUE(gct_git(s_repo, "checkout -- file1.txt"));

    PASS();
}

void test_gc_status_staged_file(void) {
    TEST("git_get_status: staged new file has staged == true");

    char staged_path[512];
    snprintf(staged_path, sizeof(staged_path), "%s/staged_file.txt", s_repo);
    ASSERT_TRUE(gct_write_file(staged_path, "staged\n"));
    ASSERT_TRUE(gct_git(s_repo, "add staged_file.txt"));

    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    git_file_status_t files[GCT_MAX_RECORDS];
    int n = git_get_status(r, files, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 1);

    bool found = false;
    for (int i = 0; i < n; i++) {
        if (strcmp(files[i].path, "staged_file.txt") == 0) {
            ASSERT_TRUE(files[i].staged);
            found = true;
            break;
        }
    }
    ASSERT_TRUE(found);

    git_repo_close(r);

    // Restore: unstage and delete the temporary file.
    ASSERT_TRUE(gct_git(s_repo, "restore --staged staged_file.txt"));
    (void)remove(staged_path);

    PASS();
}

void test_gc_get_diff_modified(void) {
    TEST("git_get_diff: non-empty output for modified unstaged file");

    char file_path[512];
    snprintf(file_path, sizeof(file_path), "%s/file1.txt", s_repo);
    ASSERT_TRUE(gct_append_file(file_path, "extra\n"));

    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    char buf[GCT_DIFF_SIZE];
    bool ok = git_get_diff(r, "file1.txt", false, buf, sizeof(buf));
    ASSERT_TRUE(ok);
    ASSERT_TRUE(buf[0] != '\0');
    // The diff should contain '+extra'.
    ASSERT_TRUE(strstr(buf, "+extra") != NULL || strstr(buf, "extra") != NULL);

    git_repo_close(r);

    // Restore.
    ASSERT_TRUE(gct_git(s_repo, "checkout -- file1.txt"));

    PASS();
}

void test_gc_run_sync_rev_parse(void) {
    TEST("git_run_sync: arbitrary git command succeeds and returns output");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    char buf[256] = {0};
    const char *args[] = { "git", "rev-parse", "--git-dir", NULL };
    bool ok = git_run_sync(r, args, buf, sizeof(buf));
    ASSERT_TRUE(ok);
    ASSERT_TRUE(buf[0] != '\0');

    git_repo_close(r);
    PASS();
}

void test_gc_run_sync_failure(void) {
    TEST("git_run_sync: invalid git command returns false");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);

    char buf[256] = {0};
    const char *args[] = { "git", "this-command-does-not-exist", NULL };
    bool ok = git_run_sync(r, args, buf, sizeof(buf));
    ASSERT_FALSE(ok);

    git_repo_close(r);
    PASS();
}

void test_gc_get_tags(void) {
    TEST("git_get_tags: returns annotated repository tags with metadata");
    ASSERT_TRUE(gct_git(s_repo, "tag -a v1.0 -m release HEAD"));
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);
    git_tag_t tags[8] = {0};
    int count = git_get_tags(r, tags, 8);
    ASSERT_EQUAL(count, 1);
    ASSERT_STR_EQUAL(tags[0].name, "v1.0");
    ASSERT_TRUE(strlen(tags[0].hash) == 40);
    ASSERT_TRUE(tags[0].date[0] != '\0');
    git_repo_close(r);
    ASSERT_TRUE(gct_git(s_repo, "tag -d v1.0"));
    PASS();
}

void test_gc_get_stash(void) {
    TEST("git_get_stash: returns stash ref, message, and source branch");
    char path[512];
    snprintf(path, sizeof(path), "%s/file1.txt", s_repo);
    ASSERT_TRUE(gct_append_file(path, "stashed\n"));
    ASSERT_TRUE(gct_git(s_repo, "stash push -m test-stash"));
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);
    git_stash_t stash[8] = {0};
    int count = git_get_stash(r, stash, 8);
    ASSERT_EQUAL(count, 1);
    ASSERT_STR_EQUAL(stash[0].ref, "stash@{0}");
    ASSERT_TRUE(strstr(stash[0].message, "test-stash") != NULL);
    ASSERT_TRUE(stash[0].branch[0] != '\0');
    git_repo_close(r);
    ASSERT_TRUE(gct_git(s_repo, "stash drop stash@{0}"));
    PASS();
}

void test_gc_status_z_handles_spaces_and_renames(void) {
    TEST("git_get_status: -z parser preserves spaces and rename paths");
    ASSERT_TRUE(gct_git(s_repo, "mv file1.txt \"renamed file.txt\""));
    char path[512]; snprintf(path, sizeof(path), "%s/untracked space.txt", s_repo);
    ASSERT_TRUE(gct_write_file(path, "new\n"));
    git_repo_t *r = git_repo_open(s_repo); ASSERT_NOT_NULL(r);
    git_file_status_t files[8] = {0}; int count = git_get_status(r, files, 8);
    bool rename = false, untracked = false;
    for (int i = 0; i < count; i++) {
      if (files[i].status == 'R' && !strcmp(files[i].path, "renamed file.txt") &&
          !strcmp(files[i].orig_path, "file1.txt")) rename = true;
      if (files[i].untracked && !strcmp(files[i].path, "untracked space.txt")) untracked = true;
    }
    ASSERT_TRUE(rename); ASSERT_TRUE(untracked); git_repo_close(r);
    ASSERT_TRUE(gct_git(s_repo, "reset --hard HEAD")); remove(path); PASS();
}

void test_gc_sync_status_without_upstream(void) {
    TEST("git_get_sync_status: local branch without upstream is publishable");
    git_repo_t *r = git_repo_open(s_repo); ASSERT_NOT_NULL(r);
    git_sync_status_t st = {0}; ASSERT_TRUE(git_get_sync_status(r, &st));
    ASSERT_FALSE(st.initial); ASSERT_FALSE(st.detached);
    ASSERT_STR_EQUAL(st.head, detect_default_branch()); ASSERT_TRUE(st.upstream[0] == 0);
    git_repo_close(r); PASS();
}

void test_gc_identity_roundtrip(void) {
    TEST("git identity: repository-local name and email are detected");
    git_repo_t *r = git_repo_open(s_repo); ASSERT_NOT_NULL(r);
    char name[128], email[256]; ASSERT_TRUE(git_get_identity(r, name, sizeof(name), email, sizeof(email)));
    ASSERT_STR_EQUAL(name, "CI"); ASSERT_STR_EQUAL(email, "ci@test");
    git_repo_close(r); PASS();
}

// ── Entry point ───────────────────────────────────────────────────────────────

void test_gc_workspace_checkouts(void) {
    TEST("git_workspace_checkouts: one row per checkout, main first, sharing the repository root");

    char wt[600];
    snprintf(wt, sizeof(wt), "%s_wt", s_repo);
    ASSERT_TRUE(gct_git(s_repo, "checkout -q -b scan-base"));
    char sub[900];
    snprintf(sub, sizeof(sub), "worktree add -q -b scan-linked \"%s\"", wt);
    ASSERT_TRUE(gct_git(s_repo, sub));

    char p[700];
    snprintf(p, sizeof(p), "%s/file1.txt", s_repo);
    ASSERT_TRUE(gct_append_file(p, "dirty\n"));
    snprintf(p, sizeof(p), "%s/untracked.txt", wt);
    ASSERT_TRUE(gct_write_file(p, "new\n"));

    char roots[1][512];
    snprintf(roots[0], sizeof(roots[0]), "%s", s_repo);
    git_summary_t rows[GC_MAX_CHECKOUTS];
    int n = git_workspace_checkouts(roots, 1, rows, GC_MAX_CHECKOUTS);
    ASSERT_EQUAL(n, 2);

    // The main checkout comes first, then each linked worktree with its own state.
    ASSERT_FALSE(rows[0].linked);
    ASSERT_STR_EQUAL(rows[0].branch, "scan-base");
    ASSERT_EQUAL(rows[0].unstaged, 1);
    ASSERT_EQUAL(rows[0].untracked, 0);
    ASSERT_EQUAL(rows[0].worktrees, 2);
    ASSERT_TRUE(rows[0].no_upstream);
    ASSERT_TRUE(rows[1].linked);
    ASSERT_STR_EQUAL(rows[1].branch, "scan-linked");
    ASSERT_EQUAL(rows[1].untracked, 1);
    ASSERT_EQUAL(rows[1].unstaged, 0);
    char abs_repo[512];
    ASSERT_TRUE(git_path_absolute(s_repo, abs_repo, sizeof(abs_repo)));
    ASSERT_STR_EQUAL(rows[1].root, rows[0].root);
    ASSERT_STR_EQUAL(rows[0].root, abs_repo);
    ASSERT_TRUE(gc_checkout_needs_attention(&rows[1]));

    // The linked checkout is the same repository, so both roots list its rows once.
    char both[2][512];
    snprintf(both[0], sizeof(both[0]), "%s", s_repo);
    snprintf(both[1], sizeof(both[1]), "%s", wt);
    ASSERT_EQUAL(git_workspace_checkouts(both, 2, rows, GC_MAX_CHECKOUTS), 2);

    ASSERT_TRUE(gct_git(s_repo, "checkout -- file1.txt"));
    gct_remove_dir(wt);
    ASSERT_TRUE(gct_git(s_repo, "worktree prune"));
    ASSERT_TRUE(gct_git(s_repo, "checkout -q main") || gct_git(s_repo, "checkout -q master"));
    PASS();
}

void test_gc_branch_kinds_and_activity(void) {
    TEST("git_get_branches: current/default flags, kind labels, activity");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);
    git_branch_t branches[GCT_MAX_RECORDS];
    int n = git_get_branches(r, branches, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 2);
    const char *def = detect_default_branch();
    int current = 0, defaults = 0;
    for (int i = 0; i < n; i++) {
        if (branches[i].is_current) {
            current++;
            ASSERT_STR_EQUAL(branches[i].kind, "current");
            ASSERT_STR_EQUAL(branches[i].name, def);
        }
        if (branches[i].is_default && !branches[i].is_remote) defaults++;
        ASSERT_TRUE(branches[i].kind[0] != '\0');
    }
    ASSERT_EQUAL(current, 1);
    ASSERT_TRUE(defaults >= 1);
    git_repo_close(r);
    PASS();
}

void test_gc_default_branch(void) {
    TEST("git_default_branch: matches the checked-out default");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);
    char def[128] = {0};
    ASSERT_TRUE(git_default_branch(r, def, sizeof(def)));
    ASSERT_STR_EQUAL(def, detect_default_branch());
    git_repo_close(r);
    PASS();
}

void test_gc_delete_merged_branches(void) {
    TEST("git_delete_merged_branches: drops a merged topic, keeps default");
    ASSERT_TRUE(gct_git(s_repo, "checkout -b merged-topic"));
    char path[512];
    snprintf(path, sizeof(path), "%s/merged.txt", s_repo);
    ASSERT_TRUE(gct_write_file(path, "x\n"));
    ASSERT_TRUE(gct_git(s_repo, "add merged.txt"));
    ASSERT_TRUE(gct_git(s_repo, "commit -m \"merged topic\""));
    const char *def = detect_default_branch();
    char ck[64];
    snprintf(ck, sizeof(ck), "checkout %s", def);
    ASSERT_TRUE(gct_git(s_repo, ck));
    char mg[80];
    snprintf(mg, sizeof(mg), "merge merged-topic -m \"merge topic\"");
    ASSERT_TRUE(gct_git(s_repo, mg));

    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);
    int n = git_delete_merged_branches(r);
    ASSERT_TRUE(n >= 1);
    git_branch_t branches[GCT_MAX_RECORDS];
    int bn = git_get_branches(r, branches, GCT_MAX_RECORDS);
    bool still_there = false;
    for (int i = 0; i < bn; i++)
        if (!strcmp(branches[i].name, "merged-topic")) still_there = true;
    ASSERT_FALSE(still_there);
    git_repo_close(r);
    PASS();
}

void test_gc_prune_without_remote(void) {
    TEST("git_prune_remote: fails cleanly when the repo has no remotes");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);
    ASSERT_FALSE(git_prune_remote(r, NULL));
    git_repo_close(r);
    PASS();
}

void test_gc_reflog_via_log_g(void) {
    TEST("git_get_log_ref(-g): reflog is readable as a commit list");
    git_repo_t *r = git_repo_open(s_repo);
    ASSERT_NOT_NULL(r);
    git_commit_t commits[GCT_MAX_RECORDS];
    int n = git_get_log_ref(r, "-g", commits, GCT_MAX_RECORDS);
    ASSERT_TRUE(n >= 1);
    ASSERT_TRUE(commits[0].subject[0] != '\0');
    git_repo_close(r);
    PASS();
}

// Scratch repo whose only trunk is "develop" (no main/master, no remote).
static bool make_develop_repo(char *dir, size_t sz) {
    if (!gct_make_temp_dir(dir, sz, "orion_gcdev")) return false;
    if (!gct_git(dir, "init -b develop") && !(gct_git(dir, "init") && gct_git(dir, "checkout -b develop")))
        return false;
    char path[512];
    snprintf(path, sizeof(path), "%s/a.txt", dir);
    return gct_git(dir, "config user.email ci@test") && gct_git(dir, "config user.name CI") &&
           gct_write_file(path, "a\n") && gct_git(dir, "add a.txt") &&
           gct_git(dir, "commit -m \"trunk\"");
}

void test_gc_delete_merged_keeps_unknown_trunk(void) {
    TEST("git_delete_merged_branches: no known default -> refuses, trunk survives");
    char dir[256];
    ASSERT_TRUE(make_develop_repo(dir, sizeof(dir)));
    ASSERT_TRUE(gct_git(dir, "checkout -b feature-x"));
    git_repo_t *r = git_repo_open(dir);
    ASSERT_NOT_NULL(r);
    char def[128] = {0};
    ASSERT_FALSE(git_default_branch(r, def, sizeof(def)));
    ASSERT_EQUAL(git_delete_merged_branches(r), -1);
    git_branch_t branches[GCT_MAX_RECORDS];
    int n = git_get_branches(r, branches, GCT_MAX_RECORDS);
    bool has_develop = false;
    for (int i = 0; i < n; i++)
        if (!strcmp(branches[i].name, "develop")) has_develop = true;
    ASSERT_TRUE(has_develop);
    git_repo_close(r);
    gct_remove_dir(dir);
    PASS();
}

void test_gc_default_branch_with_slash(void) {
    TEST("git_default_branch: origin/HEAD -> origin/release/main keeps the full name");
    char dir[256];
    ASSERT_TRUE(make_develop_repo(dir, sizeof(dir)));
    ASSERT_TRUE(gct_git(dir, "update-ref refs/remotes/origin/release/main HEAD"));
    ASSERT_TRUE(gct_git(dir, "symbolic-ref refs/remotes/origin/HEAD refs/remotes/origin/release/main"));
    git_repo_t *r = git_repo_open(dir);
    ASSERT_NOT_NULL(r);
    char def[128] = {0};
    ASSERT_TRUE(git_default_branch(r, def, sizeof(def)));
    ASSERT_STR_EQUAL(def, "release/main");
    git_repo_close(r);
    gct_remove_dir(dir);
    PASS();
}

void test_gc_branches_skip_only_remote_head(void) {
    TEST("git_get_branches: hides origin/HEAD but keeps origin/fix/HEAD-detach");
    char dir[256];
    ASSERT_TRUE(make_develop_repo(dir, sizeof(dir)));
    ASSERT_TRUE(gct_git(dir, "update-ref refs/remotes/origin/fix/HEAD-detach HEAD"));
    ASSERT_TRUE(gct_git(dir, "update-ref refs/remotes/origin/develop HEAD"));
    ASSERT_TRUE(gct_git(dir, "symbolic-ref refs/remotes/origin/HEAD refs/remotes/origin/develop"));
    git_repo_t *r = git_repo_open(dir);
    ASSERT_NOT_NULL(r);
    git_branch_t branches[GCT_MAX_RECORDS];
    int n = git_get_branches(r, branches, GCT_MAX_RECORDS);
    bool has_fix = false, has_head = false;
    for (int i = 0; i < n; i++) {
        if (!strcmp(branches[i].name, "origin/fix/HEAD-detach")) has_fix = true;
        if (!strcmp(branches[i].name, "origin/HEAD")) has_head = true;
    }
    ASSERT_TRUE(has_fix);
    ASSERT_FALSE(has_head);
    git_repo_close(r);
    gct_remove_dir(dir);
    PASS();
}

void test_gc_workspace_checkouts_missing(void) {
    TEST("git_workspace_checkouts: a vanished folder becomes a missing row, not a crash");
    char roots[1][512] = {"/nonexistent/gitclient/repo"};
    git_summary_t checkouts[GC_MAX_CHECKOUTS];
    int n = git_workspace_checkouts(roots, 1, checkouts, GC_MAX_CHECKOUTS);
    ASSERT_EQUAL(n, 1);
    ASSERT_TRUE(checkouts[0].missing);
    ASSERT_EQUAL(checkouts[0].worktrees, 0);
    ASSERT_TRUE(gc_checkout_needs_attention(&checkouts[0]));
    PASS();
}

void test_gc_locate_and_workspace_file(void) {
    TEST("git_locate and workspace file: main root, relative paths, roundtrip");
    char abs_repo[512], checkout[512], main_root[512];
    ASSERT_TRUE(git_path_absolute(s_repo, abs_repo, sizeof(abs_repo)));

    char sub[600];
    snprintf(sub, sizeof(sub), "%s/subdir", s_repo);
#ifdef _WIN32
    ASSERT_TRUE(_mkdir(sub) == 0);
#else
    ASSERT_TRUE(mkdir(sub, 0755) == 0);
#endif
    ASSERT_TRUE(git_locate(sub, checkout, sizeof(checkout), main_root, sizeof(main_root)));
    ASSERT_STR_EQUAL(checkout, abs_repo);
    ASSERT_STR_EQUAL(main_root, abs_repo);

    char file[700];
    snprintf(file, sizeof(file), "%s/file1.txt", s_repo);
    ASSERT_TRUE(git_locate(file, checkout, sizeof(checkout), main_root, sizeof(main_root)));
    ASSERT_STR_EQUAL(checkout, abs_repo);
    ASSERT_STR_EQUAL(main_root, abs_repo);

    char wt[600];
    snprintf(wt, sizeof(wt), "%s_locwt", s_repo);
    ASSERT_TRUE(gct_git(s_repo, "checkout -q -b loc-base"));
    char cmd[900];
    snprintf(cmd, sizeof(cmd), "worktree add -q -b loc-linked \"%s\"", wt);
    ASSERT_TRUE(gct_git(s_repo, cmd));
    char abs_wt[512];
    ASSERT_TRUE(git_path_absolute(wt, abs_wt, sizeof(abs_wt)));
    ASSERT_TRUE(git_locate(wt, checkout, sizeof(checkout), main_root, sizeof(main_root)));
    ASSERT_STR_EQUAL(checkout, abs_wt);
    ASSERT_STR_EQUAL(main_root, abs_repo);

    char dir[256];
    ASSERT_TRUE(gct_make_temp_dir(dir, sizeof(dir), "orion_gcws"));
    char ws[400];
    snprintf(ws, sizeof(ws), "%s/board.gitworkspace", dir);
    char body[1600];
    snprintf(body, sizeof(body), "\n# kept\n%s\n%s\nmissing-rel\n", GC_WORKSPACE_MAGIC, abs_repo);
    ASSERT_TRUE(gct_write_file(ws, body));
    ASSERT_TRUE(gc_workspace_file_is(ws));
    ASSERT_FALSE(gc_workspace_file_is(dir));
    ASSERT_FALSE(gc_workspace_file_is(file));

    char roots[4][512];
    int n = gc_workspace_read(ws, roots, 4);
    ASSERT_EQUAL(n, 2);
    ASSERT_STR_EQUAL(roots[0], abs_repo);
    char joined[700];
    snprintf(joined, sizeof(joined), "%s/missing-rel", dir);
    ASSERT_STR_EQUAL(roots[1], joined);

    char bad[400];
    snprintf(bad, sizeof(bad), "%s/bad.txt", dir);
    ASSERT_TRUE(gct_write_file(bad, "not a workspace\n/tmp\n"));
    ASSERT_EQUAL(gc_workspace_read(bad, roots, 4), -1);
    ASSERT_FALSE(gc_workspace_file_is(bad));

    char empty[400];
    snprintf(empty, sizeof(empty), "%s/empty.gitworkspace", dir);
    ASSERT_TRUE(gct_write_file(empty, GC_WORKSPACE_MAGIC "\n"));
    ASSERT_TRUE(gc_workspace_file_is(empty));
    ASSERT_EQUAL(gc_workspace_read(empty, roots, 4), 0);

    char stored[2][512];
    snprintf(stored[0], sizeof(stored[0]), "%s", abs_repo);
    snprintf(stored[1], sizeof(stored[1]), "%s", abs_wt);
    char round[400];
    snprintf(round, sizeof(round), "%s/round.gitworkspace", dir);
    ASSERT_TRUE(gc_workspace_write(round, stored, 2));
    n = gc_workspace_read(round, roots, 4);
    ASSERT_EQUAL(n, 2);
    ASSERT_STR_EQUAL(roots[0], abs_repo);
    ASSERT_STR_EQUAL(roots[1], abs_wt);

    bool saved_ephemeral = g_gc->ephemeral;
    int saved_recent = g_gc->recent_repo_count;
    g_gc->ephemeral = true;
    g_gc->workspace_count = 0;
    g_gc->workspace_dirty = false;
    g_gc->workspace_file[0] = 0;
    ASSERT_TRUE(gc_workspace_add(s_repo));
    ASSERT_TRUE(gc_workspace_add(wt));
    ASSERT_EQUAL(g_gc->workspace_count, 1);
    ASSERT_STR_EQUAL(g_gc->workspace[0], abs_repo);
    g_gc->workspace_count = 0;
    g_gc->workspace_dirty = false;
    g_gc->workspace_file[0] = 0;
    g_gc->recent_repo_count = saved_recent;
    g_gc->ephemeral = saved_ephemeral;

    gct_remove_dir(wt);
    ASSERT_TRUE(gct_git(s_repo, "worktree prune"));
    ASSERT_TRUE(gct_git(s_repo, "checkout -q main") || gct_git(s_repo, "checkout -q master"));
    gct_remove_dir(dir);
    PASS();
}

void test_gc_worktree_list_submodule_checkout(void) {
    TEST("git_worktree_list: a submodule's main worktree is its checkout, not its gitdir");
    char super[256];
    ASSERT_TRUE(gct_make_temp_dir(super, sizeof(super), "orion_gcsuper"));
    ASSERT_TRUE(gct_git(super, "init -q"));
    char cmd[900];
    snprintf(cmd, sizeof(cmd), "-c protocol.file.allow=always submodule add -q \"%s\" sub", s_repo);
    ASSERT_TRUE(gct_git(super, cmd));
    char sub[400], abs_sub[512];
    snprintf(sub, sizeof(sub), "%s/sub", super);
    ASSERT_TRUE(git_path_absolute(sub, abs_sub, sizeof(abs_sub)));
    git_worktree_t wt[GC_MAX_WORKTREES];
    ASSERT_TRUE(git_worktree_list(sub, wt, GC_MAX_WORKTREES) >= 1);
    char listed[512];
    ASSERT_TRUE(git_path_absolute(wt[0].path, listed, sizeof(listed)));
    ASSERT_STR_EQUAL(listed, abs_sub);
    char checkout[512], main_root[512];
    ASSERT_TRUE(git_locate(sub, checkout, sizeof(checkout), main_root, sizeof(main_root)));
    ASSERT_STR_EQUAL(main_root, abs_sub);
    gct_remove_dir(super);
    PASS();
}

static int launch_from(const char *dir, const char *body, gc_launch_t *out) {
    char path[400];
    snprintf(path, sizeof(path), "%s/" GC_LAUNCH_FILE, dir);
    if (!gct_write_file(path, body)) return -2;
    return gc_launch_load(dir, out);
}

void test_gc_launch_targets_and_commands(void) {
    TEST("launch.xml: targets, kinds, default, params and env build shell commands");
    char dir[256];
    ASSERT_TRUE(gct_make_temp_dir(dir, sizeof(dir), "orion_gclaunch"));
    gc_launch_t *l = calloc(1, sizeof(*l));
    ASSERT_NOT_NULL(l);
    ASSERT_EQUAL(gc_launch_load(dir, l), 0);
    ASSERT_EQUAL(l->default_index, -1);

    ASSERT_EQUAL(launch_from(dir,
        "<launch project=\"x-com\">\n"
        "  <target name=\"Assets\" kind=\"build\" run=\"swift run assetdump build/dump\" />\n"
        "  <target name=\"City\" run=\"swift run XComCity\" />\n"
        "  <target name=\"Preset\" default=\"true\" run=\"swift run -c release XComCity\">\n"
        "    <env name=\"XCOM_AUTOSTART\" value=\"${preset}\" />\n"
        "    <param name=\"preset\" choices=\"preset1 preset2 demo\" />\n"
        "  </target>\n"
        "  <target name=\"Map\" dir=\"viewer dir\" build=\"make -C viewer\" run=\"build/ufo-viewer --map ${map} --seed ${seed}\">\n"
        "    <param name=\"map\" default=\"tactical/scenes/a b.scene\" />\n"
        "    <param name=\"seed\" choices=\"7 42\" default=\"42\" />\n"
        "  </target>\n"
        "  <target name=\"Tests\" kind=\"test\" run=\"swift test\" />\n"
        "</launch>\n", l), 5);
    ASSERT_STR_EQUAL(l->project, "x-com");
    ASSERT_EQUAL(l->default_index, 2);
    ASSERT_TRUE(l->targets[2].is_default);
    ASSERT_FALSE(l->targets[1].is_default);
    ASSERT_EQUAL(l->targets[0].kind, GC_TARGET_BUILD);
    ASSERT_EQUAL(l->targets[4].kind, GC_TARGET_TEST);
    ASSERT_STR_EQUAL(gc_launch_kind_name(l->targets[4].kind), "test");
    ASSERT_STR_EQUAL(l->targets[2].params[0].def, "preset1");

    char cmd[1024];
    ASSERT_TRUE(gc_launch_command(&l->targets[2], NULL, cmd, sizeof(cmd)));
    ASSERT_STR_EQUAL(cmd, "XCOM_AUTOSTART=preset1 swift run -c release XComCity");
    const char *demo[] = {"demo"};
    ASSERT_TRUE(gc_launch_command(&l->targets[2], demo, cmd, sizeof(cmd)));
    ASSERT_STR_EQUAL(cmd, "XCOM_AUTOSTART=demo swift run -c release XComCity");
    const char *quoted[] = {"it's here", NULL};
    ASSERT_TRUE(gc_launch_command(&l->targets[3], quoted, cmd, sizeof(cmd)));
    ASSERT_STR_EQUAL(cmd, "cd 'viewer dir' && make -C viewer && build/ufo-viewer --map 'it'\\''s here' --seed 42");
    ASSERT_TRUE(gc_launch_command(&l->targets[3], NULL, cmd, sizeof(cmd)));
    ASSERT_STR_EQUAL(cmd, "cd 'viewer dir' && make -C viewer && build/ufo-viewer --map 'tactical/scenes/a b.scene' --seed 42");
    char tiny[16];
    ASSERT_FALSE(gc_launch_command(&l->targets[3], NULL, tiny, sizeof(tiny)));

    // Without default="true" the first run target is the default.
    ASSERT_EQUAL(launch_from(dir,
        "<launch><target name=\"Build\" kind=\"build\" run=\"make\" /><target name=\"Run\" run=\"make run\" /></launch>", l), 2);
    ASSERT_EQUAL(l->default_index, 1);
    ASSERT_TRUE(l->targets[1].is_default);

    free(l);
    gct_remove_dir(dir);
    PASS();
}

void test_gc_launch_rejects_malformed_files(void) {
    TEST("launch.xml: malformed files are rejected whole with an empty result");
    char dir[256];
    ASSERT_TRUE(gct_make_temp_dir(dir, sizeof(dir), "orion_gclaunchbad"));
    gc_launch_t *l = calloc(1, sizeof(*l));
    ASSERT_NOT_NULL(l);
    const char *bad[] = {
        "<launch><target name=\"A\" run=\"x\"></launch>",
        "<targets><target name=\"A\" run=\"x\" /></targets>",
        "<launch><target name=\"A\" /></launch>",
        "<launch><target run=\"x\" /></launch>",
        "<launch><target name=\"A\" run=\"x\" kind=\"deploy\" /></launch>",
        "<launch><target name=\"A\" run=\"x\" /><target name=\"A\" run=\"y\" /></launch>",
        "<launch><target name=\"A\" run=\"x\" default=\"true\" /><target name=\"B\" run=\"y\" default=\"true\" /></launch>",
        "<launch><target name=\"A\" run=\"x\"><arg /></target></launch>",
        "<launch><step /></launch>",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        ASSERT_EQUAL(launch_from(dir, bad[i], l), -1);
        ASSERT_EQUAL(l->count, 0);
        ASSERT_EQUAL(l->default_index, -1);
    }
    ASSERT_EQUAL(launch_from(dir, "<launch><target name=\"A\" run=\"make ${level}\" /></launch>", l), 1);
    char cmd[256];
    ASSERT_FALSE(gc_launch_command(&l->targets[0], NULL, cmd, sizeof(cmd)));
    free(l);
    gct_remove_dir(dir);
    PASS();
}

static void write_in(const char *dir, const char *name, const char *body) {
    char path[400];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    gct_write_file(path, body);
}

static int target_named(const gc_launch_t *l, const char *name) {
    for (int i = 0; i < l->count; i++) if (!strcmp(l->targets[i].name, name)) return i;
    return -1;
}

void test_gc_launch_guess_and_save(void) {
    TEST("launch.xml: a checkout without one gets guessed targets that save as launch.xml");
    char dir[256];
    ASSERT_TRUE(gct_make_temp_dir(dir, sizeof(dir), "orion_gcguess"));
    gc_launch_t *l = calloc(1, sizeof(*l)), *back = calloc(1, sizeof(*back));
    ASSERT_NOT_NULL(l); ASSERT_NOT_NULL(back);
    ASSERT_EQUAL(gc_launch_guess(dir, l), 0);
    ASSERT_TRUE(l->guessed);
    ASSERT_EQUAL(l->default_index, -1);

    // make test is offered only when the Makefile has a test rule; TEST := x is not one.
    write_in(dir, "Makefile", "TEST := x\nall:\n\tcc main.c\n");
    ASSERT_EQUAL(gc_launch_guess(dir, l), 1);
    ASSERT_STR_EQUAL(l->targets[0].run, "make");
    ASSERT_EQUAL(l->targets[0].kind, GC_TARGET_BUILD);
    ASSERT_EQUAL(l->default_index, -1);
    write_in(dir, "Makefile", "all:\n\tcc main.c\ntest: all\n\t./run-tests\n");
    ASSERT_EQUAL(gc_launch_guess(dir, l), 2);
    ASSERT_EQUAL(l->targets[1].kind, GC_TARGET_TEST);
    ASSERT_STR_EQUAL(l->targets[1].name, "make test");

    // package.json scripts, with nested values and the lock file choosing the runner.
    write_in(dir, "package.json",
        "{ \"name\": \"web\", \"config\": { \"dev\": 1 },\n"
        "  \"scripts\": { \"build\": \"vite build\", \"dev\": \"vite --port \\\"5173\\\"\", \"test:unit\": \"vitest\",\n"
        "               \"lint\": \"eslint {src,tests}\" },\n"
        "  \"devDependencies\": { \"vite\": \"5\" } }\n");
    write_in(dir, "yarn.lock", "");
    ASSERT_EQUAL(gc_launch_guess(dir, l), 6);
    ASSERT_EQUAL(l->targets[target_named(l, "yarn run build")].kind, GC_TARGET_BUILD);
    ASSERT_EQUAL(l->targets[target_named(l, "yarn run test:unit")].kind, GC_TARGET_TEST);
    ASSERT_TRUE(target_named(l, "yarn run lint") >= 0);
    ASSERT_EQUAL(target_named(l, "yarn run vite"), -1);
    ASSERT_EQUAL(l->default_index, target_named(l, "yarn run dev"));

    write_in(dir, "Package.swift", "// swift-tools-version:5.9\n");
    ASSERT_EQUAL(gc_launch_guess(dir, l), 9);
    ASSERT_EQUAL(l->default_index, target_named(l, "yarn run dev"));
    ASSERT_EQUAL(l->targets[target_named(l, "swift test")].kind, GC_TARGET_TEST);

    // Saving round-trips through the parser and never replaces an existing file.
    snprintf(l->project, sizeof(l->project), "web & \"tools\"");
    ASSERT_TRUE(gc_launch_save(dir, l));
    ASSERT_EQUAL(gc_launch_load(dir, back), 9);
    ASSERT_FALSE(back->guessed);
    ASSERT_STR_EQUAL(back->project, "web & \"tools\"");
    ASSERT_EQUAL(back->default_index, l->default_index);
    for (int i = 0; i < l->count; i++) {
        ASSERT_STR_EQUAL(back->targets[i].name, l->targets[i].name);
        ASSERT_STR_EQUAL(back->targets[i].run, l->targets[i].run);
        ASSERT_EQUAL(back->targets[i].kind, l->targets[i].kind);
    }
    ASSERT_FALSE(gc_launch_save(dir, l));
    ASSERT_EQUAL(gc_launch_load(dir, back), 9);

    free(l); free(back);
    gct_remove_dir(dir);
    PASS();
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    if (!setup_test_repo()) {
        printf("ERROR: could not create test repo (is git in PATH?)\n");
        return 1;
    }

    TEST_START("Git Client Backend");

    test_gc_open_invalid_path();
    test_gc_open_nonexistent_path();
    test_gc_open_valid_repo();
    test_gc_current_branch_main();
    test_gc_branches_count();
    test_gc_branches_names();
    test_gc_branches_current_flag();
    test_gc_delete_branch_safety();
    test_gc_log_count();
    test_gc_log_subjects();
    test_gc_log_fields_populated();
    test_gc_log_hash_format();
    test_gc_log_feature_branch();
    test_gc_status_clean();
    test_gc_status_modified_file();
    test_gc_status_staged_file();
    test_gc_get_diff_modified();
    test_gc_run_sync_rev_parse();
    test_gc_run_sync_failure();
    test_gc_get_tags();
    test_gc_get_stash();
    test_gc_status_z_handles_spaces_and_renames();
    test_gc_sync_status_without_upstream();
    test_gc_identity_roundtrip();
    test_gc_workspace_checkouts();
    test_gc_branch_kinds_and_activity();
    test_gc_default_branch();
    test_gc_delete_merged_branches();
    test_gc_prune_without_remote();
    test_gc_reflog_via_log_g();
    test_gc_delete_merged_keeps_unknown_trunk();
    test_gc_default_branch_with_slash();
    test_gc_branches_skip_only_remote_head();
    test_gc_workspace_checkouts_missing();
    test_gc_locate_and_workspace_file();
    test_gc_worktree_list_submodule_checkout();
    test_gc_launch_targets_and_commands();
    test_gc_launch_rejects_malformed_files();
    test_gc_launch_guess_and_save();

    teardown_test_repo();

    TEST_END();
}
