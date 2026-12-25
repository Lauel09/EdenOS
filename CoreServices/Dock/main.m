/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/Dock/main.m -- macOS-Grade EdenOS /System/Library/CoreServices/Dock.app
 *
 * Built directly on Foundation + CoreFoundation + CoreGraphics + CoreText +
 * CoreUI + SkyLight (P7-VF1 backdrop materials & specular rims) + IOSurface +
 * LaunchServices (LSCopyIconForBundleURLWithInfo) + IOKit HID.
 *
 * Features (P7-T8, P7-T19, P7-VF6b):
 *  - Real SkyLight frosted glass backdrop materials (SLBackdropMaterialDock,
 *    SLBackdropMaterialMenu, SLBackdropMaterialPopover) with AA SDF rounded
 *    corners, 1px specular rims, and two-layer compositor shadows, synced live
 *    with SkyLight Harmony preferences + org.edenos.harmony.themeChanged.
 *  - High-resolution bundle icons (Assets.car / .icns) + macOS rounded-squircle
 *    icons with vertical lighting gradients, inner top specular highlight,
 *    soft drop shadows, and CoreUI vector system symbols (P7-VF3).
 *  - Crisp Retina CoreText typography (Inter) with ellipsis truncation in
 *    floating frosted tooltips, right-click context menus, and stack popovers.
 *  - Smooth parabolic hover magnification, translucent 1px vertical separators,
 *    4px glowing running-app indicator dots, launch bounce, and pin persistence.
 *  - Preserves /Applications/Alacritty.app first-tile pin, /tmp/dock.ready
 *    telemetry contract, and com.apple.dock.server Mach IPC (DockIPC.h).
 */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <math.h>
#include <signal.h>
#include <time.h>
#include <dlfcn.h>
#include <pthread.h>
#include <notify.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOSurface/IOSurface.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include "SkyLight/SkyLight.h"
#import <CoreUI/CoreUI.h>
#import <CoreUI/HarmonyTheme.h>
#import <CoreUI/CoreUISymbols.h>
#include "CoreServices/LaunchServices/LaunchServices.h"
#include "../SkyLightServer/CARenderProto.h"
#include "eden/HarmonyMetrics.h"
#include "eden/SurfaceBackBuffer.h"
#include "eden/EdenDiag.h"
#include "DockIPC.h"

#define DOCK_MAX_TILES 24
#define DOCK_MAX_PINNED 16
#define DOCK_MAX_TILE_WIDS 16
#define DOCK_MAX_STACK_APPS 16
#define DOCK_ICON_CACHE_SZ 32
#define DOCK_ICON_TEX_DIM 128
#define DOCK_SYM_CACHE_SZ 32

#define DOCK_TILE_BASE 44
#define DOCK_TILE_GAP 10
#define DOCK_PAD_X 16
#define DOCK_PILL_H 62
#define DOCK_HEIGHT 128
#define DOCK_PILL_Y (DOCK_HEIGHT - DOCK_PILL_H - 6)
#define DOCK_MAG_RADIUS 112.0f
#define DOCK_MAG_BOOST 0.46f

#define TIP_MAX_W 280
#define TIP_MAX_H 32

#define CTX_MENU_W 224
#define CTX_ROW_H 26
#define CTX_PAD_Y 6
#define CTX_MAX_ITEMS 6
#define CTX_MAX_H 180

#define STACK_COLS 4
#define STACK_CELL_W 88
#define STACK_CELL_H 84
#define STACK_HEADER_H 34
#define STACK_PAD_X 14
#define STACK_PAD_Y 10
#define STACK_MAX_W (STACK_PAD_X * 2 + STACK_COLS * STACK_CELL_W)
#define STACK_MAX_H (STACK_HEADER_H + STACK_PAD_Y * 2 + 3 * STACK_CELL_H)

typedef enum dock_tile_kind {
    DOCK_TILE_PINNED = 0,
    DOCK_TILE_TRANSIENT = 1,
    DOCK_TILE_MINIMIZED = 2,
    DOCK_TILE_STACK_APPS = 3,
    DOCK_TILE_STACK_DOWNLOADS = 4
} dock_tile_kind_t;

typedef struct dock_tile {
    int used;
    dock_tile_kind_t kind;
    int is_pinned;
    int is_minimized;
    int is_running;
    uint32_t wid;
    uint32_t wids[DOCK_MAX_TILE_WIDS];
    int wid_count;
    pid_t pid;
    char name[64];
    char win_title[CA_TITLE_MAX];
    char exec_name[64];
    char bundle_id[64];
    char app_path[256];
    char badge[DOCK_BADGE_MAX];
    int base_x;    /* resting center x inside dock surface */
    int local_x;   /* magnified center x inside dock surface */
    int draw_size; /* magnified icon size in px */
    float scale;   /* current magnification factor (1.0 .. 1.46) */
    int icon_src;  /* LSIconSourceKind */
    uint8_t cr, cg, cb;
} dock_tile_t;

typedef struct dock_icon_entry {
    int used;
    char path[256];
    int source_kind;
    uint64_t last_use;
    uint32_t pixels[DOCK_ICON_TEX_DIM * DOCK_ICON_TEX_DIM]; /* premul BGRA */
} dock_icon_entry_t;

typedef struct dock_sym_entry {
    int used;
    char key[96];
    int dim;
    uint32_t *pixels; /* dim * dim premul BGRA */
} dock_sym_entry_t;

typedef struct dock_ctx_item {
    int action;
    int enabled;
    int is_sep;
    char label[48];
    int y0, y1;
} dock_ctx_item_t;

enum {
    CTX_ACT_NONE = 0,
    CTX_ACT_OPEN_OR_SHOW = 1,
    CTX_ACT_KEEP_IN_DOCK = 2,
    CTX_ACT_REMOVE_FROM_DOCK = 3,
    CTX_ACT_QUIT = 4
};

typedef struct dock_stack_app {
    char name[64];
    char bundle_id[64];
    char app_path[256];
    int icon_src;
    uint8_t cr, cg, cb;
} dock_stack_app_t;

/* ---- Dynamic CoreUI & CoreText Bindings (works with both Makefile & direct clang gates) ---- */

typedef const void *dock_CTFontRef;
typedef const void *dock_CTLineRef;
typedef uint32_t dock_CTLineTruncationType;
enum { DOCK_CT_TRUNCATION_END = 1 };

static int g_cui_init = 0;
static bool (*p_CUISystemSymbolExists)(CFStringRef) = NULL;
static CGImageRef (*p_CUICopyTintedSystemSymbolImage)(CFStringRef, double, double, double, double,
                                                      double, double) = NULL;
static bool (*p_CUIHarmonyThemeGetAccentColor)(CUIHarmonyAccent, CUIHarmonyAppearance, bool,
                                               double *, double *, double *, double *) = NULL;
static CGImageRef (*p_CUICopyHarmonyAppIcon)(CFStringRef, CUIHarmonyThemeFamily, double,
                                             double) = NULL;

static int g_ct_init = 0;
static dock_CTFontRef (*p_CTFontCreateWithName)(CFStringRef, CGFloat,
                                                const CGAffineTransform *) = NULL;
static CGFloat (*p_CTFontGetCapHeight)(dock_CTFontRef) = NULL;
static dock_CTLineRef (*p_CTLineCreateWithAttributedString)(CFAttributedStringRef) = NULL;
static void (*p_CTLineDraw)(dock_CTLineRef, CGContextRef) = NULL;
static double (*p_CTLineGetTypographicBounds)(dock_CTLineRef, CGFloat *, CGFloat *,
                                              CGFloat *) = NULL;
static dock_CTLineRef (*p_CTLineCreateTruncatedLine)(dock_CTLineRef, double,
                                                     dock_CTLineTruncationType,
                                                     dock_CTLineRef) = NULL;
static CFStringRef g_kCTFontAttr = NULL;
static CFStringRef g_kCTColorAttr = NULL;

static dock_CTFontRef g_font_tip = NULL;
static dock_CTFontRef g_font_ctx = NULL;
static dock_CTFontRef g_font_hdr = NULL;
static dock_CTFontRef g_font_hdr_sub = NULL;
static dock_CTFontRef g_font_stack = NULL;
static dock_CTFontRef g_font_badge = NULL;

static double g_backing_scale = 1.0;

static void dock_init_coreui_once(void) {
    if (g_cui_init)
        return;
    g_cui_init = 1;
    void *h =
        dlopen("/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI", RTLD_LAZY | RTLD_LOCAL);
    if (!h)
        h = RTLD_DEFAULT;
    p_CUISystemSymbolExists = (bool (*)(CFStringRef))dlsym(h, "CUISystemSymbolExists");
    p_CUICopyTintedSystemSymbolImage =
        (CGImageRef (*)(CFStringRef, double, double, double, double, double, double))dlsym(
            h, "CUICopyTintedSystemSymbolImage");
    p_CUIHarmonyThemeGetAccentColor =
        (bool (*)(CUIHarmonyAccent, CUIHarmonyAppearance, bool, double *, double *, double *,
                  double *))dlsym(h, "CUIHarmonyThemeGetAccentColor");
    p_CUICopyHarmonyAppIcon = (CGImageRef (*)(CFStringRef, CUIHarmonyThemeFamily, double,
                                              double))dlsym(h, "CUICopyHarmonyAppIcon");
}

static dock_CTFontRef dock_make_font(const char *primary, const char *fallback, CGFloat size) {
    if (!p_CTFontCreateWithName)
        return NULL;
    CFStringRef n1 = CFStringCreateWithCString(kCFAllocatorDefault, primary, kCFStringEncodingUTF8);
    dock_CTFontRef f = n1 ? p_CTFontCreateWithName(n1, size, NULL) : NULL;
    if (n1)
        CFRelease(n1);
    if (!f && fallback) {
        CFStringRef n2 =
            CFStringCreateWithCString(kCFAllocatorDefault, fallback, kCFStringEncodingUTF8);
        f = n2 ? p_CTFontCreateWithName(n2, size, NULL) : NULL;
        if (n2)
            CFRelease(n2);
    }
    return f;
}

static void dock_reload_coretext_fonts(void) {
    if (!p_CTFontCreateWithName)
        return;
    if (g_font_tip) {
        CFRelease(g_font_tip);
        g_font_tip = NULL;
    }
    if (g_font_ctx) {
        CFRelease(g_font_ctx);
        g_font_ctx = NULL;
    }
    if (g_font_hdr) {
        CFRelease(g_font_hdr);
        g_font_hdr = NULL;
    }
    if (g_font_hdr_sub) {
        CFRelease(g_font_hdr_sub);
        g_font_hdr_sub = NULL;
    }
    if (g_font_stack) {
        CFRelease(g_font_stack);
        g_font_stack = NULL;
    }
    if (g_font_badge) {
        CFRelease(g_font_badge);
        g_font_badge = NULL;
    }
    CGFloat sc = (CGFloat)hm_clamp_scale(g_backing_scale);
    g_font_tip = dock_make_font("Inter-Medium", "Helvetica", 12.0 * sc);
    g_font_ctx = dock_make_font("Inter-Regular", "Helvetica", 13.0 * sc);
    g_font_hdr = dock_make_font("Inter-SemiBold", "Helvetica", 13.0 * sc);
    g_font_hdr_sub = dock_make_font("Inter-Regular", "Helvetica", 11.0 * sc);
    g_font_stack = dock_make_font("Inter-Medium", "Helvetica", 11.0 * sc);
    g_font_badge = dock_make_font("Inter-SemiBold", "Helvetica", 10.0 * sc);
}

static void dock_init_coretext_once(void) {
    if (g_ct_init)
        return;
    g_ct_init = 1;
    void *h =
        dlopen("/System/Library/Frameworks/CoreText.framework/CoreText", RTLD_LAZY | RTLD_LOCAL);
    if (!h)
        h = RTLD_DEFAULT;
    p_CTFontCreateWithName = (dock_CTFontRef (*)(
        CFStringRef, CGFloat, const CGAffineTransform *))dlsym(h, "CTFontCreateWithName");
    p_CTFontGetCapHeight = (CGFloat (*)(dock_CTFontRef))dlsym(h, "CTFontGetCapHeight");
    p_CTLineCreateWithAttributedString =
        (dock_CTLineRef (*)(CFAttributedStringRef))dlsym(h, "CTLineCreateWithAttributedString");
    p_CTLineDraw = (void (*)(dock_CTLineRef, CGContextRef))dlsym(h, "CTLineDraw");
    p_CTLineGetTypographicBounds = (double (*)(dock_CTLineRef, CGFloat *, CGFloat *,
                                               CGFloat *))dlsym(h, "CTLineGetTypographicBounds");
    p_CTLineCreateTruncatedLine =
        (dock_CTLineRef (*)(dock_CTLineRef, double, dock_CTLineTruncationType,
                            dock_CTLineRef))dlsym(h, "CTLineCreateTruncatedLine");

    CFStringRef *kf = (CFStringRef *)dlsym(h, "kCTFontAttributeName");
    CFStringRef *kc = (CFStringRef *)dlsym(h, "kCTForegroundColorAttributeName");
    g_kCTFontAttr = (kf && *kf) ? *kf : CFSTR("NSFont");
    g_kCTColorAttr = (kc && *kc) ? *kc : CFSTR("CTForegroundColor");

    dock_reload_coretext_fonts();
}

/* ---- Global State ---- */

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static dock_tile_t g_tiles[DOCK_MAX_TILES];
static int g_tile_count = 0;
static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_child_exited = 0;

/* Pinned app paths (loaded from / persisted to ~/Library/Preferences/com.apple.dock.plist) */
static char g_pinned_paths[DOCK_MAX_PINNED][256];
static int g_pinned_count = 0;
static int g_prefs_loaded = 0;

/* Rasterized LaunchServices icon cache + CoreUI symbol cache */
static dock_icon_entry_t g_icon_cache[DOCK_ICON_CACHE_SZ];
static uint64_t g_icon_clock = 0;
static dock_sym_entry_t g_sym_cache[DOCK_SYM_CACHE_SZ];

static mach_port_t g_carender = MACH_PORT_NULL;
static CGSConnectionID g_cid = 0;

/* Frosted Dock Pill backdrop window (level 20, tight pill bounds, SLBackdropMaterialDock) */
static CGSWindowID g_pill_wid = 0;
static IOSurfaceRef g_pill_surf = NULL;
static int g_pill_surf_w = 0, g_pill_surf_h = 0;
static int g_pill_x = -1, g_pill_y = -1, g_pill_w = -1, g_pill_h = -1;
static int g_pill_dark_applied = -1;
static int g_pill_family_applied = -1;
static int g_pill_blur_applied = -1;

/* Dock Icon/Separator/Dot transparent overlay window (level 21, NO backdrop material) */
static CGSWindowID g_wid = 0;
static IOSurfaceRef g_surf = NULL;
static int g_surf_w = 0, g_surf_h = 0;

/* Dynamic logical-pt -> pixel Dock geometry (HarmonyMetrics.h, P1-LIVE-4) */
static int g_tile_base_px = DOCK_TILE_BASE;
static int g_tile_gap_px = DOCK_TILE_GAP;
static int g_sep_gap_px = 14;
static int g_pad_x_px = DOCK_PAD_X;
static int g_pill_h_px = DOCK_PILL_H;
static int g_pill_y_local = DOCK_PILL_Y;
static float g_mag_radius_px = DOCK_MAG_RADIUS;
static int g_dock_rect_x = -1, g_dock_rect_y = -1, g_dock_rect_w = -1, g_dock_rect_h = -1;

/* Floating Frosted Tooltip window (level 22, SLBackdropMaterialPopover) */
static CGSWindowID g_tip_wid = 0;
static IOSurfaceRef g_tip_surf = NULL;
static int g_tip_surf_w = TIP_MAX_W, g_tip_surf_h = TIP_MAX_H;
static int g_tip_visible = 0;
static int g_tip_x = -1, g_tip_y = -1, g_tip_w = -1, g_tip_h = -1;
static int g_tip_dark_applied = -1;
static int g_tip_family_applied = -1;
static int g_tip_blur_applied = -1;
static char g_tip_text_applied[128] = "";
static int g_tip_render_w = -1, g_tip_render_h = -1;
static int g_tip_render_dark = -1;
static double g_tip_render_scale = 0.0;
static int g_hover_render_pending = 0;
static int g_hover_render_urgent = 0;
static uint64_t g_last_hover_render_ms = 0;
static uint64_t g_last_rendered_layout_hash = 0;

/* Floating Frosted Context Menu window (level 24, SLBackdropMaterialMenu) */
static CGSWindowID g_ctx_wid = 0;
static IOSurfaceRef g_ctx_surf = NULL;
static int g_ctx_surf_w = CTX_MENU_W, g_ctx_surf_h = CTX_MAX_H;
static int g_ctx_open = 0;
static int g_ctx_x = 0, g_ctx_y = 0, g_ctx_w = CTX_MENU_W, g_ctx_h = 128;
static int g_ctx_tile_idx = -1;
static dock_tile_t g_ctx_target;
static dock_ctx_item_t g_ctx_items[CTX_MAX_ITEMS];
static int g_ctx_item_count = 0;
static int g_ctx_hover_row = -1;

/* Floating Frosted Stack Popup window (level 23, SLBackdropMaterialPopover) */
static CGSWindowID g_stack_wid = 0;
static IOSurfaceRef g_stack_surf = NULL;
static int g_stack_surf_w = STACK_MAX_W, g_stack_surf_h = STACK_MAX_H;
static int g_stack_open = 0;
static dock_tile_kind_t g_stack_kind = DOCK_TILE_STACK_APPS;
static int g_stack_x = 0, g_stack_y = 0, g_stack_w = STACK_MAX_W, g_stack_h = STACK_MAX_H;
static dock_stack_app_t g_stack_apps[DOCK_MAX_STACK_APPS];
static int g_stack_app_count = 0;
static int g_stack_hover_idx = -1;

static int g_disp_w = (int)CA_DEFAULT_DISP_WIDTH;
static int g_disp_h = (int)CA_DEFAULT_DISP_HEIGHT;
static int g_dock_x = 0, g_dock_y = 0, g_dock_w = 0, g_dock_h = DOCK_HEIGHT;
static int g_cur_x = 0, g_cur_y = 0;
static uint64_t g_last_hid_move_ms = 0;
static uint64_t g_last_abs_hid_ms = 0;
static eden_back_buffer_t g_back; /* guarded by g_lock */
static uint32_t g_prev_btn = 0;
static uint64_t g_btn_senders[4];
static uint32_t g_btn_masks[4];
static int g_btn_sender_count = 0;
static int g_ctrl_left = 0, g_ctrl_right = 0;

static int g_hover_idx = -1;
static int g_hover_active = 0;
static int g_hover_local_x = -1;
static int g_press_idx = -1;
static int g_dark_mode = 0;
static int g_last_sls_dark = -1;
static uint32_t g_harmony_family = CUIHarmonyThemeFamilyModern;
static uint32_t g_harmony_accent = CUIHarmonyAccentTeal;
static uint32_t g_harmony_blur = 0;
static int g_harmony_notify_tok = -1;
static int g_server_restart_notify_tok = -1;

/* Launch bounce animation state */
static int g_bounce_active = 0;
static char g_bounce_name[64];
static char g_bounce_path[256];
static uint64_t g_bounce_start_ms = 0;
static int g_bounce_offset_y = 0;

/* Persistent badge table keyed by bundle_id / app_name */
static struct {
    int used;
    char key[64];
    char badge[DOCK_BADGE_MAX];
} g_badges[16];

static int (*g_proc_pidpath_fn)(int pid, void *buffer, uint32_t buffersize) = NULL;

static void on_sig(int sig) {
    (void)sig;
    g_stop = 1;
}

static volatile sig_atomic_t g_child_reap_seq = 0;

static void on_sigchld(int sig) {
    int saved_errno = errno;
    (void)sig;
    int status = 0;
    while (waitpid(-1, &status, WNOHANG) > 0) {
    }
    g_child_reap_seq++;
    g_child_exited = 1;
    errno = saved_errno;
}

static int dock_reap_children(void) {
    int reaped = 0;
    int status = 0;
    g_child_exited = 0;
    while (waitpid(-1, &status, WNOHANG) > 0) {
        g_child_reap_seq++;
        reaped++;
    }
    return reaped;
}

static uint64_t dock_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000LL);
}

/* Forward declarations */
static void dock_rebuild_tiles_locked(const ca_msg_win_list_rep_t *wl);
static void dock_render_locked(void);
static void dock_close_ctx_locked(void);
static void dock_close_stack_locked(void);
static void dock_render_ctx_locked(void);
static void dock_render_stack_locked(void);
static const char *dock_harmony_icon_id(const char *name, const char *bundle_id);

/* ---- Emergency 5x7 fallback font (only used if CoreText unavailable) ---- */
static const uint8_t kFont[96][7] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04},
    {0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00}, {0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00},
    {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04}, {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03},
    {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D}, {0x04, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}, {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08},
    {0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}, {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x08}, {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10},
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}, {0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
    {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}, {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08},
    {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}, {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00},
    {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}, {0x0E, 0x11, 0x01, 0x06, 0x04, 0x00, 0x04},
    {0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E}, {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},
    {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}, {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F},
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F},
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}, {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11},
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11},
    {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}, {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D},
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, {0x0E, 0x11, 0x10, 0x0E, 0x01, 0x11, 0x0E},
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}, {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11},
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04},
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}, {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E},
    {0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01}, {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E},
    {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F},
    {0x08, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F},
    {0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x1E}, {0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E},
    {0x01, 0x01, 0x0F, 0x11, 0x11, 0x11, 0x0F}, {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E},
    {0x06, 0x08, 0x1C, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x0E},
    {0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x11}, {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E},
    {0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C}, {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12},
    {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, {0x00, 0x00, 0x1A, 0x15, 0x15, 0x15, 0x15},
    {0x00, 0x00, 0x1E, 0x11, 0x11, 0x11, 0x11}, {0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E},
    {0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10}, {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x01},
    {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10}, {0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E},
    {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06}, {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D},
    {0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04}, {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A},
    {0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11}, {0x00, 0x00, 0x11, 0x11, 0x0F, 0x01, 0x0E},
    {0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F},
};

/* ---- Premultiplied BGRA 2D Drawing Helpers ---- */

static inline void put_px(uint8_t *base, size_t bpr, int w, int h, int x, int y, uint8_t r,
                          uint8_t g, uint8_t b, uint8_t a) {
    if (x < 0 || y < 0 || x >= w || y >= h || a == 0)
        return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
    if (a == 255) {
        row[x] = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        return;
    }
    uint32_t sr = ((uint32_t)r * a + 127u) / 255u;
    uint32_t sg = ((uint32_t)g * a + 127u) / 255u;
    uint32_t sb = ((uint32_t)b * a + 127u) / 255u;
    uint32_t dst = row[x];
    uint32_t da = (dst >> 24) & 0xFFu;
    if (da == 0) {
        row[x] = ((uint32_t)a << 24) | (sr << 16) | (sg << 8) | sb;
        return;
    }
    uint32_t dr = (dst >> 16) & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = dst & 0xFFu;
    uint32_t ia = 255u - a;
    uint32_t oa = a + (da * ia + 127u) / 255u;
    uint32_t or_ = sr + (dr * ia + 127u) / 255u;
    uint32_t og = sg + (dg * ia + 127u) / 255u;
    uint32_t ob = sb + (db * ia + 127u) / 255u;
    if (oa > 255u)
        oa = 255u;
    if (or_ > 255u)
        or_ = 255u;
    if (og > 255u)
        og = 255u;
    if (ob > 255u)
        ob = 255u;
    row[x] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static inline void blend_premul_px(uint8_t *base, size_t bpr, int w, int h, int x, int y,
                                   uint32_t sr, uint32_t sg, uint32_t sb, uint32_t sa) {
    if (x < 0 || y < 0 || x >= w || y >= h || sa == 0)
        return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
    if (sa == 255u) {
        row[x] = (255u << 24) | (sr << 16) | (sg << 8) | sb;
        return;
    }
    uint32_t dst = row[x];
    uint32_t da = (dst >> 24) & 0xFFu;
    if (da == 0) {
        row[x] = (sa << 24) | (sr << 16) | (sg << 8) | sb;
        return;
    }
    uint32_t dr = (dst >> 16) & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = dst & 0xFFu;
    uint32_t ia = 255u - sa;
    uint32_t oa = sa + (da * ia + 127u) / 255u;
    uint32_t or_ = sr + (dr * ia + 127u) / 255u;
    uint32_t og = sg + (dg * ia + 127u) / 255u;
    uint32_t ob = sb + (db * ia + 127u) / 255u;
    if (oa > 255u)
        oa = 255u;
    if (or_ > 255u)
        or_ = 255u;
    if (og > 255u)
        og = 255u;
    if (ob > 255u)
        ob = 255u;
    row[x] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static void fill_rrect(uint8_t *base, size_t bpr, int w, int h, int rx, int ry, int rw, int rh,
                       int rad, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (rw <= 0 || rh <= 0 || a == 0)
        return;
    if (rad < 0)
        rad = 0;
    if (rad * 2 > rw)
        rad = rw / 2;
    if (rad * 2 > rh)
        rad = rh / 2;
    for (int y = 0; y < rh; y++) {
        for (int x = 0; x < rw; x++) {
            float dx = 0.0f, dy = 0.0f;
            if (x < rad)
                dx = (float)(rad - x);
            else if (x >= rw - rad)
                dx = (float)(x - (rw - rad - 1));
            if (y < rad)
                dy = (float)(rad - y);
            else if (y >= rh - rad)
                dy = (float)(y - (rh - rad - 1));
            if (dx > 0.0f && dy > 0.0f) {
                float d = sqrtf(dx * dx + dy * dy);
                if (d > (float)rad + 0.5f)
                    continue;
                uint8_t pa = a;
                if (d > (float)rad - 0.5f) {
                    float f = (float)rad + 0.5f - d;
                    if (f < 0.0f)
                        f = 0.0f;
                    if (f > 1.0f)
                        f = 1.0f;
                    pa = (uint8_t)((float)a * f);
                }
                put_px(base, bpr, w, h, rx + x, ry + y, r, g, b, pa);
            } else {
                put_px(base, bpr, w, h, rx + x, ry + y, r, g, b, a);
            }
        }
    }
}

static void fill_circle(uint8_t *base, size_t bpr, int w, int h, int cx, int cy, float rad,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int ir = (int)ceilf(rad) + 1;
    for (int y = cy - ir; y <= cy + ir; y++) {
        for (int x = cx - ir; x <= cx + ir; x++) {
            float d = sqrtf((float)((x - cx) * (x - cx) + (y - cy) * (y - cy)));
            if (d <= rad + 0.5f) {
                uint8_t pa = a;
                if (d > rad - 0.5f) {
                    float f = rad + 0.5f - d;
                    if (f < 0.0f)
                        f = 0.0f;
                    if (f > 1.0f)
                        f = 1.0f;
                    pa = (uint8_t)((float)a * f);
                }
                put_px(base, bpr, w, h, x, y, r, g, b, pa);
            }
        }
    }
}

static void draw_text_fallback(uint8_t *base, size_t bpr, int w, int h, int x, int y, const char *s,
                               int scale, uint8_t r, uint8_t g, uint8_t b) {
    if (!s || scale <= 0)
        return;
    int cx = x;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char ch = *p;
        if (ch < 32 || ch > 122)
            ch = '?';
        const uint8_t *rows = kFont[ch - 32];
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
                if (rows[row] & (1u << (4 - col))) {
                    for (int sy = 0; sy < scale; sy++)
                        for (int sx = 0; sx < scale; sx++)
                            put_px(base, bpr, w, h, cx + col * scale + sx, y + row * scale + sy, r,
                                   g, b, 255);
                }
            }
        }
        cx += 6 * scale;
    }
}

/* ---- CoreText Typography Helpers ---- */

