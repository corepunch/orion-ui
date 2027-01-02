#ifndef SIMPLEGL_H
#define SIMPLEGL_H

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_PIf 3.14159265358979323846f
#define SCENER_NEAR 0.1f   /* perspective clip planes, renderer units */
#define SCENER_FAR 1000.0f
#define SCENE_AO_RADIUS 0.35f   /* default SSAO reach, renderer units */
#define CM_PER_METRE 100.0f /* scene XML is authored in cm; the renderer works in metres */

#define DA_PUSH(arr,count,cap,item) do{ \
	if((count) >= (cap)){ (cap) = (cap) ? (cap)*2 : 8; \
		(arr) = realloc((arr), (size_t)(cap)*sizeof(*(arr))); } \
	(arr)[(count)++] = (item); }while(0)

#include <orion/math/geometry.h>
#include <orion/math/quaternion.h>

mat4 scene_camera_projection(float fov,float orthoHeight,float aspect,float znear,float zfar);

/* motion.c: easing and the CATMotion-style gait. */
float motion_ease(float t);

#define GAIT_ARM_LAG 0.55f
typedef struct {
	float stride;   /* cm travelled per full cycle (two steps for a biped) */
	float speed;    /* cm per second at cruise */
	float lift, bounce, sway; /* cm */
	float hipTwist, spineTwist, armSwing; /* degrees */
	float lead;     /* fraction of the stride a foot lands ahead of its plant spacing */
	float swing;    /* cycles each foot spends in the air */
	float ramp;     /* cycles to reach full stride and to come to a stop */
	float pelvisRoll; /* degrees the swing-side hip drops */
} gait_params_t;
typedef struct { float bob, sway, hipTwist, pelvisRoll, spineTwist, armSwing; } gait_body_t;
float gait_total_phase(const gait_params_t *p,const float *legPhase,int nlegs,float distance);
float gait_phase_at(const gait_params_t *p,float total,float seconds);
float gait_duration(const gait_params_t *p,float total);
float gait_travel(const gait_params_t *p,float phase,float total,float distance);
float gait_amplitude(const gait_params_t *p,float phase,float total);
void gait_foot(const gait_params_t *p,float legPhase,float phase,float total,float distance,float *forward,float *lift,float *swing);
void gait_body(const gait_params_t *p,float phase,float total,gait_body_t *out);

/* mocap.c: BVH motion capture. End sites are joints named "<parent>_End". */
#define BVH_MAX_CHANNELS 6
#define BVH_CHANNEL_KINDS 6
typedef struct { char name[64]; int parent; vec3 offset; int nchannels, firstChannel; int channels[BVH_MAX_CHANNELS]; } bvh_joint_t;
typedef struct { bvh_joint_t *joints; int njoints, cjoints; int nchannels, nframes; float frameTime; float *data; } bvh_clip_t;
bvh_clip_t *bvh_load(const char *path);
bvh_clip_t *mixamo_load_fbx(const char *path, double fps, double units_per_meter);
int mixamo_convert(const char *src, const char *dst, double fps, double units_per_meter);
void bvh_free(bvh_clip_t *c);
int bvh_find(const bvh_clip_t *c,const char *name);
float bvh_duration(const bvh_clip_t *c);
void bvh_reference(const bvh_clip_t *c,int frame,vec3 *pos,quat *rot);
void bvh_evaluate(const bvh_clip_t *c,float seconds,vec3 *pos,quat *rot);

/* A loaded clip and where its joints sit in rig roles (scene.c retargeting). */
#define MOCAP_PATH_CAPACITY 1024
#define MOCAP_MAX_CHAIN 16
enum { MOCAP_HIPS, MOCAP_CHEST, MOCAP_HEAD, MOCAP_HEAD_END,
	MOCAP_UPLEG, MOCAP_LEG=MOCAP_UPLEG+2, MOCAP_FOOT=MOCAP_LEG+2, MOCAP_TOE=MOCAP_FOOT+2,
	MOCAP_COLLAR=MOCAP_TOE+2, MOCAP_ARM=MOCAP_COLLAR+2, MOCAP_FOREARM=MOCAP_ARM+2, MOCAP_HAND=MOCAP_FOREARM+2,
	MOCAP_HAND_END=MOCAP_HAND+2, MOCAP_ROLES=MOCAP_HAND_END+2 };

