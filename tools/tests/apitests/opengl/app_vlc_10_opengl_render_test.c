/* SPDX-License-Identifier: MPL-2.0
 *
 * app_vlc_10_opengl_render_test.c -- Strictly macOS-clean OpenGL/CGL frame-rendering
 * differential parity test for APP-VLC-10:
 *   - Creates CGLContextObj (Core 3.2+ and Legacy 2.1 profiles)
 *   - Binds an FBO color attachment drawable and verifies completeness
 *   - Renders two distinct colored frames (red then green; blue then yellow)
 *   - Verifies glGetError() == GL_NO_ERROR, glReadPixels color accuracy,
 *     non-zero pixel diff between consecutive frames, and clean CGLFlushDrawable
 */

#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static void test_two_frame_render(const char *tag, CGLOpenGLProfile profile, const float c1[4],
                                  const float c2[4]) {
    char key[64];
    GLint nvirt = 0;
    CGLPixelFormatObj pf = choose_pf(profile, &nvirt);

    snprintf(key, sizeof(key), "%s_pf_nonnull", tag);
    emit_check_int(key, pf != NULL ? 1 : 0, 1);
    if (!pf)
        return;

    CGLContextObj ctx = NULL;
    CGLError err = CGLCreateContext(pf, NULL, &ctx);
    snprintf(key, sizeof(key), "%s_ctx_create_err", tag);
    emit_check_int(key, (long)err, (long)kCGLNoError);
    snprintf(key, sizeof(key), "%s_ctx_nonnull", tag);
    emit_check_int(key, ctx != NULL ? 1 : 0, 1);
    if (err != kCGLNoError || !ctx) {
        CGLDestroyPixelFormat(pf);
        return;
    }

    snprintf(key, sizeof(key), "%s_set_current_err", tag);
    emit_check_int(key, (long)CGLSetCurrentContext(ctx), (long)kCGLNoError);
    while (glGetError() != GL_NO_ERROR) {
    }

    const GLubyte *renderer = glGetString(GL_RENDERER);
    snprintf(key, sizeof(key), "%s_renderer_nonnull", tag);
    emit_check_int(key, (renderer != NULL && renderer[0] != '\0') ? 1 : 0, 1);

    const int W = 64;
    const int H = 64;
    GLuint fbo = 0;
    GLuint tex = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);

    GLenum fb_status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    snprintf(key, sizeof(key), "%s_fbo_complete", tag);
    emit_check_int(key, fb_status == GL_FRAMEBUFFER_COMPLETE ? 1 : 0, 1);

    glViewport(0, 0, W, H);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);

    uint8_t *frame1 = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1);
    uint8_t *frame2 = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1);

    /* Frame 1 */
    glClearColor(c1[0], c1[1], c1[2], c1[3]);
    glClear(GL_COLOR_BUFFER_BIT);
    CGLError f1_flush = CGLFlushDrawable(ctx);
    glFinish();
    GLenum f1_gl_err = glGetError();
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, frame1);
    GLenum f1_read_err = glGetError();

    snprintf(key, sizeof(key), "%s_f1_flush_err", tag);
    emit_check_int(key, (long)f1_flush, (long)kCGLNoError);
    snprintf(key, sizeof(key), "%s_f1_gl_err", tag);
    emit_check_int(key, (long)f1_gl_err, (long)GL_NO_ERROR);
    snprintf(key, sizeof(key), "%s_f1_read_err", tag);
    emit_check_int(key, (long)f1_read_err, (long)GL_NO_ERROR);

    /* Frame 2 */
    glClearColor(c2[0], c2[1], c2[2], c2[3]);
    glClear(GL_COLOR_BUFFER_BIT);
    CGLError f2_flush = CGLFlushDrawable(ctx);
    glFinish();
    GLenum f2_gl_err = glGetError();
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, frame2);
    GLenum f2_read_err = glGetError();

    snprintf(key, sizeof(key), "%s_f2_flush_err", tag);
    emit_check_int(key, (long)f2_flush, (long)kCGLNoError);
    snprintf(key, sizeof(key), "%s_f2_gl_err", tag);
    emit_check_int(key, (long)f2_gl_err, (long)GL_NO_ERROR);
    snprintf(key, sizeof(key), "%s_f2_read_err", tag);
    emit_check_int(key, (long)f2_read_err, (long)GL_NO_ERROR);

    /* Verify exact center pixel colors and non-zero full-frame pixel diff */
    size_t mid = ((size_t)(H / 2) * (size_t)W + (size_t)(W / 2)) * 4u;
    int f1_ok = (abs((int)frame1[mid + 0] - (int)(c1[0] * 255.0f)) <= 4 &&
                 abs((int)frame1[mid + 1] - (int)(c1[1] * 255.0f)) <= 4 &&
                 abs((int)frame1[mid + 2] - (int)(c1[2] * 255.0f)) <= 4 &&
                 abs((int)frame1[mid + 3] - (int)(c1[3] * 255.0f)) <= 4);
    int f2_ok = (abs((int)frame2[mid + 0] - (int)(c2[0] * 255.0f)) <= 4 &&
                 abs((int)frame2[mid + 1] - (int)(c2[1] * 255.0f)) <= 4 &&
                 abs((int)frame2[mid + 2] - (int)(c2[2] * 255.0f)) <= 4 &&
                 abs((int)frame2[mid + 3] - (int)(c2[3] * 255.0f)) <= 4);

    long diff_pixels = 0;
    for (int i = 0; i < W * H; i++) {
        size_t o = (size_t)i * 4u;
        if (frame1[o] != frame2[o] || frame1[o + 1] != frame2[o + 1] ||
            frame1[o + 2] != frame2[o + 2]) {
            diff_pixels++;
        }
    }

    snprintf(key, sizeof(key), "%s_f1_pixel_match", tag);
    emit_check_int(key, f1_ok ? 1 : 0, 1);
    snprintf(key, sizeof(key), "%s_f2_pixel_match", tag);
    emit_check_int(key, f2_ok ? 1 : 0, 1);
    snprintf(key, sizeof(key), "%s_frame_diff_all", tag);
    emit_check_int(key, diff_pixels == (long)(W * H) ? 1 : 0, 1);

    free(frame1);
    free(frame2);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteTextures(1, &tex);
    glDeleteFramebuffers(1, &fbo);

    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(pf);
}

int main(void) {
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    const float green[4] = {0.0f, 1.0f, 0.0f, 1.0f};
    const float blue[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    const float yellow[4] = {1.0f, 1.0f, 0.0f, 1.0f};

    test_two_frame_render("core32", kCGLOGLPVersion_3_2_Core, red, green);
    test_two_frame_render("legacy", kCGLOGLPVersion_Legacy, blue, yellow);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VLC-10-OPENGL-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
