#ifndef CHARACTER_HAND_RELIEF_H
#define CHARACTER_HAND_RELIEF_H

/* Repack the generic joined-hand relief through a profile's source UV and atlas chart.
 * Inputs use the profile layout's vertex indices. The returned array is the hand
 * crop in row-major order, with NaN outside painted texels, as clothes_hands expects. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { CHARACTER_HAND_SOURCE_WIDTH = 96, CHARACTER_HAND_SOURCE_HEIGHT = 104 };

typedef struct { double r, g, b; } character_hand_rgb_t;

static double character_hand_clamp(double value, double low, double high) {
	return value < low ? low : value > high ? high : value;
}

static double character_hand_cross(double ax, double ay, double bx, double by) {
	return ax * by - ay * bx;
}

static uint8_t character_hand_byte(double value) {
	return (uint8_t)floor(character_hand_clamp(value, 0, 255) + .5);
}

/* Matches the 512-pixel master PNG: each channel keeps the relief in thirds of a level. */
static double character_hand_pixel(const float *source, const double panel[5], int x, int y, int channel) {
	if (x < (int)panel[0] || x >= (int)panel[2] || y < (int)panel[1] || y >= (int)panel[3])
		return channel == 2 ? 128 : 127;
	double relief = source[(size_t)(y - (int)panel[1]) * CHARACTER_HAND_SOURCE_WIDTH + x - (int)panel[0]];
	double shade = 1 + (relief / .7 + 1) * .5 * 253;
	return floor(shade + channel / 3.);
}

static character_hand_rgb_t character_hand_sample(const float *source, const double panel[5], double u, double v) {
	/* Master.sample uses bilinear sampling around pixel centres, including the neutral master outside handPanel. */
	double px = u - .5, py = v - .5;
	int x0 = (int)floor(px), y0 = (int)floor(py), x1 = x0 + 1, y1 = y0 + 1;
	double tx = px - x0, ty = py - y0;
	double channel[3];
	for (int c = 0; c < 3; c++) {
		double a = character_hand_pixel(source, panel, x0, y0, c) * (1 - tx) + character_hand_pixel(source, panel, x1, y0, c) * tx;
		double b = character_hand_pixel(source, panel, x0, y1, c) * (1 - tx) + character_hand_pixel(source, panel, x1, y1, c) * tx;
		channel[c] = a * (1 - ty) + b * ty;
	}
	return (character_hand_rgb_t){channel[0], channel[1], channel[2]};
}

static void character_hand_add(character_hand_rgb_t *to, character_hand_rgb_t from) {
	to->r += from.r;
	to->g += from.g;
	to->b += from.b;
}

static bool character_hand_touches(const double x[3], const double y[3], int px, int py) {
	for (int edge = 0; edge < 3; edge++) {
		int next = (edge + 1) % 3;
		double nx = y[edge] - y[next], ny = x[next] - x[edge];
		double lo = HUGE_VAL, hi = -HUGE_VAL;
		for (int k = 0; k < 3; k++) {
			double d = nx * x[k] + ny * y[k];
			if (d < lo) lo = d;
			if (d > hi) hi = d;
		}
		double centre = nx * (px + .5) + ny * (py + .5), radius = .5 * (fabs(nx) + fabs(ny));
		if (hi < centre - radius || lo > centre + radius) return false;
	}
	return true;
}

static void character_hand_closest_uv(const double x[3], const double y[3], const double u[3], const double v[3],
                                     double px, double py, double *su, double *sv) {
	double det = character_hand_cross(x[1] - x[0], y[1] - y[0], x[2] - x[0], y[2] - y[0]);
	double b = character_hand_cross(px - x[0], py - y[0], x[2] - x[0], y[2] - y[0]) / det;
	double c = character_hand_cross(x[1] - x[0], y[1] - y[0], px - x[0], py - y[0]) / det;
	if (b >= -1e-9 && c >= -1e-9 && b + c <= 1 + 1e-9) {
		*su = u[0] + b * (u[1] - u[0]) + c * (u[2] - u[0]);
		*sv = v[0] + b * (v[1] - v[0]) + c * (v[2] - v[0]);
		return;
	}
	double best = HUGE_VAL;
	*su = u[0]; *sv = v[0];
	for (int edge = 0; edge < 3; edge++) {
		int next = (edge + 1) % 3;
		double dx = x[next] - x[edge], dy = y[next] - y[edge];
		double length = dx * dx + dy * dy;
		double t = length ? character_hand_clamp(((px - x[edge]) * dx + (py - y[edge]) * dy) / length, 0, 1) : 0;
		double qx = x[edge] + dx * t, qy = y[edge] + dy * t;
		double distance = (px - qx) * (px - qx) + (py - qy) * (py - qy);
		if (distance < best) {
			best = distance;
			*su = u[edge] + (u[next] - u[edge]) * t;
			*sv = v[edge] + (v[next] - v[edge]) * t;
		}
	}
}

