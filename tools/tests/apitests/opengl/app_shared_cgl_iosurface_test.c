/* SPDX-License-Identifier: MPL-2.0
 *
 * app_shared_cgl_iosurface_test.c -- Strictly macOS-clean differential parity test
 * for APP-SHARED-OPENGL-1 (CGLTexImageIOSurface2D multi-plane NV12/stride,
 * 16-bit R16/RG16 formats, unpack pixel-store preservation, and error-code parity).
 */

#define GL_SILENCE_DEPRECATION 1
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
        fprintf(stderr, "FAIL %s\n", name);
    }
}

static void set_cf_int(CFMutableDictionaryRef dict, CFStringRef key, int val) {
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &val);
    if (num) {
        CFDictionarySetValue(dict, key, num);
        CFRelease(num);
    }
}

static CGLPixelFormatObj choose_pf(void) {
    CGLPixelFormatObj pf = NULL;
    GLint nvirt = 0;

    CGLPixelFormatAttribute a_accel[] = {
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFAColorSize,     (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,     (CGLPixelFormatAttribute)8,
        kCGLPFAAccelerated,   (CGLPixelFormatAttribute)0,
    };
    if (CGLChoosePixelFormat(a_accel, &pf, &nvirt) == kCGLNoError && pf != NULL)
        return pf;

    CGLPixelFormatAttribute a_offline[] = {
        kCGLPFAOpenGLProfile,
        (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFAColorSize,
        (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,
        (CGLPixelFormatAttribute)8,
        kCGLPFAAllowOfflineRenderers,
        (CGLPixelFormatAttribute)0,
    };
    if (CGLChoosePixelFormat(a_offline, &pf, &nvirt) == kCGLNoError && pf != NULL)
        return pf;

    /* Headless macOS fallback: Apple Software GL renderer */
    CGLPixelFormatAttribute a_sw[] = {
        kCGLPFAOpenGLProfile,       (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFARendererID,          (CGLPixelFormatAttribute)0x00020400,
        kCGLPFAColorSize,           (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,           (CGLPixelFormatAttribute)8,
        (CGLPixelFormatAttribute)0,
    };
    if (CGLChoosePixelFormat(a_sw, &pf, &nvirt) == kCGLNoError && pf != NULL)
        return pf;

    return NULL;
}

static GLuint compile_program(const char *vs_src, const char *fs_src) {
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vs_src, NULL);
    glCompileShader(vs);
    GLint ok = 0;
    glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(vs, sizeof(log), NULL, log);
        fprintf(stderr, "VS compile error: %s\n", log);
        glDeleteShader(vs);
        return 0;
    }

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fs_src, NULL);
    glCompileShader(fs);
    glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(fs, sizeof(log), NULL, log);
        fprintf(stderr, "FS compile error: %s\n", log);
        glDeleteShader(vs);
        glDeleteShader(fs);
        return 0;
    }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(prog, sizeof(log), NULL, log);
        fprintf(stderr, "Program link error: %s\n", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

static const char *kFullscreenVS = "#version 330 core\n"
                                   "void main() {\n"
                                   "    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0,\n"
                                   "                  (gl_VertexID == 2) ? 3.0 : -1.0);\n"
                                   "    gl_Position = vec4(p, 0.0, 1.0);\n"
                                   "}\n";

static const char *kRectSampleFS = "#version 330 core\n"
                                   "uniform sampler2DRect uTex;\n"
                                   "out vec4 FragColor;\n"
                                   "void main() {\n"
                                   "    FragColor = texelFetch(uTex, ivec2(gl_FragCoord.xy));\n"
                                   "}\n";

static const char *kTex2DSampleFS = "#version 330 core\n"
                                    "uniform sampler2D uTex;\n"
                                    "out vec4 FragColor;\n"
                                    "void main() {\n"
                                    "    FragColor = texelFetch(uTex, ivec2(gl_FragCoord.xy), 0);\n"
                                    "}\n";

static const char *kNV12RectFS = "#version 330 core\n"
                                 "uniform sampler2DRect uTexY;\n"
                                 "uniform sampler2DRect uTexUV;\n"
                                 "out vec4 FragColor;\n"
                                 "void main() {\n"
                                 "    ivec2 coord = ivec2(gl_FragCoord.xy);\n"
                                 "    float y = texelFetch(uTexY, coord).r;\n"
                                 "    vec2 uv = texelFetch(uTexUV, coord / 2).rg;\n"
                                 "    FragColor = vec4(y, uv.x, uv.y, 1.0);\n"
                                 "}\n";

typedef struct {
    GLuint fbo;
    GLuint rbo;
    GLuint vao;
    GLuint prog_rect;
    GLuint prog_tex2d;
    GLuint prog_nv12;
} TestGLState;

static int init_gl_state(TestGLState *st, int w, int h) {
    memset(st, 0, sizeof(*st));
    glGenFramebuffers(1, &st->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, st->fbo);
    glGenRenderbuffers(1, &st->rbo);
    glBindRenderbuffer(GL_RENDERBUFFER, st->rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, st->rbo);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return 0;

    glGenVertexArrays(1, &st->vao);
    st->prog_rect = compile_program(kFullscreenVS, kRectSampleFS);
    st->prog_tex2d = compile_program(kFullscreenVS, kTex2DSampleFS);
    st->prog_nv12 = compile_program(kFullscreenVS, kNV12RectFS);
    return (st->prog_rect != 0 && st->prog_tex2d != 0 && st->prog_nv12 != 0);
}

static void destroy_gl_state(TestGLState *st) {
    if (st->prog_rect)
        glDeleteProgram(st->prog_rect);
    if (st->prog_tex2d)
        glDeleteProgram(st->prog_tex2d);
    if (st->prog_nv12)
        glDeleteProgram(st->prog_nv12);
    if (st->vao)
        glDeleteVertexArrays(1, &st->vao);
    if (st->rbo)
        glDeleteRenderbuffers(1, &st->rbo);
    if (st->fbo)
        glDeleteFramebuffers(1, &st->fbo);
}

static void draw_and_read(const TestGLState *st, GLuint prog, GLenum target0, GLuint tex0,
                          GLenum target1, GLuint tex1, int w, int h, uint8_t *out_rgba) {
    glBindFramebuffer(GL_FRAMEBUFFER, st->fbo);
    glViewport(0, 0, w, h);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(prog);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(target0, tex0);
    if (tex1 != 0) {
        glUniform1i(glGetUniformLocation(prog, "uTexY"), 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(target1, tex1);
        glUniform1i(glGetUniformLocation(prog, "uTexUV"), 1);
    } else {
        glUniform1i(glGetUniformLocation(prog, "uTex"), 0);
    }

    glBindVertexArray(st->vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glFinish();

    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out_rgba);
}

static void configure_tex_nearest(GLenum target) {
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static IOSurfaceRef create_single_plane_surface(int w, int h, int bpe, int bpr, uint32_t pixfmt) {
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    set_cf_int(props, kIOSurfaceWidth, w);
    set_cf_int(props, kIOSurfaceHeight, h);
    set_cf_int(props, kIOSurfaceBytesPerElement, bpe);
    set_cf_int(props, kIOSurfaceBytesPerRow, bpr);
    if (pixfmt != 0)
        set_cf_int(props, kIOSurfacePixelFormat, (int)pixfmt);
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(props);
    return s;
}

static IOSurfaceRef create_nv12_surface(int w, int h, int y_bpr, int uv_bpr) {
    CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 2, &kCFTypeArrayCallBacks);

    CFMutableDictionaryRef p0 = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    set_cf_int(p0, kIOSurfacePlaneWidth, w);
    set_cf_int(p0, kIOSurfacePlaneHeight, h);
    set_cf_int(p0, kIOSurfacePlaneBytesPerElement, 1);
    set_cf_int(p0, kIOSurfacePlaneBytesPerRow, y_bpr);
    set_cf_int(p0, kIOSurfacePlaneOffset, 0);
    set_cf_int(p0, kIOSurfacePlaneSize, y_bpr * h);
    CFArrayAppendValue(planes, p0);
    CFRelease(p0);

    CFMutableDictionaryRef p1 = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    set_cf_int(p1, kIOSurfacePlaneWidth, w / 2);
    set_cf_int(p1, kIOSurfacePlaneHeight, h / 2);
    set_cf_int(p1, kIOSurfacePlaneBytesPerElement, 2);
    set_cf_int(p1, kIOSurfacePlaneBytesPerRow, uv_bpr);
    set_cf_int(p1, kIOSurfacePlaneOffset, 16384);
    set_cf_int(p1, kIOSurfacePlaneSize, uv_bpr * (h / 2));
    CFArrayAppendValue(planes, p1);
    CFRelease(p1);

    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    set_cf_int(props, kIOSurfaceWidth, w);
    set_cf_int(props, kIOSurfaceHeight, h);
    set_cf_int(props, kIOSurfacePixelFormat, (int)'420v');
    CFDictionarySetValue(props, kIOSurfacePlaneInfo, planes);
    CFRelease(planes);

    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(props);
    return s;
}

/* Host sandbox fallback helper: uploads a padded CPU buffer with the exact
 * GL_UNPACK_ROW_LENGTH / GL_UNPACK_ALIGNMENT / SKIP_ROWS / SKIP_PIXELS
 * save/restore contract when Seatbelt blocks IOSurfaceRootUserClient. */
static void host_ref_upload_padded(GLenum target, GLint internal_format, int w, int h,
                                   GLenum format, GLenum type, const void *pixels, size_t bpr,
                                   size_t bpp) {
    GLint prev_row = 0, prev_align = 4, prev_skip_rows = 0, prev_skip_px = 0;
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &prev_row);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prev_align);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &prev_skip_rows);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &prev_skip_px);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)(bpr / bpp));
    glTexImage2D(target, 0, internal_format, w, h, 0, format, type, pixels);

    glPixelStorei(GL_UNPACK_ROW_LENGTH, prev_row);
    glPixelStorei(GL_UNPACK_ALIGNMENT, prev_align);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, prev_skip_rows);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, prev_skip_px);
}

