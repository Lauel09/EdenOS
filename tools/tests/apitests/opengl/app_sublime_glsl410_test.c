/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * app_sublime_glsl410_test.c -- Strictly macOS-clean OpenGL/CGL differential parity test
 * for APP-SUBLIME-GLSL410:
 *   - chooses the GL 4.1 Core pixel format attributes Sublime Text requests
 *   - verifies the context reports GL >= 4.1 and GLSL >= 4.10 like macOS
 *   - compiles and links a #version 410 Core program
 *   - renders a gradient quad with layout(location = 0), smooth varyings and
 *     uniform state into an FBO and reads back the center pixel
 *   - compiles and links a dual-source blending fragment shader (index = 1)
 */

#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdint.h>
#include <stdio.h>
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

static long parse_version(const char *s) {
    int major = 0;
    int minor = 0;
    if (!s || sscanf(s, "%d.%d", &major, &minor) != 2)
        return 0;
    return (long)major * 100 + minor;
}

static const char *kVertSrc = "#version 410\n"
                              "layout(location = 0) in vec2 a_position;\n"
                              "uniform vec2 viewport;\n"
                              "uniform vec2 position;\n"
                              "uniform vec2 size;\n"
                              "smooth out vec2 local_position;\n"
                              "void main() {\n"
                              "    local_position = a_position;\n"
                              "    vec2 p = position + a_position * size;\n"
                              "    gl_Position = vec4((p / viewport) * 2.0 - 1.0, 0.0, 1.0);\n"
                              "}\n";

static const char *kFragSrc =
    "#version 410\n"
    "uniform vec4 tint;\n"
    "smooth in vec2 local_position;\n"
    "layout(location = 0) out vec4 color;\n"
    "void main() {\n"
    "    color = vec4(tint.rgb * vec3(1.0, 1.0 - 0.5 * local_position.y, 1.0), tint.a);\n"
    "}\n";

/* Sublime Text's UI shader writes a second color output at index 1 for
 * dual-source blending; software drivers that lack it fail to link. */
static const char *kDualSourceFragSrc = "#version 410\n"
                                        "layout(location = 0) out vec4 color;\n"
                                        "layout(location = 0, index = 1) out vec4 frag_alpha;\n"
                                        "void main() {\n"
                                        "    color = vec4(1.0, 0.5, 0.25, 1.0);\n"
                                        "    frag_alpha = vec4(0.5);\n"
                                        "}\n";

static GLuint compile_shader(GLenum type, const char *src, const char *ok_key) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    emit_check_int(ok_key, ok ? 1 : 0, 1);
    if (!ok) {
        char log[512];
        GLsizei len = 0;
        memset(log, 0, sizeof(log));
        glGetShaderInfoLog(shader, (GLsizei)(sizeof(log) - 1), &len, log);
        fprintf(stderr, "shader compile log: %.*s\n", (int)len, log);
    }
    return shader;
}

static void emit_draw_fail(void) {
    emit_check_int("draw_r_ok", 0, 1);
    emit_check_int("draw_g_ok", 0, 1);
    emit_check_int("draw_b_ok", 0, 1);
    emit_check_int("draw_a_ok", 0, 1);
    emit_check_int("draw_gl_error_zero", 0, 1);
}

