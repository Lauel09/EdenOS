/* SPDX-License-Identifier: MPL-2.0 */
#include "../../Libraries/Libsystem/eden_unimpl.h"
#include <gl.h>

void glAlphaFunc(GLenum func, GLclampf ref) {
    (void)func; (void)ref;
    EDEN_UNIMPL_LOG("OpenGL", glAlphaFunc);
}

void glBindBuffer(GLenum target, GLuint buffer) {
    (void)target; (void)buffer;
    EDEN_UNIMPL_LOG("OpenGL", glBindBuffer);
}

void glBindTexture(GLenum target, GLuint texture) {
    (void)target; (void)texture;
    EDEN_UNIMPL_LOG("OpenGL", glBindTexture);
}

void glBlendFunc(GLenum sfactor, GLenum dfactor) {
    (void)sfactor; (void)dfactor;
    EDEN_UNIMPL_LOG("OpenGL", glBlendFunc);
}

void glBufferData(GLenum target, GLsizeiptr size, const GLvoid *data, GLenum usage) {
    (void)target; (void)size; (void)data; (void)usage;
    EDEN_UNIMPL_LOG("OpenGL", glBufferData);
}

void glClear(GLbitfield mask) {
    (void)mask;
    EDEN_UNIMPL_LOG("OpenGL", glClear);
}

void glClearColor(GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha) {
    (void)red; (void)green; (void)blue; (void)alpha;
    EDEN_UNIMPL_LOG("OpenGL", glClearColor);
}

void glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {
    (void)red; (void)green; (void)blue; (void)alpha;
    EDEN_UNIMPL_LOG("OpenGL", glColor4f);
}

void glDeleteBuffers(GLsizei n, const GLuint *buffers) {
    (void)n; (void)buffers;
    EDEN_UNIMPL_LOG("OpenGL", glDeleteBuffers);
}

void glDeleteTextures(GLsizei n, const GLuint *textures) {
    (void)n; (void)textures;
    EDEN_UNIMPL_LOG("OpenGL", glDeleteTextures);
}

void glDeleteVertexArrays(GLsizei n, const GLuint *arrays) {
    (void)n; (void)arrays;
    EDEN_UNIMPL_LOG("OpenGL", glDeleteVertexArrays);
}

void glDepthFunc(GLenum func) {
    (void)func;
    EDEN_UNIMPL_LOG("OpenGL", glDepthFunc);
}

void glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    (void)mode; (void)first; (void)count;
    EDEN_UNIMPL_LOG("OpenGL", glDrawArrays);
}

void glEnable(GLenum cap) {
    (void)cap;
    EDEN_UNIMPL_LOG("OpenGL", glEnable);
}

void glEnableVertexAttribArray(GLuint index) {
    (void)index;
    EDEN_UNIMPL_LOG("OpenGL", glEnableVertexAttribArray);
}

void glFlush(void) {
    EDEN_UNIMPL_LOG("OpenGL", glFlush);
}

void glGenBuffers(GLsizei n, GLuint *buffers) {
    (void)n; (void)buffers;
    EDEN_UNIMPL_LOG("OpenGL", glGenBuffers);
}

void glGenTextures(GLsizei n, GLuint *textures) {
    (void)n; (void)textures;
    EDEN_UNIMPL_LOG("OpenGL", glGenTextures);
}

void glGenVertexArrays(GLsizei n, GLuint *arrays) {
    (void)n; (void)arrays;
    EDEN_UNIMPL_LOG("OpenGL", glGenVertexArrays);
}

GLboolean glIsTexture(GLuint texture) {
    (void)texture;
    EDEN_UNIMPL_LOG("OpenGL", glIsTexture);
    return 0;
}

void glLoadIdentity(void) {
    EDEN_UNIMPL_LOG("OpenGL", glLoadIdentity);
}

void glMatrixMode(GLenum mode) {
    (void)mode;
    EDEN_UNIMPL_LOG("OpenGL", glMatrixMode);
}

void glOrtho(double left, double right, double bottom, double top, double zNear, double zFar) {
    (void)left; (void)right; (void)bottom; (void)top; (void)zNear; (void)zFar;
    EDEN_UNIMPL_LOG("OpenGL", glOrtho);
}

void glPopMatrix(void) {
    EDEN_UNIMPL_LOG("OpenGL", glPopMatrix);
}

void glPushMatrix(void) {
    EDEN_UNIMPL_LOG("OpenGL", glPushMatrix);
}

void glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *pointer) {
    (void)size; (void)type; (void)stride; (void)pointer;
    EDEN_UNIMPL_LOG("OpenGL", glTexCoordPointer);
}

void glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const GLvoid *pixels) {
    (void)target; (void)level; (void)internalformat; (void)width; (void)height; (void)border; (void)format; (void)type; (void)pixels;
    EDEN_UNIMPL_LOG("OpenGL", glTexImage2D);
}

void glTexParameteri(GLenum target, GLenum pname, GLint param) {
    (void)target; (void)pname; (void)param;
    EDEN_UNIMPL_LOG("OpenGL", glTexParameteri);
}

void glTranslatef(GLfloat x, GLfloat y, GLfloat z) {
    (void)x; (void)y; (void)z;
    EDEN_UNIMPL_LOG("OpenGL", glTranslatef);
}

void glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const GLvoid *pointer) {
    (void)index; (void)size; (void)type; (void)normalized; (void)stride; (void)pointer;
    EDEN_UNIMPL_LOG("OpenGL", glVertexAttribPointer);
}

void glVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *pointer) {
    (void)size; (void)type; (void)stride; (void)pointer;
    EDEN_UNIMPL_LOG("OpenGL", glVertexPointer);
}

void glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
    (void)x; (void)y; (void)width; (void)height;
    EDEN_UNIMPL_LOG("OpenGL", glViewport);
}
