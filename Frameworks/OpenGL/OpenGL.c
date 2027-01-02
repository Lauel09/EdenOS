/* SPDX-License-Identifier: MPL-2.0
 * OpenGL.c -- Thin Apple CGL / OpenGL.framework ABI wrapper over upstream
 * Mesa 3D (MIT) EGL surfaceless + Gallium Zink (over EdenOS's unified
 * Vulkan 1.3 ICD loader /usr/lib/libvulkan.1.dylib: Venus -> Lavapipe ->
 * SwiftShader) with automatic softpipe fallback and zero-copy IOSurface
 * VirtIO blob external-memory import.
 *
 * Zero hand-rolled rasterizer or shader parser: all GL 2.1 / 3.3 Core Profile
 * shader compilation, rasterization, depth testing, blending, FBOs, and
 * instanced drawing execute inside upstream Mesa.
 */
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <pthread.h>
#include <dlfcn.h>

#include "CGLTypes.h"
#include "CGLRenderers.h"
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
#ifndef EGL_LINUX_DMA_BUF_EXT
#define EGL_LINUX_DMA_BUF_EXT 0x3270
#endif

#define EDEN_GL_BGRA                      0x80E1u
#define EDEN_GL_UNSIGNED_INT_8_8_8_8_REV  0x8367u
#define EDEN_GL_PACK_ALIGNMENT            0x0D05u
#define EDEN_GL_UNPACK_ROW_LENGTH         0x0CF2u
#define EDEN_GL_UNPACK_SKIP_ROWS          0x0CF3u
#define EDEN_GL_UNPACK_SKIP_PIXELS        0x0CF4u
#define EDEN_GL_UNPACK_ALIGNMENT          0x0CF5u

typedef struct EdenGLIOSurfaceVirtIOInfo {
    uint32_t virtio_res_id;
    uint32_t flags;
    uint64_t blob_id;
    uint64_t host_shm_offset;
    uint64_t last_fence_seq;
} EdenGLIOSurfaceVirtIOInfo;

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

typedef struct EdenGLIOSurfaceBinding {
    unsigned int tex_id;
    unsigned int target;
    void *ioSurface;
    int width;
    int height;
    unsigned int format;
    unsigned int type;
    unsigned int plane;
    unsigned int fbo_id;
    int dirty;
} EdenGLIOSurfaceBinding;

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
    uint32_t enable_mask;
    int virtual_screen;
    uint32_t flush_seq;
    EdenGLIOSurfaceBinding *iosurf_bindings;
    size_t iosurf_count;
    size_t iosurf_cap;
    unsigned int iosurf_read_fbo;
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

static int eden_vk_icd_is_hardware(void)
{
    const char *gpu_env = getenv("EDEN_GPU");
    if (gpu_env && (strcmp(gpu_env, "off") == 0 || strcmp(gpu_env, "0") == 0))
        return 0;

    typedef int (*PFN_is_hardware)(void);
    static void *s_vk_handle = NULL;
    PFN_is_hardware fn =
        (PFN_is_hardware)dlsym(RTLD_DEFAULT, "eden_vk_loader_is_hardware");
    if (!fn) {
        if (!s_vk_handle)
            s_vk_handle = dlopen("/usr/lib/libvulkan.1.dylib", RTLD_LAZY | RTLD_LOCAL);
        if (s_vk_handle)
            fn = (PFN_is_hardware)dlsym(s_vk_handle, "eden_vk_loader_is_hardware");
    }
    if (fn)
        return fn() != 0 ? 1 : 0;
    return 0;
}

static EGLDisplay eden_ensure_egl_display(void)
{
    pthread_mutex_lock(&g_egl_init_lock);
    if (g_egl_initialized && g_egl_display != EGL_NO_DISPLAY) {
        EGLDisplay d = g_egl_display;
        pthread_mutex_unlock(&g_egl_init_lock);
        return d;
    }

    /* Use Mesa Zink whenever a hardware Vulkan ICD is active (discovered via
     * IORegistry EdenGPUAccelerator in libvulkan.1.dylib); otherwise select
     * Mesa softpipe directly (SwiftShader lacks Zink's base logicOp
     * requirement and is rejected by Zink's choose_pdev unless software mode
     * is forced, while softpipe provides full OpenGL 3.3 Core without error). */
    const char *user_drv = getenv("GALLIUM_DRIVER");
    int forced_default = 0;
    int has_hw_vk = eden_vk_icd_is_hardware();
    if (!user_drv || !user_drv[0]) {
        if (has_hw_vk) {
            setenv("GALLIUM_DRIVER", "zink", 1);
        } else {
            setenv("GALLIUM_DRIVER", "softpipe", 1);
            if (!getenv("LIBGL_ALWAYS_SOFTWARE"))
                setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
        }
        forced_default = 1;
    } else if (strcmp(user_drv, "zink") == 0 && !has_hw_vk) {
        const char *user_sw = getenv("LIBGL_ALWAYS_SOFTWARE");
        if (!user_sw || !user_sw[0])
            setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
    }

    EGLDisplay dpy = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
    EGLint maj = 0, min = 0;
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, &maj, &min)) {
        if (forced_default && has_hw_vk) {
            /* Graceful fallback to Mesa softpipe if hardware Zink init fails. */
            setenv("GALLIUM_DRIVER", "softpipe", 1);
            if (!getenv("LIBGL_ALWAYS_SOFTWARE"))
                setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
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
    int has_hw = eden_vk_icd_is_hardware();
    int want_accel = 0;
    int color_size = 32;
    int alpha_size = 8;
    int depth_size = 24;
    int stencil_size = 8;
    /* macOS CGL defaults to Legacy (2.1) when kCGLPFAOpenGLProfile is omitted. */
    int profile = kCGLOGLPVersion_Legacy;

    if (attributes) {
        for (int i = 0; attributes[i] != 0 && i < 128; i++) {
            uint32_t a = attributes[i];
            if (a == kCGLPFAColorSize)          color_size = (int)attributes[++i];
            else if (a == kCGLPFAAlphaSize)     alpha_size = (int)attributes[++i];
            else if (a == kCGLPFADepthSize)     depth_size = (int)attributes[++i];
            else if (a == kCGLPFAStencilSize)   stencil_size = (int)attributes[++i];
            else if (a == kCGLPFAOpenGLProfile) profile = (int)attributes[++i];
            else if (a == kCGLPFAAccelerated || a == kCGLPFAAcceleratedCompute) {
                want_accel = 1;
            }
            else if (a == kCGLPFASampleBuffers || a == kCGLPFASamples ||
                     a == kCGLPFADisplayMask || a == kCGLPFAAccumSize ||
                     a == kCGLPFAAuxBuffers || a == kCGLPFARendererID) {
                i++;
            }
        }
    }
    if (want_accel && !has_hw) {
        *pixelFormatp = NULL;
        if (numberOfScreensp)
            *numberOfScreensp = 0;
        return kCGLNoError;
    }

    EdenGLPixelFormat *pf = (EdenGLPixelFormat *)calloc(1, sizeof(*pf));
    if (!pf)
        return kCGLBadAlloc;
    pf->refcount = 1;
    pf->color_size = color_size;
    pf->alpha_size = alpha_size;
    pf->depth_size = depth_size;
    pf->stencil_size = stencil_size;
    pf->double_buffer = 1;
    pf->accelerated = has_hw;
    pf->profile = profile;

    *pixelFormatp = (CGLPixelFormatObj)pf;
    if (numberOfScreensp)
        *numberOfScreensp = 1;
    return kCGLNoError;
}

/* =========================================================================
 * Legacy CGL renderer information and context update APIs.
 * Renderer metadata is queried from the live EGL/OpenGL backend exposed by
 * this framework; CGLUpdateContext validates and rebinds an attached context.
 * ========================================================================= */
typedef struct EdenCGLRendererEntry {
    int online;
    int accelerated;
    int compliant;
    int offscreen;
    int window;
    int backing_store;
    int robust;
    int mp_safe;
    int multi_screen;
    int full_screen;
    int buffer_modes;
    int color_modes;
    int accum_modes;
    int depth_modes;
    int stencil_modes;
    int max_aux_buffers;
    int max_sample_buffers;
    int max_samples;
    int sample_modes;
    int sample_alpha;
    int renderer_id;
    int major_version;
    int vertex_programmable;
    int fragment_programmable;
    int accelerated_compute;
    uint64_t video_memory;
    uint64_t texture_memory;
    unsigned int display_mask;
    unsigned int registry_id_low;
    unsigned int registry_id_high;
    int removable;
} EdenCGLRendererEntry;

struct _CGLRendererInfoObject {
    int count;
    unsigned int displayMask;
    EdenCGLRendererEntry *entries;
};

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
    case kCGLPFAAccelerated:         *valuep = pf ? pf->accelerated : 0; break;
    case kCGLPFAOpenGLProfile:       *valuep = pf ? pf->profile : kCGLOGLPVersion_Legacy; break;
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
    int profile = pf ? pf->profile : kCGLOGLPVersion_Legacy;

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
    /* macOS defaults: rasterization (bit 2) and display list optimization (bit 5) enabled. */
    ctx->enable_mask = (1u << 2) | (1u << 5);
    ctx->virtual_screen = 0;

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
        pthread_mutex_lock(&ctx->lock);
        if (tls_current_ctx == ctx) {
            eglMakeCurrent(ctx->egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            tls_current_ctx = NULL;
        }
        if (ctx->egl_ctx != EGL_NO_CONTEXT) {
            eglDestroyContext(ctx->egl_dpy, ctx->egl_ctx);
            ctx->egl_ctx = EGL_NO_CONTEXT;
        }
        if (ctx->egl_surface != EGL_NO_SURFACE) {
            eglDestroySurface(ctx->egl_dpy, ctx->egl_surface);
            ctx->egl_surface = EGL_NO_SURFACE;
        }
        ctx->fb_w = 0;
        ctx->fb_h = 0;
        if (ctx->iosurf_bindings) {
            typedef void (*PFN_CFRelease)(const void *);
            PFN_CFRelease fn_release = (PFN_CFRelease)dlsym(RTLD_DEFAULT, "CFRelease");
            for (size_t i = 0; i < ctx->iosurf_count; i++) {
                if (ctx->iosurf_bindings[i].ioSurface && fn_release)
                    fn_release(ctx->iosurf_bindings[i].ioSurface);
            }
            free(ctx->iosurf_bindings);
            ctx->iosurf_bindings = NULL;
            ctx->iosurf_count = 0;
            ctx->iosurf_cap = 0;
        }
        pthread_mutex_unlock(&ctx->lock);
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

CGLError CGLUpdateContext(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx)
        return kCGLBadContext;
    if (ctx->win_number == 0 && ctx->pf == NULL)
        return kCGLBadDrawable;
    pthread_mutex_lock(&ctx->lock);
    if (ctx->win_number == 0) {
        pthread_mutex_unlock(&ctx->lock);
        return kCGLBadDrawable;
    }
    eglBindAPI(EGL_OPENGL_API);
    if (!eglMakeCurrent(ctx->egl_dpy, ctx->egl_surface, ctx->egl_surface, ctx->egl_ctx)) {
        pthread_mutex_unlock(&ctx->lock);
        return kCGLBadContext;
    }
    if (ctx->fb_w > 0 && ctx->fb_h > 0)
        _eden_gl_ensure_fb(ctx, ctx->fb_w, ctx->fb_h);
    pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

typedef const unsigned char *(*eden_gl_get_string_fn)(unsigned int);
typedef void (*eden_gl_get_integer_v_fn)(unsigned int, int *);

#define EDEN_GL_RENDERER                 0x1F01u
#define EDEN_GL_VENDOR                   0x1F00u
#define EDEN_GL_VERSION                  0x1F02u
#define EDEN_GL_EXTENSIONS               0x1F03u
#define EDEN_GL_MAX_TEXTURE_SIZE         0x0D33u
#define EDEN_GL_MAX_SAMPLES              0x8D57u
#define EDEN_GL_MAX_RENDERBUFFER_SIZE    0x84E8u
#define EDEN_GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX 0x9047u
#define EDEN_GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX 0x9048u

static int eden_gl_contains_ci(const char *haystack, const char *needle)
{
    if (haystack == NULL || needle == NULL || needle[0] == '\0') {
        return 0;
    }
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p != '\0'; p++) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0' &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            return 1;
        }
    }
    return 0;
}