static dock_CTLineRef dock_create_ct_line(const char *utf8, dock_CTFontRef font, uint8_t r,
                                          uint8_t g, uint8_t b, uint8_t a, double max_width) {
    dock_init_coretext_once();
    if (!utf8 || !utf8[0] || !font || !p_CTLineCreateWithAttributedString || !p_CTLineDraw)
        return NULL;

    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (!cfStr)
        return NULL;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[4] = {(CGFloat)r / 255.0, (CGFloat)g / 255.0, (CGFloat)b / 255.0,
                        (CGFloat)a / 255.0};
    CGColorRef color = cs ? CGColorCreate(cs, comps) : NULL;
    if (cs)
        CGColorSpaceRelease(cs);

    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, g_kCTFontAttr, font);
    if (color)
        CFDictionarySetValue(attrs, g_kCTColorAttr, color);

    CFAttributedStringRef attrStr = CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs);
    CFRelease(cfStr);
    dock_CTLineRef line = attrStr ? p_CTLineCreateWithAttributedString(attrStr) : NULL;
    if (attrStr)
        CFRelease(attrStr);

    if (line && max_width > 0.0 && p_CTLineGetTypographicBounds && p_CTLineCreateTruncatedLine) {
        double w = p_CTLineGetTypographicBounds(line, NULL, NULL, NULL);
        if (w > max_width) {
            CFStringRef ellStr = CFStringCreateWithCString(kCFAllocatorDefault, "\xE2\x80\xA6",
                                                           kCFStringEncodingUTF8);
            CFAttributedStringRef ellAttr =
                ellStr ? CFAttributedStringCreate(kCFAllocatorDefault, ellStr, attrs) : NULL;
            dock_CTLineRef ellLine = ellAttr ? p_CTLineCreateWithAttributedString(ellAttr) : NULL;
            if (ellLine) {
                dock_CTLineRef trunc =
                    p_CTLineCreateTruncatedLine(line, max_width, DOCK_CT_TRUNCATION_END, ellLine);
                if (trunc) {
                    CFRelease(line);
                    line = trunc;
                }
                CFRelease(ellLine);
            }
            if (ellAttr)
                CFRelease(ellAttr);
            if (ellStr)
                CFRelease(ellStr);
        }
    }

    CFRelease(attrs);
    if (color)
        CGColorRelease(color);
    return line;
}

static double dock_measure_text(const char *utf8, dock_CTFontRef font) {
    dock_init_coretext_once();
    if (!utf8 || !utf8[0])
        return 0.0;
    if (font && p_CTLineCreateWithAttributedString && p_CTLineGetTypographicBounds) {
        dock_CTLineRef line = dock_create_ct_line(utf8, font, 255, 255, 255, 255, 0.0);
        if (line) {
            double w = p_CTLineGetTypographicBounds(line, NULL, NULL, NULL);
            CFRelease(line);
            return w;
        }
    }
    return (double)strlen(utf8) * 6.5;
}

/* Draws crisp CoreText string vertically centered in [box_y, box_y + box_h],
 * aligned left (align=0), center (align=1), or right (align=2) inside [box_x, box_x + box_w]. */
static void dock_draw_ct_text(uint8_t *base, size_t bpr, int W, int H, const char *utf8,
                              dock_CTFontRef font, int box_x, int box_y, int box_w, int box_h,
                              int align, double max_width, uint8_t r, uint8_t g, uint8_t b,
                              uint8_t a) {
    if (!utf8 || !utf8[0])
        return;
    dock_CTLineRef line = dock_create_ct_line(utf8, font, r, g, b, a, max_width);
    if (!line) {
        int tw = (int)strlen(utf8) * 6;
        int tx = (align == 1)   ? box_x + (box_w - tw) / 2
                 : (align == 2) ? box_x + box_w - tw
                                : box_x;
        draw_text_fallback(base, bpr, W, H, tx, box_y + (box_h - 7) / 2, utf8, 1, r, g, b);
        return;
    }

    CGFloat asc = 9.0, desc = 3.0, lead = 0.0;
    double line_w = p_CTLineGetTypographicBounds
                        ? p_CTLineGetTypographicBounds(line, &asc, &desc, &lead)
                        : (double)strlen(utf8) * 6.5;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = cs ? CGBitmapContextCreate(base, (size_t)W, (size_t)H, 8, bpr, cs,
                                                  (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst |
                                                                 kCGBitmapByteOrder32Little))
                          : NULL;
    if (cs)
        CGColorSpaceRelease(cs);

    if (ctx) {
        double tx = (double)box_x;
        if (align == 1)
            tx = (double)box_x + ((double)box_w - line_w) * 0.5;
        else if (align == 2)
            tx = (double)box_x + (double)box_w - line_w;
        if (tx < (double)box_x)
            tx = (double)box_x;
        /* Exact optical vertical centering in Quartz (bottom-left origin) coordinates.
         * Translate the CTM and keep text position at (0,0) because CTLineDraw adds
         * CGContextGetTextPosition to glyph positions before CGContextShowGlyphsAtPositions
         * applies the text matrix, which would otherwise double-translate (tx, cg_y). */
        double box_bottom_cg = (double)H - (double)(box_y + box_h);
        double cap_h = (p_CTFontGetCapHeight && font) ? (double)p_CTFontGetCapHeight(font) : 0.0;
        double cg_y = (cap_h > 0.5)
                          ? (box_bottom_cg + ((double)box_h - cap_h) * 0.5)
                          : (box_bottom_cg + ((double)box_h - ((double)asc + (double)desc)) * 0.5 +
                             (double)desc);
        CGContextTranslateCTM(ctx, (CGFloat)round(tx), (CGFloat)round(cg_y));
        CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
        CGContextSetTextPosition(ctx, 0.0, 0.0);
        p_CTLineDraw(line, ctx);
        CGContextRelease(ctx);
    }
    CFRelease(line);
}

/* ---- CoreUI Vector System Symbol Cache ---- */

static dock_sym_entry_t *dock_load_symbol_locked(const char *sym_name, int pt_size, uint8_t r,
                                                 uint8_t g, uint8_t b, uint8_t a) {
    dock_init_coreui_once();
    if (!sym_name || !sym_name[0] || !p_CUISystemSymbolExists || !p_CUICopyTintedSystemSymbolImage)
        return NULL;

    char key[96];
    snprintf(key, sizeof(key), "%s|%d|%02x%02x%02x%02x", sym_name, pt_size, r, g, b, a);
    int empty = -1;
    for (int i = 0; i < DOCK_SYM_CACHE_SZ; i++) {
        if (g_sym_cache[i].used && strcmp(g_sym_cache[i].key, key) == 0)
            return &g_sym_cache[i];
        if (!g_sym_cache[i].used && empty < 0)
            empty = i;
    }

    CFStringRef cfName =
        CFStringCreateWithCString(kCFAllocatorDefault, sym_name, kCFStringEncodingUTF8);
    if (!cfName)
        return NULL;
    bool exists = p_CUISystemSymbolExists(cfName);
    if (!exists) {
        CFRelease(cfName);
        return NULL;
    }

    double sc =
        (g_backing_scale >= 1.5) ? 2.0 : 2.0; /* always rasterize at 2x for crisp downsampling */
    CGImageRef img =
        p_CUICopyTintedSystemSymbolImage(cfName, (double)pt_size, sc, (double)r / 255.0,
                                         (double)g / 255.0, (double)b / 255.0, (double)a / 255.0);
    CFRelease(cfName);
    if (!img)
        return NULL;

    int dim = (int)CGImageGetWidth(img);
    if (dim <= 0)
        dim = pt_size * 2;
    uint32_t *pix = (uint32_t *)calloc((size_t)dim * (size_t)dim, sizeof(uint32_t));
    if (!pix) {
        CGImageRelease(img);
        return NULL;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        cs ? CGBitmapContextCreate(
                 pix, (size_t)dim, (size_t)dim, 8, (size_t)dim * 4, cs,
                 (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little))
           : NULL;
    if (cs)
        CGColorSpaceRelease(cs);
    if (!ctx) {
        free(pix);
        CGImageRelease(img);
        return NULL;
    }
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)dim, (CGFloat)dim), img);
    CGContextRelease(ctx);
    CGImageRelease(img);

    int slot = (empty >= 0) ? empty : (DOCK_SYM_CACHE_SZ - 1);
    if (g_sym_cache[slot].used && g_sym_cache[slot].pixels)
        free(g_sym_cache[slot].pixels);
    g_sym_cache[slot].used = 1;
    strncpy(g_sym_cache[slot].key, key, sizeof(g_sym_cache[slot].key) - 1);
    g_sym_cache[slot].key[sizeof(g_sym_cache[slot].key) - 1] = '\0';
    g_sym_cache[slot].dim = dim;
    g_sym_cache[slot].pixels = pix;
    return &g_sym_cache[slot];
}

/* ---- Harmony Theme & Appearance Sync (SkyLight + org.edenos.harmony.themeChanged) ---- */

static void dock_get_accent_rgb(uint8_t *out_r, uint8_t *out_g, uint8_t *out_b) {
    double r = 0.059, g = 0.463, b = 0.431, a = 1.0;
    dock_init_coreui_once();
    if (p_CUIHarmonyThemeGetAccentColor) {
        CUIHarmonyAppearance app =
            g_dark_mode ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
        (void)p_CUIHarmonyThemeGetAccentColor((CUIHarmonyAccent)g_harmony_accent, app, true, &r, &g,
                                              &b, &a);
    }
    if (out_r)
        *out_r = (uint8_t)(r * 255.0 + 0.5);
    if (out_g)
        *out_g = (uint8_t)(g * 255.0 + 0.5);
    if (out_b)
        *out_b = (uint8_t)(b * 255.0 + 0.5);
}

static int dock_query_sls_dark_mode(void) {
    if (g_carender == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_comp_stats_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_COMP_STATS;
    int dark = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 1500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_comp_stats_rep_t rep;
            unsigned char raw[256];
        } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     1500, MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.status == 0) {
            dark = rbuf.rep.dark_mode ? 1 : 0;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return dark;
}

static int dock_read_global_plist_dark_mode(void) {
    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    char path[512];
    snprintf(path, sizeof(path), "%s/Library/Preferences/.GlobalPreferences.plist", home);

    struct stat st;
    static int s_cached = -1;
    static time_t s_mtime = 0;
    static off_t s_size = -1;
    if (stat(path, &st) != 0) {
        s_cached = 0;
        s_mtime = 0;
        s_size = -1;
        return 0;
    }
    if (s_cached >= 0 && st.st_mtime == s_mtime && st.st_size == s_size)
        return s_cached;

    int dark = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSDictionary *dict =
        [NSDictionary dictionaryWithContentsOfFile:[NSString stringWithUTF8String:path]];
    id style = [dict objectForKey:@"AppleInterfaceStyle"];
    if ([style isKindOfClass:[NSString class]] &&
        [(NSString *)style caseInsensitiveCompare:@"Dark"] == NSOrderedSame) {
        dark = 1;
    }
    [pool release];
    s_cached = dark;
    s_mtime = st.st_mtime;
    s_size = st.st_size;
    return dark;
}

static int dock_sync_harmony_state(int *out_dark, uint32_t *out_family, uint32_t *out_accent,
                                   uint32_t *out_blur) {
    int sls_dark = dock_query_sls_dark_mode();
    int plist_dark = dock_read_global_plist_dark_mode();
    int dark = ((sls_dark > 0) || (plist_dark > 0)) ? 1 : 0;
    uint32_t fam = g_harmony_family;
    uint32_t acc = g_harmony_accent;
    uint32_t blur = g_harmony_blur;
    if (g_cid != 0) {
        SLHarmonyPreferences hp;
        memset(&hp, 0, sizeof(hp));
        if (SLSGetHarmonyPreferences(g_cid, &hp) == kSLSErrorSuccess) {
            fam = hp.theme_family;
            acc = hp.accent_color;
            blur = hp.enable_backdrop_blur ? 1u : 0u;
        }
    }
    int changed = (dark != g_dark_mode || fam != g_harmony_family || acc != g_harmony_accent ||
                   blur != g_harmony_blur);
    if (out_dark)
        *out_dark = dark;
    if (out_family)
        *out_family = fam;
    if (out_accent)
        *out_accent = acc;
    if (out_blur)
        *out_blur = blur;
    return changed;
}

static void dock_theme_changed_cb(CFNotificationCenterRef center, void *observer,
                                  CFNotificationName name, const void *object,
                                  CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)name;
    (void)object;
    (void)userInfo;
    int dark = g_dark_mode;
    uint32_t fam = g_harmony_family, acc = g_harmony_accent, blur = g_harmony_blur;
    (void)dock_sync_harmony_state(&dark, &fam, &acc, &blur);
    g_last_sls_dark = dark;
    pthread_mutex_lock(&g_lock);
    g_dark_mode = dark;
    g_harmony_family = fam;
    g_harmony_accent = acc;
    g_harmony_blur = blur;
    dock_render_locked();
    if (g_ctx_open)
        dock_render_ctx_locked();
    if (g_stack_open)
        dock_render_stack_locked();
    pthread_mutex_unlock(&g_lock);
    fprintf(stderr, "DOCK: Harmony theme updated dark=%d family=%u accent=%u blur=%u\n", dark, fam,
            acc, blur);
}

/* ---- High-Res App Icons via LaunchServices (LSCopyIconForBundleURLWithInfo) ---- */

static dock_icon_entry_t *dock_load_icon_locked(const char *app_path) {
    if (!app_path || app_path[0] == '\0')
        return NULL;
    g_icon_clock++;
    int empty_slot = -1;
    int lru_slot = 0;
    uint64_t lru_clock = UINT64_MAX;
    for (int i = 0; i < DOCK_ICON_CACHE_SZ; i++) {
        if (g_icon_cache[i].used && strcmp(g_icon_cache[i].path, app_path) == 0) {
            g_icon_cache[i].last_use = g_icon_clock;
            return &g_icon_cache[i];
        }
        if (!g_icon_cache[i].used && empty_slot < 0)
            empty_slot = i;
        if (g_icon_cache[i].used && g_icon_cache[i].last_use < lru_clock) {
            lru_clock = g_icon_cache[i].last_use;
            lru_slot = i;
        }
    }

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app_path, (CFIndex)strlen(app_path), true);
    if (!url)
        return NULL;

    LSIconResolveInfo info;
    memset(&info, 0, sizeof(info));
    CGImageRef cgImg = (CGImageRef)LSCopyIconForBundleURLWithInfo(url, 64.0, 2.0, &info);
    CFRelease(url);
    if (!cgImg)
        return NULL;

    int slot = (empty_slot >= 0) ? empty_slot : lru_slot;
    dock_icon_entry_t *e = &g_icon_cache[slot];
    memset(e, 0, sizeof(*e));

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        cs ? CGBitmapContextCreate(
                 e->pixels, DOCK_ICON_TEX_DIM, DOCK_ICON_TEX_DIM, 8, DOCK_ICON_TEX_DIM * 4, cs,
                 (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little))
           : NULL;
    if (cs)
        CGColorSpaceRelease(cs);
    if (!ctx) {
        CGImageRelease(cgImg);
        return NULL;
    }

    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(
        ctx, CGRectMake(0, 0, (CGFloat)DOCK_ICON_TEX_DIM, (CGFloat)DOCK_ICON_TEX_DIM), cgImg);
    CGContextRelease(ctx);
    CGImageRelease(cgImg);

    /* Verify rendered icon has non-empty alpha */
    int non_empty = 0;
    for (int i = 0; i < DOCK_ICON_TEX_DIM * DOCK_ICON_TEX_DIM; i++) {
        if ((e->pixels[i] >> 24) & 0xFFu) {
            non_empty = 1;
            break;
        }
    }
    if (!non_empty)
        return NULL;

    e->used = 1;
    strncpy(e->path, app_path, sizeof(e->path) - 1);
    e->source_kind = (int)info.sourceKind;
    e->last_use = g_icon_clock;
    return e;
}

static void dock_blit_premul_scaled(uint8_t *base, size_t bpr, int W, int H, const uint32_t *src,
                                    int sw, int sh, int dx0, int dy0, int dw, int dh) {
    if (!src || dw <= 0 || dh <= 0)
        return;
    for (int y = 0; y < dh; y++) {
        float fy = ((float)y + 0.5f) * (float)sh / (float)dh - 0.5f;
        int y0 = (int)floorf(fy);
        int y1 = y0 + 1;
        float wy = fy - (float)y0;
        if (y0 < 0)
            y0 = 0;
        if (y1 >= sh)
            y1 = sh - 1;
        for (int x = 0; x < dw; x++) {
            float fx = ((float)x + 0.5f) * (float)sw / (float)dw - 0.5f;
            int x0 = (int)floorf(fx);
            int x1 = x0 + 1;
            float wx = fx - (float)x0;
            if (x0 < 0)
                x0 = 0;
            if (x1 >= sw)
                x1 = sw - 1;

            uint32_t p00 = src[y0 * sw + x0];
            uint32_t p10 = src[y0 * sw + x1];
            uint32_t p01 = src[y1 * sw + x0];
            uint32_t p11 = src[y1 * sw + x1];

            float w00 = (1.0f - wx) * (1.0f - wy);
            float w10 = wx * (1.0f - wy);
            float w01 = (1.0f - wx) * wy;
            float w11 = wx * wy;

            float fa = ((p00 >> 24) & 0xFFu) * w00 + ((p10 >> 24) & 0xFFu) * w10 +
                       ((p01 >> 24) & 0xFFu) * w01 + ((p11 >> 24) & 0xFFu) * w11;
            if (fa < 0.5f)
                continue;

            float fr = ((p00 >> 16) & 0xFFu) * w00 + ((p10 >> 16) & 0xFFu) * w10 +
                       ((p01 >> 16) & 0xFFu) * w01 + ((p11 >> 16) & 0xFFu) * w11;
            float fg = ((p00 >> 8) & 0xFFu) * w00 + ((p10 >> 8) & 0xFFu) * w10 +
                       ((p01 >> 8) & 0xFFu) * w01 + ((p11 >> 8) & 0xFFu) * w11;
            float fb = (p00 & 0xFFu) * w00 + (p10 & 0xFFu) * w10 + (p01 & 0xFFu) * w01 +
                       (p11 & 0xFFu) * w11;

            uint32_t r = (uint32_t)(fr + 0.5f);
            uint32_t g = (uint32_t)(fg + 0.5f);
            uint32_t b = (uint32_t)(fb + 0.5f);
            uint32_t a = (uint32_t)(fa + 0.5f);
            if (a > 255u)
                a = 255u;
            if (r > a)
                r = a;
            if (g > a)
                g = a;
            if (b > a)
                b = a;
            blend_premul_px(base, bpr, W, H, dx0 + x, dy0 + y, r, g, b, a);
        }
    }
}

/* ---- SkyLightServer IPC helpers ---- */

static IOSurfaceRef dock_create_surface(int w, int h) {
    int bpe = 4, bpr = w * bpe, pf = (int)0x42475241;
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nW = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef nH = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef nBPE = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
    CFNumberRef nPF = CFNumberCreate(NULL, kCFNumberIntType, &pf);
    CFDictionarySetValue(props, kIOSurfaceWidth, nW);
    CFDictionarySetValue(props, kIOSurfaceHeight, nH);
    CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
    CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
    CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(nW);
    CFRelease(nH);
    CFRelease(nBPE);
    CFRelease(nBPR);
    CFRelease(nPF);
    CFRelease(props);
    return s;
}

static void dock_clear_surface(IOSurfaceRef surf) {
    if (!surf)
        return;
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS)
        return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    size_t h = IOSurfaceGetHeight(surf);
    memset(base, 0, bpr * h);
    IOSurfaceUnlock(surf, 0, NULL);
}

static void dock_set_window_bounds(CGSWindowID wid, int x, int y, int w, int h) {
    if (wid == 0 || w <= 0 || h <= 0)
        return;
    CGRect localR = CGRectMake(0, 0, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&localR, &rgn) == kSLSErrorSuccess && rgn) {
        (void)SLSSetWindowShape(g_cid, wid, (float)x, (float)y, rgn);
        SLSReleaseRegion(rgn);
    }
}

static int dock_sls_set_surface(uint32_t wid, IOSurfaceRef surf) {
    mach_port_t sport = IOSurfaceCreateMachPort(surf);
    if (sport == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), sport);
        return -1;
    }
    ca_msg_win_set_surface_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                           MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_SURFACE;
    req.body.msgh_descriptor_count = 1;
    req.surface_port.name = sport;
    req.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.wid = wid;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     2500, MACH_PORT_NULL) == KERN_SUCCESS)
            rc = rbuf.rep.status;
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), sport);
    return rc;
}

static void dock_sls_set_attrs(uint32_t wid, uint32_t mask, int32_t level, uint32_t opaque) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_set_attrs_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_ATTRS;
    req.wid = wid;
    req.mask = mask;
    req.level = level;
    req.opaque = opaque;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                       2500, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

static void dock_sls_flush(uint32_t wid, int w, int h) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_flush_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_FLUSH;
    req.wid = wid;
    req.dirty_w = w;
    req.dirty_h = h;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                       2500, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

/* Window-ID -> (PID, app_name) owner cache populated from CA_MSG_WM_QUERY.
 * AppKit client-side-decorated windows omit SLSSetWindowTitle so wi->title is empty;
 * tracking focused_wid -> (active_pid, active_app) groups them accurately under their app. */
#define DOCK_WID_OWNER_MAX 64
typedef struct dock_wid_owner {
    uint32_t wid;
    pid_t pid;
    char app_name[CA_TITLE_MAX];
} dock_wid_owner_t;

static pthread_mutex_t g_owner_lock = PTHREAD_MUTEX_INITIALIZER;
static dock_wid_owner_t g_wid_owners[DOCK_WID_OWNER_MAX];

static void dock_owner_record(uint32_t wid, pid_t pid, const char *app_name) {
    if (wid == 0 || (pid <= 0 && (!app_name || !app_name[0])))
        return;
    pthread_mutex_lock(&g_owner_lock);
    int slot = -1;
    for (int i = 0; i < DOCK_WID_OWNER_MAX; i++) {
        if (g_wid_owners[i].wid == wid) {
            slot = i;
            break;
        }
        if (g_wid_owners[i].wid == 0 && slot < 0)
            slot = i;
    }
    if (slot < 0)
        slot = DOCK_WID_OWNER_MAX - 1;
    g_wid_owners[slot].wid = wid;
    if (pid > 0)
        g_wid_owners[slot].pid = pid;
    if (app_name && app_name[0]) {
        strncpy(g_wid_owners[slot].app_name, app_name, sizeof(g_wid_owners[slot].app_name) - 1);
        g_wid_owners[slot].app_name[sizeof(g_wid_owners[slot].app_name) - 1] = '\0';
    }
    pthread_mutex_unlock(&g_owner_lock);
}

static int dock_owner_lookup(uint32_t wid, pid_t *out_pid, char *out_app, size_t out_sz) {
    if (out_pid)
        *out_pid = 0;
    if (out_app && out_sz > 0)
        out_app[0] = '\0';
    if (wid == 0)
        return 0;
    int found = 0;
    pthread_mutex_lock(&g_owner_lock);
    for (int i = 0; i < DOCK_WID_OWNER_MAX; i++) {
        if (g_wid_owners[i].wid == wid) {
            if (out_pid)
                *out_pid = g_wid_owners[i].pid;
            if (out_app && out_sz > 0) {
                strncpy(out_app, g_wid_owners[i].app_name, out_sz - 1);
                out_app[out_sz - 1] = '\0';
            }
            found = 1;
            break;
        }
    }
    pthread_mutex_unlock(&g_owner_lock);
    return found;
}

static void dock_owner_prune(const ca_msg_win_list_rep_t *wl) {
    if (!wl)
        return;
    pthread_mutex_lock(&g_owner_lock);
    for (int i = 0; i < DOCK_WID_OWNER_MAX; i++) {
        if (g_wid_owners[i].wid == 0)
            continue;
        int alive = 0;
        for (uint32_t j = 0; j < wl->count; j++) {
            if (wl->wins[j].wid == g_wid_owners[i].wid) {
                alive = 1;
                break;
            }
        }
        if (!alive)
            memset(&g_wid_owners[i], 0, sizeof(g_wid_owners[i]));
    }
    pthread_mutex_unlock(&g_owner_lock);
}

static void dock_sls_poll_active_owner(void) {
    if (g_carender == MACH_PORT_NULL)
        return;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_wm_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WM_QUERY;
    req.wid = 0;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 1500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_wm_query_rep_t rep;
            unsigned char raw[4096];
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     1500, MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.header.msgh_id == CA_MSG_WM_QUERY + 100 && rbuf.rep.status == 0) {
            if (rbuf.rep.focused_wid != 0 &&
                (rbuf.rep.active_pid > 0 || rbuf.rep.active_app[0] != '\0')) {
                const char *aname =
                    rbuf.rep.active_app[0] ? rbuf.rep.active_app : rbuf.rep.active_title;
                dock_owner_record(rbuf.rep.focused_wid, (pid_t)rbuf.rep.active_pid, aname);
            }
        }
    }
    mach_port_destroy(mach_task_self(), reply);
}

static int dock_sls_win_list(ca_msg_win_list_rep_t *out) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_list_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_LIST;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        struct {
            ca_msg_win_list_rep_t rep;
            mach_msg_trailer_t trailer;
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     2500, MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.header.msgh_id == CA_MSG_WIN_LIST + 100 && rbuf.rep.status == 0) {
            *out = rbuf.rep;
            rc = 0;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    if (rc == 0)
        dock_sls_poll_active_owner();
    return rc;
}

static int dock_sls_activate(uint32_t wid, const char *title) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_activate_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_ACTIVATE;
    req.wid = wid;
    req.unminimize = 1;
    if (title)
        strncpy(req.title, title, CA_TITLE_MAX - 1);
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_activate_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     2500, MACH_PORT_NULL) == KERN_SUCCESS)
            rc = rbuf.rep.status;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

/* ---- Process PID / Bundle Resolution via sysctl(KERN_PROC_ALL) ---- */

static pid_t dock_find_pid_for_app(const char *app_name, const char *exec_name,
                                   char *out_bundle_path, size_t out_sz) {
    if (out_bundle_path && out_sz > 0)
        out_bundle_path[0] = '\0';
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return 0;
    sz += sz / 8 + sizeof(struct kinfo_proc) * 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs)
        return 0;
    if (sysctl(mib, 3, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    int count = (int)(sz / sizeof(struct kinfo_proc));
    pid_t my_pid = getpid();
    pid_t found = 0;

    for (int i = 0; i < count; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || p == my_pid || procs[i].kp_proc.p_stat == SZOMB)
            continue;
        const char *comm = procs[i].kp_proc.p_comm;
        char pbuf[PATH_MAX];
        pbuf[0] = '\0';
        int have_path = (g_proc_pidpath_fn && g_proc_pidpath_fn((int)p, pbuf, sizeof(pbuf)) > 0);
        const char *exe_base = NULL;
        if (have_path) {
            const char *slash = strrchr(pbuf, '/');
            exe_base = slash ? (slash + 1) : pbuf;
        }
        const char *candidate = (exe_base && exe_base[0]) ? exe_base : comm;
        if (!candidate || !candidate[0])
            continue;

        int match = 0;
        if (exec_name && exec_name[0]) {
            if (strcasecmp(candidate, exec_name) == 0)
                match = 1;
        } else if (app_name && app_name[0]) {
            if (strcasecmp(candidate, app_name) == 0)
                match = 1;
        }
        if (match) {
            found = p;
            if (out_bundle_path && out_sz > 0 && have_path) {
                char *cm = strstr(pbuf, ".app/Contents/");
                if (cm) {
                    size_t blen = (size_t)(cm - pbuf) + 4;
                    if (blen < out_sz) {
                        memcpy(out_bundle_path, pbuf, blen);
                        out_bundle_path[blen] = '\0';
                    }
                }
            }
            break;
        }
    }
    free(procs);
    return found;
}

/* ---- Dock Pinned Apps Persistence (~/Library/Preferences/com.apple.dock.plist) ---- */

static void dock_prefs_path(char *buf, size_t sz) {
    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    snprintf(buf, sz, "%s/Library/Preferences/com.apple.dock.plist", home);
}

static void dock_save_prefs_locked(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    char ppath[512];
    dock_prefs_path(ppath, sizeof(ppath));

    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    char dir1[512], dir2[512];
    snprintf(dir1, sizeof(dir1), "%s/Library", home);
    snprintf(dir2, sizeof(dir2), "%s/Library/Preferences", home);
    mkdir(dir1, 0755);
    mkdir(dir2, 0755);

    NSMutableArray *arr = [NSMutableArray arrayWithCapacity:(NSUInteger)g_pinned_count];
    for (int i = 0; i < g_pinned_count; i++) {
        NSString *path = [NSString stringWithUTF8String:g_pinned_paths[i]];
        NSString *urlStr = [NSString stringWithFormat:@"file://%@", path];
        NSDictionary *fileData = [NSDictionary
            dictionaryWithObjectsAndKeys:urlStr, @"_CFURLString", [NSNumber numberWithInt:15],
                                         @"_CFURLStringType", nil];
        NSDictionary *tileData = [NSDictionary
            dictionaryWithObjectsAndKeys:fileData, @"file-data",
                                         [[path lastPathComponent] stringByDeletingPathExtension],
                                         @"file-label", nil];
        NSDictionary *entry = [NSDictionary
            dictionaryWithObjectsAndKeys:tileData, @"tile-data", @"file-tile", @"tile-type", nil];
        [arr addObject:entry];
    }
    NSDictionary *plist = [NSDictionary
        dictionaryWithObjectsAndKeys:arr, @"persistent-apps", [NSNumber numberWithBool:YES],
                                     @"magnification", [NSNumber numberWithInt:DOCK_TILE_BASE],
                                     @"tilesize", nil];
    NSString *nsPath = [NSString stringWithUTF8String:ppath];
    BOOL ok = [plist writeToFile:nsPath atomically:YES];
    fprintf(stderr, "DOCK: saved com.apple.dock.plist path=%s pins=%d ok=%d\n", ppath,
            g_pinned_count, (int)ok);
    [pool release];
}

