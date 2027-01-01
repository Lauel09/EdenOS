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
#include "CAContextDamage.h"
#include <eden/HarmonyMetrics.h>
#include <eden/EdenDisplayVBlank.h>
#include "SLBackdropBlur.h"

_Static_assert(HM_WIN_LEVEL_SHIELD == CA_SHIELDING_WINDOW_LEVEL,
               "HM_WIN_LEVEL_SHIELD must match CA_SHIELDING_WINDOW_LEVEL");
#include "SLChromeRender.h"
#include "SLDisplayBackend.h"
#include "SLMenuBar.h"
#include "SLVulkanCompositor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <math.h>
#include <time.h>
#include <pthread.h>
#include <sys/event.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/fbio.h>
#include <grp.h>
#include <poll.h>
#include <pwd.h>
#include <sys/wait.h>
#include <notify.h>
#include <mach/mach_time.h>

#include "../cfprefsd/bplist.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>

static eden_vblank_page_t *g_vblank_page = NULL;

static void vblank_page_init_locked(void) {
    if (g_vblank_page != NULL)
        return;
    int fd = open(EDEN_DISPLAY_VBLANK_PATH, O_CREAT | O_RDWR, 0644);
    if (fd < 0)
        return;
    if (ftruncate(fd, (off_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE) == 0) {
        void *p = mmap(NULL, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE, PROT_READ | PROT_WRITE,
                       MAP_SHARED, fd, 0);
        if (p != MAP_FAILED) {
            eden_vblank_page_t *vb = (eden_vblank_page_t *)p;
            eden_vblank_page_init(vb, EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS);
            g_vblank_page = vb;
        }
    }
    close(fd);
}

static void vblank_publish_present_locked(void) {
    if (g_vblank_page == NULL)
        vblank_page_init_locked();
    if (g_vblank_page == NULL)
        return;
    uint64_t now = mach_absolute_time();
    eden_vblank_page_publish(g_vblank_page, now, EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS);
}

/* Shared SkyLight compositor os_log handle defined in SkyLightServer.c */
typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t g_sky_oslog;
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);
#define CA_OSLOG_INFO(fmt, ...)                                                                    \
    do {                                                                                           \
        if (g_sky_oslog)                                                                           \
            _os_log_info(NULL, g_sky_oslog, (fmt), ##__VA_ARGS__);                                 \
    } while (0)
#define CA_OSLOG_ERROR(fmt, ...)                                                                   \
    do {                                                                                           \
        if (g_sky_oslog)                                                                           \
            _os_log_error(NULL, g_sky_oslog, (fmt), ##__VA_ARGS__);                                \
    } while (0)

#define CA_MAX_CONTEXTS 64

struct ca_context {
    int used;
    uint32_t context_id;
    uint32_t client_pid;
    uint32_t display_id;
    float level;
    ca_layer_node_t *nodes;
    IOSurfaceRef *node_surfaces;
    ca_ctx_surface_meta_t *node_surf_meta;
    uint32_t node_count;
    uint32_t commit_seq;
};

static void ca_context_clear_nodes_locked(struct ca_context *ctx) {
    if (ctx == NULL)
        return;
    if (ctx->node_surfaces != NULL) {
        for (uint32_t i = 0; i < ctx->node_count; i++) {
            if (ctx->node_surfaces[i] != NULL)
                CFRelease(ctx->node_surfaces[i]);
        }
        free(ctx->node_surfaces);
        ctx->node_surfaces = NULL;
    }
    free(ctx->node_surf_meta);
    ctx->node_surf_meta = NULL;
    free(ctx->nodes);
    ctx->nodes = NULL;
    ctx->node_count = 0;
}

struct ca_display_state {
    int probed;
    int available;
    int fbfd;
    sl_display_backend_t display_be;
    uint32_t width;
    uint32_t height;
    uint32_t depth;  /* bits per pixel */
    uint32_t stride; /* bytes per row */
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
    int wallpaper_top_dark;
    ca_perf_counters_t perf;
    uint64_t perf_last_teardown_us;
    uint32_t perf_dead_cleanups;
    uint64_t perf_anim_frames;
    uint32_t scale_changes;
    int hw_cursor_ready;
    int hw_cursor_bitmap_ok;
    uint32_t hw_cursor_shape;
    int hw_cursor_scale;
    int hw_cursor_custom;
    int32_t hw_cursor_hot_x;
    int32_t hw_cursor_hot_y;
    uint64_t hw_cursor_moves;
    int cursor_mirror_fb;
    int32_t cursor_mirror_prev_x;
    int32_t cursor_mirror_prev_y;
    int vk_comp_inited;
    uint32_t capture_clients;
    uint64_t perf_dirty_pixels_copied;
    uint64_t perf_readback_rects;
};

static pthread_mutex_t g_ca_lock = PTHREAD_MUTEX_INITIALIZER;
static struct ca_context g_contexts[CA_MAX_CONTEXTS];
static uint32_t g_next_ctx_id = 1;
static struct ca_display_state g_disp = {.fbfd = -1,
                                         .display_be = SL_DISPLAY_BACKEND_INIT,
                                         .backing_scale = 1.0f,
                                         .default_scale = 1.0f,
                                         .last_clock_hour = -1,
                                         .last_clock_min = -1};
static int g_unavail_logged = 0;

/* Leaf lock for lock-free/non-blocking stats & display metric snapshots so
 * CA_MSG_COMP_STATS and window lifecycle replies never stall behind g_ca_lock. */
static pthread_mutex_t g_stats_lock = PTHREAD_MUTEX_INITIALIZER;
static ca_msg_comp_stats_rep_t g_stats_snap;
static int g_fast_probed = 0;
static int g_fast_available = 0;
static uint32_t g_fast_disp_w = CA_DEFAULT_DISP_WIDTH;
static uint32_t g_fast_disp_h = CA_DEFAULT_DISP_HEIGHT;
static uint32_t g_fast_disp_depth = 32;
static uint32_t g_fast_disp_stride = CA_DEFAULT_DISP_WIDTH * 4;
static uint32_t g_fast_present_seq = 0;
static uint32_t g_fast_frame_crc = 0;
static float g_fast_scale = 1.0f;
static float g_fast_default_scale = 1.0f;
static uint32_t g_fast_active_ctx = 0;
static uint64_t g_dead_reply_count = 0;
static uint64_t g_reply_err_count = 0;

static volatile sig_atomic_t g_perf_reset_pending = 0;

static void ca_perf_sigusr2_handler(int signo) {
    (void)signo;
    g_perf_reset_pending = 1;
}

static uint64_t ca_timespec_diff_us(struct timespec a, struct timespec b) {
    int64_t ds = (int64_t)(b.tv_sec - a.tv_sec);
    int64_t dn = (int64_t)(b.tv_nsec - a.tv_nsec);
    int64_t us = ds * 1000000LL + dn / 1000LL;
    return (us > 0LL) ? (uint64_t)us : 0ULL;
}

static uint64_t compute_p99_us_locked(void);
static void ca_perf_handle_reset_trigger(void);

static void ca_publish_stats_snapshot_locked(void) {
    sl_vk_comp_stats_t vks;
    memset(&vks, 0, sizeof(vks));
    int vk_active = sl_vk_comp_is_active();
    if (vk_active)
        sl_vk_comp_get_stats(&vks);

    ca_msg_comp_stats_rep_t snap;
    memset(&snap, 0, sizeof(snap));
    snap.status = 0;
    snap.frames_total = g_disp.perf.frames;
    snap.p99_us = compute_p99_us_locked();
    snap.last_frame_us = g_disp.perf.last_us;
    snap.last_dirty_rects = g_disp.perf.last_dirty_rects;
    snap.max_dirty_rects = g_disp.perf.max_dirty_rects;
    snap.total_dirty_rects = g_disp.perf.total_dirty_rects;
    snap.full_flushes = g_disp.perf.full_flushes;
    snap.last_teardown_us = g_disp.perf_last_teardown_us;
    snap.dead_cleanups = g_disp.perf_dead_cleanups;
    snap.backing_scale = (g_disp.backing_scale >= 1.0f) ? g_disp.backing_scale : 1.0f;
    snap.scale_changes = g_disp.scale_changes;
    snap.anim_frames = g_disp.perf_anim_frames;
    snap.dirty_pixels_copied = g_disp.perf_dirty_pixels_copied;
    snap.readback_rects_count = g_disp.perf_readback_rects;
    snap.full_repaints = g_disp.perf.full_flushes;
    snap.vk_wait_idle_count = vk_active ? vks.vk_wait_idle_count : 0;
    snap.frames_presented = (uint64_t)g_disp.present_seq;
    snap.blur_buffer_bytes =
        (uint64_t)(vk_active ? sl_vk_comp_blur_buffer_bytes() : sl_backdrop_blur_buffer_bytes());
    snap.capture_clients = g_disp.capture_clients;
    snap.direct_fb_active =
        (g_disp.available && g_disp.depth == 32 && g_disp.fb_map != NULL) ? 1u : 0u;

    uint32_t active_ctx = 0;
    for (int i = 0; i < CA_MAX_CONTEXTS; i++)
        if (g_contexts[i].used)
            active_ctx++;

    pthread_mutex_lock(&g_stats_lock);
    g_stats_snap = snap;
    g_fast_probed = g_disp.probed;
    g_fast_available = g_disp.available;
    g_fast_disp_w = g_disp.available ? g_disp.width : CA_DEFAULT_DISP_WIDTH;
    g_fast_disp_h = g_disp.available ? g_disp.height : CA_DEFAULT_DISP_HEIGHT;
    g_fast_disp_depth = g_disp.depth;
    g_fast_disp_stride = g_disp.stride;
    g_fast_present_seq = g_disp.present_seq;
    g_fast_frame_crc = g_disp.last_frame_crc;
    g_fast_scale = snap.backing_scale;
    g_fast_default_scale = (g_disp.default_scale >= 1.0f) ? g_disp.default_scale : 1.0f;
    g_fast_active_ctx = active_ctx;
    pthread_mutex_unlock(&g_stats_lock);
}

/* ---- Multi-rect damage tracker (<= 8 unioned rects/frame) & kqueue wakeup ---- */
#define CA_MAX_DIRTY_RECTS 8
#define CA_DIRTY_MERGE_PAD 16
static pthread_mutex_t g_dmg_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_dmg_valid = 0;
static int g_dmg_full = 0;
static int g_dmg_count = 0;
static ca_dirty_rect_t g_dmg_rects[CA_MAX_DIRTY_RECTS];
static int g_kq_fd = -1;
#define CA_KQ_WAKE_IDENT 1u

void ca_damage_init(void) {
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

void ca_damage_mark_rect(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    if (x1 <= x0 || y1 <= y0)
        return;
    pthread_mutex_lock(&g_dmg_lock);
    g_dmg_valid = 1;
    if (g_dmg_full) {
        pthread_mutex_unlock(&g_dmg_lock);
        return;
    }
    ca_dirty_rect_t nr = {x0, y0, x1, y1};
    ca_dirty_rects_add(g_dmg_rects, &g_dmg_count, CA_MAX_DIRTY_RECTS, nr, CA_DIRTY_MERGE_PAD);
    pthread_mutex_unlock(&g_dmg_lock);
}

void ca_damage_mark_full(void) {
    pthread_mutex_lock(&g_dmg_lock);
    g_dmg_full = 1;
    g_dmg_valid = 1;
    g_dmg_count = 0;
    pthread_mutex_unlock(&g_dmg_lock);
}

void ca_damage_notify(void) {
    int kq = g_kq_fd;
    if (kq >= 0) {
        struct kevent ev;
        EV_SET(&ev, CA_KQ_WAKE_IDENT, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
        (void)kevent(kq, &ev, 1, NULL, 0, NULL);
    }
}

int ca_damage_has_pending(void) {
    pthread_mutex_lock(&g_dmg_lock);
    int v = g_dmg_valid;
    pthread_mutex_unlock(&g_dmg_lock);
    return v;
}

/* Visual bounds include titlebar, rims and the resolved shadow support. */
void ca_window_visual_bounds_shadow(int32_t x, int32_t y, int32_t w, int32_t h, int titled,
                                    const sl_shadow_params_t *shadow, ca_dirty_rect_t *out) {
    if (out == NULL)
        return;
    int32_t tb_h = ca_scaled_titlebar_h(g_disp.backing_scale);
    int32_t top_y = titled ? (y - tb_h) : y;
    int32_t full_h = titled ? (h + tb_h) : h;
    sl_clip_rect_t b;
    sl_shadow_bounds(shadow, g_disp.backing_scale, x, top_y, w, full_h, &b);
    out->x0 = b.x0;
    out->y0 = b.y0;
    out->x1 = b.x1;
    out->y1 = b.y1;
}

void ca_window_visual_bounds_ex(int32_t x, int32_t y, int32_t w, int32_t h, int titled,
                                int has_shadow, ca_dirty_rect_t *out) {
    sl_shadow_params_t p;
    if (has_shadow) {
        if (titled)
            sl_shadow_default_params(1, &p);
        else
            sl_shadow_default_params_style(SL_SHADOW_STYLE_BORDERLESS_PANEL, 1, &p);
    }
    ca_window_visual_bounds_shadow(x, y, w, h, titled, has_shadow ? &p : NULL, out);
}

void ca_window_visual_bounds(int32_t x, int32_t y, int32_t w, int32_t h, int titled,
                             ca_dirty_rect_t *out) {
    ca_window_visual_bounds_ex(x, y, w, h, titled, titled, out);
}

/* FNV-1a 32-bit hash over sampled/full presented framebuffer for verification */
static uint32_t fb_checksum(const uint8_t *buf, uint32_t w, uint32_t h, uint32_t bpp,
                            uint32_t stride) {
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

static IOSurfaceRef create_compositor_surface(uint32_t w, uint32_t h, uint32_t depth,
                                              uint32_t stride) {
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
        kCFAllocatorDefault, 6, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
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

/* Parse optional /etc/eden-display-mode config: "WIDTHxHEIGHT" or "WIDTHxHEIGHT@SCALE[x]".
 * Returns 1 if a valid mode was parsed, 0 otherwise (graceful fallback). */
static int parse_display_mode_config(uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    FILE *fp = fopen("/etc/eden-display-mode", "r");
    if (!fp)
        return 0;
    char line[128];
    int found = 0;
    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p = line;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '\0' || *p == '\n' || *p == '\r' || *p == '#')
            continue;
        unsigned int w = 0, h = 0;
        float sc = 0.0f;
        int n = sscanf(p, "%ux%u@%f", &w, &h, &sc);
        if (n < 2)
            n = sscanf(p, "%uX%u@%f", &w, &h, &sc);
        if (n >= 2 && w >= 640u && w <= 7680u && h >= 400u && h <= 4320u) {
            *out_w = (uint32_t)w;
            *out_h = (uint32_t)h;
            if (n >= 3 && (sc >= 0.9f && sc <= 2.1f))
                *out_scale = (sc >= 1.5f) ? 2.0f : 1.0f;
            else
                *out_scale = 0.0f;
            found = 1;
            break;
        }
    }
    fclose(fp);
    return found;
}

static float compute_default_scale(uint32_t w, uint32_t h) {
    /* Derive backing_scale strictly from the actual live framebuffer dimensions
     * so scale and framebuffer never desync (2x Retina only when >= 2560x1440). */
    if (w >= 2560u && h >= 1440u)
        return 2.0f;
    return 1.0f;
}

int32_t ca_scaled_menubar_h(float scale) {
    const sl_harmony_theme_data_t *td = sl_backdrop_get_theme_data();
    double pt = (td != NULL) ? (double)td->menu_bar_height_pt : (double)CA_MENUBAR_HEIGHT;
    if (!(pt > 0.0))
        pt = (double)CA_MENUBAR_HEIGHT;
    return hm_pt_to_px(pt, (double)scale);
}

static int32_t ca_scaled_menubar_shadow_h(float scale) {
    const sl_harmony_theme_data_t *td = sl_backdrop_get_theme_data();
    if (td == NULL || !(td->menu_bar_shadow_height_pt > 0.0f))
        return 0;
    return hm_pt_to_px((double)td->menu_bar_shadow_height_pt, (double)scale);
}

int32_t ca_render_server_get_titlebar_height(void) {
    return ca_scaled_titlebar_h(g_disp.backing_scale);
}

int32_t ca_render_server_get_menubar_height(void) {
    return ca_scaled_menubar_h(g_disp.backing_scale);
}

int32_t ca_render_server_get_menubar_shadow_height(void) {
    return ca_scaled_menubar_shadow_h(g_disp.backing_scale);
}

static int display_ensure_open_locked(void) {
    return sl_display_backend_ensure_open(&g_disp.display_be);
}

static int display_set_mode_locked(uint32_t w, uint32_t h) {
    int rc = sl_display_backend_set_mode(&g_disp.display_be, w, h, NULL, NULL, NULL);
    if (rc != 0 && sl_display_backend_is_firmware_fallback(&g_disp.display_be)) {
        sl_vk_comp_force_cpu_fallback("modeset-failed");
        g_disp.hw_cursor_ready = 0;
    }
    return rc;
}

static void display_flush_rect_locked(int x, int y, int w, int h) {
    if (!sl_display_backend_has_gpu(&g_disp.display_be) || w <= 0 || h <= 0)
        return;
    (void)sl_display_backend_flush_rect(&g_disp.display_be, x, y, w, h);
}

static void ensure_wallpaper_cache_locked(uint32_t w, uint32_t h);
struct ca_chrome_lut;
static const struct ca_chrome_lut *get_chrome_lut(float scale);
static void vk_render_window_titlebar_cb(uint8_t *dst_bgra, uint32_t dst_stride,
                                         const ca_window_snapshot_t *win, int dark_mode,
                                         const ca_desktop_snapshot_t *desk, float backing_scale);

static void ca_display_probe_internal_locked(int force_reprobe) {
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
            g_disp.default_scale =
                compute_default_scale(CA_DEFAULT_DISP_WIDTH, CA_DEFAULT_DISP_HEIGHT);
            if (!g_disp.scale_user_set)
                g_disp.backing_scale = g_disp.default_scale;
            if (!g_unavail_logged) {
                fprintf(stderr,
                        "NEON-CA /dev/fb unavailable (errno=%d); "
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
    if (ioctl(fd, FBIOGTYPE, &fb) < 0 || ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0) {
        fprintf(stderr, "NEON-CA /dev/fb ioctl failed (errno=%d)\n", errno);
        fflush(stderr);
        if (opened_new)
            close(fd);
        return;
    }

    /* P0-DESK-1: Determine target boot display mode:
     *  1) Explicit /etc/eden-display-mode (WIDTHxHEIGHT or WIDTHxHEIGHT@SCALE)
     *  2) EDEN_HIDPI=2 -> actively switch IOVirtIOGPU to 2560x1600@32 (2x Retina)
     *  3) Default -> 1280x800@32 (1x standard)
     * Always actively modeset when initial scanout (e.g. QEMU 640x400) differs. */
    float cfg_explicit_scale = 0.0f;
    if (first_probe) {
        uint32_t target_w = CA_DEFAULT_DISP_WIDTH;
        uint32_t target_h = CA_DEFAULT_DISP_HEIGHT;
        uint32_t cfg_w = 0, cfg_h = 0;
        float cfg_sc = 0.0f;
        if (parse_display_mode_config(&cfg_w, &cfg_h, &cfg_sc)) {
            target_w = cfg_w;
            target_h = cfg_h;
            cfg_explicit_scale = cfg_sc;
        } else {
            const char *hidpi_env = getenv("EDEN_HIDPI");
            if (hidpi_env != NULL && strcmp(hidpi_env, "2") == 0) {
                target_w = 2560u;
                target_h = 1600u;
            }
        }
        if (fb.fb_width != (int)target_w || fb.fb_height != (int)target_h) {
            if (display_set_mode_locked(target_w, target_h) == 0) {
                memset(&fb, 0, sizeof(fb));
                stride = 0;
                if (ioctl(fd, FBIOGTYPE, &fb) < 0 || ioctl(fd, FBIO_GETLINEWIDTH, &stride) < 0) {
                    if (opened_new)
                        close(fd);
                    return;
                }
            }
        } else {
            (void)display_ensure_open_locked();
        }
    }

    if (fb.fb_width <= 0 || fb.fb_height <= 0 || (fb.fb_depth != 32 && fb.fb_depth != 16) ||
        stride < fb.fb_width * (fb.fb_depth / 8)) {
        fprintf(stderr, "NEON-CA /dev/fb unsupported geometry %dx%d@%d stride=%d\n", fb.fb_width,
                fb.fb_height, fb.fb_depth, stride);
        fflush(stderr);
        if (opened_new)
            close(fd);
        return;
    }

    /* If already mapped with identical live geometry, nothing to recreate */
    if (g_disp.available && !opened_new && g_disp.width == (uint32_t)fb.fb_width &&
        g_disp.height == (uint32_t)fb.fb_height && g_disp.depth == (uint32_t)fb.fb_depth &&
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
    void *map = mmap(NULL, map_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        fprintf(stderr, "NEON-CA /dev/fb mmap failed (errno=%d, size=%zu)\n", errno, map_bytes);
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
    g_disp.default_scale = (cfg_explicit_scale > 0.0f)
                               ? cfg_explicit_scale
                               : compute_default_scale(g_disp.width, g_disp.height);
    if (!g_disp.scale_user_set)
        g_disp.backing_scale = g_disp.default_scale;
    sl_backdrop_set_display_size(g_disp.width, g_disp.height);

    g_disp.comp_surface =
        create_compositor_surface(g_disp.width, g_disp.height, g_disp.depth, g_disp.stride);
    if (g_disp.comp_surface != NULL) {
        g_disp.comp_surface_id = IOSurfaceGetID(g_disp.comp_surface);
    } else {
        fprintf(stderr, "NEON-CA compositor IOSurfaceCreate failed (%ux%u)\n", g_disp.width,
                g_disp.height);
        CA_OSLOG_ERROR("compositor IOSurfaceCreate failed %ux%u", g_disp.width, g_disp.height);
    }

    /* Pre-bake wallpaper cache, 1x/2x AA corner LUTs, and CoreText/CoreUI caches */
    ensure_wallpaper_cache_locked(g_disp.width, g_disp.height);
    (void)get_chrome_lut(1.0f);
    (void)get_chrome_lut(2.0f);
    sl_chrome_warmup();

    /* Probe decoupled VirtIO-GPU hardware cursor plane (unless EDEN_HW_CURSOR=0)
     * and upload crisp 1x/2x Harmony pointer arrow bitmap (P0-DESK-2). */
    const char *hwc_env = getenv("EDEN_HW_CURSOR");
    int hwc_allowed = (hwc_env == NULL || strcmp(hwc_env, "0") != 0);
    const char *cm_env = getenv("EDEN_CURSOR_MIRROR_FB");
    g_disp.cursor_mirror_fb = (cm_env != NULL && strcmp(cm_env, "1") == 0) ? 1 : 0;
    g_disp.cursor_mirror_prev_x = -1;
    g_disp.cursor_mirror_prev_y = -1;
    int32_t init_hx = 0, init_hy = 0;
    g_disp.hw_cursor_bitmap_ok = 0;
    g_disp.hw_cursor_scale = 0;
    g_disp.hw_cursor_custom = 0;
    g_disp.hw_cursor_hot_x = 0;
    g_disp.hw_cursor_hot_y = 0;
    if (hwc_allowed && sl_display_backend_has_gpu(&g_disp.display_be) &&
        (sl_display_backend_caps(&g_disp.display_be) & EDEN_GPU_CAP_HW_CURSOR) != 0ULL) {
        g_disp.hw_cursor_ready = 1;
        if (ca_render_server_hw_cursor_set_shape(CA_CURSOR_ARROW, &init_hx, &init_hy) == 0) {
            g_disp.hw_cursor_bitmap_ok = 1;
        }
        g_disp.hw_cursor_hot_x = (init_hx > 0) ? init_hx : 0;
        g_disp.hw_cursor_hot_y = (init_hy > 0) ? init_hy : 0;
        uint32_t init_px = 0u, init_py = 0u;
        ca_hw_cursor_compute_pos((int32_t)(g_disp.width / 2u), (int32_t)(g_disp.height / 2u),
                                 g_disp.hw_cursor_hot_x, g_disp.hw_cursor_hot_y, &init_px,
                                 &init_py);
        int crc = sl_display_backend_cursor_update(&g_disp.display_be, init_px, init_py, 0u, 0u, 1);
        g_disp.hw_cursor_ready = (crc == 0) ? 1 : 0;
    } else {
        g_disp.hw_cursor_ready = 0;
    }

    /* Initialize or resize direct Vulkan 1.3 compositor backend (P8-GPU-4 / PR 9) */
    if (!g_disp.vk_comp_inited) {
        (void)sl_vk_comp_init(g_disp.width, g_disp.height, &g_disp.display_be);
        g_disp.vk_comp_inited = 1;
    } else {
        (void)sl_vk_comp_resize(g_disp.width, g_disp.height);
    }
    if (sl_vk_comp_is_active()) {
        sl_vk_comp_set_titlebar_renderer(vk_render_window_titlebar_cb);
        if (g_disp.wallpaper_cache != NULL) {
            (void)sl_vk_comp_upload_wallpaper(g_disp.wallpaper_cache, g_disp.width, g_disp.height);
        }
    }

    vblank_page_init_locked();

    ca_damage_mark_full();
    fprintf(stderr,
            "SLCompositor: backend=%s scanout=%s hw_cursor=%s cursor_bitmap=%s backdrop_blur=%s\n",
            sl_vk_comp_backend_name(), sl_vk_comp_scanout_mode_name(),
            g_disp.hw_cursor_ready ? "on" : "off",
            g_disp.hw_cursor_bitmap_ok
                ? ((g_disp.backing_scale >= 1.5f) ? "harmony-64x64" : "harmony-32x32")
                : "fallback",
            sl_backdrop_blur_is_enabled() ? "on" : "off");
    fprintf(stderr, "NEON-CA display ready fb=%ux%u@%ubpp stride=%u scale=%.1f comp_surf=%u\n",
            g_disp.width, g_disp.height, g_disp.depth, g_disp.stride, g_disp.backing_scale,
            g_disp.comp_surface_id);
    fflush(stderr);
    CA_OSLOG_INFO("display ready fb=%ux%u@%ubpp stride=%u scale=%.1f comp_surf=%u", g_disp.width,
                  g_disp.height, g_disp.depth, g_disp.stride, g_disp.backing_scale,
                  g_disp.comp_surface_id);
    ca_publish_stats_snapshot_locked();
}

int ca_render_server_hw_cursor_available(void) {
    return g_disp.hw_cursor_ready;
}

void ca_render_server_hw_cursor_move(int32_t x, int32_t y) {
    if (!g_disp.hw_cursor_ready || !sl_display_backend_has_gpu(&g_disp.display_be))
        return;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    uint32_t pos_x = 0u, pos_y = 0u;
    ca_hw_cursor_compute_pos(x, y, g_disp.hw_cursor_hot_x, g_disp.hw_cursor_hot_y, &pos_x, &pos_y);
    if (sl_display_backend_cursor_move(&g_disp.display_be, pos_x, pos_y) == 0) {
        __sync_fetch_and_add(&g_disp.hw_cursor_moves, 1ULL);
    }
    if (g_disp.cursor_mirror_fb) {
        int32_t pad = (g_disp.backing_scale >= 1.5f) ? 72 : 40;
        if (g_disp.cursor_mirror_prev_x >= 0) {
            ca_damage_mark_rect(g_disp.cursor_mirror_prev_x - 16, g_disp.cursor_mirror_prev_y - 16,
                                g_disp.cursor_mirror_prev_x + pad,
                                g_disp.cursor_mirror_prev_y + pad);
        }
        ca_damage_mark_rect(x - 16, y - 16, x + pad, y + pad);
        g_disp.cursor_mirror_prev_x = x;
        g_disp.cursor_mirror_prev_y = y;
        ca_damage_notify();
    }
}

void ca_render_server_hw_cursor_update(int32_t x, int32_t y, int32_t hot_x, int32_t hot_y,
                                       int visible) {
    if (!g_disp.hw_cursor_ready || !sl_display_backend_has_gpu(&g_disp.display_be))
        return;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (hot_x < 0)
        hot_x = 0;
    if (hot_y < 0)
        hot_y = 0;
    g_disp.hw_cursor_hot_x = hot_x;
    g_disp.hw_cursor_hot_y = hot_y;
    uint32_t pos_x = 0u, pos_y = 0u;
    ca_hw_cursor_compute_pos(x, y, hot_x, hot_y, &pos_x, &pos_y);
    (void)sl_display_backend_cursor_update(&g_disp.display_be, pos_x, pos_y, 0u, 0u, visible);
}

/* ---- Crisp 4x4 supersampled 1x/2x Harmony Cursor Rasterizer (P0-DESK-2) ---- */
static int harmony_point_in_poly(float px, float py, const float *vx, const float *vy, int n) {
    int inside = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        if (((vy[i] > py) != (vy[j] > py)) &&
            (px < (vx[j] - vx[i]) * (py - vy[i]) / (vy[j] - vy[i]) + vx[i])) {
            inside = !inside;
        }
    }
    return inside;
}

static float harmony_dist_seg(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float l2 = dx * dx + dy * dy;
    float t = (l2 > 1e-6f) ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0.0f;
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    float cx = ax + t * dx - px, cy = ay + t * dy - py;
    return sqrtf(cx * cx + cy * cy);
}

static float harmony_dist_poly_edges(float px, float py, const float *vx, const float *vy, int n) {
    float best = 1e9f;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float d = harmony_dist_seg(px, py, vx[i], vy[i], vx[j], vy[j]);
        if (d < best)
            best = d;
    }
    return best;
}

static uint32_t harmony_blend_bgra(uint32_t dst, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa) {
    if (sa == 0)
        return dst;
    if (sa == 255)
        return ((uint32_t)255u << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | (uint32_t)sb;
    uint32_t da = (dst >> 24) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t db = dst & 0xffu;
    uint32_t inv = 255u - (uint32_t)sa;
    uint32_t out_a = (uint32_t)sa + (da * inv + 127u) / 255u;
    if (out_a == 0)
        return 0;
    uint32_t out_r = ((uint32_t)sr * sa + (dr * da * inv + 127u) / 255u + out_a / 2u) / out_a;
    uint32_t out_g = ((uint32_t)sg * sa + (dg * da * inv + 127u) / 255u + out_a / 2u) / out_a;
    uint32_t out_b = ((uint32_t)sb * sa + (db * da * inv + 127u) / 255u + out_a / 2u) / out_a;
    if (out_r > 255u)
        out_r = 255u;
    if (out_g > 255u)
        out_g = 255u;
    if (out_b > 255u)
        out_b = 255u;
    return (out_a << 24) | (out_r << 16) | (out_g << 8) | out_b;
}

static void harmony_render_cursor_shape_bgra(uint32_t shape, int scale, uint32_t *out64,
                                             int32_t *out_hx, int32_t *out_hy) {
    memset(out64, 0, 64u * 64u * sizeof(uint32_t));
    int s = (scale >= 2) ? 2 : 1;
    float sf = (float)s;
    int dim = (s == 2) ? 64 : 32;
    int32_t hx = 0, hy = 0;

    /* Standard macOS/Harmony arrow polygon in 1x logical points (tip at (2, 2)) */
    static const float kArrowX[7] = {2.0f, 2.0f, 6.2f, 9.2f, 11.4f, 8.5f, 14.0f};
    static const float kArrowY[7] = {2.0f, 18.2f, 14.2f, 20.5f, 19.4f, 13.2f, 13.2f};
    /* Pointing hand silhouette in 1x logical points (tip at (6.5, 2.0)) */
    static const float kHandX[12] = {5.5f,  7.8f,  7.8f, 10.5f, 13.0f, 15.2f,
                                     15.2f, 13.5f, 6.2f, 2.8f,  4.2f,  5.5f};
    static const float kHandY[12] = {2.0f,  2.0f,  8.2f,  8.2f,  8.8f,  9.8f,
                                     15.2f, 18.5f, 18.5f, 13.2f, 11.8f, 13.0f};

    switch (shape) {
    case CA_CURSOR_IBEAM:
        hx = 10 * s;
        hy = 11 * s;
        break;
    case CA_CURSOR_POINTING_HAND:
        hx = 6 * s;
        hy = 2 * s;
        break;
    case CA_CURSOR_RESIZE_EW:
    case CA_CURSOR_RESIZE_NS:
    case CA_CURSOR_RESIZE_NWSE:
    case CA_CURSOR_RESIZE_NESW:
        hx = 11 * s;
        hy = 11 * s;
        break;
    default:
        hx = 2 * s;
        hy = 2 * s;
        break;
    }
    if (out_hx)
        *out_hx = hx;
    if (out_hy)
        *out_hy = hy;

    for (int py = 0; py < dim; py++) {
        for (int px = 0; px < dim; px++) {
            int fill_hits = 0, out_hits = 0, shd_hits = 0;
            for (int sy = 0; sy < 4; sy++) {
                for (int sx = 0; sx < 4; sx++) {
                    float lx = ((float)px + ((float)sx + 0.5f) * 0.25f) / sf;
                    float ly = ((float)py + ((float)sy + 0.5f) * 0.25f) / sf;
                    float slx = lx - 1.1f;
                    float sly = ly - 1.6f;
                    int in_f = 0, in_o = 0, in_s = 0;
                    if (shape == CA_CURSOR_IBEAM) {
                        float d_stem = harmony_dist_seg(lx, ly, 10.0f, 4.0f, 10.0f, 18.0f);
                        float d_top = harmony_dist_seg(lx, ly, 7.0f, 3.5f, 13.0f, 3.5f);
                        float d_bot = harmony_dist_seg(lx, ly, 7.0f, 18.5f, 13.0f, 18.5f);
                        float d = d_stem;
                        if (d_top < d)
                            d = d_top;
                        if (d_bot < d)
                            d = d_bot;
                        if (d <= 0.75f)
                            in_f = 1;
                        else if (d <= 1.75f)
                            in_o = 1;
                        float ds_stem = harmony_dist_seg(slx, sly, 10.0f, 4.0f, 10.0f, 18.0f);
                        if (ds_stem <= 2.1f)
                            in_s = 1;
                    } else if (shape == CA_CURSOR_POINTING_HAND) {
                        if (harmony_point_in_poly(lx, ly, kHandX, kHandY, 12))
                            in_f = 1;
                        else if (harmony_dist_poly_edges(lx, ly, kHandX, kHandY, 12) <= 1.15f)
                            in_o = 1;
                        if (harmony_point_in_poly(slx, sly, kHandX, kHandY, 12) ||
                            harmony_dist_poly_edges(slx, sly, kHandX, kHandY, 12) <= 1.5f)
                            in_s = 1;
                    } else if (shape == CA_CURSOR_RESIZE_EW || shape == CA_CURSOR_RESIZE_NS ||
                               shape == CA_CURSOR_RESIZE_NWSE || shape == CA_CURSOR_RESIZE_NESW) {
                        float cx = lx - 11.0f, cy = ly - 11.0f;
                        float scx = slx - 11.0f, scy = sly - 11.0f;
                        float rx = cx, ry = cy, srx = scx, sry = scy;
                        if (shape == CA_CURSOR_RESIZE_NS) {
                            rx = cy;
                            ry = -cx;
                            srx = scy;
                            sry = -scx;
                        } else if (shape == CA_CURSOR_RESIZE_NWSE) {
                            rx = (cx + cy) * 0.7071f;
                            ry = (-cx + cy) * 0.7071f;
                            srx = (scx + scy) * 0.7071f;
                            sry = (-scx + scy) * 0.7071f;
                        } else if (shape == CA_CURSOR_RESIZE_NESW) {
                            rx = (cx - cy) * 0.7071f;
                            ry = (cx + cy) * 0.7071f;
                            srx = (scx - scy) * 0.7071f;
                            sry = (scx + scy) * 0.7071f;
                        }
                        float arx = fabsf(rx), ary = fabsf(ry);
                        int body = ((arx <= 4.2f && ary <= 1.1f) ||
                                    (arx >= 3.8f && arx <= 8.2f && ary <= (8.2f - arx) * 0.92f));
                        int ring = ((arx <= 5.2f && ary <= 2.1f) ||
                                    (arx >= 2.8f && arx <= 9.4f && ary <= (9.4f - arx) * 0.95f));
                        if (body)
                            in_f = 1;
                        else if (ring)
                            in_o = 1;
                        float sarx = fabsf(srx), sary = fabsf(sry);
                        if ((sarx <= 5.4f && sary <= 2.3f) ||
                            (sarx >= 2.6f && sarx <= 9.6f && sary <= (9.6f - sarx) * 0.96f))
                            in_s = 1;
                    } else {
                        /* Crisp Harmony Pointer Arrow */
                        if (harmony_point_in_poly(lx, ly, kArrowX, kArrowY, 7))
                            in_f = 1;
                        else if (harmony_dist_poly_edges(lx, ly, kArrowX, kArrowY, 7) <= 1.25f)
                            in_o = 1;
                        if (harmony_point_in_poly(slx, sly, kArrowX, kArrowY, 7) ||
                            harmony_dist_poly_edges(slx, sly, kArrowX, kArrowY, 7) <= 1.65f)
                            in_s = 1;
                    }
                    if (in_f)
                        fill_hits++;
                    else if (in_o)
                        out_hits++;
                    if (in_s)
                        shd_hits++;
                }
            }
            uint32_t px_out = 0;
            if (shd_hits > 0 && (fill_hits + out_hits) < 16) {
                uint8_t sa = (uint8_t)((shd_hits * 72 + 8) / 16);
                px_out = harmony_blend_bgra(px_out, 0, 0, 0, sa);
            }
            if (out_hits > 0) {
                uint8_t oa = (uint8_t)((out_hits * 255 + 8) / 16);
                px_out = harmony_blend_bgra(px_out, 0xF8, 0xF8, 0xF6, oa);
            }
            if (fill_hits > 0) {
                uint8_t fa = (uint8_t)((fill_hits * 255 + 8) / 16);
                px_out = harmony_blend_bgra(px_out, 0x14, 0x17, 0x16, fa);
            }
            out64[(size_t)py * 64u + (size_t)px] = px_out;
        }
    }
}

int ca_render_server_hw_cursor_set_shape(uint32_t shape, int32_t *out_hx, int32_t *out_hy) {
    int scale = (g_disp.backing_scale >= 1.5f) ? 2 : 1;
    int32_t hx = 0, hy = 0;
    uint32_t buf[64 * 64];
    harmony_render_cursor_shape_bgra(shape, scale, buf, &hx, &hy);
    if (out_hx)
        *out_hx = hx;
    if (out_hy)
        *out_hy = hy;
    g_disp.hw_cursor_hot_x = (hx > 0) ? hx : 0;
    g_disp.hw_cursor_hot_y = (hy > 0) ? hy : 0;
    if (!g_disp.hw_cursor_ready || !sl_display_backend_has_gpu(&g_disp.display_be))
        return -1;
    if (g_disp.hw_cursor_bitmap_ok && !g_disp.hw_cursor_custom && g_disp.hw_cursor_shape == shape &&
        g_disp.hw_cursor_scale == scale)
        return 0;
    if (sl_display_backend_cursor_set_image(&g_disp.display_be, buf, 64u, 64u) == 0) {
        g_disp.hw_cursor_bitmap_ok = 1;
        g_disp.hw_cursor_shape = shape;
        g_disp.hw_cursor_scale = scale;
        g_disp.hw_cursor_custom = 0;
        return 0;
    }
    return -1;
}

int ca_render_server_hw_cursor_set_bitmap(const uint8_t *rgba_pixels, uint32_t width,
                                          uint32_t height, int32_t hot_x, int32_t hot_y) {
    if (!g_disp.hw_cursor_ready || !sl_display_backend_has_gpu(&g_disp.display_be))
        return -1;
    if (rgba_pixels == NULL || width == 0 || height == 0 || width > 64u || height > 64u)
        return -1;
    uint32_t buf[64 * 64];
    memset(buf, 0, sizeof(buf));
    uint32_t scale = (g_disp.backing_scale >= 1.5f && width <= 32u && height <= 32u) ? 2u : 1u;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            const uint8_t *p = rgba_pixels + ((size_t)y * width + x) * 4u;
            /* Convert RGBA8888 to BGRA8888 */
            uint32_t bgra = ((uint32_t)p[3] << 24) | ((uint32_t)p[0] << 16) |
                            ((uint32_t)p[1] << 8) | (uint32_t)p[2];
            if (scale == 2u) {
                size_t dy = (size_t)y * 2u;
                size_t dx = (size_t)x * 2u;
                buf[dy * 64u + dx] = bgra;
                buf[dy * 64u + dx + 1u] = bgra;
                buf[(dy + 1u) * 64u + dx] = bgra;
                buf[(dy + 1u) * 64u + dx + 1u] = bgra;
            } else {
                buf[(size_t)y * 64u + x] = bgra;
            }
        }
    }
    if (hot_x < 0)
        hot_x = 0;
    if (hot_y < 0)
        hot_y = 0;
    hot_x *= (int32_t)scale;
    hot_y *= (int32_t)scale;
    if (sl_display_backend_cursor_set_image(&g_disp.display_be, buf, 64u, 64u) == 0) {
        g_disp.hw_cursor_bitmap_ok = 1;
        g_disp.hw_cursor_custom = 1;
        g_disp.hw_cursor_hot_x = hot_x;
        g_disp.hw_cursor_hot_y = hot_y;
        return 0;
    }
    return -1;
}

void ca_render_server_evict_surface(uint32_t iosurface_id) {
    if (iosurface_id == 0 || !sl_vk_comp_is_active())
        return;
    pthread_mutex_lock(&g_ca_lock);
    sl_vk_comp_evict_surface(iosurface_id);
    pthread_mutex_unlock(&g_ca_lock);
}

void ca_render_server_sync_blur_policy(int enabled, const char *theme_id, uint32_t high_contrast) {
    pthread_mutex_lock(&g_ca_lock);
    sl_backdrop_set_harmony_theme(theme_id, high_contrast ? 1 : 0);
    int effective_level = (enabled > 0 && !high_contrast && sl_backdrop_theme_supports_blur())
                              ? (enabled > 2 ? 2 : enabled)
                              : 0;
    sl_backdrop_set_glass_level(effective_level);
    sl_backdrop_set_blur_enabled(effective_level > 0 ? 1 : 0);
    if (effective_level == 0 && sl_vk_comp_is_active()) {
        sl_vk_comp_drop_blur_targets();
    }
    pthread_mutex_unlock(&g_ca_lock);
}

size_t ca_render_server_get_blur_cache_bytes(void) {
    size_t bytes = 0;
    pthread_mutex_lock(&g_ca_lock);
    if (sl_vk_comp_is_active()) {
        bytes = sl_vk_comp_blur_buffer_bytes();
    } else {
        bytes = sl_backdrop_blur_buffer_bytes();
    }
    pthread_mutex_unlock(&g_ca_lock);
    return bytes;
}

static void ca_display_probe_locked(void) {
    ca_display_probe_internal_locked(0);
}

void ca_render_server_init(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = ca_perf_sigusr2_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    (void)sigaction(SIGUSR2, &sa, NULL);

    ca_damage_init();
    uint32_t init_w = 0, init_h = 0;
    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_internal_locked(0);
    if (g_disp.available && g_disp.width > 0 && g_disp.height > 0) {
        init_w = g_disp.width;
        init_h = g_disp.height;
    }
    pthread_mutex_unlock(&g_ca_lock);
    if (init_w > 0 && init_h > 0)
        sls_on_display_modeset(init_w, init_h);
}

void ca_render_server_get_display_size(uint32_t *out_w, uint32_t *out_h) {
    pthread_mutex_lock(&g_stats_lock);
    int probed = g_fast_probed;
    int avail = g_fast_available;
    uint32_t w = g_fast_disp_w;
    uint32_t h = g_fast_disp_h;
    pthread_mutex_unlock(&g_stats_lock);
    if (probed) {
        if (out_w != NULL)
            *out_w = avail ? w : 0;
        if (out_h != NULL)
            *out_h = avail ? h : 0;
        return;
    }
    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    ca_publish_stats_snapshot_locked();
    if (out_w != NULL)
        *out_w = g_disp.available ? g_disp.width : 0;
    if (out_h != NULL)
        *out_h = g_disp.available ? g_disp.height : 0;
    pthread_mutex_unlock(&g_ca_lock);
}

void ca_render_server_get_display_metrics(uint32_t *out_present_seq, uint32_t *out_w,
                                          uint32_t *out_h, float *out_scale) {
    pthread_mutex_lock(&g_stats_lock);
    int probed = g_fast_probed;
    uint32_t seq = g_fast_present_seq;
    uint32_t w = g_fast_disp_w;
    uint32_t h = g_fast_disp_h;
    float s = g_fast_scale;
    pthread_mutex_unlock(&g_stats_lock);
    if (probed) {
        if (out_present_seq != NULL)
            *out_present_seq = seq;
        if (out_w != NULL)
            *out_w = w;
        if (out_h != NULL)
            *out_h = h;
        if (out_scale != NULL)
            *out_scale = s;
        return;
    }
    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    ca_publish_stats_snapshot_locked();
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

void ca_render_server_get_fast_present_info(uint32_t *out_present_seq, uint32_t *out_crc,
                                            uint32_t *out_disp_w, uint32_t *out_disp_h) {
    pthread_mutex_lock(&g_stats_lock);
    uint32_t seq = g_fast_present_seq;
    uint32_t crc = g_fast_frame_crc;
    uint32_t w = g_fast_available ? g_fast_disp_w : 0;
    uint32_t h = g_fast_available ? g_fast_disp_h : 0;
    pthread_mutex_unlock(&g_stats_lock);
    if (out_present_seq != NULL)
        *out_present_seq = seq;
    if (out_crc != NULL)
        *out_crc = crc;
    if (out_disp_w != NULL)
        *out_disp_w = w;
    if (out_disp_h != NULL)
        *out_disp_h = h;
}

int ca_render_server_set_display_mode(uint32_t width, uint32_t height) {
    if (width < 640u || height < 480u || width > 7680u || height > 4320u)
        return -1;
    int rc = -1;
    int recenter = 0;
    uint32_t new_w = 0, new_h = 0;
    pthread_mutex_lock(&g_ca_lock);
    if (display_set_mode_locked(width, height) == 0) {
        ca_display_probe_internal_locked(1);
        if (g_disp.available && g_disp.width > 0 && g_disp.height > 0) {
            new_w = g_disp.width;
            new_h = g_disp.height;
            recenter = 1;
        }
        rc = 0;
    } else if (g_disp.available && g_disp.width == width && g_disp.height == height) {
        rc = 0;
    }
    pthread_mutex_unlock(&g_ca_lock);
    if (recenter)
        sls_on_display_modeset(new_w, new_h);
    if (rc == 0 && ca_damage_has_pending())
        ca_damage_notify();
    return rc;
}

/* ---- Software BGRA SrcOver compositor ---- */

struct ca_clip {
    int x0, y0, x1, y1;
};

static inline uint8_t clamp_u8(float v) {
    if (v <= 0.0f)
        return 0;
    if (v >= 1.0f)
        return 255;
    return (uint8_t)(v * 255.0f + 0.5f);
}

static inline uint32_t blend_src_over_bgra(uint32_t dst, uint8_t sr, uint8_t sg, uint8_t sb,
                                           uint8_t sa) {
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

    uint32_t ob = (uint32_t)sb + ca_div255_u32(db * inv);
    uint32_t og = (uint32_t)sg + ca_div255_u32(dg * inv);
    uint32_t or_ = (uint32_t)sr + ca_div255_u32(dr * inv);
    uint32_t oa = (uint32_t)sa + ca_div255_u32(da * inv);
    if (ob > 255u)
        ob = 255u;
    if (og > 255u)
        og = 255u;
    if (or_ > 255u)
        or_ = 255u;
    if (oa > 255u)
        oa = 255u;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static void fill_rect_bgra(uint8_t *dst_base, uint32_t dst_stride, struct ca_clip clip, float r,
                           float g, float b, float a) {
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1 || a <= 0.0f)
        return;
    /* Premultiply straight RGBA color */
    uint8_t sa = clamp_u8(a);
    uint8_t sr = clamp_u8(r * a);
    uint8_t sg = clamp_u8(g * a);
    uint8_t sb = clamp_u8(b * a);

    if (sa == 255) {
        uint32_t solid = (255u << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | (uint32_t)sb;
        for (int y = clip.y0; y < clip.y1; y++) {
            uint32_t *row = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            for (int x = clip.x0; x < clip.x1; x++)
                row[x] = solid;
        }
    } else {
        int32_t span = clip.x1 - clip.x0;
        for (int y = clip.y0; y < clip.y1; y++) {
            uint32_t *row = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            ca_blend_solid_span_bgra(row + clip.x0, span, sr, sg, sb, sa);
        }
    }
}

static inline uint32_t ca_nv12_sample_to_bgra(uint8_t yv, uint8_t cb_u8, uint8_t cr_u8,
                                              int full_range, int bt709) {
    int Y = (int)yv;
    int Cb = (int)cb_u8 - 128;
    int Cr = (int)cr_u8 - 128;
    int r, g, b;
    if (full_range) {
        if (bt709) {
            r = Y + ((403 * Cr + 128) >> 8);
            g = Y - ((48 * Cb + 120 * Cr + 128) >> 8);
            b = Y + ((475 * Cb + 128) >> 8);
        } else {
            r = Y + ((359 * Cr + 128) >> 8);
            g = Y - ((88 * Cb + 183 * Cr + 128) >> 8);
            b = Y + ((454 * Cb + 128) >> 8);
        }
    } else {
        int C = Y - 16;
        if (C < 0)
            C = 0;
        int cy = 298 * C;
        if (bt709) {
            r = (cy + 459 * Cr + 128) >> 8;
            g = (cy - 55 * Cb - 136 * Cr + 128) >> 8;
            b = (cy + 541 * Cb + 128) >> 8;
        } else {
            r = (cy + 409 * Cr + 128) >> 8;
            g = (cy - 100 * Cb - 208 * Cr + 128) >> 8;
            b = (cy + 516 * Cb + 128) >> 8;
        }
    }
    if (r < 0)
        r = 0;
    else if (r > 255)
        r = 255;
    if (g < 0)
        g = 0;
    else if (g > 255)
        g = 255;
    if (b < 0)
        b = 0;
    else if (b > 255)
        b = 255;
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static int ca_iosurface_get_nv12_planes(IOSurfaceRef src, const uint8_t **out_y, size_t *out_ybpr,
                                        const uint8_t **out_uv, size_t *out_uvbpr,
                                        int *out_full_range) {
    uint32_t pf = IOSurfaceGetPixelFormat(src);
    if (pf != 0x34323076u /* '420v' */ && pf != 0x34323066u /* '420f' */)
        return 0;
    if (IOSurfaceGetPlaneCount(src) < 2)
        return 0;
    size_t sw = IOSurfaceGetWidth(src);
    size_t sh = IOSurfaceGetHeight(src);
    const uint8_t *y_base = (const uint8_t *)IOSurfaceGetBaseAddressOfPlane(src, 0);
    const uint8_t *uv_base = (const uint8_t *)IOSurfaceGetBaseAddressOfPlane(src, 1);
    size_t y_bpr = IOSurfaceGetBytesPerRowOfPlane(src, 0);
    size_t uv_bpr = IOSurfaceGetBytesPerRowOfPlane(src, 1);
    size_t uv_min = ((sw + 1) / 2) * 2;
    if (sw == 0 || sh == 0 || y_base == NULL || uv_base == NULL || y_bpr < sw || uv_bpr < uv_min)
        return 0;
    *out_y = y_base;
    *out_ybpr = y_bpr;
    *out_uv = uv_base;
    *out_uvbpr = uv_bpr;
    *out_full_range = (pf == 0x34323066u);
    return 1;
}

static void blit_iosurface_ref_ex_bgra(uint8_t *dst_base, uint32_t dst_stride, struct ca_clip clip,
                                       int rx0, int ry0, int rw, int rh, IOSurfaceRef src,
                                       float opacity, int force_opaque) {
    if (src == NULL || clip.x0 >= clip.x1 || clip.y0 >= clip.y1 || rw <= 0 || rh <= 0 ||
        opacity <= 0.0f)
        return;
    if (IOSurfaceLock(src, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return;
    size_t sw = IOSurfaceGetWidth(src);
    size_t sh = IOSurfaceGetHeight(src);
    uint32_t op88 = ca_opacity_88(opacity);

    const uint8_t *y_base = NULL, *uv_base = NULL;
    size_t y_bpr = 0, uv_bpr = 0;
    int full_range = 0;
    if (ca_iosurface_get_nv12_planes(src, &y_base, &y_bpr, &uv_base, &uv_bpr, &full_range)) {
        int bt709 = (sw >= 1280 || sh >= 720);
        int is_1to1_x = (rw == (int)sw);
        int is_1to1_y = (rh == (int)sh);
        uint64_t step_x = is_1to1_x ? (1ull << 16) : (((uint64_t)sw << 16) / (uint64_t)rw);
        uint64_t start_x =
            is_1to1_x ? 0ull : ((((uint64_t)(clip.x0 - rx0) * (uint64_t)sw) << 16) / (uint64_t)rw);
        for (int y = clip.y0; y < clip.y1; y++) {
            size_t sy =
                is_1to1_y ? (size_t)(y - ry0) : (size_t)(((int64_t)(y - ry0) * (int64_t)sh) / rh);
            if (sy >= sh)
                sy = sh - 1;
            const uint8_t *yrow = y_base + sy * y_bpr;
            const uint8_t *uvrow = uv_base + (sy >> 1) * uv_bpr;
            uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            uint64_t acc_x = start_x;
            for (int x = clip.x0; x < clip.x1; x++, acc_x += step_x) {
                size_t sx = is_1to1_x ? (size_t)(x - rx0) : (size_t)(acc_x >> 16);
                if (sx >= sw)
                    sx = sw - 1;
                size_t uvo = (sx >> 1) * 2;
                uint32_t px =
                    ca_nv12_sample_to_bgra(yrow[sx], uvrow[uvo], uvrow[uvo + 1], full_range, bt709);
                if (op88 >= 256u) {
                    drow[x] = px;
                } else {
                    drow[x] = ca_composite_surface_pixel_bgra(drow[x], px, 1, op88);
                }
            }
        }
        IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
        return;
    }

    const uint8_t *src_base = (const uint8_t *)IOSurfaceGetBaseAddress(src);
    size_t sbpr = IOSurfaceGetBytesPerRow(src);

    if (src_base != NULL && sw > 0 && sh > 0 && sbpr >= sw * 4) {
        int is_1to1_x = (rw == (int)sw);
        int is_1to1_y = (rh == (int)sh);
        uint64_t step_x = is_1to1_x ? (1ull << 16) : (((uint64_t)sw << 16) / (uint64_t)rw);
        uint64_t start_x =
            is_1to1_x ? 0ull : ((((uint64_t)(clip.x0 - rx0) * (uint64_t)sw) << 16) / (uint64_t)rw);
        for (int y = clip.y0; y < clip.y1; y++) {
            size_t sy =
                is_1to1_y ? (size_t)(y - ry0) : (size_t)(((int64_t)(y - ry0) * (int64_t)sh) / rh);
            if (sy >= sh)
                sy = sh - 1;
            const uint32_t *srow = (const uint32_t *)(src_base + sy * sbpr);
            uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            if (force_opaque && op88 >= 256u && is_1to1_x) {
                ca_blit_opaque_span_bgra(drow + clip.x0, srow + (clip.x0 - rx0), clip.x1 - clip.x0);
                continue;
            }
            if (force_opaque && op88 >= 256u) {
                uint64_t acc_x = start_x;
                for (int x = clip.x0; x < clip.x1; x++, acc_x += step_x) {
                    size_t sx = (size_t)(acc_x >> 16);
                    if (sx >= sw)
                        sx = sw - 1;
                    drow[x] = srow[sx] | 0xff000000u;
                }
                continue;
            }
            if (!force_opaque && is_1to1_x) {
                ca_blend_span_bgra(drow + clip.x0, srow + (clip.x0 - rx0), clip.x1 - clip.x0, op88);
                continue;
            }
            uint64_t acc_x = start_x;
            for (int x = clip.x0; x < clip.x1; x++, acc_x += step_x) {
                size_t sx = is_1to1_x ? (size_t)(x - rx0) : (size_t)(acc_x >> 16);
                if (sx >= sw)
                    sx = sw - 1;
                drow[x] = ca_composite_surface_pixel_bgra(drow[x], srow[sx], force_opaque, op88);
            }
        }
    }
    IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
}

static void blit_iosurface_ref_bgra(uint8_t *dst_base, uint32_t dst_stride, struct ca_clip clip,
                                    int rx0, int ry0, int rw, int rh, IOSurfaceRef src,
                                    float opacity) {
    blit_iosurface_ref_ex_bgra(dst_base, dst_stride, clip, rx0, ry0, rw, rh, src, opacity, 0);
}

static void blit_iosurface_rounded_cropped_premul_bgra(
    uint8_t *dst_base, uint32_t dst_stride, struct ca_clip clip, int32_t rx0, int32_t ry0,
    int32_t rw, int32_t rh, IOSurfaceRef src, float opacity, float corner_radius,
    int clip_top_corners, int clip_bottom_corners, int32_t crop_top_px, int32_t crop_bottom_px) {
    if (src == NULL || dst_base == NULL || rw <= 0 || rh <= 0 || opacity <= 0.0f ||
        clip.x0 >= clip.x1 || clip.y0 >= clip.y1)
        return;
    if (IOSurfaceLock(src, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return;
    const uint8_t *y_base = NULL, *uv_base = NULL;
    size_t y_bpr = 0, uv_bpr = 0;
    int full_range = 0;
    if (ca_iosurface_get_nv12_planes(src, &y_base, &y_bpr, &uv_base, &uv_bpr, &full_range)) {
        IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
        blit_iosurface_ref_ex_bgra(dst_base, dst_stride, clip, rx0, ry0, rw, rh, src, opacity, 1);
        return;
    }
    const uint8_t *src_base = (const uint8_t *)IOSurfaceGetBaseAddress(src);
    size_t sw = IOSurfaceGetWidth(src);
    size_t sh = IOSurfaceGetHeight(src);
    size_t sbpr = IOSurfaceGetBytesPerRow(src);
    if (src_base != NULL && sw > 0 && sh > 0 && sbpr >= sw * 4u) {
        ca_dirty_rect_t sc = {clip.x0, clip.y0, clip.x1, clip.y1};
        ca_blit_rounded_premul_bgra_buf(dst_base, dst_stride, sc, rx0, ry0, rw, rh, src_base, sw,
                                        sh, sbpr, opacity, corner_radius, clip_top_corners,
                                        clip_bottom_corners, crop_top_px, crop_bottom_px);
    }
    IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
}

static void apply_backdrop_fast_or_blur_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                                             uint32_t stride, struct ca_clip dirty,
                                             uint32_t cache_key, int32_t wx, int32_t wy, int32_t ww,
                                             int32_t wh, int32_t material, int dark_mode,
                                             float blur_radius_override, float corner_radius,
                                             float tint_opacity_override, float window_alpha,
                                             float scale) {
    if (base == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.0f)
        return;
    if (material <= SL_BACKDROP_MATERIAL_NONE || material > SL_BACKDROP_MATERIAL_MAX)
        return;
    if (!sl_backdrop_blur_is_enabled()) {
        int force_blur = (sl_backdrop_theme_supports_blur() &&
                          !sl_backdrop_get_harmony_high_contrast() &&
                          (material == SL_BACKDROP_MATERIAL_DOCK ||
                           material == SL_BACKDROP_MATERIAL_POPOVER ||
                           material == SL_BACKDROP_MATERIAL_MENU));
        if (force_blur) {
            sl_clip_rect_t sl_dirty = {dirty.x0, dirty.y0, dirty.x1, dirty.y1};
            sl_backdrop_apply_bgra(base, fb_w, fb_h, stride, sl_dirty, cache_key, wx, wy, ww, wh,
                                   material, dark_mode, blur_radius_override, corner_radius,
                                   tint_opacity_override, window_alpha, scale);
            return;
        }
        sl_backdrop_preset_t preset;
        sl_backdrop_get_preset(material, &preset);
        float tint_a;
        if (tint_opacity_override >= 0.0f) {
            tint_a = ca_clampf(tint_opacity_override, 0.0f, 1.0f);
        } else if (material == SL_BACKDROP_MATERIAL_SIDEBAR ||
                   material == SL_BACKDROP_MATERIAL_TITLEBAR) {
            tint_a = 1.0f;
        } else if (material == SL_BACKDROP_MATERIAL_FULLSCREEN_UI) {
            tint_a = dark_mode ? 0.58f : 0.62f;
        } else if (material == SL_BACKDROP_MATERIAL_DOCK || material == SL_BACKDROP_MATERIAL_MENU ||
                   material == SL_BACKDROP_MATERIAL_POPOVER ||
                   material == SL_BACKDROP_MATERIAL_HUD_WINDOW) {
            tint_a = dark_mode ? preset.dark_tint_alpha : preset.light_tint_alpha;
        } else if (material == SL_BACKDROP_MATERIAL_MENUBAR) {
            tint_a = 0.0f;
        } else {
            tint_a = sl_backdrop_get_theme_data()->no_blur_tint_alpha[dark_mode ? 1 : 0];
        }
        if (sl_backdrop_get_harmony_high_contrast() &&
            material != SL_BACKDROP_MATERIAL_FULLSCREEN_UI)
            tint_a = 1.0f;
        float eff_a = ca_clampf(tint_a, 0.0f, 1.0f) * ca_clampf(window_alpha, 0.0f, 1.0f);
        uint32_t tr = (uint32_t)(dark_mode ? preset.dark_r : preset.light_r);
        uint32_t tg = (uint32_t)(dark_mode ? preset.dark_g : preset.light_g);
        uint32_t tb = (uint32_t)(dark_mode ? preset.dark_b : preset.light_b);
        uint32_t a_u8 = (uint32_t)lroundf(eff_a * 255.0f);
        ca_dirty_rect_t dr = {dirty.x0, dirty.y0, dirty.x1, dirty.y1};
        ca_backdrop_tint_rounded_bgra(base, fb_w, fb_h, stride, dr, wx, wy, ww, wh, corner_radius,
                                      tr, tg, tb, a_u8);
        return;
    }
    sl_clip_rect_t sl_dirty = {dirty.x0, dirty.y0, dirty.x1, dirty.y1};
    sl_backdrop_apply_bgra(base, fb_w, fb_h, stride, sl_dirty, cache_key, wx, wy, ww, wh, material,
                           dark_mode, blur_radius_override, corner_radius, tint_opacity_override,
                           window_alpha, scale);
}

static void blit_iosurface_rounded_cropped_opaque_bgra(
    uint8_t *dst_base, uint32_t dst_stride, struct ca_clip clip, int32_t rx0, int32_t ry0,
    int32_t rw, int32_t rh, IOSurfaceRef src, float opacity, float corner_radius,
    int clip_top_corners, int clip_bottom_corners, int32_t crop_top_px, int32_t crop_bottom_px) {
    if (src == NULL || clip.x0 >= clip.x1 || clip.y0 >= clip.y1 || rw <= 0 || rh <= 0 ||
        opacity <= 0.0f)
        return;
    if (IOSurfaceLock(src, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return;
    const uint8_t *y_base = NULL, *uv_base = NULL;
    size_t y_bpr = 0, uv_bpr = 0;
    int full_range = 0;
    if (ca_iosurface_get_nv12_planes(src, &y_base, &y_bpr, &uv_base, &uv_bpr, &full_range)) {
        IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
        blit_iosurface_ref_ex_bgra(dst_base, dst_stride, clip, rx0, ry0, rw, rh, src, opacity, 1);
        return;
    }
    const uint32_t *src_base = (const uint32_t *)IOSurfaceGetBaseAddress(src);
    uint32_t sw = (uint32_t)IOSurfaceGetWidth(src);
    uint32_t sh = (uint32_t)IOSurfaceGetHeight(src);
    uint32_t sbpr = (uint32_t)IOSurfaceGetBytesPerRow(src);
    ca_blit_rounded_opaque_bgra_buf(dst_base, dst_stride, clip.x0, clip.y0, clip.x1, clip.y1, rx0,
                                    ry0, rw, rh, src_base, sw, sh, sbpr, opacity, corner_radius,
                                    clip_top_corners, clip_bottom_corners, crop_top_px,
                                    crop_bottom_px);
    IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
}

static struct ca_clip clip_intersect(struct ca_clip a, struct ca_clip b) {
    struct ca_clip r;
    r.x0 = a.x0 > b.x0 ? a.x0 : b.x0;
    r.y0 = a.y0 > b.y0 ? a.y0 : b.y0;
    r.x1 = a.x1 < b.x1 ? a.x1 : b.x1;
    r.y1 = a.y1 < b.y1 ? a.y1 : b.y1;
    return r;
}

static uint32_t composite_node_rec(const ca_layer_node_t *nodes, const IOSurfaceRef *node_surfaces,
                                   uint32_t count, uint32_t idx, float origin_x, float origin_y,
                                   float parent_opacity, struct ca_clip clip, uint8_t *dst_base,
                                   uint32_t dst_stride) {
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

    struct ca_clip layer_rect = {rx0, ry0, rx1, ry1};
    struct ca_clip draw_clip = clip_intersect(clip, layer_rect);

    if (n->flags & CA_NODE_HAS_BGCOLOR) {
        fill_rect_bgra(dst_base, dst_stride, draw_clip, n->bg_r, n->bg_g, n->bg_b,
                       n->bg_a * eff_op);
    }
    if ((n->flags & CA_NODE_HAS_IOSURFACE) && node_surfaces != NULL && node_surfaces[idx] != NULL) {
        blit_iosurface_ref_bgra(dst_base, dst_stride, draw_clip, rx0, ry0, rx1 - rx0, ry1 - ry0,
                                node_surfaces[idx], eff_op);
    }

    struct ca_clip child_clip = (n->flags & CA_NODE_MASKS_TO_BOUNDS) ? draw_clip : clip;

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
        rendered += composite_node_rec(nodes, node_surfaces, count, children[i], abs_x, abs_y,
                                       eff_op, child_clip, dst_base, dst_stride);
    }
    return rendered;
}

static uint32_t composite_context_into_buffer_clipped(const struct ca_context *ctx,
                                                      uint8_t *dst_base, uint32_t dst_stride,
                                                      int32_t off_x, int32_t off_y,
                                                      struct ca_clip clip) {
    if (ctx == NULL || ctx->nodes == NULL || ctx->node_count == 0)
        return 0;
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1)
        return 0;
    uint32_t total = 0;
    for (uint32_t i = 0; i < ctx->node_count; i++) {
        if (ctx->nodes[i].parent_index < 0) {
            total +=
                composite_node_rec(ctx->nodes, ctx->node_surfaces, ctx->node_count, i, (float)off_x,
                                   (float)off_y, 1.0f, clip, dst_base, dst_stride);
        }
    }
    return total;
}

static uint32_t composite_context_into_buffer(const struct ca_context *ctx, uint8_t *dst_base,
                                              uint32_t dst_w, uint32_t dst_h, uint32_t dst_stride,
                                              int32_t off_x, int32_t off_y) {
    struct ca_clip full = {0, 0, (int)dst_w, (int)dst_h};
    return composite_context_into_buffer_clipped(ctx, dst_base, dst_stride, off_x, off_y, full);
}

static int present_iosurface_rect_to_fb_locked(IOSurfaceRef surf, struct ca_clip dirty,
                                               uint32_t *out_crc) {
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
    struct ca_clip bounds = {0, 0, (int)copy_w, (int)copy_h};
    struct ca_clip r = clip_intersect(dirty, bounds);
    if (r.x0 >= r.x1 || r.y0 >= r.y1) {
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        return 0;
    }

    const uint8_t *y_base = NULL, *uv_base = NULL;
    size_t y_bpr = 0, uv_bpr = 0;
    int full_range = 0;
    int is_nv12 = ca_iosurface_get_nv12_planes(surf, &y_base, &y_bpr, &uv_base, &uv_bpr, &full_range);

    if (is_nv12 && (g_disp.depth == 32 || g_disp.depth == 16)) {
        int bt709 = (sw >= 1280 || sh >= 720);
        for (int y = r.y0; y < r.y1; y++) {
            const uint8_t *yrow = y_base + (size_t)y * y_bpr;
            const uint8_t *uvrow = uv_base + ((size_t)y >> 1) * uv_bpr;
            if (g_disp.depth == 32) {
                uint32_t *drow = (uint32_t *)(g_disp.fb_map + (size_t)y * g_disp.stride);
                for (int x = r.x0; x < r.x1; x++) {
                    size_t uvo = ((size_t)x >> 1) * 2;
                    drow[x] = ca_nv12_sample_to_bgra(yrow[x], uvrow[uvo], uvrow[uvo + 1],
                                                     full_range, bt709);
                }
            } else {
                uint16_t *drow = (uint16_t *)(g_disp.fb_map + (size_t)y * g_disp.stride);
                for (int x = r.x0; x < r.x1; x++) {
                    size_t uvo = ((size_t)x >> 1) * 2;
                    uint32_t p = ca_nv12_sample_to_bgra(yrow[x], uvrow[uvo], uvrow[uvo + 1],
                                                        full_range, bt709);
                    uint16_t b = (uint16_t)((p & 0xffu) >> 3);
                    uint16_t g = (uint16_t)(((p >> 8) & 0xffu) >> 2);
                    uint16_t r_ = (uint16_t)(((p >> 16) & 0xffu) >> 3);
                    drow[x] = (uint16_t)((r_ << 11) | (g << 5) | b);
                }
            }
        }
    } else if (g_disp.depth == 32 && sbpe == 4) {
        if (r.x0 == 0 && r.x1 == (int)g_disp.width && sbpr == g_disp.stride) {
            size_t y_off = (size_t)r.y0 * g_disp.stride;
            size_t bytes = (size_t)(r.y1 - r.y0) * g_disp.stride;
            ca_fb_copy_row(g_disp.fb_map + y_off, src + y_off, bytes);
        } else {
            size_t x_off = (size_t)r.x0 * 4;
            size_t row_bytes = (size_t)(r.x1 - r.x0) * 4;
            for (int y = r.y0; y < r.y1; y++) {
                ca_fb_copy_row(g_disp.fb_map + (size_t)y * g_disp.stride + x_off,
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
        fprintf(stderr, "NEON-CA [EDEN-UNIMPL] present format bpp=%u sbpe=%zu\n", g_disp.depth,
                sbpe);
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        return 0;
    }

    display_flush_rect_locked(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0);
    vblank_publish_present_locked();

    /* Hash cached RAM IOSurface (never uncached VRAM), and skip if dirty rect
     * does not touch the 64x64 top-left hash sample and no caller asked for CRC. */
    uint32_t crc = g_disp.last_frame_crc;
    if (out_crc != NULL || g_disp.present_seq == 0 || (r.x0 < 64 && r.y0 < 64)) {
        if (is_nv12) {
            crc = fb_checksum(y_base, copy_w, copy_h, 8u, (uint32_t)y_bpr);
        } else {
            crc = fb_checksum(src, copy_w, copy_h, (uint32_t)(sbpe * 8), (uint32_t)sbpr);
        }
    }
    g_disp.present_seq++;
    g_disp.last_frame_crc = crc;
    if (out_crc != NULL)
        *out_crc = crc;

    IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
    if (g_disp.present_seq <= 12 || (out_crc != NULL && (g_disp.present_seq % 20) == 0)) {
        fprintf(stderr,
                "NEON-CA present seq=%u surface=%u fb=%ux%u@%ubpp stride=%u dirty=%d,%d,%dx%d "
                "crc=%08x\n",
                g_disp.present_seq, (uint32_t)IOSurfaceGetID(surf), g_disp.width, g_disp.height,
                g_disp.depth, g_disp.stride, r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0, crc);
        if (g_disp.present_seq <= 12)
            fflush(stderr);
    }
    if (g_disp.present_seq <= 5) {
        CA_OSLOG_INFO("present seq=%u surface=%u fb=%ux%u crc=%08x", g_disp.present_seq,
                      (uint32_t)IOSurfaceGetID(surf), g_disp.width, g_disp.height, crc);
    }
    ca_publish_stats_snapshot_locked();
    return 1;
}

static int present_iosurface_to_fb_locked(IOSurfaceRef surf, uint32_t *out_crc) {
    ca_display_probe_locked();
    struct ca_clip full = {0, 0, (int)g_disp.width, (int)g_disp.height};
    return present_iosurface_rect_to_fb_locked(surf, full, out_crc);
}

static struct ca_context *find_ctx_locked(uint32_t ctx_id) {
    for (int i = 0; i < CA_MAX_CONTEXTS; i++)
        if (g_contexts[i].used && g_contexts[i].context_id == ctx_id)
            return &g_contexts[i];
    return NULL;
}

kern_return_t ca_send_mach_reply(mach_msg_header_t *rep, mach_msg_size_t size, const char *tag) {
    if (rep == NULL || rep->msgh_remote_port == MACH_PORT_NULL)
        return KERN_SUCCESS;
    kern_return_t kr = mach_msg(rep, MACH_SEND_MSG | MACH_SEND_TIMEOUT, size, 0, MACH_PORT_NULL, 50,
                                MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        /* Release unconsumed MOVE_SEND_ONCE reply port and any MOVE_SEND descriptors. */
        mach_msg_destroy(rep);
        ca_reply_status_t st = ca_classify_reply_kr((int)kr);
        if (st == CA_REPLY_DEAD_PORT || st == CA_REPLY_TIMED_OUT) {
            pthread_mutex_lock(&g_stats_lock);
            g_dead_reply_count++;
            pthread_mutex_unlock(&g_stats_lock);
        } else {
            uint64_t errs = 0;
            pthread_mutex_lock(&g_stats_lock);
            g_reply_err_count++;
            errs = g_reply_err_count;
            pthread_mutex_unlock(&g_stats_lock);
            if (errs <= 5 || (errs % 64u) == 0) {
                fprintf(stderr, "%s reply id=%d kr=%d (errs=%llu)\n",
                        (tag != NULL) ? tag : "NEON-CA", rep->msgh_id, (int)kr,
                        (unsigned long long)errs);
            }
        }
    }
    return kr;
}

uint64_t ca_render_server_get_dead_reply_count(void) {
    pthread_mutex_lock(&g_stats_lock);
    uint64_t n = g_dead_reply_count;
    pthread_mutex_unlock(&g_stats_lock);
    return n;
}

static void send_reply(mach_msg_header_t *rep, mach_port_t reply_port, int32_t req_id,
                       mach_msg_size_t size) {
    rep->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
    rep->msgh_size = size;
    rep->msgh_remote_port = reply_port;
    rep->msgh_local_port = MACH_PORT_NULL;
    rep->msgh_reserved = 0;
    rep->msgh_id = req_id + 100;
    (void)ca_send_mach_reply(rep, size, "NEON-CA");
}

static void handle_create_context(mach_msg_header_t *h) {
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

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_CREATE_CONTEXT, sizeof(rep));
}

static void handle_destroy_context(mach_msg_header_t *h) {
    ca_msg_destroy_req_t *req = (ca_msg_destroy_req_t *)h;
    ca_msg_destroy_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    ca_dirty_rect_t dmg_rects[CA_MAX_DIRTY_RECTS] = {{0}};
    int dmg_count = 0;
    pthread_mutex_lock(&g_ca_lock);
    struct ca_context *ctx = find_ctx_locked(req->context_id);
    if (ctx != NULL) {
        if (ctx->node_count > 0 && ctx->nodes != NULL) {
            ca_ctx_destroy_damage(ctx->nodes, ctx->node_surf_meta, ctx->node_count,
                                  (int32_t)g_disp.width, (int32_t)g_disp.height, dmg_rects,
                                  &dmg_count, CA_MAX_DIRTY_RECTS, CA_DIRTY_MERGE_PAD);
        }
        ca_context_clear_nodes_locked(ctx);
        ctx->used = 0;
        rep.status = 0;
    } else {
        rep.status = -1;
    }
    pthread_mutex_unlock(&g_ca_lock);
    if (dmg_count > 0) {
        for (int i = 0; i < dmg_count; i++) {
            ca_damage_mark_rect(dmg_rects[i].x0, dmg_rects[i].y0, dmg_rects[i].x1,
                                dmg_rects[i].y1);
        }
        ca_damage_notify();
    }

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_DESTROY_CONTEXT, sizeof(rep));
}

static void release_commit_ool(ca_msg_commit_req_t *req) {
    if (req->body.msgh_descriptor_count >= 2 && req->surface_ports_ool.address != NULL &&
        req->surface_ports_ool.count > 0) {
        mach_port_t *ports = (mach_port_t *)req->surface_ports_ool.address;
        for (mach_msg_size_t i = 0; i < req->surface_ports_ool.count; i++) {
            if (ports[i] != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), ports[i]);
        }
        vm_deallocate(mach_task_self(), (vm_address_t)req->surface_ports_ool.address,
                      (vm_size_t)req->surface_ports_ool.count * sizeof(mach_port_t));
        req->surface_ports_ool.address = NULL;
        req->surface_ports_ool.count = 0;
    }
    if (req->body.msgh_descriptor_count >= 1 && req->nodes_ool.address != NULL &&
        req->nodes_ool.size > 0) {
        vm_deallocate(mach_task_self(), (vm_address_t)req->nodes_ool.address, req->nodes_ool.size);
        req->nodes_ool.address = NULL;
        req->nodes_ool.size = 0;
    }
}

static void handle_commit_tree(mach_msg_header_t *h) {
    ca_msg_commit_req_t *req = (ca_msg_commit_req_t *)h;
    ca_msg_commit_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) || req->body.msgh_descriptor_count < 1 ||
        req->node_count > CA_MAX_TREE_NODES) {
        if (h->msgh_bits & MACH_MSGH_BITS_COMPLEX)
            release_commit_ool(req);
        rep.status = -2;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE, sizeof(rep));
        return;
    }

    size_t expected_bytes = (size_t)req->node_count * sizeof(ca_layer_node_t);
    if (req->node_count > 0 &&
        (req->nodes_ool.address == NULL || req->nodes_ool.size < expected_bytes)) {
        release_commit_ool(req);
        rep.status = -3;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE, sizeof(rep));
        return;
    }

    /* Resolve any OOL IOSurface Mach ports outside g_ca_lock. */
    IOSurfaceRef resolved_ports[CA_MAX_TREE_NODES];
    uint32_t resolved_port_count = 0;
    if (req->body.msgh_descriptor_count >= 2 && req->surface_ports_ool.address != NULL &&
        req->surface_ports_ool.count > 0) {
        mach_port_t *ports = (mach_port_t *)req->surface_ports_ool.address;
        uint32_t nports = req->surface_ports_ool.count;
        if (nports > CA_MAX_TREE_NODES)
            nports = CA_MAX_TREE_NODES;
        for (uint32_t i = 0; i < nports; i++) {
            resolved_ports[i] =
                (ports[i] != MACH_PORT_NULL) ? IOSurfaceLookupFromMachPort(ports[i]) : NULL;
        }
        resolved_port_count = nports;
    }

    pthread_mutex_lock(&g_ca_lock);
    ca_display_probe_locked();
    struct ca_context *ctx = find_ctx_locked(req->context_id);
    if (ctx == NULL) {
        pthread_mutex_unlock(&g_ca_lock);
        for (uint32_t i = 0; i < resolved_port_count; i++) {
            if (resolved_ports[i] != NULL)
                CFRelease(resolved_ports[i]);
        }
        release_commit_ool(req);
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE, sizeof(rep));
        return;
    }

    ca_layer_node_t *new_nodes = NULL;
    IOSurfaceRef *new_surfaces = NULL;
    ca_ctx_surface_meta_t *new_meta = NULL;
    uint32_t new_count = 0;
    if (req->node_count > 0) {
        new_nodes = malloc(expected_bytes);
        new_surfaces = calloc(req->node_count, sizeof(IOSurfaceRef));
        new_meta = calloc(req->node_count, sizeof(ca_ctx_surface_meta_t));
        if (new_nodes != NULL && new_surfaces != NULL && new_meta != NULL) {
            memcpy(new_nodes, req->nodes_ool.address, expected_bytes);
            new_count = req->node_count;
            for (uint32_t i = 0; i < req->node_count; i++) {
                uint32_t pidx = new_nodes[i].surface_port_index;
                if ((new_nodes[i].flags & CA_NODE_HAS_IOSURFACE) && pidx < resolved_port_count &&
                    resolved_ports[pidx] != NULL) {
                    IOSurfaceRef s = resolved_ports[pidx];
                    new_surfaces[i] = (IOSurfaceRef)CFRetain(s);
                    new_meta[i].has_surface = 1;
                    new_meta[i].surface_id = IOSurfaceGetID(s);
                    new_meta[i].surface_ptr = (uintptr_t)s;
                    new_meta[i].surface_seed = IOSurfaceGetSeed(s);
                }
            }
        } else {
            free(new_nodes);
            free(new_surfaces);
            free(new_meta);
            new_nodes = NULL;
            new_surfaces = NULL;
            new_meta = NULL;
        }
    }

    ca_dirty_rect_t dmg_rects[CA_MAX_DIRTY_RECTS] = {{0}};
    int dmg_count = 0;
    ca_ctx_diff_damage(ctx->nodes, ctx->node_surf_meta, ctx->node_count, new_nodes, new_meta,
                       new_count, (int32_t)g_disp.width, (int32_t)g_disp.height, dmg_rects,
                       &dmg_count, CA_MAX_DIRTY_RECTS, CA_DIRTY_MERGE_PAD);

    ca_context_clear_nodes_locked(ctx);
    ctx->nodes = new_nodes;
    ctx->node_surfaces = new_surfaces;
    ctx->node_surf_meta = new_meta;
    ctx->node_count = new_count;
    ctx->commit_seq++;

    /* Release temporary resolved refs and incoming OOL buffers/ports now that ctx owns them. */
    pthread_mutex_unlock(&g_ca_lock);
    for (uint32_t i = 0; i < resolved_port_count; i++) {
        if (resolved_ports[i] != NULL)
            CFRelease(resolved_ports[i]);
    }
    release_commit_ool(req);

    /* Mark per-node damage for committed layer tree and present if requested */
    for (int i = 0; i < dmg_count; i++) {
        ca_damage_mark_rect(dmg_rects[i].x0, dmg_rects[i].y0, dmg_rects[i].x1, dmg_rects[i].y1);
    }
    uint32_t presented = 0;
    uint32_t seq_out = 0, crc_out = 0, dw_out = 0, dh_out = 0;
    if (req->present_now) {
        if (dmg_count > 0 || ca_damage_has_pending()) {
            presented =
                (uint32_t)ca_render_server_composite_dirty(&seq_out, &crc_out, &dw_out, &dh_out);
        }
    } else if (dmg_count > 0) {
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

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMMIT_TREE, sizeof(rep));
}

static void handle_render_to_surf(mach_msg_header_t *h) {
    ca_msg_render_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.status = -1;
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF, sizeof(rep));
}

static void handle_render_to_surf_port(mach_msg_header_t *h) {
    ca_msg_render_port_req_t *req = (ca_msg_render_port_req_t *)h;
    ca_msg_render_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) || req->body.msgh_descriptor_count < 1 ||
        req->surface_port.name == MACH_PORT_NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF_PORT, sizeof(rep));
        return;
    }

    IOSurfaceRef target = IOSurfaceLookupFromMachPort(req->surface_port.name);
    mach_port_deallocate(mach_task_self(), req->surface_port.name);
    if (target == NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF_PORT, sizeof(rep));
        return;
    }

    uint32_t seed = 0;
    if (IOSurfaceLock(target, 0, &seed) != KERN_SUCCESS) {
        CFRelease(target);
        rep.status = -2;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF_PORT, sizeof(rep));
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
                rendered = composite_context_into_buffer(ctx, base, w, h_px, bpr, req->offset_x,
                                                         req->offset_y);
                rep.status = 0;
            } else {
                rep.status = -3;
            }
        } else {
            for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
                if (g_contexts[i].used && g_contexts[i].node_count > 0) {
                    rendered += composite_context_into_buffer(&g_contexts[i], base, w, h_px, bpr,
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

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_RENDER_TO_SURF_PORT, sizeof(rep));
}

static void handle_present_surf(mach_msg_header_t *h) {
    ca_msg_present_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    rep.status = -1;
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF, sizeof(rep));
}

