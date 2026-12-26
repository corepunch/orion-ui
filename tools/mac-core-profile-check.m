#import <AppKit/AppKit.h>
#import <OpenGL/gl3.h>
#import <OpenGL/CGLRenderers.h>
#include <stdio.h>

static const char *gl_string(GLenum name) {
  const GLubyte *value = glGetString(name);
  return value ? (const char *)value : "unavailable";
}

static GLuint compile_shader(GLenum type, const GLchar *source) {
  GLuint shader = glCreateShader(type);
  if (!shader) {
    printf("  glCreateShader failed (0x%x)\n", glGetError());
    return 0;
  }
  glShaderSource(shader, 1, &source, NULL);
  glCompileShader(shader);

  GLint compiled = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (!compiled) {
    GLchar log[2048] = {0};
    glGetShaderInfoLog(shader, sizeof(log), NULL, log);
    printf("  %s compile failed: %s\n",
           type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

static BOOL link_glsl150(void) {
  GLuint vertex = compile_shader(GL_VERTEX_SHADER,
    "#version 150\n"
    "in vec4 position; out vec4 color;\n"
    "void main() { gl_Position = position; color = vec4(1.0); }\n");
  GLuint fragment = compile_shader(GL_FRAGMENT_SHADER,
    "#version 150\n"
    "in vec4 color; out vec4 result;\n"
    "void main() { result = color; }\n");

  GLint linked = GL_FALSE;
  if (vertex && fragment) {
    GLuint program = glCreateProgram();
    if (program) {
      glAttachShader(program, vertex);
      glAttachShader(program, fragment);
      glLinkProgram(program);
      glGetProgramiv(program, GL_LINK_STATUS, &linked);
      if (!linked) {
        GLchar log[2048] = {0};
        glGetProgramInfoLog(program, sizeof(log), NULL, log);
        printf("  program link failed: %s\n", log);
      }
      glDeleteProgram(program);
    } else {
      printf("  glCreateProgram failed (0x%x)\n", glGetError());
    }
  }
  if (vertex) glDeleteShader(vertex);
  if (fragment) glDeleteShader(fragment);
  return linked == GL_TRUE;
}

static BOOL probe(const char *label, const NSOpenGLPixelFormatAttribute *attrs) {
  printf("\n### %s\n\n", label);
  NSOpenGLPixelFormat *format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attrs];
  if (!format) {
    puts("- Pixel format unavailable");
    return NO;
  }
  NSOpenGLContext *context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
  if (!context) {
    puts("- Context unavailable");
    return NO;
  }
  [context makeCurrentContext];
  if ([NSOpenGLContext currentContext] != context) {
    puts("- Context could not be made current");
    return NO;
  }

  GLint screen = [context currentVirtualScreen];
  GLint accelerated = 0;
  [format getValues:&accelerated forAttribute:NSOpenGLPFAAccelerated forVirtualScreen:screen];
  printf("- GL version: %s\n- Renderer: %s\n- GLSL version: %s\n- Accelerated: %s\n",
         gl_string(GL_VERSION), gl_string(GL_RENDERER), gl_string(GL_SHADING_LANGUAGE_VERSION),
         accelerated ? "yes" : "no");
  BOOL linked = link_glsl150();
  printf("- GLSL 150 compile and link: %s\n", linked ? "pass" : "fail");
  [NSOpenGLContext clearCurrentContext];
  return linked;
}

int main(void) {
  @autoreleasepool {
    // Match BuildPixelFormatAttributes(AX_WINDOW_DOUBLEBUFFER) and its fallback.
    const NSOpenGLPixelFormatAttribute pinned[] = {
      NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion3_2Core,
      NSOpenGLPFADepthSize, 24, NSOpenGLPFAStencilSize, 8,
      NSOpenGLPFAColorSize, 24, NSOpenGLPFAAlphaSize, 8,
      NSOpenGLPFADoubleBuffer, NSOpenGLPFAAllowOfflineRenderers,
      NSOpenGLPFAAccelerated, NSOpenGLPFANoRecovery, 0
    };
    const NSOpenGLPixelFormatAttribute legacy[] = {
      NSOpenGLPFAColorSize, 24, NSOpenGLPFAAlphaSize, 8,
      NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersionLegacy,
      NSOpenGLPFAAllowOfflineRenderers, NSOpenGLPFANoRecovery, 0
    };
    const NSOpenGLPixelFormatAttribute minimal[] = {
      NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion3_2Core, 0
    };
    const NSOpenGLPixelFormatAttribute offline[] = {
      NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion3_2Core,
      NSOpenGLPFAAllowOfflineRenderers, 0
    };
    const NSOpenGLPixelFormatAttribute software[] = {
      NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion3_2Core,
      NSOpenGLPFAAllowOfflineRenderers,
      NSOpenGLPFARendererID, kCGLRendererGenericFloatID, 0
    };

    BOOL pinned_pass = probe("Pinned accelerated Core 3.2 window format", pinned);
    probe("Pinned legacy fallback", legacy);
    BOOL minimal_pass = probe("Minimal Core 3.2", minimal);
    BOOL offline_pass = probe("Core 3.2 allowing offline renderers", offline);
    BOOL software_pass = probe("Core 3.2 with Apple Software Renderer", software);
    return (pinned_pass || minimal_pass || offline_pass || software_pass) ? 0 : 1;
  }
}