#define MOCAP_DIGITS 5
#define MOCAP_KNUCKLES 3
typedef struct {
	int effector,start,end;
} MocapContact;

typedef struct MocapSource {
	char path[MOCAP_PATH_CAPACITY],profileName[MOCAP_PATH_CAPACITY];
	void *profile,*rigDefinition;
	int referenceFrame,firstFrame,valid;
	int digits[2][MOCAP_DIGITS][MOCAP_KNUCKLES];
	MocapContact *contacts; int ncontacts,ccontacts;
	float contactFade,contactHeight,contactSpeed,floor;
	bvh_clip_t *clip;
	int role[MOCAP_ROLES];
	int spine[MOCAP_MAX_CHAIN],nspine,neck[MOCAP_MAX_CHAIN],nneck;
	vec3 *refPos,*pos; quat *refRot,*rot;
	mat4 toBody; /* source world -> body frame axes, from the reference frame */
	float legLength;
	float groundShift; /* reference-frame ankle height minus the clip's lowest ankle, source units */
} MocapSource;


typedef struct { vec3 pos,nrm; float u,v; float g; } Vertex; /* u,v: local charts in metres or explicit image parameters; g: the gradient gizmo's coordinate (gradient_t) */
typedef struct { int a,b,c; } Tri;
typedef struct { int t0,t1; int v0,v1; } Edge; /* t0,t1: adjacent triangles (t1 -1 on an open edge); v0,v1: its vertices, in t0's winding */

typedef struct {
	Vertex *verts; int nverts,cverts;
	Tri *tris; int ntris,ctris;
	Edge *edges; int nedges,cedges;
	vec3 *triN;
	int gpuChunk;                  /* vertex cache chunk + 1 holding its GPU copy (vertex_cache.c); 0 = none yet */
	unsigned gpuVertex,gpuIndex;   /* where in that chunk its vertices start, and its indices (bytes) */
	int gpuWide;                   /* 32-bit indices (more than 65536 vertices); else 16-bit */
	int refs,serial; unsigned long long hash; /* a shared model (scene_add_obj): objects using it, content hash */
	int moving,rev,gpuRev;         /* posed every frame (model_part_lend): counts its poses, and which one the GPU has */
	int twoSided;                  /* a sheet drawn from both sides: encloses nothing, so its winding is never corrected */
} Mesh;
int mesh_next_serial(void);
int mesh_gpu_take_retired(int **chunks); /* the vertex cache chunks (+1) of meshes freed since the last call */

typedef struct {
	vec3 *pts; int npts,cpts;
	vec3 *nrm;
	int closed;
	char name[32];
} Shape2D;

typedef struct {
	vec3 *pts; int npts,cpts;
} LoftPath;

typedef enum { WINDOW_RECTANGLE, WINDOW_ROUND_ARCH, WINDOW_POINTED_ARCH } window_outline_t;
Shape2D shape2d_window(window_outline_t outline,float width,float height,int segments);
Shape2D shape2d_rect(float width,float height);
Shape2D shape2d_rounded_rect(float width,float height,float radius,int segments);
Shape2D shape2d_ellipse(float radius_x,float radius_y,int segments);
Shape2D shape2d_star(float outer_radius,float inner_radius,int points);
Shape2D shape2d_clip_rect(const Shape2D *profile,float width,float height);
Shape2D shape2d_inset(const Shape2D *profile,float distance);
Shape2D shape2d_outline(const Shape2D *shape);
Shape2D shape2d_stroke(const Shape2D *path,float left_width,float right_width);
Shape2D shape2d_fillet(const Shape2D *profile,float radius,int segments);
Mesh gen_profile_extrusion(const Shape2D *profile,float depth);
Mesh gen_profile_extrusion_beveled(const Shape2D *profile,float depth,float bevel,int bevel_segments);
Mesh gen_profile_frame(const Shape2D *outer,const Shape2D *inner,float depth);
Mesh gen_profile_cutouts(const Shape2D *boundary,const Shape2D *holes,int nholes,float depth);

