#ifndef __MAP__
#define __MAP__

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include <orion/math/geometry.h>

#include <orion/ui.h>

#include "../debug.h"

#define OFFSET_OF(type, field) (void*)((size_t)&(((type *)0)->field))

// Macro to define a collection of elements (pointer and count)
#define DEFINE_COLLECTION(type, name) \
type* name;                   \
int num_##name

// Macro to free a collection and reset its values
#define CLEAR_COLLECTION(map, name) \
if ((map)->name) free((map)->name); \
(map)->name = NULL;               \
(map)->num_##name = 0

// Helper macros for min/max if not already defined
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

#define EYE_HEIGHT 48 // Typical eye height in Doom is 41 units above floor
#define P_RADIUS 12.0f        // Player radius
#define PALETTE_WIDTH 24
#define NOTEX_SIZE 64
#define SPRITE_SCALE 2
#define SCALE_POINT(x) ((x)/2)
#define HIGHLIGHT(light) ((light)+0.25)
#define CONSOLE_PADDING 2
#define LINE_HEIGHT 8
#define VGA_WIDTH 320
#define VGA_HEGHT 200

#define PLAYER_FOV 90

#define THUMBNAIL_SIZE 64

#define sensitivity_x 0.125f // Adjust sensitivity as needed
#define sensitivity_y 0.175f // Adjust sensitivity as needed


enum {
  PIXEL_MID = 0 << 28,
  PIXEL_BOTTOM = 1 << 28,
  PIXEL_TOP = 2 << 28,
  PIXEL_FLOOR = 3 << 28,
  PIXEL_CEILING = 4 << 28,
  PIXEL_MASK = 7 << 28,
  PIXEL_NONE = PIXEL_MASK,   // No surface under the crosshair
};

#define CHECK_PIXEL(PIXEL, TYPE, ID) ((PIXEL & PIXEL_MASK) == PIXEL_##TYPE && (PIXEL & ~PIXEL_MASK) == ID)


// Constants for rendering
#define FOV 90.0
#define NEAR_Z 0.1
#define FAR_Z 1000.0
//#define MOVEMENT_SPEED 300.0
#define ROTATION_SPEED 3.0

#define ACCELERATION 1000.0f
#define FRICTION     1200.0f
#define MAX_SPEED    300.0f

// Lump order in a map WAD: each map needs a couple of lumps
// to provide a complete scene geometry description.
enum
{
  ML_LABEL,    // A separator, name, ExMx or MAPxx
  ML_THINGS,    // Monsters, items..
  ML_LINEDEFS,    // LineDefs, from editing
  ML_SIDEDEFS,    // SideDefs, from editing
  ML_VERTEXES,    // Vertices, edited and BSP splits generated
  ML_SEGS,    // LineSegs, from LineDefs split by BSP
  ML_SSECTORS,    // SubSectors, list of LineSegs
  ML_NODES,    // BSP nodes
  ML_SECTORS,    // Sectors, from editing
  ML_REJECT,    // LUT, sector-sector visibility
  ML_BLOCKMAP    // LUT, motion clipping, walls/grid element
};

// Type definitions to better represent the WAD format
typedef char wadid_t[4];     // "IWAD" or "PWAD"
typedef char lumpname_t[8];  // Lump name, null-terminated
typedef char texname_t[8];   // Texture name, null-terminated

// Player state
typedef struct player_s {
  float x, y, z;
  float angle;  // in degrees, 0 is east, 90 is north
  float pitch;
  float height;
  float vel_x, vel_y; // Player velocity
  int sector;
  int mouse_x_rel;
  int mouse_y_rel;
  float forward_move;
  float strafe_move;
//  float points[2][2];
//  float points2[2][2];
} player_t;

// Vertex structure for our buffer (xyzuv)
typedef struct {
  int16_t x, y, z;    // Position
  int16_t u, v;       // Texture coordinates
  int8_t nx, ny, nz;  // Normal
  int32_t color;
} wall_vertex_t;

