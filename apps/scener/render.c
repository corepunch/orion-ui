/* The renderer follows Doom 3 BFG (neo/renderer in the GPL source). Where to look when changing it:

   here                                   Doom 3 BFG
   -------------------------------------  ---------------------------------------------------------------
   front end, then back end               tr_frontend_*.cpp build the view, tr_backend_draw.cpp only draws
   light_bounds, box_screen_rect          R_AddSingleLight: the light's scissor from its clipped bounds
                                          (idRenderMatrix::ProjectedFullyClippedBounds); empty drops the light
   lit list and its union                 R_OptimizeViewLightsList: no lit surface on screen, no shadows
   shadow_bounds                          R_ShadowBounds (tr_frontend_addlights.cpp)
   view_may_be_inside, z-pass or z-fail   R_ViewPotentiallyInsideInfiniteShadowVolume, renderZFail
                                          (jobs/dynamicshadowvolume/DynamicShadowVolume.cpp)
   s_shadow_vs                            base/renderprogs/shadow.vertex: w=1 stays, w=0 goes to infinity
   prepare_shadow_part: light in model    idInteraction: localLightOrigin (Interaction.cpp)
   space, built on first need and kept
   batches sorted by model and state      draw surfaces sorted by material (R_SortDrawSurfs)
   vertex_cache.c                         VertexCache.h: static buffers that surfaces are ranges of
   shared models placed by matrices       idRenderModel + idRenderEntityLocal::modelMatrix

   Not taken: the depth-bounds test (GL_EXT_depth_bounds_test does not exist in macOS OpenGL), portal
   areas, precomputed pre-light shadow volumes, parallel jobs. Added on top: instancing (GL 3.2), which
   Doom 3 does not use. */
#include <orion/user/gl_compat.h>
#include <math.h>
#include <stdio.h>
#include "vertex_cache.h"
#include <stddef.h>
#include <string.h>
#include "simplegl.h"
#include "shader.h"
#include "model.h"
#include <orion/kernel/renderer.h>

#define MAX_BATCH_VERTS 65536
#define SSAO_DEPTH_DIVISOR 2
#define SSAO_DEPTH_MAX_SIZE 4096

typedef struct { float x, y, z, r, g, b; } LineVert;

static GLuint s_line_vao, s_line_vbo;
static GLuint s_tri_vao, s_tri_vbo;
static GLuint s_shadow_vao, s_shadow_vbo;
static GLuint s_quad_vao, s_quad_vbo;
static GLuint s_shadow_prog;
static GLuint s_image_prog,s_image_vao,s_image_vbo,s_image_ebo;
static GLuint s_ssao_fbo, s_ssao_depth;
static int s_ssao_width, s_ssao_height, s_ssao_ready;
static GLint s_image_viewproj_loc,s_image_color_loc,s_image_sampler_loc,s_image_feed_loc;
static GLuint s_decal_prog;
static GLint s_decal_viewproj_loc,s_decal_color_loc,s_decal_sampler_loc,s_decal_opacity_loc,s_decal_mode_loc;
static vec3 render_srgb_to_linear(vec3 color);
static GLint s_shadow_finite_loc;
static GLint s_shadow_proj_loc, s_shadow_view_loc, s_shadow_color_loc, s_shadow_verts_loc, s_shadow_stride_loc, s_shadow_light_loc, s_shadow_model_loc;
GLuint s_line_prog;
GLint s_line_viewproj_loc;

static const char *s_line_vs =
    "#version 150\n"
    "in vec4 aPos;\n"
    "in vec3 aColor;\n"
    "uniform mat4 uViewProj;\n"
    "out vec3 vColor;\n"
    "void main(){ vColor=aColor; gl_Position=uViewProj*aPos; }\n";

static const char *s_line_fs =
    "#version 150\n"
    "in vec3 vColor;\n"
    "out vec4 frag;\n"
    "void main(){ frag=vec4(vColor,1); }\n";

/* Doom 3's shadow.vertex: no vertex data of its own. Index 2i is mesh vertex i where it is, 2i+1 the same
   vertex pushed to infinity away from the light; positions are read from the mesh's own buffer. */
static const char *s_shadow_vs =
    "#version 150\n"
    "uniform samplerBuffer uVerts;\n"
    "uniform int uStride;\n"
    "uniform vec3 uLight;\n"
    "uniform mat4 uModel;\n"
    "uniform mat4 uProj;\n"
    "uniform mat4 uView;\n"
    "uniform float uFinite;\n"
    "void main(){\n"
    "    int b=(gl_VertexID>>1)*uStride;\n"
    "    vec3 p=vec3(texelFetch(uVerts,b).r,texelFetch(uVerts,b+1).r,texelFetch(uVerts,b+2).r);\n"
    "    vec3 w=(uModel*vec4(p,1.0)).xyz;\n"
    "    vec4 pos=(gl_VertexID&1)==1?vec4(w-uLight,0.0):vec4(w,1.0);\n"
    "    if(uFinite>0.0&&pos.w==0.0) pos=vec4(w+normalize(pos.xyz)*uFinite,1.0);   /* an orthographic view has no point at infinity */\n"
    "    gl_Position=uProj*uView*pos;\n"
    "}\n";

static const char *s_shadow_fs =
    "#version 150\n"
    "uniform vec4 uColor;\n"
    "out vec4 frag;\n"
    "void main(){ frag=uColor; }\n";

static const char *s_image_vs =
    "#version 150\n"
    "in vec3 aPos;\n"
    "in vec2 aUV;\n"
    "in vec3 aNormal;\n"
    "uniform mat4 uViewProj;\n"
    "out vec2 vUV;\n"
    "out float vFront;\n"
    "void main(){ vUV=aUV; vFront=aNormal.z; gl_Position=uViewProj*vec4(aPos,1.0); }\n";

static const char *s_image_fs =
    "#version 150\n"
    "in vec2 vUV;\n"
    "in float vFront;\n"
    "uniform sampler2D uImage;\n"
    "uniform vec3 uColor;\n"
    "uniform bool uFeed;\n"
    "out vec4 frag;\n"
    "void main(){ if(uFeed && vFront<0.5){ frag=vec4(uColor*0.035,1.0); return; }\n"
    "    vec4 pixel=texture(uImage,uFeed?vec2(vUV.x,1.0-vUV.y):vUV); frag=vec4(pixel.rgb*uColor,pixel.a); }\n";

/* A decal after lighting: multiply darkens the lit surface toward the image colour by its alpha (the blend
   multiplies the framebuffer by the output), over blends the colour onto it. */
static const char *s_decal_fs =
    "#version 150\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uImage;\n"
    "uniform vec3 uColor;\n"
    "uniform float uOpacity;\n"
    "uniform int uMode;\n"
    "out vec4 frag;\n"
    "void main(){ vec4 pixel=texture(uImage,vUV); float a=clamp(pixel.a*uOpacity,0.0,1.0); vec3 c=pixel.rgb*uColor;\n"
    "  if(uMode==0) frag=vec4(mix(vec3(1.0),c,a),1.0); else frag=vec4(c,a); }\n";

