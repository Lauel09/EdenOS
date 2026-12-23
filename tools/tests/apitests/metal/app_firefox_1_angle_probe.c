/*
 * app_firefox_1_angle_probe.c - Differential oracle for unmodified Firefox.app
 * ANGLE Metal backend (libmozglue.dylib + libGLESv2.dylib + libEGL.dylib).
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <dlfcn.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Minimal EGL / GLES2 ABI definitions (strictly macOS-clean, no extra headers). */
typedef int32_t EGLint;
typedef unsigned int EGLBoolean;
typedef unsigned int EGLenum;
typedef void *EGLConfig;
typedef void *EGLContext;
typedef void *EGLDisplay;
typedef void *EGLSurface;
typedef void *EGLNativeDisplayType;
typedef void (*__eglMustCastToProperFunctionPointerType)(void);

#define EGL_FALSE 0
#define EGL_TRUE 1
#define EGL_DEFAULT_DISPLAY ((EGLNativeDisplayType)0)
#define EGL_NO_CONTEXT ((EGLContext)0)
#define EGL_NO_DISPLAY ((EGLDisplay)0)
#define EGL_NO_SURFACE ((EGLSurface)0)
#define EGL_NONE 0x3038
#define EGL_RED_SIZE 0x3024
#define EGL_GREEN_SIZE 0x3023
#define EGL_BLUE_SIZE 0x3022
#define EGL_ALPHA_SIZE 0x3021
#define EGL_DEPTH_SIZE 0x3025
#define EGL_SURFACE_TYPE 0x3033
#define EGL_PBUFFER_BIT 0x0001
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_OPENGL_ES2_BIT 0x0004
#define EGL_WIDTH 0x3057
#define EGL_HEIGHT 0x3056
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_VENDOR 0x3053
#define EGL_VERSION 0x3054
#define EGL_OPENGL_ES_API 0x30A0

/* ANGLE Metal platform constants */
#define EGL_PLATFORM_ANGLE_ANGLE 0x3202
#define EGL_PLATFORM_ANGLE_TYPE_ANGLE 0x3203
#define EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE 0x3489

typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLuint;
typedef float GLfloat;
typedef float GLclampf;
typedef char GLchar;

#define GL_NO_ERROR 0
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_TRIANGLES 0x0004
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_RGBA 0x1908
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_ARRAY_BUFFER 0x8892
#define GL_STATIC_DRAW 0x88E4
#define GL_FALSE 0

/* EGL function pointer typedefs */
typedef EGLDisplay (*PFN_eglGetPlatformDisplayEXT)(EGLenum, void *, const EGLint *);
typedef EGLDisplay (*PFN_eglGetDisplay)(EGLNativeDisplayType);
typedef EGLBoolean (*PFN_eglInitialize)(EGLDisplay, EGLint *, EGLint *);
typedef EGLBoolean (*PFN_eglBindAPI)(EGLenum);
typedef EGLBoolean (*PFN_eglChooseConfig)(EGLDisplay, const EGLint *, EGLConfig *, EGLint,
                                          EGLint *);