void shape2d_free(Shape2D *s);
void shape2d_compute_normals(Shape2D *s);
Mesh gen_lathe(Shape2D *profile,int segments);
Mesh gen_loft(LoftPath *path,Shape2D *cross,int closed);
Mesh gen_loft_transport(LoftPath *path,Shape2D *cross);

void mesh_free(Mesh *m);
int mesh_add_vert(Mesh *m,vec3 p,vec3 n);
void mesh_add_tri(Mesh *m,int a,int b,int c);
void mesh_transform(Mesh *m,mat4 posM,mat4 rotM);
vec3 wrap_point(vec3 p,float radius);                         /* about the Y axis through (0, y, radius); x is arc length */
void mesh_wrap(Mesh *m,mat4 local,float radius,float step);  /* bakes local, slices every step along x, wraps */
/* A gradient colours a shape without vertex colours, as a 3ds Max map colours through its gizmo: the gizmo gives
   each vertex a coordinate g, and the fragment shader blends from..to by it, repeated, stepped at edge and
   curved by power. Gizmos: the local bounding box along x, y or z; a line or a radius between two local points
   (cm); or a linear map of the surface parameters, g = u*tileU + v*tileV + offset. */
enum { GRADIENT_BOX, GRADIENT_LINE, GRADIENT_RADIAL, GRADIENT_UV };
/* <map>: a procedural texture on a shape or material, evaluated per pixel. Like a 3ds Max map it is placed by a
   gizmo (mapping) and lays its amount (0..1) between from and to, colour multipliers; bump raises the surface by it. */
enum { MAP_NOISE, MAP_CHECKER, MAP_BRICKS, MAP_TYPES };
enum { MAPPING_OBJECT, MAPPING_BOX, MAPPING_UV, MAPPING_X, MAPPING_Y, MAPPING_Z, MAPPINGS };
#define MAP_MAX 4   /* maps one shape can stack */
typedef struct { int type,mapping,octaves; vec3 from,to,size,offset; float bump,mortar,bond,vary,power,seed; } map_t;
typedef struct { int on,type,repeat,mirror; char axis; vec3 from,to,start,end; float tileU,tileV,offset,edge,power; } gradient_t;
gradient_t gradient_default(void);
void mesh_gradient_param(Mesh *m,const gradient_t *g); /* sets Vertex.g from the gizmo */
float gradient_amount(const gradient_t *g,float coord);  /* 0 = from .. 1 = to, as the shader computes it (unfiltered) */
void mesh_compute_face_normals(Mesh *m);
void mesh_build_edges(Mesh *m);
void mesh_shrink(Mesh *m); /* releases spare array capacity once a mesh is complete */
float mesh_signed_volume(Mesh *m);
void mesh_flip_winding(Mesh *m);
/* The gizmo of a 3ds Max-style deform modifier: the axis it acts along, its centre (local metres; by default on the
   axis at the bottom of the mesh's bounds, where a Max primitive's pivot sits, crosswise at the origin) and, when
   limited, the lower and upper limits along the axis measured from the centre. */
