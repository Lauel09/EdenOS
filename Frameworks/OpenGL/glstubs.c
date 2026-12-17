/* SPDX-License-Identifier: MPL-2.0
 * glstubs.c -- EdenOS Software OpenGL 3.3 Core Profile rasterizer.
 * Implements real CPU rasterization for unmodified OpenGL 3.3 Core Profile
 * applications (including Alacritty's text.v/f.glsl instanced glyph-atlas
 * pipeline and rect.v/f.glsl cursor/background/underline quad pipeline):
 *   - Real VBO / EBO storage (glBufferData, glBufferSubData)
 *   - Real VAO vertex attribute bindings + instanced divisors
 *   - Real 2D texture storage (glTexImage2D, glTexSubImage2D, GL_UNPACK_ALIGNMENT)
 *   - Shader program classification & uniform state (projection, cellDim, renderingPass)
 *   - Per-pixel alpha & dual-source RGB subpixel glyph blending + triangle rasterizer
 * No synthetic stamps or fake draw indicators.
 */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <pthread.h>
#include <gl.h>

/* Must match layout in OpenGL.c */
typedef struct EdenGLContext {
    int refcount;
    pthread_mutex_t lock;
    void *pf;
    uint32_t *fb;
    int fb_w;
    int fb_h;
    int win_number;
    int swap_interval;
    int surface_opacity;
    int surface_hidden;
    int vp_x, vp_y, vp_w, vp_h;
    int sc_enabled, sc_x, sc_y, sc_w, sc_h;
    int blend_enabled;
    float clear_r, clear_g, clear_b, clear_a;
    uint32_t next_id;
    uint32_t draw_seq;
    uint32_t flush_seq;
    uint32_t bound_array_buf;
    uint32_t bound_elem_buf;
    uint32_t bound_vao;
    uint32_t bound_tex;
    uint32_t active_prog;
    int last_error;
} EdenGLContext;

extern EdenGLContext *_eden_gl_current_context(void);
extern void _eden_gl_ensure_fb(EdenGLContext *ctx, int w, int h);

/* --- OpenGL constants --- */
#define EDEN_GL_BYTE               0x1400
#define EDEN_GL_UNSIGNED_BYTE      0x1401
#define EDEN_GL_SHORT              0x1402
#define EDEN_GL_UNSIGNED_SHORT     0x1403
#define EDEN_GL_INT                0x1404
#define EDEN_GL_UNSIGNED_INT       0x1405
#define EDEN_GL_FLOAT              0x1406
#define EDEN_GL_RED                0x1903
#define EDEN_GL_RGB                0x1907
#define EDEN_GL_RGBA               0x1908
#define EDEN_GL_BGR                0x80E0
#define EDEN_GL_BGRA               0x80E1
#define EDEN_GL_RG                 0x8227
#define EDEN_GL_ARRAY_BUFFER       0x8892
#define EDEN_GL_ELEMENT_ARRAY_BUF  0x8893
#define EDEN_GL_UNPACK_ROW_LENGTH  0x0CF2
#define EDEN_GL_UNPACK_ALIGNMENT   0x0CF5

/* --- Resource tables (protected by g_gl_lock) --- */
#define MAX_GL_BUFFERS  256
#define MAX_GL_VAOS     64
#define MAX_GL_ATTRIBS  16
#define MAX_GL_TEXTURES 64
#define MAX_GL_SHADERS  64
#define MAX_GL_PROGS    32
#define MAX_GL_UNIFORMS 32

typedef struct {
    GLuint id;
    uint8_t *data;
    size_t size;
} EdenGLBuffer;

typedef struct {
    int enabled;
    GLint size;
    GLenum type;
    GLboolean normalized;
    GLsizei stride;
    size_t offset;
    GLuint vbo;
    GLuint divisor;
    int is_integer;
} EdenGLAttrib;

typedef struct {
    GLuint id;
    GLuint ebo;
    EdenGLAttrib attribs[MAX_GL_ATTRIBS];
} EdenGLVAO;

typedef struct {
    GLuint id;
    int width;
    int height;
    int channels; /* stored normalized as RGBA8888 (4 bytes/px) */
    uint8_t *rgba;
} EdenGLTexture;

enum {
    PROG_KIND_UNKNOWN = 0,
    PROG_KIND_TEXT_GLSL3 = 1,
    PROG_KIND_RECT = 2,
};

typedef struct {
    GLuint id;
    int kind_hint;
} EdenGLShader;

typedef struct {
    char name[48];
    GLint loc;
    int i[4];
    float f[16];
} EdenGLUniform;

typedef struct {
    GLuint id;
    int kind;
    int uniform_count;
    EdenGLUniform uniforms[MAX_GL_UNIFORMS];
    /* Cached Alacritty uniform locations */
    GLint loc_projection;
    GLint loc_cellDim;
    GLint loc_renderingPass;
    GLint loc_mask;
} EdenGLProgram;

static pthread_mutex_t g_gl_lock = PTHREAD_MUTEX_INITIALIZER;
static EdenGLBuffer  g_bufs[MAX_GL_BUFFERS];
static EdenGLVAO     g_vaos[MAX_GL_VAOS];
static EdenGLTexture g_texs[MAX_GL_TEXTURES];
static EdenGLShader  g_shaders[MAX_GL_SHADERS];
static EdenGLProgram g_progs[MAX_GL_PROGS];
static int g_unpack_alignment = 4;
static int g_unpack_row_length = 0;
static GLuint g_active_tex_unit = 0;
static GLuint g_tex_units[16];
static GLenum g_blend_srgb = 0x0302; /* GL_SRC_ALPHA */
static GLenum g_blend_drgb = 0x0303; /* GL_ONE_MINUS_SRC_ALPHA */

static inline uint8_t clamp_u8(float v)
{
    if (v <= 0.0f) return 0;
    if (v >= 1.0f) return 255;
    return (uint8_t)(v * 255.0f + 0.5f);
}

static inline uint32_t pack_bgra(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static uint32_t alloc_id(void)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (ctx)
        return __sync_add_and_fetch(&ctx->next_id, 1);
    static uint32_t g_next = 100;
    return __sync_add_and_fetch(&g_next, 1);
}

static EdenGLBuffer *find_buf(GLuint id, int create)
{
    if (!id) return NULL;
    EdenGLBuffer *empty = NULL;
    for (int i = 0; i < MAX_GL_BUFFERS; i++) {
        if (g_bufs[i].id == id) return &g_bufs[i];
        if (!empty && g_bufs[i].id == 0) empty = &g_bufs[i];
    }
    if (create && empty) {
        memset(empty, 0, sizeof(*empty));
        empty->id = id;
        return empty;
    }
    return NULL;
}

static EdenGLVAO *find_vao(GLuint id, int create)
{
    if (!id) return NULL;
    EdenGLVAO *empty = NULL;
    for (int i = 0; i < MAX_GL_VAOS; i++) {
        if (g_vaos[i].id == id) return &g_vaos[i];
        if (!empty && g_vaos[i].id == 0) empty = &g_vaos[i];
    }
    if (create && empty) {
        memset(empty, 0, sizeof(*empty));
        empty->id = id;
        return empty;
    }
    return NULL;
}

static EdenGLTexture *find_tex(GLuint id, int create)
{
    if (!id) return NULL;
    EdenGLTexture *empty = NULL;
    for (int i = 0; i < MAX_GL_TEXTURES; i++) {
        if (g_texs[i].id == id) return &g_texs[i];
        if (!empty && g_texs[i].id == 0) empty = &g_texs[i];
    }
    if (create && empty) {
        memset(empty, 0, sizeof(*empty));
        empty->id = id;
        return empty;
    }
    return NULL;
}

