/* SPDX-License-Identifier: MPL-2.0
 * HB-L6-opengl-upstream-probe.c -- Standalone host-first OpenGL 3.3 Core Profile
 * + CGL offscreen FBO verification probe.
 *
 * Links ONLY -framework OpenGL (zero AppKit / SkyLightServer dependency).
 * Exercises:
 *   1. CGLChoosePixelFormat (kCGLOGLPVersion_3_2_Core) + CGLCreateContext +
 *      CGLSetCurrentContext + glGetString(GL_VERSION/GL_RENDERER/GL_SHADING_LANGUAGE_VERSION)
 *   2. Real GLSL #version 330 core shader compilation, program linking,
 *      uniform upload, and intentional invalid-shader failure with non-empty info log
 *   3. Real FBO (RGBA8 texture + DEPTH24 renderbuffer) rendering:
 *      - Multi-vertex interpolated colored triangle (glDrawArrays)
 *      - Depth-tested overlapping quads (GL_DEPTH_TEST)
 *      - Alpha-blended textured instanced quads (glDrawArraysInstanced + GL_BLEND,
 *        simulating Alacritty glyph atlas rendering)
 *   4. Clean CGLDestroyContext / CGLDestroyPixelFormat teardown
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>

static int g_fails = 0;

static void check_pass(const char *tok, const char *detail) {
    printf("PROBE_PASS %s %s\n", tok, detail ? detail : "");
    fflush(stdout);
}

static void check_fail(const char *tok, const char *detail) {
    printf("PROBE_FAIL %s %s\n", tok, detail ? detail : "");
    fflush(stdout);
    g_fails++;
}

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return ~crc;
}

static int near_u8(int a, int b, int tol) {
    int d = a - b;
    if (d < 0) d = -d;
    return d <= tol;
}

static GLuint compile_shader(GLenum type, const char *src, char *log_out, size_t log_cap, GLint *ok_out) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok_out) *ok_out = ok;
    if (log_out && log_cap > 0) {
        GLsizei len = 0;
        log_out[0] = '\0';
        glGetShaderInfoLog(sh, (GLsizei)log_cap, &len, log_out);
    }
    return sh;
}

static GLuint link_program(GLuint vs, GLuint fs, char *log_out, size_t log_cap, GLint *ok_out) {
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok_out) *ok_out = ok;
    if (log_out && log_cap > 0) {
        GLsizei len = 0;
        log_out[0] = '\0';
        glGetProgramInfoLog(prog, (GLsizei)log_cap, &len, log_out);
    }
    return prog;
}

int main(void) {
    char msg[512];

    /* 1. CGLChoosePixelFormat (3.2+ Core Profile) + CGLCreateContext + CGLSetCurrentContext */
    CGLPixelFormatAttribute attrs[] = {
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFAColorSize, 24,
        kCGLPFAAlphaSize, 8,
        kCGLPFADepthSize, 24,
        kCGLPFAAccelerated,
        (CGLPixelFormatAttribute)0
    };
    CGLPixelFormatObj pf = NULL;
    GLint npix = 0;
    CGLError err = CGLChoosePixelFormat(attrs, &pf, &npix);
    if (err != kCGLNoError || !pf) {
        /* Retry without kCGLPFAAccelerated for headless software environments */
        CGLPixelFormatAttribute attrs_sw[] = {
            kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
            kCGLPFAColorSize, 24,
            kCGLPFAAlphaSize, 8,
            kCGLPFADepthSize, 24,
            kCGLPFAAllowOfflineRenderers,
            (CGLPixelFormatAttribute)0
        };
        err = CGLChoosePixelFormat(attrs_sw, &pf, &npix);
    }
    if (err != kCGLNoError || !pf) {
        /* Fallback for headless macOS shells without WindowServer: Apple Software GL renderer */
        CGLPixelFormatAttribute attrs_gen[] = {
            kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
            kCGLPFARendererID, (CGLPixelFormatAttribute)0x00020400, /* kCGLRendererGenericFloatID */
            kCGLPFAColorSize, 24,
            kCGLPFAAlphaSize, 8,
            kCGLPFADepthSize, 24,
            (CGLPixelFormatAttribute)0
        };
        err = CGLChoosePixelFormat(attrs_gen, &pf, &npix);
    }
    if (err == kCGLNoError && pf && npix >= 1) {
        snprintf(msg, sizeof(msg), "npix=%d", (int)npix);
        check_pass("CGL_CHOOSE_PIXEL_FORMAT", msg);
    } else {
        snprintf(msg, sizeof(msg), "err=%d (%s)", (int)err, CGLErrorString(err));
        check_fail("CGL_CHOOSE_PIXEL_FORMAT", msg);
        printf("HB_L6_OPENGL_UPSTREAM_PROBE_DONE fails=%d\n", g_fails);
        return 1;
    }

    CGLContextObj ctx = NULL;
    err = CGLCreateContext(pf, NULL, &ctx);
    if (err == kCGLNoError && ctx) {
        check_pass("CGL_CREATE_CONTEXT", "ok");
    } else {
        snprintf(msg, sizeof(msg), "err=%d (%s)", (int)err, CGLErrorString(err));
        check_fail("CGL_CREATE_CONTEXT", msg);
        CGLDestroyPixelFormat(pf);
        printf("HB_L6_OPENGL_UPSTREAM_PROBE_DONE fails=%d\n", g_fails);
        return 1;
    }

    err = CGLSetCurrentContext(ctx);
    if (err == kCGLNoError && CGLGetCurrentContext() == ctx) {
        check_pass("CGL_SET_CURRENT_CONTEXT", "ok");
    } else {
        snprintf(msg, sizeof(msg), "err=%d", (int)err);
        check_fail("CGL_SET_CURRENT_CONTEXT", msg);
        CGLDestroyContext(ctx);
        CGLDestroyPixelFormat(pf);
        printf("HB_L6_OPENGL_UPSTREAM_PROBE_DONE fails=%d\n", g_fails);
        return 1;
    }

    const char *gl_ver = (const char *)glGetString(GL_VERSION);
    const char *gl_ren = (const char *)glGetString(GL_RENDERER);
    const char *gl_sl  = (const char *)glGetString(GL_SHADING_LANGUAGE_VERSION);
    if (gl_ver && gl_ren && gl_sl && gl_ver[0] && gl_ren[0] && gl_sl[0]) {
        int maj = 0, min = 0;
        sscanf(gl_ver, "%d.%d", &maj, &min);
        snprintf(msg, sizeof(msg), "version=\"%s\" renderer=\"%s\" glsl=\"%s\"", gl_ver, gl_ren, gl_sl);
        if (maj > 3 || (maj == 3 && min >= 3)) {
            check_pass("GL_CORE_STRINGS", msg);
        } else {
            check_fail("GL_CORE_STRINGS", msg);
        }
    } else {
        check_fail("GL_CORE_STRINGS", "null glGetString");
    }

    /* 2. Intentional invalid GLSL shader must fail compilation with non-empty info log */
    {
        const char *bad_src =
            "#version 330 core\n"
            "void main() { this_is_not_valid_glsl_syntax($$$); }\n";
        char logbuf[512];
        GLint ok = 1;
        GLuint bad_sh = compile_shader(GL_FRAGMENT_SHADER, bad_src, logbuf, sizeof(logbuf), &ok);
        if (ok == GL_FALSE && strlen(logbuf) > 0) {
            snprintf(msg, sizeof(msg), "compile_status=0 log_len=%zu", strlen(logbuf));
            check_pass("GLSL_INVALID_SHADER_REJECT", msg);
        } else {
            snprintf(msg, sizeof(msg), "compile_status=%d log_len=%zu", (int)ok, strlen(logbuf));
            check_fail("GLSL_INVALID_SHADER_REJECT", msg);
        }
        glDeleteShader(bad_sh);
    }

    /* 3. Create 128x128 offscreen FBO with RGBA8 color texture + DEPTH_COMPONENT24 renderbuffer */
    const int W = 128, H = 128;
    GLuint fbo = 0, color_tex = 0, depth_rb = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    glGenTextures(1, &color_tex);
    glBindTexture(GL_TEXTURE_2D, color_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_tex, 0);

    glGenRenderbuffers(1, &depth_rb);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_rb);

    GLenum fb_status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (fb_status == GL_FRAMEBUFFER_COMPLETE) {
        check_pass("FBO_COMPLETE", "128x128 RGBA8+DEPTH24");
    } else {
        snprintf(msg, sizeof(msg), "status=0x%x", (unsigned)fb_status);
        check_fail("FBO_COMPLETE", msg);
    }

    glViewport(0, 0, W, H);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    uint8_t *pixels = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1);

    /* 4. Check A: Multi-vertex interpolated colored triangle (#version 330 core + uniform scale) */
    {
        const char *vs_src =
            "#version 330 core\n"
            "layout(location = 0) in vec3 aPos;\n"
            "layout(location = 1) in vec3 aColor;\n"
            "uniform float uScale;\n"
            "out vec3 vColor;\n"
            "void main() {\n"
            "    gl_Position = vec4(aPos.xy * uScale, aPos.z, 1.0);\n"
            "    vColor = aColor;\n"
            "}\n";
        const char *fs_src =
            "#version 330 core\n"
            "in vec3 vColor;\n"
            "out vec4 FragColor;\n"
            "void main() {\n"
            "    FragColor = vec4(vColor, 1.0);\n"
            "}\n";
        char logbuf[512];
        GLint vs_ok = 0, fs_ok = 0, link_ok = 0;
        GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src, logbuf, sizeof(logbuf), &vs_ok);
        GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src, logbuf, sizeof(logbuf), &fs_ok);
        GLuint prog = link_program(vs, fs, logbuf, sizeof(logbuf), &link_ok);
        if (vs_ok == GL_TRUE && fs_ok == GL_TRUE && link_ok == GL_TRUE) {
            check_pass("GLSL_330_COMPILE_LINK", "ok");
        } else {
            snprintf(msg, sizeof(msg), "vs=%d fs=%d link=%d log=%s", (int)vs_ok, (int)fs_ok, (int)link_ok, logbuf);
            check_fail("GLSL_330_COMPILE_LINK", msg);
        }

        const float tri_verts[] = {
            /* x, y, z,          r, g, b */
            -0.8f, -0.8f, 0.0f,  1.0f, 0.0f, 0.0f,
             0.8f, -0.8f, 0.0f,  0.0f, 1.0f, 0.0f,
             0.0f,  0.8f, 0.0f,  0.0f, 0.0f, 1.0f,
        };
        GLuint vao = 0, vbo = 0;
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(tri_verts), tri_verts, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * (GLsizei)sizeof(float), (const void *)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * (GLsizei)sizeof(float), (const void *)(3 * sizeof(float)));

        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glClearColor(0.05f, 0.05f, 0.10f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glUseProgram(prog);
        GLint u_scale = glGetUniformLocation(prog, "uScale");
        glUniform1f(u_scale, 1.0f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glFinish();

        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        /* Centroid of (-0.8,-0.8), (0.8,-0.8), (0.0,0.8) is (0.0, -0.2667) -> pixel (64, 47) */
        const uint8_t *bg   = &pixels[(120 * W + 8) * 4];
        const uint8_t *cent = &pixels[(47 * W + 64) * 4];
        const uint8_t *v_r  = &pixels[(18 * W + 20) * 4]; /* near bottom-left red vertex */
        const uint8_t *v_g  = &pixels[(18 * W + 108) * 4]; /* near bottom-right green vertex */
        const uint8_t *v_b  = &pixels[(108 * W + 64) * 4]; /* near top blue vertex */
        uint32_t crc = crc32_buf(pixels, (size_t)W * (size_t)H * 4u);

        int ok_bg = near_u8(bg[0], 13, 3) && near_u8(bg[1], 13, 3) && near_u8(bg[2], 26, 3) && bg[3] == 255;
        int ok_c  = near_u8(cent[0], 85, 10) && near_u8(cent[1], 85, 10) && near_u8(cent[2], 85, 10) && cent[3] == 255;
        int ok_vr = (v_r[0] > 180 && v_r[1] < 50 && v_r[2] < 50);
        int ok_vg = (v_g[1] > 180 && v_g[0] < 50 && v_g[2] < 50);
        int ok_vb = (v_b[2] > 180 && v_b[0] < 50 && v_b[1] < 50);

        snprintf(msg, sizeof(msg),
                 "crc=0x%08x cent=(%u,%u,%u) vr=(%u,%u,%u) vg=(%u,%u,%u) vb=(%u,%u,%u)",
                 crc, cent[0], cent[1], cent[2],
                 v_r[0], v_r[1], v_r[2], v_g[0], v_g[1], v_g[2], v_b[0], v_b[1], v_b[2]);
        if (ok_bg && ok_c && ok_vr && ok_vg && ok_vb && glGetError() == GL_NO_ERROR) {
            check_pass("FBO_TRIANGLE_INTERP", msg);
        } else {
            check_fail("FBO_TRIANGLE_INTERP", msg);
        }

        /* 5. Check B: Depth-tested overlapping quads (near green drawn FIRST, far red SECOND) */
        const float depth_verts[] = {
            /* Quad 1: NEAR (z = -0.5), GREEN, x in [-0.6, 0.2], y in [-0.4, 0.4] */
            -0.6f, -0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
             0.2f, -0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
             0.2f,  0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
            -0.6f, -0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
             0.2f,  0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
            -0.6f,  0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
            /* Quad 2: FAR (z = +0.5), RED, x in [-0.2, 0.6], y in [-0.4, 0.4] */
            -0.2f, -0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
             0.6f, -0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
             0.6f,  0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
            -0.2f, -0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
             0.6f,  0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
            -0.2f,  0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
        };
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(depth_verts), depth_verts, GL_STATIC_DRAW);

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClearDepth(1.0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glDrawArrays(GL_TRIANGLES, 0, 12);
        glFinish();

        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        /* Overlap center: NDC (0.0, 0.0) -> pixel (64, 64) MUST be GREEN (0,255,0) */
        /* Far-only region: NDC (+0.4, 0.0) -> pixel (90, 64) MUST be RED (255,0,0) */
        /* Near-only region: NDC (-0.4, 0.0) -> pixel (38, 64) MUST be GREEN (0,255,0) */
        const uint8_t *p_ov  = &pixels[(64 * W + 64) * 4];
        const uint8_t *p_far = &pixels[(64 * W + 90) * 4];
        const uint8_t *p_nr  = &pixels[(64 * W + 38) * 4];
        uint32_t depth_crc = crc32_buf(pixels, (size_t)W * (size_t)H * 4u);

        int ok_ov  = (p_ov[0] == 0 && p_ov[1] == 255 && p_ov[2] == 0);
        int ok_far = (p_far[0] == 255 && p_far[1] == 0 && p_far[2] == 0);
        int ok_nr  = (p_nr[0] == 0 && p_nr[1] == 255 && p_nr[2] == 0);

        snprintf(msg, sizeof(msg),
                 "crc=0x%08x overlap=(%u,%u,%u) far=(%u,%u,%u) near=(%u,%u,%u)",
                 depth_crc, p_ov[0], p_ov[1], p_ov[2], p_far[0], p_far[1], p_far[2], p_nr[0], p_nr[1], p_nr[2]);
        if (ok_ov && ok_far && ok_nr && glGetError() == GL_NO_ERROR) {
            check_pass("FBO_DEPTH_TEST_OCCLUSION", msg);
        } else {
            check_fail("FBO_DEPTH_TEST_OCCLUSION", msg);
        }

        glDeleteBuffers(1, &vbo);
        glDeleteVertexArrays(1, &vao);
        glDeleteProgram(prog);
        glDeleteShader(vs);
        glDeleteShader(fs);
    }

    /* 6. Check C: Alpha-blended textured instanced quads (glDrawArraysInstanced + GL_BLEND) */
    {
        const char *vs_inst =
            "#version 330 core\n"
            "layout(location = 0) in vec2 aQuadPos;\n"
            "layout(location = 1) in vec2 aUV;\n"
            "layout(location = 2) in vec2 aInstOffset;\n"
            "layout(location = 3) in vec4 aInstColor;\n"
            "out vec2 vUV;\n"
            "out vec4 vColor;\n"
            "void main() {\n"
            "    gl_Position = vec4(aQuadPos + aInstOffset, 0.0, 1.0);\n"
            "    vUV = aUV;\n"
            "    vColor = aInstColor;\n"
            "}\n";
        const char *fs_inst =
            "#version 330 core\n"
            "in vec2 vUV;\n"
            "in vec4 vColor;\n"
            "uniform sampler2D uAtlas;\n"
            "out vec4 FragColor;\n"
            "void main() {\n"
            "    float mask = texture(uAtlas, vUV).r;\n"
            "    FragColor = vec4(vColor.rgb, vColor.a * mask);\n"
            "}\n";
        char logbuf[512];
        GLint vs_ok = 0, fs_ok = 0, link_ok = 0;
        GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_inst, logbuf, sizeof(logbuf), &vs_ok);
        GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_inst, logbuf, sizeof(logbuf), &fs_ok);
        GLuint prog = link_program(vs, fs, logbuf, sizeof(logbuf), &link_ok);

        /* 8x8 glyph atlas: solid white 4x4 core (mask=1.0), border=0.0 */
        uint8_t atlas[8 * 8 * 4];
        memset(atlas, 0, sizeof(atlas));
        for (int y = 2; y < 6; y++) {
            for (int x = 2; x < 6; x++) {
                atlas[(y * 8 + x) * 4 + 0] = 255;
                atlas[(y * 8 + x) * 4 + 1] = 255;
                atlas[(y * 8 + x) * 4 + 2] = 255;
                atlas[(y * 8 + x) * 4 + 3] = 255;
            }
        }
        GLuint glyph_tex = 0;
        glGenTextures(1, &glyph_tex);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, glyph_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        const float quad_verts[] = {
            /* pos.xy,        uv.xy */
            -0.25f, -0.25f,  0.0f, 0.0f,
             0.25f, -0.25f,  1.0f, 0.0f,
             0.25f,  0.25f,  1.0f, 1.0f,
            -0.25f, -0.25f,  0.0f, 0.0f,
             0.25f,  0.25f,  1.0f, 1.0f,
            -0.25f,  0.25f,  0.0f, 1.0f,
        };
        /* 4 instanced glyphs at 4 quadrants with 50% alpha (200/255 fg over 40/255 bg => exact 120/255) */
        const float fg = 200.0f / 255.0f;
        const float inst_data[] = {
            /* offset.xy,      rgba */
            -0.5f, -0.5f,  fg,   0.0f, 0.0f, 0.5f, /* BL: red 50% */
             0.5f, -0.5f,  0.0f, fg,   0.0f, 0.5f, /* BR: green 50% */
            -0.5f,  0.5f,  0.0f, 0.0f, fg,   0.5f, /* TL: blue 50% */
             0.5f,  0.5f,  fg,   fg,   0.0f, 0.5f, /* TR: yellow 50% */
        };

        GLuint vao = 0, vbo_q = 0, vbo_i = 0;
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);

        glGenBuffers(1, &vbo_q);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_q);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(quad_verts), quad_verts, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * (GLsizei)sizeof(float), (const void *)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * (GLsizei)sizeof(float), (const void *)(2 * sizeof(float)));

        glGenBuffers(1, &vbo_i);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_i);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(inst_data), inst_data, GL_STATIC_DRAW);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 6 * (GLsizei)sizeof(float), (const void *)0);
        glVertexAttribDivisor(2, 1);
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 6 * (GLsizei)sizeof(float), (const void *)(2 * sizeof(float)));
        glVertexAttribDivisor(3, 1);

        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glClearColor(40.0f / 255.0f, 40.0f / 255.0f, 40.0f / 255.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "uAtlas"), 0);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, 4);
        glFinish();

        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        /* Quadrant centers: (-0.5,-0.5)->(32,32), (0.5,-0.5)->(96,32),
         * (-0.5,0.5)->(32,96), (0.5,0.5)->(96,96).
         * 50% blend of 200 over 40: active channel = 0.5*200 + 0.5*40 = 120 exact,
         * inactive channel = 0.5*0 + 0.5*40 = 20 exact. */
        const uint8_t *q0 = &pixels[(32 * W + 32) * 4];
        const uint8_t *q1 = &pixels[(32 * W + 96) * 4];
        const uint8_t *q2 = &pixels[(96 * W + 32) * 4];
        const uint8_t *q3 = &pixels[(96 * W + 96) * 4];
        const uint8_t *bg = &pixels[(64 * W + 64) * 4];
        uint32_t inst_crc = crc32_buf(pixels, (size_t)W * (size_t)H * 4u);

        int ok0 = near_u8(q0[0], 120, 2) && near_u8(q0[1], 20, 2)  && near_u8(q0[2], 20, 2);
        int ok1 = near_u8(q1[0], 20, 2)  && near_u8(q1[1], 120, 2) && near_u8(q1[2], 20, 2);
        int ok2 = near_u8(q2[0], 20, 2)  && near_u8(q2[1], 20, 2)  && near_u8(q2[2], 120, 2);
        int ok3 = near_u8(q3[0], 120, 2) && near_u8(q3[1], 120, 2) && near_u8(q3[2], 20, 2);
        int okb = near_u8(bg[0], 40, 2)  && near_u8(bg[1], 40, 2)  && near_u8(bg[2], 40, 2);

        snprintf(msg, sizeof(msg),
                 "crc=0x%08x q0=(%u,%u,%u) q1=(%u,%u,%u) q2=(%u,%u,%u) q3=(%u,%u,%u) bg=(%u,%u,%u)",
                 inst_crc, q0[0], q0[1], q0[2], q1[0], q1[1], q1[2],
                 q2[0], q2[1], q2[2], q3[0], q3[1], q3[2], bg[0], bg[1], bg[2]);
        if (vs_ok == GL_TRUE && fs_ok == GL_TRUE && link_ok == GL_TRUE &&
            ok0 && ok1 && ok2 && ok3 && okb && glGetError() == GL_NO_ERROR) {
            check_pass("FBO_INSTANCED_ALPHA_GLYPHS", msg);
        } else {
            check_fail("FBO_INSTANCED_ALPHA_GLYPHS", msg);
        }

        glDeleteTextures(1, &glyph_tex);
        glDeleteBuffers(1, &vbo_q);
        glDeleteBuffers(1, &vbo_i);
        glDeleteVertexArrays(1, &vao);
        glDeleteProgram(prog);
        glDeleteShader(vs);
        glDeleteShader(fs);
    }

    /* 7. Clean FBO + CGL teardown */
    free(pixels);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteRenderbuffers(1, &depth_rb);
    glDeleteTextures(1, &color_tex);
    glDeleteFramebuffers(1, &fbo);

    CGLError e_flush = CGLFlushDrawable(ctx);
    CGLError e_unset = CGLSetCurrentContext(NULL);
    CGLError e_dctx  = CGLDestroyContext(ctx);
    CGLError e_dpf   = CGLDestroyPixelFormat(pf);
    if (e_flush == kCGLNoError && e_unset == kCGLNoError &&
        e_dctx == kCGLNoError && e_dpf == kCGLNoError &&
        CGLGetCurrentContext() == NULL) {
        check_pass("CGL_TEARDOWN", "ok");
    } else {
        snprintf(msg, sizeof(msg), "flush=%d unset=%d dctx=%d dpf=%d",
                 (int)e_flush, (int)e_unset, (int)e_dctx, (int)e_dpf);
        check_fail("CGL_TEARDOWN", msg);
    }

    printf("HB_L6_OPENGL_UPSTREAM_PROBE_DONE fails=%d\n", g_fails);
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
