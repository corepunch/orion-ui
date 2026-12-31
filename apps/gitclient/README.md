# Git Client

A SmartGit-style repository viewer built with the Orion UI framework.

**Help → Help Topics** (F1) opens the illustrated Git Client guide in the app
language. Git Client supports English, French, German, Italian, Spanish,
Brazilian Portuguese, Russian, Japanese, Korean, Simplified Chinese and
Traditional Chinese. With a repository open, the Help tab
offers **Review and Stage Changes** and
**Explore Commit History** as guided tutorials. See
[Orion Help](../../docs/help.md) for the book format.

Use `--lang <tag>` to preview a language. `--ephemeral` keeps a preview from
loading or saving the recent repositories list. It does not prevent edits to
repositories. Use a disposable workspace for screenshots.

See the [Mac App Store build instructions](store/README.md) for the signed
package, matching language catalogs and listing text.

## Navigation tabs and command map

The five ribbon tabs across the top navigate to Overview, Changes, History, GitHub,
and Agents. Ctrl+0 through Ctrl+4 select those tabs in the same order.
The ribbon shows commands for the current page. Branch, Remote, View and
Help open menus without switching pages. When the window is narrow, find
these commands in the Mac menu bar or under File on other platforms.

Overview opens the selected checkout with **Open** or a double-click.
In History, Rename and Delete act on the selected local branch. Git Client
asks before deleting a branch and respects Git's refusal to delete it.

The `gitclient.orion` menu tree remains the complete map of user-facing Git
commands. Each menu item declares one action and may declare its default
keyboard shortcut with `shortcut="..."`. Menus, toolbar controls, context menus,
and tests share fully qualified `command="group.action"` values instead of
creating separate command IDs.

## Five navigation tabs

**Overview** (Ctrl+0) lists every checkout of every repository in the workspace, grouped by
repository: the main checkout first, then each linked worktree, wherever git put it. Each row shows
the branch, the state in words ("3 modified, 1 new", "2 to push", "Up to date") and the target that
runs by default. The row icon gives the verdict at a glance: a red cross for conflicts, an amber
warning for uncommitted changes, blue arrows for commits to push or pull, a green check when in sync.
The right pane lists the selected checkout's [launch targets](#launch-targets-launchxml); the status
bar shows the selected target's full command.

Double-click a target, click its icon, or press Run to start it. It runs in the checkout as
`/bin/sh -c command` inside the Terminal app's `TerminalView` (the `terminal_components` plugin),
in a PTY, so colours and progress lines look as they do in a shell. While it runs, its icon is a
stop sign and Run reads Stop. Click either to end the target's process group. A second click kills it.
Output stays out of the way: the Terminal button shows or hides a pane below the targets with
one tab per target that ran. A target that fails, rather than being stopped, opens that pane by itself.
Running the target again reuses its tab. Targets use their parameters' default values. Windows has
no PTY yet, so targets do not run there.