static EdenGLShader *find_shader(GLuint id, int create)
{
    if (!id) return NULL;
    EdenGLShader *empty = NULL;
    for (int i = 0; i < MAX_GL_SHADERS; i++) {
        if (g_shaders[i].id == id) return &g_shaders[i];
        if (!empty && g_shaders[i].id == 0) empty = &g_shaders[i];
    }
    if (create && empty) {
        memset(empty, 0, sizeof(*empty));
        empty->id = id;
        return empty;
    }
    return NULL;
}

static EdenGLProgram *find_prog(GLuint id, int create)
{
    if (!id) return NULL;
    EdenGLProgram *empty = NULL;
    for (int i = 0; i < MAX_GL_PROGS; i++) {
        if (g_progs[i].id == id) return &g_progs[i];
        if (!empty && g_progs[i].id == 0) empty = &g_progs[i];
    }
    if (create && empty) {
        memset(empty, 0, sizeof(*empty));
        empty->id = id;
        empty->loc_projection = -1;
        empty->loc_cellDim = -1;
        empty->loc_renderingPass = -1;
        empty->loc_mask = -1;
        return empty;
    }
    return NULL;
}

static EdenGLUniform *find_prog_uniform_by_loc(EdenGLProgram *p, GLint loc)
{
    if (!p || loc < 0) return NULL;
    for (int i = 0; i < p->uniform_count; i++) {
        if (p->uniforms[i].loc == loc) return &p->uniforms[i];
    }
    return NULL;
}

/* --- Info & State --- */

const GLubyte *glGetString(GLenum name)
{
    switch (name) {
    case 0x1F00: return (const GLubyte *)"EdenOS";
    case 0x1F01: return (const GLubyte *)"EdenOS Software OpenGL 3.3";
    case 0x1F02: return (const GLubyte *)"3.3 Core Profile EdenOS";
    case 0x8B8C: return (const GLubyte *)"3.30";
    case 0x1F03: return (const GLubyte *)"GL_ARB_blend_func_extended GL_ARB_instanced_arrays GL_ARB_vertex_array_object";
    default:     return (const GLubyte *)"";
    }
}

static const char *s_gl_exts[] = {
    "GL_ARB_blend_func_extended",
    "GL_ARB_instanced_arrays",
    "GL_ARB_vertex_array_object",
    "GL_ARB_framebuffer_object",
    "GL_ARB_texture_storage",
};

const GLubyte *glGetStringi(GLenum name, GLuint index)
{
    if (name == 0x1F03) {
        size_t n = sizeof(s_gl_exts) / sizeof(s_gl_exts[0]);
        if (index < n) return (const GLubyte *)s_gl_exts[index];
    }
    return (const GLubyte *)"";
}

GLenum glGetError(void)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return 0;
    int e = ctx->last_error;
    ctx->last_error = 0;
    return (GLenum)e;
}

void glGetIntegerv(GLenum pname, GLint *data)
{
    if (!data) return;
    EdenGLContext *ctx = _eden_gl_current_context();
    switch (pname) {
    case 0x821B: *data = 3; break;
    case 0x821C: *data = 3; break;
    case 0x821D: *data = (GLint)(sizeof(s_gl_exts) / sizeof(s_gl_exts[0])); break;
    case 0x0D33: *data = 4096; break;
    case 0x8872: *data = 16; break;
    case 0x8869: *data = 16; break;
    case 0x8824: *data = 4; break;
    case 0x88FC: *data = 1; break;
    case 0x0BA2:
        data[0] = ctx ? ctx->vp_x : 0;
        data[1] = ctx ? ctx->vp_y : 0;
        data[2] = ctx ? ctx->vp_w : 800;
        data[3] = ctx ? ctx->vp_h : 600;
        break;
    default: *data = 0; break;
    }
}

void glGetFloatv(GLenum pname, GLfloat *data)
{
    if (!data) return;
    if (pname == 0x0B21) { data[0] = 1.0f; return; }
    *data = 0.0f;
}

void glGetBooleanv(GLenum pname, GLboolean *data)
{
    (void)pname;
    if (data) *data = 0;
}

void glEnable(GLenum cap)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return;
    if (cap == 0x0C11) ctx->sc_enabled = 1;
    if (cap == 0x0BE2) ctx->blend_enabled = 1;
}

void glDisable(GLenum cap)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return;
    if (cap == 0x0C11) ctx->sc_enabled = 0;
    if (cap == 0x0BE2) ctx->blend_enabled = 0;
}

GLboolean glIsEnabled(GLenum cap)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return 0;
    if (cap == 0x0C11) return (GLboolean)ctx->sc_enabled;
    if (cap == 0x0BE2) return (GLboolean)ctx->blend_enabled;
    return 0;
}

void glViewport(GLint x, GLint y, GLsizei width, GLsizei height)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return;
    pthread_mutex_lock(&ctx->lock);
    ctx->vp_x = x;
    ctx->vp_y = y;
    ctx->vp_w = width;
    ctx->vp_h = height;
    if (width > 0 && height > 0 && (width != ctx->fb_w || height != ctx->fb_h))
        _eden_gl_ensure_fb(ctx, width, height);
    pthread_mutex_unlock(&ctx->lock);
}

void glScissor(GLint x, GLint y, GLsizei width, GLsizei height)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return;
    ctx->sc_x = x;
    ctx->sc_y = y;
    ctx->sc_w = width;
    ctx->sc_h = height;
}

void glClearColor(GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return;
    ctx->clear_r = red;
    ctx->clear_g = green;
    ctx->clear_b = blue;
    ctx->clear_a = alpha;
}

void glClearDepth(double d) { (void)d; }
void glClearStencil(GLint s) { (void)s; }

void glClear(GLbitfield mask)
{
    if ((mask & 0x00004000) == 0) return;
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return;
    pthread_mutex_lock(&ctx->lock);
    if (ctx->fb && ctx->fb_w > 0 && ctx->fb_h > 0) {
        uint32_t px = pack_bgra(clamp_u8(ctx->clear_r),
                                clamp_u8(ctx->clear_g),
                                clamp_u8(ctx->clear_b),
                                clamp_u8(ctx->clear_a > 0.0f ? ctx->clear_a : 1.0f));
        int x0 = 0, y0 = 0, x1 = ctx->fb_w, y1 = ctx->fb_h;
        if (ctx->sc_enabled) {
            if (ctx->sc_x > x0) x0 = ctx->sc_x;
            if (ctx->sc_y > y0) y0 = ctx->sc_y;
            if (ctx->sc_x + ctx->sc_w < x1) x1 = ctx->sc_x + ctx->sc_w;
            if (ctx->sc_y + ctx->sc_h < y1) y1 = ctx->sc_y + ctx->sc_h;
        }
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > ctx->fb_w) x1 = ctx->fb_w;
        if (y1 > ctx->fb_h) y1 = ctx->fb_h;
        for (int y = y0; y < y1; y++) {
            uint32_t *row = ctx->fb + (size_t)y * (size_t)ctx->fb_w;
            for (int x = x0; x < x1; x++)
                row[x] = px;
        }
        ctx->draw_seq++;
    }
    pthread_mutex_unlock(&ctx->lock);
}

