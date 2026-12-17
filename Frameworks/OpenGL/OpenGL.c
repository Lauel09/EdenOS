/* SPDX-License-Identifier: MPL-2.0
 * OpenGL.c -- EdenOS CGL & software OpenGL 3.3 Core Profile context manager.
 * Provides real CGLPixelFormatObj / CGLContextObj lifecycle, thread-local
 * current context, backing BGRA8888 framebuffer, and BGRA blit helper for
 * AppKit NSOpenGLContext -> SkyLight IOSurface presentation.
 */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <OpenGL/CGLTypes.h>

typedef struct EdenGLPixelFormat {
    int refcount;
    int color_size;
    int alpha_size;
    int depth_size;
    int stencil_size;
    int double_buffer;
    int accelerated;
    int profile;
} EdenGLPixelFormat;

typedef struct EdenGLContext {
    int refcount;
    pthread_mutex_t lock;
    EdenGLPixelFormat *pf;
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

static _Thread_local EdenGLContext *tls_current_ctx = NULL;

EdenGLContext *_eden_gl_current_context(void)
{
    return tls_current_ctx;
}

void _eden_gl_ensure_fb(EdenGLContext *ctx, int w, int h)
{
    if (!ctx)
        return;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > 4096) w = 4096;
    if (h > 4096) h = 4096;
    if (ctx->fb && ctx->fb_w == w && ctx->fb_h == h)
        return;
    uint32_t *nfb = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    if (!nfb)
        return;
    /* Initialize to opaque dark charcoal so even before first clear it is valid. */
    for (int i = 0; i < w * h; i++)
        nfb[i] = 0xFF181818u;
    free(ctx->fb);
    ctx->fb = nfb;
    ctx->fb_w = w;
    ctx->fb_h = h;
    if (ctx->vp_w <= 0 || ctx->vp_h <= 0) {
        ctx->vp_x = 0;
        ctx->vp_y = 0;
        ctx->vp_w = w;
        ctx->vp_h = h;
    }
}

void OpenGL(void) {}

const char *CGLErrorString(CGLError error)
{
    switch (error) {
    case kCGLNoError:         return "no error";
    case kCGLBadAttribute:    return "invalid pixel format attribute";
    case kCGLBadProperty:     return "invalid renderer property";
    case kCGLBadPixelFormat:  return "invalid pixel format";
    case kCGLBadRendererInfo: return "invalid renderer info";
    case kCGLBadContext:      return "invalid context";
    case kCGLBadDrawable:     return "invalid drawable";
    case kCGLBadDisplay:      return "invalid display";
    case kCGLBadState:        return "invalid context state";
    case kCGLBadValue:        return "invalid numerical value";
    case kCGLBadMatch:        return "invalid share context";
    case kCGLBadEnumeration:  return "invalid enumerant";
    case kCGLBadOffScreen:    return "invalid offscreen drawable";
    case kCGLBadFullScreen:   return "invalid fullscreen drawable";
    case kCGLBadWindow:       return "invalid window";
    case kCGLBadAddress:      return "invalid pointer";
    case kCGLBadCodeModule:   return "invalid code module";
    case kCGLBadAlloc:        return "invalid memory allocation";
    case kCGLBadConnection:   return "invalid CoreGraphics connection";
    default:                  return "unknown CGL error";
    }
}

int CGLChoosePixelFormat(const int *attributes, void **pixelFormatp, int *numberOfScreensp)
{
    if (!pixelFormatp)
        return kCGLBadAddress;
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)calloc(1, sizeof(*pf));
    if (!pf)
        return kCGLBadAlloc;
    pf->refcount = 1;
    pf->color_size = 32;
    pf->alpha_size = 8;
    pf->depth_size = 24;
    pf->stencil_size = 8;
    pf->double_buffer = 1;
    pf->accelerated = 1;
    pf->profile = 0x3200; /* kCGLOGLPVersion_3_2_Core */

    if (attributes) {
        for (int i = 0; attributes[i] != 0 && i < 128; i++) {
            int a = attributes[i];
            if (a == 8)      pf->color_size = attributes[++i];   /* kCGLPFAColorSize */
            else if (a == 11) pf->alpha_size = attributes[++i];  /* kCGLPFAAlphaSize */
            else if (a == 12) pf->depth_size = attributes[++i];  /* kCGLPFADepthSize */
            else if (a == 13) pf->stencil_size = attributes[++i];/* kCGLPFAStencilSize */
            else if (a == 99) pf->profile = attributes[++i];     /* kCGLPFAOpenGLProfile */
            else if (a == 55 || a == 56 || a == 84 || a == 96) i++;
        }
    }
    *pixelFormatp = pf;
    if (numberOfScreensp)
        *numberOfScreensp = 1;
    return kCGLNoError;
}

void *CGLRetainPixelFormat(void *pixelFormat)
{
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    if (pf)
        __sync_add_and_fetch(&pf->refcount, 1);
    return pixelFormat;
}

void CGLReleasePixelFormat(void *pixelFormat)
{
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    if (pf && __sync_sub_and_fetch(&pf->refcount, 1) <= 0)
        free(pf);
}

int CGLDestroyPixelFormat(void *pixelFormat)
{
    CGLReleasePixelFormat(pixelFormat);
    return kCGLNoError;
}

unsigned int CGLGetPixelFormatRetainCount(void *pixelFormat)
{
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    return pf ? (unsigned int)pf->refcount : 0;
}

