/* SPDX-License-Identifier: MPL-2.0
 * CARenderServerCore.c -- Minimal CARenderServer layer-tree compositor,
 * IOSurface backing store (W8), and SkyLight /dev/fb display presentation
 * (GOP / virtio-gpu) for CANON Phase 4D.
 *
 * All display geometry and pixel format parameters are discovered at runtime
 * from /dev/fb (FBIOGTYPE / FBIO_GETLINEWIDTH). Zero hardcoded QEMU sizes.
 */
#include "CARenderServerCore.h"
#include "CARenderProto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <math.h>
#include <time.h>
#include <pthread.h>
#include <sys/event.h>
#include <sys/time.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/fbio.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include <IOKit/IOKitLib.h>

#define kVirtIOGPUSelectorSetMode 1u
#define kVirtIOGPUSelectorFlush   2u

/* Shared SkyLight compositor os_log handle defined in SkyLightServer.c */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t g_sky_oslog;
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define CA_OSLOG_INFO(fmt, ...)  do { if (g_sky_oslog) _os_log_info(NULL, g_sky_oslog, (fmt), ##__VA_ARGS__); } while (0)
#define CA_OSLOG_ERROR(fmt, ...) do { if (g_sky_oslog) _os_log_error(NULL, g_sky_oslog, (fmt), ##__VA_ARGS__); } while (0)

#define CA_MAX_CONTEXTS 64

struct ca_context {
    int used;
    uint32_t context_id;
    uint32_t client_pid;
    uint32_t display_id;
    float level;
    ca_layer_node_t *nodes;
    uint32_t node_count;
    uint32_t commit_seq;
};

struct ca_display_state {
    int probed;
    int available;
    int fbfd;
    io_connect_t gpu_conn;
    int gpu_probed;
    uint32_t width;
    uint32_t height;
    uint32_t depth;      /* bits per pixel */
    uint32_t stride;     /* bytes per row */
    size_t fb_bytes;
    size_t map_bytes;
    uint8_t *fb_map;
    IOSurfaceRef comp_surface;
    uint32_t comp_surface_id;
    uint32_t present_seq;
    uint32_t last_frame_crc;
    float backing_scale;
    float default_scale;
    int scale_user_set;
    int clock_drawn;
    int last_clock_hour;
    int last_clock_min;
    uint32_t *wallpaper_cache;
    uint32_t wallpaper_w;
    uint32_t wallpaper_h;
    uint64_t perf_frames;
    uint64_t perf_total_us;
    uint64_t perf_max_us;
    uint64_t perf_cursor_frames;
    uint64_t perf_cursor_total_us;
};

static pthread_mutex_t g_ca_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ca_context g_contexts[CA_MAX_CONTEXTS];
static uint32_t g_next_ctx_id = 1;
static struct ca_display_state g_disp = {
    .fbfd = -1,
    .gpu_conn = MACH_PORT_NULL,
    .gpu_probed = 0,
    .backing_scale = 1.0f,
    .default_scale = 1.0f,
    .last_clock_hour = -1,
    .last_clock_min = -1
};
static int g_unavail_logged = 0;

/* ---- Event-paced damage tracker & kqueue wakeup ---- */
static pthread_mutex_t g_dmg_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_dmg_valid = 0;
static int g_dmg_full = 0;
static ca_dirty_rect_t g_dmg_rect = { 0, 0, 0, 0 };
static int g_kq_fd = -1;
#define CA_KQ_WAKE_IDENT 1u

void ca_damage_init(void)
{
    pthread_mutex_lock(&g_dmg_lock);
    if (g_kq_fd < 0) {
        int kq = kqueue();
        if (kq >= 0) {
            struct kevent ev;
            EV_SET(&ev, CA_KQ_WAKE_IDENT, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
            if (kevent(kq, &ev, 1, NULL, 0, NULL) == 0) {
                g_kq_fd = kq;
            } else {
                close(kq);
            }
        }
    }
    pthread_mutex_unlock(&g_dmg_lock);
}

void ca_damage_mark_rect(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    if (x1 <= x0 || y1 <= y0)
        return;
    pthread_mutex_lock(&g_dmg_lock);
    if (!g_dmg_valid) {
        g_dmg_rect.x0 = x0;
        g_dmg_rect.y0 = y0;
        g_dmg_rect.x1 = x1;
        g_dmg_rect.y1 = y1;
        g_dmg_valid = 1;
    } else if (!g_dmg_full) {
        if (x0 < g_dmg_rect.x0) g_dmg_rect.x0 = x0;
        if (y0 < g_dmg_rect.y0) g_dmg_rect.y0 = y0;
        if (x1 > g_dmg_rect.x1) g_dmg_rect.x1 = x1;
        if (y1 > g_dmg_rect.y1) g_dmg_rect.y1 = y1;
    }
    pthread_mutex_unlock(&g_dmg_lock);
}

void ca_damage_mark_full(void)
{
    pthread_mutex_lock(&g_dmg_lock);
    g_dmg_full = 1;
    g_dmg_valid = 1;
    pthread_mutex_unlock(&g_dmg_lock);
}

void ca_damage_notify(void)
{
    int kq = g_kq_fd;
    if (kq >= 0) {
        struct kevent ev;
        EV_SET(&ev, CA_KQ_WAKE_IDENT, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
        (void)kevent(kq, &ev, 1, NULL, 0, NULL);
    }
}

int ca_damage_has_pending(void)
{
    pthread_mutex_lock(&g_dmg_lock);
    int v = g_dmg_valid;
    pthread_mutex_unlock(&g_dmg_lock);
    return v;
}

void ca_window_visual_bounds(int32_t x, int32_t y, int32_t w, int32_t h,
                             int titled, ca_dirty_rect_t *out)
{
    if (out == NULL)
        return;
    if (titled) {
        out->x0 = x - 1;
        out->y0 = y - CA_TITLEBAR_HEIGHT - 1;
        out->x1 = x + w + 5; /* includes +3 shadow offset + 2px width */
        out->y1 = y + h + 6; /* includes +4 shadow offset + 2px height */
    } else {
        out->x0 = x;
        out->y0 = y;
        out->x1 = x + w;
        out->y1 = y + h;
    }
}

/* FNV-1a 32-bit hash over sampled/full presented framebuffer for verification */
static uint32_t fb_checksum(const uint8_t *buf, uint32_t w, uint32_t h,
                            uint32_t bpp, uint32_t stride)
{
    uint32_t hash = 2166136261u;
    uint32_t row_bytes = w * (bpp / 8);
    /* Hash first 64x64 region (or full frame if smaller) for fast deterministic
     * verification regardless of display resolution. */
    uint32_t sh = h < 64 ? h : 64;
    uint32_t sb = row_bytes < 256 ? row_bytes : 256;
    for (uint32_t y = 0; y < sh; y++) {
        const uint8_t *row = buf + (size_t)y * stride;
        for (uint32_t x = 0; x < sb; x++) {
            hash ^= row[x];
            hash *= 16777619u;
        }
    }
    return hash;
}

static IOSurfaceRef create_compositor_surface(uint32_t w, uint32_t h,
                                              uint32_t depth, uint32_t stride)
{
    uint32_t bpe = depth / 8;
    if (bpe == 0)
        bpe = 4;
    /* 'BGRA' = 0x42475241 for 32bpp; 'RGB5' = 0x52474235 for 16bpp */
    int32_t pfmt = (depth == 16) ? 0x52474235 : 0x42475241;
    int32_t iw = (int32_t)w;
    int32_t ih = (int32_t)h;
    int32_t ibpe = (int32_t)bpe;
    int32_t ibpr = (int32_t)stride;

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict == NULL)
        return NULL;

    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ibpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ibpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);

    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    CFDictionarySetValue(dict, kIOSurfaceIsGlobal, kCFBooleanTrue);

    IOSurfaceRef surf = IOSurfaceCreate(dict);

    CFRelease(nw);
    CFRelease(nh);
    CFRelease(nbpe);
    CFRelease(nbpr);
    CFRelease(npfmt);
    CFRelease(dict);
    return surf;
}

static float compute_default_scale(uint32_t w, uint32_t h)
{
    const char *env_scale = getenv("EDEN_HIDPI");
    if (env_scale != NULL && strcmp(env_scale, "2") == 0)
        return 2.0f;
    if (w >= 2560u && h >= 1440u)
        return 2.0f;
    return 1.0f;
}

static io_connect_t virtiogpu_ensure_conn_locked(void)
{
    if (g_disp.gpu_conn != MACH_PORT_NULL)
        return g_disp.gpu_conn;
    if (g_disp.gpu_probed)
        return MACH_PORT_NULL;
    g_disp.gpu_probed = 1;
    CFMutableDictionaryRef match = IOServiceMatching("IOVirtIOGPU");
    if (match == NULL)
        return MACH_PORT_NULL;
    io_service_t svc = IOServiceGetMatchingService(kIOMasterPortDefault, match);
    if (svc == MACH_PORT_NULL)
        return MACH_PORT_NULL;
    io_connect_t conn = MACH_PORT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 2, &conn);
    IOObjectRelease(svc);
    if (kr == KERN_SUCCESS && conn != MACH_PORT_NULL) {
        g_disp.gpu_conn = conn;
    }
    return g_disp.gpu_conn;
}

static int virtiogpu_set_mode_locked(uint32_t w, uint32_t h)
{
    io_connect_t conn = virtiogpu_ensure_conn_locked();
    if (conn == MACH_PORT_NULL)
        return -1;
    uint64_t in[2] = { (uint64_t)w, (uint64_t)h };
    uint64_t out[3] = { 0, 0, 0 };
    uint32_t out_cnt = 3;
    kern_return_t kr = IOConnectCallScalarMethod(
        conn, kVirtIOGPUSelectorSetMode, in, 2, out, &out_cnt);
    return (kr == KERN_SUCCESS) ? 0 : -1;
}

static void virtiogpu_flush_rect_locked(int x, int y, int w, int h)
{
    if (g_disp.gpu_conn == MACH_PORT_NULL || w <= 0 || h <= 0)
        return;
    uint64_t in[4] = {
        (uint64_t)(x < 0 ? 0 : x),
        (uint64_t)(y < 0 ? 0 : y),
        (uint64_t)w,
        (uint64_t)h
    };
    (void)IOConnectCallScalarMethod(
        g_disp.gpu_conn, kVirtIOGPUSelectorFlush, in, 4, NULL, NULL);
}

static void ca_display_probe_internal_locked(int force_reprobe)
{
    if (g_disp.probed && !force_reprobe)
        return;
    int first_probe = !g_disp.probed;
    g_disp.probed = 1;

    int fd = g_disp.fbfd;
    int opened_new = 0;
    if (fd < 0) {
        fd = open("/dev/fb", O_RDWR);
        if (fd < 0) {
            g_disp.available = 0;
            g_disp.default_scale = compute_default_scale(CA_DEFAULT_DISP_WIDTH, CA_DEFAULT_DISP_HEIGHT);
            if (!g_disp.scale_user_set)
                g_disp.backing_scale = g_disp.default_scale;
            if (!g_unavail_logged) {
                fprintf(stderr, "NEON-CA /dev/fb unavailable (errno=%d); "
                        "compositor running offscreen only (default=%ux%u)\n",
                        errno, CA_DEFAULT_DISP_WIDTH, CA_DEFAULT_DISP_HEIGHT);
                fflush(stderr);
                g_unavail_logged = 1;
            }
            return;
        }
        opened_new = 1;
    }

    struct fbtype fb;
    int stride = 0;
    memset(&fb, 0, sizeof(fb));
    if (ioctl(fd, FBIOGTYPE, &fb) < 0 ||
        ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0) {
        fprintf(stderr, "NEON-CA /dev/fb ioctl failed (errno=%d)\n", errno);
        fflush(stderr);
        if (opened_new)
            close(fd);
        return;
    }

    /* On initial boot with IOVirtIOGPU, ensure default 1280x800 mode */
    if (first_probe && (fb.fb_width != (int)CA_DEFAULT_DISP_WIDTH ||
                        fb.fb_height != (int)CA_DEFAULT_DISP_HEIGHT)) {
        if (virtiogpu_set_mode_locked(CA_DEFAULT_DISP_WIDTH, CA_DEFAULT_DISP_HEIGHT) == 0) {
            memset(&fb, 0, sizeof(fb));
            stride = 0;
            if (ioctl(fd, FBIOGTYPE, &fb) < 0 ||
                ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0) {
                if (opened_new)
                    close(fd);
                return;
            }
        }
    } else if (first_probe) {
        (void)virtiogpu_ensure_conn_locked();
    }

    if (fb.fb_width <= 0 || fb.fb_height <= 0 ||
        (fb.fb_depth != 32 && fb.fb_depth != 16) ||
        stride < fb.fb_width * (fb.fb_depth / 8)) {
        fprintf(stderr, "NEON-CA /dev/fb unsupported geometry %dx%d@%d stride=%d\n",
                fb.fb_width, fb.fb_height, fb.fb_depth, stride);
        fflush(stderr);
        if (opened_new)
            close(fd);
        return;
    }

    /* If already mapped with identical live geometry, nothing to recreate */
    if (g_disp.available && !opened_new &&
        g_disp.width == (uint32_t)fb.fb_width &&
        g_disp.height == (uint32_t)fb.fb_height &&
        g_disp.depth == (uint32_t)fb.fb_depth &&
        g_disp.stride == (uint32_t)stride) {
        return;
    }

    /* Tear down previous mapping/surface on dynamic modeset */
    if (g_disp.fb_map != NULL && g_disp.map_bytes > 0) {
        munmap(g_disp.fb_map, g_disp.map_bytes);
        g_disp.fb_map = NULL;
        g_disp.map_bytes = 0;
    }
    if (g_disp.comp_surface != NULL) {
        CFRelease(g_disp.comp_surface);
        g_disp.comp_surface = NULL;
        g_disp.comp_surface_id = 0;
    }

    size_t fb_bytes = (size_t)stride * (size_t)fb.fb_height;
    size_t pagesz = (size_t)getpagesize();
    size_t map_bytes = (fb_bytes + pagesz - 1) & ~(pagesz - 1);
    void *map = mmap(NULL, map_bytes, PROT_READ | PROT_WRITE,
                     MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        fprintf(stderr, "NEON-CA /dev/fb mmap failed (errno=%d, size=%zu)\n",
                errno, map_bytes);
        fflush(stderr);
        if (opened_new)
            close(fd);
        g_disp.available = 0;
        return;
    }

    g_disp.fbfd = fd;
    g_disp.width = (uint32_t)fb.fb_width;
    g_disp.height = (uint32_t)fb.fb_height;
    g_disp.depth = (uint32_t)fb.fb_depth;
    g_disp.stride = (uint32_t)stride;
    g_disp.fb_bytes = fb_bytes;
    g_disp.map_bytes = map_bytes;
    g_disp.fb_map = (uint8_t *)map;
    g_disp.available = 1;
    g_disp.default_scale = compute_default_scale(g_disp.width, g_disp.height);
    if (!g_disp.scale_user_set)
        g_disp.backing_scale = g_disp.default_scale;

    g_disp.comp_surface = create_compositor_surface(
        g_disp.width, g_disp.height, g_disp.depth, g_disp.stride);
    if (g_disp.comp_surface != NULL) {
        g_disp.comp_surface_id = IOSurfaceGetID(g_disp.comp_surface);
    } else {
        fprintf(stderr, "NEON-CA compositor IOSurfaceCreate failed (%ux%u)\n",
                g_disp.width, g_disp.height);
        CA_OSLOG_ERROR("compositor IOSurfaceCreate failed %ux%u",
                       g_disp.width, g_disp.height);
    }

    ca_damage_mark_full();
    fprintf(stderr, "NEON-CA display ready fb=%ux%u@%ubpp stride=%u scale=%.1f comp_surf=%u\n",
            g_disp.width, g_disp.height, g_disp.depth, g_disp.stride,
            g_disp.backing_scale, g_disp.comp_surface_id);
    fflush(stderr);
    CA_OSLOG_INFO("display ready fb=%ux%u@%ubpp stride=%u scale=%.1f comp_surf=%u",
                  g_disp.width, g_disp.height, g_disp.depth, g_disp.stride,
                  g_disp.backing_scale, g_disp.comp_surface_id);
}

static void ca_display_probe_locked(void)
{
    ca_display_probe_internal_locked(0);
}

void ca_render_server_init(void)
{
    ca_damage_init();
    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_internal_locked(0);
    pthread_mutex_unlock(&g_ca_lock);
}

void ca_render_server_get_display_size(uint32_t *out_w, uint32_t *out_h)
{
    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    if (out_w != NULL)
        *out_w = g_disp.available ? g_disp.width : 0;
    if (out_h != NULL)
        *out_h = g_disp.available ? g_disp.height : 0;
    pthread_mutex_unlock(&g_ca_lock);
}

void ca_render_server_get_display_metrics(uint32_t *out_present_seq,
                                          uint32_t *out_w,
                                          uint32_t *out_h,
                                          float *out_scale)
{
    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    if (out_present_seq != NULL)
        *out_present_seq = g_disp.present_seq;
    if (out_w != NULL)
        *out_w = g_disp.available ? g_disp.width : CA_DEFAULT_DISP_WIDTH;
    if (out_h != NULL)
        *out_h = g_disp.available ? g_disp.height : CA_DEFAULT_DISP_HEIGHT;
    if (out_scale != NULL)
        *out_scale = (g_disp.backing_scale >= 1.0f) ? g_disp.backing_scale : 1.0f;
    pthread_mutex_unlock(&g_ca_lock);
}

int ca_render_server_set_display_mode(uint32_t width, uint32_t height)
{
    if (width < 640u || height < 480u || width > 7680u || height > 4320u)
        return -1;
    int rc = -1;
    pthread_mutex_lock(&g_ca_lock);
    if (virtiogpu_set_mode_locked(width, height) == 0) {
        ca_display_probe_internal_locked(1);
        rc = 0;
    } else if (g_disp.available && g_disp.width == width && g_disp.height == height) {
        rc = 0;
    }
    pthread_mutex_unlock(&g_ca_lock);
    if (rc == 0 && ca_damage_has_pending())
        ca_damage_notify();
    return rc;
}

/* ---- Software BGRA SrcOver compositor ---- */

struct ca_clip {
    int x0, y0, x1, y1;
};

static inline uint8_t clamp_u8(float v)
{
    if (v <= 0.0f) return 0;
    if (v >= 1.0f) return 255;
    return (uint8_t)(v * 255.0f + 0.5f);
}

static inline uint32_t blend_src_over_bgra(uint32_t dst,
                                           uint8_t sr, uint8_t sg,
                                           uint8_t sb, uint8_t sa)
{
    if (sa == 255) {
        return (255u << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | (uint32_t)sb;
    }
    if (sa == 0)
        return dst;
    uint32_t inv = 255u - (uint32_t)sa;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t da = (dst >> 24) & 0xffu;

    uint32_t ob = (uint32_t)sb + (db * inv + 127u) / 255u;
    uint32_t og = (uint32_t)sg + (dg * inv + 127u) / 255u;
    uint32_t or_ = (uint32_t)sr + (dr * inv + 127u) / 255u;
    uint32_t oa = (uint32_t)sa + (da * inv + 127u) / 255u;
    if (ob > 255u) ob = 255u;
    if (og > 255u) og = 255u;
    if (or_ > 255u) or_ = 255u;
    if (oa > 255u) oa = 255u;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static void fill_rect_bgra(uint8_t *dst_base, uint32_t dst_stride,
                           struct ca_clip clip,
                           float r, float g, float b, float a)
{
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1 || a <= 0.0f)
        return;
    /* Premultiply straight RGBA color */
    uint8_t sa = clamp_u8(a);
    uint8_t sr = clamp_u8(r * a);
    uint8_t sg = clamp_u8(g * a);
    uint8_t sb = clamp_u8(b * a);

    if (sa == 255) {
        uint32_t solid = (255u << 24) | ((uint32_t)sr << 16) |
                         ((uint32_t)sg << 8) | (uint32_t)sb;
        for (int y = clip.y0; y < clip.y1; y++) {
            uint32_t *row = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            for (int x = clip.x0; x < clip.x1; x++)
                row[x] = solid;
        }
    } else {
        for (int y = clip.y0; y < clip.y1; y++) {
            uint32_t *row = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            for (int x = clip.x0; x < clip.x1; x++)
                row[x] = blend_src_over_bgra(row[x], sr, sg, sb, sa);
        }
    }
}

static void blit_iosurface_ref_bgra(uint8_t *dst_base, uint32_t dst_stride,
                                    struct ca_clip clip,
                                    int rx0, int ry0, int rw, int rh,
                                    IOSurfaceRef src, float opacity)
{
    if (src == NULL || clip.x0 >= clip.x1 || clip.y0 >= clip.y1 ||
        rw <= 0 || rh <= 0 || opacity <= 0.0f)
        return;
    if (IOSurfaceLock(src, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return;
    const uint8_t *src_base = (const uint8_t *)IOSurfaceGetBaseAddress(src);
    size_t sw = IOSurfaceGetWidth(src);
    size_t sh = IOSurfaceGetHeight(src);
    size_t sbpr = IOSurfaceGetBytesPerRow(src);
    uint32_t op_u8 = clamp_u8(opacity);

    if (src_base != NULL && sw > 0 && sh > 0 && sbpr >= sw * 4) {
        for (int y = clip.y0; y < clip.y1; y++) {
            size_t sy = (size_t)(((int64_t)(y - ry0) * (int64_t)sh) / rh);
            if (sy >= sh) sy = sh - 1;
            const uint32_t *srow = (const uint32_t *)(src_base + sy * sbpr);
            uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            for (int x = clip.x0; x < clip.x1; x++) {
                size_t sx = (size_t)(((int64_t)(x - rx0) * (int64_t)sw) / rw);
                if (sx >= sw) sx = sw - 1;
                uint32_t sp = srow[sx];
                uint8_t sb = (uint8_t)(sp & 0xffu);
                uint8_t sg = (uint8_t)((sp >> 8) & 0xffu);
                uint8_t sr = (uint8_t)((sp >> 16) & 0xffu);
                uint8_t sa = (uint8_t)((sp >> 24) & 0xffu);
                if (op_u8 < 255) {
                    sb = (uint8_t)((sb * op_u8 + 127u) / 255u);
                    sg = (uint8_t)((sg * op_u8 + 127u) / 255u);
                    sr = (uint8_t)((sr * op_u8 + 127u) / 255u);
                    sa = (uint8_t)((sa * op_u8 + 127u) / 255u);
                }
                drow[x] = blend_src_over_bgra(drow[x], sr, sg, sb, sa);
            }
        }
    }
    IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
}

static void blit_iosurface_bgra(uint8_t *dst_base, uint32_t dst_stride,
                                struct ca_clip clip,
                                int rx0, int ry0, int rw, int rh,
                                uint32_t iosurface_id, float opacity)
{
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1 || rw <= 0 || rh <= 0)
        return;
    IOSurfaceRef src = IOSurfaceLookup((IOSurfaceID)iosurface_id);
    if (src == NULL) {
        fprintf(stderr, "NEON-CA IOSurfaceLookup(%u) returned NULL\n",
                iosurface_id);
        return;
    }
    blit_iosurface_ref_bgra(dst_base, dst_stride, clip,
                            rx0, ry0, rw, rh, src, opacity);
    CFRelease(src);
}

static struct ca_clip clip_intersect(struct ca_clip a, struct ca_clip b)
{
    struct ca_clip r;
    r.x0 = a.x0 > b.x0 ? a.x0 : b.x0;
    r.y0 = a.y0 > b.y0 ? a.y0 : b.y0;
    r.x1 = a.x1 < b.x1 ? a.x1 : b.x1;
    r.y1 = a.y1 < b.y1 ? a.y1 : b.y1;
    return r;
}

static uint32_t composite_node_rec(const ca_layer_node_t *nodes, uint32_t count,
                                   uint32_t idx, float origin_x, float origin_y,
                                   float parent_opacity, struct ca_clip clip,
                                   uint8_t *dst_base, uint32_t dst_stride)
{
    if (idx >= count)
        return 0;
    const ca_layer_node_t *n = &nodes[idx];
    if (n->flags & CA_NODE_HIDDEN)
        return 0;
    float eff_op = parent_opacity * n->opacity;
    if (eff_op <= 0.0f)
        return 0;

    float abs_x = origin_x + n->x;
    float abs_y = origin_y + n->y;
    int rx0 = (int)floorf(abs_x + 0.5f);
    int ry0 = (int)floorf(abs_y + 0.5f);
    int rx1 = (int)floorf(abs_x + n->w + 0.5f);
    int ry1 = (int)floorf(abs_y + n->h + 0.5f);

    struct ca_clip layer_rect = { rx0, ry0, rx1, ry1 };
    struct ca_clip draw_clip = clip_intersect(clip, layer_rect);

    if (n->flags & CA_NODE_HAS_BGCOLOR) {
        fill_rect_bgra(dst_base, dst_stride, draw_clip,
                       n->bg_r, n->bg_g, n->bg_b, n->bg_a * eff_op);
    }
    if ((n->flags & CA_NODE_HAS_IOSURFACE) && n->iosurface_id != 0) {
        blit_iosurface_bgra(dst_base, dst_stride, draw_clip,
                            rx0, ry0, rx1 - rx0, ry1 - ry0,
                            n->iosurface_id, eff_op);
    }

    struct ca_clip child_clip = (n->flags & CA_NODE_MASKS_TO_BOUNDS)
                                ? draw_clip : clip;

    /* Collect direct children and stable-sort by z_position */
    uint32_t children[CA_MAX_TREE_NODES];
    uint32_t nchild = 0;
    for (uint32_t i = 0; i < count && nchild < CA_MAX_TREE_NODES; i++) {
        if (nodes[i].parent_index == (int32_t)idx)
            children[nchild++] = i;
    }
    for (uint32_t i = 1; i < nchild; i++) {
        uint32_t key = children[i];
        float kz = nodes[key].z_position;
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && nodes[children[j]].z_position > kz) {
            children[j + 1] = children[j];
            j--;
        }
        children[j + 1] = key;
    }

    uint32_t rendered = 1;
    for (uint32_t i = 0; i < nchild; i++) {
        rendered += composite_node_rec(nodes, count, children[i],
                                       abs_x, abs_y, eff_op, child_clip,
                                       dst_base, dst_stride);
    }
    return rendered;
}

static uint32_t composite_context_into_buffer_clipped(const struct ca_context *ctx,
                                                      uint8_t *dst_base,
                                                      uint32_t dst_stride,
                                                      int32_t off_x, int32_t off_y,
                                                      struct ca_clip clip)
{
    if (ctx == NULL || ctx->nodes == NULL || ctx->node_count == 0)
        return 0;
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1)
        return 0;
    uint32_t total = 0;
    for (uint32_t i = 0; i < ctx->node_count; i++) {
        if (ctx->nodes[i].parent_index < 0) {
            total += composite_node_rec(ctx->nodes, ctx->node_count, i,
                                        (float)off_x, (float)off_y, 1.0f,
                                        clip, dst_base, dst_stride);
        }
    }
    return total;
}

static uint32_t composite_context_into_buffer(const struct ca_context *ctx,
                                              uint8_t *dst_base, uint32_t dst_w,
                                              uint32_t dst_h, uint32_t dst_stride,
                                              int32_t off_x, int32_t off_y)
{
    struct ca_clip full = { 0, 0, (int)dst_w, (int)dst_h };
    return composite_context_into_buffer_clipped(ctx, dst_base, dst_stride,
                                                 off_x, off_y, full);
}

static int present_iosurface_rect_to_fb_locked(IOSurfaceRef surf,
                                               struct ca_clip dirty,
                                               uint32_t *out_crc)
{
    if (!g_disp.available || g_disp.fb_map == NULL)
        ca_display_probe_locked();
    if (!g_disp.available || g_disp.fb_map == NULL || surf == NULL)
        return 0;

    if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return 0;

    const uint8_t *src = (const uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t sw = IOSurfaceGetWidth(surf);
    size_t sh = IOSurfaceGetHeight(surf);
    size_t sbpr = IOSurfaceGetBytesPerRow(surf);
    size_t sbpe = IOSurfaceGetBytesPerElement(surf);

    if (src == NULL || sw == 0 || sh == 0) {
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        return 0;
    }

    uint32_t copy_w = (uint32_t)(sw < g_disp.width ? sw : g_disp.width);
    uint32_t copy_h = (uint32_t)(sh < g_disp.height ? sh : g_disp.height);
    struct ca_clip bounds = { 0, 0, (int)copy_w, (int)copy_h };
    struct ca_clip r = clip_intersect(dirty, bounds);
    if (r.x0 >= r.x1 || r.y0 >= r.y1) {
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        return 0;
    }

    if (g_disp.depth == 32 && sbpe == 4) {
        if (r.x0 == 0 && r.x1 == (int)g_disp.width && sbpr == g_disp.stride) {
            size_t y_off = (size_t)r.y0 * g_disp.stride;
            size_t bytes = (size_t)(r.y1 - r.y0) * g_disp.stride;
            memcpy(g_disp.fb_map + y_off, src + y_off, bytes);
        } else {
            size_t x_off = (size_t)r.x0 * 4;
            size_t row_bytes = (size_t)(r.x1 - r.x0) * 4;
            for (int y = r.y0; y < r.y1; y++) {
                memcpy(g_disp.fb_map + (size_t)y * g_disp.stride + x_off,
                       src + (size_t)y * sbpr + x_off, row_bytes);
            }
        }
    } else if (g_disp.depth == 16 && sbpe == 4) {
        /* Convert 32-bit BGRA to 16-bit RGB565 for 16bpp GOP/virtio-gpu */
        for (int y = r.y0; y < r.y1; y++) {
            const uint32_t *srow = (const uint32_t *)(src + (size_t)y * sbpr);
            uint16_t *drow = (uint16_t *)(g_disp.fb_map + (size_t)y * g_disp.stride);
            for (int x = r.x0; x < r.x1; x++) {
                uint32_t p = srow[x];
                uint16_t b = (uint16_t)((p & 0xffu) >> 3);
                uint16_t g = (uint16_t)(((p >> 8) & 0xffu) >> 2);
                uint16_t r_ = (uint16_t)(((p >> 16) & 0xffu) >> 3);
                drow[x] = (uint16_t)((r_ << 11) | (g << 5) | b);
            }
        }
    } else {
        fprintf(stderr, "NEON-CA [EDEN-UNIMPL] present format bpp=%u sbpe=%zu\n",
                g_disp.depth, sbpe);
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        return 0;
    }

    virtiogpu_flush_rect_locked(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0);

    /* Hash cached RAM IOSurface (never uncached VRAM), and skip if dirty rect
     * does not touch the 64x64 top-left hash sample and no caller asked for CRC. */
    uint32_t crc = g_disp.last_frame_crc;
    if (out_crc != NULL || g_disp.present_seq == 0 || (r.x0 < 64 && r.y0 < 64)) {
        crc = fb_checksum(src, copy_w, copy_h, (uint32_t)(sbpe * 8), (uint32_t)sbpr);
    }
    g_disp.present_seq++;
    g_disp.last_frame_crc = crc;
    if (out_crc != NULL)
        *out_crc = crc;

    IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
    if (g_disp.present_seq <= 12 || (out_crc != NULL && (g_disp.present_seq % 20) == 0)) {
        fprintf(stderr, "NEON-CA present seq=%u surface=%u fb=%ux%u@%ubpp stride=%u dirty=%d,%d,%dx%d crc=%08x\n",
                g_disp.present_seq, (uint32_t)IOSurfaceGetID(surf),
                g_disp.width, g_disp.height, g_disp.depth, g_disp.stride,
                r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0, crc);
        if (g_disp.present_seq <= 12)
            fflush(stderr);
    }
    if (g_disp.present_seq <= 5) {
        CA_OSLOG_INFO("present seq=%u surface=%u fb=%ux%u crc=%08x",
                      g_disp.present_seq, (uint32_t)IOSurfaceGetID(surf),
                      g_disp.width, g_disp.height, crc);
    }
    return 1;
}

static int present_iosurface_to_fb_locked(IOSurfaceRef surf, uint32_t *out_crc)
{
    ca_display_probe_locked();
    struct ca_clip full = { 0, 0, (int)g_disp.width, (int)g_disp.height };
    return present_iosurface_rect_to_fb_locked(surf, full, out_crc);
}

static struct ca_context *find_ctx_locked(uint32_t ctx_id)
{
    for (int i = 0; i < CA_MAX_CONTEXTS; i++)
        if (g_contexts[i].used && g_contexts[i].context_id == ctx_id)
            return &g_contexts[i];
    return NULL;
}

static void send_reply(mach_msg_header_t *rep, mach_port_t reply_port,
                       int32_t req_id, mach_msg_size_t size)
{
    rep->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep->msgh_size = size;
    rep->msgh_remote_port = reply_port;
    rep->msgh_local_port = MACH_PORT_NULL;
    rep->msgh_reserved = 0;
    rep->msgh_id = req_id + 100;
    kern_return_t kr = mach_msg(rep, MACH_SEND_MSG, size, 0,
                                MACH_PORT_NULL, MACH_PORT_NULL, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS)
        fprintf(stderr, "NEON-CA reply id=%d kr=%d\n", rep->msgh_id, (int)kr);
}

static void handle_create_context(mach_msg_header_t *h)
{
    ca_msg_create_req_t *req = (ca_msg_create_req_t *)h;
    ca_msg_create_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    struct ca_context *slot = NULL;
    for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
        if (!g_contexts[i].used) {
            slot = &g_contexts[i];
            break;
        }
    }
    if (slot != NULL) {
        memset(slot, 0, sizeof(*slot));
        slot->used = 1;
        slot->context_id = g_next_ctx_id++;
        slot->client_pid = req->client_pid;
        slot->display_id = req->display_id;
        slot->level = req->level;
        rep.status = 0;
        rep.context_id = slot->context_id;
    } else {
        rep.status = -1;
    }
    pthread_mutex_unlock(&g_ca_lock);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_CREATE_CONTEXT,
               sizeof(rep));
}