static void ensure_decal_prog(void) {
    if (s_decal_prog) return;
    if (!ui_load_program_from_source(s_image_vs, s_decal_fs, "aPos", "aUV", NULL, &s_decal_prog)) return;
    s_decal_viewproj_loc = glGetUniformLocation(s_decal_prog, "uViewProj");
    s_decal_color_loc = glGetUniformLocation(s_decal_prog, "uColor");
    s_decal_sampler_loc = glGetUniformLocation(s_decal_prog, "uImage");
    s_decal_opacity_loc = glGetUniformLocation(s_decal_prog, "uOpacity");
    s_decal_mode_loc = glGetUniformLocation(s_decal_prog, "uMode");
}

static void ensure_image_prog(void) {
    if (s_image_prog) return;
    if (!ui_load_program_from_source(s_image_vs, s_image_fs, "aPos", "aUV", "aNormal", &s_image_prog)) return;
    s_image_viewproj_loc = glGetUniformLocation(s_image_prog, "uViewProj");
    s_image_color_loc = glGetUniformLocation(s_image_prog, "uColor");
    s_image_sampler_loc = glGetUniformLocation(s_image_prog, "uImage");
    s_image_feed_loc = glGetUniformLocation(s_image_prog, "uFeed");
    glGenVertexArrays(1, &s_image_vao); glGenBuffers(1, &s_image_vbo); glGenBuffers(1, &s_image_ebo);
}

static GLuint screen_texture(ScreenTexture *image) {
    if(image->texture) return image->texture;
    if(!image->pixels) return 0;
    glGenTextures(1,&image->texture);
    glBindTexture(GL_TEXTURE_2D,image->texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,GL_SRGB8_ALPHA8,image->width,image->height,0,GL_RGBA,GL_UNSIGNED_BYTE,image->pixels);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,0);
    return image->texture;
}

/* Front end: the image program and texture exist (creating them uploads), so the object draws as an image. */
static int screen_image_ready(ScreenTexture *image) {
    ensure_image_prog();
    return s_image_prog && screen_texture(image);
}

static int draw_screen_image(SceneObj *obj,ScreenTexture *image,mat4 viewProj) {
    ensure_image_prog();
    GLuint texture=screen_texture(image);
    if(!s_image_prog||!texture) return 0;
    vec3 color=render_srgb_to_linear(obj->color);
    glUseProgram(s_image_prog);
    mat4 mvp=mat4_mul(viewProj,obj->model);
    glUniformMatrix4fv(s_image_viewproj_loc,1,GL_FALSE,mvp.m);
    glUniform3f(s_image_color_loc,color.x,color.y,color.z);
    glUniform1i(s_image_sampler_loc,0);
    glUniform1i(s_image_feed_loc,image->feed!=NULL);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,texture);
    glBindVertexArray(s_image_vao);
    glBindBuffer(GL_ARRAY_BUFFER,s_image_vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(obj->mesh->nverts*sizeof(Vertex)),obj->mesh->verts,GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,s_image_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(obj->mesh->ntris*sizeof(Tri)),obj->mesh->tris,GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,pos));
    glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,u));
    glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,nrm));
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDrawElements(GL_TRIANGLES,obj->mesh->ntris*3,GL_UNSIGNED_INT,(void*)0);
    glDisable(GL_BLEND);
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1); glDisableVertexAttribArray(2);
    glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D,0); glUseProgram(0);
    return 1;
}

/* Decals over the lit scene: depth-tested against it without writing depth, pulled forward so they never fight
   the surface they lie on. */
static void draw_decals(Scene *s, const int *decals, int ndecals, mat4 viewProj) {
    if (!ndecals) return;
    ensure_image_prog(); ensure_decal_prog();
    if (!s_decal_prog || !s_image_vao) return;
    glUseProgram(s_decal_prog);
    glUniform1i(s_decal_sampler_loc, 0);
    glActiveTexture(GL_TEXTURE0);
    glDepthMask(GL_FALSE); glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE); glDisable(GL_STENCIL_TEST);
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2, -2);
    glEnable(GL_BLEND);
    glBindVertexArray(s_image_vao);
    for (int k = 0; k < ndecals; k++) {
        SceneObj *obj = &s->objs[decals[k]];
        GLuint texture = s->screenTextures[obj->decal - 1].texture;
        if (!texture) continue;
        vec3 color = render_srgb_to_linear(obj->color);
        mat4 mvp = mat4_mul(viewProj, obj->model);
        glUniformMatrix4fv(s_decal_viewproj_loc, 1, GL_FALSE, mvp.m);
        glUniform3f(s_decal_color_loc, color.x, color.y, color.z);
        glUniform1f(s_decal_opacity_loc, obj->decalOpacity);
        glUniform1i(s_decal_mode_loc, obj->decalMode);
        if (obj->decalMode == DECAL_MULTIPLY) glBlendFunc(GL_DST_COLOR, GL_ZERO);
        else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, texture);
        glBindBuffer(GL_ARRAY_BUFFER, s_image_vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(obj->mesh->nverts * sizeof(Vertex)), obj->mesh->verts, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_image_ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(obj->mesh->ntris * sizeof(Tri)), obj->mesh->tris, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, pos));
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, u));
        glDrawElements(GL_TRIANGLES, obj->mesh->ntris * 3, GL_UNSIGNED_INT, (void *)0);
    }
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1);
    glDisable(GL_BLEND); glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthFunc(GL_LESS); glDepthMask(GL_TRUE);
    glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
}

void render_deinit(void) {
    if (s_ssao_fbo) glDeleteFramebuffers(1, &s_ssao_fbo);
    if (s_ssao_depth) glDeleteTextures(1, &s_ssao_depth);
    s_ssao_fbo = s_ssao_depth = 0;
    s_ssao_width = s_ssao_height = s_ssao_ready = 0;
    if(s_image_ebo) glDeleteBuffers(1,&s_image_ebo);
    if(s_image_vbo) glDeleteBuffers(1,&s_image_vbo);
    if(s_image_vao) glDeleteVertexArrays(1,&s_image_vao);
    if(s_image_prog) glDeleteProgram(s_image_prog);
    if(s_decal_prog) glDeleteProgram(s_decal_prog);
    s_decal_prog=0;
    s_image_ebo=s_image_vbo=s_image_vao=s_image_prog=0;
}

void ensure_line_prog(void) {
    if (s_line_prog) return;
    if (!ui_load_program_from_source(s_line_vs, s_line_fs, "aPos", "aColor", NULL, &s_line_prog)) return;
    s_line_viewproj_loc = glGetUniformLocation(s_line_prog, "uViewProj");
}