static void dock_normalize_path(const char *in, char *out, size_t out_sz) {
    if (!out || out_sz == 0)
        return;
    out[0] = '\0';
    if (!in || !in[0])
        return;
    char resolved[PATH_MAX];
    const char *src = in;
    if (realpath(in, resolved) != NULL)
        src = resolved;
    strncpy(out, src, out_sz - 1);
    out[out_sz - 1] = '\0';
    size_t len = strlen(out);
    while (len > 1 && out[len - 1] == '/')
        out[--len] = '\0';
}

static int dock_resolve_app_exec_path(const char *app_path, const char *exec_name, char *out_norm,
                                      size_t out_sz) {
    if (!app_path || !app_path[0] || !out_norm || out_sz == 0)
        return 0;
    out_norm[0] = '\0';
    char raw_target[PATH_MAX];
    raw_target[0] = '\0';
    size_t alen = strlen(app_path);
    int is_bundle = (alen > 4 && strcasecmp(app_path + alen - 4, ".app") == 0);
    if (!is_bundle) {
        char macos_dir[PATH_MAX];
        snprintf(macos_dir, sizeof(macos_dir), "%s/Contents/MacOS", app_path);
        if (access(macos_dir, F_OK) == 0)
            is_bundle = 1;
    }
    if (is_bundle) {
        char exe_buf[256];
        exe_buf[0] = '\0';
        if (exec_name && exec_name[0]) {
            strncpy(exe_buf, exec_name, sizeof(exe_buf) - 1);
            exe_buf[sizeof(exe_buf) - 1] = '\0';
        } else {
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            NSString *plistPath = [NSString stringWithFormat:@"%s/Contents/Info.plist", app_path];
            NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];
            NSString *cfExe = [info objectForKey:@"CFBundleExecutable"];
            if ([cfExe isKindOfClass:[NSString class]] && [cfExe length] > 0) {
                const char *u = [cfExe UTF8String];
                if (u && u[0]) {
                    strncpy(exe_buf, u, sizeof(exe_buf) - 1);
                    exe_buf[sizeof(exe_buf) - 1] = '\0';
                }
            }
            [pool release];
            if (!exe_buf[0]) {
                const char *slash = strrchr(app_path, '/');
                const char *base = slash ? (slash + 1) : app_path;
                strncpy(exe_buf, base, sizeof(exe_buf) - 1);
                exe_buf[sizeof(exe_buf) - 1] = '\0';
                size_t blen = strlen(exe_buf);
                if (blen > 4 && strcasecmp(exe_buf + blen - 4, ".app") == 0)
                    exe_buf[blen - 4] = '\0';
            }
        }
        if (!exe_buf[0])
            return 0;
        snprintf(raw_target, sizeof(raw_target), "%s/Contents/MacOS/%s", app_path, exe_buf);
    } else {
        snprintf(raw_target, sizeof(raw_target), "%s", app_path);
    }
    dock_normalize_path(raw_target, out_norm, out_sz);
    return out_norm[0] != '\0';
}

/* Returns 1 if pid's executable path matches app_path, 0 if it definitely belongs
 * to a different executable, or -1 if either path cannot be resolved. */
static int dock_pid_matches_app_path(pid_t pid, const char *app_path, const char *exec_name) {
    if (pid <= 1 || !app_path || !app_path[0] || !g_proc_pidpath_fn)
        return -1;
    char norm_target[PATH_MAX];
    if (!dock_resolve_app_exec_path(app_path, exec_name, norm_target, sizeof(norm_target)))
        return -1;
    char pbuf[PATH_MAX];
    if (g_proc_pidpath_fn((int)pid, pbuf, sizeof(pbuf)) <= 0)
        return -1;
    char norm_proc[PATH_MAX];
    dock_normalize_path(pbuf, norm_proc, sizeof(norm_proc));
    if (!norm_proc[0])
        return -1;
    return (strcmp(norm_proc, norm_target) == 0) ? 1 : 0;
}

static int dock_collect_pids_for_app_path(const char *app_path, const char *exec_name,
                                          int include_pre_restart, pid_t *out_pids, int max_pids) {
    if (!app_path || !app_path[0] || !g_proc_pidpath_fn || !out_pids || max_pids <= 0)
        return 0;
    char norm_target[PATH_MAX];
    if (!dock_resolve_app_exec_path(app_path, exec_name, norm_target, sizeof(norm_target)))
        return 0;

    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return 0;
    sz += sz / 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs)
        return 0;
    if (sysctl(mib, 4, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    size_t count = sz / sizeof(struct kinfo_proc);
    pid_t my_pid = getpid();
    /* Locate the current SkyLightServer's start time so callers that exclude
     * pre-restart apps (whose Mach 40202 connection is dead) do not route
     * reopenApplication to an instance that cannot show a window. */
    struct timeval sky_start = {0, 0};
    int has_sky_start = 0;
    if (!include_pre_restart) {
        for (size_t i = 0; i < count; i++) {
            if (procs[i].kp_proc.p_stat == SZOMB)
                continue;
            if (strcmp(procs[i].kp_proc.p_comm, "SkyLightServer") == 0) {
                struct timeval st = procs[i].kp_proc.p_starttime;
                if ((st.tv_sec > 0 || st.tv_usec > 0) &&
                    (!has_sky_start || st.tv_sec > sky_start.tv_sec ||
                     (st.tv_sec == sky_start.tv_sec && st.tv_usec > sky_start.tv_usec))) {
                    sky_start = st;
                    has_sky_start = 1;
                }
            }
        }
    }
    int found = 0;
    for (size_t i = 0; i < count && found < max_pids; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || p == my_pid)
            continue;
        if (procs[i].kp_proc.p_stat == SZOMB)
            continue;
        if (has_sky_start) {
            struct timeval st = procs[i].kp_proc.p_starttime;
            if ((st.tv_sec > 0 || st.tv_usec > 0) &&
                (st.tv_sec < sky_start.tv_sec ||
                 (st.tv_sec == sky_start.tv_sec && st.tv_usec < sky_start.tv_usec))) {
                continue;
            }
        }
        char pbuf[PATH_MAX];
        if (g_proc_pidpath_fn((int)p, pbuf, sizeof(pbuf)) <= 0)
            continue;
        char norm_proc[PATH_MAX];
        dock_normalize_path(pbuf, norm_proc, sizeof(norm_proc));
        if (norm_proc[0] && strcmp(norm_proc, norm_target) == 0) {
            out_pids[found++] = p;
        }
    }
    free(procs);
    return found;
}

static pid_t dock_find_pid_for_app_path(const char *app_path, const char *exec_name) {
    pid_t found = 0;
    return dock_collect_pids_for_app_path(app_path, exec_name, 0, &found, 1) > 0 ? found : 0;
}

/* Mark pinned tiles whose app process survived a SkyLightServer restart (and thus
 * currently has no window in wl->wins) as running so the process stays visible
 * (running dot) and quittable via the Dock context menu without ever killing it. */
static void dock_mark_surviving_pinned_tiles_locked(void) {
    if (!g_proc_pidpath_fn)
        return;
    int need_scan = 0;
    char norm_targets[DOCK_MAX_TILES][PATH_MAX];
    for (int i = 0; i < g_tile_count; i++) {
        norm_targets[i][0] = '\0';
        if (g_tiles[i].kind != DOCK_TILE_PINNED || g_tiles[i].is_running || !g_tiles[i].app_path[0])
            continue;
        if (dock_resolve_app_exec_path(g_tiles[i].app_path, g_tiles[i].exec_name, norm_targets[i],
                                       sizeof(norm_targets[i]))) {
            need_scan = 1;
        }
    }
    if (!need_scan)
        return;

    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return;
    sz += sz / 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs)
        return;
    if (sysctl(mib, 4, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return;
    }
    size_t count = sz / sizeof(struct kinfo_proc);
    pid_t my_pid = getpid();
    for (size_t i = 0; i < count; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || p == my_pid || procs[i].kp_proc.p_stat == SZOMB)
            continue;
        char pbuf[PATH_MAX];
        if (g_proc_pidpath_fn((int)p, pbuf, sizeof(pbuf)) <= 0)
            continue;
        char norm_proc[PATH_MAX];
        dock_normalize_path(pbuf, norm_proc, sizeof(norm_proc));
        if (!norm_proc[0])
            continue;
        for (int j = 0; j < g_tile_count; j++) {
            if (!norm_targets[j][0] || g_tiles[j].is_running)
                continue;
            if (strcmp(norm_proc, norm_targets[j]) == 0) {
                g_tiles[j].is_running = 1;
                if (g_tiles[j].pid <= 1)
                    g_tiles[j].pid = p;
                break;
            }
        }
    }
    free(procs);
}

static void dock_add_pin_path_locked(const char *path) {
    if (!path || !path[0] || g_pinned_count >= DOCK_MAX_PINNED)
        return;
    char norm[256];
    dock_normalize_path(path, norm, sizeof(norm));
    if (!norm[0])
        return;
    for (int i = 0; i < g_pinned_count; i++) {
        if (strcmp(g_pinned_paths[i], norm) == 0)
            return;
    }
    strncpy(g_pinned_paths[g_pinned_count], norm, sizeof(g_pinned_paths[0]) - 1);
    g_pinned_paths[g_pinned_count][sizeof(g_pinned_paths[0]) - 1] = '\0';
    g_pinned_count++;
}

static int dock_remove_pin_path_locked(const char *path) {
    if (!path || !path[0])
        return 0;
    char norm[256];
    dock_normalize_path(path, norm, sizeof(norm));
    int removed = 0;
    for (int i = 0; i < g_pinned_count;) {
        if (strcmp(g_pinned_paths[i], norm) == 0 || strcmp(g_pinned_paths[i], path) == 0) {
            for (int j = i; j + 1 < g_pinned_count; j++)
                memcpy(g_pinned_paths[j], g_pinned_paths[j + 1], sizeof(g_pinned_paths[0]));
            g_pinned_count--;
            removed = 1;
        } else {
            i++;
        }
    }
    return removed;
}

static int cmp_cstr(const void *a, const void *b) {
    return strcasecmp((const char *)a, (const char *)b);
}

static int dock_str_has_prefix_ci(const char *s, const char *prefix) {
    if (!s || !prefix)
        return 0;
    size_t plen = strlen(prefix);
    return strncasecmp(s, prefix, plen) == 0;
}

static int dock_str_has_suffix_ci(const char *s, const char *suffix) {
    if (!s || !suffix)
        return 0;
    size_t slen = strlen(s), suflen = strlen(suffix);
    if (slen < suflen)
        return 0;
    return strcasecmp(s + slen - suflen, suffix) == 0;
}

static int dock_show_test_harnesses_enabled(void) {
    const char *env = getenv("DOCK_SHOW_TEST_HARNESSES");
    return (env != NULL && strcmp(env, "1") == 0);
}

/* Returns 1 when an app bundle is an internal EdenOS test/gate harness that
 * should be hidden from default Dock auto-pinning and /Applications stack
 * enumeration unless DOCK_SHOW_TEST_HARNESSES=1 or explicitly pinned in plist. */
static int dock_is_internal_test_harness(const char *name, const char *bundle_id) {
    if (dock_show_test_harnesses_enabled())
        return 0;

    char base[128];
    base[0] = '\0';
    if (name && name[0]) {
        strncpy(base, name, sizeof(base) - 1);
        base[sizeof(base) - 1] = '\0';
        size_t len = strlen(base);
        if (len > 4 && strcasecmp(base + len - 4, ".app") == 0)
            base[len - 4] = '\0';
    }

    if (base[0]) {
        static const char *const kExactHarnesses[] = {"HBStatusApp",
                                                      "HB-L5-StoryboardGate",
                                                      "HBPhase4Cocoa",
                                                      "WMAlpha",
                                                      "WMBeta",
                                                      "DockProbeApp",
                                                      NULL};
        for (int i = 0; kExactHarnesses[i] != NULL; i++) {
            if (strcasecmp(base, kExactHarnesses[i]) == 0)
                return 1;
        }
        if (dock_str_has_prefix_ci(base, "HB-") || dock_str_has_prefix_ci(base, "HBPhase") ||
            dock_str_has_prefix_ci(base, "HBStatus") || dock_str_has_prefix_ci(base, "EdenTest") ||
            dock_str_has_prefix_ci(base, "EdenProbe")) {
            return 1;
        }
        if (dock_str_has_suffix_ci(base, "Gate") || dock_str_has_suffix_ci(base, "Probe") ||
            dock_str_has_suffix_ci(base, "ProbeApp") || dock_str_has_suffix_ci(base, "Harness") ||
            dock_str_has_suffix_ci(base, "TestApp")) {
            return 1;
        }
    }

    if (bundle_id && bundle_id[0]) {
        if (strcasestr(bundle_id, "hbstatus") != NULL || strcasestr(bundle_id, "hbphase") != NULL ||
            strcasestr(bundle_id, "storyboardgate") != NULL ||
            strcasestr(bundle_id, "wmalpha") != NULL || strcasestr(bundle_id, "wmbeta") != NULL ||
            strcasestr(bundle_id, "dockprobe") != NULL || strcasestr(bundle_id, ".gate") != NULL ||
            strcasestr(bundle_id, ".probe") != NULL || strcasestr(bundle_id, ".harness") != NULL ||
            strcasestr(bundle_id, ".test.") != NULL || dock_str_has_suffix_ci(bundle_id, ".test")) {
            return 1;
        }
    }
    return 0;
}

static int dock_app_bundle_is_test_harness(const char *app_path, const char *entry_name) {
    if (dock_show_test_harnesses_enabled())
        return 0;
    if (dock_is_internal_test_harness(entry_name, NULL))
        return 1;
    if (!app_path || !app_path[0])
        return 0;

    int is_harness = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *nsPath = [NSString stringWithUTF8String:app_path];
    NSDictionary *info =
        nsPath ? [NSDictionary dictionaryWithContentsOfFile:
                                   [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"]]
               : nil;
    NSString *bid = [info objectForKey:@"CFBundleIdentifier"];
    NSString *bname = [info objectForKey:@"CFBundleName"];
    const char *bid_c = [bid isKindOfClass:[NSString class]] ? [bid UTF8String] : NULL;
    const char *bname_c = [bname isKindOfClass:[NSString class]] ? [bname UTF8String] : entry_name;
    if (dock_is_internal_test_harness(bname_c, bid_c))
        is_harness = 1;
    [pool release];
    return is_harness;
}

static void dock_init_pinned_apps_locked(void) {
    if (g_prefs_loaded)
        return;
    g_prefs_loaded = 1;
    g_pinned_count = 0;

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    char ppath[512];
    dock_prefs_path(ppath, sizeof(ppath));
    NSDictionary *plist =
        [NSDictionary dictionaryWithContentsOfFile:[NSString stringWithUTF8String:ppath]];
    NSArray *pers = [plist objectForKey:@"persistent-apps"];
    if (pers && [pers isKindOfClass:[NSArray class]] && [pers count] > 0) {
        for (id item in pers) {
            NSString *path = nil;
            if ([item isKindOfClass:[NSString class]]) {
                path = (NSString *)item;
            } else if ([item isKindOfClass:[NSDictionary class]]) {
                NSDictionary *td = [item objectForKey:@"tile-data"];
                NSDictionary *fd = [td objectForKey:@"file-data"];
                NSString *u = [fd objectForKey:@"_CFURLString"];
                if (u && [u hasPrefix:@"file://"])
                    path = [u substringFromIndex:7];
                else if (u)
                    path = u;
            }
            if (path && [path length] > 0) {
                const char *cp = [path UTF8String];
                if (cp && access(cp, F_OK) == 0)
                    dock_add_pin_path_locked(cp);
            }
        }
    }
    [pool release];

    if (g_pinned_count == 0) {
        /* Fresh boot default: Alacritty.app pinned first, then EdenOS Atlas & System Settings, then /Applications */
        if (access("/Applications/Alacritty.app", F_OK) == 0)
            dock_add_pin_path_locked("/Applications/Alacritty.app");
        if (access("/System/Library/CoreServices/Atlas.app", F_OK) == 0)
            dock_add_pin_path_locked("/System/Library/CoreServices/Atlas.app");
        if (access("/System/Applications/System Settings.app", F_OK) == 0)
            dock_add_pin_path_locked("/System/Applications/System Settings.app");
        else if (access("/System/Library/CoreServices/System Settings.app", F_OK) == 0)
            dock_add_pin_path_locked("/System/Library/CoreServices/System Settings.app");

        char found[16][256];
        int nfound = 0;
        DIR *d = opendir("/Applications");
        if (d != NULL) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL && nfound < 16) {
                size_t len = strlen(de->d_name);
                if (len > 4 && strcmp(de->d_name + len - 4, ".app") == 0) {
                    char cand[256];
                    snprintf(cand, sizeof(cand), "/Applications/%s", de->d_name);
                    if (dock_app_bundle_is_test_harness(cand, de->d_name))
                        continue;
                    strncpy(found[nfound], cand, sizeof(found[0]) - 1);
                    found[nfound][sizeof(found[0]) - 1] = '\0';
                    nfound++;
                }
            }
            closedir(d);
        }
        if (nfound > 1)
            qsort(found, (size_t)nfound, sizeof(found[0]), cmp_cstr);
        for (int i = 0; i < nfound && g_pinned_count < 8; i++)
            dock_add_pin_path_locked(found[i]);
    }
}

static void dock_color_for_name(const char *name, uint8_t *r, uint8_t *g, uint8_t *b) {
    static const uint8_t pal[][3] = {
        {46, 138, 248}, /* macOS Blue */
        {244, 88, 72},  /* Coral Red */
        {48, 196, 122}, /* Emerald */
        {138, 92, 240}, /* Indigo Violet */
        {246, 162, 42}, /* Warm Amber */
        {44, 182, 212}, /* Ocean Teal */
    };
    unsigned h = 0;
    for (const char *p = name; p && *p; p++)
        h = h * 31u + (unsigned char)*p;
    const uint8_t *c = pal[h % 6];
    *r = c[0];
    *g = c[1];
    *b = c[2];
}

static const char *lookup_badge_locked(const char *bundle_id, const char *name) {
    for (int i = 0; i < 16; i++) {
        if (!g_badges[i].used)
            continue;
        if ((bundle_id && bundle_id[0] && strcasecmp(g_badges[i].key, bundle_id) == 0) ||
            (name && name[0] && strcasecmp(g_badges[i].key, name) == 0))
            return g_badges[i].badge;
    }
    return "";
}

static void populate_tile_from_bundle(dock_tile_t *t, const char *app_path) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *nsPath = [NSString stringWithUTF8String:app_path];
    NSString *plistPath = [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"];
    NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];

    NSString *name = [info objectForKey:@"CFBundleDisplayName"];
    if (!name)
        name = [info objectForKey:@"CFBundleName"];
    if (!name)
        name = [[nsPath lastPathComponent] stringByDeletingPathExtension];
    NSString *bid = [info objectForKey:@"CFBundleIdentifier"];
    NSString *exe = [info objectForKey:@"CFBundleExecutable"];

    strncpy(t->name, [name UTF8String] ?: "App", sizeof(t->name) - 1);
    if (bid)
        strncpy(t->bundle_id, [bid UTF8String], sizeof(t->bundle_id) - 1);
    if (exe)
        strncpy(t->exec_name, [exe UTF8String], sizeof(t->exec_name) - 1);
    strncpy(t->app_path, app_path, sizeof(t->app_path) - 1);
    dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);
    [pool release];
}

static int dock_ensure_surface_size(IOSurfaceRef *surf_ptr, int *cur_w, int *cur_h, CGSWindowID wid,
                                    int w, int h);

static void dock_update_metrics_locked(void) {
    double sc = hm_clamp_scale(g_backing_scale);
    double screen_w_pt = hm_px_to_pt((double)g_disp_w, sc);
    double screen_h_pt = hm_px_to_pt((double)g_disp_h, sc);
    int n = (g_tile_count > 0) ? g_tile_count : 1;

    int sep_count = 0;
    int prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                  : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                             : 2;
        if (prev_group != -1 && grp != prev_group)
            sep_count++;
        prev_group = grp;
    }

    double icon_pt = hm_dock_icon_size_pt(screen_w_pt, (size_t)n);
    double gap_pt = 10.0;
    double sep_pt = 14.0;
    double pad_x_pt = 16.0;
    double margin_x_pt = 16.0;
    double max_dock_w_pt = screen_w_pt - margin_x_pt * 2.0;
    if (max_dock_w_pt < 160.0)
        max_dock_w_pt = 160.0;

    double mag_headroom_pt = icon_pt * (double)DOCK_MAG_BOOST * 2.4;
    double rest_w_pt = (double)n * icon_pt + (double)(n > 1 ? n - 1 : 0) * gap_pt +
                       (double)sep_count * sep_pt + pad_x_pt * 2.0 + 16.0;
    double needed_w_pt = rest_w_pt + mag_headroom_pt;

    if (needed_w_pt > max_dock_w_pt && n > 0) {
        double avail_icons_pt = max_dock_w_pt - (double)sep_count * sep_pt - pad_x_pt * 2.0 - 16.0 -
                                (double)(n > 1 ? n - 1 : 0) * HM_DOCK_PADDING_PT;
        double denom = (double)n + (double)DOCK_MAG_BOOST * 2.4;
        if (avail_icons_pt > 0.0 && denom > 0.0) {
            double shrunk = floor(avail_icons_pt / denom);
            if (shrunk < HM_MIN_HIT_TARGET_PT)
                shrunk = HM_MIN_HIT_TARGET_PT;
            if (shrunk < icon_pt) {
                icon_pt = shrunk;
                gap_pt = HM_DOCK_PADDING_PT;
            }
        }
        mag_headroom_pt = icon_pt * (double)DOCK_MAG_BOOST * 2.4;
        rest_w_pt = (double)n * icon_pt + (double)(n > 1 ? n - 1 : 0) * gap_pt +
                    (double)sep_count * sep_pt + pad_x_pt * 2.0 + 16.0;
        needed_w_pt = rest_w_pt + mag_headroom_pt;
    }

    double dock_w_pt = ceil(needed_w_pt);
    if (dock_w_pt < 160.0)
        dock_w_pt = 160.0;
    if (dock_w_pt > max_dock_w_pt)
        dock_w_pt = max_dock_w_pt;

    int is_classic = (g_harmony_family == CUIHarmonyThemeFamilyClassic);
    double pill_h_pt = is_classic ? (icon_pt + 12.0) : (icon_pt + 18.0);
    double bottom_margin_pt = is_classic ? 0.0 : HM_DOCK_BOTTOM_MARGIN_PT;
    double mag_top_pt = ceil(icon_pt * (double)DOCK_MAG_BOOST) + 42.0;
    double dock_h_pt = ceil(pill_h_pt + bottom_margin_pt + mag_top_pt);
    if (dock_h_pt < 128.0)
        dock_h_pt = 128.0;

    HarmonyRectPt work_pt = hm_work_area_pt(screen_w_pt, screen_h_pt, pill_h_pt + bottom_margin_pt);

    g_tile_base_px = hm_pt_to_px(icon_pt, sc);
    if (g_tile_base_px < 16)
        g_tile_base_px = 16;
    g_tile_gap_px = hm_pt_to_px(gap_pt, sc);
    g_sep_gap_px = hm_pt_to_px(sep_pt, sc);
    g_pad_x_px = hm_pt_to_px(pad_x_pt, sc);
    g_pill_h_px = hm_pt_to_px(pill_h_pt, sc);
    g_mag_radius_px = (float)hm_pt_to_px(112.0, sc);

    int new_w = hm_pt_to_px(dock_w_pt, sc);
    int max_w_px = g_disp_w - hm_pt_to_px(16.0, sc);
    if (max_w_px < hm_pt_to_px(160.0, sc))
        max_w_px = g_disp_w;
    if (new_w > max_w_px)
        new_w = max_w_px;
    if (new_w < hm_pt_to_px(160.0, sc))
        new_w = hm_pt_to_px(160.0, sc);
    if (new_w > g_disp_w)
        new_w = g_disp_w;
    int new_h = hm_pt_to_px(dock_h_pt, sc);
    if (new_h > g_disp_h)
        new_h = g_disp_h;
    int new_x = (g_disp_w - new_w) / 2;
    int new_y = g_disp_h - new_h - (is_classic ? 0 : hm_pt_to_px(4.0, sc));
    if (new_y < 0)
        new_y = 0;
    g_pill_y_local = is_classic ? (new_h - g_pill_h_px)
                                : (new_h - g_pill_h_px - hm_pt_to_px(HM_DOCK_BOTTOM_MARGIN_PT, sc));
    if (g_pill_y_local < 0)
        g_pill_y_local = 0;

    if (new_w != g_dock_w || new_h != g_dock_h || new_x != g_dock_x || new_y != g_dock_y) {
        if (g_hover_active && g_hover_local_x >= 0) {
            int abs_hx = g_dock_x + g_hover_local_x;
            g_hover_local_x = abs_hx - new_x;
        }
        g_dock_x = new_x;
        g_dock_y = new_y;
        g_dock_w = new_w;
        g_dock_h = new_h;
        if (g_wid != 0) {
            dock_set_window_bounds(g_wid, g_dock_x, g_dock_y, g_dock_w, g_dock_h);
            (void)dock_ensure_surface_size(&g_surf, &g_surf_w, &g_surf_h, g_wid, g_dock_w,
                                           g_dock_h);
        }
    }

    int dr_x = g_dock_x;
    int dr_y = hm_pt_to_px(work_pt.y + work_pt.height, sc);
    int dr_w = g_dock_w;
    int dr_h = g_disp_h - dr_y;
    if (dr_h < g_pill_h_px) {
        dr_y = g_dock_y + g_pill_y_local;
        dr_h = g_pill_h_px;
    }
    if (g_cid != 0 && (dr_x != g_dock_rect_x || dr_y != g_dock_rect_y || dr_w != g_dock_rect_w ||
                       dr_h != g_dock_rect_h)) {
        g_dock_rect_x = dr_x;
        g_dock_rect_y = dr_y;
        g_dock_rect_w = dr_w;
        g_dock_rect_h = dr_h;
        (void)SLSSetDockRect(
            g_cid, CGRectMake((CGFloat)dr_x, (CGFloat)dr_y, (CGFloat)dr_w, (CGFloat)dr_h));
    }
}

static void dock_compute_layout_locked(void) {
    dock_update_metrics_locked();

    /* Compute resting positions first */
    int total_rest = 0;
    int prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                  : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                             : 2;
        if (prev_group != -1 && grp != prev_group)
            total_rest += g_sep_gap_px;
        prev_group = grp;
        total_rest += g_tile_base_px;
        if (i + 1 < g_tile_count)
            total_rest += g_tile_gap_px;
    }
    int rx = (g_dock_w > total_rest + g_pad_x_px * 2) ? (g_dock_w - total_rest) / 2 : g_pad_x_px;
    prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                  : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                             : 2;
        if (prev_group != -1 && grp != prev_group)
            rx += g_sep_gap_px;
        prev_group = grp;
        g_tiles[i].base_x = rx + g_tile_base_px / 2;
        rx += g_tile_base_px + g_tile_gap_px;
    }

    /* Parabolic hover magnification around g_hover_local_x */
    int raw_cx[DOCK_MAX_TILES];
    int total_mag = 0;
    prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        float sc = 1.0f;
        if (g_hover_active && g_hover_local_x >= 0) {
            float d = fabsf((float)(g_hover_local_x - g_tiles[i].base_x));
            if (d < g_mag_radius_px) {
                float u = 1.0f - (d / g_mag_radius_px);
                sc = 1.0f + DOCK_MAG_BOOST * (u * u);
            }
        }
        g_tiles[i].scale = sc;
        g_tiles[i].draw_size = (int)llroundf((float)g_tile_base_px * sc);

        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                  : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                             : 2;
        if (prev_group != -1 && grp != prev_group)
            total_mag += g_sep_gap_px;
        prev_group = grp;
        raw_cx[i] = total_mag + g_tiles[i].draw_size / 2;
        total_mag += g_tiles[i].draw_size;
        if (i + 1 < g_tile_count)
            total_mag += g_tile_gap_px;
    }

    /* Pointer-anchored layout: keep the hovered tile strictly under g_hover_local_x
     * (0 pt drift) while neighbors expand smoothly left and right. */
    int delta = (g_dock_w > total_mag + g_pad_x_px * 2) ? (g_dock_w - total_mag) / 2 : g_pad_x_px;
    if (g_hover_active && g_hover_local_x >= 0 && g_tile_count > 0) {
        int h = 0;
        int best_d = abs(g_hover_local_x - g_tiles[0].base_x);
        for (int i = 1; i < g_tile_count; i++) {
            int d = abs(g_hover_local_x - g_tiles[i].base_x);
            if (d < best_d) {
                best_d = d;
                h = i;
            }
        }
        double half_rest = (double)g_tile_base_px * 0.5;
        double rel = (double)(g_hover_local_x - g_tiles[h].base_x);
        if (rel < -half_rest)
            rel = -half_rest;
        if (rel > half_rest)
            rel = half_rest;
        double t = (g_tile_base_px > 0) ? (rel / (double)g_tile_base_px) : 0.0;
        int anchored = (int)llround((double)g_hover_local_x - (double)raw_cx[h] -
                                    t * (double)g_tiles[h].draw_size);
        int min_delta = g_pad_x_px + 6;
        int max_delta = g_dock_w - g_pad_x_px - 6 - total_mag;
        if (min_delta <= max_delta) {
            if (anchored < min_delta)
                anchored = min_delta;
            if (anchored > max_delta)
                anchored = max_delta;
            delta = anchored;
        } else {
            delta = (g_dock_w - total_mag) / 2;
        }
    }

    for (int i = 0; i < g_tile_count; i++) {
        g_tiles[i].local_x = raw_cx[i] + delta;
    }
}