static void handle_destroy_context(mach_msg_header_t *h)
{
    ca_msg_destroy_req_t *req = (ca_msg_destroy_req_t *)h;
    ca_msg_destroy_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    int had_nodes = 0;
    pthread_mutex_lock(&g_ca_lock);
    struct ca_context *ctx = find_ctx_locked(req->context_id);
    if (ctx != NULL) {
        had_nodes = (ctx->node_count > 0);
        free(ctx->nodes);
        ctx->nodes = NULL;
        ctx->node_count = 0;
        ctx->used = 0;
        rep.status = 0;
    } else {
        rep.status = -1;
    }
    pthread_mutex_unlock(&g_ca_lock);
    if (had_nodes) {
        ca_damage_mark_full();
        ca_damage_notify();
    }

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_DESTROY_CONTEXT,
               sizeof(rep));
}

static void handle_commit_tree(mach_msg_header_t *h)
{
    ca_msg_commit_req_t *req = (ca_msg_commit_req_t *)h;
    ca_msg_commit_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) ||
        req->body.msgh_descriptor_count < 1 ||
        req->node_count > CA_MAX_TREE_NODES) {
        rep.status = -2;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE,
                   sizeof(rep));
        return;
    }

    size_t expected_bytes = (size_t)req->node_count * sizeof(ca_layer_node_t);
    if (req->node_count > 0 &&
        (req->nodes_ool.address == NULL || req->nodes_ool.size < expected_bytes)) {
        rep.status = -3;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE,
                   sizeof(rep));
        return;
    }

    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    struct ca_context *ctx = find_ctx_locked(req->context_id);
    if (ctx == NULL) {
        pthread_mutex_unlock(&g_ca_lock);
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE,
                   sizeof(rep));
        return;
    }

    free(ctx->nodes);
    ctx->nodes = NULL;
    ctx->node_count = 0;
    if (req->node_count > 0) {
        ctx->nodes = malloc(expected_bytes);
        if (ctx->nodes != NULL) {
            memcpy(ctx->nodes, req->nodes_ool.address, expected_bytes);
            ctx->node_count = req->node_count;
        }
    }
    ctx->commit_seq++;

    /* Mark damage for committed layer tree and present if requested */
    pthread_mutex_unlock(&g_ca_lock);
    ca_damage_mark_full();
    uint32_t presented = 0;
    uint32_t seq_out = 0, crc_out = 0, dw_out = 0, dh_out = 0;
    if (req->present_now) {
        presented = (uint32_t)ca_render_server_composite_dirty(
            &seq_out, &crc_out, &dw_out, &dh_out);
    } else {
        ca_damage_notify();
    }
    pthread_mutex_lock(&g_ca_lock);

    rep.status = 0;
    rep.commit_seq = ctx->commit_seq;
    rep.compositor_surface_id = g_disp.comp_surface_id;
    rep.presented = presented;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    pthread_mutex_unlock(&g_ca_lock);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE,
               sizeof(rep));
}