static void ensure_shadow_prog(void) {
    if (s_shadow_prog) return;
    if (!ui_load_program_from_source(s_shadow_vs, s_shadow_fs, "aPos", NULL, NULL, &s_shadow_prog)) return;
    s_shadow_proj_loc = glGetUniformLocation(s_shadow_prog, "uProj");
    s_shadow_view_loc = glGetUniformLocation(s_shadow_prog, "uView");
    s_shadow_color_loc = glGetUniformLocation(s_shadow_prog, "uColor");
    s_shadow_verts_loc = glGetUniformLocation(s_shadow_prog, "uVerts");
    s_shadow_stride_loc = glGetUniformLocation(s_shadow_prog, "uStride");
    s_shadow_light_loc = glGetUniformLocation(s_shadow_prog, "uLight");
    s_shadow_finite_loc = glGetUniformLocation(s_shadow_prog, "uFinite");
    s_shadow_model_loc = glGetUniformLocation(s_shadow_prog, "uModel");
}

static void ensure_buffers(void) {
    if (s_line_vao) return;
    glGenVertexArrays(1, &s_line_vao);
    glGenBuffers(1, &s_line_vbo);
    glGenVertexArrays(1, &s_tri_vao);
    glGenBuffers(1, &s_tri_vbo);
    glGenVertexArrays(1, &s_shadow_vao);
    glGenBuffers(1, &s_shadow_vbo);
    glBindVertexArray(s_shadow_vao);
    glBindBuffer(GL_ARRAY_BUFFER, s_shadow_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(ShadowVertex), (void *)0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glGenVertexArrays(1, &s_quad_vao);
    glGenBuffers(1, &s_quad_vbo);
}

#ifndef USE_ZPASS
static int extension_present(const char *name) {
    size_t n = strlen(name);
    if (!n || strchr(name, ' ')) return 0;
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; i++) {
        const char *ext = (const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i);
        if (ext && !strcmp(ext, name)) return 1;
    }
    const char *base = (const char *)glGetString(GL_EXTENSIONS), *ext = base;
    if (!ext) return 0;
    while ((ext = strstr(ext, name))) {
        if ((ext == base || ext[-1] == ' ') &&
            (ext[n] == ' ' || ext[n] == '\0')) return 1;
        ext += n;
    }
    return 0;
}

static int shadows_supported(void) {
    static int checked, supported;
    if (!checked) {
        GLint major = 0, minor = 0;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);
        supported = major > 3 || (major == 3 && minor >= 2) ||
                    extension_present("GL_ARB_depth_clamp") ||
                    extension_present("GL_NV_depth_clamp") ||
                    extension_present("GL_EXT_depth_clamp");
        checked = 1;
    }
    return supported;
}
#endif

static vec3 render_srgb_to_linear(vec3 color) {
    return v3(powf(color.x, 2.2f), powf(color.y, 2.2f), powf(color.z, 2.2f));
}

static void draw_mesh_flat_gradient_vbo(Mesh *m, vec3 color, int gradient, vec3 from, vec3 to);
static void draw_mesh_flat_vbo(Mesh *m, vec3 color) { draw_mesh_flat_gradient_vbo(m, color, 0, v3(1,1,1), v3(1,1,1)); }

/* A gradient multiplies the colour by from..to (sRGB multipliers) along Vertex.g. */
static void draw_mesh_flat_gradient_vbo(Mesh *m, vec3 color, int gradient, vec3 from, vec3 to) {
    ensure_buffers();
    ensure_line_prog();
    if (!s_line_prog) return;

    int n = m->ntris * 3;
    LineVert *verts = malloc((size_t)n * sizeof(LineVert));
    for (int i = 0; i < m->ntris; i++) {
        Tri t = m->tris[i];
        for (int j = 0; j < 3; j++) {
            Vertex *v = j == 0 ? &m->verts[t.a] : j == 1 ? &m->verts[t.b] : &m->verts[t.c];
            vec3 c = color;
            if (gradient) {
                vec3 a = render_srgb_to_linear(from), b = render_srgb_to_linear(to);
                float g = v->g < 0 ? 0 : v->g > 1 ? 1 : v->g;
                c = v3(color.x * (a.x + (b.x - a.x) * g), color.y * (a.y + (b.y - a.y) * g), color.z * (a.z + (b.z - a.z) * g));
            }
            verts[i * 3 + j] = (LineVert){ v->pos.x, v->pos.y, v->pos.z, c.x, c.y, c.z };
        }
    }

    glUseProgram(s_line_prog);
    glBindVertexArray(s_tri_vao);
    glBindBuffer(GL_ARRAY_BUFFER, s_tri_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(LineVert)), verts, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void *)(3 * sizeof(float)));
    glDrawArrays(GL_TRIANGLES, 0, n);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glBindVertexArray(0);
    glUseProgram(0);
    free(verts);
}

static void draw_lines_vbo(OverlayLine *lines, int n, int hide_chars, int hide_lights,
                           const char *active_camera) {
    ensure_buffers();
    ensure_line_prog();
    if (!s_line_prog || n <= 0) return;

    LineVert *verts = malloc((size_t)n * 2 * sizeof(LineVert));
    int count = 0;
    for (int i = 0; i < n; i++) {
        OverlayLine *ln = &lines[i];
        if (hide_chars && ln->category == 0) continue;
        if (hide_lights && ln->category >= 1) continue;
        if (ln->camera[0] && active_camera && strcmp(ln->camera, active_camera)) continue;
        vec3 c = render_srgb_to_linear(ln->color);
        verts[count++] = (LineVert){ ln->start.x, ln->start.y, ln->start.z, c.x, c.y, c.z };
        verts[count++] = (LineVert){ ln->end.x,   ln->end.y,   ln->end.z,   c.x, c.y, c.z };
    }

    if (count > 0) {
        glUseProgram(s_line_prog);
        glBindVertexArray(s_line_vao);
        glBindBuffer(GL_ARRAY_BUFFER, s_line_vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(count * sizeof(LineVert)), verts, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void *)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(LineVert), (void *)(3 * sizeof(float)));
        glDrawArrays(GL_LINES, 0, count);
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        glBindVertexArray(0);
        glUseProgram(0);
    }
    free(verts);
}

static void draw_stencil_debug_quad(mat4 proj, mat4 view) {
    ensure_buffers();
    ensure_line_prog();
    if (!s_line_prog) return;

    float verts[] = { -1,-1,0, 1,0,0,  1,-1,0, 1,0,0,  1,1,0, 1,0,0,  -1,1,0, 1,0,0 };
    glUseProgram(s_line_prog);
    glBindVertexArray(s_quad_vao);
    glBindBuffer(GL_ARRAY_BUFFER, s_quad_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)(3 * sizeof(float)));
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glBindVertexArray(0);
    glUseProgram(0);
}

/* ---- Doom 3 style light culling helpers ---- */

#define SHADOW_NEAR_REACH 0.5f   /* m: how far the near plane can reach past the eye into a volume */

typedef struct { int x0, y0, x1, y1; } ScreenRect;   /* pixels, half open, origin bottom left */
static int rect_empty(ScreenRect r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }
static ScreenRect rect_isect(ScreenRect a, ScreenRect b) {
    ScreenRect r = { a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0, a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1 };
    return r;
}
static ScreenRect rect_union(ScreenRect a, ScreenRect b) {
    if (rect_empty(a)) return b;
    if (rect_empty(b)) return a;
    ScreenRect r = { a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1 };
    return r;
}
static void set_scissor(ScreenRect r) { glScissor(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0); }