static int dock_window_is_aux_or_hidden(const ca_win_info_t *wi) {
    if (!wi || wi->wid == 0)
        return 1;
    if (!wi->onscreen)
        return 1;
    if (wi->w < 32 || wi->h < 32)
        return 1;
    /* Allow client-side-decorated AppKit windows (titled=0, title="") if full-sized or owned */
    if (!wi->titled && !wi->title[0]) {
        if (wi->w < 160 || wi->h < 100) {
            if (!dock_owner_lookup(wi->wid, NULL, NULL, 0))
                return 1;
        }
    }
    return 0;
}

static int dock_title_matches_tile(const char *title, const dock_tile_t *t) {
    if (!title || !title[0] || !t)
        return 0;
    if (t->name[0] &&
        (strncasecmp(title, t->name, strlen(t->name)) == 0 || strcasestr(title, t->name) != NULL))
        return 1;
    if (t->exec_name[0] && strcasestr(title, t->exec_name) != NULL)
        return 1;
    if (t->win_title[0] && strcasecmp(title, t->win_title) == 0)
        return 1;

    /* Known EdenOS app window title conventions (Atlas/Filer, System Settings, Alacritty) */
    int is_atlas = (strcasestr(t->bundle_id, "finder") != NULL ||
                    strcasecmp(t->name, "Atlas") == 0 || strcasecmp(t->name, "Filer") == 0);
    if (is_atlas) {
        if (strcasestr(title, "Atlas") != NULL || strcasestr(title, "Filer") != NULL ||
            strcasestr(title, "Finder") != NULL || strcasecmp(title, "Info") == 0 ||
            dock_str_has_suffix_ci(title, " Info"))
            return 1;
    }
    int is_settings = (strcasestr(t->bundle_id, "systempreferences") != NULL ||
                       strcasestr(t->name, "Settings") != NULL);
    if (is_settings) {
        if (strcasestr(title, "System Settings") != NULL ||
            strcasestr(title, "SystemSettings") != NULL ||
            strcasestr(title, "System Preferences") != NULL ||
            strcasestr(title, "Change Password") != NULL)
            return 1;
    }
    int is_alacritty =
        (strcasestr(t->bundle_id, "alacritty") != NULL || strcasecmp(t->name, "Alacritty") == 0 ||
         strcasecmp(t->name, "Terminal") == 0);
    if (is_alacritty) {
        if (strcasestr(title, "Alacritty") != NULL || strcasestr(title, "Terminal") != NULL ||
            strcasecmp(title, "zsh") == 0 || strcasecmp(title, "bash") == 0 ||
            strcasecmp(title, "sh") == 0 || strcasecmp(title, "fish") == 0 ||
            strcasecmp(title, "login") == 0 || strcasestr(title, "root@") != NULL ||
            strcasestr(title, "eden@") != NULL || strstr(title, ":~") != NULL ||
            dock_str_has_prefix_ci(title, "~/") || strcmp(title, "~") == 0)
            return 1;
    }
    return 0;
}

static void dock_tile_attach_window(dock_tile_t *t, const ca_win_info_t *wi, pid_t owner_pid) {
    if (!t || !wi || wi->wid == 0)
        return;
    t->is_running = 1;
    int seen = 0;
    for (int k = 0; k < t->wid_count; k++) {
        if (t->wids[k] == wi->wid) {
            seen = 1;
            break;
        }
    }
    if (!seen && t->wid_count < DOCK_MAX_TILE_WIDS)
        t->wids[t->wid_count++] = wi->wid;
    if (t->wid == 0 || wi->focused || (wi->titled && wi->title[0] && !t->win_title[0])) {
        t->wid = wi->wid;
        if (wi->title[0]) {
            strncpy(t->win_title, wi->title, sizeof(t->win_title) - 1);
            t->win_title[sizeof(t->win_title) - 1] = '\0';
        }
    }
    if (owner_pid > 0)
        t->pid = owner_pid;
    else if (t->pid == 0) {
        if (t->app_path[0])
            t->pid = dock_find_pid_for_app_path(t->app_path, t->exec_name);
        if (t->pid == 0)
            t->pid = dock_find_pid_for_app(t->name, t->exec_name, NULL, 0);
    }
}

static void dock_rebuild_tiles_locked(const ca_msg_win_list_rep_t *wl) {
    dock_init_pinned_apps_locked();
    g_tile_count = 0;
    dock_owner_prune(wl);

    /* 1. Pinned apps (from com.apple.dock.plist or default Alacritty-first list) */
    for (int i = 0; i < g_pinned_count && g_tile_count < DOCK_MAX_TILES - 4; i++) {
        if (access(g_pinned_paths[i], F_OK) != 0)
            continue;
        dock_tile_t *t = &g_tiles[g_tile_count++];
        memset(t, 0, sizeof(*t));
        t->used = 1;
        t->kind = DOCK_TILE_PINNED;
        t->is_pinned = 1;
        populate_tile_from_bundle(t, g_pinned_paths[i]);
        dock_icon_entry_t *ic = dock_load_icon_locked(t->app_path);
        t->icon_src = ic ? ic->source_kind : 0;
    }

    /* 2. Match running windows from SkyLightServer -> group by app under pinned or transient tile */
    if (wl != NULL) {
        for (uint32_t i = 0; i < wl->count; i++) {
            const ca_win_info_t *wi = &wl->wins[i];
            if (wi->minimized || dock_window_is_aux_or_hidden(wi))
                continue;
            pid_t opid = 0;
            char oapp[CA_TITLE_MAX] = "";
            (void)dock_owner_lookup(wi->wid, &opid, oapp, sizeof(oapp));

            int matched = 0;
            for (int j = 0; j < g_tile_count; j++) {
                if (g_tiles[j].kind != DOCK_TILE_PINNED && g_tiles[j].kind != DOCK_TILE_TRANSIENT)
                    continue;
                int path_match = -1;
                if (opid > 0 && g_tiles[j].app_path[0]) {
                    path_match =
                        dock_pid_matches_app_path(opid, g_tiles[j].app_path, g_tiles[j].exec_name);
                    if (path_match == 0)
                        continue;
                }
                if (path_match == 1 || (opid > 0 && g_tiles[j].pid == opid) ||
                    (oapp[0] && dock_title_matches_tile(oapp, &g_tiles[j])) ||
                    (wi->title[0] && dock_title_matches_tile(wi->title, &g_tiles[j]))) {
                    dock_tile_attach_window(&g_tiles[j], wi, opid);
                    matched = 1;
                    break;
                }
            }
            if (matched)
                continue;

            const char *eff_name = oapp[0] ? oapp : wi->title;
            /* Never spawn a generic blank "App" tile for untitled helper/backing windows */
            if (!eff_name[0]) {
                for (int j = 0; j < g_tile_count; j++) {
                    if (g_tiles[j].kind != DOCK_TILE_PINNED || g_tiles[j].wid != 0)
                        continue;
                    pid_t rp = 0;
                    if (g_tiles[j].app_path[0])
                        rp = dock_find_pid_for_app_path(g_tiles[j].app_path, g_tiles[j].exec_name);
                    if (rp <= 0)
                        rp = dock_find_pid_for_app(g_tiles[j].name, g_tiles[j].exec_name, NULL, 0);
                    if (rp > 0) {
                        dock_tile_attach_window(&g_tiles[j], wi, rp);
                        break;
                    }
                }
                continue;
            }

            /* Resolve PID/bundle before creating a transient tile so multi-window apps group cleanly */
            char bpath[256] = "";
            pid_t wpid =
                opid > 0 ? opid : dock_find_pid_for_app(eff_name, NULL, bpath, sizeof(bpath));
            if (!bpath[0]) {
                char cand[256];
                snprintf(cand, sizeof(cand), "/Applications/%s.app", eff_name);
                if (access(cand, F_OK) == 0) {
                    strncpy(bpath, cand, sizeof(bpath) - 1);
                } else {
                    snprintf(cand, sizeof(cand), "/usr/local/share/%s.app", eff_name);
                    if (access(cand, F_OK) == 0)
                        strncpy(bpath, cand, sizeof(bpath) - 1);
                }
            }
            for (int j = 0; j < g_tile_count; j++) {
                if (g_tiles[j].kind != DOCK_TILE_PINNED && g_tiles[j].kind != DOCK_TILE_TRANSIENT)
                    continue;
                if ((wpid > 0 && g_tiles[j].pid == wpid) ||
                    (bpath[0] && g_tiles[j].app_path[0] &&
                     strcmp(g_tiles[j].app_path, bpath) == 0)) {
                    dock_tile_attach_window(&g_tiles[j], wi, wpid);
                    matched = 1;
                    break;
                }
            }
            if (!matched && g_tile_count < DOCK_MAX_TILES - 2) {
                dock_tile_t *t = &g_tiles[g_tile_count++];
                memset(t, 0, sizeof(*t));
                t->used = 1;
                t->kind = DOCK_TILE_TRANSIENT;
                t->is_pinned = 0;
                t->pid = wpid;
                strncpy(t->name, eff_name, sizeof(t->name) - 1);
                dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);
                if (bpath[0]) {
                    populate_tile_from_bundle(t, bpath);
                    dock_icon_entry_t *ic = dock_load_icon_locked(t->app_path);
                    t->icon_src = ic ? ic->source_kind : 0;
                }
                dock_tile_attach_window(t, wi, wpid);
            }
        }
    }

    /* 2b. Keep pinned apps that survived a SkyLightServer restart visible & quittable */
    dock_mark_surviving_pinned_tiles_locked();

    /* 3. Minimized window tiles (right of divider) */
    if (wl != NULL) {
        int base_app_count = g_tile_count;
        for (uint32_t i = 0; i < wl->count && g_tile_count < DOCK_MAX_TILES - 2; i++) {
            const ca_win_info_t *wi = &wl->wins[i];
            if (!wi->minimized)
                continue;
            pid_t opid = 0;
            char oapp[CA_TITLE_MAX] = "";
            (void)dock_owner_lookup(wi->wid, &opid, oapp, sizeof(oapp));
            dock_tile_t *t = &g_tiles[g_tile_count++];
            memset(t, 0, sizeof(*t));
            t->used = 1;
            t->kind = DOCK_TILE_MINIMIZED;
            t->is_minimized = 1;
            t->is_running = 1;
            t->wid = wi->wid;
            t->pid = opid;
            t->cr = 104;
            t->cg = 118;
            t->cb = 138;
            if (wi->title[0]) {
                strncpy(t->win_title, wi->title, sizeof(t->win_title) - 1);
            }
            const char *eff_title = wi->title[0] ? wi->title : (oapp[0] ? oapp : "Window");
            strncpy(t->name, eff_title, sizeof(t->name) - 1);

            int owner_matched = 0;
            for (int j = 0; j < base_app_count; j++) {
                if (g_tiles[j].kind != DOCK_TILE_PINNED && g_tiles[j].kind != DOCK_TILE_TRANSIENT)
                    continue;
                int path_match = -1;
                if (opid > 0 && g_tiles[j].app_path[0]) {
                    path_match =
                        dock_pid_matches_app_path(opid, g_tiles[j].app_path, g_tiles[j].exec_name);
                    if (path_match == 0)
                        continue;
                }
                if (path_match == 1 || (opid > 0 && g_tiles[j].pid == opid) ||
                    (oapp[0] && dock_title_matches_tile(oapp, &g_tiles[j])) ||
                    (wi->title[0] && dock_title_matches_tile(wi->title, &g_tiles[j]))) {
                    if (t->pid <= 0)
                        t->pid = g_tiles[j].pid;
                    strncpy(t->exec_name, g_tiles[j].exec_name, sizeof(t->exec_name) - 1);
                    strncpy(t->bundle_id, g_tiles[j].bundle_id, sizeof(t->bundle_id) - 1);
                    strncpy(t->app_path, g_tiles[j].app_path, sizeof(t->app_path) - 1);
                    t->icon_src = g_tiles[j].icon_src;
                    t->cr = g_tiles[j].cr;
                    t->cg = g_tiles[j].cg;
                    t->cb = g_tiles[j].cb;
                    owner_matched = 1;
                    break;
                }
            }
            if (!owner_matched) {
                const char *lookup_name = oapp[0] ? oapp : wi->title;
                char bpath[256] = "";
                if (lookup_name[0]) {
                    pid_t wpid = dock_find_pid_for_app(lookup_name, NULL, bpath, sizeof(bpath));
                    if (t->pid <= 0 && wpid > 0)
                        t->pid = wpid;
                    if (!bpath[0]) {
                        char cand[256];
                        snprintf(cand, sizeof(cand), "/System/Applications/%s.app", lookup_name);
                        if (access(cand, F_OK) == 0) {
                            strncpy(bpath, cand, sizeof(bpath) - 1);
                        } else {
                            snprintf(cand, sizeof(cand), "/Applications/%s.app", lookup_name);
                            if (access(cand, F_OK) == 0)
                                strncpy(bpath, cand, sizeof(bpath) - 1);
                        }
                    }
                }
                if (bpath[0]) {
                    char saved_name[64];
                    strncpy(saved_name, t->name, sizeof(saved_name) - 1);
                    saved_name[sizeof(saved_name) - 1] = '\0';
                    populate_tile_from_bundle(t, bpath);
                    strncpy(t->name, saved_name, sizeof(t->name) - 1);
                    t->name[sizeof(t->name) - 1] = '\0';
                    dock_icon_entry_t *ic = dock_load_icon_locked(t->app_path);
                    t->icon_src = ic ? ic->source_kind : 0;
                }
            }
        }
    }

    /* 4. /Applications & ~/Downloads Stack tiles on the right side of the Dock */
    if (g_tile_count < DOCK_MAX_TILES - 1) {
        dock_tile_t *st = &g_tiles[g_tile_count++];
        memset(st, 0, sizeof(*st));
        st->used = 1;
        st->kind = DOCK_TILE_STACK_APPS;
        st->is_pinned = 1;
        strncpy(st->name, "Applications", sizeof(st->name) - 1);
        strncpy(st->app_path, "/Applications", sizeof(st->app_path) - 1);
        st->cr = 52;
        st->cg = 148;
        st->cb = 242;
    }
    if (g_tile_count < DOCK_MAX_TILES) {
        const char *home = getenv("HOME");
        if (!home || !home[0])
            home = "/var/root";
        dock_tile_t *dl = &g_tiles[g_tile_count++];
        memset(dl, 0, sizeof(*dl));
        dl->used = 1;
        dl->kind = DOCK_TILE_STACK_DOWNLOADS;
        dl->is_pinned = 1;
        strncpy(dl->name, "Downloads", sizeof(dl->name) - 1);
        snprintf(dl->app_path, sizeof(dl->app_path), "%s/Downloads", home);
        dl->cr = 62;
        dl->cg = 166;
        dl->cb = 244;
    }

    /* 5. Stop launch bounce cleanly once the launched app is running */
    if (g_bounce_active) {
        for (int i = 0; i < g_tile_count; i++) {
            if (g_tiles[i].is_running &&
                ((g_bounce_path[0] && strcmp(g_tiles[i].app_path, g_bounce_path) == 0) ||
                 (g_bounce_name[0] && strcasecmp(g_tiles[i].name, g_bounce_name) == 0))) {
                g_bounce_active = 0;
                g_bounce_offset_y = 0;
                fprintf(stderr, "DOCK: launch bounce complete app=%s (window appeared)\n",
                        g_tiles[i].name);
                break;
            }
        }
    }

    /* 6. Clamp/reset stale hover, press, and context-menu state when tile set changes */
    if (!g_hover_active || g_hover_idx >= g_tile_count) {
        g_hover_idx = -1;
        if (!g_hover_active)
            g_hover_local_x = -1;
    }
    if (g_press_idx >= g_tile_count)
        g_press_idx = -1;
    if (g_ctx_open &&
        (g_ctx_target.kind == DOCK_TILE_TRANSIENT || g_ctx_target.kind == DOCK_TILE_MINIMIZED)) {
        int still_exists = 0;
        for (int i = 0; i < g_tile_count; i++) {
            if (g_tiles[i].wid == g_ctx_target.wid && g_ctx_target.wid != 0) {
                still_exists = 1;
                break;
            }
        }
        if (!still_exists) {
            g_ctx_open = 0;
            g_ctx_tile_idx = -1;
            g_ctx_hover_row = -1;
            if (g_ctx_wid != 0)
                SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
        }
    }

    /* 7. Apply NSDockTile badges & compute layout */
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind != DOCK_TILE_STACK_APPS &&
            g_tiles[i].kind != DOCK_TILE_STACK_DOWNLOADS) {
            const char *b = lookup_badge_locked(g_tiles[i].bundle_id, g_tiles[i].name);
            strncpy(g_tiles[i].badge, b, DOCK_BADGE_MAX - 1);
        }
    }
    dock_compute_layout_locked();
}

static void dock_write_ready_file_locked(void) {
    FILE *f = fopen("/tmp/dock.ready", "w");
    if (!f)
        return;
    int app_tile_count = 0;
    int stack_idx = -1;
    int downloads_idx = -1;
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == DOCK_TILE_STACK_APPS)
            stack_idx = i;
        else if (g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS)
            downloads_idx = i;
        else
            app_tile_count++;
    }
    fprintf(f,
            "ready=1 pid=%d x=%d y=%d w=%d h=%d disp_w=%d disp_h=%d scale=%.1f tiles=%d dark=%d "
            "hover=%d bounce=%d ctx=%d stack=%d\n",
            (int)getpid(), g_dock_x, g_dock_y, g_dock_w, g_dock_h, g_disp_w, g_disp_h,
            g_backing_scale, app_tile_count, g_dark_mode, g_hover_idx, g_bounce_active, g_ctx_open,
            g_stack_open);
    double sc = hm_clamp_scale(g_backing_scale);
    int tile_cy = g_dock_y + g_pill_y_local + g_pill_h_px / 2 - hm_pt_to_px(2.0, sc);
    int ti = 0;
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == DOCK_TILE_STACK_APPS || g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS)
            continue;
        fprintf(f,
                "tile[%d]=%s cx=%d cy=%d running=%d min=%d badge=%s pinned=%d scale=%.2f "
                "icon_src=%d pid=%d wid=%u wids=%d\n",
                ti++, g_tiles[i].name, g_dock_x + g_tiles[i].local_x, tile_cy,
                g_tiles[i].is_running, g_tiles[i].is_minimized, g_tiles[i].badge,
                g_tiles[i].is_pinned, g_tiles[i].scale, g_tiles[i].icon_src, (int)g_tiles[i].pid,
                g_tiles[i].wid, g_tiles[i].wid_count);
    }
    if (stack_idx >= 0) {
        int apps_open = (g_stack_open && g_stack_kind == DOCK_TILE_STACK_APPS) ? 1 : 0;
        fprintf(f,
                "stack=Applications cx=%d cy=%d open=%d items=%d popup_x=%d popup_y=%d popup_w=%d "
                "popup_h=%d\n",
                g_dock_x + g_tiles[stack_idx].local_x, tile_cy, apps_open,
                apps_open ? g_stack_app_count : 0, g_stack_x, g_stack_y, g_stack_w, g_stack_h);
        if (apps_open) {
            for (int si = 0; si < g_stack_app_count; si++) {
                const char *hid =
                    dock_harmony_icon_id(g_stack_apps[si].name, g_stack_apps[si].bundle_id);
                fprintf(f, "stack_item[%d]=%s bundle_id=%s icon_src=%d harmony=%s\n", si,
                        g_stack_apps[si].name,
                        g_stack_apps[si].bundle_id[0] ? g_stack_apps[si].bundle_id : "-",
                        g_stack_apps[si].icon_src, hid ? hid : "-");
            }
        }
    }
    if (downloads_idx >= 0) {
        int dl_open = (g_stack_open && g_stack_kind == DOCK_TILE_STACK_DOWNLOADS) ? 1 : 0;
        fprintf(f,
                "stack_downloads=Downloads cx=%d cy=%d open=%d items=%d popup_x=%d popup_y=%d "
                "popup_w=%d popup_h=%d\n",
                g_dock_x + g_tiles[downloads_idx].local_x, tile_cy, dl_open,
                dl_open ? g_stack_app_count : 0, g_stack_x, g_stack_y, g_stack_w, g_stack_h);
    }
    if (g_hover_idx >= 0 && g_hover_idx < g_tile_count) {
        fprintf(f, "tooltip visible=1 text=%s scale=%.2f\n", g_tiles[g_hover_idx].name,
                g_tiles[g_hover_idx].scale);
    }
    if (g_ctx_open) {
        fprintf(f, "ctx_menu open=1 tile=%s x=%d y=%d w=%d h=%d items=%d\n", g_ctx_target.name,
                g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h, g_ctx_item_count);
        for (int i = 0; i < g_ctx_item_count; i++) {
            if (!g_ctx_items[i].is_sep) {
                fprintf(f, "ctx_item[%d]=%s action=%d cx=%d cy=%d\n", i, g_ctx_items[i].label,
                        g_ctx_items[i].action, g_ctx_x + g_ctx_w / 2,
                        g_ctx_y + (g_ctx_items[i].y0 + g_ctx_items[i].y1) / 2);
            }
        }
    }
    fclose(f);
}

static const char *dock_tile_kind_str(dock_tile_kind_t k) {
    switch (k) {
    case DOCK_TILE_PINNED:
        return "pinned";
    case DOCK_TILE_TRANSIENT:
        return "transient";
    case DOCK_TILE_MINIMIZED:
        return "minimized";
    case DOCK_TILE_STACK_APPS:
        return "stack_apps";
    case DOCK_TILE_STACK_DOWNLOADS:
        return "stack_downloads";
    default:
        return "unknown";
    }
}

static size_t dock_json_append_escaped(char *dst, size_t pos, size_t cap, const char *s) {
    if (!s)
        s = "";
    for (; *s != '\0' && pos + 2 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            if (pos + 3 >= cap)
                break;
            dst[pos++] = '\\';
            dst[pos++] = (char)c;
        } else if (c < 0x20) {
            dst[pos++] = ' ';
        } else {
            dst[pos++] = (char)c;
        }
    }
    if (pos < cap)
        dst[pos] = '\0';
    return pos;
}

static void dock_emit_layout_log_locked(void) {
    static char s_last_layout[4096] = "";
    if (g_wid == 0 || g_tile_count <= 0 || g_dock_w <= 0 || g_pill_h_px <= 0)
        return;

    double sc = hm_clamp_scale(g_backing_scale);
    int edge_inset = hm_pt_to_px(6.0, sc);
    int left_edge = g_tiles[0].base_x - g_tile_base_px / 2 - g_pad_x_px;
    int right_edge = g_tiles[g_tile_count - 1].base_x + g_tile_base_px / 2 + g_pad_x_px;
    if (left_edge < edge_inset)
        left_edge = edge_inset;
    if (right_edge > g_dock_w - edge_inset)
        right_edge = g_dock_w - edge_inset;
    int pill_x_px = g_dock_x + left_edge;
    int pill_y_px = g_dock_y + g_pill_y_local;
    int pill_w_px =
        (right_edge > left_edge) ? (right_edge - left_edge) : (g_dock_w - edge_inset * 2);
    int pill_h_px = g_pill_h_px;
    int tile_cy_px = g_dock_y + g_pill_y_local + g_pill_h_px / 2 - hm_pt_to_px(2.0, sc);

    int px = (int)llround((double)pill_x_px / sc);
    int py = (int)llround((double)pill_y_px / sc);
    int pw = (int)llround((double)pill_w_px / sc);
    int ph = (int)llround((double)pill_h_px / sc);
    int tw = (int)llround((double)g_tile_base_px / sc);
    int cy = (int)llround((double)tile_cy_px / sc);

    char buf[4096];
    size_t cap = sizeof(buf);
    int n = snprintf(buf, cap,
                     "DOCK-LAYOUT {\"scale\":%.1f,\"tile_w\":%d,\"tile_cy\":%d,"
                     "\"pill\":[%d,%d,%d,%d],\"tiles\":[",
                     sc, tw, cy, px, py, pw, ph);
    if (n <= 0 || (size_t)n >= cap)
        return;
    size_t pos = (size_t)n;
    for (int i = 0; i < g_tile_count; i++) {
        int cx = (int)llround((double)(g_dock_x + g_tiles[i].base_x) / sc);
        int w = snprintf(buf + pos, cap - pos, "%s{\"name\":\"", (i > 0) ? "," : "");
        if (w <= 0 || pos + (size_t)w >= cap - 64)
            return;
        pos += (size_t)w;
        pos = dock_json_append_escaped(buf, pos, cap - 64, g_tiles[i].name);
        w = snprintf(buf + pos, cap - pos, "\",\"kind\":\"%s\",\"cx\":%d,\"min\":%d}",
                     dock_tile_kind_str(g_tiles[i].kind), cx, g_tiles[i].is_minimized ? 1 : 0);
        if (w <= 0 || pos + (size_t)w >= cap - 8)
            return;
        pos += (size_t)w;
    }
    int tail = snprintf(buf + pos, cap - pos, "]}\n");
    if (tail <= 0 || pos + (size_t)tail >= cap)
        return;
    pos += (size_t)tail;

    if (strcmp(buf, s_last_layout) == 0)
        return;
    memcpy(s_last_layout, buf, pos + 1);

    fprintf(stderr, "%s", buf);
    int cfd = open("/dev/console", O_WRONLY | O_NOCTTY | O_NONBLOCK);
    if (cfd >= 0) {
        ssize_t wr = write(cfd, buf, pos);
        (void)wr;
        close(cfd);
    }
}

/* ---- High-Craft macOS Rounded-Squircle & CoreUI Vector Icon Rendering ---- */

typedef struct squircle_style {
    uint8_t top_r, top_g, top_b;
    uint8_t bot_r, bot_g, bot_b;
    uint8_t sym_r, sym_g, sym_b;
    const char *symbol;
    int is_generic_app;
} squircle_style_t;

static squircle_style_t dock_style_for_app(const char *name, const char *bundle_id,
                                           dock_tile_kind_t kind) {
    squircle_style_t st;
    if (kind == DOCK_TILE_STACK_APPS) {
        st = (squircle_style_t){72, 166, 255, 14, 102, 232, 255, 255, 255, "square.grid.2x2", 0};
        return st;
    }
    if (kind == DOCK_TILE_STACK_DOWNLOADS) {
        st = (squircle_style_t){66, 206, 238, 12, 128, 214, 255, 255, 255, "arrow.down.circle.fill",
                                0};
        return st;
    }
    if (kind == DOCK_TILE_MINIMIZED && (!bundle_id || !bundle_id[0]) &&
        (!name || !name[0] || strcmp(name, "Window") == 0)) {
        st = (squircle_style_t){126, 138, 158, 72, 82, 100, 255, 255, 255, "display", 0};
        return st;
    }

    const char *n = name ? name : "";
    const char *b = bundle_id ? bundle_id : "";

    if (strcasestr(n, "Atlas") || strcasestr(n, "Filer") || strcasestr(b, "finder")) {
        st = (squircle_style_t){28, 152, 142, 15, 118, 110, 255, 255, 255, "folder.fill", 0};
        return st;
    }
    if (strcasestr(n, "Terminal") || strcasestr(n, "Alacritty") || strcasestr(b, "terminal")) {
        st = (squircle_style_t){54, 60, 74, 22, 25, 32, 238, 242, 248, "terminal", 0};
        return st;
    }
    if (strcasestr(n, "Settings") || strcasestr(n, "Preferences") || strcasestr(b, "preferences")) {
        st = (squircle_style_t){214, 220, 228, 142, 150, 164, 40, 46, 56, "gearshape.fill", 0};
        return st;
    }
    if (strcasestr(n, "Trash")) {
        st = (squircle_style_t){176, 184, 198, 112, 120, 134, 255, 255, 255, "trash.fill", 0};
        return st;
    }
    if (strcasestr(n, "Status") || strcasestr(n, "Monitor")) {
        st = (squircle_style_t){62, 208, 134, 22, 148, 86, 255, 255, 255, "slider.horizontal.3", 0};
        return st;
    }
    if (strcasestr(n, "Storyboard") || strcasestr(n, "Design")) {
        st = (squircle_style_t){166, 114, 252, 98, 56, 212, 255, 255, 255, "paintbrush", 0};
        return st;
    }

    /* Authentic modern macOS generic application fallback icon:
     * neutral frosted-silver-to-cool-slate metallic squircle + crisp vector app window glyph.
     * Adapts cleanly to both Light and Dark Mode (never a flat box or red-star tile). */
    if (g_dark_mode) {
        st = (squircle_style_t){126, 136, 154, 64, 72, 86, 246, 250, 255, "app.badge", 1};
    } else {
        st = (squircle_style_t){244, 248, 253, 192, 201, 218, 38, 48, 66, "app.badge", 1};
    }
    return st;
}