/* ---- Desktop GUI chrome: wallpaper, titlebars, menu bar, cursor ---- */

static inline void put_pixel_bgra(uint8_t *base, uint32_t stride, struct ca_clip clip, int x, int y,
                                  uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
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

static void fill_solid_bgra(uint8_t *base, uint32_t stride, struct ca_clip clip, int x, int y,
                            int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    struct ca_clip rclip = clip_intersect(clip, (struct ca_clip){x, y, x + w, y + h});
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
        int32_t span = rclip.x1 - rclip.x0;
        for (int py = rclip.y0; py < rclip.y1; py++) {
            uint32_t *row = (uint32_t *)(base + (size_t)py * stride);
            ca_blend_solid_span_bgra(row + rclip.x0, span, sr, sg, sb, a);
        }
    }
}

/* ---- #150 (3): user desktop wallpaper decoded out-of-process ------------
 * SkyLightServer runs as root, so it never opens the user's wallpaper prefs
 * or decodes an image itself.  A background thread drops to the logged-in
 * user's uid/gid, runs /usr/libexec/eden-wallpaper, and receives finished
 * BGRA pixels over a pipe.  g_ca_lock is only taken briefly to swap in the
 * completed buffer, never during file reads or image decoding. */
#define WP_NOTIFY_TOPIC "com.apple.desktop.pictureChanged"
#define WP_HELPER_BIN "/usr/libexec/eden-wallpaper"
#define WP_REPLY_MAGIC 0x4C445057u /* "WPDL" */
#define WP_REPLY_VERSION 1u
#define WP_STATUS_OK 0u
#define WP_HELPER_TIMEOUT_MS 15000

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t status;
    uint32_t width;
    uint32_t height;
} wp_reply_t;

