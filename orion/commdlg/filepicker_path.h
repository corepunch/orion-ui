// Canonical, headless path normalization used by the shared file picker.
#ifndef ORION_FILEPICKER_PATH_H
#define ORION_FILEPICKER_PATH_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#ifndef _MSC_VER
#include <strings.h>
#endif

static inline bool fp_path_absolute(const char *name) {
  return name && (name[0] == '/' || name[0] == '\\' || (name[0] && name[1] == ':'));
}

static inline bool fp_complete_filename(const char *name, const char *ext, char *out, size_t cap) {
  if (!name || !*name || !out || !cap) return false;
  size_t n = strlen(name), e = ext ? strlen(ext) : 0;
  if (n >= cap) return false;
  if (e && n >= e) {
#ifdef _MSC_VER
    if (!_stricmp(name + n - e, ext)) e = 0;
#else
    if (!strcasecmp(name + n - e, ext)) e = 0;
#endif
  }
  if (e >= cap - n) return false;
  memcpy(out, name, n);
  if (e) memcpy(out + n, ext, e);
  out[n + e] = 0;
  return true;
}

static inline bool fp_save_full_path(const char *dir, const char *name, char *out, size_t cap) {
  if (!name || !*name || !out || !cap) return false;
  int n;
  if (fp_path_absolute(name)) n = snprintf(out, cap, "%s", name);
  else {
    if (!dir || !*dir) return false;
    size_t len = strlen(dir);
    bool separator = dir[len - 1] == '/' || dir[len - 1] == '\\';
    n = snprintf(out, cap, "%s%s%s", dir, separator ? "" : "/", name);
  }
  return n >= 0 && (size_t)n < cap;
}
#endif
