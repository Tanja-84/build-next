/*
 * bn_gl.h — минимальный слой OpenGL без внешних загрузчиков.
 *
 * Web (Emscripten): прямые вызовы WebGL2 через <GLES3/gl3.h>.
 * Native: OpenGL 3.3 core. Нужные типы, константы и указатели объявлены здесь,
 * функции загружаются через переданный платформой getproc (SDL_GL_GetProcAddress).
 * Системные GL-заголовки не нужны.
 *
 * Шейдеры пишутся на общем подмножестве GLSL ES 3.00 / GLSL 3.30.
 * Отличается только строка #version, её добавляет bn_gl_shader_header().
 */
#ifndef BN_GL_H
#define BN_GL_H

#include <stddef.h>
#include <stdint.h>

#if defined(__EMSCRIPTEN__)
  #include <GLES3/gl3.h>
  #define BN_GL_SHADER_HEADER "#version 300 es\n"
#else
  #define BN_GL_SHADER_HEADER "#version 330 core\n"

  #if defined(_WIN32) && !defined(_WIN64)
    #define BN_APIENTRY __stdcall
  #else
    #define BN_APIENTRY
  #endif

  typedef unsigned int   GLenum;
  typedef unsigned int   GLuint;
  typedef int            GLint;
  typedef int            GLsizei;
  typedef unsigned char  GLboolean;
  typedef unsigned int   GLbitfield;
  typedef char           GLchar;
  typedef unsigned char  GLubyte;

  #define GL_FALSE                 0
  #define GL_TRUE                  1
  #define GL_TRIANGLES             0x0004
  #define GL_UNSIGNED_BYTE         0x1401
  #define GL_TEXTURE_2D            0x0DE1
  #define GL_UNPACK_ALIGNMENT      0x0CF5
  #define GL_COLOR_BUFFER_BIT      0x00004000
  #define GL_NEAREST               0x2600
  #define GL_TEXTURE_MAG_FILTER    0x2800
  #define GL_TEXTURE_MIN_FILTER    0x2801
  #define GL_TEXTURE_WRAP_S        0x2802
  #define GL_TEXTURE_WRAP_T        0x2803
  #define GL_CLAMP_TO_EDGE         0x812F
  #define GL_TEXTURE0              0x84C0
  #define GL_TEXTURE1              0x84C1
  #define GL_RED                   0x1903
  #define GL_RGB                   0x1907
  #define GL_RGBA                  0x1908
  #define GL_PACK_ALIGNMENT        0x0D05
  #define GL_R8                    0x8229
  #define GL_RGBA8                 0x8058
  #define GL_FRAGMENT_SHADER       0x8B30
  #define GL_VERTEX_SHADER         0x8B31
  #define GL_COMPILE_STATUS        0x8B81
  #define GL_LINK_STATUS           0x8B82
  #define GL_INFO_LOG_LENGTH       0x8B84
  #define GL_VERSION               0x1F02
  #define GL_RENDERER              0x1F01
  #define GL_NO_ERROR              0

  /* X-список функций: (возвращаемый тип, имя, аргументы) */
  #define BN_GL_FUNCS(X) \
    X(void,           glViewport,          (GLint x, GLint y, GLsizei w, GLsizei h)) \
    X(void,           glClearColor,        (float r, float g, float b, float a)) \
    X(void,           glClear,             (GLbitfield mask)) \
    X(GLenum,         glGetError,          (void)) \
    X(const GLubyte*, glGetString,         (GLenum name)) \
    X(void,           glPixelStorei,       (GLenum pname, GLint param)) \
    X(void,           glGenTextures,       (GLsizei n, GLuint *tex)) \
    X(void,           glDeleteTextures,    (GLsizei n, const GLuint *tex)) \
    X(void,           glBindTexture,       (GLenum target, GLuint tex)) \
    X(void,           glActiveTexture,     (GLenum unit)) \
    X(void,           glTexParameteri,     (GLenum target, GLenum pname, GLint param)) \
    X(void,           glTexImage2D,        (GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type, const void *data)) \
    X(void,           glTexSubImage2D,     (GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, const void *data)) \
    X(GLuint,         glCreateShader,      (GLenum type)) \
    X(void,           glShaderSource,      (GLuint sh, GLsizei count, const GLchar *const *src, const GLint *len)) \
    X(void,           glCompileShader,     (GLuint sh)) \
    X(void,           glGetShaderiv,       (GLuint sh, GLenum pname, GLint *out)) \
    X(void,           glGetShaderInfoLog,  (GLuint sh, GLsizei max, GLsizei *len, GLchar *log)) \
    X(void,           glDeleteShader,      (GLuint sh)) \
    X(GLuint,         glCreateProgram,     (void)) \
    X(void,           glAttachShader,      (GLuint prog, GLuint sh)) \
    X(void,           glLinkProgram,       (GLuint prog)) \
    X(void,           glGetProgramiv,      (GLuint prog, GLenum pname, GLint *out)) \
    X(void,           glGetProgramInfoLog, (GLuint prog, GLsizei max, GLsizei *len, GLchar *log)) \
    X(void,           glDeleteProgram,     (GLuint prog)) \
    X(void,           glUseProgram,        (GLuint prog)) \
    X(GLint,          glGetUniformLocation,(GLuint prog, const GLchar *name)) \
    X(void,           glUniform1i,         (GLint loc, GLint v)) \
    X(void,           glUniform1f,         (GLint loc, float v)) \
    X(void,           glUniform2f,         (GLint loc, float a, float b)) \
    X(void,           glUniform4f,         (GLint loc, float a, float b, float c, float d)) \
    X(void,           glGenVertexArrays,   (GLsizei n, GLuint *vao)) \
    X(void,           glDeleteVertexArrays,(GLsizei n, const GLuint *vao)) \
    X(void,           glBindVertexArray,   (GLuint vao)) \
    X(void,           glDrawArrays,        (GLenum mode, GLint first, GLsizei count)) \
    X(void,           glReadPixels,        (GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void *data))

  #define BN_GL_DECLARE(ret, name, args) \
    typedef ret (BN_APIENTRY *bn_pfn_##name) args; \
    extern bn_pfn_##name bn_##name;
  BN_GL_FUNCS(BN_GL_DECLARE)
  #undef BN_GL_DECLARE

  /* Код пишет обычные имена gl*, а на native они ведут на загруженные указатели. */
  #define glViewport           bn_glViewport
  #define glClearColor         bn_glClearColor
  #define glClear              bn_glClear
  #define glGetError           bn_glGetError
  #define glGetString          bn_glGetString
  #define glPixelStorei        bn_glPixelStorei
  #define glGenTextures        bn_glGenTextures
  #define glDeleteTextures     bn_glDeleteTextures
  #define glBindTexture        bn_glBindTexture
  #define glActiveTexture      bn_glActiveTexture
  #define glTexParameteri      bn_glTexParameteri
  #define glTexImage2D         bn_glTexImage2D
  #define glTexSubImage2D      bn_glTexSubImage2D
  #define glCreateShader       bn_glCreateShader
  #define glShaderSource       bn_glShaderSource
  #define glCompileShader      bn_glCompileShader
  #define glGetShaderiv        bn_glGetShaderiv
  #define glGetShaderInfoLog   bn_glGetShaderInfoLog
  #define glDeleteShader       bn_glDeleteShader
  #define glCreateProgram      bn_glCreateProgram
  #define glAttachShader       bn_glAttachShader
  #define glLinkProgram        bn_glLinkProgram
  #define glGetProgramiv       bn_glGetProgramiv
  #define glGetProgramInfoLog  bn_glGetProgramInfoLog
  #define glDeleteProgram      bn_glDeleteProgram
  #define glUseProgram         bn_glUseProgram
  #define glGetUniformLocation bn_glGetUniformLocation
  #define glUniform1i          bn_glUniform1i
  #define glUniform1f          bn_glUniform1f
  #define glUniform2f          bn_glUniform2f
  #define glUniform4f          bn_glUniform4f
  #define glGenVertexArrays    bn_glGenVertexArrays
  #define glDeleteVertexArrays bn_glDeleteVertexArrays
  #define glBindVertexArray    bn_glBindVertexArray
  #define glDrawArrays         bn_glDrawArrays
  #define glReadPixels         bn_glReadPixels
#endif

typedef void *(*bn_gl_getproc_fn)(const char *name);

/* Загрузить функции GL (native). На web ничего не делает. 0 — ошибка, имя
 * отсутствующей функции пишется в *missing. */
int bn_gl_load(bn_gl_getproc_fn getproc, const char **missing);

#endif /* BN_GL_H */
