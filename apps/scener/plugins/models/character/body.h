#ifndef CHARACTER_BODY_H
#define CHARACTER_BODY_H
/* The body that is fitted to a drawing: its mesh, its skeleton and the steps that shape them.
 * Metres, Y up, front +Z, the left side of the body at +X. Matrices are rows, points are columns. */
#include "character.h"

#define RIG_JOINTS 80
#define RIG_NAME 24
#define RIG_TAKES 8
#define MESH_VERTICES 1600
#define MESH_GROUP_FACES 640
#define MESH_HOLDS 4             /* bones that move one vertex */
#define MESH_LISTS 96
#define MESH_LIST 32
#define BODY_TRIANGLES 1500      /* budget of the finished character */

typedef union { struct { double x, y, z; }; double at[3]; } vec_t;
typedef struct { double at[3][3]; } turn_t;

/* base.bin, written by the native character_rig tool: named arrays. */
typedef struct { uint8_t *data; size_t size; } store_t;
static bool store_read(store_t *store, const char *path, char error[CHARACTER_ERROR]);
static void store_free(store_t *store);
/* Values of an array of this type (`i4`, `f4`, `f8`, `u1`). NULL when it is missing or has another type. */
static const void *store_get(const store_t *store, const char *name, const char *kind, int *count);

typedef struct { turn_t turn; vec_t move; } bone_t; /* joint to world */
typedef struct { char name[RIG_NAME]; int frames; double fps; bool loop, includes_loop_end; bone_t (*pose)[RIG_JOINTS]; } take_t;
typedef struct {
	int joints, takes;
	char names[RIG_JOINTS][RIG_NAME];
	int parents[RIG_JOINTS];   /* an earlier joint, or -1 */
	bone_t bind[RIG_JOINTS];
	take_t take[RIG_TAKES];    /* `idle` among them. Its first frame is the standing pose */
} rig_t;
static bool rig_take(rig_t *rig, const store_t *store, char error[CHARACTER_ERROR]);
static bool rig_copy(rig_t *to, const rig_t *from); /* false without memory */
static void rig_free(rig_t *rig);
static int rig_joint(const rig_t *rig, const char *name);                       /* -1 when missing */
static int rig_side(const rig_t *rig, bool left, const char *name);             /* rig_side(rig, true, "Arm") is LeftArm */
static bool rig_under(const rig_t *rig, int joint, int root);                   /* `joint` is `root` or hangs from it */
static const bone_t *rig_standing(const rig_t *rig);

/* The groups of Python's `groups`. */
typedef enum {
	GROUP_TORSO, GROUP_TROUSERS, GROUP_SLEEVE, GROUP_ANKLE, GROUP_SHOE, GROUP_SOLE, GROUP_CUFF, GROUP_HAND, GROUP_HEAD, GROUP_NECK, GROUPS
} group_t;
static const char *const GROUP_NAMES[GROUPS] = {
	"torso", "trousers", "service-arm", "ankle", "shoe", "sole", "cuff", "hand", "head", "neck"};
/* civilian_clothing in Python is torso, trousers and ankle. tailored_jacket_sleeves is service-arm and cuff.
 * Python keeps places and normals beside their bones in 32 bits, and rounds after every step. So does this. */
typedef struct { int joint; float weight, point[3], normal[3]; } hold_t;
typedef struct {
	hold_t hold[MESH_HOLDS];
	int holds;
	int weld;                  /* same number: same place, split for the atlas */
	double chart[2];           /* texels of the 256-pixel atlas */
	float shade;
} vertex_t;
typedef struct { char name[RIG_NAME]; int count, at[MESH_LIST]; } list_t; /* vertices */
typedef struct {
	int vertices, sections, anchors;
	vertex_t vertex[MESH_VERTICES];
	int faces[GROUPS];
	int face[GROUPS][MESH_GROUP_FACES][3];
	list_t section[MESH_LISTS], anchor[MESH_LISTS];
} mesh_t;
typedef struct { int joint; double weight; } share_t;

