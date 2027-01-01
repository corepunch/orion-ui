#ifndef CHARACTER_JPEG_H
#define CHARACTER_JPEG_H
/* Chroma is enlarged here and not by libjpeg: from version 7 on it does so in another way than Pillow's
 * libjpeg-turbo, and the colours beside an outline decide what counts as paper. */
#include <setjmp.h>
#include "character.h"
#include <jpeglib.h> /* needs the stdio.h from above */

enum { JPEG_BLOCK = 8, JPEG_PARTS = 3, JPEG_MAX_SIDE = 16384 };
typedef struct { struct jpeg_error_mgr base; jmp_buf jump; } jpeg_failure_t;

static void jpeg_failed(j_common_ptr codec) { longjmp(((jpeg_failure_t *)codec->err)->jump, 1); }
static void jpeg_silent(j_common_ptr codec) { (void)codec; }
static uint8_t jpeg_byte(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* One row, each sample three parts its own and one part its neighbour's, with the weights of `scale` shared by both rows. */
static void jpeg_widen(const int *from, int count, int scale, int down, int up, int shift, uint8_t *out) {
	for (int x = 0; x < count; x++) {
		int own = from[x], left = x ? from[x - 1] : own, right = x + 1 < count ? from[x + 1] : own;
		out[2 * x] = (uint8_t)(x ? (3 * own + left + down) >> shift : (4 * own + (scale == 1 ? 0 : down)) >> shift);
		out[2 * x + 1] = (uint8_t)(x + 1 < count ? (3 * own + right + up) >> shift : (4 * own + (scale == 1 ? 0 : up)) >> shift);
	}
}

static uint8_t *jpeg_read(const char *path, int *width, int *height, char error[CHARACTER_ERROR]) {
	FILE *file = fopen(path, "rb");
	struct jpeg_decompress_struct codec = {0};
	jpeg_failure_t failure;
	uint8_t *volatile planes = NULL, *volatile rgb = NULL;
	int *volatile line = NULL;
	if (!file) { snprintf(error, CHARACTER_ERROR, "cannot read %.400s", path); return NULL; }
	codec.err = jpeg_std_error(&failure.base);
	failure.base.error_exit = jpeg_failed;
	failure.base.output_message = jpeg_silent;
	if (setjmp(failure.jump)) {
		snprintf(error, CHARACTER_ERROR, "%.400s is no JPEG drawing in colour", path);
		jpeg_destroy_decompress(&codec);
		fclose(file); free(planes); free(rgb); free(line);
		return NULL;
	}
	jpeg_create_decompress(&codec);
	jpeg_stdio_src(&codec, file);
	jpeg_read_header(&codec, TRUE);
	if (codec.num_components != JPEG_PARTS || codec.jpeg_color_space != JCS_YCbCr || codec.image_width > JPEG_MAX_SIDE || codec.image_height > JPEG_MAX_SIDE)
		longjmp(failure.jump, 1);
	const jpeg_component_info *part = codec.comp_info;
	int across = part[0].h_samp_factor, down = part[0].v_samp_factor;
	if (across > 2 || down > across || part[1].h_samp_factor != 1 || part[1].v_samp_factor != 1 || part[2].h_samp_factor != 1 || part[2].v_samp_factor != 1)
		longjmp(failure.jump, 1);
	codec.raw_data_out = TRUE;
	codec.do_fancy_upsampling = FALSE;
	jpeg_start_decompress(&codec);
	int w = (int)codec.output_width, h = (int)codec.output_height, stride = w + 4 * JPEG_BLOCK, rows = h + 4 * JPEG_BLOCK;
	int cw = (w + across - 1) / across, ch = (h + down - 1) / down;
	size_t plane = (size_t)stride * rows;
	planes = calloc(JPEG_PARTS, plane);
	rgb = malloc((size_t)w * h * 3);
	line = malloc(sizeof(int) * cw + 2 * (size_t)stride);
	if (!planes || !rgb || !line) longjmp(failure.jump, 1);
	while (codec.output_scanline < codec.output_height) {
		JSAMPROW lines[JPEG_PARTS][2 * JPEG_BLOCK];
		JSAMPARRAY parts[JPEG_PARTS];
		int y = (int)codec.output_scanline;
		for (int i = 0; i < JPEG_PARTS; i++) {
			int first = i ? y / down : y;
			parts[i] = lines[i];
			for (int j = 0; j < JPEG_BLOCK * (i ? 1 : down); j++) lines[i][j] = planes + plane * i + (size_t)stride * (first + j);
		}
		jpeg_read_raw_data(&codec, parts, (JDIMENSION)(JPEG_BLOCK * down));
	}
	uint8_t *wide = (uint8_t *)(line + cw);
	for (int y = 0; y < h; y++) {
		const uint8_t *luma = planes + (size_t)stride * y, *chroma[2];
		for (int i = 0; i < 2; i++) {
			const uint8_t *from = planes + plane * (i + 1), *own = from + (size_t)stride * (y / down);
			chroma[i] = own;
			if (across == 1) continue;
			if (down == 2) {
				int near = y / 2 + (y & 1 ? 1 : -1);
				const uint8_t *other = from + (size_t)stride * (near < 0 ? 0 : near >= ch ? ch - 1 : near);
				for (int x = 0; x < cw; x++) line[x] = 3 * own[x] + other[x];
				jpeg_widen(line, cw, 4, 8, 7, 4, wide + stride * i);
			} else {
				for (int x = 0; x < cw; x++) line[x] = own[x];
				jpeg_widen(line, cw, 1, 1, 2, 2, wide + stride * i);
			}
			chroma[i] = wide + stride * i;
		}
		for (int x = 0; x < w; x++) {
			/* Rec. 601 in 16-bit fixed point, rounded as libjpeg does. */
			int l = luma[x], b = chroma[0][x] - 128, r = chroma[1][x] - 128;
			uint8_t *out = rgb + ((size_t)y * w + x) * 3;
			out[0] = jpeg_byte(l + ((91881 * r + 32768) >> 16));
			out[1] = jpeg_byte(l + ((-22554 * b - 46802 * r + 32768) >> 16));
			out[2] = jpeg_byte(l + ((116130 * b + 32768) >> 16));
		}
	}
	jpeg_finish_decompress(&codec);
	jpeg_destroy_decompress(&codec);
	fclose(file); free(planes); free(line);
	*width = w; *height = h;
	return rgb;
}
#endif