static int eden_egl_config_int(EGLDisplay dpy, EGLConfig cfg, EGLint attr, int fallback)
{
    EGLint v = fallback;
    if (dpy == EGL_NO_DISPLAY || cfg == NULL || !eglGetConfigAttrib(dpy, cfg, attr, &v)) {
        return fallback;
    }
    return (int)v;
}

static int eden_cgl_depth_mode_bit(int bits)
{
    switch (bits) {
    case 0: return kCGL0Bit;
    case 1: return kCGL1Bit;
    case 2: return kCGL2Bit;
    case 3: return kCGL3Bit;
    case 4: return kCGL4Bit;
    case 5: return kCGL5Bit;
    case 6: return kCGL6Bit;
    case 8: return kCGL8Bit;
    case 10: return kCGL10Bit;
    case 12: return kCGL12Bit;
    case 16: return kCGL16Bit;
    case 24: return kCGL24Bit;
    case 32: return kCGL32Bit;
    case 48: return kCGL48Bit;
    case 64: return kCGL64Bit;
    case 96: return kCGL96Bit;
    case 128: return kCGL128Bit;
    default: return 0;
    }
}

static int eden_cgl_color_mode_bit(int r, int g, int b, int a)
{
    if (r == 8 && g == 8 && b == 8) {
        if (a == 8) return kCGLARGB8888Bit;
        if (a == 0) return kCGLRGB888Bit;
    } else if (r == 4 && g == 4 && b == 4) {
        if (a == 4) return kCGLARGB4444Bit;
        if (a == 0) return kCGLRGB444Bit;
    } else if (r == 5 && g == 5 && b == 5) {
        if (a == 8) return kCGLRGB555A8Bit;
        if (a == 1) return kCGLARGB1555Bit;
        if (a == 0) return kCGLRGB555Bit;
    } else if (r == 5 && g == 6 && b == 5) {
        if (a == 8) return kCGLRGB565A8Bit;
        if (a == 0) return kCGLRGB565Bit;
    } else if (r == 10 && g == 10 && b == 10) {
        if (a == 2) return kCGLARGB2101010Bit;
        if (a == 0) return kCGLRGB101010Bit;
        if (a == 8) return kCGLRGB101010_A8Bit;
    } else if (r == 12 && g == 12 && b == 12) {
        if (a == 12) return kCGLARGB12121212Bit;
        if (a == 0) return kCGLRGB121212Bit;
    } else if (r == 16 && g == 16 && b == 16) {
        if (a == 16) return kCGLRGBA16161616Bit;
        if (a == 0) return kCGLRGB161616Bit;
    }
    return 0;
}

