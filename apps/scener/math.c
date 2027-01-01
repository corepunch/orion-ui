#include "simplegl.h"

/* The active camera's projection: orthographic when it has a height (camOrtho, metres), else perspective. */
mat4 scene_camera_projection(float fov,float orthoHeight,float aspect,float zn,float zf){
    if(orthoHeight>0){ float h=orthoHeight*0.5f,w=h*aspect; return mat4_ortho(-w,w,-h,h,zn,zf); }
    return mat4_perspective(fov,aspect,zn,zf);
}
