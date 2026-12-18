#ifndef __TV_STORAGE_H__
#define __TV_STORAGE_H__

#include <stdbool.h>

#define TV_SONG_SLOTS 5

bool tv_save_slot(int slot);
bool tv_load_slot(int slot);
bool tv_has_slot(int slot);

#endif
