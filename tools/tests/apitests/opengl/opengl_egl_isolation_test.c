/* SPDX-License-Identifier: MPL-2.0
 *
 * opengl_egl_isolation_test.c -- Differential parity test for APP-VSCODIUM-8 (slice 1):
 * Verifies that OpenGL.framework does not export or leak Mesa EGL symbols into
 * the global RTLD_DEFAULT namespace (neither on load nor after CGL context
 * creation), while keeping real OpenGL / CGL dispatch functional.
 */

#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *key, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", key);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", key);
        fprintf(stderr, "FAIL %s\n", key);
    }
}

static CGLPixelFormatObj choose_pf(void) {
    CGLPixelFormatObj pf = NULL;
    GLint nvirt = 0;

    CGLPixelFormatAttribute a_accel[] = {
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFAColorSize,     (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,     (CGLPixelFormatAttribute)8,
        kCGLPFADepthSize,     (CGLPixelFormatAttribute)24,
        kCGLPFAAccelerated,   (CGLPixelFormatAttribute)0};
    if (CGLChoosePixelFormat(a_accel, &pf, &nvirt) == kCGLNoError && pf)
        return pf;

    CGLPixelFormatAttribute a_offline[] = {kCGLPFAOpenGLProfile,
                                           (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
                                           kCGLPFAColorSize,
                                           (CGLPixelFormatAttribute)24,
                                           kCGLPFAAlphaSize,
                                           (CGLPixelFormatAttribute)8,
                                           kCGLPFADepthSize,
                                           (CGLPixelFormatAttribute)24,
                                           kCGLPFAAllowOfflineRenderers,
                                           (CGLPixelFormatAttribute)0};
    if (CGLChoosePixelFormat(a_offline, &pf, &nvirt) == kCGLNoError && pf)
        return pf;

    /* Headless macOS fallback: Apple Software GL renderer */
    CGLPixelFormatAttribute a_sw[] = {
        kCGLPFAOpenGLProfile,      (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFARendererID,         (CGLPixelFormatAttribute)0x00020400,
        kCGLPFAColorSize,          (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,          (CGLPixelFormatAttribute)8,
        kCGLPFADepthSize,          (CGLPixelFormatAttribute)24,
        (CGLPixelFormatAttribute)0};
    if (CGLChoosePixelFormat(a_sw, &pf, &nvirt) == kCGLNoError && pf)
        return pf;

    return NULL;
}

int main(void) {
    void *gl_handle = dlopen("/System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL",
                             RTLD_LAZY | RTLD_GLOBAL);
    check_bool("dlopen_opengl_global", gl_handle != NULL);

    /* 1. Before any CGL context init: no EGL symbols in RTLD_DEFAULT or OpenGL handle */
    check_bool("rtld_default_eglBindAPI_null", dlsym(RTLD_DEFAULT, "eglBindAPI") == NULL);
    check_bool("rtld_default_eglChooseConfig_null", dlsym(RTLD_DEFAULT, "eglChooseConfig") == NULL);
    check_bool("rtld_default__eglBindAPI_null", dlsym(RTLD_DEFAULT, "_eglBindAPI") == NULL);
    check_bool("rtld_default_eglGetDisplay_null", dlsym(RTLD_DEFAULT, "eglGetDisplay") == NULL);
    check_bool("rtld_default_eglInitialize_null", dlsym(RTLD_DEFAULT, "eglInitialize") == NULL);
    check_bool("rtld_default_eglCreateContext_null",
               dlsym(RTLD_DEFAULT, "eglCreateContext") == NULL);
    check_bool("rtld_default_eglGetProcAddress_null",
               dlsym(RTLD_DEFAULT, "eglGetProcAddress") == NULL);
    if (gl_handle) {
        check_bool("handle_eglBindAPI_null", dlsym(gl_handle, "eglBindAPI") == NULL);
        check_bool("handle_eglChooseConfig_null", dlsym(gl_handle, "eglChooseConfig") == NULL);
    } else {
        check_bool("handle_eglBindAPI_null", 0);
        check_bool("handle_eglChooseConfig_null", 0);
    }

    /* 2. Real OpenGL entry point still resolves through dispatch */
    void *gl_get_error_sym = dlsym(RTLD_DEFAULT, "glGetError");
    void *gl_get_string_sym = dlsym(RTLD_DEFAULT, "glGetString");
    check_bool("glGetError_resolves", gl_get_error_sym != NULL);
    check_bool("glGetString_resolves", gl_get_string_sym != NULL);

    /* 3. Create a CGL context and invoke real GL dispatch (exercises lazy EGL load on EdenOS) */
    CGLPixelFormatObj pf = choose_pf();
    check_bool("cgl_choose_pixel_format", pf != NULL);

    CGLContextObj ctx = NULL;
    CGLError err = pf ? CGLCreateContext(pf, NULL, &ctx) : kCGLBadPixelFormat;
    check_bool("cgl_create_context", err == kCGLNoError && ctx != NULL);

    if (ctx) {
        CGLError sc_err = CGLSetCurrentContext(ctx);
        check_bool("cgl_set_current_context", sc_err == kCGLNoError);

        const GLubyte *ver = glGetString(GL_VERSION);
        check_bool("gl_get_string_version_nonempty", ver != NULL && ver[0] != '\0');

        /* Drain any pre-existing error then check clean GL call */
        while (glGetError() != GL_NO_ERROR) {
        }
        GLint vp[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_VIEWPORT, vp);
        check_bool("gl_get_viewport_no_error", glGetError() == GL_NO_ERROR);

        CGLSetCurrentContext(NULL);
        CGLDestroyContext(ctx);
    } else {
        check_bool("cgl_set_current_context", 0);
        check_bool("gl_get_string_version_nonempty", 0);
        check_bool("gl_get_viewport_no_error", 0);
    }
    if (pf)
        CGLDestroyPixelFormat(pf);

    /* 4. After CGL context init (lazy RTLD_LOCAL dlopen of Mesa EGL): still no global leak */
    check_bool("post_cgl_rtld_default_eglBindAPI_null", dlsym(RTLD_DEFAULT, "eglBindAPI") == NULL);
    check_bool("post_cgl_rtld_default_eglChooseConfig_null",
               dlsym(RTLD_DEFAULT, "eglChooseConfig") == NULL);
    check_bool("post_cgl_rtld_default__eglBindAPI_null",
               dlsym(RTLD_DEFAULT, "_eglBindAPI") == NULL);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("OPENGL-EGL-ISOLATION-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