static int g_wp_notify_fd = -1;
static int g_wp_notify_token = NOTIFY_TOKEN_INVALID;
static pthread_mutex_t g_wp_state_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_wp_busy;
static int g_wp_pending;
static uint32_t g_wp_req_w;
static uint32_t g_wp_req_h;

static void wallpaper_request_async(uint32_t w, uint32_t h);
static void ensure_wallpaper_cache_locked(uint32_t w, uint32_t h);

static void wp_resolve_pref_and_user(char *pref_out, size_t pref_cap, char *user_out,
                                     size_t user_cap, uid_t *uid_out, gid_t *gid_out) {
    char user[64] = "eden";
    FILE *fp = fopen("/etc/eden-login-user", "r");
    if (fp != NULL) {
        char line[64];
        if (fgets(line, sizeof(line), fp) != NULL) {
            char *p = line;
            while (*p == ' ' || *p == '\t')
                p++;
            char *e = p;
            while (*e && *e != '\r' && *e != '\n' && *e != ' ' && *e != '\t')
                e++;
            *e = '\0';
            if (*p)
                snprintf(user, sizeof(user), "%s", p);
        }
        fclose(fp);
    }
    char home[384] = "";
    uid_t uid = 501;
    gid_t gid = 20;
    struct passwd pwd, *res = NULL;
    char pwbuf[4096];
    if (getpwnam_r(user, &pwd, pwbuf, sizeof(pwbuf), &res) == 0 && res != NULL) {
        uid = res->pw_uid;
        gid = res->pw_gid;
        if (res->pw_dir != NULL && res->pw_dir[0]) {
            snprintf(home, sizeof(home), "%s", res->pw_dir);
            if (uid != 0 && strcmp(home, "/var/root") == 0)
                snprintf(home, sizeof(home), "/Users/%s", user);
        }
    }
    if (!home[0])
        snprintf(home, sizeof(home), "/Users/%s", user);
    if (user_out != NULL && user_cap > 0)
        snprintf(user_out, user_cap, "%s", user);
    if (uid_out != NULL)
        *uid_out = uid;
    if (gid_out != NULL)
        *gid_out = gid;
    if (pref_out != NULL && pref_cap > 0)
        snprintf(pref_out, pref_cap, "%s/Library/Preferences/com.apple.desktop.plist", home);
}