static bool character_hand_relief_build(const float *source, const double panel[5], const double (*hand_uv)[2],
	                                    const double (*chart)[2], int vertex_count, const int32_t (*faces)[3],
	                                    int face_count, int size, float **result, int *result_count) {
	if (result) *result = NULL;
	if (result_count) *result_count = 0;
	if (!source || !panel || !hand_uv || !chart || !faces || !result || !result_count || vertex_count < 1 ||
	    face_count < 1 || (size != 256 && size != 512) || !(panel[2] > panel[0]) || !(panel[3] > panel[1])) return false;
	for (int i = 0; i < 5; i++) if (!isfinite(panel[i])) return false;
	for (int i = 0; i < vertex_count; i++)
		if (!isfinite(hand_uv[i][0]) || !isfinite(hand_uv[i][1]) || !isfinite(chart[i][0]) || !isfinite(chart[i][1])) return false;

	const int scale = size / 128;
	const int left = (int)nearbyint(104. * scale), top = 0;
	const int right = (int)nearbyint(128. * scale), bottom = (int)nearbyint(36. * scale);
	const int width = right - left, height = bottom - top;
	if (width < 1 || height < 1 || (size_t)width > SIZE_MAX / (size_t)height / sizeof(float)) return false;
	const size_t count = (size_t)width * height;
	/* Keep a one-pixel margin: the Python baker dilates the full atlas before taking this crop. */
	const int work_left = left > 0 ? left - 1 : 0;
	const int work_top = top > 0 ? top - 1 : 0;
	const int work_right = right < size ? right + 1 : size;
	const int work_bottom = bottom < size ? bottom + 1 : size;
	const int work_width = work_right - work_left, work_height = work_bottom - work_top;
	const size_t work_count = (size_t)work_width * work_height;
	character_hand_rgb_t *colour = calloc(work_count, sizeof *colour), *fallback = calloc(work_count, sizeof *fallback);
	uint16_t *covered = calloc(work_count, sizeof *covered);
	uint8_t *valid = calloc(work_count, 1), *has_fallback = calloc(work_count, 1);
	float *baked = malloc(work_count * sizeof *baked);
	float *output = malloc(count * sizeof *output);
	if (!colour || !fallback || !covered || !valid || !has_fallback || !baked || !output) {
		free(colour); free(fallback); free(covered); free(valid); free(has_fallback); free(baked); free(output); return false;
	}

	for (int f = 0; f < face_count; f++) {
		int id[3] = {faces[f][0], faces[f][1], faces[f][2]};
		if (id[0] < 0 || id[1] < 0 || id[2] < 0 || id[0] >= vertex_count || id[1] >= vertex_count || id[2] >= vertex_count) {
			free(colour); free(fallback); free(covered); free(valid); free(has_fallback); free(baked); free(output); return false;
		}
		double x[3], y[3], u[3], v[3];
		for (int k = 0; k < 3; k++) {
			x[k] = nearbyint(chart[id[k]][0] * scale * 1e8) / 1e8;
			y[k] = nearbyint(chart[id[k]][1] * scale * 1e8) / 1e8;
			u[k] = nearbyint(hand_uv[id[k]][0] * 512 * 1e8) / 1e8;
			v[k] = nearbyint(hand_uv[id[k]][1] * 512 * 1e8) / 1e8;
		}
		double det = character_hand_cross(x[1] - x[0], y[1] - y[0], x[2] - x[0], y[2] - y[0]);
		if (fabs(det) < 1e-12) continue;
		int x0 = (int)floor(fmax(work_left, fmin(x[0], fmin(x[1], x[2]))));
		int x1 = (int)floor(fmin(work_right, fmax(x[0], fmax(x[1], x[2])))) + 1;
		int y0 = (int)floor(fmax(work_top, fmin(y[0], fmin(y[1], y[2]))));
		int y1 = (int)floor(fmin(work_bottom, fmax(y[0], fmax(y[1], y[2])))) + 1;
		if (x0 < work_left) x0 = work_left; if (x1 > work_right) x1 = work_right;
		if (y0 < work_top) y0 = work_top; if (y1 > work_bottom) y1 = work_bottom;
		for (int py = y0; py < y1; py++) for (int px = x0; px < x1; px++) {
			size_t at = (size_t)(py - work_top) * work_width + (px - work_left);
			for (int sy = 0; sy < 4; sy++) for (int sx = 0; sx < 4; sx++) {
				unsigned bit = (unsigned)(sy * 4 + sx);
				if (covered[at] & (1u << bit)) continue;
				double qx = px + (sx + .5) / 4., qy = py + (sy + .5) / 4.;
				double w1 = character_hand_cross(qx - x[0], qy - y[0], x[2] - x[0], y[2] - y[0]) / det;
				double w2 = character_hand_cross(x[1] - x[0], y[1] - y[0], qx - x[0], qy - y[0]) / det;
				double w0 = 1 - w1 - w2;
				if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) continue;
				double su = u[0] + w1 * (u[1] - u[0]) + w2 * (u[2] - u[0]);
				double sv = v[0] + w1 * (v[1] - v[0]) + w2 * (v[2] - v[0]);
				character_hand_add(&colour[at], character_hand_sample(source, panel, su, sv));
				covered[at] |= (uint16_t)(1u << bit);
			}
			if (!covered[at] && !has_fallback[at] && character_hand_touches(x, y, px, py)) {
				double su, sv;
				character_hand_closest_uv(x, y, u, v, px + .5, py + .5, &su, &sv);
				fallback[at] = character_hand_sample(source, panel, su, sv);
				has_fallback[at] = 1;
			}
		}
	}

	for (size_t at = 0; at < work_count; at++) {
		unsigned hits = 0;
		for (unsigned bits = covered[at]; bits; bits >>= 1) hits += bits & 1u;
		if (hits) {
			colour[at].r = character_hand_byte(colour[at].r / hits);
			colour[at].g = character_hand_byte(colour[at].g / hits);
			colour[at].b = character_hand_byte(colour[at].b / hits);
			valid[at] = 1;
		} else if (has_fallback[at]) {
			colour[at] = (character_hand_rgb_t){character_hand_byte(fallback[at].r), character_hand_byte(fallback[at].g),
			                                    character_hand_byte(fallback[at].b)};
			valid[at] = 1;
		}
	}
	for (size_t at = 0; at < work_count; at++) {
		if (valid[at]) {
			double mean = (colour[at].r + colour[at].g + colour[at].b) / 3;
			baked[at] = (float)(((mean - 1) / 253 * 2 - 1) * .7);
			continue;
		}
		const int x = (int)(at % (size_t)work_width), y = (int)(at / (size_t)work_width);
		const int dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1};
		baked[at] = NAN;
		for (int k = 0; k < 4; k++) {
			int xx = x + dx[k], yy = y + dy[k];
			if (xx >= 0 && xx < work_width && yy >= 0 && yy < work_height && valid[(size_t)yy * work_width + xx]) {
				baked[at] = (float)(((colour[(size_t)yy * work_width + xx].r + colour[(size_t)yy * work_width + xx].g +
				                      colour[(size_t)yy * work_width + xx].b) / 3 - 1) / 253 * 2 * .7 - .7);
				break;
			}
		}
	}
	for (int y = 0; y < height; y++)
		memcpy(output + (size_t)y * width, baked + (size_t)(y + top - work_top) * work_width + left - work_left,
		       (size_t)width * sizeof *output);
	free(colour); free(fallback); free(covered); free(valid); free(has_fallback); free(baked);
	*result = output;
	*result_count = (int)count;
	return true;
}

#endif
