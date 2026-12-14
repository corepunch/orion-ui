#include "../../generator.h"
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define TAU 6.28318530718f
#define GOLDEN 2.39996323f
#define CM .01f
#define MAX_DIMENSION 10000
#define SEED_MAX 16777215
#define TRUNK_NEAR 6
#define TRUNK_FAR 4
#define BRANCHES 5
#define FRONDS 14
#define SHRUB_NEAR 10
#define SHRUB_FAR 4
#define TREE_HEIGHT 540
#define TREE_SPREAD 410
#define PALM_HEIGHT 750
#define PALM_SPREAD 620
#define BUSH_HEIGHT 82
#define BUSH_SPREAD 125
#define TREE_CENTER .69f
#define TREE_RADIUS .34f
#define BUSH_CENTER .40f
#define BUSH_RADIUS .55f
#define SKY_BIAS .42f
#define CLUSTER_WEIGHT .32f

typedef struct { float x,y,z; } Point;
typedef struct {
	const scener_builder_t *api;
	float h,w,phase;
	uint32_t seed;
	bool near,wood,leaves;
	Point crown,cluster;
	float radius;
} Plant;

static Point add(Point a,Point b){ return (Point){a.x+b.x,a.y+b.y,a.z+b.z}; }
static Point mul(Point a,float t){ return (Point){a.x*t,a.y*t,a.z*t}; }
static Point dir(float a){ return (Point){cosf(a),0,sinf(a)}; }
static Point up(float h){ return (Point){0,h,0}; }
static Point unit(Point a){ return mul(a,1/sqrtf(a.x*a.x+a.y*a.y+a.z*a.z)); }
static Point cross(Point a,Point b){ return (Point){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }

/* Index noise by branch so changing tessellation cannot move the crown. */
static float noise(const Plant *p,uint32_t index){
	uint32_t x=p->seed+index*0x9e3779b9u;
	x=(x^(x>>16))*0x7feb352du;
	x=(x^(x>>15))*0x846ca68bu;
	return (float)((x^(x>>16))&SEED_MAX)/SEED_MAX;
}

static int vertex(Plant *p,Point a,Point n,float u,float v){
	return p->api->vertex(p->api->context,a.x,a.y,a.z,n.x,n.y,n.z,u,v);
}
static void quad(Plant *p,int a,int b,int c,int d){
	p->api->triangle(p->api->context,a,b,c);
	p->api->triangle(p->api->context,a,c,d);
}

/* Capped, tapered limbs with a split UV seam. */
static void limb(Plant *p,Point a,Point b,float r,float end,int sides){
	Point axis=unit(add(b,mul(a,-1))),u=unit((Point){axis.y,-axis.x,0}),v=cross(axis,u);
	int first=0;
	for(int i=0;i<=sides;i++){
		float t=(float)i/sides,angle=i==sides?0:TAU*t;
		Point n=add(mul(u,cosf(angle)),mul(v,sinf(angle)));
		Point base=add(a,mul(n,r));
		if(a.y==0) base.y=0;
		int j=vertex(p,base,n,t,a.y);
		vertex(p,add(b,mul(n,end)),n,t,b.y);
		if(i) quad(p,j-2,j,j+1,j-1);
		else first=j;
	}
	for(int i=1;i<sides-1;i++){
		int j=first+2*i;
		p->api->triangle(p->api->context,first,j+2,j);
		p->api->triangle(p->api->context,first+1,j+1,j+3);
	}
}

/* Each branch shares a lighting centre across all its cards and both
   detail levels. Blend its offset with the full ellipsoid before normalizing. */
static Point crown_normal(const Plant *p,Point position){
	Point center=add(mul(p->crown,1-CLUSTER_WEIGHT),mul(p->cluster,CLUSTER_WEIGHT));
	Point d=add(position,mul(center,-1));
	float rx=.5f*p->w,ry=p->radius;
	Point gradient={d.x/(rx*rx),d.y/(ry*ry)+SKY_BIAS/ry,d.z/(rx*rx)};
	if(gradient.x==0 && gradient.y==0 && gradient.z==0) return up(1);
	return unit(gradient);
}

static void card(Plant *p,Point center,float width,float height,float a,float lean){
	Point right=dir(a),out=dir(a+TAU/4);
	Point vertical=unit(add(up(1),mul(out,lean)));
	int first=0;
	for(int i=0;i<4;i++){
		int x=i==1||i==2,y=i>=2;
		Point offset=add(mul(right,(x-.5f)*width),mul(vertical,(y-.5f)*height));
		Point v=add(center,offset);
		int j=vertex(p,v,crown_normal(p,v),x,y);
		if(!i) first=j;
	}
	quad(p,first,first+1,first+2,first+3);
}

static void shrub(Plant *p){
	p->cluster=p->crown=up(p->h*BUSH_CENTER);
	p->radius=p->h*BUSH_RADIUS;
	int count=p->near?SHRUB_NEAR:SHRUB_FAR;
	for(int i=0;i<count;i++){
		float a=p->phase+i*GOLDEN;
		float h=p->h*(i<2?1:.64f+.28f*noise(p,i));
		float radius=p->w*(i<2?.04f:.22f);
		Point center=add(mul(dir(a),radius),up(.45f*h));
		card(p,center,p->w*(i<2?.86f:.65f),h,a+noise(p,i+10),.75f*noise(p,i+20)-.38f);
	}
}

static void tree(Plant *p){
	float h=p->h,w=p->w,r=h*.035f;
	Point foot=up(0),fork=add(up(.40f*h),mul(dir(p->phase),.018f*h));
	Point top=add(up(.79f*h),mul(dir(p->phase),.046f*h));
	p->crown=add(up(h*TREE_CENTER),mul(dir(p->phase),.03f*h));
	p->radius=h*TREE_RADIUS;
	if(p->wood){
		int sides=p->near?TRUNK_NEAR:TRUNK_FAR;
		limb(p,foot,fork,r,r*.56f,sides);
		limb(p,add(fork,up(-.012f*h)),top,r*.56f,r*.13f,sides);
	}
	for(int i=0;i<BRANCHES;i++){
		float a=p->phase+GOLDEN*i;
		float t=.095f*i;
		Point base=add(mul(fork,1-t),mul(top,t));
		Point tip=add(base,add(mul(dir(a),w*(.215f+.067f*noise(p,i+1))),up(h*(.16f+.065f*noise(p,i+6)))));
		if(p->wood && p->near) limb(p,base,tip,r*.39f,r*.11f,3);
		if(!p->leaves) continue;
		p->cluster=add(tip,up(h*.07f));
		for(int j=0;j<(p->near?3:1);j++){
			float angle=a+TAU/4+j*TAU/6;
			Point center=add(tip,up(h*(.038f+.032f*j)));
			if(j) center=add(center,mul(dir(angle),w*.085f));
			card(p,center,w*(p->near?.57f:.66f),h*.40f,angle,.82f*noise(p,20+i*3+j)-.41f);
		}
	}
	p->cluster=top;
	if(p->leaves) for(int i=0;i<3;i++)
		card(p,add(top,up(.035f*h)),w*.68f,h*.38f,p->phase+i*TAU/6,i==2?1.4f:.14f);
}

static void palm(Plant *p){
	float h=p->h,w=p->w,r=h*.031f;
	Point bend=mul(dir(p->phase),h*(.065f+.12f*noise(p,1)));
	Point head=add(bend,up(.78f*h)),knee=add(mul(bend,.71f),up(.36f*h));
	if(p->wood){
		int sides=p->near?TRUNK_NEAR:TRUNK_FAR;
		limb(p,up(0),knee,r,r*.71f,sides);
		limb(p,add(knee,up(-.012f*h)),head,r*.71f,r*.54f,sides);
	}
	if(!p->leaves) return;
	int steps=p->near?3:2;
	for(int i=0;i<FRONDS;i++){
		float a=p->phase+i*GOLDEN,tier=(float)i/(FRONDS-1);
		Point radial=dir(a),across=dir(a+TAU/4);
		float reach=w*(.51f-.24f*tier+.046f*noise(p,i+2));
		float lift=h*(tier*.46f-.235f);
		float tilt=.68f*(noise(p,i+30)-.5f);
		for(int j=0;j<=steps;j++){
			float t=(float)j/steps;
			Point rib=add(head,add(mul(radial,t*reach),up(t*(lift+h*.50f*(1-t))-.012f*h*(1-t))));
			Point side=mul(add(across,up(tilt)),w*(.108f-.025f*tier));
			/* The midrib tangent is continuous across the frond joints. */
			Point tangent=add(mul(radial,reach),up(lift+h*(.50f*(1-2*t)+.012f)));
			Point n=unit(cross(side,tangent));
			int k=vertex(p,add(rib,mul(side,-1)),n,0,t);
			vertex(p,add(rib,side),n,1,t);
			if(j) quad(p,k-2,k-1,k+1,k);
		}
	}
}

static bool number(const scener_builder_t *b,const char *key,float fallback,float min,float max,float *out){
	const char *s=b->attribute(b->context,key,NULL);
	if(!s){ *out=fallback; return true; }
	char *end;
	*out=strtof(s,&end);
	return s!=end && !*end && *out>=min && *out<=max;
}

static const char *build(const scener_builder_t *b){
	const char *species=b->attribute(b->context,"species","tree");
	const char *part=b->attribute(b->context,"part","whole");
	const char *detail=b->attribute(b->context,"detail","near");
	bool bush=!strcmp(species,"bush"),isPalm=!strcmp(species,"palm"),whole=!strcmp(part,"whole");
	if(!bush && !isPalm && strcmp(species,"tree")) return "species must be tree, palm or bush";
	Plant p={.api=b,.near=!strcmp(detail,"near"),.wood=whole||!strcmp(part,"wood"),.leaves=whole||!strcmp(part,"leaves")};
	if(!p.near && strcmp(detail,"far")) return "detail must be near or far";
	if(!p.leaves && (!p.wood || bush)) return "part must be whole, leaves or wood (trees and palms only)";
	float seed;
	if(!number(b,"seed",1,0,SEED_MAX,&seed) || floorf(seed)!=seed) return "seed must be an integer in 0..16777215";
	if(!number(b,"height",bush?BUSH_HEIGHT:isPalm?PALM_HEIGHT:TREE_HEIGHT,1,MAX_DIMENSION,&p.h) ||
	   !number(b,"spread",bush?BUSH_SPREAD:isPalm?PALM_SPREAD:TREE_SPREAD,1,MAX_DIMENSION,&p.w))
		return "height and spread must be in 1..10000 cm";
	p.h*=CM; p.w*=CM; p.seed=(uint32_t)seed; p.phase=TAU*noise(&p,0);
	if(bush) shrub(&p);
	else if(isPalm) palm(&p);
	else tree(&p);
	return NULL;
}

SCENER_GENERATOR_API const scener_generator_t *scener_get_generator(void){
	static const scener_generator_t plugin={SCENER_GENERATOR_ABI,"foliage",build};
	return &plugin;
}