typedef struct { char axis; int hasCenter,limited; vec3 center; float lower,upper; } deform_gizmo_t;
void mesh_apply_taper(Mesh *m,const deform_gizmo_t *g,float amount,float curve,int symmetry,const char *effect);
void mesh_apply_twist(Mesh *m,const deform_gizmo_t *g,float angleDeg,float bias);
void mesh_apply_bend(Mesh *m,const deform_gizmo_t *g,float angleDeg,float directionDeg);
void mesh_apply_stretch(Mesh *m,const deform_gizmo_t *g,float stretch,float amplify);
void mesh_apply_skew(Mesh *m,const deform_gizmo_t *g,float amount,float directionDeg);
void mesh_apply_array(Mesh *m,int count,vec3 off,vec3 rot);
void mesh_apply_extrude(Mesh *m,float amount,char axis);
void mesh_apply_mirror(Mesh *m,const char *axes,float offset,int copy,float weldThreshold);
void mesh_apply_noise(Mesh *m,int seed,float scale,vec3 strength,int fractal,float roughness,int iterations);
void mesh_apply_shell(Mesh *m,float inner,float outer);
Mesh gen_box(float sx,float sy,float sz);
void mesh_box_uv(Mesh *mesh,vec3 size);
Mesh gen_box_inset(float sx,float sy,float sz,float insetX,float insetY);
Mesh gen_rounded_box(float sx,float sy,float sz,float radius,int segments);
Mesh gen_cylinder_like(int sides,float rBot,float rTop,float height,int smooth);
Mesh gen_cylinder(float r,float h,int sides);
Mesh gen_cylinder_tube(float r,float h,float wall,int sides);
Mesh gen_prism(float r,float h,int sides);
Mesh gen_cone(float rBase,float rTop,float h,int sides,int smooth);
Mesh gen_sphere(float r,int rings,int slices);
Mesh gen_ellipsoid(vec3 center,vec3 axisX,vec3 axisY,vec3 axisZ,vec3 radii,float taper,int rings,int slices);
Mesh gen_torus(float R,float r,int majorSeg,int minorSeg);
Mesh gen_capsule(float r,float h,int rings,int slices);
Mesh gen_arch(float width,float height,float depth,float wall,int segments,float inset);
Mesh gen_box_hole_cylinder(float w,float h,float depth,float r,int sides);
Mesh gen_box_hole_arch(float w,float h,float depth,int sides);

#define MATERIAL_RAMP_SHADES 16
typedef struct { vec3 shade[MATERIAL_RAMP_SHADES]; } MaterialRamp; /* dark to light; replaces diffuse and specular */
typedef struct { char id[32]; vec3 color; float shininess,specular,metallic; int ramp, prefabDefined; gradient_t gradient; map_t maps[MAP_MAX]; int nmaps; } Material; /* gradient: see SceneObj */ /* ramp: index into Scene.ramps, -1 for none */
typedef struct { char target[32]; vec3 pos,rot,scale; } CameraTransform;
#define MAX_CAMERA_NAME 128

typedef struct {
	char name[MAX_CAMERA_NAME],comment[64]; vec3 pos,look; float fov;
	float ortho;        /* > 0: an orthographic camera this many metres high (ortho="cm"); fov is then unused */
	int width,height;   /* size="W H": the batch render size of this camera's image, 0 for --size */
	char follow[32]; /* instance whose root the camera tracks across the ground */
	CameraTransform *transforms; int ntransforms,ctransforms;
} Camera;
typedef struct { vec3 pos,color,dir; float intensity,radius,range; /* range: beyond it a point light neither lights nor shadows; 0 = unlimited */ int castsShadow,isDirectional; } Light;
typedef struct { float x,y,z,w; } ShadowVertex;
/* A light's volume is its casters' volumes end to end; obj/first/count say which vertices belong to which object, as Doom 3 keeps one shadow surface per interaction. */
typedef struct { ShadowVertex *verts; int nverts,cverts; int *obj,*first,*count; int nranges; } ShadowVolume;
/* An object is a model shared with every object of the same geometry, placed by its own matrix, as a Doom 3
   entity places a render model; bmin/bmax are its world bounds. */
