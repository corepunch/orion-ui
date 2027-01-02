# Scener SDK reference

Made from the headers in `sdk/include/scener` by `make scener-docs`. Do not edit.

## Plugin libraries

`#include <scener/plugin.h>`

Every plugin library exports one function, `scener_get_library`, which lists the plugins inside: one or several, of any kind. It is
Scener's LibClassDesc. A tool can so keep its model and its page together:

```c
static const scener_model_plugin_t model = {SCENER_MODEL_ABI, "plant", build, &plant};
static scener_panel_t panel = {SCENER_PANEL_ABI, "plant", "Plant", NULL, SCENER_PANEL_UI, create, changed};

SCENER_LIBRARY({SCENER_MODEL, &model}, {SCENER_PANEL, &panel})
```

### scener_kind_t

What a plugin is, and with it the struct that describes it: `scener_exporter_t`, `scener_generator_t`, `scener_model_plugin_t` or
`scener_panel_t`.

```c
typedef enum { SCENER_EXPORTER, SCENER_GENERATOR, SCENER_MODEL, SCENER_PANEL, SCENER_KINDS } scener_kind_t;
```

### scener_plugin_t

How the struct of every kind starts. Each kind has a version of its own, so that a change to one leaves the others working.

```c
typedef struct {
	uint32_t abi;              /* SCENER_..._ABI of its kind */
	const char *id;            /* unique within its kind */
} scener_plugin_t;
```

### scener_class_t

One plugin of a library.

```c
typedef struct {
	scener_kind_t kind;
	const void *plugin;
} scener_class_t;
```

### scener_library_t

What `scener_get_library` returns.

```c
typedef struct {
	uint32_t abi;              /* SCENER_LIBRARY_ABI */
	uint32_t count;
	const scener_class_t *classes;
} scener_library_t;
```

### SCENER_LIBRARY

Defines `scener_get_library`. The arguments are the library's `scener_class_t`s. Use it once, without a semicolon.

```c
SCENER_LIBRARY(...)
```

### scener_get_library

The one function a library exports.

```c
SCENER_EXPORT const scener_library_t *scener_get_library(void);
```

## Model plugins

`#include <scener/model.h>`

A plugin that builds a skinned, textured and animated model for `<model plugin="ID" .../>`. Its library lists it as
`SCENER_MODEL`. It depends on nothing in Scener but this SDK.

### scener_model_joint_t

A joint. Add parents before their children, and joints before parts.

```c
typedef struct {
	int parent;                /* an earlier joint, or -1 */
	float move[3], turn[4], scale[3]; /* the rest pose, from the parent; turn is a quaternion x y z w */
	const float *inverse_bind; /* column-major 4x4 from model space to the joint when bound; NULL: bound in the rest pose */
} scener_model_joint_t;
```

### scener_model_image_t

A texture.

```c
typedef struct {
	const uint8_t *pixels;     /* RGBA, sRGB colour, top row first */
	int width, height;
	bool smooth, repeat;       /* false keeps hard pixels; false clamps at the edges */
} scener_model_image_t;
```

### scener_model_vertex_t

A vertex.

```c
typedef struct {
	float position[3], normal[3], uv[2]; /* uv 0 0 is the image's first pixel */
	float shade;               /* multiplies the colour; 1 leaves it alone */
	uint16_t joint[4];
	float weight[4];           /* need not add up to 1 */
} scener_model_vertex_t;
```

### scener_model_part_t

A mesh with one material.

```c
typedef struct {
	const scener_model_vertex_t *vertices;
	const uint32_t *triangles; /* three vertices each */
	int nvertices, ntriangles;
	int image;                 /* from image(), or -1 */
	float color[3];            /* linear, multiplies the image */
	float roughness, metallic;
	bool unlit, two_sided;     /* two_sided gives an open mesh backs, so that it casts a shadow */
} scener_model_part_t;
```

### scener_model_track_t

The movement of one joint in a clip.

```c
typedef struct {
	int clip, joint;
	scener_model_path_t path;
	int keys;
	const float *times;        /* rising, from 0 */
	const float *values;       /* 3 per key, or 4 for TURN; linear between keys */
} scener_model_track_t;
```

### scener_model_builder_t