static int eden_egl_query_renderer(EGLDisplay dpy, EGLConfig cfg,
                                   EdenCGLRendererEntry *entry)
{
    memset(entry, 0, sizeof(*entry));
    if (dpy == EGL_NO_DISPLAY || cfg == NULL) {
        return 0;
    }
    entry->online = 1;
    entry->compliant =
        eden_egl_config_int(dpy, cfg, EGL_CONFIG_CAVEAT, EGL_NONE) == EGL_NONE ? 1 : 0;
    EGLint surface_type = eden_egl_config_int(dpy, cfg, EGL_SURFACE_TYPE, 0);
    entry->offscreen =
        (surface_type & (EGL_PBUFFER_BIT | EGL_PIXMAP_BIT)) ? 1 : 0;
    entry->window = (surface_type & EGL_WINDOW_BIT) ? 1 : 0;
    int red_size = eden_egl_config_int(dpy, cfg, EGL_RED_SIZE, 0);
    int green_size = eden_egl_config_int(dpy, cfg, EGL_GREEN_SIZE, 0);
    int blue_size = eden_egl_config_int(dpy, cfg, EGL_BLUE_SIZE, 0);
    int alpha_size = eden_egl_config_int(dpy, cfg, EGL_ALPHA_SIZE, 0);
    int depth_size = eden_egl_config_int(dpy, cfg, EGL_DEPTH_SIZE, 0);
    int stencil_size = eden_egl_config_int(dpy, cfg, EGL_STENCIL_SIZE, 0);
    entry->max_sample_buffers =
        eden_egl_config_int(dpy, cfg, EGL_SAMPLE_BUFFERS, 0);
    entry->max_samples = eden_egl_config_int(dpy, cfg, EGL_SAMPLES, 0);
    entry->buffer_modes = kCGLMonoscopicBit;
    if (surface_type & EGL_WINDOW_BIT) {
        entry->buffer_modes |= kCGLDoubleBufferBit;
    }
    if (surface_type & (EGL_PBUFFER_BIT | EGL_PIXMAP_BIT)) {
        entry->buffer_modes |= kCGLSingleBufferBit;
    }
    entry->color_modes = eden_cgl_color_mode_bit(red_size, green_size, blue_size, alpha_size);
    entry->depth_modes = eden_cgl_depth_mode_bit(depth_size);
    entry->stencil_modes = eden_cgl_depth_mode_bit(stencil_size);
    entry->accum_modes = 0; /* EGL configs expose no accumulation-buffer attributes. */
    entry->sample_modes =
        (entry->max_samples > 0) ? kCGLMultisampleBit : 0;
    entry->sample_alpha =
        (entry->max_samples > 0 && alpha_size > 0) ? 1 : 0;
    entry->display_mask = 1u;

    EGLint ctx_attr[] = {
        EGL_CONTEXT_MAJOR_VERSION, 2,
        EGL_CONTEXT_MINOR_VERSION, 1,
        EGL_NONE
    };
    EGLContext ectx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
    if (ectx == EGL_NO_CONTEXT) {
        ectx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, NULL);
    }
    if (ectx == EGL_NO_CONTEXT) {
        return 0;
    }
    EGLSurface surf = eden_create_pbuffer(dpy, cfg, 1, 1);
    if (surf == EGL_NO_SURFACE) {
        eglDestroyContext(dpy, ectx);
        return 0;
    }
    EdenGLContext *prev = tls_current_ctx;
    if (!eglMakeCurrent(dpy, surf, surf, ectx)) {
        eglDestroySurface(dpy, surf);
        eglDestroyContext(dpy, ectx);
        return 0;
    }

    eden_gl_get_string_fn get_string =
        (eden_gl_get_string_fn)_eden_gl_resolve("glGetString");
    eden_gl_get_integer_v_fn get_integer_v =
        (eden_gl_get_integer_v_fn)_eden_gl_resolve("glGetIntegerv");
    const char *renderer = NULL;
    const char *vendor = NULL;
    const char *version = NULL;
    const char *extensions = NULL;
    if (get_string != NULL) {
        renderer = (const char *)get_string(EDEN_GL_RENDERER);
        vendor = (const char *)get_string(EDEN_GL_VENDOR);
        version = (const char *)get_string(EDEN_GL_VERSION);
        extensions = (const char *)get_string(EDEN_GL_EXTENSIONS);
    }
    (void)vendor;
    int major = 0, minor = 0;
    if (version != NULL) {
        if (sscanf(version, "%d.%d", &major, &minor) != 2) {
            major = 0;
            minor = 0;
        }
    }
    entry->major_version = major;
    int software = eden_gl_contains_ci(renderer, "softpipe") ||
                   eden_gl_contains_ci(renderer, "llvmpipe") ||
                   eden_gl_contains_ci(renderer, "lavapipe") ||
                   eden_gl_contains_ci(renderer, "swiftshader") ||
                   eden_gl_contains_ci(renderer, "swrast") ||
                   eden_gl_contains_ci(renderer, "software");
    if (software) {
        /* Mesa software rasterizers are exposed as CGL's generic renderer. */
        entry->renderer_id = kCGLRendererGenericFloatID;
        entry->accelerated = 0;
    } else {
        entry->renderer_id = 0;
        entry->accelerated = 1;
    }
    /* EGL/GL exposes no source for these capability bits: report unavailable. */
    entry->backing_store = 0;
    entry->robust = 0;
    entry->mp_safe = 0;
    entry->multi_screen = 0;
    entry->full_screen = 0;
    entry->max_aux_buffers = 0;
    entry->vertex_programmable = (major >= 2) ? 1 : 0;
    entry->fragment_programmable = (major >= 2) ? 1 : 0;
    entry->accelerated_compute =
        (major > 4 || (major == 4 && minor >= 3) ||
         eden_gl_contains_ci(extensions, "GL_ARB_compute_shader")) ? 1 : 0;
    if (get_integer_v != NULL) {
        int max_samples = 0;
        get_integer_v(EDEN_GL_MAX_SAMPLES, &max_samples);
        if (max_samples > entry->max_samples) {
            entry->max_samples = max_samples;
        }
    }
    if (entry->max_samples > 0) {
        entry->max_sample_buffers = 1;
        entry->sample_modes = kCGLMultisampleBit;
        entry->sample_alpha = (alpha_size > 0) ? 1 : 0;
    } else {
        entry->max_sample_buffers = 0;
        entry->sample_modes = 0;
        entry->sample_alpha = 0;
    }
    if (extensions != NULL &&
        eden_gl_contains_ci(extensions, "GL_NVX_gpu_memory_info") &&
        get_integer_v != NULL) {
        int dedicated_kb = 0;
        int available_kb = 0;
        get_integer_v(EDEN_GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX, &dedicated_kb);
        get_integer_v(EDEN_GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &available_kb);
        if (dedicated_kb > 0) {
            entry->video_memory = (uint64_t)dedicated_kb * 1024ULL;
        }
        if (available_kb > 0) {
            entry->texture_memory = (uint64_t)available_kb * 1024ULL;
        }
    }
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(dpy, surf);
    eglDestroyContext(dpy, ectx);
    if (prev != NULL && prev->egl_dpy != EGL_NO_DISPLAY) {
        eglBindAPI(EGL_OPENGL_API);
        (void)eglMakeCurrent(prev->egl_dpy, prev->egl_surface, prev->egl_surface,
                             prev->egl_ctx);
    }
    return 1;
}

CGLError CGLQueryRendererInfo(unsigned int display_mask, CGLRendererInfoObj *rend, int *nrend)
{
    if (!rend || !nrend)
        return kCGLBadAddress;
    *rend = NULL;
    *nrend = 0;
    if (display_mask == 0 || (display_mask != 0xFFFFFFFFu && (display_mask & 1u) == 0))
        return kCGLBadDisplay;
    EGLDisplay dpy = eden_ensure_egl_display();
    if (dpy == EGL_NO_DISPLAY)
        return kCGLBadDisplay;
    eglBindAPI(EGL_OPENGL_API);
    const EGLint cfg_attr[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
        EGL_NONE
    };
    EGLConfig cfgs[64];
    EGLint num_cfg = 0;
    if (!eglChooseConfig(dpy, cfg_attr, cfgs, 64, &num_cfg) || num_cfg < 1)
        return kCGLBadDisplay;
    EGLConfig cfg = cfgs[0];
    /* Prefer a config that actually carries the depth/color buffers a CGL
     * renderer description reports; fall back to the first conforming config. */
    for (EGLint i = 0; i < num_cfg && i < 64; i++) {
        int r = eden_egl_config_int(dpy, cfgs[i], EGL_RED_SIZE, 0);
        int g = eden_egl_config_int(dpy, cfgs[i], EGL_GREEN_SIZE, 0);
        int b = eden_egl_config_int(dpy, cfgs[i], EGL_BLUE_SIZE, 0);
        int d = eden_egl_config_int(dpy, cfgs[i], EGL_DEPTH_SIZE, 0);
        if (r >= 8 && g >= 8 && b >= 8 && d >= 24) {
            cfg = cfgs[i];
            break;
        }
    }
    CGLRendererInfoObj info = (CGLRendererInfoObj)calloc(1, sizeof(*info));
    if (!info)
        return kCGLBadAlloc;
    info->entries = (EdenCGLRendererEntry *)calloc(1, sizeof(*info->entries));
    if (!info->entries) {
        free(info);
        return kCGLBadAlloc;
    }
    if (!eden_egl_query_renderer(dpy, cfg, &info->entries[0])) {
        free(info->entries);
        free(info);
        return kCGLBadDisplay;
    }
    info->count = 1;
    info->displayMask = display_mask;
    info->entries[0].display_mask = display_mask;
    *rend = info;
    *nrend = info->count;
    return kCGLNoError;
}

CGLError CGLDestroyRendererInfo(CGLRendererInfoObj rend)
{
    if (!rend)
        return kCGLBadRendererInfo;
    free(rend->entries);
    free(rend);
    return kCGLNoError;
}

CGLError CGLDescribeRenderer(CGLRendererInfoObj rend, int rend_num,
                             CGLRendererProperty prop, int *value)
{
    if (!rend || !rend->entries)
        return kCGLBadRendererInfo;
    if (rend_num < 0 || rend_num >= rend->count)
        return kCGLBadValue;
    const EdenCGLRendererEntry *entry = &rend->entries[rend_num];

    int result = 0;
    switch (prop) {
    case kCGLRPRendererCount:
        result = rend->count;
        break;
    case kCGLRPRendererID:
        result = entry->renderer_id;
        break;
    case kCGLRPAccelerated:
        result = entry->accelerated;
        break;
    case kCGLRPOnline:
        result = entry->online;
        break;
    case kCGLRPCompliant:
        result = entry->compliant;
        break;
    case kCGLRPWindow:
        result = entry->window;
        break;
    case kCGLRPOffScreen:
        result = entry->offscreen;
        break;
    case kCGLRPBackingStore:
        result = entry->backing_store;
        break;
    case kCGLRPRobust:
        result = entry->robust;
        break;
    case kCGLRPMPSafe:
        result = entry->mp_safe;
        break;
    case kCGLRPMultiScreen:
        result = entry->multi_screen;
        break;
    case kCGLRPFullScreen:
        result = entry->full_screen;
        break;
    case kCGLRPDisplayMask:
        result = (int)entry->display_mask;
        break;
    case kCGLRPBufferModes:
        result = entry->buffer_modes;
        break;
    case kCGLRPColorModes:
        result = entry->color_modes;
        break;
    case kCGLRPAccumModes:
        result = entry->accum_modes;
        break;
    case kCGLRPDepthModes:
        result = entry->depth_modes;
        break;
    case kCGLRPStencilModes:
        result = entry->stencil_modes;
        break;
    case kCGLRPMaxAuxBuffers:
        result = entry->max_aux_buffers;
        break;
    case kCGLRPMaxSampleBuffers:
        result = entry->max_sample_buffers;
        break;
    case kCGLRPMaxSamples:
        result = entry->max_samples;
        break;
    case kCGLRPSampleModes:
        result = entry->sample_modes;
        break;
    case kCGLRPSampleAlpha:
        result = entry->sample_alpha;
        break;
    case kCGLRPVideoMemory:
        result = entry->video_memory > INT_MAX ? INT_MAX : (int)entry->video_memory;
        break;
    case kCGLRPTextureMemory:
        result = entry->texture_memory > INT_MAX ? INT_MAX : (int)entry->texture_memory;
        break;
    case kCGLRPVideoMemoryMegabytes:
        result = entry->video_memory > (uint64_t)INT_MAX * 1024ULL
                     ? INT_MAX
                     : (int)(entry->video_memory / (1024ULL * 1024ULL));
        break;
    case kCGLRPTextureMemoryMegabytes:
        result = entry->texture_memory > (uint64_t)INT_MAX * 1024ULL
                     ? INT_MAX
                     : (int)(entry->texture_memory / (1024ULL * 1024ULL));
        break;
    case kCGLRPGPUVertProcCapable:
        result = entry->vertex_programmable;
        break;
    case kCGLRPGPUFragProcCapable:
        result = entry->fragment_programmable;
        break;
    case kCGLRPAcceleratedCompute:
        result = entry->accelerated_compute;
        break;
    case kCGLRPMajorGLVersion:
        result = entry->major_version;
        break;
    case kCGLRPRegistryIDLow:
        result = (int)entry->registry_id_low;
        break;
    case kCGLRPRegistryIDHigh:
        result = (int)entry->registry_id_high;
        break;
    case kCGLRPRemovable:
        result = entry->removable;
        break;
    default:
        return kCGLBadProperty;
    }
    if (value)
        *value = result;
    return kCGLNoError;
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

CGLPixelFormatObj CGLGetPixelFormat(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx)
        return NULL;
    return (CGLPixelFormatObj)ctx->pf;
}