/* The pixels a world box can touch. Its edges are clipped to the near plane before projecting, so a box
   around or partly behind the camera still gets the right rectangle (Doom 3's ProjectedFullyClippedBounds);
   empty when the box is wholly behind the camera or off screen. */
static ScreenRect box_screen_rect(mat4 viewProj, vec3 lo, vec3 hi, int w, int h) {
    vec4 c[8];
    for (int i = 0; i < 8; i++) {
        float x = (i & 1) ? hi.x : lo.x, y = (i & 2) ? hi.y : lo.y, z = (i & 4) ? hi.z : lo.z;
        mat4_mul_vec4(viewProj, (vec4){x, y, z, 1}, c[i]);
    }
    float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
    for (int i = 0; i < 8; i++) for (int bit = 1; bit <= 4; bit <<= 1) {
        if (i & bit) continue;
        float a[4], b[4];
        memcpy(a, c[i], sizeof(a)); memcpy(b, c[i | bit], sizeof(b));
        float da = a[2] + a[3], db = b[2] + b[3];   /* >= 0 is in front of the near plane */
        if (da < 0 && db < 0) continue;
        if (da < 0) { float t = da / (da - db); for (int k = 0; k < 4; k++) a[k] += (b[k] - a[k]) * t; }
        else if (db < 0) { float t = db / (db - da); for (int k = 0; k < 4; k++) b[k] += (a[k] - b[k]) * t; }
        float *p[2] = { a, b };
        for (int k = 0; k < 2; k++) {
            float iw = 1.0f / fmaxf(p[k][3], 1e-6f);
            float sx = p[k][0] * iw, sy = p[k][1] * iw;
            x0 = fminf(x0, sx); x1 = fmaxf(x1, sx); y0 = fminf(y0, sy); y1 = fmaxf(y1, sy);
        }
    }
    ScreenRect r = { 0, 0, 0, 0 };
    if (x0 > x1) return r;
    r.x0 = (int)floorf(fmaxf((x0 * 0.5f + 0.5f) * (float)w, 0.0f)) - 1;  r.x1 = (int)ceilf(fminf((x1 * 0.5f + 0.5f) * (float)w, (float)w)) + 1;
    r.y0 = (int)floorf(fmaxf((y0 * 0.5f + 0.5f) * (float)h, 0.0f)) - 1;  r.y1 = (int)ceilf(fminf((y1 * 0.5f + 0.5f) * (float)h, (float)h)) + 1;
    ScreenRect full = { 0, 0, w, h };
    return rect_isect(r, full);
}

/* A light's volume of influence: the range box of a point light, else the scene; origin is where its rays start. */
static void light_bounds(const Light *L, vec3 sceneLo, vec3 sceneHi, vec3 *lo, vec3 *hi, vec3 *origin) {
    if (!L->isDirectional && L->range > 0) {
        *lo = v3(L->pos.x - L->range, L->pos.y - L->range, L->pos.z - L->range);
        *hi = v3(L->pos.x + L->range, L->pos.y + L->range, L->pos.z + L->range);
        *origin = L->pos;
        return;
    }
    *lo = sceneLo; *hi = sceneHi;
    *origin = L->isDirectional ? vscale(L->dir, -10000.0f) : L->pos;
}

/* Doom 3's R_ShadowBounds: the model's box stretched, on each axis where the light origin is not
   beyond it, out to the light's bounds. Everything the caster's shadow can reach lies inside. */
static void shadow_bounds(vec3 mlo, vec3 mhi, vec3 llo, vec3 lhi, vec3 o, vec3 *slo, vec3 *shi) {
    *slo = v3(mlo.x > o.x ? mlo.x : llo.x, mlo.y > o.y ? mlo.y : llo.y, mlo.z > o.z ? mlo.z : llo.z);
    *shi = v3(o.x > mhi.x ? mhi.x : lhi.x, o.y > mhi.y ? mhi.y : lhi.y, o.z > mhi.z ? mhi.z : lhi.z);
}

/* Shadow volumes as Doom 3 keeps them: per (light, caster) only indices into the caster's own vertices,
   built the first time a view needs the pair and kept until the scene says its volumes are stale. */
typedef struct { int chunk, first, sides, capChunk, capFirst, caps; } shadow_part_t;   /* sides < 0: not built yet; caps < 0: not built (only z-fail needs them) */
static shadow_part_t *s_part; static int s_partLights, s_partObjs; static const Scene *s_partScene; static unsigned s_partRev, s_partPose;
static void shadow_cache_sync(Scene *s) {
    if (s_partScene == s && s_partRev == s->shadowRev && s_partLights == s->nlights && s_partObjs == s->nobjs) {
        if (s_partPose == s->poseRev) return;
        vcache_index_reset_moving();   /* models moved and nothing else did */
        for (int oi = 0; oi < s->nobjs; oi++) if ((s->objs[oi].mesh && s->objs[oi].mesh->moving) || (s->objs[oi].shadowProxy && s->objs[oi].shadowProxy->mesh.moving))
            for (int li = 0; li < s->nlights; li++) { shadow_part_t *p = &s_part[(size_t)li * (size_t)s->nobjs + (size_t)oi]; p->sides = p->caps = -1; }
        s_partPose = s->poseRev;
        return;
    }
    vcache_index_reset();
    free(s_part);
    size_t n = (size_t)s->nlights * (size_t)s->nobjs;
    s_part = malloc((n ? n : 1) * sizeof(shadow_part_t));
    for (size_t i = 0; i < n; i++) { s_part[i].sides = -1; s_part[i].caps = -1; }
    s_partLights = s->nlights; s_partObjs = s->nobjs; s_partScene = s; s_partRev = s->shadowRev; s_partPose = s->poseRev;
}

/* Where the light's rays start, for the shadow shader: a sun stands far away against its direction. */
#define SHADOW_FINITE_EXTRUSION 2000.0f   /* metres: past any scene Scener renders */
static vec3 shadow_light_origin(const Light *L) { return L->isDirectional ? vscale(L->dir, -10000.0f) : L->pos; }

/* Doom 3's R_ViewPotentiallyInsideInfiniteShadowVolume, conservatively: the view (grown by the near plane)
   inside the box the caster's shadow can reach needs z-fail and caps; anywhere else z-pass and sides do. */
static int view_may_be_inside(vec3 sLo, vec3 sHi, vec3 eye, float reach) {
    return eye.x >= sLo.x - reach && eye.x <= sHi.x + reach && eye.y >= sLo.y - reach && eye.y <= sHi.y + reach &&
           eye.z >= sLo.z - reach && eye.z <= sHi.z + reach;
}

/* Front end: builds what the pair still lacks and sends it to the vertex cache. Uploads end the driver's
   render pass, so none may happen between draws; Doom 3 likewise finishes its shadow volumes before the back end runs. */
