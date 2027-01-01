/* Renderer API - High-level abstraction for OpenGL rendering
 * Provides clean API for mesh and texture management to reduce boilerplate
 */
#ifndef __UI_RENDERER_H__
#define __UI_RENDERER_H__

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <orion/user/gl_compat.h>

bool ui_load_program_with_attributes(const char *vs_src, const char *fs_src,
                                      const char *const *names, size_t count, uint32_t *out_program);

// Texture filter mode
typedef enum {
  R_FILTER_NEAREST = 0,   // Nearest-neighbour (pixel art / UI)
  R_FILTER_LINEAR  = 1,   // Bilinear (smooth)
} R_TextureFilter;

// Texture wrap mode
typedef enum {
  R_WRAP_CLAMP  = 0,      // Clamp to edge (sprites, icons)
  R_WRAP_REPEAT = 1,      // Tile (patterns, selection dashes)
} R_TextureWrap;

// Texture storage and sampling role. SRGBA8 uploads accept straight-alpha
// sRGB bytes and are stored premultiplied in sRGB, as CSS composites.
typedef enum {
  R_TEXTURE_RGBA8_DATA = 0,     // Raw RGBA8 bytes; masks, indices, legacy data.
  R_TEXTURE_SRGBA8_COLOR,        // sRGB bytes premultiplied in that encoding (as CSS composites); stored as RGBA8.
  R_TEXTURE_RGBA16F,             // Premultiplied float RGBA in the UI's sRGB encoding; caller supplies float pixels.
} R_TextureFormat;

typedef enum {
  R_SCREEN_COMPOSITION_AUTO = 0, // Prefer FP16 when supported, else sRGB8.
  R_SCREEN_COMPOSITION_SRGB8,
  R_SCREEN_COMPOSITION_FP16,
} R_ScreenCompositionMode;

// Vertex attribute description
typedef struct {
  GLuint index;           // Attribute index (location in shader)
  GLint size;             // Number of components (1-4)
  GLenum type;            // Data type (GL_FLOAT, GL_SHORT, GL_UNSIGNED_BYTE, etc.)
  GLboolean normalized;   // Whether to normalize fixed-point data
  size_t offset;          // Offset in vertex structure
} R_VertexAttrib;

// Mesh/drawable object - encapsulates VAO, VBO, and vertex format
typedef struct {
  GLuint vao;             // Vertex array object
  GLuint vbo;             // Vertex buffer object
  GLuint ibo;             // Index buffer object (0 if unused)
  size_t vertex_size;     // Size of a single vertex in bytes
  size_t vertex_count;    // Number of vertices currently in buffer
  GLenum draw_mode;       // Drawing mode (GL_TRIANGLES, GL_LINES, etc.)
} R_Mesh;

// Posed geometry in top-down logical coordinates. Positive depth faces the viewer.
typedef struct { float x, y, d, nx, ny, nz; uint8_t rgb[3]; } R_ModelVertex;
typedef struct {
  const R_ModelVertex *points;
  const void *indices;
  int point_count, index_count;
} R_ModelBatch;
#define R_MODEL_MAX_BATCHES 32
typedef struct { uint32_t fbo, color, depth, depth_buffer; int w, h; } R_ModelTarget;
bool R_RenderModel(R_ModelTarget *target, int width, int height, int canvas_w, int canvas_h,
                   const R_ModelBatch *batches, int count);
void R_DestroyModelTarget(R_ModelTarget *target);

// Texture object - encapsulates texture state
typedef struct {
  GLuint id;              // OpenGL texture ID
  int width;              // Texture width in pixels
  int height;             // Texture height in pixels
  GLenum format;          // Texture format (GL_RGBA, GL_RED, etc.)
} R_Texture;


// Mesh management functions
// Initialize a mesh with vertex attributes and drawing mode
void R_MeshInit(R_Mesh* mesh, const R_VertexAttrib* attribs, size_t attrib_count, 
                size_t vertex_size, GLenum draw_mode);

// Upload vertex data to mesh buffer (for static or dynamic geometry)
void R_MeshUpload(R_Mesh* mesh, const void* data, size_t vertex_count);

// Draw the mesh using its current vertex data
void R_MeshDraw(R_Mesh* mesh);

// Upload and draw in one call (efficient for dynamic geometry that changes every frame)
void R_MeshDrawDynamic(R_Mesh* mesh, const void* data, size_t vertex_count);

// Destroy mesh and free GPU resources
void R_MeshDestroy(R_Mesh* mesh);

int R_GetMaxTextureSize(void);