// Struct to represent a texture with OpenGL
typedef struct {
  texname_t name;
  uint32_t texture;
  uint16_t width;
  uint16_t height;
} mapside_texture_t;

// Helper struct for tracking wall sections
typedef struct {
  uint32_t vertex_start;  // Starting index in the vertex buffer
  uint32_t vertex_count;  // Count of vertices
  mapside_texture_t const *texture;  // Texture to use
} wall_section_t;

// WAD header structure
typedef struct {
  wadid_t identification;     // Should be "IWAD" or "PWAD"
  uint32_t numlumps;           // Number of lumps in the WAD
  uint32_t infotableofs;       // Pointer to the location of the directory
} wadheader_t;

// WAD directory entry structure
typedef struct {
  uint32_t filepos;           // File offset of the lump
  uint32_t size;              // Size of the lump in bytes
  lumpname_t name;           // Name of the lump, null-terminated
} filelump_t;

// Patch header structure
typedef struct {
  int16_t width;              // Width of the patch
  int16_t height;             // Height of the patch
  int16_t leftoffset;         // Left offset of the patch
  int16_t topoffset;          // Top offset of the patch
  int32_t columnofs[1];       // Column offsets (variable size)
} patch_t;

// Runtime records are independent of the on-disk map layout.
typedef enum { MAP_FORMAT_DOOM, MAP_FORMAT_HEXEN } map_format_t;

typedef struct {
  int16_t tid, x, y, height, angle, type;
  uint16_t options;
  uint8_t special, args[5];
  int sector_index;
} mapthing_t;

typedef struct {
  uint16_t start, end, flags, special;
  uint16_t tag;       // Classic maps
  uint16_t sidenum[2];
  uint8_t args[5];    // Hexen maps
} maplinedef_t;

// Vertex structure
typedef struct {
  int16_t x;                 // X coordinate
  int16_t y;                 // Y coordinate
} mapvertex_t;

// Sidedef structure
typedef struct {
  int16_t textureoffset;     // X offset for texture
  int16_t rowoffset;         // Y offset for texture
  texname_t toptexture;      // Name of upper texture
  texname_t bottomtexture;   // Name of lower texture
  texname_t midtexture;      // Name of middle texture
  uint16_t sector;           // Sector number this sidedef faces
} mapsidedef_t;

// Bounding box coordinates (following DOOM convention)
enum {
  BOXTOP,
  BOXBOTTOM,
  BOXLEFT,
  BOXRIGHT
};

// Sector structure
typedef struct {
  int16_t floorheight;       // Floor height
  int16_t ceilingheight;     // Ceiling height
  texname_t floorpic;        // Name of floor texture
  texname_t ceilingpic;      // Name of ceiling texture
  int16_t lightlevel;        // Light level
  int16_t special;           // Special behavior
  int16_t tag;               // Tag number
} mapsector_t;

static inline bool sky_ceiling(const mapsector_t *sector) {
  return !memcmp(sector->ceilingpic, "F_SKY", 5);
}

// A linedef can have two middle textures, one upper and one lower step.
// Sidedefs may be shared by unrelated lines, so spans belong to the line.
typedef struct {
  const mapside_texture_t *texture;
  uint32_t first_plus_one;
  uint32_t id;
} wall_face_t;

typedef struct {
  wall_face_t faces[4];
} wall_span_t;

typedef struct {
  mapsector_t *sector;
  wall_section_t floor;
  wall_section_t ceiling;
  uint32_t frame;
  uint32_t first_line, line_count;
  int16_t  bbox[4];
} mapsector2_t;

// Palette structure
typedef struct {
  uint8_t r;
  uint8_t g;
  uint8_t b;
} palette_entry_t;

typedef struct {
  char const *name;
  uint16_t width;
  uint16_t height;
} texdef_t;

extern palette_entry_t *palette;

