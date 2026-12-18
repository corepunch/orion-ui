// Desktop remote mode uses ordinary projects in its own song directory.
#include "groove.h"
#include "tv_storage.h"

#ifndef AX_PLATFORM_TVOS
static bool tv_slot_path(int slot, char *path, size_t capacity) {
  if (!g_app || slot < 0 || slot >= TV_SONG_SLOTS) return false;
  char name[32];
  snprintf(name, sizeof(name), "Song-%d", slot + 1);
  return song_path_for_name(name, path, capacity);
}

bool tv_has_slot(int slot) {
  char path[512];
  if (!tv_slot_path(slot, path, sizeof(path))) return false;
  FILE *file = fopen(path, "rb");
  if (!file) return false;
  fclose(file);
  return true;
}

bool tv_save_slot(int slot) {
  char path[512];
  return tv_slot_path(slot, path, sizeof(path)) && app_save_song(path);
}

bool tv_load_slot(int slot) {
  char path[512];
  return tv_slot_path(slot, path, sizeof(path)) && app_open_song(path);
}
#endif