// Texture management functions
// Bind texture to current texture unit
void R_TextureBind(R_Texture* texture);

// Unbind texture from current texture unit
void R_TextureUnbind(void);

// Low-level vertex attribute helpers
// Enable and configure vertex attributes
void R_SetVertexAttribs(const R_VertexAttrib* attribs, size_t count, size_t vertex_size);

// Disable vertex attributes
void R_ClearWindowTarget(uint32_t fbo);
void R_ClearVertexAttribs(size_t count);

// High-level texture helpers (no GL knowledge required in callers)
// Create raw RGBA8 data. Use for masks, indices and packed cell data; RGB is
// not decoded. SRGBA8 input APIs accept straight-alpha sRGB bytes and store
// them premultiplied in sRGB.
uint32_t R_CreateTextureRGBA(int w, int h, const void *rgba,
                              R_TextureFilter filter, R_TextureWrap wrap);
uint32_t R_CreateTexture(int w, int h, R_TextureFormat format,
                         const void *pixels, R_TextureFilter filter,
                         R_TextureWrap wrap);
uint32_t R_CreateTextureSRGBA8(int w, int h, const void *rgba,
                               R_TextureFilter filter, R_TextureWrap wrap);
// True for textures whose sampled RGB is already premultiplied.
bool R_TextureIsPremultiplied(uint32_t tex);
uint32_t R_CreateTextureR8(int w, int h, const void *pixels,
                           R_TextureFilter filter, R_TextureWrap wrap);
bool R_UpdateTextureR8(uint32_t tex, int x, int y, int w, int h,
                       const void *pixels);

// Create/update RG8 textures for text-cell buffers.
uint32_t R_CreateTextureRG8(int w, int h, const void *rg,
                             R_TextureFilter filter, R_TextureWrap wrap);
bool R_UpdateTextureRG8(uint32_t tex, int x, int y, int w, int h,
                        const void *rg);

// Update a sub-region of an existing RGBA texture.
bool R_UpdateTextureRGBA(uint32_t tex, int x, int y, int w, int h,
                         const void *rgba);
// Read raw data bytes unchanged; convert tracked sRGB8/linear FP16 premultiplied
// color textures to straight-alpha sRGB8. Rows are returned top-to-bottom.
bool R_ReadTextureSRGBA8(uint32_t tex, int w, int h, uint8_t *out_rgba);

// Delete a texture by its ID (no-op when id == 0).
void R_DeleteTexture(uint32_t id);

// Per-window render-target helpers.
// Create or resize an FBO+texture pair.  Returns true when *fbo/*tex are
// valid and sized to req_w × req_h.  If they already match, this is a no-op.
bool R_EnsureWindowTarget(uint32_t *fbo, uint32_t *tex,
                          int *cur_w, int *cur_h,
                          int req_w, int req_h);

// Destroy a window render target (no-op when *fbo == 0).
void R_DestroyWindowTarget(uint32_t *fbo, uint32_t *tex,
                           int *w, int *h);

// Screen composition uses one reusable physical-pixel target. The default AUTO
// mode selects FP16 when renderable and blendable, with an sRGB8 fallback.
void R_SetScreenCompositionMode(R_ScreenCompositionMode mode);
R_ScreenCompositionMode R_GetScreenCompositionMode(void);
bool R_BeginScreenComposition(int width, int height, uint32_t clear_color);
void R_PresentScreenComposition(int width, int height);
void R_DestroyScreenComposition(void);
void R_SetFramebufferSRGB(bool enabled);

// Raster state in framebuffer pixels (origin bottom-left). The window system issues no GL itself.
void R_BindWindowTarget(uint32_t fbo);
void R_SetViewport(int x, int y, int w, int h);
void R_SetScissor(int x, int y, int w, int h);   // enables the scissor test
void R_SetClipRoundedRect(int x, int y, int w, int h, float radius);  // rounded clip of UI sprites; radius 0 = off
void R_DisableScissor(void);

void R_BlendPremultiplied(void);

// Blend state
// Enable/disable standard alpha blending (SRC_ALPHA / ONE_MINUS_SRC_ALPHA)
// and pair it with depth-test disable/enable for 2-D UI rendering.
void R_SetBlendMode(bool enabled);