typedef struct { Mesh mesh; vec3 bmin,bmax; } SceneShadowProxy;
typedef struct { Mesh *mesh; SceneShadowProxy *shadowProxy; mat4 model,normalM; int mirrored; vec3 bmin,bmax; vec3 color; float shininess,specular,metallic; /* specular: Blender-style level, F0 = 0.08 * specular (0.5 gives 4%); metallic 0..1 tints the reflection with the colour and drops the diffuse */ int ramp; gradient_t gradient; /* colour multipliers from..to by Vertex.g, when on */ int castsShadow,renderable,unlit,sanityIgnore,sanityFloor,sanityCheck; void *editNode,*sourceNode; int record; mat4 editMatrix; ShadowVolume *shadowParts; int nshadowParts; struct model_image_s *image; /* base colour by Vertex.u,v; NULL for none */ int play,playPart; /* Scene.modelPlays index + 1 when a clip moves it, and its part of the file */ int screenTexture; int mapFirst,mapCount; /* its maps: Scene.maps[mapFirst..] */ int decal,decalMode; float decalOpacity; /* <decal>: image index + 1 (0 = not a decal), DECAL_MULTIPLY or DECAL_OVER, alpha scale */ } SceneObj;
enum { DECAL_MULTIPLY, DECAL_OVER };
typedef struct model_image_s model_image_t;
struct Scene;
struct SceneTextFonts;
typedef struct {
	char path[1024]; unsigned char *pixels; int width,height; unsigned int texture;
	char *label; float labelEm; int labelAlign;
	struct Scene *feed;
	char camera[MAX_CAMERA_NAME];
	unsigned int framebuffer, depth;
	float feedTime;
	int fixedTime, rendered, flags, targetFailed, texturesReady;
} ScreenTexture;
typedef struct { char name[32]; vec3 pos; } AttachPoint;
#define SCENE_PREFAB_PATH_CAPACITY 1024
#define SCENE_DESCRIPTION_CAPACITY 1024
typedef struct { char ref[SCENE_PREFAB_PATH_CAPACITY]; char path[SCENE_PREFAB_PATH_CAPACITY]; void *root; AttachPoint *attaches; int nattaches, cattaches; char description[SCENE_DESCRIPTION_CAPACITY]; } PrefabDef;
/* Load diagnostics, kept for scener --check. */
enum { SCENE_ISSUE_WARNING, SCENE_ISSUE_ERROR };
#define SCENE_ISSUE_KIND_CAPACITY 24
#define SCENE_ISSUE_MESSAGE_CAPACITY 512
typedef struct { int severity; char kind[SCENE_ISSUE_KIND_CAPACITY]; char file[SCENE_PREFAB_PATH_CAPACITY]; int line; char message[SCENE_ISSUE_MESSAGE_CAPACITY]; char camera[MAX_CAMERA_NAME]; } SceneIssue;
/* One per authored scene node and per prefab instance (also nested ones) in the built view;
   objects point at their innermost record, so bounds and diagnostics name what the author wrote. */
typedef struct { void *node; int parent; mat4 transform; } SceneRecord;
typedef struct { void *node; char *key, *value; } scene_model_preview_t;
typedef struct { char name[32]; char ref[SCENE_PREFAB_PATH_CAPACITY]; mat4 transform, rotMatrix; } InstanceDef;
typedef struct { mat4 transform; Shape2D profile; float depth; } negative_profile_t;
typedef struct { mat4 transform; vec3 size; } NegativeBox;
typedef struct { mat4 transform; float width,height,depth; } NegativeArch;
typedef struct { mat4 transform; float radius,depth; } NegativeCylinder;
typedef struct { vec3 start, end, color; int category; char camera[32]; } OverlayLine;
typedef struct { char name[32]; float height, radius; float top, neck, pelvis, feet; } CharDef;
typedef struct { void *node; mat4 rotation; } RigRotation;
typedef struct { char instance[32], joint[32]; vec3 target; float error; int reachable; } RigTargetStatus;
typedef struct { void *instance,*joint; mat4 matrix; } RigJointWorld;

enum {
	EDIT_Q_SELECT = 0,
	EDIT_W_MOVE,
	EDIT_E_ROTATE,
	EDIT_R_SCALE
};

/* Gizmo handle IDs — returned by gizmo_pick_handle() */
enum {
	GIZMO_NONE   = 0,
	GIZMO_AXIS_X = 1,  /* move: X arrow / rotate: X ring / scale: X cube  */
	GIZMO_AXIS_Y = 2,
	GIZMO_AXIS_Z = 3,
	GIZMO_PLANE_XY = 4, /* move: XY plane quad */
	GIZMO_PLANE_XZ = 5,
	GIZMO_PLANE_YZ = 6,
	GIZMO_CENTER   = 7  /* scale: centre cube */
};

