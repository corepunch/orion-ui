#include <orion/user/gl_compat.h>
#include <orion/ui.h>
#include <orion/user/image.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "simplegl.h"
#include "model.h"
#include "reel.h"

static void scene_text_font_free(struct SceneTextFonts *fonts);

#define ROUTE_MAX_POINTS 32
#define ROUTE_MAX_SAMPLES 1024
#define ROUTE_MAX_SUBDIVISIONS 12
#define ROUTE_FLATNESS_DEFAULT .0012f
#define ROUTE_SIDES 12
#define ROUTE_RADIUS_DEFAULT .012f
#define ROUTE_HEAD_LENGTH_FACTOR 5.0f
#define ROUTE_HEAD_RADIUS_FACTOR 2.8f
#define ROUTE_PULSE_RADIUS_FACTOR 2.1f
#define ROUTE_PULSE_EASE_PORTION .12f

#define SCREEN_FEED_DEFAULT_WIDTH 640
#define SCREEN_FEED_DEFAULT_HEIGHT 360
#define SCREEN_FEED_MAX_SIZE 2048
#define SURFACE_EPSILON 0.000001f
#define MATERIAL_EPSILON 0.000001f
#define NOISE_DEFAULT_STRENGTH_CM 1.0f
#define NOISE_DEFAULT_SCALE_CM 100.0f   /* Max's default Scale */
#define NOISE_DEFAULT_ITERATIONS 6
#define MIRROR_DEFAULT_WELD_CM 0.1f
#define SHELL_DEFAULT_OUTER_CM 5.0f
#define SURFACE_NAME_CAPACITY 64
#define WALL_DEFAULT_LENGTH 4.0f
#define WALL_DEFAULT_HEIGHT 2.7f
#define WALL_DEFAULT_THICKNESS 0.2f
#define WALL_DEFAULT_TRIM_DEPTH 0.02f
#define FLOOR_DEFAULT_WIDTH 4.0f
#define FLOOR_DEFAULT_DEPTH 4.0f
#define FLOOR_DEFAULT_THICKNESS 0.18f
#define FLOOR_DEFAULT_TILE_DEPTH 0.02f
#define FLOOR_DEFAULT_TILE_WIDTH 0.2f
#define FLOOR_DEFAULT_TILE_LENGTH 1.2f
#define FLOOR_DEFAULT_GAP 0.002f
#define FLOOR_DEFAULT_VARIATION 0.1f
#define FLOOR_MAX_CELLS 10000
#define FLOOR_PLANE_ROTATION 90.0f
#define FLOOR_HEX_SIDES 6
#define FLOOR_HEX_ROW_STEP 1.5f
#define FLOOR_SQRT_THREE 1.7320508075688772f
#define FLOOR_STONE_BEVEL 0.16f
#define FLOOR_STONE_JITTER 0.22f
#define FLOOR_HASH_ROW 0x9e3779b9u
#define FLOOR_HASH_COLUMN 0x85ebca6bu
#define FLOOR_HASH_MIX 0x7feb352du
#define FLOOR_HASH_SHIFT 16
#define FLOOR_HASH_MASK 0x00ffffffu
#define FLOOR_MISSING_SALT 0x5bd1e995u   /* floor_random stream for left-out elements */
#define FLOOR_LIFT_SALT 0x27d4eb2fu      /* and for their height offsets */

#define PICK_TRIANGLE_EPSILON 0.00000001f
#define WINDOW_Z_UP_ROTATION "90 0 0"
#define WINDOW_VALUE_CAPACITY 32
#define WINDOW_DEFAULT_WIDTH 1.2f
#define WINDOW_DEFAULT_HEIGHT 1.8f
#define WINDOW_COTTAGE_HEIGHT 1.4f
#define WINDOW_GOTHIC_HEIGHT 2.2f
#define WINDOW_FRAME_RATIO 0.06f
#define WINDOW_STORYBOOK_FRAME_RATIO 0.10f
#define WINDOW_DEPTH_RATIO 1.5f
#define WINDOW_PANE_DEPTH 0.02f
#define GROUP_WRAP_SEGMENT 5.0f      /* degrees of arc between the slices of a wrapped group */
#define GROUP_WRAP_SEGMENT_MIN 0.5f
#define GROUP_WRAP_SEGMENT_MAX 45.0f
#define WINDOW_BAR_WIDTH_RATIO 0.4f
#define WINDOW_BAR_DEPTH_RATIO 0.5f
#define WINDOW_MAX_BAR_DIVISIONS 12
#define WINDOW_DEFAULT_SEGMENTS 32
#define WINDOW_MIN_SEGMENTS 8
#define WINDOW_MAX_SEGMENTS 128
#define WINDOW_JOIN_OVERLAP 0.0005f
#define WINDOW_EPSILON 0.000001f
#define WINDOW_ALIGNMENT_EPSILON 0.0001f
#define DOOR_DEFAULT_WIDTH 1.0f
#define DOOR_DEFAULT_HEIGHT 2.1f
#define DOOR_LEAF_DEPTH 0.04f
#define DOOR_CLEARANCE 0.002f
#define DOOR_MAX_ANGLE 180.0f
#define DOOR_HANDLE_RADIUS_RATIO 0.025f
#define DOOR_HANDLE_INSET_RATIO 0.12f
#define DOOR_HANDLE_HEIGHT_RATIO 0.45f
#define DOOR_HANDLE_SEGMENTS 16
#define DOOR_WINDOW_WIDTH_RATIO 0.40f
#define DOOR_WINDOW_HEIGHT_RATIO 0.28f
#define DOOR_WINDOW_CENTER_RATIO 0.70f
#define MAX_DOOR_OPENINGS 2
#define RIG_EPSILON 0.00001f
#define RIG_REACH_MARGIN 0.0001f
#define BONE_JOINT_OVERLAP_RATIO 0.5f
#define BONE_ATTACH_SINK_RATIO 0.5f
#define BONE_DEFAULT_RADIUS 0.05f
#define BONE_DEFAULT_RINGS 12
#define BONE_DEFAULT_SLICES 16
#define BONE_VERTICAL_LIMIT 0.99f
#define BONE_NAME_CAPACITY 64
#define BONE_FOOT_TOLERANCE 0.002f
#define BONE_POSE_MIRROR_DEPTH 4
#define ANIM_MAX_KEYS 256
#define GAIT_MAX_LIMBS 16
#define GAIT_FRONT_PHASE 0.25f
#define GAIT_STRIDE_PER_HIP 1.2f
#define GAIT_KNEE_FLEX 0.03f
#define GAIT_MIN_SWING 0.05f
#define GAIT_MAX_SWING 0.5f
#define GAIT_DEFAULT_CADENCE 0.9f
#define GAIT_LIFT_PER_STRIDE 0.07f
#define GAIT_BOUNCE_PER_STRIDE 0.0f
#define GAIT_SWAY_PER_STRIDE 0.018f
#define GAIT_DEFAULT_HIP_TWIST 6.0f
#define GAIT_DEFAULT_SPINE_TWIST 4.0f
#define GAIT_DEFAULT_ARM_SWING 20.0f
#define GAIT_DEFAULT_SWING 0.4f
#define GAIT_DEFAULT_RAMP 1.0f
#define GAIT_DEFAULT_PELVIS_ROLL 3.0f
#define GAIT_DEFAULT_FOOT_ROLL 20.0f
#define GAIT_DEFAULT_ARM_BEND 15.0f
#define GAIT_DEFAULT_ARM_OUT 4.0f
#define GAIT_ELBOW_FOLLOW 0.5f
#define GAIT_SPOT_SECONDS 3600.0f
#define MOCAP_NAME_CAPACITY 64
#define MOCAP_FOOT_POINTS 2

#define DEFAULT_SPECULAR 0.5f   /* Blender's default specular level: a 4% reflectance */
#define ENCLOSURE_RAY_X 0.5773f
#define ENCLOSURE_RAY_Y 0.6211f
#define ENCLOSURE_RAY_Z 0.5303f
#define ENCLOSURE_EPSILON 0.0000001f
#define XML_NAME_CAPACITY 64
#define XML_VALUE_CAPACITY 2048

/* -------------------------------------------------------------- Tiny XML */

/* value is what the author wrote and what saving writes back; resolved holds it with {expressions} evaluated. */
typedef struct XmlAttr { char *name, *value, *resolved; int used; } XmlAttr;
typedef struct XmlNode {
	char *tag;
	int line;
	XmlAttr *attrs; int nattrs,cattrs;
	struct XmlNode *parent;
	struct XmlNode **kids; int nkids,ckids;
} XmlNode;

static XmlNode* xml_new(const char*tag){
	XmlNode *n=calloc(1,sizeof(XmlNode)); n->tag=strdup(tag); return n;
}
static void xml_free(XmlNode*n){
	if(!n) return;
	for(int i=0;i<n->nattrs;i++){ free(n->attrs[i].name); free(n->attrs[i].value); free(n->attrs[i].resolved); }
	free(n->attrs);
	for(int i=0;i<n->nkids;i++) xml_free(n->kids[i]);
	free(n->kids); free(n->tag); free(n);
}
/* Every lookup marks the attribute used, so load can report typos and ignored attributes. */
static const char* xml_attr(XmlNode*n,const char*name,const char*def){
	for(int i=0;i<n->nattrs;i++) if(!strcmp(n->attrs[i].name,name)){
		n->attrs[i].used=1; return n->attrs[i].resolved?n->attrs[i].resolved:n->attrs[i].value;
	}
	return def;
}
const char *scene_node_tag(const void *node){
	const XmlNode *n=(const XmlNode*)node;
	return n?n->tag:NULL;
}
const char *scene_node_attr(const void *node,const char *name){
	XmlNode *n=(XmlNode*)node;
	return n&&name?xml_attr(n,name,NULL):NULL;
}
int scene_node_attr_count(const void *node){
	const XmlNode *n=(const XmlNode*)node;
	return n?n->nattrs:0;
}
const char *scene_node_attr_name(const void *node,int index){
	const XmlNode *n=(const XmlNode*)node;
	return n&&index>=0&&index<n->nattrs?n->attrs[index].name:NULL;
}
const char *scene_node_attr_value(const void *node,int index){
	const XmlNode *n=(const XmlNode*)node;
	return n&&index>=0&&index<n->nattrs?n->attrs[index].value:NULL;
}
static vec3 xml_attr_v3(XmlNode*n,const char*name,vec3 def){
	const char*s=xml_attr(n,name,NULL); if(!s) return def;
	vec3 v=def; sscanf(s,"%f %f %f",&v.x,&v.y,&v.z); return v;
}
static float xml_attr_f(XmlNode*n,const char*name,float def){
	const char*s=xml_attr(n,name,NULL); return s? strtof(s,NULL): def;
}
static int xml_attr_i(XmlNode*n,const char*name,int def){
	const char*s=xml_attr(n,name,NULL); return s? atoi(s): def;
}
static float xml_attr_f_cm(XmlNode*n,const char*name,float def){
	const char*s=xml_attr(n,name,NULL); return s? strtof(s,NULL)*0.01f: def;
}
static vec3 xml_attr_v3_cm(XmlNode*n,const char*name,vec3 def){
	const char*s=xml_attr(n,name,NULL); if(!s) return def;
	vec3 v=def; sscanf(s,"%f %f %f",&v.x,&v.y,&v.z);
	v.x*=0.01f; v.y*=0.01f; v.z*=0.01f; return v;
}
static int xml_attr_2f(XmlNode*n,const char*name,float defX,float defY,float *outX,float *outY){
	const char*s=xml_attr(n,name,NULL);
	if(!s){ *outX=defX; *outY=defY; return 0; }
	*outX=defX; *outY=defY;
	int count=sscanf(s,"%f %f",outX,outY);
	if(count==1) *outY=*outX;
	return count>0;
}
static void xml_set_attr(XmlNode *n,const char *name,const char *value){
	for(int i=0;i<n->nattrs;i++) if(!strcmp(n->attrs[i].name,name)){
		free(n->attrs[i].value); free(n->attrs[i].resolved);
		n->attrs[i].value=strdup(value); n->attrs[i].resolved=NULL; return;
	}
	XmlAttr a={strdup(name),strdup(value),NULL,0};
	DA_PUSH(n->attrs,n->nattrs,n->cattrs,a);
}
static void xml_set_attr_v3(XmlNode *n,const char *name,vec3 v){
	char value[96];
	snprintf(value,sizeof(value),"%.6g %.6g %.6g",v.x,v.y,v.z);
	xml_set_attr(n,name,value);
}
static void xml_set_attr_v3_cm(XmlNode *n,const char *name,vec3 v){
	xml_set_attr_v3(n,name,vscale(v,100.0f));
}
/* Explicit 3ds Max scenes use X=east, Y=north(depth), Z=up.
   The renderer uses X=east, Y=up, Z=depth(-north).
   pos/dir/rot: (x,y,z) → (x, z, -y)    size: (x,y,z) → (x, z, y) */
static inline vec3 cvt3ds(Scene *s,vec3 v)   { return s->convention3dsMax?v3(v.x, v.z, -v.y):v; }
static inline vec3 cvt3ds_sz(Scene *s,vec3 v){ return s->convention3dsMax?v3(v.x, v.z, v.y):v; }
static inline vec3 cvt3ds_inv(Scene *s,vec3 v){ return s->convention3dsMax?v3(v.x,-v.z, v.y):v; } /* world → 3dsmax */


/* Bones: a skeleton authored by direction, length and girth instead of xyz.
   The body frame is Z up, front -Y and the character's left +X, so every joint
   frame starts aligned with the body and mirroring flips X. */
typedef struct { vec3 dir,side,other,center; float length,radiusSide,radiusOther,along,start,end,taper; } BoneGeom;

/* CAT rig parts are bones with a role: hubs joined by spines, limbs ending in a
   palm or ankle, digits and tails. A <limb> is a zero-length container on its hub. */
static const char *rig_bone_tags[]={"bone","hub","spine","tail","limb","collarbone","palm","ankle","digit"};

static int xml_is_bone(XmlNode *n){
	if(!n) return 0;
	for(size_t i=0;i<sizeof(rig_bone_tags)/sizeof(rig_bone_tags[0]);i++) if(!strcmp(n->tag,rig_bone_tags[i])) return 1;
	return 0;
}
static int xml_is_limb(XmlNode *n){ return n && !strcmp(n->tag,"limb"); }
static int rig_is_joint(XmlNode *n){ return n && (!strcmp(n->tag,"group") || xml_is_bone(n)) && xml_attr(n,"name",NULL); }
static int bone_links(XmlNode *n){ return xml_attr_i(n,"links",xml_attr_i(n,"segments",1)); }
static int bone_has_volume(XmlNode *n){ return xml_attr_i(n,"volume",!xml_is_limb(n)); }

static vec3 bone_direction(float azimuth,float elevation){
	float a=azimuth*M_PIf/180.0f,e=elevation*M_PIf/180.0f;
	return v3(sinf(a)*cosf(e),-cosf(a)*cosf(e),sinf(e));
}

static vec3 xml_attr_direction(XmlNode *n,const char *name,vec3 def){
	float azimuth,elevation;
	return xml_attr_2f(n,name,0,0,&azimuth,&elevation)?bone_direction(azimuth,elevation):def;
}

static int rig_fingers_enabled(XmlNode *root,XmlNode *instance){
	int fallback=root?xml_attr_i(root,"fingers",0):0;
	return (instance?xml_attr_i(instance,"fingers",fallback):fallback)!=0;
}

static int rig_node_enabled(XmlNode *node,int fingers){
	if(fingers) return 1;
	int digit=0;
	for(XmlNode *n=node;n;n=n->parent){
		if(!strcmp(n->tag,"digit")) digit=1;
		if(digit && !strcmp(n->tag,"palm")) return 0;
	}
	return 1;
}

static int character_option(XmlNode *root,XmlNode *instance,const char *name){
	int enabled=0,found=0;
	XmlNode *sources[]={root,instance};
	for(int k=0;k<2;k++) if(sources[k]) for(int i=0;i<sources[k]->nkids;i++){
		XmlNode *option=sources[k]->kids[i];
		if(strcmp(option->tag,"option")) continue;
		const char *key=xml_attr(option,"name",""),*value=xml_attr(option,"enabled","1");
		if(strcmp(key,name)) continue;
		found=1;
		if(strcmp(value,"0") && strcmp(value,"1")){
			fprintf(stderr,"[scener] option %s: enabled must be 0 or 1, got '%s'\n",name,value); fflush(stderr);
			return 0;
		}
		enabled=!strcmp(value,"1");
	}
	if(!found){ fprintf(stderr,"[scener] undefined character option '%s'\n",name); fflush(stderr); }
	return enabled;
}

static int character_volume_enabled(Scene *s,XmlNode *node){
	const char *feature=xml_attr(node,"if-feature",NULL),*unless=xml_attr(node,"unless-feature",NULL);
	if(!feature && !unless) return 1;
	if(strcmp(node->tag,"ellipsoid") && strcmp(node->tag,"sphere") && strcmp(node->tag,"capsule") &&
		strcmp(node->tag,"box") && strcmp(node->tag,"cylinder") && strcmp(node->tag,"cone") &&
		strcmp(node->tag,"prism") && strcmp(node->tag,"torus")){
		fprintf(stderr,"[scener] feature conditions require a decorative shape, got <%s>\n",node->tag); fflush(stderr);
		return 1;
	}
	XmlNode *root=s->activeRigRoot?s->activeRigRoot:s->editRoot;
	return (!feature || character_option(root,s->activeRigInstance,feature)) &&
		(!unless || !character_option(root,s->activeRigInstance,unless));
}

static const char *bone_at(XmlNode *n){ const char *at=xml_attr(n,"_at",NULL); return at?at:xml_attr(n,"at",NULL); }

static int bone_has_tip_child(XmlNode *n){
	for(int i=0;i<n->nkids;i++) if(xml_is_bone(n->kids[i]) && !bone_at(n->kids[i])) return 1;
	return 0;
}

static BoneGeom bone_geom(XmlNode *n){
	BoneGeom g;
	g.dir=xml_attr_direction(n,"aim",v3(0,0,1));
	/* An authored segmented bone is the first link; later links are generated children. */
	int segments=xml_attr(n,"generated",NULL)?1:bone_links(n);
	if(segments<1) segments=1;
	float taper=xml_attr_f(n,"taper",1.0f);
	g.taper=(1.0f+(taper-1.0f)/segments);
	g.length=xml_is_limb(n)?0:fmaxf(0,xml_attr_f_cm(n,"length",0))/segments;
	float side=BONE_DEFAULT_RADIUS,other=BONE_DEFAULT_RADIUS;
	const char *radius=xml_attr(n,"radius",NULL);
	/* A limb sinks into its hub as deep as its first bone would. */
	for(int i=0;xml_is_limb(n) && !radius && i<n->nkids;i++) if(xml_is_bone(n->kids[i])) radius=xml_attr(n->kids[i],"radius",NULL);
	if(radius){
		int count=sscanf(radius,"%f %f",&side,&other);
		if(count<2) other=side;
		side=fmaxf(RIG_EPSILON,side*0.01f); other=fmaxf(RIG_EPSILON,other*0.01f);
	}
	g.radiusSide=side; g.radiusOther=other;
	vec3 reference=fabsf(g.dir.z)>BONE_VERTICAL_LIMIT?v3(0,-1,0):v3(0,0,1);
	g.side=vnorm(vcross(g.dir,reference)); g.other=vcross(g.side,g.dir);
	float overlap=xml_attr_f_cm(n,"overlap",BONE_JOINT_OVERLAP_RATIO*fminf(side,other));
	g.start=xml_is_bone(n->parent)?-overlap:0;
	g.end=g.length+(bone_has_tip_child(n)?overlap:0);
	g.along=fmaxf((g.end-g.start)*0.5f,fminf(side,other));
	g.center=vscale(g.dir,(g.start+g.end)*0.5f);
	return g;
}

/* Joint-frame point on a bone's surface: cast from the axis at fraction t of its length. */
static vec3 bone_attach_point(const BoneGeom *g,float t,vec3 direction,float sink){
	vec3 origin=vscale(g->dir,fmaxf(g->start,fminf(g->end,g->length*t)));
	vec3 w=vsub(origin,g->center);
	vec3 wl=v3(vdot(w,g->side)/g->radiusSide,vdot(w,g->dir)/g->along,vdot(w,g->other)/g->radiusOther);
	vec3 el=v3(vdot(direction,g->side)/g->radiusSide,vdot(direction,g->dir)/g->along,vdot(direction,g->other)/g->radiusOther);
	float a=vdot(el,el),b=vdot(wl,el),c=vdot(wl,wl)-1,disc=b*b-a*c;
	float distance=a>RIG_EPSILON && disc>=0?(-b+sqrtf(disc))/a:0;
	return vadd(origin,vscale(direction,distance-sink));
}

static vec3 bone_offset(XmlNode *n);

static float bone_volume_lowest(XmlNode *n,vec3 joint){
	if(!bone_has_volume(n)) return INFINITY;
	BoneGeom g=bone_geom(n);
	vec3 center=vadd(joint,g.center);
	float a=g.radiusSide*g.side.z,b=g.along*g.dir.z,c=g.radiusOther*g.other.z;
	return center.z-sqrtf(a*a+b*b+c*c);
}

static float bone_lowest(XmlNode *n,vec3 joint){
	float low=bone_volume_lowest(n,joint);
	for(int i=0;i<n->nkids;i++) if(xml_is_bone(n->kids[i]))
		low=fminf(low,bone_lowest(n->kids[i],vadd(joint,bone_offset(n->kids[i]))));
	return low;
}

/* Joint position in the parent frame. A root bone rests its lowest rest-pose
   volume on local Z=0 unless ground="0"; pos then only offsets it. */
static vec3 bone_offset(XmlNode *n){
	XmlNode *parent=n->parent;
	if(!xml_is_bone(parent)){
		vec3 pos=xml_attr_v3_cm(n,"pos",v3(0,0,0));
		if(xml_attr_i(n,"ground",1)) pos.z-=bone_lowest(n,v3(0,0,0));
		return pos;
	}
	BoneGeom pg=bone_geom(parent);
	if(!bone_at(n)) return vscale(pg.dir,pg.length);
	BoneGeom g=bone_geom(n);
	vec3 direction=xml_attr_direction(n,"from",g.dir);
	float sink=xml_attr_f_cm(n,"sink",BONE_ATTACH_SINK_RATIO*fminf(g.radiusSide,g.radiusOther));
	const char *across=xml_attr(n,"across",NULL);
	if(across){
		float width=strtof(across,NULL);
		return vadd(vscale(pg.dir,strtof(bone_at(n),NULL)*pg.length),vscale(pg.other,width*pg.radiusOther));
	}
	return bone_attach_point(&pg,strtof(bone_at(n),NULL),direction,sink);
}

/* Report rest-pose clearance of bones marked foot="1" so authors fix lengths, not guesses. */
static void bone_report_feet(XmlNode *n,vec3 joint,const char *root){
	if(xml_attr_i(n,"foot",!strcmp(n->tag,"ankle")) && !xml_attr(n,"_reported",NULL)){
		float gap=bone_volume_lowest(n,joint);
		xml_set_attr(n,"_reported","1");
		if(fabsf(gap)>BONE_FOOT_TOLERANCE)
			fprintf(stderr,"warning: skeleton %s: foot %s rests %.1f cm %s the ground\n",root,
				xml_attr(n,"name","?"),fabsf(gap)*CM_PER_METRE,gap>0?"above":"below");
	}
	for(int i=0;i<n->nkids;i++) if(xml_is_bone(n->kids[i]))
		bone_report_feet(n->kids[i],vadd(joint,bone_offset(n->kids[i])),root);
}

/* Decorations inside a bone use on="azimuth elevation" to sit on its surface. */
static int bone_feature_point(XmlNode *n,vec3 *point){
	if(!xml_is_bone(n->parent) || !xml_attr(n,"on",NULL)) return 0;
	BoneGeom g=bone_geom(n->parent);
	*point=bone_attach_point(&g,bone_at(n)?strtof(bone_at(n),NULL):1.0f,xml_attr_direction(n,"on",g.dir),xml_attr_f_cm(n,"sink",0));
	return 1;
}

static vec3 node_position(Scene *s,XmlNode *n){
	vec3 point;
	if(xml_is_bone(n)) return bone_offset(n);
	if(bone_feature_point(n,&point)) return point;
	return cvt3ds(s,xml_attr_v3_cm(n,"pos",v3(0,0,0)));
}

static void xml_remove_attr(XmlNode *n,const char *name){
	for(int i=0;i<n->nattrs;i++) if(!strcmp(n->attrs[i].name,name)){
		free(n->attrs[i].name); free(n->attrs[i].value); free(n->attrs[i].resolved);
		memmove(n->attrs+i,n->attrs+i+1,(size_t)(n->nattrs-i-1)*sizeof(*n->attrs));
		n->nattrs--; return;
	}
}

static void rig_mirror_name(const char *name,char *out,size_t size){
	if(!strncmp(name,"left_",5)) snprintf(out,size,"right_%s",name+5);
	else if(!strncmp(name,"right_",6)) snprintf(out,size,"left_%s",name+6);
	else snprintf(out,size,"%s_mirror",name);
}

static XmlNode *xml_clone(XmlNode *n,XmlNode *parent){
	XmlNode *copy=xml_new(n->tag); copy->parent=parent; copy->line=n->line;
	/* Clones are generated and never saved, so they carry evaluated values. */
	for(int i=0;i<n->nattrs;i++) xml_set_attr(copy,n->attrs[i].name,n->attrs[i].resolved?n->attrs[i].resolved:n->attrs[i].value);
	for(int i=0;i<n->nkids;i++){ XmlNode *kid=xml_clone(n->kids[i],copy); DA_PUSH(copy->kids,copy->nkids,copy->ckids,kid); }
	return copy;
}

static void rig_mirror_subtree(XmlNode *n){
	static const char *directions[]={"aim","aimEnd","from","on"};
	for(size_t i=0;i<sizeof(directions)/sizeof(directions[0]);i++){
		float azimuth,elevation; char value[64];
		if(!xml_attr_2f(n,directions[i],0,0,&azimuth,&elevation)) continue;
		snprintf(value,sizeof(value),"%.6g %.6g",-azimuth,elevation); xml_set_attr(n,directions[i],value);
	}
	if(xml_attr(n,"pos",NULL)){ vec3 p=xml_attr_v3(n,"pos",v3(0,0,0)); xml_set_attr_v3(n,"pos",v3(-p.x,p.y,p.z)); }
	if(xml_attr(n,"rot",NULL)){ vec3 r=xml_attr_v3(n,"rot",v3(0,0,0)); xml_set_attr_v3(n,"rot",v3(r.x,-r.y,-r.z)); }
	const char *name=xml_attr(n,"name",NULL);
	if(name){
		char mirrored[BONE_NAME_CAPACITY];
		rig_mirror_name(name,mirrored,sizeof(mirrored));
		if(strncmp(name,"left_",5) && strncmp(name,"right_",6))
			fprintf(stderr,"warning: mirrored joint '%s' lacks a left_/right_ prefix; using '%s'\n",name,mirrored);
		xml_set_attr(n,"name",mirrored);
	}
	for(int i=0;i<n->nkids;i++) rig_mirror_subtree(n->kids[i]);
}

/* Split segments="N" bones into N links whose aims run from aim to aimEnd. Authored
   children move to the link that owns their along-chain fraction; saving restores them. */
static int has_shape_parser(const char *tag);

static void rig_expand_segments(XmlNode *n){
	for(int i=0;i<n->nkids;i++) rig_expand_segments(n->kids[i]);
	int count=bone_links(n);
	if(!xml_is_bone(n) || count<2 || xml_attr(n,"generated",NULL)) return;
	float az0,el0,az1,el1,taper=xml_attr_f(n,"taper",1.0f),side,other,length=xml_attr_f(n,"length",0);
	xml_attr_2f(n,"aim",0,90,&az0,&el0);
	if(!xml_attr_2f(n,"aimEnd",az0,el0,&az1,&el1)){ az1=az0; el1=el0; }
	const char *radius=xml_attr(n,"radius","5");
	if(sscanf(radius,"%f %f",&side,&other)<2) other=side;
	XmlNode **links=calloc((size_t)count,sizeof(*links)); links[0]=n;
	static const char *inherited[]={"material","color","shininess","rings","slices","castShadow","renderable","unlit","overlap","volume"};
	for(int k=1;k<count;k++){
		XmlNode *link=xml_new(n->tag); link->parent=links[k-1];
		char value[BONE_NAME_CAPACITY];
		float t=(float)k/(count-1),scale=1.0f+(taper-1.0f)*k/count,next=1.0f+(taper-1.0f)*(k+1)/count;
		if(xml_attr(n,"name",NULL)){ snprintf(value,sizeof(value),"%s_%d",xml_attr(n,"name",""),k+1); xml_set_attr(link,"name",value); }
		snprintf(value,sizeof(value),"%.6g %.6g",az0+(az1-az0)*t,el0+(el1-el0)*t); xml_set_attr(link,"aim",value);
		snprintf(value,sizeof(value),"%.6g",length/count); xml_set_attr(link,"length",value);
		snprintf(value,sizeof(value),"%.6g %.6g",side*scale,other*scale); xml_set_attr(link,"radius",value);
		snprintf(value,sizeof(value),"%.6g",next/scale); xml_set_attr(link,"taper",value);
		for(size_t a=0;a<sizeof(inherited)/sizeof(inherited[0]);a++)
			if(xml_attr(n,inherited[a],NULL)) xml_set_attr(link,inherited[a],xml_attr(n,inherited[a],""));
		xml_set_attr(link,"generated","segment");
		DA_PUSH(links[k-1]->kids,links[k-1]->nkids,links[k-1]->ckids,link);
		links[k]=link;
	}
	for(int i=0;i<n->nkids;){
		XmlNode *kid=n->kids[i];
		if(xml_attr(kid,"generated",NULL) || !has_shape_parser(kid->tag)){ i++; continue; }
		const char *at=xml_attr(kid,"at",NULL);
		float fraction=at?strtof(at,NULL):1.0f,scaled=fraction*count;
		int k=(int)scaled; if(k>=count) k=count-1; if(k<0) k=0;
		if(at){ char value[BONE_NAME_CAPACITY]; snprintf(value,sizeof(value),"%.6g",scaled-k); xml_set_attr(kid,"_at",value); }
		if(k==0 && at){ i++; continue; }
		if(!at) k=count-1;
		memmove(n->kids+i,n->kids+i+1,(size_t)(n->nkids-i-1)*sizeof(*n->kids)); n->nkids--;
		kid->parent=links[k]; DA_PUSH(links[k]->kids,links[k]->nkids,links[k]->ckids,kid);
	}
	free(links);
}

/* Expand mirror="1" bones into generated partners; saving skips generated nodes. */
static void rig_expand_mirrors(XmlNode *n){
	for(int i=0;i<n->nkids;i++){
		XmlNode *kid=n->kids[i];
		rig_expand_mirrors(kid);
		if(!xml_is_bone(kid) || !xml_attr_i(kid,"mirror",0) || xml_attr(kid,"generated",NULL)) continue;
		XmlNode *copy=xml_clone(kid,n);
		xml_remove_attr(copy,"mirror");
		rig_mirror_subtree(copy);
		xml_set_attr(copy,"generated","mirror");
		xml_set_attr(copy,"pair",xml_attr(kid,"name",""));
		DA_PUSH(n->kids,n->nkids,n->ckids,copy);
		memmove(n->kids+i+2,n->kids+i+1,(size_t)(n->nkids-i-2)*sizeof(*n->kids));
		n->kids[++i]=copy;
	}
}

static const char *rig_pair_name(XmlNode *joint,char *buffer,size_t size){
	const char *pair=xml_attr(joint,"pair",NULL);
	if(pair) return pair;
	if(!xml_attr_i(joint,"mirror",0)) return "";
	rig_mirror_name(xml_attr(joint,"name",""),buffer,size);
	return buffer;
}

static mat4 xml_node_transform(Scene *s,XmlNode *n){
	vec3 pos=node_position(s,n);
	if(xml_is_bone(n)) return mat4_translate(pos);
	vec3 rot=cvt3ds(s,xml_attr_v3(n,"rot",v3(0,0,0)));
	vec3 scl=xml_attr_v3(n,"scale",v3(1,1,1));
	vec3 pvt=xml_attr_v3_cm(n,"pivotOffset",v3(0,0,0));
	return mat4_mul(mat4_translate(pos),mat4_mul(mat4_translate(pvt),
		mat4_mul(mat4_rot_xyz(rot),mat4_mul(mat4_translate(vscale(pvt,-1.0f)),mat4_scale(scl)))));
}
static void xp_skip_ws(const char**p){ while(**p && isspace((unsigned char)**p)) (*p)++; }
/* Parsing moves forward only, so line numbers are counted incrementally from the last element. */
static const char *xp_cursor; static int xp_line;
static char xp_comment[SCENE_DESCRIPTION_CAPACITY];
static int xp_line_at(const char *p){
	for(;xp_cursor<p;xp_cursor++) if(*xp_cursor=='\n') xp_line++;
	return xp_line;
}

static XmlNode* xml_parse_node(const char **p);

static void xml_parse_children(const char **p, XmlNode *parent){
	for(;;){
		xp_skip_ws(p);
		if(!**p) return;
		if(!strncmp(*p,"</",2)){ return; }
		if(!strncmp(*p,"<!--",4)){
			const char *end=strstr(*p,"-->");
			*p = end? end+3 : *p+strlen(*p);
			continue;
		}
		if(**p=='<'){
			XmlNode *child=xml_parse_node(p);
			if(!child) return;
			child->parent=parent;
			DA_PUSH(parent->kids,parent->nkids,parent->ckids,child);
			continue;
		}
		while(**p && **p!='<') (*p)++;
	}
}
static XmlNode* xml_parse_node(const char **p){
	xp_skip_ws(p);
	if(**p!='<') return NULL;
	if(!strncmp(*p,"<?",2)){ const char*e=strstr(*p,"?>"); *p=e?e+2:*p+strlen(*p); return xml_parse_node(p); }
	if(!strncmp(*p,"<!--",4)){ const char*e=strstr(*p,"-->"); *p=e?e+3:*p+strlen(*p); return xml_parse_node(p); }
	int line=xp_line_at(*p);
	(*p)++;
	char tag[XML_NAME_CAPACITY]; int ti=0;
	while(**p && !isspace((unsigned char)**p) && **p!='>' && **p!='/' && ti<XML_NAME_CAPACITY-1) tag[ti++]=*(*p)++;
	tag[ti]=0;
	XmlNode *n=xml_new(tag); n->line=line;
	for(;;){
		xp_skip_ws(p);
		if(!**p) return n;
		if(**p=='/' && (*p)[1]=='>'){ (*p)+=2; return n; }
		if(**p=='>'){ (*p)++; break; }
		char aname[XML_NAME_CAPACITY]; int ai=0;
		while(**p && **p!='=' && !isspace((unsigned char)**p) && **p!='>' && **p!='/' && ai<XML_NAME_CAPACITY-1) aname[ai++]=*(*p)++;
		aname[ai]=0;
		xp_skip_ws(p);
		const char *vstart=""; size_t vlen=0;   /* any length: mesh data is written as attribute arrays */
		if(**p=='='){
			(*p)++; xp_skip_ws(p);
			if(**p=='"'||**p=='\''){
				char q=*(*p)++; vstart=*p;
				while(**p && **p!=q) (*p)++;
				vlen=(size_t)(*p-vstart);
				if(**p==q) (*p)++;
			}
		}
		if(ai>0){
			char *val=malloc(vlen+1); memcpy(val,vstart,vlen); val[vlen]=0;
			XmlAttr a={ strdup(aname), val, NULL, 0 };
			DA_PUSH(n->attrs,n->nattrs,n->cattrs,a);
		}
	}
	xml_parse_children(p, n);
	xp_skip_ws(p);
	if(!strncmp(*p,"</",2)){
		const char *end=strchr(*p,'>');
		*p = end? end+1 : *p+strlen(*p);
	}
	return n;
}
/* The first comment before the root element documents the file (a prefab's footprint and front). */
static XmlNode* xml_parse(const char *buf){
	const char *p=buf;
	xp_cursor=buf; xp_line=1; xp_comment[0]=0;
	for(;;){
		xp_skip_ws(&p);
		if(!*p) return NULL;
		if(!strncmp(p,"<?",2)){ const char*e=strstr(p,"?>"); p=e?e+2:p+strlen(p); continue; }
		if(!strncmp(p,"<!--",4)){
			const char*e=strstr(p,"-->");
			if(!xp_comment[0]){
				const char *start=p+4; size_t n=e?(size_t)(e-start):strlen(start);
				while(n && isspace((unsigned char)*start)){ start++; n--; }
				while(n && isspace((unsigned char)start[n-1])) n--;
				if(n>=sizeof(xp_comment)) n=sizeof(xp_comment)-1;
				memcpy(xp_comment,start,n); xp_comment[n]=0;
			}
			p=e?e+3:p+strlen(p); continue;
		}
		break;
	}
	return xml_parse_node(&p);
}

/* ------------------------------------------------------------- Scene ------ */

static void mocap_free_all(Scene *s);