What `build` is given. Pass `context` to every function.

```c
typedef struct {
	void *context;
	const char *folder;        /* of the file that holds the element, for relative paths; "" is the working folder */
	/* An XML attribute, valid until build returns. A model is built once for all elements whose attributes read here agree. */
	const char *(*attribute)(void *context, const char *key, const char *fallback);
	int (*joint)(void *context, const scener_model_joint_t *joint);
	int (*image)(void *context, const scener_model_image_t *image);
	int (*part)(void *context, const scener_model_part_t *part); /* after the joints it uses */
	int (*clip)(void *context, const char *name);
	int (*track)(void *context, const scener_model_track_t *track);
	void (*warn)(void *context, const char *message);
} scener_model_builder_t;
```

### scener_model_plugin_t

The plugin, as its library lists it.

```c
typedef struct {
	uint32_t abi;              /* SCENER_MODEL_ABI */
	const char *id;
	const char *(*build)(const scener_model_builder_t *builder); /* NULL on success, otherwise an error message */
	const struct scener_schema *schema; /* of the XML file that `src` names; gives the model a Parameters page. NULL: none */
} scener_model_plugin_t;
```

### scener_model_read

Reads the XML file named by the element's `src`, or the unsaved draft of the Parameters page, into `out`. NULL on success,
otherwise an error message to return from `build`. In the SDK's library.

```c
const char *scener_model_read(const scener_model_builder_t *builder, const struct scener_schema *schema, void *out);
```

## Meshes

`#include <scener/mesh.h>`

A growing mesh and the operations a plugin describes a shape with: rings, lofts, bridges and caps, the way 3ds Max plugins use
Mesh and its utilities. Sizes are the plugin's own until `mesh_scale`. Triangles are counterclockwise from outside.

```c
mesh_t mesh = {0};
const station_t vase[] = {
    {.centre = {0, 0, 0},  .first = {0, 0, 1}, .along = {0, 1, 0}, .width = 10, .depth = 10, .round = 1},
    {.centre = {0, 20, 0}, .first = {0, 0, 1}, .along = {0, 1, 0}, .width = 16, .depth = 16, .round = 1},
};
ring_t top = mesh_loft(&mesh, NULL, 12, vase, 2);
mesh_cap(&mesh, &top);
mesh_normals(&mesh);
mesh_part(&mesh, builder, color, .8f);
mesh_free(&mesh);
```

Nothing has to be checked on the way: when memory runs out the mesh stops growing and `mesh_part` returns false.

### skin_t

What moves a vertex: joint `from` by `1 - weight` and joint `to` by `weight`.

```c
typedef struct { int from, to; float weight; } skin_t;
```

### ring_t

A closed loop of vertices, by index.

```c
typedef struct { int count; uint32_t at[RING_MAX]; } ring_t;
```

### station_t

A cross-section in space. `first` points from the centre to the first corner and `along` the way the loft goes; both are unit
vectors at right angles. Corners run counterclockwise seen against `along`.

```c
typedef struct {
	vec3 centre, first, along;
	float width;               /* across `first`, from side to side */
	float depth;               /* the other way */
	float round;               /* 1 an ellipse, 0 a box */
	skin_t skin;
} station_t;
```

### mesh_t

The mesh. Start from `{0}`.

```c
typedef struct {
	scener_model_vertex_t *vertex;
	uint32_t (*triangle)[3];
	int vertices, triangles, vertex_capacity, triangle_capacity;
	bool mirror;               /* what is added now is mirrored in x: build one side, set this, and build it again */
	int side_first, side_count; /* joints from side_first on belong to the plain side; their mirror images follow side_count later */
	bool failed;
} mesh_t;
```

### mesh_free

Frees the mesh and empties it.

```c
void mesh_free(mesh_t *mesh);
```

### mesh_vertex

Adds a vertex and returns its index.

```c
uint32_t mesh_vertex(mesh_t *mesh, vec3 position, skin_t skin);
```

### mesh_triangle

Adds a triangle.

```c
void mesh_triangle(mesh_t *mesh, uint32_t a, uint32_t b, uint32_t c);
```

### mesh_quad

Adds two triangles.

```c
void mesh_quad(mesh_t *mesh, uint32_t a, uint32_t b, uint32_t c, uint32_t d);
```