int CGLDescribePixelFormat(void *pixelFormat, int screenNumber, int attribute, int *valuep)
{
    (void)screenNumber;
    if (!valuep)
        return kCGLBadAddress;
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    switch (attribute) {
    case 5:  *valuep = pf ? pf->double_buffer : 1; break; /* kCGLPFADoubleBuffer */
    case 8:  *valuep = pf ? pf->color_size : 32;   break; /* kCGLPFAColorSize */
    case 11: *valuep = pf ? pf->alpha_size : 8;    break; /* kCGLPFAAlphaSize */
    case 12: *valuep = pf ? pf->depth_size : 24;   break; /* kCGLPFADepthSize */
    case 13: *valuep = pf ? pf->stencil_size : 8;  break; /* kCGLPFAStencilSize */
    case 73: *valuep = 1; break;                          /* kCGLPFAAccelerated */
    case 99: *valuep = pf ? pf->profile : 0x3200;  break; /* kCGLPFAOpenGLProfile */
    case 128: *valuep = 1; break;                         /* kCGLPFAVirtualScreenCount */
    default: *valuep = 0; break;
    }
    return kCGLNoError;
}

int CGLCreateContext(void *pixelFormat, void *share, void **result)
{
    (void)share;
    if (!result)
        return kCGLBadAddress;
    EdenGLContext *ctx = (EdenGLContext *)calloc(1, sizeof(*ctx));
    if (!ctx)
        return kCGLBadAlloc;
    ctx->refcount = 1;
    pthread_mutexattr_t mattr;
    pthread_mutexattr_init(&mattr);
    pthread_mutexattr_settype(&mattr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&ctx->lock, &mattr);
    pthread_mutexattr_destroy(&mattr);
    ctx->pf = (EdenGLPixelFormat *)CGLRetainPixelFormat(pixelFormat);
    ctx->surface_opacity = 1;
    ctx->swap_interval = 1;
    ctx->clear_r = 0.094f;
    ctx->clear_g = 0.094f;
    ctx->clear_b = 0.094f;
    ctx->clear_a = 1.0f;
    ctx->next_id = 1;
    _eden_gl_ensure_fb(ctx, 800, 600);
    *result = ctx;
    return kCGLNoError;
}

void *CGLRetainContext(void *context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx)
        __sync_add_and_fetch(&ctx->refcount, 1);
    return context;
}

void CGLReleaseContext(void *context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx && __sync_sub_and_fetch(&ctx->refcount, 1) <= 0) {
        if (tls_current_ctx == ctx)
            tls_current_ctx = NULL;
        CGLReleasePixelFormat(ctx->pf);
        free(ctx->fb);
        pthread_mutex_destroy(&ctx->lock);
        free(ctx);
    }
}

int CGLDestroyContext(void *context)
{
    CGLReleaseContext(context);
    return kCGLNoError;
}

unsigned int CGLGetContextRetainCount(void *context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    return ctx ? (unsigned int)ctx->refcount : 0;
}

int CGLSetCurrentContext(void *context)
{
    tls_current_ctx = (EdenGLContext *)context;
    return kCGLNoError;
}

void *CGLGetCurrentContext(void)
{
    return tls_current_ctx;
}

int CGLLockContext(void *context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx)
        pthread_mutex_lock(&ctx->lock);
    return kCGLNoError;
}

int CGLUnlockContext(void *context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx)
        pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

int CGLSetParameter(void *context, int parameter, const int *value)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx || !value)
        return kCGLNoError;
    pthread_mutex_lock(&ctx->lock);
    switch (parameter) {
    case 222: /* kCGLCPSwapInterval */
        ctx->swap_interval = value[0];
        break;
    case 236: /* kCGLCPSurfaceOpacity */
        ctx->surface_opacity = value[0];
        break;
    case 304: /* kCGLCPSurfaceBackingSize */
        if (value[0] > 0 && value[1] > 0)
            _eden_gl_ensure_fb(ctx, value[0], value[1]);
        break;
    default:
        /* kCGLCPSurfaceWindowNumber etc. */
        if (parameter == 235 || parameter == 306)
            ctx->win_number = value[0];
        break;
    }
    pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

int CGLGetParameter(void *context, int parameter, int *value)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!value)
        return kCGLBadAddress;
    if (!ctx) {
        *value = 0;
        return kCGLNoError;
    }
    pthread_mutex_lock(&ctx->lock);
    switch (parameter) {
    case 222: value[0] = ctx->swap_interval; break;
    case 236: value[0] = ctx->surface_opacity; break;
    case 304: value[0] = ctx->fb_w; value[1] = ctx->fb_h; break;
    default:  value[0] = 0; break;
    }
    pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

int CGLFlushDrawable(void *context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx) {
        pthread_mutex_lock(&ctx->lock);
        ctx->flush_seq++;
        pthread_mutex_unlock(&ctx->lock);
    }
    return kCGLNoError;
}

void CGLUseShaders(void *context)
{
    (void)context;
}

int CGLCopyContextFramebufferBGRA(void *context, uint32_t *dst,
                                  int dst_w, int dst_h, int dst_stride_px)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx || !dst || dst_w <= 0 || dst_h <= 0 || dst_stride_px < dst_w)
        return -1;
    pthread_mutex_lock(&ctx->lock);
    if (!ctx->fb || ctx->fb_w <= 0 || ctx->fb_h <= 0) {
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }
    int cw = (ctx->fb_w < dst_w) ? ctx->fb_w : dst_w;
    int ch = (ctx->fb_h < dst_h) ? ctx->fb_h : dst_h;
    /* OpenGL framebuffer is bottom-up; IOSurface is top-down. */
    for (int y = 0; y < ch; y++) {
        int src_y = ctx->fb_h - 1 - y;
        memcpy(dst + (size_t)y * (size_t)dst_stride_px,
               ctx->fb + (size_t)src_y * (size_t)ctx->fb_w,
               (size_t)cw * sizeof(uint32_t));
    }
    pthread_mutex_unlock(&ctx->lock);
    return 0;
}
