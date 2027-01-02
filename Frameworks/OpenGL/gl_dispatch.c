/* SPDX-License-Identifier: MPL-2.0
 * gl_dispatch.c -- Pure Apple OpenGL.framework ABI forwarding trampolines
 * to upstream Mesa 3D (libEGL.1.dylib / eglGetProcAddress).
 *
 * Contains ZERO software rasterization, ZERO shader parsing, and ZERO GL
 * state emulation. Every entrypoint forwards directly to Mesa's real GL
 * dispatch table.
 */
#include <stddef.h>
#include <stdint.h>

#define GL_APICALL extern
#define GL_APIENTRY
#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES 1
#endif
#include "gl.h"
#include "glext.h"

extern void *_eden_gl_resolve(const char *name);
extern void _eden_gl_flush_iosurfaces(void);
extern void _eden_gl_on_framebuffer_texture2d(unsigned int target, unsigned int attachment, unsigned int texture);
extern void _eden_gl_on_bind_framebuffer(unsigned int target, unsigned int framebuffer);
extern void _eden_gl_on_draw_framebuffer_write(void);
extern void _eden_gl_on_delete_textures(int n, const unsigned int *textures);

#define EDEN_GL_VOID(name, params, args)                                    \
    void name params {                                                      \
        typedef void (*PFN) params;                                         \
        static PFN fn = NULL;                                               \
        if (!fn) fn = (PFN)_eden_gl_resolve(#name);                         \
        if (fn) fn args;                                                    \
    }

#define EDEN_GL_RET(ret, defval, name, params, args)                        \
    ret name params {                                                       \
        typedef ret (*PFN) params;                                          \
        static PFN fn = NULL;                                               \
        if (!fn) fn = (PFN)_eden_gl_resolve(#name);                         \
        return fn ? fn args : (defval);                                     \
    }

/* --- Error & String / State Queries --- */
EDEN_GL_RET(GLenum, GL_NO_ERROR, glGetError, (void), ())
EDEN_GL_RET(const GLubyte *, NULL, glGetString, (GLenum name), (name))
EDEN_GL_RET(const GLubyte *, NULL, glGetStringi, (GLenum name, GLuint index), (name, index))
EDEN_GL_VOID(glGetBooleanv, (GLenum pname, GLboolean *data), (pname, data))
EDEN_GL_VOID(glGetIntegerv, (GLenum pname, GLint *data), (pname, data))
EDEN_GL_VOID(glGetInteger64v, (GLenum pname, GLint64 *data), (pname, data))
EDEN_GL_VOID(glGetFloatv, (GLenum pname, GLfloat *data), (pname, data))
EDEN_GL_VOID(glGetDoublev, (GLenum pname, GLdouble *data), (pname, data))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsEnabled, (GLenum cap), (cap))
EDEN_GL_VOID(glEnable, (GLenum cap), (cap))
EDEN_GL_VOID(glDisable, (GLenum cap), (cap))
void glFlush(void) {
    typedef void (*PFN)(void);
    static PFN fn = NULL;
    if (!fn) fn = (PFN)_eden_gl_resolve("glFlush");
    if (fn) fn();
    _eden_gl_flush_iosurfaces();
}
void glFinish(void) {
    typedef void (*PFN)(void);
    static PFN fn = NULL;
    if (!fn) fn = (PFN)_eden_gl_resolve("glFinish");
    if (fn) fn();
    _eden_gl_flush_iosurfaces();
}
EDEN_GL_VOID(glHint, (GLenum target, GLenum mode), (target, mode))

/* --- Viewport, Scissor, Clear, Raster State --- */
EDEN_GL_VOID(glViewport, (GLint x, GLint y, GLsizei width, GLsizei height), (x, y, width, height))
EDEN_GL_VOID(glScissor, (GLint x, GLint y, GLsizei width, GLsizei height), (x, y, width, height))
EDEN_GL_VOID(glClear, (GLbitfield mask), (mask))
EDEN_GL_VOID(glClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a), (r, g, b, a))
EDEN_GL_VOID(glClearDepth, (GLdouble depth), (depth))
EDEN_GL_VOID(glClearDepthf, (GLfloat depth), (depth))
EDEN_GL_VOID(glClearStencil, (GLint s), (s))
EDEN_GL_VOID(glColorMask, (GLboolean r, GLboolean g, GLboolean b, GLboolean a), (r, g, b, a))
EDEN_GL_VOID(glDepthMask, (GLboolean flag), (flag))
EDEN_GL_VOID(glDepthFunc, (GLenum func), (func))
EDEN_GL_VOID(glDepthRange, (GLdouble nearVal, GLdouble farVal), (nearVal, farVal))
EDEN_GL_VOID(glStencilFunc, (GLenum func, GLint ref, GLuint mask), (func, ref, mask))
EDEN_GL_VOID(glStencilMask, (GLuint mask), (mask))
EDEN_GL_VOID(glStencilOp, (GLenum fail, GLenum zfail, GLenum zpass), (fail, zfail, zpass))
EDEN_GL_VOID(glBlendFunc, (GLenum sfactor, GLenum dfactor), (sfactor, dfactor))
EDEN_GL_VOID(glBlendFuncSeparate, (GLenum sRGB, GLenum dRGB, GLenum sA, GLenum dA), (sRGB, dRGB, sA, dA))
EDEN_GL_VOID(glBlendEquation, (GLenum mode), (mode))
EDEN_GL_VOID(glBlendEquationSeparate, (GLenum modeRGB, GLenum modeAlpha), (modeRGB, modeAlpha))
EDEN_GL_VOID(glBlendColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a), (r, g, b, a))
EDEN_GL_VOID(glCullFace, (GLenum mode), (mode))
EDEN_GL_VOID(glFrontFace, (GLenum mode), (mode))
EDEN_GL_VOID(glPolygonMode, (GLenum face, GLenum mode), (face, mode))
EDEN_GL_VOID(glPolygonOffset, (GLfloat factor, GLfloat units), (factor, units))
EDEN_GL_VOID(glLineWidth, (GLfloat width), (width))
EDEN_GL_VOID(glPointSize, (GLfloat size), (size))
EDEN_GL_VOID(glPixelStorei, (GLenum pname, GLint param), (pname, param))
EDEN_GL_VOID(glDrawBuffer, (GLenum buf), (buf))
EDEN_GL_VOID(glDrawBuffers, (GLsizei n, const GLenum *bufs), (n, bufs))
EDEN_GL_VOID(glReadBuffer, (GLenum src), (src))
EDEN_GL_VOID(glReadPixels, (GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void *pixels), (x, y, w, h, fmt, type, pixels))