typedef struct Scene {
	vec3 camPos,camLook,worldUp; float camFov,camOrtho; /* camOrtho: the active camera's orthographic height (m), 0 for perspective */
	int convention3dsMax;
	Camera *cameras; int ncameras,ccameras;
	vec3 ambient,bg;
	float skyReflection; /* scale of the sky (ambient colour) mirrored in glossy surfaces; 0 = off */
	float aoRadius,aoStrength,aoDirect; /* SSAO: reach (m), darkening scale, and the share of it that also dims direct light (0..1) */
	Light *lights; int nlights,clights;
	Material *mats; int nmats,cmats;
	MaterialRamp *ramps; int nramps,cramps;
	SceneObj *objs; int nobjs,cobjs;
	map_t *maps; int nmaps,cmaps;   /* every object's maps, end to end (SceneObj.mapFirst) */
	Mesh **models; int nmodels,cmodels; /* the shared models, looked up by content when objects are added */
	ShadowVolume *svols;
	unsigned shadowRev; /* bumped whenever the combined volumes are rebuilt; GPU copies of them are keyed by it */
	PrefabDef *prefabs; int nprefabs,cprefabs;
	int ignoredAttributes,enclosedLights;
	SceneIssue *issues; int nissues,cissues;
	SceneRecord *records; int nrecords,crecords;
	int activeRecord, prefabDepth, defaultLights;
	void *activeSourceNode;
	char description[SCENE_DESCRIPTION_CAPACITY]; /* leading XML comment of the document */
	InstanceDef *instances; int ninstances,cinstances;
	negative_profile_t *negativeProfiles; int nnegativeProfiles,cnegativeProfiles;
	NegativeBox *negativeBoxes; int nnegativeBoxes,cnegativeBoxes;
	NegativeArch *negativeArches; int nnegativeArches,cnegativeArches;
	NegativeCylinder *negativeCylinders; int nnegativeCylinders,cnegativeCylinders;
	Shape2D *shapes; int nshapes,cshapes;
	vec3 prefabTint; int prefabTintActive;
	int sanityIgnoreActive, sanityFloorActive, sanityCheckActive;
	int hiddenActive;   /* inside an element with renderable="0": everything under it casts shadows unseen */
	float wrapRadius,wrapStep; mat4 wrapM,wrapInv;   /* inside <group wrapRadius>: its radius (0 = none), slice spacing, frame and inverse */
	OverlayLine *overlayLines; int noverlayLines, coverlayLines;
	CharDef *charDefs; int ncharDefs, ccharDefs;
	void *activeRigInstance, *activeRigPose, *activeRigRoot, *selectedRigInstance, *selectedRigJoint;
	RigRotation *rigRotations; int nrigRotations, crigRotations;
	RigTargetStatus *rigTargets; int nrigTargets, crigTargets;
	RigJointWorld *rigJointWorlds; int nrigJointWorlds, crigJointWorlds;
	struct MocapSource *mocap; int nmocap, cmocap; /* loaded BVH clips, kept across rebuilds */
	struct model_play_s *modelPlays; int nmodelPlays, cmodelPlays; /* the clips of this view */
	unsigned poseRev; /* bumped when models alone moved: only their shadow volumes are stale */
	int clockRead; /* something in this view was placed by the scene time, so a new time needs a new view */
	struct model_file_s **modelFiles; int nmodelFiles, cmodelFiles; /* loaded glTF files, kept across rebuilds (model.h) */
	scene_model_preview_t *modelPreviews; int nmodelPreviews, cmodelPreviews; /* transient plugin editor attributes, scoped to this Scene */
	char activeCamera[MAX_CAMERA_NAME];
	char checkCamera[MAX_CAMERA_NAME]; /* names the camera whose view a geometry check is reporting */
	float time; /* seconds on the scene timeline; drives gaits, clips and layers */
	float duration; /* <scene duration>: playback loops after it; 0 plays on */
	char scenePath[512];
	char assetRoot[512];
	int prefabDocument;
	void *sceneRoot, *editRoot, *selectedNode, *activeEditNode;
	mat4 activeEditMatrix;
	float activeSpecular,activeMetallic; /* of the shape being placed */
	gradient_t activeGradient; /* gradient of the shape being placed */
	map_t activeMaps[MAP_MAX]; int nactiveMaps; /* its maps */
	int activeRamp; /* ramp of the material being placed, -1 for none */
	const char *activeScreenImage;
	int activeScreenTexture;
	ScreenTexture *screenTextures; int nscreenTextures,cscreenTextures;
	struct SceneTextFonts *textFonts;
	int isScreenFeed;
	int assetError;
	void *editStack[32]; int editDepth;
	int selectedObj;
	int editMode;
	int createMode;    /* ID_CREATE_* while the viewport is placing primitives */
	int hoveredHandle;   /* GIZMO_* — set each frame by gizmo_pick_handle */
	int draggingHandle;  /* GIZMO_* — active drag handle, GIZMO_NONE when idle */
	int axisLock;        /* 0=all, or GIZMO_AXIS_X/Y/Z or GIZMO_PLANE_XY/XZ/YZ (keyboard axis lock) */
	int dragStartMouseX, dragStartMouseY;
	int dragRigTarget;
	vec3 dragStartCenter; /* object centre at drag-start */
	vec3 dragPrevAnchor; /* anchor point from previous frame (rotate/scale delta) */
	vec3 dragStartPos,dragStartRot,dragStartScale;
	mat4 dragStartEditMatrix,dragParentMatrix;
	mat4 *dragStartModels; int *dragObjIndices; /* matrices of the dragged objects when the drag began */
	int ndragStartObjs;
} Scene;

