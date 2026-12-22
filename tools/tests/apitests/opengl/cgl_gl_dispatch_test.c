/* SPDX-License-Identifier: MPL-2.0
 *
 * cgl_gl_dispatch_test.c -- Strictly macOS-clean OpenGL/CGL differential parity test
 * for APP-SUBLIME-3:
 *   - CGLGetPixelFormat
 *   - CGLEnable / CGLDisable / CGLIsEnabled (all CGLContextEnable enums + NULL/invalid)
 *   - CGLSetVirtualScreen / CGLGetVirtualScreen (valid + NULL + out-of-range)
 *   - glTexStorage2D, glUniformMatrix3x2fv (real GL 3.2/3.3 Core context)
 *   - glTexEnvf (real Legacy GL 2.1 context)
 */

#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Declare GL 4.2+ and Legacy 2.1 entrypoints explicitly so compilation succeeds
 * against both host MacOSX.sdk gl3.h and EdenOS headers without mixing gl.h/gl3.h. */
extern void glTexStorage2D(GLenum target, GLsizei levels, GLenum internalformat, GLsizei width,
                           GLsizei height);
extern void glTexEnvf(GLenum target, GLenum pname, GLfloat param);

#define TEST_GL_TEXTURE_ENV 0x2300u
#define TEST_GL_TEXTURE_ENV_MODE 0x2200u
#define TEST_GL_MODULATE 0x2100u

static int g_checks = 0;
static int g_fails = 0;

static void emit_check_int(const char *key, long val, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, val);
    if (val != expected) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%ld expected=%ld\n", key, val, expected);
    }
}

static CGLPixelFormatObj choose_pf(CGLOpenGLProfile profile, GLint *nvirt_out) {
    CGLPixelFormatObj pf = NULL;
    GLint nvirt = 0;

    CGLPixelFormatAttribute a_accel[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)profile,
                                         kCGLPFAColorSize,     (CGLPixelFormatAttribute)24,
                                         kCGLPFAAlphaSize,     (CGLPixelFormatAttribute)8,
                                         kCGLPFADepthSize,     (CGLPixelFormatAttribute)24,
                                         kCGLPFAAccelerated,   (CGLPixelFormatAttribute)0};
    if (CGLChoosePixelFormat(a_accel, &pf, &nvirt) == kCGLNoError && pf) {
        if (nvirt_out)
            *nvirt_out = nvirt;
        return pf;
    }

    CGLPixelFormatAttribute a_offline[] = {kCGLPFAOpenGLProfile,
                                           (CGLPixelFormatAttribute)profile,
                                           kCGLPFAColorSize,
                                           (CGLPixelFormatAttribute)24,
                                           kCGLPFAAlphaSize,
                                           (CGLPixelFormatAttribute)8,
                                           kCGLPFADepthSize,
                                           (CGLPixelFormatAttribute)24,
                                           kCGLPFAAllowOfflineRenderers,
                                           (CGLPixelFormatAttribute)0};
    if (CGLChoosePixelFormat(a_offline, &pf, &nvirt) == kCGLNoError && pf) {
        if (nvirt_out)
            *nvirt_out = nvirt;
        return pf;
    }

    /* Fallback for headless macOS shells without WindowServer: Apple Software GL renderer */
    CGLPixelFormatAttribute a_sw[] = {
        kCGLPFAOpenGLProfile,      (CGLPixelFormatAttribute)profile,
        kCGLPFARendererID,         (CGLPixelFormatAttribute)0x00020400,
        kCGLPFAColorSize,          (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,          (CGLPixelFormatAttribute)8,
        kCGLPFADepthSize,          (CGLPixelFormatAttribute)24,
        (CGLPixelFormatAttribute)0};
    if (CGLChoosePixelFormat(a_sw, &pf, &nvirt) == kCGLNoError && pf) {
        if (nvirt_out)
            *nvirt_out = nvirt;
        return pf;
    }

    return NULL;
}