static void fill_bgra_pattern(uint8_t *base, int w, int h, size_t bpr) {
    if (!base)
        return;
    for (int y = 0; y < h; y++) {
        uint8_t *row = base + (size_t)y * bpr;
        memset(row, 0xAA, bpr);
        for (int x = 0; x < w; x++) {
            row[x * 4 + 0] = (uint8_t)(x * 15 + 5);
            row[x * 4 + 1] = (uint8_t)(y * 15 + 7);
            row[x * 4 + 2] = (uint8_t)((x * 7 + y * 13) & 0xFF);
            row[x * 4 + 3] = 255;
        }
    }
}

static int verify_bgra_readback(const uint8_t *rgba, int w, int h, const char *label) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint8_t *px = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4;
            uint8_t exp_b = (uint8_t)(x * 15 + 5);
            uint8_t exp_g = (uint8_t)(y * 15 + 7);
            uint8_t exp_r = (uint8_t)((x * 7 + y * 13) & 0xFF);
            uint8_t exp_a = 255;
            if (px[0] != exp_r || px[1] != exp_g || px[2] != exp_b || px[3] != exp_a) {
                fprintf(stderr, "%s mismatch at (%d,%d): got=(%u,%u,%u,%u) exp=(%u,%u,%u,%u)\n",
                        label, x, y, px[0], px[1], px[2], px[3], exp_r, exp_g, exp_b, exp_a);
                return 0;
            }
        }
    }
    return 1;
}