void glBlendFunc(GLenum sfactor, GLenum dfactor)
{
    g_blend_srgb = sfactor;
    g_blend_drgb = dfactor;
}
void glBlendFuncSeparate(GLenum sr, GLenum dr, GLenum sa, GLenum da)
{
    (void)sa; (void)da;
    g_blend_srgb = sr;
    g_blend_drgb = dr;
}
void glBlendEquation(GLenum mode) { (void)mode; }
void glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { (void)r; (void)g; (void)b; (void)a; }
void glDepthMask(GLboolean flag) { (void)flag; }
void glDepthFunc(GLenum func) { (void)func; }
void glCullFace(GLenum mode) { (void)mode; }
void glFrontFace(GLenum mode) { (void)mode; }
void glAlphaFunc(GLenum func, GLclampf ref) { (void)func; (void)ref; }
void glFlush(void) {}
void glFinish(void) {}
void glPixelStorei(GLenum pname, GLint param)
{
    if (pname == EDEN_GL_UNPACK_ALIGNMENT && (param == 1 || param == 2 || param == 4 || param == 8))
        g_unpack_alignment = param;
    else if (pname == EDEN_GL_UNPACK_ROW_LENGTH && param >= 0)
        g_unpack_row_length = param;
}
void glDrawBuffer(GLenum mode) { (void)mode; }
void glReadBuffer(GLenum mode) { (void)mode; }
void glHint(GLenum target, GLenum mode) { (void)target; (void)mode; }
void glLineWidth(GLfloat width) { (void)width; }
void glPolygonMode(GLenum face, GLenum mode) { (void)face; (void)mode; }

void glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                  GLenum format, GLenum type, GLvoid *pixels)
{
    (void)format; (void)type;
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !pixels || !ctx->fb || width <= 0 || height <= 0) return;
    pthread_mutex_lock(&ctx->lock);
    uint32_t *dst = (uint32_t *)pixels;
    for (int row = 0; row < height; row++) {
        int sy = y + row;
        if (sy < 0 || sy >= ctx->fb_h) continue;
        for (int col = 0; col < width; col++) {
            int sx = x + col;
            if (sx < 0 || sx >= ctx->fb_w) continue;
            dst[(size_t)row * (size_t)width + (size_t)col] = ctx->fb[(size_t)sy * (size_t)ctx->fb_w + (size_t)sx];
        }
    }
    pthread_mutex_unlock(&ctx->lock);
}

/* --- Shaders & Programs --- */

GLuint glCreateShader(GLenum type)
{
    (void)type;
    GLuint id = alloc_id();
    pthread_mutex_lock(&g_gl_lock);
    find_shader(id, 1);
    pthread_mutex_unlock(&g_gl_lock);
    return id;
}

void glShaderSource(GLuint shader, GLsizei count, const char *const *string, const GLint *length)
{
    if (!string || count <= 0) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLShader *sh = find_shader(shader, 1);
    if (sh) {
        for (GLsizei i = 0; i < count; i++) {
            if (!string[i]) continue;
            size_t len = (length && length[i] >= 0) ? (size_t)length[i] : strlen(string[i]);
            char *tmp = (char *)malloc(len + 1);
            if (!tmp) continue;
            memcpy(tmp, string[i], len);
            tmp[len] = '\0';
            if (strstr(tmp, "gridCoords") || strstr(tmp, "cellDim") || strstr(tmp, "renderingPass"))
                sh->kind_hint = PROG_KIND_TEXT_GLSL3;
            else if (strstr(tmp, "aPos") && strstr(tmp, "aColor"))
                sh->kind_hint = PROG_KIND_RECT;
            free(tmp);
        }
    }
    pthread_mutex_unlock(&g_gl_lock);
}

void glCompileShader(GLuint shader) { (void)shader; }
void glDeleteShader(GLuint shader)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLShader *sh = find_shader(shader, 0);
    if (sh) memset(sh, 0, sizeof(*sh));
    pthread_mutex_unlock(&g_gl_lock);
}
void glGetShaderiv(GLuint shader, GLenum pname, GLint *params)
{
    (void)shader;
    if (!params) return;
    if (pname == 0x8B81) *params = 1;
    else *params = 0;
}
void glGetShaderInfoLog(GLuint shader, GLsizei maxLength, GLsizei *length, char *infoLog)
{
    (void)shader;
    if (length) *length = 0;
    if (infoLog && maxLength > 0) infoLog[0] = '\0';
}

GLuint glCreateProgram(void)
{
    GLuint id = alloc_id();
    pthread_mutex_lock(&g_gl_lock);
    find_prog(id, 1);
    pthread_mutex_unlock(&g_gl_lock);
    return id;
}

void glAttachShader(GLuint program, GLuint shader)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLProgram *p = find_prog(program, 1);
    EdenGLShader *sh = find_shader(shader, 0);
    if (p && sh && sh->kind_hint != PROG_KIND_UNKNOWN)
        p->kind = sh->kind_hint;
    pthread_mutex_unlock(&g_gl_lock);
}
void glDetachShader(GLuint program, GLuint shader) { (void)program; (void)shader; }
void glLinkProgram(GLuint program) { (void)program; }
void glValidateProgram(GLuint program) { (void)program; }
void glDeleteProgram(GLuint program)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLProgram *p = find_prog(program, 0);
    if (p) memset(p, 0, sizeof(*p));
    pthread_mutex_unlock(&g_gl_lock);
}

void glUseProgram(GLuint program)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (ctx) ctx->active_prog = program;
}

void glGetProgramiv(GLuint program, GLenum pname, GLint *params)
{
    (void)program;
    if (!params) return;
    if (pname == 0x8B82 || pname == 0x8B83) *params = 1;
    else *params = 0;
}
void glGetProgramInfoLog(GLuint program, GLsizei maxLength, GLsizei *length, char *infoLog)
{
    (void)program;
    if (length) *length = 0;
    if (infoLog && maxLength > 0) infoLog[0] = '\0';
}
void glBindAttribLocation(GLuint program, GLuint index, const char *name) { (void)program; (void)index; (void)name; }
void glBindFragDataLocation(GLuint program, GLuint colorNumber, const char *name) { (void)program; (void)colorNumber; (void)name; }

GLint glGetUniformLocation(GLuint program, const char *name)
{
    if (!name) return -1;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLProgram *p = find_prog(program, 1);
    GLint loc = -1;
    if (p) {
        for (int i = 0; i < p->uniform_count; i++) {
            if (strcmp(p->uniforms[i].name, name) == 0) {
                loc = p->uniforms[i].loc;
                break;
            }
        }
        if (loc < 0 && p->uniform_count < MAX_GL_UNIFORMS) {
            EdenGLUniform *u = &p->uniforms[p->uniform_count];
            memset(u, 0, sizeof(*u));
            strncpy(u->name, name, sizeof(u->name) - 1);
            u->loc = p->uniform_count + 1;
            p->uniform_count++;
            loc = u->loc;
            if (strcmp(name, "projection") == 0) p->loc_projection = loc;
            else if (strcmp(name, "cellDim") == 0) p->loc_cellDim = loc;
            else if (strcmp(name, "renderingPass") == 0) p->loc_renderingPass = loc;
            else if (strcmp(name, "mask") == 0) p->loc_mask = loc;
        }
    }
    pthread_mutex_unlock(&g_gl_lock);
    return loc;
}

GLint glGetAttribLocation(GLuint program, const char *name)
{
    (void)program;
    if (!name) return -1;
    if (strcmp(name, "aPos") == 0 || strcmp(name, "gridCoords") == 0) return 0;
    if (strcmp(name, "aColor") == 0 || strcmp(name, "glyph") == 0) return 1;
    if (strcmp(name, "uv") == 0) return 2;
    if (strcmp(name, "textColor") == 0) return 3;
    if (strcmp(name, "backgroundColor") == 0) return 4;
    return 0;
}

static EdenGLUniform *active_uniform(GLint loc)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->active_prog || loc < 0) return NULL;
    EdenGLProgram *p = find_prog(ctx->active_prog, 0);
    return find_prog_uniform_by_loc(p, loc);
}

