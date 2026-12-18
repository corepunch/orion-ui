#ifndef __PRIMITIVE_UV_H__
#define __PRIMITIVE_UV_H__

/* UV lengths in metres. The packer supplies atlas gutters later.
   Keep chart interiors disjoint, even on a compound solid with several rims. */
static void set_uv(Vertex *v,float u,float t){
  v->u=u;
  v->v=t;
}

static float next_strip(const Mesh *m){
  float end=0;
  for(int i=0;i<m->nverts;i++) end=fmaxf(end,m->verts[i].u);
  return end;
}

/* Roll four panels around the longest edge. Attach both ends to the
   broadest panel, using the same boundary values on either side of a fold. */
void mesh_box_uv(Mesh *mesh,vec3 size){
  float length[]={size.x,size.y,size.z};
  int a=0;
  for(int i=1;i<3;i++) if(length[i]>length[a]) a=i;
  int b=(a+1)%3,c=(a+2)%3;
  int swap=length[c]>length[b];
  if(swap){ int tmp=b; b=c; c=tmp; }
  float l=length[a],w=length[b],d=length[c];
  for(int i=0;i<mesh->nverts;i++){
    Vertex *v=&mesh->verts[i];
    float p[]={v->pos.x,v->pos.y,v->pos.z},n[]={v->nrm.x,v->nrm.y,v->nrm.z};
    float u=p[a]>0?d+l:d,t=p[b]>0?w:0;
    int front=swap?p[c]<0:p[c]>0;
    if(n[a]!=0){
      if(!front) u=n[a]>0?d+l+d:0;
    }else if(n[b]>0){
      t=front?w:w+d;
    }else if(n[b]<0){
      t=front?2*(w+d):2*w+d;
    }else if(!front){
      t=p[b]>0?w+d:2*w+d;
    }
    set_uv(v,u,t);
  }
}

/* Map the two faces below the perimeter strip. All fragments on one
   side of a cutout share a plane, including a frame's separate spandrels. */
static void planar_caps(Mesh *m,int first,vec3 axis,vec3 up){
  float low=INFINITY,high=-INFINITY;
  for(int i=first;i<m->nverts;i++){
    float t=vdot(m->verts[i].pos,up);
    low=fminf(low,t);
    high=fmaxf(high,t);
  }
  for(int i=first;i<m->nverts;i++){
    Vertex *v=&m->verts[i];
    float side=vdot(v->nrm,axis);
    if(side==0) continue;
    float t=vdot(v->pos,up)-high;
    set_uv(v,v->pos.x,side>0?t:2*(low-high)-t);
  }
}

/* A tapered prism unfolds into an annular sector. Its outer radius
   comes from similar triangles. The small end of a cone is one point. */
static void frustum_uv(Vertex *q,int i,int sides,float bottom,float top,float height){
  float chord=2*sinf(M_PIf/sides),delta=bottom-top;
  float slant=hypotf(height,delta);
  if(fabsf(delta)<=PROFILE_EPSILON){
    float step=bottom*chord;
    set_uv(q,i*step,0);         set_uv(q+1,(i+1)*step,0);
    set_uv(q+2,i*step,slant);   set_uv(q+3,(i+1)*step,slant);
    return;
  }
  float scale=slant/fabsf(delta),angle=2*asinf(chord/(2*scale));
  float outer=fmaxf(bottom,top);
  for(int j=0;j<4;j++){
    float a=(i+j%2)*angle,r=j<2?bottom:top;
    /* 1 - cos(a) loses the height on nearly cylindrical frustums. */
    float half_sine=sinf(a*0.5f);
    set_uv(q+j,scale*r*sinf(a),scale*((outer-r)+2*r*half_sine*half_sine));
  }
}

#endif
