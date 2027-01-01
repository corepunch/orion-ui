#ifndef CHARACTER_H
#define CHARACTER_H
/* What a character is made from: its specification, its drawing and the measurements taken from both.
 * Free of scener and Orion. A function that can fail returns false and leaves one sentence in `error`. */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A fused multiply-add rounds once instead of twice, and a height that falls on a row would land one beside it. */
#pragma STDC FP_CONTRACT OFF

#define CHARACTER_ERROR 512

typedef enum { VIEW_FRONT, VIEW_SIDE, VIEW_BACK, VIEWS } view_t;
typedef enum { ARM_SHOULDER, ARM_SLEEVE, ARM_ELBOW, ARM_WRIST, ARM_STATIONS } arm_station_t;
typedef enum { LEVEL_COLLAR, LEVEL_HEM, LEVEL_FORK, LEVEL_KNEE, LEVEL_SHOE, LEVEL_FLOOR, LEVELS } level_t;
typedef enum { FRONT_NECK, FRONT_ARMPIT, FRONT_CHEST, FRONT_WAIST, FRONT_HIPS, FRONT_POINTS } front_point_t;
/* Two per girth, in the order of GIRTH_*: front edge, back edge. */
typedef enum { SIDE_CHEST_FRONT, SIDE_CHEST_BACK, SIDE_WAIST_FRONT, SIDE_WAIST_BACK, SIDE_HIPS_FRONT, SIDE_HIPS_BACK, SIDE_POINTS } side_point_t;
typedef enum { GIRTH_CHEST, GIRTH_WAIST, GIRTH_HIPS, GIRTHS } girth_t;
typedef enum {
	MEASURE_HEAD, MEASURE_NECK, MEASURE_SHOULDERS, MEASURE_CHEST, MEASURE_WAIST, MEASURE_HIPS, MEASURE_ARMS, MEASURE_LEGS, MEASURE_FEET, MEASURES
} measure_t;

static const char *const VIEW_NAMES[VIEWS] = {"front", "side", "back"};
static const char *const ARM_NAMES[ARM_STATIONS] = {"shoulder", "sleeve", "elbow", "wrist"};
static const char *const LEVEL_NAMES[LEVELS] = {"collar", "hem", "fork", "knee", "shoe", "floor"};
static const char *const FRONT_NAMES[FRONT_POINTS] = {"neck", "armpit", "chest", "waist", "hips"};
static const char *const SIDE_NAMES[SIDE_POINTS] = {"chestFront", "chestBack", "waistFront", "waistBack", "hipsFront", "hipsBack"};
static const char *const MEASURE_NAMES[MEASURES] = {"head", "neck", "shoulders", "chest", "waist", "hips", "arms", "legs", "feet"};

/* json.h. Objects keep the order of the file. */
typedef enum { JSON_NULL, JSON_BOOL, JSON_NUMBER, JSON_STRING, JSON_ARRAY, JSON_OBJECT } json_kind_t;
typedef struct json {
	json_kind_t kind;
	bool integer;              /* a number written without point or exponent */
	double number;             /* also 0 or 1 for JSON_BOOL */
	char *string;              /* UTF-8 */
	char *key;                 /* of this value in its object */
	struct json *first, *next; /* children, next sibling */
	int count;
} json_t;

static json_t *json_parse(const char *text, size_t length, char error[CHARACTER_ERROR]);
static void json_free(json_t *value);
/* These accept NULL and a value of another kind, and then find nothing. */
static const json_t *json_get(const json_t *object, const char *key);
static const json_t *json_at(const json_t *array, int index);

/* spec.h. Every coordinate is a pixel of the drawing. What the file leaves out is NAN. */
typedef struct {
	json_t *json;
	double height;             /* metres */
	double axes[VIEWS], levels[LEVELS];
	double half_chest, half_hem, half_widest; /* body.halfWidth, and the largest of all its values */
	double arm[ARM_STATIONS][3], side_arm[ARM_STATIONS][3], side_hand[3]; /* x, y, half width */
	double front[FRONT_POINTS][2], side[SIDE_POINTS][2];
	double stated[MEASURES];   /* measurements that replace the ones read */
	double chin_front, chin_side; /* head.landmarks.chin[1], head.side.chinY */
	bool shorts;               /* garment.shorts is neither null, false, nor empty */
} spec_t;

typedef struct { char **items; int count; } problems_t;

/* Reads FOLDER/NAME.json. Judges nothing, for drafts and proofs; fails only on a file that is missing or no JSON object. */
static bool spec_read(spec_t *spec, const char *folder, const char *name, char error[CHARACTER_ERROR]);
/* Reasons why it cannot describe a correct character, without looking at the drawing. */
static problems_t spec_problems(const spec_t *spec);
/* spec_read, and every problem including a missing, changed or unaccepted drawing. True when there is none. */
static bool spec_load(spec_t *spec, const char *folder, const char *name, problems_t *problems, char error[CHARACTER_ERROR]);
static void spec_free(spec_t *spec);
static void problems_free(problems_t *problems);