static int eden_cgl_enable_bit(CGLContextEnable pname)
{
    switch ((int)pname) {
    case kCGLCESwapRectangle:           return 0;
    case kCGLCESwapLimit:               return -2;
    case kCGLCERasterization:           return 2;
    case kCGLCEStateValidation:         return 3;
    case kCGLCESurfaceBackingSize:      return 4;
    case kCGLCEDisplayListOptimization: return 5;
    case kCGLCEMPEngine:                return 6;
    case kCGLCECrashOnRemovedFunctions: return 7;
    default:                            return -1;
    }
}

CGLError CGLEnable(CGLContextObj context, CGLContextEnable pname)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx)
        return kCGLBadContext;
    int bit = eden_cgl_enable_bit(pname);
    if (bit >= 0) {
        pthread_mutex_lock(&ctx->lock);
        ctx->enable_mask |= (1u << bit);
        pthread_mutex_unlock(&ctx->lock);
    }
    return kCGLNoError;
}

CGLError CGLDisable(CGLContextObj context, CGLContextEnable pname)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx)
        return kCGLBadContext;
    int bit = eden_cgl_enable_bit(pname);
    if (bit >= 0) {
        pthread_mutex_lock(&ctx->lock);
        ctx->enable_mask &= ~(1u << bit);
        pthread_mutex_unlock(&ctx->lock);
    }
    return kCGLNoError;
}

CGLError CGLIsEnabled(CGLContextObj context, CGLContextEnable pname, int *enable)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx)
        return kCGLBadContext;
    if (!enable)
        return kCGLBadAddress;
    int bit = eden_cgl_enable_bit(pname);
    if (bit >= 0) {
        pthread_mutex_lock(&ctx->lock);
        *enable = (ctx->enable_mask & (1u << bit)) ? 1 : 0;
        pthread_mutex_unlock(&ctx->lock);
        return kCGLNoError;
    }
    *enable = 0;
    if (bit == -2)
        return kCGLNoError;
    return kCGLBadEnumeration;
}

CGLError CGLSetVirtualScreen(CGLContextObj context, int screen)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx)
        return kCGLBadContext;
    if (screen < 0 || screen >= 1)
        return kCGLBadValue;
    pthread_mutex_lock(&ctx->lock);
    ctx->virtual_screen = screen;
    pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

CGLError CGLGetVirtualScreen(CGLContextObj context, int *screen)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx)
        return kCGLBadContext;
    if (!screen)
        return kCGLBadAddress;
    pthread_mutex_lock(&ctx->lock);
    *screen = ctx->virtual_screen;
    pthread_mutex_unlock(&ctx->lock);
    return kCGLNoError;
}

void _eden_gl_flush_iosurfaces(void);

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
    if (tls_current_ctx == ctx)
        _eden_gl_flush_iosurfaces();
    return kCGLNoError;
}

void CGLUseShaders(void *context)
{
    (void)context;
}

static int g_last_iosurface_zero_copy = 0;

static void eden_gl_iosurface_register_locked(EdenGLContext *ectx, unsigned int target,
                                              int width, int height,
                                              unsigned int format, unsigned int type,
                                              void *ioSurface, unsigned int plane)
{
    typedef void (*PFN_glGetIntegerv)(unsigned int, int *);
    typedef const void *(*PFN_CFRetain)(const void *);
    typedef void (*PFN_CFRelease)(const void *);
    PFN_glGetIntegerv fn_getiv = (PFN_glGetIntegerv)_eden_gl_resolve("glGetIntegerv");
    PFN_CFRetain fn_retain = (PFN_CFRetain)dlsym(RTLD_DEFAULT, "CFRetain");
    PFN_CFRelease fn_release = (PFN_CFRelease)dlsym(RTLD_DEFAULT, "CFRelease");
    if (!fn_getiv || !ioSurface)
        return;

    unsigned int binding_pname = (target == 0x84F5u /* GL_TEXTURE_RECTANGLE */)
        ? 0x84F6u /* GL_TEXTURE_BINDING_RECTANGLE */
        : 0x8069u /* GL_TEXTURE_BINDING_2D */;
    int tex_id = 0;
    fn_getiv(binding_pname, &tex_id);
    if (tex_id <= 0)
        return;

    for (size_t i = 0; i < ectx->iosurf_count; i++) {
        if (ectx->iosurf_bindings[i].tex_id == (unsigned int)tex_id) {
            if (ectx->iosurf_bindings[i].ioSurface != ioSurface) {
                if (fn_retain) fn_retain(ioSurface);
                if (ectx->iosurf_bindings[i].ioSurface && fn_release)
                    fn_release(ectx->iosurf_bindings[i].ioSurface);
                ectx->iosurf_bindings[i].ioSurface = ioSurface;
            }
            ectx->iosurf_bindings[i].target = target;
            ectx->iosurf_bindings[i].width = width;
            ectx->iosurf_bindings[i].height = height;
            ectx->iosurf_bindings[i].format = format;
            ectx->iosurf_bindings[i].type = type;
            ectx->iosurf_bindings[i].plane = plane;
            ectx->iosurf_bindings[i].dirty = (ectx->iosurf_bindings[i].fbo_id != 0) ? 1 : 0;
            return;
        }
    }

    if (ectx->iosurf_count == ectx->iosurf_cap) {
        size_t new_cap = ectx->iosurf_cap ? ectx->iosurf_cap * 2 : 16;
        EdenGLIOSurfaceBinding *nb = (EdenGLIOSurfaceBinding *)realloc(
            ectx->iosurf_bindings, new_cap * sizeof(EdenGLIOSurfaceBinding));
        if (!nb)
            return;
        ectx->iosurf_bindings = nb;
        ectx->iosurf_cap = new_cap;
    }

    if (fn_retain) fn_retain(ioSurface);
    EdenGLIOSurfaceBinding *b = &ectx->iosurf_bindings[ectx->iosurf_count++];
    b->tex_id = (unsigned int)tex_id;
    b->target = target;
    b->ioSurface = ioSurface;
    b->width = width;
    b->height = height;
    b->format = format;
    b->type = type;
    b->plane = plane;
    b->fbo_id = 0;
    b->dirty = 0;
}

static size_t eden_gl_bytes_per_pixel(unsigned int format, unsigned int type);