/* Smooth continuous squircle SDF (n = 4.6) with vertical gradient,
 * inner top specular highlight, subtle outer rim, drop shadow, and CoreUI symbol. */
static void dock_draw_squircle_icon_locked(uint8_t *base, size_t bpr, int W, int H, int tx, int ty,
                                           int sz, int pressed, const squircle_style_t *st) {
    if (sz < 8 || !st)
        return;
    float half = (float)sz * 0.5f;
    float cx = (float)tx + half;
    float cy = (float)ty + half;
    float p_exp = 4.6f;
    float inv_p = 1.0f / p_exp;

    /* 1. Soft diffused drop shadow below squircle */
    int pad = 5;
    for (int y = ty - 1; y < ty + sz + pad; y++) {
        float ny = fabsf(((float)y + 0.5f - (cy + 2.5f)) / (half + 1.5f));
        if (ny > 1.25f)
            continue;
        float nyp = powf(ny, p_exp);
        for (int x = tx - 3; x < tx + sz + 3; x++) {
            float nx = fabsf(((float)x + 0.5f - cx) / (half + 1.0f));
            if (nx > 1.25f)
                continue;
            float r = powf(powf(nx, p_exp) + nyp, inv_p);
            if (r >= 1.16f)
                continue;
            float alpha_f = (r <= 0.88f) ? 1.0f : (1.16f - r) / 0.28f;
            alpha_f = alpha_f * alpha_f;
            uint8_t sa = (uint8_t)(alpha_f * (g_dark_mode ? 88.0f : 56.0f));
            put_px(base, bpr, W, H, x, y, 6, 10, 20, sa);
        }
    }

    /* 2. Squircle body with vertical gradient + inner top specular + crisp rim */
    for (int y = ty - 1; y <= ty + sz; y++) {
        float fy = ((float)y + 0.5f - (float)ty) / (float)sz; /* 0..1 top->bottom */
        float dy = ((float)y + 0.5f - cy) / (half - 0.5f);
        float ady = fabsf(dy);
        if (ady > 1.15f)
            continue;
        float adyp = powf(ady, p_exp);
        float t = fy;
        if (t < 0.0f)
            t = 0.0f;
        if (t > 1.0f)
            t = 1.0f;

        float br = (float)st->top_r + ((float)st->bot_r - (float)st->top_r) * t;
        float bg = (float)st->top_g + ((float)st->bot_g - (float)st->top_g) * t;
        float bb = (float)st->top_b + ((float)st->bot_b - (float)st->top_b) * t;

        for (int x = tx - 1; x <= tx + sz; x++) {
            float dx = ((float)x + 0.5f - cx) / (half - 0.5f);
            float adx = fabsf(dx);
            if (adx > 1.15f)
                continue;
            float r = powf(powf(adx, p_exp) + adyp, inv_p);
            float dist_px = (r - 1.0f) * (half - 0.5f);
            if (dist_px > 0.75f)
                continue;

            float cov = 1.0f;
            if (dist_px > -0.75f) {
                cov = (0.75f - dist_px) / 1.5f;
                if (cov < 0.0f)
                    cov = 0.0f;
                if (cov > 1.0f)
                    cov = 1.0f;
            }

            float rr = br, gg = bg, bb2 = bb;
            /* Soft top glass sheen */
            if (t < 0.48f) {
                float sheen = (1.0f - t / 0.48f) * 0.14f;
                rr = rr + (255.0f - rr) * sheen;
                gg = gg + (255.0f - gg) * sheen;
                bb2 = bb2 + (255.0f - bb2) * sheen;
            }
            /* Crisp 1px inner rim: bright top specular, subtle dark bottom bevel */
            if (dist_px > -1.5f && dist_px <= 0.1f) {
                if (dy < 0.0f) {
                    float rim_k = st->is_generic_app ? (g_dark_mode ? 0.44f : 0.65f) : 0.32f;
                    float rim = (-dy) * rim_k;
                    rr = rr + (255.0f - rr) * rim;
                    gg = gg + (255.0f - gg) * rim;
                    bb2 = bb2 + (255.0f - bb2) * rim;
                } else {
                    float shade_k = st->is_generic_app ? 0.24f : 0.18f;
                    float shade = dy * shade_k;
                    rr *= (1.0f - shade);
                    gg *= (1.0f - shade);
                    bb2 *= (1.0f - shade);
                }
            }
            /* Subtle 1px outer hairline border on metallic generic app icon for crisp glass edge */
            if (st->is_generic_app && dist_px > -0.65f && dist_px <= 0.35f) {
                if (g_dark_mode) {
                    rr = rr + (255.0f - rr) * 0.22f;
                    gg = gg + (255.0f - gg) * 0.22f;
                    bb2 = bb2 + (255.0f - bb2) * 0.22f;
                } else {
                    rr *= 0.84f;
                    gg *= 0.84f;
                    bb2 *= 0.84f;
                }
            }
            if (pressed) {
                rr *= 0.80f;
                gg *= 0.80f;
                bb2 *= 0.80f;
            }
            put_px(base, bpr, W, H, x, y, (uint8_t)fminf(255.0f, rr + 0.5f),
                   (uint8_t)fminf(255.0f, gg + 0.5f), (uint8_t)fminf(255.0f, bb2 + 0.5f),
                   (uint8_t)(cov * 255.0f + 0.5f));
        }
    }

    /* 3. Centered CoreUI Vector Symbol with crisp metallic emboss / drop shadow */
    int sym_draw = (int)llroundf((float)sz * (st->is_generic_app ? 0.58f : 0.52f));
    if (sym_draw < 18)
        sym_draw = 18;
    int sx = tx + (sz - sym_draw) / 2;
    int sy = ty + (sz - sym_draw) / 2;

    /* For generic macOS app fallback icon, render a dimensional frosted miniature window
     * backdrop + titlebar + subtle drafting lines aligned inside the app-window-mac glyph. */
    if (st->is_generic_app) {
        int wx = sx + (int)llroundf((float)sym_draw * (2.5f / 24.0f));
        int wy = sy + (int)llroundf((float)sym_draw * (4.5f / 24.0f));
        int ww = (int)llroundf((float)sym_draw * (19.0f / 24.0f));
        int wh = (int)llroundf((float)sym_draw * (15.0f / 24.0f));
        int wr = (sym_draw >= 32) ? 3 : 2;
        int tbh = (int)llroundf((float)wh * 0.30f);
        if (tbh < 4)
            tbh = 4;

        /* Soft drop shadow under inner window card */
        fill_rrect(base, bpr, W, H, wx, wy + 2, ww, wh, wr, 0, 0, 0, g_dark_mode ? 88 : 34);
        /* Frosted inner window body */
        fill_rrect(base, bpr, W, H, wx, wy, ww, wh, wr, g_dark_mode ? 38 : 255,
                   g_dark_mode ? 44 : 255, g_dark_mode ? 56 : 255, g_dark_mode ? 205 : 190);
        /* Subtle miniature titlebar strip */
        fill_rrect(base, bpr, W, H, wx, wy, ww, tbh, wr, g_dark_mode ? 78 : 214,
                   g_dark_mode ? 88 : 222, g_dark_mode ? 106 : 236, g_dark_mode ? 215 : 205);
        /* Titlebar bottom hairline */
        fill_rrect(base, bpr, W, H, wx + 1, wy + tbh, ww - 2, 1, 0, g_dark_mode ? 255 : 42,
                   g_dark_mode ? 255 : 52, g_dark_mode ? 255 : 70, g_dark_mode ? 42 : 48);
        /* Subtle cool-blue drafting content bars inside window body */
        int lx = wx + (int)llroundf((float)ww * 0.16f);
        int lw1 = (int)llroundf((float)ww * 0.68f);
        int lw2 = (int)llroundf((float)ww * 0.46f);
        int ly1 = wy + tbh + (int)llroundf((float)(wh - tbh) * 0.30f);
        int ly2 = wy + tbh + (int)llroundf((float)(wh - tbh) * 0.62f);
        int lh = (sym_draw >= 36) ? 2 : 1;
        fill_rrect(base, bpr, W, H, lx, ly1, lw1, lh, 1, g_dark_mode ? 116 : 52,
                   g_dark_mode ? 178 : 114, g_dark_mode ? 255 : 210, g_dark_mode ? 150 : 125);
        fill_rrect(base, bpr, W, H, lx, ly2, lw2, lh, 1, g_dark_mode ? 186 : 92,
                   g_dark_mode ? 196 : 104, g_dark_mode ? 214 : 124, g_dark_mode ? 120 : 105);
    }

    const char *sym_name = st->symbol ? st->symbol : "app.badge";
    dock_sym_entry_t *sym =
        dock_load_symbol_locked(sym_name, 32, st->sym_r, st->sym_g, st->sym_b, 250);
    if (!sym && strcmp(sym_name, "app.badge") != 0)
        sym = dock_load_symbol_locked("app.badge", 32, st->sym_r, st->sym_g, st->sym_b, 250);

    if (sym && sym->pixels) {
        uint8_t sh_r = (st->is_generic_app && !g_dark_mode) ? 255 : 0;
        uint8_t sh_g = (st->is_generic_app && !g_dark_mode) ? 255 : 0;
        uint8_t sh_b = (st->is_generic_app && !g_dark_mode) ? 255 : 0;
        uint8_t sh_a = (st->is_generic_app && !g_dark_mode) ? 140 : 64;
        dock_sym_entry_t *shd = dock_load_symbol_locked(sym_name, 32, sh_r, sh_g, sh_b, sh_a);
        if (!shd && strcmp(sym_name, "app.badge") != 0)
            shd = dock_load_symbol_locked("app.badge", 32, sh_r, sh_g, sh_b, sh_a);
        if (shd && shd->pixels) {
            dock_blit_premul_scaled(base, bpr, W, H, shd->pixels, shd->dim, shd->dim, sx, sy + 1,
                                    sym_draw, sym_draw);
        }
        dock_blit_premul_scaled(base, bpr, W, H, sym->pixels, sym->dim, sym->dim, sx, sy, sym_draw,
                                sym_draw);
    }
}

typedef struct dock_harmony_icon_entry {
    int used;
    char app_id[32];
    uint32_t family;
    int dim;
    uint32_t *pixels; /* premultiplied BGRA */
} dock_harmony_icon_entry_t;

static dock_harmony_icon_entry_t g_harmony_icons[16];

static const char *dock_harmony_icon_id(const char *name, const char *bundle_id) {
    const char *n = name ? name : "";
    const char *b = bundle_id ? bundle_id : "";
    if (strcasestr(n, "Atlas") || strcasestr(n, "Filer") || strcasestr(b, "finder"))
        return "atlas";
    if (strcasestr(n, "Settings") || strcasestr(n, "Preferences") || strcasestr(b, "preferences"))
        return "settings";
    if (strcasestr(n, "Alacritty") || strcasestr(n, "Terminal") || strcasestr(n, "Console") ||
        strcasestr(b, "terminal"))
        return "console";
    if (strcasestr(n, "Beacon") || strcasestr(n, "Browser"))
        return "beacon";
    if (strcasestr(n, "Pulse") || strcasestr(n, "Monitor") || strcasestr(n, "Activity"))
        return "pulse";
    if (strcasestr(n, "Disk"))
        return "disk-utility";
    if (strcasestr(n, "Installer"))
        return "installer";
    return NULL;
}

static dock_harmony_icon_entry_t *dock_load_harmony_icon_locked(const char *app_id,
                                                                uint32_t family) {
    if (!app_id || !app_id[0])
        return NULL;
    int empty = -1;
    for (int i = 0; i < 16; i++) {
        if (g_harmony_icons[i].used && g_harmony_icons[i].family == family &&
            strcmp(g_harmony_icons[i].app_id, app_id) == 0)
            return &g_harmony_icons[i];
        if (!g_harmony_icons[i].used && empty < 0)
            empty = i;
    }

    dock_init_coreui_once();
    if (!p_CUICopyHarmonyAppIcon)
        return NULL;
    CFStringRef cfId =
        CFStringCreateWithCString(kCFAllocatorDefault, app_id, kCFStringEncodingUTF8);
    if (!cfId)
        return NULL;
    CGImageRef img = p_CUICopyHarmonyAppIcon(cfId, (CUIHarmonyThemeFamily)family, 64.0, 2.0);
    CFRelease(cfId);
    if (!img)
        return NULL;

    int dim = DOCK_ICON_TEX_DIM;
    uint32_t *pix = (uint32_t *)calloc((size_t)dim * (size_t)dim, sizeof(uint32_t));
    if (!pix) {
        CGImageRelease(img);
        return NULL;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        CGBitmapContextCreate(pix, (size_t)dim, (size_t)dim, 8, (size_t)dim * 4, cs,
                              kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    if (ctx) {
        CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)dim, (CGFloat)dim), img);
        CGContextRelease(ctx);
    }
    if (cs)
        CGColorSpaceRelease(cs);
    CGImageRelease(img);

    int slot = (empty >= 0) ? empty : 15;
    if (g_harmony_icons[slot].used && g_harmony_icons[slot].pixels)
        free(g_harmony_icons[slot].pixels);
    g_harmony_icons[slot].used = 1;
    snprintf(g_harmony_icons[slot].app_id, sizeof(g_harmony_icons[slot].app_id), "%s", app_id);
    g_harmony_icons[slot].family = family;
    g_harmony_icons[slot].dim = dim;
    g_harmony_icons[slot].pixels = pix;
    return &g_harmony_icons[slot];
}

static void dock_draw_app_icon_locked(uint8_t *base, size_t bpr, int W, int H, const char *name,
                                      const char *bundle_id, const char *app_path,
                                      dock_tile_kind_t kind, int tx, int ty, int sz, int pressed) {
    if (kind == DOCK_TILE_STACK_APPS || kind == DOCK_TILE_STACK_DOWNLOADS) {
        squircle_style_t st = dock_style_for_app(name, bundle_id, kind);
        dock_draw_squircle_icon_locked(base, bpr, W, H, tx, ty, sz, pressed, &st);
        return;
    }

    /* 1. EdenOS CoreUI Harmony first-party app icon (Modern vs Classic) */
    const char *hid = dock_harmony_icon_id(name, bundle_id);
    if (hid != NULL) {
        dock_harmony_icon_entry_t *hic = dock_load_harmony_icon_locked(hid, g_harmony_family);
        if (hic && hic->pixels) {
            int rad = (g_harmony_family == CUIHarmonyThemeFamilyClassic) ? (sz / 6) : (sz / 4);
            fill_rrect(base, bpr, W, H, tx + 1, ty + 3, sz - 2, sz - 1, rad, 6, 10, 22,
                       g_dark_mode ? 84 : 52);
            dock_blit_premul_scaled(base, bpr, W, H, hic->pixels, hic->dim, hic->dim, tx, ty, sz,
                                    sz);
            if (pressed)
                fill_rrect(base, bpr, W, H, tx, ty, sz, sz, rad, 10, 16, 28, 72);
            return;
        }
    }

    /* 2. Real high-res bundle icon (Assets.car / CFBundleIconFile .icns / fallback .icns) */
    dock_icon_entry_t *ic = (app_path && app_path[0]) ? dock_load_icon_locked(app_path) : NULL;
    if (ic != NULL && ic->source_kind >= 1 && ic->source_kind <= 3) {
        int rad = sz / 4;
        fill_rrect(base, bpr, W, H, tx + 1, ty + 3, sz - 2, sz - 1, rad, 6, 10, 22,
                   g_dark_mode ? 84 : 56);
        dock_blit_premul_scaled(base, bpr, W, H, ic->pixels, DOCK_ICON_TEX_DIM, DOCK_ICON_TEX_DIM,
                                tx, ty, sz, sz);
        if (pressed)
            fill_rrect(base, bpr, W, H, tx, ty, sz, sz, rad, 10, 16, 28, 72);
        return;
    }

    /* 3. Squircle + CoreUI vector symbol for generic apps */
    squircle_style_t st = dock_style_for_app(name, bundle_id, kind);
    dock_draw_squircle_icon_locked(base, bpr, W, H, tx, ty, sz, pressed, &st);
}

static void dock_draw_tile_icon_locked(uint8_t *base, size_t bpr, int W, int H,
                                       const dock_tile_t *t, int tx, int ty, int sz, int pressed) {
    dock_draw_app_icon_locked(base, bpr, W, H, t->name, t->bundle_id, t->app_path, t->kind, tx, ty,
                              sz, pressed);
}

static int dock_ensure_surface_size(IOSurfaceRef *surf_ptr, int *cur_w, int *cur_h, CGSWindowID wid,
                                    int w, int h) {
    if (!surf_ptr || !cur_w || !cur_h || wid == 0 || w <= 0 || h <= 0)
        return -1;
    if (*surf_ptr && *cur_w == w && *cur_h == h)
        return 0;
    IOSurfaceRef ns = dock_create_surface(w, h);
    if (!ns)
        return -1;
    dock_clear_surface(ns);
    if (dock_sls_set_surface(wid, ns) != 0) {
        CFRelease(ns);
        return -1;
    }
    if (*surf_ptr)
        CFRelease(*surf_ptr);
    *surf_ptr = ns;
    *cur_w = w;
    *cur_h = h;
    return 0;
}

static int dock_ensure_popup_window(CGSWindowID *wid_ptr, IOSurfaceRef *surf_ptr, int *surf_w_ptr,
                                    int *surf_h_ptr, int init_w, int init_h, int32_t level) {
    if (*wid_ptr != 0 && *surf_ptr != NULL)
        return 1;
    if (g_cid == 0)
        return 0;
    CGRect r = CGRectMake(0, 0, (CGFloat)init_w, (CGFloat)init_h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&r, &rgn) != kSLSErrorSuccess || !rgn)
        return 0;
    CGSWindowID wid = 0;
    if (SLSNewWindow(g_cid, 2, 100.0f, 100.0f, rgn, &wid) == kSLSErrorSuccess && wid != 0) {
        IOSurfaceRef s = dock_create_surface(init_w, init_h);
        if (s) {
            dock_clear_surface(s);
            if (dock_sls_set_surface(wid, s) == 0) {
                dock_sls_set_attrs(wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, level, 0);
                SLSOrderWindow(g_cid, wid, kCGSOrderOut, 0);
                *wid_ptr = wid;
                *surf_ptr = s;
                if (surf_w_ptr)
                    *surf_w_ptr = init_w;
                if (surf_h_ptr)
                    *surf_h_ptr = init_h;
                SLSReleaseRegion(rgn);
                return 1;
            }
            CFRelease(s);
        }
    }
    SLSReleaseRegion(rgn);
    return 0;
}

/* ---- Frosted Floating Tooltip Window (g_tip_wid, SLBackdropMaterialPopover) ---- */

static void dock_update_tooltip_locked(int show, const char *text, int anchor_local_x,
                                       int tile_top_y) {
    if (!show || !text || !text[0] || g_ctx_open || g_stack_open) {
        if (g_tip_visible && g_tip_wid != 0) {
            g_tip_visible = 0;
            SLSOrderWindow(g_cid, g_tip_wid, kCGSOrderOut, 0);
        }
        return;
    }

    dock_init_coretext_once();
    double sc = hm_clamp_scale(g_backing_scale);
    double tw = dock_measure_text(text, g_font_tip);
    int pad_w = hm_pt_to_px(24.0, sc);
    int min_w = hm_pt_to_px(54.0, sc);
    int max_w = hm_pt_to_px((double)TIP_MAX_W, sc);
    int w = (int)ceil(tw) + pad_w;
    if (w < min_w)
        w = min_w;
    if (w > max_w)
        w = max_w;
    int h = hm_pt_to_px(25.0, sc);

    int edge_pad = hm_pt_to_px(8.0, sc);
    int sx = g_dock_x + anchor_local_x - w / 2;
    if (sx < edge_pad)
        sx = edge_pad;
    if (sx + w > g_disp_w - edge_pad)
        sx = g_disp_w - edge_pad - w;
    int sy = g_dock_y + tile_top_y - h - hm_pt_to_px(10.0, sc);
    if (sy < g_dock_y + hm_pt_to_px(2.0, sc))
        sy = g_dock_y + hm_pt_to_px(2.0, sc);
    if (sy < 0)
        sy = 0;

    int created = (g_tip_wid == 0 || g_tip_surf == NULL);
    if (!dock_ensure_popup_window(&g_tip_wid, &g_tip_surf, &g_tip_surf_w, &g_tip_surf_h, w, h, 22))
        return;

    int bounds_changed = (sx != g_tip_x || sy != g_tip_y || w != g_tip_w || h != g_tip_h);
    int style_changed =
        (g_tip_dark_applied != g_dark_mode || g_tip_family_applied != (int)g_harmony_family ||
         g_tip_blur_applied != (int)g_harmony_blur);
    int content_changed =
        (created || strncmp(g_tip_text_applied, text, sizeof(g_tip_text_applied) - 1) != 0 ||
         g_tip_render_w != w || g_tip_render_h != h || g_tip_render_dark != g_dark_mode ||
         fabs(g_tip_render_scale - sc) > 0.01);

    if (!bounds_changed && !style_changed && !content_changed && g_tip_visible)
        return;

    if (bounds_changed) {
        g_tip_x = sx;
        g_tip_y = sy;
        g_tip_w = w;
        g_tip_h = h;
        dock_set_window_bounds(g_tip_wid, sx, sy, w, h);
    }
    if (style_changed) {
        g_tip_dark_applied = g_dark_mode;
        g_tip_family_applied = (int)g_harmony_family;
        g_tip_blur_applied = (int)g_harmony_blur;
        (void)SLSWindowSetBackdropMaterial(
            g_cid, g_tip_wid, SLBackdropMaterialPopover,
            g_dark_mode ? SLBackdropAppearanceDark : SLBackdropAppearanceLight,
            g_harmony_blur ? (float)(20.0 * sc) : 0.0f,
            (float)(((g_harmony_family == CUIHarmonyThemeFamilyClassic) ? 4.0 : 8.0) * sc), -1.0f);
        (void)SLSSetWindowShadowAndRimParameters(g_cid, g_tip_wid, 10.0 * sc, 0.28, 0, 3.0 * sc, 1);
    }

    if (content_changed) {
        if (dock_ensure_surface_size(&g_tip_surf, &g_tip_surf_w, &g_tip_surf_h, g_tip_wid, w, h) !=
            0)
            return;
        if (IOSurfaceLock(g_tip_surf, 0, NULL) == KERN_SUCCESS) {
            size_t bpr = IOSurfaceGetBytesPerRow(g_tip_surf);
            uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)h);
            if (!base) {
                IOSurfaceUnlock(g_tip_surf, 0, NULL);
                return;
            }
            uint8_t tr = g_dark_mode ? 244 : 22;
            uint8_t tg = g_dark_mode ? 247 : 26;
            uint8_t tb = g_dark_mode ? 252 : 36;
            dock_draw_ct_text(base, bpr, w, h, text, g_font_tip, 0, 0, w, h, 1,
                              (double)(w - hm_pt_to_px(16.0, sc)), tr, tg, tb, 255);
            eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_tip_surf), bpr * (size_t)h);
            IOSurfaceUnlock(g_tip_surf, 0, NULL);
        }
        snprintf(g_tip_text_applied, sizeof(g_tip_text_applied), "%s", text);
        g_tip_render_w = w;
        g_tip_render_h = h;
        g_tip_render_dark = g_dark_mode;
        g_tip_render_scale = sc;
        dock_sls_flush(g_tip_wid, w, h);
    }
    if (!g_tip_visible) {
        g_tip_visible = 1;
        SLSOrderWindow(g_cid, g_tip_wid, kCGSOrderAbove, 0);
    }
}

/* ---- Main Dock Rendering (Frosted Pill Window + Transparent Icon Overlay) ---- */

static uint64_t dock_fnv1a_u64(uint64_t h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}

static uint64_t dock_layout_hash_locked(void) {
    uint64_t h = 1469598103934665603ULL;
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_hover_active);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_hover_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_press_idx);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_bounce_active);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_bounce_offset_y);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dark_mode);
    h = dock_fnv1a_u64(h, (uint64_t)g_harmony_family);
    h = dock_fnv1a_u64(h, (uint64_t)g_harmony_accent);
    h = dock_fnv1a_u64(h, (uint64_t)g_harmony_blur);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_tile_count);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dock_x);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dock_y);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dock_w);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)g_dock_h);
    for (int i = 0; i < g_tile_count; i++) {
        const dock_tile_t *t = &g_tiles[i];
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->local_x);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->draw_size);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->is_running);
        h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->is_minimized);
        for (const char *p = t->badge; *p; p++) {
            h = dock_fnv1a_u64(h, (uint64_t)(unsigned char)*p);
        }
    }
    return h;
}