/* --- Shaders & Programs --- */
EDEN_GL_RET(GLuint, 0, glCreateShader, (GLenum type), (type))
EDEN_GL_VOID(glDeleteShader, (GLuint shader), (shader))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsShader, (GLuint shader), (shader))
EDEN_GL_VOID(glShaderSource, (GLuint shader, GLsizei count, const GLchar *const *string, const GLint *length), (shader, count, string, length))
EDEN_GL_VOID(glCompileShader, (GLuint shader), (shader))
EDEN_GL_VOID(glGetShaderiv, (GLuint shader, GLenum pname, GLint *params), (shader, pname, params))
EDEN_GL_VOID(glGetShaderInfoLog, (GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *infoLog), (shader, bufSize, length, infoLog))
EDEN_GL_RET(GLuint, 0, glCreateProgram, (void), ())
EDEN_GL_VOID(glDeleteProgram, (GLuint program), (program))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsProgram, (GLuint program), (program))
EDEN_GL_VOID(glAttachShader, (GLuint program, GLuint shader), (program, shader))
EDEN_GL_VOID(glDetachShader, (GLuint program, GLuint shader), (program, shader))
EDEN_GL_VOID(glLinkProgram, (GLuint program), (program))
EDEN_GL_VOID(glUseProgram, (GLuint program), (program))
EDEN_GL_VOID(glValidateProgram, (GLuint program), (program))
EDEN_GL_VOID(glGetProgramiv, (GLuint program, GLenum pname, GLint *params), (program, pname, params))
EDEN_GL_VOID(glGetProgramInfoLog, (GLuint program, GLsizei bufSize, GLsizei *length, GLchar *infoLog), (program, bufSize, length, infoLog))
EDEN_GL_VOID(glBindAttribLocation, (GLuint program, GLuint index, const GLchar *name), (program, index, name))
EDEN_GL_VOID(glBindFragDataLocation, (GLuint program, GLuint color, const GLchar *name), (program, color, name))
EDEN_GL_RET(GLint, -1, glGetAttribLocation, (GLuint program, const GLchar *name), (program, name))
EDEN_GL_RET(GLint, -1, glGetUniformLocation, (GLuint program, const GLchar *name), (program, name))
EDEN_GL_RET(GLuint, 0xFFFFFFFFu, glGetUniformBlockIndex, (GLuint program, const GLchar *uniformBlockName), (program, uniformBlockName))
EDEN_GL_VOID(glUniformBlockBinding, (GLuint program, GLuint uniformBlockIndex, GLuint uniformBlockBinding), (program, uniformBlockIndex, uniformBlockBinding))
EDEN_GL_VOID(glUniform1f, (GLint loc, GLfloat v0), (loc, v0))
EDEN_GL_VOID(glUniform2f, (GLint loc, GLfloat v0, GLfloat v1), (loc, v0, v1))
EDEN_GL_VOID(glUniform3f, (GLint loc, GLfloat v0, GLfloat v1, GLfloat v2), (loc, v0, v1, v2))
EDEN_GL_VOID(glUniform4f, (GLint loc, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3), (loc, v0, v1, v2, v3))
EDEN_GL_VOID(glUniform1i, (GLint loc, GLint v0), (loc, v0))
EDEN_GL_VOID(glUniform2i, (GLint loc, GLint v0, GLint v1), (loc, v0, v1))
EDEN_GL_VOID(glUniform3i, (GLint loc, GLint v0, GLint v1, GLint v2), (loc, v0, v1, v2))
EDEN_GL_VOID(glUniform4i, (GLint loc, GLint v0, GLint v1, GLint v2, GLint v3), (loc, v0, v1, v2, v3))
EDEN_GL_VOID(glUniform1ui, (GLint loc, GLuint v0), (loc, v0))
EDEN_GL_VOID(glUniform1fv, (GLint loc, GLsizei count, const GLfloat *value), (loc, count, value))
EDEN_GL_VOID(glUniform2fv, (GLint loc, GLsizei count, const GLfloat *value), (loc, count, value))
EDEN_GL_VOID(glUniform3fv, (GLint loc, GLsizei count, const GLfloat *value), (loc, count, value))
EDEN_GL_VOID(glUniform4fv, (GLint loc, GLsizei count, const GLfloat *value), (loc, count, value))
EDEN_GL_VOID(glUniform1iv, (GLint loc, GLsizei count, const GLint *value), (loc, count, value))
EDEN_GL_VOID(glUniform2iv, (GLint loc, GLsizei count, const GLint *value), (loc, count, value))
EDEN_GL_VOID(glUniform3iv, (GLint loc, GLsizei count, const GLint *value), (loc, count, value))
EDEN_GL_VOID(glUniform4iv, (GLint loc, GLsizei count, const GLint *value), (loc, count, value))
EDEN_GL_VOID(glUniformMatrix2fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))
EDEN_GL_VOID(glUniformMatrix3fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))
EDEN_GL_VOID(glUniformMatrix4fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))
EDEN_GL_VOID(glUniformMatrix2x3fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))
EDEN_GL_VOID(glUniformMatrix3x2fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))
EDEN_GL_VOID(glUniformMatrix2x4fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))
EDEN_GL_VOID(glUniformMatrix4x2fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))
EDEN_GL_VOID(glUniformMatrix3x4fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))
EDEN_GL_VOID(glUniformMatrix4x3fv, (GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value), (loc, count, transpose, value))