int load_scene(const char *path,Scene *s);
void scene_free(Scene *s);
bool scene_export_file(Scene *s,const char *path,const char *exporter_id,const char *const *keys,const char *const *values,int nopts,float time);
void export_list(FILE *f);
void scene_select_camera(Scene *s,const char *name);
int light_reaches_bounds(const Light *L,vec3 lo,vec3 hi);
void scene_obj_update_bounds(SceneObj *o);
void scene_obj_world_mesh(const SceneObj *o,Mesh *out); /* a world-space copy (checks, export); free with mesh_free */
void scene_obj_release(SceneObj *o);                      /* drops its reference to the shared model */
void scene_add_obj(Scene *s,Mesh mesh,mat4 M,mat4 R,vec3 color,float shin,int castsShadow,int renderable,int unlit);
typedef struct { int errors, warnings; } SceneCheckResult;
SceneCheckResult scene_check(Scene *s,FILE *out,int json);
void scene_check_geometry(Scene *s,const char *camera);
SceneCheckResult scene_check_report(Scene *s,FILE *out,int json);
void scene_query(Scene *s,FILE *out);
vec3 light_to_source(Light *light,vec3 point);
void scene_rebuild_camera_gizmos(Scene *s,float aspect);
int scene_pick_object(Scene *s, vec3 rayOrigin, vec3 rayDir, float *tOut);
void scene_get_obj_bounds(Scene *s,int idx,vec3 *outMin,vec3 *outMax);
void scene_get_obj_oriented_bounds(Scene *s,int idx,mat4 *matrix,vec3 *outMin,vec3 *outMax);
int scene_enter_selected_prefab(Scene *s);
int scene_exit_prefab(Scene *s);
int scene_selected_prefab_path(Scene *s,char *path,size_t pathSize);
int scene_save_all(Scene *s);
int scene_create_window(Scene *s,const char *preset,vec3 ground);
int scene_create_door(Scene *s,const char *preset,vec3 ground);
int scene_create_promo_shape(Scene *s,const char *tag,vec3 ground);
int scene_add_character(Scene *s,const char *source,const char *name);
int scene_is_prefab_mode(Scene *s);
const char *scene_node_tag(const void *node);
const char *scene_node_attr(const void *node,const char *name);
int scene_set_node_attr(Scene *s,void *node,const char *key,const char *value); /* NULL removes it; rebuilds the view */
void scene_select_node(Scene *s,void *node);
void *scene_model_node(Scene *s,int index); /* NULL past the last <model> */
const struct model_file_s *scene_model_content(Scene *s,void *node); /* NULL when it failed */
int scene_reload_model(Scene *s,void *node);
int scene_model_preview_attributes(Scene *s,void *node,const char *const *keys,const char *const *values,int count); /* transient source overrides; zero clears */
int scene_model_clear_previews(Scene *s); /* restore source models after the document leaves the editor */
const char *scene_model_folder(Scene *s,void *node); /* directory containing the scene element */
int scene_node_attr_count(const void *node);
const char *scene_node_attr_name(const void *node,int index);
const char *scene_node_attr_value(const void *node,int index);
void scene_visit_node_modifiers(const void *node, void (*visit)(void *, const void *), void *context);
int scene_rig_joint_count(Scene *s,void *instance);
void *scene_rig_joint_at(Scene *s,void *instance,int index,int *depth);
int scene_rig_select_joint(Scene *s,void *instance,void *joint);
int scene_rig_set_joint(Scene *s,void *instance,void *joint,const char *attribute,vec3 value);
vec3 scene_rig_joint_value(Scene *s,void *instance,void *joint,const char *attribute);
int scene_rig_mirror_joint(Scene *s,void *instance,void *joint);
int scene_rig_save_pose(Scene *s,void *instance,const char *name);
int scene_rig_assign_pose(Scene *s,void *instance,const char *name,int cameraOnly);
int scene_rig_set_target(Scene *s,void *instance,void *tip,const char *attribute,vec3 value);
vec3 scene_rig_target_value(Scene *s,void *instance,void *tip,const char *attribute);
int scene_rig_joint_world(Scene *s,mat4 *matrix);
int scene_rig_reparent_joint(Scene *s,void *instance,void *joint,const char *parentName);
void scene_set_time(Scene *s,float seconds);
void scene_print_joints(Scene *s,FILE *out);
int scene_locator_position(const Scene *s,const char *name,vec3 *out);
int scene_joint_position(Scene *s,const char *instance,const char *joint,vec3 *out);
void scene_get_bounds(Scene *s,vec3 *outMin,vec3 *outMax);
void scene_free_textures(Scene *s);
/* Gizmo interaction helpers */
int gizmo_pick_handle(Scene *s,vec3 rayOrigin,vec3 rayDir,vec3 camLook,float camFov,int vpW,int vpH);
void gizmo_draw(Scene *s,vec3 camPos,vec3 camLook,float camFov,int vpW,int vpH);
void gizmo_begin_drag(Scene *s,int handle,int mouseX,int mouseY);
void gizmo_apply_drag(Scene *s, int mX, int mY, int W, int H,
	vec3 camPos, vec3 camRight, vec3 camUp, vec3 camLook, float camFov);
