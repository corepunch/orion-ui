#ifndef CHARACTER_IMAGE_RGBA_H
#define CHARACTER_IMAGE_RGBA_H
/* Small checked RGBA allocation shared by character checks and draft proofs. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stddef.h>
#include <limits.h>

static bool character_rgba_take(uint8_t **rgba, int width, int height) {
	if (width < 1 || height < 1 || (size_t)width > SIZE_MAX / 4 / (size_t)height) return false;
	*rgba = malloc((size_t)width * height * 4);
	if (!*rgba) return false;
	for (size_t i = 0, n = (size_t)width * height; i < n; i++)
		(*rgba)[4*i] = (*rgba)[4*i+1] = (*rgba)[4*i+2] = 255, (*rgba)[4*i+3] = 255;
	return true;
}

static void character_rgba_free(uint8_t **rgba) {
	free(*rgba);
	*rgba = NULL;
}
#endif
