#include "scener.h"
#include <orion/commctl/commctl.h>
#include <orion/kernel/kernel.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#endif
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
extern char **environ;
#endif

typedef struct {
#ifdef _WIN32
  HANDLE process;
#else
  pid_t pid;
#endif
} pack_process_t;

typedef struct {
  char source[84], name[128];
  char *drawing;
} asset_t;

typedef struct {
  window_t *list;
  asset_t *items;
  int count, selected;
  pack_process_t job;
  uint32_t timer;
  FILE *output;
} browser_t;

/* Use argv, never a shell. Only the installed helper beside the executable runs. */
static FILE *pack_job(pack_process_t *job, const char *source) {
  char path[4096];
  if (snprintf(path, sizeof path, "%s/scener-pack%s", ui_get_exe_dir(),
#ifdef _WIN32
      ".exe"
#else
      ""
#endif
      ) >= (int)sizeof path) return NULL;
#ifdef _WIN32
  SECURITY_ATTRIBUTES security = {sizeof security, NULL, TRUE};
  HANDLE read_pipe = NULL, write_pipe = NULL;
  if (!CreatePipe(&read_pipe, &write_pipe, &security, 0)) return NULL;
  SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOA startup = {0};
  PROCESS_INFORMATION process = {0};
  startup.cb = sizeof startup;
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  startup.hStdOutput = write_pipe;
  startup.hStdError = source ? write_pipe : GetStdHandle(STD_ERROR_HANDLE);
  size_t command_size = strlen(path) + (source ? strlen(source) : 0) + 32;
  char *command = malloc(command_size);
  if (!command) { CloseHandle(read_pipe); CloseHandle(write_pipe); return NULL; }
  /* The source tokens accepted by the pack catalog contain no quote or slash syntax. */
  int n = source ? snprintf(command, command_size, "\"%s\" fetch \"%s\"", path, source) :
                   snprintf(command, command_size, "\"%s\" catalog", path);
  FILE *stream = _fdopen(_open_osfhandle((intptr_t)read_pipe, _O_RDONLY | _O_TEXT), "r");
  BOOL started = stream && n >= 0 && (size_t)n < command_size &&
      CreateProcessA(path, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, ui_get_exe_dir(), &startup, &process);
  free(command);
  CloseHandle(write_pipe);
  if (!started) {
    if (stream) fclose(stream); else CloseHandle(read_pipe);
    return NULL;
  }
  CloseHandle(process.hThread);
  job->process = process.hProcess;
  return stream;
#else
  char *args[] = {path, source ? "fetch" : "catalog", (char *)source, NULL};
  int fds[2];
  if (pipe(fds)) return NULL;
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addclose(&actions, fds[0]);
  posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
  if (source) posix_spawn_file_actions_adddup2(&actions, fds[1], STDERR_FILENO);
  posix_spawn_file_actions_addclose(&actions, fds[1]);
  FILE *stream = fdopen(fds[0], "r");
  int error = !stream || posix_spawn(&job->pid, path, &actions, NULL, args, environ);
  posix_spawn_file_actions_destroy(&actions);
  close(fds[1]);
  if (!stream) close(fds[0]);
  else if (error) fclose(stream);
  return error ? NULL : stream;
#endif
}

static int pack_wait(pack_process_t job, int *status, bool block) {
#ifdef _WIN32
  DWORD wait = WaitForSingleObject(job.process, block ? INFINITE : 0);
  if (wait == WAIT_TIMEOUT) return 0;
  DWORD code = 1;
  if (wait != WAIT_OBJECT_0 || !GetExitCodeProcess(job.process, &code)) code = 1;
  *status = (int)code;
  CloseHandle(job.process);
  return 1;
#else
  pid_t result = waitpid(job.pid, status, block ? 0 : WNOHANG);
  return result == job.pid ? 1 : result < 0 ? -1 : 0;
#endif
}

static void pack_stop(pack_process_t job) {
#ifdef _WIN32
  TerminateProcess(job.process, 1);
#else
  kill(job.pid, SIGTERM);
#endif
}

static void clear_items(browser_t *b) {
  for (int i = 0; i < b->count; i++) free(b->items[i].drawing);
  free(b->items);
  b->items = NULL;
  b->count = 0;
  b->selected = -1;
}

static void select_asset(window_t *win, int index) {
  browser_t *b = win->userdata;
  b->selected = index;
  asset_t *a = index >= 0 && index < b->count ? &b->items[index] : NULL;
  bool installed = a && a->drawing;
  bool scene = g_app && g_app->active_doc;
  enable_window(get_window_item(win, ID_ASSETS_ADD), installed && scene);
  enable_window(get_window_item(win, ID_ASSETS_INSTALL), a && !installed);
  send_message(get_window_item(win, ID_ASSETS_PREVIEW), imageSetPath, 0, installed ? a->drawing : NULL);
  set_window_item_text(win, ID_ASSETS_STATUS, "%s", !a ? "No characters available." :
    !installed ? "Install this pack to preview and add its characters." :
    !scene ? "Open a scene to add characters." : "Double-click a character to add it to the active scene.");
}