void scene_free(Scene *s){
	mocap_free_all(s);
	xml_free((XmlNode*)s->sceneRoot);
	for(int i=0;i<s->nprefabs;i++) xml_free((XmlNode*)s->prefabs[i].root);
	for(int i=0;i<s->nprefabs;i++) free(s->prefabs[i].attaches);
	for(int i=0;i<s->nobjs;i++){
		scene_obj_release(&s->objs[i]);
		for(int j=0;j<s->objs[i].nshadowParts;j++) free(s->objs[i].shadowParts[j].verts);
		free(s->objs[i].shadowParts);
	}
	free(s->models); s->models=NULL; s->nmodels=s->cmodels=0;
	model_files_free(s); free(s->modelPlays);   /* after the objects, which borrow its meshes */
	for(int i=0;i<s->nmodelPreviews;i++){free(s->modelPreviews[i].key);free(s->modelPreviews[i].value);}
	free(s->modelPreviews);s->modelPreviews=NULL;s->nmodelPreviews=s->cmodelPreviews=0;
	for(int i=0;i<s->nlights;i++) shadow_volume_release(&s->svols[i]);
	for(int i=0;i<s->nshapes;i++) shape2d_free(&s->shapes[i]);
	for(int i=0;i<s->nnegativeProfiles;i++) shape2d_free(&s->negativeProfiles[i].profile);
	free(s->negativeProfiles);
	for(int i=0;i<s->ncameras;i++) free(s->cameras[i].transforms);
	free(s->lights); free(s->mats); free(s->ramps); free(s->objs); free(s->maps); free(s->svols); free(s->cameras);
	free(s->prefabs); free(s->instances); free(s->rigRotations); free(s->rigTargets); free(s->rigJointWorlds); free(s->negativeBoxes); free(s->negativeArches);
	free(s->negativeCylinders); free(s->overlayLines); free(s->charDefs); free(s->shapes);
	free(s->dragStartModels); free(s->dragObjIndices);
	free(s->records); free(s->issues);
	for(int i=0;i<s->nscreenTextures;i++){
		ScreenTexture *t=&s->screenTextures[i];
		if(t->label){ free(t->pixels); free(t->label); }
		else image_free(t->pixels);
		if(t->feed){ scene_free(t->feed); free(t->feed); }
	}
	free(s->screenTextures);
	scene_text_font_free(s->textFonts);
	memset(s,0,sizeof(*s));
}

static Material preset_materials[] = {
	{ "wall",     {0.80f,0.78f,0.72f}, 6.0f, -1 },
	{ "floor",    {0.35f,0.28f,0.22f}, 12.0f, -1 },
	{ "wood",     {0.50f,0.32f,0.18f}, 20.0f, -1 },
	{ "metal",    {0.70f,0.70f,0.75f}, 60.0f, -1 },
	{ "glass",    {0.65f,0.80f,0.85f}, 90.0f, -1 },
	{ "stone",    {0.38f,0.36f,0.33f}, 8.0f, -1 },
	{ "concrete", {0.52f,0.50f,0.46f}, 4.0f, -1 },
	{ "plaster",  {0.90f,0.88f,0.80f}, 3.0f, -1 },
	{ "bronze",   {0.48f,0.30f,0.14f}, 40.0f, -1 },
	{ "iron",     {0.28f,0.28f,0.30f}, 55.0f, -1 },
};
static const int npreset_mats = (int)(sizeof(preset_materials)/sizeof(preset_materials[0]));

static Material* find_material(Scene*s, const char*id){
	if(!id) return NULL;
	for(int i=0;i<s->nmats;i++) if(!strcmp(s->mats[i].id,id)) return &s->mats[i];
	for(int i=0;i<npreset_mats;i++) if(!strcmp(preset_materials[i].id,id)) return &preset_materials[i];
	return NULL;
}

/* The scene time, for everything that places content by it. A view that never asks is not rebuilt when time moves. */
static float scene_clock(Scene *s){ s->clockRead=1; return s->time; }

static unsigned long long mesh_content_hash(const Mesh *m){
	unsigned long long h=1469598103934665603ULL;
	const unsigned char *p=(const unsigned char*)m->verts; size_t n=(size_t)m->nverts*sizeof(Vertex);
	for(size_t i=0;i<n;i++){ h^=p[i]; h*=1099511628211ULL; }
	p=(const unsigned char*)m->tris; n=(size_t)m->ntris*sizeof(Tri);
	for(size_t i=0;i<n;i++){ h^=p[i]; h*=1099511628211ULL; }
	return h;
}

/* Identical geometry is stored once: a lathe ball, a garland bead or a snow drift made a thousand times is
   one model with a thousand matrices. This is Doom 3's split between idRenderModel (the geometry, shared) and
   the render entity (its modelMatrix); the model is never changed once objects share it. */
static Mesh *scene_share_mesh(Scene *s,Mesh *mesh,int castsShadow){
	unsigned long long h=mesh_content_hash(mesh);
	for(int i=0;i<s->nmodels;i++){
		Mesh *m=s->models[i];
		if(m->hash!=h || m->nverts!=mesh->nverts || m->ntris!=mesh->ntris) continue;
		if(memcmp(m->verts,mesh->verts,sizeof(Vertex)*(size_t)m->nverts) || memcmp(m->tris,mesh->tris,sizeof(Tri)*(size_t)m->ntris)) continue;
		mesh_free(mesh);
		if(castsShadow && !m->nedges) mesh_build_edges(m);
		m->refs++;
		return m;
	}
	Mesh *m=malloc(sizeof(Mesh)); *m=*mesh; memset(mesh,0,sizeof(*mesh));
	mesh_compute_face_normals(m);
	if(castsShadow) mesh_build_edges(m);
	mesh_shrink(m);
	m->hash=h; m->refs=1; m->serial=mesh_next_serial();
	DA_PUSH(s->models,s->nmodels,s->cmodels,m);
	return m;
}

void scene_obj_release(SceneObj *o){
	if(o->mesh && --o->mesh->refs<=0){ mesh_free(o->mesh); free(o->mesh); }
	if(o->shadowProxy){ mesh_free(&o->shadowProxy->mesh); free(o->shadowProxy); o->shadowProxy=NULL; }
	o->mesh=NULL;
}

static void scene_obj_set_matrix(SceneObj *o,mat4 M){
	o->model=M;
	mat4 inv=mat4_affine_inverse(M),t=mat4_identity();   /* normals take the inverse transpose */
	for(int r=0;r<3;r++) for(int c=0;c<3;c++) t.m[c*4+r]=inv.m[r*4+c];
	o->normalM=t;
	float det=mat4_linear_determinant(M);
	o->mirrored=det<0;
}

static void scene_place_mesh(Scene *s,Mesh *mesh,mat4 M,vec3 color,float shin,int castsShadow,int renderable,int unlit);

void scene_add_obj(Scene *s, Mesh mesh, mat4 M, mat4 R, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)R;
	if(s->activeGradient.on) mesh_gradient_param(&mesh, &s->activeGradient);
	/* A wrapped group's objects are baked into its frame: a bend is not a matrix, so they share no model. */
	if(s->wrapRadius!=0){ mesh_wrap(&mesh,mat4_mul(s->wrapInv,M),s->wrapRadius,s->wrapStep); M=s->wrapM; }
	if(castsShadow && !mesh.twoSided && mesh_signed_volume(&mesh) < 0.0f) mesh_flip_winding(&mesh);   /* a solid model winds outward; mirroring is the matrix's */
	scene_place_mesh(s,scene_share_mesh(s,&mesh,castsShadow),M,color,shin,castsShadow,renderable,unlit);
}

static void scene_place_mesh(Scene *s,Mesh *mesh,mat4 M,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	SceneObj o={0};
	o.mesh=mesh;
	scene_obj_set_matrix(&o,M);
	o.color=color; o.shininess=shin; o.ramp=s->activeRamp; o.castsShadow=castsShadow;
	o.specular=s->activeSpecular; o.metallic=s->activeMetallic;
	o.gradient=s->activeGradient;
	o.mapFirst=s->nmaps; o.mapCount=s->nactiveMaps;
	for(int i=0;i<s->nactiveMaps;i++) DA_PUSH(s->maps,s->nmaps,s->cmaps,s->activeMaps[i]);
	o.renderable=renderable && !s->hiddenActive; o.unlit=unlit; o.sanityIgnore=s->sanityIgnoreActive;
	o.sanityFloor=s->sanityFloorActive; o.sanityCheck=s->sanityCheckActive;
	o.editNode=s->activeEditNode; o.editMatrix=s->activeEditMatrix;
	o.sourceNode=s->activeSourceNode; o.record=s->activeRecord;
	o.screenTexture=s->activeScreenTexture>=0&&s->activeScreenTexture<s->nscreenTextures?s->activeScreenTexture:-1;
	scene_obj_update_bounds(&o);
	DA_PUSH(s->objs,s->nobjs,s->cobjs,o);
}

/* ---------------------------------------------------- Diagnostics ------- */

static const char *node_file(Scene *s,XmlNode *n){
	while(n && n->parent) n=n->parent;
	if(n && n==s->sceneRoot) return s->scenePath;
	for(int i=0;i<s->nprefabs;i++) if(s->prefabs[i].root==n) return s->prefabs[i].path;
	return "";
}

/* Logs a rejected or suspicious authored input once and keeps it for scener --check.
   Views rebuild on every timeline change, so repeats of the same message stay silent. */
static void scene_issue(Scene *s,int severity,const char *kind,const char *file,int line,const char *fmt,...){
	SceneIssue issue; memset(&issue,0,sizeof(issue));
	issue.severity=severity; issue.line=line;
	snprintf(issue.kind,sizeof(issue.kind),"%s",kind);
	snprintf(issue.file,sizeof(issue.file),"%s",file?file:"");
	va_list ap; va_start(ap,fmt); vsnprintf(issue.message,sizeof(issue.message),fmt,ap); va_end(ap);
	snprintf(issue.camera,sizeof(issue.camera),"%s",s->checkCamera);
	for(int i=0;i<s->nissues;i++){
		SceneIssue *o=&s->issues[i];
		if(o->severity==issue.severity && o->line==issue.line && !strcmp(o->kind,issue.kind) && !strcmp(o->file,issue.file) && !strcmp(o->message,issue.message)) return;
	}
	DA_PUSH(s->issues,s->nissues,s->cissues,issue);
	const char *label=severity==SCENE_ISSUE_ERROR?"error":"warning";
	if(line>0) fprintf(stderr,"%s: %s:%d: %s",label,issue.file,line,issue.message);
	else fprintf(stderr,"%s: %s: %s",label,issue.file,issue.message);
	fprintf(stderr,issue.camera[0]?" (camera %s)\n":"\n",issue.camera);
	fflush(stderr);
}

#include "scene_expr.h"
static char* read_file(const char*path);
static int scene_let_name_valid_tag(const char *name){ if(!name||!*name) return 0; for(const char *c=name;*c;c++) if(!isalnum((unsigned char)*c)&&*c!='-'&&*c!='_') return 0; return 1; }
#include "scene_define.h"

static int axis_vector(const char *text,vec3 *out);
/* A prefab may declare its authored up axis and the direction its front faces at rot 0. */
static void check_prefab_axes(Scene *s,XmlNode *root,const char *path){
	const char *up=xml_attr(root,"up",NULL),*front=xml_attr(root,"front",NULL); vec3 v;
	if(up && strcmp(up,"y") && strcmp(up,"z")) scene_issue(s,SCENE_ISSUE_ERROR,"prefab",path,root->line,"<prefab up=\"%s\">: use y or z",up);
	if(front && !axis_vector(front,&v)) scene_issue(s,SCENE_ISSUE_ERROR,"prefab",path,root->line,"<prefab front=\"%s\">: use +x, -x, +y, -y, +z or -z",front);
}

/* ---------------------------------------------------- Modifiers ---------- */

static char* read_file(const char*path);
static void warn_unknown_elements(Scene *s, XmlNode *root, const char *path, int prefab);

typedef void (*modifier_parser_fn)(Scene *s, Mesh *m, XmlNode *n);

static char mod_axis(XmlNode *n){ const char *a=xml_attr(n,"axis","y"); return a[0]? a[0] : 'y'; }

/* The shared gizmo of the 3ds Max-style deformers: axis, center (cm, local) and limit="lower upper" (cm along the
   axis from the centre, Max's Limit Effect). */
static deform_gizmo_t mod_gizmo(Scene *s, XmlNode *n){
	deform_gizmo_t g={.axis=mod_axis(n)};
	const char *axis=xml_attr(n,"axis","y"),*limit=xml_attr(n,"limit",NULL);
	if(strlen(axis)!=1 || !strchr("xyz",axis[0])) scene_issue(s,SCENE_ISSUE_ERROR,"modifier",node_file(s,n),n->line,"<%s axis=\"%s\">: the axis is x, y or z",n->tag,axis);
	if(xml_attr(n,"center",NULL)){ g.hasCenter=1; g.center=xml_attr_v3_cm(n,"center",v3(0,0,0)); }
	if(limit){
		float lo=0,hi=0;
		if(sscanf(limit,"%f %f",&lo,&hi)!=2 || lo>=hi) scene_issue(s,SCENE_ISSUE_ERROR,"modifier",node_file(s,n),n->line,"<%s limit=\"%s\">: the limit is \"lower upper\" in cm, lower below upper",n->tag,limit);
		else { g.limited=1; g.lower=lo*0.01f; g.upper=hi*0.01f; }
	}
	return g;
}

static void parse_mod_taper(Scene *s, Mesh *m, XmlNode *n){
	deform_gizmo_t g=mod_gizmo(s,n);
	const char *effect=xml_attr(n,"effect","");
	for(const char *c=effect;*c;c++) if(!strchr("xyz",*c) || *c==g.axis){
		scene_issue(s,SCENE_ISSUE_ERROR,"modifier",node_file(s,n),n->line,"<taper effect=\"%s\">: the effect names the crosswise axes to scale (not the axis %c)",effect,g.axis); break; }
	mesh_apply_taper(m,&g,xml_attr_f(n,"amount",0.0f),xml_attr_f(n,"curve",0.0f),xml_attr_i(n,"symmetry",0),effect);
}
static void parse_mod_twist(Scene *s, Mesh *m, XmlNode *n){
	deform_gizmo_t g=mod_gizmo(s,n);
	mesh_apply_twist(m,&g,xml_attr_f(n,"angle",0.0f),xml_attr_f(n,"bias",0.0f));
}
static void parse_mod_bend(Scene *s, Mesh *m, XmlNode *n){
	deform_gizmo_t g=mod_gizmo(s,n);
	mesh_apply_bend(m,&g,xml_attr_f(n,"angle",0.0f),xml_attr_f(n,"direction",0.0f));
}
static void parse_mod_stretch(Scene *s, Mesh *m, XmlNode *n){
	deform_gizmo_t g=mod_gizmo(s,n);
	float st=xml_attr_f(n,"stretch",0.0f);
	if(st<=-1.0f) scene_issue(s,SCENE_ISSUE_ERROR,"modifier",node_file(s,n),n->line,"<stretch stretch=\"%g\">: stretch must stay above -1",st);
	mesh_apply_stretch(m,&g,st,xml_attr_f(n,"amplify",0.0f));
}
static void parse_mod_skew(Scene *s, Mesh *m, XmlNode *n){
	deform_gizmo_t g=mod_gizmo(s,n);
	mesh_apply_skew(m,&g,xml_attr_f_cm(n,"amount",0.0f),xml_attr_f(n,"direction",0.0f));
}
static void parse_mod_array(Scene *s, Mesh *m, XmlNode *n){
	(void)s;
	mesh_apply_array(m, xml_attr_i(n,"count",1),
		xml_attr_v3_cm(n,"translation",v3(0,0,0)),
		xml_attr_v3(n,"rotation",v3(0,0,0)));
}
static void parse_mod_extrude(Scene *s, Mesh *m, XmlNode *n){
	(void)s;
	mesh_apply_extrude(m,xml_attr_f_cm(n,"amount",0.1f),mod_axis(n));
}
static void parse_mod_mirror(Scene *s, Mesh *m, XmlNode *n){
	const char *axes=xml_attr(n,"axis","x");
	if(!*axes || axes[strspn(axes,"xyz")]) scene_issue(s,SCENE_ISSUE_ERROR,"modifier",node_file(s,n),n->line,"<mirror axis=\"%s\">: the axis is x, y, z or a pair such as xy",axes);
	mesh_apply_mirror(m,axes,xml_attr_f_cm(n,"offset",0.0f),xml_attr_i(n,"copy",1),xml_attr_f_cm(n,"weld",MIRROR_DEFAULT_WELD_CM));
}
/* strength="x y z" (cm per axis; one value: all three), scale (cm), fractal, roughness, iterations: Max's Noise. */
static void parse_mod_noise(Scene *s, Mesh *m, XmlNode *n){
	float sx=NOISE_DEFAULT_STRENGTH_CM,sy=-1,sz=-1;
	int got=sscanf(xml_attr(n,"strength","1"),"%f %f %f",&sx,&sy,&sz);
	if(got!=1 && got!=3) scene_issue(s,SCENE_ISSUE_ERROR,"modifier",node_file(s,n),n->line,"<noise strength>: one value or \"x y z\" in cm");
	if(got<3) sy=sz=sx;
	float scale=xml_attr_f_cm(n,"scale",NOISE_DEFAULT_SCALE_CM*0.01f);
	if(scale<=0) scene_issue(s,SCENE_ISSUE_ERROR,"modifier",node_file(s,n),n->line,"<noise scale=\"%g\">: the scale must be positive",scale*100);
	mesh_apply_noise(m,xml_attr_i(n,"seed",1),scale,v3(sx*0.01f,sy*0.01f,sz*0.01f),xml_attr_i(n,"fractal",0),
		xml_attr_f(n,"roughness",0.0f),xml_attr_i(n,"iterations",NOISE_DEFAULT_ITERATIONS));
}
static void parse_mod_shell(Scene *s, Mesh *m, XmlNode *n){
	float inner=xml_attr_f_cm(n,"inner",0.0f),outer=xml_attr_f_cm(n,"outer",SHELL_DEFAULT_OUTER_CM*0.01f);
	if(inner+outer<=0) scene_issue(s,SCENE_ISSUE_ERROR,"modifier",node_file(s,n),n->line,"<shell>: inner + outer must be a positive thickness");
	mesh_apply_shell(m,inner,outer);
}
static void parse_mod_bevel(Scene *s, Mesh *m, XmlNode *n){
	(void)s; (void)m; (void)n;
	fprintf(stderr,"[scener] bevel requires an extruded 2D profile\n");
}

static const struct {
	const char *tag;
	modifier_parser_fn parse;
} modifier_parsers[] = {
	{ "taper",   parse_mod_taper },
	{ "twist",   parse_mod_twist },
	{ "bend",    parse_mod_bend },
	{ "stretch", parse_mod_stretch },
	{ "skew",    parse_mod_skew },
	{ "array",   parse_mod_array },
	{ "extrude", parse_mod_extrude },
	{ "mirror",  parse_mod_mirror },
	{ "noise",   parse_mod_noise },
	{ "shell",   parse_mod_shell },
	{ "bevel",   parse_mod_bevel },
};

static void apply_modifiers(Scene *s, Mesh *m, XmlNode *n){
	for(int i=0;i<n->nkids;i++){
		XmlNode *c=n->kids[i];
		for(int j=0;j<(int)(sizeof(modifier_parsers)/sizeof(modifier_parsers[0]));j++){
			if(!strcmp(c->tag, modifier_parsers[j].tag)){
				modifier_parsers[j].parse(s, m, c);
				break;
			}
		}
	}
}

static void apply_profile_modifiers(Scene *s, Mesh *m,XmlNode *n){
	for(int i=0;i<n->nkids;i++){
		XmlNode *c=n->kids[i];
		if(!strcmp(c->tag,"extrude")||!strcmp(c->tag,"bevel")||!strcmp(c->tag,"fillet")) continue;
		for(int j=0;j<(int)(sizeof(modifier_parsers)/sizeof(modifier_parsers[0]));j++)
			if(!strcmp(c->tag,modifier_parsers[j].tag)){ modifier_parsers[j].parse(s,m,c); break; }
	}
}

/* ---------------------------------------------------- Shapes & sweeping -- */

static Shape2D* find_shape(Scene *s,const char *id){
	if(!id) return NULL;
	for(int i=0;i<s->nshapes;i++)
		if(!strcmp(s->shapes[i].name,id)) return &s->shapes[i];
	return NULL;
}

/* Points as v="x y x y ..." (cm), like a mesh's vertex array; <v x y> children are read too. */
static Shape2D shape_points(XmlNode *n){
	Shape2D sh={0};
	const char *text=xml_attr(n,"v",NULL);
	if(text) for(const char *t=text;;){
		char *e; float x=strtof(t,&e); if(e==t) break; t=e;
		float y=strtof(t,&e); if(e==t) break; t=e;
		vec3 p=v3(x*0.01f,y*0.01f,0); DA_PUSH(sh.pts,sh.npts,sh.cpts,p);
	}
	for(int k=0;k<n->nkids;k++){
		if(!strcmp(n->kids[k]->tag,"v")){
			float x=xml_attr_f_cm(n->kids[k],"x",0), y=xml_attr_f_cm(n->kids[k],"y",0);
			vec3 p=v3(x,y,0); DA_PUSH(sh.pts,sh.npts,sh.cpts,p);
		}
	}
	sh.closed=xml_attr_i(n,"closed",0);
	return sh;
}

static int shape_extrudes(XmlNode *n){
	for(int i=0;i<n->nkids;i++) if(!strcmp(n->kids[i]->tag,"extrude")) return 1;
	return 0;
}

static void collect_shapes_from_tree(Scene *s,XmlNode *root){
	for(int i=0;i<root->nkids;i++){
		XmlNode *n=root->kids[i];
		if(!strcmp(n->tag,"shape")){
			const char *id=xml_attr(n,"id",NULL);
			if(!id) continue;
			if(find_shape(s,id)) continue;
			Shape2D sh=shape_points(n);
			strncpy(sh.name,id,31);
			if(sh.npts<2){ shape2d_free(&sh); continue; }
			shape2d_compute_normals(&sh);
			DA_PUSH(s->shapes,s->nshapes,s->cshapes,sh);
		} else if(!strcmp(n->tag,"group")||xml_is_bone(n)||!strcmp(n->tag,"prefab")){
			collect_shapes_from_tree(s,n);
		}
	}
}

static void parse_shape_tag(Scene *s,XmlNode *n){
	(void)s; (void)n;
}

static void parse_lathe(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	const char *sid=xml_attr(n,"shape",NULL);
	Shape2D *sh=find_shape(s,sid);
	if(!sh){ scene_issue(s,SCENE_ISSUE_ERROR,"shape",node_file(s,n),n->line,"<lathe> uses undefined shape '%s'",sid?sid:""); return; }
	Mesh mesh=gen_lathe(sh,xml_attr_i(n,"segments",24));
	apply_modifiers(s,&mesh,n);
	scene_add_obj(s,mesh,M,R,color,shin,castsShadow,renderable,unlit);
}

/* <mesh>: the lowest atom, a polygon soup. Vertices as v="x y z x y z ..." (cm) and faces as
   f="i j k, i j k l, ..." (counter-clockwise from outside), or as <v x y z>/<f v="..."> children; a face may
   be concave and is ear-clipped in its own plane. smooth="1" shares vertices and averages
   normals; twoSided="1" also adds the reversed faces, for open sheets. */
#define MESH_FACE_MAX 64

/* Ear clipping in the plane of the face's Newell normal: a fan fills a concave outline (a roof's chevron
   end) solid. Writes ni-2 triangles as index triples; a degenerate face falls back to a fan. */
static int mesh_face_triangles(const vec3 *p,const int *idx,int ni,int tri[][3]){
	vec3 nrm=v3(0,0,0);
	for(int k=0;k<ni;k++){ vec3 a=p[idx[k]],b=p[idx[(k+1)%ni]]; nrm.x+=(a.y-b.y)*(a.z+b.z); nrm.y+=(a.z-b.z)*(a.x+b.x); nrm.z+=(a.x-b.x)*(a.y+b.y); }
	int ax=fabsf(nrm.x)>fabsf(nrm.y)?(fabsf(nrm.x)>fabsf(nrm.z)?0:2):(fabsf(nrm.y)>fabsf(nrm.z)?1:2);
	float sign=(ax==0?nrm.x:ax==1?nrm.y:nrm.z)<0?-1.f:1.f;
	float u[MESH_FACE_MAX],w[MESH_FACE_MAX]; int ring[MESH_FACE_MAX],nr=ni,nt=0;
	for(int k=0;k<ni;k++){ vec3 q=p[idx[k]]; u[k]=ax==0?q.y:q.x; w[k]=(ax==2?q.y:q.z)*(ax==1?-sign:sign); ring[k]=k; }
	#define CROSS2(a,b,c) ((u[b]-u[a])*(w[c]-w[a])-(w[b]-w[a])*(u[c]-u[a]))
	for(int guard=0;nr>3 && guard<ni*ni;guard++){
		int found=0;
		for(int i=0;i<nr && !found;i++){
			int a=ring[(i+nr-1)%nr],b=ring[i],c=ring[(i+1)%nr];
			if(CROSS2(a,b,c)<=0) continue;
			int inside=0;
			for(int j=0;j<nr && !inside;j++){ int q=ring[j]; if(q==a||q==b||q==c) continue;
				inside=CROSS2(a,b,q)>=0 && CROSS2(b,c,q)>=0 && CROSS2(c,a,q)>=0; }
			if(inside) continue;
			tri[nt][0]=idx[a]; tri[nt][1]=idx[b]; tri[nt][2]=idx[c]; nt++;
			for(int j=i;j<nr-1;j++) ring[j]=ring[j+1];
			nr--; found=1;
		}
		if(!found) break;
	}
	#undef CROSS2
	for(int k=1;k+1<nr;k++){ tri[nt][0]=idx[ring[0]]; tri[nt][1]=idx[ring[k]]; tri[nt][2]=idx[ring[k+1]]; nt++; }
	return nt;
}

/* The triangles of a <mesh> or <surface> over points p (metres). smooth shares vertices and averages face normals,
   summed at seam[i] when given (a closed surface's two copies of a seam point share one normal); both adds the
   reversed faces. uv (two per point) becomes Vertex.u,v. */
static Mesh mesh_from_triangles(const vec3 *p,const float *uv,const int *seam,int nv,const Tri *ft,int nft,int smooth,int both){
	Mesh m={0}; vec3 *acc=smooth?calloc((size_t)(nv?nv:1),sizeof(vec3)):NULL;
	/* a two-sided smooth sheet keeps its back faces on their own vertices: shared ones would sum both normals to zero */
	int nb=smooth?(both?2:1)*nv:0,*base=smooth?malloc((size_t)(nb?nb:1)*sizeof(int)):NULL;
	for(int i=0;i<nb;i++) base[i]=mesh_add_vert(&m,p[i%nv],v3(0,1,0));
	/* all front faces before the back ones: edges pair oldest first, so a sheet's edges meet their neighbours and
	   only its rim closes against the back, instead of every triangle against its own twin (a self-shadowing sheet) */
	for(int pass=0;pass<(both?2:1);pass++) for(int k=0;k<nft;k++){
		int a=ft[k].a,b=ft[k].b,d=ft[k].c; if(pass){ int tmp=b; b=d; d=tmp; }
		vec3 fn=vcross(vsub(p[b],p[a]),vsub(p[d],p[a]));
		if(smooth){ if(!pass){ int sa=seam?seam[a]:a,sb=seam?seam[b]:b,sd=seam?seam[d]:d; acc[sa]=vadd(acc[sa],fn); acc[sb]=vadd(acc[sb],fn); acc[sd]=vadd(acc[sd],fn); }
			int o=pass*nv; mesh_add_tri(&m,base[o+a],base[o+b],base[o+d]); }
		else {
			vec3 nn=vnorm(fn); int ia=mesh_add_vert(&m,p[a],nn),ib=mesh_add_vert(&m,p[b],nn),id=mesh_add_vert(&m,p[d],nn);
			if(uv){ int src[3]={a,b,d},dst[3]={ia,ib,id}; for(int j=0;j<3;j++){ m.verts[dst[j]].u=uv[2*src[j]]; m.verts[dst[j]].v=uv[2*src[j]+1]; } }
			mesh_add_tri(&m,ia,ib,id);
		}
	}
	for(int i=0;i<nb;i++){
		int q=i%nv,r=seam?seam[q]:q; Vertex *v=&m.verts[base[i]];
		v->nrm=i<nv?vnorm(acc[r]):vscale(vnorm(acc[r]),-1.f);
		if(uv){ v->u=uv[2*q]; v->v=uv[2*q+1]; }
	}
	m.twoSided=both;
	free(acc); free(base);
	return m;
}

static void parse_mesh(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	int smooth=xml_attr_i(n,"smooth",0),both=xml_attr_i(n,"twoSided",0),nv=0;
	vec3 *p=NULL; int cp=0;
	const char *vtext=xml_attr(n,"v",NULL),*ftext=xml_attr(n,"f",NULL);
	if(vtext){   /* v="x y z x y z ..." (cm) */
		for(const char *t=vtext;;){ char *e; float x=strtof(t,&e); if(e==t) break; t=e; float y=strtof(t,&e); if(e==t) break; t=e; float z=strtof(t,&e); if(e==t) break; t=e;
			vec3 q=v3(x*0.01f,y*0.01f,z*0.01f); DA_PUSH(p,nv,cp,q); }
	}
	for(int i=0;i<n->nkids;i++) if(!strcmp(n->kids[i]->tag,"v")){
		XmlNode *c=n->kids[i]; vec3 q=v3(xml_attr_f_cm(c,"x",0),xml_attr_f_cm(c,"y",0),xml_attr_f_cm(c,"z",0));
		DA_PUSH(p,nv,cp,q);
	}
	int ok=nv>0;
	/* faces: f="a b c, d e f g, ..." or <f v="a b c"/> children */
	const char *fcur=ftext; int kid=0; Tri *ft=NULL; int nft=0,cft=0;
	for(;ok;){
		int idx[MESH_FACE_MAX],ni=0; char text[XML_VALUE_CAPACITY]; const char *t; int line=n->line;
		if(fcur && *fcur){
			const char *end=strchr(fcur,','); size_t len=end?(size_t)(end-fcur):strlen(fcur);
			if(len>=sizeof(text)) len=sizeof(text)-1;
			memcpy(text,fcur,len); text[len]=0; t=text; fcur=end?end+1:fcur+strlen(fcur);
		} else {
			while(kid<n->nkids && strcmp(n->kids[kid]->tag,"f")) kid++;
			if(kid>=n->nkids) break;
			XmlNode *c=n->kids[kid++]; t=xml_attr(c,"v",""); line=c->line;
		}
		const char *src=t;
		for(char *e;ni<MESH_FACE_MAX;){ long v=strtol(t,&e,10); if(e==t) break; idx[ni++]=(int)v; t=e; }
		if(!ni) continue;
		int bad=ni<3; for(int k=0;k<ni;k++) if(idx[k]<0||idx[k]>=nv) bad=1;
		if(bad){ scene_issue(s,SCENE_ISSUE_ERROR,"mesh",node_file(s,n),line,"<mesh> face \"%s\": a face needs 3 to 64 valid vertex indices (0..%d)",src,nv-1); ok=0; break; }
		int tri[MESH_FACE_MAX][3],nt=mesh_face_triangles(p,idx,ni,tri);
		for(int k=0;k<nt;k++){ Tri t={tri[k][0],tri[k][1],tri[k][2]}; DA_PUSH(ft,nft,cft,t); }
	}
	Mesh m=ok?mesh_from_triangles(p,NULL,NULL,nv,ft,nft,smooth,both):(Mesh){0};
	free(ft); free(p);
	if(!ok||!m.ntris){ if(ok) scene_issue(s,SCENE_ISSUE_ERROR,"mesh",node_file(s,n),n->line,"<mesh> has no faces"); mesh_free(&m); return; }
	apply_modifiers(s,&m,n);
	scene_add_obj(s,m,M,R,color,shin,castsShadow,renderable,unlit);
}

#include "scene_generator.h"
#include "scene_model.h"

#define SURFACE_DEFAULT_SEGMENTS 24
#define SURFACE_MAX_SEGMENTS 512

/* <surface>: a parametric sheet, a grid of segments="nu nv" quads over u, v in 0..1. Its points are either
   x, y, z expressions in u and v (cm, the reel expression language; {let} substitutions work as anywhere), or
   points="x y z ..." listing the (nu+1)*(nv+1) grid points row by row, u fastest. The front is the side du x dv
   faces. smooth (default 1) and twoSided as on <mesh>; closed="u", "v" or "uv" shares normals across that seam
   while each side keeps its own u, v, so a uv gradient stays continuous. Vertices carry u, v for <gradient type="uv">. */
static void parse_surface(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	int su=SURFACE_DEFAULT_SEGMENTS,sv=-1;
	if(sscanf(xml_attr(n,"segments","24"),"%d %d",&su,&sv)<2) sv=su;
	const char *closed=xml_attr(n,"closed",""),*pts=xml_attr(n,"points",NULL);
	const char *ex[3]={xml_attr(n,"x",NULL),xml_attr(n,"y",NULL),xml_attr(n,"z",NULL)};
	int smooth=xml_attr_i(n,"smooth",1),both=xml_attr_i(n,"twoSided",0),cu=strchr(closed,'u')!=NULL,cv=strchr(closed,'v')!=NULL;
	const char *file=node_file(s,n);
	if(su<1||sv<1||su>SURFACE_MAX_SEGMENTS||sv>SURFACE_MAX_SEGMENTS){ scene_issue(s,SCENE_ISSUE_ERROR,"surface",file,n->line,"<surface segments=\"%d %d\">: each count lies in 1..%d",su,sv,SURFACE_MAX_SEGMENTS); return; }
	if(closed[strspn(closed,"uv")]){ scene_issue(s,SCENE_ISSUE_ERROR,"surface",file,n->line,"<surface closed=\"%s\">: closed is u, v or uv",closed); return; }
	int haveExpr=ex[0]||ex[1]||ex[2];
	if(!pts==!haveExpr || (haveExpr && !(ex[0]&&ex[1]&&ex[2]))){ scene_issue(s,SCENE_ISSUE_ERROR,"surface",file,n->line,"<surface> needs either points or all of x, y and z"); return; }
	int cols=su+1,nv=cols*(sv+1),ok=1;
	vec3 *p=malloc(sizeof(vec3)*(size_t)nv); float *uv=malloc(sizeof(float)*2*(size_t)nv); int *seam=malloc(sizeof(int)*(size_t)nv);
	for(int j=0;j<=sv;j++) for(int i=0;i<=su;i++){ int k=j*cols+i; uv[2*k]=(float)i/su; uv[2*k+1]=(float)j/sv; }
	if(pts){
		int got=0; const char *t=pts;
		for(char *e;;t=e){ float x=strtof(t,&e); if(e==t) break; if(got<nv*3) (&p[got/3].x)[got%3]=x*0.01f; got++; }
		if(got!=nv*3){ scene_issue(s,SCENE_ISSUE_ERROR,"surface",file,n->line,"<surface segments=\"%d %d\"> needs %d points (%d numbers), not %d numbers",su,sv,nv,nv*3,got); ok=0; }
	} else {
		static char names[2][REEL_NAME]={"u","v"}; float uvv[2]={0,0};
		reel_t *r=calloc(1,sizeof(reel_t)); r->scene_scope=true; r->let_names=names; r->lets=uvv; r->nlets=2;
		reel_expr_t e[3]; memset(e,0,sizeof(e));
		for(int a=0;a<3 && ok;a++) if(!reel_expr_compile(r,ex[a],&e[a])){ scene_issue(s,SCENE_ISSUE_ERROR,"surface",file,n->line,"<surface %c=\"%s\">: %s","xyz"[a],ex[a],r->error); ok=0; }
		for(int k=0;k<nv && ok;k++){
			uvv[0]=uv[2*k]; uvv[1]=uv[2*k+1];
			float c[3]; for(int a=0;a<3;a++) c[a]=reel_expr_eval(&e[a],r);
			if(!isfinite(c[0])||!isfinite(c[1])||!isfinite(c[2])){ scene_issue(s,SCENE_ISSUE_ERROR,"surface",file,n->line,"<surface> is not finite at u=%g v=%g",uvv[0],uvv[1]); ok=0; }
			p[k]=v3(c[0]*0.01f,c[1]*0.01f,c[2]*0.01f);
		}
		for(int a=0;a<3;a++) reel_expr_free(&e[a]);
		free(r);
	}
	for(int k=0;k<nv;k++) seam[k]=k;
	if(cu) for(int j=0;j<=sv;j++) seam[j*cols+su]=j*cols;
	if(cv) for(int i=0;i<=su;i++) seam[sv*cols+i]=seam[i];
	Tri *ft=malloc(sizeof(Tri)*2*(size_t)su*(size_t)sv); int nft=0;
	for(int j=0;j<sv;j++) for(int i=0;i<su;i++){
		int a=j*cols+i;
		ft[nft++]=(Tri){a,a+1,a+cols+1}; ft[nft++]=(Tri){a,a+cols+1,a+cols};
	}
	Mesh m=ok?mesh_from_triangles(p,uv,seam,nv,ft,nft,smooth,both):(Mesh){0};
	free(p); free(uv); free(seam); free(ft);
	if(!ok){ mesh_free(&m); return; }
	apply_modifiers(s,&m,n);
	scene_add_obj(s,m,M,R,color,shin,castsShadow,renderable,unlit);
}

static void parse_loft(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	const char *ps=xml_attr(n,"pathShape",NULL);
	const char *cs=xml_attr(n,"crossShape",NULL);
	Shape2D *pathS=find_shape(s,ps), *crossS=find_shape(s,cs);
	if(!pathS||!crossS){
		scene_issue(s,SCENE_ISSUE_ERROR,"shape",node_file(s,n),n->line,"<loft> uses undefined shape '%s'",!pathS?(ps?ps:""):(cs?cs:""));
		return;
	}
	int lclosed=xml_attr_i(n,"closed",0);
	int nstations=xml_attr_i(n,"segments",pathS->npts);
	if(nstations<2) nstations=2;
	LoftPath lp={0};
	for(int i=0;i<nstations;i++){
		float u=(float)i/(float)nstations;
		int idx=(int)(u*pathS->npts);
		if(idx>=pathS->npts) idx=pathS->npts-1;
		vec3 p=v3(pathS->pts[idx].x,0,pathS->pts[idx].y);
		DA_PUSH(lp.pts,lp.npts,lp.cpts,p);
	}
	/* The cross-section is swept closed; a private copy keeps the shared shape's own normals intact. */
	Shape2D cross={0};
	cross.pts=malloc(sizeof(vec3)*(size_t)crossS->npts);
	memcpy(cross.pts,crossS->pts,sizeof(vec3)*(size_t)crossS->npts);
	cross.npts=cross.cpts=crossS->npts; cross.closed=1;
	shape2d_compute_normals(&cross);
	Mesh mesh=gen_loft(&lp,&cross,lclosed);
	apply_modifiers(s,&mesh,n);
	scene_add_obj(s,mesh,M,R,color,shin,castsShadow,renderable,unlit);
	shape2d_free(&cross);
	free(lp.pts);
}

