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
} EdenGLContext;

#define EDEN_MESA_EGL_PATH "/System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libEGL.1.dylib"

typedef struct EdenEGLAPI {
    void *handle;
    int ready;
    __eglMustCastToProperFunctionPointerType (*GetProcAddress)(const char *procname);
    EGLDisplay (*GetPlatformDisplay)(EGLenum platform, void *native_display, const EGLAttrib *attrib_list);
    EGLBoolean (*Initialize)(EGLDisplay dpy, EGLint *major, EGLint *minor);
    EGLBoolean (*BindAPI)(EGLenum api);
    EGLBoolean (*ChooseConfig)(EGLDisplay dpy, const EGLint *attrib_list, EGLConfig *configs, EGLint config_size, EGLint *num_config);
    EGLContext (*CreateContext)(EGLDisplay dpy, EGLConfig config, EGLContext share_context, const EGLint *attrib_list);
    EGLBoolean (*DestroyContext)(EGLDisplay dpy, EGLContext ctx);
    EGLSurface (*CreatePbufferSurface)(EGLDisplay dpy, EGLConfig config, const EGLint *attrib_list);
    EGLBoolean (*DestroySurface)(EGLDisplay dpy, EGLSurface surface);
    EGLBoolean (*MakeCurrent)(EGLDisplay dpy, EGLSurface draw, EGLSurface read, EGLContext ctx);
    const char *(*QueryString)(EGLDisplay dpy, EGLint name);
} EdenEGLAPI;

static pthread_once_t g_egl_api_once = PTHREAD_ONCE_INIT;
static EdenEGLAPI g_egl_api;

static void eden_egl_api_init_once(void)
{
    const char *path = getenv("EDEN_MESA_EGL_PATH");
    if (!path || !path[0])
        path = EDEN_MESA_EGL_PATH;
    void *h = dlopen(path, RTLD_LAZY | RTLD_LOCAL);
    if (!h)
        return;
    g_egl_api.handle = h;
    g_egl_api.GetProcAddress = (__eglMustCastToProperFunctionPointerType (*)(const char *))dlsym(h, "eglGetProcAddress");
    g_egl_api.GetPlatformDisplay = (EGLDisplay (*)(EGLenum, void *, const EGLAttrib *))dlsym(h, "eglGetPlatformDisplay");
    g_egl_api.Initialize = (EGLBoolean (*)(EGLDisplay, EGLint *, EGLint *))dlsym(h, "eglInitialize");
    g_egl_api.BindAPI = (EGLBoolean (*)(EGLenum))dlsym(h, "eglBindAPI");
    g_egl_api.ChooseConfig = (EGLBoolean (*)(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *))dlsym(h, "eglChooseConfig");
    g_egl_api.CreateContext = (EGLContext (*)(EGLDisplay, EGLConfig, EGLContext, const EGLint *))dlsym(h, "eglCreateContext");
    g_egl_api.DestroyContext = (EGLBoolean (*)(EGLDisplay, EGLContext))dlsym(h, "eglDestroyContext");
    g_egl_api.CreatePbufferSurface = (EGLSurface (*)(EGLDisplay, EGLConfig, const EGLint *))dlsym(h, "eglCreatePbufferSurface");
    g_egl_api.DestroySurface = (EGLBoolean (*)(EGLDisplay, EGLSurface))dlsym(h, "eglDestroySurface");
    g_egl_api.MakeCurrent = (EGLBoolean (*)(EGLDisplay, EGLSurface, EGLSurface, EGLContext))dlsym(h, "eglMakeCurrent");
    g_egl_api.QueryString = (const char *(*)(EGLDisplay, EGLint))dlsym(h, "eglQueryString");
    if (g_egl_api.GetProcAddress && g_egl_api.GetPlatformDisplay &&
        g_egl_api.Initialize && g_egl_api.BindAPI && g_egl_api.ChooseConfig &&
        g_egl_api.CreateContext && g_egl_api.DestroyContext &&
        g_egl_api.CreatePbufferSurface && g_egl_api.DestroySurface &&
        g_egl_api.MakeCurrent && g_egl_api.QueryString) {
        g_egl_api.ready = 1;
    }
}

static int eden_ensure_egl_api(void)
{
    pthread_once(&g_egl_api_once, eden_egl_api_init_once);
    return g_egl_api.ready;
}