/* --- VAOs, VBOs, Vertex Attributes --- */
EDEN_GL_VOID(glGenVertexArrays, (GLsizei n, GLuint *arrays), (n, arrays))
EDEN_GL_VOID(glBindVertexArray, (GLuint array), (array))
EDEN_GL_VOID(glDeleteVertexArrays, (GLsizei n, const GLuint *arrays), (n, arrays))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsVertexArray, (GLuint array), (array))
EDEN_GL_VOID(glGenBuffers, (GLsizei n, GLuint *buffers), (n, buffers))
EDEN_GL_VOID(glBindBuffer, (GLenum target, GLuint buffer), (target, buffer))
EDEN_GL_VOID(glBindBufferBase, (GLenum target, GLuint index, GLuint buffer), (target, index, buffer))
EDEN_GL_VOID(glBindBufferRange, (GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size), (target, index, buffer, offset, size))
EDEN_GL_VOID(glDeleteBuffers, (GLsizei n, const GLuint *buffers), (n, buffers))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsBuffer, (GLuint buffer), (buffer))
EDEN_GL_VOID(glBufferData, (GLenum target, GLsizeiptr size, const void *data, GLenum usage), (target, size, data, usage))
EDEN_GL_VOID(glBufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void *data), (target, offset, size, data))
EDEN_GL_RET(void *, NULL, glMapBuffer, (GLenum target, GLenum access), (target, access))
EDEN_GL_RET(void *, NULL, glMapBufferRange, (GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access), (target, offset, length, access))
EDEN_GL_RET(GLboolean, GL_FALSE, glUnmapBuffer, (GLenum target), (target))
EDEN_GL_VOID(glEnableVertexAttribArray, (GLuint index), (index))
EDEN_GL_VOID(glDisableVertexAttribArray, (GLuint index), (index))
EDEN_GL_VOID(glVertexAttribPointer, (GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer), (index, size, type, normalized, stride, pointer))
EDEN_GL_VOID(glVertexAttribIPointer, (GLuint index, GLint size, GLenum type, GLsizei stride, const void *pointer), (index, size, type, stride, pointer))
EDEN_GL_VOID(glVertexAttribDivisor, (GLuint index, GLuint divisor), (index, divisor))
EDEN_GL_VOID(glVertexAttrib1f, (GLuint index, GLfloat x), (index, x))
EDEN_GL_VOID(glVertexAttrib2f, (GLuint index, GLfloat x, GLfloat y), (index, x, y))
EDEN_GL_VOID(glVertexAttrib3f, (GLuint index, GLfloat x, GLfloat y, GLfloat z), (index, x, y, z))
EDEN_GL_VOID(glVertexAttrib4f, (GLuint index, GLfloat x, GLfloat y, GLfloat z, GLfloat w), (index, x, y, z, w))
EDEN_GL_VOID(glVertexAttrib1fv, (GLuint index, const GLfloat *v), (index, v))
EDEN_GL_VOID(glVertexAttrib2fv, (GLuint index, const GLfloat *v), (index, v))
EDEN_GL_VOID(glVertexAttrib3fv, (GLuint index, const GLfloat *v), (index, v))
EDEN_GL_VOID(glVertexAttrib4fv, (GLuint index, const GLfloat *v), (index, v))
EDEN_GL_VOID(glPointParameterf, (GLenum pname, GLfloat param), (pname, param))
EDEN_GL_VOID(glClientActiveTexture, (GLenum texture), (texture))
EDEN_GL_VOID(glLoadMatrixf, (const GLfloat *m), (m))
EDEN_GL_VOID(glTexGeni, (GLenum coord, GLenum pname, GLint param), (coord, pname, param))
EDEN_GL_VOID(glTexGenf, (GLenum coord, GLenum pname, GLfloat param), (coord, pname, param))
EDEN_GL_VOID(glTexGenfv, (GLenum coord, GLenum pname, const GLfloat *params), (coord, pname, params))

/* --- Drawing --- */
EDEN_GL_VOID(glDrawArrays, (GLenum mode, GLint first, GLsizei count), (mode, first, count))
EDEN_GL_VOID(glDrawArraysInstanced, (GLenum mode, GLint first, GLsizei count, GLsizei instancecount), (mode, first, count, instancecount))
EDEN_GL_VOID(glDrawElements, (GLenum mode, GLsizei count, GLenum type, const void *indices), (mode, count, type, indices))
EDEN_GL_VOID(glDrawElementsInstanced, (GLenum mode, GLsizei count, GLenum type, const void *indices, GLsizei instancecount), (mode, count, type, indices, instancecount))
EDEN_GL_VOID(glDrawElementsBaseVertex, (GLenum mode, GLsizei count, GLenum type, const void *indices, GLint basevertex), (mode, count, type, indices, basevertex))
EDEN_GL_VOID(glDrawRangeElements, (GLenum mode, GLuint start, GLuint end, GLsizei count, GLenum type, const void *indices), (mode, start, end, count, type, indices))

