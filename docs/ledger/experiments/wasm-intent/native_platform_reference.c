#include "platform/platform.h"
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <unistd.h>
#include <lua.h>
#include <lauxlib.h>
bool_t
axMkDir(char const *path)
{
  if (mkdir(path, 0777) == 0)
    return TRUE;

  if (errno == EEXIST) {
    /* Verify it's actually a directory, not a file */
    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode))
      return TRUE;
  }

  return FALSE;
}

bool_t
axListDir(char const *path, AXDirCallback cb, void *userdata)
{
  DIR *dir = opendir(path);
  if (!dir)
    return FALSE;

  struct dirent *ent;
  while ((ent = readdir(dir)) != NULL) {
    if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
      continue;

    char full[1024];
    int n = snprintf(full, sizeof(full), "%s/%s", path, ent->d_name);
    if (n < 0 || (size_t)n >= sizeof(full))
      continue; /* path too long, skip entry */

    struct stat st;
    if (stat(full, &st) != 0)
      continue;

    AXdirent entry;
    memset(&entry, 0, sizeof(entry));
    strncpy(entry.name, ent->d_name, sizeof(entry.name) - 1);
    entry.is_directory = S_ISDIR(st.st_mode) ? TRUE : FALSE;
    entry.is_hidden    = (ent->d_name[0] == '.') ? TRUE : FALSE;
    entry.size         = entry.is_directory ? 0 : (size_t)st.st_size;
    entry.modified     = st.st_mtime;

    if (!cb(&entry, userdata))
      break;
  }

  closedir(dir);
  return TRUE;
}

bool_t
axPathExists(char const *path)
{
  struct stat st;
  return (path && stat(path, &st) == 0) ? TRUE : FALSE;
}

const char *ui_get_exe_dir(void) {
  static char buf[4096];
  buf[0] = '\0';

#if defined(AX_PLATFORM_ANDROID)
  // Bundled files are unpacked to private storage as bin/../share, like a desktop install.
  snprintf(buf, sizeof(buf), "%s/bin", axLibDirectory());
#elif defined(_WIN32) || defined(_WIN64)
  DWORD len = GetModuleFileNameA(NULL, buf, (DWORD)sizeof(buf));
  if (len == 0 || len >= (DWORD)sizeof(buf)) { buf[0] = '\0'; return buf; }
  char *last = strrchr(buf, '\\');
  if (last) *last = '\0';
#elif defined(__APPLE__)
  uint32_t size = (uint32_t)sizeof(buf);
  if (_NSGetExecutablePath(buf, &size) != 0) { buf[0] = '\0'; return buf; }
  char *last = strrchr(buf, '/');
  if (last) *last = '\0';
#else
  ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (len <= 0) { buf[0] = '\0'; return buf; }
  buf[len] = '\0';
  char *last = strrchr(buf, '/');
  if (last) *last = '\0';
#endif

#ifdef AX_PLATFORM_IOS
  // Preserve the shared bin/../share resource convention inside a flat iOS bundle.
  size_t len = strlen(buf);
  if (len + 4 < sizeof(buf)) strcat(buf, "/bin");
#endif
  return buf;
}


// Native oracle excludes unused desktop/UI modules. Any attempt to load one fails.
int luaopen_orion_application(lua_State *l){return luaL_error(l,"Unqualified UI module in native reference");}
int luaopen_orion_db(lua_State *l){return luaL_error(l,"Unqualified UI module in native reference");}
int luaopen_orion_remote_native(lua_State *l){return luaL_error(l,"Unqualified UI module in native reference");}
int luaopen_orion_window_native(lua_State *l){return luaL_error(l,"Unqualified UI module in native reference");}
#include <stdlib.h>
time_t __wrap_time(time_t *p){const char *s=getenv("LEDGER_REFERENCE_FIXED_UTC");if(!s)abort();time_t t=(time_t)strtoll(s,NULL,10);if(p)*p=t;return t;}
