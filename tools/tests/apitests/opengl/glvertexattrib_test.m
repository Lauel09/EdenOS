/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * glvertexattrib_test.m — OPENGL-glvertexattrib differential API test
 * Found by ticket APP-FIREFOX-12.
 *
 * Verifies macOS parity for the OpenGL.framework immediate-mode generic vertex
 * attribute entrypoints glVertexAttrib{1,2,3,4}{f,fv}: dynamic symbol lookup
 * via OpenGL.framework and RTLD_DEFAULT, invocation with a current CGL context,
 * GL_NO_ERROR status, and GL_CURRENT_VERTEX_ATTRIB readback.
 */

#import <Foundation/Foundation.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl3.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>

typedef void (*PFN_glVertexAttrib1f)(GLuint index, GLfloat x);
typedef void (*PFN_glVertexAttrib1fv)(GLuint index, const GLfloat *v);
typedef void (*PFN_glVertexAttrib2f)(GLuint index, GLfloat x, GLfloat y);
typedef void (*PFN_glVertexAttrib2fv)(GLuint index, const GLfloat *v);
typedef void (*PFN_glVertexAttrib3f)(GLuint index, GLfloat x, GLfloat y, GLfloat z);
typedef void (*PFN_glVertexAttrib3fv)(GLuint index, const GLfloat *v);
typedef void (*PFN_glVertexAttrib4f)(GLuint index, GLfloat x, GLfloat y, GLfloat z, GLfloat w);
typedef void (*PFN_glVertexAttrib4fv)(GLuint index, const GLfloat *v);

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static int near_f(GLfloat a, GLfloat b) {
    return fabsf(a - b) < 1e-4f;
}

static int check_attrib_vec4(GLuint index, GLfloat e0, GLfloat e1, GLfloat e2, GLfloat e3) {
    GLfloat got[4] = {-99.0f, -99.0f, -99.0f, -99.0f};
    glGetVertexAttribfv(index, GL_CURRENT_VERTEX_ATTRIB, got);
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        fprintf(stderr, "glGetVertexAttribfv error=0x%x\n", (unsigned)err);
        return 0;
    }
    if (!near_f(got[0], e0) || !near_f(got[1], e1) || !near_f(got[2], e2) || !near_f(got[3], e3)) {
        fprintf(stderr, "attrib[%u] got=(%.3f,%.3f,%.3f,%.3f) expected=(%.3f,%.3f,%.3f,%.3f)\n",
                index, got[0], got[1], got[2], got[3], e0, e1, e2, e3);
        return 0;
    }
    return 1;
}