/* --- Textures & Samplers --- */
EDEN_GL_VOID(glActiveTexture, (GLenum texture), (texture))
EDEN_GL_VOID(glGenTextures, (GLsizei n, GLuint *textures), (n, textures))
EDEN_GL_VOID(glBindTexture, (GLenum target, GLuint texture), (target, texture))
void glDeleteTextures(GLsizei n, const GLuint *textures) {
    typedef void (*PFN)(GLsizei, const GLuint *);
    static PFN fn = NULL;
    _eden_gl_on_delete_textures((int)n, (const unsigned int *)textures);
    if (!fn) fn = (PFN)_eden_gl_resolve("glDeleteTextures");
    if (fn) fn(n, textures);
}
EDEN_GL_RET(GLboolean, GL_FALSE, glIsTexture, (GLuint texture), (texture))
EDEN_GL_VOID(glTexImage2D, (GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels), (target, level, internalformat, width, height, border, format, type, pixels))
EDEN_GL_VOID(glTexSubImage2D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels), (target, level, xoffset, yoffset, width, height, format, type, pixels))
EDEN_GL_VOID(glTexImage3D, (GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type, const void *pixels), (target, level, internalformat, width, height, depth, border, format, type, pixels))
EDEN_GL_VOID(glTexSubImage3D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type, const void *pixels), (target, level, xoffset, yoffset, zoffset, width, height, depth, format, type, pixels))
EDEN_GL_VOID(glTexStorage2D, (GLenum target, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height), (target, levels, internalformat, width, height))
EDEN_GL_VOID(glTexParameteri, (GLenum target, GLenum pname, GLint param), (target, pname, param))
EDEN_GL_VOID(glTexParameterf, (GLenum target, GLenum pname, GLfloat param), (target, pname, param))
EDEN_GL_VOID(glTexParameterfv, (GLenum target, GLenum pname, const GLfloat *params), (target, pname, params))
EDEN_GL_VOID(glTexParameteriv, (GLenum target, GLenum pname, const GLint *params), (target, pname, params))
EDEN_GL_VOID(glGenerateMipmap, (GLenum target), (target))
EDEN_GL_VOID(glGenSamplers, (GLsizei count, GLuint *samplers), (count, samplers))
EDEN_GL_VOID(glDeleteSamplers, (GLsizei count, const GLuint *samplers), (count, samplers))
EDEN_GL_VOID(glBindSampler, (GLuint unit, GLuint sampler), (unit, sampler))
EDEN_GL_VOID(glSamplerParameteri, (GLuint sampler, GLenum pname, GLint param), (sampler, pname, param))
EDEN_GL_VOID(glSamplerParameterf, (GLuint sampler, GLenum pname, GLfloat param), (sampler, pname, param))

/* --- Framebuffers & Renderbuffers --- */
EDEN_GL_VOID(glGenFramebuffers, (GLsizei n, GLuint *framebuffers), (n, framebuffers))
void glBindFramebuffer(GLenum target, GLuint framebuffer) {
    typedef void (*PFN)(GLenum, GLuint);
    static PFN fn = NULL;
    if (!fn) fn = (PFN)_eden_gl_resolve("glBindFramebuffer");
    if (fn) fn(target, framebuffer);
    _eden_gl_on_bind_framebuffer((unsigned int)target, (unsigned int)framebuffer);
}
EDEN_GL_VOID(glDeleteFramebuffers, (GLsizei n, const GLuint *framebuffers), (n, framebuffers))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsFramebuffer, (GLuint framebuffer), (framebuffer))
void glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level) {
    typedef void (*PFN)(GLenum, GLenum, GLenum, GLuint, GLint);
    static PFN fn = NULL;
    if (!fn) fn = (PFN)_eden_gl_resolve("glFramebufferTexture2D");
    if (fn) fn(target, attachment, textarget, texture, level);
    _eden_gl_on_framebuffer_texture2d((unsigned int)target, (unsigned int)attachment, (unsigned int)texture);
}
EDEN_GL_VOID(glFramebufferRenderbuffer, (GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer), (target, attachment, renderbuffertarget, renderbuffer))
EDEN_GL_RET(GLenum, 0, glCheckFramebufferStatus, (GLenum target), (target))
void glBlitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter) {
    typedef void (*PFN)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
    static PFN fn = NULL;
    if (!fn) fn = (PFN)_eden_gl_resolve("glBlitFramebuffer");
    if (fn) fn(srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, mask, filter);
    _eden_gl_on_draw_framebuffer_write();
}
EDEN_GL_VOID(glGenRenderbuffers, (GLsizei n, GLuint *renderbuffers), (n, renderbuffers))
EDEN_GL_VOID(glBindRenderbuffer, (GLenum target, GLuint renderbuffer), (target, renderbuffer))
EDEN_GL_VOID(glDeleteRenderbuffers, (GLsizei n, const GLuint *renderbuffers), (n, renderbuffers))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsRenderbuffer, (GLuint renderbuffer), (renderbuffer))
EDEN_GL_VOID(glRenderbufferStorage, (GLenum target, GLenum internalformat, GLsizei width, GLsizei height), (target, internalformat, width, height))
EDEN_GL_VOID(glRenderbufferStorageMultisample, (GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height), (target, samples, internalformat, width, height))

/* --- Sync Objects --- */
EDEN_GL_RET(GLsync, NULL, glFenceSync, (GLenum condition, GLbitfield flags), (condition, flags))
EDEN_GL_RET(GLenum, 0x911Du, glClientWaitSync, (GLsync sync, GLbitfield flags, GLuint64 timeout), (sync, flags, timeout))
EDEN_GL_VOID(glWaitSync, (GLsync sync, GLbitfield flags, GLuint64 timeout), (sync, flags, timeout))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsSync, (GLsync sync), (sync))
EDEN_GL_VOID(glGetSynciv, (GLsync sync, GLenum pname, GLsizei bufSize, GLsizei *length, GLint *values), (sync, pname, bufSize, length, values))
EDEN_GL_VOID(glDeleteSync, (GLsync sync), (sync))