static bool mesh_take(mesh_t *mesh, const store_t *store, const char *fit, char error[CHARACTER_ERROR]); /* fit: "jacket-relaxed" */
static const list_t *mesh_section(const mesh_t *mesh, const char *name);               /* NULL when missing */
static const list_t *mesh_side(const mesh_t *mesh, const char *name, bool left);       /* ("thigh", true) is thighL */
static const list_t *mesh_anchor(const mesh_t *mesh, const char *name);
static void mesh_pose(const mesh_t *mesh, const bone_t *bones, vec_t *points, vec_t *normals); /* as rig.Skin.pose. normals may be NULL */
/* Give a vertex these bones, its place and its normal in the pose `bones`. */
static void mesh_hold(mesh_t *mesh, int vertex, const bone_t *bones, const share_t *shares, int count, vec_t point, vec_t normal);
static void mesh_used(const mesh_t *mesh, group_t group, bool *used);                  /* sets true, clears nothing */
/* numpy.unique(points.round(decimals), axis=0, return_inverse=True). decimals < 0 compares exactly. Returns how many there are. */
static int mesh_weld(const vec_t *points, int count, int decimals, int *weld);
/* Drop vertices that no face uses. A section that names a dropped one takes the first or the last copy of its place.
 * Anchors take all copies. `remap`, when given, receives the new number of each old vertex or -1. */
static bool mesh_compact(mesh_t *mesh, bool first, int *remap, char error[CHARACTER_ERROR]);
static bool mesh_add_face(mesh_t *mesh, group_t group, int a, int b, int c, char error[CHARACTER_ERROR]);

