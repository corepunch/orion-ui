// tvOS can purge local files, so retain small arrangements in preferences.
#import <Foundation/Foundation.h>
#include "groove.h"
#include "tv_storage.h"
#include <unistd.h>

#define TV_SONG_MAX_BYTES (64u * 1024u)

static NSString *slot_key(int slot) {
  return slot >= 0 && slot < TV_SONG_SLOTS ? [NSString stringWithFormat:@"GrooveSongSlot%d", slot] : nil;
}

static NSString *temporary_song(void) {
  NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"groove-XXXXXX.groove"];
  char *name = strdup(path.fileSystemRepresentation);
  if (!name) return nil;
  int fd = mkstemps(name, 7);
  NSString *result = fd >= 0 ? [[NSFileManager defaultManager] stringWithFileSystemRepresentation:name length:strlen(name)] : nil;
  if (fd >= 0) close(fd);
  free(name);
  return result;
}

static bool builtin_song(const char *path) {
  song_t preview;
  return song_read_builtin_preview(path, &preview);
}

bool tv_has_slot(int slot) {
  @autoreleasepool {
    NSString *key = slot_key(slot);
    NSData *data = key ? [[NSUserDefaults standardUserDefaults] dataForKey:key] : nil;
    return data && data.length > 0 && data.length <= TV_SONG_MAX_BYTES;
  }
}

bool tv_save_slot(int slot) {
  @autoreleasepool {
    NSString *key = slot_key(slot);
    if (!key || !g_app) return false;
    bool builtins_only = true;
    app_lock();
    for (int i = 0; i < g_app->song.nclips; i++)
      if (g_app->song.clips[i].block < 0 || g_app->song.clips[i].block >= blocks_builtin_count()) builtins_only = false;
    app_unlock();
    if (!builtins_only) return false;
    NSString *path = temporary_song();
    if (!path) return false;
    const char *name = path.fileSystemRepresentation;
    bool ok = song_write_copy(name) && builtin_song(name);
    NSDictionary *attributes = ok ? [[NSFileManager defaultManager] attributesOfItemAtPath:path error:NULL] : nil;
    unsigned long long size = [attributes fileSize];
    NSData *data = size > 0 && size <= TV_SONG_MAX_BYTES ? [NSData dataWithContentsOfFile:path] : nil;
    if (!data || data.length != size) ok = false;
    if (ok) {
      [[NSUserDefaults standardUserDefaults] setObject:data forKey:key];
      g_app->filename[0] = 0;
      g_app->song_dirty = false;
    }
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
    return ok;
  }
}

bool tv_load_slot(int slot) {
  @autoreleasepool {
    NSString *key = slot_key(slot);
    NSData *data = key ? [[NSUserDefaults standardUserDefaults] dataForKey:key] : nil;
    if (!g_app || !data || !data.length || data.length > TV_SONG_MAX_BYTES) return false;
    NSString *path = temporary_song();
    if (!path) return false;
    const char *name = path.fileSystemRepresentation;
    bool ok = [data writeToFile:path atomically:NO] && builtin_song(name) && app_open_song(name);
    if (ok) g_app->filename[0] = 0;
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
    return ok;
  }
}