Drop a git folder onto the window to add its repository. File → Save Workspace writes a `.gitworkspace`
file of main-worktree roots; pass that file to reopen every repository at once. File → Remove from
Workspace (also on the row's context menu) drops the selected row's repository.

| Input | Action |
|---|---|
| Arrow keys | move between checkouts |
| Double-click / Enter | open the checkout in Changes if dirty, otherwise History |
| Ctrl+0 | open Overview |
| Ctrl+1 | open Changes |
| Ctrl+2 | open History |
| Ctrl+3 | open GitHub |
| Ctrl+4 | open Agents |
| Ctrl+O | open a workspace file |
| Ctrl+S | save the workspace |
| Ctrl+Shift+R | fetch every repository in the background |
| All / Needs attention | show every checkout, or only those with changes, conflicts or commits to sync |

Opening a checkout switches pages at once. Changes, History, branches, tags, worktrees and the
branch/ahead/behind status are read on worker threads (`git_repo_snapshot_async`,
`git_sync_status_async`) and applied on the UI thread when `evRepoLoaded` / `evSyncStatusLoaded`
arrive; the status bar says "Loading <name>..." meanwhile. One load per kind runs at a time, a
refresh requested during it runs afterwards, and results for a repository that is no longer open are
dropped (`repo_generation`). Tests set `sync_loads` or call `gc_refresh_all_sync()` to read inline.

**Changes** is the commit workspace. It opens with a summary line (branch, to
push or pull, staged/modified/new counts) and describes what Commit will do
("Commit 3 staged files" or "Nothing staged"). **History** shows commits and
branch details. **GitHub** lists issues and pull requests. **Agents** manages
agent tasks and revision review. The worktree combo under the menu switches
checkouts; View → Worktrees opens the same switcher.

The History sidebar is the branch desk: current / default / local / remote-only rows, last activity,
and toolbar actions that used to live only in dialogs — **Prune**, **Delete Merged**, and **Worktrees**.
View → All Commits loads `--all`; View → Reflog loads `git log -g`. Selecting a branch reloads that
branch's log instead of leaving you stuck on HEAD.

The page is two TableViews over the transient tables of the `workspace` database declared in
`gitclient.orion` (`db_schema_xml`, no adaptor code): `checkouts`, grouped by `project`, and `targets`,
a detail list that follows the selected checkout. `view_overview.c` fills them from
`git_workspace_checkouts` in `git_backend.c` (one `git_summary_t` per checkout) and from each checkout's
`launch.xml`. A saved workspace, several folder arguments, or `--overview` opens it:

```bash
apps/gitclient/share/demo/make_workspace.sh /tmp/ws
build/bin/gitclient /tmp/ws/workspace.gitworkspace
build/bin/gitclient $(cat /tmp/ws/paths.txt)
build/bin/gitclient /tmp/ws/work/api-gateway
```

![Overview](../../docs/screenshots/gitclient_overview.jpg)
![Focus](../../docs/screenshots/gitclient_focused.jpg)

## Committing, discarding and pushing safely

Write the message in the commit box on Changes: **Ctrl+K** (Commit → Write
Commit Message) puts the cursor in its summary, and **Ctrl+Enter** (Commit →
Commit Staged Files, or the Commit button on Changes) commits the staged files
with it. The Commit dialog remains only for Amend Last Commit.

**Staging lines.** As in GitHub Desktop, the diff of a modified file shows every
change since `HEAD`, and a check in the gutter marks each line the index holds.
Click a line's gutter to put it in or take it out, or drag down the gutter to set
every line it crosses the same way; click a hunk header's text, or
press **Enter** or **Space** on the current hunk (**Up**/**Down** move between
hunks), to toggle the whole hunk. The arrows in a hunk header's gutter show 20
more unchanged lines above it or below the hunk before, or the whole gap when it
is short; a row after the last hunk shows the lines below. Hunks whose gap
closes join, and the lines stay open when the diff reloads after staging. **View → Side by Side** shows the old file on the left and the new
one on the right, each removed line beside the added line that replaced it;
dragging there stays on one side. The index is rebuilt from `HEAD` with a patch of the
checked lines (`git apply --cached`); a removed line left unchecked stays as
context and an added one is left out. New, deleted, renamed and conflicted
files stage as a whole from the file list.

**Discard** never deletes work outright. Discarding one file, or every change,
runs `git stash push --include-untracked`, so the working tree ends up as
`checkout` plus `clean` would leave it, and the changes wait in the stash list
("Discarded changes to <file>") until **Pop Stash** brings them back or the
stash is dropped.

**Push** opens with the current branch selected. Its force option uses
`--force-with-lease`: it overwrites the remote branch only if nobody has pushed
to it since your last fetch. Prune appears only for Fetch. Every dialog closes
with **Escape**.

## Rebasing and resolving conflicts

**Branch → Rebase onto Default Branch** rebases the current branch onto the
default branch: onto its upstream, such as
`origin/main`, when it tracks one, otherwise onto the local branch. It is
refused on the default branch itself. **Rebase onto Selected Branch** uses the
branch selected in History, and **Merge Into Current** merges it. Rebases run
with `--autostash`, so uncommitted changes come back when the rebase ends or is
aborted.

When a rebase, merge, cherry-pick or revert stops, Git Client opens Changes with
a bar above the panes. The bar names the operation and the commit that stopped
("Rebasing feature onto origin/main", "Commit 2 of 5: ..."). Its badge counts
the conflicted files, and the status bar repeats the progress. Conflicted files
carry a red icon. Resolve each one from the file menu or the context menu:

| Command | Effect |
|---|---|
| Use My Version | Keeps the current branch's side. During a rebase that is the commit being replayed (git's `--theirs`); in a merge or pick it is `--ours`. |
| Use Their Version | Keeps the other side. |
| Mark Resolved | Stages a file edited by hand; refused while `<<<<<<<` or `>>>>>>>` markers remain. |

**Continue** is enabled once no conflicts remain. It runs `rebase --continue`,
`cherry-pick --continue` or `revert --continue`, or commits the merge, with
`GIT_EDITOR=true` so no editor opens. If the next commit conflicts too, the bar
moves on to it. **Skip Commit** (not for merges) leaves out the commit that
stopped, after a confirmation. **Abort** runs the operation's own `--abort` and
puts the branch back as it was. When a step fails, the message box shows git's
own explanation. The state comes from the repository (`rebase-merge`,
`MERGE_HEAD`, ...), so it also shows for operations started in a terminal.

## Agent tasks

Open **Agents** (Ctrl+4), then **Start Three Agents**. Enter one task per row
and choose Codex or Claude Code. The selected CLIs use their normal account
configuration and must be on the Git Client process's `PATH`. The batch takes
the open checkout's current commit as its base. Each task gets a separate
branch, worktree and terminal. **Agent Output** opens that terminal in
Overview, and **Stop Agent** stops only the selected task.

A successful run with changes saves a local snapshot commit on the task
branch. Selecting the task opens its diff against the original base.
**Run Reviewed Revision** opens a separate detached worktree at the snapshot
commit and runs the default application target from its committed
[`launch.xml`](#launch-targets-launchxml), including the build step when
specified. The launch worktree initializes the revision's submodules when
needed. Both the diff and the launch stay tied to the snapshot commit.

The queue lasts for the current Git Client session. Git retains the branches
and worktrees under `gitclient-worktrees` in the application settings directory,
and Overview can open them. Agent launch requires the built-in PTY, so it is
available on macOS and Linux.

## Launch targets (launch.xml)

A `launch.xml` at a repository's root says how to start that checkout. It is committed with the
code, so every worktree and branch shows its own targets: a level added on a branch appears only in
that worktree. Agents keep it current: when a change adds or renames a way to run the project, the
same change updates `launch.xml`.

```xml
<launch project="x-com">
    <target name="City" default="true" run="swift run XComCity" />
    <target name="Preset" run="swift run -c release XComCity">
        <env name="XCOM_AUTOSTART" value="${preset}" />
        <param name="preset" choices="preset1 preset2 preset3 demo" />
    </target>
    <target name="Map" dir="viewer" build="make" run="../build/ufo-viewer --map ${map}">
        <param name="map" default="tactical/scenes/special/tutorial.scene" />
    </target>
    <target name="Tests" kind="test" run="swift test" />
</launch>
```

| Element / attribute | Meaning |
|---|---|
| `<launch project=>` | Root element; `project` is informational. |
| `<target name= run=>` | A way to start the checkout. Names are unique within the file. |
| `build=` | Runs first; `run` starts only when it succeeds. |
| `dir=` | Directory, relative to the checkout, both commands run in. |
| `kind=` | `run` (default), `build` or `test`; the list marks each with its own icon. |
| `default="true"` | The target the Overview row shows under Runs (at most one). Without it, the first `run` target. |
| `<param name= choices= default=>` | A value substituted for `${name}` in `build`, `run` and env values. `default` falls back to the first of the space-separated `choices`. Values are shell-quoted. |
| `<env name= value=>` | An environment variable set for `run`. |

A target has at most 4 params and 4 env variables; a file at most 32 targets. A malformed file is
rejected as a whole: the reason goes to stderr with its line number and the Runs column says
"launch.xml has errors". `gc_launch.c` reads the file and builds each target's shell command
(`gc_launch_command`); this repository's own [launch.xml](../../launch.xml) is an example.

A checkout without a `launch.xml` gets guessed targets from the build files at its root
(`gc_launch_guess`): `make` and `make test` (or `make check`) for a Makefile, `swift`, `cargo` and
`go` run/build/test, a CMake build and `ctest`, and one target per `package.json` script, run with
npm, yarn or pnpm by lock file. Each is named after its command, and the Runs column marks the
default "(guessed)". **Save launch.xml** writes them to the checkout as a starting point; it never
replaces an existing file.

`make launch-check` (part of `make test`) keeps a repository's `launch.xml` honest: every
`make X` in `build=` or `run=`, tried with each of its params' choices, must be a target in make's
own database, and a command that starts a checkout file (`build/bin/gitclient`,
`python3 tools/x.py`) must name a file that exists or that make builds. The checker is
[tools/launch_check.py](../../tools/launch_check.py) and takes a checkout path.

## Rearranging views

Each navigation Page directly owns its [docking layout](../../docs/page-docking.md).
The initial split tree, orientations, and ratios remain declared in
`gitclient.orion`:

- Overview keeps the checkouts and their summary on the left, launch targets on the right.
- Changes keeps its files and commit form on the left, with Diff on the right.
- History keeps Branches, Tags, Stash, Worktrees, Commits, Files, and Diff in
  their existing positions. The original Stash pane still hides when empty.
- GitHub keeps Issues above Pull Requests.

Drag a view's tab onto another pane to group the views, onto its TabBar to choose
an insertion position, or near an edge to split. The snap overlay previews the
result. Empty source panes collapse, and Escape cancels a drag. Each navigation
page keeps its own layout while switching pages. Layout changes last for the
current app session; `.gitworkspace` continues to store repository paths.

Moving a view preserves its actual controls, database bindings, selections,
context menus, diff state, and commit draft. The Changes file list and commit
form move together. The View menu also provides Focus Next Pane (Ctrl+Alt+Tab),
Next View Tab (Ctrl+Tab), Move View to Next Pane (Ctrl+Shift+M), and directional
split commands (right: Ctrl+Shift+E, below: Ctrl+Shift+O). On macOS the primary
modifier is Command. Orion automatically supplies Split and Close at the right
of each pane's title bar. Alt changes Split Right to Split Down. These actions
target their own pane even when another has focus. Splitting separates the
current tab from its group; with one tab, Split Right/Down creates an empty
group for docking other views. Close hides the current view without discarding
its state or bindings. View → Show Closed Views restores it; Ctrl+Shift+W also
closes the active view. No per-app pane toolbar declaration is needed.

## Architecture

The application follows a **database-driven** pattern where the model layer defines data structures and the UI auto-populates from the database. Views contain minimal code — almost no manual population loops, no array management, no hardcoded column setup.

```
Git repo (.git/) ──git CLI──► git_backend.c ──► database_t (in-memory cache)
                                                       │
                                              ┌────────┼────────┐
                                              ▼        ▼        ▼
                                          branches  commits   files
                                          table     table     table
                                              │        │        │
                                              └────────┼────────┘
                                                       ▼
                                              TableViews (auto-populated)
```

### Key principle: the UI doesn't know about git

Views are bound to database columns in `gitclient.orion`. When you call `send_message(win, tvRefresh, 0, NULL)`, the tableview fetches records from the database and renders them automatically. No iteration, no column setup, no manual population.

## Files

| File | Purpose |
|------|---------|
| `gitclient.orion` | Declarative schema, capability map, shortcuts, toolbars, default pane trees and forms |
| `view_panes.c` | Routes view-navigation and docking commands to Page |
| `datasource/gitclient_db.c` | Database procedure — in-memory tables populated from git |
| `datasource/changes_database_proc.c` | Changes-tab adaptor — working-tree files from git status |
| `datasource/github_database_proc.c` | GitHub adaptor — issues and PRs from the gh CLI |
| `controller.c` | Business logic — `gc_load_from_git()`, stage, commit, branch |
| `git_backend.c` | Git CLI wrapper (popen-based) |
| `view_main.c` | Main window proc — event routing only |
| `view_diff.c` | Chooses the diff to show and marks the lines the index holds |
| `components/diff_view.c` | DiffView: parses a unified diff, wraps and paints it, toggles lines |
| `view_menubar.c` | Command dispatch |
| `dialogs/dlg_*.c` | Dialogs using generated forms |

## How it works

### 1. Schema in `.orion`

```xml
<databases>
  <database name="db" class="gitclient_db">
    <table name="commits">
      <field name="hash" type="string" length="41"/>
      <field name="author" type="string" length="64"/>
      <field name="date" type="string" length="20"/>
      <field name="subject" type="string" length="256"/>
    </table>
  </database>
</databases>
```

The compiler generates `db_commit_t`, `ID_DB_COMMITS`, `commits_fields[]`, etc.

### 2. Form binding in `.orion`

```xml
<form name="main_window" width="800" height="480"
      role="host" active-page="changes_page" flags="statusbar">
  <Page form="overview_page" command="view.overview" />
  <Page form="changes_page" command="view.changes" />
  <Page form="history_page" command="view.history" />
  <Page form="github_page" command="view.github" />
  <Page form="agents_page" command="view.agents" />
</form>

<form name="history_page" title="History" width="800" height="440" role="page"
      icon="gc-nav-history" checked-icon="gc-nav-history-fill" focus="log">
  <TableView name="log" source="db.commits">
    <Column field="subject" title="Subject" width="0" />
    <Column field="author" title="Author" width="110" />
    <Column field="date" title="Date" width="90" />
  </TableView>
</form>
```

No C code is needed for column setup. The tableview reads field IDs from the
form definition. This abbreviated example shows the host's five direct page
children, with Changes selected initially.
`page_host_init` connects runtime page procedures to these declarations.
Orion owns page creation, docking, visibility, tab selection, and focus restoration;
`evPageChanged` triggers Git Client's refresh and status logic. The existing
page layouts stay in their forms. See [PageHost and Page](../../docs/page-host.md).

### 3. Populate from git

```c
void gc_load_from_git(void) {
    // Clear tables
    send_db_message(gc->db, dbDelete, ID_DB_COMMITS, (void*)(intptr_t)0);

    // Fetch from git and insert
    git_commit_t raw[500];
    int count = git_get_log(gc->repo, raw, 500);
    for (int i = 0; i < count; i++) {
        db_commit_t rec = {0};
        strncpy(rec.subject, raw[i].subject, sizeof(rec.subject) - 1);
        send_db_message(gc->db, dbInsert, ID_DB_COMMITS, &rec);
    }
}
```

### 4. Refresh

```c
void gc_refresh_all(void) {
    gc_load_from_git();  // populate DB from git
    send_message(gc->log_win, tvRefresh, 0, NULL);  // tableview auto-updates
}
```

That's it. No array bounds checking, no max count limits, no manual iteration.

## Database as query layer

The database is **not persisted** — git is the source of truth. The database is a structured cache that views query uniformly:

```c
// Fetch all commits
result_node_t *commits = send_db_message(gc->db, dbFetch,
    MAKEDWORD(ID_DB_COMMITS, 0), (void*)(intptr_t)0);

// Find specific record
db_branch_t *branch = send_db_message(gc->db, dbFind,
    MAKEDWORD(ID_DB_BRANCHES, ID_DB_BRANCHES_NAME), (void*)"main");

// Free result lists
free_result_list(commits);
```

## Dialogs

Dialogs use generated forms. The view file is just an event handler:

```c
bool gc_show_commit_dialog(window_t *parent, bool amend) {
    commit_dlg_state_t st = { .amend_requested = amend };
    show_dialog_from_form(&gc_commit_dialog_form, "Commit", parent,
                          commit_dlg_proc, &st);
    return st.result;
}
```

The form definition (`gc_commit_dialog_form`) is generated from the `.orion` file — controls, layout, button IDs, all declarative.

## Building

```sh
make build/bin/gitclient
```

The build system:
1. Runs `orionc` to generate `build/generated/apps/gitclient/gitclient.h` from `gitclient.orion`
2. Compiles the GitClient sources in `apps/gitclient/` into one executable

## Adding a new data source

1. Add table to `gitclient.orion`:
   ```xml
   <table name="tags">
     <field name="name" type="string" length="128"/>
     <field name="hash" type="string" length="41"/>
   </table>
   ```

2. Add fetch logic to `controller.c`:
   ```c
   git_tag_t raw[128];
   int count = git_get_tags(gc->repo, raw, 128);
   for (int i = 0; i < count; i++) {
       db_tag_t rec = {0};
       strncpy(rec.name, raw[i].name, sizeof(rec.name) - 1);
       send_db_message(gc->db, dbInsert, ID_DB_TAGS, &rec);
   }
   ```

3. Add a `<TableView source="db.tags">` to a form.

No view code to write. The tableview auto-populates.