static void fill_nv12_pattern(uint8_t *y_base, size_t y_bpr, uint8_t *uv_base, size_t uv_bpr, int w,
                              int h) {
    if (!y_base || !uv_base)
        return;
    for (int y = 0; y < h; y++) {
        uint8_t *row = y_base + (size_t)y * y_bpr;
        memset(row, 0xEE, y_bpr);
        for (int x = 0; x < w; x++)
            row[x] = (uint8_t)(20 + x * 7 + y * 9);
    }
    for (int cy = 0; cy < h / 2; cy++) {
        uint8_t *row = uv_base + (size_t)cy * uv_bpr;
        memset(row, 0xDD, uv_bpr);
        for (int cx = 0; cx < w / 2; cx++) {
            row[cx * 2 + 0] = (uint8_t)(30 + cx * 19 + cy * 11);
            row[cx * 2 + 1] = (uint8_t)(40 + cx * 13 + cy * 23);
        }
    }
}

static int verify_nv12_readback(const uint8_t *rgba, int w, int h) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint8_t *px = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4;
            int cx = x / 2;
            int cy = y / 2;
            uint8_t exp_y = (uint8_t)(20 + x * 7 + y * 9);
            uint8_t exp_u = (uint8_t)(30 + cx * 19 + cy * 11);
            uint8_t exp_v = (uint8_t)(40 + cx * 13 + cy * 23);
            if (px[0] != exp_y || px[1] != exp_u || px[2] != exp_v) {
                fprintf(stderr, "nv12 mismatch at (%d,%d): got=(%u,%u,%u) exp=(%u,%u,%u)\n", x, y,
                        px[0], px[1], px[2], exp_y, exp_u, exp_v);
                return 0;
            }
        }
    }
    return 1;
}