static void handle_render_to_surf(mach_msg_header_t *h)
{
    ca_msg_render_req_t *req = (ca_msg_render_req_t *)h;
    ca_msg_render_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    IOSurfaceRef target = IOSurfaceLookup((IOSurfaceID)req->target_surface_id);
    if (target == NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF,
                   sizeof(rep));
        return;
    }

    uint32_t seed = 0;
    if (IOSurfaceLock(target, 0, &seed) != KERN_SUCCESS) {
        CFRelease(target);
        rep.status = -2;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF,
                   sizeof(rep));
        return;
    }

    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(target);
    uint32_t w = (uint32_t)IOSurfaceGetWidth(target);
    uint32_t h_px = (uint32_t)IOSurfaceGetHeight(target);
    uint32_t bpr = (uint32_t)IOSurfaceGetBytesPerRow(target);

    uint32_t rendered = 0;
    pthread_mutex_lock(&g_ca_lock);
    if (base != NULL && w > 0 && h_px > 0) {
        memset(base, 0, (size_t)bpr * h_px);
        if (req->context_id != 0) {
            struct ca_context *ctx = find_ctx_locked(req->context_id);
            if (ctx != NULL) {
                rendered = composite_context_into_buffer(
                    ctx, base, w, h_px, bpr, req->offset_x, req->offset_y);
                rep.status = 0;
            } else {
                rep.status = -3;
            }
        } else {
            for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
                if (g_contexts[i].used && g_contexts[i].node_count > 0) {
                    rendered += composite_context_into_buffer(
                        &g_contexts[i], base, w, h_px, bpr,
                        req->offset_x, req->offset_y);
                }
            }
            rep.status = 0;
        }
    } else {
        rep.status = -4;
    }
    pthread_mutex_unlock(&g_ca_lock);

    IOSurfaceUnlock(target, 0, &seed);
    rep.rendered_nodes = rendered;
    rep.surface_seed = seed;
    CFRelease(target);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF,
               sizeof(rep));
}