### mesh_ring

Adds the `corners` of a cross-section, without faces.

```c
ring_t mesh_ring(mesh_t *mesh, const station_t *station, int corners);
```

### ring_add

Adds a vertex that exists already to a ring, to go round a hole or along an edge.

```c
void ring_add(ring_t *ring, uint32_t vertex);
```

### mesh_bridge_sides

Joins `count` sides of two rings, from corner `first` on. Rings have as many corners as each other.

```c
void mesh_bridge_sides(mesh_t *mesh, const ring_t *from, const ring_t *to, int first, int count);
```

### mesh_bridge

Joins two rings all round.

```c
void mesh_bridge(mesh_t *mesh, const ring_t *from, const ring_t *to);
```

### mesh_loft

Lofts through cross-sections and returns the last ring. It grows out of `from`, or starts open with `corners` when that is NULL.

```c
ring_t mesh_loft(mesh_t *mesh, const ring_t *from, int corners, const station_t *stations, int count);
```

### mesh_cap

Closes a ring with a fan round its middle.

```c
void mesh_cap(mesh_t *mesh, const ring_t *ring);
```

### mesh_skin

Gives `count` corners of a ring, from `first` on, another skin.

```c
void mesh_skin(mesh_t *mesh, const ring_t *ring, int first, int count, skin_t skin);
```

### mesh_scale

Scales the whole mesh about the origin.

```c
void mesh_scale(mesh_t *mesh, float scale);
```

### mesh_bounds

The corners of the box round the mesh.

```c
void mesh_bounds(const mesh_t *mesh, vec3 *low, vec3 *high);
```

### mesh_normals

Makes smooth normals. Edges are sharp only where vertices are not shared.

```c
void mesh_normals(mesh_t *mesh);
```

### mesh_part

Hands the mesh to Scener as one part without a texture. `color` is linear. False when memory ran out.

```c
bool mesh_part(const mesh_t *mesh, const scener_model_builder_t *builder, const float color[3], float roughness);
```

## Paths

`#include <scener/mesh.h>`

A chain of points, such as the joints of a limb. A place on it counts points: 1.5 is half way from the second to the third.

### path_point

The point at a place. Places past the ends lie on the first or last segment, drawn out.

```c
vec3 path_point(const vec3 *points, int count, float place);
```

### path_place_at_height

The place at height `y` on a path that only rises.

```c
float path_place_at_height(const vec3 *points, int count, float y);
```

### path_skin

The skin at a place on a limb. `joints` has one more entry than the limb has points: the joint that carries the limb comes first.
Skin passes from one joint to the next over `blend` of a segment, centred on the point between them.

```c
skin_t path_skin(const int *joints, int count, float place, float blend);
```

## Schemas

`#include <scener/schema.h>`

A schema says once what an XML file may hold and where each value goes in a C struct. The same table reads and checks the
file, documents it, and gives the command panel's Parameters page its sliders. It is Scener's ParamBlockDesc2.

```c
typedef struct { float radius; int count; leaf_t leaf[8]; } plant_t;

static const scener_field_t leaf_fields[] = {
    SCENER_NUMBER(leaf_t, length, "length", "From stem to tip, cm", .low = 1, .high = 90),
    {0},
};
static const scener_schema_t leaf = {"leaf", "One leaf.", leaf_fields, sizeof(leaf_t)};

static const scener_field_t plant_fields[] = {
    SCENER_NUMBER(plant_t, radius, "radius", "Of the stem, cm", .low = .1f, .high = 20, .optional = true, .fallback = 2),
    SCENER_LIST(plant_t, leaf, count, &leaf, "From the ground up", .least = 1),
    {0},
};
```

### scener_field_kind_t

What a field holds: an attribute with one number, three numbers, a `#rrggbb` colour (stored linear) or text, or child elements.

```c
typedef enum { SCENER_FIELD_NUMBER, SCENER_FIELD_POINT, SCENER_FIELD_COLOR, SCENER_FIELD_TEXT, SCENER_FIELD_CHILD, SCENER_FIELD_LIST } scener_field_kind_t;
```

### scener_field_t

One attribute or child element. Write it with the macros below, which fill in the first five members; an empty one ends a table.