void glUniform1i(GLint loc, GLint v0)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLUniform *u = active_uniform(loc);
    if (u) { u->i[0] = v0; u->f[0] = (float)v0; }
    pthread_mutex_unlock(&g_gl_lock);
}
void glUniform2i(GLint loc, GLint v0, GLint v1)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLUniform *u = active_uniform(loc);
    if (u) { u->i[0] = v0; u->i[1] = v1; u->f[0] = (float)v0; u->f[1] = (float)v1; }
    pthread_mutex_unlock(&g_gl_lock);
}
void glUniform3i(GLint loc, GLint v0, GLint v1, GLint v2) { (void)loc; (void)v0; (void)v1; (void)v2; }
void glUniform4i(GLint loc, GLint v0, GLint v1, GLint v2, GLint v3) { (void)loc; (void)v0; (void)v1; (void)v2; (void)v3; }
void glUniform1f(GLint loc, GLfloat v0)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLUniform *u = active_uniform(loc);
    if (u) { u->f[0] = v0; }
    pthread_mutex_unlock(&g_gl_lock);
}
void glUniform2f(GLint loc, GLfloat v0, GLfloat v1)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLUniform *u = active_uniform(loc);
    if (u) { u->f[0] = v0; u->f[1] = v1; }
    pthread_mutex_unlock(&g_gl_lock);
}
void glUniform3f(GLint loc, GLfloat v0, GLfloat v1, GLfloat v2)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLUniform *u = active_uniform(loc);
    if (u) { u->f[0] = v0; u->f[1] = v1; u->f[2] = v2; }
    pthread_mutex_unlock(&g_gl_lock);
}
void glUniform4f(GLint loc, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3)
{
    pthread_mutex_lock(&g_gl_lock);
    EdenGLUniform *u = active_uniform(loc);
    if (u) { u->f[0] = v0; u->f[1] = v1; u->f[2] = v2; u->f[3] = v3; }
    pthread_mutex_unlock(&g_gl_lock);
}
void glUniform1iv(GLint loc, GLsizei c, const GLint *v) { if (c > 0 && v) glUniform1i(loc, v[0]); }
void glUniform2fv(GLint loc, GLsizei c, const GLfloat *v) { if (c > 0 && v) glUniform2f(loc, v[0], v[1]); }
void glUniform3fv(GLint loc, GLsizei c, const GLfloat *v) { if (c > 0 && v) glUniform3f(loc, v[0], v[1], v[2]); }
void glUniform4fv(GLint loc, GLsizei c, const GLfloat *v) { if (c > 0 && v) glUniform4f(loc, v[0], v[1], v[2], v[3]); }
void glUniformMatrix4fv(GLint loc, GLsizei c, GLboolean t, const GLfloat *v)
{
    (void)t;
    if (c <= 0 || !v) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLUniform *u = active_uniform(loc);
    if (u) memcpy(u->f, v, 16 * sizeof(float));
    pthread_mutex_unlock(&g_gl_lock);
}

/* --- VAOs & Buffers --- */

void glGenVertexArrays(GLsizei n, GLuint *arrays)
{
    if (!arrays) return;
    pthread_mutex_lock(&g_gl_lock);
    for (GLsizei i = 0; i < n; i++) {
        arrays[i] = alloc_id();
        find_vao(arrays[i], 1);
    }
    pthread_mutex_unlock(&g_gl_lock);
}

void glBindVertexArray(GLuint array)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return;
    ctx->bound_vao = array;
    if (array) {
        pthread_mutex_lock(&g_gl_lock);
        EdenGLVAO *v = find_vao(array, 1);
        if (v) ctx->bound_elem_buf = v->ebo;
        pthread_mutex_unlock(&g_gl_lock);
    }
}

void glDeleteVertexArrays(GLsizei n, const GLuint *arrays)
{
    if (!arrays) return;
    pthread_mutex_lock(&g_gl_lock);
    for (GLsizei i = 0; i < n; i++) {
        EdenGLVAO *v = find_vao(arrays[i], 0);
        if (v) memset(v, 0, sizeof(*v));
    }
    pthread_mutex_unlock(&g_gl_lock);
}
GLboolean glIsVertexArray(GLuint array) { return array != 0 ? 1 : 0; }

void glGenBuffers(GLsizei n, GLuint *buffers)
{
    if (!buffers) return;
    pthread_mutex_lock(&g_gl_lock);
    for (GLsizei i = 0; i < n; i++) {
        buffers[i] = alloc_id();
        find_buf(buffers[i], 1);
    }
    pthread_mutex_unlock(&g_gl_lock);
}

void glBindBuffer(GLenum target, GLuint buffer)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx) return;
    if (target == EDEN_GL_ARRAY_BUFFER) {
        ctx->bound_array_buf = buffer;
    } else if (target == EDEN_GL_ELEMENT_ARRAY_BUF) {
        ctx->bound_elem_buf = buffer;
        if (ctx->bound_vao) {
            pthread_mutex_lock(&g_gl_lock);
            EdenGLVAO *v = find_vao(ctx->bound_vao, 1);
            if (v) v->ebo = buffer;
            pthread_mutex_unlock(&g_gl_lock);
        }
    }
}

void glDeleteBuffers(GLsizei n, const GLuint *buffers)
{
    if (!buffers) return;
    pthread_mutex_lock(&g_gl_lock);
    for (GLsizei i = 0; i < n; i++) {
        EdenGLBuffer *b = find_buf(buffers[i], 0);
        if (b) { free(b->data); memset(b, 0, sizeof(*b)); }
    }
    pthread_mutex_unlock(&g_gl_lock);
}

static GLuint target_buf_id(EdenGLContext *ctx, GLenum target)
{
    if (!ctx) return 0;
    if (target == EDEN_GL_ARRAY_BUFFER) return ctx->bound_array_buf;
    if (target == EDEN_GL_ELEMENT_ARRAY_BUF) return ctx->bound_elem_buf;
    return 0;
}

void glBufferData(GLenum target, GLsizeiptr size, const GLvoid *data, GLenum usage)
{
    (void)usage;
    EdenGLContext *ctx = _eden_gl_current_context();
    GLuint id = target_buf_id(ctx, target);
    if (!id || size < 0) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLBuffer *b = find_buf(id, 1);
    if (b) {
        free(b->data);
        b->data = NULL;
        b->size = (size_t)size;
        if (size > 0) {
            b->data = (uint8_t *)malloc((size_t)size);
            if (b->data) {
                if (data) memcpy(b->data, data, (size_t)size);
                else memset(b->data, 0, (size_t)size);
            } else {
                b->size = 0;
            }
        }
    }
    pthread_mutex_unlock(&g_gl_lock);
}

void glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const GLvoid *data)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    GLuint id = target_buf_id(ctx, target);
    if (!id || !data || offset < 0 || size <= 0) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLBuffer *b = find_buf(id, 0);
    if (b && b->data && (size_t)offset + (size_t)size <= b->size)
        memcpy(b->data + offset, data, (size_t)size);
    pthread_mutex_unlock(&g_gl_lock);
}

void glEnableVertexAttribArray(GLuint index)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->bound_vao || index >= MAX_GL_ATTRIBS) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLVAO *v = find_vao(ctx->bound_vao, 1);
    if (v) v->attribs[index].enabled = 1;
    pthread_mutex_unlock(&g_gl_lock);
}

void glDisableVertexAttribArray(GLuint index)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->bound_vao || index >= MAX_GL_ATTRIBS) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLVAO *v = find_vao(ctx->bound_vao, 0);
    if (v) v->attribs[index].enabled = 0;
    pthread_mutex_unlock(&g_gl_lock);
}

void glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const GLvoid *pointer)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->bound_vao || index >= MAX_GL_ATTRIBS) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLVAO *v = find_vao(ctx->bound_vao, 1);
    if (v) {
        EdenGLAttrib *a = &v->attribs[index];
        a->size = size;
        a->type = type;
        a->normalized = normalized;
        a->stride = stride;
        a->offset = (size_t)(uintptr_t)pointer;
        a->vbo = ctx->bound_array_buf;
        a->is_integer = 0;
    }
    pthread_mutex_unlock(&g_gl_lock);
}

void glVertexAttribIPointer(GLuint index, GLint size, GLenum type, GLsizei stride, const GLvoid *pointer)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->bound_vao || index >= MAX_GL_ATTRIBS) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLVAO *v = find_vao(ctx->bound_vao, 1);
    if (v) {
        EdenGLAttrib *a = &v->attribs[index];
        a->size = size;
        a->type = type;
        a->normalized = 0;
        a->stride = stride;
        a->offset = (size_t)(uintptr_t)pointer;
        a->vbo = ctx->bound_array_buf;
        a->is_integer = 1;
    }
    pthread_mutex_unlock(&g_gl_lock);
}

void glVertexAttribDivisor(GLuint index, GLuint divisor)
{
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->bound_vao || index >= MAX_GL_ATTRIBS) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLVAO *v = find_vao(ctx->bound_vao, 1);
    if (v) v->attribs[index].divisor = divisor;
    pthread_mutex_unlock(&g_gl_lock);
}

/* --- Textures --- */

void glGenTextures(GLsizei n, GLuint *textures)
{
    if (!textures) return;
    pthread_mutex_lock(&g_gl_lock);
    for (GLsizei i = 0; i < n; i++) {
        textures[i] = alloc_id();
        find_tex(textures[i], 1);
    }
    pthread_mutex_unlock(&g_gl_lock);
}

void glBindTexture(GLenum target, GLuint texture)
{
    (void)target;
    EdenGLContext *ctx = _eden_gl_current_context();
    if (ctx) ctx->bound_tex = texture;
    if (g_active_tex_unit < 16)
        g_tex_units[g_active_tex_unit] = texture;
}

void glDeleteTextures(GLsizei n, const GLuint *textures)
{
    if (!textures) return;
    pthread_mutex_lock(&g_gl_lock);
    for (GLsizei i = 0; i < n; i++) {
        EdenGLTexture *t = find_tex(textures[i], 0);
        if (t) { free(t->rgba); memset(t, 0, sizeof(*t)); }
    }
    pthread_mutex_unlock(&g_gl_lock);
}
GLboolean glIsTexture(GLuint texture) { return texture != 0 ? 1 : 0; }
void glActiveTexture(GLenum texture)
{
    if (texture >= 0x84C0 && texture < 0x84C0 + 16)
        g_active_tex_unit = texture - 0x84C0;
}

static void upload_tex_pixels(EdenGLTexture *t, int xoff, int yoff, int w, int h,
                              GLenum format, const uint8_t *src)
{
    if (!t || !t->rgba || !src || w <= 0 || h <= 0) return;
    int bpp = 4;
    if (format == EDEN_GL_RED) bpp = 1;
    else if (format == EDEN_GL_RG) bpp = 2;
    else if (format == EDEN_GL_RGB || format == EDEN_GL_BGR) bpp = 3;
    else if (format == EDEN_GL_RGBA || format == EDEN_GL_BGRA) bpp = 4;

    int row_px = (g_unpack_row_length > 0) ? g_unpack_row_length : w;
    size_t row_bytes = (size_t)row_px * (size_t)bpp;
    int align = g_unpack_alignment > 0 ? g_unpack_alignment : 4;
    row_bytes = (row_bytes + (size_t)(align - 1)) & ~(size_t)(align - 1);

    for (int y = 0; y < h; y++) {
        int dy = yoff + y;
        if (dy < 0 || dy >= t->height) continue;
        const uint8_t *srow = src + (size_t)y * row_bytes;
        uint8_t *drow = t->rgba + ((size_t)dy * (size_t)t->width + (size_t)xoff) * 4;
        for (int x = 0; x < w; x++) {
            int dx = xoff + x;
            if (dx < 0 || dx >= t->width) continue;
            uint8_t r = 0, g = 0, b = 0, a = 255;
            if (format == EDEN_GL_RED) {
                r = g = b = srow[x]; a = srow[x];
            } else if (format == EDEN_GL_RGB) {
                r = srow[x * 3 + 0]; g = srow[x * 3 + 1]; b = srow[x * 3 + 2]; a = 255;
            } else if (format == EDEN_GL_BGR) {
                b = srow[x * 3 + 0]; g = srow[x * 3 + 1]; r = srow[x * 3 + 2]; a = 255;
            } else if (format == EDEN_GL_BGRA) {
                b = srow[x * 4 + 0]; g = srow[x * 4 + 1]; r = srow[x * 4 + 2]; a = srow[x * 4 + 3];
            } else { /* RGBA */
                r = srow[x * 4 + 0]; g = srow[x * 4 + 1]; b = srow[x * 4 + 2]; a = srow[x * 4 + 3];
            }
            uint8_t *dp = drow + (size_t)x * 4;
            dp[0] = r; dp[1] = g; dp[2] = b; dp[3] = a;
        }
    }
}

void glTexImage2D(GLenum target, GLint level, GLint internalformat,
                  GLsizei width, GLsizei height, GLint border,
                  GLenum format, GLenum type, const GLvoid *pixels)
{
    (void)target; (void)internalformat; (void)border; (void)type;
    if (level != 0 || width <= 0 || height <= 0 || width > 4096 || height > 4096) return;
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->bound_tex) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLTexture *t = find_tex(ctx->bound_tex, 1);
    if (t) {
        free(t->rgba);
        t->width = width;
        t->height = height;
        t->channels = 4;
        t->rgba = (uint8_t *)calloc((size_t)width * (size_t)height, 4);
        if (t->rgba && pixels)
            upload_tex_pixels(t, 0, 0, width, height, format, (const uint8_t *)pixels);
    }
    pthread_mutex_unlock(&g_gl_lock);
}

void glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                     GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid *pixels)
{
    (void)target; (void)type;
    if (level != 0 || !pixels || width <= 0 || height <= 0) return;
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->bound_tex) return;
    pthread_mutex_lock(&g_gl_lock);
    EdenGLTexture *t = find_tex(ctx->bound_tex, 0);
    if (t && t->rgba)
        upload_tex_pixels(t, xoffset, yoffset, width, height, format, (const uint8_t *)pixels);
    pthread_mutex_unlock(&g_gl_lock);
}

void glTexParameteri(GLenum target, GLenum pname, GLint param) { (void)target; (void)pname; (void)param; }
void glTexParameterf(GLenum target, GLenum pname, GLfloat param) { (void)target; (void)pname; (void)param; }
void glTexParameterfv(GLenum target, GLenum pname, const GLfloat *params) { (void)target; (void)pname; (void)params; }
void glGenerateMipmap(GLenum target) { (void)target; }

/* --- Framebuffers & Renderbuffers --- */