static void dock_render_locked(void) {
    if (!g_surf)
        return;
    dock_compute_layout_locked();
    if (!g_surf)
        return;
    g_last_rendered_layout_hash = dock_layout_hash_locked();

    double sc = hm_clamp_scale(g_backing_scale);
    int W = g_dock_w, H = g_dock_h;
    int is_classic = (g_harmony_family == CUIHarmonyThemeFamilyClassic);
    int pill_h = g_pill_h_px;
    int pill_y = g_pill_y_local;
    int edge_inset = hm_pt_to_px(6.0, sc);
    int pill_x = edge_inset;
    int pill_w = W - edge_inset * 2;
    if (g_tile_count > 0) {
        int left_edge = g_tiles[0].local_x - g_tiles[0].draw_size / 2 - g_pad_x_px;
        int right_edge = g_tiles[g_tile_count - 1].local_x +
                         g_tiles[g_tile_count - 1].draw_size / 2 + g_pad_x_px;
        if (left_edge < edge_inset)
            left_edge = edge_inset;
        if (right_edge > W - edge_inset)
            right_edge = W - edge_inset;
        if (right_edge - left_edge >= hm_pt_to_px(120.0, sc)) {
            pill_x = left_edge;
            pill_w = right_edge - left_edge;
        }
    }

    /* 1. Update tight SkyLight Dock backdrop window (g_pill_wid, level 20):
     *    Harmony Modern = floating capsule (16pt radius, 6pt bottom margin)
     *    Harmony Classic = anchored bottom shelf (6pt radius, flush to screen bottom) */
    if (g_pill_wid != 0) {
        int abs_px = g_dock_x + pill_x;
        int abs_py = g_dock_y + pill_y;
        int need_surf = (g_pill_surf == NULL);
        if (abs_px != g_pill_x || abs_py != g_pill_y || pill_w != g_pill_w || pill_h != g_pill_h) {
            g_pill_x = abs_px;
            g_pill_y = abs_py;
            g_pill_w = pill_w;
            g_pill_h = pill_h;
            /* g_pill_surf is a 100% transparent backdrop-only surface; updating
             * window bounds via SLSSetWindowShape already marks old+new rects dirty
             * without reallocating IOSurface on every hover-magnification step. */
            dock_set_window_bounds(g_pill_wid, abs_px, abs_py, pill_w, pill_h);
        }
        if (need_surf) {
            (void)dock_ensure_surface_size(&g_pill_surf, &g_pill_surf_w, &g_pill_surf_h, g_pill_wid,
                                           pill_w, pill_h);
        }
        if (g_pill_dark_applied != g_dark_mode || g_pill_family_applied != (int)g_harmony_family ||
            g_pill_blur_applied != (int)g_harmony_blur) {
            g_pill_dark_applied = g_dark_mode;
            g_pill_family_applied = (int)g_harmony_family;
            g_pill_blur_applied = (int)g_harmony_blur;
            float corner_r = (float)((is_classic ? 6.0 : 16.0) * sc);
            float blur_r = g_harmony_blur ? (float)((is_classic ? 20.0 : 28.0) * sc) : 0.0f;
            (void)SLSWindowSetBackdropMaterial(g_cid, g_pill_wid, SLBackdropMaterialDock,
                                               g_dark_mode ? SLBackdropAppearanceDark
                                                           : SLBackdropAppearanceLight,
                                               blur_r, corner_r, -1.0f);
            (void)SLSSetWindowShadowAndRimParameters(
                g_cid, g_pill_wid, (is_classic ? 10.0 : 18.0) * sc, is_classic ? 0.24 : 0.34, 0,
                (is_classic ? 3.0 : 6.0) * sc, 1);
        }
    }

    /* 2. Draw transparent overlay (icons, Classic bevel rim, thin separators, running indicators, badges) */
    if (IOSurfaceLock(g_surf, 0, NULL) != KERN_SUCCESS)
        return;
    size_t bpr = IOSurfaceGetBytesPerRow(g_surf);
    uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)H);
    if (!base) {
        IOSurfaceUnlock(g_surf, 0, NULL);
        return;
    }

    /* Harmony Classic: crisp 1pt top specular bevel rim along the anchored shelf */
    if (is_classic && pill_w > hm_pt_to_px(16.0, sc)) {
        int rim_h = hm_pt_to_px(1.0, sc);
        if (rim_h < 1)
            rim_h = 1;
        fill_rrect(base, bpr, W, H, pill_x + hm_pt_to_px(4.0, sc), pill_y,
                   pill_w - hm_pt_to_px(8.0, sc), rim_h, 0, 255, 255, 255, g_dark_mode ? 72 : 160);
    }

    uint8_t acc_r = 15, acc_g = 118, acc_b = 110;
    dock_get_accent_rgb(&acc_r, &acc_g, &acc_b);

    int prev_group = -1;
    int baseline_y = pill_y + pill_h - hm_pt_to_px(is_classic ? 9.0 : 11.0, sc);
    int min_ty = hm_pt_to_px(28.0, sc);
    int sep_w = hm_pt_to_px(1.0, sc);
    if (sep_w < 1)
        sep_w = 1;
    int sep_pad_y = hm_pt_to_px(12.0, sc);
    int tip_show = 0;
    const char *tip_text = NULL;
    int tip_anchor_x = 0;
    int tip_tile_top = pill_y;

    for (int i = 0; i < g_tile_count; i++) {
        dock_tile_t *t = &g_tiles[i];
        int grp = (t->kind == DOCK_TILE_PINNED) ? 0 : (t->kind == DOCK_TILE_TRANSIENT) ? 1 : 2;
        int sz = t->draw_size;
        int tx = t->local_x - sz / 2;

        /* Crisp 1pt translucent vertical separator between pinned, transient, and stacks */
        if (prev_group != -1 && grp != prev_group) {
            int sx = tx - (g_sep_gap_px + g_tile_gap_px) / 2;
            if (g_dark_mode)
                fill_rrect(base, bpr, W, H, sx, pill_y + sep_pad_y, sep_w, pill_h - sep_pad_y * 2,
                           0, 255, 255, 255, 64);
            else
                fill_rrect(base, bpr, W, H, sx, pill_y + sep_pad_y, sep_w, pill_h - sep_pad_y * 2,
                           0, 20, 28, 42, 56);
        }
        prev_group = grp;

        int hovered = (i == g_hover_idx);
        int pressed = (i == g_press_idx);
        int bounce_y = 0;
        if (g_bounce_active && ((g_bounce_path[0] && strcmp(t->app_path, g_bounce_path) == 0) ||
                                (g_bounce_name[0] && strcasecmp(t->name, g_bounce_name) == 0))) {
            bounce_y = (int)llround((double)g_bounce_offset_y * sc);
        }

        int hover_lift = hovered ? -hm_pt_to_px(2.0, sc) : 0;
        int press_shift = pressed ? hm_pt_to_px(2.0, sc) : 0;
        int ty = baseline_y - sz + press_shift + bounce_y + hover_lift;
        if (ty < min_ty)
            ty = min_ty;

        dock_draw_tile_icon_locked(base, bpr, W, H, t, tx, ty, sz, pressed);

        /* Running-app indicator: Harmony Modern 6x3pt accent capsule vs Classic 4x4pt dot */
        if (t->is_running && t->kind != DOCK_TILE_STACK_APPS &&
            t->kind != DOCK_TILE_STACK_DOWNLOADS) {
            int dot_y = pill_y + pill_h - hm_pt_to_px(is_classic ? 4.0 : 5.0, sc);
            if (!is_classic) {
                int cw = hm_pt_to_px(6.0, sc);
                int ch = hm_pt_to_px(3.0, sc);
                fill_rrect(base, bpr, W, H, t->local_x - cw / 2, dot_y - ch / 2, cw, ch, ch / 2,
                           acc_r, acc_g, acc_b, 245);
            } else {
                fill_circle(base, bpr, W, H, t->local_x, dot_y, (float)(2.0 * sc), acc_r, acc_g,
                            acc_b, 245);
            }
        }

        /* Red NSDockTile notification badge pill (top-right) */
        if (t->badge[0] != '\0') {
            dock_init_coretext_once();
            double bw_f = dock_measure_text(t->badge, g_font_badge);
            int bw = (int)ceil(bw_f) + hm_pt_to_px(10.0, sc);
            int min_bw = hm_pt_to_px(17.0, sc);
            if (bw < min_bw)
                bw = min_bw;
            int bh = hm_pt_to_px(16.0, sc);
            int bx = tx + sz - bw + hm_pt_to_px(5.0, sc);
            int by = ty - hm_pt_to_px(4.0, sc);
            fill_rrect(base, bpr, W, H, bx, by + hm_pt_to_px(1.0, sc), bw, bh, bh / 2, 0, 0, 0, 56);
            fill_rrect(base, bpr, W, H, bx, by, bw, bh, bh / 2, 255, 59, 48, 255);
            dock_draw_ct_text(base, bpr, W, H, t->badge, g_font_badge, bx, by, bw, bh, 1,
                              (double)(bw - hm_pt_to_px(4.0, sc)), 255, 255, 255, 255);
        }

        if (hovered && t->name[0] != '\0' && !g_ctx_open && !g_stack_open) {
            tip_show = 1;
            tip_text = t->name;
            tip_anchor_x = t->local_x;
            tip_tile_top = ty;
        }
    }

    eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_surf), bpr * (size_t)H);
    IOSurfaceUnlock(g_surf, 0, NULL);
    dock_sls_flush(g_wid, W, H);
    dock_update_tooltip_locked(tip_show, tip_text, tip_anchor_x, tip_tile_top);
    dock_write_ready_file_locked();
    dock_emit_layout_log_locked();
}

/* ---- Right-Click Frosted Context Menu Rendering & Actions ---- */

static void dock_render_ctx_locked(void) {
    if (!g_ctx_surf || g_ctx_wid == 0 || !g_ctx_open)
        return;
    dock_init_coretext_once();

    double sc = hm_clamp_scale(g_backing_scale);
    /* Sync Harmony backdrop appearance + tight bounds */
    float ctx_rad = (float)(((g_harmony_family == CUIHarmonyThemeFamilyClassic) ? 4.0 : 10.0) * sc);
    float ctx_blur = g_harmony_blur ? (float)(22.0 * sc) : 0.0f;
    (void)SLSWindowSetBackdropMaterial(g_cid, g_ctx_wid, SLBackdropMaterialMenu,
                                       g_dark_mode ? SLBackdropAppearanceDark
                                                   : SLBackdropAppearanceLight,
                                       ctx_blur, ctx_rad, -1.0f);
    (void)SLSSetWindowShadowAndRimParameters(g_cid, g_ctx_wid, 14.0 * sc, 0.32, 0, 5.0 * sc, 1);

    int W = g_ctx_w, H = g_ctx_h;
    if (dock_ensure_surface_size(&g_ctx_surf, &g_ctx_surf_w, &g_ctx_surf_h, g_ctx_wid, W, H) != 0)
        return;
    if (IOSurfaceLock(g_ctx_surf, 0, NULL) != KERN_SUCCESS)
        return;
    size_t bpr = IOSurfaceGetBytesPerRow(g_ctx_surf);
    /* Clear to fully transparent — SkyLight compositor provides the frosted glass */
    uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)H);
    if (!base) {
        IOSurfaceUnlock(g_ctx_surf, 0, NULL);
        return;
    }

    uint8_t fg_r = g_dark_mode ? 242 : 24;
    uint8_t fg_g = g_dark_mode ? 245 : 28;
    uint8_t fg_b = g_dark_mode ? 250 : 38;
    uint8_t dim_r = g_dark_mode ? 136 : 142;
    uint8_t dim_g = g_dark_mode ? 142 : 148;
    uint8_t dim_b = g_dark_mode ? 154 : 160;
    uint8_t sep_r = g_dark_mode ? 255 : 0;
    uint8_t sep_g = g_dark_mode ? 255 : 0;
    uint8_t sep_b = g_dark_mode ? 255 : 0;
    uint8_t sep_a = g_dark_mode ? 38 : 30;
    uint8_t sel_r = 15, sel_g = 118, sel_b = 110;
    dock_get_accent_rgb(&sel_r, &sel_g, &sel_b);

    int sep_inset = hm_pt_to_px(12.0, sc);
    int sep_h = (sc >= 1.5) ? 2 : 1;
    int hov_inset = hm_pt_to_px(5.0, sc);
    int hov_pad_y = hm_pt_to_px(1.0, sc);
    int hov_rad = hm_pt_to_px(5.0, sc);
    int txt_x = hm_pt_to_px(14.0, sc);

    for (int i = 0; i < g_ctx_item_count; i++) {
        dock_ctx_item_t *it = &g_ctx_items[i];
        if (it->is_sep) {
            int sy = (it->y0 + it->y1) / 2;
            fill_rrect(base, bpr, W, H, sep_inset, sy, W - sep_inset * 2, sep_h, 0, sep_r, sep_g,
                       sep_b, sep_a);
            continue;
        }
        int hov = (i == g_ctx_hover_row && it->enabled);
        if (hov) {
            fill_rrect(base, bpr, W, H, hov_inset, it->y0 + hov_pad_y, W - hov_inset * 2,
                       (it->y1 - it->y0) - hov_pad_y * 2, hov_rad, sel_r, sel_g, sel_b, 255);
        }
        uint8_t tr = hov ? 255 : (it->enabled ? fg_r : dim_r);
        uint8_t tg = hov ? 255 : (it->enabled ? fg_g : dim_g);
        uint8_t tb = hov ? 255 : (it->enabled ? fg_b : dim_b);
        dock_draw_ct_text(base, bpr, W, H, it->label, g_font_ctx, txt_x, it->y0, W - txt_x * 2,
                          it->y1 - it->y0, 0, (double)(W - txt_x * 2), tr, tg, tb, 255);
    }

    eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_ctx_surf), bpr * (size_t)H);
    IOSurfaceUnlock(g_ctx_surf, 0, NULL);
    dock_sls_flush(g_ctx_wid, W, H);
    dock_write_ready_file_locked();
}

static void dock_close_ctx_locked(void) {
    if (!g_ctx_open)
        return;
    g_ctx_open = 0;
    g_ctx_tile_idx = -1;
    g_ctx_hover_row = -1;
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    if (g_ctx_wid != 0)
        SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
    dock_render_locked();
}

static void dock_open_ctx_locked(int tile_idx) {
    if (tile_idx < 0 || tile_idx >= g_tile_count)
        return;
    double sc = hm_clamp_scale(g_backing_scale);
    int menu_w = hm_pt_to_px((double)CTX_MENU_W, sc);
    int max_h = hm_pt_to_px((double)CTX_MAX_H, sc);
    int pad_y = hm_pt_to_px((double)CTX_PAD_Y, sc);
    int row_h = hm_pt_to_px((double)CTX_ROW_H, sc);
    int sep_h = hm_pt_to_px(9.0, sc);
    if (!dock_ensure_popup_window(&g_ctx_wid, &g_ctx_surf, &g_ctx_surf_w, &g_ctx_surf_h, menu_w,
                                  max_h, 24))
        return;
    if (g_tiles[tile_idx].kind == DOCK_TILE_STACK_APPS ||
        g_tiles[tile_idx].kind == DOCK_TILE_STACK_DOWNLOADS)
        return;
    dock_close_stack_locked();

    g_ctx_tile_idx = tile_idx;
    g_ctx_target = g_tiles[tile_idx];
    g_ctx_item_count = 0;
    g_ctx_hover_row = -1;

    int y = pad_y;
    /* Row 0: Open or Show */
    dock_ctx_item_t *it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_OPEN_OR_SHOW;
    it->enabled = 1;
    snprintf(it->label, sizeof(it->label), "%s", g_ctx_target.is_running ? "Show" : "Open");
    it->y0 = y;
    it->y1 = y + row_h;
    y += row_h;

    /* Separator */
    it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->is_sep = 1;
    it->y0 = y;
    it->y1 = y + sep_h;
    y += sep_h;

    /* Options -> Keep in Dock / Remove from Dock */
    it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    if (g_ctx_target.is_pinned) {
        it->action = CTX_ACT_REMOVE_FROM_DOCK;
        it->enabled = (g_ctx_target.app_path[0] != '\0');
        snprintf(it->label, sizeof(it->label), "Remove from Dock");
    } else {
        it->action = CTX_ACT_KEEP_IN_DOCK;
        it->enabled = (g_ctx_target.app_path[0] != '\0');
        snprintf(it->label, sizeof(it->label), "Keep in Dock");
    }
    it->y0 = y;
    it->y1 = y + row_h;
    y += row_h;

    /* Quit (when running) */
    if (g_ctx_target.is_running) {
        it = &g_ctx_items[g_ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->is_sep = 1;
        it->y0 = y;
        it->y1 = y + sep_h;
        y += sep_h;

        it = &g_ctx_items[g_ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->action = CTX_ACT_QUIT;
        it->enabled = 1;
        snprintf(it->label, sizeof(it->label), "Quit");
        it->y0 = y;
        it->y1 = y + row_h;
        y += row_h;
    }

    g_ctx_w = menu_w;
    g_ctx_h = y + pad_y;
    if (g_ctx_h > max_h)
        g_ctx_h = max_h;

    int margin = hm_pt_to_px(8.0, sc);
    int menubar_h = hm_pt_to_px(HM_MENUBAR_HEIGHT_PT, sc);
    int anchor_x = g_dock_x + g_ctx_target.local_x;
    int px = anchor_x - g_ctx_w / 2;
    if (px < margin)
        px = margin;
    if (px + g_ctx_w > g_disp_w - margin)
        px = g_disp_w - g_ctx_w - margin;
    int py = g_dock_y + g_pill_y_local - g_ctx_h - hm_pt_to_px(10.0, sc);
    if (py < menubar_h + margin)
        py = menubar_h + margin;
    g_ctx_x = px;
    g_ctx_y = py;
    g_ctx_open = 1;

    dock_set_window_bounds(g_ctx_wid, g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h);
    dock_render_ctx_locked();
    SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderAbove, 0);
    dock_render_locked();
    fprintf(stderr, "DOCK: context menu opened tile=%s rect=(%d,%d %dx%d)\n", g_ctx_target.name,
            g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h);
}

/* ---- /Applications & ~/Downloads Frosted Stack Popover ---- */

static int cmp_stack_app_name(const void *a, const void *b) {
    const dock_stack_app_t *sa = (const dock_stack_app_t *)a;
    const dock_stack_app_t *sb = (const dock_stack_app_t *)b;
    return strcasecmp(sa->name, sb->name);
}

static void dock_stack_add_candidate(char paths[][256], int *n, int max_n, const char *cand) {
    if (!cand || !cand[0] || *n >= max_n)
        return;
    if (access(cand, F_OK) != 0)
        return;
    const char *base = strrchr(cand, '/');
    base = base ? (base + 1) : cand;
    if (dock_app_bundle_is_test_harness(cand, base))
        return;
    for (int i = 0; i < *n; i++) {
        if (strcmp(paths[i], cand) == 0)
            return;
    }
    strncpy(paths[*n], cand, 255);
    paths[*n][255] = '\0';
    (*n)++;
}

static void dock_scan_applications_stack_locked(void) {
    g_stack_app_count = 0;
    char paths[DOCK_MAX_STACK_APPS][256];
    int n = 0;
    static const char *const kScanDirs[] = {"/Applications", "/System/Applications",
                                            "/usr/local/Applications", NULL};
    for (int di = 0; kScanDirs[di] != NULL && n < DOCK_MAX_STACK_APPS; di++) {
        DIR *d = opendir(kScanDirs[di]);
        if (d == NULL)
            continue;
        struct dirent *de;
        while ((de = readdir(d)) != NULL && n < DOCK_MAX_STACK_APPS) {
            size_t len = strlen(de->d_name);
            if (len > 4 && strcasecmp(de->d_name + len - 4, ".app") == 0) {
                char cand[256];
                snprintf(cand, sizeof(cand), "%s/%s", kScanDirs[di], de->d_name);
                char plist_p[300], macos_p[300];
                snprintf(plist_p, sizeof(plist_p), "%s/Contents/Info.plist", cand);
                snprintf(macos_p, sizeof(macos_p), "%s/Contents/MacOS", cand);
                if (access(plist_p, F_OK) == 0 || access(macos_p, F_OK) == 0)
                    dock_stack_add_candidate(paths, &n, DOCK_MAX_STACK_APPS, cand);
            }
        }
        closedir(d);
    }
    /* Include user-facing CoreServices apps in the Applications stack */
    static const char *const kCoreUserApps[] = {"/System/Library/CoreServices/Atlas.app",
                                                "/System/Library/CoreServices/DiskImageMounter.app",
                                                "/System/Library/CoreServices/Installer.app", NULL};
    for (int ci = 0; kCoreUserApps[ci] != NULL && n < DOCK_MAX_STACK_APPS; ci++) {
        dock_stack_add_candidate(paths, &n, DOCK_MAX_STACK_APPS, kCoreUserApps[ci]);
    }

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    for (int i = 0; i < n && g_stack_app_count < 12; i++) {
        NSString *nsPath = [NSString stringWithUTF8String:paths[i]];
        NSDictionary *info =
            [NSDictionary dictionaryWithContentsOfFile:
                              [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"]];
        NSString *name = [info objectForKey:@"CFBundleDisplayName"];
        if (!name)
            name = [info objectForKey:@"CFBundleName"];
        if (!name)
            name = [[nsPath lastPathComponent] stringByDeletingPathExtension];
        NSString *bid = [info objectForKey:@"CFBundleIdentifier"];
        const char *name_c = [name isKindOfClass:[NSString class]] ? [name UTF8String] : "App";
        const char *bid_c = [bid isKindOfClass:[NSString class]] ? [bid UTF8String] : "";

        /* Deduplicate aliases/symlinks by bundle ID or display name */
        int dup = 0;
        for (int j = 0; j < g_stack_app_count; j++) {
            if ((bid_c[0] && g_stack_apps[j].bundle_id[0] &&
                 strcasecmp(g_stack_apps[j].bundle_id, bid_c) == 0) ||
                strcasecmp(g_stack_apps[j].name, name_c) == 0) {
                dup = 1;
                break;
            }
        }
        if (dup)
            continue;

        dock_stack_app_t *sa = &g_stack_apps[g_stack_app_count++];
        memset(sa, 0, sizeof(*sa));
        strncpy(sa->app_path, paths[i], sizeof(sa->app_path) - 1);
        strncpy(sa->name, name_c ?: "App", sizeof(sa->name) - 1);
        if (bid_c[0])
            strncpy(sa->bundle_id, bid_c, sizeof(sa->bundle_id) - 1);
        dock_color_for_name(sa->name, &sa->cr, &sa->cg, &sa->cb);
        dock_icon_entry_t *ic = dock_load_icon_locked(sa->app_path);
        sa->icon_src = ic ? ic->source_kind : 0;
    }
    [pool release];

    if (g_stack_app_count > 1)
        qsort(g_stack_apps, (size_t)g_stack_app_count, sizeof(g_stack_apps[0]), cmp_stack_app_name);
}

static void dock_scan_downloads_stack_locked(void) {
    g_stack_app_count = 0;
    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    char dl_dir[256];
    snprintf(dl_dir, sizeof(dl_dir), "%s/Downloads", home);

    char names[DOCK_MAX_STACK_APPS][128];
    int n = 0;
    DIR *d = opendir(dl_dir);
    if (d != NULL) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && n < DOCK_MAX_STACK_APPS) {
            if (de->d_name[0] == '.')
                continue;
            strncpy(names[n], de->d_name, sizeof(names[0]) - 1);
            names[n][sizeof(names[0]) - 1] = '\0';
            n++;
        }
        closedir(d);
    }
    if (n > 1)
        qsort(names, (size_t)n, sizeof(names[0]), cmp_cstr);

    for (int i = 0; i < n && g_stack_app_count < 12; i++) {
        dock_stack_app_t *sa = &g_stack_apps[g_stack_app_count++];
        memset(sa, 0, sizeof(*sa));
        strncpy(sa->name, names[i], sizeof(sa->name) - 1);
        snprintf(sa->app_path, sizeof(sa->app_path), "%s/%s", dl_dir, names[i]);
        dock_color_for_name(sa->name, &sa->cr, &sa->cg, &sa->cb);
        size_t nl = strlen(names[i]);
        if (nl > 4 && strcmp(names[i] + nl - 4, ".app") == 0) {
            dock_icon_entry_t *ic = dock_load_icon_locked(sa->app_path);
            sa->icon_src = ic ? ic->source_kind : 0;
        }
    }
}

static void dock_render_stack_locked(void) {
    if (!g_stack_surf || g_stack_wid == 0 || !g_stack_open)
        return;
    dock_init_coretext_once();

    double sc_mat = hm_clamp_scale(g_backing_scale);
    /* Sync frosted glass popover backdrop material */
    (void)SLSWindowSetBackdropMaterial(
        g_cid, g_stack_wid, SLBackdropMaterialPopover,
        g_dark_mode ? SLBackdropAppearanceDark : SLBackdropAppearanceLight,
        g_harmony_blur ? (float)(24.0 * sc_mat) : 0.0f,
        (float)(((g_harmony_family == CUIHarmonyThemeFamilyClassic) ? 6.0 : 14.0) * sc_mat), -1.0f);
    (void)SLSSetWindowShadowAndRimParameters(g_cid, g_stack_wid, 18.0 * sc_mat, 0.36, 0,
                                             6.0 * sc_mat, 1);

    int W = g_stack_w, H = g_stack_h;
    if (dock_ensure_surface_size(&g_stack_surf, &g_stack_surf_w, &g_stack_surf_h, g_stack_wid, W,
                                 H) != 0)
        return;
    if (IOSurfaceLock(g_stack_surf, 0, NULL) != KERN_SUCCESS)
        return;
    size_t bpr = IOSurfaceGetBytesPerRow(g_stack_surf);
    /* Clear to transparent — SkyLight compositor renders the frosted glass */
    uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)H);
    if (!base) {
        IOSurfaceUnlock(g_stack_surf, 0, NULL);
        return;
    }

    uint8_t fg_r = g_dark_mode ? 244 : 22;
    uint8_t fg_g = g_dark_mode ? 247 : 26;
    uint8_t fg_b = g_dark_mode ? 252 : 36;
    uint8_t sub_r = g_dark_mode ? 186 : 74;
    uint8_t sub_g = g_dark_mode ? 194 : 84;
    uint8_t sub_b = g_dark_mode ? 208 : 102;
    uint8_t sep_r = g_dark_mode ? 255 : 0;
    uint8_t sep_g = g_dark_mode ? 255 : 0;
    uint8_t sep_b = g_dark_mode ? 255 : 0;
    uint8_t sep_a = g_dark_mode ? 34 : 26;
    uint8_t sel_r = 15, sel_g = 118, sel_b = 110;
    dock_get_accent_rgb(&sel_r, &sel_g, &sel_b);

    double sc = hm_clamp_scale(g_backing_scale);
    int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
    int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
    int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
    int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
    int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
    int cnt_w = hm_pt_to_px(80.0, sc);
    int isz = hm_pt_to_px(44.0, sc);
    int pad2 = hm_pt_to_px(2.0, sc);
    int pad4 = hm_pt_to_px(4.0, sc);
    int pad6 = hm_pt_to_px(6.0, sc);
    int lbl_h = hm_pt_to_px(20.0, sc);

    /* Header title + subtle right-aligned item count */
    const char *sname = (g_stack_kind == DOCK_TILE_STACK_DOWNLOADS) ? "Downloads" : "Applications";
    char cnt_str[32];
    snprintf(cnt_str, sizeof(cnt_str), "%d %s", g_stack_app_count,
             g_stack_app_count == 1 ? "item" : "items");
    dock_draw_ct_text(base, bpr, W, H, sname, g_font_hdr, pad_x, pad2, W - pad_x * 2 - cnt_w,
                      hdr_h - pad4, 0, (double)(W - pad_x * 2 - cnt_w), fg_r, fg_g, fg_b, 255);
    dock_draw_ct_text(base, bpr, W, H, cnt_str, g_font_hdr_sub, W - pad_x - cnt_w, pad2, cnt_w,
                      hdr_h - pad4, 2, (double)cnt_w, sub_r, sub_g, sub_b, 255);
    fill_rrect(base, bpr, W, H, pad_x, hdr_h - 1, W - pad_x * 2, (sc >= 1.5) ? 2 : 1, 0, sep_r,
               sep_g, sep_b, sep_a);

    if (g_stack_app_count == 0) {
        dock_draw_ct_text(base, bpr, W, H, "Folder is empty", g_font_ctx, 0, hdr_h + pad_y, W,
                          cell_h, 1, (double)(W - pad_x * 2), sub_r, sub_g, sub_b, 255);
    }

    for (int i = 0; i < g_stack_app_count; i++) {
        int col = i % STACK_COLS;
        int row = i / STACK_COLS;
        int cx0 = pad_x + col * cell_w;
        int cy0 = hdr_h + pad_y + row * cell_h;
        int hov = (i == g_stack_hover_idx);

        if (hov) {
            fill_rrect(base, bpr, W, H, cx0 + pad2, cy0 + pad2, cell_w - pad4, cell_h - pad4,
                       hm_pt_to_px(9.0, sc), sel_r, sel_g, sel_b, g_dark_mode ? 225 : 230);
        }

        int ix = cx0 + (cell_w - isz) / 2;
        int iy = cy0 + pad6;
        if (g_stack_kind == DOCK_TILE_STACK_APPS || g_stack_apps[i].icon_src != 0) {
            dock_draw_app_icon_locked(base, bpr, W, H, g_stack_apps[i].name,
                                      g_stack_apps[i].bundle_id, g_stack_apps[i].app_path,
                                      DOCK_TILE_PINNED, ix, iy, isz, 0);
        } else {
            squircle_style_t st = dock_style_for_app(g_stack_apps[i].name, "", DOCK_TILE_PINNED);
            dock_draw_squircle_icon_locked(base, bpr, W, H, ix, iy, isz, 0, &st);
        }

        /* Crisp CoreText centered label with automatic ellipsis truncation */
        dock_draw_ct_text(base, bpr, W, H, g_stack_apps[i].name, g_font_stack, cx0 + pad2,
                          iy + isz + pad4, cell_w - pad4, lbl_h, 1, (double)(cell_w - pad6),
                          hov ? 255 : fg_r, hov ? 255 : fg_g, hov ? 255 : fg_b,
                          hov ? 255 : (g_dark_mode ? 236 : 230));
    }

    eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_stack_surf), bpr * (size_t)H);
    IOSurfaceUnlock(g_stack_surf, 0, NULL);
    dock_sls_flush(g_stack_wid, W, H);
    dock_write_ready_file_locked();
}

static void dock_close_stack_locked(void) {
    if (!g_stack_open)
        return;
    g_stack_open = 0;
    g_stack_hover_idx = -1;
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    if (g_stack_wid != 0)
        SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderOut, 0);
    dock_render_locked();
    fprintf(stderr, "DOCK: %s stack popup closed\n",
            g_stack_kind == DOCK_TILE_STACK_DOWNLOADS ? "Downloads" : "Applications");
}