/* --- Debug Output (GL 4.3 Core / KHR_debug / ARB_debug_output) --- */
EDEN_GL_VOID(glDebugMessageCallback, (GLDEBUGPROCKHR callback, const void *userParam), (callback, userParam))
EDEN_GL_VOID(glDebugMessageCallbackKHR, (GLDEBUGPROCKHR callback, const void *userParam), (callback, userParam))
EDEN_GL_VOID(glDebugMessageCallbackARB, (GLDEBUGPROCKHR callback, const void *userParam), (callback, userParam))
EDEN_GL_VOID(glDebugMessageControl, (GLenum source, GLenum type, GLenum severity, GLsizei count, const GLuint *ids, GLboolean enabled), (source, type, severity, count, ids, enabled))
EDEN_GL_VOID(glDebugMessageControlKHR, (GLenum source, GLenum type, GLenum severity, GLsizei count, const GLuint *ids, GLboolean enabled), (source, type, severity, count, ids, enabled))
EDEN_GL_VOID(glDebugMessageControlARB, (GLenum source, GLenum type, GLenum severity, GLsizei count, const GLuint *ids, GLboolean enabled), (source, type, severity, count, ids, enabled))
EDEN_GL_VOID(glDebugMessageInsert, (GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *buf), (source, type, id, severity, length, buf))
EDEN_GL_VOID(glDebugMessageInsertKHR, (GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *buf), (source, type, id, severity, length, buf))
EDEN_GL_VOID(glDebugMessageInsertARB, (GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *buf), (source, type, id, severity, length, buf))
EDEN_GL_RET(GLuint, 0, glGetDebugMessageLog, (GLuint count, GLsizei bufSize, GLenum *sources, GLenum *types, GLuint *ids, GLenum *severities, GLsizei *lengths, GLchar *messageLog), (count, bufSize, sources, types, ids, severities, lengths, messageLog))
EDEN_GL_RET(GLuint, 0, glGetDebugMessageLogKHR, (GLuint count, GLsizei bufSize, GLenum *sources, GLenum *types, GLuint *ids, GLenum *severities, GLsizei *lengths, GLchar *messageLog), (count, bufSize, sources, types, ids, severities, lengths, messageLog))
EDEN_GL_VOID(glPushDebugGroup, (GLenum source, GLuint id, GLsizei length, const GLchar *message), (source, id, length, message))
EDEN_GL_VOID(glPushDebugGroupKHR, (GLenum source, GLuint id, GLsizei length, const GLchar *message), (source, id, length, message))
EDEN_GL_VOID(glPopDebugGroup, (void), ())
EDEN_GL_VOID(glPopDebugGroupKHR, (void), ())
EDEN_GL_VOID(glObjectLabel, (GLenum identifier, GLuint name, GLsizei length, const GLchar *label), (identifier, name, length, label))
EDEN_GL_VOID(glObjectLabelKHR, (GLenum identifier, GLuint name, GLsizei length, const GLchar *label), (identifier, name, length, label))
EDEN_GL_VOID(glGetObjectLabel, (GLenum identifier, GLuint name, GLsizei bufSize, GLsizei *length, GLchar *label), (identifier, name, bufSize, length, label))
EDEN_GL_VOID(glGetObjectLabelKHR, (GLenum identifier, GLuint name, GLsizei bufSize, GLsizei *length, GLchar *label), (identifier, name, bufSize, length, label))
EDEN_GL_VOID(glObjectPtrLabel, (const void *ptr, GLsizei length, const GLchar *label), (ptr, length, label))
EDEN_GL_VOID(glObjectPtrLabelKHR, (const void *ptr, GLsizei length, const GLchar *label), (ptr, length, label))
EDEN_GL_VOID(glGetObjectPtrLabel, (const void *ptr, GLsizei bufSize, GLsizei *length, GLchar *label), (ptr, bufSize, length, label))
EDEN_GL_VOID(glGetObjectPtrLabelKHR, (const void *ptr, GLsizei bufSize, GLsizei *length, GLchar *label), (ptr, bufSize, length, label))
EDEN_GL_VOID(glGetPointerv, (GLenum pname, void **params), (pname, params))
EDEN_GL_VOID(glGetPointervKHR, (GLenum pname, void **params), (pname, params))

/* --- Robustness (GL 4.5 / KHR_robustness / ARB_robustness / EXT_robustness) --- */
EDEN_GL_RET(GLenum, GL_NO_ERROR, glGetGraphicsResetStatus, (void), ())
EDEN_GL_RET(GLenum, GL_NO_ERROR, glGetGraphicsResetStatusKHR, (void), ())
EDEN_GL_RET(GLenum, GL_NO_ERROR, glGetGraphicsResetStatusARB, (void), ())
EDEN_GL_RET(GLenum, GL_NO_ERROR, glGetGraphicsResetStatusEXT, (void), ())