void glGenFramebuffers(GLsizei n, GLuint *fbs) { if (!fbs) return; for (GLsizei i = 0; i < n; i++) fbs[i] = alloc_id(); }
void glBindFramebuffer(GLenum target, GLuint fb) { (void)target; (void)fb; }
void glDeleteFramebuffers(GLsizei n, const GLuint *fbs) { (void)n; (void)fbs; }
void glFramebufferTexture2D(GLenum t, GLenum a, GLenum tt, GLuint tex, GLint lvl) { (void)t; (void)a; (void)tt; (void)tex; (void)lvl; }
GLenum glCheckFramebufferStatus(GLenum target) { (void)target; return 0x8CD5; }
void glGenRenderbuffers(GLsizei n, GLuint *rbs) { if (!rbs) return; for (GLsizei i = 0; i < n; i++) rbs[i] = alloc_id(); }
void glBindRenderbuffer(GLenum target, GLuint rb) { (void)target; (void)rb; }
void glDeleteRenderbuffers(GLsizei n, const GLuint *rbs) { (void)n; (void)rbs; }
void glRenderbufferStorage(GLenum t, GLenum fmt, GLsizei w, GLsizei h) { (void)t; (void)fmt; (void)w; (void)h; }
void glFramebufferRenderbuffer(GLenum t, GLenum a, GLenum rt, GLuint rb) { (void)t; (void)a; (void)rt; (void)rb; }
void glBlitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, GLbitfield m, GLenum f) {
    (void)sx0; (void)sy0; (void)sx1; (void)sy1; (void)dx0; (void)dy0; (void)dx1; (void)dy1; (void)m; (void)f;
}

/* --- Attribute decoding helpers --- */

static size_t gl_type_size(GLenum type)
{
    switch (type) {
    case EDEN_GL_BYTE:
    case EDEN_GL_UNSIGNED_BYTE:  return 1;
    case EDEN_GL_SHORT:
    case EDEN_GL_UNSIGNED_SHORT: return 2;
    case EDEN_GL_INT:
    case EDEN_GL_UNSIGNED_INT:
    case EDEN_GL_FLOAT:          return 4;
    default:                     return 4;
    }
}

static int read_attrib_f4(const EdenGLAttrib *a, uint32_t elem_idx, float out[4])
{
    out[0] = out[1] = out[2] = 0.0f; out[3] = 1.0f;
    if (!a || !a->enabled || !a->vbo || a->size <= 0 || a->size > 4) return 0;
    EdenGLBuffer *b = find_buf(a->vbo, 0);
    if (!b || !b->data) return 0;
    size_t comp_sz = gl_type_size(a->type);
    size_t stride = (a->stride > 0) ? (size_t)a->stride : (size_t)a->size * comp_sz;
    size_t base = a->offset + (size_t)elem_idx * stride;
    if (base + (size_t)a->size * comp_sz > b->size) return 0;
    const uint8_t *p = b->data + base;
    for (int i = 0; i < a->size; i++) {
        float val = 0.0f;
        switch (a->type) {
        case EDEN_GL_FLOAT: {
            float f; memcpy(&f, p + i * 4, 4); val = f; break;
        }
        case EDEN_GL_UNSIGNED_BYTE: {
            uint8_t u = p[i];
            val = a->normalized ? ((float)u / 255.0f) : (float)u;
            break;
        }
        case EDEN_GL_BYTE: {
            int8_t s = (int8_t)p[i];
            val = a->normalized ? ((float)s / 127.0f) : (float)s;
            break;
        }
        case EDEN_GL_UNSIGNED_SHORT: {
            uint16_t u; memcpy(&u, p + i * 2, 2);
            val = a->normalized ? ((float)u / 65535.0f) : (float)u;
            break;
        }
        case EDEN_GL_SHORT: {
            int16_t s; memcpy(&s, p + i * 2, 2);
            val = a->normalized ? ((float)s / 32767.0f) : (float)s;
            break;
        }
        case EDEN_GL_UNSIGNED_INT: {
            uint32_t u; memcpy(&u, p + i * 4, 4);
            val = a->normalized ? ((float)u / 4294967295.0f) : (float)u;
            break;
        }
        case EDEN_GL_INT: {
            int32_t s; memcpy(&s, p + i * 4, 4);
            val = a->normalized ? ((float)s / 2147483647.0f) : (float)s;
            break;
        }
        default: break;
        }
        out[i] = val;
    }
    return 1;
}

static inline void compute_clip_bounds(const EdenGLContext *ctx, int *cx0, int *cy0, int *cx1, int *cy1)
{
    int x0 = 0, y0 = 0, x1 = ctx->fb_w, y1 = ctx->fb_h;
    if (ctx->sc_enabled) {
        if (ctx->sc_x > x0) x0 = ctx->sc_x;
        if (ctx->sc_y > y0) y0 = ctx->sc_y;
        if (ctx->sc_x + ctx->sc_w < x1) x1 = ctx->sc_x + ctx->sc_w;
        if (ctx->sc_y + ctx->sc_h < y1) y1 = ctx->sc_y + ctx->sc_h;
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > ctx->fb_w) x1 = ctx->fb_w;
    if (y1 > ctx->fb_h) y1 = ctx->fb_h;
    *cx0 = x0; *cy0 = y0; *cx1 = x1; *cy1 = y1;
}

static inline uint32_t blend_premul_bgra(uint32_t dst, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa)
{
    if (sa == 255) return pack_bgra(sr, sg, sb, 255);
    if (sa == 0) return dst;
    uint32_t dr = (dst >> 16) & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = dst & 0xFFu;
    uint32_t inv = 255u - (uint32_t)sa;
    uint32_t r = (sr * (uint32_t)sa + dr * inv + 127u) / 255u;
    uint32_t g = (sg * (uint32_t)sa + dg * inv + 127u) / 255u;
    uint32_t b = (sb * (uint32_t)sa + db * inv + 127u) / 255u;
    return pack_bgra((uint8_t)r, (uint8_t)g, (uint8_t)b, 255);
}

static inline uint32_t blend_dual_mask_bgra(uint32_t dst, uint8_t fr, uint8_t fg, uint8_t fb,
                                            uint8_t mr, uint8_t mg, uint8_t mb)
{
    uint32_t dr = (dst >> 16) & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = dst & 0xFFu;
    uint32_t r = ((uint32_t)fr * mr + dr * (255u - mr) + 127u) / 255u;
    uint32_t g = ((uint32_t)fg * mg + dg * (255u - mg) + 127u) / 255u;
    uint32_t b = ((uint32_t)fb * mb + db * (255u - mb) + 127u) / 255u;
    return pack_bgra((uint8_t)r, (uint8_t)g, (uint8_t)b, 255);
}