static void handle_present_surf(mach_msg_header_t *h)
{
    ca_msg_present_req_t *req = (ca_msg_present_req_t *)h;
    ca_msg_present_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    IOSurfaceRef surf = IOSurfaceLookup((IOSurfaceID)req->surface_id);
    if (surf == NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF,
                   sizeof(rep));
        return;
    }

    pthread_mutex_lock(&g_ca_lock);
    uint32_t crc = 0;
    int ok = present_iosurface_to_fb_locked(surf, &crc);
    rep.status = ok ? 0 : -2;
    rep.present_seq = g_disp.present_seq;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    rep.frame_crc = crc;
    pthread_mutex_unlock(&g_ca_lock);

    CFRelease(surf);
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF,
               sizeof(rep));
}

/* ---- Desktop GUI chrome: 5x7 font, wallpaper, titlebars, menu bar, cursor ---- */

static const uint8_t kFont5x7[95][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* '!' */
    {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00}, /* '"' */
    {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00}, /* '#' */
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, /* '$' */
    {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, /* '%' */
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, /* '&' */
    {0x04,0x04,0x00,0x00,0x00,0x00,0x00}, /* ''' */
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* '(' */
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* ')' */
    {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, /* '*' */
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* '+' */
    {0x00,0x00,0x00,0x00,0x04,0x04,0x08}, /* ',' */
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, /* '-' */
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, /* '.' */
    {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, /* '/' */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* '0' */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* '1' */
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /* '2' */
    {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}, /* '3' */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* '4' */
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* '5' */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* '6' */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* '7' */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* '8' */
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* '9' */
    {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}, /* ':' */
    {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, /* ';' */
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, /* '<' */
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, /* '=' */
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, /* '>' */
    {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, /* '?' */
    {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E}, /* '@' */
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 'A' */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* 'B' */
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* 'C' */
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /* 'D' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* 'E' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* 'F' */
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* 'G' */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 'H' */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 'I' */
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, /* 'J' */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* 'K' */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* 'L' */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* 'M' */
    {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, /* 'N' */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 'O' */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* 'P' */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* 'Q' */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* 'R' */
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /* 'S' */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* 'T' */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 'U' */
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /* 'V' */
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /* 'W' */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* 'X' */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, /* 'Y' */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* 'Z' */
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, /* '[' */
    {0x10,0x10,0x08,0x04,0x02,0x01,0x01}, /* '\\' */
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, /* ']' */
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, /* '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}, /* '_' */
    {0x08,0x04,0x00,0x00,0x00,0x00,0x00}, /* '`' */
    {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, /* 'a' */
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E}, /* 'b' */
    {0x00,0x00,0x0E,0x11,0x10,0x11,0x0E}, /* 'c' */
    {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F}, /* 'd' */
    {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, /* 'e' */
    {0x06,0x09,0x08,0x1E,0x08,0x08,0x08}, /* 'f' */
    {0x00,0x00,0x0F,0x11,0x0F,0x01,0x0E}, /* 'g' */
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x11}, /* 'h' */
    {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, /* 'i' */
    {0x02,0x00,0x06,0x02,0x02,0x12,0x0C}, /* 'j' */
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, /* 'k' */
    {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 'l' */
    {0x00,0x00,0x1A,0x15,0x15,0x15,0x11}, /* 'm' */
    {0x00,0x00,0x1E,0x11,0x11,0x11,0x11}, /* 'n' */
    {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, /* 'o' */
    {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10}, /* 'p' */
    {0x00,0x00,0x0F,0x11,0x0F,0x01,0x01}, /* 'q' */
    {0x00,0x00,0x16,0x19,0x10,0x10,0x10}, /* 'r' */
    {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E}, /* 's' */
    {0x08,0x08,0x1E,0x08,0x08,0x09,0x06}, /* 't' */
    {0x00,0x00,0x11,0x11,0x11,0x11,0x0F}, /* 'u' */
    {0x00,0x00,0x11,0x11,0x11,0x0A,0x04}, /* 'v' */
    {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, /* 'w' */
    {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}, /* 'x' */
    {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, /* 'y' */
    {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}, /* 'z' */
    {0x02,0x04,0x04,0x08,0x04,0x04,0x02}, /* '{' */
    {0x04,0x04,0x04,0x04,0x04,0x04,0x04}, /* '|' */
    {0x08,0x04,0x04,0x02,0x04,0x04,0x08}, /* '}' */
    {0x00,0x08,0x15,0x02,0x00,0x00,0x00}, /* '~' */
};

static inline void put_pixel_bgra(uint8_t *base, uint32_t stride,
                                  struct ca_clip clip, int x, int y,
                                  uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (x < clip.x0 || x >= clip.x1 || y < clip.y0 || y >= clip.y1 || a == 0)
        return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
    if (a == 255) {
        row[x] = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    } else {
        uint8_t sr = (uint8_t)(((uint32_t)r * a + 127u) / 255u);
        uint8_t sg = (uint8_t)(((uint32_t)g * a + 127u) / 255u);
        uint8_t sb = (uint8_t)(((uint32_t)b * a + 127u) / 255u);
        row[x] = blend_src_over_bgra(row[x], sr, sg, sb, a);
    }
}

static void fill_solid_bgra(uint8_t *base, uint32_t stride, struct ca_clip clip,
                            int x, int y, int w, int h,
                            uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    struct ca_clip rclip = clip_intersect(clip, (struct ca_clip){ x, y, x + w, y + h });
    if (rclip.x0 >= rclip.x1 || rclip.y0 >= rclip.y1 || a == 0)
        return;
    if (a == 255) {
        uint32_t px = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        for (int py = rclip.y0; py < rclip.y1; py++) {
            uint32_t *row = (uint32_t *)(base + (size_t)py * stride);
            for (int px_x = rclip.x0; px_x < rclip.x1; px_x++)
                row[px_x] = px;
        }
    } else {
        uint8_t sr = (uint8_t)(((uint32_t)r * a + 127u) / 255u);
        uint8_t sg = (uint8_t)(((uint32_t)g * a + 127u) / 255u);
        uint8_t sb = (uint8_t)(((uint32_t)b * a + 127u) / 255u);
        for (int py = rclip.y0; py < rclip.y1; py++) {
            uint32_t *row = (uint32_t *)(base + (size_t)py * stride);
            for (int px_x = rclip.x0; px_x < rclip.x1; px_x++)
                row[px_x] = blend_src_over_bgra(row[px_x], sr, sg, sb, a);
        }
    }
}

static void fill_circle_bgra(uint8_t *base, uint32_t stride, struct ca_clip clip,
                             int cx, int cy, int rad,
                             uint8_t r, uint8_t g, uint8_t b,
                             uint8_t br, uint8_t bg, uint8_t bb)
{
    int r2 = rad * rad;
    int ir2 = (rad - 1) * (rad - 1);
    for (int dy = -rad; dy <= rad; dy++) {
        for (int dx = -rad; dx <= rad; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= ir2)
                put_pixel_bgra(base, stride, clip, cx + dx, cy + dy, r, g, b, 255);
            else if (d2 <= r2)
                put_pixel_bgra(base, stride, clip, cx + dx, cy + dy, br, bg, bb, 255);
        }
    }
}

static void draw_text_5x7(uint8_t *base, uint32_t stride, struct ca_clip clip,
                          int x, int y, const char *text, int scale,
                          uint8_t r, uint8_t g, uint8_t b, int bold)
{
    if (text == NULL || scale < 1)
        return;
    int adv = 6 * scale;
    for (size_t i = 0; text[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)text[i];
        if (ch < 32 || ch > 126)
            ch = '?';
        const uint8_t *glyph = kFont5x7[ch - 32];
        for (int gy = 0; gy < 7; gy++) {
            uint8_t bits = glyph[gy];
            for (int gx = 0; gx < 5; gx++) {
                if (bits & (1u << (4 - gx))) {
                    int px = x + (int)i * adv + gx * scale;
                    int py = y + gy * scale;
                    for (int sy = 0; sy < scale; sy++) {
                        for (int sx = 0; sx < scale; sx++) {
                            put_pixel_bgra(base, stride, clip, px + sx, py + sy, r, g, b, 255);
                            if (bold)
                                put_pixel_bgra(base, stride, clip, px + sx + 1, py + sy, r, g, b, 255);
                        }
                    }
                }
            }
        }
    }
}

/* Rich multi-stop macOS-style layered aurora/horizon wallpaper, cached once per
 * display resolution so dirty-rect wallpaper redraws are a pure memcpy. */
static void ensure_wallpaper_cache_locked(uint32_t w, uint32_t h)
{
    if (w == 0 || h == 0)
        return;
    if (g_disp.wallpaper_cache != NULL && g_disp.wallpaper_w == w && g_disp.wallpaper_h == h)
        return;
    free(g_disp.wallpaper_cache);
    g_disp.wallpaper_cache = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (g_disp.wallpaper_cache == NULL) {
        g_disp.wallpaper_w = 0;
        g_disp.wallpaper_h = 0;
        return;
    }
    g_disp.wallpaper_w = w;
    g_disp.wallpaper_h = h;

    /* Precompute 1D column curves (O(w) transcendentals instead of O(w*h)) */
    float *w1_c = (float *)malloc((size_t)w * sizeof(float));
    float *w1_w = (float *)malloc((size_t)w * sizeof(float));
    float *w2_c = (float *)malloc((size_t)w * sizeof(float));
    float *w2_w = (float *)malloc((size_t)w * sizeof(float));
    float *rdg  = (float *)malloc((size_t)w * sizeof(float));
    float *gxx  = (float *)malloc((size_t)w * sizeof(float));
    float *vxx  = (float *)malloc((size_t)w * sizeof(float));
    if (!w1_c || !w1_w || !w2_c || !w2_w || !rdg || !gxx || !vxx) {
        free(w1_c); free(w1_w); free(w2_c); free(w2_w); free(rdg); free(gxx); free(vxx);
        free(g_disp.wallpaper_cache); g_disp.wallpaper_cache = NULL;
        return;
    }
    float inv_w = (w > 1) ? (1.0f / (float)(w - 1)) : 0.0f;
    float inv_h = (h > 1) ? (1.0f / (float)(h - 1)) : 0.0f;
    for (uint32_t x = 0; x < w; x++) {
        float tx = (float)x * inv_w;
        w1_c[x] = 0.38f + 0.14f * sinf(tx * 4.2f - 0.6f) + 0.05f * cosf(tx * 7.5f);
        w1_w[x] = 0.55f + 0.45f * tx;
        w2_c[x] = 0.60f + 0.12f * cosf(tx * 3.6f + 0.9f) - 0.04f * sinf(tx * 6.0f);
        w2_w[x] = 0.45f + 0.55f * (1.0f - tx);
        rdg[x]  = 0.80f + 0.055f * sinf(tx * 5.2f + 1.1f) + 0.025f * sinf(tx * 11.0f);
        float gx = tx - 0.78f;
        gxx[x]  = gx * gx * 2.4f;
        float vx = (tx - 0.5f) * 2.0f;
        vxx[x]  = vx * vx;
    }

    for (uint32_t y = 0; y < h; y++) {
        float ty = (float)y * inv_h;
        float br0, bg0, bb0;
        if (ty < 0.34f) {
            float k = ty * (1.0f / 0.34f);
            br0 = 14.0f + k * 10.0f;
            bg0 = 24.0f + k * 44.0f;
            bb0 = 64.0f + k * 78.0f;
        } else if (ty < 0.68f) {
            float k = (ty - 0.34f) * (1.0f / 0.34f);
            br0 = 24.0f + k * 40.0f;
            bg0 = 68.0f + k * 36.0f;
            bb0 = 142.0f + k * 44.0f;
        } else {
            float k = (ty - 0.68f) * (1.0f / 0.32f);
            br0 = 64.0f + k * 54.0f;
            bg0 = 104.0f - k * 38.0f;
            bb0 = 186.0f - k * 28.0f;
        }
        float gy = ty - 0.24f;
        float gyy = gy * gy * 3.2f;
        float vy = (ty - 0.5f) * 2.0f;
        float vyy = vy * vy;
        uint32_t *row = g_disp.wallpaper_cache + (size_t)y * w;

        for (uint32_t x = 0; x < w; x++) {
            float r_ = br0, g_ = bg0, b_ = bb0;
            /* Fast smooth rational aurora ribbons (zero per-pixel expf) */
            float d1 = ty - w1_c[x];
            float b1 = w1_w[x] / (1.0f + d1 * d1 * 48.0f);
            r_ += b1 * 28.0f;
            g_ += b1 * 116.0f;
            b_ += b1 * 124.0f;

            float d2 = ty - w2_c[x];
            float b2 = w2_w[x] / (1.0f + d2 * d2 * 34.0f);
            r_ += b2 * 136.0f;
            g_ += b2 * 48.0f;
            b_ += b2 * 118.0f;

            float glow = 1.0f / (1.0f + gxx[x] + gyy);
            r_ += glow * 34.0f;
            g_ += glow * 72.0f;
            b_ += glow * 104.0f;

            float ridge = rdg[x];
            if (ty > ridge) {
                float rk = (ty - ridge) * 4.545f;
                if (rk > 1.0f) rk = 1.0f;
                float a = 0.38f * rk;
                r_ = r_ * (1.0f - a) + 26.0f * a;
                g_ = g_ * (1.0f - a) + 24.0f * a;
                b_ = b_ * (1.0f - a) + 58.0f * a;
            }

            float vig = 1.0f - 0.07f * (vxx[x] + vyy);
            r_ *= vig; g_ *= vig; b_ *= vig;
            if (r_ < 0.0f) r_ = 0.0f; else if (r_ > 255.0f) r_ = 255.0f;
            if (g_ < 0.0f) g_ = 0.0f; else if (g_ > 255.0f) g_ = 255.0f;
            if (b_ < 0.0f) b_ = 0.0f; else if (b_ > 255.0f) b_ = 255.0f;
            row[x] = (255u << 24) | ((uint32_t)(uint8_t)(r_ + 0.5f) << 16) |
                     ((uint32_t)(uint8_t)(g_ + 0.5f) << 8) | (uint32_t)(uint8_t)(b_ + 0.5f);
        }
    }
    free(w1_c); free(w1_w); free(w2_c); free(w2_w); free(rdg); free(gxx); free(vxx);
}

static void draw_desktop_wallpaper_bgra(uint8_t *base, uint32_t w, uint32_t h,
                                        uint32_t stride, struct ca_clip clip)
{
    if (w == 0 || h == 0)
        return;
    struct ca_clip r = clip_intersect(clip, (struct ca_clip){ 0, 0, (int)w, (int)h });
    if (r.x0 >= r.x1 || r.y0 >= r.y1)
        return;
    ensure_wallpaper_cache_locked(w, h);
    if (g_disp.wallpaper_cache != NULL) {
        size_t copy_bytes = (size_t)(r.x1 - r.x0) * 4;
        for (int y = r.y0; y < r.y1; y++) {
            memcpy(base + (size_t)y * stride + (size_t)r.x0 * 4,
                   g_disp.wallpaper_cache + (size_t)y * w + (size_t)r.x0,
                   copy_bytes);
        }
        return;
    }
    for (int y = r.y0; y < r.y1; y++) {
        uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
        for (int x = r.x0; x < r.x1; x++)
            row[x] = 0xFF1A3678u;
    }
}

static void draw_window_chrome_bgra(uint8_t *base, uint32_t stride,
                                    struct ca_clip full,
                                    const ca_window_snapshot_t *win)
{
    int x = win->x;
    int y = win->y;
    int w = win->w;
    int h = win->h;
    int tb_y = y - CA_TITLEBAR_HEIGHT;
    int total_h = h + CA_TITLEBAR_HEIGHT;

    /* Soft drop shadow */
    fill_solid_bgra(base, stride, full, x + 3, tb_y + 4, w + 2, total_h + 2,
                    10, 14, 24, 96);

    /* 1px crisp outer border around titlebar + client content */
    uint8_t br = win->focused ? 36 : 92;
    uint8_t bg = win->focused ? 44 : 102;
    uint8_t bb = win->focused ? 58 : 118;
    fill_solid_bgra(base, stride, full, x - 1, tb_y - 1, w + 2, 1, br, bg, bb, 255);
    fill_solid_bgra(base, stride, full, x - 1, y + h, w + 2, 1, br, bg, bb, 255);
    fill_solid_bgra(base, stride, full, x - 1, tb_y, 1, total_h, br, bg, bb, 255);
    fill_solid_bgra(base, stride, full, x + w, tb_y, 1, total_h, br, bg, bb, 255);

    /* 26px titlebar vertical gradient */
    struct ca_clip tb_clip = clip_intersect(full, (struct ca_clip){ x, tb_y, x + w, y });
    for (int py = tb_clip.y0; py < tb_clip.y1; py++) {
        float t = (float)(py - tb_y) / (float)(CA_TITLEBAR_HEIGHT - 1);
        uint8_t tr, tg, tb;
        if (win->focused) {
            tr = (uint8_t)(244.0f - t * 20.0f);
            tg = (uint8_t)(247.0f - t * 18.0f);
            tb = (uint8_t)(252.0f - t * 12.0f);
        } else {
            tr = (uint8_t)(210.0f - t * 14.0f);
            tg = (uint8_t)(216.0f - t * 14.0f);
            tb = (uint8_t)(226.0f - t * 12.0f);
        }
        uint32_t px = (255u << 24) | ((uint32_t)tr << 16) | ((uint32_t)tg << 8) | (uint32_t)tb;
        uint32_t *row = (uint32_t *)(base + (size_t)py * stride);
        for (int px_x = tb_clip.x0; px_x < tb_clip.x1; px_x++)
            row[px_x] = px;
    }
    /* Bottom titlebar separator */
    fill_solid_bgra(base, stride, full, x, y - 1, w, 1, 178, 188, 204, 255);

    /* macOS traffic-light controls: Close (red), Minimize (amber), Zoom (green) */
    int btn_cy = tb_y + CA_TITLEBAR_HEIGHT / 2;
    if (win->focused) {
        fill_circle_bgra(base, stride, tb_clip, x + 14, btn_cy, 6,
                         255, 95, 86, 224, 68, 62);   /* Close (red) */
        fill_circle_bgra(base, stride, tb_clip, x + 34, btn_cy, 6,
                         255, 189, 46, 222, 161, 35); /* Minimize (amber) */
        fill_circle_bgra(base, stride, tb_clip, x + 54, btn_cy, 6,
                         39, 201, 63, 26, 171, 41);   /* Zoom (green) */
    } else {
        fill_circle_bgra(base, stride, tb_clip, x + 14, btn_cy, 6,
                         176, 184, 196, 148, 156, 168);
        fill_circle_bgra(base, stride, tb_clip, x + 34, btn_cy, 6,
                         176, 184, 196, 148, 156, 168);
        fill_circle_bgra(base, stride, tb_clip, x + 54, btn_cy, 6,
                         176, 184, 196, 148, 156, 168);
    }

    /* Centered title string */
    const char *title = (win->title[0] != '\0') ? win->title : "Window";
    int tlen = (int)strlen(title);
    int tw = tlen * 6;
    int tx = x + (w - tw) / 2;
    if (tx < x + 70)
        tx = x + 70;
    int ty = tb_y + (CA_TITLEBAR_HEIGHT - 7) / 2;
    struct ca_clip text_clip = clip_intersect(tb_clip, (struct ca_clip){ x + 68, tb_y, x + w - 8, y });
    if (win->focused)
        draw_text_5x7(base, stride, text_clip, tx, ty, title, 1, 24, 32, 44, 1);
    else
        draw_text_5x7(base, stride, text_clip, tx, ty, title, 1, 88, 99, 116, 0);

    /* Subtle live-resize highlight border when actively resizing */
    if (win->resizing) {
        fill_solid_bgra(base, stride, full, x - 1, tb_y - 1, w + 2, 2, 38, 126, 232, 255);
        fill_solid_bgra(base, stride, full, x - 1, y + h - 1, w + 2, 2, 38, 126, 232, 255);
    }
}

static void draw_menubar_bgra(uint8_t *base, uint32_t w, uint32_t h,
                              uint32_t stride, struct ca_clip clip,
                              const ca_desktop_snapshot_t *desk)
{
    int mb_h = CA_MENUBAR_HEIGHT;
    if ((int)h < mb_h)
        mb_h = (int)h;
    struct ca_clip bar = clip_intersect(clip, (struct ca_clip){ 0, 0, (int)w, mb_h });
    if (bar.x0 >= bar.x1 || bar.y0 >= bar.y1)
        return;

    /* Translucent frosted-glass 26px top menu bar alpha-blended over wallpaper */
    int grad_y1 = bar.y1 < (mb_h - 1) ? bar.y1 : (mb_h - 1);
    for (int y = bar.y0; y < grad_y1; y++) {
        float t = (mb_h > 2) ? ((float)y / (float)(mb_h - 2)) : 0.0f;
        uint32_t sr = (uint32_t)(248.0f - t * 14.0f);
        uint32_t sg = (uint32_t)(250.0f - t * 12.0f);
        uint32_t sb = (uint32_t)(255.0f - t * 8.0f);
        uint32_t sa = (y == 0) ? 232u : 212u;
        uint32_t inv = 255u - sa;
        uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
        for (int x = bar.x0; x < bar.x1; x++) {
            uint32_t dst = row[x];
            uint32_t dr = (dst >> 16) & 0xffu;
            uint32_t dg = (dst >> 8) & 0xffu;
            uint32_t db = dst & 0xffu;
            uint32_t or_ = (sr * sa + dr * inv) / 255u;
            uint32_t og = (sg * sa + dg * inv) / 255u;
            uint32_t ob = (sb * sa + db * inv) / 255u;
            row[x] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
        }
    }
    if (mb_h >= 1)
        fill_solid_bgra(base, stride, bar, 0, mb_h - 1, (int)w, 1, 40, 56, 84, 72);

    /* Small geometric EdenOS diamond accent mark */
    int ecx = 14, ecy = mb_h / 2;
    for (int dy = -5; dy <= 5; dy++) {
        int span = 5 - (dy < 0 ? -dy : dy);
        for (int dx = -span; dx <= span; dx++) {
            if (dy <= 0)
                put_pixel_bgra(base, stride, bar, ecx + dx, ecy + dy, 38, 126, 232, 255);
            else
                put_pixel_bgra(base, stride, bar, ecx + dx, ecy + dy, 240, 92, 74, 255);
        }
    }

    int text_y = (mb_h - 7) / 2;
    int right_limit = (int)w - 64;
    if (right_limit < 120) right_limit = (int)w;
    struct ca_clip menu_clip = clip_intersect(bar, (struct ca_clip){ 26, 0, right_limit, mb_h });

    /* Active-application left-side menu bar: Bold App Name + App Menus */
    const char *app_name = "EdenOS";
    if (desk != NULL && desk->active_app[0] != '\0')
        app_name = desk->active_app;
    else if (desk != NULL && desk->active_title[0] != '\0')
        app_name = desk->active_title;
    int cur_x = 28;
    draw_text_5x7(base, stride, menu_clip, cur_x, text_y, app_name, 1, 18, 26, 40, 1);
    cur_x += (int)strlen(app_name) * 6 + 14;

    const char *menus = (desk != NULL && desk->active_menu[0] != '\0')
        ? desk->active_menu : "File  Edit  View  Window  Help";
    if (cur_x < right_limit - 20)
        draw_text_5x7(base, stride, menu_clip, cur_x, text_y, menus, 1, 44, 54, 72, 0);

    /* Right-aligned live HH:MM fallback clock (skipped when SystemUIServer owns right strip) */
    if (desk == NULL || !desk->has_status_bar) {
        char clock_buf[16];
        time_t now = time(NULL);
        struct tm tm_now;
        if (localtime_r(&now, &tm_now) != NULL) {
            snprintf(clock_buf, sizeof(clock_buf), "%02d:%02d",
                     tm_now.tm_hour, tm_now.tm_min);
            g_disp.last_clock_hour = tm_now.tm_hour;
            g_disp.last_clock_min = tm_now.tm_min;
            g_disp.clock_drawn = 1;
        } else {
            snprintf(clock_buf, sizeof(clock_buf), "00:00");
        }
        int cw = (int)strlen(clock_buf) * 6;
        int cx = (int)w - cw - 14;
        if (cx > 120)
            draw_text_5x7(base, stride, bar, cx, text_y, clock_buf, 1, 24, 32, 46, 1);
    }
}

static void draw_app_switcher_bgra(uint8_t *base, uint32_t w, uint32_t h,
                                   uint32_t stride, struct ca_clip clip,
                                   const ca_desktop_snapshot_t *desk)
{
    if (desk == NULL || !desk->switcher_active || desk->switcher_count <= 0)
        return;
    int count = desk->switcher_count;
    if (count > CA_SWITCHER_MAX_APPS) count = CA_SWITCHER_MAX_APPS;
    int tile_w = 104;
    int gap = 12;
    int pad = 18;
    int panel_w = pad * 2 + count * tile_w + (count - 1) * gap;
    int panel_h = 98;
    if (panel_w > (int)w - 40) panel_w = (int)w - 40;
    int px = ((int)w - panel_w) / 2;
    int py = ((int)h - panel_h) / 2;
    struct ca_clip panel = clip_intersect(clip, (struct ca_clip){ px, py, px + panel_w, py + panel_h });
    if (panel.x0 >= panel.x1 || panel.y0 >= panel.y1)
        return;

    /* Translucent dark-frosted HUD backdrop + crisp light border */
    fill_solid_bgra(base, stride, panel, px, py, panel_w, panel_h, 22, 28, 40, 224);
    fill_solid_bgra(base, stride, panel, px, py, panel_w, 1, 120, 140, 175, 220);
    fill_solid_bgra(base, stride, panel, px, py + panel_h - 1, panel_w, 1, 120, 140, 175, 220);
    fill_solid_bgra(base, stride, panel, px, py, 1, panel_h, 120, 140, 175, 220);
    fill_solid_bgra(base, stride, panel, px + panel_w - 1, py, 1, panel_h, 120, 140, 175, 220);

    static const uint8_t kBadgeColors[6][3] = {
        { 46, 134, 238 }, { 236, 94, 78 }, { 46, 184, 114 },
        { 168, 98, 236 }, { 236, 162, 46 }, { 56, 178, 196 }
    };
    for (int i = 0; i < count; i++) {
        int tx = px + pad + i * (tile_w + gap);
        int ty = py + 12;
        int th = panel_h - 24;
        int sel = (i == desk->switcher_selected);
        if (sel) {
            fill_solid_bgra(base, stride, panel, tx, ty, tile_w, th, 60, 82, 116, 235);
            fill_solid_bgra(base, stride, panel, tx, ty, tile_w, 2, 110, 180, 255, 255);
            fill_solid_bgra(base, stride, panel, tx, ty + th - 2, tile_w, 2, 110, 180, 255, 255);
            fill_solid_bgra(base, stride, panel, tx, ty, 2, th, 110, 180, 255, 255);
            fill_solid_bgra(base, stride, panel, tx + tile_w - 2, ty, 2, th, 110, 180, 255, 255);
        } else {
            fill_solid_bgra(base, stride, panel, tx, ty, tile_w, th, 36, 44, 60, 180);
        }
        /* Colored app icon square with 2-char initials */
        int ix = tx + (tile_w - 38) / 2;
        int iy = ty + 8;
        const uint8_t *col = kBadgeColors[i % 6];
        fill_solid_bgra(base, stride, panel, ix, iy, 38, 38, col[0], col[1], col[2], 255);
        const char *name = desk->switcher_apps[i][0] ? desk->switcher_apps[i] : "App";
        char init[3] = { name[0], name[1] ? name[1] : ' ', '\0' };
        draw_text_5x7(base, stride, panel, ix + 13, iy + 15, init, 1, 255, 255, 255, 1);
        /* Label */
        char short_name[15];
        strncpy(short_name, name, sizeof(short_name) - 1);
        short_name[sizeof(short_name) - 1] = '\0';
        int lw = (int)strlen(short_name) * 6;
        int lx = tx + (tile_w - lw) / 2;
        if (lx < tx + 4) lx = tx + 4;
        struct ca_clip lclip = clip_intersect(panel, (struct ca_clip){ tx + 3, ty + 52, tx + tile_w - 3, ty + th - 2 });
        draw_text_5x7(base, stride, lclip, lx, ty + 56, short_name, 1, 240, 245, 255, sel ? 1 : 0);
    }
}

/* 14x20 crisp macOS-style arrow cursor (hotspot at 0,0): '#' = border, '@' = white fill */
static const char *kCursorArrow[20] = {
    "#.............",
    "##............",
    "#@#...........",
    "#@@#..........",
    "#@@@#.........",
    "#@@@@#........",
    "#@@@@@#.......",
    "#@@@@@@#......",
    "#@@@@@@@#.....",
    "#@@@@@@@@#....",
    "#@@@@@@@@@#...",
    "#@@@@@#####...",
    "#@@#@@#.......",
    "#@##@@#.......",
    "##..#@@#......",
    "....#@@#......",
    ".....#@@#.....",
    ".....#@@#.....",
    "......##......",
    "..............",
};

static void draw_cursor_arrow_bgra(uint8_t *base, uint32_t stride,
                                   struct ca_clip full, int cx, int cy)
{
    /* Pass 1: soft alpha-blended drop shadow (+1, +2) */
    for (int y = 0; y < 20; y++) {
        const char *row = kCursorArrow[y];
        for (int x = 0; x < 14; x++) {
            if (row[x] != '.')
                put_pixel_bgra(base, stride, full, cx + x + 1, cy + y + 2, 0, 0, 0, 108);
        }
    }
    /* Pass 2: crisp dark outline + pure white body */
    for (int y = 0; y < 20; y++) {
        const char *row = kCursorArrow[y];
        for (int x = 0; x < 14; x++) {
            if (row[x] == '#')
                put_pixel_bgra(base, stride, full, cx + x, cy + y, 16, 20, 28, 255);
            else if (row[x] == '@')
                put_pixel_bgra(base, stride, full, cx + x, cy + y, 255, 255, 255, 255);
        }
    }
}

static void draw_cursor_bgra(uint8_t *base, uint32_t stride, struct ca_clip full,
                             int cx, int cy, const ca_desktop_snapshot_t *desk)
{
    int w = desk->cursor_w, h = desk->cursor_h;
    int ox = cx - desk->cursor_hx, oy = cy - desk->cursor_hy;
    int x, y;
    if (w <= 0 || h <= 0 || w > CA_CURSOR_MAX || h > CA_CURSOR_MAX) {
        draw_cursor_arrow_bgra(base, stride, full, cx, cy);
        return;
    }
    /* Soft drop shadow (+1, +2), then the premultiplied RGBA bitmap. */
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const uint8_t *p = desk->cursor_bitmap + ((size_t)y * w + x) * 4;
            if (p[3] != 0)
                put_pixel_bgra(base, stride, full, ox + x + 1, oy + y + 2,
                               0, 0, 0, (uint32_t)p[3] / 2);
        }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const uint8_t *p = desk->cursor_bitmap + ((size_t)y * w + x) * 4;
            if (p[3] != 0)
                put_pixel_bgra(base, stride, full, ox + x, oy + y,
                               p[0], p[1], p[2], p[3]);
        }
}

int ca_render_server_check_clock_dirty(void)
{
    time_t now = time(NULL);
    struct tm tm_now;
    if (localtime_r(&now, &tm_now) == NULL)
        return 0;

    int changed = 0;
    uint32_t dw = 0;
    pthread_mutex_lock(&g_ca_lock);
    if (g_disp.available) {
        dw = g_disp.width;
        if (!g_disp.clock_drawn ||
            g_disp.last_clock_hour != tm_now.tm_hour ||
            g_disp.last_clock_min != tm_now.tm_min) {
            changed = 1;
        }
    }
    pthread_mutex_unlock(&g_ca_lock);

    if (changed && dw > 0) {
        int32_t x0 = (dw > 80) ? (int32_t)(dw - 80) : 0;
        ca_damage_mark_rect(x0, 0, (int32_t)dw, CA_MENUBAR_HEIGHT);
    }
    return changed;
}

uint32_t ca_render_server_reap_dead_contexts(void)
{
    uint32_t reaped = 0;
    int had_nodes = 0;
    pthread_mutex_lock(&g_ca_lock);
    for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
        if (!g_contexts[i].used || g_contexts[i].client_pid <= 1)
            continue;
        if (kill((pid_t)g_contexts[i].client_pid, 0) < 0 && errno == ESRCH) {
            if (g_contexts[i].node_count > 0)
                had_nodes = 1;
            free(g_contexts[i].nodes);
            g_contexts[i].nodes = NULL;
            g_contexts[i].node_count = 0;
            g_contexts[i].used = 0;
            reaped++;
        }
    }
    pthread_mutex_unlock(&g_ca_lock);
    if (had_nodes)
        ca_damage_mark_full();
    return reaped;
}

int ca_render_server_composite_dirty(uint32_t *out_present_seq,
                                     uint32_t *out_crc,
                                     uint32_t *out_disp_w,
                                     uint32_t *out_disp_h)
{
    int valid = 0;
    int full_dmg = 0;
    ca_dirty_rect_t dr = { 0, 0, 0, 0 };

    pthread_mutex_lock(&g_dmg_lock);
    if (g_dmg_valid) {
        valid = 1;
        full_dmg = g_dmg_full;
        dr = g_dmg_rect;
        g_dmg_valid = 0;
        g_dmg_full = 0;
        g_dmg_rect.x0 = g_dmg_rect.y0 = g_dmg_rect.x1 = g_dmg_rect.y1 = 0;
    }
    pthread_mutex_unlock(&g_dmg_lock);

    if (!valid) {
        pthread_mutex_lock(&g_ca_lock);
        ca_display_probe_locked();
        if (out_present_seq != NULL) *out_present_seq = g_disp.present_seq;
        if (out_crc != NULL) *out_crc = g_disp.last_frame_crc;
        if (out_disp_w != NULL) *out_disp_w = g_disp.width;
        if (out_disp_h != NULL) *out_disp_h = g_disp.height;
        pthread_mutex_unlock(&g_ca_lock);
        return 0;
    }

    ca_window_snapshot_t wins[64];
    ca_desktop_snapshot_t desk;
    size_t nwins = sls_collect_visible_windows(wins, 64);
    sls_get_desktop_snapshot(&desk);
    int presented = 0;
    uint32_t crc = 0;

    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);

    pthread_mutex_lock(&g_ca_lock);
    if (!g_disp.available || g_disp.comp_surface == NULL)
        ca_display_probe_locked();
    int dirty_w = 0, dirty_h = 0;
    if (g_disp.available && g_disp.comp_surface != NULL) {
        struct ca_clip full = { 0, 0, (int)g_disp.width, (int)g_disp.height };
        struct ca_clip dirty = full_dmg
            ? full
            : clip_intersect(full, (struct ca_clip){ dr.x0, dr.y0, dr.x1, dr.y1 });

        if (dirty.x0 < dirty.x1 && dirty.y0 < dirty.y1) {
            if (IOSurfaceLock(g_disp.comp_surface, 0, NULL) == KERN_SUCCESS) {
                uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_disp.comp_surface);
                size_t bpr = IOSurfaceGetBytesPerRow(g_disp.comp_surface);
                if (base != NULL) {
                    /* 1. Wallpaper strictly inside dirty rect */
                    draw_desktop_wallpaper_bgra(base, g_disp.width, g_disp.height,
                                                (uint32_t)bpr, dirty);

                    /* 2. Z-ordered windows intersecting dirty rect (excluding menubar extras) */
                    for (size_t i = 0; i < nwins; i++) {
                        if (wins[i].menubar_extra)
                            continue;
                        ca_dirty_rect_t wb;
                        ca_window_visual_bounds(wins[i].x, wins[i].y,
                                                wins[i].w, wins[i].h,
                                                wins[i].titled, &wb);
                        struct ca_clip wclip = clip_intersect(
                            dirty, (struct ca_clip){ wb.x0, wb.y0, wb.x1, wb.y1 });
                        if (wclip.x0 >= wclip.x1 || wclip.y0 >= wclip.y1)
                            continue;

                        if (wins[i].titled)
                            draw_window_chrome_bgra(base, (uint32_t)bpr, dirty, &wins[i]);
                        struct ca_clip wr = {
                            wins[i].x, wins[i].y,
                            wins[i].x + wins[i].w, wins[i].y + wins[i].h
                        };
                        struct ca_clip clip = clip_intersect(dirty, wr);
                        blit_iosurface_ref_bgra(base, (uint32_t)bpr, clip,
                                                wins[i].x, wins[i].y,
                                                wins[i].w, wins[i].h,
                                                wins[i].surface, wins[i].alpha);
                    }

                    /* 3. CARenderServer layer-tree contexts clipped to dirty rect */
                    for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
                        if (g_contexts[i].used && g_contexts[i].node_count > 0) {
                            composite_context_into_buffer_clipped(
                                &g_contexts[i], base, (uint32_t)bpr, 0, 0, dirty);
                        }
                    }

                    /* 4. 26px top menu bar (hidden on login screen until session ready) */
                    if (!(desk.login_mode && !desk.session_ready) && dirty.y0 < CA_MENUBAR_HEIGHT) {
                        draw_menubar_bgra(base, g_disp.width, g_disp.height,
                                          (uint32_t)bpr, dirty, &desk);
                    }

                    /* 4b. SystemUIServer top-right menu bar extras composited over menu bar */
                    if (!(desk.login_mode && !desk.session_ready)) {
                        for (size_t i = 0; i < nwins; i++) {
                            if (!wins[i].menubar_extra)
                                continue;
                            struct ca_clip wr = {
                                wins[i].x, wins[i].y,
                                wins[i].x + wins[i].w, wins[i].y + wins[i].h
                            };
                            struct ca_clip clip = clip_intersect(dirty, wr);
                            if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1)
                                continue;
                            blit_iosurface_ref_bgra(base, (uint32_t)bpr, clip,
                                                    wins[i].x, wins[i].y,
                                                    wins[i].w, wins[i].h,
                                                    wins[i].surface, wins[i].alpha);
                        }
                    }

                    /* 4c. Cmd+Tab application switcher HUD overlay if active */
                    if (desk.switcher_active && desk.switcher_count > 0) {
                        draw_app_switcher_bgra(base, g_disp.width, g_disp.height,
                                               (uint32_t)bpr, dirty, &desk);
                    }

                    /* 5. Crisp alpha-blended cursor if it intersects dirty rect */
                    if (desk.cursor_visible) {
                        int cx = desk.cursor_x;
                        int cy = desk.cursor_y;
                        int w = desk.cursor_w > 0 ? desk.cursor_w : 14;
                        int h = desk.cursor_h > 0 ? desk.cursor_h : 20;
                        int x0 = cx - desk.cursor_hx;
                        int y0 = cy - desk.cursor_hy;
                        struct ca_clip cb = { x0, y0, x0 + w + 1, y0 + h + 2 };
                        struct ca_clip ci = clip_intersect(dirty, cb);
                        if (ci.x0 < ci.x1 && ci.y0 < ci.y1)
                            draw_cursor_bgra(base, (uint32_t)bpr, dirty, cx, cy, &desk);
                    }
                }
                IOSurfaceUnlock(g_disp.comp_surface, 0, NULL);
                dirty_w = dirty.x1 - dirty.x0;
                dirty_h = dirty.y1 - dirty.y0;
                presented = present_iosurface_rect_to_fb_locked(
                    g_disp.comp_surface, dirty, out_crc != NULL ? &crc : NULL);
            }
        }
    }
    if (presented) {
        clock_gettime(CLOCK_MONOTONIC, &t_end);
        uint64_t dt_us = (uint64_t)((t_end.tv_sec - t_start.tv_sec) * 1000000LL +
                                    (t_end.tv_nsec - t_start.tv_nsec) / 1000LL);
        g_disp.perf_frames++;
        g_disp.perf_total_us += dt_us;
        if (dt_us > g_disp.perf_max_us) g_disp.perf_max_us = dt_us;
        int is_small_dirty = (dirty_w <= 128 && dirty_h <= 128);
        if (is_small_dirty) {
            g_disp.perf_cursor_frames++;
            g_disp.perf_cursor_total_us += dt_us;
        }
        if (g_disp.perf_frames == 5 || (g_disp.perf_frames % 30) == 0) {
            uint64_t avg_us = g_disp.perf_total_us / g_disp.perf_frames;
            uint64_t cavg_us = g_disp.perf_cursor_frames
                ? (g_disp.perf_cursor_total_us / g_disp.perf_cursor_frames) : 0;
            fprintf(stderr, "NEON-CA perf frames=%llu avg_us=%llu max_us=%llu cursor_frames=%llu cursor_avg_us=%llu last_dirty=%dx%d\n",
                    (unsigned long long)g_disp.perf_frames,
                    (unsigned long long)avg_us,
                    (unsigned long long)g_disp.perf_max_us,
                    (unsigned long long)g_disp.perf_cursor_frames,
                    (unsigned long long)cavg_us,
                    dirty_w, dirty_h);
        }
    }
    if (out_present_seq != NULL)
        *out_present_seq = g_disp.present_seq;
    if (out_crc != NULL)
        *out_crc = g_disp.last_frame_crc;
    if (out_disp_w != NULL)
        *out_disp_w = g_disp.width;
    if (out_disp_h != NULL)
        *out_disp_h = g_disp.height;
    pthread_mutex_unlock(&g_ca_lock);

    for (size_t i = 0; i < nwins; i++) {
        if (wins[i].surface != NULL)
            CFRelease(wins[i].surface);
    }
    return presented;
}

int ca_render_server_composite_and_present(uint32_t *out_present_seq,
                                           uint32_t *out_crc,
                                           uint32_t *out_disp_w,
                                           uint32_t *out_disp_h)
{
    ca_damage_mark_full();
    return ca_render_server_composite_dirty(out_present_seq, out_crc,
                                            out_disp_w, out_disp_h);
}

/* 60 Hz (~16 ms) frame-paced compositor loop: coalesces consecutive pointer
 * moves and dirty rects between frames instead of presenting per HID event. */
void ca_render_server_run_compositor_loop(void)
{
    ca_damage_init();
    const int64_t kFrameNs = 16000000LL; /* ~62.5 Hz / 16 ms */
    int64_t last_frame_ns = 0;
    for (;;) {
        if (ca_damage_has_pending()) {
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            int64_t now_ns = (int64_t)now.tv_sec * 1000000000LL + (int64_t)now.tv_nsec;
            int64_t elapsed = now_ns - last_frame_ns;
            if (last_frame_ns != 0 && elapsed >= 0 && elapsed < kFrameNs) {
                int64_t rem_ns = kFrameNs - elapsed;
                struct timespec ts;
                ts.tv_sec = rem_ns / 1000000000LL;
                ts.tv_nsec = rem_ns % 1000000000LL;
                /* Sleep out the remainder of the 16 ms frame budget via
                 * nanosleep rather than kevent so incoming pointer-move
                 * EVFILT_USER notifications coalesce instead of busy-spinning. */
                (void)nanosleep(&ts, NULL);
                continue;
            }
            (void)ca_render_server_composite_dirty(NULL, NULL, NULL, NULL);
            clock_gettime(CLOCK_MONOTONIC, &now);
            last_frame_ns = (int64_t)now.tv_sec * 1000000000LL + (int64_t)now.tv_nsec;
            continue;
        }
        int kq = g_kq_fd;
        if (kq < 0) {
            pause();
            continue;
        }
        struct kevent ev;
        int nev = kevent(kq, NULL, 0, &ev, 1, NULL);
        if (nev < 0 && errno == EINTR)
            continue;
    }
}

static void handle_present_surf_port(mach_msg_header_t *h)
{
    ca_msg_present_port_req_t *req = (ca_msg_present_port_req_t *)h;
    ca_msg_present_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) ||
        req->body.msgh_descriptor_count < 1 ||
        req->surface_port.name == MACH_PORT_NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT,
                   sizeof(rep));
        return;
    }

    IOSurfaceRef surf = IOSurfaceLookupFromMachPort(req->surface_port.name);
    if (surf == NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT,
                   sizeof(rep));
        return;
    }

    pthread_mutex_lock(&g_ca_lock);
    uint32_t crc = 0;
    int ok = present_iosurface_to_fb_locked(surf, &crc);
    rep.status = ok ? 0 : -2;
    rep.present_seq = g_disp.present_seq;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    rep.frame_crc = crc;
    pthread_mutex_unlock(&g_ca_lock);

    CFRelease(surf);
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT,
               sizeof(rep));
}