/* ---------------------------------------------------- Overlay lines ------- */

static void scene_add_overlay_line(Scene *s, vec3 start, vec3 end, vec3 color, int category, const char *camera){
	OverlayLine ol={start,end,color,category,{0}};
	if(camera) strncpy(ol.camera,camera,31);
	DA_PUSH(s->overlayLines,s->noverlayLines,s->coverlayLines,ol);
}

static void add_circle_lines(Scene *s, vec3 center, float radius, vec3 normal, vec3 color, int n, int category, const char *camera){
	vec3 u,v;
	if(fabsf(normal.x)>0.001f||fabsf(normal.z)>0.001f)
		u=vnorm(v3(-normal.z,0,normal.x));
	else
		u=vnorm(v3(1,0,0));
	v=vnorm(vcross(normal,u));
	vec3 prev=vadd(center,vscale(u,radius));
	for(int i=1;i<=n;i++){
		float angle=2.0f*M_PIf*(float)i/(float)n;
		vec3 next=vadd(center,vadd(vscale(u,radius*cosf(angle)),vscale(v,radius*sinf(angle))));
		scene_add_overlay_line(s,prev,next,color,category,camera);
		prev=next;
	}
}

static void add_character_circle(Scene *s, mat4 M, vec3 center, float radius, vec3 color, const char *camera){
	vec3 prev=mat4_xform_point(M,vadd(center,v3(radius,0,0)));
	for(int i=1;i<=16;i++){
		float angle=2.0f*M_PIf*(float)i/16.0f;
		vec3 next=mat4_xform_point(M,vadd(center,v3(radius*cosf(angle),0,radius*sinf(angle))));
		scene_add_overlay_line(s,prev,next,color,0,camera);
		prev=next;
	}
}

static void add_character_dummy(Scene *s, mat4 M, CharDef *cd, vec3 color, const char *camera, const char *pose, int hasTarget, vec3 target){
	float h=cd->height, r=cd->radius;
	float yHead=cd->top*h;
	float yNeck=cd->neck*h;
	float yPelvis=cd->pelvis*h;
	float yFeet=cd->feet*h;
	float lean=0.0f;
	if(!strcmp(pose,"crouch")){
		yHead*=0.68f; yNeck*=0.66f; yPelvis*=0.72f; lean=h*0.12f;
	} else if(!strcmp(pose,"inspect")) lean=h*0.10f;
	float shoulderW=r*1.8f;
	float hipW=r*1.3f;
	vec3 head=mat4_xform_point(M,v3(0,yHead,lean));
	vec3 neck=mat4_xform_point(M,v3(0,yNeck,lean));
	vec3 pelvis=mat4_xform_point(M,v3(0,yPelvis,0));
	vec3 feet=mat4_xform_point(M,v3(0,yFeet,0));
	vec3 shoulderL=mat4_xform_point(M,v3(-shoulderW,yNeck,lean));
	vec3 shoulderR=mat4_xform_point(M,v3(shoulderW,yNeck,lean));
	vec3 hipL=mat4_xform_point(M,v3(-hipW,yPelvis,0));
	vec3 hipR=mat4_xform_point(M,v3(hipW,yPelvis,0));
	vec3 footL=mat4_xform_point(M,v3(-hipW,yFeet,!strcmp(pose,"walk")?h*0.12f:0));
	vec3 footR=mat4_xform_point(M,v3(hipW,yFeet,!strcmp(pose,"climb")?h*0.12f:(!strcmp(pose,"walk")?-h*0.12f:0)));
	vec3 handL=mat4_xform_point(M,v3(-shoulderW-r*0.7f,yPelvis+h*0.08f,lean+h*0.02f));
	vec3 handR=mat4_xform_point(M,v3(shoulderW+r*0.7f,yPelvis+h*0.08f,lean+h*0.02f));
	if(hasTarget){
		vec3 dirL=vnorm(vsub(target,shoulderL));
		vec3 dirR=vnorm(vsub(target,shoulderR));
		if(!strcmp(pose,"reach") || !strcmp(pose,"inspect")) handR=vadd(shoulderR,vscale(dirR,h*0.42f));
		else if(!strcmp(pose,"work") || !strcmp(pose,"climb")){
			handL=vadd(shoulderL,vscale(dirL,h*0.38f));
			handR=vadd(shoulderR,vscale(dirR,h*0.38f));
		}
		if(!strcmp(pose,"look")) scene_add_overlay_line(s,head,vadd(head,vscale(vnorm(vsub(target,head)),h*0.18f)),color,0,camera);
	}
	vec3 elbowL=lerp(shoulderL,handL,0.52f);
	vec3 elbowR=lerp(shoulderR,handR,0.52f);
	scene_add_overlay_line(s,feet,head,color,0,camera);
	scene_add_overlay_line(s,shoulderL,shoulderR,color,0,camera);
	scene_add_overlay_line(s,hipL,hipR,color,0,camera);
	scene_add_overlay_line(s,shoulderL,hipL,color,0,camera);
	scene_add_overlay_line(s,shoulderR,hipR,color,0,camera);
	scene_add_overlay_line(s,neck,pelvis,color,0,camera);
	scene_add_overlay_line(s,shoulderL,elbowL,color,0,camera);
	scene_add_overlay_line(s,elbowL,handL,color,0,camera);
	scene_add_overlay_line(s,shoulderR,elbowR,color,0,camera);
	scene_add_overlay_line(s,elbowR,handR,color,0,camera);
	scene_add_overlay_line(s,hipL,footL,color,0,camera);
	scene_add_overlay_line(s,hipR,footR,color,0,camera);
	add_character_circle(s,M,v3(0,yHead,lean),r,color,camera);
	add_character_circle(s,M,v3(0,yNeck,lean),r*0.55f,color,camera);
	add_character_circle(s,M,v3(0,yPelvis,0),r*0.85f,color,camera);
	add_character_circle(s,M,v3(0,yFeet,0),r*0.65f,color,camera);
}

static void add_lamp_dummy(Scene *s, vec3 pos, float radius, vec3 color, int category, const char *camera){
	add_circle_lines(s,pos,radius,v3(1,0,0),color,16,category,camera);
	add_circle_lines(s,pos,radius,v3(0,1,0),color,16,category,camera);
	add_circle_lines(s,pos,radius,v3(0,0,1),color,16,category,camera);
}

static void add_camera_dummy(Scene *s, vec3 pos, vec3 look, float fov, float aspect, vec3 color, int category, const char *camera){
	vec3 forward=vnorm(vsub(look,pos));
	vec3 worldUp=v3(0,1,0);
	vec3 right=vnorm(vcross(forward,worldUp));
	vec3 up=vnorm(vcross(right,forward));
	float dist=0.3f;
	float hh=dist*tanf(fov*M_PIf/360.0f);
	float hw=hh*aspect;
	vec3 center=vadd(pos,vscale(forward,dist));
	vec3 tl=vadd(center,vadd(vscale(up,hh),vscale(right,-hw)));
	vec3 tr=vadd(center,vadd(vscale(up,hh),vscale(right,hw)));
	vec3 bl=vadd(center,vadd(vscale(up,-hh),vscale(right,-hw)));
	vec3 br=vadd(center,vadd(vscale(up,-hh),vscale(right,hw)));
	scene_add_overlay_line(s,pos,tl,color,category,camera); scene_add_overlay_line(s,pos,tr,color,category,camera);
	scene_add_overlay_line(s,pos,bl,color,category,camera); scene_add_overlay_line(s,pos,br,color,category,camera);
	scene_add_overlay_line(s,tl,tr,color,category,camera); scene_add_overlay_line(s,tr,br,color,category,camera);
	scene_add_overlay_line(s,br,bl,color,category,camera); scene_add_overlay_line(s,bl,tl,color,category,camera);
}

void scene_rebuild_camera_gizmos(Scene *s, float aspect){
	int w=0;
	for(int i=0;i<s->noverlayLines;i++){
		if(s->overlayLines[i].category!=2) s->overlayLines[w++]=s->overlayLines[i];
	}
	s->noverlayLines=w;
	for(int ci=0;ci<s->ncameras;ci++){
		Camera *c=&s->cameras[ci];
		add_camera_dummy(s,c->pos,c->look,c->fov,aspect,v3(0.2f,0.8f,0.2f),2,NULL);
	}
}

/* ---------------------------------------------------- Shape parsers ------- */

static void parse_nodes(Scene *s, XmlNode *parent, mat4 parentM, mat4 parentR);
static void read_gradient(Scene *s, XmlNode *n, gradient_t *g);
static int read_maps(Scene *s, XmlNode *n, map_t *out);

typedef void (*shape_parser_fn)(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit);

static void parse_box(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	vec3 sz=cvt3ds_sz(s,xml_attr_v3_cm(n,"size",v3(1,1,1)));
	float insetX=0.0f, insetY=0.0f;
	xml_attr_2f(n,"inset",0.0f,0.0f,&insetX,&insetY);
	Mesh mesh=(insetX>0.0f || insetY>0.0f) ? gen_box_inset(sz.x,sz.y,sz.z,insetX,insetY)
		: gen_box(sz.x,sz.y,sz.z);
	/* Measure the three edges after inherited scale, before modifiers. */
	if(insetX<=0 && insetY<=0){
		vec3 size=v3(vlen(mat4_xform_dir(M,v3(sz.x,0,0))),
		             vlen(mat4_xform_dir(M,v3(0,sz.y,0))),
		             vlen(mat4_xform_dir(M,v3(0,0,sz.z))));
		if(vlen(vsub(size,sz))>SURFACE_EPSILON) mesh_box_uv(&mesh,size);
	}
	apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

static int screen_texture_index(Scene *s,const char *image){
	char path[1024];
	int length=snprintf(path,sizeof(path),"%s%s%s",image[0]=='/'?"":s->assetRoot,
		image[0]=='/'||!s->assetRoot[0]?"":"/",image);
	if(length<0 || (size_t)length>=sizeof(path)){
		fprintf(stderr,"[scener] screen image path too long: %s\n",image); s->assetError=1; return -1;
	}
	for(int i=0;i<s->nscreenTextures;i++) if(!s->screenTextures[i].feed && !s->screenTextures[i].label && !strcmp(s->screenTextures[i].path,path)) return i;
	ScreenTexture texture={0};
	snprintf(texture.path,sizeof(texture.path),"%s",path);
	texture.pixels=load_image(path,&texture.width,&texture.height);
	if(!texture.pixels){
		fprintf(stderr,"[scener] cannot load screen image: %s\n",path); s->assetError=1; return -1;
	}
	DA_PUSH(s->screenTextures,s->nscreenTextures,s->cscreenTextures,texture);
	return s->nscreenTextures-1;
}

static int load_scene_impl(const char *path,Scene *s,int isScreenFeed);

static int screen_feed_index(Scene *s,XmlNode *n,const char *src,const char *camera,
	const char *resolution,const char *fixedTime){
	const char *file=node_file(s,n),*slash=strrchr(file,'/');
	ScreenTexture t={.width=SCREEN_FEED_DEFAULT_WIDTH,.height=SCREEN_FEED_DEFAULT_HEIGHT};
	int len=src[0]=='/' || !slash ? snprintf(t.path,sizeof(t.path),"%s",src)
		: snprintf(t.path,sizeof(t.path),"%.*s/%s",(int)(slash-file),file,src);
	int valid=src[0] && len>=0 && len<(int)sizeof(t.path) && camera && *camera && strlen(camera)<sizeof(t.camera);
	if(resolution){
		char *end,*tail;
		long width=strtol(resolution,&end,10), height=strtol(end,&tail,10);
		valid=valid && end!=resolution && isspace((unsigned char)*end) && tail!=end
			&& width>0 && width<=SCREEN_FEED_MAX_SIZE && height>0 && height<=SCREEN_FEED_MAX_SIZE;
		while(isspace((unsigned char)*tail)) tail++;
		valid=valid && !*tail;
		if(valid){ t.width=(int)width; t.height=(int)height; }
	}
	if(fixedTime){
		char *end;
		t.feedTime=strtof(fixedTime,&end);
		valid=valid && end!=fixedTime && isfinite(t.feedTime) && t.feedTime>=0;
		while(isspace((unsigned char)*end)) end++;
		valid=valid && !*end;
		t.fixedTime=1;
	}
	if(s->isScreenFeed){
		scene_issue(s,SCENE_ISSUE_ERROR,"screen",file,n->line,"scene-backed screens cannot be nested");
		s->assetError=1; return -1;
	}
	if(!valid){
		scene_issue(s,SCENE_ISSUE_ERROR,"screen",file,n->line,
			"<screen scene> needs a scene path, named camera, resolution in 1..%d, and optional nonnegative sceneTime",SCREEN_FEED_MAX_SIZE);
		s->assetError=1; return -1;
	}
	snprintf(t.camera,sizeof(t.camera),"%s",camera);
	for(int i=0;i<s->nscreenTextures;i++){
		ScreenTexture *e=&s->screenTextures[i];
		if(e->feed && e->width==t.width && e->height==t.height && e->fixedTime==t.fixedTime &&
			e->feedTime==t.feedTime && !strcmp(e->path,t.path) && !strcmp(e->camera,t.camera)) return i;
	}
	t.feed=calloc(1,sizeof(*t.feed));
	if(!t.feed || !load_scene_impl(t.path,t.feed,1)){
		scene_issue(s,SCENE_ISSUE_ERROR,"screen",file,n->line,"cannot load screen scene: %s",t.path);
		free(t.feed); s->assetError=1; return -1;
	}
	int found=0;
	for(int i=0;i<t.feed->ncameras;i++) if(!strcmp(camera,t.feed->cameras[i].name)){ found=1; break; }
	if(!found){
		scene_issue(s,SCENE_ISSUE_ERROR,"screen",file,n->line,"camera '%s' not found in screen scene %s",camera,t.path);
		scene_free(t.feed); free(t.feed); s->assetError=1; return -1;
	}
	scene_select_camera(t.feed,camera);
	DA_PUSH(s->screenTextures,s->nscreenTextures,s->cscreenTextures,t);
	return s->nscreenTextures-1;
}

typedef enum { PROFILE_RECT, PROFILE_CIRCLE, PROFILE_ELLIPSE, PROFILE_STAR } profile_kind_t;

#define SHAPE_FILLET_DEFAULT_SEGMENTS 6

/* A <shape> with <extrude> renders through a 2D modifier stack, applied in document order: the
   points are a line (closed="0") or a perimeter; <fillet> rounds the current outline's corners
   (only the inner bends of a line); <extrude> pushes it along local Z, turning a line into a face
   and a perimeter into a solid; <shell> gives a face its thickness, growing to the left of the
   line's direction (a negative amount grows to the right; before <extrude> it turns a line into a
   flat outline, so line, shell, fillet, extrude, bevel builds a rounded slab); <bevel> rounds the solid's two rims.
   Everything after the bevel is an ordinary mesh modifier. */
static void parse_shape_node(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	xml_attr(n,"id",NULL);
	if(!shape_extrudes(n)) return;
	const char *file=node_file(s,n);
	Shape2D cur=shape_points(n);
	float depth=0,bevel=0; int bevel_segments=4,extruded=0,stage=0,last=-1,ok=cur.npts>=2;
	for(int i=0;i<n->nkids&&ok;i++){
		XmlNode *c=n->kids[i];
		const char *tag=c->tag;
		if(!strcmp(tag,"v")) continue;
		if(stage>=3){ last=i; continue; }
		if(!strcmp(tag,"fillet")){
			Shape2D next=shape2d_fillet(&cur,xml_attr_f_cm(c,"radius",0),xml_attr_i(c,"segments",SHAPE_FILLET_DEFAULT_SEGMENTS));
			shape2d_free(&cur); cur=next; ok=cur.npts>0;
		} else if(!strcmp(tag,"extrude")){
			if(extruded||strcmp(xml_attr(c,"axis","z"),"z")){ ok=0; break; }
			depth=xml_attr_f_cm(c,"amount",0); extruded=1; stage=1;
		} else if(!strcmp(tag,"shell")){
			float amount=xml_attr_f_cm(c,"amount",0);
			if(cur.closed||fabsf(amount)<=0){
				scene_issue(s,SCENE_ISSUE_ERROR,"shape",file,c->line,"<shell> in <shape> thickens an open line into an outline; it needs a line (not a closed outline) and a non-zero amount");
				ok=0; break;
			}
			Shape2D next=shape2d_stroke(&cur,amount>0?amount:0,amount<0?-amount:0);
			shape2d_free(&cur); cur=next; ok=cur.npts>0; stage=2;
		} else if(!strcmp(tag,"bevel")){
			if(!extruded){ ok=0; break; }
			bevel=xml_attr_f_cm(c,"amount",0); bevel_segments=xml_attr_i(c,"bevelSegments",4); stage=3;
		} else { stage=3; last=i; }
	}
	if(ok&&!cur.closed){
		scene_issue(s,SCENE_ISSUE_ERROR,"shape",file,n->line,"<shape> line needs <shell> (before or after <extrude>) to become a solid");
		ok=0;
	}
	Shape2D outline=ok?shape2d_outline(&cur):(Shape2D){0};
	shape2d_free(&cur);
	Mesh mesh=outline.npts?gen_profile_extrusion_beveled(&outline,depth,bevel,bevel_segments):(Mesh){0};
	shape2d_free(&outline);
	if(!mesh.ntris){
		if(ok) scene_issue(s,SCENE_ISSUE_ERROR,"shape",file,n->line,"<shape> modifiers give no valid solid: check the extrusion depth, fillet radius and bevel");
		else fprintf(stderr,"[scener] shape: expected <v> points, one <extrude axis=\"z\">, then optional <fillet>, <shell> and <bevel>\n");
		return;
	}
	for(int i=0;i<=last;i++){
		XmlNode *c=n->kids[i];
		if(!strcmp(c->tag,"v")||!strcmp(c->tag,"fillet")||!strcmp(c->tag,"extrude")||!strcmp(c->tag,"shell")||!strcmp(c->tag,"bevel")) continue;
		for(int j=0;j<(int)(sizeof(modifier_parsers)/sizeof(modifier_parsers[0]));j++)
			if(!strcmp(c->tag,modifier_parsers[j].tag)){ modifier_parsers[j].parse(s,&mesh,c); break; }
	}
	scene_add_obj(s,mesh,M,R,color,shin,castsShadow,renderable,unlit);
}

static void parse_profile_primitive(Scene *s,XmlNode *n,mat4 M,mat4 R,vec3 color,float shin,int castsShadow,int renderable,int unlit,profile_kind_t kind){
	Shape2D profile={0};
	vec3 size=xml_attr_v3_cm(n,"size",v3(0.01f,0.01f,0));
	switch(kind){
	case PROFILE_RECT:         profile=shape2d_rect(size.x,size.y); break;
	case PROFILE_CIRCLE:       profile=shape2d_ellipse(xml_attr_f_cm(n,"radius",0.005f),xml_attr_f_cm(n,"radius",0.005f),xml_attr_i(n,"segments",32)); break;
	case PROFILE_ELLIPSE:      profile=shape2d_ellipse(size.x*0.5f,size.y*0.5f,xml_attr_i(n,"segments",48)); break;
	case PROFILE_STAR:         profile=shape2d_star(xml_attr_f_cm(n,"outerRadius",0.005f),xml_attr_f_cm(n,"innerRadius",0.0025f),xml_attr_i(n,"points",5)); break;
	}
	XmlNode *extrude=NULL,*bevel=NULL;
	int stage=0,invalid=0;
	for(int i=0;i<n->nkids;i++){
		XmlNode *child=n->kids[i];
		if(!strcmp(child->tag,"fillet")){
			if(extrude||stage) invalid=1;
			else {
				Shape2D next=shape2d_fillet(&profile,xml_attr_f_cm(child,"radius",0),xml_attr_i(child,"segments",SHAPE_FILLET_DEFAULT_SEGMENTS));
				shape2d_free(&profile); profile=next;
			}
		} else if(!strcmp(child->tag,"extrude")){
			if(extrude||stage) invalid=1;
			extrude=child; stage=1;
		} else if(!strcmp(child->tag,"bevel")){
			if(!extrude||bevel||stage>1) invalid=1;
			bevel=child; stage=2;
		} else stage=3;
	}
	const char *axis=extrude?xml_attr(extrude,"axis","z"):"z";
	float depth=extrude?xml_attr_f_cm(extrude,"amount",0):0;
	float amount=bevel?xml_attr_f_cm(bevel,"amount",0):0;
	if(!profile.npts||!extrude||invalid||strcmp(axis,"z")){
		fprintf(stderr,"[scener] %s: expected a valid 2D outline, optional <fillet>s, one <extrude axis=\"z\"> and an optional <bevel>\n",n->tag);
		shape2d_free(&profile); return;
	}
	Mesh mesh=gen_profile_extrusion_beveled(&profile,depth,amount,bevel?xml_attr_i(bevel,"bevelSegments",4):1);
	shape2d_free(&profile);
	if(!mesh.ntris){ fprintf(stderr,"[scener] %s: invalid extrusion or bevel\n",n->tag); return; }
	apply_profile_modifiers(s,&mesh,n);
	scene_add_obj(s,mesh,M,R,color,shin,castsShadow,renderable,unlit);
}

#define PROFILE_PARSER(name,kind) \
static void parse_##name(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){ \
	(void)parentM; (void)pos; (void)rot; parse_profile_primitive(s,n,M,R,color,shin,castsShadow,renderable,unlit,kind); \
}
PROFILE_PARSER(rect,PROFILE_RECT)
PROFILE_PARSER(circle,PROFILE_CIRCLE)
PROFILE_PARSER(ellipse,PROFILE_ELLIPSE)
PROFILE_PARSER(star,PROFILE_STAR)
#undef PROFILE_PARSER

static void parse_screen(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot; (void)castsShadow; (void)unlit;
	if(!xml_attr(n,"material",NULL) && !xml_attr(n,"color",NULL)) color=v3(1,1,1);
	vec3 size=xml_attr_v3_cm(n,"size",v3(0.01f,0.01f,0.0004f));
	Mesh mesh=gen_rounded_box(size.x,size.y,size.z,xml_attr_f_cm(n,"radius",0),xml_attr_i(n,"segments",8));
	if(!mesh.ntris){ fprintf(stderr,"[scener] screen: invalid size or radius\n"); return; }
	apply_modifiers(s,&mesh,n);
	const char *own=xml_attr(n,"image",NULL),*image=s->activeScreenImage?s->activeScreenImage:own;
	const char *src=xml_attr(n,"scene",NULL),*camera=xml_attr(n,"camera",NULL);
	const char *resolution=xml_attr(n,"resolution",NULL),*when=xml_attr(n,"sceneTime",NULL);
	if((src && own) || (!src && (camera || resolution || when))){
		scene_issue(s,SCENE_ISSUE_ERROR,"screen",node_file(s,n),n->line,
			"<screen> chooses either image or scene; camera, resolution and sceneTime belong to scene");
		mesh_free(&mesh); s->assetError=1; return;
	}
	int old=s->activeScreenTexture;
	s->activeScreenTexture=image&&image[0]?screen_texture_index(s,image):
		(src?screen_feed_index(s,n,src,camera,resolution,when):-1);
	scene_add_obj(s,mesh,M,R,color,shin,xml_attr_i(n,"castShadow",0),renderable,xml_attr_i(n,"unlit",1));
	s->activeScreenTexture=old;
}

#include "scene_text_decal.h"

/* <decal>: an image laid flat on whatever lies under it, a size.x by size.y quad facing +Z drawn after lighting.
   mode="multiply" (default) darkens the lit surface by the image's colour where its alpha is, so stains, grime and
   cracks keep the scene's light and shadow; mode="over" lays the colour over it, for dust and pale scuffs. */
static void parse_decal(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot; (void)castsShadow; (void)unlit;
	if(!xml_attr(n,"material",NULL) && !xml_attr(n,"color",NULL)) color=v3(1,1,1);
	vec3 size=xml_attr_v3_cm(n,"size",v3(1,1,0));
	const char *image=xml_attr(n,"image",NULL),*text=xml_attr(n,"text",NULL);
	const char *mode=xml_attr(n,"mode",text?"over":"multiply");
	if(!isfinite(size.x) || !isfinite(size.y) || size.x<=0 || size.y<=0){
		scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal> size must be finite and positive");
		s->assetError=1; return;
	}
	if((!image && !text) || (image && (text || !*image || n->nkids))){
		scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal> chooses either image or text; variants belong to text");
		s->assetError=1; return;
	}
	if(strcmp(mode,"multiply") && strcmp(mode,"over")){
		scene_issue(s,SCENE_ISSUE_ERROR,"decal",node_file(s,n),n->line,"<decal> unknown mode '%s'",mode);
		s->assetError=1; return;
	}
	int texture=text?scene_decal_text_source(s,n,size,text):screen_texture_index(s,image);
	if(texture<0){ s->assetError=1; return; }

	Mesh mesh={0};
	float x=size.x*0.5f,y=size.y*0.5f;
	vec3 up=v3(0,0,1);
	int a=mesh_add_vert(&mesh,v3(-x,-y,0),up),b=mesh_add_vert(&mesh,v3(x,-y,0),up),
	    c=mesh_add_vert(&mesh,v3(x,y,0),up),d=mesh_add_vert(&mesh,v3(-x,y,0),up);
	mesh.verts[a].u=0; mesh.verts[a].v=1; mesh.verts[b].u=1; mesh.verts[b].v=1;
	mesh.verts[c].u=1; mesh.verts[c].v=0; mesh.verts[d].u=0; mesh.verts[d].v=0;
	mesh_add_tri(&mesh,a,b,c); mesh_add_tri(&mesh,a,c,d);
	mesh.twoSided=1;
	int sanity=s->sanityIgnoreActive; s->sanityIgnoreActive=1;
	scene_add_obj(s,mesh,M,R,color,shin,0,renderable,1);
	s->sanityIgnoreActive=sanity;
	SceneObj *o=&s->objs[s->nobjs-1];
	o->decal=texture+1; o->decalMode=!strcmp(mode,"over")?DECAL_OVER:DECAL_MULTIPLY;
	o->decalOpacity=xml_attr_f(n,"opacity",1);
}