static void eden_gl_readback_binding_locked(EdenGLContext *ectx, EdenGLIOSurfaceBinding *b)
{
    if (!b || !b->dirty || !b->ioSurface || b->width <= 0 || b->height <= 0)
        return;

    typedef void (*PFN_glGenFramebuffers)(int, unsigned int *);
    typedef void (*PFN_glBindFramebuffer)(unsigned int, unsigned int);
    typedef void (*PFN_glFramebufferTexture2D)(unsigned int, unsigned int, unsigned int, unsigned int, int);
    typedef void (*PFN_glReadPixels)(int, int, int, int, unsigned int, unsigned int, void *);
    typedef void (*PFN_glPixelStorei)(unsigned int, int);
    typedef void (*PFN_glGetIntegerv)(unsigned int, int *);
    typedef void (*PFN_glBindBuffer)(unsigned int, unsigned int);
    typedef int (*PFN_IOSurfaceLock)(void *, uint32_t, uint32_t *);
    typedef int (*PFN_IOSurfaceUnlock)(void *, uint32_t, uint32_t *);
    typedef void *(*PFN_IOSurfaceGetBaseAddress)(void *);
    typedef size_t (*PFN_IOSurfaceGetBytesPerRow)(void *);
    typedef void *(*PFN_IOSurfaceGetBaseAddressOfPlane)(void *, size_t);
    typedef size_t (*PFN_IOSurfaceGetBytesPerRowOfPlane)(void *, size_t);

    PFN_glGenFramebuffers fn_gen_fbo = (PFN_glGenFramebuffers)_eden_gl_resolve("glGenFramebuffers");
    PFN_glBindFramebuffer fn_bind_fbo = (PFN_glBindFramebuffer)_eden_gl_resolve("glBindFramebuffer");
    PFN_glFramebufferTexture2D fn_fbo_tex = (PFN_glFramebufferTexture2D)_eden_gl_resolve("glFramebufferTexture2D");
    PFN_glReadPixels fn_read = (PFN_glReadPixels)_eden_gl_resolve("glReadPixels");
    PFN_glPixelStorei fn_ps = (PFN_glPixelStorei)_eden_gl_resolve("glPixelStorei");
    PFN_glGetIntegerv fn_getiv = (PFN_glGetIntegerv)_eden_gl_resolve("glGetIntegerv");
    PFN_glBindBuffer fn_bind_buf = (PFN_glBindBuffer)_eden_gl_resolve("glBindBuffer");

    PFN_IOSurfaceLock fn_lock = (PFN_IOSurfaceLock)dlsym(RTLD_DEFAULT, "IOSurfaceLock");
    PFN_IOSurfaceUnlock fn_unlock = (PFN_IOSurfaceUnlock)dlsym(RTLD_DEFAULT, "IOSurfaceUnlock");
    PFN_IOSurfaceGetBaseAddress fn_base_single = (PFN_IOSurfaceGetBaseAddress)dlsym(RTLD_DEFAULT, "IOSurfaceGetBaseAddress");
    PFN_IOSurfaceGetBytesPerRow fn_bpr_single = (PFN_IOSurfaceGetBytesPerRow)dlsym(RTLD_DEFAULT, "IOSurfaceGetBytesPerRow");
    PFN_IOSurfaceGetBaseAddressOfPlane fn_base = (PFN_IOSurfaceGetBaseAddressOfPlane)dlsym(RTLD_DEFAULT, "IOSurfaceGetBaseAddressOfPlane");
    PFN_IOSurfaceGetBytesPerRowOfPlane fn_bpr = (PFN_IOSurfaceGetBytesPerRowOfPlane)dlsym(RTLD_DEFAULT, "IOSurfaceGetBytesPerRowOfPlane");

    if (!fn_gen_fbo || !fn_bind_fbo || !fn_fbo_tex || !fn_read || !fn_lock || !fn_unlock)
        return;

    if (ectx->iosurf_read_fbo == 0)
        fn_gen_fbo(1, &ectx->iosurf_read_fbo);
    if (ectx->iosurf_read_fbo == 0)
        return;

    int prev_read_fbo = 0, prev_pbo = 0;
    int prev_row_len = 0, prev_align = 4, prev_skip_rows = 0, prev_skip_pixels = 0;
    if (fn_getiv) {
        fn_getiv(0x8CAAu /* GL_READ_FRAMEBUFFER_BINDING */, &prev_read_fbo);
        fn_getiv(0x88EDu /* GL_PIXEL_PACK_BUFFER_BINDING */, &prev_pbo);
        fn_getiv(0x0D02u /* GL_PACK_ROW_LENGTH */, &prev_row_len);
        fn_getiv(0x0D05u /* GL_PACK_ALIGNMENT */, &prev_align);
        fn_getiv(0x0D03u /* GL_PACK_SKIP_ROWS */, &prev_skip_rows);
        fn_getiv(0x0D04u /* GL_PACK_SKIP_PIXELS */, &prev_skip_pixels);
    }

    if (prev_pbo != 0 && fn_bind_buf)
        fn_bind_buf(0x88EBu /* GL_PIXEL_PACK_BUFFER */, 0);

    fn_bind_fbo(0x8CA8u /* GL_READ_FRAMEBUFFER */, ectx->iosurf_read_fbo);
    fn_fbo_tex(0x8CA8u /* GL_READ_FRAMEBUFFER */, 0x8CE0u /* GL_COLOR_ATTACHMENT0 */,
               b->target, b->tex_id, 0);

    if (fn_lock(b->ioSurface, 0u, NULL) == 0) {
        void *pixels = fn_base ? fn_base(b->ioSurface, (size_t)b->plane) : NULL;
        if (!pixels && b->plane == 0 && fn_base_single)
            pixels = fn_base_single(b->ioSurface);
        size_t bpr = fn_bpr ? fn_bpr(b->ioSurface, (size_t)b->plane) : 0;
        if (bpr == 0 && b->plane == 0 && fn_bpr_single)
            bpr = fn_bpr_single(b->ioSurface);
        size_t bpp = eden_gl_bytes_per_pixel(b->format, b->type);
        if (pixels && bpr >= (size_t)b->width * bpp && bpp > 0) {
            if (fn_ps) {
                fn_ps(0x0D05u /* GL_PACK_ALIGNMENT */, 1);
                fn_ps(0x0D03u /* GL_PACK_SKIP_ROWS */, 0);
                fn_ps(0x0D04u /* GL_PACK_SKIP_PIXELS */, 0);
                fn_ps(0x0D02u /* GL_PACK_ROW_LENGTH */, (bpr % bpp == 0) ? (int)(bpr / bpp) : 0);
            }
            if ((bpr % bpp) == 0) {
                fn_read(0, 0, b->width, b->height, b->format, b->type, pixels);
            } else {
                size_t row_bytes = (size_t)b->width * bpp;
                uint8_t *tmp = (uint8_t *)malloc(row_bytes * (size_t)b->height);
                if (tmp) {
                    fn_read(0, 0, b->width, b->height, b->format, b->type, tmp);
                    uint8_t *dst = (uint8_t *)pixels;
                    for (int y = 0; y < b->height; y++)
                        memcpy(dst + (size_t)y * bpr, tmp + (size_t)y * row_bytes, row_bytes);
                    free(tmp);
                }
            }
        }
        fn_unlock(b->ioSurface, 0u, NULL);
    }

    fn_fbo_tex(0x8CA8u /* GL_READ_FRAMEBUFFER */, 0x8CE0u /* GL_COLOR_ATTACHMENT0 */,
               b->target, 0, 0);
    fn_bind_fbo(0x8CA8u /* GL_READ_FRAMEBUFFER */, (unsigned int)prev_read_fbo);
    if (prev_pbo != 0 && fn_bind_buf)
        fn_bind_buf(0x88EBu /* GL_PIXEL_PACK_BUFFER */, (unsigned int)prev_pbo);
    if (fn_ps) {
        fn_ps(0x0D02u /* GL_PACK_ROW_LENGTH */, prev_row_len);
        fn_ps(0x0D05u /* GL_PACK_ALIGNMENT */, prev_align);
        fn_ps(0x0D03u /* GL_PACK_SKIP_ROWS */, prev_skip_rows);
        fn_ps(0x0D04u /* GL_PACK_SKIP_PIXELS */, prev_skip_pixels);
    }
    b->dirty = 0;
}

void _eden_gl_flush_iosurfaces(void)
{
    EdenGLContext *ectx = tls_current_ctx;
    if (!ectx)
        return;
    pthread_mutex_lock(&ectx->lock);
    if (ectx->iosurf_count > 0) {
        typedef void (*PFN_glGetIntegerv)(unsigned int, int *);
        PFN_glGetIntegerv fn_getiv = (PFN_glGetIntegerv)_eden_gl_resolve("glGetIntegerv");
        int draw_fbo = 0;
        if (fn_getiv)
            fn_getiv(0x8CA6u /* GL_DRAW_FRAMEBUFFER_BINDING */, &draw_fbo);
        if (draw_fbo != 0) {
            for (size_t i = 0; i < ectx->iosurf_count; i++) {
                if (ectx->iosurf_bindings[i].fbo_id == (unsigned int)draw_fbo)
                    ectx->iosurf_bindings[i].dirty = 1;
            }
        }
        for (size_t i = 0; i < ectx->iosurf_count; i++) {
            if (ectx->iosurf_bindings[i].dirty)
                eden_gl_readback_binding_locked(ectx, &ectx->iosurf_bindings[i]);
        }
    }
    pthread_mutex_unlock(&ectx->lock);
}

void _eden_gl_on_draw_framebuffer_write(void)
{
    EdenGLContext *ectx = tls_current_ctx;
    if (!ectx || ectx->iosurf_count == 0)
        return;
    typedef void (*PFN_glGetIntegerv)(unsigned int, int *);
    PFN_glGetIntegerv fn_getiv = (PFN_glGetIntegerv)_eden_gl_resolve("glGetIntegerv");
    int draw_fbo = 0;
    if (fn_getiv)
        fn_getiv(0x8CA6u /* GL_DRAW_FRAMEBUFFER_BINDING */, &draw_fbo);
    if (draw_fbo == 0)
        return;
    pthread_mutex_lock(&ectx->lock);
    for (size_t i = 0; i < ectx->iosurf_count; i++) {
        if (ectx->iosurf_bindings[i].fbo_id == (unsigned int)draw_fbo)
            ectx->iosurf_bindings[i].dirty = 1;
    }
    pthread_mutex_unlock(&ectx->lock);
}