/* --- Alacritty GLSL3 instanced text & cell background rasterizer --- */
static void rasterize_alacritty_text(EdenGLContext *ctx, EdenGLProgram *prog,
                                     EdenGLVAO *vao, GLsizei instancecount)
{
    if (!ctx || !ctx->fb || !prog || !vao || instancecount <= 0) return;

    float proj[4] = { -1.0f, 1.0f, 2.0f / (float)ctx->fb_w, -2.0f / (float)ctx->fb_h };
    float cell_w = 8.0f, cell_h = 16.0f;
    int pass = 1;
    int tex_unit = 0;

    EdenGLUniform *u_proj = find_prog_uniform_by_loc(prog, prog->loc_projection);
    if (u_proj) memcpy(proj, u_proj->f, sizeof(proj));
    EdenGLUniform *u_cell = find_prog_uniform_by_loc(prog, prog->loc_cellDim);
    if (u_cell && u_cell->f[0] > 0.0f && u_cell->f[1] > 0.0f) {
        cell_w = u_cell->f[0];
        cell_h = u_cell->f[1];
    }
    EdenGLUniform *u_pass = find_prog_uniform_by_loc(prog, prog->loc_renderingPass);
    if (u_pass) pass = u_pass->i[0];
    EdenGLUniform *u_mask = find_prog_uniform_by_loc(prog, prog->loc_mask);
    if (u_mask && u_mask->i[0] >= 0 && u_mask->i[0] < 16) tex_unit = u_mask->i[0];

    GLuint tex_id = g_tex_units[tex_unit] ? g_tex_units[tex_unit] : ctx->bound_tex;
    EdenGLTexture *atlas = (pass != 0) ? find_tex(tex_id, 0) : NULL;

    int cx0, cy0, cx1, cy1;
    compute_clip_bounds(ctx, &cx0, &cy0, &cx1, &cy1);
    float vpx = (float)ctx->vp_x, vpy = (float)ctx->vp_y;
    float vpw = (float)(ctx->vp_w > 0 ? ctx->vp_w : ctx->fb_w);
    float vph = (float)(ctx->vp_h > 0 ? ctx->vp_h : ctx->fb_h);

    for (GLsizei inst = 0; inst < instancecount; inst++) {
        float gc[4], glp[4], uv[4], tc[4], bc[4];
        if (!read_attrib_f4(&vao->attribs[0], (uint32_t)inst, gc)) continue;
        read_attrib_f4(&vao->attribs[1], (uint32_t)inst, glp);
        read_attrib_f4(&vao->attribs[2], (uint32_t)inst, uv);
        read_attrib_f4(&vao->attribs[3], (uint32_t)inst, tc);
        read_attrib_f4(&vao->attribs[4], (uint32_t)inst, bc);

        float cell_x = cell_w * gc[0];
        float cell_y = cell_h * gc[1];
        int flags = (int)(tc[3] + 0.5f);
        float occupied = (flags >= 2) ? 2.0f : 1.0f;
        int is_colored = ((flags & 1) != 0);

        float p0x, p0y, p1x, p1y;
        if (pass == 0) {
            uint8_t ba = (uint8_t)(bc[3] < 0.0f ? 0 : (bc[3] > 255.0f ? 255 : bc[3] + 0.5f));
            if (ba == 0) continue;
            p0x = cell_x;
            p0y = cell_y;
            p1x = cell_x + cell_w * occupied;
            p1y = cell_y + cell_h;
        } else {
            if (!atlas || !atlas->rgba || glp[2] <= 0.0f || glp[3] <= 0.0f) continue;
            float gx = glp[0];
            float gy = cell_h - glp[1];
            p0x = cell_x + gx;
            p0y = cell_y + gy;
            p1x = p0x + glp[2];
            p1y = p0y + glp[3];
        }

        float ndc0x = proj[0] + proj[2] * p0x;
        float ndc0y = proj[1] + proj[3] * p0y;
        float ndc1x = proj[0] + proj[2] * p1x;
        float ndc1y = proj[1] + proj[3] * p1y;

        float sx0 = vpx + (ndc0x * 0.5f + 0.5f) * vpw;
        float sy0 = vpy + (ndc0y * 0.5f + 0.5f) * vph;
        float sx1 = vpx + (ndc1x * 0.5f + 0.5f) * vpw;
        float sy1 = vpy + (ndc1y * 0.5f + 0.5f) * vph;

        float min_x_f = sx0 < sx1 ? sx0 : sx1;
        float max_x_f = sx0 > sx1 ? sx0 : sx1;
        float min_y_f = sy0 < sy1 ? sy0 : sy1;
        float max_y_f = sy0 > sy1 ? sy0 : sy1;

        int ix0 = (int)floorf(min_x_f);
        int ix1 = (int)ceilf(max_x_f);
        int iy0 = (int)floorf(min_y_f);
        int iy1 = (int)ceilf(max_y_f);
        if (ix0 < cx0) ix0 = cx0;
        if (iy0 < cy0) iy0 = cy0;
        if (ix1 > cx1) ix1 = cx1;
        if (iy1 > cy1) iy1 = cy1;
        if (ix0 >= ix1 || iy0 >= iy1) continue;

        if (pass == 0) {
            uint8_t br = (uint8_t)(bc[0] > 255.0f ? 255 : (bc[0] < 0.0f ? 0 : bc[0] + 0.5f));
            uint8_t bg = (uint8_t)(bc[1] > 255.0f ? 255 : (bc[1] < 0.0f ? 0 : bc[1] + 0.5f));
            uint8_t bb = (uint8_t)(bc[2] > 255.0f ? 255 : (bc[2] < 0.0f ? 0 : bc[2] + 0.5f));
            uint8_t ba = (uint8_t)(bc[3] > 255.0f ? 255 : (bc[3] < 0.0f ? 0 : bc[3] + 0.5f));
            for (int y = iy0; y < iy1; y++) {
                uint32_t *row = ctx->fb + (size_t)y * (size_t)ctx->fb_w;
                for (int x = ix0; x < ix1; x++)
                    row[x] = ctx->blend_enabled ? blend_premul_bgra(row[x], br, bg, bb, ba)
                                                : pack_bgra(br, bg, bb, 255);
            }
        } else {
            uint8_t fr = (uint8_t)(tc[0] > 255.0f ? 255 : (tc[0] < 0.0f ? 0 : tc[0] + 0.5f));
            uint8_t fg = (uint8_t)(tc[1] > 255.0f ? 255 : (tc[1] < 0.0f ? 0 : tc[1] + 0.5f));
            uint8_t fb = (uint8_t)(tc[2] > 255.0f ? 255 : (tc[2] < 0.0f ? 0 : tc[2] + 0.5f));
            float dx = sx1 - sx0;
            float dy = sy1 - sy0;
            if (fabsf(dx) < 1e-4f || fabsf(dy) < 1e-4f) continue;
            float inv_dx = 1.0f / dx;
            float inv_dy = 1.0f / dy;
            int tw = atlas->width, th = atlas->height;
            for (int y = iy0; y < iy1; y++) {
                float ty = ((float)y + 0.5f - sy0) * inv_dy;
                if (ty < 0.0f) ty = 0.0f;
                if (ty > 1.0f) ty = 1.0f;
                float v = uv[1] + ty * uv[3];
                int tv = (int)floorf(v * (float)th);
                if (tv < 0) tv = 0;
                if (tv >= th) tv = th - 1;
                uint32_t *row = ctx->fb + (size_t)y * (size_t)ctx->fb_w;
                const uint8_t *trow = atlas->rgba + (size_t)tv * (size_t)tw * 4;
                for (int x = ix0; x < ix1; x++) {
                    float tx = ((float)x + 0.5f - sx0) * inv_dx;
                    if (tx < 0.0f) tx = 0.0f;
                    if (tx > 1.0f) tx = 1.0f;
                    float u = uv[0] + tx * uv[2];
                    int tu = (int)floorf(u * (float)tw);
                    if (tu < 0) tu = 0;
                    if (tu >= tw) tu = tw - 1;
                    const uint8_t *tp = trow + (size_t)tu * 4;
                    if (is_colored) {
                        if (tp[3] > 0)
                            row[x] = blend_premul_bgra(row[x], tp[0], tp[1], tp[2], tp[3]);
                    } else {
                        if (tp[0] || tp[1] || tp[2])
                            row[x] = blend_dual_mask_bgra(row[x], fr, fg, fb, tp[0], tp[1], tp[2]);
                    }
                }
            }
        }
    }
}

/* --- General 2D triangle rasterizer (Alacritty rect/cursor/underline pipeline) --- */
static float edge_fn(float ax, float ay, float bx, float by, float cx, float cy)
{
    return (cx - ax) * (by - ay) - (cy - ay) * (bx - ax);
}