static long long wp_mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + (long long)ts.tv_nsec / 1000000LL;
}

/* Read exactly len bytes from a pipe before deadline_ms; never blocks inside
 * g_ca_lock (caller does not hold it). */
static int wp_read_exact(int fd, void *buf, size_t len, long long deadline_ms) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < len) {
        long long now = wp_mono_ms();
        if (now >= deadline_ms)
            return 0;
        int timeout = (int)(deadline_ms - now);
        if (timeout > 500)
            timeout = 500;
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, timeout);
        if (pr < 0) {
            if (errno == EINTR)
                continue;
            return 0;
        }
        if (pr == 0)
            continue;
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            /* Drain any bytes still buffered before reporting EOF. */
            ssize_t n = read(fd, p + got, len - got);
            if (n > 0) {
                got += (size_t)n;
                continue;
            }
            return 0;
        }
        ssize_t n = read(fd, p + got, len - got);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return 0;
        }
        if (n == 0)
            return 0;
        got += (size_t)n;
    }
    return 1;
}

/* Run the helper as the logged-in user and fill out_bgra (caller-owned,
 * width*height pixels).  Returns 1 only for a complete validated reply. */
static int wp_fetch_pixels(const char *pref, const char *user, uid_t uid, gid_t gid, uint32_t w,
                           uint32_t h, uint32_t *out_bgra) {
    if (access(WP_HELPER_BIN, X_OK) != 0)
        return 0;
    int pfd[2];
    if (pipe(pfd) != 0)
        return 0;
    char wstr[24], hstr[24];
    snprintf(wstr, sizeof(wstr), "%u", w);
    snprintf(hstr, sizeof(hstr), "%u", h);
    char *argv[] = {(char *)WP_HELPER_BIN, (char *)"--width", wstr, (char *)"--height", hstr,
                    (char *)"--pref",      (char *)pref,      NULL};
    char *envp[] = {(char *)"PATH=/usr/bin:/bin", NULL};

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return 0;
    }
    if (pid == 0) {
        close(pfd[0]);
        if (dup2(pfd[1], STDOUT_FILENO) == -1)
            _exit(127);
        if (pfd[1] != STDOUT_FILENO)
            close(pfd[1]);
        int devnull_r = open("/dev/null", O_RDONLY);
        if (devnull_r >= 0) {
            (void)dup2(devnull_r, STDIN_FILENO);
            if (devnull_r > STDERR_FILENO)
                close(devnull_r);
        }
        int devnull_w = open("/dev/null", O_WRONLY);
        if (devnull_w >= 0) {
            (void)dup2(devnull_w, STDERR_FILENO);
            if (devnull_w > STDERR_FILENO)
                close(devnull_w);
        }
        if (getuid() == 0) {
            gid_t groups[1] = {gid};
            (void)setgroups(1, groups);
            if (setgid(gid) != 0 || setuid(uid) != 0)
                _exit(126);
        }
        execve(WP_HELPER_BIN, argv, envp);
        _exit(127);
    }

    close(pfd[1]);
    long long deadline = wp_mono_ms() + WP_HELPER_TIMEOUT_MS;
    wp_reply_t rep;
    memset(&rep, 0, sizeof(rep));
    int ok = 0;
    if (wp_read_exact(pfd[0], &rep, sizeof(rep), deadline) && rep.magic == WP_REPLY_MAGIC &&
        rep.version == WP_REPLY_VERSION && rep.status == WP_STATUS_OK && rep.width == w &&
        rep.height == h &&
        wp_read_exact(pfd[0], out_bgra, (size_t)w * (size_t)h * sizeof(uint32_t), deadline))
        ok = 1;
    close(pfd[0]);
    /* SkyLightServer ignores SIGCHLD (children are auto-reaped), so waitpid
     * would fail with ECHILD.  A complete validated frame is sufficient: the
     * helper writes the payload before exiting, and its own alarm(12s) bounds
     * any stuck decode before our 15s deadline. */
    (void)pid;
    (void)user;
    return ok;
}

static void wallpaper_publish_menubar_luminance(const uint32_t *bgra, uint32_t w, uint32_t h) {
    if (bgra == NULL || w == 0 || h == 0)
        return;
    int mb_h = ca_scaled_menubar_h(g_disp.backing_scale);
    if (mb_h <= 0)
        mb_h = 30;
    uint32_t band_h = ((uint32_t)mb_h < h) ? (uint32_t)mb_h : h;
    uint32_t step_x = (w >= 64) ? 4u : 1u;
    double lum_sum = 0.0;
    uint64_t count = 0;
    for (uint32_t y = 0; y < band_h; y++) {
        const uint32_t *row = bgra + (size_t)y * (size_t)w;
        for (uint32_t x = 0; x < w; x += step_x) {
            uint32_t p = row[x];
            double b = (double)(p & 0xFFu);
            double g = (double)((p >> 8) & 0xFFu);
            double r = (double)((p >> 16) & 0xFFu);
            lum_sum += (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0;
            count++;
        }
    }
    int is_dark = (count > 0 && (lum_sum / (double)count) < 0.50) ? 1 : 0;
    g_disp.wallpaper_top_dark = is_dark;
    static int s_mb_lum_tok = NOTIFY_TOKEN_INVALID;
    if (s_mb_lum_tok == NOTIFY_TOKEN_INVALID) {
        (void)notify_register_check("org.edenos.skylight.menubarBackdropDark", &s_mb_lum_tok);
    }
    if (s_mb_lum_tok != NOTIFY_TOKEN_INVALID) {
        (void)notify_set_state(s_mb_lum_tok, (uint64_t)(is_dark ? 2u : 1u));
        (void)notify_post("org.edenos.skylight.menubarBackdropDark");
    }
}

static void wp_install_result(uint32_t w, uint32_t h, uint32_t *buf) {
    if (buf == NULL || w == 0 || h == 0)
        return;
    uint32_t *old = NULL;
    int swapped = 0;
    pthread_mutex_lock(&g_ca_lock);
    if (g_disp.wallpaper_cache != NULL && g_disp.wallpaper_w == w && g_disp.wallpaper_h == h) {
        old = g_disp.wallpaper_cache;
        g_disp.wallpaper_cache = buf;
        wallpaper_publish_menubar_luminance(buf, w, h);
        if (sl_vk_comp_is_active())
            (void)sl_vk_comp_upload_wallpaper(buf, w, h);
        swapped = 1;
    }
    pthread_mutex_unlock(&g_ca_lock);
    if (swapped) {
        free(old);
        ca_damage_mark_full();
        ca_damage_notify();
    } else {
        free(buf);
    }
}

static void wp_fetch_one(uint32_t w, uint32_t h) {
    if (w == 0 || h == 0 || (uint64_t)w * (uint64_t)h > 64ULL * 1024ULL * 1024ULL)
        return;
    uint32_t *buf = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    if (buf == NULL)
        return;
    char pref[512] = "";
    char user[64] = "";
    uid_t uid = 501;
    gid_t gid = 20;
    wp_resolve_pref_and_user(pref, sizeof(pref), user, sizeof(user), &uid, &gid);
    int ok = wp_fetch_pixels(pref, user, uid, gid, w, h, buf);
    if (!ok)
        sl_chrome_bake_twilight_wallpaper(buf, w, h);
    wp_install_result(w, h, buf);
}

static void *wp_worker_main(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&g_wp_state_lock);
        uint32_t w = g_wp_req_w;
        uint32_t h = g_wp_req_h;
        g_wp_pending = 0;
        pthread_mutex_unlock(&g_wp_state_lock);

        wp_fetch_one(w, h);

        pthread_mutex_lock(&g_wp_state_lock);
        if (!g_wp_pending) {
            g_wp_busy = 0;
            pthread_mutex_unlock(&g_wp_state_lock);
            return NULL;
        }
        pthread_mutex_unlock(&g_wp_state_lock);
    }
}

static void wallpaper_request_async(uint32_t w, uint32_t h) {
    if (w == 0 || h == 0)
        return;
    pthread_mutex_lock(&g_wp_state_lock);
    g_wp_req_w = w;
    g_wp_req_h = h;
    if (g_wp_busy) {
        g_wp_pending = 1;
        pthread_mutex_unlock(&g_wp_state_lock);
        return;
    }
    g_wp_busy = 1;
    g_wp_pending = 0;
    pthread_mutex_unlock(&g_wp_state_lock);
    pthread_t th;
    if (pthread_create(&th, NULL, wp_worker_main, NULL) == 0) {
        pthread_detach(th);
    } else {
        pthread_mutex_lock(&g_wp_state_lock);
        g_wp_busy = 0;
        pthread_mutex_unlock(&g_wp_state_lock);
    }
}

/* Atmospheric twilight mountain horizon wallpaper (P7-VF6c), cached once per
 * display resolution so dirty-rect wallpaper redraws are a pure memcpy. */
static void ensure_wallpaper_cache_locked(uint32_t w, uint32_t h) {
    if (w == 0 || h == 0)
        return;
    if (g_disp.wallpaper_cache != NULL && g_disp.wallpaper_w == w && g_disp.wallpaper_h == h)
        return;
    free(g_disp.wallpaper_cache);
    g_disp.wallpaper_cache = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    if (g_disp.wallpaper_cache == NULL) {
        g_disp.wallpaper_w = 0;
        g_disp.wallpaper_h = 0;
        return;
    }
    g_disp.wallpaper_w = w;
    g_disp.wallpaper_h = h;
    sl_chrome_bake_twilight_wallpaper(g_disp.wallpaper_cache, w, h);
    wallpaper_publish_menubar_luminance(g_disp.wallpaper_cache, w, h);
    wallpaper_request_async(w, h);
}

