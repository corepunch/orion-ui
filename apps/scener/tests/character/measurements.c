/* Prints what the character plugin reads, for test_character_measurements.py to compare. Each line is a name and its numbers.
 *
 *     character_measurements spec FOLDER NAME...      problems of a specification, one per line
 *     character_measurements all FOLDER NAME...       everything else
 *     character_measurements same FOLDER NAME...      without the sheet, which all of them share with the first
 * PART_SPEC and PART_SHEET leave out the pieces after them. */
#ifndef PART_SHEET
#include "../../plugins/models/character/json.h"
#include "../../plugins/models/character/spec.h"
#endif
#ifndef PART_SPEC
#include "../../plugins/models/character/jpeg.h"
#include "../../plugins/models/character/sheet.h"
#endif
#if !defined(PART_SPEC) && !defined(PART_SHEET)
#include "../../plugins/models/character/drawing.h"
#ifndef PART_DRAWING
#include "../../plugins/models/character/outline.h"
#endif
#endif

static void line(const char *name, const double *v, int n) {
	printf("%s", name);
	for (int i = 0; i < n; i++) printf(" %.17g", v[i]);
	putchar('\n');
}
#define LINE(name, ...) do { double v_[] = {__VA_ARGS__}; line(name, v_, (int)(sizeof v_ / sizeof *v_)); } while (0)

#ifndef PART_SPEC
static uint32_t checksum(const uint8_t *p, size_t n) { /* Adler-32, as zlib.adler32 */
	uint32_t a = 1, b = 0;
	while (n--) { a = (a + *p++) % 65521; b = (b + a) % 65521; }
	return b << 16 | a;
}

static void print_sheet(const sheet_t *s) {
	size_t n = (size_t)s->width * s->height;
	double *left = malloc(sizeof(double) * s->height), *right = malloc(sizeof(double) * s->height);
	int *ridge = malloc(sizeof(int) * s->width);
	LINE("sheet.size", s->width, s->height);
	LINE("sheet.rgb", checksum(s->rgb, n * 3));
	LINE("sheet.figure", checksum(s->figure, n));
	for (int v = 0; v < VIEWS; v++) {
		char name[32];
		double middle = (s->body[v].left + s->body[v].right) / 2.;
		snprintf(name, sizeof name, "sheet.body.%s", VIEW_NAMES[v]);
		LINE(name, s->body[v].left, s->body[v].top, s->body[v].right, s->body[v].bottom);
		snprintf(name, sizeof name, "sheet.heads.%s", VIEW_NAMES[v]);
		LINE(name, s->heads[v].left, s->heads[v].top, s->heads[v].right, s->heads[v].bottom);
		sheet_edges(s, middle + .5, 128, left, right);
		snprintf(name, sizeof name, "sheet.left.%s", VIEW_NAMES[v]); line(name, left, s->height);
		snprintf(name, sizeof name, "sheet.right.%s", VIEW_NAMES[v]); line(name, right, s->height);
		sheet_span(s, middle, 200, -1, left);
		sheet_span(s, middle, 60.5, 1, right);
		snprintf(name, sizeof name, "sheet.span-.%s", VIEW_NAMES[v]); line(name, left, s->height);
		snprintf(name, sizeof name, "sheet.span+.%s", VIEW_NAMES[v]); line(name, right, s->height);
	}
	for (int row = 200; row <= 600; row += 200) {
		char name[32];
		sheet_ridge(s, row, ridge);
		snprintf(name, sizeof name, "sheet.ridge.%d", row);
		printf("%s", name);
		for (int x = 0; x < s->width; x++) printf(" %d", ridge[x]);
		putchar('\n');
	}
	free(left); free(right); free(ridge);
}
#endif