static void prepare_shadow_part(Scene *s, int li, int oi, int zfail) {
    shadow_part_t *p = &s_part[(size_t)li * (size_t)s->nobjs + (size_t)oi];
    SceneObj *o = &s->objs[oi];
    Mesh *m = o->shadowProxy ? &o->shadowProxy->mesh : o->mesh;
    vcache_prepare_mesh(m);
    if (p->sides >= 0 && (!zfail || p->caps >= 0)) return;
    const Light *L = &s->lights[li];   /* the light in the model's own space (Doom 3's localLightOrigin) */
    mat4 inv = mat4_affine_inverse(o->model);
    unsigned *ix; int sides;
    int n = build_shadow_indices(m, mat4_xform_point(inv, L->pos), mat4_xform_dir(inv, L->dir), L->isDirectional, &ix, &sides);
    if (p->sides < 0) p->sides = vcache_index_alloc(ix, sides, m->moving, &p->chunk, &p->first);
    if (zfail && p->caps < 0) p->caps = vcache_index_alloc(ix + sides, n - sides, m->moving, &p->capChunk, &p->capFirst);
    free(ix);
}

/* Back end: draws a prepared pair. */
static void draw_shadow_part(Scene *s, int li, int oi, int zfail) {
    shadow_part_t *p = &s_part[(size_t)li * (size_t)s->nobjs + (size_t)oi];
    SceneObj *o = &s->objs[oi];
    Mesh *m = o->shadowProxy ? &o->shadowProxy->mesh : o->mesh;
    if (p->sides <= 0 && (!zfail || p->caps <= 0)) return;
    int first;
    unsigned tex = vcache_mesh_texture(m, &first);
    glBindTexture(GL_TEXTURE_BUFFER, tex);
    glUniformMatrix4fv(s_shadow_model_loc, 1, GL_FALSE, o->model.m);
    glFrontFace(o->mirrored ? GL_CW : GL_CCW);   /* a mirrored model's faces turn the other way */
    if (zfail) {
        glStencilOpSeparate(GL_BACK, GL_KEEP, GL_INCR_WRAP, GL_KEEP);
        glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_DECR_WRAP, GL_KEEP);
        if (p->sides > 0) vcache_index_draw(p->chunk, p->first, p->sides, 2 * first);
        if (p->caps > 0) vcache_index_draw(p->capChunk, p->capFirst, p->caps, 2 * first);
    } else if (p->sides > 0) {
        glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
        glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
        vcache_index_draw(p->chunk, p->first, p->sides, 2 * first);
    }
    glFrontFace(GL_CCW);
}

static void shadow_pass_begin(const Light *L) {
    ensure_shadow_prog();
    glUseProgram(s_shadow_prog);
    vec3 o = shadow_light_origin(L);
    glUniform3f(s_shadow_light_loc, o.x, o.y, o.z);
    glUniform1i(s_shadow_verts_loc, 0);
    glUniform1i(s_shadow_stride_loc, vcache_vertex_floats());
    glActiveTexture(GL_TEXTURE0);
}
static void shadow_pass_end(void) {
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glBindVertexArray(0);
    glUseProgram(0);
}

/* ---- the frame's draw lists (front end output) ---- */

/* Objects of one model and one render state, drawn in one instanced call. */
typedef struct { Mesh *mesh; int mirrored, ramp; model_image_t *image; int first, count; } batch_t;
typedef struct { int obj, zfail; ScreenRect rect; } caster_t;
typedef struct { int active, batchFirst, batchCount, castFirst, castCount; ScreenRect scissor; } light_work_t;

static batch_t *s_batch; static int s_nbatch, s_cbatch;
static caster_t *s_cast; static int s_ncast, s_ccast;
static float *s_inst; static int s_ninst, s_cinst;        /* instances; SHADER_INSTANCE_FLOATS each */
static light_work_t *s_work; static int s_cwork;
static GLuint s_inst_buf, s_inst_tex;
static const Scene *s_sortScene;

static int batch_key_cmp(const void *pa, const void *pb) {
    int ia = *(const int *)pa, ib = *(const int *)pb;
    const SceneObj *a = &s_sortScene->objs[ia], *b = &s_sortScene->objs[ib];
    if (a->mesh != b->mesh) return a->mesh->serial < b->mesh->serial ? -1 : 1;
    if (a->mirrored != b->mirrored) return a->mirrored - b->mirrored;
    if (a->ramp != b->ramp) return a->ramp - b->ramp;
    if (a->image != b->image) return (a->image ? a->image->serial : 0) - (b->image ? b->image->serial : 0);
    return ia - ib;   /* scene order within a batch, so equal depths resolve the same way every run */
}

/* Sorts the objects by model and state (Doom 3 sorts its draw surfaces by material) and appends their
   instances and batches; returns the first batch, *count how many. */
static int add_batches(Scene *s, int *idx, int n, int *count) {
    int first = s_nbatch;
    s_sortScene = s;
    qsort(idx, (size_t)n, sizeof(int), batch_key_cmp);
    if ((s_ninst + n) > s_cinst) {
        s_cinst = (s_ninst + n) * 2;
        s_inst = realloc(s_inst, (size_t)s_cinst * SHADER_INSTANCE_FLOATS * sizeof(float));
    }
    for (int i = 0; i < n; i++) {
        SceneObj *o = &s->objs[idx[i]];
        batch_t *last = s_nbatch > first ? &s_batch[s_nbatch - 1] : NULL;
        if (!last || last->mesh != o->mesh || last->mirrored != o->mirrored || last->ramp != o->ramp || last->image != o->image) {
            batch_t b = { o->mesh, o->mirrored, o->ramp, o->image, s_ninst, 0 };
            DA_PUSH(s_batch, s_nbatch, s_cbatch, b);
            last = &s_batch[s_nbatch - 1];
            vcache_prepare_mesh(o->mesh);
            if (o->image) model_image_texture(o->image);
        }
        shader_fill_instance(s_inst + (size_t)s_ninst * SHADER_INSTANCE_FLOATS, o);
        s_ninst++; last->count++;
    }
    *count = s_nbatch - first;
    return first;
}

static GLuint s_map_buf, s_map_tex;
/* Every object's maps, as one table the fragment shader reads (shader_fill_maps); part of the front end. */
static void upload_maps(const Scene *s) {
    if (!s_map_buf) { glGenBuffers(1, &s_map_buf); glGenTextures(1, &s_map_tex); }
    size_t floats = (size_t)(s->nmaps ? s->nmaps : 1) * MAP_TEXELS * 4;
    float *t = calloc(floats, sizeof(float));
    if (t && s->nmaps) shader_fill_maps(t, s->maps, s->nmaps);
    glBindBuffer(GL_TEXTURE_BUFFER, s_map_buf);
    glBufferData(GL_TEXTURE_BUFFER, (GLsizeiptr)(floats * sizeof(float)), t, GL_STREAM_DRAW);
    glBindTexture(GL_TEXTURE_BUFFER, s_map_tex);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, s_map_buf);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
    free(t);
}