/* --- Dual-Source Blending & Additional GL 3.3 Core Entrypoints --- */
EDEN_GL_VOID(glBindFragDataLocationIndexed, (GLuint program, GLuint colorNumber, GLuint index, const GLchar *name), (program, colorNumber, index, name))
EDEN_GL_VOID(glBindFragDataLocationIndexedEXT, (GLuint program, GLuint colorNumber, GLuint index, const GLchar *name), (program, colorNumber, index, name))
EDEN_GL_RET(GLint, -1, glGetFragDataIndex, (GLuint program, const GLchar *name), (program, name))
EDEN_GL_RET(GLint, -1, glGetFragDataIndexEXT, (GLuint program, const GLchar *name), (program, name))
EDEN_GL_RET(GLint, -1, glGetFragDataLocation, (GLuint program, const GLchar *name), (program, name))
EDEN_GL_VOID(glClearBufferiv, (GLenum buffer, GLint drawbuffer, const GLint *value), (buffer, drawbuffer, value))
EDEN_GL_VOID(glClearBufferuiv, (GLenum buffer, GLint drawbuffer, const GLuint *value), (buffer, drawbuffer, value))
EDEN_GL_VOID(glClearBufferfv, (GLenum buffer, GLint drawbuffer, const GLfloat *value), (buffer, drawbuffer, value))
EDEN_GL_VOID(glClearBufferfi, (GLenum buffer, GLint drawbuffer, GLfloat depth, GLint stencil), (buffer, drawbuffer, depth, stencil))
EDEN_GL_VOID(glCopyBufferSubData, (GLenum readTarget, GLenum writeTarget, GLintptr readOffset, GLintptr writeOffset, GLsizeiptr size), (readTarget, writeTarget, readOffset, writeOffset, size))
EDEN_GL_VOID(glFlushMappedBufferRange, (GLenum target, GLintptr offset, GLsizeiptr length), (target, offset, length))
EDEN_GL_VOID(glGetBufferParameteriv, (GLenum target, GLenum pname, GLint *params), (target, pname, params))
EDEN_GL_VOID(glGetBufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, void *data), (target, offset, size, data))
EDEN_GL_VOID(glGetBufferPointerv, (GLenum target, GLenum pname, void **params), (target, pname, params))
EDEN_GL_VOID(glEnablei, (GLenum target, GLuint index), (target, index))
EDEN_GL_VOID(glDisablei, (GLenum target, GLuint index), (target, index))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsEnabledi, (GLenum target, GLuint index), (target, index))
EDEN_GL_VOID(glColorMaski, (GLuint index, GLboolean r, GLboolean g, GLboolean b, GLboolean a), (index, r, g, b, a))
EDEN_GL_VOID(glGetBooleani_v, (GLenum target, GLuint index, GLboolean *data), (target, index, data))
EDEN_GL_VOID(glGetIntegeri_v, (GLenum target, GLuint index, GLint *data), (target, index, data))
EDEN_GL_VOID(glGetInteger64i_v, (GLenum target, GLuint index, GLint64 *data), (target, index, data))
EDEN_GL_VOID(glStencilFuncSeparate, (GLenum face, GLenum func, GLint ref, GLuint mask), (face, func, ref, mask))
EDEN_GL_VOID(glStencilMaskSeparate, (GLenum face, GLuint mask), (face, mask))
EDEN_GL_VOID(glStencilOpSeparate, (GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass), (face, sfail, dpfail, dppass))
EDEN_GL_VOID(glLogicOp, (GLenum opcode), (opcode))
EDEN_GL_VOID(glSampleCoverage, (GLfloat value, GLboolean invert), (value, invert))
EDEN_GL_VOID(glGetShaderSource, (GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *source), (shader, bufSize, length, source))
EDEN_GL_VOID(glGetActiveAttrib, (GLuint program, GLuint index, GLsizei bufSize, GLsizei *length, GLint *size, GLenum *type, GLchar *name), (program, index, bufSize, length, size, type, name))
EDEN_GL_VOID(glGetActiveUniform, (GLuint program, GLuint index, GLsizei bufSize, GLsizei *length, GLint *size, GLenum *type, GLchar *name), (program, index, bufSize, length, size, type, name))
EDEN_GL_VOID(glGetActiveUniformBlockName, (GLuint program, GLuint uniformBlockIndex, GLsizei bufSize, GLsizei *length, GLchar *uniformBlockName), (program, uniformBlockIndex, bufSize, length, uniformBlockName))
EDEN_GL_VOID(glGetActiveUniformsiv, (GLuint program, GLsizei uniformCount, const GLuint *uniformIndices, GLenum pname, GLint *params), (program, uniformCount, uniformIndices, pname, params))
EDEN_GL_VOID(glGetAttachedShaders, (GLuint program, GLsizei maxCount, GLsizei *count, GLuint *shaders), (program, maxCount, count, shaders))
EDEN_GL_VOID(glGetFramebufferAttachmentParameteriv, (GLenum target, GLenum attachment, GLenum pname, GLint *params), (target, attachment, pname, params))
EDEN_GL_VOID(glGetRenderbufferParameteriv, (GLenum target, GLenum pname, GLint *params), (target, pname, params))
EDEN_GL_VOID(glGetTexImage, (GLenum target, GLint level, GLenum format, GLenum type, void *pixels), (target, level, format, type, pixels))
EDEN_GL_VOID(glGetTexLevelParameteriv, (GLenum target, GLint level, GLenum pname, GLint *params), (target, level, pname, params))
EDEN_GL_VOID(glGetTexParameteriv, (GLenum target, GLenum pname, GLint *params), (target, pname, params))
EDEN_GL_VOID(glGetTexParameterfv, (GLenum target, GLenum pname, GLfloat *params), (target, pname, params))
EDEN_GL_VOID(glGetUniformfv, (GLuint program, GLint location, GLfloat *params), (program, location, params))
EDEN_GL_VOID(glGetUniformiv, (GLuint program, GLint location, GLint *params), (program, location, params))
EDEN_GL_VOID(glGetVertexAttribiv, (GLuint index, GLenum pname, GLint *params), (index, pname, params))
EDEN_GL_VOID(glGetVertexAttribfv, (GLuint index, GLenum pname, GLfloat *params), (index, pname, params))
EDEN_GL_VOID(glGetVertexAttribPointerv, (GLuint index, GLenum pname, void **pointer), (index, pname, pointer))
EDEN_GL_VOID(glDrawElementsInstancedBaseVertex, (GLenum mode, GLsizei count, GLenum type, const void *indices, GLsizei instancecount, GLint basevertex), (mode, count, type, indices, instancecount, basevertex))
EDEN_GL_VOID(glDrawRangeElementsBaseVertex, (GLenum mode, GLuint start, GLuint end, GLsizei count, GLenum type, const void *indices, GLint basevertex), (mode, start, end, count, type, indices, basevertex))
EDEN_GL_VOID(glMultiDrawArrays, (GLenum mode, const GLint *first, const GLsizei *count, GLsizei drawcount), (mode, first, count, drawcount))
EDEN_GL_VOID(glMultiDrawElements, (GLenum mode, const GLsizei *count, GLenum type, const void *const *indices, GLsizei drawcount), (mode, count, type, indices, drawcount))
EDEN_GL_VOID(glMultiDrawElementsBaseVertex, (GLenum mode, const GLsizei *count, GLenum type, const void *const *indices, GLsizei drawcount, const GLint *basevertex), (mode, count, type, indices, drawcount, basevertex))
EDEN_GL_VOID(glPrimitiveRestartIndex, (GLuint index), (index))
EDEN_GL_VOID(glProvokingVertex, (GLenum mode), (mode))
EDEN_GL_VOID(glTexBuffer, (GLenum target, GLenum internalformat, GLuint buffer), (target, internalformat, buffer))
EDEN_GL_VOID(glTexImage1D, (GLenum target, GLint level, GLint internalformat, GLsizei width, GLint border, GLenum format, GLenum type, const void *pixels), (target, level, internalformat, width, border, format, type, pixels))
EDEN_GL_VOID(glTexSubImage1D, (GLenum target, GLint level, GLint xoffset, GLsizei width, GLenum format, GLenum type, const void *pixels), (target, level, xoffset, width, format, type, pixels))
EDEN_GL_VOID(glCopyTexImage1D, (GLenum target, GLint level, GLenum internalformat, GLint x, GLint y, GLsizei width, GLint border), (target, level, internalformat, x, y, width, border))
EDEN_GL_VOID(glCopyTexImage2D, (GLenum target, GLint level, GLenum internalformat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border), (target, level, internalformat, x, y, width, height, border))
EDEN_GL_VOID(glCopyTexSubImage1D, (GLenum target, GLint level, GLint xoffset, GLint x, GLint y, GLsizei width), (target, level, xoffset, x, y, width))
EDEN_GL_VOID(glCopyTexSubImage2D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height), (target, level, xoffset, yoffset, x, y, width, height))
EDEN_GL_VOID(glCopyTexSubImage3D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset, GLint x, GLint y, GLsizei width, GLsizei height), (target, level, xoffset, yoffset, zoffset, x, y, width, height))
EDEN_GL_VOID(glCompressedTexImage2D, (GLenum target, GLint level, GLenum internalformat, GLsizei width, GLsizei height, GLint border, GLsizei imageSize, const void *data), (target, level, internalformat, width, height, border, imageSize, data))
EDEN_GL_VOID(glCompressedTexSubImage2D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLsizei imageSize, const void *data), (target, level, xoffset, yoffset, width, height, format, imageSize, data))
EDEN_GL_VOID(glGenQueries, (GLsizei n, GLuint *ids), (n, ids))
EDEN_GL_VOID(glDeleteQueries, (GLsizei n, const GLuint *ids), (n, ids))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsQuery, (GLuint id), (id))
EDEN_GL_VOID(glBeginQuery, (GLenum target, GLuint id), (target, id))
EDEN_GL_VOID(glEndQuery, (GLenum target), (target))
EDEN_GL_VOID(glGetQueryiv, (GLenum target, GLenum pname, GLint *params), (target, pname, params))
EDEN_GL_VOID(glGetQueryObjectiv, (GLuint id, GLenum pname, GLint *params), (id, pname, params))
EDEN_GL_VOID(glGetQueryObjectuiv, (GLuint id, GLenum pname, GLuint *params), (id, pname, params))
EDEN_GL_VOID(glGetQueryObjectui64v, (GLuint id, GLenum pname, GLuint64 *params), (id, pname, params))
EDEN_GL_VOID(glQueryCounter, (GLuint id, GLenum target), (id, target))