static vec_t vec(double x, double y, double z) { return (vec_t){{x, y, z}}; }
static vec_t vec_add(vec_t a, vec_t b) { return vec(a.x + b.x, a.y + b.y, a.z + b.z); }
static vec_t vec_sub(vec_t a, vec_t b) { return vec(a.x - b.x, a.y - b.y, a.z - b.z); }
static vec_t vec_scale(vec_t a, double s) { return vec(a.x * s, a.y * s, a.z * s); }
static vec_t vec_times(vec_t a, vec_t b) { return vec(a.x * b.x, a.y * b.y, a.z * b.z); }
static vec_t vec_mix(vec_t a, vec_t b, double t) { return vec_add(a, vec_scale(vec_sub(b, a), t)); }
static double vec_dot(vec_t a, vec_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static vec_t vec_cross(vec_t a, vec_t b) { return vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double vec_length(vec_t a) { return sqrt(vec_dot(a, a)); }
static vec_t turn_apply(const turn_t *m, vec_t v);               /* m v */
static vec_t turn_back(const turn_t *m, vec_t v);                /* transposed m v */
static turn_t turn_times(const turn_t *a, const turn_t *b);      /* a b */
static turn_t turn_times_back(const turn_t *a, const turn_t *b); /* a transposed b */
static turn_t turn_aim(vec_t from, vec_t to);                    /* shortest rotation: `_aim` in Python */
static turn_t turn_forward(double angle);                        /* about +Z: `_turn` in Python */
static vec_t turn_solve(const turn_t *m, vec_t v);               /* numpy.linalg.solve */
static vec_t bone_place(const bone_t *bone, vec_t v);            /* turn v + move */
static vec_t bone_local(const bone_t *bone, vec_t v);            /* transposed turn (v - move) */

/* picture.h */
#define PICTURE_SOFTS 12
/* Colours of the drawing without paper, covers and the lines around them: the rest of Python's Sheet. */
typedef struct {
	const sheet_t *sheet;
	uint8_t *rgb;              /* with the stated colour of covers that have one */
	uint8_t *covered, *solid;  /* masks */
	float *filled;             /* three per pixel, gaps filled from all sides */
	float *behind;             /* the same with the arm of the profile taken out. NULL until picture_behind */
	uint8_t *behind_seen;      /* pixels that `behind` takes from the drawing */
	struct { double blur; bool behind; uint8_t *rgb; } soft[PICTURE_SOFTS]; /* as bytes, blurred. Made when first asked for */
} picture_t;
static bool picture_take(picture_t *picture, const sheet_t *sheet, const spec_t *spec, char error[CHARACTER_ERROR]);
static void picture_free(picture_t *picture);
/* Pillow's GaussianBlur, byte for byte. `channels` interleaved bytes per pixel. */
static bool picture_blur(const uint8_t *from, uint8_t *to, int width, int height, int channels, double radius);
/* Sheet.sample(x, y, blur=blur)[0] with the radius `blur`, or 0. */
static bool picture_sample(picture_t *picture, double x, double y, double blur, double rgb[3]);
/* Makes the copy of the drawing without the hanging arm: Sheet.behind in Python. */
static bool picture_behind(picture_t *picture, const spec_t *spec, char error[CHARACTER_ERROR]);
/* Both results of Sheet.sample. `behind` needs picture_behind first. */
static bool picture_look(picture_t *picture, double x, double y, bool behind, double blur, double rgb[3], double *seen);
static void picture_forget(picture_t *picture); /* the blurred copies, when they will not be asked for again */

/* sections.h. Cross-sections of the drawn body: Sections and Arm in Python. They borrow what they are made from. */
typedef struct {
	const drawing_t *drawn;
	int rows;
	double *heights, *trunk, *arm, *outer; /* per row from the top of the head: height, and half widths in metres */
} trunk_t;
typedef struct {
	const trunk_t *body;
	double armpit, spread, radius, start, top, shoulder, stops[3];
	double front[ARM_STATIONS][3];  /* arms held out: stations in pixels */
	int stations;
	double *side[3];                /* height, depth and half depth, from the shoulder down */
	double hems[3][3];              /* per view: at the middle, then towards the edges */
	int hem_count[3], hem_views;
} arm_t;
typedef struct { vec_t centre, outward; double wide, deep; } section_t;
static bool trunk_take(trunk_t *trunk, const drawing_t *drawn, char error[CHARACTER_ERROR]);
static void trunk_free(trunk_t *trunk);
static double trunk_half(const trunk_t *trunk, double height);                 /* Sections.trunk */
static double trunk_outer(const trunk_t *trunk, double height);
static double trunk_inner(const trunk_t *trunk, double height);
static double trunk_ridge(const trunk_t *trunk, double away);
static bool trunk_moved_front(const trunk_t *trunk, front_point_t point);      /* Sections.moved */
static bool trunk_moved_side(const trunk_t *trunk, side_point_t point);
static bool arm_take(arm_t *arm, const trunk_t *trunk, picture_t *picture, char error[CHARACTER_ERROR]); /* reads the hems as well */
static void arm_free(arm_t *arm);
static vec_t arm_centre(const arm_t *arm, double station);
static section_t arm_section(const arm_t *arm, double station, double read);   /* read NAN: at the station itself */
static double arm_hem(const arm_t *arm);
static void arm_hem_reach(const arm_t *arm, double *low, double *high);
/* Median, then mean, over `reach` rows to each side: `smooth` in Python. In place. */
static bool rows_smooth(double *values, int count, int reach);

/* cuts.h. `hem` is arm_hem. Also numbers the welds as Python does after this step. `rows`, when given, receives the row of the
 * 512-pixel master to which each vertex of a sleeve moved, and NAN for all others. */
static bool cuts_cut(mesh_t *mesh, const rig_t *rig, const spec_t *spec, double hem, double rows[MESH_VERTICES], char error[CHARACTER_ERROR]);
/* limbs.h. First charts of sleeves, trousers, ankles and shoes after the cut: these panels of pixel_uv.layout in Python. */
static bool limbs_lay(mesh_t *mesh, const rig_t *rig, const store_t *base, const char *fit, const double rows[MESH_VERTICES], char error[CHARACTER_ERROR]);
/* portrait.h. Lays the marked face on the base head: register, depth and crease_edges in Python. Moves the chart of the head as well. */
static bool portrait_fit(mesh_t *mesh, const rig_t *rig, const store_t *base, const spec_t *spec, char error[CHARACTER_ERROR]);

/* skull.h. The drawn head in the unit in which `tall` is given, from the chin up: Drawn in Python. */
typedef struct {
	const sheet_t *sheet;
	const json_t *head;        /* of the specification */
	double (*marks)[2];        /* in the order of SKULL_MARKS in skull.h */
	double crowns[VIEWS], chin, scale, factor;
	int ear[2];
	double *outer, *half, *front, *back; /* per row of the sheet */
	double rows[2][6];         /* rows of the front view and the same rows of the profile */
	int knots;
} skull_t;
static bool skull_take(skull_t *skull, const sheet_t *sheet, const spec_t *spec, double tall, char error[CHARACTER_ERROR]);
static void skull_free(skull_t *skull);
static const double *skull_mark(const skull_t *skull, const char *name); /* x, y */
static double skull_height(const skull_t *skull, double row);
static double skull_row(const skull_t *skull, double height);
static double skull_width(const skull_t *skull, double height);
static double skull_side(const skull_t *skull, double height, const double *line);
static double skull_depth(const skull_t *skull, double column);
static void skull_places(const skull_t *skull, vec_t point, double places[VIEWS][2]); /* columns and rows */
static bool skull_shape(mesh_t *mesh, const rig_t *rig, const sheet_t *sheet, const spec_t *spec, char error[CHARACTER_ERROR]);
/* Points of the fitted head against the height of the drawn one: `local` in Python, without the drawing. */
static void skull_local(const mesh_t *mesh, const vec_t *points, vec_t *out);

/* ears.h */
static void ears_rims(const mesh_t *mesh, const rig_t *rig, bool rim[MESH_VERTICES]);
static bool ears_cover(mesh_t *mesh, const rig_t *rig, const bool rim[MESH_VERTICES], char error[CHARACTER_ERROR]);

/* yoke.h. Places are keyed by vertex. */
typedef struct { int count, vertex[256]; vec_t place[256]; } places_t;
typedef struct { int vertex, count; share_t share[MESH_HOLDS]; } grip_t;
#define YOKE_GRIPS 64
static bool yoke_simplify(mesh_t *mesh, const rig_t *rig, char error[CHARACTER_ERROR]);
static int yoke_half(const vec_t *points, const list_t *ring, int *out, char error[CHARACTER_ERROR]); /* stations, or 0 */
/* `mirror` puts the right half in the place of the left. */
static int yoke_half_side(const vec_t *points, const list_t *ring, bool mirror, int *out, char error[CHARACTER_ERROR]);
static int yoke_holds(const mesh_t *mesh, const rig_t *rig, const vec_t *points, bool spread, grip_t grips[YOKE_GRIPS], char error[CHARACTER_ERROR]);
static void yoke_levels(const trunk_t *body, const arm_t *arm, double *middle, double *crease, double *outside, double *pit);
static bool yoke_rings(const trunk_t *body, const arm_t *arm, const mesh_t *mesh, const vec_t *points, const vec_t *collar, int ncollar, double middle,
                       places_t *out, char error[CHARACTER_ERROR]);

/* torso.h. `points` stand, `flat` is the mesh at rest with straight arms. Both append to `out`. */
static bool torso_rings(const trunk_t *body, const arm_t *arm, const mesh_t *mesh, const vec_t *points, const vec_t *flat, places_t *out, char error[CHARACTER_ERROR]);
static bool torso_sleeve(const arm_t *arm, const mesh_t *mesh, const vec_t *points, const vec_t *flat, const double joints[3], places_t *out, char error[CHARACTER_ERROR]);
/* Changes the frames of one take. `tips` is NULL, or the end of the left and the right hand beside the wrist. */
static bool torso_stance(bone_t (*frames)[RIG_JOINTS], int count, const rig_t *rig, const arm_t *arm, double middle, double nose, double crown,
                         const vec_t *tips, char error[CHARACTER_ERROR]);

/* fitting.h. Build in Python. */
typedef struct {
	double height, crown, collar, shoulders, pelvis, chest, waist, depth, belly, upper_arm, arm_length, forearm_length, arm_joint[2];
	double thigh, calf, thigh_length, shin_length, head, neck, hand, foot, shoe_width, forearm_girth[4];
} build_t;
static bool fitting_measure(build_t *build, const mesh_t *mesh, const rig_t *rig, const arm_t *arm, char error[CHARACTER_ERROR]);
static bool fitting_apply(mesh_t *mesh, rig_t *rig, const build_t *build, char error[CHARACTER_ERROR]);

/* follow.h: outline.py in Python. `hair` is the height of the hair above the skull. */
static bool follow_outline(mesh_t *mesh, rig_t *rig, const arm_t *arm, double hair, char error[CHARACTER_ERROR]);

/* wear.h and hair.h. A rigid part that one joint carries, in metres at rest. */
#define WEAR_POINTS 1024
typedef struct {
	int joint, points, faces;
	vec_t point[WEAR_POINTS], normal[WEAR_POINTS];
	double tex[WEAR_POINTS][2]; /* shares of the atlas */
	int face[WEAR_POINTS][3];
} wear_t;
#define WEAR_PARTS 4
/* Millimetres and no normals until wear_finish. */
static bool wear_polygon(wear_t *wear, const vec_t *points, int count, int swatch, vec_t outward, char error[CHARACTER_ERROR]);
/* `swatches` repeat around the sides and hold `per_row` for each of the segments, or for all when rows is 1. lid -1: as the last side. */
static bool wear_form(wear_t *wear, const vec_t *points, const double (*radii)[2], int count, const int *swatches, int per_row, int rows,
                      int sides, vec_t width_axis, int lid, char error[CHARACTER_ERROR]);
static int wear_parts(wear_t parts[WEAR_PARTS], const mesh_t *mesh, const rig_t *rig, const arm_t *arm, const skull_t *skull, char error[CHARACTER_ERROR]); /* -1 on error */
static bool hair_grow(mesh_t *mesh, const rig_t *rig, const skull_t *skull, picture_t *picture, char error[CHARACTER_ERROR]);
static bool hair_bun(wear_t *wear, const mesh_t *mesh, const rig_t *rig, const skull_t *skull, char error[CHARACTER_ERROR]);
static bool hair_tresses(wear_t *wear, const mesh_t *mesh, const rig_t *rig, const skull_t *skull, char error[CHARACTER_ERROR]);
/* numpy.linalg.lstsq of [x y z 1] against a point: rows 0 to 2 turn, row 3 moves. */
static bool affine_fit(const vec_t *from, const vec_t *to, int count, double map[4][3]);
static vec_t affine_apply(const double map[4][3], vec_t v);

/* The charts. vertex.chart is in texels of the 256-pixel atlas. */
#define ATLAS_TEXELS 256
/* crown.h. landmarks.crown_uv in Python, after portrait_fit. */
static bool crown_even(mesh_t *mesh, const rig_t *rig, char error[CHARACTER_ERROR]);
/* yoke.h. Lays out the trunk and the upper sleeves of the fitted body. */
static bool yoke_unfold(mesh_t *mesh, const rig_t *rig, char error[CHARACTER_ERROR]);
/* relax.h. chart_relax.body in Python. `around` receives the column of every vertex from before. */
static bool relax_body(mesh_t *mesh, const rig_t *rig, double around[MESH_VERTICES], char error[CHARACTER_ERROR]);

/* canvas.h. Painting on a chart. A plane holds `channels` interleaved values per sample, a mask is one byte per sample. */
typedef struct { int width; uint8_t *rgb; } atlas_t; /* square. 256 or 512 */
typedef struct { int width, height, channels; float *at; } plane_t;
static bool plane_make(plane_t *plane, int width, int height, int channels, char error[CHARACTER_ERROR]); /* zeros */
static void plane_free(plane_t *plane);
static box_t canvas_panel(group_t group, int width); /* sheets.panel. Times `fine` for samples */
static box_t box_times(box_t box, int fine);
/* sheets.raster: `uv` in samples and `values` are per vertex, `channels` values each. Makes `out` and `mask`. */
static bool canvas_raster(const double (*uv)[2], const double *values, int channels, const int (*faces)[3], int count, box_t box, plane_t *out, uint8_t **mask,
                          char error[CHARACTER_ERROR]);
static bool plane_soften(plane_t *plane, double reach, char error[CHARACTER_ERROR]);                   /* in place */
/* sheets.join. `facings` have one channel. `gentle` may be NULL. `out` is made. */
static bool plane_join(const plane_t *const *colours, const plane_t *const *facings, int views, const uint8_t *mask, int fine, const plane_t *gentle, plane_t *out,
                       char error[CHARACTER_ERROR]);
/* sheets.shrink, then sheets.spread. `colour` and `mask` are replaced by the smaller ones. */
static bool plane_shrink(plane_t *colour, uint8_t **mask, int fine, char error[CHARACTER_ERROR]);
static bool plane_spread(plane_t *colour, uint8_t *mask, int steps, char error[CHARACTER_ERROR]);
/* numpy.uint8(colour.clip(0, 255)) at the corner of `box`. Everywhere without a mask. */
static void canvas_paste(atlas_t *atlas, box_t box, const plane_t *colour, const uint8_t *mask);

/* stand.h. Where the standing body meets the drawing: the values and lengths of Projection in Python. */
typedef struct {
	vec_t point[MESH_VERTICES], normal[MESH_VERTICES]; /* from the middle between the hips and between the soles */
	double armpit, toe;        /* height of the left armpit. Column of the profile at depth 0 */
} stand_t;
static bool stand_take(stand_t *stand, const mesh_t *mesh, const rig_t *rig, const drawing_t *drawn, char error[CHARACTER_ERROR]);

/* clothes.h, faces.h and swatches.h: `paint` of garments.py, heads.py and accessories.py. They touch only their own panels. */
static bool clothes_paint(atlas_t *atlas, const mesh_t *mesh, const rig_t *rig, const arm_t *arm, picture_t *picture, const store_t *base,
                          const double around[MESH_VERTICES], char error[CHARACTER_ERROR]);
static bool faces_paint(atlas_t *atlas, const mesh_t *mesh, const rig_t *rig, const skull_t *skull, const drawing_t *drawn, picture_t *picture, char error[CHARACTER_ERROR]);
static bool swatches_paint(atlas_t *atlas, const mesh_t *mesh, const rig_t *rig, const spec_t *spec, picture_t *picture, char error[CHARACTER_ERROR]);
#endif