#if !defined(PART_SPEC) && !defined(PART_SHEET)
static void print_drawing(const drawing_t *d) {
	line("drawing.scale", d->scale, VIEWS);
	LINE("drawing.floor", d->floor[0], d->floor[1], d->floor[2]);
	LINE("drawing.spread", d->spread_arms);
	line("drawing.read", d->read, MEASURES);
	line("drawing.pixels", d->pixels, MEASURES);
	LINE("drawing.rows", d->shoulder_row, d->neck_row);
	line("drawing.tip", d->tip, 2);
	line("drawing.hem", d->hem, 2);
	for (int m = 0; m < MEASURES; m++) { char name[40]; snprintf(name, sizeof name, "drawing.metres.%s", MEASURE_NAMES[m]); LINE(name, drawing_metres(d, m)); }
	for (int i = 0; i <= 190; i++) {
		double share = i * .005, height = share * d->stature, a[2], b[2], c[2];
		char name[40];
		drawing_leg(d, height, &a[0], &a[1]);
		drawing_profile_drawn(d, height, &b[0], &b[1]);
		drawing_profile(d, height, &c[0], &c[1]);
		snprintf(name, sizeof name, "drawing.at.%d", i);
		LINE(name, drawing_girth(d, height), drawing_trunk(d, height), a[0], a[1], b[0], b[1], c[0], c[1], drawing_reach(d, height),
		     drawing_row(d, VIEW_BACK, height), drawing_height(d, height * 300));
	}
	for (int i = 0; i <= 30; i++) { char name[40]; snprintf(name, sizeof name, "drawing.limb.%d", i); LINE(name, drawing_limb(d, i * .1)); }
	double tip[2], shoe[2];
	drawing_fingertip(d, &tip[0], &tip[1]);
	drawing_shoe(d, &shoe[0], &shoe[1]);
	LINE("drawing.single", tip[0], tip[1], shoe[0], shoe[1], drawing_sleeve_end(d), drawing_nose(d), drawing_stance(d), drawing_fork(d), drawing_ahead(d, 700.5));
	bar_t bars[DRAWING_BARS];
	int n = drawing_bars(d, bars);
	for (int i = 0; i < n; i++) {
		char name[40];
		snprintf(name, sizeof name, "drawing.bar.%d", i);
		LINE(name, bars[i].view, bars[i].measure, bars[i].start[0], bars[i].start[1], bars[i].end[0], bars[i].end[1]);
	}
}
#ifndef PART_DRAWING
static bool print_outline(const drawing_t *d, char *error) {
	for (int v = 0; v < VIEWS; v++) {
		double axis;
		char name[40];
		if (!outline_axis(d, v, &axis, error)) return false;
		snprintf(name, sizeof name, "outline.axis.%s", VIEW_NAMES[v]);
		LINE(name, axis);
		for (int i = 10; i <= 190; i++) {
			outline_row_t r = outline_row(d, v, axis, i * .005);
			snprintf(name, sizeof name, "outline.%s.%d", VIEW_NAMES[v], i);
			LINE(name, r.width, r.left, r.right, r.leg, r.total, r.gap, r.depth, r.front, r.back);
		}
	}
	return true;
}
#endif
#endif

int main(int argc, char **argv) {
	char error[CHARACTER_ERROR] = "";
	if (argc < 4 || (strcmp(argv[1], "all") && strcmp(argv[1], "same") && strcmp(argv[1], "spec"))) return 2;
	bool failed = false;
	for (int i = 3; i < argc; i++) if (!*argv[i] || !strcmp(argv[i], ".") || !strcmp(argv[i], "..") || strpbrk(argv[i], "/\\")) {
		fprintf(stderr, "%s: invalid character name\n", argv[i]); return 2;
	}
#ifndef PART_SPEC
	sheet_t sheet = {0};
	bool same = !strcmp(argv[1], "same");
#endif
	for (int i = 3; i < argc; i++) {
		printf("# %s\n", argv[i]);
		if (!strcmp(argv[1], "spec")) {
#ifndef PART_SHEET
			spec_t spec = {0};
			problems_t problems = {0};
			if (!spec_load(&spec, argv[2], argv[i], &problems, error)) {
				failed = true;
				if (!problems.count) printf("error %s\n", error);
			}
			for (int k = 0; k < problems.count; k++) puts(problems.items[k]);
			problems_free(&problems);
			spec_free(&spec);
#endif
			continue;
		}
#ifndef PART_SPEC
		char path[4096];
		snprintf(path, sizeof path, "%s/%s.jpg", argv[2], argv[i]);
		if (!sheet.figure && !sheet_read(&sheet, path, error)) { printf("error %s\n", error); failed = true; continue; }
		if (!same) print_sheet(&sheet);
#ifndef PART_SHEET
		spec_t spec = {0};
		drawing_t drawing = {0};
		bool ok = spec_read(&spec, argv[2], argv[i], error) && drawing_take(&drawing, &sheet, &spec, error);
		if (ok) print_drawing(&drawing);
#ifndef PART_DRAWING
		ok = ok && print_outline(&drawing, error);
#endif
		if (!ok) { printf("error %s\n", error); failed = true; }
		drawing_free(&drawing);
		spec_free(&spec);
#endif
		if (!same) sheet_free(&sheet);
#endif
	}
#ifndef PART_SPEC
	sheet_free(&sheet);
#endif
	return failed ? 2 : 0;
}