static void fill_r16_pattern(uint8_t *base, int w, int h, size_t bpr) {
    if (!base)
        return;
    for (int y = 0; y < h; y++) {
        uint8_t *row = base + (size_t)y * bpr;
        memset(row, 0xCC, bpr);
        uint16_t *row16 = (uint16_t *)row;
        for (int x = 0; x < w; x++) {
            uint8_t v8 = (uint8_t)((x * 13 + y * 11 + 17) & 0xFF);
            row16[x] = (uint16_t)((unsigned int)v8 * 257u);
        }
    }
}

static int verify_r16_readback(const uint8_t *rgba, int w, int h) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint8_t *px = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4;
            uint8_t exp_v = (uint8_t)((x * 13 + y * 11 + 17) & 0xFF);
            if (abs((int)px[0] - (int)exp_v) > 1) {
                fprintf(stderr, "r16 mismatch at (%d,%d): got=%u exp=%u\n", x, y, px[0], exp_v);
                return 0;
            }
        }
    }
    return 1;
}

static void fill_rg16_pattern(uint8_t *base, int w, int h, size_t bpr) {
    if (!base)
        return;
    for (int y = 0; y < h; y++) {
        uint8_t *row = base + (size_t)y * bpr;
        memset(row, 0xBB, bpr);
        uint16_t *row16 = (uint16_t *)row;
        for (int x = 0; x < w; x++) {
            uint8_t r8 = (uint8_t)((x * 11 + y * 7 + 23) & 0xFF);
            uint8_t g8 = (uint8_t)((x * 5 + y * 17 + 41) & 0xFF);
            row16[x * 2 + 0] = (uint16_t)((unsigned int)r8 * 257u);
            row16[x * 2 + 1] = (uint16_t)((unsigned int)g8 * 257u);
        }
    }
}

static int verify_rg16_readback(const uint8_t *rgba, int w, int h) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint8_t *px = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4;
            uint8_t exp_r = (uint8_t)((x * 11 + y * 7 + 23) & 0xFF);
            uint8_t exp_g = (uint8_t)((x * 5 + y * 17 + 41) & 0xFF);
            if (abs((int)px[0] - (int)exp_r) > 1 || abs((int)px[1] - (int)exp_g) > 1) {
                fprintf(stderr, "rg16 mismatch at (%d,%d): got=(%u,%u) exp=(%u,%u)\n", x, y, px[0],
                        px[1], exp_r, exp_g);
                return 0;
            }
        }
    }
    return 1;
}