static CGLContextObj create_gl_context(CGLPixelFormatObj *pf_out) {
    static const CGLPixelFormatAttribute a_accel[] = {
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFAColorSize,     (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,     (CGLPixelFormatAttribute)8,
        kCGLPFADepthSize,     (CGLPixelFormatAttribute)24,
        kCGLPFAAccelerated,   (CGLPixelFormatAttribute)0,
    };
    static const CGLPixelFormatAttribute a_offline[] = {
        kCGLPFAOpenGLProfile,
        (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFAColorSize,
        (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,
        (CGLPixelFormatAttribute)8,
        kCGLPFADepthSize,
        (CGLPixelFormatAttribute)24,
        kCGLPFAAllowOfflineRenderers,
        (CGLPixelFormatAttribute)0,
    };
    static const CGLPixelFormatAttribute a_sw[] = {
        kCGLPFAOpenGLProfile,       (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFAColorSize,           (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,           (CGLPixelFormatAttribute)8,
        kCGLPFADepthSize,           (CGLPixelFormatAttribute)24,
        kCGLPFARendererID,          (CGLPixelFormatAttribute)0x00020400,
        (CGLPixelFormatAttribute)0,
    };
    const CGLPixelFormatAttribute *candidates[] = {a_accel, a_offline, a_sw};
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        CGLPixelFormatObj pf = NULL;
        GLint npix = 0;
        CGLContextObj ctx = NULL;
        if (CGLChoosePixelFormat(candidates[i], &pf, &npix) == kCGLNoError && pf != NULL) {
            if (CGLCreateContext(pf, NULL, &ctx) == kCGLNoError && ctx != NULL) {
                *pf_out = pf;
                return ctx;
            }
            CGLDestroyPixelFormat(pf);
        }
    }
    *pf_out = NULL;
    return NULL;
}

int main(void) {
    @autoreleasepool {
        void *gl_fw =
            dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_LOCAL);
        check_bool("dlopen_opengl_framework", gl_fw != NULL);

        const char *sym_names[8] = {
            "glVertexAttrib1f", "glVertexAttrib1fv", "glVertexAttrib2f", "glVertexAttrib2fv",
            "glVertexAttrib3f", "glVertexAttrib3fv", "glVertexAttrib4f", "glVertexAttrib4fv",
        };
        void *fw_syms[8] = {NULL};
        void *def_syms[8] = {NULL};

        for (int i = 0; i < 8; i++) {
            fw_syms[i] = gl_fw ? dlsym(gl_fw, sym_names[i]) : NULL;
            def_syms[i] = dlsym(RTLD_DEFAULT, sym_names[i]);
            char name_fw[96];
            char name_def[96];
            snprintf(name_fw, sizeof(name_fw), "dlsym_fw_%s", sym_names[i]);
            snprintf(name_def, sizeof(name_def), "dlsym_default_%s", sym_names[i]);
            check_bool(name_fw, fw_syms[i] != NULL);
            check_bool(name_def, def_syms[i] != NULL);
        }

        CGLPixelFormatObj pf = NULL;
        CGLContextObj ctx = create_gl_context(&pf);
        check_bool("cgl_create_context", ctx != NULL);

        int made_current = (ctx != NULL && CGLSetCurrentContext(ctx) == kCGLNoError);
        check_bool("cgl_set_current_context", made_current);

        if (made_current) {
            while (glGetError() != GL_NO_ERROR) {
            }

            const GLuint attr = 1;

            PFN_glVertexAttrib1f p1f = (PFN_glVertexAttrib1f)fw_syms[0];
            PFN_glVertexAttrib1fv p1fv = (PFN_glVertexAttrib1fv)fw_syms[1];
            PFN_glVertexAttrib2f p2f = (PFN_glVertexAttrib2f)fw_syms[2];
            PFN_glVertexAttrib2fv p2fv = (PFN_glVertexAttrib2fv)fw_syms[3];
            PFN_glVertexAttrib3f p3f = (PFN_glVertexAttrib3f)fw_syms[4];
            PFN_glVertexAttrib3fv p3fv = (PFN_glVertexAttrib3fv)fw_syms[5];
            PFN_glVertexAttrib4f p4f = (PFN_glVertexAttrib4f)fw_syms[6];
            PFN_glVertexAttrib4fv p4fv = (PFN_glVertexAttrib4fv)fw_syms[7];

            if (p1f) {
                p1f(attr, 0.25f);
            }
            check_bool("call_glVertexAttrib1f",
                       p1f != NULL && check_attrib_vec4(attr, 0.25f, 0.0f, 0.0f, 1.0f));

            const GLfloat v1[1] = {0.75f};
            if (p1fv) {
                p1fv(attr, v1);
            }
            check_bool("call_glVertexAttrib1fv",
                       p1fv != NULL && check_attrib_vec4(attr, 0.75f, 0.0f, 0.0f, 1.0f));

            if (p2f) {
                p2f(attr, 0.125f, 0.5f);
            }
            check_bool("call_glVertexAttrib2f",
                       p2f != NULL && check_attrib_vec4(attr, 0.125f, 0.5f, 0.0f, 1.0f));

            const GLfloat v2[2] = {-0.25f, 0.875f};
            if (p2fv) {
                p2fv(attr, v2);
            }
            check_bool("call_glVertexAttrib2fv",
                       p2fv != NULL && check_attrib_vec4(attr, -0.25f, 0.875f, 0.0f, 1.0f));

            if (p3f) {
                p3f(attr, 0.1f, 0.2f, 0.3f);
            }
            check_bool("call_glVertexAttrib3f",
                       p3f != NULL && check_attrib_vec4(attr, 0.1f, 0.2f, 0.3f, 1.0f));

            const GLfloat v3[3] = {0.4f, 0.5f, 0.6f};
            if (p3fv) {
                p3fv(attr, v3);
            }
            check_bool("call_glVertexAttrib3fv",
                       p3fv != NULL && check_attrib_vec4(attr, 0.4f, 0.5f, 0.6f, 1.0f));

            if (p4f) {
                p4f(attr, 0.2f, 0.4f, 0.6f, 0.8f);
            }
            check_bool("call_glVertexAttrib4f",
                       p4f != NULL && check_attrib_vec4(attr, 0.2f, 0.4f, 0.6f, 0.8f));

            const GLfloat v4[4] = {0.9f, 0.7f, 0.5f, 0.3f};
            if (p4fv) {
                p4fv(attr, v4);
            }
            check_bool("call_glVertexAttrib4fv",
                       p4fv != NULL && check_attrib_vec4(attr, 0.9f, 0.7f, 0.5f, 0.3f));

            CGLSetCurrentContext(NULL);
        }

        if (ctx != NULL) {
            CGLDestroyContext(ctx);
        }
        if (pf != NULL) {
            CGLDestroyPixelFormat(pf);
        }
        if (gl_fw != NULL) {
            dlclose(gl_fw);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("OPENGL-GLVERTEXATTRIB-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
