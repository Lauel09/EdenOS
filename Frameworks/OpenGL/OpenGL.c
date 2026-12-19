/* SPDX-License-Identifier: MPL-2.0
 * OpenGL.c -- Thin Apple CGL / OpenGL.framework ABI wrapper over upstream
 * Mesa 3D (MIT) EGL surfaceless + Gallium Zink (Vulkan 1.3 SwiftShader)
 * with automatic softpipe fallback.
 *
 * Zero hand-rolled rasterizer or shader parser: all GL 2.1 / 3.3 Core Profile
 * shader compilation, rasterization, depth testing, blending, FBOs, and
 * instanced drawing execute inside upstream Mesa.
 */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <pthread.h>
#include <dlfcn.h>

#include "CGLTypes.h"
#include "egl.h"
#include "eglext.h"

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif
#ifndef EGL_CONTEXT_MAJOR_VERSION
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#endif
#ifndef EGL_CONTEXT_MINOR_VERSION
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#endif
#ifndef EGL_CONTEXT_OPENGL_PROFILE_MASK
#define EGL_CONTEXT_OPENGL_PROFILE_MASK 0x30FD
#endif
#ifndef EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT
#define EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT 0x00000001
#endif
#ifndef EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT
#define EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT 0x00000002
#endif

#define EDEN_GL_BGRA                      0x80E1u
#define EDEN_GL_UNSIGNED_INT_8_8_8_8_REV  0x8367u
#define EDEN_GL_PACK_ALIGNMENT            0x0D05u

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
    EGLDisplay egl_dpy;
    EGLConfig egl_cfg;
    EGLContext egl_ctx;
    EGLSurface egl_surface;
    int fb_w;
    int fb_h;
    int win_number;
    int swap_interval;
    int surface_opacity;
    int surface_hidden;
    uint32_t flush_seq;
} EdenGLContext;

static pthread_mutex_t g_egl_init_lock = PTHREAD_MUTEX_INITIALIZER;
static EGLDisplay g_egl_display = EGL_NO_DISPLAY;
static int g_egl_initialized = 0;

static _Thread_local EdenGLContext *tls_current_ctx = NULL;

void *_eden_gl_resolve(const char *name)
{
    if (!name)
        return NULL;
    return (void *)eglGetProcAddress(name);
}

static EGLDisplay eden_ensure_egl_display(void)
{
    pthread_mutex_lock(&g_egl_init_lock);
    if (g_egl_initialized && g_egl_display != EGL_NO_DISPLAY) {
        EGLDisplay d = g_egl_display;
        pthread_mutex_unlock(&g_egl_init_lock);
        return d;
    }

    /* Default to Mesa Zink over EdenOS's Vulkan 1.3 SwiftShader ICD unless
     * the caller explicitly overrode GALLIUM_DRIVER. */
    const char *user_drv = getenv("GALLIUM_DRIVER");
    int forced_default = 0;
    if (!user_drv || !user_drv[0]) {
        setenv("GALLIUM_DRIVER", "zink", 1);
        forced_default = 1;
    }

    EGLDisplay dpy = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
    EGLint maj = 0, min = 0;
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, &maj, &min)) {
        if (forced_default) {
            /* Graceful fallback to Mesa softpipe if Vulkan ICD is unavailable. */
            setenv("GALLIUM_DRIVER", "softpipe", 1);
            dpy = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
            if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, &maj, &min)) {
                pthread_mutex_unlock(&g_egl_init_lock);
                return EGL_NO_DISPLAY;
            }
        } else {
            pthread_mutex_unlock(&g_egl_init_lock);
            return EGL_NO_DISPLAY;
        }
    }

    eglBindAPI(EGL_OPENGL_API);
    g_egl_display = dpy;
    g_egl_initialized = 1;
    pthread_mutex_unlock(&g_egl_init_lock);
    return dpy;
}