// Immediate GPU operations for custom scene pipelines. See docs/drawing.md.
typedef struct {
  GLint program, vao, buffer, active_texture, texture, viewport[4];
  GLint blend_src_rgb, blend_dst_rgb, blend_src_alpha, blend_dst_alpha, cull_mode;
  GLint draw_fbo, read_fbo, renderbuffer, scissor_box[4], depth_func, front_face;
  GLfloat attribute_color[4], depth_range[2];
  GLboolean scissor, stencil, polygon_offset, color_mask[4];
#ifndef ORION_OPENGL_ES
  GLfloat point_size;
#endif
  GLboolean blend, depth, cull, depth_mask;
} R_GpuSceneState;
void R_GpuBeginScene(R_GpuSceneState *state);
void R_GpuEndScene(const R_GpuSceneState *state);

// Optional depth storage for a color-only window target. Attach between
// BeginScene and EndScene and detach before changing the draw framebuffer.
typedef struct { GLuint buffer; int w, h; } R_SceneDepth;
bool R_AttachSceneDepth(R_SceneDepth *depth, const R_GpuSceneState *scene);
void R_DetachSceneDepth(void);
void R_DestroySceneDepth(R_SceneDepth *depth);

void R_GpuActiveTexture(GLenum texture);
void R_GpuAttachShader(GLuint program, GLuint shader);
void R_GpuBindAttribLocation(GLuint program, GLuint index, const GLchar *name);
void R_GpuBindBuffer(GLenum target, GLuint buffer);
void R_GpuBindTexture(GLenum target, GLuint texture);
void R_GpuBindVertexArray(GLuint array);
void R_GpuBlendFunc(GLenum sfactor, GLenum dfactor);
void R_GpuBufferData(GLenum target, GLsizeiptr size, const GLvoid *data, GLenum usage);
void R_GpuClear(GLbitfield mask);
void R_GpuClearColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
void R_GpuCompileShader(GLuint shader);
GLuint R_GpuCreateProgram(void);
GLuint R_GpuCreateShader(GLenum type);
void R_GpuCullFace(GLenum mode);
void R_GpuDeleteBuffers(GLsizei n, const GLuint *buffers);
void R_GpuDeleteProgram(GLuint program);
void R_GpuDeleteShader(GLuint shader);
void R_GpuDeleteTextures(GLsizei n, const GLuint *textures);
void R_GpuDeleteVertexArrays(GLsizei n, const GLuint *arrays);
void R_GpuDepthMask(GLboolean flag);
void R_GpuDisable(GLenum cap);
void R_GpuDisableVertexAttribArray(GLuint index);
void R_GpuDrawArrays(GLenum mode, GLint first, GLsizei count);
void R_GpuEnable(GLenum cap);
void R_GpuEnableVertexAttribArray(GLuint index);
void R_GpuGenBuffers(GLsizei n, GLuint *buffers);
void R_GpuGenTextures(GLsizei n, GLuint *textures);
void R_GpuGenVertexArrays(GLsizei n, GLuint *arrays);
void R_GpuGenerateMipmap(GLenum target);
void R_GpuGetBooleanv(GLenum pname, GLboolean *params);
void R_GpuGetProgramInfoLog(GLuint program, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
void R_GpuGetProgramiv(GLuint program, GLenum pname, GLint *params);
void R_GpuGetShaderInfoLog(GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
void R_GpuGetShaderiv(GLuint shader, GLenum pname, GLint *params);
GLint R_GpuGetUniformLocation(GLuint program, const GLchar *name);
void R_GpuLinkProgram(GLuint program);
#ifndef ORION_OPENGL_ES
// Fixed point size is a desktop API; ES shaders write gl_PointSize.
void R_GpuPointSize(GLfloat size);
#endif
void R_GpuReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, GLvoid *pixels);
void R_GpuShaderSource(GLuint shader, GLsizei count, const GLchar* const *string, const GLint *length);
void R_GpuTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const GLvoid *pixels);
void R_GpuTexParameteri(GLenum target, GLenum pname, GLint param);
void R_GpuUniform1f(GLint location, GLfloat v0);
void R_GpuUniform1i(GLint location, GLint v0);
void R_GpuUniform2f(GLint location, GLfloat v0, GLfloat v1);
void R_GpuUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2);
void R_GpuUniform3fv(GLint location, GLsizei count, const GLfloat *value);
void R_GpuUniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3);
void R_GpuUniform4fv(GLint location, GLsizei count, const GLfloat *value);
void R_GpuUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat *value);
void R_GpuUseProgram(GLuint program);
void R_GpuVertexAttrib4f(GLuint index, GLfloat x, GLfloat y, GLfloat z, GLfloat w);
void R_GpuVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const GLvoid *pointer);

#endif /* __UI_RENDERER_H__ */