static pthread_mutex_t g_egl_init_lock = PTHREAD_MUTEX_INITIALIZER;
static EGLDisplay g_egl_display = EGL_NO_DISPLAY;
static int g_egl_initialized = 0;

static _Thread_local EdenGLContext *tls_current_ctx = NULL;

void *_eden_gl_resolve(const char *name)
{
    if (!name || !eden_ensure_egl_api())
        return NULL;
    return (void *)g_egl_api.GetProcAddress(name);
}

static int eden_vk_icd_is_venus(void)
{
    typedef const char *(*PFN_selected_icd_name)(void);
    static void *s_vk_handle = NULL;
    PFN_selected_icd_name fn =
        (PFN_selected_icd_name)dlsym(RTLD_DEFAULT, "eden_vk_loader_selected_icd_name");
    if (!fn) {
        if (!s_vk_handle)
            s_vk_handle = dlopen("/usr/lib/libvulkan.1.dylib", RTLD_LAZY | RTLD_LOCAL);
        if (s_vk_handle)
            fn = (PFN_selected_icd_name)dlsym(s_vk_handle, "eden_vk_loader_selected_icd_name");
    }
    if (fn) {
        const char *name = fn();
        if (name && strcmp(name, "venus") == 0)
            return 1;
    }
    return 0;
}

static EGLDisplay eden_ensure_egl_display(void)
{
    if (!eden_ensure_egl_api())
        return EGL_NO_DISPLAY;

    pthread_mutex_lock(&g_egl_init_lock);
    if (g_egl_initialized && g_egl_display != EGL_NO_DISPLAY) {
        EGLDisplay d = g_egl_display;
        pthread_mutex_unlock(&g_egl_init_lock);
        return d;
    }

    /* Use Mesa Zink when VirtIO-GPU Venus hardware Vulkan is active; otherwise
     * select Mesa softpipe directly (SwiftShader lacks Zink's base logicOp
     * requirement and is rejected by Zink's choose_pdev unless software mode
     * is forced, while softpipe provides full OpenGL 3.3 Core without error). */
    const char *user_drv = getenv("GALLIUM_DRIVER");
    int forced_default = 0;
    int has_venus = eden_vk_icd_is_venus();
    if (!user_drv || !user_drv[0]) {
        if (has_venus) {
            setenv("GALLIUM_DRIVER", "zink", 1);
        } else {
            setenv("GALLIUM_DRIVER", "softpipe", 1);
            if (!getenv("LIBGL_ALWAYS_SOFTWARE"))
                setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
        }
        forced_default = 1;
    } else if (strcmp(user_drv, "zink") == 0 && !has_venus) {
        const char *user_sw = getenv("LIBGL_ALWAYS_SOFTWARE");
        if (!user_sw || !user_sw[0])
            setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
    }

    EGLDisplay dpy = g_egl_api.GetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
    EGLint maj = 0, min = 0;
    if (dpy == EGL_NO_DISPLAY || !g_egl_api.Initialize(dpy, &maj, &min)) {
        if (forced_default && has_venus) {
            /* Graceful fallback to Mesa softpipe if Venus/Zink init fails. */
            setenv("GALLIUM_DRIVER", "softpipe", 1);
            if (!getenv("LIBGL_ALWAYS_SOFTWARE"))
                setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
            dpy = g_egl_api.GetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
            if (dpy == EGL_NO_DISPLAY || !g_egl_api.Initialize(dpy, &maj, &min)) {
                pthread_mutex_unlock(&g_egl_init_lock);
                return EGL_NO_DISPLAY;
            }
        } else {
            pthread_mutex_unlock(&g_egl_init_lock);
            return EGL_NO_DISPLAY;
        }
    }

    g_egl_api.BindAPI(EGL_OPENGL_API);
    g_egl_display = dpy;
    g_egl_initialized = 1;
    pthread_mutex_unlock(&g_egl_init_lock);
    return dpy;
}

static EGLSurface eden_create_pbuffer(EGLDisplay dpy, EGLConfig cfg, int w, int h)
{
    if (!eden_ensure_egl_api())
        return EGL_NO_SURFACE;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > 4096) w = 4096;
    if (h > 4096) h = 4096;
    const EGLint pb_attr[] = {
        EGL_WIDTH, w,
        EGL_HEIGHT, h,
        EGL_NONE
    };
    return g_egl_api.CreatePbufferSurface(dpy, cfg, pb_attr);
}