static void wallpaper_notify_setup_locked(void) {
    if (g_wp_notify_fd >= 0 || g_kq_fd < 0)
        return;
    int fd = -1;
    int tok = NOTIFY_TOKEN_INVALID;
    if (notify_register_file_descriptor(WP_NOTIFY_TOPIC, &fd, 0, &tok) != NOTIFY_STATUS_OK ||
        fd < 0)
        return;
    struct kevent ev;
    EV_SET(&ev, (uintptr_t)fd, EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
    if (kevent(g_kq_fd, &ev, 1, NULL, 0, NULL) != 0) {
        close(fd);
        return;
    }
    g_wp_notify_fd = fd;
    g_wp_notify_token = tok;
}

static void wallpaper_notify_refresh(void) {
    if (g_wp_notify_fd >= 0) {
        uint32_t fired = 0;
        (void)read(g_wp_notify_fd, &fired, sizeof(fired));
    }
    uint32_t w = 0, h = 0;
    pthread_mutex_lock(&g_ca_lock);
    w = g_disp.width;
    h = g_disp.height;
    pthread_mutex_unlock(&g_ca_lock);
    if (w > 0 && h > 0)
        wallpaper_request_async(w, h);
}

static void draw_desktop_wallpaper_bgra(uint8_t *base, uint32_t w, uint32_t h, uint32_t stride,
                                        struct ca_clip clip) {
    if (w == 0 || h == 0)
        return;
    struct ca_clip r = clip_intersect(clip, (struct ca_clip){0, 0, (int)w, (int)h});
    if (r.x0 >= r.x1 || r.y0 >= r.y1)
        return;
    ensure_wallpaper_cache_locked(w, h);
    if (g_disp.wallpaper_cache != NULL) {
        size_t copy_bytes = (size_t)(r.x1 - r.x0) * 4;
        for (int y = r.y0; y < r.y1; y++) {
            memcpy(base + (size_t)y * stride + (size_t)r.x0 * 4,
                   g_disp.wallpaper_cache + (size_t)y * w + (size_t)r.x0, copy_bytes);
        }
        return;
    }
    for (int y = r.y0; y < r.y1; y++) {
        uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
        for (int x = r.x0; x < r.x1; x++)
            row[x] = 0xFF1A3678u;
    }
}

/* ---- Pre-baked 10pt AA rounded-corner masks & 9-slice soft drop shadows ----
 * Baked ONCE per scale factor (1x: 10px radius, 2x: 20px radius). Zero
 * per-frame Gaussian blur or sqrtf in the 60Hz hot path. */
#define CA_CORNER_R_1X 10
#define CA_CORNER_R_2X 20

struct ca_chrome_lut {
    int baked;
    int corner_r;
    uint8_t corner_alpha[CA_CORNER_R_2X][CA_CORNER_R_2X];
    uint8_t corner_border[CA_CORNER_R_2X][CA_CORNER_R_2X];
    uint8_t tl_fill[13][13];
    uint8_t tl_border[13][13];
};

static struct ca_chrome_lut g_chrome_lut[2]; /* [0] = 1x, [1] = 2x */

static const struct ca_chrome_lut *get_chrome_lut(float scale) {
    int idx = (scale >= 1.5f) ? 1 : 0;
    struct ca_chrome_lut *lut = &g_chrome_lut[idx];
    if (lut->baked)
        return lut;
    int r = (idx == 1) ? CA_CORNER_R_2X : CA_CORNER_R_1X;
    lut->corner_r = r;
    /* Pre-bake AA rounded corner alpha & 1px border mask */
    for (int y = 0; y < r; y++) {
        for (int x = 0; x < r; x++) {
            float dx = (float)(r - 1 - x) + 0.5f;
            float dy = (float)(r - 1 - y) + 0.5f;
            float d = sqrtf(dx * dx + dy * dy);
            float cov = (float)r - d + 0.5f;
            if (cov < 0.0f)
                cov = 0.0f;
            if (cov > 1.0f)
                cov = 1.0f;
            lut->corner_alpha[y][x] = (uint8_t)(cov * 255.0f + 0.5f);
            float inner = ((float)r - 1.0f) - d + 0.5f;
            if (inner < 0.0f)
                inner = 0.0f;
            if (inner > 1.0f)
                inner = 1.0f;
            float bcov = cov - inner;
            if (bcov < 0.0f)
                bcov = 0.0f;
            lut->corner_border[y][x] = (uint8_t)(bcov * 255.0f + 0.5f);
        }
    }
    /* Pre-bake 13x13 AA traffic-light circle (radius 6.0, exact opaque interior) */
    for (int dy = -6; dy <= 6; dy++) {
        for (int dx = -6; dx <= 6; dx++) {
            float d = sqrtf((float)(dx * dx + dy * dy));
            float outer = 6.0f - d + 0.5f;
            if (outer < 0.0f)
                outer = 0.0f;
            if (outer > 1.0f)
                outer = 1.0f;
            float inner = 5.0f - d + 0.5f;
            if (inner < 0.0f)
                inner = 0.0f;
            if (inner > 1.0f)
                inner = 1.0f;
            lut->tl_fill[dy + 6][dx + 6] = (uint8_t)(inner * 255.0f + 0.5f);
            float b = outer - inner;
            if (b < 0.0f)
                b = 0.0f;
            lut->tl_border[dy + 6][dx + 6] = (uint8_t)(b * 255.0f + 0.5f);
        }
    }
    lut->baked = 1;
    return lut;
}

static void blit_iosurface_ref_bgra_rounded(uint8_t *dst_base, uint32_t dst_stride,
                                            struct ca_clip clip, int rx0, int ry0, int rw, int rh,
                                            IOSurfaceRef src, float opacity,
                                            const struct ca_chrome_lut *lut) {
    if (src == NULL || clip.x0 >= clip.x1 || clip.y0 >= clip.y1 || rw <= 0 || rh <= 0 ||
        opacity <= 0.0f)
        return;
    if (lut == NULL) {
        blit_iosurface_ref_bgra(dst_base, dst_stride, clip, rx0, ry0, rw, rh, src, opacity);
        return;
    }
    int r = lut->corner_r;
    if (r > rw / 2)
        r = rw / 2;
    if (r > rh / 2)
        r = rh / 2;
    /* Fast path for upper non-rounded rows */
    int split_y = ry0 + rh - r;
    if (clip.y0 < split_y) {
        struct ca_clip top_c = clip;
        if (top_c.y1 > split_y)
            top_c.y1 = split_y;
        blit_iosurface_ref_bgra(dst_base, dst_stride, top_c, rx0, ry0, rw, rh, src, opacity);
    }
    if (clip.y1 <= split_y)
        return;
    /* Bottom R rows with pre-baked AA rounded bottom corners */
    if (IOSurfaceLock(src, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return;
    const uint8_t *src_base = (const uint8_t *)IOSurfaceGetBaseAddress(src);
    size_t sw = IOSurfaceGetWidth(src);
    size_t sh = IOSurfaceGetHeight(src);
    size_t sbpr = IOSurfaceGetBytesPerRow(src);
    uint32_t op88 = ca_opacity_88(opacity);
    int y_start = clip.y0 > split_y ? clip.y0 : split_y;
    if (src_base != NULL && sw > 0 && sh > 0 && sbpr >= sw * 4) {
        for (int y = y_start; y < clip.y1; y++) {
            int by = (ry0 + rh - 1) - y; /* 0 at bottom edge .. r-1 */
            size_t sy = (size_t)(((int64_t)(y - ry0) * (int64_t)sh) / rh);
            if (sy >= sh)
                sy = sh - 1;
            const uint32_t *srow = (const uint32_t *)(src_base + sy * sbpr);
            uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * dst_stride);
            for (int x = clip.x0; x < clip.x1; x++) {
                uint8_t mask_a = 255;
                int lx = x - rx0;
                int rx = (rx0 + rw - 1) - x;
                if (by >= 0 && by < r) {
                    if (lx >= 0 && lx < r)
                        mask_a = lut->corner_alpha[by][lx];
                    else if (rx >= 0 && rx < r)
                        mask_a = lut->corner_alpha[by][rx];
                }
                if (mask_a == 0)
                    continue;
                size_t sx = (size_t)(((int64_t)(x - rx0) * (int64_t)sw) / rw);
                if (sx >= sw)
                    sx = sw - 1;
                uint32_t sp = srow[sx];
                uint8_t sb = (uint8_t)(sp & 0xffu);
                uint8_t sg = (uint8_t)((sp >> 8) & 0xffu);
                uint8_t sr = (uint8_t)((sp >> 16) & 0xffu);
                uint8_t sa = (uint8_t)((sp >> 24) & 0xffu);
                uint32_t eff88 = (uint32_t)lroundf((float)op88 * ((float)mask_a / 255.0f));
                (void)sr;
                (void)sg;
                (void)sb;
                (void)sa;
                drow[x] = ca_composite_surface_pixel_bgra(drow[x], sp, 0, eff88);
            }
        }
    }
    IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
}

static void draw_window_chrome_bgra(uint8_t *base, uint32_t stride, struct ca_clip full,
                                    const ca_window_snapshot_t *win, int dark_mode,
                                    const ca_desktop_snapshot_t *desk,
                                    const struct ca_chrome_lut *lut) {
    int x = win->x;
    int y = win->y;
    int w = win->w;
    int h = win->h;
    int smul = (g_disp.backing_scale >= 1.5f) ? 2 : 1;
    int tb_h = ca_scaled_titlebar_h(g_disp.backing_scale);
    int tb_y = y - tb_h;
    int total_h = h + tb_h;
    const sl_harmony_theme_data_t *td = sl_backdrop_get_theme_data();
    uint32_t theme_family = desk ? desk->theme_family : SL_HARMONY_THEME_MODERN;
    uint32_t accent_color = desk ? desk->accent_color : SL_HARMONY_ACCENT_TEAL;
    int high_contrast = (desk && desk->increase_contrast) ? 1 : 0;
    int r = (int)lroundf(td->window_corner_radius_pt * (float)smul);
    if (r > lut->corner_r)
        r = lut->corner_r;
    if (r > w / 2)
        r = w / 2;
    if (r > tb_h)
        r = tb_h;

    (void)total_h;
    /* Note: two-layer drop shadow & 1px hairline rim are rendered around the
     * full window frame in composite_single_rect_locked. */

    /* 2. Harmony titlebar gradient from cached theme data */
    struct ca_clip tb_clip = clip_intersect(full, (struct ca_clip){x, tb_y, x + w, y});
    int has_backdrop = (win->backdrop_material > SL_BACKDROP_MATERIAL_NONE &&
                        win->backdrop_material <= SL_BACKDROP_MATERIAL_MAX);
    int d_idx = dark_mode ? 1 : 0;
    if (!has_backdrop) {
        const uint8_t *top_rgb =
            win->focused ? td->titlebar_top_focused[d_idx] : td->titlebar_top_unfocused[d_idx];
        const uint8_t *bot_rgb =
            win->focused ? td->titlebar_bot_focused[d_idx] : td->titlebar_bot_unfocused[d_idx];
        float dr = (float)bot_rgb[0] - (float)top_rgb[0];
        float dg = (float)bot_rgb[1] - (float)top_rgb[1];
        float db = (float)bot_rgb[2] - (float)top_rgb[2];
        for (int py = tb_clip.y0; py < tb_clip.y1; py++) {
            int ty_rel = py - tb_y;
            float t = (float)ty_rel / (float)(tb_h - 1);
            uint8_t tr = (uint8_t)((float)top_rgb[0] + t * dr + 0.5f);
            uint8_t tg = (uint8_t)((float)top_rgb[1] + t * dg + 0.5f);
            uint8_t tb = (uint8_t)((float)top_rgb[2] + t * db + 0.5f);
            uint32_t solid_px =
                (255u << 24) | ((uint32_t)tr << 16) | ((uint32_t)tg << 8) | (uint32_t)tb;
            uint32_t *row = (uint32_t *)(base + (size_t)py * stride);
            if (ty_rel >= r) {
                for (int px_x = tb_clip.x0; px_x < tb_clip.x1; px_x++)
                    row[px_x] = solid_px;
            } else {
                for (int px_x = tb_clip.x0; px_x < tb_clip.x1; px_x++) {
                    int lx = px_x - x;
                    int rx = (x + w - 1) - px_x;
                    uint8_t ca = 255;
                    if (lx < r)
                        ca = lut->corner_alpha[ty_rel][lx];
                    else if (rx < r)
                        ca = lut->corner_alpha[ty_rel][rx];
                    if (ca == 255) {
                        row[px_x] = solid_px;
                    } else if (ca > 0) {
                        uint8_t sr = (uint8_t)(((uint32_t)tr * ca + 127u) / 255u);
                        uint8_t sg = (uint8_t)(((uint32_t)tg * ca + 127u) / 255u);
                        uint8_t sb = (uint8_t)(((uint32_t)tb * ca + 127u) / 255u);
                        row[px_x] = blend_src_over_bgra(row[px_x], sr, sg, sb, ca);
                    }
                }
            }
        }
    } else if (!dark_mode) {
        const uint8_t *wash =
            win->focused ? td->titlebar_wash_focused : td->titlebar_wash_unfocused;
        uint8_t wr = wash[0], wg = wash[1], wb = wash[2], wa = wash[3];
        for (int py = tb_clip.y0; py < tb_clip.y1; py++) {
            int ty_rel = py - tb_y;
            uint32_t *row = (uint32_t *)(base + (size_t)py * stride);
            for (int px_x = tb_clip.x0; px_x < tb_clip.x1; px_x++) {
                uint8_t ca = 255;
                if (ty_rel < r) {
                    int lx = px_x - x;
                    int rx = (x + w - 1) - px_x;
                    if (lx < r)
                        ca = lut->corner_alpha[ty_rel][lx];
                    else if (rx < r)
                        ca = lut->corner_alpha[ty_rel][rx];
                }
                if (ca == 0)
                    continue;
                uint8_t ea = (uint8_t)(((uint32_t)wa * ca + 127u) / 255u);
                uint8_t sr = (uint8_t)(((uint32_t)wr * ea + 127u) / 255u);
                uint8_t sg = (uint8_t)(((uint32_t)wg * ea + 127u) / 255u);
                uint8_t sb = (uint8_t)(((uint32_t)wb * ea + 127u) / 255u);
                row[px_x] = blend_src_over_bgra(row[px_x], sr, sg, sb, ea);
            }
        }
    }

    /* Subtle top inner specular highlight across the straight titlebar crown */
    if (w > 2 * r) {
        uint8_t hi_a = win->focused ? td->titlebar_crown_focused_a[d_idx]
                                    : td->titlebar_crown_unfocused_a[d_idx];
        if (td->window_style_classic && !dark_mode) {
            fill_solid_bgra(base, stride, tb_clip, x + r, tb_y, w - 2 * r, smul, 241, 241, 241,
                            hi_a);
        } else {
            fill_solid_bgra(base, stride, tb_clip, x + r, tb_y + 1, w - 2 * r, 1, 255, 252, 246,
                            hi_a);
        }
    }

    /* Hairline bottom titlebar separator */
    if (td->window_style_classic) {
        const uint8_t *sep = td->titlebar_sep[d_idx];
        fill_solid_bgra(base, stride, full, x, y - smul, w, smul, sep[0], sep[1], sep[2], 255);
    } else if (dark_mode) {
        fill_solid_bgra(base, stride, full, x, y - 1, w, 1, 0, 0, 0,
                        high_contrast ? 168 : (has_backdrop ? 72 : 112));
        fill_solid_bgra(base, stride, full, x, y - 2, w, 1, 255, 250, 242, has_backdrop ? 18 : 12);
    } else {
        fill_solid_bgra(base, stride, full, x, y - 1, w, 1, 28, 25, 23,
                        high_contrast ? 96 : (has_backdrop ? 26 : 36));
    }

    /* 3. Lion-Catalina 12pt traffic lights (red/yellow/green circles) with
     *    hover/pressed glyphs and Light/Dark inactive states. */
    int btn_cy = tb_y + tb_h / 2;
    int any_hover = (win->hover_button != 0);
    sl_clip_rect_t sl_tb_clip = {tb_clip.x0, tb_clip.y0, tb_clip.x1, tb_clip.y1};
    sl_chrome_draw_harmony_control_bgra(base, stride, sl_tb_clip, x + 14 * smul, btn_cy, 1,
                                        win->focused, any_hover, (win->pressed_button == 1),
                                        dark_mode, theme_family, accent_color, high_contrast,
                                        g_disp.backing_scale);
    sl_chrome_draw_harmony_control_bgra(base, stride, sl_tb_clip, x + 34 * smul, btn_cy, 2,
                                        win->focused, any_hover, (win->pressed_button == 2),
                                        dark_mode, theme_family, accent_color, high_contrast,
                                        g_disp.backing_scale);
    sl_chrome_draw_harmony_control_bgra(base, stride, sl_tb_clip, x + 54 * smul, btn_cy, 3,
                                        win->focused, any_hover, (win->pressed_button == 3),
                                        dark_mode, theme_family, accent_color, high_contrast,
                                        g_disp.backing_scale);

    /* 4. Crisp cached Retina CoreText centered title with ellipsis truncation */
    const char *title = (win->title[0] != '\0') ? win->title : "Window";
    int title_left = x + 70 * smul;
    int title_right = x + w - 70 * smul;
    if (title_right - title_left < 84 * smul)
        title_right = x + w - 12 * smul;
    if (title_right > title_left + 8 * smul) {
        struct ca_clip tclip =
            clip_intersect(tb_clip, (struct ca_clip){x + 68 * smul, tb_y, x + w - 8 * smul, y});
        sl_clip_rect_t sl_tclip = {tclip.x0, tclip.y0, tclip.x1, tclip.y1};
        uint8_t tr, tg, tb_c, ta;
        if (dark_mode) {
            if (win->focused) {
                tr = 0xF5;
                tg = 0xF2;
                tb_c = 0xEC;
                ta = 248;
            } else {
                tr = 0xB8;
                tg = 0xB2;
                tb_c = 0xA6;
                ta = 196;
            }
        } else {
            if (win->focused) {
                tr = 0x1C;
                tg = 0x19;
                tb_c = 0x17;
                ta = 245;
            } else {
                tr = 0x57;
                tg = 0x53;
                tb_c = 0x4E;
                ta = 196;
            }
        }
        sl_chrome_draw_text_bgra(base, stride, sl_tclip, title,
                                 win->focused ? SL_TEXT_STYLE_TITLEBAR_FOCUSED
                                              : SL_TEXT_STYLE_TITLEBAR_UNFOCUSED,
                                 title_left, tb_y, title_right - title_left, tb_h,
                                 SL_TEXT_ALIGN_CENTER, tr, tg, tb_c, ta, g_disp.backing_scale);
    }

    /* Subtle live-resize highlight border when actively resizing (Eden Teal) */
    if (win->resizing) {
        fill_solid_bgra(base, stride, full, x + r, tb_y, w - 2 * r, 2 * smul, 15, 118, 110, 255);
        fill_solid_bgra(base, stride, full, x + r, y + h - smul, w - 2 * r, 2 * smul, 15, 118, 110,
                        255);
    }
}

static void vk_render_window_titlebar_cb(uint8_t *dst_bgra, uint32_t dst_stride,
                                         const ca_window_snapshot_t *win, int dark_mode,
                                         const ca_desktop_snapshot_t *desk, float backing_scale) {
    if (dst_bgra == NULL || win == NULL || win->w <= 0)
        return;
    int tb_h = ca_scaled_titlebar_h(backing_scale);
    ca_window_snapshot_t local_win = *win;
    local_win.x = 0;
    local_win.y = tb_h;
    struct ca_clip tb_full = {0, 0, local_win.w, tb_h};
    const struct ca_chrome_lut *lut = get_chrome_lut(backing_scale);
    draw_window_chrome_bgra(dst_bgra, dst_stride, tb_full, &local_win, dark_mode, desk, lut);
}

static void draw_menubar_bgra(uint8_t *base, uint32_t w, uint32_t h, uint32_t stride,
                              struct ca_clip clip, const ca_desktop_snapshot_t *desk,
                              int skip_backdrop) {
    int smul = (g_disp.backing_scale >= 1.5f) ? 2 : 1;
    int mb_h = ca_scaled_menubar_h(g_disp.backing_scale);
    int shadow_h = ca_scaled_menubar_shadow_h(g_disp.backing_scale);
    if ((int)h < mb_h)
        mb_h = (int)h;
    int dark = (desk != NULL && desk->dark_mode);
    const sl_harmony_theme_data_t *td = sl_backdrop_get_theme_data();
    int mb_is_classic = (td != NULL && td->menu_bar_classic);
    int mb_is_hc = (td != NULL && td->high_contrast);
    int mb_blur_on = sl_backdrop_blur_is_enabled();
    /* Golden Gate default: transparent top bar (no slab, no floating shadow)
     * unless Classic, High Contrast / Reduce Transparency, or Frosted/Tinted
     * Glass backdrop blur is enabled. Companion underbelly tracked in #573. */
    int mb_has_surface = (mb_is_classic || mb_is_hc || mb_blur_on);
    if (mb_has_surface && shadow_h > 0 && td != NULL) {
        sl_menubar_draw_shadow_bgra(base, stride, clip.x0, clip.y0, clip.x1, clip.y1, (int)w,
                                    (int)h, mb_h, shadow_h, td, dark);
    }
    struct ca_clip bar = clip_intersect(clip, (struct ca_clip){0, 0, (int)w, mb_h});
    if (bar.x0 >= bar.x1 || bar.y0 >= bar.y1)
        return;

    if (!skip_backdrop) {
        if (mb_is_classic) {
            sl_menubar_draw_classic_bgra(base, stride, bar.x0, bar.y0, bar.x1, bar.y1, (int)w, mb_h,
                                         td, dark);
        } else if (mb_is_hc && td != NULL) {
            int app = 2 + (dark ? 1 : 0);
            const uint8_t *top = td->menu_bar_top[app];
            fill_solid_bgra(base, stride, bar, 0, 0, (int)w, mb_h, top[0], top[1], top[2], 255);
            if (mb_h >= 1 && bar.y0 <= mb_h - 1) {
                const uint8_t *sep = td->menu_bar_separator[app];
                if (sep[3] > 0)
                    fill_solid_bgra(base, stride, bar, 0, mb_h - 1, (int)w, 1, sep[0], sep[1],
                                    sep[2], sep[3]);
            }
        } else if (mb_blur_on) {
            apply_backdrop_fast_or_blur_bgra(base, w, h, stride, bar, 0xFFFF0001u, 0, 0, (int32_t)w,
                                             mb_h, SL_BACKDROP_MATERIAL_MENUBAR, dark, 0.0f, 0.0f,
                                             -1.0f, 1.0f, g_disp.backing_scale);
            if (td != NULL && mb_h >= 1 && bar.y0 <= mb_h - 1) {
                int app = dark ? 1 : 0;
                const uint8_t *sep = td->menu_bar_separator[app];
                if (sep[3] > 0)
                    fill_solid_bgra(base, stride, bar, 0, mb_h - 1, (int)w, 1, sep[0], sep[1],
                                    sep[2], sep[3]);
            }
        }
    }

    /* When SystemUIServer owns the menu bar (has_status_bar == 1), it draws both
     * the left app/menu titles (with active capsule pills) and the right status strip
     * over this frosted-glass backdrop. Draw fallback left-bar & clock only when
     * SystemUIServer is not attached. */
    if (desk == NULL || !desk->has_status_bar) {
        /* Small geometric EdenOS diamond accent mark (Eden Teal + Terracotta) */
        int ecx = 27 * smul, ecy = mb_h / 2;
        int rad = 5 * smul;
        for (int dy = -rad; dy <= rad; dy++) {
            int span = rad - (dy < 0 ? -dy : dy);
            for (int dx = -span; dx <= span; dx++) {
                if (dy <= 0)
                    put_pixel_bgra(base, stride, bar, ecx + dx, ecy + dy, 31, 122, 99, 255);
                else
                    put_pixel_bgra(base, stride, bar, ecx + dx, ecy + dy, 184, 74, 57, 255);
            }
        }

        int right_limit = (int)w - 64 * smul;
        if (right_limit < 120 * smul)
            right_limit = (int)w;
        struct ca_clip menu_clip =
            clip_intersect(bar, (struct ca_clip){44 * smul, 0, right_limit, mb_h});
        sl_clip_rect_t sl_menu_clip = {menu_clip.x0, menu_clip.y0, menu_clip.x1, menu_clip.y1};

        /* Active-application left-side menu bar: SemiBold App Name + Medium App Menus */
        const char *app_name = "EdenOS";
        if (desk != NULL && desk->active_app[0] != '\0')
            app_name = desk->active_app;
        else if (desk != NULL && desk->active_title[0] != '\0')
            app_name = desk->active_title;
        int cur_x = 44 * smul;
        int eff_dark = (!mb_is_classic && !mb_is_hc) ? 1 : dark;
        uint8_t tr = eff_dark ? 244 : 18, tg = eff_dark ? 246 : 24, tb = eff_dark ? 252 : 34;
        uint8_t mr = eff_dark ? 214 : 38, mg = eff_dark ? 220 : 46, mb_ = eff_dark ? 232 : 58;
        int app_w = sl_chrome_draw_text_bgra(
            base, stride, sl_menu_clip, app_name, SL_TEXT_STYLE_MENUBAR_BOLD, cur_x, 0,
            right_limit - cur_x, mb_h, SL_TEXT_ALIGN_LEFT, tr, tg, tb, 244, g_disp.backing_scale);
        cur_x += (app_w > 0 ? app_w : (int)strlen(app_name) * 7 * smul) + 16 * smul;

        const char *menus = (desk != NULL && desk->active_menu[0] != '\0') ? desk->active_menu : "";
        if (menus[0] != '\0' && cur_x < right_limit - 20 * smul) {
            (void)sl_chrome_draw_text_bgra(base, stride, sl_menu_clip, menus,
                                           SL_TEXT_STYLE_MENUBAR_REGULAR, cur_x, 0,
                                           right_limit - cur_x, mb_h, SL_TEXT_ALIGN_LEFT, mr, mg,
                                           mb_, 232, g_disp.backing_scale);
        }

        /* Right-aligned live HH:MM fallback clock */
        char clock_buf[16];
        time_t now = time(NULL);
        struct tm tm_now;
        if (localtime_r(&now, &tm_now) != NULL) {
            snprintf(clock_buf, sizeof(clock_buf), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
            g_disp.last_clock_hour = tm_now.tm_hour;
            g_disp.last_clock_min = tm_now.tm_min;
            g_disp.clock_drawn = 1;
        } else {
            snprintf(clock_buf, sizeof(clock_buf), "00:00");
        }
        if ((int)w > 160 * smul) {
            sl_clip_rect_t sl_bar = {bar.x0, bar.y0, bar.x1, bar.y1};
            (void)sl_chrome_draw_text_bgra(base, stride, sl_bar, clock_buf,
                                           SL_TEXT_STYLE_MENUBAR_BOLD, 120 * smul, 0,
                                           (int)w - 134 * smul, mb_h, SL_TEXT_ALIGN_RIGHT, tr, tg,
                                           tb, 242, g_disp.backing_scale);
        }
    }
}

static void draw_app_switcher_bgra(uint8_t *base, uint32_t w, uint32_t h, uint32_t stride,
                                   struct ca_clip clip, const ca_desktop_snapshot_t *desk,
                                   const struct ca_chrome_lut *lut) {
    (void)lut;
    sl_clip_rect_t hud_clip = {clip.x0, clip.y0, clip.x1, clip.y1};
    sl_chrome_draw_app_switcher_bgra(base, w, h, stride, hud_clip, desk, g_disp.backing_scale);
}

static void draw_drag_overlay_bgra(uint8_t *base, uint32_t stride, struct ca_clip dirty,
                                   const ca_desktop_snapshot_t *desk) {
    if (desk == NULL || !desk->drag_overlay_active)
        return;
    int x = desk->drag_overlay_x;
    int y = desk->drag_overlay_y;
    int w = desk->drag_overlay_w > 0 ? desk->drag_overlay_w : 48;
    int h = desk->drag_overlay_h > 0 ? desk->drag_overlay_h : 48;
    struct ca_clip ob = {x, y, x + w, y + h};
    struct ca_clip clip = clip_intersect(dirty, ob);
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1)
        return;

    if (desk->drag_overlay_surface != NULL) {
        blit_iosurface_ref_bgra(base, stride, clip, x, y, w, h, desk->drag_overlay_surface, 0.78f);
    } else {
        /* Translucent Harmony drag badge fallback when no IOSurface is attached */
        fill_solid_bgra(base, stride, clip, x, y, w, h, 240, 244, 248, 196);
        fill_solid_bgra(base, stride, clip, x, y, w, 1, 130, 150, 175, 220);
        fill_solid_bgra(base, stride, clip, x, y + h - 1, w, 1, 130, 150, 175, 220);
        fill_solid_bgra(base, stride, clip, x, y, 1, h, 130, 150, 175, 220);
        fill_solid_bgra(base, stride, clip, x + w - 1, y, 1, h, 130, 150, 175, 220);
    }

    /* Optional green copy '+' badge in top-right corner when NSDragOperationCopy (1) */
    if ((desk->drag_overlay_op & 1u) != 0u && w >= 18 && h >= 18) {
        int bx = x + w - 16;
        int by = y + 2;
        fill_solid_bgra(base, stride, clip, bx, by, 14, 14, 46, 176, 86, 235);
        fill_solid_bgra(base, stride, clip, bx + 6, by + 3, 2, 8, 255, 255, 255, 255);
        fill_solid_bgra(base, stride, clip, bx + 3, by + 6, 8, 2, 255, 255, 255, 255);
    }
}

static void draw_minimize_anim_bgra(uint8_t *base, uint32_t stride, struct ca_clip clip,
                                    const ca_desktop_snapshot_t *desk) {
    if (desk == NULL || !desk->min_anim_active)
        return;
    float t = desk->min_progress;
    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    /* Cubic smoothstep ease-in-out */
    float ease = t * t * (3.0f - 2.0f * t);
    int x = (int)((float)desk->min_src_x + ease * (float)(desk->min_dst_x - desk->min_src_x));
    int y = (int)((float)desk->min_src_y + ease * (float)(desk->min_dst_y - desk->min_src_y));
    int w = (int)((float)desk->min_src_w + ease * (float)(desk->min_dst_w - desk->min_src_w));
    int h = (int)((float)desk->min_src_h + ease * (float)(desk->min_dst_h - desk->min_src_h));
    if (w < 8)
        w = 8;
    if (h < 8)
        h = 8;
    float alpha_f = desk->min_anim_reverse ? (0.35f + 0.60f * ease) : (0.95f - 0.60f * ease);
    uint8_t a = (uint8_t)(255.0f * alpha_f);

    int blitted = 0;
    if (desk->min_anim_surface != NULL &&
        IOSurfaceLock(desk->min_anim_surface, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
        const uint8_t *sbase = (const uint8_t *)IOSurfaceGetBaseAddress(desk->min_anim_surface);
        size_t sbpr = IOSurfaceGetBytesPerRow(desk->min_anim_surface);
        size_t sw = IOSurfaceGetWidth(desk->min_anim_surface);
        size_t sh = IOSurfaceGetHeight(desk->min_anim_surface);
        if (sbase != NULL && sw > 0 && sh > 0) {
            int x0 = (x > clip.x0) ? x : clip.x0;
            int y0 = (y > clip.y0) ? y : clip.y0;
            int x1 = (x + w < clip.x1) ? (x + w) : clip.x1;
            int y1 = (y + h < clip.y1) ? (y + h) : clip.y1;
            uint32_t inv_a = 255u - (uint32_t)a;
            for (int py = y0; py < y1; py++) {
                size_t sy = (size_t)((int64_t)(py - y) * (int64_t)sh / (int64_t)h);
                if (sy >= sh)
                    sy = sh - 1;
                const uint8_t *srow = sbase + sy * sbpr;
                uint8_t *drow = base + (size_t)py * (size_t)stride;
                for (int px = x0; px < x1; px++) {
                    size_t sx = (size_t)((int64_t)(px - x) * (int64_t)sw / (int64_t)w);
                    if (sx >= sw)
                        sx = sw - 1;
                    const uint8_t *sp = srow + sx * 4;
                    uint8_t *dp = drow + (size_t)px * 4;
                    dp[0] = (uint8_t)(((uint32_t)sp[0] * a + (uint32_t)dp[0] * inv_a) / 255u);
                    dp[1] = (uint8_t)(((uint32_t)sp[1] * a + (uint32_t)dp[1] * inv_a) / 255u);
                    dp[2] = (uint8_t)(((uint32_t)sp[2] * a + (uint32_t)dp[2] * inv_a) / 255u);
                    dp[3] = 0xFF;
                }
            }
            blitted = 1;
        }
        IOSurfaceUnlock(desk->min_anim_surface, kIOSurfaceLockReadOnly, NULL);
    }
    if (!blitted) {
        fill_solid_bgra(base, stride, clip, x, y, w, h, 210, 224, 246, a);
    }
    fill_solid_bgra(base, stride, clip, x, y, w, 2, 110, 170, 255, 220);
    fill_solid_bgra(base, stride, clip, x, y + h - 2, w, 2, 110, 170, 255, 220);
    fill_solid_bgra(base, stride, clip, x, y, 2, h, 110, 170, 255, 220);
    fill_solid_bgra(base, stride, clip, x + w - 2, y, 2, h, 110, 170, 255, 220);
}

/* ---- 7 Built-in macOS cursor shapes ---- */
static const char *kCursorArrow[20] = {
    "#.............", "##............", "#@#...........", "#@@#..........", "#@@@#.........",
    "#@@@@#........", "#@@@@@#.......", "#@@@@@@#......", "#@@@@@@@#.....", "#@@@@@@@@#....",
    "#@@@@@@@@@#...", "#@@@@@#####...", "#@@#@@#.......", "#@##@@#.......", "##..#@@#......",
    "....#@@#......", ".....#@@#.....", ".....#@@#.....", "......##......", "..............",
};

static const char *kCursorIBeam[18] = {
    "###.###", "#@###@#", "..#@#..", "..#@#..", "..#@#..", "..#@#..",
    "..#@#..", "..#@#..", "..#@#..", "..#@#..", "..#@#..", "..#@#..",
    "..#@#..", "..#@#..", "..#@#..", "..#@#..", "#@###@#", "###.###",
};

static const char *kCursorHand[18] = {
    "....##........", "...#@@#.......", "...#@@#.......", "...#@@#.......", "...#@@###.....",
    "...#@@#@@##...", ".###@@#@@#@##.", "#@@#@@@@@@@#@#", "#@@@@@@@@@@@@#", ".#@@@@@@@@@@@#",
    ".#@@@@@@@@@@@#", "..#@@@@@@@@@@#", "..#@@@@@@@@@#.", "...#@@@@@@@@#.", "...#@@@@@@@#..",
    "....#@@@@@@#..", "....########..", "..............",
};

static const char *kCursorResizeEW[11] = {
    "....#.....#....", "...##.....##...", "..#@#.....#@#..", ".#@@#######@@#.",
    "#@@@@@@@@@@@@@#", "#@@@@@@@@@@@@@#", ".#@@#######@@#.", "..#@#.....#@#..",
    "...##.....##...", "....#.....#....", "...............",
};

static const char *kCursorResizeNS[15] = {
    "....#....", "...#@#...", "..#@@@#..", ".#@@@@@#.", "###@@@###",
    "..#@@@#..", "..#@@@#..", "..#@@@#..", "..#@@@#..", "..#@@@#..",
    "###@@@###", ".#@@@@@#.", "..#@@@#..", "...#@#...", "....#....",
};

static const char *kCursorResizeNWSE[13] = {
    "######.......", "#@@@@#.......", "#@@@#........", "#@@#@#.......", "#@##@@#......",
    "##..#@@#.....", ".....#@@#..##", "......#@@##@#", ".......#@#@@#", "........#@@@#",
    ".......#@@@@#", ".......######", ".............",
};

static const char *kCursorResizeNESW[13] = {
    ".......######", ".......#@@@@#", "........#@@@#", ".......#@#@@#", "......#@@##@#",
    ".....#@@#..##", "##..#@@#.....", "#@##@@#......", "#@@#@#.......", "#@@@#........",
    "#@@@@#.......", "######.......", ".............",
};

static void draw_cursor_ascii_bgra(uint8_t *base, uint32_t stride, struct ca_clip full, int ox,
                                   int oy, const char *const *rows, int w, int h) {
    for (int y = 0; y < h; y++) {
        const char *row = rows[y];
        for (int x = 0; x < w && row[x] != '\0'; x++) {
            if (row[x] != '.')
                put_pixel_bgra(base, stride, full, ox + x + 1, oy + y + 2, 0, 0, 0, 104);
        }
    }
    for (int y = 0; y < h; y++) {
        const char *row = rows[y];
        for (int x = 0; x < w && row[x] != '\0'; x++) {
            if (row[x] == '#')
                put_pixel_bgra(base, stride, full, ox + x, oy + y, 16, 20, 28, 255);
            else if (row[x] == '@')
                put_pixel_bgra(base, stride, full, ox + x, oy + y, 255, 255, 255, 255);
        }
    }
}

static void draw_cursor_bgra(uint8_t *base, uint32_t stride, struct ca_clip full, int cx, int cy,
                             const ca_desktop_snapshot_t *desk) {
    int w = desk->cursor_w, h = desk->cursor_h;
    int ox = cx - desk->cursor_hx, oy = cy - desk->cursor_hy;
    int x, y;
    if (w > 0 && h > 0 && w <= CA_CURSOR_MAX && h <= CA_CURSOR_MAX) {
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++) {
                const uint8_t *p = desk->cursor_bitmap + ((size_t)y * w + x) * 4;
                if (p[3] != 0)
                    put_pixel_bgra(base, stride, full, ox + x + 1, oy + y + 2, 0, 0, 0,
                                   (uint32_t)p[3] / 2);
            }
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++) {
                const uint8_t *p = desk->cursor_bitmap + ((size_t)y * w + x) * 4;
                if (p[3] != 0)
                    put_pixel_bgra(base, stride, full, ox + x, oy + y, p[0], p[1], p[2], p[3]);
            }
        return;
    }
    /* Software fallback (hw_cursor=off): blit cached crisp 1x/2x Harmony cursor */
    static uint32_t sw_buf[64 * 64];
    static uint32_t sw_shape = 0xFFFFFFFFu;
    static int sw_scale = 0;
    static int32_t sw_hx = 0, sw_hy = 0;
    int sc = (g_disp.backing_scale >= 1.5f) ? 2 : 1;
    if (sw_shape != desk->cursor_shape || sw_scale != sc) {
        harmony_render_cursor_shape_bgra(desk->cursor_shape, sc, sw_buf, &sw_hx, &sw_hy);
        sw_shape = desk->cursor_shape;
        sw_scale = sc;
    }
    int dim = (sc == 2) ? 64 : 32;
    int dx0 = cx - sw_hx;
    int dy0 = cy - sw_hy;
    for (y = 0; y < dim; y++) {
        for (x = 0; x < dim; x++) {
            uint32_t p = sw_buf[(size_t)y * 64u + (size_t)x];
            uint8_t pa = (uint8_t)((p >> 24) & 0xffu);
            if (pa != 0) {
                put_pixel_bgra(base, stride, full, dx0 + x, dy0 + y, (uint8_t)((p >> 16) & 0xffu),
                               (uint8_t)((p >> 8) & 0xffu), (uint8_t)(p & 0xffu), pa);
            }
        }
    }
}

int ca_render_server_check_clock_dirty(void) {
    time_t now = time(NULL);
    struct tm tm_now;
    if (localtime_r(&now, &tm_now) == NULL)
        return 0;

    int changed = 0;
    uint32_t dw = 0;
    int32_t mb_h = CA_MENUBAR_HEIGHT;
    int32_t smul = 1;
    pthread_mutex_lock(&g_ca_lock);
    if (g_disp.available) {
        dw = g_disp.width;
        mb_h = ca_scaled_menubar_h(g_disp.backing_scale);
        smul = (g_disp.backing_scale >= 1.5f) ? 2 : 1;
        if (!g_disp.clock_drawn || g_disp.last_clock_hour != tm_now.tm_hour ||
            g_disp.last_clock_min != tm_now.tm_min) {
            changed = 1;
        }
    }
    pthread_mutex_unlock(&g_ca_lock);

    if (changed && dw > 0) {
        int32_t cw = 80 * smul;
        int32_t x0 = ((int32_t)dw > cw) ? ((int32_t)dw - cw) : 0;
        ca_damage_mark_rect(x0, 0, (int32_t)dw, mb_h);
    }
    return changed;
}

uint32_t ca_render_server_reap_dead_contexts(void) {
    uint32_t reaped = 0;
    ca_dirty_rect_t dmg_rects[CA_MAX_DIRTY_RECTS] = {{0}};
    int dmg_count = 0;
    pthread_mutex_lock(&g_ca_lock);
    for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
        if (!g_contexts[i].used || g_contexts[i].client_pid <= 1)
            continue;
        if (kill((pid_t)g_contexts[i].client_pid, 0) < 0 && errno == ESRCH) {
            if (g_contexts[i].node_count > 0 && g_contexts[i].nodes != NULL) {
                ca_ctx_destroy_damage(g_contexts[i].nodes, g_contexts[i].node_surf_meta,
                                      g_contexts[i].node_count, (int32_t)g_disp.width,
                                      (int32_t)g_disp.height, dmg_rects, &dmg_count,
                                      CA_MAX_DIRTY_RECTS, CA_DIRTY_MERGE_PAD);
            }
            ca_context_clear_nodes_locked(&g_contexts[i]);
            g_contexts[i].used = 0;
            reaped++;
        }
    }
    pthread_mutex_unlock(&g_ca_lock);
    for (int i = 0; i < dmg_count; i++) {
        ca_damage_mark_rect(dmg_rects[i].x0, dmg_rects[i].y0, dmg_rects[i].x1, dmg_rects[i].y1);
    }
    return reaped;
}