static EGLSurface eden_create_pbuffer(EGLDisplay dpy, EGLConfig cfg, int w, int h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > 4096) w = 4096;
    if (h > 4096) h = 4096;
    const EGLint pb_attr[] = {
        EGL_WIDTH, w,
        EGL_HEIGHT, h,
        EGL_NONE
    };
    return eglCreatePbufferSurface(dpy, cfg, pb_attr);
}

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
    if (ctx->egl_surface != EGL_NO_SURFACE && ctx->fb_w == w && ctx->fb_h == h)
        return;

    EGLSurface new_surf = eden_create_pbuffer(ctx->egl_dpy, ctx->egl_cfg, w, h);
    if (new_surf == EGL_NO_SURFACE)
        return;

    EGLSurface old_surf = ctx->egl_surface;
    ctx->egl_surface = new_surf;
    ctx->fb_w = w;
    ctx->fb_h = h;

    if (tls_current_ctx == ctx) {
        eglBindAPI(EGL_OPENGL_API);
        eglMakeCurrent(ctx->egl_dpy, ctx->egl_surface, ctx->egl_surface, ctx->egl_ctx);
    }
    if (old_surf != EGL_NO_SURFACE)
        eglDestroySurface(ctx->egl_dpy, old_surf);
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

CGLError CGLChoosePixelFormat(const CGLPixelFormatAttribute *attributes,
                              CGLPixelFormatObj *pixelFormatp,
                              int *numberOfScreensp)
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
    pf->profile = kCGLOGLPVersion_3_2_Core;

    if (attributes) {
        for (int i = 0; attributes[i] != 0 && i < 128; i++) {
            uint32_t a = attributes[i];
            if (a == kCGLPFAColorSize)          pf->color_size = (int)attributes[++i];
            else if (a == kCGLPFAAlphaSize)     pf->alpha_size = (int)attributes[++i];
            else if (a == kCGLPFADepthSize)     pf->depth_size = (int)attributes[++i];
            else if (a == kCGLPFAStencilSize)   pf->stencil_size = (int)attributes[++i];
            else if (a == kCGLPFAOpenGLProfile) pf->profile = (int)attributes[++i];
            else if (a == kCGLPFASampleBuffers || a == kCGLPFASamples ||
                     a == kCGLPFADisplayMask || a == kCGLPFAAccumSize ||
                     a == kCGLPFAAuxBuffers || a == kCGLPFARendererID) {
                i++;
            }
        }
    }
    *pixelFormatp = (CGLPixelFormatObj)pf;
    if (numberOfScreensp)
        *numberOfScreensp = 1;
    return kCGLNoError;
}

CGLPixelFormatObj CGLRetainPixelFormat(CGLPixelFormatObj pixelFormat)
{
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    if (pf)
        __sync_add_and_fetch(&pf->refcount, 1);
    return pixelFormat;
}

void CGLReleasePixelFormat(CGLPixelFormatObj pixelFormat)
{
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    if (pf && __sync_sub_and_fetch(&pf->refcount, 1) <= 0)
        free(pf);
}

CGLError CGLDestroyPixelFormat(CGLPixelFormatObj pixelFormat)
{
    CGLReleasePixelFormat(pixelFormat);
    return kCGLNoError;
}

unsigned int CGLGetPixelFormatRetainCount(CGLPixelFormatObj pixelFormat)
{
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    return pf ? (unsigned int)pf->refcount : 0;
}

CGLError CGLDescribePixelFormat(CGLPixelFormatObj pixelFormat, int screenNumber,
                                CGLPixelFormatAttribute attribute, int *valuep)
{
    (void)screenNumber;
    if (!valuep)
        return kCGLBadAddress;
    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    switch (attribute) {
    case kCGLPFADoubleBuffer:        *valuep = pf ? pf->double_buffer : 1; break;
    case kCGLPFAColorSize:           *valuep = pf ? pf->color_size : 32;   break;
    case kCGLPFAAlphaSize:           *valuep = pf ? pf->alpha_size : 8;    break;
    case kCGLPFADepthSize:           *valuep = pf ? pf->depth_size : 24;   break;
    case kCGLPFAStencilSize:         *valuep = pf ? pf->stencil_size : 8;  break;
    case kCGLPFAAccelerated:         *valuep = 1; break;
    case kCGLPFAOpenGLProfile:       *valuep = pf ? pf->profile : kCGLOGLPVersion_3_2_Core; break;
    case kCGLPFAVirtualScreenCount:  *valuep = 1; break;
    default:                         *valuep = 0; break;
    }
    return kCGLNoError;
}

