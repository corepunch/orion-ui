#ifndef SCENER_SCHEMA_H
#define SCENER_SCHEMA_H
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/** # Schemas
 * A schema says once what an XML file may hold and where each value goes in a C struct. The same table reads and checks the
 * file, documents it, and gives the command panel's Parameters page its sliders. It is Scener's ParamBlockDesc2.
 *
 * ```c
 * typedef struct { float radius; int count; leaf_t leaf[8]; } plant_t;
 *
 * static const scener_field_t leaf_fields[] = {
 *     SCENER_NUMBER(leaf_t, length, "length", "From stem to tip, cm", .low = 1, .high = 90),
 *     {0},
 * };
 * static const scener_schema_t leaf = {"leaf", "One leaf.", leaf_fields, sizeof(leaf_t)};
 *
 * static const scener_field_t plant_fields[] = {
 *     SCENER_NUMBER(plant_t, radius, "radius", "Of the stem, cm", .low = .1f, .high = 20, .optional = true, .fallback = 2),
 *     SCENER_LIST(plant_t, leaf, count, &leaf, "From the ground up", .least = 1),
 *     {0},
 * };
 * ```
 */

typedef struct scener_schema scener_schema_t;

/** What a field holds: an attribute with one number, three numbers, a `#rrggbb` colour (stored linear) or text, or child elements. */
typedef enum { SCENER_FIELD_NUMBER, SCENER_FIELD_POINT, SCENER_FIELD_COLOR, SCENER_FIELD_TEXT, SCENER_FIELD_CHILD, SCENER_FIELD_LIST } scener_field_kind_t;

/** One attribute or child element. Write it with the macros below, which fill in the first five members; an empty one ends a table. */
typedef struct {
	const char *name;          /* in the file */
	scener_field_kind_t kind;
	size_t offset;             /* in the struct of the schema that holds the field */
	size_t size;               /* of the member */
	const char *help;
	bool optional;             /* a missing number becomes fallback, anything else missing stays zero */
	float fallback;
	float low, high;           /* limits of a number; both 0: none, and no slider */
	float step;                /* of the slider; 0: 0.1 */
	const scener_schema_t *of; /* the elements of a child or list */
	size_t count;              /* list: offset of the int that receives their number */
	int least;                 /* list: how many there must be */
	const char *order;         /* list: the number that rises from one element to the next, or falls after a '-' */
} scener_field_t;

/** An element: its name, what it is for, its fields, and the size of its struct. */
struct scener_schema {
	const char *name, *help;
	const scener_field_t *fields;
	size_t size;
};

#define SCENER_FIELD(kind_, struct_, member_, name_, help_, ...) \
	{.name = name_, .kind = kind_, .offset = offsetof(struct_, member_), .size = sizeof(((struct_ *)0)->member_), .help = help_, __VA_ARGS__}
/** A `float` member from an attribute. */
#define SCENER_NUMBER(struct_, member_, name_, help_, ...) SCENER_FIELD(SCENER_FIELD_NUMBER, struct_, member_, name_, help_, __VA_ARGS__)
/** A `vec3` or `float[3]` member from an attribute with three numbers. */
#define SCENER_POINT(struct_, member_, name_, help_, ...) SCENER_FIELD(SCENER_FIELD_POINT, struct_, member_, name_, help_, __VA_ARGS__)
/** A `float[3]` member from a `#rrggbb` attribute, linear. */
#define SCENER_COLOR(struct_, member_, name_, help_, ...) SCENER_FIELD(SCENER_FIELD_COLOR, struct_, member_, name_, help_, __VA_ARGS__)
/** A `char[]` member from an attribute. Text that does not fit is an error. */
#define SCENER_TEXT(struct_, member_, name_, help_, ...) SCENER_FIELD(SCENER_FIELD_TEXT, struct_, member_, name_, help_, __VA_ARGS__)
/** One child element that fills the same struct as its parent: a way to group fields in the file. */
#define SCENER_GROUP(schema_, ...) {.name = NULL, .kind = SCENER_FIELD_CHILD, .of = schema_, __VA_ARGS__}
/** Child elements that fill an array member. `count_` is the `int` member that receives their number. */
#define SCENER_LIST(struct_, member_, count_, schema_, help_, ...) \
	{.name = NULL, .kind = SCENER_FIELD_LIST, .offset = offsetof(struct_, member_), .size = sizeof(((struct_ *)0)->member_), .help = help_, \
	 .of = schema_, .count = offsetof(struct_, count_), __VA_ARGS__}

/** True for the empty field that ends a table. */
static inline bool scener_field_ends(const scener_field_t *f) { return !f->name && !f->of; }

/** Reads the file at `path` into `out`, a struct of `schema->size` bytes. Unknown, missing, repeated, misordered and out of range
 * values are errors. Returns false with one sentence in `error`. */
bool scener_schema_read(const scener_schema_t *schema, const char *path, void *out, char *error, size_t capacity);

/** The same for XML held in memory. */
bool scener_schema_read_text(const scener_schema_t *schema, const char *xml, void *out, char *error, size_t capacity);

/** Writes the reference of the file format as Markdown. */
void scener_schema_describe(const scener_schema_t *schema, FILE *out);
#endif