static uint64_t compute_p99_us_locked(void) {
    return ca_perf_counters_compute_p99_us(&g_disp.perf);
}

static void ca_perf_emit_line_locked(void) {
    const ca_perf_counters_t *p = &g_disp.perf;
    if (p->frames == 0ULL)
        return;
    uint64_t avg_us = ca_perf_counters_avg_us(p);
    uint64_t p99_us = ca_perf_counters_compute_p99_us(p);
    uint64_t lock_avg_us = ca_perf_stage_avg_us(p->lock_wait_total_us, p->frames);
    uint64_t comp_avg_us = ca_perf_stage_avg_us(p->comp_total_us, p->frames);
    uint64_t fb_avg_us = ca_perf_stage_avg_us(p->fb_present_total_us, p->frames);
    uint64_t cavg_us = p->cursor_frames ? (p->cursor_total_us / p->cursor_frames) : 0ULL;
    size_t blur_bytes =
        sl_vk_comp_is_active() ? sl_vk_comp_blur_buffer_bytes() : sl_backdrop_blur_buffer_bytes();
    if (p->scenario_active && p->scenario[0] != '\0') {
        fprintf(stderr,
                "NEON-CA perf frames=%llu avg_us=%llu p99_us=%llu max_us=%llu "
                "lock_avg_us=%llu comp_avg_us=%llu fb_avg_us=%llu "
                "lock_max_us=%llu comp_max_us=%llu fb_max_us=%llu "
                "rects=%u max_rects=%u full=%llu cursor_avg_us=%llu last_dirty=%dx%d "
                "backend=%s hw_cursor_moves=%llu blur_buf_bytes=%zu scenario=%s\n",
                (unsigned long long)p->frames, (unsigned long long)avg_us,
                (unsigned long long)p99_us, (unsigned long long)p->max_us,
                (unsigned long long)lock_avg_us, (unsigned long long)comp_avg_us,
                (unsigned long long)fb_avg_us, (unsigned long long)p->lock_wait_max_us,
                (unsigned long long)p->comp_max_us, (unsigned long long)p->fb_present_max_us,
                p->last_dirty_rects, p->max_dirty_rects, (unsigned long long)p->full_flushes,
                (unsigned long long)cavg_us, p->last_dirty_w, p->last_dirty_h,
                sl_vk_comp_backend_name(), (unsigned long long)g_disp.hw_cursor_moves, blur_bytes,
                p->scenario);
        fflush(stderr);
    } else {
        fprintf(stderr,
                "NEON-CA perf frames=%llu avg_us=%llu p99_us=%llu max_us=%llu "
                "lock_avg_us=%llu comp_avg_us=%llu fb_avg_us=%llu "
                "lock_max_us=%llu comp_max_us=%llu fb_max_us=%llu "
                "rects=%u max_rects=%u full=%llu cursor_avg_us=%llu last_dirty=%dx%d "
                "backend=%s hw_cursor_moves=%llu blur_buf_bytes=%zu\n",
                (unsigned long long)p->frames, (unsigned long long)avg_us,
                (unsigned long long)p99_us, (unsigned long long)p->max_us,
                (unsigned long long)lock_avg_us, (unsigned long long)comp_avg_us,
                (unsigned long long)fb_avg_us, (unsigned long long)p->lock_wait_max_us,
                (unsigned long long)p->comp_max_us, (unsigned long long)p->fb_present_max_us,
                p->last_dirty_rects, p->max_dirty_rects, (unsigned long long)p->full_flushes,
                (unsigned long long)cavg_us, p->last_dirty_w, p->last_dirty_h,
                sl_vk_comp_backend_name(), (unsigned long long)g_disp.hw_cursor_moves, blur_bytes);
    }
}

void ca_perf_reset_scenario(const char *scenario) {
    char name[CA_PERF_SCENARIO_MAX];
    ca_perf_sanitize_scenario(scenario, name, sizeof(name));
    pthread_mutex_lock(&g_ca_lock);
    if (g_disp.perf.scenario_active && g_disp.perf.frames > 0ULL) {
        ca_perf_emit_line_locked();
    }
    if (strcmp(name, "end") == 0 || strcmp(name, "flush") == 0) {
        g_disp.perf.scenario_active = 0;
        g_disp.perf.scenario[0] = '\0';
        ca_publish_stats_snapshot_locked();
        fprintf(stderr, "NEON-CA perf-reset scenario=%s\n", name);
        fflush(stderr);
        pthread_mutex_unlock(&g_ca_lock);
        return;
    }
    ca_perf_counters_reset(&g_disp.perf, name);
    ca_publish_stats_snapshot_locked();
    fprintf(stderr, "NEON-CA perf-reset scenario=%s\n", g_disp.perf.scenario);
    fflush(stderr);
    pthread_mutex_unlock(&g_ca_lock);
}

static void ca_perf_handle_reset_trigger(void) {
    static struct timespec s_last_poll = {0, 0};
    int triggered = (g_perf_reset_pending != 0);
    if (!triggered) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (ca_timespec_diff_us(s_last_poll, now) < 50000ULL)
            return;
        s_last_poll = now;
        if (access(EDEN_PERF_RESET_TRIGGER_PATH, F_OK) != 0)
            return;
    }
    g_perf_reset_pending = 0;
    char buf[CA_PERF_SCENARIO_MAX];
    buf[0] = '\0';
    int fd = open(EDEN_PERF_RESET_TRIGGER_PATH, O_RDONLY);
    if (fd >= 0) {
        ssize_t n = read(fd, buf, sizeof(buf) - 1u);
        close(fd);
        (void)unlink(EDEN_PERF_RESET_TRIGGER_PATH);
        if (n > 0)
            buf[n] = '\0';
    } else if (!triggered) {
        return;
    }
    ca_perf_reset_scenario(buf[0] != '\0' ? buf : "unnamed");
}

void ca_render_server_record_teardown_us(uint64_t us) {
    pthread_mutex_lock(&g_ca_lock);
    g_disp.perf_last_teardown_us = us;
    g_disp.perf_dead_cleanups++;
    ca_publish_stats_snapshot_locked();
    pthread_mutex_unlock(&g_ca_lock);
}

void ca_render_server_get_comp_stats(ca_msg_comp_stats_rep_t *out) {
    if (out == NULL)
        return;
    pthread_mutex_lock(&g_stats_lock);
    *out = g_stats_snap;
    if (out->backing_scale < 1.0f)
        out->backing_scale = 1.0f;
    pthread_mutex_unlock(&g_stats_lock);

    ca_choreography_stats_t cs;
    sls_get_choreography_stats(&cs);
    ca_desktop_snapshot_t desk;
    sls_get_desktop_snapshot(&desk);
    out->dark_mode = (uint32_t)(desk.dark_mode ? 1 : 0);
    if (desk.min_anim_surface != NULL)
        CFRelease(desk.min_anim_surface);
    if (desk.drag_overlay_surface != NULL)
        CFRelease(desk.drag_overlay_surface);
    out->anim_active = cs.anim_active;
    out->shield_active = (cs.shield_active || (desk.login_mode && !desk.session_ready)) ? 1u : 0u;
    out->shield_blocked_events = cs.shield_blocked_events;
    out->session_resets = cs.session_resets;

    ca_server_stats_t ss;
    sls_get_server_stats(&ss);
    out->active_windows = ss.active_windows;
    out->active_surfaces = ss.active_surfaces;
}