CGLError CGLCreateContext(CGLPixelFormatObj pixelFormat, CGLContextObj share,
                          CGLContextObj *result)
{
    if (!result)
        return kCGLBadAddress;

    EGLDisplay dpy = eden_ensure_egl_display();
    if (dpy == EGL_NO_DISPLAY)
        return kCGLBadDisplay;

    eglBindAPI(EGL_OPENGL_API);

    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)pixelFormat;
    int depth_bits = (pf && pf->depth_size > 0) ? pf->depth_size : 24;
    int stencil_bits = (pf && pf->stencil_size > 0) ? pf->stencil_size : 0;

    EGLConfig cfg = NULL;
    EGLint num_cfg = 0;
    const EGLint cfg_attr[] = {
        EGL_SURFACE_TYPE,    EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
        EGL_RED_SIZE,        8,
        EGL_GREEN_SIZE,      8,
        EGL_BLUE_SIZE,       8,
        EGL_ALPHA_SIZE,      8,
        EGL_DEPTH_SIZE,      depth_bits,
        EGL_STENCIL_SIZE,    stencil_bits,
        EGL_NONE
    };
    if (!eglChooseConfig(dpy, cfg_attr, &cfg, 1, &num_cfg) || num_cfg < 1) {
        const EGLint fallback_attr[] = {
            EGL_SURFACE_TYPE,    EGL_PBUFFER_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
            EGL_RED_SIZE,        8,
            EGL_GREEN_SIZE,      8,
            EGL_BLUE_SIZE,       8,
            EGL_ALPHA_SIZE,      8,
            EGL_NONE
        };
        if (!eglChooseConfig(dpy, fallback_attr, &cfg, 1, &num_cfg) || num_cfg < 1)
            return kCGLBadPixelFormat;
    }

    EGLContext share_egl = share ? ((EdenGLContext *)share)->egl_ctx : EGL_NO_CONTEXT;
    EGLContext egl_ctx = EGL_NO_CONTEXT;
    int profile = pf ? pf->profile : kCGLOGLPVersion_3_2_Core;

    if (profile == kCGLOGLPVersion_GL4_Core) {
        const EGLint attr41[] = {
            EGL_CONTEXT_MAJOR_VERSION, 4,
            EGL_CONTEXT_MINOR_VERSION, 1,
            EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
            EGL_NONE
        };
        egl_ctx = eglCreateContext(dpy, cfg, share_egl, attr41);
    }
    if (egl_ctx == EGL_NO_CONTEXT && profile != kCGLOGLPVersion_Legacy) {
        const EGLint attr33[] = {
            EGL_CONTEXT_MAJOR_VERSION, 3,
            EGL_CONTEXT_MINOR_VERSION, 3,
            EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
            EGL_NONE
        };
        egl_ctx = eglCreateContext(dpy, cfg, share_egl, attr33);
    }
    if (egl_ctx == EGL_NO_CONTEXT) {
        const EGLint attr_compat[] = {
            EGL_CONTEXT_MAJOR_VERSION, 2,
            EGL_CONTEXT_MINOR_VERSION, 1,
            EGL_NONE
        };
        egl_ctx = eglCreateContext(dpy, cfg, share_egl, attr_compat);
    }
    if (egl_ctx == EGL_NO_CONTEXT)
        return kCGLBadContext;

    EGLSurface surf = eden_create_pbuffer(dpy, cfg, 800, 600);
    if (surf == EGL_NO_SURFACE) {
        eglDestroyContext(dpy, egl_ctx);
        return kCGLBadDrawable;
    }

    EdenGLContext *ctx = (EdenGLContext *)calloc(1, sizeof(*ctx));
    if (!ctx) {
        eglDestroySurface(dpy, surf);
        eglDestroyContext(dpy, egl_ctx);
        return kCGLBadAlloc;
    }
    ctx->refcount = 1;
    pthread_mutexattr_t mattr;
    pthread_mutexattr_init(&mattr);
    pthread_mutexattr_settype(&mattr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&ctx->lock, &mattr);
    pthread_mutexattr_destroy(&mattr);

    ctx->pf = (EdenGLPixelFormat *)CGLRetainPixelFormat(pixelFormat);
    ctx->egl_dpy = dpy;
    ctx->egl_cfg = cfg;
    ctx->egl_ctx = egl_ctx;
    ctx->egl_surface = surf;
    ctx->fb_w = 800;
    ctx->fb_h = 600;
    ctx->surface_opacity = 1;
    ctx->swap_interval = 1;

    *result = (CGLContextObj)ctx;
    return kCGLNoError;
}

CGLContextObj CGLRetainContext(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx)
        __sync_add_and_fetch(&ctx->refcount, 1);
    return context;
}