void _eden_gl_on_framebuffer_texture2d(unsigned int target, unsigned int attachment, unsigned int texture)
{
    EdenGLContext *ectx = tls_current_ctx;
    if (!ectx || attachment < 0x8CE0u /* GL_COLOR_ATTACHMENT0 */ || attachment > 0x8CE7u)
        return;
    if (target != 0x8D40u /* GL_FRAMEBUFFER */ && target != 0x8CA9u /* GL_DRAW_FRAMEBUFFER */)
        return;
    typedef void (*PFN_glGetIntegerv)(unsigned int, int *);
    PFN_glGetIntegerv fn_getiv = (PFN_glGetIntegerv)_eden_gl_resolve("glGetIntegerv");
    int draw_fbo = 0;
    if (fn_getiv)
        fn_getiv(0x8CA6u /* GL_DRAW_FRAMEBUFFER_BINDING */, &draw_fbo);
    pthread_mutex_lock(&ectx->lock);
    if (texture == 0) {
        for (size_t i = 0; i < ectx->iosurf_count; i++) {
            if (ectx->iosurf_bindings[i].fbo_id == (unsigned int)draw_fbo && draw_fbo != 0) {
                if (ectx->iosurf_bindings[i].dirty)
                    eden_gl_readback_binding_locked(ectx, &ectx->iosurf_bindings[i]);
                ectx->iosurf_bindings[i].fbo_id = 0;
            }
        }
    } else {
        for (size_t i = 0; i < ectx->iosurf_count; i++) {
            if (ectx->iosurf_bindings[i].tex_id == texture) {
                ectx->iosurf_bindings[i].fbo_id = (unsigned int)draw_fbo;
                ectx->iosurf_bindings[i].dirty = 1;
                break;
            }
        }
    }
    pthread_mutex_unlock(&ectx->lock);
}

void _eden_gl_on_bind_framebuffer(unsigned int target, unsigned int framebuffer)
{
    EdenGLContext *ectx = tls_current_ctx;
    if (!ectx || framebuffer == 0)
        return;
    if (target != 0x8D40u /* GL_FRAMEBUFFER */ && target != 0x8CA9u /* GL_DRAW_FRAMEBUFFER */)
        return;
    pthread_mutex_lock(&ectx->lock);
    for (size_t i = 0; i < ectx->iosurf_count; i++) {
        if (ectx->iosurf_bindings[i].fbo_id == framebuffer)
            ectx->iosurf_bindings[i].dirty = 1;
    }
    pthread_mutex_unlock(&ectx->lock);
}

void _eden_gl_on_delete_textures(int n, const unsigned int *textures)
{
    EdenGLContext *ectx = tls_current_ctx;
    if (!ectx || n <= 0 || !textures)
        return;
    typedef void (*PFN_CFRelease)(const void *);
    PFN_CFRelease fn_release = (PFN_CFRelease)dlsym(RTLD_DEFAULT, "CFRelease");
    pthread_mutex_lock(&ectx->lock);
    for (int t = 0; t < n; t++) {
        unsigned int tid = textures[t];
        if (tid == 0) continue;
        for (size_t i = 0; i < ectx->iosurf_count; ) {
            if (ectx->iosurf_bindings[i].tex_id == tid) {
                if (ectx->iosurf_bindings[i].dirty)
                    eden_gl_readback_binding_locked(ectx, &ectx->iosurf_bindings[i]);
                if (ectx->iosurf_bindings[i].ioSurface && fn_release)
                    fn_release(ectx->iosurf_bindings[i].ioSurface);
                ectx->iosurf_bindings[i] = ectx->iosurf_bindings[ectx->iosurf_count - 1];
                ectx->iosurf_count--;
            } else {
                i++;
            }
        }
    }
    pthread_mutex_unlock(&ectx->lock);
}

int CGLGetLastIOSurfaceImportZeroCopy(void)
{
    return g_last_iosurface_zero_copy;
}

static size_t eden_gl_bytes_per_pixel(unsigned int format, unsigned int type)
{
    /* Packed pixel types determine bytes per pixel directly. */
    switch (type) {
    case EDEN_GL_UNSIGNED_INT_8_8_8_8_REV:
    case 0x8035u: /* GL_UNSIGNED_INT_8_8_8_8 */
    case 0x8036u: /* GL_UNSIGNED_INT_10_10_10_2 */
    case 0x8368u: /* GL_UNSIGNED_INT_2_10_10_10_REV */
    case 0x84FAu: /* GL_UNSIGNED_INT_24_8 */
    case 0x8C3Bu: /* GL_UNSIGNED_INT_10F_11F_11F_REV */
    case 0x8C3Eu: /* GL_UNSIGNED_INT_5_9_9_9_REV */
        return 4;
    case 0x85BAu: /* GL_UNSIGNED_SHORT_8_8_APPLE */
    case 0x85BBu: /* GL_UNSIGNED_SHORT_8_8_REV_APPLE */
    case 0x8363u: /* GL_UNSIGNED_SHORT_5_6_5 */
    case 0x8364u: /* GL_UNSIGNED_SHORT_5_6_5_REV */
    case 0x8033u: /* GL_UNSIGNED_SHORT_4_4_4_4 */
    case 0x8365u: /* GL_UNSIGNED_SHORT_4_4_4_4_REV */
    case 0x8034u: /* GL_UNSIGNED_SHORT_5_5_5_1 */
    case 0x8366u: /* GL_UNSIGNED_SHORT_1_5_5_5_REV */
        return 2;
    case 0x8032u: /* GL_UNSIGNED_BYTE_3_3_2 */
    case 0x8362u: /* GL_UNSIGNED_BYTE_2_3_3_REV */
        return 1;
    default:
        break;
    }

    if (format == 0x85B9u /* GL_YCBCR_422_APPLE */)
        return 2;

    size_t components = 4;
    switch (format) {
    case 0x1901u: /* GL_STENCIL_INDEX */
    case 0x1902u: /* GL_DEPTH_COMPONENT */
    case 0x1903u: /* GL_RED */
    case 0x1904u: /* GL_GREEN */
    case 0x1905u: /* GL_BLUE */
    case 0x1906u: /* GL_ALPHA */
    case 0x1909u: /* GL_LUMINANCE */
    case 0x8D94u: /* GL_RED_INTEGER */
        components = 1;
        break;
    case 0x8227u: /* GL_RG */
    case 0x190Au: /* GL_LUMINANCE_ALPHA */
    case 0x8228u: /* GL_RG_INTEGER */
    case 0x84F9u: /* GL_DEPTH_STENCIL */
        components = 2;
        break;
    case 0x1907u: /* GL_RGB */
    case 0x80E0u: /* GL_BGR */
    case 0x8D98u: /* GL_RGB_INTEGER */
    case 0x8D9Au: /* GL_BGR_INTEGER */
        components = 3;
        break;
    case 0x1908u: /* GL_RGBA */
    case EDEN_GL_BGRA:
    case 0x8D99u: /* GL_RGBA_INTEGER */
    case 0x8D9Bu: /* GL_BGRA_INTEGER */
        components = 4;
        break;
    default:
        components = 4;
        break;
    }

    size_t comp_size = 1;
    switch (type) {
    case 0x1400u: /* GL_BYTE */
    case 0x1401u: /* GL_UNSIGNED_BYTE */
        comp_size = 1;
        break;
    case 0x1402u: /* GL_SHORT */
    case 0x1403u: /* GL_UNSIGNED_SHORT */
    case 0x140Bu: /* GL_HALF_FLOAT */
        comp_size = 2;
        break;
    case 0x1404u: /* GL_INT */
    case 0x1405u: /* GL_UNSIGNED_INT */
    case 0x1406u: /* GL_FLOAT */
        comp_size = 4;
        break;
    default:
        comp_size = 1;
        break;
    }

    return components * comp_size;
}

static EGLint eden_gl_dmabuf_fourcc(unsigned int format, unsigned int type)
{
    if (format == EDEN_GL_BGRA &&
        (type == EDEN_GL_UNSIGNED_INT_8_8_8_8_REV || type == 0x1401u /* GL_UNSIGNED_BYTE */))
        return 0x34325241; /* DRM_FORMAT_ARGB8888 */
    if (format == 0x1908u /* GL_RGBA */ && type == 0x1401u /* GL_UNSIGNED_BYTE */)
        return 0x34324241; /* DRM_FORMAT_ABGR8888 */
    return 0;
}