void gizmo_apply_drag_snap(Scene *s, int mX, int mY, int W, int H,
	vec3 camPos, vec3 camRight, vec3 camUp, vec3 camLook, float camFov,
	bool snap_grid, bool snap_angle);


void shadow_volume_release(ShadowVolume *sv);
int build_shadow_indices(const Mesh *m,vec3 lightPos,vec3 lightDir,int isDir,unsigned **out,int *nsides); /* total count; sides first, then caps */
void build_shadow_volume(Mesh *m,vec3 lightPos,vec3 lightDir,int isDir,ShadowVolume *sv);
void scene_build_all_shadow_volumes(Scene *s);
void scene_rebuild_node_shadow_volumes(Scene *s,void *editNode);

#define DBG_NONE            0
#define DBG_NO_SHADOWS      (1 << 0)
#define DBG_WIRE_SHADOWVOL  (1 << 1)
#define DBG_SHOW_STENCIL    (1 << 2)
#define DBG_HIDE_LIGHTS     (1 << 3)
#define DBG_HIDE_CHARS      (1 << 4)
#define DBG_HIDE_GIZMOS     (1 << 5)
#define DBG_WIREFRAME       (1 << 6)
#define DBG_FLAT            (1 << 7)
#define DBG_TRANSPARENT     (1 << 8)   /* clear to alpha 0, so a PNG keeps only what was drawn */
#define DBG_SSAO            (1 << 9)

void render_frame(Scene *s,int w,int h,mat4 proj,mat4 view,vec3 camPos,vec3 camLook,int debugFlags);
bool render_is_apple_software(void);
void render_deinit(void);

#endif