static void composite_window_in_clip_locked(uint8_t *base, size_t bpr, struct ca_clip dirty,
                                            const ca_window_snapshot_t *win,
                                            const ca_desktop_snapshot_t *desk,
                                            const struct ca_chrome_lut *lut) {
    if (win->menubar_extra)
        return;
    int has_backdrop = (win->backdrop_material > SL_BACKDROP_MATERIAL_NONE &&
                        win->backdrop_material <= SL_BACKDROP_MATERIAL_MAX);
    sl_shadow_params_t sh_params;
    int has_shadow = sl_shadow_resolve_window(win->focused, win->titled, win->opaque, has_backdrop,
                                              win->shadow_custom, win->shadow_std_dev,
                                              win->shadow_density, win->shadow_offset_x,
                                              win->shadow_offset_y, win->shadow_flags, &sh_params);
    int32_t tb_h = ca_scaled_titlebar_h(g_disp.backing_scale);
    int32_t fx = win->x;
    int32_t fy = win->titled ? (win->y - tb_h) : win->y;
    int32_t fw = win->w;
    int32_t fh = win->titled ? (win->h + tb_h) : win->h;
    ca_dirty_rect_t wb;
    ca_window_visual_bounds_shadow(win->x, win->y, win->w, win->h, win->titled,
                                   has_shadow ? &sh_params : NULL, &wb);
    struct ca_clip wclip = clip_intersect(dirty, (struct ca_clip){wb.x0, wb.y0, wb.x1, wb.y1});
    if (wclip.x0 >= wclip.x1 || wclip.y0 >= wclip.y1)
        return;

    sl_clip_rect_t sl_dirty = {dirty.x0, dirty.y0, dirty.x1, dirty.y1};
    float cr = sl_backdrop_resolve_corner_radius(
        win->backdrop_material, win->backdrop_corner_radius, win->titled, g_disp.backing_scale);
    cr = ca_resolve_window_corner_radius_px(
        cr, win->backdrop_corner_radius, win->titled, win->opaque, win->backdrop_material,
        win->menubar_extra, win->level, win->w, win->h, g_disp.width, g_disp.height,
        sl_backdrop_get_theme_data()->window_corner_radius_pt, g_disp.backing_scale);
    int alpha_shape = sl_shadow_uses_alpha_shape(win->titled, win->opaque, has_backdrop,
                                                 win->backdrop_corner_radius, cr);
    int eff_dark = (win->backdrop_appearance == SL_BACKDROP_APPEARANCE_LIGHT)  ? 0
                   : (win->backdrop_appearance == SL_BACKDROP_APPEARANCE_DARK) ? 1
                                                                               : desk->dark_mode;

    /* A. Real separable backdrop blur + vibrancy + Light/Dark glass tint
     *    (applied BEFORE this window's own drop shadow so the padded blur
     *    ROI samples clean unshadowed background with zero self-shadow bleed).
     *    Keep real blur during interactive drags/resizes too: the cached
     *    output path makes unchanged backdrops cheap without swapping in a
     *    flat tint that pops the glass surface mid-gesture (#149). */
    if (has_backdrop) {
        apply_backdrop_fast_or_blur_bgra(base, g_disp.width, g_disp.height, (uint32_t)bpr, dirty,
                                         win->wid, fx, fy, fw, fh, win->backdrop_material, eff_dark,
                                         win->backdrop_blur_radius, cr, win->backdrop_tint_opacity,
                                         win->alpha, g_disp.backing_scale);
    }

    /* B. Window titlebar chrome (for titled windows) */
    if (win->titled)
        draw_window_chrome_bgra(base, (uint32_t)bpr, dirty, win, eff_dark, desk, lut);

    /* D. Window backing IOSurface with smooth AA SDF rounded corner clipping.
     * For Alacritty (whose AppKit NSThemeFrame draws an HM_CSD_TITLEBAR_HEIGHT_PT
     * client titlebar inside its IOSurface), crop that top strip so only the
     * single crisp server-side Harmony titlebar is shown without stretching or
     * double chrome. */
    struct ca_clip wr = {win->x, win->y, win->x + win->w, win->y + win->h};
    struct ca_clip clip = clip_intersect(dirty, wr);
    if (clip.x0 < clip.x1 && clip.y0 < clip.y1) {
        int32_t crop_top = 0;
        int32_t crop_bot = 0;
        int32_t surf_w = win->w;
        int32_t surf_h = win->h;
        if (win->surface != NULL) {
            surf_w = (int32_t)IOSurfaceGetWidth(win->surface);
            surf_h = (int32_t)IOSurfaceGetHeight(win->surface);
        }
        ca_alacritty_surface_crop(win->titled, surf_h, win->title, g_disp.backing_scale, &crop_top,
                                  &crop_bot);
        /* While a live resize is in flight the WM has already applied the new
         * frame, but the client may still be presenting a previous or late
         * backing surface. Lay it out at the surface-to-window scale captured
         * at resize start (1:1 for 2x, 2x for a 1x app on a 2x screen), anchored
         * to the fixed edge; every other mismatch keeps normal scaling. */
        int32_t blit_x = win->x, blit_y = win->y, blit_w = win->w, blit_h = win->h;
        if (win->surface != NULL && crop_top == 0 && crop_bot == 0 &&
            ca_use_resize_blit_scaled(win->resize_blit, win->w, win->h, surf_w, surf_h)) {
            ca_resize_blit_rect(win->x, win->y, win->w, win->h, surf_w, surf_h, win->resize_part,
                                win->resize_scale_num_w, win->resize_scale_den_w,
                                win->resize_scale_num_h, win->resize_scale_den_h, &blit_x, &blit_y,
                                &blit_w, &blit_h);
            struct ca_clip br = {blit_x, blit_y, blit_x + blit_w, blit_y + blit_h};
            clip = clip_intersect(clip, br);
        }
        if (clip.x0 < clip.x1 && clip.y0 < clip.y1) {
            int force_opaque = ca_window_should_force_opaque(win->opaque, has_backdrop);
            if (cr > 0.5f || crop_top > 0 || crop_bot > 0) {
                if (force_opaque) {
                    blit_iosurface_rounded_cropped_opaque_bgra(
                        base, (uint32_t)bpr, clip, blit_x, blit_y, blit_w, blit_h, win->surface,
                        win->alpha, cr, win->titled ? 0 : 1, 1, crop_top, crop_bot);
                } else {
                    blit_iosurface_rounded_cropped_premul_bgra(
                        base, (uint32_t)bpr, clip, blit_x, blit_y, blit_w, blit_h, win->surface,
                        win->alpha, cr, win->titled ? 0 : 1, 1, crop_top, crop_bot);
                }
            } else {
                blit_iosurface_ref_ex_bgra(base, (uint32_t)bpr, clip, blit_x, blit_y, blit_w,
                                           blit_h, win->surface, win->alpha, force_opaque);
            }
        }
    }

    /* C. Reference shadow model rendered above the window: Gaussian sigma shadow
     * with vertical offset, 1px dark outer rim, 2px (at 2x) bright inner rim,
     * all scaled by window alpha. */
    if (has_shadow) {
        if (alpha_shape) {
            if (win->surface != NULL &&
                IOSurfaceLock(win->surface, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
                const uint8_t *sb = (const uint8_t *)IOSurfaceGetBaseAddress(win->surface);
                size_t sw = IOSurfaceGetWidth(win->surface);
                size_t sh = IOSurfaceGetHeight(win->surface);
                size_t sbpr = IOSurfaceGetBytesPerRow(win->surface);
                if (sb != NULL && sw > 0 && sh > 0 && sbpr >= sw * 4u) {
                    sl_draw_window_shadow_alpha_bgra(
                        base, g_disp.width, g_disp.height, (uint32_t)bpr, sl_dirty, win->x, win->y,
                        win->w, win->h, &sh_params, win->alpha, g_disp.backing_scale, sb,
                        (uint32_t)sbpr, (int32_t)sw, (int32_t)sh, win->wid);
                }
                IOSurfaceUnlock(win->surface, kIOSurfaceLockReadOnly, NULL);
            }
        } else {
            sl_draw_window_shadow_bgra(base, g_disp.width, g_disp.height, (uint32_t)bpr, sl_dirty,
                                       fx, fy, fw, fh, cr, &sh_params, win->alpha,
                                       g_disp.backing_scale);
        }
    }
}

static void composite_single_rect_locked(uint8_t *base, size_t bpr, struct ca_clip dirty,
                                         const ca_window_snapshot_t *wins, size_t nwins,
                                         const ca_desktop_snapshot_t *desk,
                                         const struct ca_chrome_lut *lut) {
    /* P1-LIVE-67: Conservative front-to-back opaque occlusion culling.
     * Find the highest-Z opaque window whose safe interior (excluding rounded
     * corner bands and 1px edges) intersects dirty, and skip wallpaper + buried
     * windows inside that occluded interior with bit-for-bit identical output. */
    ca_dirty_rect_t exposed[4];
    int nexposed = 1;
    exposed[0] = (ca_dirty_rect_t){dirty.x0, dirty.y0, dirty.x1, dirty.y1};
    size_t occ_idx = 0;
    int has_occ = 0;
    /* Opt-in backdrop blur samples a padded ROI around a blurred window.  An
     * opaque window above that blurred window must not skip drawing lower
     * layers inside its blur ROI, so cap culling at the lowest blurred window
     * whose padded ROI intersects dirty (or nwins when dirty is outside every
     * blur ROI). */
    size_t max_occ_idx = ca_occlusion_max_index_for_clip(
        (ca_dirty_rect_t){dirty.x0, dirty.y0, dirty.x1, dirty.y1}, wins, nwins,
        sl_backdrop_blur_is_enabled(), ca_scaled_titlebar_h(g_disp.backing_scale),
        g_disp.backing_scale);
    for (size_t rev = max_occ_idx; rev > 0; rev--) {
        size_t i = rev - 1;
        if (wins[i].menubar_extra || wins[i].surface == NULL)
            continue;
        int has_backdrop = (wins[i].backdrop_material > SL_BACKDROP_MATERIAL_NONE &&
                            wins[i].backdrop_material <= SL_BACKDROP_MATERIAL_MAX);
        float cr = sl_backdrop_resolve_corner_radius(wins[i].backdrop_material,
                                                     wins[i].backdrop_corner_radius, wins[i].titled,
                                                     g_disp.backing_scale);
        cr = ca_resolve_window_corner_radius_px(
            cr, wins[i].backdrop_corner_radius, wins[i].titled, wins[i].opaque,
            wins[i].backdrop_material, wins[i].menubar_extra, wins[i].level, wins[i].w, wins[i].h,
            g_disp.width, g_disp.height, sl_backdrop_get_theme_data()->window_corner_radius_pt,
            g_disp.backing_scale);
        /* Only the surface rectangle actually blitted is opaque.  During a
         * live resize with a stale client surface, the fixed-edge no-stretch
         * blit can cover just part of the server window frame; treating the
         * uncovered gap as occluded left stale window borders and software
         * pointer pixels there (#413).  Clamp occlusion to the blitted rect. */
        int32_t op_x = wins[i].x, op_y = wins[i].y, op_w = wins[i].w, op_h = wins[i].h;
        if (wins[i].surface != NULL) {
            int32_t sw = (int32_t)IOSurfaceGetWidth(wins[i].surface);
            int32_t sh = (int32_t)IOSurfaceGetHeight(wins[i].surface);
            ca_window_surface_occluder_rect(
                wins[i].x, wins[i].y, wins[i].w, wins[i].h, wins[i].titled, wins[i].title,
                g_disp.backing_scale, wins[i].resize_blit, wins[i].resize_part,
                wins[i].resize_scale_num_w, wins[i].resize_scale_den_w, wins[i].resize_scale_num_h,
                wins[i].resize_scale_den_h, sw, sh, &op_x, &op_y, &op_w, &op_h);
            if (op_w <= 0 || op_h <= 0)
                continue;
        }
        ca_dirty_rect_t safe_occ;
        if (!ca_window_safe_opaque_rect(op_x, op_y, op_w, op_h, wins[i].opaque, has_backdrop,
                                        wins[i].alpha, wins[i].menubar_extra, 1, cr,
                                        wins[i].titled ? 0 : 1, 1, &safe_occ))
            continue;
        int32_t ix0 = (dirty.x0 > safe_occ.x0) ? dirty.x0 : safe_occ.x0;
        int32_t iy0 = (dirty.y0 > safe_occ.y0) ? dirty.y0 : safe_occ.y0;
        int32_t ix1 = (dirty.x1 < safe_occ.x1) ? dirty.x1 : safe_occ.x1;
        int32_t iy1 = (dirty.y1 < safe_occ.y1) ? dirty.y1 : safe_occ.y1;
        if (ix0 < ix1 && iy0 < iy1) {
            nexposed = ca_rect_subtract(exposed[0], safe_occ, exposed);
            occ_idx = i;
            has_occ = 1;
            break;
        }
    }

    /* 1. Wallpaper strictly inside exposed (non-occluded) strips of dirty rect */
    for (int e = 0; e < nexposed; e++) {
        struct ca_clip ec = {exposed[e].x0, exposed[e].y0, exposed[e].x1, exposed[e].y1};
        draw_desktop_wallpaper_bgra(base, g_disp.width, g_disp.height, (uint32_t)bpr, ec);
    }

    /* 2. Z-ordered windows intersecting dirty rect (excluding menubar extras) */
    if (has_occ) {
        if (nexposed > 0) {
            for (size_t i = 0; i < occ_idx; i++) {
                for (int e = 0; e < nexposed; e++) {
                    struct ca_clip ec = {exposed[e].x0, exposed[e].y0, exposed[e].x1,
                                         exposed[e].y1};
                    composite_window_in_clip_locked(base, bpr, ec, &wins[i], desk, lut);
                }
            }
        }
        for (size_t i = occ_idx; i < nwins; i++) {
            composite_window_in_clip_locked(base, bpr, dirty, &wins[i], desk, lut);
        }
    } else {
        for (size_t i = 0; i < nwins; i++) {
            composite_window_in_clip_locked(base, bpr, dirty, &wins[i], desk, lut);
        }
    }

    /* 3. CARenderServer layer-tree contexts clipped to dirty rect */
    for (int i = 0; i < CA_MAX_CONTEXTS; i++) {
        if (g_contexts[i].used && g_contexts[i].node_count > 0) {
            composite_context_into_buffer_clipped(&g_contexts[i], base, (uint32_t)bpr, 0, 0, dirty);
        }
    }

    /* 4. Top menu bar (26pt -> 26px @ 1x, 52px @ 2x) */
    int shielded = (desk->shield_active || (desk->login_mode && !desk->session_ready));
    if (!shielded && dirty.y0 < ca_scaled_menubar_h(g_disp.backing_scale) +
                                    ca_scaled_menubar_shadow_h(g_disp.backing_scale)) {
        draw_menubar_bgra(base, g_disp.width, g_disp.height, (uint32_t)bpr, dirty, desk, 0);
    }

    /* 4b. SystemUIServer top-right menu bar extras composited over menu bar */
    if (!shielded) {
        for (size_t i = 0; i < nwins; i++) {
            if (!wins[i].menubar_extra)
                continue;
            struct ca_clip wr = {wins[i].x, wins[i].y, wins[i].x + wins[i].w,
                                 wins[i].y + wins[i].h};
            struct ca_clip clip = clip_intersect(dirty, wr);
            if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1)
                continue;
            blit_iosurface_ref_bgra(base, (uint32_t)bpr, clip, wins[i].x, wins[i].y, wins[i].w,
                                    wins[i].h, wins[i].surface, wins[i].alpha);
        }
    }

    /* 4c. Minimize collapse animation overlay if active */
    if (desk->min_anim_active) {
        draw_minimize_anim_bgra(base, (uint32_t)bpr, dirty, desk);
    }

    /* 4d. Cmd+Tab frosted MRU switcher HUD overlay if active */
    if (!shielded && desk->switcher_active && desk->switcher_count > 0) {
        draw_app_switcher_bgra(base, g_disp.width, g_disp.height, (uint32_t)bpr, dirty, desk, lut);
    }

    /* 4e. Cross-process drag-and-drop overlay surface (0.78 alpha) */
    if (!shielded && desk->drag_overlay_active) {
        draw_drag_overlay_bgra(base, (uint32_t)bpr, dirty, desk);
    }

    /* 5. Crisp alpha-blended Harmony cursor (software fallback or EDEN_CURSOR_MIRROR_FB=1) */
    if (desk->cursor_visible && (!g_disp.hw_cursor_ready || g_disp.cursor_mirror_fb)) {
        int cx = desk->cursor_x;
        int cy = desk->cursor_y;
        int pad = (g_disp.backing_scale >= 1.5f) ? 68 : 36;
        struct ca_clip cb = {cx - 16, cy - 16, cx + pad, cy + pad};
        struct ca_clip ci = clip_intersect(dirty, cb);
        if (ci.x0 < ci.x1 && ci.y0 < ci.y1) {
            draw_cursor_bgra(base, (uint32_t)bpr, dirty, cx, cy, desk);
            if (g_disp.cursor_mirror_fb) {
                g_disp.cursor_mirror_prev_x = cx;
                g_disp.cursor_mirror_prev_y = cy;
            }
        }
    }
}

/* Merge overlapping dirty clips so each screen region is composited once.
 * Backdrop blur expansion can turn several small damage rects into the same
 * full-screen ROI; compositing them separately redrew the entire desktop two
 * or three times in one frame (#149). */
static int ca_merge_overlapping_clips(struct ca_clip *clips, int n) {
    int changed = 1;
    while (changed && n > 1) {
        changed = 0;
        for (int i = 0; i < n; i++) {
            for (int j = i + 1; j < n; j++) {
                if (clips[i].x0 < clips[j].x1 && clips[j].x0 < clips[i].x1 &&
                    clips[i].y0 < clips[j].y1 && clips[j].y0 < clips[i].y1) {
                    if (clips[j].x0 < clips[i].x0)
                        clips[i].x0 = clips[j].x0;
                    if (clips[j].y0 < clips[i].y0)
                        clips[i].y0 = clips[j].y0;
                    if (clips[j].x1 > clips[i].x1)
                        clips[i].x1 = clips[j].x1;
                    if (clips[j].y1 > clips[i].y1)
                        clips[i].y1 = clips[j].y1;
                    clips[j] = clips[n - 1];
                    n--;
                    changed = 1;
                    j = i;
                }
            }
        }
    }
    return n;
}