```c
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
```

### scener_schema

An element: its name, what it is for, its fields, and the size of its struct.

```c
struct scener_schema {
	const char *name, *help;
	const scener_field_t *fields;
	size_t size;
};
```

### SCENER_NUMBER

A `float` member from an attribute.

```c
SCENER_NUMBER(struct_, member_, name_, help_, ...)
```

### SCENER_POINT

A `vec3` or `float[3]` member from an attribute with three numbers.

```c
SCENER_POINT(struct_, member_, name_, help_, ...)
```

### SCENER_COLOR

A `float[3]` member from a `#rrggbb` attribute, linear.

```c
SCENER_COLOR(struct_, member_, name_, help_, ...)
```

### SCENER_TEXT

A `char[]` member from an attribute. Text that does not fit is an error.

```c
SCENER_TEXT(struct_, member_, name_, help_, ...)
```

### SCENER_GROUP

One child element that fills the same struct as its parent: a way to group fields in the file.

```c
SCENER_GROUP(schema_, ...)
```

### SCENER_LIST

Child elements that fill an array member. `count_` is the `int` member that receives their number.

```c
SCENER_LIST(struct_, member_, count_, schema_, help_, ...)
```

### scener_field_ends

True for the empty field that ends a table.

```c
static inline bool scener_field_ends(const scener_field_t *f);
```

### scener_schema_read

Reads the file at `path` into `out`, a struct of `schema->size` bytes. Unknown, missing, repeated, misordered and out of range
values are errors. Returns false with one sentence in `error`.

```c
bool scener_schema_read(const scener_schema_t *schema, const char *path, void *out, char *error, size_t capacity);
```

### scener_schema_read_text

The same for XML held in memory.

```c
bool scener_schema_read_text(const scener_schema_t *schema, const char *xml, void *out, char *error, size_t capacity);
```

### scener_schema_describe

Writes the reference of the file format as Markdown.

```c
void scener_schema_describe(const scener_schema_t *schema, FILE *out);
```

## Panel plugins

`#include <scener/panel.h>`

A plugin that adds a page to Scener's command panel. Its library lists it as `SCENER_PANEL` and is built with
Orion for its controls. Everything about the scene goes through `scener_panel_host_t`. All calls are on the UI thread.
A model plugin with a schema needs none: the Parameters page serves it.

### scener_panel_host_t

What a page may ask of Scener. Models are the scene's <model> elements, 0 to model_count - 1 in document order. An index holds until the next
   SCENER_PANEL_SCENE. Strings hold until the next call that changes the scene.

```c
typedef struct {
	void *context;
	int (*model_count)(void *context);
	int (*selected_model)(void *context); /* -1 when something else or nothing is selected */
	bool (*select_model)(void *context, int model);
	const char *(*attribute)(void *context, int model, const char *key); /* NULL when it is not there */
	bool (*set_attribute)(void *context, int model, const char *key, const char *value); /* NULL removes it; marks the document modified */
	bool (*reload_model)(void *context, int model); /* reads its file, or runs its plugin, again; false when that fails */
	int (*clip_count)(void *context, int model);
	const char *(*clip_name)(void *context, int model, int clip);
	float (*clip_length)(void *context, int model, int clip);
	float (*time)(void *context);
	void (*set_time)(void *context, float seconds);
	void (*log)(void *context, const char *message);
	const char *(*model_folder)(void *context, int model); /* directory containing the scene, resolved by Scener */
	bool (*preview_attributes)(void *context, int model, const char *const *keys, const char *const *values, int count); /* transient plugin inputs; zero clears */
	const void *(*document_token)(void *context); /* stable identity while a document is open */
	const struct scener_schema *(*model_schema)(void *context, int model); /* of its plugin; NULL when that has none */
} scener_panel_host_t;
```

### scener_panel_event_t

What changed.

```c
typedef enum {
	SCENER_PANEL_SCENE, /* another document, another selection or an edit: read everything again */
	SCENER_PANEL_TIME   /* only the time moved; many times a second while playing */
} scener_panel_event_t;
```

### scener_panel_t

The page, as its library lists it.