int main(void) {
    GLint nvirt = 0;
    CGLPixelFormatObj pf = choose_pf(kCGLOGLPVersion_3_2_Core, &nvirt);
    emit_check_int("core_pf_nonnull", pf != NULL ? 1 : 0, 1);
    emit_check_int("core_pf_nvirt_ge1", nvirt >= 1 ? 1 : 0, 1);
    if (!pf) {
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-SUBLIME-OPENGL-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    CGLContextObj ctx = NULL;
    CGLError err = CGLCreateContext(pf, NULL, &ctx);
    emit_check_int("core_ctx_create_err", (long)err, (long)kCGLNoError);
    emit_check_int("core_ctx_nonnull", ctx != NULL ? 1 : 0, 1);
    if (err != kCGLNoError || !ctx) {
        CGLDestroyPixelFormat(pf);
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-SUBLIME-OPENGL-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    /* 1. CGLGetPixelFormat */
    CGLContextObj null_ctx = NULL;
    emit_check_int("get_pf_null", CGLGetPixelFormat(null_ctx) == NULL ? 1 : 0, 1);
    GLuint rc_before = CGLGetPixelFormatRetainCount(pf);
    CGLPixelFormatObj got_pf = CGLGetPixelFormat(ctx);
    GLuint rc_after = CGLGetPixelFormatRetainCount(pf);
    emit_check_int("get_pf_matches", got_pf == pf ? 1 : 0, 1);
    emit_check_int("get_pf_no_retain", rc_after == rc_before ? 1 : 0, 1);

    /* 2. CGLEnable / CGLDisable / CGLIsEnabled */
    GLint en = -1;
    emit_check_int("enable_null_ctx", (long)CGLEnable(null_ctx, kCGLCESwapRectangle),
                   (long)kCGLBadContext);
    emit_check_int("disable_null_ctx", (long)CGLDisable(null_ctx, kCGLCESwapRectangle),
                   (long)kCGLBadContext);
    emit_check_int("isenabled_null_ctx", (long)CGLIsEnabled(null_ctx, kCGLCESwapRectangle, &en),
                   (long)kCGLBadContext);

    en = 42;
    emit_check_int("enable_unknown_enum", (long)CGLEnable(ctx, (CGLContextEnable)9999),
                   (long)kCGLNoError);
    emit_check_int("disable_unknown_enum", (long)CGLDisable(ctx, (CGLContextEnable)9999),
                   (long)kCGLNoError);
    /* macOS AGXGLDriver returns kCGLBadEnumeration (10010) for unknown CGLContextEnable,
     * whereas Apple Software Renderer (headless fallback) returns kCGLNoError (0); both
     * clear *enable to 0. */
    CGLError is_unk_err = CGLIsEnabled(ctx, (CGLContextEnable)9999, &en);
    emit_check_int("isenabled_unknown_enum",
                   (is_unk_err == kCGLBadEnumeration || is_unk_err == kCGLNoError) ? 1 : 0, 1);
    emit_check_int("isenabled_unknown_val", (long)en, 0);

    /* Default-off toggleable enables */
    const struct {
        const char *name;
        CGLContextEnable pname;
    } off_enables[] = {
        {"swap_rect", kCGLCESwapRectangle},
        {"state_val", kCGLCEStateValidation},
        {"surf_backing", kCGLCESurfaceBackingSize},
        {"mp_engine", kCGLCEMPEngine},
        {"crash_removed", kCGLCECrashOnRemovedFunctions},
    };
    for (size_t i = 0; i < sizeof(off_enables) / sizeof(off_enables[0]); i++) {
        char kbuf[64];
        GLint v = -1;
        snprintf(kbuf, sizeof(kbuf), "ce_%s_def", off_enables[i].name);
        emit_check_int(
            kbuf, (CGLIsEnabled(ctx, off_enables[i].pname, &v) == kCGLNoError && v == 0) ? 1 : 0,
            1);

        snprintf(kbuf, sizeof(kbuf), "ce_%s_en", off_enables[i].name);
        emit_check_int(kbuf,
                       (CGLEnable(ctx, off_enables[i].pname) == kCGLNoError &&
                        CGLIsEnabled(ctx, off_enables[i].pname, &v) == kCGLNoError && v == 1)
                           ? 1
                           : 0,
                       1);

        snprintf(kbuf, sizeof(kbuf), "ce_%s_dis", off_enables[i].name);
        emit_check_int(kbuf,
                       (CGLDisable(ctx, off_enables[i].pname) == kCGLNoError &&
                        CGLIsEnabled(ctx, off_enables[i].pname, &v) == kCGLNoError && v == 0)
                           ? 1
                           : 0,
                       1);
    }

    /* Default-on toggleable enables */
    const struct {
        const char *name;
        CGLContextEnable pname;
    } on_enables[] = {
        {"rasterization", kCGLCERasterization},
        {"dlist_opt", kCGLCEDisplayListOptimization},
    };
    for (size_t i = 0; i < sizeof(on_enables) / sizeof(on_enables[0]); i++) {
        char kbuf[64];
        GLint v = -1;
        snprintf(kbuf, sizeof(kbuf), "ce_%s_def", on_enables[i].name);
        emit_check_int(
            kbuf, (CGLIsEnabled(ctx, on_enables[i].pname, &v) == kCGLNoError && v == 1) ? 1 : 0, 1);

        snprintf(kbuf, sizeof(kbuf), "ce_%s_dis", on_enables[i].name);
        emit_check_int(kbuf,
                       (CGLDisable(ctx, on_enables[i].pname) == kCGLNoError &&
                        CGLIsEnabled(ctx, on_enables[i].pname, &v) == kCGLNoError && v == 0)
                           ? 1
                           : 0,
                       1);

        snprintf(kbuf, sizeof(kbuf), "ce_%s_en", on_enables[i].name);
        emit_check_int(kbuf,
                       (CGLEnable(ctx, on_enables[i].pname) == kCGLNoError &&
                        CGLIsEnabled(ctx, on_enables[i].pname, &v) == kCGLNoError && v == 1)
                           ? 1
                           : 0,
                       1);
    }

    /* 3. CGLSetVirtualScreen / CGLGetVirtualScreen */
    GLint scr = -99;
    emit_check_int("get_vscr_null_ctx", (long)CGLGetVirtualScreen(null_ctx, &scr),
                   (long)kCGLBadContext);
    emit_check_int("set_vscr_null_ctx", (long)CGLSetVirtualScreen(null_ctx, 0),
                   (long)kCGLBadContext);
    emit_check_int("get_vscr_init_err", (long)CGLGetVirtualScreen(ctx, &scr), (long)kCGLNoError);
    emit_check_int("get_vscr_init_val", (long)scr, 0);
    emit_check_int("set_vscr_0_err", (long)CGLSetVirtualScreen(ctx, 0), (long)kCGLNoError);
    scr = -99;
    emit_check_int("get_vscr_after0_err", (long)CGLGetVirtualScreen(ctx, &scr), (long)kCGLNoError);
    emit_check_int("get_vscr_after0_val", (long)scr, 0);
    emit_check_int("set_vscr_neg1_err", (long)CGLSetVirtualScreen(ctx, -1), (long)kCGLBadValue);
    emit_check_int("set_vscr_oob_err", (long)CGLSetVirtualScreen(ctx, nvirt), (long)kCGLBadValue);
    emit_check_int("set_vscr_999_err", (long)CGLSetVirtualScreen(ctx, 999), (long)kCGLBadValue);

    /* 4. Real GL 3.2/3.3 Core context calls: glTexStorage2D + glUniformMatrix3x2fv */
    emit_check_int("set_current_core", (long)CGLSetCurrentContext(ctx), (long)kCGLNoError);
    while (glGetError() != GL_NO_ERROR) {
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 16, 16);
    emit_check_int("gl_tex_storage_2d_err", (long)glGetError(), (long)GL_NO_ERROR);

    uint8_t pixels[16 * 16 * 4];
    memset(pixels, 0x7f, sizeof(pixels));
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 16, 16, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    emit_check_int("gl_tex_subimage_2d_err", (long)glGetError(), (long)GL_NO_ERROR);

    GLint tw = 0;
    GLint th = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &tw);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &th);
    emit_check_int("gl_tex_storage_2d_w", (long)tw, 16);
    emit_check_int("gl_tex_storage_2d_h", (long)th, 16);
    glDeleteTextures(1, &tex);

    const char *vs_src = "#version 330 core\n"
                         "uniform mat3x2 uMat3x2;\n"
                         "void main() {\n"
                         "    vec2 p = uMat3x2 * vec3(1.0, 2.0, 1.0);\n"
                         "    gl_Position = vec4(p, 0.0, 1.0);\n"
                         "}\n";
    const char *fs_src = "#version 330 core\n"
                         "out vec4 FragColor;\n"
                         "void main() { FragColor = vec4(1.0); }\n";
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vs_src, NULL);
    glCompileShader(vs);
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fs_src, NULL);
    glCompileShader(fs);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint link_ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &link_ok);
    emit_check_int("gl_mat3x2_link_ok", (long)link_ok, (long)GL_TRUE);

    glUseProgram(prog);
    GLint loc = glGetUniformLocation(prog, "uMat3x2");
    emit_check_int("gl_mat3x2_loc_valid", loc >= 0 ? 1 : 0, 1);
    const GLfloat mat_in[6] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f};
    glUniformMatrix3x2fv(loc, 1, GL_FALSE, mat_in);
    emit_check_int("gl_mat3x2_err", (long)glGetError(), (long)GL_NO_ERROR);

    GLfloat mat_out[6] = {0.0f};
    glGetUniformfv(prog, loc, mat_out);
    int mat_ok = 1;
    for (int i = 0; i < 6; i++) {
        if (fabsf(mat_out[i] - mat_in[i]) > 1e-4f)
            mat_ok = 0;
    }
    emit_check_int("gl_mat3x2_roundtrip", (long)mat_ok, 1);

    glDeleteProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(pf);

    /* 5. Real Legacy GL 2.1 context call: glTexEnvf */
    GLint nvirt_leg = 0;
    CGLPixelFormatObj pf_leg = choose_pf(kCGLOGLPVersion_Legacy, &nvirt_leg);
    emit_check_int("legacy_pf_nonnull", pf_leg != NULL ? 1 : 0, 1);
    if (pf_leg) {
        CGLContextObj ctx_leg = NULL;
        CGLError lerr = CGLCreateContext(pf_leg, NULL, &ctx_leg);
        emit_check_int("legacy_ctx_create_err", (long)lerr, (long)kCGLNoError);
        if (lerr == kCGLNoError && ctx_leg) {
            emit_check_int("set_current_legacy", (long)CGLSetCurrentContext(ctx_leg),
                           (long)kCGLNoError);
            while (glGetError() != GL_NO_ERROR) {
            }
            glTexEnvf(TEST_GL_TEXTURE_ENV, TEST_GL_TEXTURE_ENV_MODE, (GLfloat)TEST_GL_MODULATE);
            emit_check_int("gl_tex_envf_err", (long)glGetError(), (long)GL_NO_ERROR);
            CGLSetCurrentContext(NULL);
            CGLDestroyContext(ctx_leg);
        }
        CGLDestroyPixelFormat(pf_leg);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SUBLIME-OPENGL-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
