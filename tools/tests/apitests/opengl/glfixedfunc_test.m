/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * glfixedfunc_test.m — OPENGL-glfixedfunc differential API test
 * Found by ticket APP-FIREFOX-13.
 *
 * Verifies macOS parity for the OpenGL.framework fixed-function state
 * entrypoints glPointParameterf, glClientActiveTexture, glLoadMatrixf,
 * glTexGeni, glTexGenf, and glTexGenfv: dynamic symbol lookup via
 * OpenGL.framework and RTLD_DEFAULT, invocation with a current Legacy CGL
 * context, GL_NO_ERROR status, and observable glGet* state readback where
 * available.
 */

#import <Foundation/Foundation.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>

typedef void (*PFN_glPointParameterf)(GLenum pname, GLfloat param);
typedef void (*PFN_glClientActiveTexture)(GLenum texture);
typedef void (*PFN_glLoadMatrixf)(const GLfloat *m);
typedef void (*PFN_glTexGeni)(GLenum coord, GLenum pname, GLint param);
typedef void (*PFN_glTexGenf)(GLenum coord, GLenum pname, GLfloat param);
typedef void (*PFN_glTexGenfv)(GLenum coord, GLenum pname, const GLfloat *params);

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

static CGLContextObj create_legacy_gl_context(CGLPixelFormatObj *pf_out) {
    static const CGLPixelFormatAttribute a_accel[] = {
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_Legacy,
        kCGLPFAColorSize,     (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,     (CGLPixelFormatAttribute)8,
        kCGLPFADepthSize,     (CGLPixelFormatAttribute)24,
        kCGLPFAAccelerated,   (CGLPixelFormatAttribute)0,
    };
    static const CGLPixelFormatAttribute a_offline[] = {
        kCGLPFAOpenGLProfile,
        (CGLPixelFormatAttribute)kCGLOGLPVersion_Legacy,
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
        kCGLPFAOpenGLProfile,       (CGLPixelFormatAttribute)kCGLOGLPVersion_Legacy,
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

        const char *sym_names[6] = {
            "glPointParameterf", "glClientActiveTexture", "glLoadMatrixf", "glTexGeni", "glTexGenf",
            "glTexGenfv",
        };
        void *fw_syms[6] = {NULL};
        void *def_syms[6] = {NULL};

        for (int i = 0; i < 6; i++) {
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
        CGLContextObj ctx = create_legacy_gl_context(&pf);
        check_bool("cgl_create_context", ctx != NULL);

        int made_current = (ctx != NULL && CGLSetCurrentContext(ctx) == kCGLNoError);
        check_bool("cgl_set_current_context", made_current);

        if (made_current) {
            while (glGetError() != GL_NO_ERROR) {
            }

            PFN_glPointParameterf p_point_param = (PFN_glPointParameterf)fw_syms[0];
            PFN_glClientActiveTexture p_client_tex = (PFN_glClientActiveTexture)fw_syms[1];
            PFN_glLoadMatrixf p_load_mat = (PFN_glLoadMatrixf)fw_syms[2];
            PFN_glTexGeni p_texgeni = (PFN_glTexGeni)fw_syms[3];
            PFN_glTexGenf p_texgenf = (PFN_glTexGenf)fw_syms[4];
            PFN_glTexGenfv p_texgenfv = (PFN_glTexGenfv)fw_syms[5];

            int ok_point = 0;
            if (p_point_param) {
                p_point_param(GL_POINT_FADE_THRESHOLD_SIZE, 2.5f);
                GLenum err = glGetError();
                GLfloat got = -1.0f;
                glGetFloatv(GL_POINT_FADE_THRESHOLD_SIZE, &got);
                GLenum err2 = glGetError();
                ok_point = (err == GL_NO_ERROR && err2 == GL_NO_ERROR && near_f(got, 2.5f));
                if (!ok_point) {
                    fprintf(stderr, "glPointParameterf err=0x%x err2=0x%x got=%.3f\n",
                            (unsigned)err, (unsigned)err2, got);
                }
            }
            check_bool("call_glPointParameterf", ok_point);

            int ok_client_tex = 0;
            if (p_client_tex) {
                p_client_tex(GL_TEXTURE1);
                GLenum err = glGetError();
                GLint got = 0;
                glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE, &got);
                GLenum err2 = glGetError();
                p_client_tex(GL_TEXTURE0);
                (void)glGetError();
                ok_client_tex =
                    (err == GL_NO_ERROR && err2 == GL_NO_ERROR && got == (GLint)GL_TEXTURE1);
                if (!ok_client_tex) {
                    fprintf(stderr, "glClientActiveTexture err=0x%x err2=0x%x got=0x%x\n",
                            (unsigned)err, (unsigned)err2, (unsigned)got);
                }
            }
            check_bool("call_glClientActiveTexture", ok_client_tex);

            int ok_load_mat = 0;
            if (p_load_mat) {
                const GLfloat mat[16] = {
                    1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f,
                    0.0f, 0.0f, 3.0f, 0.0f, 4.0f, 5.0f, 6.0f, 1.0f,
                };
                glMatrixMode(GL_MODELVIEW);
                p_load_mat(mat);
                GLenum err = glGetError();
                GLfloat got[16] = {0};
                glGetFloatv(GL_MODELVIEW_MATRIX, got);
                GLenum err2 = glGetError();
                int match = 1;
                for (int i = 0; i < 16; i++) {
                    if (!near_f(got[i], mat[i])) {
                        match = 0;
                        break;
                    }
                }
                ok_load_mat = (err == GL_NO_ERROR && err2 == GL_NO_ERROR && match);
                if (!ok_load_mat) {
                    fprintf(stderr, "glLoadMatrixf err=0x%x err2=0x%x match=%d\n", (unsigned)err,
                            (unsigned)err2, match);
                }
            }
            check_bool("call_glLoadMatrixf", ok_load_mat);

            int ok_texgeni = 0;
            if (p_texgeni) {
                p_texgeni(GL_S, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
                GLenum err = glGetError();
                ok_texgeni = (err == GL_NO_ERROR);
                if (!ok_texgeni) {
                    fprintf(stderr, "glTexGeni err=0x%x\n", (unsigned)err);
                }
            }
            check_bool("call_glTexGeni", ok_texgeni);

            int ok_texgenf = 0;
            if (p_texgenf) {
                p_texgenf(GL_T, GL_TEXTURE_GEN_MODE, (GLfloat)GL_EYE_LINEAR);
                GLenum err = glGetError();
                ok_texgenf = (err == GL_NO_ERROR);
                if (!ok_texgenf) {
                    fprintf(stderr, "glTexGenf err=0x%x\n", (unsigned)err);
                }
            }
            check_bool("call_glTexGenf", ok_texgenf);

            int ok_texgenfv = 0;
            if (p_texgenfv) {
                const GLfloat plane[4] = {1.0f, 0.0f, 0.0f, 0.5f};
                p_texgenfv(GL_S, GL_OBJECT_PLANE, plane);
                GLenum err = glGetError();
                ok_texgenfv = (err == GL_NO_ERROR);
                if (!ok_texgenfv) {
                    fprintf(stderr, "glTexGenfv err=0x%x\n", (unsigned)err);
                }
            }
            check_bool("call_glTexGenfv", ok_texgenfv);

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
        printf("OPENGL-GLFIXEDFUNC-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