int ca_render_server_composite_dirty(uint32_t *out_present_seq, uint32_t *out_crc,
                                     uint32_t *out_disp_w, uint32_t *out_disp_h) {
    ca_perf_handle_reset_trigger();
    int valid = 0;
    int full_dmg = 0;
    int nrects = 0;
    ca_dirty_rect_t rects[CA_MAX_DIRTY_RECTS];

    pthread_mutex_lock(&g_dmg_lock);
    if (g_dmg_valid) {
        valid = 1;
        full_dmg = g_dmg_full;
        nrects = g_dmg_count;
        if (nrects > CA_MAX_DIRTY_RECTS)
            nrects = CA_MAX_DIRTY_RECTS;
        for (int i = 0; i < nrects; i++)
            rects[i] = g_dmg_rects[i];
        g_dmg_valid = 0;
        g_dmg_full = 0;
        g_dmg_count = 0;
    }
    pthread_mutex_unlock(&g_dmg_lock);

    if (!valid) {
        pthread_mutex_lock(&g_stats_lock);
        int probed = g_fast_probed;
        pthread_mutex_unlock(&g_stats_lock);
        if (probed) {
            ca_render_server_get_fast_present_info(out_present_seq, out_crc, out_disp_w,
                                                   out_disp_h);
            return 0;
        }
        pthread_mutex_lock(&g_ca_lock);
        ca_display_probe_locked();
        ca_publish_stats_snapshot_locked();
        if (out_present_seq != NULL)
            *out_present_seq = g_disp.present_seq;
        if (out_crc != NULL)
            *out_crc = g_disp.last_frame_crc;
        if (out_disp_w != NULL)
            *out_disp_w = g_disp.width;
        if (out_disp_h != NULL)
            *out_disp_h = g_disp.height;
        pthread_mutex_unlock(&g_ca_lock);
        return 0;
    }

    ca_window_snapshot_t wins[64];
    ca_desktop_snapshot_t desk;
    size_t nwins = sls_collect_visible_windows(wins, 64);
    sls_get_desktop_snapshot(&desk);
    int presented = 0;
    uint32_t crc = 0;
    uint32_t flushed_rects = 0;
    int total_dirty_w = 0, total_dirty_h = 0;

    struct timespec t_lock_req, t_start, t_comp_end, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_lock_req);
    pthread_mutex_lock(&g_ca_lock);
    {
        uint32_t live_wids[64] = {0};
        size_t nlive = 0;
        for (size_t wi = 0; wi < nwins && nlive < 64; wi++) {
            if (!wins[wi].menubar_extra)
                live_wids[nlive++] = wins[wi].wid;
        }
        sl_alpha_shadow_cache_evict_except(live_wids, nlive);
    }
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    uint64_t lock_wait_us = ca_timespec_diff_us(t_lock_req, t_start);
    if (!g_disp.available || g_disp.comp_surface == NULL)
        ca_display_probe_locked();

    clock_gettime(CLOCK_MONOTONIC, &t_start);
    t_comp_end = t_start;
    if (g_disp.available && g_disp.comp_surface != NULL) {
        const struct ca_chrome_lut *lut = get_chrome_lut(g_disp.backing_scale);
        struct ca_clip full = {0, 0, (int)g_disp.width, (int)g_disp.height};
        static int s_prev_switcher_active = 0;
        int switcher_edge = (desk.switcher_active != s_prev_switcher_active);
        s_prev_switcher_active = desk.switcher_active;

        struct ca_clip clips[CA_MAX_DIRTY_RECTS];
        int nclips = 0;
        if (full_dmg || nrects <= 0) {
            clips[0] = full;
            nclips = 1;
            g_disp.perf.full_flushes++;
        } else {
            for (int i = 0; i < nrects; i++) {
                struct ca_clip c = clip_intersect(
                    full, (struct ca_clip){rects[i].x0, rects[i].y0, rects[i].x1, rects[i].y1});
                /* Expand Cmd+Tab HUD dirty band vertically using HiDPI-scaled layout
                 * so two-layer drop shadow never clips on open or dismiss at 1x or 2x */
                if ((desk.switcher_active || switcher_edge) && c.x0 == 0 &&
                    c.x1 == (int)g_disp.width) {
                    sls_switcher_hud_layout_t hud;
                    sls_switcher_compute_layout(g_disp.width, g_disp.height,
                                                ca_scaled_menubar_h(g_disp.backing_scale),
                                                desk.switcher_count > 0 ? desk.switcher_count : 1,
                                                g_disp.backing_scale, &hud);
                    if (c.y0 > hud.dirty_y0)
                        c.y0 = hud.dirty_y0;
                    if (c.y1 < hud.dirty_y1)
                        c.y1 = hud.dirty_y1;
                }
                if (c.x0 < c.x1 && c.y0 < c.y1)
                    clips[nclips++] = c;
            }
            nclips = ca_merge_overlapping_clips(clips, nclips);
        }
        /* A backdrop-blurred window samples a padded ROI around its frame, and
         * its filtered result depends on the full padded ROI, not just the
         * damaged sub-rect.  Expand each dirty clip that touches a blurred
         * window so the software compositor redraws clean lower-layer
         * background across the whole ROI instead of sampling stale pixels
         * left by windows above it (outside the clip) from earlier frames.
         * Repeat expansion to a fixed point: expanding for one blurred window
         * can pull in another blurred window already checked in the pass. */
        if (nclips > 0 && sl_backdrop_blur_is_enabled()) {
            int32_t tb_h = ca_scaled_titlebar_h(g_disp.backing_scale);
            int32_t mb_h = (desk.shield_active || (desk.login_mode && !desk.session_ready))
                               ? 0
                               : ca_scaled_menubar_h(g_disp.backing_scale);
            ca_blur_clip_target_t targets[CA_BLUR_CLIP_MAX_TARGETS];
            size_t ntargets =
                ca_collect_blur_clip_targets(targets, CA_BLUR_CLIP_MAX_TARGETS, wins, nwins,
                                             g_disp.width, mb_h, tb_h, g_disp.backing_scale);
            for (int i = 0; i < nclips; i++) {
                ca_dirty_rect_t c = {clips[i].x0, clips[i].y0, clips[i].x1, clips[i].y1};
                (void)ca_blur_clip_expand(&c, targets, ntargets, CA_BLUR_CLIP_MAX_PASSES);
                clips[i] = clip_intersect(full, (struct ca_clip){c.x0, c.y0, c.x1, c.y1});
            }
            nclips = ca_merge_overlapping_clips(clips, nclips);
        }
        if (nclips > 0) {
            /* P1-LIVE-67 / P8-PERF-3: Always composite in cached RAM (comp_surface)
             * so we NEVER read-modify-write WC/UC /dev/fb VRAM during backdrop blur,
             * shadows, rims, alpha blends, or checksums, then stream ONLY dirty rects
             * write-only top-to-bottom to /dev/fb in a single clean pass. */
            int use_direct_fb = (g_disp.depth == 32 && g_disp.fb_map != NULL);
            uint8_t *base = NULL;
            size_t bpr = 0;
            int locked_comp = 0;
            if (g_disp.comp_surface != NULL &&
                IOSurfaceLock(g_disp.comp_surface, 0, NULL) == KERN_SUCCESS) {
                base = (uint8_t *)IOSurfaceGetBaseAddress(g_disp.comp_surface);
                bpr = IOSurfaceGetBytesPerRow(g_disp.comp_surface);
                locked_comp = 1;
            }
            if (base != NULL) {
                int vk_used = 0;
                int presented_via_blob = 0;
                int menubar_rendered = 0;
                if (sl_vk_comp_is_active()) {
                    sl_vk_comp_stats_t vk_before, vk_after;
                    memset(&vk_before, 0, sizeof(vk_before));
                    memset(&vk_after, 0, sizeof(vk_after));
                    sl_vk_comp_get_stats(&vk_before);
                    ca_dirty_rect_t vk_clips[CA_MAX_DIRTY_RECTS];
                    for (int i = 0; i < nclips; i++) {
                        vk_clips[i].x0 = clips[i].x0;
                        vk_clips[i].y0 = clips[i].y0;
                        vk_clips[i].x1 = clips[i].x1;
                        vk_clips[i].y1 = clips[i].y1;
                    }
                    int has_active_ctx = 0;
                    for (int ci = 0; ci < CA_MAX_CONTEXTS; ci++) {
                        if (g_contexts[ci].used && g_contexts[ci].node_count > 0) {
                            has_active_ctx = 1;
                            break;
                        }
                    }
                    int shielded_now =
                        (desk.shield_active || (desk.login_mode && !desk.session_ready));
                    int allow_scanout_blob =
                        (g_disp.capture_clients == 0 && !has_active_ctx && !desk.min_anim_active &&
                         !(desk.switcher_active && desk.switcher_count > 0) &&
                         !desk.drag_overlay_active &&
                         (!desk.cursor_visible || g_disp.hw_cursor_ready) &&
                         (shielded_now || desk.has_status_bar) && out_crc == NULL);
                    vk_used = sl_vk_comp_composite_frame(
                        base, (uint32_t)bpr, vk_clips, nclips, wins, nwins, &desk,
                        g_disp.backing_scale, allow_scanout_blob, &presented_via_blob,
                        &menubar_rendered);
                    if (vk_used) {
                        sl_vk_comp_get_stats(&vk_after);
                        if (vk_after.dirty_pixels_copied >= vk_before.dirty_pixels_copied)
                            g_disp.perf_dirty_pixels_copied +=
                                (vk_after.dirty_pixels_copied - vk_before.dirty_pixels_copied);
                        if (vk_after.readback_rects_count >= vk_before.readback_rects_count)
                            g_disp.perf_readback_rects +=
                                (vk_after.readback_rects_count - vk_before.readback_rects_count);
                        /* When presented directly via SET_SCANOUT_BLOB, all GPU layers
                         * (including menu bar backdrop & extras) are already on screen
                         * with zero CPU readback. Otherwise overlay remaining CPU items. */
                        if (!presented_via_blob) {
                            for (int i = 0; i < nclips; i++) {
                                struct ca_clip dirty = clips[i];
                                for (int ci = 0; ci < CA_MAX_CONTEXTS; ci++) {
                                    if (g_contexts[ci].used && g_contexts[ci].node_count > 0) {
                                        composite_context_into_buffer_clipped(
                                            &g_contexts[ci], base, (uint32_t)bpr, 0, 0, dirty);
                                    }
                                }
                                int shielded = (desk.shield_active ||
                                                (desk.login_mode && !desk.session_ready));
                                if (!shielded &&
                                    dirty.y0 < ca_scaled_menubar_h(g_disp.backing_scale) +
                                                   ca_scaled_menubar_shadow_h(g_disp.backing_scale)) {
                                    draw_menubar_bgra(base, g_disp.width, g_disp.height,
                                                      (uint32_t)bpr, dirty, &desk,
                                                      menubar_rendered);
                                }
                                if (!shielded && !menubar_rendered) {
                                    for (size_t wi = 0; wi < nwins; wi++) {
                                        if (!wins[wi].menubar_extra)
                                            continue;
                                        struct ca_clip wr = {wins[wi].x, wins[wi].y,
                                                             wins[wi].x + wins[wi].w,
                                                             wins[wi].y + wins[wi].h};
                                        struct ca_clip clip = clip_intersect(dirty, wr);
                                        if (clip.x0 < clip.x1 && clip.y0 < clip.y1) {
                                            blit_iosurface_ref_bgra(
                                                base, (uint32_t)bpr, clip, wins[wi].x, wins[wi].y,
                                                wins[wi].w, wins[wi].h, wins[wi].surface,
                                                wins[wi].alpha);
                                        }
                                    }
                                }
                                if (desk.min_anim_active) {
                                    draw_minimize_anim_bgra(base, (uint32_t)bpr, dirty, &desk);
                                }
                                if (!shielded && desk.switcher_active && desk.switcher_count > 0) {
                                    draw_app_switcher_bgra(base, g_disp.width, g_disp.height,
                                                           (uint32_t)bpr, dirty, &desk, lut);
                                }
                                if (!shielded && desk.drag_overlay_active) {
                                    draw_drag_overlay_bgra(base, (uint32_t)bpr, dirty, &desk);
                                }
                                if (desk.cursor_visible && !g_disp.hw_cursor_ready) {
                                    int cx = desk.cursor_x, cy = desk.cursor_y;
                                    struct ca_clip cb = {cx - 10, cy - 10, cx + 24, cy + 24};
                                    struct ca_clip ci = clip_intersect(dirty, cb);
                                    if (ci.x0 < ci.x1 && ci.y0 < ci.y1)
                                        draw_cursor_bgra(base, (uint32_t)bpr, dirty, cx, cy, &desk);
                                }
                            }
                        }
                    }
                }
                if (!vk_used) {
                    for (int i = 0; i < nclips; i++) {
                        composite_single_rect_locked(base, bpr, clips[i], wins, nwins, &desk, lut);
                        int w_i = clips[i].x1 - clips[i].x0;
                        int h_i = clips[i].y1 - clips[i].y0;
                        if (w_i > 0 && h_i > 0) {
                            g_disp.perf_dirty_pixels_copied += (uint64_t)w_i * (uint64_t)h_i;
                            g_disp.perf_readback_rects++;
                        }
                    }
                }
                clock_gettime(CLOCK_MONOTONIC, &t_comp_end);
                if (vk_used && presented_via_blob) {
                    presented = 1;
                    flushed_rects = 1;
                    vblank_publish_present_locked();
                    g_disp.present_seq++;
                    crc = g_disp.last_frame_crc;
                    if (locked_comp) {
                        IOSurfaceUnlock(g_disp.comp_surface, 0, NULL);
                        locked_comp = 0;
                    }
                } else if (use_direct_fb) {
                    ca_dirty_rect_t ordered[CA_MAX_DIRTY_RECTS];
                    int nordered = 0;
                    int touched_top_left = 0;
                    for (int i = 0; i < nclips; i++) {
                        int w_i = clips[i].x1 - clips[i].x0;
                        int h_i = clips[i].y1 - clips[i].y0;
                        if (w_i <= 0 || h_i <= 0)
                            continue;
                        if (w_i > total_dirty_w)
                            total_dirty_w = w_i;
                        if (h_i > total_dirty_h)
                            total_dirty_h = h_i;
                        if (clips[i].x0 < 64 && clips[i].y0 < 64)
                            touched_top_left = 1;
                        ordered[nordered++] =
                            (ca_dirty_rect_t){clips[i].x0, clips[i].y0, clips[i].x1, clips[i].y1};
                    }
                    ca_sort_dirty_rects_scanline(ordered, nordered);
                    (void)ca_fb_present_dirty_rects_bgra32(g_disp.fb_map, g_disp.stride,
                                                           g_disp.width, g_disp.height, base, bpr,
                                                           ordered, nordered);
                    for (int i = 0; i < nordered; i++) {
                        display_flush_rect_locked(ordered[i].x0, ordered[i].y0,
                                                  ordered[i].x1 - ordered[i].x0,
                                                  ordered[i].y1 - ordered[i].y0);
                        presented = 1;
                        flushed_rects++;
                    }
                    if (presented) {
                        vblank_publish_present_locked();
                        crc = g_disp.last_frame_crc;
                        if (out_crc != NULL || g_disp.present_seq == 0 || touched_top_left) {
                            crc = fb_checksum(base, g_disp.width, g_disp.height, g_disp.depth,
                                              (uint32_t)bpr);
                        }
                        g_disp.present_seq++;
                        g_disp.last_frame_crc = crc;
                    }
                    if (locked_comp) {
                        IOSurfaceUnlock(g_disp.comp_surface, 0, NULL);
                        locked_comp = 0;
                    }
                } else {
                    if (locked_comp)
                        IOSurfaceUnlock(g_disp.comp_surface, 0, NULL);
                    for (int i = 0; i < nclips; i++) {
                        int w_i = clips[i].x1 - clips[i].x0;
                        int h_i = clips[i].y1 - clips[i].y0;
                        if (w_i > total_dirty_w)
                            total_dirty_w = w_i;
                        if (h_i > total_dirty_h)
                            total_dirty_h = h_i;
                        int p = present_iosurface_rect_to_fb_locked(
                            g_disp.comp_surface, clips[i],
                            (out_crc != NULL && i == nclips - 1) ? &crc : NULL);
                        if (p) {
                            presented = 1;
                            flushed_rects++;
                        }
                    }
                }
            } else if (locked_comp) {
                IOSurfaceUnlock(g_disp.comp_surface, 0, NULL);
            }
        }
    }
    if (presented) {
        clock_gettime(CLOCK_MONOTONIC, &t_end);
        uint64_t dt_us = ca_timespec_diff_us(t_start, t_end);
        uint64_t comp_us = ca_timespec_diff_us(t_start, t_comp_end);
        uint64_t fb_present_us = ca_timespec_diff_us(t_comp_end, t_end);
        if (desk.min_anim_active)
            g_disp.perf_anim_frames++;
        ca_perf_counters_record_frame(&g_disp.perf, dt_us, lock_wait_us, comp_us, fb_present_us,
                                      flushed_rects, total_dirty_w, total_dirty_h);
        if (g_disp.perf.frames == 5ULL || (g_disp.perf.frames % 15ULL) == 0ULL) {
            ca_perf_emit_line_locked();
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
    ca_publish_stats_snapshot_locked();
    pthread_mutex_unlock(&g_ca_lock);

    sls_release_visible_windows(wins, nwins);
    if (desk.min_anim_surface != NULL)
        CFRelease(desk.min_anim_surface);
    if (desk.drag_overlay_surface != NULL)
        CFRelease(desk.drag_overlay_surface);
    return presented;
}

int ca_render_server_composite_and_present(uint32_t *out_present_seq, uint32_t *out_crc,
                                           uint32_t *out_disp_w, uint32_t *out_disp_h) {
    ca_damage_mark_full();
    return ca_render_server_composite_dirty(out_present_seq, out_crc, out_disp_w, out_disp_h);
}

/* Monotonic 60Hz (16.67ms) frame-paced compositor loop using mach_wait_until:
 * coalesces consecutive pointer moves and dirty rects between ticks and sleeps
 * in kqueue at ~0% CPU when idle. */
void ca_render_server_run_compositor_loop(void) {
    ca_damage_init();
    wallpaper_notify_setup_locked();
    mach_timebase_info_data_t tb = {1, 1};
    (void)mach_timebase_info(&tb);
    if (tb.numer == 0)
        tb.numer = 1;
    if (tb.denom == 0)
        tb.denom = 1;
    const uint64_t kFrameTicks = (16666667ULL * (uint64_t)tb.denom) / (uint64_t)tb.numer;
    uint64_t next_deadline = 0;

    for (;;) {
        ca_perf_handle_reset_trigger();
        int anim_more = sls_step_animations_vblank();
        if (anim_more || ca_damage_has_pending()) {
            uint64_t now = mach_absolute_time();
            if (next_deadline != 0 && now < next_deadline) {
                (void)mach_wait_until(next_deadline);
            }
            (void)ca_render_server_composite_dirty(NULL, NULL, NULL, NULL);
            uint64_t after = mach_absolute_time();
            if (next_deadline != 0 && after < next_deadline + kFrameTicks)
                next_deadline += kFrameTicks;
            else
                next_deadline = after + kFrameTicks;
            continue;
        }
        next_deadline = 0;
        int kq = g_kq_fd;
        if (kq < 0) {
            pause();
            continue;
        }
        struct kevent ev;
        int nev = kevent(kq, NULL, 0, &ev, 1, NULL);
        if (nev < 0 && errno == EINTR)
            continue;
        if (nev > 0 && g_wp_notify_fd >= 0 && ev.filter == EVFILT_READ &&
            ev.ident == (uintptr_t)g_wp_notify_fd) {
            wallpaper_notify_refresh();
            continue;
        }
    }
}

uint32_t ca_render_server_capture_attach(void) {
    int need_damage = 0;
    pthread_mutex_lock(&g_ca_lock);
    if (!g_disp.available)
        ca_display_probe_locked();
    uint32_t prev = g_disp.capture_clients;
    g_disp.capture_clients++;
    /* comp_surface is always the cached-RAM composite target, so never read
     * back from WC/UC /dev/fb VRAM; only trigger an initial full composite if
     * no frame has been rendered into comp_surface yet. */
    if (prev == 0 && g_disp.present_seq == 0) {
        ca_damage_mark_full();
        need_damage = 1;
    }
    uint32_t count = g_disp.capture_clients;
    ca_publish_stats_snapshot_locked();
    pthread_mutex_unlock(&g_ca_lock);
    if (need_damage)
        ca_damage_notify();
    return count;
}

uint32_t ca_render_server_capture_detach(void) {
    pthread_mutex_lock(&g_ca_lock);
    if (g_disp.capture_clients > 0)
        g_disp.capture_clients--;
    uint32_t count = g_disp.capture_clients;
    ca_publish_stats_snapshot_locked();
    pthread_mutex_unlock(&g_ca_lock);
    return count;
}

uint32_t ca_render_server_capture_count(void) {
    pthread_mutex_lock(&g_ca_lock);
    uint32_t count = g_disp.capture_clients;
    pthread_mutex_unlock(&g_ca_lock);
    return count;
}

static void handle_comp_stats(mach_msg_header_t *h) {
    ca_msg_comp_stats_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    ca_render_server_get_comp_stats(&rep);
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_COMP_STATS, sizeof(rep));
}

static void handle_capture_client(mach_msg_header_t *h) {
    ca_msg_capture_client_req_t *req = (ca_msg_capture_client_req_t *)h;
    ca_msg_capture_client_rep_t rep;
    memset(&rep, 0, sizeof(rep));
    if (req->action == CA_CAPTURE_ACT_ATTACH) {
        rep.capture_clients = ca_render_server_capture_attach();
    } else if (req->action == CA_CAPTURE_ACT_DETACH) {
        rep.capture_clients = ca_render_server_capture_detach();
    } else {
        rep.capture_clients = ca_render_server_capture_count();
    }
    pthread_mutex_lock(&g_ca_lock);
    rep.compositor_surface_id = g_disp.comp_surface_id;
    rep.disp_width = g_disp.width;
    rep.disp_height = g_disp.height;
    rep.status = 0;
    pthread_mutex_unlock(&g_ca_lock);
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_CAPTURE_CLIENT, sizeof(rep));
}

static void handle_capture_snapshot(mach_msg_header_t *h) {
    ca_msg_capture_snapshot_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (h->msgh_remote_port == MACH_PORT_NULL)
        return;

    vm_address_t snap_buf = 0;
    size_t snap_bytes = 0;
    uint32_t w = 0, hgt = 0, bpr = 0;

    pthread_mutex_lock(&g_ca_lock);
    const uint8_t *src = NULL;
    int locked_surf = 0;
    if (g_disp.comp_surface != NULL &&
        IOSurfaceLock(g_disp.comp_surface, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
        locked_surf = 1;
        w = (uint32_t)IOSurfaceGetWidth(g_disp.comp_surface);
        hgt = (uint32_t)IOSurfaceGetHeight(g_disp.comp_surface);
        bpr = (uint32_t)IOSurfaceGetBytesPerRow(g_disp.comp_surface);
        src = (const uint8_t *)IOSurfaceGetBaseAddress(g_disp.comp_surface);
    } else if (g_disp.fb_map != NULL && g_disp.width > 0 && g_disp.height > 0 &&
               g_disp.stride >= g_disp.width * 4u) {
        w = g_disp.width;
        hgt = g_disp.height;
        bpr = g_disp.stride;
        src = g_disp.fb_map;
    }

    if (src != NULL && w > 0 && hgt > 0 && bpr >= w * 4u &&
        (size_t)hgt <= (SIZE_MAX / (size_t)bpr)) {
        snap_bytes = (size_t)bpr * (size_t)hgt;
        if (vm_allocate(mach_task_self(), &snap_buf, snap_bytes, VM_FLAGS_ANYWHERE) ==
                KERN_SUCCESS &&
            snap_buf != 0) {
            memcpy((void *)snap_buf, src, snap_bytes);
        } else {
            snap_buf = 0;
            snap_bytes = 0;
        }
    }
    if (locked_surf)
        IOSurfaceUnlock(g_disp.comp_surface, kIOSurfaceLockReadOnly, NULL);
    pthread_mutex_unlock(&g_ca_lock);

    if (snap_buf != 0 && snap_bytes > 0) {
        rep.header.msgh_bits =
            MACH_MSGH_BITS_COMPLEX | MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
        rep.header.msgh_size = sizeof(rep);
        rep.header.msgh_remote_port = h->msgh_remote_port;
        rep.header.msgh_local_port = MACH_PORT_NULL;
        rep.header.msgh_id = CA_MSG_CAPTURE_SNAPSHOT + 100;
        rep.body.msgh_descriptor_count = 1;
        rep.pixels.address = (void *)snap_buf;
        rep.pixels.size = (mach_msg_size_t)snap_bytes;
        rep.pixels.deallocate = TRUE;
        rep.pixels.copy = MACH_MSG_VIRTUAL_COPY;
        rep.pixels.type = MACH_MSG_OOL_DESCRIPTOR;
        rep.status = 0;
        rep.disp_width = w;
        rep.disp_height = hgt;
        rep.disp_bpr = bpr;
        kern_return_t kr = mach_msg(&rep.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(rep), 0,
                                    MACH_PORT_NULL, 2000, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS)
            vm_deallocate(mach_task_self(), snap_buf, snap_bytes);
    } else {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_CAPTURE_SNAPSHOT, sizeof(rep));
    }
}

static void handle_present_surf_port(mach_msg_header_t *h) {
    ca_msg_present_port_req_t *req = (ca_msg_present_port_req_t *)h;
    ca_msg_present_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    if (!(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) || req->body.msgh_descriptor_count < 1 ||
        req->surface_port.name == MACH_PORT_NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT, sizeof(rep));
        return;
    }

    IOSurfaceRef surf = IOSurfaceLookupFromMachPort(req->surface_port.name);
    mach_port_deallocate(mach_task_self(), req->surface_port.name);
    if (surf == NULL) {
        rep.status = -1;
        send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT, sizeof(rep));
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
    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_PRESENT_SURF_PORT, sizeof(rep));
}

static void handle_get_display_info(mach_msg_header_t *h) {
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

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_GET_DISPLAY_INFO, sizeof(rep));
}

static void handle_display_properties(mach_msg_header_t *h) {
    ca_msg_disp_props_req_t *req = (ca_msg_disp_props_req_t *)h;
    ca_msg_disp_props_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    /* Serve read-only property queries from the leaf stats snapshot so client
     * display queries (e.g. SLMainDisplayID / SLDisplayPixelsWide) never stall
     * behind g_ca_lock during a composite/present pass. */
    if (req->action == CA_DISP_PROP_GET) {
        pthread_mutex_lock(&g_stats_lock);
        int probed = g_fast_probed;
        if (probed) {
            uint32_t pw = g_fast_disp_w;
            uint32_t ph = g_fast_disp_h;
            float bs = (g_fast_scale >= 1.0f) ? g_fast_scale : 1.0f;
            rep.status = 0;
            rep.fb_available = (uint32_t)g_fast_available;
            rep.pixel_width = pw;
            rep.pixel_height = ph;
            rep.logical_width = (uint32_t)llround((double)pw / (double)bs);
            rep.logical_height = (uint32_t)llround((double)ph / (double)bs);
            rep.disp_bpp = g_fast_disp_depth;
            rep.disp_stride = g_fast_disp_stride;
            rep.backing_scale = bs;
            rep.default_scale = (g_fast_default_scale >= 1.0f) ? g_fast_default_scale : 1.0f;
            rep.present_seq = g_fast_present_seq;
            rep.last_frame_crc = g_fast_frame_crc;
            rep.active_contexts = g_fast_active_ctx;
        }
        pthread_mutex_unlock(&g_stats_lock);
        if (probed) {
            ca_server_stats_t st;
            sls_get_server_stats(&st);
            rep.active_windows = st.active_windows;
            rep.active_surfaces = st.active_surfaces;
            rep.active_connections = st.active_connections;
            send_reply(&rep.header, h->msgh_remote_port, CA_MSG_DISPLAY_PROPERTIES, sizeof(rep));
            return;
        }
    }

    int status = 0;
    int need_notify = 0;
    int scale_changed = 0;
    int dims_changed = 0;
    uint32_t scale_changes_now = 0;
    uint32_t active_ctx = 0;

    pthread_mutex_lock(&g_ca_lock);
    uint32_t prev_w = g_disp.available ? g_disp.width : 0;
    uint32_t prev_h = g_disp.available ? g_disp.height : 0;
    if (req->action == CA_DISP_PROP_REPROBE) {
        ca_display_probe_internal_locked(1);
        if (g_disp.available && (g_disp.width != prev_w || g_disp.height != prev_h))
            dims_changed = 1;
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
                g_disp.scale_changes++;
                scale_changed = 1;
                scale_changes_now = g_disp.scale_changes;
                ca_damage_mark_full();
                need_notify = 1;
            } else {
                g_disp.scale_user_set = 1;
            }
        } else if (fabsf(s - 2.0f) < 0.01f) {
            if (fabsf(g_disp.backing_scale - 2.0f) >= 0.01f) {
                g_disp.backing_scale = 2.0f;
                g_disp.scale_user_set = 1;
                g_disp.scale_changes++;
                scale_changed = 1;
                scale_changes_now = g_disp.scale_changes;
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
        if (g_contexts[i].used)
            active_ctx++;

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
    ca_publish_stats_snapshot_locked();
    pthread_mutex_unlock(&g_ca_lock);

    if (dims_changed && pw > 0 && ph > 0)
        sls_on_display_modeset(pw, ph);

    if (scale_changed) {
        /* Atomic frame relayout before replying: 0 black/torn intermediate frames */
        ca_render_server_composite_dirty(&rep.present_seq, &rep.last_frame_crc, NULL, NULL);
        sls_broadcast_scale_change(bs, scale_changes_now);
        fprintf(stderr, "NEON-CA scale-relayout scale=%.1f changes=%u seq=%u crc=0x%08x\n", bs,
                scale_changes_now, rep.present_seq, rep.last_frame_crc);
    } else if (need_notify) {
        ca_damage_notify();
    }

    ca_server_stats_t st;
    sls_get_server_stats(&st);
    rep.active_windows = st.active_windows;
    rep.active_surfaces = st.active_surfaces;
    rep.active_connections = st.active_connections;

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_DISPLAY_PROPERTIES, sizeof(rep));
}

static void handle_display_modeset(mach_msg_header_t *h) {
    ca_msg_disp_modeset_req_t *req = (ca_msg_disp_modeset_req_t *)h;
    ca_msg_disp_props_rep_t rep;
    memset(&rep, 0, sizeof(rep));

    int rc = ca_render_server_set_display_mode(req->width, req->height);

    uint32_t active_ctx = 0;
    pthread_mutex_lock(&g_ca_lock);
    for (int i = 0; i < CA_MAX_CONTEXTS; i++)
        if (g_contexts[i].used)
            active_ctx++;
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

    send_reply(&rep.header, h->msgh_remote_port, CA_MSG_DISPLAY_MODESET, sizeof(rep));
}

int ca_render_server_dispatch(mach_msg_header_t *h) {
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
    case CA_MSG_RENDER_TO_SURF_PORT:
        handle_render_to_surf_port(h);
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
    case CA_MSG_COMP_STATS:
        handle_comp_stats(h);
        return 1;
    case CA_MSG_CAPTURE_CLIENT:
        handle_capture_client(h);
        return 1;
    case CA_MSG_CAPTURE_SNAPSHOT:
        handle_capture_snapshot(h);
        return 1;
    default:
        return 0;
    }
}