/* --- Legacy GL 2.1 Compatibility Entrypoints (forwarded to Mesa compat) --- */
EDEN_GL_VOID(glAlphaFunc, (GLenum func, GLfloat ref), (func, ref))
EDEN_GL_VOID(glBegin, (GLenum mode), (mode))
EDEN_GL_VOID(glColor4f, (GLfloat r, GLfloat g, GLfloat b, GLfloat a), (r, g, b, a))
EDEN_GL_VOID(glDisableClientState, (GLenum cap), (cap))
EDEN_GL_VOID(glEnableClientState, (GLenum cap), (cap))
EDEN_GL_VOID(glEnd, (void), ())
EDEN_GL_VOID(glLoadIdentity, (void), ())
EDEN_GL_VOID(glMatrixMode, (GLenum mode), (mode))
EDEN_GL_VOID(glOrtho, (GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble nearVal, GLdouble farVal), (left, right, bottom, top, nearVal, farVal))
EDEN_GL_VOID(glPopMatrix, (void), ())
EDEN_GL_VOID(glPushMatrix, (void), ())
EDEN_GL_VOID(glTexCoord2f, (GLfloat s, GLfloat t), (s, t))
EDEN_GL_VOID(glTexCoordPointer, (GLint size, GLenum type, GLsizei stride, const void *ptr), (size, type, stride, ptr))