static void upload_instances(void) {
    if (!s_inst_buf) {
        glGenBuffers(1, &s_inst_buf);
        glGenTextures(1, &s_inst_tex);
    }
    glBindBuffer(GL_TEXTURE_BUFFER, s_inst_buf);
    glBufferData(GL_TEXTURE_BUFFER, (GLsizeiptr)((size_t)(s_ninst ? s_ninst : 1) * SHADER_INSTANCE_FLOATS * sizeof(float)), s_ninst ? s_inst : NULL, GL_STREAM_DRAW);
    glBindTexture(GL_TEXTURE_BUFFER, s_inst_tex);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, s_inst_buf);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
}

static void draw_batches(Scene *s, int first, int count, int ramps) {
    for (int i = first; i < first + count; i++) {
        batch_t *b = &s_batch[i];
        if (b->mirrored) glFrontFace(GL_CW);   /* a mirroring matrix turns the faces around */
        shader_set_ramp(ramps && b->ramp >= 0 ? s->ramps[b->ramp].shade : NULL);
        shader_set_image(b->image ? b->image->texture : 0);
        shader_draw_instances(b->mesh, b->first, b->count);
        if (b->mirrored) glFrontFace(GL_CCW);
    }
}

static int prepare_ssao_depth(int w, int h) {
    int width = (w + SSAO_DEPTH_DIVISOR - 1) / SSAO_DEPTH_DIVISOR;
    int height = (h + SSAO_DEPTH_DIVISOR - 1) / SSAO_DEPTH_DIVISOR;
    if (width > SSAO_DEPTH_MAX_SIZE) width = SSAO_DEPTH_MAX_SIZE;
    if (height > SSAO_DEPTH_MAX_SIZE) height = SSAO_DEPTH_MAX_SIZE;
    if (width == s_ssao_width && height == s_ssao_height) return s_ssao_ready;

    GLint draw_fbo, read_fbo, texture;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    if (!s_ssao_fbo) glGenFramebuffers(1, &s_ssao_fbo);
    if (s_ssao_depth) glDeleteTextures(1, &s_ssao_depth);
    glGenTextures(1, &s_ssao_depth);
    glBindTexture(GL_TEXTURE_2D, s_ssao_depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, (GLuint)texture);
    glBindFramebuffer(GL_FRAMEBUFFER, s_ssao_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s_ssao_depth, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw_fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read_fbo);
    s_ssao_width = width;
    s_ssao_height = height;
    s_ssao_ready = status == GL_FRAMEBUFFER_COMPLETE;
    if (!s_ssao_ready) {
        fprintf(stderr, "[scener] SSAO depth framebuffer %dx%d is incomplete (0x%x)\n", width, height, status);
        fflush(stderr);
    }
    return s_ssao_ready;
}

static void draw_ssao_depth(Scene *s, int first, int count, int w, int h) {
    GLint draw_fbo;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_ssao_fbo);
    glViewport(0, 0, s_ssao_width, s_ssao_height);
    const GLfloat far_depth = 1.0f;
    glClearBufferfv(GL_DEPTH, 0, &far_depth);
    shader_set_depth_only(1);
    draw_batches(s, first, count, 0);
    shader_set_depth_only(0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw_fbo);
    glViewport(0, 0, w, h);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

bool render_is_apple_software(void) {
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    return renderer && strstr(renderer, "Apple Software Renderer");
}

static int screen_feed_target(ScreenTexture *t) {
    glGenFramebuffers(1, &t->framebuffer);
    glGenTextures(1, &t->texture);
    glGenRenderbuffers(1, &t->depth);
    glBindTexture(GL_TEXTURE_2D, t->texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, t->width, t->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindRenderbuffer(GL_RENDERBUFFER, t->depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, t->width, t->height);
    glBindFramebuffer(GL_FRAMEBUFFER, t->framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->texture, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, t->depth);
    GLenum status=glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if(status==GL_FRAMEBUFFER_COMPLETE) return 1;
    fprintf(stderr,"[scener] screen scene '%s': %dx%d framebuffer incomplete (0x%x)\n",t->path,t->width,t->height,status);
    glDeleteFramebuffers(1,&t->framebuffer); glDeleteTextures(1,&t->texture); glDeleteRenderbuffers(1,&t->depth);
    t->framebuffer=t->texture=t->depth=0; t->targetFailed=1;
    return 0;
}

static void render_screen_feed(ScreenTexture *t,float sceneTime,int flags) {
    flags=(flags & (DBG_NO_SHADOWS | DBG_SSAO)) | DBG_HIDE_GIZMOS | DBG_HIDE_LIGHTS;
    Scene *feed=t->feed;
    float time=t->fixedTime?t->feedTime:sceneTime;
    if(t->targetFailed || (t->rendered && feed->time==time && t->flags==flags)) return;
    if(feed->time!=time) scene_set_time(feed,time);
    GLint draw,read,buffer;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    glGetIntegerv(GL_RENDERBUFFER_BINDING,&buffer);
    glActiveTexture(GL_TEXTURE0);
    if(t->framebuffer || screen_feed_target(t)){
        t->texturesReady=1;
        glBindFramebuffer(GL_FRAMEBUFFER,t->framebuffer);
        glDisable(GL_SCISSOR_TEST);
        mat4 projection=scene_camera_projection(feed->camFov,feed->camOrtho,
            (float)t->width/t->height,SCENER_NEAR,SCENER_FAR);
        mat4 view=mat4_lookat(feed->camPos,feed->camLook,feed->worldUp);
        render_frame(feed,t->width,t->height,projection,view,feed->camPos,vnorm(vsub(feed->camLook,feed->camPos)),flags);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)draw);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,t->texture);
        glGenerateMipmap(GL_TEXTURE_2D);
        t->rendered=1; t->flags=flags;
    }
    glBindTexture(GL_TEXTURE_2D,0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)draw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)read);
    glBindRenderbuffer(GL_RENDERBUFFER,(GLuint)buffer);
}