static void dock_open_stack_locked(dock_tile_kind_t kind) {
    double sc = hm_clamp_scale(g_backing_scale);
    int box_w = hm_pt_to_px((double)STACK_MAX_W, sc);
    int max_h = hm_pt_to_px((double)STACK_MAX_H, sc);
    if (!dock_ensure_popup_window(&g_stack_wid, &g_stack_surf, &g_stack_surf_w, &g_stack_surf_h,
                                  box_w, max_h, 23))
        return;
    dock_close_ctx_locked();
    g_stack_kind = kind;
    if (kind == DOCK_TILE_STACK_DOWNLOADS)
        dock_scan_downloads_stack_locked();
    else
        dock_scan_applications_stack_locked();

    int rows = (g_stack_app_count + STACK_COLS - 1) / STACK_COLS;
    if (rows < 1)
        rows = 1;
    if (rows > 3)
        rows = 3;
    int box_h = hm_pt_to_px((double)(STACK_HEADER_H + STACK_PAD_Y * 2 + rows * STACK_CELL_H), sc);
    if (box_h > max_h)
        box_h = max_h;

    /* Find stack tile center */
    int anchor_x = g_dock_x + g_dock_w - hm_pt_to_px(40.0, sc);
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == kind) {
            anchor_x = g_dock_x + g_tiles[i].local_x;
            break;
        }
    }
    int margin = hm_pt_to_px(8.0, sc);
    int px = anchor_x - box_w / 2;
    if (px + box_w > g_disp_w - margin)
        px = g_disp_w - box_w - margin;
    if (px < margin)
        px = margin;
    int menubar_h = hm_pt_to_px(HM_MENUBAR_HEIGHT_PT, sc);
    int py = g_dock_y + g_pill_y_local - box_h - hm_pt_to_px(10.0, sc);
    if (py < menubar_h + margin)
        py = menubar_h + margin;

    g_stack_x = px;
    g_stack_y = py;
    g_stack_w = box_w;
    g_stack_h = box_h;
    g_stack_hover_idx = -1;
    g_stack_open = 1;

    dock_set_window_bounds(g_stack_wid, g_stack_x, g_stack_y, g_stack_w, g_stack_h);
    dock_render_stack_locked();
    SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderAbove, 0);
    dock_render_locked();
    fprintf(stderr, "DOCK: %s stack popup opened count=%d rect=(%d,%d %dx%d)\n",
            kind == DOCK_TILE_STACK_DOWNLOADS ? "Downloads" : "Applications", g_stack_app_count,
            g_stack_x, g_stack_y, g_stack_w, g_stack_h);
}

/* ---- com.apple.dock.server Mach IPC Thread ---- */

static void *dock_ipc_thread(void *arg) {
    mach_port_t svc = *(mach_port_t *)arg;
    unsigned char buf[1024];
    while (!g_stop) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        kern_return_t kr =
            mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf), svc, 500, MACH_PORT_NULL);
        if (kr == MACH_RCV_TIMED_OUT)
            continue;
        if (kr != KERN_SUCCESS)
            break;

        if (h->msgh_id == DOCK_MSG_SET_BADGE) {
            dock_msg_set_badge_req_t *req = (dock_msg_set_badge_req_t *)h;
            const char *key = req->bundle_id[0] ? req->bundle_id : req->app_name;
            pthread_mutex_lock(&g_lock);
            int slot = -1;
            for (int i = 0; i < 16; i++) {
                if (g_badges[i].used && strcasecmp(g_badges[i].key, key) == 0) {
                    slot = i;
                    break;
                }
                if (!g_badges[i].used && slot < 0)
                    slot = i;
            }
            if (slot >= 0 && key[0] != '\0') {
                g_badges[slot].used = 1;
                strncpy(g_badges[slot].key, key, sizeof(g_badges[slot].key) - 1);
                strncpy(g_badges[slot].badge, req->badge, DOCK_BADGE_MAX - 1);
            }
            ca_msg_win_list_rep_t wl;
            memset(&wl, 0, sizeof(wl));
            dock_sls_win_list(&wl);
            dock_rebuild_tiles_locked(&wl);
            dock_render_locked();
            uint32_t tc = (uint32_t)g_tile_count;
            pthread_mutex_unlock(&g_lock);
            fprintf(stderr, "DOCK: NSDockTile badge key=%s badge='%s'\n", key, req->badge);

            dock_msg_set_badge_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = DOCK_MSG_SET_BADGE + 100;
            rep.status = 0;
            rep.tile_count = tc;
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == DOCK_MSG_QUERY) {
            ca_msg_win_list_rep_t wl;
            memset(&wl, 0, sizeof(wl));
            int wl_ok = (dock_sls_win_list(&wl) == 0);
            dock_msg_query_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = DOCK_MSG_QUERY + 100;
            pthread_mutex_lock(&g_lock);
            if (wl_ok) {
                dock_rebuild_tiles_locked(&wl);
                dock_render_locked();
            }
            rep.dock_x = g_dock_x;
            rep.dock_y = g_dock_y;
            rep.dock_w = g_dock_w;
            rep.dock_h = g_dock_h;
            uint32_t out_n = 0;
            for (int i = 0; i < g_tile_count && out_n < 16; i++) {
                if (g_tiles[i].kind == DOCK_TILE_STACK_APPS ||
                    g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS)
                    continue;
                if (g_tiles[i].is_running)
                    rep.running_count++;
                if (g_tiles[i].is_minimized)
                    rep.minimized_count++;
                rep.tile_centers_x[out_n] = g_dock_x + g_tiles[i].local_x;
                strncpy(rep.tile_names[out_n], g_tiles[i].name, 31);
                strncpy(rep.tile_badges[out_n], g_tiles[i].badge, 15);
                out_n++;
            }
            rep.tile_count = out_n;
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }
    }
    return NULL;
}

/* ---- Pointer & Keyboard Input Routing ---- */

static uint32_t dock_combine_buttons(uint64_t sid, uint32_t mask) {
    int idx = -1;
    for (int i = 0; i < g_btn_sender_count; i++) {
        if (g_btn_senders[i] == sid) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        if (g_btn_sender_count < 4)
            idx = g_btn_sender_count++;
        else
            idx = 0;
        g_btn_senders[idx] = sid;
    }
    g_btn_masks[idx] = mask;
    uint32_t combined = 0;
    for (int i = 0; i < g_btn_sender_count; i++)
        combined |= g_btn_masks[i];
    return combined;
}

static int dock_query_cursor(int *out_x, int *out_y) {
    if (g_carender == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    union {
        ca_msg_desktop_ctrl_req_t req;
        ca_msg_desktop_ctrl_rep_t rep;
        uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
    } u;
    memset(&u, 0, sizeof(u));
    u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    u.req.header.msgh_size = sizeof(u.req);
    u.req.header.msgh_remote_port = g_carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;
    int rc = -1;
    if (mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, 400, MACH_PORT_NULL) == KERN_SUCCESS &&
        u.rep.status == 0) {
        *out_x = u.rep.cursor_x;
        *out_y = u.rep.cursor_y;
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int dock_in_band_locked(int sx, int sy) {
    double sc = hm_clamp_scale(g_backing_scale);
    int top_y = g_dock_y + g_pill_y_local - hm_pt_to_px(18.0, sc);
    return (sy >= top_y && sy < g_dock_y + g_dock_h && sx >= g_dock_x && sx < g_dock_x + g_dock_w);
}

static int dock_hit_tile_locked(int sx, int sy) {
    if (!dock_in_band_locked(sx, sy) || g_tile_count <= 0)
        return -1;
    int lx = sx - g_dock_x;

    /* Pass 1: exact hit inside rendered icon bounds [local_x - sz/2, local_x + (sz+1)/2] */
    for (int i = 0; i < g_tile_count; i++) {
        int left = g_tiles[i].local_x - g_tiles[i].draw_size / 2;
        int right = g_tiles[i].local_x + (g_tiles[i].draw_size + 1) / 2;
        if (lx >= left && lx <= right)
            return i;
    }

    /* Pass 2: inter-tile gap nearest-neighbor strictly within half-gap (never steals across separators) */
    int best = -1;
    int best_dist = 0x7fffffff;
    int gap_half = g_tile_gap_px / 2;
    for (int i = 0; i < g_tile_count; i++) {
        int d = abs(lx - g_tiles[i].local_x);
        int max_d = g_tiles[i].draw_size / 2 + gap_half;
        if (d <= max_d && d < best_dist) {
            best_dist = d;
            best = i;
        }
    }
    return best;
}

typedef struct {
    char app_path[512];
    uint64_t launch_ms;
    sig_atomic_t reap_seq;
} dock_recent_launch_t;

#define DOCK_MAX_RECENT_LAUNCHES 16
#define DOCK_INFLIGHT_LAUNCH_MS 300ULL
static pthread_mutex_t g_launch_mu = PTHREAD_MUTEX_INITIALIZER;
static dock_recent_launch_t g_recent_launches[DOCK_MAX_RECENT_LAUNCHES];

static int dock_try_begin_launch(const char *app_path) {
    if (!app_path || !app_path[0])
        return 1;
    uint64_t now = dock_now_ms();
    sig_atomic_t seq = g_child_reap_seq;
    pthread_mutex_lock(&g_launch_mu);
    int free_slot = -1;
    int oldest_slot = 0;
    uint64_t oldest_ms = UINT64_MAX;
    for (int i = 0; i < DOCK_MAX_RECENT_LAUNCHES; i++) {
        if (g_recent_launches[i].app_path[0] == '\0') {
            if (free_slot < 0)
                free_slot = i;
            continue;
        }
        if (strcmp(g_recent_launches[i].app_path, app_path) == 0) {
            if (g_recent_launches[i].reap_seq == seq && now >= g_recent_launches[i].launch_ms &&
                (now - g_recent_launches[i].launch_ms) < DOCK_INFLIGHT_LAUNCH_MS) {
                pthread_mutex_unlock(&g_launch_mu);
                return 0;
            }
            g_recent_launches[i].launch_ms = now;
            g_recent_launches[i].reap_seq = seq;
            pthread_mutex_unlock(&g_launch_mu);
            return 1;
        }
        if (g_recent_launches[i].launch_ms < oldest_ms) {
            oldest_ms = g_recent_launches[i].launch_ms;
            oldest_slot = i;
        }
    }
    int slot = (free_slot >= 0) ? free_slot : oldest_slot;
    strncpy(g_recent_launches[slot].app_path, app_path,
            sizeof(g_recent_launches[slot].app_path) - 1);
    g_recent_launches[slot].app_path[sizeof(g_recent_launches[slot].app_path) - 1] = '\0';
    g_recent_launches[slot].launch_ms = now;
    g_recent_launches[slot].reap_seq = seq;
    pthread_mutex_unlock(&g_launch_mu);
    return 1;
}

static void *dock_action_worker(void *arg) {
    dock_tile_t *chosen = (dock_tile_t *)arg;
    if (!chosen)
        return NULL;
    int did_activate = 0;
    ca_msg_win_list_rep_t pre_wl;
    memset(&pre_wl, 0, sizeof(pre_wl));
    int have_pre_wl = (dock_sls_win_list(&pre_wl) == 0);

    if (chosen->is_minimized && chosen->wid != 0) {
        const char *atitle = chosen->win_title[0] ? chosen->win_title : chosen->name;
        int rc = dock_sls_activate(chosen->wid, atitle);
        fprintf(stderr, "DOCK: click tile=%s unminimize wid=%u rc=%d\n", chosen->name, chosen->wid,
                rc);
        did_activate = 1;
    } else if (have_pre_wl) {
        /* Raise all live onscreen windows matching this app, ending with its primary window */
        uint32_t match_wids[DOCK_MAX_TILE_WIDS];
        char match_titles[DOCK_MAX_TILE_WIDS][CA_TITLE_MAX];
        int mcnt = 0;
        uint32_t min_wid = 0;
        char min_title[CA_TITLE_MAX] = "";
        for (uint32_t i = 0; i < pre_wl.count; i++) {
            const ca_win_info_t *wi = &pre_wl.wins[i];
            int is_known_wid = (chosen->wid != 0 && wi->wid == chosen->wid);
            for (int k = 0; !is_known_wid && k < chosen->wid_count; k++) {
                if (chosen->wids[k] == wi->wid)
                    is_known_wid = 1;
            }
            pid_t opid = 0;
            char oapp[CA_TITLE_MAX] = "";
            int owner_hit = 0;
            int path_mismatch = 0;
            if (dock_owner_lookup(wi->wid, &opid, oapp, sizeof(oapp))) {
                int path_match = -1;
                if (opid > 0 && chosen->app_path[0]) {
                    path_match =
                        dock_pid_matches_app_path(opid, chosen->app_path, chosen->exec_name);
                }
                if (path_match == 0) {
                    path_mismatch = 1;
                } else if (path_match == 1 || (chosen->pid > 0 && opid == chosen->pid) ||
                           (oapp[0] && dock_title_matches_tile(oapp, chosen))) {
                    owner_hit = 1;
                }
            }
            int title_hit = (!path_mismatch && dock_title_matches_tile(wi->title, chosen));
            if (!is_known_wid && !owner_hit && !title_hit)
                continue;
            if (wi->minimized) {
                if (min_wid == 0) {
                    min_wid = wi->wid;
                    strncpy(min_title, wi->title, sizeof(min_title) - 1);
                }
                continue;
            }
            if (dock_window_is_aux_or_hidden(wi))
                continue;
            if (mcnt < DOCK_MAX_TILE_WIDS) {
                match_wids[mcnt] = wi->wid;
                strncpy(match_titles[mcnt], wi->title, CA_TITLE_MAX - 1);
                match_titles[mcnt][CA_TITLE_MAX - 1] = '\0';
                mcnt++;
            }
        }
        if (mcnt > 0) {
            int primary = mcnt - 1;
            for (int m = 0; m < mcnt; m++) {
                if (match_wids[m] == chosen->wid) {
                    primary = m;
                    break;
                }
            }
            int rc = -1;
            for (int m = 0; m < mcnt; m++) {
                if (m == primary)
                    continue;
                (void)dock_sls_activate(match_wids[m],
                                        match_titles[m][0] ? match_titles[m] : chosen->name);
            }
            rc = dock_sls_activate(match_wids[primary],
                                   match_titles[primary][0] ? match_titles[primary] : chosen->name);
            fprintf(stderr, "DOCK: click tile=%s activate wid=%u count=%d rc=%d\n", chosen->name,
                    match_wids[primary], mcnt, rc);
            did_activate = 1;
        } else if (min_wid != 0) {
            int rc = dock_sls_activate(min_wid, min_title[0] ? min_title : chosen->name);
            fprintf(stderr, "DOCK: click tile=%s restore-min wid=%u rc=%d\n", chosen->name, min_wid,
                    rc);
            did_activate = 1;
        }
    }

    if (!did_activate && (chosen->is_running || chosen->is_minimized) && chosen->wid != 0) {
        const char *atitle = chosen->win_title[0] ? chosen->win_title : chosen->name;
        int rc = dock_sls_activate(chosen->wid, atitle);
        fprintf(stderr, "DOCK: click tile=%s activate-fallback wid=%u rc=%d\n", chosen->name,
                chosen->wid, rc);
        did_activate = 1;
    }

    if (!did_activate && chosen->app_path[0] != '\0') {
        /* P2-LIVE-76 / P1-LIVE-82: match running instance by exact executable path;
         * raise an existing onscreen window if one exists, otherwise deliver reopen. */
        pid_t live_pid = dock_find_pid_for_app_path(chosen->app_path, chosen->exec_name);
        if (live_pid > 0) {
            if (have_pre_wl) {
                for (uint32_t i = 0; i < pre_wl.count; i++) {
                    const ca_win_info_t *wi = &pre_wl.wins[i];
                    pid_t opid = 0;
                    if (dock_owner_lookup(wi->wid, &opid, NULL, 0) && opid == live_pid &&
                        !dock_window_is_aux_or_hidden(wi)) {
                        const char *atitle = wi->title[0] ? wi->title : chosen->name;
                        (void)dock_sls_activate(wi->wid, atitle);
                        did_activate = 1;
                        break;
                    }
                }
            }
            if (!did_activate) {
                char topic[96];
                snprintf(topic, sizeof(topic), "org.edenos.appkit.reopenApplication.%d",
                         (int)live_pid);
                uint32_t nrc = notify_post(topic);
                did_activate = (nrc == NOTIFY_STATUS_OK) ? 1 : 0;
                fprintf(stderr,
                        "DOCK: click tile=%s already running pid=%d "
                        "(activated=%d, sent reopen rc=%u)\n",
                        chosen->name, (int)live_pid, did_activate, (unsigned)nrc);
            } else {
                fprintf(stderr,
                        "DOCK: click tile=%s already running pid=%d (activated=1, raised window)\n",
                        chosen->name, (int)live_pid);
            }
        } else if (!dock_try_begin_launch(chosen->app_path)) {
            fprintf(stderr, "DOCK: click tile=%s launch already in flight path=%s (skipped)\n",
                    chosen->name, chosen->app_path);
        } else {
            struct stat sb;
            Boolean is_dir =
                (stat(chosen->app_path, &sb) == 0 && S_ISDIR(sb.st_mode)) ? true : false;
            CFURLRef url = CFURLCreateFromFileSystemRepresentation(
                kCFAllocatorDefault, (const UInt8 *)chosen->app_path,
                (CFIndex)strlen(chosen->app_path), is_dir);
            OSStatus st = -1;
            if (url != NULL) {
                st = LSOpenCFURLRef(url, NULL);
                CFRelease(url);
            }
            fprintf(stderr, "DOCK: click tile=%s launched path=%s via LSOpenCFURLRef st=%d\n",
                    chosen->name, chosen->app_path, (int)st);
        }
    }
    free(chosen);
    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    int wl_ok = did_activate ? (dock_sls_win_list(&wl) == 0) : 0;
    pthread_mutex_lock(&g_lock);
    if (wl_ok)
        dock_rebuild_tiles_locked(&wl);
    if (g_press_idx != -1 || wl_ok) {
        g_press_idx = -1;
        dock_render_locked();
    }
    pthread_mutex_unlock(&g_lock);
    return NULL;
}

static void dock_launch_tile_async(const dock_tile_t *src, int start_bounce) {
    dock_tile_t *chosen = (dock_tile_t *)malloc(sizeof(dock_tile_t));
    if (!chosen)
        return;
    *chosen = *src;
    if (start_bounce && !chosen->is_running) {
        pthread_mutex_lock(&g_lock);
        g_bounce_active = 1;
        strncpy(g_bounce_name, chosen->name, sizeof(g_bounce_name) - 1);
        strncpy(g_bounce_path, chosen->app_path, sizeof(g_bounce_path) - 1);
        g_bounce_start_ms = dock_now_ms();
        g_bounce_offset_y = -6;
        dock_render_locked();
        pthread_mutex_unlock(&g_lock);
        fprintf(stderr, "DOCK: launch bounce started app=%s\n", chosen->name);
    }
    pthread_t th;
    if (pthread_create(&th, NULL, dock_action_worker, chosen) == 0)
        pthread_detach(th);
    else
        dock_action_worker(chosen);
}

static void dock_execute_ctx_action(int action, const dock_tile_t *target) {
    if (action == CTX_ACT_OPEN_OR_SHOW) {
        dock_launch_tile_async(target, !target->is_running);
    } else if (action == CTX_ACT_KEEP_IN_DOCK) {
        pthread_mutex_lock(&g_lock);
        dock_add_pin_path_locked(target->app_path);
        dock_save_prefs_locked();
        ca_msg_win_list_rep_t wl;
        memset(&wl, 0, sizeof(wl));
        dock_sls_win_list(&wl);
        dock_rebuild_tiles_locked(&wl);
        dock_render_locked();
        pthread_mutex_unlock(&g_lock);
        fprintf(stderr, "DOCK: context menu Keep in Dock path=%s\n", target->app_path);
    } else if (action == CTX_ACT_REMOVE_FROM_DOCK) {
        pthread_mutex_lock(&g_lock);
        dock_remove_pin_path_locked(target->app_path);
        dock_save_prefs_locked();
        ca_msg_win_list_rep_t wl;
        memset(&wl, 0, sizeof(wl));
        dock_sls_win_list(&wl);
        dock_rebuild_tiles_locked(&wl);
        dock_render_locked();
        pthread_mutex_unlock(&g_lock);
        fprintf(stderr, "DOCK: context menu Remove from Dock path=%s\n", target->app_path);
    } else if (action == CTX_ACT_QUIT) {
        pid_t pids[16];
        int npids = 0;
        if (target->app_path[0]) {
            npids = dock_collect_pids_for_app_path(target->app_path, target->exec_name, 1, pids,
                                                   (int)(sizeof(pids) / sizeof(pids[0])));
        }
        if (target->pid > 1) {
            int seen = 0;
            for (int i = 0; i < npids; i++) {
                if (pids[i] == target->pid) {
                    seen = 1;
                    break;
                }
            }
            if (!seen && npids < (int)(sizeof(pids) / sizeof(pids[0])))
                pids[npids++] = target->pid;
        }
        if (npids == 0) {
            pid_t fallback = dock_find_pid_for_app(target->name, target->exec_name, NULL, 0);
            if (fallback > 1)
                pids[npids++] = fallback;
        }
        if (npids > 0) {
            for (int i = 0; i < npids; i++) {
                int krc = kill(pids[i], SIGTERM);
                fprintf(stderr, "DOCK: context menu Quit name=%s pid=%d rc=%d\n", target->name,
                        (int)pids[i], krc);
            }
            if (target->wid == 0) {
                for (int w = 0; w < 8; w++) {
                    int any_alive = 0;
                    for (int i = 0; i < npids; i++) {
                        if (kill(pids[i], 0) == 0) {
                            any_alive = 1;
                            break;
                        }
                    }
                    if (!any_alive)
                        break;
                    usleep(25000);
                }
                pthread_mutex_lock(&g_lock);
                ca_msg_win_list_rep_t wl;
                memset(&wl, 0, sizeof(wl));
                dock_sls_win_list(&wl);
                dock_rebuild_tiles_locked(&wl);
                dock_render_locked();
                pthread_mutex_unlock(&g_lock);
            }
        } else {
            fprintf(stderr, "DOCK: context menu Quit name=%s pid=not_found\n", target->name);
        }
    }
}

static void dock_handle_left_click(int sx, int sy) {
    /* 1. If context menu is open, handle item click or outside dismiss */
    int ctx_act = CTX_ACT_NONE;
    dock_tile_t ctx_tgt;
    memset(&ctx_tgt, 0, sizeof(ctx_tgt));
    int handled_ctx = 0;

    pthread_mutex_lock(&g_lock);
    if (g_ctx_open) {
        if (sx >= g_ctx_x && sx < g_ctx_x + g_ctx_w && sy >= g_ctx_y && sy < g_ctx_y + g_ctx_h) {
            int ly = sy - g_ctx_y;
            for (int i = 0; i < g_ctx_item_count; i++) {
                if (!g_ctx_items[i].is_sep && g_ctx_items[i].enabled && ly >= g_ctx_items[i].y0 &&
                    ly < g_ctx_items[i].y1) {
                    ctx_act = g_ctx_items[i].action;
                    ctx_tgt = g_ctx_target;
                    break;
                }
            }
        }
        dock_close_ctx_locked();
        handled_ctx = 1;
    }
    pthread_mutex_unlock(&g_lock);

    if (handled_ctx) {
        if (ctx_act != CTX_ACT_NONE)
            dock_execute_ctx_action(ctx_act, &ctx_tgt);
        return;
    }

    /* 2. If /Applications or ~/Downloads stack popup is open, handle app click or outside dismiss */
    dock_tile_t stack_launch;
    int do_stack_launch = 0;
    int handled_stack = 0;
    pthread_mutex_lock(&g_lock);
    if (g_stack_open) {
        if (sx >= g_stack_x && sx < g_stack_x + g_stack_w && sy >= g_stack_y &&
            sy < g_stack_y + g_stack_h) {
            double sc = hm_clamp_scale(g_backing_scale);
            int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
            int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
            int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
            int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
            int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
            int lx = sx - g_stack_x - pad_x;
            int ly = sy - (g_stack_y + hdr_h + pad_y);
            if (lx >= 0 && ly >= 0 && cell_w > 0 && cell_h > 0) {
                int col = lx / cell_w;
                int row = ly / cell_h;
                int idx = row * STACK_COLS + col;
                if (col >= 0 && col < STACK_COLS && idx >= 0 && idx < g_stack_app_count) {
                    memset(&stack_launch, 0, sizeof(stack_launch));
                    strncpy(stack_launch.name, g_stack_apps[idx].name,
                            sizeof(stack_launch.name) - 1);
                    strncpy(stack_launch.app_path, g_stack_apps[idx].app_path,
                            sizeof(stack_launch.app_path) - 1);
                    populate_tile_from_bundle(&stack_launch, g_stack_apps[idx].app_path);
                    do_stack_launch = 1;
                }
            }
        }
        dock_close_stack_locked();
        handled_stack = 1;
    }
    pthread_mutex_unlock(&g_lock);

    if (handled_stack) {
        if (do_stack_launch)
            dock_launch_tile_async(&stack_launch, 1);
        return;
    }

    /* 3. Regular Dock tile click */
    dock_tile_t chosen;
    int launch = 0;
    pthread_mutex_lock(&g_lock);
    if (dock_in_band_locked(sx, sy)) {
        g_hover_active = 1;
        g_hover_local_x = sx - g_dock_x;
        dock_compute_layout_locked();
    }
    int idx = dock_hit_tile_locked(sx, sy);
    if (idx >= 0) {
        if (g_tiles[idx].kind == DOCK_TILE_STACK_APPS ||
            g_tiles[idx].kind == DOCK_TILE_STACK_DOWNLOADS) {
            dock_open_stack_locked(g_tiles[idx].kind);
        } else {
            chosen = g_tiles[idx];
            g_press_idx = idx;
            g_hover_idx = idx;
            dock_render_locked();
            launch = 1;
        }
    } else if (g_hover_active || g_hover_idx != -1 || g_press_idx != -1) {
        g_hover_active = 0;
        g_hover_local_x = -1;
        g_hover_idx = -1;
        g_press_idx = -1;
        dock_render_locked();
    }
    pthread_mutex_unlock(&g_lock);

    if (launch)
        dock_launch_tile_async(&chosen, !chosen.is_running);
}

static void dock_handle_right_click(int sx, int sy) {
    pthread_mutex_lock(&g_lock);
    if (dock_in_band_locked(sx, sy)) {
        g_hover_active = 1;
        g_hover_local_x = sx - g_dock_x;
        dock_compute_layout_locked();
    }
    int idx = dock_hit_tile_locked(sx, sy);
    if (idx >= 0 && g_tiles[idx].kind != DOCK_TILE_STACK_APPS &&
        g_tiles[idx].kind != DOCK_TILE_STACK_DOWNLOADS) {
        dock_open_ctx_locked(idx);
    } else {
        dock_close_ctx_locked();
        dock_close_stack_locked();
    }
    pthread_mutex_unlock(&g_lock);
}

static void dock_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)target;
    (void)refcon;
    (void)sender;
    if (!event)
        return;

    uint32_t etype = (uint32_t)IOHIDEventGetType(event);
    if (etype == kIOHIDEventTypeKeyboard) {
        int64_t usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        int64_t down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        if (usage == 0xE0)
            g_ctrl_left = (down != 0);
        else if (usage == 0xE4)
            g_ctrl_right = (down != 0);
        else if (usage == 0x29 && down != 0) {
            /* Escape key dismisses context menu and /Applications stack popup */
            pthread_mutex_lock(&g_lock);
            dock_close_ctx_locked();
            dock_close_stack_locked();
            pthread_mutex_unlock(&g_lock);
        }
        return;
    }

    if (etype != kIOHIDEventTypePointer)
        return;

    double rx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
    double ry = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
    uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
    uint64_t sid = IOHIDEventGetSenderID(event);
    /* A mouse delta such as (1,0) also lies within 0..1, so only the flag can tell. */
    int absolute = (IOHIDEventGetEventFlags(event) & kIOHIDEventOptionIsAbsolute) != 0;
    if (absolute && (rx != 0.0 || ry != 0.0)) {
        int max_x = (g_disp_w > 1) ? (g_disp_w - 1) : 0;
        int max_y = (g_disp_h > 1) ? (g_disp_h - 1) : 0;
        g_cur_x = (int)llround(rx * (double)max_x);
        g_cur_y = (int)llround(ry * (double)max_y);
        if (g_cur_x < 0)
            g_cur_x = 0;
        if (g_cur_y < 0)
            g_cur_y = 0;
        if (g_cur_x > max_x)
            g_cur_x = max_x;
        if (g_cur_y > max_y)
            g_cur_y = max_y;
        g_last_hid_move_ms = g_last_abs_hid_ms = dock_now_ms();
    } else if (rx != 0.0 || ry != 0.0) {
        g_cur_x += (int)llround(rx);
        g_cur_y += (int)llround(ry);
        if (g_cur_x < 0)
            g_cur_x = 0;
        if (g_cur_y < 0)
            g_cur_y = 0;
        if (g_cur_x >= g_disp_w)
            g_cur_x = g_disp_w - 1;
        if (g_cur_y >= g_disp_h)
            g_cur_y = g_disp_h - 1;
        g_last_hid_move_ms = dock_now_ms();
    }

    uint32_t combined = dock_combine_buttons(sid, btn);
    int left_down = (combined & 1u) && !(g_prev_btn & 1u);
    int left_up = !(combined & 1u) && (g_prev_btn & 1u);
    int right_down = (combined & 2u) && !(g_prev_btn & 2u);
    g_prev_btn = combined;

    if (right_down || (left_down && (g_ctrl_left || g_ctrl_right))) {
        if (g_last_abs_hid_ms == 0 || (dock_now_ms() - g_last_abs_hid_ms > 2000)) {
            int qx = g_cur_x, qy = g_cur_y;
            if (dock_query_cursor(&qx, &qy) == 0) {
                g_cur_x = qx;
                g_cur_y = qy;
            }
        }
        dock_handle_right_click(g_cur_x, g_cur_y);
        return;
    }
    if (left_down) {
        if (g_last_abs_hid_ms == 0 || (dock_now_ms() - g_last_abs_hid_ms > 2000)) {
            int qx = g_cur_x, qy = g_cur_y;
            if (dock_query_cursor(&qx, &qy) == 0) {
                g_cur_x = qx;
                g_cur_y = qy;
            }
        }
        dock_handle_left_click(g_cur_x, g_cur_y);
        return;
    }
    if (left_up) {
        pthread_mutex_lock(&g_lock);
        if (g_press_idx != -1) {
            g_press_idx = -1;
            dock_render_locked();
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }

    /* Hover tracking for Context Menu */
    if (g_ctx_open) {
        pthread_mutex_lock(&g_lock);
        int nr = -1;
        if (g_cur_x >= g_ctx_x && g_cur_x < g_ctx_x + g_ctx_w && g_cur_y >= g_ctx_y &&
            g_cur_y < g_ctx_y + g_ctx_h) {
            int ly = g_cur_y - g_ctx_y;
            for (int i = 0; i < g_ctx_item_count; i++) {
                if (!g_ctx_items[i].is_sep && g_ctx_items[i].enabled && ly >= g_ctx_items[i].y0 &&
                    ly < g_ctx_items[i].y1) {
                    nr = i;
                    break;
                }
            }
        }
        if (nr != g_ctx_hover_row) {
            g_ctx_hover_row = nr;
            dock_render_ctx_locked();
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }

    /* Hover tracking for /Applications & ~/Downloads Stack Popup */
    if (g_stack_open) {
        pthread_mutex_lock(&g_lock);
        int ns = -1;
        if (g_cur_x >= g_stack_x && g_cur_x < g_stack_x + g_stack_w && g_cur_y >= g_stack_y &&
            g_cur_y < g_stack_y + g_stack_h) {
            double sc = hm_clamp_scale(g_backing_scale);
            int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
            int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
            int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
            int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
            int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
            int lx = g_cur_x - g_stack_x - pad_x;
            int ly = g_cur_y - (g_stack_y + hdr_h + pad_y);
            if (lx >= 0 && ly >= 0 && cell_w > 0 && cell_h > 0) {
                int col = lx / cell_w;
                int row = ly / cell_h;
                int idx = row * STACK_COLS + col;
                if (col >= 0 && col < STACK_COLS && idx >= 0 && idx < g_stack_app_count)
                    ns = idx;
            }
        }
        if (ns != g_stack_hover_idx) {
            g_stack_hover_idx = ns;
            dock_render_stack_locked();
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }

    /* Fast-path pointer motion outside Dock band when not hovering */
    int wake_loop = 0;
    pthread_mutex_lock(&g_lock);
    int in_band = dock_in_band_locked(g_cur_x, g_cur_y);
    if (!g_hover_active && !in_band) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    if (in_band) {
        int new_lx = g_cur_x - g_dock_x;
        int old_hover = g_hover_idx;
        int old_lx = g_hover_local_x;
        int was_active = g_hover_active;
        g_hover_active = 1;
        g_hover_local_x = new_lx;
        dock_compute_layout_locked();
        g_hover_idx = dock_hit_tile_locked(g_cur_x, g_cur_y);
        if (!was_active || g_hover_idx != old_hover || abs(new_lx - old_lx) >= 2) {
            int was_pending = g_hover_render_pending;
            g_hover_render_pending = 1;
            if (!was_active || g_hover_idx != old_hover) {
                g_hover_render_urgent = 1;
            }
            if (!was_pending) {
                wake_loop = 1;
            }
        }
    } else if (g_hover_active) {
        int was_pending = g_hover_render_pending;
        g_hover_active = 0;
        g_hover_local_x = -1;
        g_hover_idx = -1;
        g_hover_render_pending = 1;
        g_hover_render_urgent = 1;
        if (!was_pending) {
            wake_loop = 1;
        }
    }
    pthread_mutex_unlock(&g_lock);
    if (wake_loop) {
        CFRunLoopStop(CFRunLoopGetCurrent());
    }
}

static uint32_t hash_win_list(const ca_msg_win_list_rep_t *wl) {
    uint32_t h = 2166136261u;
    h = (h ^ wl->count) * 16777619u;
    h = (h ^ wl->focused_wid) * 16777619u;
    for (uint32_t i = 0; i < wl->count; i++) {
        h = (h ^ wl->wins[i].wid) * 16777619u;
        h = (h ^ wl->wins[i].minimized) * 16777619u;
        for (const char *p = wl->wins[i].title; *p; p++)
            h = (h ^ (unsigned char)*p) * 16777619u;
    }
    return h;
}

static int g_lock_fd = -1;

/* Prevent duplicate Dock instances (e.g., if loginwindow spawns Dock while
 * another Dock instance is already running) from overlapping windows or
 * clobbering /tmp/dock.ready. */
static int dock_acquire_single_instance_lock(void) {
    /* O_CLOEXEC + FD_CLOEXEC ensure apps spawned by Dock never inherit the
     * lock fd and block Dock from respawning after a SkyLightServer restart. */
    int fd = open("/tmp/dock.lock", O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (fd >= 0) {
        (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
            g_lock_fd = fd;
            char buf[32];
            int n = snprintf(buf, sizeof(buf), "%d\n", (int)getpid());
            (void)ftruncate(fd, 0);
            (void)lseek(fd, 0, SEEK_SET);
            if (n > 0)
                (void)write(fd, buf, (size_t)n);
            return 1;
        }
        int err = errno;
        close(fd);
        if (err == EWOULDBLOCK || err == EAGAIN)
            return 0;
    }

    /* Fallback if flock() is unsupported: check sysctl for an already-running Dock */
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) == 0 && sz > 0) {
        sz += sizeof(struct kinfo_proc) * 4;
        struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
        if (procs) {
            if (sysctl(mib, 3, procs, &sz, NULL, 0) == 0) {
                int count = (int)(sz / sizeof(struct kinfo_proc));
                pid_t my_pid = getpid();
                for (int i = 0; i < count; i++) {
                    pid_t p = procs[i].kp_proc.p_pid;
                    if (p <= 1 || p == my_pid || procs[i].kp_proc.p_stat == SZOMB)
                        continue;
                    if (strcmp(procs[i].kp_proc.p_comm, "Dock") == 0) {
                        free(procs);
                        return 0;
                    }
                }
            }
            free(procs);
        }
    }
    return 1;
}

static void dock_relookup_carender(void) {
    mach_port_t fresh = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &fresh) == KERN_SUCCESS &&
        fresh != MACH_PORT_NULL) {
        if (g_carender != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), g_carender);
        g_carender = fresh;
    }
}