int main(void) {
    CGLPixelFormatAttribute attrs[] = {
        kCGLPFAColorSize,     (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,     (CGLPixelFormatAttribute)8,
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
        kCGLPFANoRecovery,    kCGLPFAAllowOfflineRenderers,
        kCGLPFABackingStore,  (CGLPixelFormatAttribute)0,
    };

    CGLPixelFormatObj pf = NULL;
    GLint nscreens = 0;
    CGLError err = CGLChoosePixelFormat(attrs, &pf, &nscreens);
    emit_check_int("choose_err", (long)err, (long)kCGLNoError);
    emit_check_int("pf_nonnull", pf != NULL ? 1 : 0, 1);
    emit_check_int("nscreens_ge1", nscreens >= 1 ? 1 : 0, 1);
    if (!pf) {
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-SUBLIME-GLSL410-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    GLint profile = -1;
    CGLError describe_err = CGLDescribePixelFormat(pf, 0, kCGLPFAOpenGLProfile, &profile);
    emit_check_int("describe_err", (long)describe_err, (long)kCGLNoError);
    emit_check_int("pf_profile", (long)profile, (long)kCGLOGLPVersion_GL4_Core);

    CGLContextObj ctx = NULL;
    err = CGLCreateContext(pf, NULL, &ctx);
    emit_check_int("ctx_create_err", (long)err, (long)kCGLNoError);
    emit_check_int("ctx_nonnull", ctx != NULL ? 1 : 0, 1);
    if (err != kCGLNoError || !ctx) {
        CGLDestroyPixelFormat(pf);
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-SUBLIME-GLSL410-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    emit_check_int("set_current_err", (long)CGLSetCurrentContext(ctx), (long)kCGLNoError);

    const char *gl_version = (const char *)glGetString(GL_VERSION);
    const char *glsl_version = (const char *)glGetString(GL_SHADING_LANGUAGE_VERSION);
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    printf("INFO GL_VERSION=%s\n", gl_version ? gl_version : "(null)");
    printf("INFO GLSL_VERSION=%s\n", glsl_version ? glsl_version : "(null)");
    printf("INFO RENDERER=%s\n", renderer ? renderer : "(null)");

    emit_check_int("renderer_nonempty", (renderer && renderer[0]) ? 1 : 0, 1);
    emit_check_int("gl_version_ge_4_1", parse_version(gl_version) >= 401 ? 1 : 0, 1);
    emit_check_int("glsl_version_ge_4_10", parse_version(glsl_version) >= 410 ? 1 : 0, 1);

    GLuint vs = compile_shader(GL_VERTEX_SHADER, kVertSrc, "compile_410_vert_ok");
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, kFragSrc, "compile_410_frag_ok");

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    emit_check_int("link_410_prog_ok", linked ? 1 : 0, 1);
    if (!linked) {
        char log[512];
        GLsizei len = 0;
        memset(log, 0, sizeof(log));
        glGetProgramInfoLog(prog, (GLsizei)(sizeof(log) - 1), &len, log);
        fprintf(stderr, "program link log: %.*s\n", (int)len, log);
    }

    if (!linked) {
        emit_draw_fail();
    } else {
        const int W = 32;
        const int H = 32;
        GLuint fbo = 0;
        GLuint tex = 0;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        emit_check_int("fbo_complete",
                       glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE ? 1 : 0,
                       1);

        const GLfloat quad[8] = {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
        GLuint vao = 0;
        GLuint vbo = 0;
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * (GLsizei)sizeof(GLfloat),
                              (const void *)0);

        glViewport(0, 0, W, H);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(prog);
        glUniform2f(glGetUniformLocation(prog, "viewport"), (GLfloat)W, (GLfloat)H);
        glUniform2f(glGetUniformLocation(prog, "position"), 0.0f, 0.0f);
        glUniform2f(glGetUniformLocation(prog, "size"), (GLfloat)W, (GLfloat)H);
        glUniform4f(glGetUniformLocation(prog, "tint"), 1.0f, 0.5f, 0.25f, 1.0f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        uint8_t px[4] = {0, 0, 0, 0};
        glReadPixels(W / 2, H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        printf("INFO CENTER_PIXEL=%u,%u,%u,%u\n", px[0], px[1], px[2], px[3]);
        /* Center: local_position=(0.5,0.5), tint=(1,0.5,0.25,1) -> RGBA (255,96,64,255). */
        emit_check_int("draw_r_ok", (px[0] >= 250) ? 1 : 0, 1);
        emit_check_int("draw_g_ok", (px[1] >= 88 && px[1] <= 104) ? 1 : 0, 1);
        emit_check_int("draw_b_ok", (px[2] >= 56 && px[2] <= 72) ? 1 : 0, 1);
        emit_check_int("draw_a_ok", (px[3] >= 250) ? 1 : 0, 1);
        emit_check_int("draw_gl_error_zero", glGetError() == GL_NO_ERROR ? 1 : 0, 1);
    }

    GLuint dual_fs =
        compile_shader(GL_FRAGMENT_SHADER, kDualSourceFragSrc, "compile_dual_source_frag_ok");
    GLuint dual_prog = glCreateProgram();
    glAttachShader(dual_prog, vs);
    glAttachShader(dual_prog, dual_fs);
    glLinkProgram(dual_prog);
    GLint dual_linked = 0;
    glGetProgramiv(dual_prog, GL_LINK_STATUS, &dual_linked);
    emit_check_int("link_dual_source_prog_ok", dual_linked ? 1 : 0, 1);
    if (!dual_linked) {
        char log[512];
        GLsizei len = 0;
        memset(log, 0, sizeof(log));
        glGetProgramInfoLog(dual_prog, (GLsizei)(sizeof(log) - 1), &len, log);
        fprintf(stderr, "dual-source link log: %.*s\n", (int)len, log);
    }
    glDeleteProgram(dual_prog);
    glDeleteShader(dual_fs);

    glDeleteProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(pf);
    printf("CHECKS=%d\nFAILS=%d\nHB-APP-SUBLIME-GLSL410-PROBE-DONE\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
