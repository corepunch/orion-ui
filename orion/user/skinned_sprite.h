#ifndef __SKINNED_SPRITE_H__
#define __SKINNED_SPRITE_H__
#include "user.h"
#include "rect.h"

typedef struct skinned_sprite_s skinned_sprite_t;
typedef struct skinned_sprite_cache_s skinned_sprite_cache_t;
typedef struct { int first, count, interval; } sprite_clip_t;

skinned_sprite_t *skinned_sprite_load(const char *path);
void skinned_sprite_free(skinned_sprite_t *sprite);
bool skinned_sprite_clip(const skinned_sprite_t *sprite, const char *name, sprite_clip_t *clip);
bool skinned_sprite_frame(skinned_sprite_t *sprite, int frame);
irect16_t skinned_sprite_bounds(const skinned_sprite_t *sprite, irect16_t dst);
// One cache per view. Initialize to NULL and release when unbinding the model.
bool skinned_sprite_draw(const skinned_sprite_t *sprite, skinned_sprite_cache_t **cache, irect16_t dst);
void skinned_sprite_release_cache(skinned_sprite_cache_t **cache);
#endif