// Map data structure using the collection macro
typedef struct {
  map_format_t format;
  DEFINE_COLLECTION(mapvertex_t, vertices);
  DEFINE_COLLECTION(maplinedef_t, linedefs);
  DEFINE_COLLECTION(mapsidedef_t, sidedefs);
  DEFINE_COLLECTION(mapthing_t, things);
  DEFINE_COLLECTION(mapsector_t, sectors);
  struct sector_bsp_s *bsp;

  struct {
    wall_span_t *sections;
    uint32_t num_vertices;
    uint32_t vao, vbo;
  } walls;
  
  struct {
    mapsector2_t *sectors;
    int num_sectors, num_linedefs;
    uint32_t *lines, *visible;
    wall_vertex_t *vertices;
    uint32_t num_vertices;
    uint32_t vao, vbo;
  } floors;
} map_data_t;

// Orion objects use reserved editor numbers outside the bundled game catalogs.
enum { THING_APPLE_TREE = 31001, THING_CHERRY_TREE = 31002, THING_PICKED_TREE = 31003, TREE_HEIGHT = 80 };
static inline bool apple_tree(int type) {
  return type == THING_APPLE_TREE || type == THING_PICKED_TREE;
}

typedef struct {
  uint16_t apples, pies;
  uint8_t selected, fullness;
} inventory_t;

enum { MAX_INTERVAL_SECONDS = 86400 };

uint16_t add_thing(map_data_t *map, mapthing_t thing);

typedef struct {
  mat4 mvp;
  vec4 frustum[6];
  vec3 viewpos;
  player_t player;
  uint32_t frame;
  uint16_t portal;
  uint32_t time;
} viewdef_t;

// Collection to store loaded textures
typedef struct texture_cache_s {
  int num_textures;
  texname_t selected;
  mapside_texture_t textures[1];
} texture_cache_t;

typedef enum {
  EditModeSelect,
  EditModeVertices,
  EditModeFloors,   // Cover a room's floor with the held picture
  EditModeThings,
  EditModeRoom,
  EditModeDoor,
  EditModeCount
} editmode_t;

typedef enum {
  ObjTypeNone,
  ObjTypePoint,
  ObjTypeLine,
  ObjTypeSector,
  ObjTypeThing,
} objtype_t;

typedef struct {
  objtype_t type;
  uint16_t index;
} editor_selection_t;

#define has_selection(s, t) (s.type == t && s.index != 0xFFFF)

typedef struct {
  struct window_s *window;
  int16_t cursor[2];
  vec2 camera;
  int grid_size;         // Grid size (8 units by default)
  bool drawing;          // Currently drawing a sector?
  bool dragging;          // Currently dragging a vertex?
  bool drawing_room;      // Currently dragging out a rectangle from room_start to sn?
  mapvertex_t room_start;
  int move_camera;
  int move_thing;
  int num_draw_points;   // Number of points in current sector
  editor_selection_t hover, selected;
  int sel_mode;
  int selected_thing_type;
  float scale;
  uint32_t vao, vbo;
  mapvertex_t sn;
} editor_state_t;

// What the crosshair points at in the Build view.
typedef struct {
  uint32_t surface;   // PIXEL_* kind and index, or PIXEL_NONE
  int thing, line;    // -1 when neither
  float low, high;
  vec3 point;
} aim_t;

typedef struct {
  int episode;
  int level;
  uint32_t last_time;
  map_data_t map;
  player_t player;
  aim_t aim;
  uint32_t scrolled;
  inventory_t inventory;
  uint32_t hunger_elapsed_ms;
  char *world_path;
  char *inventory_source;
  bool inventory_changed;   // The script differs from the saved one
  struct window_s *overview;
  editor_state_t state;
  R_SceneDepth depth;
  struct history_s *history;
  bool playing, play_from_3d;
  player_t play_start;
  float feet;
  struct door_s *doors;
#ifdef DOOM_ED_LUA
  struct game_script_s *script, *item_script;
  uint32_t growth_clock_ms, growth_wait_ms;
  uint32_t notice_until;
  char notice[128];
  bool using_item;
  int script_sector;
  struct resident_s *residents;
  bool talking, target_valid;
  float talk_x, talk_y, talk_z, talk_angle;
  struct resident_s *target;
#endif
} game_t;