/* jpeg.h. RGB bytes, the same as Pillow's. */
static uint8_t *jpeg_read(const char *path, int *width, int *height, char error[CHARACTER_ERROR]);

/* sheet.h */
typedef struct { int left, top, right, bottom; } box_t; /* right and bottom lie outside */
typedef struct { int from, to; } run_t;                 /* half open */
typedef struct {
	int width, height;
	uint8_t *rgb;              /* three per pixel */
	uint8_t *figure;           /* 1 where there is no paper */
	box_t body[VIEWS], heads[VIEWS];
} sheet_t;

static bool sheet_read(sheet_t *sheet, const char *path, char error[CHARACTER_ERROR]);
static void sheet_free(sheet_t *sheet);
/* Runs of nonzero in `count` bytes `stride` apart, joined across gaps of up to `gap`. Returns how many; at most `max` are stored. */
static int mask_runs(const uint8_t *mask, int count, int stride, int gap, run_t *runs, int max);
/* Per row, the left and right edge of the figure around a column. Arrays of sheet->height. */
static void sheet_edges(const sheet_t *sheet, double centre, double reach, double *left, double *right);
/* Per row, the end of the connected run that contains `column`, towards `step` (-1 or 1). */
static void sheet_span(const sheet_t *sheet, double column, double reach, int step, double *out);
/* Per column, the top of the figure above `row`. Array of sheet->width. */
static void sheet_ridge(const sheet_t *sheet, int row, int *out);

/* drawing.h. Lengths in metres, heights above the floor. Borrows the sheet and the specification. */
typedef struct {
	const sheet_t *sheet;
	const spec_t *spec;
	double stature, scale[VIEWS]; /* metres in a pixel */
	int floor[VIEWS];
	bool spread_arms;
	double read[MEASURES], pixels[MEASURES]; /* as drawn, and with what the specification states */
	double shoulder_row, neck_row;
	double tip[2];             /* fingertip as drawn: distance from the axis, height */
	double *left, *right;      /* edges of the profile, per row */
	double *trunk[2][2];       /* front and back view, left and right: where the run at the axis ends, per row */
	double shoe_middle;        /* column of the middle of the shoe in the profile */
	double hem[2];             /* shorts: middle of the opening, and where both edges still show cloth. NAN without shorts */
} drawing_t;
typedef struct { view_t view; measure_t measure; double start[2], end[2]; } bar_t;
#define DRAWING_BARS 12

static bool drawing_take(drawing_t *drawing, const sheet_t *sheet, const spec_t *spec, char error[CHARACTER_ERROR]);
static void drawing_free(drawing_t *drawing);
static double drawing_metres(const drawing_t *drawing, measure_t measure);
static double drawing_row(const drawing_t *drawing, view_t view, double height);
static double drawing_height(const drawing_t *drawing, double row);
static double drawing_girth(const drawing_t *drawing, double height); /* half width of the trunk as drawn */
static double drawing_trunk(const drawing_t *drawing, double height); /* and led through the stated points */
/* The same for another way to read a half width. `more` gives `nmore` further pairs of height and factor. */
static double drawing_widen(const drawing_t *drawing, double height, double (*read)(const void *context, double height), const void *context,
                            const double (*more)[2], int nmore);
static void drawing_leg(const drawing_t *drawing, double height, double *inner, double *outer);
static void drawing_profile_drawn(const drawing_t *drawing, double height, double *back, double *front);
static void drawing_profile(const drawing_t *drawing, double height, double *back, double *front);
static double drawing_ahead(const drawing_t *drawing, double column);
static void drawing_fingertip(const drawing_t *drawing, double *away, double *height);
static double drawing_limb(const drawing_t *drawing, double station);
static double drawing_sleeve_end(const drawing_t *drawing);
static double drawing_nose(const drawing_t *drawing); /* `head` in Python */
static double drawing_stance(const drawing_t *drawing);
static double drawing_reach(const drawing_t *drawing, double height);
static double drawing_fork(const drawing_t *drawing);
static void drawing_shoe(const drawing_t *drawing, double *length, double *width);
static int drawing_bars(const drawing_t *drawing, bar_t bars[DRAWING_BARS]);

/* outline.h. What the drawing shows at one height, in pixels. NAN where it cannot show it. */
typedef struct { double width, left, right, leg, total, gap, depth, front, back; } outline_row_t;
/* Column of the axis that lengths in this view are measured from, in the sheet. */
static bool outline_axis(const drawing_t *drawing, view_t view, double *axis, char error[CHARACTER_ERROR]);
/* `share` of the standing height. */
static outline_row_t outline_row(const drawing_t *drawing, view_t view, double axis, double share);

static bool character_fail(char error[CHARACTER_ERROR], const char *message) {
	snprintf(error, CHARACTER_ERROR, "%s", message);
	return false;
}
#endif