typedef EGLSurface (*PFN_eglCreatePbufferSurface)(EGLDisplay, EGLConfig, const EGLint *);
typedef EGLContext (*PFN_eglCreateContext)(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
typedef EGLBoolean (*PFN_eglMakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
typedef EGLBoolean (*PFN_eglDestroyContext)(EGLDisplay, EGLContext);
typedef EGLBoolean (*PFN_eglDestroySurface)(EGLDisplay, EGLSurface);
typedef EGLBoolean (*PFN_eglTerminate)(EGLDisplay);
typedef EGLint (*PFN_eglGetError)(void);
typedef const char *(*PFN_eglQueryString)(EGLDisplay, EGLint);
typedef __eglMustCastToProperFunctionPointerType (*PFN_eglGetProcAddress)(const char *);

/* EGL_KHR_debug */
typedef intptr_t EGLAttrib;
typedef void *EGLLabelKHR;
typedef void (*EGLDEBUGPROCKHR)(EGLenum error, const char *command, EGLint messageType,
                                EGLLabelKHR threadLabel, EGLLabelKHR objectLabel,
                                const char *message);
#define EGL_DEBUG_MSG_CRITICAL_KHR 0x33B9
#define EGL_DEBUG_MSG_ERROR_KHR 0x33BA
#define EGL_DEBUG_MSG_WARN_KHR 0x33BB
#define EGL_DEBUG_MSG_INFO_KHR 0x33BC
typedef EGLint (*PFN_eglDebugMessageControlKHR)(EGLDEBUGPROCKHR callback,
                                                const EGLAttrib *attrib_list);

static void egl_debug_cb(EGLenum error, const char *command, EGLint messageType,
                         EGLLabelKHR threadLabel, EGLLabelKHR objectLabel, const char *message) {
    (void)threadLabel;
    (void)objectLabel;
    fprintf(stderr, "[egl-debug] err=0x%x type=0x%x cmd=%s msg=%s\n", error, messageType,
            command ? command : "(null)", message ? message : "(null)");
    fflush(stderr);
}

/* GLES2 function pointer typedefs */
typedef const unsigned char *(*PFN_glGetString)(GLenum);
typedef GLenum (*PFN_glGetError)(void);
typedef void (*PFN_glViewport)(GLint, GLint, GLsizei, GLsizei);
typedef void (*PFN_glClearColor)(GLclampf, GLclampf, GLclampf, GLclampf);
typedef void (*PFN_glClear)(GLbitfield);
typedef void (*PFN_glFinish)(void);
typedef void (*PFN_glReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
typedef GLuint (*PFN_glCreateShader)(GLenum);
typedef void (*PFN_glShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *);
typedef void (*PFN_glCompileShader)(GLuint);
typedef void (*PFN_glGetShaderiv)(GLuint, GLenum, GLint *);
typedef void (*PFN_glGetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
typedef void (*PFN_glDeleteShader)(GLuint);
typedef GLuint (*PFN_glCreateProgram)(void);
typedef void (*PFN_glAttachShader)(GLuint, GLuint);
typedef void (*PFN_glBindAttribLocation)(GLuint, GLuint, const GLchar *);
typedef void (*PFN_glLinkProgram)(GLuint);
typedef void (*PFN_glGetProgramiv)(GLuint, GLenum, GLint *);
typedef void (*PFN_glGetProgramInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
typedef void (*PFN_glUseProgram)(GLuint);
typedef void (*PFN_glDeleteProgram)(GLuint);
typedef void (*PFN_glGenBuffers)(GLsizei, GLuint *);
typedef void (*PFN_glBindBuffer)(GLenum, GLuint);
typedef void (*PFN_glBufferData)(GLenum, ptrdiff_t, const void *, GLenum);
typedef void (*PFN_glDeleteBuffers)(GLsizei, const GLuint *);
typedef void (*PFN_glEnableVertexAttribArray)(GLuint);
typedef void (*PFN_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
typedef void (*PFN_glDrawArrays)(GLenum, GLint, GLsizei);

static int g_checks = 0;
static int g_fails = 0;
static int g_verbose = 0;

static void record_check(const char *name, int ok, const char *detail) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
    if (g_verbose || !ok) {
        fprintf(stderr, "[probe] %s=%s%s%s\n", name, ok ? "PASS" : "FAIL",
                (detail && detail[0]) ? " " : "", detail ? detail : "");
        fflush(stderr);
    }
}

static int rgba_within_tol(const uint8_t px[4], int er, int eg, int eb, int ea, int tol) {
    return abs((int)px[0] - er) <= tol && abs((int)px[1] - eg) <= tol &&
           abs((int)px[2] - eb) <= tol && abs((int)px[3] - ea) <= tol;
}

int main(int argc, char **argv) {
    const char *macos_dir = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-v") == 0) {
            g_verbose = 1;
        } else if (strcmp(argv[i], "--macos-dir") == 0 && i + 1 < argc) {
            macos_dir = argv[++i];
        } else if (argv[i][0] != '-' && !macos_dir) {
            macos_dir = argv[i];
        }
    }

    if (!macos_dir) {
        fprintf(stderr, "Usage: %s [-v] --macos-dir <Firefox.app/Contents/MacOS>\n", argv[0]);
        return 2;
    }

    char path_mozglue[1024];
    char path_gles[1024];
    char path_egl[1024];
    snprintf(path_mozglue, sizeof(path_mozglue), "%s/libmozglue.dylib", macos_dir);
    snprintf(path_gles, sizeof(path_gles), "%s/libGLESv2.dylib", macos_dir);
    snprintf(path_egl, sizeof(path_egl), "%s/libEGL.dylib", macos_dir);

    void *h_mozglue = dlopen(path_mozglue, RTLD_NOW | RTLD_GLOBAL);
    void *h_gles = h_mozglue ? dlopen(path_gles, RTLD_NOW | RTLD_GLOBAL) : NULL;
    void *h_egl = h_gles ? dlopen(path_egl, RTLD_NOW | RTLD_GLOBAL) : NULL;

    int dlopen_ok = (h_mozglue != NULL && h_gles != NULL && h_egl != NULL);
    if (!dlopen_ok) {
        const char *err = dlerror();
        record_check("egl_dlopen", 0, err ? err : "dlopen failed");
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-FIREFOX-1-ANGLE-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }
    record_check("egl_dlopen", 1, "loaded libmozglue + libGLESv2 + libEGL");

#define LOAD_SYM(handle, sym) PFN_##sym fn_##sym = (PFN_##sym)dlsym((handle), #sym)

    LOAD_SYM(h_egl, eglGetProcAddress);
    LOAD_SYM(h_egl, eglGetPlatformDisplayEXT);
    LOAD_SYM(h_egl, eglGetDisplay);
    LOAD_SYM(h_egl, eglInitialize);
    LOAD_SYM(h_egl, eglBindAPI);
    LOAD_SYM(h_egl, eglChooseConfig);
    LOAD_SYM(h_egl, eglCreatePbufferSurface);
    LOAD_SYM(h_egl, eglCreateContext);
    LOAD_SYM(h_egl, eglMakeCurrent);
    LOAD_SYM(h_egl, eglDestroyContext);
    LOAD_SYM(h_egl, eglDestroySurface);
    LOAD_SYM(h_egl, eglTerminate);
    LOAD_SYM(h_egl, eglGetError);
    LOAD_SYM(h_egl, eglQueryString);

    if (!fn_eglGetPlatformDisplayEXT && fn_eglGetProcAddress) {
        fn_eglGetPlatformDisplayEXT =
            (PFN_eglGetPlatformDisplayEXT)fn_eglGetProcAddress("eglGetPlatformDisplayEXT");
    }

    if (g_verbose && fn_eglGetProcAddress) {
        PFN_eglDebugMessageControlKHR fn_dbg =
            (PFN_eglDebugMessageControlKHR)fn_eglGetProcAddress("eglDebugMessageControlKHR");
        if (fn_dbg) {
            const EGLAttrib dbg_attribs[] = {
                EGL_DEBUG_MSG_CRITICAL_KHR,
                EGL_TRUE,
                EGL_DEBUG_MSG_ERROR_KHR,
                EGL_TRUE,
                EGL_DEBUG_MSG_WARN_KHR,
                EGL_TRUE,
                EGL_DEBUG_MSG_INFO_KHR,
                EGL_TRUE,
                EGL_NONE,
            };
            fn_dbg(egl_debug_cb, dbg_attribs);
        }
    }

    LOAD_SYM(h_gles, glGetString);
    LOAD_SYM(h_gles, glGetError);
    LOAD_SYM(h_gles, glViewport);
    LOAD_SYM(h_gles, glClearColor);
    LOAD_SYM(h_gles, glClear);
    LOAD_SYM(h_gles, glFinish);
    LOAD_SYM(h_gles, glReadPixels);
    LOAD_SYM(h_gles, glCreateShader);
    LOAD_SYM(h_gles, glShaderSource);
    LOAD_SYM(h_gles, glCompileShader);
    LOAD_SYM(h_gles, glGetShaderiv);
    LOAD_SYM(h_gles, glGetShaderInfoLog);
    LOAD_SYM(h_gles, glDeleteShader);
    LOAD_SYM(h_gles, glCreateProgram);
    LOAD_SYM(h_gles, glAttachShader);
    LOAD_SYM(h_gles, glBindAttribLocation);
    LOAD_SYM(h_gles, glLinkProgram);
    LOAD_SYM(h_gles, glGetProgramiv);
    LOAD_SYM(h_gles, glGetProgramInfoLog);
    LOAD_SYM(h_gles, glUseProgram);
    LOAD_SYM(h_gles, glDeleteProgram);
    LOAD_SYM(h_gles, glGenBuffers);
    LOAD_SYM(h_gles, glBindBuffer);
    LOAD_SYM(h_gles, glBufferData);
    LOAD_SYM(h_gles, glDeleteBuffers);
    LOAD_SYM(h_gles, glEnableVertexAttribArray);
    LOAD_SYM(h_gles, glVertexAttribPointer);
    LOAD_SYM(h_gles, glDrawArrays);
#undef LOAD_SYM

    EGLDisplay dpy = EGL_NO_DISPLAY;
    if (fn_eglGetPlatformDisplayEXT) {
        const EGLint display_attribs[] = {
            EGL_PLATFORM_ANGLE_TYPE_ANGLE,
            EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE,
            EGL_NONE,
        };
        dpy = fn_eglGetPlatformDisplayEXT(EGL_PLATFORM_ANGLE_ANGLE, EGL_DEFAULT_DISPLAY,
                                          display_attribs);
    } else if (fn_eglGetDisplay) {
        dpy = fn_eglGetDisplay(EGL_DEFAULT_DISPLAY);
    }

    char detail[512];
    snprintf(detail, sizeof(detail), "dpy=%p err=0x%x", dpy, fn_eglGetError ? fn_eglGetError() : 0);
    record_check("egl_display", dpy != EGL_NO_DISPLAY, detail);
    if (dpy == EGL_NO_DISPLAY) {
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-FIREFOX-1-ANGLE-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    EGLint major = 0, minor = 0;
    EGLBoolean init_ok = fn_eglInitialize ? fn_eglInitialize(dpy, &major, &minor) : EGL_FALSE;
    snprintf(detail, sizeof(detail), "major=%d minor=%d err=0x%x", major, minor,
             fn_eglGetError ? fn_eglGetError() : 0);
    record_check("egl_init", init_ok == EGL_TRUE && major >= 1, detail);
    if (!init_ok) {
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-FIREFOX-1-ANGLE-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    const char *egl_vendor = fn_eglQueryString ? fn_eglQueryString(dpy, EGL_VENDOR) : NULL;
    const char *egl_ver = fn_eglQueryString ? fn_eglQueryString(dpy, EGL_VERSION) : NULL;
    int vendor_angle = (egl_vendor && strstr(egl_vendor, "Google") != NULL) ||
                       (egl_ver && strstr(egl_ver, "ANGLE") != NULL);
    snprintf(detail, sizeof(detail), "vendor='%s' version='%s'", egl_vendor ? egl_vendor : "(null)",
             egl_ver ? egl_ver : "(null)");
    record_check("egl_vendor_angle", vendor_angle, detail);

    if (fn_eglBindAPI) {
        fn_eglBindAPI(EGL_OPENGL_ES_API);
    }

    const EGLint cfg_attribs[] = {
        EGL_SURFACE_TYPE,
        EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE,
        EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,
        8,
        EGL_GREEN_SIZE,
        8,
        EGL_BLUE_SIZE,
        8,
        EGL_ALPHA_SIZE,
        8,
        EGL_NONE,
    };
    EGLConfig cfg = NULL;
    EGLint num_cfg = 0;
    EGLBoolean cfg_ok =
        fn_eglChooseConfig ? fn_eglChooseConfig(dpy, cfg_attribs, &cfg, 1, &num_cfg) : EGL_FALSE;

    const EGLint pbuf_attribs[] = {
        EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE,
    };
    EGLSurface surf = (cfg_ok && num_cfg > 0 && fn_eglCreatePbufferSurface)
                          ? fn_eglCreatePbufferSurface(dpy, cfg, pbuf_attribs)
                          : EGL_NO_SURFACE;

    const EGLint ctx_attribs[] = {
        EGL_CONTEXT_CLIENT_VERSION,
        2,
        EGL_NONE,
    };
    EGLContext ctx = (cfg_ok && num_cfg > 0 && fn_eglCreateContext)
                         ? fn_eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx_attribs)
                         : EGL_NO_CONTEXT;

    EGLBoolean current_ok = (surf != EGL_NO_SURFACE && ctx != EGL_NO_CONTEXT && fn_eglMakeCurrent)
                                ? fn_eglMakeCurrent(dpy, surf, surf, ctx)
                                : EGL_FALSE;

    const char *gl_renderer =
        (current_ok && fn_glGetString) ? (const char *)fn_glGetString(GL_RENDERER) : NULL;
    snprintf(detail, sizeof(detail), "num_cfg=%d surf=%p ctx=%p renderer='%s' err=0x%x", num_cfg,
             surf, ctx, gl_renderer ? gl_renderer : "(null)",
             fn_eglGetError ? fn_eglGetError() : 0);
    record_check("egl_context_current", current_ok == EGL_TRUE, detail);
    if (!current_ok) {
        if (ctx != EGL_NO_CONTEXT && fn_eglDestroyContext)
            fn_eglDestroyContext(dpy, ctx);
        if (surf != EGL_NO_SURFACE && fn_eglDestroySurface)
            fn_eglDestroySurface(dpy, surf);
        if (fn_eglTerminate)
            fn_eglTerminate(dpy);
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-FIREFOX-1-ANGLE-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    /* Clear test: (0.2, 0.6, 0.8, 1.0) -> expected (51, 153, 204, 255) +-2 */
    fn_glViewport(0, 0, 64, 64);
    fn_glClearColor(0.2f, 0.6f, 0.8f, 1.0f);
    fn_glClear(GL_COLOR_BUFFER_BIT);
    fn_glFinish();

    uint8_t px_clear[4] = {0, 0, 0, 0};
    fn_glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px_clear);
    int clear_ok = rgba_within_tol(px_clear, 51, 153, 204, 255, 2);
    snprintf(detail, sizeof(detail), "rgba=(%u,%u,%u,%u) expected=(51,153,204,255)", px_clear[0],
             px_clear[1], px_clear[2], px_clear[3]);
    record_check("gl_clear_rgba", clear_ok, detail);

    /* Shader quad test: draw solid (0.9, 0.3, 0.1, 1.0) -> expected (230, 77, 26, 255) +-2 */
    const char *vs_src = "attribute vec2 a_pos;\n"
                         "void main() {\n"
                         "  gl_Position = vec4(a_pos, 0.0, 1.0);\n"
                         "}\n";
    const char *fs_src = "precision mediump float;\n"
                         "void main() {\n"
                         "  gl_FragColor = vec4(0.9, 0.3, 0.1, 1.0);\n"
                         "}\n";

    GLuint vs = fn_glCreateShader(GL_VERTEX_SHADER);
    fn_glShaderSource(vs, 1, &vs_src, NULL);
    fn_glCompileShader(vs);
    GLint vs_ok = 0;
    fn_glGetShaderiv(vs, GL_COMPILE_STATUS, &vs_ok);

    GLuint fs = fn_glCreateShader(GL_FRAGMENT_SHADER);
    fn_glShaderSource(fs, 1, &fs_src, NULL);
    fn_glCompileShader(fs);
    GLint fs_ok = 0;
    fn_glGetShaderiv(fs, GL_COMPILE_STATUS, &fs_ok);

    GLuint prog = fn_glCreateProgram();
    fn_glAttachShader(prog, vs);
    fn_glAttachShader(prog, fs);
    fn_glBindAttribLocation(prog, 0, "a_pos");
    fn_glLinkProgram(prog);
    GLint link_ok = 0;
    fn_glGetProgramiv(prog, GL_LINK_STATUS, &link_ok);

    uint8_t px_quad[4] = {0, 0, 0, 0};
    int quad_ok = 0;
    if (vs_ok && fs_ok && link_ok) {
        static const GLfloat quad_verts[] = {
            -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f, 1.0f,
        };
        GLuint vbo = 0;
        fn_glGenBuffers(1, &vbo);
        fn_glBindBuffer(GL_ARRAY_BUFFER, vbo);
        fn_glBufferData(GL_ARRAY_BUFFER, (ptrdiff_t)sizeof(quad_verts), quad_verts, GL_STATIC_DRAW);
        fn_glUseProgram(prog);
        fn_glEnableVertexAttribArray(0);
        fn_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (const void *)0);
        fn_glDrawArrays(GL_TRIANGLES, 0, 6);
        fn_glFinish();
        fn_glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px_quad);
        quad_ok = rgba_within_tol(px_quad, 230, 77, 26, 255, 2);
        fn_glDeleteBuffers(1, &vbo);
    } else {
        char logbuf[256] = {0};
        if (!vs_ok)
            fn_glGetShaderInfoLog(vs, sizeof(logbuf), NULL, logbuf);
        else if (!fs_ok)
            fn_glGetShaderInfoLog(fs, sizeof(logbuf), NULL, logbuf);
        else
            fn_glGetProgramInfoLog(prog, sizeof(logbuf), NULL, logbuf);
        fprintf(stderr, "[probe] shader/link failure: vs=%d fs=%d link=%d log=%s\n", vs_ok, fs_ok,
                link_ok, logbuf);
    }
    snprintf(detail, sizeof(detail),
             "vs=%d fs=%d link=%d rgba=(%u,%u,%u,%u) expected=(230,77,26,255)", vs_ok, fs_ok,
             link_ok, px_quad[0], px_quad[1], px_quad[2], px_quad[3]);
    record_check("gl_draw_quad_rgba", quad_ok, detail);

    fn_glDeleteProgram(prog);
    fn_glDeleteShader(vs);
    fn_glDeleteShader(fs);

    GLenum gl_err = fn_glGetError ? fn_glGetError() : 0xFFFF;
    snprintf(detail, sizeof(detail), "gl_err=0x%x", gl_err);
    record_check("gl_no_error", gl_err == GL_NO_ERROR, detail);

    EGLBoolean unmake_ok = fn_eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    EGLBoolean dctx_ok = fn_eglDestroyContext(dpy, ctx);
    EGLBoolean dsurf_ok = fn_eglDestroySurface(dpy, surf);
    EGLBoolean term_ok = fn_eglTerminate(dpy);
    int teardown_ok = (unmake_ok == EGL_TRUE && dctx_ok == EGL_TRUE && dsurf_ok == EGL_TRUE &&
                       term_ok == EGL_TRUE);
    snprintf(detail, sizeof(detail), "unmake=%u dctx=%u dsurf=%u term=%u", unmake_ok, dctx_ok,
             dsurf_ok, term_ok);
    record_check("egl_clean_teardown", teardown_ok, detail);

    printf("CHECKS=%d\nFAILS=%d\nHB-APP-FIREFOX-1-ANGLE-PROBE-DONE\n", g_checks, g_fails);
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
