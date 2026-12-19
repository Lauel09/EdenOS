/* SPDX-License-Identifier: MPL-2.0
 * 06-opengl-fbo: Unmodified stock-SDK OpenGL 3.3 Core Profile CGL FBO .app bundle.
 * Verifies GLSL 330 compile/link + depth-tested occlusion FBO render with exact
 * pixel CRC parity vs macOS host over Mesa 24.3.4.
 */
#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

static GLuint compile_shader(GLenum type, const char *src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) return 0;
    return sh;
}

int main(void) {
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
    if (CGLChoosePixelFormat(attrs, &pf, &npix) != kCGLNoError || !pf) {
        CGLPixelFormatAttribute sw[] = {
            kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
            kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFADepthSize, 24,
            kCGLPFAAllowOfflineRenderers, (CGLPixelFormatAttribute)0
        };
        if (CGLChoosePixelFormat(sw, &pf, &npix) != kCGLNoError || !pf) {
            CGLPixelFormatAttribute gen[] = {
                kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
                kCGLPFARendererID, (CGLPixelFormatAttribute)0x00020400,
                kCGLPFAColorSize, 24, kCGLPFAAlphaSize, 8, kCGLPFADepthSize, 24,
                (CGLPixelFormatAttribute)0
            };
            if (CGLChoosePixelFormat(gen, &pf, &npix) != kCGLNoError || !pf) return 1;
        }
    }

    CGLContextObj ctx = NULL;
    if (CGLCreateContext(pf, NULL, &ctx) != kCGLNoError || !ctx) {
        CGLDestroyPixelFormat(pf);
        return 1;
    }
    if (CGLSetCurrentContext(ctx) != kCGLNoError) return 1;

    const int W = 128, H = 128;
    GLuint fbo = 0, tex = 0, rb = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 1;

    const char *vs_src =
        "#version 330 core\n"
        "layout(location=0) in vec3 aPos;\n"
        "layout(location=1) in vec3 aCol;\n"
        "out vec3 vCol;\n"
        "void main() { gl_Position = vec4(aPos, 1.0); vCol = aCol; }\n";
    const char *fs_src =
        "#version 330 core\n"
        "in vec3 vCol;\n"
        "out vec4 FragColor;\n"
        "void main() { FragColor = vec4(vCol, 1.0); }\n";
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
    if (!vs || !fs) return 1;
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint link_ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &link_ok);
    if (!link_ok) return 1;

    const float verts[] = {
        /* Near green quad (z=-0.5) */
        -0.6f, -0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
         0.2f, -0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
         0.2f,  0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
        -0.6f, -0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
         0.2f,  0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
        -0.6f,  0.4f, -0.5f,  0.0f, 1.0f, 0.0f,
        /* Far red quad (z=+0.5) */
        -0.2f, -0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
         0.6f, -0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
         0.6f,  0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
        -0.2f, -0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
         0.6f,  0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
        -0.2f,  0.4f,  0.5f,  1.0f, 0.0f, 0.0f,
    };
    GLuint vao = 0, vbo = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(verts), verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * (GLsizei)sizeof(float), (const void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * (GLsizei)sizeof(float), (const void *)(3 * sizeof(float)));

    glViewport(0, 0, W, H);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(prog);
    glDrawArrays(GL_TRIANGLES, 0, 12);
    glFinish();

    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    uint8_t *px = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);

    const uint8_t *ov  = &px[(64 * W + 64) * 4];
    const uint8_t *far = &px[(64 * W + 90) * 4];
    const uint8_t *nr  = &px[(64 * W + 38) * 4];
    int depthOK = (ov[0] == 0 && ov[1] == 255 && ov[2] == 0 &&
                   far[0] == 255 && far[1] == 0 && far[2] == 0 &&
                   nr[0] == 0 && nr[1] == 255 && nr[2] == 0) ? 1 : 0;
    uint32_t crc = crc32_buf(px, (size_t)W * (size_t)H * 4u);

    free(px);
    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    glDeleteRenderbuffers(1, &rb);
    glDeleteTextures(1, &tex);
    glDeleteFramebuffers(1, &fbo);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(pf);

    printf("APP_RESULT 06-opengl-fbo depth=%d fbo_crc=0x%08x\n", depthOK, crc);
    fflush(stdout);
    return depthOK ? 0 : 1;
}