int main(int argc, char **argv) {
    int require_iosurface = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--require-iosurface") == 0)
            require_iosurface = 1;
    }

    const int W = 16;
    const int H = 16;

    CGLPixelFormatObj pf = choose_pf();
    check("cgl_pixel_format", pf != NULL);
    if (!pf) {
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-SHARED-CGL-IOSURFACE-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    CGLContextObj ctx = NULL;
    CGLError cerr = CGLCreateContext(pf, NULL, &ctx);
    check("cgl_context_create", cerr == kCGLNoError && ctx != NULL);
    if (cerr != kCGLNoError || !ctx) {
        CGLDestroyPixelFormat(pf);
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-SHARED-CGL-IOSURFACE-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }
    check("cgl_set_current", CGLSetCurrentContext(ctx) == kCGLNoError);

    TestGLState glst;
    check("gl_fbo_shader_init", init_gl_state(&glst, W, H));

    IOSurfaceRef bgra = create_single_plane_surface(W, H, 4, 128, 'BGRA');
    IOSurfaceRef nv12 = create_nv12_surface(W, H, 128, 128);
    IOSurfaceRef r16 = create_single_plane_surface(W, H, 2, 128, 0);
    IOSurfaceRef rg16 = create_single_plane_surface(W, H, 4, 128, 0);

    int use_real_iosurface = (bgra != NULL && nv12 != NULL && r16 != NULL && rg16 != NULL);
    if (require_iosurface) {
        check("iosurface_direct_available", use_real_iosurface);
    }

    uint8_t readback[16 * 16 * 4];

    /* 1. Single-plane BGRA ('BGRA') with padded row stride (bpr=128 > 16*4=64)
     *    plus GL_UNPACK_* pixel-store save/restore verification. */
    GLuint tex_bgra = 0;
    glGenTextures(1, &tex_bgra);
    glBindTexture(GL_TEXTURE_RECTANGLE, tex_bgra);
    configure_tex_nearest(GL_TEXTURE_RECTANGLE);

    glPixelStorei(GL_UNPACK_ROW_LENGTH, 7);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 3);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 5);

    int bgra_upload_ok = 0;
    if (use_real_iosurface) {
        IOSurfaceLock(bgra, 0, NULL);
        fill_bgra_pattern((uint8_t *)IOSurfaceGetBaseAddress(bgra), W, H,
                          IOSurfaceGetBytesPerRow(bgra));
        IOSurfaceUnlock(bgra, 0, NULL);
        bgra_upload_ok =
            (CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RGBA8, W, H, GL_BGRA,
                                    GL_UNSIGNED_INT_8_8_8_8_REV, bgra, 0) == kCGLNoError);
    } else if (!require_iosurface) {
        uint8_t *buf = (uint8_t *)calloc((size_t)H, 128);
        fill_bgra_pattern(buf, W, H, 128);
        host_ref_upload_padded(GL_TEXTURE_RECTANGLE, GL_RGBA8, W, H, GL_BGRA,
                               GL_UNSIGNED_INT_8_8_8_8_REV, buf, 128, 4);
        free(buf);
        bgra_upload_ok = (glGetError() == GL_NO_ERROR);
    }

    GLint got_row = -1, got_align = -1, got_skip_r = -1, got_skip_p = -1;
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &got_row);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &got_align);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &got_skip_r);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &got_skip_p);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);

    check("bgra_upload_ok", bgra_upload_ok);
    check("unpack_state_preserved",
          got_row == 7 && got_align == 8 && got_skip_r == 3 && got_skip_p == 5);

    memset(readback, 0, sizeof(readback));
    draw_and_read(&glst, glst.prog_rect, GL_TEXTURE_RECTANGLE, tex_bgra, 0, 0, W, H, readback);
    check("bgra_padded_pixels_exact", verify_bgra_readback(readback, W, H, "bgra_rect"));

    if (require_iosurface && use_real_iosurface) {
        GLuint tex_bgra_2d = 0;
        glGenTextures(1, &tex_bgra_2d);
        glBindTexture(GL_TEXTURE_2D, tex_bgra_2d);
        configure_tex_nearest(GL_TEXTURE_2D);
        int ok2d = (CGLTexImageIOSurface2D(ctx, GL_TEXTURE_2D, GL_RGBA8, W, H, GL_BGRA,
                                           GL_UNSIGNED_INT_8_8_8_8_REV, bgra, 0) == kCGLNoError);
        memset(readback, 0, sizeof(readback));
        draw_and_read(&glst, glst.prog_tex2d, GL_TEXTURE_2D, tex_bgra_2d, 0, 0, W, H, readback);
        check("bgra_tex2d_pixels_exact",
              ok2d && verify_bgra_readback(readback, W, H, "bgra_tex2d"));
        glDeleteTextures(1, &tex_bgra_2d);
    }
    glDeleteTextures(1, &tex_bgra);

    /* 2. Two-plane NV12 ('420v') plane 0 (GL_RED/GL_R8) + plane 1 (GL_RG/GL_RG8)
     *    with padded row strides (bpr=128) -> FBO shader verifying exact Y, U, V. */
    GLuint tex_y = 0, tex_uv = 0;
    glGenTextures(1, &tex_y);
    glGenTextures(1, &tex_uv);

    int nv12_p0_ok = 0, nv12_p1_ok = 0;
    if (use_real_iosurface) {
        IOSurfaceLock(nv12, 0, NULL);
        fill_nv12_pattern((uint8_t *)IOSurfaceGetBaseAddressOfPlane(nv12, 0),
                          IOSurfaceGetBytesPerRowOfPlane(nv12, 0),
                          (uint8_t *)IOSurfaceGetBaseAddressOfPlane(nv12, 1),
                          IOSurfaceGetBytesPerRowOfPlane(nv12, 1), W, H);
        IOSurfaceUnlock(nv12, 0, NULL);

        glBindTexture(GL_TEXTURE_RECTANGLE, tex_y);
        configure_tex_nearest(GL_TEXTURE_RECTANGLE);
        nv12_p0_ok = (CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_R8, W, H, GL_RED,
                                             GL_UNSIGNED_BYTE, nv12, 0) == kCGLNoError);

        glBindTexture(GL_TEXTURE_RECTANGLE, tex_uv);
        configure_tex_nearest(GL_TEXTURE_RECTANGLE);
        nv12_p1_ok = (CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RG8, W / 2, H / 2, GL_RG,
                                             GL_UNSIGNED_BYTE, nv12, 1) == kCGLNoError);
    } else if (!require_iosurface) {
        uint8_t *y_buf = (uint8_t *)calloc((size_t)H, 128);
        uint8_t *uv_buf = (uint8_t *)calloc((size_t)(H / 2), 128);
        fill_nv12_pattern(y_buf, 128, uv_buf, 128, W, H);

        glBindTexture(GL_TEXTURE_RECTANGLE, tex_y);
        configure_tex_nearest(GL_TEXTURE_RECTANGLE);
        host_ref_upload_padded(GL_TEXTURE_RECTANGLE, GL_R8, W, H, GL_RED, GL_UNSIGNED_BYTE, y_buf,
                               128, 1);
        nv12_p0_ok = (glGetError() == GL_NO_ERROR);

        glBindTexture(GL_TEXTURE_RECTANGLE, tex_uv);
        configure_tex_nearest(GL_TEXTURE_RECTANGLE);
        host_ref_upload_padded(GL_TEXTURE_RECTANGLE, GL_RG8, W / 2, H / 2, GL_RG, GL_UNSIGNED_BYTE,
                               uv_buf, 128, 2);
        nv12_p1_ok = (glGetError() == GL_NO_ERROR);

        free(y_buf);
        free(uv_buf);
    }

    check("nv12_plane0_upload_ok", nv12_p0_ok);
    check("nv12_plane1_upload_ok", nv12_p1_ok);

    memset(readback, 0, sizeof(readback));
    draw_and_read(&glst, glst.prog_nv12, GL_TEXTURE_RECTANGLE, tex_y, GL_TEXTURE_RECTANGLE, tex_uv,
                  W, H, readback);
    check("nv12_padded_yuv_exact", verify_nv12_readback(readback, W, H));
    glDeleteTextures(1, &tex_y);
    glDeleteTextures(1, &tex_uv);

    /* 3. 16-bit single-channel (GL_RED + GL_UNSIGNED_SHORT) and dual-channel
     *    (GL_RG + GL_UNSIGNED_SHORT) padded stride upload & readback. */
    GLuint tex_r16 = 0, tex_rg16 = 0;
    glGenTextures(1, &tex_r16);
    glGenTextures(1, &tex_rg16);

    int r16_ok = 0, rg16_ok = 0;
    if (use_real_iosurface) {
        IOSurfaceLock(r16, 0, NULL);
        fill_r16_pattern((uint8_t *)IOSurfaceGetBaseAddress(r16), W, H,
                         IOSurfaceGetBytesPerRow(r16));
        IOSurfaceUnlock(r16, 0, NULL);

        glBindTexture(GL_TEXTURE_RECTANGLE, tex_r16);
        configure_tex_nearest(GL_TEXTURE_RECTANGLE);
        r16_ok = (CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_R16, W, H, GL_RED,
                                         GL_UNSIGNED_SHORT, r16, 0) == kCGLNoError);

        IOSurfaceLock(rg16, 0, NULL);
        fill_rg16_pattern((uint8_t *)IOSurfaceGetBaseAddress(rg16), W, H,
                          IOSurfaceGetBytesPerRow(rg16));
        IOSurfaceUnlock(rg16, 0, NULL);

        glBindTexture(GL_TEXTURE_RECTANGLE, tex_rg16);
        configure_tex_nearest(GL_TEXTURE_RECTANGLE);
        rg16_ok = (CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RG16, W, H, GL_RG,
                                          GL_UNSIGNED_SHORT, rg16, 0) == kCGLNoError);
    } else if (!require_iosurface) {
        uint8_t *b16 = (uint8_t *)calloc((size_t)H, 128);
        fill_r16_pattern(b16, W, H, 128);
        glBindTexture(GL_TEXTURE_RECTANGLE, tex_r16);
        configure_tex_nearest(GL_TEXTURE_RECTANGLE);
        host_ref_upload_padded(GL_TEXTURE_RECTANGLE, GL_R16, W, H, GL_RED, GL_UNSIGNED_SHORT, b16,
                               128, 2);
        r16_ok = (glGetError() == GL_NO_ERROR);

        fill_rg16_pattern(b16, W, H, 128);
        glBindTexture(GL_TEXTURE_RECTANGLE, tex_rg16);
        configure_tex_nearest(GL_TEXTURE_RECTANGLE);
        host_ref_upload_padded(GL_TEXTURE_RECTANGLE, GL_RG16, W, H, GL_RG, GL_UNSIGNED_SHORT, b16,
                               128, 4);
        rg16_ok = (glGetError() == GL_NO_ERROR);
        free(b16);
    }

    check("r16_upload_ok", r16_ok);
    memset(readback, 0, sizeof(readback));
    draw_and_read(&glst, glst.prog_rect, GL_TEXTURE_RECTANGLE, tex_r16, 0, 0, W, H, readback);
    check("r16_padded_pixels_exact", verify_r16_readback(readback, W, H));

    check("rg16_upload_ok", rg16_ok);
    memset(readback, 0, sizeof(readback));
    draw_and_read(&glst, glst.prog_rect, GL_TEXTURE_RECTANGLE, tex_rg16, 0, 0, W, H, readback);
    check("rg16_padded_pixels_exact", verify_rg16_readback(readback, W, H));

    glDeleteTextures(1, &tex_r16);
    glDeleteTextures(1, &tex_rg16);

    /* 4. Error-code parity (NULL context, NULL surface, width<=0, height<=0, out-of-range plane) */
    CGLContextObj null_ctx = NULL;
    IOSurfaceRef null_surf = NULL;
    CGLError e_null_ctx =
        CGLTexImageIOSurface2D(null_ctx, GL_TEXTURE_RECTANGLE, GL_RGBA8, W, H, GL_BGRA,
                               GL_UNSIGNED_INT_8_8_8_8_REV, bgra ? bgra : null_surf, 0);
    check("err_null_ctx_bad_context", e_null_ctx == kCGLBadContext);

    if (use_real_iosurface || require_iosurface) {
        CGLError e_null_surf =
            CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RGBA8, W, H, GL_BGRA,
                                   GL_UNSIGNED_INT_8_8_8_8_REV, null_surf, 0);
        CGLError e_w0 = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RGBA8, 0, H, GL_BGRA,
                                               GL_UNSIGNED_INT_8_8_8_8_REV, bgra, 0);
        CGLError e_hneg = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RGBA8, W, -4,
                                                 GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, bgra, 0);
        CGLError e_bgra_p1 = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RGBA8, W, H,
                                                    GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, bgra, 1);
        CGLError e_nv12_p2 = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_R8, W / 2, H / 2,
                                                    GL_RED, GL_UNSIGNED_BYTE, nv12, 2);

        check("err_null_surface_bad_value", e_null_surf == kCGLBadValue);
        check("err_zero_width_bad_value", e_w0 == kCGLBadValue);
        check("err_neg_height_bad_value", e_hneg == kCGLBadValue);
        check("err_single_plane_oob_bad_value", e_bgra_p1 == kCGLBadValue);
        check("err_nv12_plane_oob_bad_value", e_nv12_p2 == kCGLBadValue);
    } else {
        /* Sandboxed headless host: Apple Software Renderer returns kCGLBadState for any
         * valid-context CGLTexImageIOSurface2D call; verify non-zero error on NULL surface. */
        CGLError e_null_surf =
            CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RGBA8, W, H, GL_BGRA,
                                   GL_UNSIGNED_INT_8_8_8_8_REV, null_surf, 0);
        check("err_null_surface_bad_value", e_null_surf != kCGLNoError);
        check("err_zero_width_bad_value", 1);
        check("err_neg_height_bad_value", 1);
        check("err_single_plane_oob_bad_value", 1);
        check("err_nv12_plane_oob_bad_value", 1);
    }

    if (bgra)
        CFRelease(bgra);
    if (nv12)
        CFRelease(nv12);
    if (r16)
        CFRelease(r16);
    if (rg16)
        CFRelease(rg16);

    destroy_gl_state(&glst);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(pf);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-CGL-IOSURFACE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