static int dock_query_display_geometry(int *out_w, int *out_h, double *out_scale, int timeout_ms) {
    if (g_carender == MACH_PORT_NULL)
        dock_relookup_carender();
    if (g_carender == MACH_PORT_NULL)
        return -1;

    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;

    union {
        ca_msg_desktop_ctrl_req_t req;
        ca_msg_desktop_ctrl_rep_t rep;
        uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
    } u;
    memset(&u, 0, sizeof(u));
    u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    u.req.header.msgh_size = sizeof(u.req);
    u.req.header.msgh_remote_port = g_carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;

    kern_return_t kr =
        mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, (mach_msg_timeout_t)timeout_ms, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);

    if (kr != KERN_SUCCESS) {
        if (kr != MACH_RCV_TIMED_OUT && kr != MACH_SEND_TIMED_OUT)
            dock_relookup_carender();
        return -1;
    }
    if (u.rep.status != 0 || u.rep.disp_width == 0 || u.rep.disp_height == 0)
        return -1;

    int w = (int)u.rep.disp_width;
    int h = (int)u.rep.disp_height;
    double sc = 1.0;
    if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &sc) == kSLSErrorSuccess && sc >= 1.0)
        sc = hm_clamp_scale(sc);
    else
        sc = hm_default_scale_for_pixels(w, h);

    if (out_w)
        *out_w = w;
    if (out_h)
        *out_h = h;
    if (out_scale)
        *out_scale = sc;
    return 0;
}

static int dock_wait_for_display_ready(int max_wait_ms, int poll_ms) {
    uint64_t start_ms = dock_now_ms();
    int attempts = 0;

    while (!g_stop) {
        if ((int)(dock_now_ms() - start_ms) >= max_wait_ms)
            break;

        if (g_carender == MACH_PORT_NULL)
            dock_relookup_carender();
        if (g_carender == MACH_PORT_NULL) {
            usleep((useconds_t)poll_ms * 1000u);
            continue;
        }

        mach_port_t reply = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
            usleep((useconds_t)poll_ms * 1000u);
            continue;
        }

        union {
            ca_msg_desktop_ctrl_req_t req;
            ca_msg_desktop_ctrl_rep_t rep;
            uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
        } u;
        memset(&u, 0, sizeof(u));
        u.req.header.msgh_bits =
            MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        u.req.header.msgh_size = sizeof(u.req);
        u.req.header.msgh_remote_port = g_carender;
        u.req.header.msgh_local_port = reply;
        u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
        u.req.action = CA_DESKTOP_ACT_QUERY;

        attempts++;
        kern_return_t skr = mach_msg(&u.req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                     sizeof(u.req), 0, MACH_PORT_NULL, 500, MACH_PORT_NULL);
        if (skr != KERN_SUCCESS) {
            mach_port_destroy(mach_task_self(), reply);
            if (skr != MACH_SEND_TIMED_OUT)
                dock_relookup_carender();
            usleep((useconds_t)poll_ms * 1000u);
            continue;
        }

        /* Keep this single reply port alive across poll_ms slices while SkyLightServer
         * initializes or renders a slow TCG frame, avoiding queued stale requests and
         * MACH_SEND_INVALID_DEST bounces. Re-lookup only if g_carender becomes a dead name. */
        int got_reply = 0;
        while (!g_stop) {
            uint64_t now = dock_now_ms();
            if ((int)(now - start_ms) >= max_wait_ms)
                break;
            mach_port_type_t ptype = 0;
            if (mach_port_type(mach_task_self(), g_carender, &ptype) != KERN_SUCCESS ||
                (ptype & MACH_PORT_TYPE_DEAD_NAME) != 0) {
                dock_relookup_carender();
                break;
            }

            memset(&u, 0, sizeof(u));
            kern_return_t rkr =
                mach_msg(&u.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(u), reply,
                         (mach_msg_timeout_t)poll_ms, MACH_PORT_NULL);
            if (rkr == MACH_RCV_TIMED_OUT)
                continue;
            if (rkr == KERN_SUCCESS)
                got_reply = 1;
            break;
        }
        mach_port_destroy(mach_task_self(), reply);

        if (got_reply && u.rep.status == 0 && u.rep.disp_width > 0 && u.rep.disp_height > 0) {
            g_disp_w = (int)u.rep.disp_width;
            g_disp_h = (int)u.rep.disp_height;
            double sc = 1.0;
            if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &sc) == kSLSErrorSuccess &&
                sc >= 1.0)
                g_backing_scale = hm_clamp_scale(sc);
            else
                g_backing_scale = hm_default_scale_for_pixels(g_disp_w, g_disp_h);
            uint64_t waited = dock_now_ms() - start_ms;
            if (attempts > 1 || waited >= (uint64_t)poll_ms) {
                fprintf(stderr, "DOCK: display ready %dx%d scale=%.1f (waited %llums)\n", g_disp_w,
                        g_disp_h, g_backing_scale, (unsigned long long)waited);
            }
            return 0;
        }

        if (!got_reply)
            dock_relookup_carender();
        if ((int)(dock_now_ms() - start_ms) < max_wait_ms)
            usleep((useconds_t)poll_ms * 1000u);
    }

    g_backing_scale = hm_default_scale_for_pixels(g_disp_w, g_disp_h);
    fprintf(stderr,
            "DOCK: display geometry wait timed out after %llums; using fallback %dx%d scale=%.1f\n",
            (unsigned long long)(dock_now_ms() - start_ms), g_disp_w, g_disp_h, g_backing_scale);
    return -1;
}

static void dock_handle_display_change_locked(int new_w, int new_h, double new_scale) {
    if (new_w <= 0 || new_h <= 0)
        return;
    new_scale = hm_clamp_scale(new_scale);
    int scale_changed = (fabs(new_scale - g_backing_scale) > 0.01);
    g_disp_w = new_w;
    g_disp_h = new_h;
    g_backing_scale = new_scale;

    if (scale_changed) {
        dock_reload_coretext_fonts();
        g_pill_dark_applied = -1;
        g_tip_dark_applied = -1;
    }

    /* Dismiss any open tooltip, context menu, or stack popover so stale coordinates never linger */
    if (g_tip_visible && g_tip_wid != 0) {
        g_tip_visible = 0;
        SLSOrderWindow(g_cid, g_tip_wid, kCGSOrderOut, 0);
    }
    g_tip_x = g_tip_y = g_tip_w = g_tip_h = -1;
    g_tip_text_applied[0] = '\0';
    g_tip_render_w = g_tip_render_h = -1;
    if (g_ctx_open) {
        g_ctx_open = 0;
        g_ctx_tile_idx = -1;
        g_ctx_hover_row = -1;
        if (g_ctx_wid != 0)
            SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
    }
    if (g_stack_open) {
        g_stack_open = 0;
        g_stack_hover_idx = -1;
        if (g_stack_wid != 0)
            SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderOut, 0);
    }
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    g_press_idx = -1;

    dock_update_metrics_locked();
    dock_render_locked();
    fprintf(stderr, "DOCK: display geometry updated %dx%d scale=%.1f rect=(%d,%d %dx%d)\n",
            g_disp_w, g_disp_h, g_backing_scale, g_dock_x, g_dock_y, g_dock_w, g_dock_h);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = on_sigchld;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
        sigaction(SIGCHLD, &sa, NULL);
    }

    if (!dock_acquire_single_instance_lock()) {
        fprintf(stderr, "DOCK: another instance is already running; exiting (pid=%d)\n",
                (int)getpid());
        return 0;
    }

    g_proc_pidpath_fn = (int (*)(int, void *, uint32_t))dlsym(RTLD_DEFAULT, "proc_pidpath");
    dock_init_coreui_once();

    for (int i = 0; i < 40 && !g_stop; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &g_carender) ==
                KERN_SUCCESS &&
            g_carender != MACH_PORT_NULL)
            break;
        usleep(200000);
    }
    if (g_carender == MACH_PORT_NULL) {
        fprintf(stderr, "DOCK: CARenderServer unavailable; exiting\n");
        return 1;
    }

    /* Register com.apple.dock.server */
    mach_port_t svc = MACH_PORT_NULL;
    if (bootstrap_check_in(bootstrap_port, EDEN_DOCK_SERVICE_NAME, &svc) != KERN_SUCCESS) {
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &svc) == KERN_SUCCESS) {
            mach_port_insert_right(mach_task_self(), svc, svc, MACH_MSG_TYPE_MAKE_SEND);
            kern_return_t kr = bootstrap_register(bootstrap_port, EDEN_DOCK_SERVICE_NAME, svc);
            fprintf(stderr, "DOCK: registered %s kr=%d port=%u\n", EDEN_DOCK_SERVICE_NAME, (int)kr,
                    svc);
        }
    } else {
        fprintf(stderr, "DOCK: checked in %s port=%u\n", EDEN_DOCK_SERVICE_NAME, svc);
    }

    /* Wait for SkyLightServer display geometry & backing scale (P1-LIVE-24 / QA-44).
     * 30s ceiling covers slow amd64 TCG framebuffer bring-up while returning immediately on HVF. */
    int disp_ready = dock_wait_for_display_ready(30000, 150);

    g_cid = SLSMainConnectionID();
    if (g_cid == 0)
        return 1;

    /* If SkyLightServer took longer than 15s (e.g. heavily loaded amd64 TCG),
     * re-query now that SLSMainConnectionID() has connected to the live server.
     * Also refresh backing scale once g_cid is live so explicit HiDPI overrides take effect. */
    if (disp_ready != 0) {
        int pw = 0, ph = 0;
        double psc = 1.0;
        if (dock_query_display_geometry(&pw, &ph, &psc, 2000) == 0) {
            g_disp_w = pw;
            g_disp_h = ph;
            g_backing_scale = psc;
            fprintf(stderr, "DOCK: display ready %dx%d scale=%.1f (post-connect)\n", g_disp_w,
                    g_disp_h, g_backing_scale);
        }
    } else {
        double live_sc = 1.0;
        if (SLSGetDisplayBackingScaleFactor(SLMainDisplayID(), &live_sc) == kSLSErrorSuccess &&
            live_sc >= 1.0) {
            g_backing_scale = hm_clamp_scale(live_sc);
        }
    }

    /* CoreText fonts initialize lazily on first tooltip/context-menu/stack/badge render
     * to keep Dock startup latency minimal on both HVF and TCG. */

    /* Compute initial dynamic Dock geometry from logical display size & backing scale */
    pthread_mutex_lock(&g_lock);
    dock_update_metrics_locked();
    pthread_mutex_unlock(&g_lock);

    /* 1. Frosted Dock Pill Backdrop Window (level 20, tight pill bounds; >=20 excludes from CA_MSG_WIN_LIST) */
    {
        CGRect pr = CGRectMake(0, 0, (CGFloat)g_dock_w, (CGFloat)g_pill_h_px);
        CGSRegionRef prgn = NULL;
        if (SLSNewRegionWithRect(&pr, &prgn) == kSLSErrorSuccess && prgn) {
            if (SLSNewWindow(g_cid, 2, (float)g_dock_x, (float)(g_dock_y + g_pill_y_local), prgn,
                             &g_pill_wid) == kSLSErrorSuccess &&
                g_pill_wid != 0) {
                g_pill_surf = dock_create_surface(g_dock_w, g_pill_h_px);
                if (g_pill_surf) {
                    g_pill_surf_w = g_dock_w;
                    g_pill_surf_h = g_pill_h_px;
                    dock_clear_surface(g_pill_surf);
                    if (dock_sls_set_surface(g_pill_wid, g_pill_surf) == 0) {
                        dock_sls_set_attrs(g_pill_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 20,
                                           0);
                        SLSOrderWindow(g_cid, g_pill_wid, kCGSOrderAbove, 0);
                    }
                }
            }
            SLSReleaseRegion(prgn);
        }
    }

    /* 2. Transparent Icon/Separator Overlay Window (level 21, NO backdrop) */
    {
        CGRect localR = CGRectMake(0, 0, (CGFloat)g_dock_w, (CGFloat)g_dock_h);
        CGSRegionRef rgn = NULL;
        if (SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn)
            return 1;
        if (SLSNewWindow(g_cid, 2, (float)g_dock_x, (float)g_dock_y, rgn, &g_wid) !=
                kSLSErrorSuccess ||
            g_wid == 0) {
            SLSReleaseRegion(rgn);
            return 1;
        }
        SLSReleaseRegion(rgn);
    }

    g_surf = dock_create_surface(g_dock_w, g_dock_h);
    if (!g_surf || dock_sls_set_surface(g_wid, g_surf) != 0)
        return 1;
    g_surf_w = g_dock_w;
    g_surf_h = g_dock_h;
    dock_sls_set_attrs(g_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 21, 0);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderAbove, 0);

    /* 3-5. Tooltip (level 22), Stack Popover (level 23), and Context Menu (level 24)
     * windows are lazily created on first display via dock_ensure_popup_window() to
     * keep Dock startup latency minimal on both HVF and TCG. */

    /* Observe live Harmony theme changes and SkyLightServer restarts via notify */
    (void)notify_register_check("org.edenos.harmony.themeChanged", &g_harmony_notify_tok);
    if (notify_register_check("org.edenos.skylight.serverRestarted",
                              &g_server_restart_notify_tok) == NOTIFY_STATUS_OK) {
        int chk = 0;
        (void)notify_check(g_server_restart_notify_tok, &chk);
    } else {
        g_server_restart_notify_tok = -1;
    }
    (void)dock_sync_harmony_state(&g_dark_mode, &g_harmony_family, &g_harmony_accent,
                                  &g_harmony_blur);
    g_last_sls_dark = g_dark_mode;

    pthread_mutex_lock(&g_lock);
    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    dock_sls_win_list(&wl);
    dock_rebuild_tiles_locked(&wl);
    dock_render_locked();
    pthread_mutex_unlock(&g_lock);

    fprintf(stderr,
            "DOCK: ready pid=%d rect=(%d,%d %dx%d) disp=%dx%d tiles=%d dark=%d scale=%.1f\n",
            (int)getpid(), g_dock_x, g_dock_y, g_dock_w, g_dock_h, g_disp_w, g_disp_h, g_tile_count,
            g_dark_mode, g_backing_scale);

    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterAddObserver(dist, NULL, dock_theme_changed_cb,
                                        CFSTR("AppleInterfaceThemeChangedNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
    }

    pthread_t ipc_th;
    if (svc != MACH_PORT_NULL) {
        pthread_create(&ipc_th, NULL, dock_ipc_thread, &svc);
        pthread_detach(ipc_th);
    }

    IOHIDEventSystemClientRef hid = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (hid != NULL) {
        IOHIDEventSystemClientRegisterEventCallback(hid, dock_hid_cb, NULL, NULL);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, CFRunLoopGetCurrent(),
                                                  kCFRunLoopDefaultMode);
    }

    uint32_t last_wl_hash = hash_win_list(&wl);
    uint64_t last_poll_ms = dock_now_ms();
    uint64_t last_disp_poll_ms = last_poll_ms;
    uint64_t last_harmony_poll_ms = last_poll_ms;
    while (!g_stop) {
        double slice = (g_bounce_active || g_hover_render_pending) ? 0.016 : 0.25;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, slice, false);
        if (g_stop)
            break;
        if (g_server_restart_notify_tok >= 0) {
            int srv_chk = 0;
            if (notify_check(g_server_restart_notify_tok, &srv_chk) == NOTIFY_STATUS_OK &&
                srv_chk) {
                fprintf(stderr, "DOCK: SkyLightServer restarted; exiting for clean reconnect\n");
                g_stop = 1;
                break;
            }
        }

        (void)dock_reap_children();

        uint64_t now_ms = dock_now_ms();

        /* Flush any coalesced hover-magnification render after draining pending pointer moves */
        if (g_hover_render_pending) {
            uint64_t min_interval = g_hover_render_urgent ? 16 : 33;
            if (g_last_hover_render_ms == 0 || (now_ms - g_last_hover_render_ms) >= min_interval) {
                pthread_mutex_lock(&g_lock);
                if (g_hover_render_pending) {
                    g_hover_render_pending = 0;
                    g_hover_render_urgent = 0;
                    dock_compute_layout_locked();
                    uint64_t h = dock_layout_hash_locked();
                    if (h != g_last_rendered_layout_hash) {
                        g_last_hover_render_ms = now_ms;
                        dock_render_locked();
                    }
                }
                pthread_mutex_unlock(&g_lock);
            }
        }

        /* Poll live display geometry & backing scale at ~1 Hz (P0-LIVE-11) */
        if (now_ms - last_disp_poll_ms >= 1000) {
            last_disp_poll_ms = now_ms;
            int live_w = 0, live_h = 0;
            double live_sc = g_backing_scale;
            if (dock_query_display_geometry(&live_w, &live_h, &live_sc, 2000) == 0 &&
                (live_w != g_disp_w || live_h != g_disp_h ||
                 fabs(live_sc - g_backing_scale) > 0.01)) {
                pthread_mutex_lock(&g_lock);
                dock_handle_display_change_locked(live_w, live_h, live_sc);
                pthread_mutex_unlock(&g_lock);
            }
        }

        /* Animate launch bounce at ~30fps */
        if (g_bounce_active) {
            uint64_t elapsed = now_ms - g_bounce_start_ms;
            if (elapsed >= 3500) {
                pthread_mutex_lock(&g_lock);
                g_bounce_active = 0;
                g_bounce_offset_y = 0;
                dock_render_locked();
                pthread_mutex_unlock(&g_lock);
                fprintf(stderr, "DOCK: launch bounce timeout app=%s\n", g_bounce_name);
            } else {
                double phase = fmod(((double)elapsed / 1000.0) * 2.2, 1.0);
                int off = -(int)llround(18.0 * sin(M_PI * phase));
                pthread_mutex_lock(&g_lock);
                g_bounce_offset_y = off;
                dock_render_locked();
                pthread_mutex_unlock(&g_lock);
            }
        }

        /* Poll SkyLight window list, cursor-hover sanity & Harmony notifications every ~220ms */
        if (now_ms - last_poll_ms >= 220) {
            last_poll_ms = now_ms;
            int harmony_notified = 0;
            if (g_harmony_notify_tok >= 0) {
                int chk = 0;
                if (notify_check(g_harmony_notify_tok, &chk) == NOTIFY_STATUS_OK && chk)
                    harmony_notified = 1;
            }
            int cur_dark = g_dark_mode;
            uint32_t cur_fam = g_harmony_family, cur_acc = g_harmony_accent,
                     cur_blur = g_harmony_blur;
            int plist_dark = dock_read_global_plist_dark_mode();
            int theme_changed = harmony_notified;
            if (harmony_notified || (plist_dark >= 0 && plist_dark != g_dark_mode) ||
                (now_ms - last_harmony_poll_ms >= 1000)) {
                last_harmony_poll_ms = now_ms;
                if (dock_sync_harmony_state(&cur_dark, &cur_fam, &cur_acc, &cur_blur))
                    theme_changed = 1;
            }

            /* Guard against stuck magnification or stale tooltip after rapid pointer sweeps */
            int hover_cleared = 0;
            if (g_hover_active && !g_ctx_open && !g_stack_open &&
                (now_ms - g_last_hid_move_ms >= 1500)) {
                int qx = g_cur_x, qy = g_cur_y;
                if (dock_query_cursor(&qx, &qy) == 0) {
                    pthread_mutex_lock(&g_lock);
                    if (!dock_in_band_locked(qx, qy)) {
                        g_hover_active = 0;
                        g_hover_local_x = -1;
                        g_hover_idx = -1;
                        hover_cleared = 1;
                    }
                    pthread_mutex_unlock(&g_lock);
                }
            }

            ca_msg_win_list_rep_t cur;
            memset(&cur, 0, sizeof(cur));
            int wl_ok = (dock_sls_win_list(&cur) == 0);
            uint32_t cur_hash = wl_ok ? hash_win_list(&cur) : last_wl_hash;

            if (theme_changed || hover_cleared || (wl_ok && cur_hash != last_wl_hash)) {
                last_wl_hash = cur_hash;
                pthread_mutex_lock(&g_lock);
                g_dark_mode = cur_dark;
                g_last_sls_dark = cur_dark;
                g_harmony_family = cur_fam;
                g_harmony_accent = cur_acc;
                g_harmony_blur = cur_blur;
                if (wl_ok)
                    dock_rebuild_tiles_locked(&cur);
                dock_render_locked();
                if (g_ctx_open)
                    dock_render_ctx_locked();
                if (g_stack_open)
                    dock_render_stack_locked();
                pthread_mutex_unlock(&g_lock);
            }
        }
    }

    if (hid != NULL)
        CFRelease(hid);
    if (g_tip_wid != 0)
        SLSOrderWindow(g_cid, g_tip_wid, kCGSOrderOut, 0);
    if (g_tip_surf)
        CFRelease(g_tip_surf);
    if (g_ctx_wid != 0)
        SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
    if (g_ctx_surf)
        CFRelease(g_ctx_surf);
    if (g_stack_wid != 0)
        SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderOut, 0);
    if (g_stack_surf)
        CFRelease(g_stack_surf);
    if (g_pill_wid != 0)
        SLSOrderWindow(g_cid, g_pill_wid, kCGSOrderOut, 0);
    if (g_pill_surf)
        CFRelease(g_pill_surf);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderOut, 0);
    if (g_server_restart_notify_tok >= 0)
        (void)notify_cancel(g_server_restart_notify_tok);
    if (g_surf)
        CFRelease(g_surf);
    return 0;
}
