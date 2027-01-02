#include "../../plugins/models/character/hand_relief.h"
#include <stdio.h>

int main(void) {
	float source[CHARACTER_HAND_SOURCE_WIDTH * CHARACTER_HAND_SOURCE_HEIGHT];
	for (size_t i = 0; i < sizeof source / sizeof *source; i++) source[i] = .125f;
	const double panel[5] = {320, 360, 416, 464, 2};
	const double hand_uv[4][2] = {{.6625, .74375}, {.775, .74375}, {.775, .86875}, {.6625, .86875}};
	const double chart[4][2] = {{104, 0}, {128, 0}, {128, 36}, {104, 36}};
	const int32_t faces[2][3] = {{0, 1, 2}, {0, 2, 3}};
	const float expected = (float)(((149. / 253) * 2 - 1) * .7);
	for (int size = 256; size <= 512; size *= 2) {
		float *result = NULL;
		int count = 0;
		const int width = size / 128 * 24, height = size / 128 * 36;
		if (!character_hand_relief_build(source, panel, hand_uv, chart, 4, faces, 2, size, &result, &count) ||
		    count != width * height) {
			free(result);
			fputs("hand relief builder rejected the golden chart\n", stderr);
			return 1;
		}
		for (int i = 0; i < count; i++)
			if (!isfinite(result[i]) || fabs(result[i] - expected) > 1e-7) {
				fprintf(stderr, "hand relief golden mismatch at %d/%d: %.9g != %.9g\n", i, count, result[i], expected);
				free(result);
				return 1;
			}
		free(result);
	}
	puts("native hand relief golden: 256 and 512 passed");
	return 0;
}
