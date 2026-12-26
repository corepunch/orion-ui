#include "file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <wchar.h>

static wchar_t *wide_path(const char *path) {
  int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
  if (!count) return NULL;
  wchar_t *wide = malloc((size_t)count * sizeof(*wide));
  if (wide && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, count)) { free(wide); return NULL; }
  return wide;
}
#else
#include <unistd.h>
#endif

bool file_replace(const char *source, const char *destination) {
  if (!source || !destination) { fprintf(stderr, "[file] replacement requires source and destination paths\n"); return false; }
#ifdef _WIN32
  wchar_t *from = wide_path(source), *to = wide_path(destination);
  bool ok = from && to && MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
  DWORD error = ok ? 0 : GetLastError();
  free(from); free(to);
  if (!ok) fprintf(stderr, "[file] cannot replace %s: Windows error %lu\n", destination, (unsigned long)error);
#else
  bool ok = rename(source, destination) == 0;
  if (!ok) { fprintf(stderr, "[file] cannot replace %s: ", destination); perror(NULL); }
#endif
  return ok;
}

// Stage privately in the target directory; atomic creation (not replacement)
// prevents races with an existing user file, symlink, or another exporter.
bool file_write_new(const char *destination, const void *bytes, size_t length) {
  if (!destination || !destination[0] || (!bytes && length)) return false;
  size_t path_len = strlen(destination);
  if (path_len > 4096) return false;
  char *temporary = malloc(path_len + 16);
  if (!temporary) return false;
  snprintf(temporary, path_len + 16, "%s.tmp.XXXXXX", destination);
  int fd = -1;
#ifdef _WIN32
  wchar_t *target = wide_path(destination), *temp = wide_path(temporary);
  if (target && temp && !_wmktemp_s(temp, wcslen(temp) + 1))
    fd = _wopen(temp, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
#else
  fd = mkstemp(temporary);
#endif
  bool ok = fd >= 0;
  const unsigned char *p = bytes;
  while (ok && length) {
    unsigned chunk = (unsigned)(length > 1048576 ? 1048576 : length);
#ifdef _WIN32
    int done = _write(fd, p, chunk);
#else
    ssize_t done = write(fd, p, chunk);
#endif
    if (done < 0 && errno == EINTR) continue;
    if (done <= 0) { ok = false; break; }
    p += done; length -= (size_t)done;
  }
#ifdef _WIN32
  if (fd >= 0) {
    if (ok && _commit(fd)) ok = false;
    if (_close(fd)) ok = false;
    if (ok) ok = MoveFileExW(temp, target, MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) _wunlink(temp);
  }
  free(target); free(temp);
#else
  if (fd >= 0) {
    if (ok && fsync(fd)) ok = false;
    if (close(fd)) ok = false;
    if (ok) ok = link(temporary, destination) == 0;
    unlink(temporary);
  }
#endif
  free(temporary);
  return ok;
}