void CGLReleaseContext(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx && __sync_sub_and_fetch(&ctx->refcount, 1) <= 0) {
        if (tls_current_ctx == ctx) {
            eglMakeCurrent(ctx->egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            tls_current_ctx = NULL;
        }
        if (ctx->egl_ctx != EGL_NO_CONTEXT)
            eglDestroyContext(ctx->egl_dpy, ctx->egl_ctx);
        if (ctx->egl_surface != EGL_NO_SURFACE)
            eglDestroySurface(ctx->egl_dpy, ctx->egl_surface);
        CGLReleasePixelFormat((CGLPixelFormatObj)ctx->pf);
        pthread_mutex_destroy(&ctx->lock);
        free(ctx);
    }
}

CGLError CGLDestroyContext(CGLContextObj context)
{
    CGLReleaseContext(context);
    return kCGLNoError;
}

unsigned int CGLGetContextRetainCount(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    return ctx ? (unsigned int)ctx->refcount : 0;
}

CGLError CGLSetCurrentContext(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx) {
        if (tls_current_ctx && tls_current_ctx->egl_dpy != EGL_NO_DISPLAY)
            eglMakeCurrent(tls_current_ctx->egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        tls_current_ctx = NULL;
        return kCGLNoError;
    }
    eglBindAPI(EGL_OPENGL_API);
    if (!eglMakeCurrent(ctx->egl_dpy, ctx->egl_surface, ctx->egl_surface, ctx->egl_ctx))
        return kCGLBadContext;
    tls_current_ctx = ctx;
    return kCGLNoError;
}

CGLContextObj CGLGetCurrentContext(void)
{
    return (CGLContextObj)tls_current_ctx;
}

CGLError CGLLockContext(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx)
        pthread_mutex_lock(&ctx->lock);
    return kCGLNoError;
}

CGLError CGLUnlockContext(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (ctx)
        pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

CGLError CGLSetParameter(CGLContextObj context, CGLContextParameter parameter,
                         const int *value)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx || !value)
        return kCGLNoError;
    pthread_mutex_lock(&ctx->lock);
    switch ((int)parameter) {
    case kCGLCPSwapInterval:
        ctx->swap_interval = value[0];
        break;
    case kCGLCPSurfaceOpacity:
        ctx->surface_opacity = value[0];
        break;
    case kCGLCPSurfaceBackingSize:
        if (value[0] > 0 && value[1] > 0)
            _eden_gl_ensure_fb(ctx, value[0], value[1]);
        break;
    case kCGLCPSurfaceHidden:
        ctx->surface_hidden = value[0];
        break;
    default:
        if ((int)parameter == 235 || (int)parameter == 306 || (int)parameter == kCGLCPSurfaceWindowNumber)
            ctx->win_number = value[0];
        break;
    }
    pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

CGLError CGLGetParameter(CGLContextObj context, CGLContextParameter parameter,
                         int *value)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!value)
        return kCGLBadAddress;
    if (!ctx) {
        *value = 0;
        return kCGLNoError;
    }
    pthread_mutex_lock(&ctx->lock);
    switch ((int)parameter) {
    case kCGLCPSwapInterval:       value[0] = ctx->swap_interval; break;
    case kCGLCPSurfaceOpacity:     value[0] = ctx->surface_opacity; break;
    case kCGLCPSurfaceBackingSize: value[0] = ctx->fb_w; value[1] = ctx->fb_h; break;
    case kCGLCPSurfaceHidden:      value[0] = ctx->surface_hidden; break;
    default:                       value[0] = 0; break;
    }
    pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

CGLError CGLFlushDrawable(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx)
        return kCGLBadContext;
    pthread_mutex_lock(&ctx->lock);
    if (tls_current_ctx == ctx) {
        typedef void (*PFN_glFlush)(void);
        PFN_glFlush fn = (PFN_glFlush)_eden_gl_resolve("glFlush");
        if (fn)
            fn();
    }
    ctx->flush_seq++;
    pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

void CGLUseShaders(void *context)
{
    (void)context;
}