/* --- Additional GL 3.0-4.5 Core Entrypoints (WebRender / ANGLE) --- */
void glFramebufferTextureLayer(GLenum target, GLenum attachment, GLuint texture, GLint level, GLint layer) {
    typedef void (*PFN)(GLenum, GLenum, GLuint, GLint, GLint);
    static PFN fn = NULL;
    if (!fn) fn = (PFN)_eden_gl_resolve("glFramebufferTextureLayer");
    if (fn) fn(target, attachment, texture, level, layer);
    _eden_gl_on_framebuffer_texture2d((unsigned int)target, (unsigned int)attachment, (unsigned int)texture);
}
EDEN_GL_VOID(glTexStorage3D, (GLenum target, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height, GLsizei depth), (target, levels, internalformat, width, height, depth))
EDEN_GL_VOID(glCopyImageSubData, (GLuint srcName, GLenum srcTarget, GLint srcLevel, GLint srcX, GLint srcY, GLint srcZ, GLuint dstName, GLenum dstTarget, GLint dstLevel, GLint dstX, GLint dstY, GLint dstZ, GLsizei srcWidth, GLsizei srcHeight, GLsizei srcDepth), (srcName, srcTarget, srcLevel, srcX, srcY, srcZ, dstName, dstTarget, dstLevel, dstX, dstY, dstZ, srcWidth, srcHeight, srcDepth))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsSampler, (GLuint sampler), (sampler))
EDEN_GL_VOID(glSamplerParameteriv, (GLuint sampler, GLenum pname, const GLint *param), (sampler, pname, param))
EDEN_GL_VOID(glSamplerParameterfv, (GLuint sampler, GLenum pname, const GLfloat *param), (sampler, pname, param))
EDEN_GL_VOID(glGetSamplerParameteriv, (GLuint sampler, GLenum pname, GLint *params), (sampler, pname, params))
EDEN_GL_VOID(glGetSamplerParameterfv, (GLuint sampler, GLenum pname, GLfloat *params), (sampler, pname, params))
EDEN_GL_VOID(glGenTransformFeedbacks, (GLsizei n, GLuint *ids), (n, ids))
EDEN_GL_VOID(glBindTransformFeedback, (GLenum target, GLuint id), (target, id))
EDEN_GL_VOID(glDeleteTransformFeedbacks, (GLsizei n, const GLuint *ids), (n, ids))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsTransformFeedback, (GLuint id), (id))
EDEN_GL_VOID(glBeginTransformFeedback, (GLenum primitiveMode), (primitiveMode))
EDEN_GL_VOID(glEndTransformFeedback, (void), ())
EDEN_GL_VOID(glTransformFeedbackVaryings, (GLuint program, GLsizei count, const GLchar *const *varyings, GLenum bufferMode), (program, count, varyings, bufferMode))
EDEN_GL_VOID(glGetTransformFeedbackVarying, (GLuint program, GLuint index, GLsizei bufSize, GLsizei *length, GLsizei *size, GLenum *type, GLchar *name), (program, index, bufSize, length, size, type, name))
EDEN_GL_VOID(glPauseTransformFeedback, (void), ())
EDEN_GL_VOID(glResumeTransformFeedback, (void), ())
EDEN_GL_VOID(glGetQueryObjecti64v, (GLuint id, GLenum pname, GLint64 *params), (id, pname, params))
EDEN_GL_VOID(glBlendEquationSeparatei, (GLuint buf, GLenum modeRGB, GLenum modeAlpha), (buf, modeRGB, modeAlpha))
EDEN_GL_VOID(glBlendFuncSeparatei, (GLuint buf, GLenum srcRGB, GLenum dstRGB, GLenum srcAlpha, GLenum dstAlpha), (buf, srcRGB, dstRGB, srcAlpha, dstAlpha))
EDEN_GL_VOID(glGetVertexAttribIiv, (GLuint index, GLenum pname, GLint *params), (index, pname, params))
EDEN_GL_VOID(glGetVertexAttribIuiv, (GLuint index, GLenum pname, GLuint *params), (index, pname, params))
EDEN_GL_VOID(glVertexAttribI4i, (GLuint index, GLint x, GLint y, GLint z, GLint w), (index, x, y, z, w))
EDEN_GL_VOID(glVertexAttribI4iv, (GLuint index, const GLint *v), (index, v))
EDEN_GL_VOID(glVertexAttribI4ui, (GLuint index, GLuint x, GLuint y, GLuint z, GLuint w), (index, x, y, z, w))
EDEN_GL_VOID(glVertexAttribI4uiv, (GLuint index, const GLuint *v), (index, v))
EDEN_GL_VOID(glUniform2ui, (GLint location, GLuint v0, GLuint v1), (location, v0, v1))
EDEN_GL_VOID(glUniform3ui, (GLint location, GLuint v0, GLuint v1, GLuint v2), (location, v0, v1, v2))
EDEN_GL_VOID(glUniform4ui, (GLint location, GLuint v0, GLuint v1, GLuint v2, GLuint v3), (location, v0, v1, v2, v3))
EDEN_GL_VOID(glUniform1uiv, (GLint location, GLsizei count, const GLuint *value), (location, count, value))
EDEN_GL_VOID(glUniform2uiv, (GLint location, GLsizei count, const GLuint *value), (location, count, value))
EDEN_GL_VOID(glUniform3uiv, (GLint location, GLsizei count, const GLuint *value), (location, count, value))
EDEN_GL_VOID(glUniform4uiv, (GLint location, GLsizei count, const GLuint *value), (location, count, value))
EDEN_GL_VOID(glGetUniformuiv, (GLuint program, GLint location, GLuint *params), (program, location, params))
EDEN_GL_VOID(glCompressedTexImage3D, (GLenum target, GLint level, GLenum internalformat, GLsizei width, GLsizei height, GLsizei depth, GLint border, GLsizei imageSize, const void *data), (target, level, internalformat, width, height, depth, border, imageSize, data))
EDEN_GL_VOID(glCompressedTexSubImage3D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLsizei imageSize, const void *data), (target, level, xoffset, yoffset, zoffset, width, height, depth, format, imageSize, data))
EDEN_GL_VOID(glGetUniformIndices, (GLuint program, GLsizei uniformCount, const GLchar *const *uniformNames, GLuint *uniformIndices), (program, uniformCount, uniformNames, uniformIndices))
EDEN_GL_VOID(glGetActiveUniformBlockiv, (GLuint program, GLuint uniformBlockIndex, GLenum pname, GLint *params), (program, uniformBlockIndex, pname, params))
EDEN_GL_VOID(glGetInternalformativ, (GLenum target, GLenum internalformat, GLenum pname, GLsizei count, GLint *params), (target, internalformat, pname, count, params))
EDEN_GL_VOID(glInvalidateFramebuffer, (GLenum target, GLsizei numAttachments, const GLenum *attachments), (target, numAttachments, attachments))
EDEN_GL_VOID(glInvalidateSubFramebuffer, (GLenum target, GLsizei numAttachments, const GLenum *attachments, GLint x, GLint y, GLsizei width, GLsizei height), (target, numAttachments, attachments, x, y, width, height))
EDEN_GL_VOID(glClipControl, (GLenum origin, GLenum depth), (origin, depth))
EDEN_GL_VOID(glDrawArraysInstancedBaseInstance, (GLenum mode, GLint first, GLsizei count, GLsizei instancecount, GLuint baseinstance), (mode, first, count, instancecount, baseinstance))
EDEN_GL_VOID(glDrawElementsInstancedBaseInstance, (GLenum mode, GLsizei count, GLenum type, const void *indices, GLsizei instancecount, GLuint baseinstance), (mode, count, type, indices, instancecount, baseinstance))
EDEN_GL_VOID(glDrawElementsInstancedBaseVertexBaseInstance, (GLenum mode, GLsizei count, GLenum type, const void *indices, GLsizei instancecount, GLint basevertex, GLuint baseinstance), (mode, count, type, indices, instancecount, basevertex, baseinstance))
EDEN_GL_VOID(glTexEnvf, (GLenum target, GLenum pname, GLfloat param), (target, pname, param))
EDEN_GL_VOID(glTexEnvi, (GLenum target, GLenum pname, GLint param), (target, pname, param))
EDEN_GL_VOID(glTranslatef, (GLfloat x, GLfloat y, GLfloat z), (x, y, z))
EDEN_GL_VOID(glVertex2f, (GLfloat x, GLfloat y), (x, y))
EDEN_GL_VOID(glVertex3f, (GLfloat x, GLfloat y, GLfloat z), (x, y, z))
EDEN_GL_VOID(glVertexPointer, (GLint size, GLenum type, GLsizei stride, const void *ptr), (size, type, stride, ptr))