CGLError CGLTexImageIOSurface2D(CGLContextObj ctx, unsigned int target,
                                unsigned int internal_format,
                                int width, int height,
                                unsigned int format, unsigned int type,
                                void *ioSurface, unsigned int plane)
{
    if (!ctx)
        return kCGLBadContext;
    if (!ioSurface || width <= 0 || height <= 0)
        return kCGLBadValue;

    typedef int (*PFN_IOSurfaceLock)(void *, uint32_t, uint32_t *);
    typedef int (*PFN_IOSurfaceUnlock)(void *, uint32_t, uint32_t *);
    typedef size_t (*PFN_IOSurfaceGetPlaneCount)(void *);
    typedef void *(*PFN_IOSurfaceGetBaseAddress)(void *);
    typedef size_t (*PFN_IOSurfaceGetBytesPerRow)(void *);
    typedef void *(*PFN_IOSurfaceGetBaseAddressOfPlane)(void *, size_t);
    typedef size_t (*PFN_IOSurfaceGetBytesPerRowOfPlane)(void *, size_t);
    typedef int (*PFN_IOSurfaceGetVirtIOInfo)(void *, EdenGLIOSurfaceVirtIOInfo *);
    typedef void (*PFN_glTexImage2D)(unsigned int, int, int, int, int, int,
                                     unsigned int, unsigned int, const void *);
    typedef void (*PFN_glPixelStorei)(unsigned int, int);
    typedef void (*PFN_glGetIntegerv)(unsigned int, int *);
    typedef void (*PFN_glEGLImageTargetTexture2DOES)(unsigned int, void *);
    typedef EGLImage (*PFN_eglCreateImageKHR)(EGLDisplay, EGLContext, unsigned int,
                                              EGLClientBuffer, const EGLint *);
    typedef EGLBoolean (*PFN_eglDestroyImageKHR)(EGLDisplay, EGLImage);

    PFN_IOSurfaceLock fn_lock = (PFN_IOSurfaceLock)dlsym(RTLD_DEFAULT, "IOSurfaceLock");
    PFN_IOSurfaceUnlock fn_unlock = (PFN_IOSurfaceUnlock)dlsym(RTLD_DEFAULT, "IOSurfaceUnlock");
    PFN_IOSurfaceGetPlaneCount fn_plane_count =
        (PFN_IOSurfaceGetPlaneCount)dlsym(RTLD_DEFAULT, "IOSurfaceGetPlaneCount");
    PFN_IOSurfaceGetBaseAddress fn_base_single =
        (PFN_IOSurfaceGetBaseAddress)dlsym(RTLD_DEFAULT, "IOSurfaceGetBaseAddress");
    PFN_IOSurfaceGetBytesPerRow fn_bpr_single =
        (PFN_IOSurfaceGetBytesPerRow)dlsym(RTLD_DEFAULT, "IOSurfaceGetBytesPerRow");
    PFN_IOSurfaceGetBaseAddressOfPlane fn_base =
        (PFN_IOSurfaceGetBaseAddressOfPlane)dlsym(RTLD_DEFAULT, "IOSurfaceGetBaseAddressOfPlane");
    PFN_IOSurfaceGetBytesPerRowOfPlane fn_bpr =
        (PFN_IOSurfaceGetBytesPerRowOfPlane)dlsym(RTLD_DEFAULT, "IOSurfaceGetBytesPerRowOfPlane");
    PFN_IOSurfaceGetVirtIOInfo fn_vio =
        (PFN_IOSurfaceGetVirtIOInfo)dlsym(RTLD_DEFAULT, "IOSurfaceGetVirtIOBlobInfo");
    if (!fn_vio) {
        void *ios_h = dlopen("/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface",
                             RTLD_LAZY | RTLD_GLOBAL);
        if (ios_h)
            fn_vio = (PFN_IOSurfaceGetVirtIOInfo)dlsym(ios_h, "IOSurfaceGetVirtIOBlobInfo");
    }
    PFN_glTexImage2D fn_tex2d = (PFN_glTexImage2D)_eden_gl_resolve("glTexImage2D");
    PFN_glPixelStorei fn_ps = (PFN_glPixelStorei)_eden_gl_resolve("glPixelStorei");
    PFN_glGetIntegerv fn_getiv = (PFN_glGetIntegerv)_eden_gl_resolve("glGetIntegerv");

    size_t plane_count = fn_plane_count ? fn_plane_count(ioSurface) : 0;
    if (plane_count == 0) {
        if (plane != 0)
            return kCGLBadValue;
    } else if ((size_t)plane >= plane_count) {
        return kCGLBadValue;
    }

    if (!fn_tex2d)
        return kCGLBadState;

    EdenGLContext *ectx = (EdenGLContext *)ctx;
    pthread_mutex_lock(&ectx->lock);
    EdenGLContext *prev_ctx = tls_current_ctx;
    int switched_ctx = 0;
    if (prev_ctx != ectx) {
        eglBindAPI(EGL_OPENGL_API);
        if (!eglMakeCurrent(ectx->egl_dpy, ectx->egl_surface, ectx->egl_surface, ectx->egl_ctx)) {
            pthread_mutex_unlock(&ectx->lock);
            return kCGLBadContext;
        }
        switched_ctx = 1;
    }

    g_last_iosurface_zero_copy = 0;

    /* Fast path: when a single-plane 32-bit BGRA/RGBA IOSurface is backed by a
     * VirtIO-GPU Venus blob resource and the active EGL/Zink stack supports
     * EGL_LINUX_DMA_BUF_EXT image import, bind directly without CPU staging.
     * Multi-plane video surfaces (NV12) and non-32-bit formats use CPU upload. */
    EGLint dmabuf_fourcc = eden_gl_dmabuf_fourcc(format, type);
    if (fn_vio && plane == 0 && plane_count <= 1 && dmabuf_fourcc != 0) {
        EdenGLIOSurfaceVirtIOInfo vinfo;
        memset(&vinfo, 0, sizeof(vinfo));
        if (fn_vio(ioSurface, &vinfo) == 0 && vinfo.virtio_res_id != 0) {
            PFN_eglCreateImageKHR fn_create_img =
                (PFN_eglCreateImageKHR)_eden_gl_resolve("eglCreateImageKHR");
            PFN_eglDestroyImageKHR fn_destroy_img =
                (PFN_eglDestroyImageKHR)_eden_gl_resolve("eglDestroyImageKHR");
            PFN_glEGLImageTargetTexture2DOES fn_egl_tex =
                (PFN_glEGLImageTargetTexture2DOES)_eden_gl_resolve("glEGLImageTargetTexture2DOES");
            const char *egl_exts = eglQueryString(ectx->egl_dpy, EGL_EXTENSIONS);
            if (fn_create_img && fn_destroy_img && fn_egl_tex && egl_exts &&
                strstr(egl_exts, "EGL_EXT_image_dma_buf_import")) {
                size_t bpr = fn_bpr ? fn_bpr(ioSurface, 0) : 0;
                if (bpr == 0 && fn_bpr_single)
                    bpr = fn_bpr_single(ioSurface);
                if (bpr == 0)
                    bpr = (size_t)width * eden_gl_bytes_per_pixel(format, type);

                /* Resolve shared EdenGPUBuffer fd helper & EdenSyncObj wait from libvulkan.1.dylib */
                typedef int (*PFN_create_dmabuf_fd)(uint32_t, uint64_t);
                typedef int (*PFN_sync_wait)(uint32_t, uint64_t, uint32_t, uint64_t *);
                static void *s_vk_bridge_h = NULL;
                if (!s_vk_bridge_h)
                    s_vk_bridge_h = dlopen("/usr/lib/libvulkan.1.dylib", RTLD_LAZY | RTLD_LOCAL);
                PFN_create_dmabuf_fd fn_mkfd = s_vk_bridge_h
                    ? (PFN_create_dmabuf_fd)dlsym(s_vk_bridge_h, "eden_vk_iosurface_create_dmabuf_fd")
                    : NULL;
                PFN_sync_wait fn_swait = s_vk_bridge_h
                    ? (PFN_sync_wait)dlsym(s_vk_bridge_h, "eden_vk_sync_wait")
                    : NULL;

                /* Synchronize timeline EdenSyncObj before sampling zero-copy surface */
                if (fn_swait && vinfo.blob_id != 0 && vinfo.last_fence_seq != 0) {
                    uint64_t completed = 0;
                    (void)fn_swait((uint32_t)vinfo.blob_id, vinfo.last_fence_seq, 2000, &completed);
                }

                uint64_t alloc_bytes = (uint64_t)bpr * (uint64_t)height;
                int dmabuf_fd = fn_mkfd ? fn_mkfd(vinfo.virtio_res_id, alloc_bytes) : -1;
                if (dmabuf_fd >= 0) {
                    const EGLint attrs[] = {
                        EGL_WIDTH, width,
                        EGL_HEIGHT, height,
                        0x3271 /* EGL_LINUX_DRM_FOURCC_EXT */, dmabuf_fourcc,
                        0x3272 /* EGL_DMA_BUF_PLANE0_FD_EXT */, (EGLint)dmabuf_fd,
                        0x3273 /* EGL_DMA_BUF_PLANE0_OFFSET_EXT */, 0,
                        0x3274 /* EGL_DMA_BUF_PLANE0_PITCH_EXT */, (EGLint)bpr,
                        EGL_NONE
                    };
                    EGLImage img = fn_create_img(ectx->egl_dpy, EGL_NO_CONTEXT,
                                                 EGL_LINUX_DMA_BUF_EXT, NULL, attrs);
                    close(dmabuf_fd);
                    if (img != EGL_NO_IMAGE) {
                        fn_egl_tex(target, img);
                        fn_destroy_img(ectx->egl_dpy, img);
                        g_last_iosurface_zero_copy = 1;
                        if (switched_ctx) {
                            if (prev_ctx)
                                eglMakeCurrent(prev_ctx->egl_dpy, prev_ctx->egl_surface,
                                               prev_ctx->egl_surface, prev_ctx->egl_ctx);
                            else
                                eglMakeCurrent(ectx->egl_dpy, EGL_NO_SURFACE,
                                               EGL_NO_SURFACE, EGL_NO_CONTEXT);
                        }
                        pthread_mutex_unlock(&ectx->lock);
                        return kCGLNoError;
                    }
                }
            }
        }
    }

    /* Fallback path: CPU-mapped IOSurface upload (used on 2D/software Vulkan
     * such as SwiftShader/Lavapipe, multi-plane NV12, or non-blob IOSurfaces).
     * Respects plane stride via GL_UNPACK_ROW_LENGTH and saves/restores all
     * unpack pixel-store parameters so padded rows stay exact. */
    if (fn_lock && (fn_base || fn_base_single) && fn_unlock) {
        fn_lock(ioSurface, 1u /* kIOSurfaceLockReadOnly */, NULL);
        void *pixels = fn_base ? fn_base(ioSurface, (size_t)plane) : NULL;
        if (!pixels && plane == 0 && fn_base_single)
            pixels = fn_base_single(ioSurface);
        size_t bpr = fn_bpr ? fn_bpr(ioSurface, (size_t)plane) : 0;
        if (bpr == 0 && plane == 0 && fn_bpr_single)
            bpr = fn_bpr_single(ioSurface);
        size_t bpp = eden_gl_bytes_per_pixel(format, type);

        int prev_row_len = 0;
        int prev_align = 4;
        int prev_skip_rows = 0;
        int prev_skip_pixels = 0;
        if (fn_ps) {
            if (fn_getiv) {
                fn_getiv(EDEN_GL_UNPACK_ROW_LENGTH, &prev_row_len);
                fn_getiv(EDEN_GL_UNPACK_ALIGNMENT, &prev_align);
                fn_getiv(EDEN_GL_UNPACK_SKIP_ROWS, &prev_skip_rows);
                fn_getiv(EDEN_GL_UNPACK_SKIP_PIXELS, &prev_skip_pixels);
            }
            fn_ps(EDEN_GL_UNPACK_ALIGNMENT, 1);
            fn_ps(EDEN_GL_UNPACK_SKIP_ROWS, 0);
            fn_ps(EDEN_GL_UNPACK_SKIP_PIXELS, 0);
            if (bpr > 0 && bpp > 0 && (bpr % bpp) == 0) {
                fn_ps(EDEN_GL_UNPACK_ROW_LENGTH, (int)(bpr / bpp));
            } else {
                fn_ps(EDEN_GL_UNPACK_ROW_LENGTH, 0);
            }
        }

        uint8_t *packed_tmp = NULL;
        const void *upload_ptr = pixels;
        if (pixels && bpr > 0 && bpp > 0 && (bpr % bpp) != 0) {
            size_t row_bytes = (size_t)width * bpp;
            if (bpr >= row_bytes) {
                packed_tmp = (uint8_t *)malloc(row_bytes * (size_t)height);
                if (packed_tmp) {
                    const uint8_t *src = (const uint8_t *)pixels;
                    for (int y = 0; y < height; y++) {
                        memcpy(packed_tmp + (size_t)y * row_bytes,
                               src + (size_t)y * bpr, row_bytes);
                    }
                    upload_ptr = packed_tmp;
                }
            }
        }

        fn_tex2d(target, 0, (int)internal_format, width, height, 0, format, type, upload_ptr);
        free(packed_tmp);

        if (fn_ps) {
            fn_ps(EDEN_GL_UNPACK_ROW_LENGTH, prev_row_len);
            fn_ps(EDEN_GL_UNPACK_ALIGNMENT, prev_align);
            fn_ps(EDEN_GL_UNPACK_SKIP_ROWS, prev_skip_rows);
            fn_ps(EDEN_GL_UNPACK_SKIP_PIXELS, prev_skip_pixels);
        }
        fn_unlock(ioSurface, 1u, NULL);
        eden_gl_iosurface_register_locked(ectx, target, width, height, format, type, ioSurface, plane);
    } else {
        fn_tex2d(target, 0, (int)internal_format, width, height, 0, format, type, NULL);
    }
    if (switched_ctx) {
        if (prev_ctx)
            eglMakeCurrent(prev_ctx->egl_dpy, prev_ctx->egl_surface,
                           prev_ctx->egl_surface, prev_ctx->egl_ctx);
        else
            eglMakeCurrent(ectx->egl_dpy, EGL_NO_SURFACE,
                           EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    pthread_mutex_unlock(&ectx->lock);
    return kCGLNoError;
}

int CGLBlitBGRABottomUp(const uint32_t *src, int src_w, int src_h,
                        uint32_t *dst, int dst_w, int dst_h, int dst_stride_px)
{
    if (!src || !dst || src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0 ||
        src_w > 4096 || src_h > 4096 || dst_w > 16384 || dst_h > 16384 ||
        dst_stride_px < dst_w || dst_stride_px > 32768)
        return -1;

    /* OpenGL framebuffer is bottom-up; IOSurface is top-down. */
    if (src_w == dst_w && src_h == dst_h) {
        for (int y = 0; y < dst_h; y++) {
            int src_y = src_h - 1 - y;
            memcpy(dst + (size_t)y * (size_t)dst_stride_px,
                   src + (size_t)src_y * (size_t)src_w,
                   (size_t)dst_w * sizeof(uint32_t));
        }
        return 0;
    }

    /* Nearest-neighbor scale when GL framebuffer size differs from destination
     * backing size (e.g. 1x GL surface on 2x Retina or mid-resize frame). */
    for (int y = 0; y < dst_h; y++) {
        int sy = (int)(((int64_t)y * (int64_t)src_h) / (int64_t)dst_h);
        if (sy < 0) sy = 0;
        if (sy >= src_h) sy = src_h - 1;
        int src_y = src_h - 1 - sy;
        const uint32_t *src_row = src + (size_t)src_y * (size_t)src_w;
        uint32_t *dst_row = dst + (size_t)y * (size_t)dst_stride_px;
        for (int x = 0; x < dst_w; x++) {
            int sx = (int)(((int64_t)x * (int64_t)src_w) / (int64_t)dst_w);
            if (sx < 0) sx = 0;
            if (sx >= src_w) sx = src_w - 1;
            dst_row[x] = src_row[sx];
        }
    }
    return 0;
}

int CGLCopyContextFramebufferBGRA(void *context, uint32_t *dst,
                                  int dst_w, int dst_h, int dst_stride_px)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx || !dst || dst_w <= 0 || dst_h <= 0 ||
        dst_w > 16384 || dst_h > 16384 ||
        dst_stride_px < dst_w || dst_stride_px > 32768)
        return -1;
    pthread_mutex_lock(&ctx->lock);
    if (ctx->fb_w <= 0 || ctx->fb_h <= 0 || ctx->fb_w > 4096 || ctx->fb_h > 4096 ||
        ctx->egl_dpy == EGL_NO_DISPLAY || ctx->egl_ctx == EGL_NO_CONTEXT ||
        ctx->egl_surface == EGL_NO_SURFACE) {
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }

    int src_w = ctx->fb_w;
    int src_h = ctx->fb_h;
    uint32_t *tmp = (uint32_t *)calloc((size_t)src_w * (size_t)src_h, sizeof(uint32_t));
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
        fn_rp(0, 0, src_w, src_h, EDEN_GL_BGRA, EDEN_GL_UNSIGNED_INT_8_8_8_8_REV, tmp);

    if (switched) {
        if (prev)
            eglMakeCurrent(prev->egl_dpy, prev->egl_surface, prev->egl_surface, prev->egl_ctx);
        else
            eglMakeCurrent(ctx->egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }

    int rc = CGLBlitBGRABottomUp(tmp, src_w, src_h, dst, dst_w, dst_h, dst_stride_px);
    free(tmp);
    pthread_mutex_unlock(&ctx->lock);
    return rc;
}

int CGLCopyContextFramebufferToIOSurface(void *context, void *ioSurface)
{
    if (!context || !ioSurface)
        return -1;

    typedef int (*PFN_IOSurfaceLock)(void *, uint32_t, uint32_t *);
    typedef int (*PFN_IOSurfaceUnlock)(void *, uint32_t, uint32_t *);
    typedef void *(*PFN_IOSurfaceGetBaseAddress)(void *);
    typedef size_t (*PFN_IOSurfaceGetWidth)(void *);
    typedef size_t (*PFN_IOSurfaceGetHeight)(void *);
    typedef size_t (*PFN_IOSurfaceGetBytesPerRow)(void *);

    PFN_IOSurfaceLock fn_lock = (PFN_IOSurfaceLock)dlsym(RTLD_DEFAULT, "IOSurfaceLock");
    PFN_IOSurfaceUnlock fn_unlock = (PFN_IOSurfaceUnlock)dlsym(RTLD_DEFAULT, "IOSurfaceUnlock");
    PFN_IOSurfaceGetBaseAddress fn_base =
        (PFN_IOSurfaceGetBaseAddress)dlsym(RTLD_DEFAULT, "IOSurfaceGetBaseAddress");
    PFN_IOSurfaceGetWidth fn_w = (PFN_IOSurfaceGetWidth)dlsym(RTLD_DEFAULT, "IOSurfaceGetWidth");
    PFN_IOSurfaceGetHeight fn_h = (PFN_IOSurfaceGetHeight)dlsym(RTLD_DEFAULT, "IOSurfaceGetHeight");
    PFN_IOSurfaceGetBytesPerRow fn_bpr =
        (PFN_IOSurfaceGetBytesPerRow)dlsym(RTLD_DEFAULT, "IOSurfaceGetBytesPerRow");

    if (!fn_lock || !fn_unlock || !fn_base || !fn_w || !fn_h || !fn_bpr)
        return -1;

    size_t w = fn_w(ioSurface);
    size_t h = fn_h(ioSurface);
    size_t bpr = fn_bpr(ioSurface);
    if (w == 0 || h == 0 || bpr < w * 4)
        return -1;

    if (fn_lock(ioSurface, 0, NULL) != 0)
        return -1;
    uint32_t *dst = (uint32_t *)fn_base(ioSurface);
    int rc = dst ? CGLCopyContextFramebufferBGRA(context, dst, (int)w, (int)h, (int)(bpr / 4)) : -1;
    fn_unlock(ioSurface, 0, NULL);
    return rc;
}