static void handle_get_display_info(mach_msg_header_t *h)
{
    ca_msg_dispinfo_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    rep.status = 0;
    rep.fb_available = (uint32_t)g_disp.available;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    rep.compositor_surface_id = g_disp.comp_surface_id;
    rep.present_seq = g_disp.present_seq;
    rep.last_frame_crc = g_disp.last_frame_crc;
    pthread_mutex_unlock(&g_ca_lock);

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_GET_DISPLAY_INFO,
               sizeof(rep));
}

static void handle_display_properties(mach_msg_header_t *h)
{
    ca_msg_disp_props_req_t *req = (ca_msg_disp_props_req_t *)h;
    ca_msg_disp_props_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    int status = 0;
    int need_notify = 0;
    uint32_t active_ctx = 0;

    pthread_mutex_lock(&g_ca_lock);
    if (req->action == CA_DISP_PROP_REPROBE) {
        ca_display_probe_internal_locked(1);
        if (ca_damage_has_pending())
            need_notify = 1;
    } else {
        ca_display_probe_locked();
    }

    if (req->action == CA_DISP_PROP_SET_SCALE) {
        float s = req->requested_scale;
        if (fabsf(s - 1.0f) < 0.01f) {
            if (fabsf(g_disp.backing_scale - 1.0f) >= 0.01f) {
                g_disp.backing_scale = 1.0f;
                g_disp.scale_user_set = 1;
                ca_damage_mark_full();
                need_notify = 1;
            } else {
                g_disp.scale_user_set = 1;
            }
        } else if (fabsf(s - 2.0f) < 0.01f) {
            if (fabsf(g_disp.backing_scale - 2.0f) >= 0.01f) {
                g_disp.backing_scale = 2.0f;
                g_disp.scale_user_set = 1;
                ca_damage_mark_full();
                need_notify = 1;
            } else {
                g_disp.scale_user_set = 1;
            }
        } else {
            status = -1;
        }
    }

    for (int i = 0; i < CA_MAX_CONTEXTS; i++)
        if (g_contexts[i].used) active_ctx++;

    uint32_t pw = g_disp.available ? g_disp.width : CA_DEFAULT_DISP_WIDTH;
    uint32_t ph = g_disp.available ? g_disp.height : CA_DEFAULT_DISP_HEIGHT;
    float bs = (g_disp.backing_scale >= 1.0f) ? g_disp.backing_scale : 1.0f;

    rep.status = status;
    rep.fb_available = (uint32_t)g_disp.available;
    rep.pixel_width = pw;
    rep.pixel_height = ph;
    rep.logical_width = (uint32_t)llround((double)pw / (double)bs);
    rep.logical_height = (uint32_t)llround((double)ph / (double)bs);
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    rep.backing_scale = bs;
    rep.default_scale = (g_disp.default_scale >= 1.0f) ? g_disp.default_scale : 1.0f;
    rep.present_seq = g_disp.present_seq;
    rep.last_frame_crc = g_disp.last_frame_crc;
    rep.active_contexts = active_ctx;
    pthread_mutex_unlock(&g_ca_lock);

    ca_server_stats_t st;
    sls_get_server_stats(&st);
    rep.active_windows = st.active_windows;
    rep.active_surfaces = st.active_surfaces;
    rep.active_connections = st.active_connections;

    if (need_notify)
        ca_damage_notify();

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_DISPLAY_PROPERTIES,
               sizeof(rep));
}