EdenGLContext *_eden_gl_current_context(void)
{
    return tls_current_ctx;
}

void _eden_gl_ensure_fb(EdenGLContext *ctx, int w, int h)
{
    if (!ctx || !eden_ensure_egl_api())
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
        g_egl_api.BindAPI(EGL_OPENGL_API);
        g_egl_api.MakeCurrent(ctx->egl_dpy, ctx->egl_surface, ctx->egl_surface, ctx->egl_ctx);
    }
    if (old_surf != EGL_NO_SURFACE)
        g_egl_api.DestroySurface(ctx->egl_dpy, old_surf);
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
    /* macOS CGL defaults to Legacy (2.1) when kCGLPFAOpenGLProfile is omitted. */
    pf->profile = kCGLOGLPVersion_Legacy;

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

    g_egl_api.BindAPI(EGL_OPENGL_API);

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
    if (!g_egl_api.ChooseConfig(dpy, cfg_attr, &cfg, 1, &num_cfg) || num_cfg < 1) {
        const EGLint fallback_attr[] = {
            EGL_SURFACE_TYPE,    EGL_PBUFFER_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
            EGL_RED_SIZE,        8,
            EGL_GREEN_SIZE,      8,
            EGL_BLUE_SIZE,       8,
            EGL_ALPHA_SIZE,      8,
            EGL_NONE
        };
        if (!g_egl_api.ChooseConfig(dpy, fallback_attr, &cfg, 1, &num_cfg) || num_cfg < 1)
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
        egl_ctx = g_egl_api.CreateContext(dpy, cfg, share_egl, attr41);
    }
    if (egl_ctx == EGL_NO_CONTEXT && profile != kCGLOGLPVersion_Legacy) {
        const EGLint attr33[] = {
            EGL_CONTEXT_MAJOR_VERSION, 3,
            EGL_CONTEXT_MINOR_VERSION, 3,
            EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
            EGL_NONE
        };
        egl_ctx = g_egl_api.CreateContext(dpy, cfg, share_egl, attr33);
    }
    if (egl_ctx == EGL_NO_CONTEXT) {
        const EGLint attr_compat[] = {
            EGL_CONTEXT_MAJOR_VERSION, 2,
            EGL_CONTEXT_MINOR_VERSION, 1,
            EGL_NONE
        };
        egl_ctx = g_egl_api.CreateContext(dpy, cfg, share_egl, attr_compat);
    }
    if (egl_ctx == EGL_NO_CONTEXT)
        return kCGLBadContext;

    EGLSurface surf = eden_create_pbuffer(dpy, cfg, 800, 600);
    if (surf == EGL_NO_SURFACE) {
        g_egl_api.DestroyContext(dpy, egl_ctx);
        return kCGLBadDrawable;
    }

    EdenGLContext *ctx = (EdenGLContext *)calloc(1, sizeof(*ctx));
    if (!ctx) {
        g_egl_api.DestroySurface(dpy, surf);
        g_egl_api.DestroyContext(dpy, egl_ctx);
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
            if (eden_ensure_egl_api())
                g_egl_api.MakeCurrent(ctx->egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            tls_current_ctx = NULL;
        }
        if (ctx->egl_ctx != EGL_NO_CONTEXT) {
            if (eden_ensure_egl_api())
                g_egl_api.DestroyContext(ctx->egl_dpy, ctx->egl_ctx);
            ctx->egl_ctx = EGL_NO_CONTEXT;
        }
        if (ctx->egl_surface != EGL_NO_SURFACE) {
            if (eden_ensure_egl_api())
                g_egl_api.DestroySurface(ctx->egl_dpy, ctx->egl_surface);
            ctx->egl_surface = EGL_NO_SURFACE;
        }
        ctx->fb_w = 0;
        ctx->fb_h = 0;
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

CGLError CGLSetCurrentContext(CGLContextObj context)
{
    EdenGLContext *ctx = (EdenGLContext *)context;
    if (!ctx) {
        if (tls_current_ctx && tls_current_ctx->egl_dpy != EGL_NO_DISPLAY && eden_ensure_egl_api())
            g_egl_api.MakeCurrent(tls_current_ctx->egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        tls_current_ctx = NULL;
        return kCGLNoError;
    }
    if (!eden_ensure_egl_api())
        return kCGLBadContext;
    g_egl_api.BindAPI(EGL_OPENGL_API);
    if (!g_egl_api.MakeCurrent(ctx->egl_dpy, ctx->egl_surface, ctx->egl_surface, ctx->egl_ctx))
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

static int g_last_iosurface_zero_copy = 0;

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
        (PFN_IOSurfaceGetVirtIOInfo)dlsym(RTLD_DEFAULT, "IOSurfaceGetVirtIOInfo");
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

    if (!eden_ensure_egl_api())
        return kCGLBadState;

    EdenGLContext *ectx = (EdenGLContext *)ctx;
    pthread_mutex_lock(&ectx->lock);
    EdenGLContext *prev_ctx = tls_current_ctx;
    int switched_ctx = 0;
    if (prev_ctx != ectx) {
        g_egl_api.BindAPI(EGL_OPENGL_API);
        if (!g_egl_api.MakeCurrent(ectx->egl_dpy, ectx->egl_surface, ectx->egl_surface, ectx->egl_ctx)) {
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
            const char *egl_exts = g_egl_api.QueryString(ectx->egl_dpy, EGL_EXTENSIONS);
            if (fn_create_img && fn_destroy_img && fn_egl_tex && egl_exts &&
                strstr(egl_exts, "EGL_EXT_image_dma_buf_import")) {
                size_t bpr = fn_bpr ? fn_bpr(ioSurface, 0) : 0;
                if (bpr == 0 && fn_bpr_single)
                    bpr = fn_bpr_single(ioSurface);
                if (bpr == 0)
                    bpr = (size_t)width * eden_gl_bytes_per_pixel(format, type);
                const EGLint attrs[] = {
                    EGL_WIDTH, width,
                    EGL_HEIGHT, height,
                    0x3271 /* EGL_LINUX_DRM_FOURCC_EXT */, dmabuf_fourcc,
                    0x3272 /* EGL_DMA_BUF_PLANE0_FD_EXT */, (EGLint)vinfo.virtio_res_id,
                    0x3273 /* EGL_DMA_BUF_PLANE0_OFFSET_EXT */, 0,
                    0x3274 /* EGL_DMA_BUF_PLANE0_PITCH_EXT */, (EGLint)bpr,
                    EGL_NONE
                };
                EGLImage img = fn_create_img(ectx->egl_dpy, EGL_NO_CONTEXT,
                                             EGL_LINUX_DMA_BUF_EXT, NULL, attrs);
                if (img != EGL_NO_IMAGE) {
                    fn_egl_tex(target, img);
                    fn_destroy_img(ectx->egl_dpy, img);
                    g_last_iosurface_zero_copy = 1;
                    if (switched_ctx) {
                        if (prev_ctx)
                            g_egl_api.MakeCurrent(prev_ctx->egl_dpy, prev_ctx->egl_surface,
                                                  prev_ctx->egl_surface, prev_ctx->egl_ctx);
                        else
                            g_egl_api.MakeCurrent(ectx->egl_dpy, EGL_NO_SURFACE,
                                                  EGL_NO_SURFACE, EGL_NO_CONTEXT);
                    }
                    pthread_mutex_unlock(&ectx->lock);
                    return kCGLNoError;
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
    } else {
        fn_tex2d(target, 0, (int)internal_format, width, height, 0, format, type, NULL);
    }
    if (switched_ctx) {
        if (prev_ctx)
            g_egl_api.MakeCurrent(prev_ctx->egl_dpy, prev_ctx->egl_surface,
                                  prev_ctx->egl_surface, prev_ctx->egl_ctx);
        else
            g_egl_api.MakeCurrent(ectx->egl_dpy, EGL_NO_SURFACE,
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

    if (!eden_ensure_egl_api()) {
        free(tmp);
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }

    EdenGLContext *prev = tls_current_ctx;
    int switched = 0;
    if (prev != ctx) {
        g_egl_api.BindAPI(EGL_OPENGL_API);
        if (!g_egl_api.MakeCurrent(ctx->egl_dpy, ctx->egl_surface, ctx->egl_surface, ctx->egl_ctx)) {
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
            g_egl_api.MakeCurrent(prev->egl_dpy, prev->egl_surface, prev->egl_surface, prev->egl_ctx);
        else
            g_egl_api.MakeCurrent(ctx->egl_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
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