```c
typedef struct {
	uint32_t abi;              /* SCENER_PANEL_ABI */
	const char *id, *title;
	const char *icon;          /* an Orion icon name, or NULL */
	uint32_t ui;               /* SCENER_PANEL_UI */
	/* Makes the page as a child of tabs and returns it, or NULL. The host outlives the page. Button, slider and combo
	   box commands of the page's controls arrive at the page as evCommand, with the control in lparam. Free its data at evDestroy. */
	window_t *(*create)(window_t *tabs, const scener_panel_host_t *host);
	void (*changed)(window_t *page, scener_panel_event_t event); /* may be NULL */
} scener_panel_t;
```

## Generator plugins

`#include <scener/generator.h>`

A plugin that supplies the mesh of a `<generator plugin="ID" .../>` element. Its library lists it as
`SCENER_GENERATOR`.

### scener_builder_t

What `build` is given. All callbacks and attribute strings are borrowed for one build. Positions
are local metres, Y up. Face indices refer to vertices in emission order.

```c
typedef struct {
	void *context;
	const char *(*attribute)(void *,const char *key,const char *fallback);
	int (*vertex)(void *,float x,float y,float z,float nx,float ny,float nz,float u,float v);
	void (*triangle)(void *,int a,int b,int c);
} scener_builder_t;
```

### scener_generator_t

The generator, as its library lists it.

```c
typedef struct {
	uint32_t abi;
	const char *id;
	const char *(*build)(const scener_builder_t *); /* NULL on success, static diagnostic otherwise */
} scener_generator_t;
```

## Exporter plugins

`#include <scener/exporter.h>`


A plugin that writes the scene to a file, listed as `SCENER_EXPORTER`. Like a 3ds Max SceneExport plugin it declares its file extensions, descriptions
and options, and writes the file itself. It depends on nothing in Scener or Orion:
the scene is handed over as plain read-only arrays that stay valid only during
export_scene(). Geometry is in metres, Y up, counter-clockwise front faces.

### scener_export_object_t

One object of the scene.

```c
typedef struct {
  const char *name;                 /* authored node name, unique within the scene */
  float color[3], shininess;        /* RGB 0..1 as authored (display values); shininess as authored */
  size_t nverts, ntris;
  const float *positions;           /* 3 per vertex */
  const float *normals;             /* 3 per vertex */
  const float *uvs;                 /* 2 per vertex */
  const uint32_t *indices;          /* 3 per triangle */
} scener_export_object_t;
```

### scener_export_scene_t

The scene, posed at one time.

```c
typedef struct {
  uint32_t abi;                     /* SCENER_EXPORTER_ABI of the host */
  const char *source;               /* path of the exported scene */
  char authored_up;                 /* 'y' or 'z': the axis the author treats as up */
  float time;                       /* pose time in seconds */
  float bounds_min[3], bounds_max[3];
  size_t nobjects;
  const scener_export_object_t *objects;
  void (*log)(const char *message); /* diagnostics to the host's stderr */
} scener_export_scene_t;
```

### scener_option_t

An option the exporter offers.

```c
typedef struct {
  const char *id;                   /* option key, e.g. "up" */
  const char *label;                /* shown in an export dialog */
  const char *choices;              /* comma separated ("y,z"), or NULL for an on/off flag */
  const char *default_value;        /* one of choices, or "0"/"1" */
} scener_option_t;
```

### scener_export_options_t

The options the user chose.

```c
typedef struct {
  size_t n;
  const char *const *keys, *const *values;
} scener_export_options_t;
```

### scener_exporter_t

The exporter, as its library lists it.

```c
typedef struct {
  uint32_t abi;                     /* SCENER_EXPORTER_ABI the plugin was built against */
  const char *id;                   /* "obj" */
  const char *short_desc;           /* "Wavefront OBJ" */
  const char *long_desc;
  const char *const *extensions;    /* {".obj", NULL} */
  const scener_option_t *options;
  size_t noptions;
  bool (*export_scene)(const char *path, const scener_export_scene_t *scene,
                       const scener_export_options_t *options);
} scener_exporter_t;
```

### scener_option

Option value for key, or fallback; plugins call this instead of parsing the table.

```c
static inline const char *scener_option(const scener_export_options_t *o, const char *key, const char *fallback);
```