static void parse_sphere(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	float r=xml_attr_f_cm(n,"radius",0.5f);
	Mesh mesh=gen_sphere(r,xml_attr_i(n,"rings",16),xml_attr_i(n,"slices",24)); apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

static void parse_cylinder(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	float r=xml_attr_f_cm(n,"radius",0.5f), h=xml_attr_f_cm(n,"height",1.0f);
	float wall=xml_attr_f_cm(n,"tube",0.0f);
	Mesh mesh=wall>0.0f ? gen_cylinder_tube(r,h,wall,xml_attr_i(n,"sides",24))
		: gen_cylinder(r,h,xml_attr_i(n,"sides",24));
	apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

static void parse_prism(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	float r=xml_attr_f_cm(n,"radius",0.5f), h=xml_attr_f_cm(n,"height",1.0f);
	Mesh mesh=gen_prism(r,h,xml_attr_i(n,"sides",6)); apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

static void parse_cone(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	float rb=xml_attr_f_cm(n,"radius",0.5f), rt=xml_attr_f_cm(n,"radiusTop",0.0f), h=xml_attr_f_cm(n,"height",1.0f);
	int pyramid=!strcmp(n->tag,"pyramid");
	int sides = xml_attr_i(n,"sides", pyramid?4:24);
	Mesh mesh=gen_cone(rb,rt,h,sides,xml_attr_i(n,"smooth",!pyramid)); apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

static void parse_torus(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	float R_=xml_attr_f_cm(n,"majorRadius",0.5f), r_=xml_attr_f_cm(n,"minorRadius",0.15f);
	Mesh mesh=gen_torus(R_,r_,xml_attr_i(n,"majorSegments",24),xml_attr_i(n,"minorSegments",12)); apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

static void parse_arch(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	float w=xml_attr_f_cm(n,"width",1.0f), h=xml_attr_f_cm(n,"height",1.5f), d=xml_attr_f_cm(n,"depth",0.2f);
	float wall=xml_attr_f_cm(n,"tube",xml_attr_f_cm(n,"thickness",0.0f));
	float archInset=xml_attr_f_cm(n,"inset",0.0f);
	Mesh mesh=gen_arch(w,h,d,wall,xml_attr_i(n,"segments",16),archInset);
	apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

typedef struct {
	const char *name;
	window_outline_t outline;
	float width,height;
	int sill;
} window_preset_t;

static const window_preset_t door_presets[]={
	{ "rectangular", WINDOW_RECTANGLE, DOOR_DEFAULT_WIDTH, DOOR_DEFAULT_HEIGHT, 0 },
	{ "round-arch", WINDOW_ROUND_ARCH, DOOR_DEFAULT_WIDTH, DOOR_DEFAULT_HEIGHT, 0 },
	{ "gothic", WINDOW_POINTED_ARCH, DOOR_DEFAULT_WIDTH, DOOR_DEFAULT_HEIGHT, 0 }
};

static const window_preset_t window_presets[]={
	{ "round-arch", WINDOW_ROUND_ARCH, WINDOW_DEFAULT_WIDTH, WINDOW_DEFAULT_HEIGHT, 0 },
	{ "cottage", WINDOW_RECTANGLE, WINDOW_DEFAULT_WIDTH, WINDOW_COTTAGE_HEIGHT, 1 },
	{ "gothic", WINDOW_POINTED_ARCH, WINDOW_DEFAULT_WIDTH, WINDOW_GOTHIC_HEIGHT, 0 }
};

typedef struct {
	Shape2D outer,inner;
	float width,height,depth,frame,paneDepth,paneOffset,cutDepth,sillHeight,sillProjection,barWidth,barDepth;
	int pane,sill,cutWalls,barCols,barRows;
} window_spec_t;

static void window_spec_free(window_spec_t *w){
	shape2d_free(&w->outer); shape2d_free(&w->inner);
}

static int window_has_bars(const window_spec_t *w){ return w->barCols>1||w->barRows>1; }

/* Glazing bars: the inner profile less one hole per pane, so crossings and the rim along the frame never overlap. */
static Mesh window_bars_mesh(const window_spec_t *w){
	Shape2D sash=shape2d_inset(&w->inner,w->barWidth/2);
	if(!sash.npts) return (Mesh){0};
	vec3 lo=w->inner.pts[0],hi=lo;
	for(int i=1;i<w->inner.npts;i++){
		vec3 p=w->inner.pts[i];
		lo.x=fminf(lo.x,p.x); lo.y=fminf(lo.y,p.y); hi.x=fmaxf(hi.x,p.x); hi.y=fmaxf(hi.y,p.y);
	}
	float cellW=(hi.x-lo.x)/w->barCols,cellH=(hi.y-lo.y)/w->barRows;
	Shape2D *cells=NULL; int ncells=0,ccells=0;
	for(int row=0;row<w->barRows;row++) for(int col=0;col<w->barCols;col++){
		vec3 centre=v3(lo.x+cellW*(col+0.5f),lo.y+cellH*(row+0.5f),0);
		Shape2D moved={0}; moved.closed=1;
		for(int i=0;i<sash.npts;i++){ vec3 p=vsub(sash.pts[i],centre); DA_PUSH(moved.pts,moved.npts,moved.cpts,p); }
		Shape2D cell=shape2d_clip_rect(&moved,cellW-w->barWidth,cellH-w->barWidth);
		for(int i=0;i<cell.npts;i++) cell.pts[i]=vadd(cell.pts[i],centre);
		shape2d_free(&moved);
		if(cell.npts) DA_PUSH(cells,ncells,ccells,cell);
	}
	Mesh mesh=gen_profile_cutouts(&w->inner,cells,ncells,w->barDepth);
	for(int i=0;i<ncells;i++) shape2d_free(&cells[i]);
	free(cells); shape2d_free(&sash);
	return mesh;
}

static int window_spec(XmlNode *n,window_spec_t *w){
	memset(w,0,sizeof(*w));
	if(xml_attr(n,"attach",NULL)||n->nkids){
		fprintf(stderr,"[scener] %s: use group/prefab transforms; attach and child modifiers are unsupported\n",n->tag); return 0;
	}
	int door=!strcmp(n->tag,"door");
	const char *preset=xml_attr(n,"preset",door?"rectangular":"round-arch"),*style=xml_attr(n,"style","plain");
	const window_preset_t *p=NULL;
	const window_preset_t *presets=door?door_presets:window_presets;
	int count=door?sizeof(door_presets)/sizeof(door_presets[0]):sizeof(window_presets)/sizeof(window_presets[0]);
	for(int i=0;i<count;i++) if(!strcmp(preset,presets[i].name)) p=&presets[i];
	if(!p|| (strcmp(style,"plain")&&strcmp(style,"storybook"))){
		fprintf(stderr,"[scener] %s: unknown preset '%s' or style '%s'\n",n->tag,preset,style); return 0;
	}
	w->width=xml_attr_f_cm(n,"width",p->width); w->height=xml_attr_f_cm(n,"height",p->height);
	float size=fminf(w->width,w->height);
	w->frame=xml_attr_f_cm(n,"frameWidth",size*(!strcmp(style,"storybook")?WINDOW_STORYBOOK_FRAME_RATIO:WINDOW_FRAME_RATIO));
	w->depth=xml_attr_f_cm(n,"depth",w->frame*WINDOW_DEPTH_RATIO);
	w->paneDepth=door?WINDOW_PANE_DEPTH:xml_attr_f_cm(n,"paneDepth",WINDOW_PANE_DEPTH);
	w->paneOffset=door?0:xml_attr_f_cm(n,"paneOffset",0);
	w->cutDepth=xml_attr_f_cm(n,"cutDepth",w->depth);
	w->sillHeight=door?w->frame:xml_attr_f_cm(n,"sillHeight",w->frame);
	w->sillProjection=door?w->frame:xml_attr_f_cm(n,"sillProjection",w->frame);
	w->pane=door?0:xml_attr_i(n,"pane",1); w->sill=door?0:xml_attr_i(n,"sill",p->sill); w->cutWalls=xml_attr_i(n,"cutWalls",1);
	w->barCols=w->barRows=1;
	const char *bars=door?NULL:xml_attr(n,"bars",NULL);
	if(bars&&sscanf(bars,"%d %d",&w->barCols,&w->barRows)<2) w->barRows=w->barCols;
	w->barWidth=door?w->frame:xml_attr_f_cm(n,"barWidth",w->frame*WINDOW_BAR_WIDTH_RATIO);
	w->barDepth=door?w->depth:xml_attr_f_cm(n,"barDepth",w->depth*WINDOW_BAR_DEPTH_RATIO);
	int segments=xml_attr_i(n,"segments",WINDOW_DEFAULT_SEGMENTS);
	float positive[]={w->width,w->height,w->frame,w->depth,w->paneDepth,w->cutDepth,w->sillHeight,w->barWidth,w->barDepth};
	int valid=segments>=WINDOW_MIN_SEGMENTS&&segments<=WINDOW_MAX_SEGMENTS;
	valid&=w->barCols>=1&&w->barCols<=WINDOW_MAX_BAR_DIVISIONS&&w->barRows>=1&&w->barRows<=WINDOW_MAX_BAR_DIVISIONS;
	for(int i=0;i<(int)(sizeof(positive)/sizeof(positive[0]));i++) valid&=isfinite(positive[i])&&positive[i]>WINDOW_EPSILON;
	valid&=isfinite(w->paneOffset)&&isfinite(w->sillProjection)&&w->sillProjection>=0;
	valid&=!w->pane||(fabsf(w->paneOffset)+w->paneDepth/2<=w->depth/2);
	if(valid){
		w->outer=shape2d_window(p->outline,w->width,w->height,segments);
		w->inner=shape2d_inset(&w->outer,w->frame);
		valid=w->inner.npts>0;
	}
	if(valid&&window_has_bars(w)){
		/* Every pane keeps some glass: the bars are thinner than a cell and no deeper than the frame. */
		float cellW=(w->width-2*w->frame)/w->barCols,cellH=(w->height-2*w->frame)/w->barRows;
		valid=w->barWidth<fminf(cellW,cellH)-WINDOW_EPSILON&&w->barDepth<=w->depth+WINDOW_EPSILON;
	}
	if(!valid){
		fprintf(stderr,"[scener] %s: invalid dimensions, frame inset, pane placement, bars or segments for '%s'\n",n->tag,preset);
		window_spec_free(w); return 0;
	}
	return 1;
}

static void parse_window(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	window_spec_t w;
	if(!window_spec(n,&w)) return;
	Material *frame=find_material(s,xml_attr(n,"frameMaterial",xml_attr(n,"material","wood")));
	if(frame){ color=frame->color; shin=frame->shininess; }
	Mesh mesh=gen_profile_frame(&w.outer,&w.inner,w.depth);
	scene_add_obj(s,mesh,M,R,color,shin,castsShadow,renderable,unlit);
	if(w.sill){
		/* Seat the sill into the frame to avoid coplanar faces on the wall reveal. */
		mesh=gen_box(w.width+2*w.sillProjection,w.sillHeight,w.depth+w.sillProjection);
		mat4 sillM=mat4_mul(M,mat4_translate(v3(0,-w.height/2-w.sillHeight/2+WINDOW_JOIN_OVERLAP,w.sillProjection/2)));
		scene_add_obj(s,mesh,sillM,R,color,shin,castsShadow,renderable,unlit);
	}
	if(w.pane){
		Material *glass=find_material(s,xml_attr(n,"glassMaterial","glass"));
		mesh=gen_profile_extrusion(&w.inner,w.paneDepth);
		mat4 paneM=mat4_mul(M,mat4_translate(v3(0,0,w.paneOffset)));
		scene_add_obj(s,mesh,paneM,R,glass?glass->color:color,glass?glass->shininess:shin,0,renderable,unlit);
	}
	if(window_has_bars(&w)) scene_add_obj(s,window_bars_mesh(&w),M,R,color,shin,castsShadow,renderable,unlit);
	window_spec_free(&w);
}


typedef struct {
	window_spec_t frame;
	Shape2D leaf,pet,petOuter,windowOuter,windowInner;
	float leafDepth,gap,angle,hingeX,windowPaneDepth;
	int handle,windowPane;
} door_spec_t;

static void door_spec_free(door_spec_t *d){
	window_spec_free(&d->frame); shape2d_free(&d->leaf);
	shape2d_free(&d->pet); shape2d_free(&d->petOuter);
	shape2d_free(&d->windowOuter); shape2d_free(&d->windowInner);
}


static int door_profile_contains(const Shape2D *outer,const Shape2D *inner){
	if(!outer->npts||!inner->npts) return 0;
	for(int i=0;i<outer->npts;i++){
		vec3 a=outer->pts[i],b=outer->pts[(i+1)%outer->npts],e=vnorm(vsub(b,a));
		for(int j=0;j<inner->npts;j++)
			if(vdot(v3(-e.y,e.x,0),vsub(inner->pts[j],a))<-WINDOW_EPSILON) return 0;
	}
	return 1;
}

static int door_window_spec(XmlNode *n,door_spec_t *d){
	const char *kind=xml_attr(n,"window","none");
	if(!strcmp(kind,"none")) return 1;
	window_spec_t *w=&d->frame;
	if(!strcmp(kind,"matching")) kind=xml_attr(n,"preset","rectangular");
	int round=!strcmp(kind,"round");
	const window_preset_t *preset=NULL;
	for(int i=0;i<(int)(sizeof(door_presets)/sizeof(door_presets[0]));i++)
		if(!strcmp(kind,door_presets[i].name)) preset=&door_presets[i];
	if(!round&&!preset) return 0;
	float width=xml_attr_f_cm(n,"windowWidth",w->width*DOOR_WINDOW_WIDTH_RATIO);
	float height=xml_attr_f_cm(n,"windowHeight",round?width:w->height*DOOR_WINDOW_HEIGHT_RATIO);
	float frame=xml_attr_f_cm(n,"windowFrameWidth",w->frame/2);
	float center=xml_attr_f_cm(n,"windowCenter",w->height*DOOR_WINDOW_CENTER_RATIO);
	d->windowPane=xml_attr_i(n,"windowPane",1);
	d->windowPaneDepth=xml_attr_f_cm(n,"windowPaneDepth",fminf(WINDOW_PANE_DEPTH,d->leafDepth));
	float positive[]={width,height,frame,d->windowPaneDepth};
	for(int i=0;i<(int)(sizeof(positive)/sizeof(positive[0]));i++)
		if(!isfinite(positive[i])||positive[i]<=WINDOW_EPSILON) return 0;
	if(!isfinite(center)||d->windowPaneDepth>d->leafDepth||(round&&fabsf(height-width)>WINDOW_EPSILON)) return 0;
	int segments=xml_attr_i(n,"segments",WINDOW_DEFAULT_SEGMENTS);
	if(segments%2) segments++;
	if(round){
		d->windowOuter.closed=1;
		for(int i=0;i<segments;i++){
			float angle=2*M_PIf*i/segments;
			vec3 v=v3(width/2*cosf(angle),width/2*sinf(angle),0);
			DA_PUSH(d->windowOuter.pts,d->windowOuter.npts,d->windowOuter.cpts,v);
		}
	} else d->windowOuter=shape2d_window(preset->outline,width,height,segments);
	for(int i=0;i<d->windowOuter.npts;i++) d->windowOuter.pts[i].y+=center-w->height/2;
	d->windowInner=shape2d_inset(&d->windowOuter,frame);
	if(!d->windowInner.npts||!door_profile_contains(&d->leaf,&d->windowOuter)) return 0;
	float bottom=INFINITY,petTop=-INFINITY;
	for(int i=0;i<d->windowOuter.npts;i++) bottom=fminf(bottom,d->windowOuter.pts[i].y);
	for(int i=0;i<d->petOuter.npts;i++) petTop=fmaxf(petTop,d->petOuter.pts[i].y);
	return bottom>petTop+WINDOW_EPSILON;
}

static int door_spec(XmlNode *n,door_spec_t *d){
	memset(d,0,sizeof(*d));
	if(!window_spec(n,&d->frame)) return 0;
	window_spec_t *w=&d->frame;
	d->leafDepth=xml_attr_f_cm(n,"leafDepth",DOOR_LEAF_DEPTH);
	d->gap=xml_attr_f_cm(n,"clearance",DOOR_CLEARANCE);
	d->angle=xml_attr_f(n,"openAngle",0);
	d->handle=xml_attr_i(n,"handle",1);
	const char *hinge=xml_attr(n,"hinge","left");
	float pw=xml_attr_f_cm(n,"petWidth",0),ph=xml_attr_f_cm(n,"petHeight",0);
	float trim=xml_attr_f_cm(n,"petFrameWidth",w->frame/2);
	int valid=isfinite(d->leafDepth)&&d->leafDepth>WINDOW_EPSILON&&d->leafDepth<=w->depth;
	valid&=isfinite(d->gap)&&d->gap>=0&&isfinite(d->angle)&&fabsf(d->angle)<=DOOR_MAX_ANGLE;
	valid&=!strcmp(hinge,"left")||!strcmp(hinge,"right");
	valid&=isfinite(pw)&&isfinite(ph)&&isfinite(trim)&&pw>=0&&ph>=0&&trim>0;
	valid&=(pw==0&&ph==0)||(pw>0&&ph>pw/2);
	if(valid){
		/* Door jambs end at the floor; only the leaf has a bottom clearance. */
		for(int i=0;i<w->inner.npts;i++)
			if(w->inner.pts[i].y<=-w->height/2+w->frame+WINDOW_EPSILON) w->inner.pts[i].y=-w->height/2;
		d->leaf=shape2d_inset(&w->inner,d->gap);
		valid=d->leaf.npts>0;
		d->hingeX=(!strcmp(hinge,"left")?-1:1)*(w->width/2-w->frame);
		if(pw>0&&valid){
			int segments=xml_attr_i(n,"segments",WINDOW_DEFAULT_SEGMENTS);
			d->pet=shape2d_window(WINDOW_ROUND_ARCH,pw,ph,segments);
			d->petOuter=shape2d_window(WINDOW_ROUND_ARCH,pw+2*trim,ph+trim,segments);
			for(int i=0;i<d->pet.npts;i++) d->pet.pts[i].y+=-w->height/2+d->gap+ph/2;
			for(int i=0;i<d->petOuter.npts;i++) d->petOuter.pts[i].y+=-w->height/2+d->gap+(ph+trim)/2;
			valid=door_profile_contains(&d->leaf,&d->petOuter);
		}
	}
	if(valid) valid=door_window_spec(n,d);
	if(!valid){
		fprintf(stderr,"[scener] door: invalid leaf, hinge, angle, pet passage or window opening\n");
		door_spec_free(d); return 0;
	}
	return 1;
}

static void parse_door(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	door_spec_t d;
	if(!door_spec(n,&d)) return;
	window_spec_t *w=&d.frame;
	Material *frame=find_material(s,xml_attr(n,"frameMaterial",xml_attr(n,"material","wood")));
	Material *leaf=find_material(s,xml_attr(n,"leafMaterial",xml_attr(n,"material","wood")));
	Material *metal=find_material(s,xml_attr(n,"hardwareMaterial","metal"));
	scene_add_obj(s,gen_profile_frame(&w->outer,&w->inner,w->depth),M,R,frame?frame->color:color,frame?frame->shininess:shin,castsShadow,renderable,unlit);
	vec3 pivot=v3(d.hingeX,0,w->depth/2);
	mat4 swing=mat4_rot_xyz(v3(0,d.hingeX<0?-d.angle:d.angle,0));
	mat4 leafM=mat4_mul(M,mat4_mul(mat4_translate(pivot),mat4_mul(swing,mat4_translate(vscale(pivot,-1)))));
	mat4 leafR=mat4_mul(R,swing);
	leafM=mat4_mul(leafM,mat4_translate(v3(0,0,(w->depth-d.leafDepth)/2)));
	Shape2D holes[MAX_DOOR_OPENINGS]; int nholes=0;
	if(d.petOuter.npts) holes[nholes++]=d.petOuter;
	if(d.windowOuter.npts) holes[nholes++]=d.windowOuter;
	Mesh mesh=gen_profile_cutouts(&d.leaf,holes,nholes,d.leafDepth);
	scene_add_obj(s,mesh,leafM,leafR,leaf?leaf->color:color,leaf?leaf->shininess:shin,castsShadow,renderable,unlit);
	if(d.pet.npts){
		mesh=gen_profile_frame(&d.petOuter,&d.pet,d.leafDepth*2);
		scene_add_obj(s,mesh,leafM,leafR,metal?metal->color:color,metal?metal->shininess:shin,castsShadow,renderable,unlit);
	}
	if(d.windowOuter.npts){
		Material *trim=find_material(s,xml_attr(n,"windowFrameMaterial",xml_attr(n,"frameMaterial",xml_attr(n,"material","wood"))));
		mesh=gen_profile_frame(&d.windowOuter,&d.windowInner,d.leafDepth*2);
		scene_add_obj(s,mesh,leafM,leafR,trim?trim->color:color,trim?trim->shininess:shin,castsShadow,renderable,unlit);
		if(d.windowPane){
			Material *glass=find_material(s,xml_attr(n,"windowGlassMaterial","glass"));
			mesh=gen_profile_extrusion(&d.windowInner,d.windowPaneDepth);
			scene_add_obj(s,mesh,leafM,leafR,glass?glass->color:color,glass?glass->shininess:shin,0,renderable,unlit);
		}
	}
	if(d.handle){
		float radius=fminf(w->width,w->height)*DOOR_HANDLE_RADIUS_RATIO;
		float x=-d.hingeX*(1-2*DOOR_HANDLE_INSET_RATIO),y=w->height*(DOOR_HANDLE_HEIGHT_RATIO-1.0f/2);
		for(int side=-1;side<=1;side+=2){
			mat4 handleM=mat4_mul(leafM,mat4_translate(v3(x,y,side*(d.leafDepth/2+radius/2))));
			scene_add_obj(s,gen_sphere(radius,DOOR_HANDLE_SEGMENTS,DOOR_HANDLE_SEGMENTS),handleM,leafR,metal?metal->color:color,metal?metal->shininess:shin,castsShadow,renderable,unlit);
		}
	}
	door_spec_free(&d);
}

static void parse_capsule(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	float r=xml_attr_f_cm(n,"radius",0.5f), h=xml_attr_f_cm(n,"height",1.0f);
	Mesh mesh=gen_capsule(r,h,xml_attr_i(n,"rings",12),xml_attr_i(n,"slices",24));
	apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

static void parse_ellipsoid(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	vec3 radii=xml_attr_v3_cm(n,"radii",v3(BONE_DEFAULT_RADIUS,BONE_DEFAULT_RADIUS,BONE_DEFAULT_RADIUS));
	if(radii.x<=0 || radii.y<=0 || radii.z<=0){ fprintf(stderr,"[scener] ellipsoid: radii must be positive\n"); return; }
	Mesh mesh=gen_ellipsoid(v3(0,0,0),v3(1,0,0),v3(0,1,0),v3(0,0,1),radii,xml_attr_f(n,"taper",1.0f),
		xml_attr_i(n,"rings",BONE_DEFAULT_RINGS),xml_attr_i(n,"slices",BONE_DEFAULT_SLICES));
	apply_modifiers(s,&mesh,n);
	scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
}

static void parse_bone(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot;
	if(!xml_is_bone(n->parent) && xml_attr_i(n,"ground",1)){
		vec3 rest=bone_offset(n); rest.x=rest.y=0;
		bone_report_feet(n,rest,xml_attr(n,"name","?"));
	}
	BoneGeom g=bone_geom(n);
	if(bone_has_volume(n)){
		Mesh mesh=gen_ellipsoid(g.center,g.side,g.dir,g.other,v3(g.radiusSide,g.along,g.radiusOther),g.taper,
			xml_attr_i(n,"rings",BONE_DEFAULT_RINGS),xml_attr_i(n,"slices",BONE_DEFAULT_SLICES));
		scene_add_obj(s, mesh, M,R, color,shin,castsShadow,renderable,unlit);
	}
	parse_nodes(s, n, M, R);
}

static void parse_group(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot; (void)color; (void)shin; (void)castsShadow; (void)renderable; (void)unlit;
	float radius=xml_attr_f_cm(n,"wrapRadius",0.0f);
	float segment=fminf(fmaxf(xml_attr_f(n,"wrapSegment",GROUP_WRAP_SEGMENT),GROUP_WRAP_SEGMENT_MIN),GROUP_WRAP_SEGMENT_MAX);
	if(radius==0||!isfinite(radius)){ parse_nodes(s, n, M, R); return; }
	if(s->wrapRadius!=0){
		scene_issue(s,SCENE_ISSUE_WARNING,"element",node_file(s,n),n->line,"<group wrapRadius> inside a wrapped group is ignored; wrap the outer group only");
		parse_nodes(s, n, M, R); return;
	}
	s->wrapRadius=radius; s->wrapStep=fabsf(radius)*segment*M_PIf/180.0f;
	s->wrapM=M; s->wrapInv=mat4_affine_inverse(M);
	parse_nodes(s, n, M, R);
	s->wrapRadius=0;
}

#define OPENING_RECT     0
#define OPENING_ARCH     1
#define OPENING_CYLINDER 2
#define OPENING_PROFILE  3
typedef struct {
	float x,width,height,sill;
	int type;       /* OPENING_RECT / OPENING_ARCH / OPENING_CYLINDER */
	Shape2D profile;
	float cylR;     /* cylinder: radius (in wall-local XY) */
} Opening;
static void add_negative_openings(Scene *s, mat4 wallM, float L,float H,float T,
		Opening **op,int *nop,int *cop){
	mat4 inv;
	if(!mat4_try_affine_inverse(wallM,1e-8f,&inv)) return;
	for(int i=0;i<s->nnegativeBoxes;i++){
		NegativeBox *b=&s->negativeBoxes[i];
		mat4 local=mat4_mul(inv,b->transform);
		vec3 ax=vnorm(mat4_xform_dir(local,v3(1,0,0)));
		vec3 ay=vnorm(mat4_xform_dir(local,v3(0,1,0)));
		vec3 az=vnorm(mat4_xform_dir(local,v3(0,0,1)));
		if(fabsf(ax.x)<0.999f || fabsf(ay.y)<0.999f || fabsf(az.z)<0.999f) continue;
		vec3 half=vscale(b->size,0.5f);
		vec3 lo=v3(INFINITY,INFINITY,INFINITY), hi=v3(-INFINITY,-INFINITY,-INFINITY);
		for(int x=-1;x<=1;x+=2) for(int y=-1;y<=1;y+=2) for(int z=-1;z<=1;z+=2){
			vec3 p=mat4_xform_point(local,v3(half.x*x,half.y*y,half.z*z));
			if(p.x<lo.x) lo.x=p.x;
			if(p.x>hi.x) hi.x=p.x;
			if(p.y<lo.y) lo.y=p.y;
			if(p.y>hi.y) hi.y=p.y;
			if(p.z<lo.z) lo.z=p.z;
			if(p.z>hi.z) hi.z=p.z;
		}
		if(lo.z>-T*0.5f+0.001f || hi.z<T*0.5f-0.001f) continue;
		if(hi.x<=-L*0.5f || lo.x>=L*0.5f || hi.y<=0 || lo.y>=H) continue;
		if(lo.x<-L*0.5f) lo.x=-L*0.5f;
		if(hi.x>L*0.5f) hi.x=L*0.5f;
		if(lo.y<0) lo.y=0;
		if(hi.y>H) hi.y=H;
		Opening o; memset(&o,0,sizeof(o));
		o.x=lo.x+L*0.5f; o.width=hi.x-lo.x; o.height=hi.y-lo.y; o.sill=lo.y; o.type=OPENING_RECT;
		if(o.width>0.001f && o.height>0.001f) DA_PUSH(*op,*nop,*cop,o);
	}
}

static void add_negative_arch_openings(Scene *s, mat4 wallM, float L,float H,float T,
		Opening **op,int *nop,int *cop){
	mat4 inv;
	if(!mat4_try_affine_inverse(wallM,1e-8f,&inv)) return;
	for(int i=0;i<s->nnegativeArches;i++){
		NegativeArch *a=&s->negativeArches[i];
		mat4 local=mat4_mul(inv,a->transform);
		vec3 ax=vnorm(mat4_xform_dir(local,v3(1,0,0)));
		vec3 ay=vnorm(mat4_xform_dir(local,v3(0,1,0)));
		vec3 az=vnorm(mat4_xform_dir(local,v3(0,0,1)));
		if(fabsf(ax.x)<0.999f || fabsf(ay.y)<0.999f || fabsf(az.z)<0.999f) continue;
		vec3 center=mat4_xform_point(local,v3(0,0,0));
		float halfW=a->width*0.5f, halfH=a->height*0.5f, halfD=a->depth*0.5f;
		if(center.z-halfD>-T*0.5f+0.001f || center.z+halfD<T*0.5f-0.001f) continue;
		float loX=center.x-halfW, hiX=center.x+halfW;
		float loY=center.y-halfH, hiY=center.y+halfH;
		if(hiX<=-L*0.5f || loX>=L*0.5f || hiY<=0 || loY>=H) continue;
		if(loX<-L*0.5f) loX=-L*0.5f;
		if(hiX>L*0.5f) hiX=L*0.5f;
		if(loY<0) loY=0;
		if(hiY>H) hiY=H;
		Opening o; memset(&o,0,sizeof(o));
		o.x=loX+L*0.5f; o.width=hiX-loX; o.height=hiY-loY; o.sill=loY; o.type=OPENING_ARCH;
		if(o.width>0.001f && o.height>0.001f) DA_PUSH(*op,*nop,*cop,o);
	}
}

static void add_negative_cylinder_openings(Scene *s, mat4 wallM, float L,float H,float T,
		Opening **op,int *nop,int *cop){
	mat4 inv;
	if(!mat4_try_affine_inverse(wallM,1e-8f,&inv)) return;
	for(int i=0;i<s->nnegativeCylinders;i++){
		NegativeCylinder *c=&s->negativeCylinders[i];
		mat4 local=mat4_mul(inv,c->transform);
		vec3 ax=vnorm(mat4_xform_dir(local,v3(1,0,0)));
		vec3 ay=vnorm(mat4_xform_dir(local,v3(0,1,0)));
		vec3 az=vnorm(mat4_xform_dir(local,v3(0,0,1)));
		if(fabsf(ax.x)<0.999f || fabsf(ay.y)<0.999f || fabsf(az.z)<0.999f) continue;
		vec3 center=mat4_xform_point(local,v3(0,0,0));
		float halfD=c->depth*0.5f;
		if(center.z-halfD>-T*0.5f+0.001f || center.z+halfD<T*0.5f-0.001f) continue;
		float r=c->radius;
		float loX=center.x-r, hiX=center.x+r;
		float loY=center.y-r, hiY=center.y+r;
		if(hiX<=-L*0.5f || loX>=L*0.5f || hiY<=0 || loY>=H) continue;
		if(loX<-L*0.5f) loX=-L*0.5f;
		if(hiX>L*0.5f) hiX=L*0.5f;
		if(loY<0) loY=0;
		if(hiY>H) hiY=H;
		Opening o; memset(&o,0,sizeof(o));
		o.x=loX+L*0.5f; o.width=hiX-loX; o.height=hiY-loY; o.sill=loY;
		o.type=OPENING_CYLINDER; o.cylR=r;
		if(o.width>0.001f && o.height>0.001f) DA_PUSH(*op,*nop,*cop,o);
	}
}

static void add_negative_profile_openings(Scene *s,mat4 wallM,float L,float H,float T,Opening **op,int *nop,int *cop){
	mat4 inv;
	if(!mat4_try_affine_inverse(wallM,1e-8f,&inv)) return;
	for(int i=0;i<s->nnegativeProfiles;i++){
		negative_profile_t *p=&s->negativeProfiles[i];
		mat4 local=mat4_mul(inv,p->transform);
		vec3 ax=mat4_xform_dir(local,v3(1,0,0)),ay=mat4_xform_dir(local,v3(0,1,0)),az=mat4_xform_dir(local,v3(0,0,1));
		if(vlen(ax)<=WINDOW_EPSILON||vlen(ay)<=WINDOW_EPSILON||vlen(az)<=WINDOW_EPSILON) continue;
		if(fabsf(vnorm(ax).z)>WINDOW_ALIGNMENT_EPSILON||fabsf(vnorm(ay).z)>WINDOW_ALIGNMENT_EPSILON||
			fabsf(vnorm(az).z)<1-WINDOW_ALIGNMENT_EPSILON) continue;
		vec3 center=mat4_xform_point(local,v3(0,0,0));
		float halfDepth=fabsf(az.z)*p->depth/2;
		if(center.z-halfDepth>T/2+WINDOW_EPSILON||center.z+halfDepth<-T/2-WINDOW_EPSILON) continue;
		Opening o={0}; o.type=OPENING_PROFILE; o.profile.closed=1;
		float loX=INFINITY,hiX=-INFINITY,loY=INFINITY,hiY=-INFINITY;
		int reversed=ax.x*ay.y-ax.y*ay.x<0;
		for(int j=0;j<p->profile.npts;j++){
			vec3 v=mat4_xform_point(local,p->profile.pts[reversed?p->profile.npts-1-j:j]); v.z=0;
			DA_PUSH(o.profile.pts,o.profile.npts,o.profile.cpts,v);
			loX=fminf(loX,v.x); hiX=fmaxf(hiX,v.x); loY=fminf(loY,v.y); hiY=fmaxf(hiY,v.y);
		}
		if(hiX<=-L/2||loX>=L/2||hiY<=0||loY>=H){ shape2d_free(&o.profile); continue; }
		o.x=loX+L/2; o.width=hiX-loX; o.height=hiY-loY; o.sill=loY;
		DA_PUSH(*op,*nop,*cop,o);
	}
}

typedef struct { vec3 color; float shin; int ramp; } surface_material_t;

static surface_material_t surface_material(Scene *s,XmlNode *n,const char *prefix,surface_material_t fallback){
	char key[SURFACE_NAME_CAPACITY];
	snprintf(key,sizeof(key),"%sMaterial",prefix);
	const char *name=xml_attr(n,key,NULL);
	Material *m=find_material(s,name);
	if(name&&!m&&!s->prefabDocument) scene_issue(s,SCENE_ISSUE_ERROR,"material",node_file(s,n),n->line,"<%s> uses undefined %s '%s'",n->tag,key,name);
	if(m){ fallback.color=m->color; fallback.shin=m->shininess; fallback.ramp=m->ramp; }
	snprintf(key,sizeof(key),"%sColor",prefix);
	fallback.color=xml_attr_v3(n,key,fallback.color);
	return fallback;
}

static void surface_add(Scene *s,Mesh mesh,mat4 M,mat4 R,surface_material_t material,int shadow,int visible,int unlit){
	if(!mesh.ntris){ mesh_free(&mesh); return; }
	int ramp=s->activeRamp; s->activeRamp=material.ramp;
	scene_add_obj(s,mesh,M,R,material.color,material.shin,shadow,visible,unlit);
	s->activeRamp=ramp;
}

static Shape2D wall_opening_profile(const Opening *o,float length){
	Shape2D p={0}; p.closed=1;
	if(o->type==OPENING_PROFILE){
		for(int j=0;j<o->profile.npts;j++) DA_PUSH(p.pts,p.npts,p.cpts,o->profile.pts[j]);
		return p;
	}
	if(o->type==OPENING_CYLINDER){
		for(int j=0;j<WINDOW_DEFAULT_SEGMENTS;j++){
			float a=(float)j/WINDOW_DEFAULT_SEGMENTS*2*M_PIf;
			vec3 v=v3(cosf(a)*o->cylR,sinf(a)*o->cylR,0); DA_PUSH(p.pts,p.npts,p.cpts,v);
		}
	} else p=shape2d_window(o->type==OPENING_ARCH?WINDOW_ROUND_ARCH:WINDOW_RECTANGLE,o->width,o->height,WINDOW_DEFAULT_SEGMENTS);
	for(int j=0;j<p.npts;j++) p.pts[j]=vadd(p.pts[j],v3(o->x-length/2+o->width/2,o->sill+o->height/2,0));
	return p;
}

static void wall_band(Scene *s,mat4 M,mat4 R,float length,float y0,float y1,float depth,float z,
		Shape2D *holes,int nholes,surface_material_t material,int shadow,int visible,int unlit){
	if(y1-y0<=SURFACE_EPSILON) return;
	Shape2D boundary=shape2d_window(WINDOW_RECTANGLE,length,y1-y0,WINDOW_MIN_SEGMENTS);
	for(int i=0;i<boundary.npts;i++) boundary.pts[i].y+=(y0+y1)/2;
	Mesh mesh=gen_profile_cutouts(&boundary,holes,nholes,depth);
	surface_add(s,mesh,mat4_mul(M,mat4_translate(v3(0,0,z))),R,material,shadow,visible,unlit);
	shape2d_free(&boundary);
}

static void parse_wall(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	float L=xml_attr_f_cm(n,"length",WALL_DEFAULT_LENGTH),H=xml_attr_f_cm(n,"height",WALL_DEFAULT_HEIGHT);
	float T=xml_attr_f_cm(n,"thickness",WALL_DEFAULT_THICKNESS),lower=xml_attr_f_cm(n,"lowerHeight",0);
	float trimDepth=xml_attr_f_cm(n,"trimDepth",WALL_DEFAULT_TRIM_DEPTH);
	const char *side=xml_attr(n,"trimSide","front");
	const char *prefixes[]={"bottomTrim","middleTrim","topTrim"};
	float heights[3],depths[3];
	int valid=isfinite(L)&&L>SURFACE_EPSILON&&isfinite(H)&&H>SURFACE_EPSILON&&isfinite(T)&&T>SURFACE_EPSILON;
	valid&=isfinite(lower)&&lower>=0&&lower<=H&&isfinite(trimDepth)&&trimDepth>SURFACE_EPSILON&&!n->nkids;
	valid&=!strcmp(side,"front")||!strcmp(side,"back")||!strcmp(side,"both");
	for(int i=0;i<(int)(sizeof(prefixes)/sizeof(prefixes[0]));i++){
		char key[SURFACE_NAME_CAPACITY];
		snprintf(key,sizeof(key),"%sHeight",prefixes[i]); heights[i]=xml_attr_f_cm(n,key,0);
		snprintf(key,sizeof(key),"%sDepth",prefixes[i]); depths[i]=xml_attr_f_cm(n,key,trimDepth);
		valid&=isfinite(heights[i])&&heights[i]>=0&&heights[i]<=H&&isfinite(depths[i])&&depths[i]>SURFACE_EPSILON;
	}
	valid&=heights[1]==0||(lower-heights[1]/2>=heights[0]&&lower+heights[1]/2<=H-heights[2]);
	valid&=heights[0]+heights[2]<=H;
	if(!valid){ fprintf(stderr,"[scener] wall: invalid dimensions, overlapping trims, trimSide or children\n"); return; }
	Opening *op=NULL; int nop=0,cop=0;
	add_negative_openings(s,M,L,H,T,&op,&nop,&cop);
	add_negative_arch_openings(s,M,L,H,T,&op,&nop,&cop);
	add_negative_cylinder_openings(s,M,L,H,T,&op,&nop,&cop);
	add_negative_profile_openings(s,M,L,H,T,&op,&nop,&cop);
	Shape2D *holes=NULL; int nholes=0,choles=0;
	for(int i=0;i<nop;i++){
		Shape2D p=wall_opening_profile(&op[i],L); DA_PUSH(holes,nholes,choles,p);
		shape2d_free(&op[i].profile);
	}
	free(op);
	surface_material_t base={color,shin,s->activeRamp};
	wall_band(s,M,R,L,0,lower,T,0,holes,nholes,surface_material(s,n,"lower",base),castsShadow,renderable,unlit);
	wall_band(s,M,R,L,lower,H,T,0,holes,nholes,surface_material(s,n,"upper",base),castsShadow,renderable,unlit);
	surface_material_t trim=surface_material(s,n,"trim",base);
	float starts[]={0,lower-heights[1]/2,H-heights[2]};
	for(int i=0;i<(int)(sizeof(prefixes)/sizeof(prefixes[0]));i++){
		if(heights[i]<=SURFACE_EPSILON) continue;
		surface_material_t mat=surface_material(s,n,prefixes[i],trim);
		for(int sign=-1;sign<=1;sign+=2){
			if((sign<0&&!strcmp(side,"front"))||(sign>0&&!strcmp(side,"back"))) continue;
			/* Match cutters against the wall once; shallow frames must also cut projecting trims. */
			wall_band(s,M,R,L,starts[i],starts[i]+heights[i],depths[i],sign*(T+depths[i])/2,holes,nholes,mat,castsShadow,renderable,unlit);
		}
	}
	for(int i=0;i<nholes;i++) shape2d_free(&holes[i]);
	free(holes);
}

static float floor_random(int row,int column,unsigned seed){
	unsigned value=seed^(unsigned)row*FLOOR_HASH_ROW^(unsigned)column*FLOOR_HASH_COLUMN;
	value^=value>>FLOOR_HASH_SHIFT; value*=FLOOR_HASH_MIX; value^=value>>FLOOR_HASH_SHIFT;
	return (float)(value&FLOOR_HASH_MASK)/FLOOR_HASH_MASK;
}

typedef enum { FLOOR_BOARDS,FLOOR_SQUARES,FLOOR_HEXES,FLOOR_STONES } floor_style_t;
static const struct { const char *name; floor_style_t style; } floor_styles[]={
	{"boards",FLOOR_BOARDS},{"squares",FLOOR_SQUARES},{"hexes",FLOOR_HEXES},{"stones",FLOOR_STONES}
};

static Shape2D floor_cell(floor_style_t style,float x,float y,float width,float length,float bevel){
	Shape2D p={0}; p.closed=1;
	if(style==FLOOR_HEXES){
		for(int i=0;i<FLOOR_HEX_SIDES;i++){
			float a=M_PIf/2+(float)i/FLOOR_HEX_SIDES*2*M_PIf;
			vec3 v=v3(x+cosf(a)*width/FLOOR_SQRT_THREE,y+sinf(a)*width/FLOOR_SQRT_THREE,0);
			DA_PUSH(p.pts,p.npts,p.cpts,v);
		}
	} else if(style==FLOOR_STONES){
		vec3 points[]={v3(-width/2+bevel,-length/2,0),v3(width/2-bevel,-length/2,0),
			v3(width/2,-length/2+bevel,0),v3(width/2,length/2-bevel,0),
			v3(width/2-bevel,length/2,0),v3(-width/2+bevel,length/2,0),
			v3(-width/2,length/2-bevel,0),v3(-width/2,-length/2+bevel,0)};
		for(int i=0;i<(int)(sizeof(points)/sizeof(points[0]));i++){
			vec3 v=vadd(points[i],v3(x,y,0)); DA_PUSH(p.pts,p.npts,p.cpts,v);
		}
	} else {
		p=shape2d_window(WINDOW_RECTANGLE,width,length,WINDOW_MIN_SEGMENTS);
		for(int i=0;i<p.npts;i++) p.pts[i]=vadd(p.pts[i],v3(x,y,0));
	}
	return p;
}

static void parse_floor(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	const char *name=xml_attr(n,"style","boards"); int style=-1;
	for(int i=0;i<(int)(sizeof(floor_styles)/sizeof(floor_styles[0]));i++) if(!strcmp(name,floor_styles[i].name)) style=floor_styles[i].style;
	float width=xml_attr_f_cm(n,"width",FLOOR_DEFAULT_WIDTH),depth=xml_attr_f_cm(n,"depth",FLOOR_DEFAULT_DEPTH);
	float thickness=xml_attr_f_cm(n,"thickness",FLOOR_DEFAULT_THICKNESS),tileDepth=xml_attr_f_cm(n,"tileDepth",FLOOR_DEFAULT_TILE_DEPTH);
	float tileWidth=xml_attr_f_cm(n,"tileWidth",FLOOR_DEFAULT_TILE_WIDTH);
	float tileLength=xml_attr_f_cm(n,"tileLength",style==FLOOR_BOARDS?FLOOR_DEFAULT_TILE_LENGTH:tileWidth);
	float gap=xml_attr_f_cm(n,"gap",FLOOR_DEFAULT_GAP),variation=xml_attr_f(n,"colorVariation",FLOOR_DEFAULT_VARIATION);
	unsigned seed=(unsigned)xml_attr_i(n,"seed",1);
	/* missing: the fraction of elements left out, showing the backing; heightVariation: each element raised or
	   sunk by up to this much. Each draws on its own stream, so neither moves the colours or the other. */
	float missing=xml_attr_f(n,"missing",0),lift=xml_attr_f_cm(n,"heightVariation",0);
	float values[]={width,depth,thickness,tileDepth,tileWidth,tileLength}; int valid=style>=0&&!n->nkids;
	valid&=isfinite(missing)&&missing>=0&&missing<=1&&isfinite(lift)&&lift>=0&&lift<thickness-tileDepth;
	for(int i=0;i<(int)(sizeof(values)/sizeof(values[0]));i++) valid&=isfinite(values[i])&&values[i]>SURFACE_EPSILON;
	valid&=thickness-tileDepth>SURFACE_EPSILON&&isfinite(gap)&&gap>=0&&gap<fminf(tileWidth,tileLength)/2;
	valid&=isfinite(variation)&&variation>=0&&variation<=1;
	if((style==FLOOR_SQUARES||style==FLOOR_HEXES)&&xml_attr(n,"tileLength",NULL)) valid&=tileLength==tileWidth;
	float step=style==FLOOR_HEXES?tileWidth/FLOOR_SQRT_THREE*FLOOR_HEX_ROW_STEP:tileWidth;
	float across=style==FLOOR_HEXES?tileWidth:tileLength;
	double rows=ceil((double)depth/step)+2,columns=ceil((double)width/across)+2;
	valid&=isfinite(rows)&&isfinite(columns)&&rows*columns<=FLOOR_MAX_CELLS;
	if(!valid){ fprintf(stderr,"[scener] floor: invalid style/dimensions, children, colorVariation, missing, heightVariation or cell count (limit %d)\n",FLOOR_MAX_CELLS); return; }
	surface_material_t base={color,shin,s->activeRamp};
	surface_material_t grout=surface_material(s,n,"grout",base);
	surface_add(s,gen_box(width,thickness-tileDepth,depth),mat4_mul(M,mat4_translate(v3(0,-(thickness+tileDepth)/2,0))),R,grout,castsShadow,renderable,unlit);
	mat4 plane=mat4_rot_xyz(v3(FLOOR_PLANE_ROTATION,0,0));
	mat4 tileM=mat4_mul(M,mat4_mul(mat4_translate(v3(0,-tileDepth/2,0)),plane)),tileR=mat4_mul(R,plane);
	for(int row=-1;row<(int)rows-1;row++) for(int column=-1;column<(int)columns-1;column++){
		float x=-width/2+(column+1)*across,y=-depth/2+(row+1)*step;
		if(style!=FLOOR_SQUARES) x+=(row&1)*across/2;
		if(missing>0 && floor_random(row,column,seed^FLOOR_MISSING_SALT)<missing) continue;
		float cellWidth=across,cellLength=step;
		if(style==FLOOR_STONES){
			float left=(floor_random(row,column,seed)-1.0f/2)*across*FLOOR_STONE_JITTER;
			float right=(floor_random(row,column+1,seed)-1.0f/2)*across*FLOOR_STONE_JITTER;
			x+=(left+right)/2; cellWidth+=right-left;
		}
		float bevel=fminf(cellWidth,cellLength)*FLOOR_STONE_BEVEL*(1+floor_random(row,column,seed));
		Shape2D cell=floor_cell(style,x,y,cellWidth,cellLength,bevel);
		Shape2D inset=shape2d_inset(&cell,gap/2),clipped=shape2d_clip_rect(&inset,width,depth);
		Mesh mesh=gen_profile_extrusion(&clipped,tileDepth);
		surface_material_t tile=base;
		float factor=1+(2*floor_random(row,column,seed)-1)*variation;
		tile.color=v3(fminf(1,fmaxf(0,color.x*factor)),fminf(1,fmaxf(0,color.y*factor)),fminf(1,fmaxf(0,color.z*factor)));
		mat4 cellM=tileM;
		if(lift>0){
			/* Along the floor's normal: the tile plane's local Z before the plane rotation is the floor's up. */
			float offset=(2*floor_random(row,column,seed^FLOOR_LIFT_SALT)-1)*lift;
			cellM=mat4_mul(M,mat4_mul(mat4_translate(v3(0,-tileDepth/2+offset,0)),plane));
		}
		surface_add(s,mesh,cellM,tileR,tile,castsShadow,renderable,unlit);
		shape2d_free(&cell); shape2d_free(&inset); shape2d_free(&clipped);
	}
}

static int read_vec3_exact(const char *text,vec3 *out){
	if(!text) return 1;
	char tail; vec3 v;
	if(sscanf(text,"%f %f %f %c",&v.x,&v.y,&v.z,&tail)!=3||
	   !isfinite(v.x)||!isfinite(v.y)||!isfinite(v.z)) return 0;
	*out=v;
	return 1;
}

static mat4 route_segment(vec3 from,vec3 to,float radius){
	vec3 delta=vsub(to,from),y=vnorm(delta);
	vec3 ref=fabsf(y.z)<BONE_VERTICAL_LIMIT?v3(0,0,1):v3(1,0,0);
	vec3 x=vscale(vnorm(vcross(y,ref)),radius),z=vscale(vnorm(vcross(x,y)),radius);
	vec3 p=vscale(vadd(from,to),.5f);
	return (mat4){{x.x,x.y,x.z,0,delta.x,delta.y,delta.z,0,z.x,z.y,z.z,0,p.x,p.y,p.z,1}};
}

typedef struct {
	vec3 pts[ROUTE_MAX_SAMPLES];
	float lengths[ROUTE_MAX_SAMPLES];
	int count;
} RouteSamples;

static int route_append(RouteSamples *s,vec3 p){
	float len=s->count?vlen(vsub(s->pts[s->count-1],p)):0;
	if(!isfinite(len)) return 0;
	if(s->count&&len<=SURFACE_EPSILON) return 1;
	if(s->count==ROUTE_MAX_SAMPLES) return 0;
	float previous=s->count?s->lengths[s->count-1]:0,total=previous+len;
	if(!isfinite(total)||(s->count&&total<=previous)) return 0;
	s->pts[s->count]=p;
	s->lengths[s->count]=total;
	s->count++;
	return 1;
}

static int route_bezier(RouteSamples *s,vec3 a,vec3 b,vec3 c,vec3 d,float tol,int level){
	float chord=vlen(vsub(d,a)), hull=vlen(vsub(b,a))+vlen(vsub(c,b))+vlen(vsub(d,c));
	if(!isfinite(chord)||!isfinite(hull)) return 0;
	vec3 delta=vsub(d,a);
	float db=chord>SURFACE_EPSILON?vlen(vcross(delta,vsub(b,a)))/chord:vlen(vsub(b,a));
	float dc=chord>SURFACE_EPSILON?vlen(vcross(delta,vsub(c,a)))/chord:vlen(vsub(c,a));
	if(fmaxf(db,dc)<=tol&&hull-chord<=tol) return route_append(s,d);
	if(level==ROUTE_MAX_SUBDIVISIONS) return 0;
	vec3 ab=lerp(a,b,.5f),bc=lerp(b,c,.5f),cd=lerp(c,d,.5f);
	vec3 abc=lerp(ab,bc,.5f),bcd=lerp(bc,cd,.5f),mid=lerp(abc,bcd,.5f);
	return route_bezier(s,a,ab,abc,mid,tol,level+1)&&route_bezier(s,mid,bcd,cd,d,tol,level+1);
}

static vec3 route_at(const RouteSamples *s,float distance,int *span){
	int lo=0,hi=s->count-1;
	while(hi-lo>1){
		int mid=(lo+hi)/2;
		if(s->lengths[mid]<distance) lo=mid; else hi=mid;
	}
	if(span) *span=hi;
	float t=(distance-s->lengths[lo])/(s->lengths[hi]-s->lengths[lo]);
	return lerp(s->pts[lo],s->pts[hi],t);
}

static void route_add_curve(Scene *s,RouteSamples *samples,mat4 M,mat4 R,vec3 color,float shin,
		int castsShadow,int renderable,int unlit,float radius,int arrow,float shaft,float headRadius){
	int span=samples->count-1;
	vec3 finish=route_at(samples,shaft,&span);
	LoftPath path={.pts=samples->pts,.npts=span+1};
	vec3 saved=samples->pts[span];
	samples->pts[span]=finish;
	Shape2D circle=shape2d_ellipse(radius,radius,ROUTE_SIDES);
	shape2d_compute_normals(&circle);
	scene_add_obj(s,gen_loft_transport(&path,&circle),M,R,color,shin,castsShadow,renderable,unlit);
	shape2d_free(&circle);
	samples->pts[span]=saved;
	if(arrow){
		vec3 tip=samples->pts[samples->count-1];
		scene_add_obj(s,gen_cone(1,0,1,ROUTE_SIDES,1),mat4_mul(M,route_segment(finish,tip,headRadius)),R,
			color,shin,castsShadow,renderable,unlit);
	}
}

static void parse_route(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	int count=n->nkids,arrow=xml_attr_i(n,"arrow",1);
	float radius=xml_attr_f_cm(n,"radius",ROUTE_RADIUS_DEFAULT),period=xml_attr_f(n,"period",0);
	float phase=xml_attr_f(n,"phase",0),travel=xml_attr_f(n,"travel",1);
	float head=xml_attr_f_cm(n,"headLength",radius*ROUTE_HEAD_LENGTH_FACTOR);
	float headRadius=xml_attr_f_cm(n,"headRadius",radius*ROUTE_HEAD_RADIUS_FACTOR);
	float pulseRadius=xml_attr_f_cm(n,"pulseRadius",radius*ROUTE_PULSE_RADIUS_FACTOR);
	vec3 pulseColor=xml_attr_v3(n,"pulseColor",v3(1,1,1));
	float flatness=xml_attr_f_cm(n,"flatness",ROUTE_FLATNESS_DEFAULT);
	RouteSamples samples; samples.count=0;
	int curved=0;
	vec3 prev=v3(0,0,0),prevOut=prev;
	int hasPrevOut=0;
	int valid=count>=2&&count<=ROUTE_MAX_POINTS &&
	  isfinite(radius)&&radius>SURFACE_EPSILON&&isfinite(period)&&period>=0&&isfinite(phase)&&
	  isfinite(travel)&&travel>0&&travel<=1&&isfinite(head)&&head>SURFACE_EPSILON&&
	  isfinite(headRadius)&&headRadius>SURFACE_EPSILON&&isfinite(pulseRadius)&&pulseRadius>SURFACE_EPSILON&&
	  isfinite(flatness)&&flatness>SURFACE_EPSILON;
	for(int i=0;valid&&i<count;i++){
		XmlNode *pt=n->kids[i];
		const char *position=xml_attr(pt,"pos",NULL),*incoming=xml_attr(pt,"in",NULL),*outgoing=xml_attr(pt,"out",NULL);
		vec3 p,in=v3(0,0,0),out=in;
		valid=!strcmp(pt->tag,"point")&&!pt->nkids&&position&&read_vec3_exact(position,&p)&&
			read_vec3_exact(incoming,&in)&&read_vec3_exact(outgoing,&out)&&(!incoming||i>0)&&(!outgoing||i<count-1);
		if(!valid) break;
		p=cvt3ds(s,vscale(p,1.0f/CM_PER_METRE));
		if(incoming) in=cvt3ds(s,vscale(in,1.0f/CM_PER_METRE));
		if(outgoing) out=cvt3ds(s,vscale(out,1.0f/CM_PER_METRE));
		if(i&&vlen(vsub(p,prev))<=SURFACE_EPSILON){ valid=0; break; }
		if(i&&(hasPrevOut||incoming)){
			curved=1;
			valid=route_bezier(&samples,prev,hasPrevOut?prevOut:lerp(prev,p,1.0f/3),
				incoming?in:lerp(prev,p,2.0f/3),p,flatness,0);
		}else valid=route_append(&samples,p);
		prev=p; prevOut=out; hasPrevOut=outgoing!=NULL;
	}
	if(valid&&samples.count<2) valid=0;
	float length=valid?samples.lengths[samples.count-1]:0,shaft=length-(arrow?head:0);
	if(valid&&arrow){
		if(curved) valid=shaft>SURFACE_EPSILON&&vlen(vsub(samples.pts[samples.count-1],route_at(&samples,shaft,NULL)))>SURFACE_EPSILON;
		else valid=shaft>samples.lengths[samples.count-2]+SURFACE_EPSILON;
	}
	if(!valid){
		scene_issue(s,SCENE_ISSUE_ERROR,"route",node_file(s,n),n->line,
			"<route> needs 2..%d distinct <point pos=\"x y z\"/> knots, valid in/out handles, positive dimensions, Bézier flatness within the sample limit, and room for the arrow",ROUTE_MAX_POINTS);
		return;
	}
	vec3 *pts=samples.pts;
	if(curved) route_add_curve(s,&samples,M,R,color,shin,castsShadow,renderable,unlit,radius,arrow,shaft,headRadius);
	else
	for(int i=1;i<count;i++){
		vec3 finish=pts[i];
		if(arrow&&i==count-1){
			finish=vsub(finish,vscale(vnorm(vsub(pts[i],pts[i-1])),head));
			scene_add_obj(s,gen_cone(1,0,1,ROUTE_SIDES,1),mat4_mul(M,route_segment(finish,pts[i],headRadius)),R,
				color,shin,castsShadow,renderable,unlit);
		}
		scene_add_obj(s,gen_cylinder(1,1,ROUTE_SIDES),mat4_mul(M,route_segment(pts[i-1],finish,radius)),R,
			color,shin,castsShadow,renderable,unlit);
		if(i<count-1){
			mat4 joint=mat4_mul(mat4_translate(pts[i]),mat4_scale(v3(radius,radius,radius)));
			scene_add_obj(s,gen_sphere(1,ROUTE_SIDES,ROUTE_SIDES),mat4_mul(M,joint),R,
				color,shin,castsShadow,renderable,unlit);
		}
	}
	if(period>0&&scene_clock(s)>=phase){
		float u=fmodf(scene_clock(s)-phase,period)/period/travel;
		if(u>=1) return;
		vec3 p=route_at(&samples,u*shaft,NULL);
		float size=pulseRadius*fminf(1,fminf(u,1-u)/ROUTE_PULSE_EASE_PORTION);
		if(size<SURFACE_EPSILON) return;
		mat4 ball=mat4_mul(mat4_translate(p),mat4_scale(v3(size,size,size)));
		scene_add_obj(s,gen_sphere(1,ROUTE_SIDES,ROUTE_SIDES),mat4_mul(M,ball),R,pulseColor,0,0,renderable,1);
	}
}

static void parse_locator(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)M; (void)R; (void)parentM; (void)pos; (void)rot; (void)color; (void)shin;
	(void)castsShadow; (void)renderable; (void)unlit;
	const char *name=xml_attr(n,"name",NULL);
	if(!name||!*name||n->nkids||s->prefabDepth)
		scene_issue(s,SCENE_ISSUE_ERROR,"locator",node_file(s,n),n->line,
			"<locator> needs a name, no children, and belongs to the scene (not inside a prefab)");
}

static void parse_line(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)R; (void)parentM; (void)pos; (void)rot; (void)color; (void)shin; (void)castsShadow; (void)renderable; (void)unlit;
	vec3 lcolor=xml_attr_v3(n,"color",v3(0.85f,0.15f,0.15f));
	scene_add_overlay_line(s,
		mat4_xform_point(M,xml_attr_v3_cm(n,"start",v3(0,0,0))),
		mat4_xform_point(M,xml_attr_v3_cm(n,"end",v3(0,1,0))),
		lcolor,0,xml_attr(n,"camera",NULL));
}

static void parse_dummy(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)R; (void)parentM; (void)pos; (void)rot; (void)color; (void)shin; (void)castsShadow; (void)renderable; (void)unlit;
	vec3 lcolor=xml_attr_v3(n,"color",v3(0.85f,0.15f,0.15f));
	const char *type=xml_attr(n,"type","character");
	if(!strcmp(type,"character")){
		const char *ref=xml_attr(n,"ref",NULL);
		CharDef inlineDef={0};
		inlineDef.height=xml_attr_f_cm(n,"height",0.5f);
		inlineDef.radius=xml_attr_f_cm(n,"radius",inlineDef.height*0.10f);
		inlineDef.top=xml_attr_f_cm(n,"top",1.0f);
		inlineDef.neck=xml_attr_f_cm(n,"neck",0.75f);
		inlineDef.pelvis=xml_attr_f_cm(n,"pelvis",0.25f);
		inlineDef.feet=xml_attr_f_cm(n,"feet",0.0f);
		CharDef *cd=&inlineDef;
		if(ref){
			cd=NULL;
			for(int i=0;i<s->ncharDefs;i++) if(!strcmp(s->charDefs[i].name,ref)){ cd=&s->charDefs[i]; break; }
		}
		if(cd){
			const char *targetText=xml_attr(n,"target",NULL);
			add_character_dummy(s,M,cd,lcolor,xml_attr(n,"camera",NULL),xml_attr(n,"pose","stand"),
				targetText!=NULL,xml_attr_v3_cm(n,"target",v3(0,0,0)));
		}
	} else if(!strcmp(type,"lamp")){
		add_lamp_dummy(s,mat4_xform_point(M,v3(0,0,0)),xml_attr_f_cm(n,"radius",0.15f),lcolor,1,xml_attr(n,"camera",NULL));
	} else if(!strcmp(type,"camera")){
		add_camera_dummy(s,mat4_xform_point(M,v3(0,0,0)),xml_attr_v3_cm(n,"look",v3(0,0,-1)),xml_attr_f(n,"fov",60.0f),1.0f,lcolor,2,xml_attr(n,"camera",NULL));
	}
}

static XmlNode* load_prefab(Scene *s, const char *name){
	for(int i=0;i<s->nprefabs;i++)
		if(!strcmp(s->prefabs[i].ref,name)) return (XmlNode*)s->prefabs[i].root;
	char path[SCENE_PREFAB_PATH_CAPACITY];
	int length=snprintf(path,sizeof(path),"%s%sprefabs/%s.blk",s->assetRoot,s->assetRoot[0]?"/":"",name);
	if(strlen(name)>=SCENE_PREFAB_PATH_CAPACITY || length<0 || (size_t)length>=sizeof(path)){
		fprintf(stderr,"[scener] prefab path exceeds %d bytes: %s\n",SCENE_PREFAB_PATH_CAPACITY-1,name); fflush(stderr); return NULL;
	}
	char *buf=read_file(path);
	if(!buf) return NULL;
	XmlNode *root=xml_parse(buf);
	free(buf);
	if(!root){ scene_issue(s,SCENE_ISSUE_ERROR,"xml",path,0,"cannot parse prefab"); return NULL; }
	PrefabDef pd; memset(&pd,0,sizeof(pd)); snprintf(pd.ref,sizeof(pd.ref),"%s",name); pd.root=root;
	strncpy(pd.path,path,sizeof(pd.path)-1);
	snprintf(pd.description,sizeof(pd.description),"%s",xp_comment);
	scene_expand_defines(s,root,path);
	scene_resolve_expressions(s,root,path);
	if(!strcmp(root->tag,"prefab")) check_prefab_axes(s,root,path);
	warn_unknown_elements(s,root,path,1);
	rig_expand_segments(root);
	rig_expand_mirrors(root);
	for(int i=0;i<root->nkids;i++){
		if(!strcmp(root->kids[i]->tag,"attach")){
			AttachPoint ap;
			strncpy(ap.name,xml_attr(root->kids[i],"name",""),31);
			ap.pos=xml_attr_v3_cm(root->kids[i],"pos",v3(0,0,0));
			DA_PUSH(pd.attaches,pd.nattaches,pd.cattaches,ap);
		}
	}
	DA_PUSH(s->prefabs,s->nprefabs,s->cprefabs,pd);
	collect_shapes_from_tree(s,root);
	return root;
}

/* A camera <transform> edits its target as the author would: pos moves it along the parent's axes, rot turns
   it about its pivot with the parent's axes, and scale multiplies the authored local scale. */
static void apply_camera_transform(Scene *s,XmlNode *n,mat4 base,mat4 local,vec3 pivot,mat4 *M,mat4 baseR,mat4 localR,mat4 *R){
	*M=mat4_mul(base,local);
	if(R) *R=mat4_mul(baseR,localR);
	const char *name=xml_attr(n,"name",NULL);
	if(!name) return;
	for(int c=0;c<s->ncameras;c++){
		Camera *cam=&s->cameras[c];
		if(strcmp(cam->name,s->activeCamera)) continue;
		for(int t=0;t<cam->ntransforms;t++){
			CameraTransform *x=&cam->transforms[t];
			if(strcmp(x->target,name)) continue;
			mat4 Tp=mat4_translate(pivot),Tn=mat4_translate(vscale(pivot,-1));
			mat4 D=mat4_mul(mat4_translate(x->pos),mat4_mul(Tp,mat4_mul(mat4_rot_xyz(x->rot),Tn)));
			base=mat4_mul(base,D); baseR=mat4_mul(baseR,mat4_rot_xyz(x->rot));
			local=mat4_mul(local,mat4_scale(x->scale));
			*M=mat4_mul(base,local);
			if(R) *R=mat4_mul(baseR,localR);
		}
		break;
	}
}

static XmlNode *rig_find_joint(XmlNode *root,const char *name){
	if(!root || !name || !*name) return NULL;
	if(rig_is_joint(root) && !strcmp(xml_attr(root,"name",""),name)) return root;
	for(int i=0;i<root->nkids;i++){
		XmlNode *found=rig_find_joint(root->kids[i],name);
		if(found) return found;
	}
	return NULL;
}

static XmlNode *rig_override_in(XmlNode *container,const char *joint){
	if(!container) return NULL;
	for(int i=0;i<container->nkids;i++) if(!strcmp(container->kids[i]->tag,"joint") &&
		!strcmp(xml_attr(container->kids[i],"target",""),joint)) return container->kids[i];
	return NULL;
}
static XmlNode *rig_ik_for_tip(XmlNode *root,XmlNode *container,const char *tip);
static XmlNode *rig_instance_root(Scene *s,XmlNode *instance);
/* Prints a warning once per key for the life of the process: per-frame evaluation would otherwise repeat it hundreds of times. */
static void scene_warn_once(const char *key,const char *fmt,...){
	enum{WARN_KEYS=128,WARN_KEY_LEN=160};
	static char seen[WARN_KEYS][WARN_KEY_LEN]; static int nseen;
	for(int i=0;i<nseen;i++) if(!strcmp(seen[i],key)) return;
	if(nseen<WARN_KEYS) snprintf(seen[nseen++],WARN_KEY_LEN,"%s",key);
	char message[512]; va_list ap; va_start(ap,fmt); vsnprintf(message,sizeof(message),fmt,ap); va_end(ap);
	fprintf(stderr,"[scener] %s\n",message); fflush(stderr);
}
static XmlNode *rig_find_pose(Scene *s,XmlNode *proot,const char *name);
static XmlNode *rig_timeline_pose(Scene *s,XmlNode *instance,XmlNode *proot,XmlNode *base,vec3 *travel);

static XmlNode *rig_pose_for_instance(Scene *s,XmlNode *instance){
	XmlNode *root=(XmlNode*)s->sceneRoot;
	if(!root || !instance) return NULL;
	const char *poseName=xml_attr(instance,"pose",NULL),*instanceName=xml_attr(instance,"name",NULL);
	for(int j=0;j<root->nkids;j++) if(!strcmp(root->kids[j]->tag,"camera") &&
		!strcmp(xml_attr(root->kids[j],"name",""),s->activeCamera)){
		XmlNode *camera=root->kids[j];
		for(int k=0;k<camera->nkids;k++) if(!strcmp(camera->kids[k]->tag,"use-pose") &&
			!strcmp(xml_attr(camera->kids[k],"instance",""),instanceName?instanceName:"")) poseName=xml_attr(camera->kids[k],"name",poseName);
	}
	XmlNode *pose=poseName?rig_find_pose(s,rig_instance_root(s,instance),poseName):NULL;
	if(poseName && !pose){
		char key[160]; snprintf(key,sizeof(key),"pose:%s:%s",instanceName?instanceName:"",poseName);
		scene_warn_once(key,"instance %s uses pose \"%s\", which is defined neither in the scene nor in that character's file (poses belong to one character; run with a character that defines it)",instanceName?instanceName:"?",poseName);
	}
	return pose;
}

static mat4 rig_rotation(Scene *s,XmlNode *node){
	for(int i=0;i<s->nrigRotations;i++) if(s->rigRotations[i].node==node) return s->rigRotations[i].rotation;
	return mat4_identity();
}

static void rig_set_rotation(Scene *s,XmlNode *node,mat4 rotation){
	for(int i=0;i<s->nrigRotations;i++) if(s->rigRotations[i].node==node){ s->rigRotations[i].rotation=rotation; return; }
	RigRotation entry={node,rotation}; DA_PUSH(s->rigRotations,s->nrigRotations,s->crigRotations,entry);
}

static mat4 rig_from_to(vec3 from,vec3 to,vec3 fallback);

static vec3 rig_group_scale(Scene *s,XmlNode *node,XmlNode *override){
	vec3 unit=v3(1,1,1);
	if(!xml_attr(override,"scale",NULL)) return unit;
	vec3 scale=xml_attr_v3(override,"scale",v3(0,0,0));
	if(strcmp(node->tag,"group") || !(scale.x>0 && scale.y>0 && scale.z>0) ||
	   !isfinite(scale.x) || !isfinite(scale.y) || !isfinite(scale.z)){
		scene_issue(s,SCENE_ISSUE_ERROR,"scale",node_file(s,override),override->line,
			"joint '%s' needs a group target and positive finite scale factors",xml_attr(node,"name",""));
		return unit;
	}
	return scale;
}

/* A pose override may re-aim a bone in its parent frame before its Euler rot. */
static mat4 rig_override_delta(Scene *s,XmlNode *node,XmlNode *override,mat4 *turn,vec3 *scale){
	mat4 rotation=mat4_rot_xyz(cvt3ds(s,xml_attr_v3(override,"rot",v3(0,0,0))));
	const char *blended=xml_attr(override,"_quat",NULL);
	quat q;
	if(blended && sscanf(blended,"%f %f %f %f",&q.w,&q.x,&q.y,&q.z)==4){
		rotation=mat4_from_quat(q);
	} else if(xml_is_bone(node) && xml_attr(override,"aim",NULL)){
		BoneGeom g=bone_geom(node);
		rotation=mat4_mul(rig_from_to(g.dir,xml_attr_direction(override,"aim",g.dir),g.other),rotation);
	}
	if(turn) *turn=rotation;
	if(scale) *scale=rig_group_scale(s,node,override);
	else if(xml_attr(override,"scale",NULL)) rotation=mat4_mul(rotation,mat4_scale(rig_group_scale(s,node,override)));
	return mat4_mul(mat4_translate(cvt3ds(s,xml_attr_v3_cm(override,"pos",v3(0,0,0)))),rotation);
}

static mat4 rig_local(Scene *s,XmlNode *node){
	mat4 M=xml_node_transform(s,node);
	const char *name=xml_attr(node,"name",NULL);
	if(!name) return M;
	XmlNode *override=rig_override_in((XmlNode*)s->activeRigInstance,name);
	if(!override) override=rig_override_in((XmlNode*)s->activeRigPose,name);
	if(override) M=mat4_mul(M,rig_override_delta(s,node,override,NULL,NULL));
	return mat4_mul(M,rig_rotation(s,node));
}

static mat4 rig_world(Scene *s,XmlNode *node,XmlNode *root,mat4 instanceM){
	if(!node || node==root) return instanceM;
	return mat4_mul(rig_world(s,node->parent,root,instanceM),rig_local(s,node));
}

static mat4 rig_from_to(vec3 from,vec3 to,vec3 fallback){
	vec3 a=vnorm(from),b=vnorm(to); float d=fmaxf(-1,fminf(1,vdot(a,b)));
	vec3 axis=vcross(a,b); float length=vlen(axis);
	if(length<RIG_EPSILON){
		if(d>0) return mat4_identity();
		axis=vcross(a,fallback);
		if(vlen(axis)<RIG_EPSILON) axis=vcross(a,fabsf(a.x)<0.9f?v3(1,0,0):v3(0,1,0));
		axis=vnorm(axis);
	} else axis=vscale(axis,1.0f/length);
	return mat4_rotate_unit_axis_rad(axis,acosf(d));
}

static mat4 rig_rest_world(Scene *s,XmlNode *node,XmlNode *root);

/* Follow a limb's tip-chained bones to its palm or ankle; digits branch off and are skipped. */
static XmlNode *rig_limb_end(XmlNode *limb){
	XmlNode *walk=limb;
	for(;;){
		XmlNode *next=NULL;
		for(int i=0;i<walk->nkids && !next;i++){
			XmlNode *kid=walk->kids[i];
			if(xml_is_bone(kid) && !bone_at(kid) && strcmp(kid->tag,"digit")) next=kid;
		}
		if(!next) return walk==limb?NULL:walk;
		walk=next;
		if(!strcmp(walk->tag,"palm") || !strcmp(walk->tag,"ankle")) return walk;
	}
}

static const char *rig_limb_type(XmlNode *limb){
	const char *type=xml_attr(limb,"type",NULL);
	if(type) return type;
	XmlNode *end=rig_limb_end(limb);
	return end && !strcmp(end->tag,"ankle")?"leg":"arm";
}

static XmlNode *rig_ik_limb(XmlNode *root,XmlNode *ik){
	XmlNode *limb=rig_find_joint(root,xml_attr(ik,"limb",""));
	return xml_is_limb(limb)?limb:NULL;
}

static XmlNode *rig_ik_tip(XmlNode *root,XmlNode *ik){
	if(!xml_attr(ik,"limb",NULL)) return rig_find_joint(root,xml_attr(ik,"tip",""));
	XmlNode *limb=rig_ik_limb(root,ik);
	return limb?rig_limb_end(limb):NULL;
}

static const char *rig_ik_tip_name(XmlNode *root,XmlNode *ik){
	XmlNode *tip=xml_attr(ik,"limb",NULL)?rig_ik_tip(root,ik):NULL;
	return tip?xml_attr(tip,"name",""):xml_attr(ik,"tip","");
}

/* Knees and elbows bend toward a body-frame direction: the IK's bend, else its
   limb's, else forward for legs and backward for arms. */
static int rig_ik_bend(XmlNode *ik,XmlNode *limb,vec3 *direction){
	XmlNode *source=xml_attr(ik,"bend",NULL)?ik:limb && xml_attr(limb,"bend",NULL)?limb:NULL;
	float azimuth=0,elevation=0;
	if(source) xml_attr_2f(source,"bend",0,0,&azimuth,&elevation);
	else if(!limb || xml_attr(ik,"pole",NULL)) return 0;
	else if(strcmp(rig_limb_type(limb),"leg")) azimuth=180;
	*direction=bone_direction(azimuth,elevation);
	return 1;
}

/* Carry the starting bend onto the new limb axis, then turn toward the pole.
   Blending the tip alone snaps the elbow to the pole on the first frame. */
static vec3 rig_blend_bend(vec3 upper,vec3 chain,vec3 axis,vec3 bend,float weight){
	if(weight>=1 || vlen(chain)<RIG_EPSILON) return bend;
	vec3 start=mat4_xform_dir(rig_from_to(chain,axis,bend),upper);
	start=vsub(start,vscale(axis,vdot(start,axis)));
	if(vlen(start)<RIG_EPSILON) return bend;
	start=vnorm(start);
	vec3 tangent=vcross(axis,start);
	float angle=weight*atan2f(vdot(bend,tangent),vdot(bend,start));
	return vadd(vscale(start,cosf(angle)),vscale(tangent,sinf(angle)));
}

static void rig_solve_ik(Scene *s,XmlNode *ik,XmlNode *root,mat4 instanceM){
	XmlNode *limb=rig_ik_limb(root,ik),*tip=rig_ik_tip(root,ik);
	if(xml_attr(ik,"limb",NULL) && !limb){
		fprintf(stderr,"[scener] IK names unknown limb '%s'\n",xml_attr(ik,"limb","")); fflush(stderr); return;
	}
	/* A tip-only chain uses its parent and grandparent joints. */
	XmlNode *knee=xml_attr(ik,"mid",NULL)?rig_find_joint(root,xml_attr(ik,"mid","")):tip?tip->parent:NULL;
	XmlNode *hip=xml_attr(ik,"root",NULL)?rig_find_joint(root,xml_attr(ik,"root","")):knee?knee->parent:NULL;
	if(!hip || !knee || !tip || knee->parent!=hip || tip->parent!=knee || !rig_is_joint(hip) || !rig_is_joint(knee)){
		fprintf(stderr,"[scener] invalid IK chain root=%s mid=%s tip=%s\n",xml_attr(ik,"root",""),xml_attr(ik,"mid",""),xml_attr(ik,"tip",""));
		fflush(stderr); return;
	}
	mat4 H=rig_world(s,hip,root,instanceM),K=rig_world(s,knee,root,instanceM),T=rig_world(s,tip,root,instanceM),originalT=T;
	vec3 h=mat4_xform_point(H,v3(0,0,0)),k=mat4_xform_point(K,v3(0,0,0)),t=mat4_xform_point(T,v3(0,0,0));
	float upper=vlen(vsub(k,h)),lower=vlen(vsub(t,k));
	vec3 restBody=mat4_xform_point(rig_rest_world(s,tip,root),v3(0,0,0));
	/* plant="1" pins the tip at its unposed world position, e.g. a foot while the body moves.
	   offset moves that rest point in the character's body frame; limb IK defaults to it. */
	int body=limb || xml_attr(ik,"offset",NULL) || xml_attr_i(ik,"plant",0);
	vec3 rest=mat4_xform_point(instanceM,vadd(restBody,xml_attr_v3_cm(ik,"offset",v3(0,0,0))));
	vec3 goal=xml_attr_v3_cm(ik,"target",body?rest:t),pole=xml_attr_v3(ik,"pole",v3(0,-1,0)),bendDir;
	if(rig_ik_bend(ik,limb,&bendDir)) pole=vnorm(mat4_xform_dir(instanceM,bendDir));
	float weight=fmaxf(0,fminf(1,xml_attr_f(ik,"weight",1)));
	goal=lerp(t,goal,weight);
	if(!isfinite(upper) || !isfinite(lower) || upper<RIG_EPSILON || lower<RIG_EPSILON ||
		!isfinite(goal.x) || !isfinite(goal.y) || !isfinite(goal.z) ||
		!isfinite(pole.x) || !isfinite(pole.y) || !isfinite(pole.z)){
		fprintf(stderr,"[scener] invalid IK bone or target for tip=%s\n",xml_attr(tip,"name","")); fflush(stderr); return;
	}
	vec3 travel=vsub(goal,h); float requested=vlen(travel);
	vec3 direction=requested>RIG_EPSILON?vscale(travel,1.0f/requested):vnorm(vsub(t,h));
	float minReach=fabsf(upper-lower)+RIG_REACH_MARGIN,maxReach=upper+lower-RIG_REACH_MARGIN;
	if(maxReach<minReach) maxReach=minReach;
	float distance=fmaxf(minReach,fminf(maxReach,requested));
	vec3 bend=vsub(pole,vscale(direction,vdot(pole,direction)));
	if(vlen(bend)<RIG_EPSILON){ bend=vsub(vsub(k,h),vscale(direction,vdot(vsub(k,h),direction))); }
	if(vlen(bend)<RIG_EPSILON) bend=vcross(direction,fabsf(direction.x)<0.9f?v3(1,0,0):v3(0,1,0));
	bend=rig_blend_bend(vsub(k,h),vsub(t,h),direction,vnorm(bend),weight);
	float along=(upper*upper-lower*lower+distance*distance)/(2*distance);
	float height=sqrtf(fmaxf(0,upper*upper-along*along));
	vec3 desiredK=vadd(h,vadd(vscale(direction,along),vscale(bend,height)));
	vec3 desiredT=vadd(h,vscale(direction,distance));
	mat4 invH=mat4_affine_inverse(H);
	mat4 first=rig_from_to(mat4_xform_dir(invH,vsub(k,h)),mat4_xform_dir(invH,vsub(desiredK,h)),bend);
	rig_set_rotation(s,hip,mat4_mul(rig_rotation(s,hip),first));
	K=rig_world(s,knee,root,instanceM); T=rig_world(s,tip,root,instanceM);
	k=mat4_xform_point(K,v3(0,0,0)); t=mat4_xform_point(T,v3(0,0,0));
	mat4 invK=mat4_affine_inverse(K);
	mat4 second=rig_from_to(mat4_xform_dir(invK,vsub(t,k)),mat4_xform_dir(invK,vsub(desiredT,k)),bend);
	rig_set_rotation(s,knee,mat4_mul(rig_rotation(s,knee),second));
	if(xml_attr_i(ik,"keepOrientation",limb!=NULL)){
		mat4 newT=rig_world(s,tip,root,instanceM);
		mat4 correction=mat4_mul(mat4_affine_inverse(newT),originalT);
		correction.m[12]=correction.m[13]=correction.m[14]=0;
		rig_set_rotation(s,tip,correction);
	}
	RigTargetStatus status={0};
	snprintf(status.instance,sizeof(status.instance),"%s",xml_attr((XmlNode*)s->activeRigInstance,"name",""));
	snprintf(status.joint,sizeof(status.joint),"%s",xml_attr(tip,"name",""));
	status.target=goal; status.error=fabsf(requested-distance);
	status.reachable=requested<=upper+lower+RIG_EPSILON && requested>=fabsf(upper-lower)-RIG_EPSILON;
	DA_PUSH(s->rigTargets,s->nrigTargets,s->crigTargets,status);
	if(!status.reachable){
		char key[160]; snprintf(key,sizeof(key),"ik-reach:%s:%s",status.instance,status.joint);
		scene_warn_once(key,"IK %s:%s cannot reach: goal is %.1f cm from the chain root, reach is %.1f..%.1f cm (%.1f cm off). "
			"Limb offsets are body-frame cm (X left, Y back, Z up) from the rig's REST pose, not from where the limb hangs now; "
			"use target=\"x y z\" for a world point",status.instance,status.joint,requested*CM_PER_METRE,
			fabsf(upper-lower)*CM_PER_METRE,(upper+lower)*CM_PER_METRE,status.error*CM_PER_METRE);
	}
}

static void collect_negative_boxes(Scene *s, XmlNode *parent, mat4 parentM){
	for(int i=0;i<parent->nkids;i++){
		XmlNode *n=parent->kids[i];
		vec3 pos=cvt3ds(s,xml_attr_v3_cm(n,"pos",v3(0,0,0)));
		vec3 rot=cvt3ds(s,xml_attr_v3(n,"rot",v3(0,0,0)));
		vec3 scl=xml_attr_v3(n,"scale",v3(1,1,1));
		vec3 pvt=xml_attr_v3_cm(n,"pivotOffset",v3(0,0,0));
		mat4 Tp=mat4_translate(pvt), Tn=mat4_translate(v3(-pvt.x,-pvt.y,-pvt.z));
		mat4 local=mat4_mul(mat4_translate(pos),
			mat4_mul(Tp,mat4_mul(mat4_rot_xyz(rot),mat4_mul(Tn,mat4_scale(scl)))));
		mat4 M;
		apply_camera_transform(s,n,parentM,local,vadd(pos,pvt),&M,mat4_identity(),mat4_identity(),NULL);
		if(!strcmp(n->tag,"window")){
			window_spec_t w;
			if(window_spec(n,&w)){
				if(w.cutWalls){
					negative_profile_t p={M,w.outer,w.cutDepth};
					DA_PUSH(s->negativeProfiles,s->nnegativeProfiles,s->cnegativeProfiles,p);
					memset(&w.outer,0,sizeof(w.outer));
				}
				window_spec_free(&w);
			}
		} else if(!strcmp(n->tag,"door")){
			door_spec_t d;
			if(door_spec(n,&d)){
				if(d.frame.cutWalls){
					negative_profile_t p={M,d.frame.outer,d.frame.cutDepth};
					DA_PUSH(s->negativeProfiles,s->nnegativeProfiles,s->cnegativeProfiles,p);
					memset(&d.frame.outer,0,sizeof(d.frame.outer));
				}
				door_spec_free(&d);
			}
		} else if(!strcmp(n->tag,"bool-negative-box")){
			NegativeBox b={M,cvt3ds_sz(s,xml_attr_v3_cm(n,"size",v3(1,1,1)))};
			DA_PUSH(s->negativeBoxes,s->nnegativeBoxes,s->cnegativeBoxes,b);
		} else if(!strcmp(n->tag,"bool-negative-arch")){
			NegativeArch a;
			a.transform=M;
			a.width=xml_attr_f_cm(n,"width",1.0f);
			a.height=xml_attr_f_cm(n,"height",1.5f);
			a.depth=xml_attr_f_cm(n,"depth",xml_attr_f_cm(n,"size_z",0.3f));
			DA_PUSH(s->negativeArches,s->nnegativeArches,s->cnegativeArches,a);
		} else if(!strcmp(n->tag,"bool-negative-cylinder")){
			NegativeCylinder c;
			c.transform=M;
			c.radius=xml_attr_f_cm(n,"radius",0.5f);
			c.depth=xml_attr_f_cm(n,"depth",xml_attr_f_cm(n,"size_z",0.3f));
			DA_PUSH(s->negativeCylinders,s->nnegativeCylinders,s->cnegativeCylinders,c);
		} else if(!strcmp(n->tag,"group")){
			collect_negative_boxes(s,n,M);
		} else if(!strcmp(n->tag,"prefab")){
			const char *source=xml_attr(n,"source",NULL);
			XmlNode *proot=source?load_prefab(s,source):NULL;
			if(proot) collect_negative_boxes(s,proot,M);
		}
	}
}

static void parse_material_tag(Scene *s, XmlNode *n);
static void parse_prefab_material(Scene *s, XmlNode *n);

static void parse_prefab(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)parentM; (void)pos; (void)rot; (void)shin; (void)castsShadow; (void)renderable; (void)unlit;
	const char *source=xml_attr(n,"source",NULL);
	if(!source) return;
	XmlNode *proot=load_prefab(s,source);
	if(!proot){ scene_issue(s,SCENE_ISSUE_ERROR,"prefab",node_file(s,n),n->line,"prefab not found: %s",source); return; }
	/* A character file carries its own materials; a scene restyles one by defining the same id. */
	for(int i=0;i<proot->nkids;i++) if(!strcmp(proot->kids[i]->tag,"material")) parse_prefab_material(s,proot->kids[i]);
	void *oldRigInstance=s->activeRigInstance,*oldRigPose=s->activeRigPose,*oldRigRoot=s->activeRigRoot;
	s->activeRigInstance=n; s->activeRigRoot=proot; s->activeRigPose=rig_pose_for_instance(s,n);
	vec3 travel=v3(0,0,0);
	XmlNode *timeline=rig_timeline_pose(s,n,proot,(XmlNode*)s->activeRigPose,&travel);
	if(timeline) s->activeRigPose=timeline;
	/* A gait carries the instance through its body frame; its scene record travels with it. */
	if(vlen(travel)>0){
		M=mat4_mul(M,mat4_translate(vscale(travel,1.0f/CM_PER_METRE)));
		if(s->activeRecord>=0 && s->records[s->activeRecord].node==n) s->records[s->activeRecord].transform=M;
	}
	const char *name=xml_attr(n,"name",NULL);
	if(name){
		InstanceDef inst; memset(&inst,0,sizeof(inst));
		strncpy(inst.name,name,31); snprintf(inst.ref,sizeof(inst.ref),"%s",source);
		inst.transform=M; inst.rotMatrix=R;
		DA_PUSH(s->instances,s->ninstances,s->cinstances,inst);
	}
	int oldTintActive=s->prefabTintActive;
	vec3 oldTint=s->prefabTint;
	const char *oldScreenImage=s->activeScreenImage;
	const char *screenImage=xml_attr(n,"screenImage",NULL);
	if(screenImage) s->activeScreenImage=screenImage;
	if(xml_attr(n,"color",NULL)){
		s->prefabTintActive=1;
		s->prefabTint=color;
	}

	int arrayCount=1;
	vec3 arrayTrans=v3(0,0,0), arrayRot=v3(0,0,0);
	for(int k=0;k<n->nkids;k++){
		if(!strcmp(n->kids[k]->tag,"array")){
			XmlNode *arr=n->kids[k];
			arrayCount=xml_attr_i(arr,"count",1);
			arrayTrans=xml_attr_v3_cm(arr,"translation",v3(0,0,0));
			arrayRot=xml_attr_v3(arr,"rotation",v3(0,0,0));
			break;
		}
	}
	for(int step=0;step<arrayCount;step++){
		vec3 off=vscale(arrayTrans,(float)step);
		vec3 r=vscale(arrayRot,(float)step);
		mat4 stepM=mat4_mul(M,mat4_mul(mat4_translate(off),mat4_rot_xyz(r)));
		s->nrigRotations=0;
		XmlNode *pose=(XmlNode*)s->activeRigPose;
		if(pose) for(int i=0;i<pose->nkids;i++) if(!strcmp(pose->kids[i]->tag,"ik") &&
			!rig_ik_for_tip(proot,n,rig_ik_tip_name(proot,pose->kids[i]))) rig_solve_ik(s,pose->kids[i],proot,stepM);
		for(int i=0;i<n->nkids;i++) if(!strcmp(n->kids[i]->tag,"ik")) rig_solve_ik(s,n->kids[i],proot,stepM);
		s->prefabDepth++;
		parse_nodes(s, proot, stepM, R);
		s->prefabDepth--;
	}
	s->nrigRotations=0;
	s->activeRigInstance=oldRigInstance; s->activeRigPose=oldRigPose; s->activeRigRoot=oldRigRoot;
	xml_free(timeline);

	s->prefabTintActive=oldTintActive;
	s->prefabTint=oldTint;
	s->activeScreenImage=oldScreenImage;
}

/* Doom 3 lights are boxes with a hard edge, which is what lets it cull by light bounds; here the box is
   derived from the falloff. A light with falloff stops where its contribution, intensity / (1 + d / radius)^2, has fallen to
   LIGHT_CUTOFF: a strong lamp reaches far, a weak one lights only what stands near it, and neither is
   lit, shadowed or drawn for beyond that. A light without falloff (radius 0) has no range. */
#define LIGHT_CUTOFF 0.05f
#define LIGHT_MIN_RANGE_RADII 1.0f
static float light_default_range(float intensity,float radius){
	if(radius<=0 || intensity<=0) return 0;
	return fmaxf(LIGHT_MIN_RANGE_RADII,sqrtf(intensity/LIGHT_CUTOFF)-1.0f)*radius;   /* metres, like radius */
}

static void parse_light(Scene *s, XmlNode *n, mat4 M, mat4 R, mat4 parentM, vec3 pos, vec3 rot, vec3 color, float shin, int castsShadow, int renderable, int unlit){
	(void)R; (void)parentM; (void)pos; (void)rot; (void)color; (void)shin; (void)castsShadow; (void)renderable; (void)unlit;
	Light L={0};
	L.pos=mat4_xform_point(M,v3(0,0,0));
	if(s->wrapRadius!=0) L.pos=mat4_xform_point(s->wrapM,wrap_point(mat4_xform_point(s->wrapInv,L.pos),s->wrapRadius));
	L.color=xml_attr_v3(n,"color",v3(1,1,1));
	L.intensity=xml_attr_f(n,"intensity",1.0f);
	L.radius=xml_attr_f_cm(n,"radius",0.0f);
	L.range=fmaxf(xml_attr_f_cm(n,"range",light_default_range(L.intensity,L.radius)),0.0f);
	L.castsShadow=xml_attr_i(n,"castShadows",1);
	DA_PUSH(s->lights,s->nlights,s->clights,L);
}

static const struct {
	const char *tag;
	shape_parser_fn parse;
} shape_parsers[] = {
	{ "box",      parse_box },
	{ "rect",     parse_rect },
	{ "circle",   parse_circle },
	{ "ellipse",  parse_ellipse },
	{ "star",     parse_star },
	{ "shape",    parse_shape_node },
	{ "mesh",     parse_mesh },
	{ "generator", parse_generator },
	{ "model",    parse_model },
	{ "surface",  parse_surface },
	{ "screen",   parse_screen },
	{ "decal",    parse_decal },
	{ "sphere",   parse_sphere },
	{ "cylinder", parse_cylinder },
	{ "prism",    parse_prism },
	{ "cone",     parse_cone },
	{ "pyramid",  parse_cone },
	{ "torus",    parse_torus },
	{ "arch",     parse_arch },
	{ "window",   parse_window },
	{ "door",     parse_door },
	{ "capsule",  parse_capsule },
	{ "ellipsoid", parse_ellipsoid },
	{ "bone",     parse_bone },
	{ "hub",      parse_bone },
	{ "spine",    parse_bone },
	{ "tail",     parse_bone },
	{ "limb",     parse_bone },
	{ "collarbone", parse_bone },
	{ "palm",     parse_bone },
	{ "ankle",    parse_bone },
	{ "digit",    parse_bone },
	{ "group",    parse_group },
	{ "light",    parse_light },
	{ "prefab",   parse_prefab },
	{ "wall",     parse_wall },
	{ "floor",    parse_floor },
	{ "line",     parse_line },
	{ "route",    parse_route },
	{ "locator",  parse_locator },
	{ "dummy",    parse_dummy },
	{ "lathe",    parse_lathe },
	{ "loft",     parse_loft },
};

static void sample_transform_keys(Scene *s,XmlNode *n,vec3 *pos,vec3 *rot,vec3 *scale){
	vec3 prevPos=v3(0,0,0),prevRot=v3(0,0,0),prevScale=v3(1,1,1);
	vec3 sampledPos=prevPos,sampledRot=prevRot,sampledScale=prevScale;
	float previous=0;
	int count=0,sampled=0;
	for(int i=0;i<n->nkids;i++){
		XmlNode *key=n->kids[i];
		if(strcmp(key->tag,"transform-key")) continue;
		const char *ts=xml_attr(key,"t",NULL),*ps=xml_attr(key,"pos",NULL),*rs=xml_attr(key,"rot",NULL),
			*ss=xml_attr(key,"scale",NULL),*es=xml_attr(key,"ease","linear");
		char *end=NULL;
		float t=ts?strtof(ts,&end):-1;
		int hasTime=end&&end!=ts;
		while(end&&isspace((unsigned char)*end)) end++;
		int ease=reel_ease_find(es);
		vec3 nextPos=prevPos,nextRot=prevRot,nextScale=prevScale;
		int valid=hasTime&&!*end&&isfinite(t)&&t>=0&&(!count||t>previous)&&ease>=0&&
			!key->nkids&&read_vec3_exact(ps,&nextPos)&&read_vec3_exact(rs,&nextRot)&&read_vec3_exact(ss,&nextScale)&&
			nextScale.x>SURFACE_EPSILON&&nextScale.y>SURFACE_EPSILON&&nextScale.z>SURFACE_EPSILON;
		if(!valid){
			scene_issue(s,SCENE_ISSUE_ERROR,"transform-key",node_file(s,key),key->line,
				"<transform-key> needs increasing nonnegative times, valid vector offsets, positive scale and a known ease");
			continue;
		}
		if(t==0||scene_clock(s)>=t){
			sampledPos=nextPos; sampledRot=nextRot; sampledScale=nextScale;
		}else if(!sampled){
			float u=fminf(1,fmaxf(0,(scene_clock(s)-previous)/(t-previous)));
			u=reel_ease(ease,u);
			sampledPos=lerp(prevPos,nextPos,u); sampledRot=lerp(prevRot,nextRot,u);
			sampledScale=lerp(prevScale,nextScale,fminf(1,fmaxf(0,u)));
			sampled=1;
		}
		previous=t; prevPos=nextPos; prevRot=nextRot; prevScale=nextScale; count++;
	}
	if(!count) return;
	*pos=vadd(*pos,cvt3ds(s,vscale(sampledPos,1.0f/CM_PER_METRE)));
	*rot=vadd(*rot,cvt3ds(s,sampledRot));
	*scale=v3(scale->x*sampledScale.x,scale->y*sampledScale.y,scale->z*sampledScale.z);
}

/* Material names a scene may use without defining them. Those without a preset keep the shape's own colour. */
static int material_name_known(const char *name){
	static const char *names[]={"wood","concrete","stone","brick","metal","plaster","marble","fabric","bronze","iron","brass","copper",
		"glass","wall","dark_wood","sawdust","floor","ceiling","paper"};
	for(size_t i=0;i<sizeof(names)/sizeof(names[0]);i++) if(!strcmp(names[i],name)) return 1;
	return 0;
}

static void parse_nodes(Scene *s, XmlNode *parent, mat4 parentM, mat4 parentR){
	for(int i=0;i<parent->nkids;i++){
		XmlNode *n=parent->kids[i];
		if(!strcmp(n->tag,"transform-key")) continue;
		int fingers=rig_fingers_enabled(s->activeRigRoot?s->activeRigRoot:s->editRoot,s->activeRigInstance);
		if(!rig_node_enabled(n,fingers)) continue;
		xml_remove_attr(n,"_option_hidden");
		if(!character_volume_enabled(s,n)){ xml_set_attr(n,"_option_hidden","1"); continue; }
		if(!rig_node_enabled(n,0)) xml_set_attr(n,"_finger_active","1");
		void *oldEditNode=s->activeEditNode;
		mat4 oldEditMatrix=s->activeEditMatrix;
		int ownsEditNode=!s->activeEditNode;
		if(ownsEditNode) s->activeEditNode=n;
		int oldIgnore=s->sanityIgnoreActive, oldFloor=s->sanityFloorActive, oldCheck=s->sanityCheckActive, oldHidden=s->hiddenActive;
		s->sanityIgnoreActive |= xml_attr_i(n,"sanityIgnore",0);
		s->hiddenActive |= !xml_attr_i(n,"renderable",1);   /* a group's renderable="0" hides all it holds */
		s->sanityFloorActive |= xml_attr_i(n,"sanityFloor",0);
		s->sanityCheckActive |= xml_attr_i(n,"sanityCheck",0);
		char *tag=n->tag;
		vec3 pos=node_position(s,n);
		vec3 rot=xml_is_bone(n)?v3(0,0,0):cvt3ds(s,xml_attr_v3(n,"rot",v3(0,0,0)));
		vec3 scl=xml_is_bone(n)?v3(1,1,1):xml_attr_v3(n,"scale",v3(1,1,1));
		if(!strcmp(tag,"group") && n->nkids) sample_transform_keys(s,n,&pos,&rot,&scl);
		const char *attach=xml_attr(n,"attach",NULL);
		mat4 attachM=mat4_identity(), attachRmat=mat4_identity();
		if(attach){
			const char *colon=strchr(attach,':');
			if(colon){
				int len=(int)(colon-attach);
				char instName[32]; memcpy(instName,attach,(size_t)(len<31?len:31)); instName[len]=0;
				const char *slot=colon+1;
				for(int k=0;k<s->ninstances;k++){
					if(strcmp(s->instances[k].name,instName)) continue;
					for(int m=0;m<s->nprefabs;m++){
						if(strcmp(s->prefabs[m].ref,s->instances[k].ref)) continue;
						for(int p=0;p<s->prefabs[m].nattaches;p++){
							if(strcmp(s->prefabs[m].attaches[p].name,slot)) continue;
							attachM=mat4_mul(s->instances[k].transform,
								mat4_translate(s->prefabs[m].attaches[p].pos));
							attachRmat=s->instances[k].rotMatrix;
							break;
						}
						break;
					}
					break;
				}
			}
		}
		mat4 baseR=mat4_mul(parentR,attachRmat), localR=mat4_rot_xyz(rot);
		vec3 pvt=xml_attr_v3_cm(n,"pivotOffset",v3(0,0,0));
		mat4 local;
		if(pvt.x!=0.0f||pvt.y!=0.0f||pvt.z!=0.0f){
			mat4 Tp=mat4_translate(pvt);
			mat4 Tn=mat4_translate(v3(-pvt.x,-pvt.y,-pvt.z));
			local=mat4_mul(mat4_translate(pos),mat4_mul(Tp,mat4_mul(localR,mat4_mul(Tn,mat4_scale(scl)))));
		} else local=mat4_mul(mat4_translate(pos),mat4_mul(localR,mat4_scale(scl)));
		mat4 M,R;
		apply_camera_transform(s,n,mat4_mul(parentM,attachM),local,vadd(pos,pvt),&M,baseR,localR,&R);
		if(s->activeRigInstance && (!strcmp(tag,"group") || xml_is_bone(n))){
			const char *name=xml_attr(n,"name",NULL);
			if(name){
				XmlNode *override=rig_override_in((XmlNode*)s->activeRigInstance,name);
				if(!override) override=rig_override_in((XmlNode*)s->activeRigPose,name);
				if(override){
					mat4 turn; M=mat4_mul(M,rig_override_delta(s,n,override,&turn,NULL)); R=mat4_mul(R,turn);
				}
				mat4 extra=rig_rotation(s,n); M=mat4_mul(M,extra); R=mat4_mul(R,extra);
				RigJointWorld world={s->activeRigInstance,n,M};
				DA_PUSH(s->rigJointWorlds,s->nrigJointWorlds,s->crigJointWorlds,world);
			}
		}
		if(ownsEditNode) s->activeEditMatrix=M;
		int oldRecord=s->activeRecord; void *oldSource=s->activeSourceNode;
		if(has_shape_parser(tag) && (!s->prefabDepth || !strcmp(tag,"prefab")) && (strcmp(tag,"shape") || shape_extrudes(n))){
			SceneRecord record={n,oldRecord,M};
			DA_PUSH(s->records,s->nrecords,s->crecords,record);
			s->activeRecord=s->nrecords-1;
		}
		s->activeSourceNode=n;
		const char *matName = xml_attr(n,"material",NULL);
		Material *mat = find_material(s, matName);
		/* An open prefab takes its materials from whichever scene places it. */
		if(matName && !mat && !material_name_known(matName) && !s->prefabDocument)
			scene_issue(s,SCENE_ISSUE_ERROR,"material",node_file(s,n),n->line,"<%s> uses undefined material '%s'",tag,matName);
		s->activeRamp = mat ? mat->ramp : -1;
		vec3 color = xml_attr(n,"color",NULL) || !mat ? xml_attr_v3(n,"color",v3(0.8f,0.8f,0.8f)) : mat->color;   /* the shape's own colour wins */
		int tint=xml_attr_i(n,"tint",0);
		if(s->prefabTintActive && tint) color=s->prefabTint;
		float shin = mat? mat->shininess : xml_attr_f(n,"shininess",8.0f);
		s->activeSpecular=xml_attr_f(n,"specular",mat?mat->specular:DEFAULT_SPECULAR);
		s->activeMetallic=fminf(fmaxf(xml_attr_f(n,"metallic",mat?mat->metallic:0.0f),0.0f),1.0f);
		int castsShadow = xml_attr_i(n,"castShadow",1);
		int renderable = xml_attr_i(n,"renderable",1);
		int unlit = xml_attr_i(n,"unlit",0);
		read_gradient(s,n,&s->activeGradient);   /* colour without vertex painting: see gradient_t */
		if(!s->activeGradient.on && mat && mat->gradient.on) s->activeGradient=mat->gradient;   /* a material's gradient applies unless the shape sets its own */
		s->nactiveMaps=read_maps(s,n,s->activeMaps);   /* and its maps, unless the shape has its own */
		if(!s->nactiveMaps && mat){ s->nactiveMaps=mat->nmaps; memcpy(s->activeMaps,mat->maps,sizeof(map_t)*(size_t)mat->nmaps); }

		for(int j=0;j<(int)(sizeof(shape_parsers)/sizeof(shape_parsers[0]));j++){
			if(!strcmp(tag, shape_parsers[j].tag)){
				shape_parsers[j].parse(s, n, M, R, parentM, pos, rot, color, shin, castsShadow, renderable, unlit);
				break;
			}
		}
		s->sanityIgnoreActive=oldIgnore;
		s->hiddenActive=oldHidden;
		s->sanityFloorActive=oldFloor;
		s->sanityCheckActive=oldCheck;
		s->activeRecord=oldRecord; s->activeSourceNode=oldSource;
		s->activeEditNode=oldEditNode;
		s->activeEditMatrix=oldEditMatrix;
	}
}

/* ---------------------------------------------- Top-level scene tags ------ */

typedef void (*scene_tag_parser_fn)(Scene *s, XmlNode *n);

/* Sample in scene time so a seek, a reel cut and a direct render agree. */
static void sample_camera_keys(Scene *s, XmlNode *n, Camera *cam){
  float start=0;
  bool first=true;
  for(int i=0;i<n->nkids;i++){
    XmlNode *key=n->kids[i];
    if(strcmp(key->tag,"key")) continue;
    float end=xml_attr_f(key,"t",-1);
    if(!isfinite(end) || end<0 || (!first && end<=start)){
      scene_issue(s,SCENE_ISSUE_ERROR,"camera",node_file(s,key),key->line,"camera %s needs increasing nonnegative key times, got %g after %g",cam->name,end,start);
      continue;
    }
    float u=end==start ? 1 : fminf(1,fmaxf(0,(scene_clock(s)-start)/(end-start)));
    if(xml_attr_i(key,"ease",0)) u=u*u*(3-2*u);
    if(xml_attr(key,"pos",NULL)) cam->pos=lerp(cam->pos,cvt3ds(s,xml_attr_v3_cm(key,"pos",v3(0,0,0))),u);
    if(xml_attr(key,"look",NULL)) cam->look=lerp(cam->look,cvt3ds(s,xml_attr_v3_cm(key,"look",v3(0,0,0))),u);
    cam->fov+=(xml_attr_f(key,"fov",cam->fov)-cam->fov)*u;
    first=false;
    start=end;
  }
}

static void parse_camera_tag(Scene *s, XmlNode *n){
	Camera cam={0}; snprintf(cam.name,sizeof(cam.name),"%s",xml_attr(n,"name","Camera1"));
	strncpy(cam.comment, xml_attr(n,"comment",""), 63);
	cam.pos = cvt3ds(s,xml_attr_v3_cm(n,"pos", s->ncameras>0 ? cvt3ds_inv(s,s->camPos) : (s->convention3dsMax?v3(0,-3.0f,1.6f):v3(0,1.6f,5))));
	cam.look = cvt3ds(s,xml_attr_v3_cm(n,"look", s->ncameras>0 ? cvt3ds_inv(s,s->camLook) : (s->convention3dsMax?v3(0,1.0f,1.2f):v3(0,1.2f,0))));
	cam.fov = xml_attr_f(n,"fov",60.0f);
	cam.ortho = xml_attr_f(n,"ortho",0.0f)*0.01f;   /* orthographic: the view's height in cm */
	{ int w=0,h=0; const char *size=xml_attr(n,"size",NULL); if(size && sscanf(size,"%d %d",&w,&h)==2 && w>0 && h>0){ cam.width=w; cam.height=h; } }
	snprintf(cam.follow,sizeof(cam.follow),"%s",xml_attr(n,"follow",""));
	sample_camera_keys(s,n,&cam);
	for(int i=0;i<n->nkids;i++) if(!strcmp(n->kids[i]->tag,"transform")){
		CameraTransform x={0};
		strncpy(x.target,xml_attr(n->kids[i],"target",""),31);
		x.pos=cvt3ds(s,xml_attr_v3_cm(n->kids[i],"pos",v3(0,0,0)));
		x.rot=cvt3ds(s,xml_attr_v3(n->kids[i],"rot",v3(0,0,0)));
		x.scale=xml_attr_v3(n->kids[i],"scale",v3(1,1,1));
		if(x.target[0]) DA_PUSH(cam.transforms,cam.ntransforms,cam.ctransforms,x);
	}
	DA_PUSH(s->cameras,s->ncameras,s->ccameras,cam);
	if(s->ncameras==1){
		s->camPos=cam.pos; s->camLook=cam.look; s->camFov=cam.fov; s->camOrtho=cam.ortho;
		snprintf(s->activeCamera,sizeof(s->activeCamera),"%s",cam.name);
	}
}

static const struct { const char *id; vec3 color; } preset_bgs[] = {
	{ "midnight", {0.02f,0.03f,0.07f} },
	{ "twilight", {0.06f,0.05f,0.10f} },
	{ "dusk",     {0.08f,0.10f,0.14f} },
	{ "dawn",     {0.16f,0.10f,0.14f} },
	{ "overcast", {0.25f,0.27f,0.30f} },
	{ "noon",     {0.40f,0.48f,0.64f} },
	{ "neutral",  {0.18f,0.20f,0.24f} },
	{ "black",    {0.00f,0.00f,0.00f} },
};
static const int npreset_bgs = (int)(sizeof(preset_bgs)/sizeof(preset_bgs[0]));

/* A ramp is 16 "r g b" shades, dark to light; the shader picks one by lighting instead of shading the colour. */
static int parse_material_ramp(Scene *s, XmlNode *n, const char *text){
	MaterialRamp ramp={0}; const char *cursor=text; int count=0;
	for(;;){
		char *end; float v=strtof(cursor,&end);
		if(end==cursor) break;
		if(count<MATERIAL_RAMP_SHADES*3) (&ramp.shade[count/3].x)[count%3]=v;
		count++; cursor=end;
	}
	while(*cursor==' '||*cursor=='\t'||*cursor=='\n'||*cursor=='\r') cursor++;
	if(count!=MATERIAL_RAMP_SHADES*3 || *cursor){
		scene_issue(s,SCENE_ISSUE_ERROR,"material",node_file(s,n),n->line,"<material id=\"%s\"> ramp needs %d shades of \"r g b\" (%d numbers), got %d%s",
			xml_attr(n,"id","mat"),MATERIAL_RAMP_SHADES,MATERIAL_RAMP_SHADES*3,count,*cursor?" and trailing text":"");
		return -1;
	}
	DA_PUSH(s->ramps,s->nramps,s->cramps,ramp);
	return s->nramps-1;
}

/* A shape's or material's gradient: the gradientFrom/gradientTo/gradientAxis attributes (the bounding box along an
   axis), or a <gradient> child with the whole gizmo (gradient_t):
     <gradient from to axis="x|y|z"/>                  the local bounding box along an axis
     <gradient from to type="line|radial" start end/>  a line, or a radius, between two local points (cm)
     <gradient from to type="uv" tile="tu tv" offset/>  g = u*tu + v*tv + offset over a surface's parameters
   with repeat="1" (the coordinate wraps), edge="e" (a hard step at e, 0..1) and power="p" on any of them. */
static const char *gradient_types[]={"box","line","radial","uv"};

static void read_gradient(Scene *s, XmlNode *n, gradient_t *g){
	*g=gradient_default();
	const char *axis=xml_attr(n,"gradientAxis","y");
	g->on=xml_attr(n,"gradientFrom",NULL)!=NULL || xml_attr(n,"gradientTo",NULL)!=NULL;
	g->from=xml_attr_v3(n,"gradientFrom",g->from); g->to=xml_attr_v3(n,"gradientTo",g->to);
	XmlNode *c=NULL;
	for(int i=0;i<n->nkids && !c;i++) if(!strcmp(n->kids[i]->tag,"gradient") || (!strcmp(n->kids[i]->tag,"map") && !strcmp(xml_attr(n->kids[i],"type",""),"gradient"))) c=n->kids[i];
	if(c){
		if(g->on) scene_issue(s,SCENE_ISSUE_WARNING,"gradient",node_file(s,c),c->line,"<%s> has both gradientFrom/gradientTo and a <gradient>; the element wins",n->tag);
		g->on=1;
		g->from=xml_attr_v3(c,"from",v3(1,1,1)); g->to=xml_attr_v3(c,"to",v3(1,1,1));
		axis=xml_attr(c,"axis","y");
		const char *type=!strcmp(c->tag,"map")?xml_attr(c,"mapping","box"):xml_attr(c,"type","box"); g->type=-1;   /* a <map type="gradient"> names its gizmo by mapping */
		for(int k=0;k<(int)(sizeof(gradient_types)/sizeof(gradient_types[0]));k++) if(!strcmp(type,gradient_types[k])) g->type=k;
		if(g->type<0){ scene_issue(s,SCENE_ISSUE_ERROR,"gradient",node_file(s,c),c->line,"<gradient type=\"%s\">: the type is box, line, radial or uv",type); g->type=GRADIENT_BOX; }
		int gotStart=xml_attr(c,"start",NULL)!=NULL, gotEnd=xml_attr(c,"end",NULL)!=NULL;
		g->start=xml_attr_v3_cm(c,"start",v3(0,0,0)); g->end=xml_attr_v3_cm(c,"end",v3(0,1,0));
		float tu=0,tv=1; sscanf(xml_attr(c,"tile","0 1"),"%f %f",&tu,&tv); g->tileU=tu; g->tileV=tv;
		g->offset=xml_attr_f(c,"offset",0.0f);
		g->repeat=xml_attr_i(c,"repeat",0);
		g->mirror=xml_attr_i(c,"mirror",0);
		g->edge=xml_attr_f(c,"edge",0.0f);
		g->power=xml_attr_f(c,"power",1.0f);
		if((g->type==GRADIENT_LINE||g->type==GRADIENT_RADIAL) && (!gotStart||!gotEnd||vlen(vsub(g->end,g->start))<1e-6f))
			scene_issue(s,SCENE_ISSUE_ERROR,"gradient",node_file(s,c),c->line,"<gradient type=\"%s\"> needs distinct start and end points",type);
		if(g->edge<0||g->edge>=1) scene_issue(s,SCENE_ISSUE_ERROR,"gradient",node_file(s,c),c->line,"<gradient edge=\"%g\">: the edge lies in 0..1",g->edge);
		if(g->power<=0){ scene_issue(s,SCENE_ISSUE_ERROR,"gradient",node_file(s,c),c->line,"<gradient power=\"%g\">: the power must be positive",g->power); g->power=1; }
	}
	if(g->on && axis[0]!='x'&&axis[0]!='y'&&axis[0]!='z')
		scene_issue(s,SCENE_ISSUE_ERROR,"gradient",node_file(s,c?c:n),(c?c:n)->line,"<%s> gradient axis must be x, y or z, not '%s'",c?"gradient":n->tag,axis);
	g->axis=(axis[0]=='x'||axis[0]=='z')?axis[0]:'y';
}

/* <map> children of a shape or material: procedural textures placed by a gizmo (see map_t). */
static const char *map_types[MAP_TYPES]={"noise","checker","bricks"};
static const char *mappings[MAPPINGS]={"object","box","uv","x","y","z"};
static int read_maps(Scene *s, XmlNode *n, map_t *out){
	int count=0;
	for(int i=0;i<n->nkids;i++){
		XmlNode *c=n->kids[i];
		if(strcmp(c->tag,"map") || !strcmp(xml_attr(c,"type",""),"gradient")) continue;   /* type="gradient" is <gradient> */
		if(count>=MAP_MAX){ scene_issue(s,SCENE_ISSUE_ERROR,"map",node_file(s,c),c->line,"<%s> stacks more than %d maps",n->tag,MAP_MAX); break; }
		map_t m={0};
		const char *type=xml_attr(c,"type","noise"); m.type=-1;
		for(int k=0;k<MAP_TYPES;k++) if(!strcmp(type,map_types[k])) m.type=k;
		if(m.type<0){ scene_issue(s,SCENE_ISSUE_ERROR,"map",node_file(s,c),c->line,"<map type=\"%s\">: the type is noise, checker, bricks or gradient",type); continue; }
		const char *mapping=xml_attr(c,"mapping",m.type==MAP_NOISE?"object":"box"); m.mapping=-1;
		for(int k=0;k<MAPPINGS;k++) if(!strcmp(mapping,mappings[k])) m.mapping=k;
		if(m.mapping<0){ scene_issue(s,SCENE_ISSUE_ERROR,"map",node_file(s,c),c->line,"<map mapping=\"%s\">: the mapping is object, box, uv, x, y or z",mapping); m.mapping=MAPPING_BOX; }
		m.from=xml_attr_v3(c,"from",v3(1,1,1)); m.to=xml_attr_v3(c,"to",v3(1,1,1));
		/* size: the pattern's period (a noise's feature size, a brick's length height depth), cm; uv mapping: in u, v */
		float a=0,b=0,d=0; int got=sscanf(xml_attr(c,"size",m.mapping==MAPPING_UV?"1":"20"),"%f %f %f",&a,&b,&d);
		if(got<2) b=a; if(got<3) d=a;
		float unit=m.mapping==MAPPING_UV?1.0f:0.01f;
		m.size=v3(a*unit,b*unit,d*unit);
		if(m.size.x<=0||m.size.y<=0||m.size.z<=0){ scene_issue(s,SCENE_ISSUE_ERROR,"map",node_file(s,c),c->line,"<map size>: every period must be positive"); m.size=v3(0.2f,0.2f,0.2f); }
		m.offset=xml_attr_v3_cm(c,"offset",v3(0,0,0));
		m.octaves=xml_attr_i(c,"octaves",3); if(m.octaves<1) m.octaves=1; if(m.octaves>6) m.octaves=6;
		m.power=xml_attr_f(c,"power",1.0f); if(m.power<=0){ scene_issue(s,SCENE_ISSUE_ERROR,"map",node_file(s,c),c->line,"<map power>: positive"); m.power=1; }
		m.bump=xml_attr_f(c,"bump",0.0f)*0.01f;     /* cm: how far amount 1 stands out */
		m.mortar=xml_attr_f(c,"mortar",1.0f)*0.01f;
		m.bond=xml_attr_f(c,"bond",0.5f);
		m.vary=xml_attr_f(c,"vary",0.0f);
		m.seed=xml_attr_f(c,"seed",0.0f);
		out[count++]=m;
	}
	return count;
}

static void read_material(Scene *s, XmlNode *n, Material *m){
	strncpy(m->id, xml_attr(n,"id","mat"), 31);
	m->color = xml_attr_v3(n,"color",v3(0.8f,0.8f,0.8f));
	m->shininess = xml_attr_f(n,"shininess",8.0f);
	m->specular = xml_attr_f(n,"specular",DEFAULT_SPECULAR);
	m->metallic = fminf(fmaxf(xml_attr_f(n,"metallic",0.0f),0.0f),1.0f);
	const char *ramp=xml_attr(n,"ramp",NULL);
	m->ramp = ramp ? parse_material_ramp(s,n,ramp) : -1;
	read_gradient(s,n,&m->gradient);
	m->nmaps=read_maps(s,n,m->maps);
}

static int material_equal(const Scene *s, const Material *a, const Material *b){
	if(vlen(vsub(a->color,b->color))>MATERIAL_EPSILON || fabsf(a->shininess-b->shininess)>MATERIAL_EPSILON || fabsf(a->specular-b->specular)>MATERIAL_EPSILON || fabsf(a->metallic-b->metallic)>MATERIAL_EPSILON || (a->ramp<0)!=(b->ramp<0)) return 0;
	if(a->ramp>=0) for(int k=0;k<MATERIAL_RAMP_SHADES;k++)
		if(vlen(vsub(s->ramps[a->ramp].shade[k],s->ramps[b->ramp].shade[k]))>MATERIAL_EPSILON) return 0;
	return 1;
}

static void parse_material_tag(Scene *s, XmlNode *n){
	Material m={0}; read_material(s,n,&m);
	DA_PUSH(s->mats,s->nmats,s->cmats,m);
}

/* A prefab's material yields to the scene's definition or an earlier prefab's. It is still read in full, so
   two characters sharing an id do not report ignored attributes; only prefabs that disagree are flagged. */
static void parse_prefab_material(Scene *s, XmlNode *n){
	Material m={0}; read_material(s,n,&m); m.prefabDefined=1;
	Material *existing=find_material(s,m.id);
	if(!existing){ DA_PUSH(s->mats,s->nmats,s->cmats,m); return; }
	if(existing->prefabDefined && !material_equal(s,existing,&m))
		scene_issue(s,SCENE_ISSUE_WARNING,"material",node_file(s,n),n->line,"<material id=\"%s\"> differs from the definition another prefab already loaded; the first definition is used",m.id);
	if(m.ramp>=0) s->nramps--; /* the duplicate's ramp was the last one pushed */
}

static void parse_sun_tag(Scene *s, XmlNode *n){
	Light L={0};
	L.dir = vnorm(cvt3ds(s,xml_attr_v3(n,"dir",v3(1,-1,0))));
	L.color = xml_attr_v3(n,"color",v3(1,1,1));
	L.intensity = xml_attr_f(n,"intensity",1.0f);
	L.radius = 0.0f;
	L.castsShadow = xml_attr_i(n,"castShadows",1);
	L.isDirectional = 1;
	DA_PUSH(s->lights,s->nlights,s->clights,L);
}

static void parse_chardef_tag(Scene *s, XmlNode *n){
	CharDef cd={0};
	strncpy(cd.name,xml_attr(n,"name",""),31);
	cd.height=xml_attr_f_cm(n,"height",1.0f);
	cd.radius=xml_attr_f_cm(n,"radius",0.10f);
	cd.top=xml_attr_f(n,"top",1.0f);
	cd.neck=xml_attr_f(n,"neck",0.75f);
	cd.pelvis=xml_attr_f(n,"pelvis",0.25f);
	cd.feet=xml_attr_f(n,"feet",0.0f);
	DA_PUSH(s->charDefs,s->ncharDefs,s->ccharDefs,cd);
}

vec3 light_to_source(Light *light, vec3 point){
	return light->isDirectional ? vscale(light->dir,-1.0f) : vsub(light->pos,point);
}

static const struct {
	const char *tag;
	scene_tag_parser_fn parse;
} scene_tags[] = {
	{ "camera",     parse_camera_tag },
	{ "material",   parse_material_tag },
	{ "sun",        parse_sun_tag },
	{ "chardef",    parse_chardef_tag },
	{ "shape",      parse_shape_tag },
};

static int has_shape_parser(const char *tag){
	for(int i=0;i<(int)(sizeof(shape_parsers)/sizeof(shape_parsers[0]));i++)
		if(!strcmp(tag,shape_parsers[i].tag)) return 1;
	return 0;
}

static int has_scene_parser(const char *tag){
	for(int i=0;i<(int)(sizeof(scene_tags)/sizeof(scene_tags[0]));i++)
		if(!strcmp(tag,scene_tags[i].tag)) return 1;
	return 0;
}

static int has_modifier_parser(const char *tag){
	for(int i=0;i<(int)(sizeof(modifier_parsers)/sizeof(modifier_parsers[0]));i++)
		if(!strcmp(tag,modifier_parsers[i].tag)) return 1;
	return 0;
}

void scene_visit_node_modifiers(const void *node, void (*visit)(void *, const void *), void *context) {
	const XmlNode *parent = node;
	if (!parent || !visit) return;
	for (int i = 0; i < parent->nkids; i++) {
		const XmlNode *child = parent->kids[i];
		if (has_modifier_parser(child->tag) || !strcmp(child->tag, "fillet"))
			visit(context, child);
	}
}

static void warn_unsupported_tree(Scene *s, XmlNode *n, const char *path, const char *parent){
	scene_issue(s,SCENE_ISSUE_ERROR,"element",path,n->line,"unsupported XML element <%s> in <%s>",n->tag,parent);
	for(int i=0;i<n->nkids;i++) warn_unsupported_tree(s,n->kids[i],path,n->tag);
}

static void warn_unknown_children(Scene *s, XmlNode *parent, const char *path, int root, int prefab){
	for(int i=0;i<parent->nkids;i++){
		XmlNode *n=parent->kids[i];
		int supported=0;
		if(!strcmp(n->tag,"transform-key")) supported=!strcmp(parent->tag,"group");
		else if(!strcmp(n->tag,"let")) supported=root || !strcmp(parent->tag,"group") || xml_is_bone(parent);
		else if(root) supported=has_shape_parser(n->tag) || !strcmp(n->tag,"bool-negative-box") || !strcmp(n->tag,"bool-negative-arch") || !strcmp(n->tag,"bool-negative-cylinder") ||
			(prefab ? (!strcmp(n->tag,"attach") || !strcmp(n->tag,"shape")) : has_scene_parser(n->tag)) || !strcmp(n->tag,"pose") || !strcmp(n->tag,"clip") || !strcmp(n->tag,"capture-profile") || (prefab && (!strcmp(n->tag,"material") || !strcmp(n->tag,"option")));
		else if(!strcmp(parent->tag,"group") || xml_is_bone(parent))
			supported=has_shape_parser(n->tag) || !strcmp(n->tag,"bool-negative-box") || !strcmp(n->tag,"bool-negative-arch") || !strcmp(n->tag,"bool-negative-cylinder") || !strcmp(n->tag,"shape");
		else if(!strcmp(parent->tag,"camera")) supported=!strcmp(n->tag,"transform") || !strcmp(n->tag,"use-pose") || !strcmp(n->tag,"key");
		else if(!strcmp(parent->tag,"pose") || !strcmp(parent->tag,"key")) supported=!strcmp(n->tag,"joint") || !strcmp(n->tag,"ik");
		else if(!strcmp(parent->tag,"capture-profile")) supported=!strcmp(n->tag,"map");
		else if(!strcmp(parent->tag,"layer")) supported=!strcmp(n->tag,"contact");
		else if(!strcmp(parent->tag,"clip")) supported=!strcmp(n->tag,"key");
		else if(!strcmp(n->tag,"gradient") || !strcmp(n->tag,"map")) supported=!strcmp(parent->tag,"material") || has_shape_parser(parent->tag) || !strcmp(parent->tag,"shape");
		else if(!strcmp(parent->tag,"route")) supported=!strcmp(n->tag,"point");
		else if(!strcmp(parent->tag,"decal")) supported=!strcmp(n->tag,"variant");
		else if(!strcmp(parent->tag,"mesh")) supported=!strcmp(n->tag,"v") || !strcmp(n->tag,"f") || has_modifier_parser(n->tag);
		else if(!strcmp(parent->tag,"shape")) supported=!strcmp(n->tag,"v") || !strcmp(n->tag,"fillet") || has_modifier_parser(n->tag);
		else if(!strcmp(parent->tag,"wall")||!strcmp(parent->tag,"floor")||!strcmp(parent->tag,"window")||!strcmp(parent->tag,"door")) supported=0;
		else if(!strcmp(parent->tag,"prefab")) supported=!strcmp(n->tag,"array") || !strcmp(n->tag,"joint") || !strcmp(n->tag,"ik") || !strcmp(n->tag,"gait") || !strcmp(n->tag,"layer") || !strcmp(n->tag,"option");
		else if(has_shape_parser(parent->tag)) supported=has_modifier_parser(n->tag) || !strcmp(n->tag,"fillet");
		if(!supported){
			warn_unsupported_tree(s,n,path,parent->tag);
			continue;
		}
		warn_unknown_children(s,n,path,0,prefab);
	}
}

static void warn_unknown_elements(Scene *s, XmlNode *root, const char *path, int prefab){
	const char *expected=prefab?"prefab":"scene";
	if(strcmp(root->tag,expected)){
		warn_unsupported_tree(s,root,path,"document");
		return;
	}
	warn_unknown_children(s,root,path,1,prefab);
}

/* Pose data applies only in the cameras that select it, and books read per-camera
   text metadata; these attributes are valid even when this load never reads them. */
static const struct { const char *tag; const char *attrs[40]; } deferred_attributes[]={
	{ "option",   { "name", "enabled" } },
	{ "camera",   { "textRect", "textScale" } },
	{ "group",    { "pair" } },
	{ "bone",     { "pair" } },
	{ "limb",     { "pair", "type", "bend", "phase" } },
	{ "use-pose", { "instance", "name" } },
	{ "pose",     { "name", "mirror" } },
	{ "joint",    { "target", "pos", "rot", "aim", "scale" } },
	{ "ik",       { "root", "mid", "tip", "target", "pole", "keepOrientation", "plant", "limb", "offset", "bend", "weight" } },
	{ "clip",     { "name", "length", "loop", "ease" } },
	{ "key",      { "t", "pose", "ease" } },
	{ "layer",    { "pose", "clip", "mocap", "start", "end", "fadeIn", "fadeOut", "weight", "mode", "mask", "mirror", "speed",
	                "loop", "from", "to", "inPlace", "legs", "profile", "rootMotion", "contacts", "hands", "handPose", "ground", "contactWeight", "loopBlend" } },
	{ "capture-profile", { "name", "up", "forward", "referenceFrame", "firstFrame", "contactHeight", "contactSpeed", "contactFade", "floor", "scale" } },
	{ "map", { "role", "source", "target", "rotation", "tip" } },
	{ "contact", { "limb", "start", "end", "fade", "weight", "mode", "offset" } },
	{ "gait",     { "start", "distance", "speed", "stride", "lift", "bounce", "sway", "hipTwist", "spineTwist", "armSwing", "lead", "swing", "ramp", "crouch",
	                "mode", "direction", "footRoll", "armBend", "armOut", "pelvisRoll" } },
};

static int attribute_deferred(const char *tag,const char *name){
	if(name[0]=='_' || !strcmp(name,"generated")) return 1;
	for(size_t i=0;i<sizeof(deferred_attributes)/sizeof(deferred_attributes[0]);i++){
		if(strcmp(deferred_attributes[i].tag,tag)) continue;
		for(int k=0;k<40 && deferred_attributes[i].attrs[k];k++) if(!strcmp(deferred_attributes[i].attrs[k],name)) return 1;
	}
	return 0;
}

static void warn_unused_attributes(Scene *s,XmlNode *n,const char *path){
	if(xml_attr(n,"generated",NULL) || xml_attr(n,"_option_hidden",NULL) || (!rig_node_enabled(n,0) && !xml_attr_i(n,"_finger_active",0))) return;
	for(int i=0;i<n->nattrs;i++) if(!n->attrs[i].used && !attribute_deferred(n->tag,n->attrs[i].name) && ++s->ignoredAttributes)
		scene_issue(s,SCENE_ISSUE_ERROR,"attribute",path,n->line,"<%s> ignores attribute '%s' (unknown, misspelled or overridden)",n->tag,n->attrs[i].name);
	for(int i=0;i<n->nkids;i++) warn_unused_attributes(s,n->kids[i],path);
}

/* Odd crossings of a skew ray mean the point lies inside that closed mesh. */
static int mesh_encloses(const Mesh *m,vec3 p){
	vec3 d=v3(ENCLOSURE_RAY_X,ENCLOSURE_RAY_Y,ENCLOSURE_RAY_Z);
	int crossings=0;
	for(int i=0;i<m->ntris;i++){
		vec3 a=m->verts[m->tris[i].a].pos,b=m->verts[m->tris[i].b].pos,c=m->verts[m->tris[i].c].pos;
		float distance;
		if(ray_intersect_triangle(p,d,a,b,c,ENCLOSURE_EPSILON,&distance) && distance>ENCLOSURE_EPSILON) crossings++;
	}
	return crossings&1;
}

/* A shadow-casting light sealed in a shadow-casting solid (a capped cone shade, a box
   fixture) lights nothing, and the scene silently falls back to ambient. */
static void warn_unlit_scene(Scene *s,const char *path){
	int lights=0;
	for(int l=0;l<s->nlights;l++){
		Light *light=&s->lights[l];
		if(light->intensity>0) lights++;
		if(light->isDirectional || !light->castsShadow) continue;
		for(int i=0;i<s->nobjs;i++){
			SceneObj *o=&s->objs[i];
			vec3 lp=light->pos;   /* only a solid whose bounds hold the light can enclose it */
			if(!o->castsShadow || !o->mesh || lp.x<o->bmin.x || lp.x>o->bmax.x || lp.y<o->bmin.y || lp.y>o->bmax.y || lp.z<o->bmin.z || lp.z>o->bmax.z) continue;
			if(!mesh_encloses(o->mesh,mat4_xform_point(mat4_affine_inverse(o->model),lp))) continue;
			s->enclosedLights++;
			XmlNode *enclosure=(XmlNode*)o->sourceNode;
			scene_issue(s,SCENE_ISSUE_ERROR,"light",enclosure?node_file(s,enclosure):path,enclosure?enclosure->line:0,
				"light at %.1f %.1f %.1f cm is sealed inside a shadow-casting <%s>; open the shade "
				"(cylinder tube=), move the light below it, or set castShadow=\"0\" on the enclosure",
				light->pos.x*CM_PER_METRE,light->pos.y*CM_PER_METRE,light->pos.z*CM_PER_METRE,
				enclosure?enclosure->tag:"shape");
			break;
		}
	}
	if(!lights && s->nobjs && !s->prefabDocument)
		scene_issue(s,SCENE_ISSUE_ERROR,"light",path,0,"scene has no <light> or <sun>; it is lit by ambient only");
}

/* --------------------------------------------------------------- IO & load */

static int path_has_prefix(const char *path, const char *prefix) {
	if (!path || !prefix) return 0;
	return strncmp(path, prefix, strlen(prefix)) == 0;
}

static bool path_file_exists(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	fclose(f);
	return true;
}

static char* read_file(const char*path){
	char candidate[4096];
	const char *tries[3] = { path, NULL, NULL };
	const char *exe = ui_get_exe_dir();
	if (path && path[0] && exe && exe[0]) {
		char root[4096];
		if (snprintf(root, sizeof(root), "%s/../../", exe) > 0) {
			if (path_has_prefix(path, "apps/scener/")) {
				if (snprintf(candidate, sizeof(candidate), "%s%s", root, path) > 0 && path_file_exists(candidate))
					tries[1] = candidate;
			} else if (path_has_prefix(path, "scenes/") || path_has_prefix(path, "prefabs/")) {
				if (snprintf(candidate, sizeof(candidate), "%sapps/scener/%s", root, path) > 0 && path_file_exists(candidate))
					tries[1] = candidate;
			}
		}
	}
	FILE *f = NULL;
	for (int i = 0; i < 3 && !f; i++) {
		if (!tries[i] || !tries[i][0]) continue;
		f = fopen(tries[i], "rb");
	}
	if (!f) {
		fprintf(stderr,"cannot open %s\n",path);
		return NULL;
	}
	fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET);
	char *buf=malloc((size_t)n+1);
	size_t rd=fread(buf,1,(size_t)n,f); buf[rd]=0; fclose(f);
	return buf;
}

static void scene_clear_view(Scene *s){
	for(int i=0;i<s->nobjs;i++){
		scene_obj_release(&s->objs[i]);
		for(int j=0;j<s->objs[i].nshadowParts;j++) free(s->objs[i].shadowParts[j].verts);
		free(s->objs[i].shadowParts);
	}
	free(s->models); s->models=NULL; s->nmodels=s->cmodels=0;
	free(s->modelPlays); s->modelPlays=NULL; s->nmodelPlays=s->cmodelPlays=0; s->clockRead=0;
	for(int i=0;i<s->nlights;i++) if(s->svols) shadow_volume_release(&s->svols[i]);
	for(int i=0;i<s->nshapes;i++) shape2d_free(&s->shapes[i]);
	for(int i=0;i<s->nnegativeProfiles;i++) shape2d_free(&s->negativeProfiles[i].profile);
	free(s->negativeProfiles);
	for(int i=0;i<s->ncameras;i++) free(s->cameras[i].transforms);
	free(s->lights); free(s->mats); free(s->ramps); free(s->objs); free(s->maps); free(s->svols); free(s->cameras);
	free(s->instances); free(s->rigRotations); free(s->rigTargets); free(s->rigJointWorlds); free(s->negativeBoxes); free(s->negativeArches);
	free(s->negativeCylinders); free(s->overlayLines); free(s->charDefs); free(s->shapes); free(s->records);
	s->records=NULL; s->nrecords=s->crecords=0; s->activeRecord=-1; s->prefabDepth=0; s->activeSourceNode=NULL;
	s->lights=NULL; s->mats=NULL; s->ramps=NULL; s->nramps=s->cramps=0; s->activeRamp=-1; s->objs=NULL; s->maps=NULL; s->nmaps=s->cmaps=0; s->svols=NULL; s->cameras=NULL;
	s->negativeProfiles=NULL; s->nnegativeProfiles=s->cnegativeProfiles=0;
	s->rigRotations=NULL; s->nrigRotations=s->crigRotations=0;
	s->rigTargets=NULL; s->nrigTargets=s->crigTargets=0;
	s->rigJointWorlds=NULL; s->nrigJointWorlds=s->crigJointWorlds=0;
	s->instances=NULL; s->negativeBoxes=NULL; s->negativeArches=NULL;
	s->negativeCylinders=NULL; s->overlayLines=NULL; s->charDefs=NULL; s->shapes=NULL;
	s->nlights=s->clights=s->nmats=s->cmats=s->nobjs=s->cobjs=0;
	s->nmaps=s->cmaps=0;
	s->ncameras=s->ccameras=s->ninstances=s->cinstances=0;
	s->nnegativeBoxes=s->cnegativeBoxes=s->nnegativeArches=s->cnegativeArches=0;
	s->nnegativeCylinders=s->cnegativeCylinders=s->noverlayLines=s->coverlayLines=0;
	s->ncharDefs=s->ccharDefs=s->nshapes=s->cshapes=0;
	free(s->dragStartModels); free(s->dragObjIndices);
	s->dragStartModels=NULL; s->dragObjIndices=NULL;
	s->ndragStartObjs=0;
}

static void scene_apply_camera(Scene *s,int index);

static void scene_rebuild_view(Scene *s){
	XmlNode *root=(XmlNode*)s->editRoot;
	s->assetError=0;
	XmlNode *sceneRoot=(XmlNode*)s->sceneRoot;
	int prefabMode=s->prefabDocument||s->editDepth;
	void *selected=s->selectedNode;
	char requestedCamera[MAX_CAMERA_NAME]; snprintf(requestedCamera,sizeof(requestedCamera),"%s",s->activeCamera);
	scene_clear_view(s);
	s->camPos=v3(0,1.6f,5); s->camLook=v3(0,1.2f,0); s->camFov=60; s->camOrtho=0;
	s->convention3dsMax=!strcmp(xml_attr(sceneRoot,"convention",""),"3dsmax");
	s->duration=fmaxf(0,xml_attr_f(sceneRoot,"duration",0));
	s->worldUp=!s->convention3dsMax&&!strcmp(xml_attr(sceneRoot,"up","y"),"z")?v3(0,0,1):v3(0,1,0);
	s->ambient=v3(0.12f,0.12f,0.14f); s->bg=v3(0.08f,0.10f,0.14f);
	s->aoRadius=SCENE_AO_RADIUS; s->aoStrength=1; s->aoDirect=0;
	if(prefabMode){ s->ambient=v3(0.48f,0.50f,0.56f); s->bg=v3(0.14f,0.16f,0.20f); }
	else {
		s->ambient=xml_attr_v3(root,"ambient",s->ambient);
		s->skyReflection=fmaxf(xml_attr_f(root,"skyReflection",0.0f),0.0f);
		s->aoRadius=xml_attr_f_cm(root,"aoRadius",SCENE_AO_RADIUS);
		if(!(s->aoRadius>0)) s->aoRadius=SCENE_AO_RADIUS;
		s->aoStrength=fmaxf(xml_attr_f(root,"aoStrength",1.0f),0.0f);
		s->aoDirect=fminf(fmaxf(xml_attr_f(root,"aoDirect",0.0f),0.0f),1.0f);
		const char *bg=xml_attr(root,"background",NULL);
		if(bg){
			if(strchr(bg,' ')) sscanf(bg,"%f %f %f",&s->bg.x,&s->bg.y,&s->bg.z);
			else for(int i=0;i<npreset_bgs;i++) if(!strcmp(preset_bgs[i].id,bg)){ s->bg=preset_bgs[i].color; break; }
		}
	}
	mat4 I=mat4_identity();
	collect_shapes_from_tree(s,root);
	/* Prefabs load once, so their <shape> profiles are gathered again for every rebuilt view. */
	for(int i=0;i<s->nprefabs;i++) collect_shapes_from_tree(s,(XmlNode*)s->prefabs[i].root);
	if(s->editDepth){
		for(int i=0;i<sceneRoot->nkids;i++) if(!strcmp(sceneRoot->kids[i]->tag,"material"))
			parse_material_tag(s,sceneRoot->kids[i]);
	} else if(!s->prefabDocument) for(int i=0;i<root->nkids;i++) for(int j=0;j<(int)(sizeof(scene_tags)/sizeof(scene_tags[0]));j++)
		if(!strcmp(root->kids[i]->tag,scene_tags[j].tag)){ scene_tags[j].parse(s,root->kids[i]); break; }
	if(prefabMode) for(int i=0;i<root->nkids;i++) if(!strcmp(root->kids[i]->tag,"material")) parse_material_tag(s,root->kids[i]);
	if(requestedCamera[0]) for(int i=0;i<s->ncameras;i++) if(!strcmp(s->cameras[i].name,requestedCamera)){
		s->camPos=s->cameras[i].pos; s->camLook=s->cameras[i].look; s->camFov=s->cameras[i].fov; s->camOrtho=s->cameras[i].ortho;
		snprintf(s->activeCamera,sizeof(s->activeCamera),"%s",requestedCamera);
		break;
	}
	collect_negative_boxes(s,root,I);
	s->activeEditNode=NULL;
	parse_nodes(s,root,I,I);
	for(int i=0;i<s->ncameras;i++) if(!strcmp(s->cameras[i].name,s->activeCamera) && s->cameras[i].follow[0]) scene_apply_camera(s,i);
	s->defaultLights=prefabMode && s->nlights==0;
	if(s->defaultLights){
		vec3 bmin={1e30f,1e30f,1e30f},bmax={-1e30f,-1e30f,-1e30f};
		for(int i=0;i<s->nobjs;i++) if(s->objs[i].renderable && s->objs[i].mesh && s->objs[i].mesh->nverts){
			vec3 lo=s->objs[i].bmin,hi=s->objs[i].bmax;
			if(lo.x<bmin.x)bmin.x=lo.x; if(lo.y<bmin.y)bmin.y=lo.y; if(lo.z<bmin.z)bmin.z=lo.z;
			if(hi.x>bmax.x)bmax.x=hi.x; if(hi.y>bmax.y)bmax.y=hi.y; if(hi.z>bmax.z)bmax.z=hi.z;
		}
		if(bmin.x<=bmax.x){
			vec3 c=vscale(vadd(bmin,bmax),0.5f); float sz=vlen(vsub(bmax,bmin));
			if(sz<1.0f) sz=1.0f;
			Light key={.color=v3(1.0f,0.88f,0.76f),.intensity=2.8f,.radius=sz*2.5f,.castsShadow=1};
			key.pos=vadd(c,v3(sz*0.9f,sz*0.8f,sz*1.1f));
			DA_PUSH(s->lights,s->nlights,s->clights,key);
			Light rim={.color=v3(0.68f,0.80f,1.0f),.intensity=1.6f,.radius=sz*2.8f};
			rim.pos=vadd(c,v3(-sz*0.7f,sz*0.9f,-sz*1.0f));
			DA_PUSH(s->lights,s->nlights,s->clights,rim);
		}
	}
	if(!s->ncameras){
		Camera def={0}; snprintf(def.name,sizeof(def.name),"%s","Camera1");
		def.pos=s->camPos; def.look=s->camLook; def.fov=s->camFov; def.ortho=s->camOrtho;
		DA_PUSH(s->cameras,s->ncameras,s->ccameras,def);
	}
	s->svols=calloc((size_t)s->nlights,sizeof(ShadowVolume));
	if(!prefabMode){
		for(int li=0;li<s->nlights;li++) if(!s->lights[li].isDirectional)
			add_lamp_dummy(s,s->lights[li].pos,0.15f,v3(1.0f,0.7f,0.2f),1,NULL);
		for(int ci=0;ci<s->ncameras;ci++){
			Camera *c=&s->cameras[ci];
			add_camera_dummy(s,c->pos,c->look,c->fov,1.0f,v3(0.2f,0.8f,0.2f),2,NULL);
		}
	}
	s->selectedNode=selected;
	s->selectedObj=-1;
	for(int i=0;i<s->nobjs;i++) if(s->objs[i].editNode==selected){ s->selectedObj=i; break; }
	scene_build_all_shadow_volumes(s);
}

static int scene_insert_source_node(Scene *s,XmlNode *node){
	vec3 up=s->worldUp.z==1?v3(0,0,1):v3(0,1,0);
	if(!s->sceneRoot){
		XmlNode *root=xml_new("scene"); s->sceneRoot=s->editRoot=root;
		xml_set_attr(root,"up",up.z==1?"z":"y");
		xml_set_attr_v3(root,"ambient",s->ambient); xml_set_attr_v3(root,"background",s->bg);
		if(s->skyReflection>0){ char v[32]; snprintf(v,sizeof(v),"%.6g",s->skyReflection); xml_set_attr(root,"skyReflection",v); }
		XmlNode *camera=xml_new("camera"); xml_set_attr(camera,"name","Camera1");
		xml_set_attr_v3_cm(camera,"pos",s->camPos); xml_set_attr_v3_cm(camera,"look",s->camLook);
		DA_PUSH(root->kids,root->nkids,root->ckids,camera);
		for(int i=0;i<s->nlights;i++){
			Light *light=&s->lights[i]; XmlNode *n=xml_new(light->isDirectional?"sun":"light");
			xml_set_attr_v3(n,"color",light->color);
			if(light->isDirectional) xml_set_attr_v3(n,"dir",light->dir);
			else xml_set_attr_v3_cm(n,"pos",light->pos);
			char value[WINDOW_VALUE_CAPACITY]; snprintf(value,sizeof(value),"%g",light->intensity);
			xml_set_attr(n,"intensity",value); xml_set_attr(n,"castShadows",light->castsShadow?"1":"0");
			DA_PUSH(root->kids,root->nkids,root->ckids,n);
		}
	}
	/* Legacy Create tools leave mesh-only objects; keep them during a source rebuild. */
	SceneObj *loose=NULL; int nloose=0,cloose=0;
	for(int i=0;i<s->nobjs;i++) if(!s->objs[i].editNode){
		DA_PUSH(loose,nloose,cloose,s->objs[i]); memset(&s->objs[i],0,sizeof(s->objs[i]));
	}
	XmlNode *root=(XmlNode*)s->editRoot; DA_PUSH(root->kids,root->nkids,root->ckids,node);
	s->selectedNode=node; scene_rebuild_view(s);
	for(int i=0;i<nloose;i++) DA_PUSH(s->objs,s->nobjs,s->cobjs,loose[i]);
	free(loose);
	if(nloose) scene_build_all_shadow_volumes(s);
	return 1;
}

static int scene_create_insert(Scene *s,const char *tag,const char *preset,vec3 ground){
	XmlNode *node=xml_new(tag); xml_set_attr(node,"preset",preset);
	window_spec_t w;
	if(!window_spec(node,&w)){ xml_free(node); return 0; }
	vec3 up=s->worldUp.z==1?v3(0,0,1):v3(0,1,0);
	float lift=w.height/2+(w.sill?w.sillHeight-WINDOW_JOIN_OVERLAP:0);
	xml_set_attr_v3_cm(node,"pos",vadd(ground,vscale(up,lift)));
	if(up.z==1) xml_set_attr(node,"rot",WINDOW_Z_UP_ROTATION);
	window_spec_free(&w);
	if(!scene_insert_source_node(s,node)) return 0;
	return 1;
}

int scene_add_character(Scene *s,const char *source,const char *name){
	if(!s||!source||strncmp(source,"pack:",5)||!name||!*name) return 0;
	XmlNode *root=(XmlNode*)s->editRoot;
	void *previous=s->selectedNode;
	char unique[128]; if(snprintf(unique,sizeof(unique),"%s",name)>=(int)sizeof(unique)) return 0;
	for(int suffix=2;;suffix++){
		int found=0;
		for(int i=0;root&&i<root->nkids;i++) if(!strcmp(root->kids[i]->tag,"model") && !strcmp(xml_attr(root->kids[i],"name",""),unique)){ found=1; break; }
		if(!found) break;
		if(snprintf(unique,sizeof(unique),"%s %d",name,suffix)>=(int)sizeof(unique)) return 0;
	}
	XmlNode *node=xml_new("model"); if(!node) return 0;
	xml_set_attr(node,"plugin","character"); xml_set_attr(node,"characters",source);
	xml_set_attr(node,"character",name); xml_set_attr(node,"name",unique);
	if(!scene_insert_source_node(s,node)){ xml_free(node); return 0; }
	if(s->assetError){
		root=(XmlNode*)s->editRoot;
		for(int i=0;root&&i<root->nkids;i++) if(root->kids[i]==node){
			memmove(root->kids+i,root->kids+i+1,(size_t)(root->nkids-i-1)*sizeof(*root->kids)); root->nkids--; break;
		}
		s->selectedNode=previous; scene_rebuild_view(s); xml_free(node); return 0;
	}
	return 1;
}

int scene_create_promo_shape(Scene *s,const char *tag,vec3 ground){
	int screen=!strcmp(tag,"screen");
	const struct { const char *tag,*size,*radius,*outer,*inner,*points,*depth,*bevel; float lift; } presets[]={
		{ "rect",         "100 100", NULL, NULL, NULL, NULL, "20", "2", 0.5f },
		{ "circle",       NULL, "50", NULL, NULL, NULL, "20", "2", 0.5f },
		{ "ellipse",      "100 70", NULL, NULL, NULL, NULL, "20", "2", 0.35f },
		{ "star",         NULL, NULL, "50", "25", "5", "20", "2", 0.5f },
	};
	const int npresets=(int)(sizeof(presets)/sizeof(presets[0]));
	int preset=-1;
	for(int i=0;i<npresets;i++) if(!strcmp(tag,presets[i].tag)){ preset=i; break; }
	if(!screen&&preset<0) return 0;
	XmlNode *node=xml_new(tag);
	vec3 up=s->worldUp.z==1?v3(0,0,1):v3(0,1,0);
	float lift=screen?0.0777f:presets[preset].lift;
	if(preset>=0){
		const char *size=presets[preset].size,*radius=presets[preset].radius;
		if(size) xml_set_attr(node,"size",size);
		if(radius) xml_set_attr(node,"radius",radius);
		if(presets[preset].outer) xml_set_attr(node,"outerRadius",presets[preset].outer);
		if(presets[preset].inner) xml_set_attr(node,"innerRadius",presets[preset].inner);
		if(presets[preset].points) xml_set_attr(node,"points",presets[preset].points);
		XmlNode *extrude=xml_new("extrude"); extrude->parent=node;
		xml_set_attr(extrude,"amount",presets[preset].depth);
		DA_PUSH(node->kids,node->nkids,node->ckids,extrude);
		XmlNode *bevel=xml_new("bevel"); bevel->parent=node;
		xml_set_attr(bevel,"amount",presets[preset].bevel); xml_set_attr(bevel,"bevelSegments","4");
		DA_PUSH(node->kids,node->nkids,node->ckids,bevel);
	} else {
		xml_set_attr(node,"size","7.03 15.54 0.03");
		xml_set_attr(node,"radius","0.98");
	}
	xml_set_attr_v3_cm(node,"pos",vadd(ground,vscale(up,lift)));
	if(up.z==1) xml_set_attr(node,"rot",WINDOW_Z_UP_ROTATION);
	if(screen){ xml_set_attr(node,"color","1 1 1"); xml_set_attr(node,"unlit","1"); xml_set_attr(node,"castShadow","0"); }
	if(!scene_insert_source_node(s,node)) return 0;
	return 1;
}

int scene_create_window(Scene *s,const char *preset,vec3 ground){ return scene_create_insert(s,"window",preset,ground); }
int scene_create_door(Scene *s,const char *preset,vec3 ground){ return scene_create_insert(s,"door",preset,ground); }

static int load_scene_impl(const char *path, Scene *s,int isScreenFeed){
	memset(s,0,sizeof(*s));
	s->isScreenFeed=isScreenFeed;
	s->selectedObj=-1; s->editMode=EDIT_W_MOVE;
	s->activeRamp=-1; s->activeGradient=gradient_default(); s->nactiveMaps=0; s->activeSpecular=DEFAULT_SPECULAR; s->activeMetallic=0;
	s->activeScreenTexture=-1;
	strncpy(s->scenePath,path,sizeof(s->scenePath)-1);
	const char *content=strstr(path,"/scenes/");
	if(!content) content=strstr(path,"\\scenes\\");
	if(!content) content=strstr(path,"/prefabs/");
	if(!content) content=strstr(path,"\\prefabs\\");
	if(content){
		size_t n=(size_t)(content-path);
		if(n>=sizeof(s->assetRoot)) n=sizeof(s->assetRoot)-1;
		memcpy(s->assetRoot,path,n); s->assetRoot[n]=0;
	} else if(!strncmp(path,"scenes/",7)||!strncmp(path,"scenes\\",7)||
		!strncmp(path,"prefabs/",8)||!strncmp(path,"prefabs\\",8)) strcpy(s->assetRoot,".");
	if(!s->assetRoot[0]){
		const char *slash=strrchr(path,'/');
		if(slash){ size_t n=(size_t)(slash-path); if(n>=sizeof(s->assetRoot)) n=sizeof(s->assetRoot)-1; memcpy(s->assetRoot,path,n); s->assetRoot[n]=0; }
	}
	char *buf=read_file(path); if(!buf) return 0;
	XmlNode *root=xml_parse(buf); free(buf);
	if(!root){ fprintf(stderr,"failed to parse %s\n",path); return 0; }
	snprintf(s->description,sizeof(s->description),"%s",xp_comment);
	s->sceneRoot=s->editRoot=root;
	scene_expand_defines(s,root,path);
	scene_resolve_expressions(s,root,path);
	const char *up=xml_attr(root,"up","y");
	if(strcmp(up,"y") && strcmp(up,"z")){ fprintf(stderr,"invalid scene up axis: %s\n",up); scene_free(s); return 0; }
	s->prefabDocument=!strcmp(root->tag,"prefab");
	if(s->prefabDocument) check_prefab_axes(s,root,path);
	warn_unknown_elements(s,root,path,s->prefabDocument);
	rig_expand_segments(root);
	rig_expand_mirrors(root);
	s->sceneRoot=root; s->editRoot=root;
	scene_rebuild_view(s);
	if(s->assetError){ scene_free(s); return 0; }
	xml_attr(root,"up",NULL); xml_attr(root,"convention",NULL); xml_attr(root,"ambient",NULL); xml_attr(root,"background",NULL); xml_attr(root,"skyReflection",NULL);
	xml_attr(root,"aoRadius",NULL); xml_attr(root,"aoStrength",NULL); xml_attr(root,"aoDirect",NULL);
	warn_unused_attributes(s,root,path);
	warn_unlit_scene(s,path);
	for(int i=0;i<s->nprefabs;i++) warn_unused_attributes(s,(XmlNode*)s->prefabs[i].root,s->prefabs[i].path);
	return 1;
}

int load_scene(const char *path,Scene *s){ return load_scene_impl(path,s,0); }

/* A camera with follow="Instance" keeps its pos and look relative to where that instance's root
   joint is over the ground, so it tracks a walking or mocap-driven character. */
static void scene_apply_camera(Scene *s,int index){
	Camera *cam=&s->cameras[index];
	s->camPos=cam->pos; s->camLook=cam->look; s->camFov=cam->fov; s->camOrtho=cam->ortho;
	if(!cam->follow[0]) return;
	for(int i=0;i<s->nrigJointWorlds;i++) if(!strcmp(xml_attr((XmlNode*)s->rigJointWorlds[i].instance,"name",""),cam->follow)){
		vec3 p=mat4_xform_point(s->rigJointWorlds[i].matrix,v3(0,0,0));
		p=vsub(p,vscale(s->worldUp,vdot(p,s->worldUp)));
		s->camPos=vadd(s->camPos,p); s->camLook=vadd(s->camLook,p);
		return;
	}
	fprintf(stderr,"[scener] camera %s follows unknown rig instance %s\n",cam->name,cam->follow); fflush(stderr);
}

void scene_select_camera(Scene *s, const char *name){
	for(int i=0;i<s->ncameras;i++){
		if(!strcmp(s->cameras[i].name,name)){
			char selected[MAX_CAMERA_NAME]; snprintf(selected,sizeof(selected),"%s",s->cameras[i].name);
			if(!strcmp(s->activeCamera,selected)){ scene_apply_camera(s,i); return; }
			snprintf(s->activeCamera,sizeof(s->activeCamera),"%s",selected);
			scene_rebuild_view(s);
			return;
		}
	}
}

static XmlNode *rig_instance_root(Scene *s,XmlNode *instance){
	if(!instance || strcmp(instance->tag,"prefab")) return NULL;
	const char *source=xml_attr(instance,"source",NULL);
	return source?load_prefab(s,source):NULL;
}

static int rig_joint_count_tree(XmlNode *node,int fingers){
	if(!rig_node_enabled(node,fingers)) return 0;
	int count=rig_is_joint(node);
	for(int i=0;i<node->nkids;i++) count+=rig_joint_count_tree(node->kids[i],fingers);
	return count;
}

int scene_rig_joint_count(Scene *s,void *instance){
	XmlNode *root=rig_instance_root(s,(XmlNode*)instance);
	return root?rig_joint_count_tree(root,rig_fingers_enabled(root,instance)):0;
}

static XmlNode *rig_joint_at_tree(XmlNode *node,int *index,int level,int *depth,int fingers){
	if(!rig_node_enabled(node,fingers)) return NULL;
	int isJoint=rig_is_joint(node);
	if(isJoint){
		if(*index==0){ if(depth) *depth=level; return node; }
		(*index)--;
	}
	for(int i=0;i<node->nkids;i++){
		XmlNode *found=rig_joint_at_tree(node->kids[i],index,level+isJoint,depth,fingers);
		if(found) return found;
	}
	return NULL;
}

void *scene_rig_joint_at(Scene *s,void *instance,int index,int *depth){
	XmlNode *root=rig_instance_root(s,(XmlNode*)instance);
	return root && index>=0?rig_joint_at_tree(root,&index,0,depth,rig_fingers_enabled(root,instance)):NULL;
}

int scene_rig_select_joint(Scene *s,void *instance,void *joint){
	XmlNode *in=(XmlNode*)instance,*j=(XmlNode*)joint,*root=rig_instance_root(s,in);
	if(!root || !j || rig_find_joint(root,xml_attr(j,"name",""))!=j) return 0;
	if(!rig_node_enabled(j,rig_fingers_enabled(root,in))){ fprintf(stderr,"[scener] finger joint is disabled: %s\n",xml_attr(j,"name","?")); fflush(stderr); return 0; }
	s->selectedRigInstance=in; s->selectedRigJoint=j; s->selectedNode=in;
	s->selectedObj=-1;
	for(int i=0;i<s->nobjs;i++) if(s->objs[i].editNode==in){ s->selectedObj=i; break; }
	return 1;
}

int scene_rig_joint_world(Scene *s,mat4 *matrix){
	if(!s || !matrix || !s->selectedRigJoint) return 0;
	for(int i=0;i<s->nrigJointWorlds;i++) if(s->rigJointWorlds[i].instance==s->selectedRigInstance &&
		s->rigJointWorlds[i].joint==s->selectedRigJoint){ *matrix=s->rigJointWorlds[i].matrix; return 1; }
	return 0;
}

void scene_set_time(Scene *s,float seconds){
	if(!s || !isfinite(seconds)){ fprintf(stderr,"[scener] rejected scene time %g\n",seconds); fflush(stderr); return; }
	s->time=seconds;
	if(s->clockRead || !s->objs) scene_rebuild_view(s);
	else models_set_time(s);
}

/* One line per posed joint, world centimetres, for checking poses and contacts by number. */
void scene_print_joints(Scene *s,FILE *out){
	fprintf(out,"# time=%g camera=%s  instance joint x y z (cm)\n",s->time,s->activeCamera);
	for(int i=0;i<s->nrigJointWorlds;i++){
		RigJointWorld *j=&s->rigJointWorlds[i];
		vec3 p=vscale(mat4_xform_point(j->matrix,v3(0,0,0)),CM_PER_METRE);
		fprintf(out,"%s %s %.1f %.1f %.1f\n",xml_attr((XmlNode*)j->instance,"name","?"),xml_attr((XmlNode*)j->joint,"name","?"),p.x,p.y,p.z);
	}
}

/* World position (renderer units) of instance's posed joint at the current time. */
int scene_joint_position(Scene *s,const char *instance,const char *joint,vec3 *out){
	for(int i=0;s && i<s->nrigJointWorlds;i++){
		RigJointWorld *j=&s->rigJointWorlds[i];
		if(strcmp(xml_attr((XmlNode*)j->instance,"name",""),instance) || strcmp(xml_attr((XmlNode*)j->joint,"name",""),joint)) continue;
		*out=mat4_xform_point(j->matrix,v3(0,0,0));
		return 1;
	}
	return 0;
}

int scene_locator_position(const Scene *s,const char *name,vec3 *out){
	const SceneRecord *found=NULL;
	for(int i=0;s&&i<s->nrecords;i++){
		const SceneRecord *record=&s->records[i];
		XmlNode *node=record->node;
		if(strcmp(node->tag,"locator")||strcmp(xml_attr(node,"name",""),name)) continue;
		if(found) return 0;
		found=record;
	}
	if(!found) return 0;
	*out=mat4_xform_point(found->transform,v3(0,0,0));
	return 1;
}

static mat4 rig_rest_world(Scene *s,XmlNode *node,XmlNode *root){
	if(!node || node==root) return mat4_identity();
	return mat4_mul(rig_rest_world(s,node->parent,root),xml_node_transform(s,node));
}

int scene_rig_reparent_joint(Scene *s,void *instance,void *joint,const char *parentName){
	XmlNode *in=(XmlNode*)instance,*j=(XmlNode*)joint,*root=rig_instance_root(s,in);
	XmlNode *parent=rig_find_joint(root,parentName);
	if(!root || !j || !parent || rig_find_joint(root,xml_attr(j,"name",""))!=j || j==parent || !j->parent) return 0;
	for(XmlNode *walk=parent;walk;walk=walk->parent) if(walk==j) return 0;
	if(xml_is_bone(j)){ fprintf(stderr,"[scener] bones attach to their XML parent; edit the XML\n"); fflush(stderr); return 0; }
	int scaled=0;
	for(XmlNode *walk=j;walk && walk!=root;walk=walk->parent) scaled|=xml_attr(walk,"scale",NULL)!=NULL;
	for(XmlNode *walk=parent;walk && walk!=root;walk=walk->parent) scaled|=xml_attr(walk,"scale",NULL)!=NULL;
	if(xml_attr(j,"pivotOffset",NULL) || scaled){
		fprintf(stderr,"[scener] reparent requires unscaled joints without pivotOffset\n"); fflush(stderr); return 0;
	}
	mat4 oldWorld=rig_rest_world(s,j,root),newParent=rig_rest_world(s,parent,root);
	mat4 local=mat4_mul(mat4_affine_inverse(newParent),oldWorld);
	vec3 pos=cvt3ds_inv(s,v3(local.m[12],local.m[13],local.m[14]));
	vec3 rot=cvt3ds_inv(s,v3(atan2f(local.m[6],local.m[10])*180/M_PIf,
		asinf(fmaxf(-1,fminf(1,-local.m[2])))*180/M_PIf,atan2f(local.m[1],local.m[0])*180/M_PIf));
	XmlNode *oldParent=j->parent;
	for(int i=0;i<oldParent->nkids;i++) if(oldParent->kids[i]==j){
		memmove(oldParent->kids+i,oldParent->kids+i+1,(size_t)(oldParent->nkids-i-1)*sizeof(*oldParent->kids));
		oldParent->nkids--; break;
	}
	j->parent=parent; DA_PUSH(parent->kids,parent->nkids,parent->ckids,j);
	xml_set_attr_v3_cm(j,"pos",pos); xml_set_attr_v3(j,"rot",rot);
	scene_rebuild_view(s);
	return 1;
}

static XmlNode *rig_ensure_instance_joint(XmlNode *instance,const char *name){
	XmlNode *override=rig_override_in(instance,name);
	if(override) return override;
	override=xml_new("joint"); override->parent=instance; xml_set_attr(override,"target",name);
	DA_PUSH(instance->kids,instance->nkids,instance->ckids,override);
	return override;
}

int scene_rig_set_joint(Scene *s,void *instance,void *joint,const char *attribute,vec3 value){
	XmlNode *in=(XmlNode*)instance,*j=(XmlNode*)joint,*root=rig_instance_root(s,in);
	if(!root || !j || rig_find_joint(root,xml_attr(j,"name",""))!=j || !attribute) return 0;
	if(!strcmp(attribute,"pivot") && xml_is_bone(j)){
		fprintf(stderr,"[scener] bone pivots derive from aim, length and at; edit the XML\n"); fflush(stderr); return 0;
	}
	if(!strcmp(attribute,"pivot")) xml_set_attr_v3_cm(j,"pos",value);
	else if(!strcmp(attribute,"rot") || !strcmp(attribute,"pos")){
		XmlNode *override=rig_ensure_instance_joint(in,xml_attr(j,"name",""));
		if(!strcmp(attribute,"pos")) xml_set_attr_v3_cm(override,"pos",value);
		else xml_set_attr_v3(override,"rot",value);
	} else return 0;
	scene_rebuild_view(s);
	return 1;
}

vec3 scene_rig_joint_value(Scene *s,void *instance,void *joint,const char *attribute){
	XmlNode *in=(XmlNode*)instance,*j=(XmlNode*)joint;
	if(!in || !j || !attribute) return v3(0,0,0);
	if(!strcmp(attribute,"pivot")) return xml_attr_v3_cm(j,"pos",v3(0,0,0));
	XmlNode *override=rig_override_in(in,xml_attr(j,"name",""));
	if(!override) override=rig_override_in(rig_pose_for_instance(s,in),xml_attr(j,"name",""));
	if(!override) return v3(0,0,0);
	return !strcmp(attribute,"pos")?xml_attr_v3_cm(override,"pos",v3(0,0,0)):
		xml_attr_v3(override,"rot",v3(0,0,0));
}

int scene_rig_save_pose(Scene *s,void *instance,const char *name){
	XmlNode *in=(XmlNode*)instance,*root=(XmlNode*)s->sceneRoot;
	if(!rig_instance_root(s,in) || !root || !name || !*name) return 0;
	XmlNode *staging=xml_new("pose"),*source=rig_pose_for_instance(s,in);
	for(int layer=0;layer<2;layer++){
		XmlNode *container=layer?in:source;
		if(!container) continue;
		for(int i=0;i<container->nkids;i++) if(!strcmp(container->kids[i]->tag,"joint") || !strcmp(container->kids[i]->tag,"ik")){
			XmlNode *src=container->kids[i],*copy=xml_new(src->tag); copy->parent=staging;
			for(int a=0;a<src->nattrs;a++) xml_set_attr(copy,src->attrs[a].name,src->attrs[a].value);
			xml_remove_attr(copy,"generated");
			for(int j=0;j<staging->nkids;j++) if(!strcmp(staging->kids[j]->tag,copy->tag) &&
				!strcmp(xml_attr(staging->kids[j],!strcmp(copy->tag,"ik")?"tip":"target",""),
					xml_attr(copy,!strcmp(copy->tag,"ik")?"tip":"target",""))){
				xml_free(staging->kids[j]); staging->kids[j]=copy; copy=NULL; break;
			}
			if(copy) DA_PUSH(staging->kids,staging->nkids,staging->ckids,copy);
		}
	}
	XmlNode *pose=NULL;
	for(int i=0;i<root->nkids;i++) if(!strcmp(root->kids[i]->tag,"pose") &&
		!strcmp(xml_attr(root->kids[i],"name",""),name)){ pose=root->kids[i]; break; }
	if(!pose){ pose=xml_new("pose"); pose->parent=root; DA_PUSH(root->kids,root->nkids,root->ckids,pose); }
	for(int i=0;i<pose->nkids;i++) xml_free(pose->kids[i]);
	pose->nkids=0; xml_set_attr(pose,"name",name);
	for(int i=0;i<staging->nkids;i++){ staging->kids[i]->parent=pose; DA_PUSH(pose->kids,pose->nkids,pose->ckids,staging->kids[i]); }
	staging->nkids=0; xml_free(staging);
	return 1;
}

int scene_rig_assign_pose(Scene *s,void *instance,const char *name,int cameraOnly){
	XmlNode *in=(XmlNode*)instance,*root=(XmlNode*)s->sceneRoot,*pose=NULL;
	if(!rig_instance_root(s,in) || !root || !name) return 0;
	for(int i=0;i<root->nkids;i++) if(!strcmp(root->kids[i]->tag,"pose") &&
		!strcmp(xml_attr(root->kids[i],"name",""),name)) pose=root->kids[i];
	if(!pose) return 0;
	if(cameraOnly){
		XmlNode *camera=NULL;
		for(int i=0;i<root->nkids;i++) if(!strcmp(root->kids[i]->tag,"camera") &&
			!strcmp(xml_attr(root->kids[i],"name",""),s->activeCamera)) camera=root->kids[i];
		if(!camera || !xml_attr(in,"name",NULL)) return 0;
		XmlNode *use=NULL;
		for(int i=0;i<camera->nkids;i++) if(!strcmp(camera->kids[i]->tag,"use-pose") &&
			!strcmp(xml_attr(camera->kids[i],"instance",""),xml_attr(in,"name",""))) use=camera->kids[i];
		if(!use){ use=xml_new("use-pose"); use->parent=camera; DA_PUSH(camera->kids,camera->nkids,camera->ckids,use); }
		xml_set_attr(use,"instance",xml_attr(in,"name","")); xml_set_attr(use,"name",name);
	} else xml_set_attr(in,"pose",name);
	scene_rebuild_view(s);
	return 1;
}

static void rig_mirror_ref(XmlNode *n,const char *attribute){
	const char *value=xml_attr(n,attribute,NULL);
	char mirrored[BONE_NAME_CAPACITY];
	if(!value || (strncmp(value,"left_",5) && strncmp(value,"right_",6))) return;
	rig_mirror_name(value,mirrored,sizeof(mirrored)); xml_set_attr(n,attribute,mirrored);
}
static void rig_mirror_x(XmlNode *n,const char *attribute){
	if(xml_attr(n,attribute,NULL)){ vec3 v=xml_attr_v3(n,attribute,v3(0,0,0)); xml_set_attr_v3(n,attribute,v3(-v.x,v.y,v.z)); }
}
static void rig_mirror_azimuth(XmlNode *n,const char *attribute){
	float azimuth,elevation; char value[64];
	if(!xml_attr_2f(n,attribute,0,0,&azimuth,&elevation)) return;
	snprintf(value,sizeof(value),"%.6g %.6g",-azimuth,elevation); xml_set_attr(n,attribute,value);
}

/* Reflect a pose entry across the body's left-right plane. */
static void rig_mirror_pose_item(XmlNode *n){
	if(!strcmp(n->tag,"ik")){
		rig_mirror_ref(n,"tip"); rig_mirror_ref(n,"mid"); rig_mirror_ref(n,"root"); rig_mirror_ref(n,"limb");
		rig_mirror_x(n,"target"); rig_mirror_x(n,"offset"); rig_mirror_x(n,"pole"); rig_mirror_azimuth(n,"bend");
		return;
	}
	rig_mirror_ref(n,"target"); rig_mirror_azimuth(n,"aim"); rig_mirror_x(n,"pos");
	if(xml_attr(n,"rot",NULL)){ vec3 r=xml_attr_v3(n,"rot",v3(0,0,0)); xml_set_attr_v3(n,"rot",v3(r.x,-r.y,-r.z)); }
}

static XmlNode *rig_find_pose_in(XmlNode *container,const char *name){
	for(int i=0;container && i<container->nkids;i++) if(!strcmp(container->kids[i]->tag,"pose") &&
		!strcmp(xml_attr(container->kids[i],"name",""),name)) return container->kids[i];
	return NULL;
}

/* Scene poses win over the prefab's pose library. <pose name="WaveRight" mirror="WaveLeft"/>
   generates the reflected entries on first use; saving skips them. */
static XmlNode *rig_find_pose(Scene *s,XmlNode *proot,const char *name){
	static int depth;
	XmlNode *pose=rig_find_pose_in((XmlNode*)s->sceneRoot,name);
	if(!pose) pose=rig_find_pose_in(proot,name);
	const char *source=pose?xml_attr(pose,"mirror",NULL):NULL;
	if(!source || pose->nkids) return pose;
	XmlNode *original=NULL;
	if(depth<BONE_POSE_MIRROR_DEPTH){ depth++; original=rig_find_pose(s,proot,source); depth--; }
	if(!original || original==pose){
		fprintf(stderr,"[scener] pose %s mirrors unknown or circular pose %s\n",name,source); fflush(stderr); return pose;
	}
	for(int i=0;i<original->nkids;i++){
		XmlNode *copy=xml_clone(original->kids[i],pose);
		rig_mirror_pose_item(copy); xml_set_attr(copy,"generated","mirror");
		DA_PUSH(pose->kids,pose->nkids,pose->ckids,copy);
	}
	return pose;
}

#include "scene_motion.h"

static XmlNode *rig_ik_for_tip(XmlNode *root,XmlNode *container,const char *tip){
	if(!container) return NULL;
	for(int i=0;i<container->nkids;i++) if(!strcmp(container->kids[i]->tag,"ik") &&
		!strcmp(rig_ik_tip_name(root,container->kids[i]),tip)) return container->kids[i];
	return NULL;
}

vec3 scene_rig_target_value(Scene *s,void *instance,void *tip,const char *attribute){
	XmlNode *in=(XmlNode*)instance,*j=(XmlNode*)tip;
	if(!in || !j || !attribute) return v3(0,0,0);
	XmlNode *root=rig_instance_root(s,in);
	XmlNode *ik=rig_ik_for_tip(root,in,xml_attr(j,"name",""));
	if(!ik) ik=rig_ik_for_tip(root,rig_pose_for_instance(s,in),xml_attr(j,"name",""));
	if(!strcmp(attribute,"pole")) return ik?xml_attr_v3(ik,"pole",v3(0,-1,0)):v3(0,-1,0);
	if(ik) return xml_attr_v3_cm(ik,"target",v3(0,0,0));
	for(int i=0;i<s->ninstances;i++) if(!strcmp(s->instances[i].name,xml_attr(in,"name",""))){
		void *oldInstance=s->activeRigInstance,*oldPose=s->activeRigPose,*oldRoot=s->activeRigRoot;
		s->activeRigInstance=in; s->activeRigPose=NULL; s->activeRigRoot=rig_instance_root(s,in);
		vec3 point=mat4_xform_point(rig_world(s,j,(XmlNode*)s->activeRigRoot,s->instances[i].transform),v3(0,0,0));
		s->activeRigInstance=oldInstance; s->activeRigPose=oldPose; s->activeRigRoot=oldRoot;
		return point;
	}
	return v3(0,0,0);
}

int scene_rig_set_target(Scene *s,void *instance,void *tip,const char *attribute,vec3 value){
	XmlNode *in=(XmlNode*)instance,*j=(XmlNode*)tip,*root=rig_instance_root(s,in);
	if(!root || !j || !j->parent || !j->parent->parent ||
		!rig_is_joint(j) || !rig_is_joint(j->parent) || !rig_is_joint(j->parent->parent) ||
		(strcmp(attribute,"target") && strcmp(attribute,"pole"))) return 0;
	if(rig_find_joint(root,xml_attr(j,"name",""))!=j || !xml_attr(j->parent,"name",NULL) || !xml_attr(j->parent->parent,"name",NULL)) return 0;
	XmlNode *ik=rig_ik_for_tip(root,in,xml_attr(j,"name",""));
	if(!ik){
		ik=xml_new("ik"); ik->parent=in;
		xml_set_attr(ik,"root",xml_attr(j->parent->parent,"name",""));
		xml_set_attr(ik,"mid",xml_attr(j->parent,"name",""));
		xml_set_attr(ik,"tip",xml_attr(j,"name",""));
		xml_set_attr(ik,"keepOrientation","1");
		xml_set_attr_v3_cm(ik,"target",scene_rig_target_value(s,in,j,"target"));
		xml_set_attr_v3(ik,"pole",scene_rig_target_value(s,in,j,"pole"));
		DA_PUSH(in->kids,in->nkids,in->ckids,ik);
	}
	if(!strcmp(attribute,"target")) xml_set_attr_v3_cm(ik,"target",value);
	else xml_set_attr_v3(ik,"pole",value);
	scene_rebuild_view(s);
	return 1;
}

int scene_rig_mirror_joint(Scene *s,void *instance,void *joint){
	XmlNode *in=(XmlNode*)instance,*j=(XmlNode*)joint,*root=rig_instance_root(s,in);
	if(!root || !j) return 0;
	char pairName[BONE_NAME_CAPACITY];
	XmlNode *pair=rig_find_joint(root,rig_pair_name(j,pairName,sizeof(pairName)));
	if(!pair || pair==j) return 0;
	const char *name=xml_attr(j,"name","");
	XmlNode *src=rig_override_in(in,name);
	if(!src) src=rig_override_in(rig_pose_for_instance(s,in),name);
	vec3 rot=src?xml_attr_v3(src,"rot",v3(0,0,0)):v3(0,0,0);
	vec3 pos=src?xml_attr_v3_cm(src,"pos",v3(0,0,0)):v3(0,0,0);
	vec3 result=v3(rot.x,-rot.y,-rot.z);
	XmlNode *dest=rig_ensure_instance_joint(in,xml_attr(pair,"name",""));
	xml_set_attr_v3(dest,"rot",result); xml_set_attr_v3_cm(dest,"pos",v3(-pos.x,pos.y,pos.z));
	float azimuth,elevation;
	if(src && xml_attr_2f(src,"aim",0,0,&azimuth,&elevation)){
		char value[64]; snprintf(value,sizeof(value),"%.6g %.6g",-azimuth,elevation); xml_set_attr(dest,"aim",value);
	} else xml_remove_attr(dest,"aim");
	scene_rebuild_view(s);
	return 1;
}

typedef struct { vec3 min,max; } Bounds;

static Bounds scene_obj_bounds(SceneObj *o){
	Bounds b={o->bmin,o->bmax};
	return b;
}

#include "scene_inspect.h"
#include "scene_export.h"

void scene_get_obj_bounds(Scene *s, int idx, vec3 *outMin, vec3 *outMax){
	if(idx<0 || idx>=s->nobjs){ *outMin=v3(0,0,0); *outMax=v3(0,0,0); return; }
	void *node=s->objs[idx].editNode;
	Bounds b={v3(INFINITY,INFINITY,INFINITY),v3(-INFINITY,-INFINITY,-INFINITY)};
	for(int i=0;i<s->nobjs;i++) if((node && s->objs[i].editNode==node) || (!node && i==idx)){
		Bounds p=scene_obj_bounds(&s->objs[i]);
		if(p.min.x<b.min.x) b.min.x=p.min.x; if(p.max.x>b.max.x) b.max.x=p.max.x;
		if(p.min.y<b.min.y) b.min.y=p.min.y; if(p.max.y>b.max.y) b.max.y=p.max.y;
		if(p.min.z<b.min.z) b.min.z=p.min.z; if(p.max.z>b.max.z) b.max.z=p.max.z;
	}
	*outMin=b.min; *outMax=b.max;
}

void scene_get_obj_oriented_bounds(Scene *s,int idx,mat4 *matrix,vec3 *outMin,vec3 *outMax){
	if(idx<0 || idx>=s->nobjs){ *matrix=mat4_identity(); *outMin=*outMax=v3(0,0,0); return; }
	void *node=s->objs[idx].editNode;
	*matrix=s->objs[idx].editMatrix;
	mat4 inv=mat4_affine_inverse(*matrix);
	Bounds b={v3(INFINITY,INFINITY,INFINITY),v3(-INFINITY,-INFINITY,-INFINITY)};
	for(int i=0;i<s->nobjs;i++) if((node && s->objs[i].editNode==node) || (!node && i==idx)){
		mat4 toFrame=mat4_mul(inv,s->objs[i].model);
		for(int j=0;s->objs[i].mesh && j<s->objs[i].mesh->nverts;j++){
			vec3 p=mat4_xform_point(toFrame,s->objs[i].mesh->verts[j].pos);
			if(p.x<b.min.x) b.min.x=p.x; if(p.x>b.max.x) b.max.x=p.x;
			if(p.y<b.min.y) b.min.y=p.y; if(p.y>b.max.y) b.max.y=p.y;
			if(p.z<b.min.z) b.min.z=p.z; if(p.z>b.max.z) b.max.z=p.z;
		}
	}
	if(!isfinite(b.min.x)) b.min=b.max=v3(0,0,0);
	*outMin=b.min; *outMax=b.max;
}

static int ray_mesh_hit(const Mesh *mesh,vec3 origin,vec3 dir,float *best){
	int hit=0;
	for(int i=0;i<mesh->ntris;i++){
		Tri t=mesh->tris[i]; vec3 a=mesh->verts[t.a].pos;
		float distance;
		if(ray_intersect_triangle(origin,dir,a,mesh->verts[t.b].pos,mesh->verts[t.c].pos,
				PICK_TRIANGLE_EPSILON,&distance) && distance<*best){
			*best=distance; hit=1;
		}
	}
	return hit;
}

int scene_pick_object(Scene *s, vec3 rayOrigin, vec3 rayDir, float *tOut){
	int hit=-1; float bestT=1e30f;
	for(int i=0;i<s->nobjs;i++){
		if(!s->objs[i].renderable) continue;
		void *node=s->objs[i].editNode;
		int seen=0;
		for(int j=0;j<i;j++) if(node && s->objs[j].editNode==node){ seen=1; break; }
		if(seen) continue;
		mat4 matrix; vec3 bmin,bmax;
		scene_get_obj_oriented_bounds(s,i,&matrix,&bmin,&bmax);
		mat4 inv=mat4_affine_inverse(matrix);
		float t;
		if(ray_intersect_aabb(mat4_xform_point(inv,rayOrigin),mat4_xform_dir(inv,rayDir),bmin,bmax,&t)){
			for(int j=i;j<s->nobjs;j++){
				if(!s->objs[j].renderable || (node?s->objs[j].editNode!=node:j!=i)) continue;
				mat4 toModel=mat4_affine_inverse(s->objs[j].model);   /* the ray in model space: same t */
				if(s->objs[j].mesh && ray_mesh_hit(s->objs[j].mesh,mat4_xform_point(toModel,rayOrigin),mat4_xform_dir(toModel,rayDir),&bestT)) hit=i;
			}
		}
	}
	s->selectedNode=hit>=0?s->objs[hit].editNode:NULL;
	s->selectedRigInstance=NULL; s->selectedRigJoint=NULL;
	if(tOut) *tOut=bestT;
	return hit;
}

void scene_get_bounds(Scene *s,vec3 *outMin,vec3 *outMax){
	Bounds b={v3(INFINITY,INFINITY,INFINITY),v3(-INFINITY,-INFINITY,-INFINITY)};
	for(int i=0;i<s->nobjs;i++) if(s->objs[i].renderable){
		Bounds p=scene_obj_bounds(&s->objs[i]);
		if(p.min.x<b.min.x) b.min.x=p.min.x; if(p.max.x>b.max.x) b.max.x=p.max.x;
		if(p.min.y<b.min.y) b.min.y=p.min.y; if(p.max.y>b.max.y) b.max.y=p.max.y;
		if(p.min.z<b.min.z) b.min.z=p.min.z; if(p.max.z>b.max.z) b.max.z=p.max.z;
	}
	if(!isfinite(b.min.x)) b.min=b.max=v3(0,0,0);
	*outMin=b.min; *outMax=b.max;
}

int scene_enter_selected_prefab(Scene *s){
	XmlNode *n=(XmlNode*)s->selectedNode;
	if(!n || strcmp(n->tag,"prefab") || s->editDepth>=32) return 0;
	const char *source=xml_attr(n,"source",NULL);
	XmlNode *root=source?load_prefab(s,source):NULL;
	if(!root) return 0;
	s->editStack[s->editDepth++]=s->editRoot;
	s->editRoot=root; s->selectedNode=NULL;
	scene_rebuild_view(s);
	return 1;
}

int scene_exit_prefab(Scene *s){
	if(!s->editDepth) return 0;
	s->editRoot=s->editStack[--s->editDepth];
	s->selectedNode=NULL;
	scene_rebuild_view(s);
	return 1;
}

int scene_selected_prefab_path(Scene *s,char *path,size_t pathSize){
	XmlNode *n=(XmlNode*)s->selectedNode;
	if(!n||strcmp(n->tag,"prefab")||!path||!pathSize) return 0;
	const char *source=xml_attr(n,"source",NULL);
	if(!source||!load_prefab(s,source)) return 0;
	for(int i=0;i<s->nprefabs;i++) if(!strcmp(s->prefabs[i].ref,source)){
		snprintf(path,pathSize,"%s",s->prefabs[i].path);
		return 1;
	}
	return 0;
}

int scene_is_prefab_mode(Scene *s){ return s->prefabDocument||s->editDepth>0; }

static void xml_write_escaped(FILE *f,const char *s){
	for(;*s;s++){
		if(*s=='&') fputs("&amp;",f);
		else if(*s=='\"') fputs("&quot;",f);
		else if(*s=='<') fputs("&lt;",f);
		else if(*s=='>') fputs("&gt;",f);
		else fputc(*s,f);
	}
}

static void xml_write_node(FILE *f,XmlNode *n,int depth);

/* Generated segment links are transparent: their authored children save under the chain. */
static int xml_write_kids(FILE *f,XmlNode *n,int depth){
	int written=0;
	for(int i=0;i<n->nkids;i++){
		XmlNode *kid=n->kids[i];
		const char *generated=xml_attr(kid,"generated",NULL);
		if(generated && !strcmp(generated,"segment")) written+=xml_write_kids(f,kid,depth);
		else if(!generated){ if(f) xml_write_node(f,kid,depth); written++; }
	}
	return written;
}

static void xml_write_node(FILE *f,XmlNode *n,int depth){
	for(int i=0;i<depth;i++) fputc('\t',f);
	fprintf(f,"<%s",n->tag);
	for(int i=0;i<n->nattrs;i++){
		if(n->attrs[i].name[0]=='_') continue;
		fprintf(f," %s=\"",n->attrs[i].name);
		xml_write_escaped(f,n->attrs[i].value);
		fputc('\"',f);
	}
	if(!xml_write_kids(NULL,n,depth+1)){ fputs(" />\n",f); return; }
	fputs(">\n",f);
	xml_write_kids(f,n,depth+1);
	for(int i=0;i<depth;i++) fputc('\t',f);
	fprintf(f,"</%s>\n",n->tag);
}

static int xml_save_file(const char *path,XmlNode *root){
	FILE *f=fopen(path,"wb");
	if(!f){ fprintf(stderr,"cannot save %s\n",path); return 0; }
	xml_write_node(f,root,0);
	int error=ferror(f),closed=fclose(f);
	int ok=!error && closed==0;
	if(!ok) fprintf(stderr,"failed saving %s\n",path);
	return ok;
}

int scene_save_all(Scene *s){
	int ok=xml_save_file(s->scenePath,(XmlNode*)s->sceneRoot);
	for(int i=0;i<s->nprefabs;i++) if(!xml_save_file(s->prefabs[i].path,(XmlNode*)s->prefabs[i].root)) ok=0;
	return ok;
}

/* -------------------------------------------- gizmo interaction */

static vec3 mouse_ray(vec3 camRight, vec3 camUp, vec3 camLook,
	float camFov, int mx, int my, int W, int H)
{
	float fovRad=camFov*M_PIf/180.0f;
	float hh=tanf(fovRad*0.5f);
	float hw=hh*(float)W/(float)H;
	float ndcX=(2.0f*mx)/(float)W-1.0f;
	float ndcY=1.0f-(2.0f*my)/(float)H;
	return vnorm(vadd(vadd(vscale(camRight,ndcX*hw),vscale(camUp,ndcY*hh)),camLook));
}

void gizmo_begin_drag(Scene *s,int handle,int mouseX,int mouseY){
	if(s->selectedObj<0 || s->selectedObj>=s->nobjs) return;
	XmlNode *n=(XmlNode*)s->selectedNode;
	if(!n) return;
	if(s->selectedRigJoint){
		mat4 world;
		if(!scene_rig_joint_world(s,&world)) return;
		s->draggingHandle=handle; s->dragStartMouseX=mouseX; s->dragStartMouseY=mouseY;
		s->dragStartCenter=mat4_xform_point(world,v3(0,0,0));
		s->dragStartRot=scene_rig_joint_value(s,s->selectedRigInstance,s->selectedRigJoint,"rot");
		s->dragStartPos=scene_rig_joint_value(s,s->selectedRigInstance,s->selectedRigJoint,"pos");
		s->dragRigTarget=0; s->dragParentMatrix=world;
		for(int i=0;i<s->nrigTargets;i++) if(!strcmp(s->rigTargets[i].instance,xml_attr((XmlNode*)s->selectedRigInstance,"name","")) &&
			!strcmp(s->rigTargets[i].joint,xml_attr((XmlNode*)s->selectedRigJoint,"name",""))){
			s->dragRigTarget=1; s->dragStartPos=scene_rig_target_value(s,s->selectedRigInstance,s->selectedRigJoint,"target");
			s->dragParentMatrix=mat4_identity(); break;
		}
		return;
	}
	s->draggingHandle=handle;
	s->dragStartMouseX=mouseX; s->dragStartMouseY=mouseY;
	s->dragStartPos=xml_attr_v3_cm(n,"pos",v3(0,0,0));
	s->dragStartRot=xml_attr_v3(n,"rot",v3(0,0,0));
	s->dragStartScale=xml_attr_v3(n,"scale",v3(1,1,1));
	mat4 matrix; vec3 bmin,bmax;
	scene_get_obj_oriented_bounds(s,s->selectedObj,&matrix,&bmin,&bmax);
	s->dragStartEditMatrix=matrix;
	s->dragParentMatrix=mat4_mul(matrix,mat4_affine_inverse(xml_node_transform(s,n)));
	s->dragStartCenter=mat4_xform_point(matrix,v3(0,0,0));
	free(s->dragStartModels); free(s->dragObjIndices);
	s->dragStartModels=NULL; s->dragObjIndices=NULL;
	s->ndragStartObjs=0;
	for(int i=0;i<s->nobjs;i++) if(s->objs[i].editNode==s->selectedNode) s->ndragStartObjs++;
	s->dragStartModels=malloc(sizeof(mat4)*(size_t)(s->ndragStartObjs?s->ndragStartObjs:1));
	s->dragObjIndices=malloc(sizeof(int)*(size_t)(s->ndragStartObjs?s->ndragStartObjs:1));
	int oi=0;
	for(int i=0;i<s->nobjs;i++) if(s->objs[i].editNode==s->selectedNode){
		s->dragObjIndices[oi]=i; s->dragStartModels[oi++]=s->objs[i].model;
	}
}

static int ray_plane_hit(vec3 ro,vec3 rd,vec3 point,vec3 normal,vec3 *hit){
	float denom=vdot(rd,normal);
	if(fabsf(denom)<1e-6f) return 0;
	float t=vdot(vsub(point,ro),normal)/denom;
	if(t<0) return 0;
	*hit=vadd(ro,vscale(rd,t));
	return 1;
}

static void scene_apply_drag_transform(Scene *s,XmlNode *n){
	mat4 matrix=mat4_mul(s->dragParentMatrix,xml_node_transform(s,n));
	mat4 delta=mat4_mul(matrix,mat4_affine_inverse(s->dragStartEditMatrix));
	for(int k=0;k<s->ndragStartObjs;k++){   /* dragging moves the object, not its shared model */
		SceneObj *o=&s->objs[s->dragObjIndices[k]];
		scene_obj_set_matrix(o,mat4_mul(delta,s->dragStartModels[k]));
		o->editMatrix=matrix;
	}
	scene_rebuild_node_shadow_volumes(s,s->selectedNode);
}

static float snap_increment(float value, float increment) {
	return floorf(value / increment + 0.5f) * increment;
}

static vec3 snap_move_delta(vec3 delta, int handle) {
	if (handle == GIZMO_AXIS_X) {
		delta.x = snap_increment(delta.x, 0.1f); delta.y = delta.z = 0;
	} else if (handle == GIZMO_AXIS_Y) {
		delta.y = snap_increment(delta.y, 0.1f); delta.x = delta.z = 0;
	} else if (handle == GIZMO_AXIS_Z) {
		delta.z = snap_increment(delta.z, 0.1f); delta.x = delta.y = 0;
	} else if (handle == GIZMO_PLANE_XY) {
		delta.x = snap_increment(delta.x, 0.1f); delta.y = snap_increment(delta.y, 0.1f); delta.z = 0;
	} else if (handle == GIZMO_PLANE_XZ) {
		delta.x = snap_increment(delta.x, 0.1f); delta.z = snap_increment(delta.z, 0.1f); delta.y = 0;
	} else if (handle == GIZMO_PLANE_YZ) {
		delta.y = snap_increment(delta.y, 0.1f); delta.z = snap_increment(delta.z, 0.1f); delta.x = 0;
	}
	return delta;
}

void gizmo_apply_drag_snap(Scene *s,int mX,int mY,int W,int H,
	vec3 camPos,vec3 camRight,vec3 camUp,vec3 camLook,float camFov,
	bool snapGrid,bool snapAngle){
	XmlNode *n=(XmlNode*)s->selectedNode;
	if(!n || s->draggingHandle==GIZMO_NONE) return;
	if(s->selectedRigJoint){
		int h=s->draggingHandle; vec3 center=s->dragStartCenter;
		vec3 sx=v3(1,0,0),sy=v3(0,1,0),sz=v3(0,0,1),a,b;
		vec3 curRay=mouse_ray(camRight,camUp,camLook,camFov,mX,mY,W,H);
		vec3 startRay=mouse_ray(camRight,camUp,camLook,camFov,s->dragStartMouseX,s->dragStartMouseY,W,H);
		if(s->editMode==EDIT_W_MOVE){
			vec3 delta;
			if(h==GIZMO_AXIS_X || h==GIZMO_AXIS_Y || h==GIZMO_AXIS_Z){
				vec3 axis=h==GIZMO_AXIS_X?sx:h==GIZMO_AXIS_Y?sy:sz;
				vec3 pn=vnorm(vsub(camLook,vscale(axis,vdot(camLook,axis))));
				if(!ray_plane_hit(camPos,startRay,center,pn,&a) || !ray_plane_hit(camPos,curRay,center,pn,&b)) return;
				delta=vscale(axis,vdot(vsub(b,a),axis));
			} else {
				vec3 pn=h==GIZMO_PLANE_XY?sz:h==GIZMO_PLANE_XZ?sy:h==GIZMO_PLANE_YZ?sx:v3(0,0,0);
				if(vlen(pn)<0.5f || !ray_plane_hit(camPos,startRay,center,pn,&a) || !ray_plane_hit(camPos,curRay,center,pn,&b)) return;
				delta=vsub(b,a);
			}
			if(snapGrid) delta=snap_move_delta(delta,h);
			delta=mat4_xform_dir(mat4_affine_inverse(s->dragParentMatrix),delta);
			vec3 value=vadd(s->dragStartPos,delta);
			if(s->dragRigTarget) scene_rig_set_target(s,s->selectedRigInstance,s->selectedRigJoint,"target",value);
			else scene_rig_set_joint(s,s->selectedRigInstance,s->selectedRigJoint,"pos",value);
		} else if(s->editMode==EDIT_E_ROTATE){
			vec3 axis=h==GIZMO_AXIS_X?sx:h==GIZMO_AXIS_Y?sy:h==GIZMO_AXIS_Z?sz:v3(0,0,0);
			if(vlen(axis)<0.5f || !ray_plane_hit(camPos,startRay,center,axis,&a) || !ray_plane_hit(camPos,curRay,center,axis,&b)) return;
			vec3 va=vnorm(vsub(a,center)),vb=vnorm(vsub(b,center));
			float angle=atan2f(vdot(axis,vcross(va,vb)),vdot(va,vb))*180.0f/M_PIf;
			if(snapAngle) angle=snap_increment(angle,15.0f);
			vec3 rot=s->dragStartRot;
			if(h==GIZMO_AXIS_X) rot.x+=angle; else if(h==GIZMO_AXIS_Y) rot.y+=angle; else rot.z+=angle;
			scene_rig_set_joint(s,s->selectedRigInstance,s->selectedRigJoint,"rot",rot);
		}
		return;
	}
	int h=s->draggingHandle;
	vec3 center=s->dragStartCenter;
	vec3 sx=v3(1,0,0),sy=v3(0,1,0),sz=v3(0,0,1);
	vec3 curRay=mouse_ray(camRight,camUp,camLook,camFov,mX,mY,W,H);
	vec3 startRay=mouse_ray(camRight,camUp,camLook,camFov,s->dragStartMouseX,s->dragStartMouseY,W,H);
	if(s->editMode==EDIT_W_MOVE){
		vec3 a,b;
		if(h==GIZMO_AXIS_X || h==GIZMO_AXIS_Y || h==GIZMO_AXIS_Z){
			vec3 axis=h==GIZMO_AXIS_X?sx:h==GIZMO_AXIS_Y?sy:sz;
			vec3 pn=vnorm(vsub(camLook,vscale(axis,vdot(camLook,axis))));
			if(!ray_plane_hit(camPos,startRay,center,pn,&a) || !ray_plane_hit(camPos,curRay,center,pn,&b)) return;
			vec3 delta=vscale(axis,vdot(vsub(b,a),axis));
			if(snapGrid) delta=snap_move_delta(delta,h);
			xml_set_attr_v3_cm(n,"pos",vadd(s->dragStartPos,mat4_xform_dir(mat4_affine_inverse(s->dragParentMatrix),delta)));
		} else {
			vec3 pn=h==GIZMO_PLANE_XY?sz:h==GIZMO_PLANE_XZ?sy:h==GIZMO_PLANE_YZ?sx:v3(0,0,0);
			if(vlen(pn)<0.5f || !ray_plane_hit(camPos,startRay,center,pn,&a) || !ray_plane_hit(camPos,curRay,center,pn,&b)) return;
			vec3 delta=vsub(b,a);
			if(snapGrid) delta=snap_move_delta(delta,h);
			delta=mat4_xform_dir(mat4_affine_inverse(s->dragParentMatrix),delta);
			xml_set_attr_v3_cm(n,"pos",vadd(s->dragStartPos,delta));
		}
	} else if(s->editMode==EDIT_E_ROTATE){
		vec3 axis=h==GIZMO_AXIS_X?sx:h==GIZMO_AXIS_Y?sy:h==GIZMO_AXIS_Z?sz:v3(0,0,0),a,b;
		if(vlen(axis)<0.5f || !ray_plane_hit(camPos,startRay,center,axis,&a) || !ray_plane_hit(camPos,curRay,center,axis,&b)) return;
		vec3 va=vnorm(vsub(a,center)),vb=vnorm(vsub(b,center));
		float d=vdot(va,vb); if(d>1) d=1; if(d<-1) d=-1;
		float angle=acosf(d)*180.0f/M_PIf;
		if(vdot(axis,vcross(va,vb))<0) angle=-angle;
		vec3 rot=s->dragStartRot;
		if(snapAngle) angle=snap_increment(angle,15.0f);
		if(h==GIZMO_AXIS_X) rot.x+=angle;
		else if(h==GIZMO_AXIS_Y) rot.y+=angle;
		else rot.z+=angle;
		xml_set_attr_v3(n,"rot",rot);
	} else if(s->editMode==EDIT_R_SCALE){
		int uniform=h==GIZMO_CENTER;
		vec3 axis=h==GIZMO_AXIS_X?sx:h==GIZMO_AXIS_Y?sy:h==GIZMO_AXIS_Z?sz:v3(0,0,0),a,b;
		vec3 pn=uniform?camLook:vnorm(vsub(camLook,vscale(axis,vdot(camLook,axis))));
		if((!uniform && vlen(axis)<0.5f) || !ray_plane_hit(camPos,startRay,center,pn,&a) || !ray_plane_hit(camPos,curRay,center,pn,&b)) return;
		float from=uniform?vlen(vsub(a,center)):vdot(vsub(a,center),axis);
		float to=uniform?vlen(vsub(b,center)):vdot(vsub(b,center),axis);
		if(fabsf(from)<1e-6f || to/from<=0) return;
		float ratio=to/from;
		vec3 scale=s->dragStartScale;
		if(uniform) scale=vscale(scale,ratio);
		else if(h==GIZMO_AXIS_X) scale.x*=ratio;
		else if(h==GIZMO_AXIS_Y) scale.y*=ratio;
		else scale.z*=ratio;
		xml_set_attr_v3(n,"scale",scale);
	}
	if(s->nnegativeProfiles){
		vec3 eye=s->camPos,look=s->camLook; float fov=s->camFov;
		scene_rebuild_view(s);
		s->camPos=eye; s->camLook=look; s->camFov=fov;
	} else scene_apply_drag_transform(s,n);
}

void gizmo_apply_drag(Scene *s,int mX,int mY,int W,int H,
	vec3 camPos,vec3 camRight,vec3 camUp,vec3 camLook,float camFov){
	gizmo_apply_drag_snap(s,mX,mY,W,H,camPos,camRight,camUp,camLook,camFov,false,false);
}

void scene_free_textures(Scene *s){
	for(int i=0;i<s->nscreenTextures;i++){
		ScreenTexture *t=&s->screenTextures[i];
		if(t->texture) glDeleteTextures(1,&t->texture);
		if(t->framebuffer) glDeleteFramebuffers(1,&t->framebuffer);
		if(t->depth) glDeleteRenderbuffers(1,&t->depth);
		if(t->texturesReady) scene_free_textures(t->feed);
		t->texture=t->framebuffer=t->depth=0;
		t->texturesReady=t->rendered=t->targetFailed=0;
	}
	model_files_free_textures(s);
}