static void refresh_assets(window_t *win) {
  browser_t *b = win->userdata;
  int previous = b->selected, status = 0;
  pack_process_t job;
  FILE *stream = pack_job(&job, NULL);
  send_message(b->list, RVM_CLEAR, 0, NULL);
  clear_items(b);
  char line[4608];
  while (stream && fgets(line, sizeof line, stream)) {
    asset_t a = {0};
    int ready, offset = 0;
    line[strcspn(line, "\r\n")] = 0;
    if (sscanf(line, "%83s %127s %d%n", a.source, a.name, &ready, &offset) != 3 ||
        strncmp(a.source, "pack:", 5)) continue;
    asset_t *items = realloc(b->items, (b->count + 1) * sizeof a);
    if (!items) break;
    b->items = items;
    const char *sub[] = {a.source + 5, ready ? "Installed" : "Drive"};
    reportview_item_t item = {.text=a.name, .color=get_sys_color(brTextNormal),
                              .subitems={sub[0],sub[1]}, .subitem_count=2};
    if ((int)send_message(b->list, RVM_ADDITEM, 0, &item) < 0) break;
    if (ready && line[offset] == '\t') a.drawing = strdup(line + offset + 1);
    b->items[b->count++] = a;
  }
  if (stream) { fclose(stream); if (pack_wait(job, &status, true) != 1) status = -1; }
  int row = b->count ? (previous >= 0 && previous < b->count ? previous : 0) : -1;
  if (row >= 0) send_message(b->list, RVM_SETSELECTION, row, NULL);
  select_asset(win, row);
  if (!stream || status) set_window_item_text(win, ID_ASSETS_STATUS, "Cannot load packs. Check the Scener installation.");
}

result_t scener_assets_proc(window_t *win, uint32_t msg, uint32_t wp, void *lp) {
  browser_t *b = win->userdata;
  if (msg == evCreate) {
    b = allocate_window_data(win, sizeof *b);
    if (!b) return false;
    b->selected = -1;
    b->list = get_window_item(win, ID_ASSETS_LIST);
    send_message(b->list, RVM_SETVIEWMODE, RVM_VIEW_REPORT, NULL);
    send_message(b->list, RVM_SETCOLUMNTITLESVISIBLE, 1, NULL);
    reportview_column_t columns[] = {{"Character", 96}, {"Pack / version", 132}, {"Source", 0}};
    for (int i = 0; i < 3; i++) send_message(b->list, RVM_ADDCOLUMN, 0, &columns[i]);
    refresh_assets(win);
    return true;
  }
  if (!b) return false;
  if (msg == evDestroy) {
    if (b->output) {
      axCancelTimer(b->timer);
      pack_stop(b->job);
      fclose(b->output);
      int status;
      pack_wait(b->job, &status, true);
    }
    clear_items(b);
    return true;
  }
  if (msg == evTimer && b->timer && wp == b->timer) {
    int status;
    if (pack_wait(b->job, &status, false) != 1) return true;
    axCancelTimer(b->timer);
    b->timer = 0;
    char message[512] = "Installation failed. Check the connection and try again.";
    if (status) fgets(message, sizeof message, b->output);
    fclose(b->output);
    b->output = NULL;
    enable_window(b->list, true);
    enable_window(get_window_item(win, ID_ASSETS_REFRESH), true);
    refresh_assets(win);
    message[strcspn(message, "\r\n")] = 0;
    set_window_item_text(win, ID_ASSETS_STATUS, "%s", status ? message : "Pack installed. Select a character to add.");
    return true;
  }
  if (msg != evCommand) return false;
  if (HIWORD(wp) == btnClicked && LOWORD(wp) == ID_ASSETS_CLOSE) { end_dialog(win, 0); return true; }
  if (b->output) return true;
  if (lp == b->list && HIWORD(wp) == RVN_SELCHANGE) { select_asset(win, LOWORD(wp)); return true; }
  if (HIWORD(wp) == btnClicked && LOWORD(wp) == ID_ASSETS_REFRESH) { refresh_assets(win); return true; }
  if (lp == b->list && HIWORD(wp) == RVN_DBLCLK) select_asset(win, LOWORD(wp));
  else if (HIWORD(wp) != btnClicked || (LOWORD(wp) != ID_ASSETS_ADD && LOWORD(wp) != ID_ASSETS_INSTALL)) return false;
  if (b->selected < 0 || b->selected >= b->count) return true;
  asset_t *a = &b->items[b->selected];
  if (a->drawing) {
    if (g_app->active_doc && scener_add_character(win, a->source, a->name)) end_dialog(win, 1);
  } else {
    b->output = pack_job(&b->job, a->source);
    if (!b->output) { set_window_item_text(win, ID_ASSETS_STATUS, "Could not start the pack installer."); return true; }
    enable_window(b->list, false);
    enable_window(get_window_item(win, ID_ASSETS_REFRESH), false);
    enable_window(get_window_item(win, ID_ASSETS_INSTALL), false);
    set_window_item_text(win, ID_ASSETS_STATUS, "Installing and verifying the character pack…");
    b->timer = axSetTimer(win, 150, NULL, true);
  }
  return true;
}

void scener_asset_browser(window_t *parent) {
  show_dialog_from_form_ex(&scener_assets_form, "Asset Browser", parent,
      WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, scener_assets_proc, NULL);
}