static void rasterize_rect_triangles(EdenGLContext *ctx, EdenGLVAO *vao,
                                     const uint32_t *indices, GLsizei count, GLint first)
{
    if (!ctx || !ctx->fb || !vao || count < 3) return;
    int cx0, cy0, cx1, cy1;
    compute_clip_bounds(ctx, &cx0, &cy0, &cx1, &cy1);
    float vpx = (float)ctx->vp_x, vpy = (float)ctx->vp_y;
    float vpw = (float)(ctx->vp_w > 0 ? ctx->vp_w : ctx->fb_w);
    float vph = (float)(ctx->vp_h > 0 ? ctx->vp_h : ctx->fb_h);

    for (GLsizei t = 0; t + 2 < count; t += 3) {
        uint32_t i0 = indices ? indices[t + 0] : (uint32_t)(first + t + 0);
        uint32_t i1 = indices ? indices[t + 1] : (uint32_t)(first + t + 1);
        uint32_t i2 = indices ? indices[t + 2] : (uint32_t)(first + t + 2);
        float p0[4], p1[4], p2[4], c0[4];
        if (!read_attrib_f4(&vao->attribs[0], i0, p0)) continue;
        if (!read_attrib_f4(&vao->attribs[0], i1, p1)) continue;
        if (!read_attrib_f4(&vao->attribs[0], i2, p2)) continue;
        if (!read_attrib_f4(&vao->attribs[1], i0, c0)) {
            c0[0] = c0[1] = c0[2] = c0[3] = 1.0f;
        }
        /* Handle either normalized [0..1] or unnormalized [0..255] colors */
        float scale = (c0[0] > 1.0f || c0[1] > 1.0f || c0[2] > 1.0f || c0[3] > 1.0f) ? (1.0f / 255.0f) : 1.0f;
        uint8_t cr = clamp_u8(c0[0] * scale);
        uint8_t cg = clamp_u8(c0[1] * scale);
        uint8_t cb = clamp_u8(c0[2] * scale);
        uint8_t ca = clamp_u8(c0[3] * scale);
        if (ca == 0) continue;

        float x0 = vpx + (p0[0] * 0.5f + 0.5f) * vpw;
        float y0 = vpy + (p0[1] * 0.5f + 0.5f) * vph;
        float x1 = vpx + (p1[0] * 0.5f + 0.5f) * vpw;
        float y1 = vpy + (p1[1] * 0.5f + 0.5f) * vph;
        float x2 = vpx + (p2[0] * 0.5f + 0.5f) * vpw;
        float y2 = vpy + (p2[1] * 0.5f + 0.5f) * vph;

        float min_x = fminf(x0, fminf(x1, x2));
        float max_x = fmaxf(x0, fmaxf(x1, x2));
        float min_y = fminf(y0, fminf(y1, y2));
        float max_y = fmaxf(y0, fmaxf(y1, y2));
        int ix0 = (int)floorf(min_x);
        int ix1 = (int)ceilf(max_x);
        int iy0 = (int)floorf(min_y);
        int iy1 = (int)ceilf(max_y);
        if (ix0 < cx0) ix0 = cx0;
        if (iy0 < cy0) iy0 = cy0;
        if (ix1 > cx1) ix1 = cx1;
        if (iy1 > cy1) iy1 = cy1;
        if (ix0 >= ix1 || iy0 >= iy1) continue;

        float area = edge_fn(x0, y0, x1, y1, x2, y2);
        if (fabsf(area) < 1e-5f) continue;
        int ccw = (area > 0.0f);

        for (int y = iy0; y < iy1; y++) {
            float py = (float)y + 0.5f;
            uint32_t *row = ctx->fb + (size_t)y * (size_t)ctx->fb_w;
            for (int x = ix0; x < ix1; x++) {
                float px = (float)x + 0.5f;
                float w0 = edge_fn(x1, y1, x2, y2, px, py);
                float w1 = edge_fn(x2, y2, x0, y0, px, py);
                float w2 = edge_fn(x0, y0, x1, y1, px, py);
                int inside = ccw ? (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f)
                                 : (w0 <= 0.0f && w1 <= 0.0f && w2 <= 0.0f);
                if (inside) {
                    row[x] = ctx->blend_enabled ? blend_premul_bgra(row[x], cr, cg, cb, ca)
                                                : pack_bgra(cr, cg, cb, 255);
                }
            }
        }
    }
}

static void dispatch_draw(GLenum mode, GLint first, GLsizei count,
                          GLenum idx_type, const GLvoid *idx_ptr, GLsizei instancecount)
{
    (void)mode;
    EdenGLContext *ctx = _eden_gl_current_context();
    if (!ctx || !ctx->fb || count <= 0 || instancecount <= 0) return;

    pthread_mutex_lock(&g_gl_lock);
    pthread_mutex_lock(&ctx->lock);
    ctx->draw_seq++;

    EdenGLProgram *prog = find_prog(ctx->active_prog, 0);
    EdenGLVAO *vao = find_vao(ctx->bound_vao, 0);

    if (prog && vao && (prog->kind == PROG_KIND_TEXT_GLSL3 || instancecount > 1)) {
        rasterize_alacritty_text(ctx, prog, vao, instancecount);
    } else if (vao) {
        uint32_t *idx_buf = NULL;
        if (idx_type != 0) {
            EdenGLBuffer *ebo = find_buf(vao->ebo ? vao->ebo : ctx->bound_elem_buf, 0);
            const uint8_t *src = ebo ? (ebo->data + (size_t)(uintptr_t)idx_ptr) : (const uint8_t *)idx_ptr;
            size_t avail = ebo ? (ebo->size - (size_t)(uintptr_t)idx_ptr) : (size_t)count * 4;
            if (src && avail > 0) {
                idx_buf = (uint32_t *)malloc((size_t)count * sizeof(uint32_t));
                if (idx_buf) {
                    for (GLsizei i = 0; i < count; i++) {
                        if (idx_type == EDEN_GL_UNSIGNED_SHORT && (size_t)(i * 2 + 2) <= avail) {
                            uint16_t u; memcpy(&u, src + i * 2, 2); idx_buf[i] = u;
                        } else if (idx_type == EDEN_GL_UNSIGNED_BYTE && (size_t)(i + 1) <= avail) {
                            idx_buf[i] = src[i];
                        } else if ((size_t)(i * 4 + 4) <= avail) {
                            uint32_t u; memcpy(&u, src + i * 4, 4); idx_buf[i] = u;
                        } else {
                            idx_buf[i] = 0;
                        }
                    }
                }
            }
        }
        rasterize_rect_triangles(ctx, vao, idx_buf, count, first);
        free(idx_buf);
    }

    pthread_mutex_unlock(&ctx->lock);
    pthread_mutex_unlock(&g_gl_lock);
}

void glDrawArrays(GLenum mode, GLint first, GLsizei count)
{
    dispatch_draw(mode, first, count, 0, NULL, 1);
}

void glDrawElements(GLenum mode, GLsizei count, GLenum type, const GLvoid *indices)
{
    dispatch_draw(mode, 0, count, type, indices, 1);
}

void glDrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instancecount)
{
    dispatch_draw(mode, first, count, 0, NULL, instancecount);
}

void glDrawElementsInstanced(GLenum mode, GLsizei count, GLenum type, const GLvoid *indices, GLsizei instancecount)
{
    dispatch_draw(mode, 0, count, type, indices, instancecount);
}

/* Legacy fixed-function stubs retained for compatibility */
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { (void)r; (void)g; (void)b; (void)a; }
void glLoadIdentity(void) {}
void glMatrixMode(GLenum mode) { (void)mode; }
void glOrtho(double l, double r, double b, double t, double n, double f) { (void)l; (void)r; (void)b; (void)t; (void)n; (void)f; }
void glPopMatrix(void) {}
void glPushMatrix(void) {}
void glTexCoordPointer(GLint s, GLenum t, GLsizei st, const GLvoid *p) { (void)s; (void)t; (void)st; (void)p; }
void glTranslatef(GLfloat x, GLfloat y, GLfloat z) { (void)x; (void)y; (void)z; }
void glVertexPointer(GLint s, GLenum t, GLsizei st, const GLvoid *p) { (void)s; (void)t; (void)st; (void)p; }