static void handle_display_modeset(mach_msg_header_t *h)
{
    ca_msg_disp_modeset_req_t *req = (ca_msg_disp_modeset_req_t *)h;
    ca_msg_disp_props_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    int rc = ca_render_server_set_display_mode(req->width, req->height);

    uint32_t active_ctx = 0;
    pthread_mutex_lock(&g_ca_lock);
    for (int i = 0; i < CA_MAX_CONTEXTS; i++)
        if (g_contexts[i].used) active_ctx++;
    uint32_t pw = g_disp.available ? g_disp.width : CA_DEFAULT_DISP_WIDTH;
    uint32_t ph = g_disp.available ? g_disp.height : CA_DEFAULT_DISP_HEIGHT;
    float bs = (g_disp.backing_scale >= 1.0f) ? g_disp.backing_scale : 1.0f;
    rep.status = rc;
    rep.fb_available = (uint32_t)g_disp.available;
    rep.pixel_width = pw;
    rep.pixel_height = ph;
    rep.logical_width = (uint32_t)llround((double)pw / (double)bs);
    rep.logical_height = (uint32_t)llround((double)ph / (double)bs);
    rep.disp_bpp = g_disp.depth;
    rep.disp_stride = g_disp.stride;
    rep.backing_scale = bs;
    rep.default_scale = (g_disp.default_scale >= 1.0f) ? g_disp.default_scale : 1.0f;
    rep.present_seq = g_disp.present_seq;
    rep.last_frame_crc = g_disp.last_frame_crc;
    rep.active_contexts = active_ctx;
    pthread_mutex_unlock(&g_ca_lock);

    ca_server_stats_t st;
    sls_get_server_stats(&st);
    rep.active_windows = st.active_windows;
    rep.active_surfaces = st.active_surfaces;
    rep.active_connections = st.active_connections;

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_DISPLAY_MODESET,
               sizeof(rep));
}

int ca_render_server_dispatch(mach_msg_header_t *h)
{
    switch (h->msgh_id) {
    case CA_MSG_CREATE_CONTEXT:
        handle_create_context(h);
        return 1;
    case CA_MSG_DESTROY_CONTEXT:
        handle_destroy_context(h);
        return 1;
    case CA_MSG_COMMIT_TREE:
        handle_commit_tree(h);
        return 1;
    case CA_MSG_RENDER_TO_SURF:
        handle_render_to_surf(h);
        return 1;
    case CA_MSG_PRESENT_SURF:
        handle_present_surf(h);
        return 1;
    case CA_MSG_PRESENT_SURF_PORT:
        handle_present_surf_port(h);
        return 1;
    case CA_MSG_GET_DISPLAY_INFO:
        handle_get_display_info(h);
        return 1;
    case CA_MSG_DISPLAY_PROPERTIES:
        handle_display_properties(h);
        return 1;
    case CA_MSG_DISPLAY_MODESET:
        handle_display_modeset(h);
        return 1;
    default:
        return 0;
    }
}