#ifdef DOOM_ED_LUA
bool prepare_tree(const game_t *game, int speaker, int type, int dx, int dy, mapthing_t *tree);
#endif


#define LABEL_WIDTH 54
#define WIDTH_FILL -1
#define THING_SIZE 48

struct window_s;

void clear_window_children(window_t *win);
void load_window_children(window_t *win, windef_t const *def);
void post_message(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
void invalidate_window(window_t *win);
void set_window_item_text(window_t *win, uint32_t id, const char *fmt, ...);
window_t *get_window_item(window_t const *win, uint32_t id);

void track_mouse(window_t *win);
void set_capture(window_t *win);
void set_focus(window_t* win);
void enable_window(window_t *win, bool enable);

int get_message(ui_event_t *evt);
void dispatch_message(ui_event_t *evt);
void repost_messages(void);
bool is_window(window_t *win);
void end_dialog(window_t *win, uint32_t code);
uint32_t show_dialog(char const *, int, int, struct window_s *, winproc_t, void *param);

extern game_t *g_game;

bool init_resources(void);
int run(void);

filelump_t *find_lump(const char* name);
void *cache_lump(const char* name);
void *cache_lump_num(uint16_t i);
int find_lump_num(const char* name);
char const *get_lump_name(int i);

int allocate_mapside_textures(void);
int allocate_flat_textures(void);

uint8_t* load_patch(void* patch_lump, int* width, int* height);
bool build_sector_index(map_data_t *map);
bool build_sector_surfaces(map_data_t *map);
void free_sector_geometry(map_data_t *map);
bool point_in_sector(map_data_t const* map, int x, int y, int sector_index);
void assign_thing_sector(map_data_t const *map, mapthing_t *thing);
mapsector_t const *find_player_sector(map_data_t const* map, int x, int y);
mapside_texture_t const *get_texture(const char* name);
mapside_texture_t const *get_flat_texture(const char* name);
int build_wall_span(const map_data_t *map, int index, wall_span_t *span, wall_vertex_t *vertices, uint32_t start);
void build_wall_vertex_buffer(map_data_t *map);
void build_floor_vertex_buffer(map_data_t *map);
void draw_textured_surface(wall_section_t const *surface, float light, int mode);
int collect_visible_sectors(const map_data_t *map, int start, const viewdef_t *view);
void draw_bsp(map_data_t const *map, viewdef_t const *viewdef);

void update_player_position_with_sliding(map_data_t const *map, player_t *player,
                                         float move_x, float move_y);

void fill_rect(uint32_t color, irect16_t r);
void draw_rect(int tex, irect16_t r);
void draw_rect_ex(int tex, irect16_t r, int type, float alpha);
void draw_icon8(int icon, int x, int y, uint32_t col);
void draw_palette(map_data_t const *map);
int texture_count(void);
int flat_texture_count(void);
char const* get_texture_name(int i);
char const* get_flat_texture_name(int i);
int get_texture_index(char const* name);
int get_flat_texture_index(char const* name);
float dist_sq(float x1, float y1, float x2, float y2);

map_data_t load_map(const char* map_name);
int find_all_maps(void (*proc)(const char *, void *), void *parm);
void print_map_info(map_data_t* map);
void free_map_data(map_data_t* map);

void goto_intermisson(void);
void new_map(void);
void open_map(const char *mapname);

bool init_wad(const char *filename);
void shutdown_wad(void);

void handle_windows(void);

void GetMouseInVirtualCoords(int* vx, int* vy);
extern int g_mouse_x, g_mouse_y;

const char *get_selected_texture(void);
void set_selected_texture(const char *);
const char *get_selected_flat_texture(void);
void set_selected_flat_texture(const char *str);

extern int world_prog_mvp;
extern int world_prog_viewPos;
extern int world_prog_tex0_size;
extern int world_prog_tex0;
extern int world_prog_light;

extern int ui_prog_mvp;
extern int ui_prog_tex0_size;
extern int ui_prog_tex0;
extern int ui_prog_color;


#endif
