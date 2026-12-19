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

#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES 1
#endif
#include "gl.h"
#include "glext.h"

extern void *_eden_gl_resolve(const char *name);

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
EDEN_GL_VOID(glFlush, (void), ())
EDEN_GL_VOID(glFinish, (void), ())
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
EDEN_GL_VOID(glDeleteTextures, (GLsizei n, const GLuint *textures), (n, textures))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsTexture, (GLuint texture), (texture))
EDEN_GL_VOID(glTexImage2D, (GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels), (target, level, internalformat, width, height, border, format, type, pixels))
EDEN_GL_VOID(glTexSubImage2D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels), (target, level, xoffset, yoffset, width, height, format, type, pixels))
EDEN_GL_VOID(glTexImage3D, (GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type, const void *pixels), (target, level, internalformat, width, height, depth, border, format, type, pixels))
EDEN_GL_VOID(glTexSubImage3D, (GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset, GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type, const void *pixels), (target, level, xoffset, yoffset, zoffset, width, height, depth, format, type, pixels))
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
EDEN_GL_VOID(glBindFramebuffer, (GLenum target, GLuint framebuffer), (target, framebuffer))
EDEN_GL_VOID(glDeleteFramebuffers, (GLsizei n, const GLuint *framebuffers), (n, framebuffers))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsFramebuffer, (GLuint framebuffer), (framebuffer))
EDEN_GL_VOID(glFramebufferTexture2D, (GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level), (target, attachment, textarget, texture, level))
EDEN_GL_VOID(glFramebufferRenderbuffer, (GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer), (target, attachment, renderbuffertarget, renderbuffer))
EDEN_GL_RET(GLenum, 0, glCheckFramebufferStatus, (GLenum target), (target))
EDEN_GL_VOID(glBlitFramebuffer, (GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter), (srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, mask, filter))
EDEN_GL_VOID(glGenRenderbuffers, (GLsizei n, GLuint *renderbuffers), (n, renderbuffers))
EDEN_GL_VOID(glBindRenderbuffer, (GLenum target, GLuint renderbuffer), (target, renderbuffer))
EDEN_GL_VOID(glDeleteRenderbuffers, (GLsizei n, const GLuint *renderbuffers), (n, renderbuffers))
EDEN_GL_RET(GLboolean, GL_FALSE, glIsRenderbuffer, (GLuint renderbuffer), (renderbuffer))
EDEN_GL_VOID(glRenderbufferStorage, (GLenum target, GLenum internalformat, GLsizei width, GLsizei height), (target, internalformat, width, height))
EDEN_GL_VOID(glRenderbufferStorageMultisample, (GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height), (target, samples, internalformat, width, height))

/* --- Sync Objects --- */
EDEN_GL_RET(GLsync, NULL, glFenceSync, (GLenum condition, GLbitfield flags), (condition, flags))
EDEN_GL_RET(GLenum, 0x911Du, glClientWaitSync, (GLsync sync, GLbitfield flags, GLuint64 timeout), (sync, flags, timeout))
EDEN_GL_VOID(glDeleteSync, (GLsync sync), (sync))

/* --- Legacy GL 2.1 Compatibility Entrypoints (forwarded to Mesa compat) --- */
EDEN_GL_VOID(glAlphaFunc, (GLenum func, GLfloat ref), (func, ref))
EDEN_GL_VOID(glColor4f, (GLfloat r, GLfloat g, GLfloat b, GLfloat a), (r, g, b, a))
EDEN_GL_VOID(glLoadIdentity, (void), ())
EDEN_GL_VOID(glMatrixMode, (GLenum mode), (mode))
EDEN_GL_VOID(glOrtho, (GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble nearVal, GLdouble farVal), (left, right, bottom, top, nearVal, farVal))
EDEN_GL_VOID(glPopMatrix, (void), ())
EDEN_GL_VOID(glPushMatrix, (void), ())
EDEN_GL_VOID(glTexCoordPointer, (GLint size, GLenum type, GLsizei stride, const void *ptr), (size, type, stride, ptr))
EDEN_GL_VOID(glTranslatef, (GLfloat x, GLfloat y, GLfloat z), (x, y, z))
EDEN_GL_VOID(glVertexPointer, (GLint size, GLenum type, GLsizei stride, const void *ptr), (size, type, stride, ptr))