void render_frame(Scene *s, int w, int h, mat4 proj, mat4 view,
                  vec3 camPos, vec3 camLook, int flags) {
    /* Finish camera feeds before this view owns the shared batch and shadow scratch. */
    mat4 viewProj = mat4_mul(proj, view);
    if (s->nscreenTextures && !(flags & (DBG_FLAT | DBG_WIREFRAME))) for (int i=0;i<s->nobjs;i++){
        SceneObj *o=&s->objs[i];
        if(!o->renderable || o->screenTexture<0) continue;
        ScreenTexture *t=&s->screenTextures[o->screenTexture];
        if(t->feed && !rect_empty(box_screen_rect(viewProj,o->bmin,o->bmax,w,h)))
            render_screen_feed(t,s->time,flags);
    }
    if (!scene_is_prefab_mode(s)) scene_rebuild_camera_gizmos(s, h > 0 ? (float)w / (float)h : 1.0f);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE);
    glDisable(GL_POLYGON_OFFSET_FILL); glDisable(GL_POLYGON_OFFSET_LINE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDepthMask(GL_TRUE); glStencilMask(0xFF);
    glFrontFace(GL_CCW); glCullFace(GL_BACK); glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDepthRange(0.0, 1.0);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glViewport(0, 0, w, h);
    vcache_collect();   /* vertex cache ranges of meshes freed since the last frame */
    vec3 bg = render_srgb_to_linear(s->bg);
    glClearColor(bg.x, bg.y, bg.z, (flags & DBG_TRANSPARENT) ? 0.0f : 1.0f);
    glClearStencil(0);
    ensure_buffers();
    ensure_line_prog();
    ensure_shadow_prog();

    if (s_line_prog) {
        glUseProgram(s_line_prog);
        glUniformMatrix4fv(s_line_viewproj_loc, 1, GL_FALSE, viewProj.m);
        glUseProgram(0);
    }
    if (s_shadow_prog) {
        glUseProgram(s_shadow_prog);
        glUniformMatrix4fv(s_shadow_proj_loc, 1, GL_FALSE, proj.m);
        glUniformMatrix4fv(s_shadow_view_loc, 1, GL_FALSE, view.m);
        glUniform4f(s_shadow_color_loc, 1.0f, 0.0f, 0.0f, 1.0f);
        /* An orthographic projection (w row 0 0 0 1) sends w=0 to no point: extrude shadows a finite, long way
           instead; depth clamping keeps the far ends inside the depth range as it does for infinite ones. */
        glUniform1f(s_shadow_finite_loc, proj.m[15] > 0.5f ? SHADOW_FINITE_EXTRUSION : 0.0f);
        glUseProgram(0);
    }

    if(flags & DBG_WIREFRAME){
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
        for(int i=0;i<s->nobjs;i++)if(s->objs[i].renderable){ Mesh w; scene_obj_world_mesh(&s->objs[i],&w); draw_mesh_flat_vbo(&w,v3(1,1,1)); mesh_free(&w); }
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        return;
    }

    /* ---- Front end: decide what the frame draws, build and upload it. Nothing is drawn here, because an upload
       between draws ends the driver's render pass (Doom 3 finishes its front end before the back end runs). ---- */
    vec3 ambient = render_srgb_to_linear(s->ambient);
    s_nbatch = s_ncast = s_ninst = 0;
    static int *list, *screens, *decals; static int listCap;
    if (listCap < s->nobjs) {
        free(list); free(screens); free(decals);
        list = malloc((size_t)s->nobjs * sizeof(int)); screens = malloc((size_t)s->nobjs * sizeof(int));
        decals = malloc((size_t)s->nobjs * sizeof(int)); listCap = s->nobjs;
    }
    if (s_cwork < s->nlights) { free(s_work); s_work = malloc((size_t)s->nlights * sizeof(light_work_t)); s_cwork = s->nlights; }

    /* the depth-filling pass: everything in view; screens with an image draw as images */
    int nlist = 0, nscreens = 0, ndecals = 0;
    vec3 sceneLo = v3(INFINITY, INFINITY, INFINITY), sceneHi = v3(-INFINITY, -INFINITY, -INFINITY);
    for (int i = 0; i < s->nobjs; i++) {
        SceneObj *o = &s->objs[i];
        if (!o->mesh || !o->mesh->nverts) continue;
        sceneLo = v3(fminf(sceneLo.x, o->bmin.x), fminf(sceneLo.y, o->bmin.y), fminf(sceneLo.z, o->bmin.z));
        sceneHi = v3(fmaxf(sceneHi.x, o->bmax.x), fmaxf(sceneHi.y, o->bmax.y), fmaxf(sceneHi.z, o->bmax.z));
        if(o->shadowProxy){
            sceneLo=v3(fminf(sceneLo.x,o->shadowProxy->bmin.x),fminf(sceneLo.y,o->shadowProxy->bmin.y),fminf(sceneLo.z,o->shadowProxy->bmin.z));
            sceneHi=v3(fmaxf(sceneHi.x,o->shadowProxy->bmax.x),fmaxf(sceneHi.y,o->shadowProxy->bmax.y),fmaxf(sceneHi.z,o->shadowProxy->bmax.z));
        }
        if (!o->renderable || rect_empty(box_screen_rect(viewProj, o->bmin, o->bmax, w, h))) continue;
        if (o->decal) {
            if (!(flags & DBG_FLAT) && screen_texture(&s->screenTextures[o->decal - 1])) decals[ndecals++] = i;
            continue;
        }
        if (o->screenTexture >= 0 && !(flags & DBG_FLAT) && screen_image_ready(&s->screenTextures[o->screenTexture])) screens[nscreens++] = i;
        else list[nlist++] = i;
    }
    int fillCount, fillFirst = add_batches(s, list, nlist, &fillCount);

    /* Lights, the way Doom 3 does them (tr_frontend_addlights.cpp): each light gets the screen rectangle of its
       clipped bounds and drops out when that is empty; only surfaces inside it are lit; a light with no lit
       surface on screen draws no shadows; a caster is drawn only if the box its shadow can reach
       (R_ShadowBounds) meets the lit rectangle, and under that scissor. */
    shadow_cache_sync(s);
    for (int li = 0; li < s->nlights && !(flags & DBG_FLAT); li++) {
        Light *L = &s->lights[li];
        light_work_t *wk = &s_work[li];
        memset(wk, 0, sizeof(*wk));
        vec3 lightLo, lightHi, lightOrigin;
        light_bounds(L, sceneLo, sceneHi, &lightLo, &lightHi, &lightOrigin);
        ScreenRect lightRect = box_screen_rect(viewProj, lightLo, lightHi, w, h);
        if (rect_empty(lightRect)) continue;   /* the light cannot be seen from here */

        int nlit = 0; ScreenRect litUnion = {0, 0, 0, 0};
        for (int i = 0; i < s->nobjs; i++) {
            SceneObj *o = &s->objs[i];
            if (!o->renderable || o->unlit || !o->mesh || !o->mesh->nverts || !light_reaches_bounds(L, o->bmin, o->bmax)) continue;
            ScreenRect r = rect_isect(box_screen_rect(viewProj, o->bmin, o->bmax, w, h), lightRect);
            if (rect_empty(r)) continue;
            list[nlit++] = i; litUnion = rect_union(litUnion, r);
        }
        if (!nlit) continue;   /* nothing it lights is on screen, so its shadows would be invisible too */
        wk->active = 1;
        wk->scissor = rect_isect(lightRect, litUnion);
        wk->batchFirst = add_batches(s, list, nlit, &wk->batchCount);

        wk->castFirst = s_ncast;
        int shadows = !(flags & DBG_NO_SHADOWS) && L->castsShadow;
#ifndef USE_ZPASS
        shadows = shadows && shadows_supported();
#endif
        for (int i = 0; shadows && i < s->nobjs; i++) {
            SceneObj *o = &s->objs[i];
            Mesh *shadowMesh=o->shadowProxy?&o->shadowProxy->mesh:o->mesh;
            if (!o->castsShadow || !shadowMesh || !shadowMesh->nverts) continue;
            vec3 sLo, sHi;
            vec3 casterLo=o->shadowProxy?o->shadowProxy->bmin:o->bmin,casterHi=o->shadowProxy?o->shadowProxy->bmax:o->bmax;
            if (!light_reaches_bounds(L, casterLo, casterHi)) continue;
            shadow_bounds(casterLo, casterHi, lightLo, lightHi, lightOrigin, &sLo, &sHi);
            ScreenRect r = rect_isect(box_screen_rect(viewProj, sLo, sHi, w, h), wk->scissor);
            if (rect_empty(r)) continue;   /* its shadow cannot reach anything on screen */
            /* z-pass relies on the caster's own depth to hide where its volume starts; an invisible caster
               (renderable="0": a shadow catcher pass) has none, so it always takes z-fail with caps */
            caster_t c = { i, !o->renderable || o->shadowProxy || view_may_be_inside(sLo, sHi, camPos, SHADOW_NEAR_REACH), r };
            DA_PUSH(s_cast, s_ncast, s_ccast, c);
            prepare_shadow_part(s, li, c.obj, c.zfail);
        }
        wk->castCount = s_ncast - wk->castFirst;
    }
    vcache_flush();
    upload_instances();
    upload_maps(s);
    int ssao = (flags & DBG_SSAO) && !(flags & DBG_FLAT) && fillCount > 0 &&
        (ambient.x > 0 || ambient.y > 0 || ambient.z > 0) && prepare_ssao_depth(w, h);

    /* ---- Back end: draws only. ---- */
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    GLint saved_occlusion_texture;
    glActiveTexture(GL_TEXTURE3);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &saved_occlusion_texture);
    glActiveTexture(GL_TEXTURE0);
    shader_bind();
    shader_set_viewproj(viewProj);
    shader_set_instances(s_inst_tex);
    shader_set_maps(s_map_tex);
    shader_set_occlusion(0, proj, view, w, h);
    if (ssao) draw_ssao_depth(s, fillFirst, fillCount, w, h);
    /* Clear after the FBO switch so Apple GL encodes the background to sRGB. */
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    if (nscreens) {
        for (int k = 0; k < nscreens; k++)
            draw_screen_image(&s->objs[screens[k]], &s->screenTextures[s->objs[screens[k]].screenTexture], viewProj);
        shader_bind();
    }
    shader_set_camera_pos(camPos);

    int aoDirect = ssao && s->aoDirect > 0;
    shader_set_occlusion_look(s->aoRadius > 0 ? s->aoRadius : SCENE_AO_RADIUS, s->aoStrength, s->aoDirect);
    if (ssao) shader_set_occlusion(s_ssao_depth, proj, view, w, h);

    /* the depth-filling pass: ambient light and the sky mirrored in glossy surfaces, in one draw per batch */
    if (flags & DBG_FLAT) shader_set_ambient(1, v3(1, 1, 1), 0, v3(0, 0, 0));
    else shader_set_ambient(1, ambient, s->skyReflection > 0, vscale(s->ambient, s->skyReflection));
    draw_batches(s, fillFirst, fillCount, 0);
    if (ssao && !aoDirect) shader_set_occlusion(0, proj, view, w, h);
    shader_set_ambient(0, v3(0, 0, 0), 0, v3(0, 0, 0));
    /* Light accumulation uses the opaque pass's depth without modifying it. */
    glDepthMask(GL_FALSE);
    bool light_scissor = !render_is_apple_software();
    for (int li = 0; li < s->nlights && !(flags & DBG_FLAT); li++) {
        light_work_t *wk = &s_work[li];
        if (!wk->active) continue;
        Light *L = &s->lights[li];
        shader_set_light(L);
        /* A light scissor can cause seams on Apple Software Renderer where it
           differs from the opaque pass. Unshadowed lights can use shader falloff alone. */
        bool scissor = light_scissor || wk->castCount > 0;
        if (scissor) glEnable(GL_SCISSOR_TEST);
        else glDisable(GL_SCISSOR_TEST);
        if (wk->castCount > 0) {
            set_scissor(wk->scissor);
            glClear(GL_STENCIL_BUFFER_BIT);
            shader_unbind();
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            glEnable(GL_STENCIL_TEST);
            glStencilMask(0xFF);
            glStencilFunc(GL_ALWAYS, 0, 0xFF);
            glDisable(GL_CULL_FACE);
            glEnable(GL_DEPTH_CLAMP);   /* far caps and sides at infinity stay inside the depth range */
            shadow_pass_begin(L);
            for (int k = wk->castFirst; k < wk->castFirst + wk->castCount; k++) { set_scissor(s_cast[k].rect); draw_shadow_part(s, li, s_cast[k].obj, s_cast[k].zfail); }
            shadow_pass_end();
            glDisable(GL_DEPTH_CLAMP);

            if (flags & DBG_WIRE_SHADOWVOL) {
                glDisable(GL_STENCIL_TEST);
                glEnable(GL_POLYGON_OFFSET_LINE);
                glPolygonOffset(-1, -1);
                glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                glDepthFunc(GL_LEQUAL);
                glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
                shadow_pass_begin(L);
                for (int k = wk->castFirst; k < wk->castFirst + wk->castCount; k++) { set_scissor(s_cast[k].rect); draw_shadow_part(s, li, s_cast[k].obj, s_cast[k].zfail); }
                shadow_pass_end();
                glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
                glDisable(GL_POLYGON_OFFSET_LINE);
                glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
                glDepthFunc(GL_LESS);
                glEnable(GL_STENCIL_TEST);
            }

            shader_bind();
            shader_set_instances(s_inst_tex);
            shader_set_maps(s_map_tex);
            glEnable(GL_CULL_FACE);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glStencilFunc(GL_EQUAL, 0, 0xFF);
            glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        }
        if (scissor) set_scissor(wk->scissor);
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        draw_batches(s, wk->batchFirst, wk->batchCount, 1);
        glDisable(GL_BLEND);
        if (wk->castCount > 0) glDisable(GL_STENCIL_TEST);
        glDepthFunc(GL_LESS);
        glDisable(GL_SCISSOR_TEST);
        glFlush();   /* hand this light's work to the GPU: the driver otherwise queues every light's passes in memory */
    }
    if (aoDirect) shader_set_occlusion(0, proj, view, w, h);

    shader_unbind();
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, (GLuint)saved_occlusion_texture);
    glActiveTexture(GL_TEXTURE0);
    glDepthMask(GL_TRUE);
    if (flags & DBG_FLAT) return;
    draw_decals(s, decals, ndecals, viewProj);

    /* Overlay lines */
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    draw_lines_vbo(s->overlayLines, s->noverlayLines,
                   flags & DBG_HIDE_CHARS, flags & DBG_HIDE_LIGHTS,
                   s->activeCamera);

    if (flags & DBG_SHOW_STENCIL) {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_NOTEQUAL, 0, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        draw_stencil_debug_quad(proj, view);
        glDisable(GL_STENCIL_TEST);
        glDepthMask(GL_TRUE);
    }

    if (!(flags & DBG_HIDE_GIZMOS))
        gizmo_draw(s, camPos, camLook, s->camFov, w, h);
}
