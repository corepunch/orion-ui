#include "plugin_registry.h"

#define GENERATOR_VERTEX_LIMIT 262144
#define GENERATOR_FACE_LIMIT 524288

typedef struct {
	XmlNode *node;
	Mesh mesh;
	const char *error;
} GeneratorBuild;

static const char *generator_attr(void *context,const char *key,const char *fallback){
	GeneratorBuild *b=context;
	return xml_attr(b->node,key,fallback);
}

static int generator_vertex(void *context,float x,float y,float z,float nx,float ny,float nz,float u,float v){
	GeneratorBuild *b=context;
	vec3 normal=v3(nx,ny,nz);
	if(b->error) return -1;
	if(b->mesh.nverts>=GENERATOR_VERTEX_LIMIT || !isfinite(x+y+z+u+v) || !isfinite(vlen(normal)) || vlen(normal)<SURFACE_EPSILON){
		b->error="invalid vertex or vertex limit exceeded";
		return -1;
	}
	int i=mesh_add_vert(&b->mesh,v3(x,y,z),vnorm(normal));
	b->mesh.verts[i].u=u;
	b->mesh.verts[i].v=v;
	return i;
}

static void generator_triangle(void *context,int i,int j,int k){
	GeneratorBuild *b=context;
	int n=b->mesh.nverts;
	if(b->error) return;
	if(b->mesh.ntris>=GENERATOR_FACE_LIMIT || i<0 || j<0 || k<0 || i>=n || j>=n || k>=n || i==j || j==k || k==i){
		b->error="invalid triangle or face limit exceeded";
		return;
	}
	mesh_add_tri(&b->mesh,i,j,k);
}

static void parse_generator(Scene *s,XmlNode *n,mat4 M,mat4 R,mat4 parentM,vec3 pos,vec3 rot,vec3 color,float shin,int castsShadow,int renderable,int unlit){
	(void)parentM; (void)pos; (void)rot;
	const char *id=xml_attr(n,"plugin","");
	const scener_generator_t *g=plugin_find(SCENER_GENERATOR,id);
	GeneratorBuild b={.node=n};
	scener_builder_t api={&b,generator_attr,generator_vertex,generator_triangle};
	const char *why=g?g->build(&api):"unknown generator plugin";
	if(!why) why=b.error;
	if(why || !b.mesh.ntris){
		scene_issue(s,SCENE_ISSUE_ERROR,"generator",node_file(s,n),n->line,"generator '%s': %s",id,why?why:"empty mesh");
		mesh_free(&b.mesh);
		return;
	}
	apply_modifiers(s,&b.mesh,n);
	scene_add_obj(s,b.mesh,M,R,color,shin,castsShadow,renderable,unlit);
}