CGLError CGLTexImageIOSurface2D(CGLContextObj ctx, unsigned int target,
                                unsigned int internal_format,
                                int width, int height,
                                unsigned int format, unsigned int type,
                                void *ioSurface, unsigned int plane)
{
    if (!ctx || !ioSurface || width <= 0 || height <= 0)
        return kCGLBadValue;

    typedef int (*PFN_IOSurfaceLock)(void *, uint32_t, uint32_t *);
    typedef int (*PFN_IOSurfaceUnlock)(void *, uint32_t, uint32_t *);
    typedef void *(*PFN_IOSurfaceGetBaseAddressOfPlane)(void *, size_t);
    typedef void (*PFN_glTexImage2D)(unsigned int, int, int, int, int, int,
                                     unsigned int, unsigned int, const void *);

    PFN_IOSurfaceLock fn_lock = (PFN_IOSurfaceLock)dlsym(RTLD_DEFAULT, "IOSurfaceLock");
    PFN_IOSurfaceUnlock fn_unlock = (PFN_IOSurfaceUnlock)dlsym(RTLD_DEFAULT, "IOSurfaceUnlock");
    PFN_IOSurfaceGetBaseAddressOfPlane fn_base =
        (PFN_IOSurfaceGetBaseAddressOfPlane)dlsym(RTLD_DEFAULT, "IOSurfaceGetBaseAddressOfPlane");
    PFN_glTexImage2D fn_tex2d = (PFN_glTexImage2D)_eden_gl_resolve("glTexImage2D");

    if (!fn_tex2d)
        return kCGLBadState;

    void *pixels = NULL;
    if (fn_lock && fn_base && fn_unlock) {
        fn_lock(ioSurface, 1u /* kIOSurfaceLockReadOnly */, NULL);
        pixels = fn_base(ioSurface, (size_t)plane);
        fn_tex2d(target, 0, (int)internal_format, width, height, 0, format, type, pixels);
        fn_unlock(ioSurface, 1u, NULL);
    } else {
        fn_tex2d(target, 0, (int)internal_format, width, height, 0, format, type, NULL);
    }
    return kCGLNoError;
}

int CGLCopyContextFramebufferBGRA(void *context, uint32_t *dst,
                                  int dst_w, int dst_h, int dst_stride_px)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx || !dst || dst_w <= 0 || dst_h <= 0 || dst_stride_px < dst_w)
        return -1;
    pthread_mutex_lock(&ctx->lock);
    if (ctx->fb_w <= 0 || ctx->fb_h <= 0) {
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }

    int cw = (ctx->fb_w < dst_w) ? ctx->fb_w : dst_w;
    int ch = (ctx->fb_h < dst_h) ? ctx->fb_h : dst_h;
    uint32_t *tmp = (uint32_t *)malloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
    if (!tmp) {
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }

    EdenGLContext *prev = tls_current_ctx;
    int switched = 0;
    if (prev != ctx) {
        eglBindAPI(EGL_OPENGL_API);
        if (!eglMakeCurrent(ctx->egl_dpy, ctx->egl_surface, ctx->egl_surface, ctx->egl_ctx)) {
            free(tmp);
            pthread_mutex_unlock(&ctx->lock);
            return -1;
        }
        switched = 1;
    }

    typedef void (*PFN_glPixelStorei)(unsigned int, int);
    typedef void (*PFN_glReadPixels)(int, int, int, int, unsigned int, unsigned int, void *);
    PFN_glPixelStorei fn_ps = (PFN_glPixelStorei)_eden_gl_resolve("glPixelStorei");
    PFN_glReadPixels fn_rp = (PFN_glReadPixels)_eden_gl_resolve("glReadPixels");
    if (fn_ps)
        fn_ps(EDEN_GL_PACK_ALIGNMENT, 4);
    if (fn_rp)
        fn_rp(0, 0, cw, ch, EDEN_GL_BGRA, EDEN_GL_UNSIGNED_INT_8_8_8_8_REV, tmp);

    if (switched) {
        if (prev)
            eglMakeCurrent(prev->egl_dpy, prev->egl_surface, prev->egl_surface, prev->egl_ctx);
        else
            eglMakeCurrent(ctx->egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }

    /* OpenGL framebuffer is bottom-up; IOSurface is top-down. */
    for (int y = 0; y < ch; y++) {
        int src_y = ch - 1 - y;
        memcpy(dst + (size_t)y * (size_t)dst_stride_px,
               tmp + (size_t)src_y * (size_t)cw,
               (size_t)cw * sizeof(uint32_t));
    }
    free(tmp);
    pthread_mutex_unlock(&ctx->lock);
    return 0;
}
