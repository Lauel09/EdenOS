/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/SystemUIServer/SystemUIServer.m -- EdenOS /System/Library/CoreServices/SystemUIServer
 *
 * macOS-grade top menu bar, dropdown menus & status popovers (P7-VF6a):
 *  - Real SkyLight frosted glass (SLSWindowSetBackdropMaterial + SLSSetWindowShadowAndRimParameters)
 *    with transparent premultiplied BGRA surfaces (zero opaque hacks)
 *  - CoreUI vector system symbols (CUICopyTintedSystemSymbolImage at 1x/2x Retina scale)
 *  - Crisp CoreText + CoreGraphics Retina typography with exact baseline centering & shortcut hints
 *  - Live Light / Dark & Harmony theme awareness (SkyLight Harmony prefs + org.edenos.harmony.themeChanged)
 *  - Interactive right-side status items & floating popovers wired to live P7-T7 backends:
 *      * Sound (CoreAudio HAL volume/mute + AudioObjectAddPropertyListener live sync)
 *      * Network / Wi-Fi (getifaddrs + SystemConfiguration DNS + CoreWLAN)
 *      * Appearance Quick-Toggle (Light <-> Dark + NSGlobalDomain + SkyLightServer sync)
 *      * Clock & Date (DDD HH:MM minute-boundary updates + Date/TZ popover)
 *  - Cross-process NSStatusBar / NSStatusItem Mach IPC host (com.apple.systemuiserver)
 *    with optional IOSurfaceID icon blitting and MACH_NOTIFY_DEAD_NAME auto-reaping.
 */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <time.h>
#include <math.h>
#include <signal.h>
#include <spawn.h>
#include <pthread.h>
#include <dlfcn.h>
#include <notify.h>
#import <CoreUI/HarmonyTheme.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/stat.h>
#include <limits.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <mach/mach.h>
#include <mach/notify.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include "SUIScreenshot.h"
#include "SUIEdenEmblem.h"
#include <IOSurface/IOSurface.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <SystemConfiguration/SCNetworkReachability.h>
#include <SystemConfiguration/SCDynamicStore.h>
#include <CoreAudio/CoreAudio.h>
#include "SUIAppState.h"
#include "SUIMenuGrabState.h"
#include "eden_hidd_fnkeys.h"
#include "Popups/SUIHudOSD.h"
#include "Popups/SUIPopoverHost.h"
#include "Popups/SUISoundPopover.h"
#include "Popups/SUIWiFiPopover.h"
#include "Popups/SUIClockPopover.h"
#include "Popups/SUIAppearancePopover.h"
#include "Popups/SUIConfirmPopover.h"
#include "SUISessionControl.h"

extern OSStatus LSOpenCFURLRef(CFURLRef inURL, CFURLRef *outLaunchedURL);
extern void LSRecentItemsAddApplication(CFStringRef path);
extern CFArrayRef LSRecentItemsCopyApplications(void);
extern CFArrayRef LSRecentItemsCopyDocuments(void);
extern void LSRecentItemsClear(void);

#define SUI_ROW_ACTION_NONE 0
#define SUI_ROW_ACTION_RECENT_APP 1
#define SUI_ROW_ACTION_RECENT_DOC 2
#define SUI_ROW_ACTION_CLEAR_RECENT 3

typedef struct sui_menu_row {
    char label[SUI_MENU_NODE_TITLE_MAX];
    char shortcut[32];
    int is_sep;
    int has_submenu;
    int enabled;
    int state;        /* 0=off, 1=checkmark, -1=mixed dash */
    int indentation;  /* indentationLevel */
    uint32_t uid;     /* AppKit item UID (0 for Eden system menu / fallback) */
    int32_t node_idx; /* index into published app_menu_entry->nodes (-1 if synthetic) */
    int action_kind;  /* SUI_ROW_ACTION_* for synthetic recent-items rows */
    char action_path[PATH_MAX];
} sui_menu_row_t;

typedef struct sui_menu_level {
    CGSWindowID wid;
    IOSurfaceRef surf;
    int surf_w;
    int surf_h;
    int x, y, w, h;
    int open;
    int32_t parent_node_idx;
    uint32_t menu_uid;
    uint32_t will_open_uid;
    int32_t will_open_pid;
    int parent_row_idx;
    sui_menu_row_t *rows;
    int row_count;
    int row_cap;
    int hover_row;
    int open_child_row;
    int content_h;
    int scroll_y;
    int scrollable;
} sui_menu_level_t;

typedef struct sui_menubar_title {
    char title[64];
    int x;
    int w;
    int32_t node_idx; /* -1 for Eden system menu / fallback */
    uint32_t menu_uid;
} sui_menubar_title_t;

static eden_back_buffer_t g_back; /* guarded by g_sui.lock */

/* Left menu bar overlay window (transparent over SkyLight frosted glass) */
static CGSWindowID g_leftbar_wid = 0;
static IOSurfaceRef g_leftbar_surf = NULL;
static int g_leftbar_surf_w = 0;
static int g_leftbar_surf_h = 0;
static int g_leftbar_theme_dark = -1;
static uint32_t g_leftbar_theme_family = 0;
static uint32_t g_leftbar_theme_accent = 0;
static int g_leftbar_theme_high_contrast = -1;
static int g_leftbar_theme_h = 0;

/* Multi-level dynamic dropdown & submenu stack */
static sui_menu_level_t g_levels[SUI_MAX_MENU_DEPTH];
static int g_open_depth = 0;
static sui_menubar_title_t g_mb_titles[SUI_MAX_MENUBAR_TITLES];
static int g_mb_title_count = 0;
static int32_t g_mb_active_pid = 0;
static char g_mb_active_app[64] = "Atlas";
static char g_mb_active_menu[256] = "";
static int g_active_menu_idx = -1;
static int g_menu_pressed_idx = -1; /* top-level menu index pressed on mouse-down */
static int g_menu_opened_on_down = 0;
static uint32_t g_menu_switch_count = 0;
static uint32_t g_menu_flicker_order_outs = 0;
static SUIConfirmPopover *g_confirm_popover = NULL;

/* Submenu hover delay & diagonal safe-zone state */
static uint64_t g_sub_timer_gen = 0;
static int g_diag_anchor_x = 0;
static int g_diag_anchor_y = 0;
static int g_diag_active = 0;
static int g_diag_level = -1;

static SUIMenuGrabState g_menu_grab = {
    .activeMenuIdx = -1,
    .hoverScrubbedIdx = -1,
    .recentDismissMenuIdx = -1,
    .recentDismissHoverScrubbedIdx = -1,
};

static int g_cur_x = 0, g_cur_y = 0;
static double g_rel_carry_x = 0.0, g_rel_carry_y = 0.0;
static uint32_t g_prev_btn = 0;
static uint64_t g_btn_senders[4];
static uint32_t g_btn_masks[4];
static int g_btn_sender_count = 0;
static uint32_t g_kbd_mods = 0;

static int sui_popover_anchor_x_locked(uint32_t kind);
static bool sui_hid_usage_to_utf8(uint32_t usage, uint32_t mods, char out[4]);
static void sui_confirm_backend_on_confirm(void *ctx, int action);

/* Forward declarations */
static void sui_render_leftbar_locked(void);
static void sui_close_levels_from_locked(int from_lvl);
static void sui_close_menu_internal_locked(int count_dismiss, int release_grab,
                                           int reset_grab_state);
static void sui_open_or_scrub_menu_locked(int idx, int is_scrub);
static void sui_open_child_level_locked(int parent_lvl, int row_idx);
static void sui_open_submenu_locked(int row_idx);
static void sui_render_level_locked(int lvl);
static int sui_ensure_level_window_locked(int lvl);
static void sui_reap_item_by_id_locked(uint32_t item_id);
static IOSurfaceRef sui_create_surface(int w_px, int h_px);
static int sui_sls_set_surface(uint32_t wid, IOSurfaceRef surf);

/* ---- Dynamic CoreGraphics / CoreText / CoreUI Loader ----
 * Loaded via dlopen/dlsym so SystemUIServer links both via Makefile
 * (-framework CoreGraphics -framework CoreText -framework CoreUI) AND via
 * legacy single-file regression test scripts without extra -framework flags. */

typedef void *sui_cg_cs_t;
typedef void *sui_cg_ctx_t;
typedef void *sui_cg_color_t;
typedef void *sui_cg_image_t;
typedef void *sui_cg_dp_t;
typedef void *sui_ct_font_t;
typedef void *sui_ct_line_t;

typedef struct sui_cg_affine {
    CGFloat a, b, c, d, tx, ty;
} sui_cg_affine_t;

#define SUI_CGBITMAP_BGRA_PREMUL                                                                   \
    (2u | (2u << 12)) /* kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little */

static struct {
    int inited;
    int has_ct;
    int has_cui;
    sui_cg_cs_t rgb_cs;
    /* CoreGraphics */
    sui_cg_cs_t (*CGColorSpaceCreateDeviceRGB)(void);
    sui_cg_ctx_t (*CGBitmapContextCreate)(void *, size_t, size_t, size_t, size_t, sui_cg_cs_t,
                                          uint32_t);
    void (*CGContextRelease)(sui_cg_ctx_t);
    void (*CGContextScaleCTM)(sui_cg_ctx_t, CGFloat, CGFloat);
    void (*CGContextTranslateCTM)(sui_cg_ctx_t, CGFloat, CGFloat);
    void (*CGContextSetTextMatrix)(sui_cg_ctx_t, sui_cg_affine_t);
    void (*CGContextSetTextPosition)(sui_cg_ctx_t, CGFloat, CGFloat);
    void (*CGContextSetAllowsAntialiasing)(sui_cg_ctx_t, bool);
    void (*CGContextSetShouldAntialias)(sui_cg_ctx_t, bool);
    void (*CGContextSetAllowsFontSmoothing)(sui_cg_ctx_t, bool);
    void (*CGContextSetShouldSmoothFonts)(sui_cg_ctx_t, bool);
    sui_cg_color_t (*CGColorCreate)(sui_cg_cs_t, const CGFloat *);
    void (*CGColorRelease)(sui_cg_color_t);
    size_t (*CGImageGetWidth)(sui_cg_image_t);
    size_t (*CGImageGetHeight)(sui_cg_image_t);
    size_t (*CGImageGetBytesPerRow)(sui_cg_image_t);
    sui_cg_dp_t (*CGImageGetDataProvider)(sui_cg_image_t);
    void (*CGImageRelease)(sui_cg_image_t);
    CFDataRef (*CGDataProviderCopyData)(sui_cg_dp_t);
    /* CoreText */
    sui_ct_font_t (*CTFontCreateUIFontForLanguage)(uint32_t, CGFloat, CFStringRef);
    sui_ct_font_t (*CTFontCreateWithName)(CFStringRef, CGFloat, const void *);
    CGFloat (*CTFontGetCapHeight)(sui_ct_font_t);
    CGFloat (*CTFontGetDescent)(sui_ct_font_t);
    sui_ct_line_t (*CTLineCreateWithAttributedString)(CFAttributedStringRef);
    void (*CTLineDraw)(sui_ct_line_t, sui_cg_ctx_t);
    double (*CTLineGetTypographicBounds)(sui_ct_line_t, CGFloat *, CGFloat *, CGFloat *);
    CFStringRef kCTFontAttr;
    CFStringRef kCTFgColorAttr;
    /* CoreUI */
    bool (*CUISystemSymbolExists)(CFStringRef);
    sui_cg_image_t (*CUICopyTintedSystemSymbolImage)(CFStringRef, double, double, double, double,
                                                     double, double);
    bool (*CUIHarmonyThemeGetAccentColor)(CUIHarmonyAccent, CUIHarmonyAppearance, bool, double *,
                                          double *, double *, double *);
    /* Cached UI fonts */
    sui_ct_font_t font_reg_11;
    sui_ct_font_t font_bold_11;
    sui_ct_font_t font_reg_12;
    sui_ct_font_t font_bold_12;
    sui_ct_font_t font_reg_13;
    sui_ct_font_t font_bold_13;
    sui_ct_font_t font_bold_20;
    /* Cached MenuBar fonts matching SLChromeRender.c (Inter-SemiBold / Inter-Medium) */
    sui_ct_font_t font_mb_reg;
    sui_ct_font_t font_mb_bold;
} g_gfx;

static void sui_gfx_reload_fonts_locked(void) {
    if (g_gfx.font_mb_bold && g_gfx.font_mb_bold != g_gfx.font_bold_13)
        CFRelease((CFTypeRef)g_gfx.font_mb_bold);
    if (g_gfx.font_mb_reg && g_gfx.font_mb_reg != g_gfx.font_reg_13)
        CFRelease((CFTypeRef)g_gfx.font_mb_reg);
    g_gfx.font_mb_bold = NULL;
    g_gfx.font_mb_reg = NULL;
    if (g_gfx.font_reg_11) {
        CFRelease((CFTypeRef)g_gfx.font_reg_11);
        g_gfx.font_reg_11 = NULL;
    }
    if (g_gfx.font_bold_11) {
        CFRelease((CFTypeRef)g_gfx.font_bold_11);
        g_gfx.font_bold_11 = NULL;
    }
    if (g_gfx.font_reg_12) {
        CFRelease((CFTypeRef)g_gfx.font_reg_12);
        g_gfx.font_reg_12 = NULL;
    }
    if (g_gfx.font_bold_12) {
        CFRelease((CFTypeRef)g_gfx.font_bold_12);
        g_gfx.font_bold_12 = NULL;
    }
    if (g_gfx.font_reg_13) {
        CFRelease((CFTypeRef)g_gfx.font_reg_13);
        g_gfx.font_reg_13 = NULL;
    }
    if (g_gfx.font_bold_13) {
        CFRelease((CFTypeRef)g_gfx.font_bold_13);
        g_gfx.font_bold_13 = NULL;
    }
    if (g_gfx.font_bold_20) {
        CFRelease((CFTypeRef)g_gfx.font_bold_20);
        g_gfx.font_bold_20 = NULL;
    }
    g_gfx.has_ct = 0;

    if (!(g_gfx.rgb_cs && g_gfx.CGBitmapContextCreate && g_gfx.CGContextRelease &&
          g_gfx.CGColorCreate && g_gfx.CGColorRelease && g_gfx.CTFontCreateUIFontForLanguage &&
          g_gfx.CTLineCreateWithAttributedString && g_gfx.CTLineDraw &&
          g_gfx.CTLineGetTypographicBounds && g_gfx.kCTFontAttr && g_gfx.kCTFgColorAttr))
        return;

    /* 2 = kCTFontUIFontSystem (Regular), 3 = kCTFontUIFontEmphasizedSystem (Bold).
     * Create fonts at physical pixel size (pt * g_sui.scale) so CTLineDraw runs with
     * an identity CTM (matching SLChromeRender.c) and never clips at 2x Retina. */
    double fs = hm_clamp_scale(g_sui.scale);
    g_gfx.font_reg_11 = g_gfx.CTFontCreateUIFontForLanguage(2, HM_FONT_CAPTION_PT * fs, NULL);
    g_gfx.font_bold_11 = g_gfx.CTFontCreateUIFontForLanguage(3, HM_FONT_CAPTION_PT * fs, NULL);
    g_gfx.font_reg_12 = g_gfx.CTFontCreateUIFontForLanguage(2, HM_FONT_MONO_PT * fs, NULL);
    g_gfx.font_bold_12 = g_gfx.CTFontCreateUIFontForLanguage(3, HM_FONT_MONO_PT * fs, NULL);
    g_gfx.font_reg_13 = g_gfx.CTFontCreateUIFontForLanguage(2, HM_FONT_MENUBAR_PT * fs, NULL);
    g_gfx.font_bold_13 = g_gfx.CTFontCreateUIFontForLanguage(3, HM_FONT_MENUBAR_PT * fs, NULL);
    g_gfx.font_bold_20 = g_gfx.CTFontCreateUIFontForLanguage(3, HM_FONT_TITLE2_PT * fs, NULL);
    if (g_gfx.CTFontCreateWithName) {
        g_gfx.font_mb_bold =
            g_gfx.CTFontCreateWithName(CFSTR("Inter-Bold"), HM_FONT_MENUBAR_PT * fs, NULL);
        if (!g_gfx.font_mb_bold)
            g_gfx.font_mb_bold =
                g_gfx.CTFontCreateWithName(CFSTR("Inter-SemiBold"), HM_FONT_MENUBAR_PT * fs, NULL);
        if (!g_gfx.font_mb_bold)
            g_gfx.font_mb_bold =
                g_gfx.CTFontCreateWithName(CFSTR("Helvetica-Bold"), HM_FONT_MENUBAR_PT * fs, NULL);
        g_gfx.font_mb_reg =
            g_gfx.CTFontCreateWithName(CFSTR("Inter-Regular"), HM_FONT_MENUBAR_PT * fs, NULL);
        if (!g_gfx.font_mb_reg)
            g_gfx.font_mb_reg =
                g_gfx.CTFontCreateWithName(CFSTR("Inter-Medium"), HM_FONT_MENUBAR_PT * fs, NULL);
        if (!g_gfx.font_mb_reg)
            g_gfx.font_mb_reg =
                g_gfx.CTFontCreateWithName(CFSTR("Helvetica"), HM_FONT_MENUBAR_PT * fs, NULL);
    }
    if (!g_gfx.font_mb_bold)
        g_gfx.font_mb_bold = g_gfx.font_bold_13;
    if (!g_gfx.font_mb_reg)
        g_gfx.font_mb_reg = g_gfx.font_reg_13;
    if (g_gfx.font_reg_13 && g_gfx.font_bold_13)
        g_gfx.has_ct = 1;
}

static void sui_gfx_init(void) {
    if (g_gfx.inited)
        return;
    g_gfx.inited = 1;

    void *cg = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics",
                      RTLD_LAZY | RTLD_LOCAL);
    if (!cg)
        cg = dlopen("CoreGraphics", RTLD_LAZY | RTLD_LOCAL);
    void *ct =
        dlopen("/System/Library/Frameworks/CoreText.framework/CoreText", RTLD_LAZY | RTLD_LOCAL);
    if (!ct)
        ct = dlopen("CoreText", RTLD_LAZY | RTLD_LOCAL);
    void *cui =
        dlopen("/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI", RTLD_LAZY | RTLD_LOCAL);
    if (!cui)
        cui = dlopen("CoreUI", RTLD_LAZY | RTLD_LOCAL);

    if (cg) {
        g_gfx.CGColorSpaceCreateDeviceRGB = dlsym(cg, "CGColorSpaceCreateDeviceRGB");
        g_gfx.CGBitmapContextCreate = dlsym(cg, "CGBitmapContextCreate");
        g_gfx.CGContextRelease = dlsym(cg, "CGContextRelease");
        g_gfx.CGContextScaleCTM = dlsym(cg, "CGContextScaleCTM");
        g_gfx.CGContextTranslateCTM = dlsym(cg, "CGContextTranslateCTM");
        g_gfx.CGContextSetTextMatrix = dlsym(cg, "CGContextSetTextMatrix");
        g_gfx.CGContextSetTextPosition = dlsym(cg, "CGContextSetTextPosition");
        g_gfx.CGContextSetAllowsAntialiasing = dlsym(cg, "CGContextSetAllowsAntialiasing");
        g_gfx.CGContextSetShouldAntialias = dlsym(cg, "CGContextSetShouldAntialias");
        g_gfx.CGContextSetAllowsFontSmoothing = dlsym(cg, "CGContextSetAllowsFontSmoothing");
        g_gfx.CGContextSetShouldSmoothFonts = dlsym(cg, "CGContextSetShouldSmoothFonts");
        g_gfx.CGColorCreate = dlsym(cg, "CGColorCreate");
        g_gfx.CGColorRelease = dlsym(cg, "CGColorRelease");
        g_gfx.CGImageGetWidth = dlsym(cg, "CGImageGetWidth");
        g_gfx.CGImageGetHeight = dlsym(cg, "CGImageGetHeight");
        g_gfx.CGImageGetBytesPerRow = dlsym(cg, "CGImageGetBytesPerRow");
        g_gfx.CGImageGetDataProvider = dlsym(cg, "CGImageGetDataProvider");
        g_gfx.CGImageRelease = dlsym(cg, "CGImageRelease");
        g_gfx.CGDataProviderCopyData = dlsym(cg, "CGDataProviderCopyData");
        if (g_gfx.CGColorSpaceCreateDeviceRGB)
            g_gfx.rgb_cs = g_gfx.CGColorSpaceCreateDeviceRGB();
    }

    if (ct && g_gfx.rgb_cs) {
        g_gfx.CTFontCreateUIFontForLanguage = dlsym(ct, "CTFontCreateUIFontForLanguage");
        g_gfx.CTFontCreateWithName = dlsym(ct, "CTFontCreateWithName");
        g_gfx.CTFontGetCapHeight = dlsym(ct, "CTFontGetCapHeight");
        g_gfx.CTFontGetDescent = dlsym(ct, "CTFontGetDescent");
        g_gfx.CTLineCreateWithAttributedString = dlsym(ct, "CTLineCreateWithAttributedString");
        g_gfx.CTLineDraw = dlsym(ct, "CTLineDraw");
        g_gfx.CTLineGetTypographicBounds = dlsym(ct, "CTLineGetTypographicBounds");
        CFStringRef *pFontAttr = (CFStringRef *)dlsym(ct, "kCTFontAttributeName");
        CFStringRef *pColorAttr = (CFStringRef *)dlsym(ct, "kCTForegroundColorAttributeName");
        if (pFontAttr)
            g_gfx.kCTFontAttr = *pFontAttr;
        if (pColorAttr)
            g_gfx.kCTFgColorAttr = *pColorAttr;
        sui_gfx_reload_fonts_locked();
    }

    if (cui && g_gfx.CGImageGetWidth && g_gfx.CGImageGetHeight && g_gfx.CGImageGetBytesPerRow &&
        g_gfx.CGImageGetDataProvider && g_gfx.CGDataProviderCopyData && g_gfx.CGImageRelease) {
        g_gfx.CUISystemSymbolExists = dlsym(cui, "CUISystemSymbolExists");
        g_gfx.CUICopyTintedSystemSymbolImage = dlsym(cui, "CUICopyTintedSystemSymbolImage");
        g_gfx.CUIHarmonyThemeGetAccentColor = dlsym(cui, "CUIHarmonyThemeGetAccentColor");
        if (g_gfx.CUISystemSymbolExists && g_gfx.CUICopyTintedSystemSymbolImage)
            g_gfx.has_cui = 1;
    }

    fprintf(stderr, "SYSTEMUISERVER: gfx init has_ct=%d has_cui=%d scale=%.1f\n", g_gfx.has_ct,
            g_gfx.has_cui, g_sui.scale);
}

static sui_ct_font_t sui_pick_font(float pt_size, int bold) {
    sui_ct_font_t f = NULL;
    if (pt_size >= 18.0f && g_gfx.font_bold_20)
        f = g_gfx.font_bold_20;
    else if (pt_size >= 12.5f)
        f = bold ? g_gfx.font_bold_13 : g_gfx.font_reg_13;
    else if (pt_size >= 11.5f)
        f = bold ? g_gfx.font_bold_12 : g_gfx.font_reg_12;
    else
        f = bold ? g_gfx.font_bold_11 : g_gfx.font_reg_11;
    if (!f)
        f = bold ? g_gfx.font_bold_13 : g_gfx.font_reg_13;
    if (!f)
        f = g_gfx.font_reg_13 ? g_gfx.font_reg_13 : g_gfx.font_bold_13;
    return f;
}

/* ---- Premultiplied BGRA Pixel Primitives (matching CARenderServerCore.c) ---- */

static inline void sui_put_px_premul(uint8_t *base, size_t bpr, int W, int H, int x, int y,
                                     uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa) {
    if (x < 0 || y < 0 || x >= W || y >= H || sa == 0)
        return;
    uint32_t *dst = (uint32_t *)(base + (size_t)y * bpr) + x;
    if (sa == 255) {
        *dst = (255u << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | sb;
        return;
    }
    uint32_t d = *dst;
    uint32_t da = (d >> 24) & 0xffu;
    if (da == 0) {
        *dst = ((uint32_t)sa << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | sb;
        return;
    }
    uint32_t inv = 255u - (uint32_t)sa;
    uint32_t or_ = (uint32_t)sr + (((d >> 16) & 0xffu) * inv + 127u) / 255u;
    uint32_t og = (uint32_t)sg + (((d >> 8) & 0xffu) * inv + 127u) / 255u;
    uint32_t ob = (uint32_t)sb + ((d & 0xffu) * inv + 127u) / 255u;
    uint32_t oa = (uint32_t)sa + (da * inv + 127u) / 255u;
    if (or_ > 255u)
        or_ = 255u;
    if (og > 255u)
        og = 255u;
    if (ob > 255u)
        ob = 255u;
    if (oa > 255u)
        oa = 255u;
    *dst = (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static inline void sui_put_px(uint8_t *base, size_t bpr, int W, int H, int x, int y, uint8_t r,
                              uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0)
        return;
    if (a == 255) {
        sui_put_px_premul(base, bpr, W, H, x, y, r, g, b, 255);
    } else {
        uint8_t pr = (uint8_t)(((uint32_t)r * a + 127u) / 255u);
        uint8_t pg = (uint8_t)(((uint32_t)g * a + 127u) / 255u);
        uint8_t pb = (uint8_t)(((uint32_t)b * a + 127u) / 255u);
        sui_put_px_premul(base, bpr, W, H, x, y, pr, pg, pb, a);
    }
}

static void fill_rect_px(uint8_t *base, size_t bpr, int W, int H, int rx, int ry, int rw, int rh,
                         uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    for (int y = ry; y < ry + rh; y++)
        for (int x = rx; x < rx + rw; x++)
            sui_put_px(base, bpr, W, H, x, y, r, g, b, a);
}

static void fill_rect_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int rx, int ry, int rw,
                         int rh, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int s = g_sui.scale_i;
    fill_rect_px(base, bpr, W_px, H_px, rx * s, ry * s, rw * s, rh * s, r, g, b, a);
}

static void fill_vgrad_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int rx, int ry, int rw,
                          int rh, HSUIColor top, HSUIColor bot) {
    int s = g_sui.scale_i;
    int x0 = rx * s, y0 = ry * s, w = rw * s, h = rh * s;
    if (w <= 0 || h <= 0)
        return;
    int denom = (h > 1) ? (h - 1) : 1;
    for (int dy = 0; dy < h; dy++) {
        double t = (double)dy / (double)denom;
        uint8_t r = (uint8_t)(top.r8 + (bot.r8 - top.r8) * t + 0.5);
        uint8_t g = (uint8_t)(top.g8 + (bot.g8 - top.g8) * t + 0.5);
        uint8_t b = (uint8_t)(top.b8 + (bot.b8 - top.b8) * t + 0.5);
        uint8_t a = (uint8_t)(top.a8 + (bot.a8 - top.a8) * t + 0.5);
        for (int dx = 0; dx < w; dx++)
            sui_put_px(base, bpr, W_px, H_px, x0 + dx, y0 + dy, r, g, b, a);
    }
}

static inline bool sui_theme_is_classic_menubar(void) {
    return g_sui.hsui_theme_valid && strcmp(g_sui.hsui_theme.styles.menuBarStyle, "classic") == 0;
}

static inline bool sui_theme_is_classic_menu(void) {
    return g_sui.hsui_theme_valid && strcmp(g_sui.hsui_theme.styles.menuStyle, "classic") == 0;
}

static void fill_rounded_rect_px(uint8_t *base, size_t bpr, int W, int H, int rx, int ry, int rw,
                                 int rh, float rad, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (rw <= 0 || rh <= 0 || a == 0)
        return;
    if (rad < 0.0f)
        rad = 0.0f;
    if (rad * 2.0f > (float)rw)
        rad = (float)rw * 0.5f;
    if (rad * 2.0f > (float)rh)
        rad = (float)rh * 0.5f;
    for (int y = 0; y < rh; y++) {
        for (int x = 0; x < rw; x++) {
            float dx = 0.0f, dy = 0.0f;
            float fx = (float)x + 0.5f;
            float fy = (float)y + 0.5f;
            if (fx < rad)
                dx = rad - fx;
            else if (fx > (float)rw - rad)
                dx = fx - ((float)rw - rad);
            if (fy < rad)
                dy = rad - fy;
            else if (fy > (float)rh - rad)
                dy = fy - ((float)rh - rad);
            if (dx > 0.0f && dy > 0.0f) {
                float d = sqrtf(dx * dx + dy * dy);
                float cov = rad - d + 0.5f;
                if (cov <= 0.0f)
                    continue;
                if (cov > 1.0f)
                    cov = 1.0f;
                uint8_t pa = (uint8_t)((float)a * cov + 0.5f);
                sui_put_px(base, bpr, W, H, rx + x, ry + y, r, g, b, pa);
            } else {
                sui_put_px(base, bpr, W, H, rx + x, ry + y, r, g, b, a);
            }
        }
    }
}

static void fill_rounded_rect_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int rx, int ry,
                                 int rw, int rh, float rad_pt, uint8_t r, uint8_t g, uint8_t b,
                                 uint8_t a) {
    int s = g_sui.scale_i;
    fill_rounded_rect_px(base, bpr, W_px, H_px, rx * s, ry * s, rw * s, rh * s, rad_pt * (float)s,
                         r, g, b, a);
}

/* ---- Clean 5x7 Fallback Font (used ONLY if CoreText fails to load) ---- */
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

static int sui_has_descender(unsigned char ch) {
    return (ch == 'g' || ch == 'j' || ch == 'p' || ch == 'q' || ch == 'y' || ch == ',');
}

static void draw_text_fallback(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                               int box_y_pt, int box_h_pt, const char *s, uint8_t r, uint8_t g,
                               uint8_t b, uint8_t a, int bold) {
    if (!s || a == 0)
        return;
    int sc = g_sui.scale_i;
    int cx = x_pt * sc;
    int y = (box_y_pt + (box_h_pt - 9) / 2) * sc;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char ch = *p;
        if (ch < 32 || ch > 122)
            ch = '?';
        const uint8_t *rows = kFont[ch - 32];
        int dy_off = sui_has_descender(ch) ? (2 * sc) : 0;
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
                if (rows[row] & (1u << (4 - col))) {
                    int px = cx + col * sc;
                    int py = y + row * sc + dy_off;
                    for (int sy = 0; sy < sc; sy++)
                        for (int sx = 0; sx < sc; sx++) {
                            sui_put_px(base, bpr, W_px, H_px, px + sx, py + sy, r, g, b, a);
                            if (bold)
                                sui_put_px(base, bpr, W_px, H_px, px + sx + 1, py + sy, r, g, b,
                                           (uint8_t)((a * 3) / 4));
                        }
                }
            }
        }
        cx += 6 * sc;
    }
}

/* ---- CoreText + CoreGraphics Retina Typography ---- */

static int sui_measure_font_text_pt(const char *s, sui_ct_font_t font) {
    if (!s || !s[0])
        return 0;
    if (!g_gfx.has_ct || !font)
        return (int)strlen(s) * 6;

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
    if (!cfStr) {
        [pool release];
        return (int)strlen(s) * 6;
    }

    const void *keys[1] = {g_gfx.kCTFontAttr};
    const void *vals[1] = {font};
    CFDictionaryRef attrs =
        CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef attrStr =
        attrs ? CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs) : NULL;
    sui_ct_line_t line = attrStr ? g_gfx.CTLineCreateWithAttributedString(attrStr) : NULL;
    double w = 0.0;
    if (line) {
        w = g_gfx.CTLineGetTypographicBounds(line, NULL, NULL, NULL);
        CFRelease(line);
    }
    if (attrStr)
        CFRelease(attrStr);
    if (attrs)
        CFRelease(attrs);
    CFRelease(cfStr);
    [pool release];
    return (int)ceil(hm_px_to_pt(w, g_sui.scale));
}

static int sui_measure_text_pt(const char *s, float pt_size, int bold) {
    if (!s || !s[0])
        return 0;
    if (!g_gfx.has_ct)
        return (int)strlen(s) * 6;
    return sui_measure_font_text_pt(s, sui_pick_font(pt_size, bold));
}

/* Measure top-bar title strings using the exact Inter-SemiBold/Inter-Medium
 * fonts used by SkyLightServer (SLChromeRender.c / CARenderServerCore.c). */
static int sui_measure_menubar_text_pt(const char *s, int bold) {
    if (!s || !s[0])
        return 0;
    if (!g_gfx.has_ct)
        return (int)strlen(s) * 7;
    sui_ct_font_t font = bold ? g_gfx.font_mb_bold : g_gfx.font_mb_reg;
    if (!font)
        font = sui_pick_font((float)HM_FONT_MENUBAR_PT, bold);
    return sui_measure_font_text_pt(s, font);
}

/* Draw UTF-8 string vertically centered in [box_y_pt, box_y_pt + box_h_pt] (top-down points) */
static void sui_draw_text_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt, int box_y_pt,
                             int box_h_pt, const char *s, float pt_size, int bold, uint8_t r,
                             uint8_t g, uint8_t b, uint8_t a) {
    if (!s || !s[0] || a == 0)
        return;
    if (!g_gfx.has_ct) {
        draw_text_fallback(base, bpr, W_px, H_px, x_pt, box_y_pt, box_h_pt, s, r, g, b, a, bold);
        return;
    }

    sui_ct_font_t font = sui_pick_font(pt_size, bold);
    if (!font) {
        draw_text_fallback(base, bpr, W_px, H_px, x_pt, box_y_pt, box_h_pt, s, r, g, b, a, bold);
        return;
    }

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    sui_cg_ctx_t ctx = g_gfx.CGBitmapContextCreate(base, (size_t)W_px, (size_t)H_px, 8, bpr,
                                                   g_gfx.rgb_cs, SUI_CGBITMAP_BGRA_PREMUL);
    if (!ctx) {
        [pool release];
        draw_text_fallback(base, bpr, W_px, H_px, x_pt, box_y_pt, box_h_pt, s, r, g, b, a, bold);
        return;
    }

    int sc = (g_sui.scale_i > 1) ? g_sui.scale_i : 1;
    if (g_gfx.CGContextSetAllowsAntialiasing)
        g_gfx.CGContextSetAllowsAntialiasing(ctx, true);
    if (g_gfx.CGContextSetShouldAntialias)
        g_gfx.CGContextSetShouldAntialias(ctx, true);
    if (g_gfx.CGContextSetAllowsFontSmoothing)
        g_gfx.CGContextSetAllowsFontSmoothing(ctx, true);
    if (g_gfx.CGContextSetShouldSmoothFonts)
        g_gfx.CGContextSetShouldSmoothFonts(ctx, true);

    CGFloat rgba[4] = {(CGFloat)r / 255.0, (CGFloat)g / 255.0, (CGFloat)b / 255.0,
                       (CGFloat)a / 255.0};
    sui_cg_color_t color = g_gfx.CGColorCreate(g_gfx.rgb_cs, rgba);
    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
    if (cfStr && color) {
        const void *keys[2] = {g_gfx.kCTFontAttr, g_gfx.kCTFgColorAttr};
        const void *vals[2] = {font, color};
        CFDictionaryRef attrs =
            CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks,
                               &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef attrStr =
            attrs ? CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs) : NULL;
        sui_ct_line_t line = attrStr ? g_gfx.CTLineCreateWithAttributedString(attrStr) : NULL;
        if (line) {
            CGFloat capH = g_gfx.CTFontGetCapHeight ? g_gfx.CTFontGetCapHeight(font)
                                                    : ((CGFloat)pt_size * (CGFloat)sc * 0.72);
            CGFloat box_bottom_cg = (CGFloat)H_px - (CGFloat)((box_y_pt + box_h_pt) * sc);
            CGFloat baseline_y =
                floor(box_bottom_cg + ((CGFloat)(box_h_pt * sc) - capH) * 0.5 + 0.5);
            if (g_gfx.CGContextTranslateCTM)
                g_gfx.CGContextTranslateCTM(ctx, (CGFloat)(x_pt * sc), baseline_y);
            if (g_gfx.CGContextSetTextMatrix) {
                sui_cg_affine_t id = {1, 0, 0, 1, 0, 0};
                g_gfx.CGContextSetTextMatrix(ctx, id);
            }
            if (g_gfx.CGContextSetTextPosition)
                g_gfx.CGContextSetTextPosition(ctx, 0.0, 0.0);
            g_gfx.CTLineDraw(line, ctx);
            CFRelease(line);
        }
        if (attrStr)
            CFRelease(attrStr);
        if (attrs)
            CFRelease(attrs);
    }
    if (cfStr)
        CFRelease(cfStr);
    if (color)
        g_gfx.CGColorRelease(color);
    g_gfx.CGContextRelease(ctx);
    [pool release];
}

/* Draw crisp geometric modifier glyphs (⌘ U+2318, ⇧ U+21E7) directly so menu
 * shortcuts never trigger CoreText's emoji/cascade font reload per render. */
static void sui_stroke_box_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x, int y, int w,
                              int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (w < 2 || h < 2)
        return;
    fill_rect_pt(base, bpr, W_px, H_px, x, y, w, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x, y + h - 1, w, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x, y + 1, 1, h - 2, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x + w - 1, y + 1, 1, h - 2, r, g, b, a);
}

static void sui_draw_command_glyph_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                                      int box_y_pt, int box_h_pt, uint8_t r, uint8_t g, uint8_t b,
                                      uint8_t a) {
    /* 9x9 pt Bowen knot centered vertically in box */
    int gy = box_y_pt + (box_h_pt - 9) / 2;
    /* Center 5x5 square (x+2..x+6, gy+2..gy+6) */
    sui_stroke_box_pt(base, bpr, W_px, H_px, x_pt + 2, gy + 2, 5, 5, r, g, b, a);
    /* Four 3x3 corner loops overlapping the corners of the center square */
    sui_stroke_box_pt(base, bpr, W_px, H_px, x_pt, gy, 3, 3, r, g, b, a);
    sui_stroke_box_pt(base, bpr, W_px, H_px, x_pt + 6, gy, 3, 3, r, g, b, a);
    sui_stroke_box_pt(base, bpr, W_px, H_px, x_pt, gy + 6, 3, 3, r, g, b, a);
    sui_stroke_box_pt(base, bpr, W_px, H_px, x_pt + 6, gy + 6, 3, 3, r, g, b, a);
}

static void sui_draw_shift_glyph_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                                    int box_y_pt, int box_h_pt, uint8_t r, uint8_t g, uint8_t b,
                                    uint8_t a) {
    /* 9x9 pt hollow upward arrow centered vertically in box */
    int gy = box_y_pt + (box_h_pt - 9) / 2;
    /* Arrowhead chevron */
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 4, gy, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 3, gy + 1, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 5, gy + 1, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 2, gy + 2, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 6, gy + 2, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 1, gy + 3, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 7, gy + 3, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt, gy + 4, 3, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 6, gy + 4, 3, 1, r, g, b, a);
    /* Stem */
    sui_stroke_box_pt(base, bpr, W_px, H_px, x_pt + 2, gy + 4, 5, 5, r, g, b, a);
}

static void sui_draw_control_glyph_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                                      int box_y_pt, int box_h_pt, uint8_t r, uint8_t g, uint8_t b,
                                      uint8_t a) {
    /* 9x6 pt upward caret (⌃ U+2303) centered vertically */
    int gy = box_y_pt + (box_h_pt - 7) / 2;
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 4, gy, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 3, gy + 1, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 5, gy + 1, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 2, gy + 2, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 6, gy + 2, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 1, gy + 3, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 7, gy + 3, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt, gy + 4, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 8, gy + 4, 1, 1, r, g, b, a);
}

static void sui_draw_option_glyph_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                                     int box_y_pt, int box_h_pt, uint8_t r, uint8_t g, uint8_t b,
                                     uint8_t a) {
    /* 9x7 pt Option switch glyph (⌥ U+2325) */
    int gy = box_y_pt + (box_h_pt - 7) / 2;
    fill_rect_pt(base, bpr, W_px, H_px, x_pt, gy, 3, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 5, gy, 4, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 2, gy + 1, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 3, gy + 2, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 3, gy + 3, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 4, gy + 4, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 5, gy + 5, 1, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 5, gy + 6, 4, 1, r, g, b, a);
}

static void sui_draw_checkmark_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                                  int box_y_pt, int box_h_pt, uint8_t r, uint8_t g, uint8_t b,
                                  uint8_t a) {
    /* Crisp 9x8 pt checkmark with left edge at x_pt (10 pt) */
    int gy = box_y_pt + (box_h_pt - 8) / 2;
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 0, gy + 4, 2, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 1, gy + 5, 2, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 2, gy + 6, 2, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 3, gy + 5, 2, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 4, gy + 4, 2, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 5, gy + 3, 2, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 6, gy + 2, 2, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 7, gy + 1, 2, 1, r, g, b, a);
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 8, gy + 0, 1, 1, r, g, b, a);
}

static void sui_draw_mixed_dash_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                                   int box_y_pt, int box_h_pt, uint8_t r, uint8_t g, uint8_t b,
                                   uint8_t a) {
    int gy = box_y_pt + box_h_pt / 2;
    fill_rect_pt(base, bpr, W_px, H_px, x_pt + 1, gy - 1, 7, 2, r, g, b, a);
}

static void sui_draw_scroll_chevron_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int cx_pt,
                                       int box_y_pt, int box_h_pt, int up, uint8_t r, uint8_t g,
                                       uint8_t b, uint8_t a) {
    int gy = box_y_pt + (box_h_pt - 5) / 2;
    for (int i = 0; i < 4; i++) {
        int y = up ? (gy + i) : (gy + 4 - i);
        fill_rect_pt(base, bpr, W_px, H_px, cx_pt - i, y, 2, 1, r, g, b, a);
        fill_rect_pt(base, bpr, W_px, H_px, cx_pt + i - 1, y, 2, 1, r, g, b, a);
    }
}

static int sui_measure_shortcut_pt(const char *s, float pt_size) {
    if (!s || !s[0])
        return 0;
    int w = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0x98) {
            w += 11;
            p += 3;
        } else if (p[0] == 0xE2 && p[1] == 0x87 && p[2] == 0xA7) {
            w += 11;
            p += 3;
        } else if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0x83) {
            w += 11;
            p += 3;
        } else if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0xA5) {
            w += 11;
            p += 3;
        } else {
            w += sui_measure_text_pt((const char *)p, pt_size, 0);
            break;
        }
    }
    return w;
}

static void sui_draw_shortcut_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                                 int box_y_pt, int box_h_pt, const char *s, float pt_size,
                                 uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!s || !s[0] || a == 0)
        return;
    int cx = x_pt;
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0x98) {
            sui_draw_command_glyph_pt(base, bpr, W_px, H_px, cx, box_y_pt, box_h_pt, r, g, b, a);
            cx += 11;
            p += 3;
        } else if (p[0] == 0xE2 && p[1] == 0x87 && p[2] == 0xA7) {
            sui_draw_shift_glyph_pt(base, bpr, W_px, H_px, cx, box_y_pt, box_h_pt, r, g, b, a);
            cx += 11;
            p += 3;
        } else if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0x83) {
            sui_draw_control_glyph_pt(base, bpr, W_px, H_px, cx, box_y_pt, box_h_pt, r, g, b, a);
            cx += 11;
            p += 3;
        } else if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0xA5) {
            sui_draw_option_glyph_pt(base, bpr, W_px, H_px, cx, box_y_pt, box_h_pt, r, g, b, a);
            cx += 11;
            p += 3;
        } else {
            sui_draw_text_pt(base, bpr, W_px, H_px, cx, box_y_pt, box_h_pt, (const char *)p,
                             pt_size, 0, r, g, b, a);
            break;
        }
    }
}

/* ---- CoreUI Vector System Symbol Blitter (Premultiplied RGBA8 -> BGRA8) ---- */

typedef struct sui_sym_cache_entry {
    int used;
    char name[48];
    int pt_x10;
    int scale_i;
    uint8_t r, g, b, a;
    size_t iw, ih, ibpr;
    uint8_t *rgba;
} sui_sym_cache_entry_t;

static sui_sym_cache_entry_t g_sym_cache[64];
static int g_sym_cache_next = 0;

void sui_invalidate_sym_cache_locked(void) {
    for (int i = 0; i < 64; i++) {
        if (g_sym_cache[i].rgba) {
            free(g_sym_cache[i].rgba);
            g_sym_cache[i].rgba = NULL;
        }
        g_sym_cache[i].used = 0;
    }
    g_sym_cache_next = 0;
}

static void sui_blit_rgba_premul(uint8_t *base, size_t bpr, int W_px, int H_px, int cx_pt,
                                 int cy_pt, const uint8_t *src, size_t iw, size_t ih, size_t ibpr) {
    int dx0 = cx_pt * g_sui.scale_i - (int)(iw / 2);
    int dy0 = cy_pt * g_sui.scale_i - (int)(ih / 2);
    for (size_t y = 0; y < ih; y++) {
        const uint8_t *srow = src + y * ibpr;
        int dy = dy0 + (int)y;
        if (dy < 0 || dy >= H_px)
            continue;
        for (size_t x = 0; x < iw; x++) {
            uint8_t sr = srow[x * 4 + 0];
            uint8_t sg = srow[x * 4 + 1];
            uint8_t sb = srow[x * 4 + 2];
            uint8_t sa = srow[x * 4 + 3];
            if (sa > 0) {
                sui_put_px_premul(base, bpr, W_px, H_px, dx0 + (int)x, dy, sr, sg, sb, sa);
            }
        }
    }
}

static int sui_draw_symbol_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int cx_pt, int cy_pt,
                              const char *sym_name, double pt_size, uint8_t r, uint8_t g, uint8_t b,
                              uint8_t a) {
    if (!g_gfx.has_cui || !sym_name || !sym_name[0] || a == 0)
        return 0;

    int pt_x10 = (int)(pt_size * 10.0 + 0.5);
    for (int i = 0; i < 64; i++) {
        sui_sym_cache_entry_t *e = &g_sym_cache[i];
        if (e->used && e->pt_x10 == pt_x10 && e->scale_i == g_sui.scale_i && e->r == r &&
            e->g == g && e->b == b && e->a == a && strcmp(e->name, sym_name) == 0 && e->rgba) {
            sui_blit_rgba_premul(base, bpr, W_px, H_px, cx_pt, cy_pt, e->rgba, e->iw, e->ih,
                                 e->ibpr);
            return 1;
        }
    }

    CFStringRef cfName =
        CFStringCreateWithCString(kCFAllocatorDefault, sym_name, kCFStringEncodingUTF8);
    if (!cfName)
        return 0;
    if (!g_gfx.CUISystemSymbolExists(cfName)) {
        CFRelease(cfName);
        return 0;
    }

    sui_cg_image_t img = g_gfx.CUICopyTintedSystemSymbolImage(cfName, pt_size, g_sui.scale,
                                                              (double)r / 255.0, (double)g / 255.0,
                                                              (double)b / 255.0, (double)a / 255.0);
    CFRelease(cfName);
    if (!img)
        return 0;

    size_t iw = g_gfx.CGImageGetWidth(img);
    size_t ih = g_gfx.CGImageGetHeight(img);
    size_t ibpr = g_gfx.CGImageGetBytesPerRow(img);
    sui_cg_dp_t dp = g_gfx.CGImageGetDataProvider(img);
    CFDataRef data = dp ? g_gfx.CGDataProviderCopyData(dp) : NULL;
    int drawn = 0;

    if (data && iw > 0 && ih > 0 && ibpr >= iw * 4) {
        const uint8_t *src = CFDataGetBytePtr(data);
        size_t slen = (size_t)CFDataGetLength(data);
        size_t need = ih * ibpr;
        if (src && slen >= need) {
            sui_blit_rgba_premul(base, bpr, W_px, H_px, cx_pt, cy_pt, src, iw, ih, ibpr);
            uint8_t *copy = (uint8_t *)malloc(need);
            if (copy) {
                memcpy(copy, src, need);
                sui_sym_cache_entry_t *slot = &g_sym_cache[g_sym_cache_next];
                g_sym_cache_next = (g_sym_cache_next + 1) % 64;
                if (slot->rgba)
                    free(slot->rgba);
                slot->used = 1;
                snprintf(slot->name, sizeof(slot->name), "%s", sym_name);
                slot->pt_x10 = pt_x10;
                slot->scale_i = g_sui.scale_i;
                slot->r = r;
                slot->g = g;
                slot->b = b;
                slot->a = a;
                slot->iw = iw;
                slot->ih = ih;
                slot->ibpr = ibpr;
                slot->rgba = copy;
            }
            drawn = 1;
        }
        CFRelease(data);
    }
    g_gfx.CGImageRelease(img);
    return drawn;
}

/* ---- SkyLight Frosted Glass Material & Shadow Setup (P7-VF1) ---- */

static void sui_get_accent_rgb(uint8_t *out_r, uint8_t *out_g, uint8_t *out_b) {
    double r = 0.059, g = 0.463, b = 0.431, a = 1.0;
    CUIHarmonyAppearance app =
        g_sui.dark_mode ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
    if (g_gfx.CUIHarmonyThemeGetAccentColor)
        (void)g_gfx.CUIHarmonyThemeGetAccentColor((CUIHarmonyAccent)g_sui.harmony_accent, app, true,
                                                  &r, &g, &b, &a);
    if (out_r)
        *out_r = (uint8_t)(r * 255.0 + 0.5);
    if (out_g)
        *out_g = (uint8_t)(g * 255.0 + 0.5);
    if (out_b)
        *out_b = (uint8_t)(b * 255.0 + 0.5);
}

void sui_apply_window_materials_locked(void) {
    if (g_sui.cid == 0)
        return;
    int32_t app = g_sui.dark_mode ? SLBackdropAppearanceDark : SLBackdropAppearanceLight;
    float sf = (float)g_sui.scale_i;
    bool classic_menu = sui_theme_is_classic_menu();
    float rad_pt = g_sui.hsui_theme_valid ? (float)g_sui.hsui_theme.metrics.menuCornerRadius
                                          : (classic_menu ? 5.0f : 9.0f);
    float menu_rad = rad_pt * sf;
    int32_t mat = classic_menu ? SLBackdropMaterialNone : SLBackdropMaterialMenu;
    float blur_r = (!classic_menu && g_sui.harmony_blur) ? (24.0f * sf) : 0.0f;

    for (int i = 0; i < SUI_MAX_MENU_DEPTH; i++) {
        if (g_levels[i].wid != 0) {
            (void)SLSWindowSetBackdropMaterial(g_sui.cid, g_levels[i].wid, mat, app, blur_r,
                                               menu_rad, -1.0f);
            (void)SLSSetWindowShadowAndRimParameters(g_sui.cid, g_levels[i].wid, 16.0, 0.38, 0, 6,
                                                     0);
        }
    }
}

/* Resize menu/submenu/leftbar window bounds + IOSurface tightly to exact dimensions. */
static int sui_ensure_menu_surface_locked(CGSWindowID wid, IOSurfaceRef *io_surf, int *io_surf_w,
                                          int *io_surf_h, int x, int y, int w, int h) {
    if (wid == 0 || !io_surf || !io_surf_w || !io_surf_h || w <= 0 || h <= 0)
        return -1;
    int w_px = (int)hm_pt_to_px((double)w, g_sui.scale);
    int h_px = (int)hm_pt_to_px((double)h, g_sui.scale);
    int x_px = (int)hm_pt_to_px((double)x, g_sui.scale);
    int y_px = (int)hm_pt_to_px((double)y, g_sui.scale);
    CGRect mr = CGRectMake(0, 0, (CGFloat)w_px, (CGFloat)h_px);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&mr, &rgn) == kSLSErrorSuccess && rgn) {
        (void)SLSSetWindowShape(g_sui.cid, wid, (float)x_px, (float)y_px, rgn);
        SLSReleaseRegion(rgn);
    }
    if (!*io_surf || *io_surf_w != w || *io_surf_h != h) {
        IOSurfaceRef ns = sui_create_surface(w_px, h_px);
        if (ns && sui_sls_set_surface(wid, ns) == 0) {
            if (*io_surf)
                CFRelease(*io_surf);
            *io_surf = ns;
            *io_surf_w = w;
            *io_surf_h = h;
        } else if (ns) {
            CFRelease(ns);
            return -1;
        } else {
            return -1;
        }
    }
    return (*io_surf != NULL && *io_surf_w == w && *io_surf_h == h) ? 0 : -1;
}

/* ---- SkyLightServer IPC helpers ---- */

static IOSurfaceRef sui_create_surface(int w_px, int h_px) {
    int bpe = 4, bpr = w_px * bpe, pf = (int)0x42475241;
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nW = CFNumberCreate(NULL, kCFNumberIntType, &w_px);
    CFNumberRef nH = CFNumberCreate(NULL, kCFNumberIntType, &h_px);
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

static int sui_sls_set_surface(uint32_t wid, IOSurfaceRef surf) {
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
    req.header.msgh_remote_port = g_sui.carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_SURFACE;
    req.body.msgh_descriptor_count = 1;
    req.surface_port.name = sport;
    req.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.wid = wid;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     1000, MACH_PORT_NULL) == KERN_SUCCESS)
            rc = rbuf.rep.status;
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), sport);
    return rc;
}

static void sui_sls_set_attrs(uint32_t wid, uint32_t mask, int32_t level, uint32_t opaque) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_set_attrs_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_sui.carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_ATTRS;
    req.wid = wid;
    req.mask = mask;
    req.level = level;
    req.opaque = opaque;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                       1000, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

static void sui_sls_flush(uint32_t wid, int w, int h) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_flush_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_sui.carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_FLUSH;
    req.wid = wid;
    req.dirty_w = w * g_sui.scale_i;
    req.dirty_h = h * g_sui.scale_i;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                       1000, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

/* ---- Rendering: Dynamic Status Strip (HarmonyShellUI) ---- */

static int sui_collect_sorted_visible_items_locked(int out_indices[SUI_MAX_CLIENT_ITEMS]) {
    int cnt = 0;
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_sui.items[i].used && g_sui.items[i].visible)
            out_indices[cnt++] = i;
    }
    /* Deterministic insertion sort by ascending item_id (immune to slot reuse) */
    for (int i = 1; i < cnt; i++) {
        int key = out_indices[i];
        int j = i - 1;
        while (j >= 0 && g_sui.items[out_indices[j]].item_id > g_sui.items[key].item_id) {
            out_indices[j + 1] = out_indices[j];
            j--;
        }
        out_indices[j + 1] = key;
    }
    return cnt;
}

static void
sui_build_strip_snapshot_locked(SUIStatusStripSnapshot *out_snap,
                                SUIStatusStripClientItem out_clients[SUI_MAX_CLIENT_ITEMS],
                                bool clean_for_lock) {
    memset(out_snap, 0, sizeof(*out_snap));
    memset(out_clients, 0, sizeof(SUIStatusStripClientItem) * SUI_MAX_CLIENT_ITEMS);

    int order[SUI_MAX_CLIENT_ITEMS];
    int visible_count = sui_collect_sorted_visible_items_locked(order);
    for (int k = 0; k < visible_count; k++) {
        const sui_client_item_t *src = &g_sui.items[order[k]];
        SUIStatusStripClientItem *dst = &out_clients[k];
        dst->itemId = src->item_id;
        strncpy(dst->title, src->title, sizeof(dst->title) - 1);
        dst->title[sizeof(dst->title) - 1] = '\0';
        dst->length = src->length;
        dst->visible = true;
        dst->iconSurfaceId = src->icon_surface_id;
        dst->iconSurface = src->icon_surface;
    }

    out_snap->clockText = g_sui.clock_str;
    out_snap->darkMode = (g_sui.dark_mode != 0);
    out_snap->wifiUp = (g_sui.wifi_up != 0);
    out_snap->netUp = (g_sui.net_up != 0);
    out_snap->audioMuted = (g_sui.audio_muted != 0);
    out_snap->audioVolume = g_sui.audio_vol;
    out_snap->activePopover = clean_for_lock ? SUI_POPOVER_NONE : g_sui.active_popover;
    out_snap->hoverBuiltin = clean_for_lock ? 0u : (uint32_t)g_sui.hover_builtin;
    out_snap->hoverItemId = clean_for_lock ? 0u : (uint32_t)g_sui.hover_item_id;
    out_snap->clientItems = out_clients;
    out_snap->clientItemCount = (size_t)visible_count;
    out_snap->wallpaperTopDark = g_sui.wallpaper_top_dark;
}

static void sui_sync_strip_layout_locked(const SUIStatusStripLayout *layout) {
    if (!layout)
        return;
    g_sui.strip_x = (int)llround(layout->originXPt);
    g_sui.strip_w = (int)llround(layout->widthPt);
    g_sui.clock_x = (int)llround(layout->clockRect.x);
    g_sui.clock_w = (int)llround(layout->clockRect.width);
    g_sui.theme_x = (int)llround(layout->appearanceRect.x);
    g_sui.theme_w = (int)llround(layout->appearanceRect.width);
    g_sui.wifi_x = (int)llround(layout->wifiRect.x);
    g_sui.wifi_w = (int)llround(layout->wifiRect.width);
    g_sui.vol_x = (int)llround(layout->soundRect.x);
    g_sui.vol_w = (int)llround(layout->soundRect.width);

    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        g_sui.items[i].local_x = 0;
        g_sui.items[i].local_w = 0;
    }
    for (size_t k = 0; k < layout->visibleClientCount; k++) {
        uint32_t cid = layout->clientIds[k];
        for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
            if (g_sui.items[i].used && g_sui.items[i].item_id == cid) {
                g_sui.items[i].local_x = (int)llround(layout->clientRects[k].x);
                g_sui.items[i].local_w = (int)llround(layout->clientRects[k].width);
                break;
            }
        }
    }
}

void sui_write_ready_locked(void) {
    FILE *f = fopen("/tmp/systemuiserver.ready", "w");
    if (!f)
        return;
    uint32_t open_surf = ((g_active_menu_idx >= 0) ? 1u : 0u) +
                         ((g_sui.active_popover != SUI_POPOVER_NONE) ? 1u : 0u);
    int active_sub_row = (g_open_depth > 1) ? g_levels[0].open_child_row : -1;
    fprintf(f,
            "ready=1 pid=%d x=%d y=0 w=%d h=%d disp_w=%d disp_h=%d dark=%d locked=%d scale=%.1f "
            "popover=%u menu=%d submenu=%d open_surfaces=%u hover_builtin=%d hover_item=%d "
            "clock=\"%s\" net=%d wifi=%d ipv4=\"%s\" vol=%.2f muted=%d\n",
            (int)getpid(), g_sui.strip_x, g_sui.strip_w, SUI_STRIP_H, g_sui.disp_w, g_sui.disp_h,
            g_sui.dark_mode, g_sui.locked ? 1 : 0, g_sui.scale, g_sui.active_popover,
            g_active_menu_idx, active_sub_row, open_surf, g_sui.hover_builtin, g_sui.hover_item_id,
            g_sui.clock_str, g_sui.net_up, g_sui.wifi_up, g_sui.ipv4_str, g_sui.audio_vol,
            g_sui.audio_muted);
    for (int i = 0; i < g_mb_title_count; i++) {
        fprintf(f, "menubar[%d]=%s cx=%d cy=%d x=%d w=%d\n", i, g_mb_titles[i].title,
                g_mb_titles[i].x + g_mb_titles[i].w / 2, SUI_STRIP_H / 2, g_mb_titles[i].x,
                g_mb_titles[i].w);
    }
    fprintf(f, "builtin sound_cx=%d net_cx=%d theme_cx=%d clock_cx=%d cy=%d\n",
            g_sui.strip_x + g_sui.vol_x + g_sui.vol_w / 2,
            g_sui.strip_x + g_sui.wifi_x + g_sui.wifi_w / 2,
            g_sui.strip_x + g_sui.theme_x + g_sui.theme_w / 2,
            g_sui.strip_x + g_sui.clock_x + g_sui.clock_w / 2, SUI_STRIP_H / 2);
    int order[SUI_MAX_CLIENT_ITEMS];
    int n = sui_collect_sorted_visible_items_locked(order);
    for (int k = 0; k < n; k++) {
        sui_client_item_t *it = &g_sui.items[order[k]];
        if (it->local_w <= 0)
            continue;
        fprintf(f, "item[%u]=%s cx=%d cy=%d x=%d w=%d sid=%u\n", it->item_id, it->title,
                g_sui.strip_x + it->local_x + it->local_w / 2, SUI_STRIP_H / 2,
                g_sui.strip_x + it->local_x, it->local_w, it->icon_surface_id);
    }
    fclose(f);
}

void sui_render_locked(void) {
    SUIStatusStripSnapshot snap;
    SUIStatusStripClientItem clients[SUI_MAX_CLIENT_ITEMS];
    sui_build_strip_snapshot_locked(&snap, clients, g_sui.locked);

    SUIStatusStripLayout layout;
    memset(&layout, 0, sizeof(layout));
    if (g_sui.status_strip != NULL) {
        (void)SUIStatusStripRender(g_sui.status_strip, &snap);
        layout = SUIStatusStripGetLayout(g_sui.status_strip);
    } else if (g_sui.hsui_theme_valid) {
        (void)SUIStatusStripComputeLayout(&g_sui.hsui_theme, (double)g_sui.disp_w,
                                          (double)SUI_STRIP_H, g_sui.scale, &snap, &layout);
    }
    if (layout.widthPt > 0.0)
        sui_sync_strip_layout_locked(&layout);
    int cur_hc = (g_sui.hsui_theme_valid && g_sui.hsui_theme.highContrast) ? 1 : 0;
    if (g_sui.dark_mode != g_leftbar_theme_dark || g_sui.harmony_family != g_leftbar_theme_family ||
        g_sui.harmony_accent != g_leftbar_theme_accent ||
        cur_hc != g_leftbar_theme_high_contrast || g_leftbar_theme_h != SUI_STRIP_H)
        sui_render_leftbar_locked();
    sui_write_ready_locked();
}

/* ---- Top-Level Menu Bar Model, Dropdown & Submenu State Machine ---- */

static int sui_query_wm_active_menu(int32_t *out_pid, char *out_app, size_t app_sz, char *out_menu,
                                    size_t menu_sz) {
    if (g_sui.carender == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    union {
        ca_msg_wm_query_req_t req;
        ca_msg_wm_query_rep_t rep;
        uint8_t pad[sizeof(ca_msg_wm_query_rep_t) + 64];
    } u;
    memset(&u, 0, sizeof(u));
    u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    u.req.header.msgh_size = sizeof(u.req);
    u.req.header.msgh_remote_port = g_sui.carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_WM_QUERY;
    u.req.wid = 0;
    int rc = -1;
    if (mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, 200, MACH_PORT_NULL) == KERN_SUCCESS &&
        u.rep.status == 0) {
        if (out_pid)
            *out_pid = u.rep.active_pid;
        if (out_app && app_sz > 0) {
            const char *a = u.rep.active_app[0] ? u.rep.active_app : "Atlas";
            strncpy(out_app, a, app_sz - 1);
            out_app[app_sz - 1] = '\0';
        }
        if (out_menu && menu_sz > 0) {
            const char *m = u.rep.active_menu[0] ? u.rep.active_menu : "";
            strncpy(out_menu, m, menu_sz - 1);
            out_menu[menu_sz - 1] = '\0';
        }
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static void sui_draw_menubar_text_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int x_pt,
                                     int box_y_pt, int box_h_pt, const char *s, int bold, uint8_t r,
                                     uint8_t g, uint8_t b, uint8_t a) {
    if (!s || !s[0] || a == 0)
        return;
    if (!g_gfx.has_ct) {
        draw_text_fallback(base, bpr, W_px, H_px, x_pt, box_y_pt, box_h_pt, s, r, g, b, a, bold);
        return;
    }
    sui_ct_font_t font = bold ? g_gfx.font_mb_bold : g_gfx.font_mb_reg;
    if (!font)
        font = sui_pick_font((float)HM_FONT_MENUBAR_PT, bold);
    if (!font) {
        draw_text_fallback(base, bpr, W_px, H_px, x_pt, box_y_pt, box_h_pt, s, r, g, b, a, bold);
        return;
    }

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    sui_cg_ctx_t ctx = g_gfx.CGBitmapContextCreate(base, (size_t)W_px, (size_t)H_px, 8, bpr,
                                                   g_gfx.rgb_cs, SUI_CGBITMAP_BGRA_PREMUL);
    if (!ctx) {
        [pool release];
        draw_text_fallback(base, bpr, W_px, H_px, x_pt, box_y_pt, box_h_pt, s, r, g, b, a, bold);
        return;
    }
    int sc = (g_sui.scale_i > 1) ? g_sui.scale_i : 1;
    if (g_gfx.CGContextSetAllowsAntialiasing)
        g_gfx.CGContextSetAllowsAntialiasing(ctx, true);
    if (g_gfx.CGContextSetShouldAntialias)
        g_gfx.CGContextSetShouldAntialias(ctx, true);
    if (g_gfx.CGContextSetAllowsFontSmoothing)
        g_gfx.CGContextSetAllowsFontSmoothing(ctx, true);
    if (g_gfx.CGContextSetShouldSmoothFonts)
        g_gfx.CGContextSetShouldSmoothFonts(ctx, true);

    CGFloat rgba[4] = {(CGFloat)r / 255.0, (CGFloat)g / 255.0, (CGFloat)b / 255.0,
                       (CGFloat)a / 255.0};
    sui_cg_color_t color = g_gfx.CGColorCreate(g_gfx.rgb_cs, rgba);
    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
    if (cfStr && color) {
        const void *keys[2] = {g_gfx.kCTFontAttr, g_gfx.kCTFgColorAttr};
        const void *vals[2] = {font, color};
        CFDictionaryRef attrs =
            CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks,
                               &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef attrStr =
            attrs ? CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs) : NULL;
        sui_ct_line_t line = attrStr ? g_gfx.CTLineCreateWithAttributedString(attrStr) : NULL;
        if (line) {
            CGFloat capH = g_gfx.CTFontGetCapHeight
                               ? g_gfx.CTFontGetCapHeight(font)
                               : ((CGFloat)HM_FONT_MENUBAR_PT * (CGFloat)sc * 0.72);
            CGFloat box_bottom_cg = (CGFloat)H_px - (CGFloat)((box_y_pt + box_h_pt) * sc);
            CGFloat baseline_y =
                floor(box_bottom_cg + ((CGFloat)(box_h_pt * sc) - capH) * 0.5 + 0.5);
            if (g_gfx.CGContextTranslateCTM)
                g_gfx.CGContextTranslateCTM(ctx, (CGFloat)(x_pt * sc), baseline_y);
            if (g_gfx.CGContextSetTextMatrix) {
                sui_cg_affine_t id = {1, 0, 0, 1, 0, 0};
                g_gfx.CGContextSetTextMatrix(ctx, id);
            }
            if (g_gfx.CGContextSetTextPosition)
                g_gfx.CGContextSetTextPosition(ctx, 0.0, 0.0);
            g_gfx.CTLineDraw(line, ctx);
            CFRelease(line);
        }
        if (attrStr)
            CFRelease(attrStr);
        if (attrs)
            CFRelease(attrs);
    }
    if (cfStr)
        CFRelease(cfStr);
    if (color)
        g_gfx.CGColorRelease(color);
    g_gfx.CGContextRelease(ctx);
    [pool release];
}

/* Draw solid EdenOS fig-leaf emblem centered inside [x..x+w, 0..SUI_STRIP_H].
 * Uses pre-rasterized 16x16 (@1x) and 32x32 (@2x) anti-aliased alpha masks,
 * tinted dynamically to the menu bar foreground color (white in dark mode,
 * black in light mode). */
static void sui_draw_eden_emblem_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int cx_pt,
                                    int cy_pt, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int sc = (g_sui.scale_i >= 2) ? 2 : 1;
    const uint8_t *mask = (sc >= 2) ? kSUIEdenEmblem2x : kSUIEdenEmblem1x;
    int dim = (sc >= 2) ? SUI_EDEN_EMBLEM_2X_DIM : SUI_EDEN_EMBLEM_1X_DIM;
    int ox = cx_pt * g_sui.scale_i - dim / 2;
    int oy = cy_pt * g_sui.scale_i - dim / 2;
    for (int y = 0; y < dim; y++) {
        for (int x = 0; x < dim; x++) {
            uint8_t ma = mask[y * dim + x];
            if (ma == 0)
                continue;
            uint8_t ea = (uint8_t)(((unsigned)a * (unsigned)ma + 127u) / 255u);
            if (ea == 0)
                continue;
            sui_put_px(base, bpr, W_px, H_px, ox + x, oy + y, r, g, b, ea);
        }
    }
}

static void sui_render_leftbar_locked(void) {
    if (g_leftbar_wid == 0 || g_sui.locked)
        return;
    int W = (g_sui.strip_x > 0 && g_sui.strip_x <= g_sui.disp_w) ? g_sui.strip_x : g_sui.disp_w;
    int H = SUI_STRIP_H;
    if (W <= 0 || H <= 0)
        return;
    if (sui_ensure_menu_surface_locked(g_leftbar_wid, &g_leftbar_surf, &g_leftbar_surf_w,
                                       &g_leftbar_surf_h, 0, 0, W, H) != 0)
        return;
    if (IOSurfaceLock(g_leftbar_surf, 0, NULL) != KERN_SUCCESS)
        return;
    uint8_t *surf_base = (uint8_t *)IOSurfaceGetBaseAddress(g_leftbar_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_leftbar_surf);
    int W_px = (int)IOSurfaceGetWidth(g_leftbar_surf);
    int H_px = (int)IOSurfaceGetHeight(g_leftbar_surf);
    if (!surf_base || bpr == 0 || W_px <= 0 || H_px <= 0) {
        IOSurfaceUnlock(g_leftbar_surf, 0, NULL);
        return;
    }
    uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)H_px);
    if (!base) {
        IOSurfaceUnlock(g_leftbar_surf, 0, NULL);
        return;
    }

    memset(base, 0, bpr * (size_t)H_px);
    bool classic_bar = sui_theme_is_classic_menubar();
    /* Tahoe / Golden Gate Modern translucent top bar always uses white ink
     * regardless of Light vs Dark appearance; Classic and High-Contrast opaque
     * bars use their appearance's labelColor for WCAG AA contrast. */
    bool adapt_ink = (g_sui.hsui_theme_valid && !classic_bar && !g_sui.hsui_theme.highContrast &&
                      !g_sui.hsui_theme.dark);
    CUIHarmonyAppearance ink_app = CUIHarmonyAppearanceDark;
    uint8_t fg_r =
        g_sui.hsui_theme_valid ? g_sui.hsui_theme.palette.label.r8 : 255;
    uint8_t fg_g =
        g_sui.hsui_theme_valid ? g_sui.hsui_theme.palette.label.g8 : 255;
    uint8_t fg_b =
        g_sui.hsui_theme_valid ? g_sui.hsui_theme.palette.label.b8 : 255;
    if (adapt_ink) {
        double r = 0.0, g = 0.0, b = 0.0, a = 1.0;
        if (CUIHarmonyThemeCopyColorForId(g_sui.hsui_theme.themeId, ink_app,
                                          g_sui.hsui_theme.accent, "labelColor", &r, &g, &b, &a)) {
            fg_r = (uint8_t)llround(r * 255.0);
            fg_g = (uint8_t)llround(g * 255.0);
            fg_b = (uint8_t)llround(b * 255.0);
        } else {
            fg_r = 255;
            fg_g = 255;
            fg_b = 255;
        }
    }
    uint8_t acc_r = 15, acc_g = 118, acc_b = 110;
    sui_get_accent_rgb(&acc_r, &acc_g, &acc_b);

    if (g_active_menu_idx >= 0 && g_active_menu_idx < g_mb_title_count) {
        const sui_menubar_title_t *t = &g_mb_titles[g_active_menu_idx];
        if (t->w > 0) {
            if (classic_bar) {
                /* Classic Mavericks active menu highlight: full height, square corners, 3-part
                 * gradient with theme-driven top/bottom bevel borders. */
                fill_vgrad_pt(base, bpr, W_px, H_px, t->x, 0, t->w, H,
                              g_sui.hsui_theme.palette.menuBarSelectionTop,
                              g_sui.hsui_theme.palette.menuBarSelectionBottom);
                HSUIColor btop = g_sui.hsui_theme.palette.menuBarSelectionBorderTop;
                HSUIColor bbot = g_sui.hsui_theme.palette.menuBarSelectionBorderBottom;
                if (btop.a8 > 0)
                    fill_rect_px(base, bpr, W_px, H_px, t->x * g_sui.scale_i, 0,
                                 t->w * g_sui.scale_i, 1, btop.r8, btop.g8, btop.b8, btop.a8);
                if (bbot.a8 > 0)
                    fill_rect_px(base, bpr, W_px, H_px, t->x * g_sui.scale_i, H_px - 1,
                                 t->w * g_sui.scale_i, 1, bbot.r8, bbot.g8, bbot.b8, bbot.a8);
            } else {
                uint8_t sel_r = acc_r, sel_g = acc_g, sel_b = acc_b, sel_a = 225;
                double inset = 3.0;
                double radius = 12.0;
                if (g_sui.hsui_theme_valid) {
                    HSUIColor sel = g_sui.hsui_theme.palette.menuBarSelectionTop;
                    if (adapt_ink) {
                        double r = 0.0, g = 0.0, b = 0.0, a = 1.0;
                        if (CUIHarmonyThemeCopyColorForId(
                                g_sui.hsui_theme.themeId, ink_app, g_sui.hsui_theme.accent,
                                "menuBarSelectionTopColor", &r, &g, &b, &a)) {
                            sel = HSUIColorFromRGBA8(
                                (uint8_t)llround(r * 255.0), (uint8_t)llround(g * 255.0),
                                (uint8_t)llround(b * 255.0), (uint8_t)llround(a * 255.0));
                        }
                    }
                    sel_r = sel.r8;
                    sel_g = sel.g8;
                    sel_b = sel.b8;
                    sel_a = sel.a8;
                    inset = g_sui.hsui_theme.metrics.menuBarSelectionInsetY;
                    radius = g_sui.hsui_theme.metrics.menuBarSelectionRadius;
                }
                if (inset < 0.0)
                    inset = 0.0;
                if (radius < 0.0)
                    radius = 0.0;
                int inset_i = (int)llround(inset);
                fill_rounded_rect_pt(base, bpr, W_px, H_px, t->x, inset_i, t->w, H - 2 * inset_i,
                                     (float)radius, sel_r, sel_g, sel_b, sel_a);
            }
        }
    }

    HSUIColor sel_ink = g_sui.hsui_theme_valid ? g_sui.hsui_theme.palette.menuBarSelectionText
                                               : HSUIColorFromRGBA8(255, 255, 255, 255);
    if (adapt_ink) {
        double r = 0.0, g = 0.0, b = 0.0, a = 1.0;
        if (CUIHarmonyThemeCopyColorForId(g_sui.hsui_theme.themeId, ink_app,
                                          g_sui.hsui_theme.accent, "menuBarSelectionTextColor", &r,
                                          &g, &b, &a)) {
            sel_ink = HSUIColorFromRGBA8((uint8_t)llround(r * 255.0), (uint8_t)llround(g * 255.0),
                                         (uint8_t)llround(b * 255.0), (uint8_t)llround(a * 255.0));
        }
    }
    HSUIColor emb_ink = g_sui.hsui_theme_valid ? g_sui.hsui_theme.palette.menuBarTextEmboss
                                               : HSUIColorFromRGBA8(0, 0, 0, 0);

    for (int i = 0; i < g_mb_title_count; i++) {
        const sui_menubar_title_t *t = &g_mb_titles[i];
        if (t->w <= 0)
            continue;
        int active = (i == g_active_menu_idx);
        uint8_t tr = active ? sel_ink.r8 : fg_r;
        uint8_t tg = active ? sel_ink.g8 : fg_g;
        uint8_t tb = active ? sel_ink.b8 : fg_b;
        bool emboss = !active && emb_ink.a8 > 0;
        if (i == 0) {
            if (emboss)
                sui_draw_eden_emblem_pt(base, bpr, W_px, H_px, t->x + t->w / 2, H / 2 + 1,
                                        emb_ink.r8, emb_ink.g8, emb_ink.b8, emb_ink.a8);
            sui_draw_eden_emblem_pt(base, bpr, W_px, H_px, t->x + t->w / 2, H / 2, tr, tg, tb, 255);
        } else {
            int bold = (i == 1);
            int tw = sui_measure_menubar_text_pt(t->title, bold);
            int tx = t->x + (t->w - tw) / 2;
            if (tx < t->x + 2)
                tx = t->x + 2;
            if (emboss)
                sui_draw_menubar_text_pt(base, bpr, W_px, H_px, tx, 1, H, t->title, bold,
                                         emb_ink.r8, emb_ink.g8, emb_ink.b8, emb_ink.a8);
            sui_draw_menubar_text_pt(base, bpr, W_px, H_px, tx, 0, H, t->title, bold, tr, tg, tb,
                                     255);
        }
    }

    eden_back_buffer_end(&g_back, surf_base, bpr * (size_t)H_px);
    IOSurfaceUnlock(g_leftbar_surf, 0, NULL);
    sui_sls_flush(g_leftbar_wid, W, H);
    g_leftbar_theme_dark = g_sui.dark_mode;
    g_leftbar_theme_family = g_sui.harmony_family;
    g_leftbar_theme_accent = g_sui.harmony_accent;
    g_leftbar_theme_high_contrast =
        (g_sui.hsui_theme_valid && g_sui.hsui_theme.highContrast) ? 1 : 0;
    g_leftbar_theme_h = H;
}

void sui_sync_menubar_titles_locked(void) {
    int32_t pid_buf = g_mb_active_pid;
    char app_buf[64] = "Atlas";
    char menu_buf[256] = "";
    if (sui_query_wm_active_menu(&pid_buf, app_buf, sizeof(app_buf), menu_buf, sizeof(menu_buf)) ==
        0) {
        g_mb_active_pid = pid_buf;
        strncpy(g_mb_active_app, app_buf, sizeof(g_mb_active_app) - 1);
        g_mb_active_app[sizeof(g_mb_active_app) - 1] = '\0';
        strncpy(g_mb_active_menu, menu_buf, sizeof(g_mb_active_menu) - 1);
        g_mb_active_menu[sizeof(g_mb_active_menu) - 1] = '\0';
    }

    sui_menubar_title_t prev_titles[SUI_MAX_MENUBAR_TITLES];
    int prev_count = g_mb_title_count;
    if (prev_count > SUI_MAX_MENUBAR_TITLES)
        prev_count = SUI_MAX_MENUBAR_TITLES;
    if (prev_count > 0)
        memcpy(prev_titles, g_mb_titles, (size_t)prev_count * sizeof(sui_menubar_title_t));

    /* macOS 26.0 measured horizontal padding: ~10 pt each side, adjacent hitboxes abut (gap = 0) */
    const int pad_x = 10;
    const int min_hit = 28;
    int max_x = (g_sui.strip_x > 0) ? g_sui.strip_x : g_sui.disp_w;

    g_mb_title_count = 0;
    memset(g_mb_titles, 0, sizeof(g_mb_titles));

    /* Index 0: Eden system menu mark (macOS 26.0: x=10, w=34 -> app title begins at x=44) */
    snprintf(g_mb_titles[0].title, sizeof(g_mb_titles[0].title), "EdenOS");
    g_mb_titles[0].x = 10;
    g_mb_titles[0].w = 34;
    g_mb_titles[0].node_idx = -1;
    g_mb_titles[0].menu_uid = 0;
    g_mb_title_count = 1;

    int cur_x = 44;
    const sui_app_menu_entry_t *entry =
        sui_menu_store_find(&g_sui.app_menus, g_mb_active_pid, g_mb_active_app);
    int32_t top_nodes[SUI_MAX_MENUBAR_TITLES];
    int top_n = 0;
    if (entry != NULL && entry->node_count > 0) {
        top_n = sui_menu_collect_visible_children(entry, -1, false, top_nodes,
                                                  SUI_MAX_MENUBAR_TITLES - 1);
    }
    if (entry != NULL && top_n > 0) {
        for (int k = 0; k < top_n && g_mb_title_count < SUI_MAX_MENUBAR_TITLES; k++) {
            const sui_app_menu_node_t *nd = &entry->nodes[top_nodes[k]];
            int bold = (k == 0);
            const char *title = nd->title[0] ? nd->title : (bold ? g_mb_active_app : "Menu");
            if (bold && (!title || title[0] == '\0'))
                title = "Atlas";
            int tw = sui_measure_menubar_text_pt(title, bold);
            if (tw <= 0)
                tw = (int)strlen(title) * 7;
            int box_w = tw + pad_x * 2;
            if (box_w < min_hit)
                box_w = min_hit;
            if (cur_x >= max_x)
                break;
            if (cur_x + box_w > max_x)
                box_w = max_x - cur_x;
            sui_menubar_title_t *dst = &g_mb_titles[g_mb_title_count];
            snprintf(dst->title, sizeof(dst->title), "%.63s", title);
            dst->x = cur_x;
            dst->w = box_w;
            dst->node_idx = top_nodes[k];
            dst->menu_uid = nd->uid;
            cur_x += box_w;
            g_mb_title_count++;
        }
    } else {
        /* App has not published an NSMenu tree: show ONLY its name (zero fabricated menus). */
        const char *app = g_mb_active_app[0] ? g_mb_active_app : "Atlas";
        int app_w = sui_measure_menubar_text_pt(app, 1);
        if (app_w <= 0)
            app_w = (int)strlen(app) * 7;
        int app_box_w = app_w + pad_x * 2;
        if (app_box_w < min_hit)
            app_box_w = min_hit;
        if (cur_x + app_box_w > max_x)
            app_box_w = max_x - cur_x;
        if (app_box_w > 0) {
            snprintf(g_mb_titles[g_mb_title_count].title, sizeof(g_mb_titles[0].title), "%.63s",
                     app);
            g_mb_titles[g_mb_title_count].x = cur_x;
            g_mb_titles[g_mb_title_count].w = app_box_w;
            g_mb_titles[g_mb_title_count].node_idx = -1;
            g_mb_titles[g_mb_title_count].menu_uid = 0;
            cur_x += app_box_w;
            g_mb_title_count++;
        }
    }

    int changed = (g_leftbar_surf == NULL || prev_count != g_mb_title_count);
    for (int i = 0; !changed && i < g_mb_title_count; i++) {
        if (prev_titles[i].x != g_mb_titles[i].x || prev_titles[i].w != g_mb_titles[i].w ||
            strcmp(prev_titles[i].title, g_mb_titles[i].title) != 0) {
            changed = 1;
        }
    }
    if (changed) {
        sui_render_leftbar_locked();
        sui_write_ready_locked();
    }
}

static int sui_hit_menubar_title_locked(int sx, int sy) {
    if (sy < 0 || sy >= SUI_STRIP_H || sx < 0 || sx >= g_sui.strip_x)
        return -1;
    for (int i = 0; i < g_mb_title_count; i++) {
        if (sx >= g_mb_titles[i].x && sx < g_mb_titles[i].x + g_mb_titles[i].w)
            return i;
    }
    return -1;
}

static int sui_level_reserve_rows(sui_menu_level_t *lv, int count) {
    if (count <= lv->row_cap)
        return 0;
    int cap = lv->row_cap ? lv->row_cap : 32;
    while (cap < count)
        cap *= 2;
    sui_menu_row_t *nr = (sui_menu_row_t *)realloc(lv->rows, (size_t)cap * sizeof(sui_menu_row_t));
    if (!nr)
        return -1;
    lv->rows = nr;
    lv->row_cap = cap;
    return 0;
}

static int sui_ensure_level_window_locked(int lvl) {
    if (lvl < 0 || lvl >= SUI_MAX_MENU_DEPTH || g_sui.cid == 0)
        return -1;
    if (g_levels[lvl].wid != 0)
        return 0;
    CGRect r = CGRectMake(0, 0, SUI_MENU_W * g_sui.scale_i, SUI_MENU_H * g_sui.scale_i);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&r, &rgn) != kSLSErrorSuccess || !rgn)
        return -1;
    CGSWindowID wid = 0;
    if (SLSNewWindow(g_sui.cid, 2, (float)(4 * g_sui.scale_i),
                     (float)((SUI_STRIP_H + 1) * g_sui.scale_i), rgn, &wid) == kSLSErrorSuccess &&
        wid != 0) {
        g_levels[lvl].wid = wid;
        sui_sls_set_attrs(wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 27 + lvl, 0);
        SLSOrderWindow(g_sui.cid, wid, kCGSOrderOut, 0);
        sui_apply_window_materials_locked();
    }
    SLSReleaseRegion(rgn);
    return (g_levels[lvl].wid != 0) ? 0 : -1;
}

static void sui_compute_level_geometry_locked(int lvl, int anchor_x, int anchor_y,
                                              int flip_left_x) {
    sui_menu_level_t *lv = &g_levels[lvl];
    int max_w = 160;
    int content_h = SUI_MENU_PAD_Y * 2;
    for (int i = 0; i < lv->row_count; i++) {
        const sui_menu_row_t *r = &lv->rows[i];
        if (r->is_sep) {
            content_h += SUI_MENU_SEP_H;
            continue;
        }
        content_h += SUI_MENU_ROW_H;
        int tw = sui_measure_text_pt(r->label, 13.0f, 0);
        int right_w = 16;
        if (r->has_submenu) {
            right_w = 28;
        } else if (r->shortcut[0]) {
            right_w = sui_measure_shortcut_pt(r->shortcut, 12.0f) + 28;
        }
        int row_w = SUI_MENU_TITLE_X + r->indentation * 12 + tw + right_w + 14;
        if (row_w > max_w)
            max_w = row_w;
    }
    int limit_w = g_sui.disp_w - 32;
    if (limit_w < 180)
        limit_w = 180;
    if (max_w > limit_w)
        max_w = limit_w;
    if (content_h < SUI_MENU_PAD_Y * 2 + SUI_MENU_ROW_H)
        content_h = SUI_MENU_PAD_Y * 2 + SUI_MENU_ROW_H;

    int max_h = g_sui.disp_h - (SUI_STRIP_H + 1) - 8;
    if (max_h < 120)
        max_h = 120;

    lv->w = max_w;
    lv->content_h = content_h;
    if (content_h > max_h) {
        lv->scrollable = 1;
        lv->h = max_h;
        lv->y = SUI_STRIP_H + 1;
        int max_scroll = lv->content_h - (lv->h - 2 * SUI_MENU_SCROLL_BTN_H);
        if (max_scroll < 0)
            max_scroll = 0;
        if (lv->scroll_y < 0)
            lv->scroll_y = 0;
        if (lv->scroll_y > max_scroll)
            lv->scroll_y = max_scroll;
    } else {
        lv->scrollable = 0;
        lv->h = content_h;
        lv->scroll_y = 0;
        int y = anchor_y;
        if (y + lv->h > g_sui.disp_h - 8)
            y = g_sui.disp_h - lv->h - 8;
        if (y < SUI_STRIP_H + 1)
            y = SUI_STRIP_H + 1;
        lv->y = y;
    }

    int x = anchor_x;
    if (x + lv->w > g_sui.disp_w - 4) {
        if (flip_left_x >= 0)
            x = flip_left_x - lv->w;
        else
            x = g_sui.disp_w - lv->w - 4;
    }
    if (x < 4)
        x = 4;
    lv->x = x;
}

static int sui_populate_level_from_entry_locked(sui_menu_level_t *lv,
                                                const sui_app_menu_entry_t *entry,
                                                int32_t parent_node_idx) {
    lv->row_count = 0;
    lv->parent_node_idx = parent_node_idx;
    lv->menu_uid = (parent_node_idx >= 0 && (uint32_t)parent_node_idx < entry->node_count)
                       ? entry->nodes[parent_node_idx].uid
                       : 0;

    int32_t child_buf[SUI_MAX_MENU_ROWS];
    int n = sui_menu_collect_visible_children(entry, parent_node_idx, false, child_buf,
                                              SUI_MAX_MENU_ROWS);
    if (n <= 0)
        return 0;
    if (sui_level_reserve_rows(lv, n) != 0)
        return -1;

    for (int i = 0; i < n; i++) {
        const sui_app_menu_node_t *nd = &entry->nodes[child_buf[i]];
        sui_menu_row_t *r = &lv->rows[i];
        memset(r, 0, sizeof(*r));
        snprintf(r->label, sizeof(r->label), "%s", nd->title);
        r->is_sep = (nd->flags & SUI_MENU_NODE_SEPARATOR) ? 1 : 0;
        r->has_submenu = (nd->flags & SUI_MENU_NODE_HAS_SUBMENU) ? 1 : 0;
        r->enabled = (nd->flags & SUI_MENU_NODE_ENABLED) ? 1 : 0;
        r->state = nd->state;
        r->indentation = (int)nd->indentation;
        r->uid = nd->uid;
        r->node_idx = child_buf[i];
        if (!r->is_sep && !r->has_submenu && nd->key_equiv[0]) {
            sui_menu_format_shortcut(nd->key_equiv, nd->key_mod_mask, r->shortcut,
                                     sizeof(r->shortcut));
        }
    }
    lv->row_count = n;
    return n;
}

static int sui_populate_eden_system_menu_locked(sui_menu_level_t *lv, int idx) {
    lv->row_count = 0;
    lv->parent_node_idx = -1;
    lv->menu_uid = 0;
    if (idx != 0)
        return 0;

    typedef struct {
        const char *label;
        const char *shortcut;
        int is_sep;
        int has_submenu;
        int enabled;
    } syn_row_t;

    static const syn_row_t kEdenMenu[] = {
        {"About This Eden", "", 0, 0, 1},
        {"", "", 1, 0, 0},
        {"System Settings...", "\xE2\x8C\x98,", 0, 0, 1},
        {"Recent Items", "", 0, 1, 1},
        {"", "", 1, 0, 0},
        {"Sleep", "", 0, 0, 0}, /* PM sleep is not available; greyed out */
        {"Restart...", "", 0, 0, 1},
        {"Shut Down...", "", 0, 0, 1},
        {"", "", 1, 0, 0},
        {"Lock Screen", "", 0, 0, 1},
        {"Log Out", "", 0, 0, 1},
    };
    int count = (int)(sizeof(kEdenMenu) / sizeof(kEdenMenu[0]));
    if (sui_level_reserve_rows(lv, count) != 0)
        return 0;
    for (int i = 0; i < count; i++) {
        sui_menu_row_t *r = &lv->rows[i];
        memset(r, 0, sizeof(*r));
        snprintf(r->label, sizeof(r->label), "%s", kEdenMenu[i].label);
        snprintf(r->shortcut, sizeof(r->shortcut), "%s", kEdenMenu[i].shortcut);
        r->is_sep = kEdenMenu[i].is_sep;
        r->has_submenu = kEdenMenu[i].has_submenu;
        r->enabled = kEdenMenu[i].enabled;
        r->node_idx = -1;
    }
    lv->row_count = count;
    return count;
}

static void sui_recent_display_name(const char *path, int is_app, char *out, size_t out_sz) {
    if (!out || out_sz == 0)
        return;
    out[0] = '\0';
    if (!path)
        return;
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    snprintf(out, out_sz, "%s", base);
    if (is_app) {
        size_t len = strlen(out);
        if (len > 4 && strcasecmp(out + len - 4, ".app") == 0)
            out[len - 4] = '\0';
    }
    if (!out[0])
        snprintf(out, out_sz, "%s", path);
}

static int sui_append_recent_rows_locked(sui_menu_level_t *lv, int row, CFArrayRef items,
                                         int is_app) {
    if (!items)
        return row;
    CFIndex count = CFArrayGetCount(items);
    for (CFIndex i = 0; i < count && row < SUI_MAX_MENU_ROWS; i++) {
        CFStringRef pathStr = (CFStringRef)CFArrayGetValueAtIndex(items, i);
        char path[PATH_MAX];
        if (!pathStr || CFGetTypeID(pathStr) != CFStringGetTypeID() ||
            !CFStringGetFileSystemRepresentation(pathStr, path, (CFIndex)sizeof(path)))
            continue;
        if (sui_level_reserve_rows(lv, row + 1) != 0)
            break;
        sui_menu_row_t *r = &lv->rows[row];
        memset(r, 0, sizeof(*r));
        sui_recent_display_name(path, is_app, r->label, sizeof(r->label));
        r->enabled = 1;
        r->node_idx = -1;
        r->action_kind = is_app ? SUI_ROW_ACTION_RECENT_APP : SUI_ROW_ACTION_RECENT_DOC;
        snprintf(r->action_path, sizeof(r->action_path), "%s", path);
        row++;
    }
    return row;
}

static int sui_populate_eden_sub_rows_locked(sui_menu_level_t *lv, const char *parent_label) {
    lv->row_count = 0;
    lv->parent_node_idx = -1;
    lv->menu_uid = 0;
    if (!parent_label || strcasecmp(parent_label, "Recent Items") != 0)
        return 0;

    CFArrayRef apps = LSRecentItemsCopyApplications();
    CFArrayRef docs = LSRecentItemsCopyDocuments();
    int row = 0;
    int app_count = apps ? (int)CFArrayGetCount(apps) : 0;
    int doc_count = docs ? (int)CFArrayGetCount(docs) : 0;

    if (app_count == 0 && doc_count == 0) {
        if (sui_level_reserve_rows(lv, 1) != 0) {
            if (apps)
                CFRelease(apps);
            if (docs)
                CFRelease(docs);
            return 0;
        }
        memset(&lv->rows[0], 0, sizeof(lv->rows[0]));
        snprintf(lv->rows[0].label, sizeof(lv->rows[0].label), "No Recent Items");
        lv->rows[0].enabled = 0;
        lv->rows[0].node_idx = -1;
        lv->row_count = 1;
        if (apps)
            CFRelease(apps);
        if (docs)
            CFRelease(docs);
        return 1;
    }

    row = sui_append_recent_rows_locked(lv, row, apps, 1);
    if (app_count > 0 && doc_count > 0 && row < SUI_MAX_MENU_ROWS) {
        if (sui_level_reserve_rows(lv, row + 1) == 0) {
            memset(&lv->rows[row], 0, sizeof(lv->rows[row]));
            lv->rows[row].is_sep = 1;
            lv->rows[row].node_idx = -1;
            row++;
        }
    }
    row = sui_append_recent_rows_locked(lv, row, docs, 0);
    if (row < SUI_MAX_MENU_ROWS) {
        if (sui_level_reserve_rows(lv, row + 2) == 0) {
            memset(&lv->rows[row], 0, sizeof(lv->rows[row]));
            lv->rows[row].is_sep = 1;
            lv->rows[row].node_idx = -1;
            row++;
            memset(&lv->rows[row], 0, sizeof(lv->rows[row]));
            snprintf(lv->rows[row].label, sizeof(lv->rows[row].label), "Clear Menu");
            lv->rows[row].enabled = 1;
            lv->rows[row].node_idx = -1;
            lv->rows[row].action_kind = SUI_ROW_ACTION_CLEAR_RECENT;
            row++;
        }
    }
    lv->row_count = row;
    if (apps)
        CFRelease(apps);
    if (docs)
        CFRelease(docs);
    return row;
}

static int sui_level_row_y_locked(const sui_menu_level_t *lv, int row_idx) {
    int y = SUI_MENU_PAD_Y;
    for (int i = 0; i < row_idx && i < lv->row_count; i++)
        y += lv->rows[i].is_sep ? SUI_MENU_SEP_H : SUI_MENU_ROW_H;
    if (lv->scrollable)
        y = y + SUI_MENU_SCROLL_BTN_H - lv->scroll_y;
    return y;
}

static int sui_hit_level_row_locked(int lvl, int sx, int sy) {
    if (lvl < 0 || lvl >= g_open_depth || !g_levels[lvl].open)
        return -1;
    const sui_menu_level_t *lv = &g_levels[lvl];
    if (sx < lv->x || sx >= lv->x + lv->w || sy < lv->y || sy >= lv->y + lv->h)
        return -1;
    int ly = sy - lv->y;
    int top_clip = lv->scrollable ? SUI_MENU_SCROLL_BTN_H : 0;
    int bot_clip = lv->scrollable ? (lv->h - SUI_MENU_SCROLL_BTN_H) : lv->h;
    if (ly < top_clip || ly >= bot_clip)
        return -1;
    int cy = ly - top_clip + lv->scroll_y;
    int y = SUI_MENU_PAD_Y;
    for (int i = 0; i < lv->row_count; i++) {
        int rh = lv->rows[i].is_sep ? SUI_MENU_SEP_H : SUI_MENU_ROW_H;
        if (cy >= y && cy < y + rh)
            return lv->rows[i].is_sep ? -1 : i;
        y += rh;
    }
    return -1;
}

static int sui_point_in_level_locked(int lvl, int sx, int sy) {
    if (lvl < 0 || lvl >= g_open_depth || !g_levels[lvl].open)
        return 0;
    const sui_menu_level_t *lv = &g_levels[lvl];
    return (sx >= lv->x && sx < lv->x + lv->w && sy >= lv->y && sy < lv->y + lv->h);
}

static void sui_ensure_row_visible_locked(sui_menu_level_t *lv, int row_idx) {
    if (!lv->scrollable || row_idx < 0 || row_idx >= lv->row_count)
        return;
    int ry = SUI_MENU_PAD_Y;
    for (int i = 0; i < row_idx; i++)
        ry += lv->rows[i].is_sep ? SUI_MENU_SEP_H : SUI_MENU_ROW_H;
    int rh = lv->rows[row_idx].is_sep ? SUI_MENU_SEP_H : SUI_MENU_ROW_H;
    int view_h = lv->h - 2 * SUI_MENU_SCROLL_BTN_H;
    if (ry < lv->scroll_y)
        lv->scroll_y = ry;
    else if (ry + rh > lv->scroll_y + view_h)
        lv->scroll_y = ry + rh - view_h;
    int max_scroll = lv->content_h - view_h;
    if (max_scroll < 0)
        max_scroll = 0;
    if (lv->scroll_y < 0)
        lv->scroll_y = 0;
    if (lv->scroll_y > max_scroll)
        lv->scroll_y = max_scroll;
}

static void sui_render_level_locked(int lvl) {
    if (lvl < 0 || lvl >= SUI_MAX_MENU_DEPTH || !g_levels[lvl].open)
        return;
    sui_menu_level_t *lv = &g_levels[lvl];
    if (lv->wid == 0 || lv->w <= 0 || lv->h <= 0)
        return;
    if (sui_ensure_menu_surface_locked(lv->wid, &lv->surf, &lv->surf_w, &lv->surf_h, lv->x, lv->y,
                                       lv->w, lv->h) != 0)
        return;
    if (IOSurfaceLock(lv->surf, 0, NULL) != KERN_SUCCESS)
        return;
    uint8_t *surf_base = (uint8_t *)IOSurfaceGetBaseAddress(lv->surf);
    size_t bpr = IOSurfaceGetBytesPerRow(lv->surf);
    int W_px = (int)IOSurfaceGetWidth(lv->surf);
    int H_px = (int)IOSurfaceGetHeight(lv->surf);
    if (!surf_base || bpr == 0 || W_px <= 0 || H_px <= 0) {
        IOSurfaceUnlock(lv->surf, 0, NULL);
        return;
    }

    uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)H_px);
    if (!base) {
        IOSurfaceUnlock(lv->surf, 0, NULL);
        return;
    }

    int W = lv->w;
    int H = lv->h;
    bool classic_menu = sui_theme_is_classic_menu();
    if (classic_menu) {
        HSUIColor mbg = g_sui.hsui_theme.palette.menuBackground;
        float mrad = (float)g_sui.hsui_theme.metrics.menuCornerRadius;
        fill_rounded_rect_pt(base, bpr, W_px, H_px, 0, 0, W, H, mrad, mbg.r8, mbg.g8, mbg.b8, 255);
    }
    uint8_t fg_r =
        g_sui.hsui_theme_valid ? g_sui.hsui_theme.palette.label.r8 : (g_sui.dark_mode ? 255 : 18);
    uint8_t fg_g =
        g_sui.hsui_theme_valid ? g_sui.hsui_theme.palette.label.g8 : (g_sui.dark_mode ? 255 : 22);
    uint8_t fg_b =
        g_sui.hsui_theme_valid ? g_sui.hsui_theme.palette.label.b8 : (g_sui.dark_mode ? 255 : 30);
    uint8_t dim_r = g_sui.dark_mode ? 156 : 112;
    uint8_t dim_g = g_sui.dark_mode ? 162 : 118;
    uint8_t dim_b = g_sui.dark_mode ? 174 : 128;
    uint8_t key_r = g_sui.dark_mode ? 186 : 82;
    uint8_t key_g = g_sui.dark_mode ? 192 : 90;
    uint8_t key_b = g_sui.dark_mode ? 206 : 104;
    uint8_t sep_r =
        classic_menu ? g_sui.hsui_theme.palette.separator.r8 : (g_sui.dark_mode ? 255 : 0);
    uint8_t sep_g =
        classic_menu ? g_sui.hsui_theme.palette.separator.g8 : (g_sui.dark_mode ? 255 : 0);
    uint8_t sep_b =
        classic_menu ? g_sui.hsui_theme.palette.separator.b8 : (g_sui.dark_mode ? 255 : 0);
    uint8_t sep_a =
        classic_menu ? g_sui.hsui_theme.palette.separator.a8 : (g_sui.dark_mode ? 34 : 28);
    uint8_t acc_r = 15, acc_g = 118, acc_b = 110;
    sui_get_accent_rgb(&acc_r, &acc_g, &acc_b);

    int top_clip = lv->scrollable ? SUI_MENU_SCROLL_BTN_H : 0;
    int bot_clip = lv->scrollable ? (H - SUI_MENU_SCROLL_BTN_H) : H;

    int y = SUI_MENU_PAD_Y + top_clip - lv->scroll_y;
    for (int i = 0; i < lv->row_count; i++) {
        const sui_menu_row_t *r = &lv->rows[i];
        int rh = r->is_sep ? SUI_MENU_SEP_H : SUI_MENU_ROW_H;
        if (y + rh <= top_clip) {
            y += rh;
            continue;
        }
        if (y >= bot_clip)
            break;

        if (r->is_sep) {
            /* Exact macOS 26.0 separator: 11 pt tall, 1 pt centered hairline at y+5 */
            fill_rect_pt(base, bpr, W_px, H_px, 12, y + 5, W - 24, 1, sep_r, sep_g, sep_b, sep_a);
            y += rh;
            continue;
        }

        int en = r->enabled;
        int hov = en && (i == lv->hover_row || i == lv->open_child_row);
        if (hov) {
            if (classic_menu) {
                /* Classic Mavericks dropdown highlight: full width, square corners, 3-part Aqua
                 * pillow (thin 1 pt top/bottom bevel edges, thick glossy blue middle). */
                int hy = y + 1;
                int hh = SUI_MENU_ROW_H - 2;
                fill_vgrad_pt(base, bpr, W_px, H_px, 0, hy, W, hh,
                              g_sui.hsui_theme.palette.menuSelectionTop,
                              g_sui.hsui_theme.palette.menuSelectionBottom);
                fill_rect_px(base, bpr, W_px, H_px, 0, hy * g_sui.scale_i, W_px, 1, 88, 127, 238,
                             255);
                fill_rect_px(base, bpr, W_px, H_px, 0, (hy + hh) * g_sui.scale_i - 1, W_px, 1, 13,
                             82, 235, 255);
            } else {
                /* Exact macOS 26.0 highlight: 24 pt tall, 5 pt L/R inset, r=6 pt */
                fill_rounded_rect_pt(base, bpr, W_px, H_px, SUI_MENU_HIGHLIGHT_INSET, y,
                                     W - SUI_MENU_HIGHLIGHT_INSET * 2, SUI_MENU_ROW_H, 6.0f, acc_r,
                                     acc_g, acc_b, 245);
            }
        }
        uint8_t tr = hov ? 255 : (en ? fg_r : dim_r);
        uint8_t tg = hov ? 255 : (en ? fg_g : dim_g);
        uint8_t tb = hov ? 255 : (en ? fg_b : dim_b);
        uint8_t ta = en ? 255 : 175;

        if (r->state == 1) {
            sui_draw_checkmark_pt(base, bpr, W_px, H_px, SUI_MENU_CHECK_X, y, SUI_MENU_ROW_H, tr,
                                  tg, tb, ta);
        } else if (r->state < 0) {
            sui_draw_mixed_dash_pt(base, bpr, W_px, H_px, SUI_MENU_CHECK_X, y, SUI_MENU_ROW_H, tr,
                                   tg, tb, ta);
        }

        int title_x = SUI_MENU_TITLE_X + r->indentation * 12;
        sui_draw_text_pt(base, bpr, W_px, H_px, title_x, y, SUI_MENU_ROW_H, r->label, 13.0f, 0, tr,
                         tg, tb, ta);

        if (r->has_submenu) {
            /* Chevron right edge at W - 18 pt */
            int chev_cx = W - SUI_MENU_CHEVRON_R - 3;
            if (!sui_draw_symbol_pt(base, bpr, W_px, H_px, chev_cx, y + SUI_MENU_ROW_H / 2,
                                    "chevron.right", 12.0, tr, tg, tb, ta)) {
                sui_draw_text_pt(base, bpr, W_px, H_px, W - SUI_MENU_CHEVRON_R - 6, y,
                                 SUI_MENU_ROW_H, ">", 12.0f, 1, tr, tg, tb, ta);
            }
        } else if (r->shortcut[0]) {
            int kw = sui_measure_shortcut_pt(r->shortcut, 12.0f);
            uint8_t kr = hov ? 255 : (en ? key_r : dim_r);
            uint8_t kg = hov ? 255 : (en ? key_g : dim_g);
            uint8_t kb = hov ? 255 : (en ? key_b : dim_b);
            sui_draw_shortcut_pt(base, bpr, W_px, H_px, W - 14 - kw, y, SUI_MENU_ROW_H, r->shortcut,
                                 12.0f, kr, kg, kb, hov ? 235 : ta);
        }
        y += rh;
    }

    if (lv->scrollable) {
        int max_scroll = lv->content_h - (H - 2 * SUI_MENU_SCROLL_BTN_H);
        if (lv->scroll_y > 0) {
            sui_draw_scroll_chevron_pt(base, bpr, W_px, H_px, W / 2, 0, SUI_MENU_SCROLL_BTN_H, 1,
                                       fg_r, fg_g, fg_b, 210);
        }
        if (lv->scroll_y < max_scroll) {
            sui_draw_scroll_chevron_pt(base, bpr, W_px, H_px, W / 2, H - SUI_MENU_SCROLL_BTN_H,
                                       SUI_MENU_SCROLL_BTN_H, 0, fg_r, fg_g, fg_b, 210);
        }
    }

    eden_back_buffer_end(&g_back, surf_base, bpr * (size_t)H_px);
    IOSurfaceUnlock(lv->surf, 0, NULL);
    sui_sls_flush(lv->wid, W, H);
    sui_write_ready_locked();
}

void sui_render_menu_locked(void) {
    if (g_open_depth > 0)
        sui_render_level_locked(0);
}

void sui_render_submenu_locked(void) {
    for (int i = 1; i < g_open_depth; i++)
        sui_render_level_locked(i);
}

static void sui_level_send_did_close_locked(sui_menu_level_t *lv) {
    if (!lv || lv->will_open_uid == 0)
        return;
    const sui_app_menu_entry_t *entry =
        sui_menu_store_find(&g_sui.app_menus, lv->will_open_pid, NULL);
    if (entry != NULL)
        (void)sui_menu_store_send_did_close(entry, lv->will_open_uid);
    lv->will_open_uid = 0;
    lv->will_open_pid = 0;
}

static void sui_close_levels_from_locked(int from_lvl) {
    if (from_lvl < 0)
        from_lvl = 0;
    if (from_lvl >= g_open_depth)
        return;
    g_sub_timer_gen++;
    if (g_diag_level >= from_lvl - 1)
        g_diag_active = 0;
    for (int i = g_open_depth - 1; i >= from_lvl; i--) {
        sui_level_send_did_close_locked(&g_levels[i]);
        if (g_levels[i].open && g_levels[i].wid != 0)
            SLSOrderWindow(g_sui.cid, g_levels[i].wid, kCGSOrderOut, 0);
        g_levels[i].open = 0;
        g_levels[i].hover_row = -1;
        g_levels[i].open_child_row = -1;
        g_levels[i].scroll_y = 0;
        g_levels[i].scrollable = 0;
    }
    g_open_depth = from_lvl;
    if (from_lvl > 0) {
        g_levels[from_lvl - 1].open_child_row = -1;
        sui_render_level_locked(from_lvl - 1);
    }
}

static void sui_close_menu_internal_locked(int count_dismiss, int release_grab,
                                           int reset_grab_state) {
    int was_open = (g_active_menu_idx >= 0 || g_open_depth > 0);
    sui_close_levels_from_locked(1);
    sui_level_send_did_close_locked(&g_levels[0]);
    if (g_open_depth > 0 && g_levels[0].wid != 0) {
        if (release_grab && g_sui.cid != 0)
            (void)SLSReleaseInputGrab(g_sui.cid, g_levels[0].wid);
        SLSOrderWindow(g_sui.cid, g_levels[0].wid, kCGSOrderOut, 0);
    }
    g_levels[0].open = 0;
    g_levels[0].hover_row = -1;
    g_levels[0].open_child_row = -1;
    g_levels[0].scroll_y = 0;
    g_open_depth = 0;
    g_active_menu_idx = -1;
    g_menu_pressed_idx = -1;
    g_menu_opened_on_down = 0;
    g_sub_timer_gen++;
    g_diag_active = 0;
    if (reset_grab_state)
        SUIMenuGrabStateOnExplicitClose(&g_menu_grab);
    if (was_open && count_dismiss)
        g_sui.dismiss_count++;
    if (was_open) {
        sui_render_leftbar_locked();
        sui_write_ready_locked();
    }
}

void sui_close_menu_locked(int count_dismiss) {
    sui_close_menu_internal_locked(count_dismiss, 1, 1);
}

static int sui_send_loginwindow_command(const char *command) {
    if (!command || !command[0])
        return -1;
    char reply[160] = "";
    int rc = SUISessionSendCommand(SUI_LOGINWINDOW_SOCKET_PATH, command, reply, sizeof(reply));
    if (rc == 0) {
        fprintf(stderr, "SYSTEMUISERVER: loginwindow command %s accepted: %s", command, reply);
    } else {
        fprintf(stderr, "SYSTEMUISERVER: loginwindow command %s failed (reply='%s')\n", command,
                reply);
    }
    return rc;
}

static void sui_confirm_backend_on_confirm(void *ctx, int action) {
    (void)ctx;
    if (action == (int)SUI_CONFIRM_RESTART) {
        (void)sui_send_loginwindow_command("RESTART");
    } else if (action == (int)SUI_CONFIRM_SHUTDOWN) {
        (void)sui_send_loginwindow_command("SHUTDOWN");
    } else {
        fprintf(stderr, "SYSTEMUISERVER: power confirmation with unknown action=%d\n", action);
    }
}

static int sui_open_power_confirm_popover(int action) {
    if (!g_confirm_popover || !g_sui.popover_host)
        return -1;
    int anchor_x = 0;
    pthread_mutex_lock(&g_sui.lock);
    if (g_sui.locked) {
        pthread_mutex_unlock(&g_sui.lock);
        return -1;
    }
    if (g_open_depth > 0)
        sui_close_menu_locked(0);
    anchor_x = g_sui.disp_w / 2;
    pthread_mutex_unlock(&g_sui.lock);

    SUIConfirmPopoverSetAction(g_confirm_popover, action);
    if (!SUIPopoverHostOpen(g_sui.popover_host, SUI_POPOVER_POWER_CONFIRM, anchor_x)) {
        fprintf(stderr, "SYSTEMUISERVER: failed to open power confirmation popover action=%d\n",
                action);
        return -1;
    }
    int px = 0, py = 0, pw = 0, ph = 0;
    SUIPopoverHostGetRectPt(g_sui.popover_host, &px, &py, &pw, &ph);
    pthread_mutex_lock(&g_sui.lock);
    g_sui.active_popover = SUI_POPOVER_POWER_CONFIRM;
    g_sui.pop_x = px;
    g_sui.pop_y = py;
    g_sui.pop_w = pw;
    g_sui.pop_h = ph;
    sui_render_locked();
    sui_write_ready_locked();
    pthread_mutex_unlock(&g_sui.lock);
    fprintf(stderr, "SYSTEMUISERVER: opened power confirmation action=%d rect=(%d,%d %dx%d)\n",
            action, px, py, pw, ph);
    return 0;
}

static int sui_open_recent_path(const char *path, int is_app) {
    if (!path || !path[0])
        return -1;
    struct stat st;
    int exists = (stat(path, &st) == 0);
    if (!exists) {
        fprintf(stderr, "SYSTEMUISERVER: recent item no longer exists: %s\n", path);
        return -1;
    }
    Boolean is_dir = (S_ISDIR(st.st_mode) != 0);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path,
                                                           (CFIndex)strlen(path), is_dir);
    if (!url)
        return -1;
    OSStatus status = LSOpenCFURLRef(url, NULL);
    CFRelease(url);
    if (status != 0) {
        fprintf(stderr, "SYSTEMUISERVER: could not open recent %s '%s' status=%d\n",
                is_app ? "application" : "document", path, (int)status);
        return -1;
    }
    fprintf(stderr, "SYSTEMUISERVER: opened recent %s '%s'\n", is_app ? "application" : "document",
            path);
    return 0;
}

static int sui_execute_menu_action(int menu_idx, const char *label, const char *shortcut,
                                   int is_submenu, const char *action_path, int action_kind) {
    (void)shortcut;
    if (!label || !label[0])
        return -1;
    static const char *const kSystemSettingsPaths[] = {
        "/System/Applications/System Settings.app/Contents/MacOS/System Settings",
        "/Applications/System Settings.app/Contents/MacOS/System Settings",
        "/System/Applications/SystemSettings.app/Contents/MacOS/SystemSettings",
        "/Applications/SystemSettings.app/Contents/MacOS/SystemSettings", NULL};

    if (!is_submenu && menu_idx == 0) {
        if (strcmp(label, "System Settings...") == 0 || strcmp(label, "About This Eden") == 0) {
            return sui_launch_or_focus_settings(kSystemSettingsPaths);
        }
        if (strcmp(label, "Lock Screen") == 0) {
            pthread_mutex_lock(&g_sui.lock);
            sui_set_locked_locked(1);
            pthread_mutex_unlock(&g_sui.lock);
            (void)notify_post("org.edenos.loginwindow.lockScreen");
            (void)notify_post("org.edenos.screenlock");
            fprintf(stderr, "SYSTEMUISERVER: posted Lock Screen notification\n");
            return 0;
        }
        if (strcmp(label, "Log Out") == 0)
            return sui_send_loginwindow_command("LOGOUT");
        if (strcmp(label, "Restart...") == 0)
            return sui_open_power_confirm_popover((int)SUI_CONFIRM_RESTART);
        if (strcmp(label, "Shut Down...") == 0)
            return sui_open_power_confirm_popover((int)SUI_CONFIRM_SHUTDOWN);
        if (strcmp(label, "Sleep") == 0) {
            /* PM sleep has no backend on this build; the row is greyed out and clicks return -1. */
            return -1;
        }
    } else if (is_submenu && menu_idx == 0) {
        if (action_kind == SUI_ROW_ACTION_RECENT_APP)
            return sui_open_recent_path(action_path, 1);
        if (action_kind == SUI_ROW_ACTION_RECENT_DOC)
            return sui_open_recent_path(action_path, 0);
        if (action_kind == SUI_ROW_ACTION_CLEAR_RECENT) {
            LSRecentItemsClear();
            return 0;
        }
        if (strcmp(label, "SystemSettings.app") == 0 || strcmp(label, "System Settings.app") == 0) {
            return sui_launch_or_focus_settings(kSystemSettingsPaths);
        }
    }
    return 0;
}

static int sui_point_in_triangle(int px, int py, int ax, int ay, int bx, int by, int cx, int cy) {
    int64_t d1 = (int64_t)(px - bx) * (int64_t)(ay - by) - (int64_t)(ax - bx) * (int64_t)(py - by);
    int64_t d2 = (int64_t)(px - cx) * (int64_t)(by - cy) - (int64_t)(bx - cx) * (int64_t)(py - cy);
    int64_t d3 = (int64_t)(px - ax) * (int64_t)(cy - ay) - (int64_t)(cx - ax) * (int64_t)(py - ay);
    int has_neg = (d1 < 0) || (d2 < 0) || (d3 < 0);
    int has_pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
    return !(has_neg && has_pos);
}

static int sui_point_in_diag_safe_zone_locked(int sx, int sy) {
    if (!g_diag_active || g_diag_level < 0 || g_diag_level + 1 >= g_open_depth)
        return 0;
    const sui_menu_level_t *parent = &g_levels[g_diag_level];
    const sui_menu_level_t *child = &g_levels[g_diag_level + 1];
    if (!parent->open || !child->open)
        return 0;
    int edge_x = (child->x >= parent->x) ? child->x : (child->x + child->w);
    return sui_point_in_triangle(sx, sy, g_diag_anchor_x, g_diag_anchor_y, edge_x, child->y - 6,
                                 edge_x, child->y + child->h + 6);
}

static int sui_first_enabled_row_locked(const sui_menu_level_t *lv) {
    for (int i = 0; i < lv->row_count; i++) {
        if (!lv->rows[i].is_sep && lv->rows[i].enabled)
            return i;
    }
    return -1;
}

static int sui_step_enabled_row_locked(const sui_menu_level_t *lv, int cur, int dir) {
    if (lv->row_count <= 0)
        return -1;
    int idx = cur;
    for (int step = 0; step < lv->row_count; step++) {
        if (idx < 0)
            idx = (dir > 0) ? 0 : (lv->row_count - 1);
        else
            idx = (idx + dir + lv->row_count) % lv->row_count;
        if (!lv->rows[idx].is_sep && lv->rows[idx].enabled)
            return idx;
    }
    return -1;
}

static void sui_schedule_submenu_open_locked(int parent_lvl, int row_idx) {
    if (g_sui.ui_queue == NULL)
        return;
    uint64_t gen = ++g_sub_timer_gen;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(150 * NSEC_PER_MSEC)), g_sui.ui_queue,
                   ^{
                       NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                       pthread_mutex_lock(&g_sui.lock);
                       if (!g_sui.stop && !g_sui.locked && g_sub_timer_gen == gen &&
                           parent_lvl >= 0 && parent_lvl < g_open_depth &&
                           g_levels[parent_lvl].open && g_levels[parent_lvl].hover_row == row_idx) {
                           sui_open_child_level_locked(parent_lvl, row_idx);
                       }
                       pthread_mutex_unlock(&g_sui.lock);
                       [pool release];
                   });
}

static void sui_schedule_submenu_close_locked(int parent_lvl, int new_hover_row, int delay_ms) {
    if (g_sui.ui_queue == NULL)
        return;
    uint64_t gen = ++g_sub_timer_gen;
    dispatch_after(
        dispatch_time(DISPATCH_TIME_NOW, (int64_t)delay_ms * (int64_t)NSEC_PER_MSEC),
        g_sui.ui_queue, ^{
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            pthread_mutex_lock(&g_sui.lock);
            if (!g_sui.stop && !g_sui.locked && g_sub_timer_gen == gen && parent_lvl >= 0 &&
                parent_lvl < g_open_depth && g_levels[parent_lvl].open) {
                g_diag_active = 0;
                sui_menu_level_t *plv = &g_levels[parent_lvl];
                if (new_hover_row >= 0 && new_hover_row < plv->row_count &&
                    plv->rows[new_hover_row].has_submenu && plv->rows[new_hover_row].enabled) {
                    sui_close_levels_from_locked(parent_lvl + 1);
                    sui_open_child_level_locked(parent_lvl, new_hover_row);
                } else {
                    sui_close_levels_from_locked(parent_lvl + 1);
                    sui_render_level_locked(parent_lvl);
                }
            }
            pthread_mutex_unlock(&g_sui.lock);
            [pool release];
        });
}

static void sui_open_child_level_locked(int parent_lvl, int row_idx) {
    if (g_sui.locked)
        return;
    if (parent_lvl < 0 || parent_lvl >= g_open_depth || parent_lvl + 1 >= SUI_MAX_MENU_DEPTH) {
        return;
    }
    sui_menu_level_t *parent = &g_levels[parent_lvl];
    if (!parent->open || row_idx < 0 || row_idx >= parent->row_count) {
        sui_close_levels_from_locked(parent_lvl + 1);
        return;
    }
    const sui_menu_row_t *row = &parent->rows[row_idx];
    if (!row->has_submenu || !row->enabled) {
        sui_close_levels_from_locked(parent_lvl + 1);
        return;
    }
    if (parent->open_child_row == row_idx && g_open_depth > parent_lvl + 1 &&
        g_levels[parent_lvl + 1].open) {
        return;
    }
    if (sui_ensure_level_window_locked(parent_lvl + 1) != 0)
        return;

    /* Close any grandchildren first */
    if (g_open_depth > parent_lvl + 2)
        sui_close_levels_from_locked(parent_lvl + 2);

    sui_menu_level_t *child = &g_levels[parent_lvl + 1];
    sui_level_send_did_close_locked(child);
    int populated = 0;
    if (row->node_idx >= 0) {
        const sui_app_menu_entry_t *entry =
            sui_menu_store_find(&g_sui.app_menus, g_mb_active_pid, g_mb_active_app);
        if (entry != NULL) {
            if (row->uid != 0) {
                if (sui_menu_store_send_will_open(entry, row->uid) == 0) {
                    child->will_open_uid = row->uid;
                    child->will_open_pid = entry->pid;
                }
            }
            populated = sui_populate_level_from_entry_locked(child, entry, row->node_idx);
            if (populated <= 0) {
                if (sui_level_reserve_rows(child, 1) == 0) {
                    memset(&child->rows[0], 0, sizeof(child->rows[0]));
                    snprintf(child->rows[0].label, sizeof(child->rows[0].label), "No Items");
                    child->rows[0].enabled = 0;
                    child->rows[0].node_idx = -1;
                    child->row_count = 1;
                    populated = 1;
                }
            }
        }
    }
    if (populated <= 0) {
        populated = sui_populate_eden_sub_rows_locked(child, row->label);
    }
    if (populated <= 0) {
        return;
    }

    int row_y = sui_level_row_y_locked(parent, row_idx);
    int anchor_x = parent->x + parent->w - 4;
    int anchor_y = parent->y + row_y - SUI_MENU_PAD_Y;
    int flip_left_x = parent->x + 4;
    child->scroll_y = 0;
    sui_compute_level_geometry_locked(parent_lvl + 1, anchor_x, anchor_y, flip_left_x);

    int was_open = child->open;
    child->open = 1;
    child->hover_row = -1;
    child->open_child_row = -1;
    parent->open_child_row = row_idx;
    if (g_open_depth <= parent_lvl + 1)
        g_open_depth = parent_lvl + 2;

    g_diag_anchor_x = g_cur_x;
    g_diag_anchor_y = g_cur_y;
    g_diag_level = parent_lvl;
    g_diag_active = 1;

    CGPoint pt =
        CGPointMake((CGFloat)(child->x * g_sui.scale_i), (CGFloat)(child->y * g_sui.scale_i));
    SLSMoveWindow(g_sui.cid, child->wid, &pt);
    sui_render_level_locked(parent_lvl + 1);
    if (!was_open)
        SLSOrderWindow(g_sui.cid, child->wid, kCGSOrderAbove, 0);
    sui_render_level_locked(parent_lvl);
}

static void sui_open_submenu_locked(int row_idx) {
    sui_open_child_level_locked(0, row_idx);
}

static void sui_open_or_scrub_menu_locked(int idx, int is_scrub) {
    if (g_sui.locked)
        return;
    if (g_mb_title_count == 0)
        sui_sync_menubar_titles_locked();
    if (idx < 0 || idx >= g_mb_title_count)
        return;
    if (sui_ensure_level_window_locked(0) != 0)
        return;

    /* Strict mutual exclusion: opening any top-level menu closes any open status popover */
    if (g_sui.active_popover != SUI_POPOVER_NONE)
        sui_close_popover_locked();

    int was_open = (g_open_depth > 0 && g_levels[0].open);
    if (was_open && g_active_menu_idx == idx)
        return;

    /* Dismiss any open submenus and notify previous top-level menu on switch */
    sui_close_levels_from_locked(1);
    if (was_open)
        sui_level_send_did_close_locked(&g_levels[0]);

    g_active_menu_idx = idx;
    g_sub_timer_gen++;
    g_diag_active = 0;
    if (g_menu_grab.activeGrabId == 0 || g_menu_grab.activeMenuIdx != idx)
        SUIMenuGrabStateOnExternalOpen(&g_menu_grab, idx, false);

    sui_menu_level_t *lv0 = &g_levels[0];
    int populated = 0;
    if (idx == 0) {
        populated = sui_populate_eden_system_menu_locked(lv0, 0);
    } else if (g_mb_titles[idx].node_idx >= 0) {
        const sui_app_menu_entry_t *entry =
            sui_menu_store_find(&g_sui.app_menus, g_mb_active_pid, g_mb_active_app);
        if (entry != NULL) {
            if (g_mb_titles[idx].menu_uid != 0) {
                if (sui_menu_store_send_will_open(entry, g_mb_titles[idx].menu_uid) == 0) {
                    lv0->will_open_uid = g_mb_titles[idx].menu_uid;
                    lv0->will_open_pid = entry->pid;
                }
            }
            populated = sui_populate_level_from_entry_locked(lv0, entry, g_mb_titles[idx].node_idx);
        }
    }
    if (populated <= 0) {
        /* App has no published menu for this title: do not fabricate a fake dropdown. */
        if (was_open)
            sui_close_menu_locked(0);
        else
            g_active_menu_idx = -1;
        return;
    }

    lv0->hover_row = -1;
    lv0->open_child_row = -1;
    lv0->scroll_y = 0;

    /* Exact macOS 26.0 dropdown anchor: x = barItem.x - 4 pt, y = barHeight + 1 pt */
    sui_compute_level_geometry_locked(0, g_mb_titles[idx].x - 4, SUI_STRIP_H + 1, -1);
    lv0->open = 1;
    g_open_depth = 1;

    /* Atomic zero-flicker switch: resize/render + move in place without ordering out lv0->wid */
    sui_render_level_locked(0);
    CGPoint pt = CGPointMake((CGFloat)(lv0->x * g_sui.scale_i), (CGFloat)(lv0->y * g_sui.scale_i));
    SLSMoveWindow(g_sui.cid, lv0->wid, &pt);
    if (!was_open) {
        SLSOrderWindow(g_sui.cid, lv0->wid, kCGSOrderAbove, 0);
        if (g_sui.cid != 0)
            (void)SLSAcquireInputGrab(g_sui.cid, lv0->wid, kSLSInputGrabDefault);
    } else if (is_scrub) {
        g_menu_switch_count++;
    }
    sui_render_leftbar_locked();
    fprintf(stderr, "SYSTEMUISERVER: %s menu idx=%d title='%s' rect=(%d,%d %dx%d) rows=%d\n",
            was_open ? "scrubbed" : "opened", idx, g_mb_titles[idx].title, lv0->x, lv0->y, lv0->w,
            lv0->h, lv0->row_count);
}

/* Live-refresh open app menu levels when the app publishes updated state (e.g., willOpen). */
static void sui_refresh_open_app_menus_locked(void) {
    if (g_open_depth <= 0 || g_active_menu_idx <= 0 || g_active_menu_idx >= g_mb_title_count)
        return;
    const sui_app_menu_entry_t *entry =
        sui_menu_store_find(&g_sui.app_menus, g_mb_active_pid, g_mb_active_app);
    if (!entry || entry->node_count == 0)
        return;

    for (int lvl = 0; lvl < g_open_depth; lvl++) {
        sui_menu_level_t *lv = &g_levels[lvl];
        int32_t matched_idx = -1;
        if (lv->menu_uid != 0) {
            for (uint32_t i = 0; i < entry->node_count; i++) {
                if (entry->nodes[i].uid == lv->menu_uid) {
                    matched_idx = (int32_t)i;
                    break;
                }
            }
        }
        if (matched_idx < 0 && lvl == 0 && g_mb_titles[g_active_menu_idx].node_idx >= 0) {
            matched_idx = g_mb_titles[g_active_menu_idx].node_idx;
        }
        if (matched_idx < 0) {
            if (lvl == 0)
                sui_close_menu_locked(0);
            else
                sui_close_levels_from_locked(lvl);
            break;
        }
        int prev_hover = lv->hover_row;
        int prev_child = lv->open_child_row;
        int prev_scroll = lv->scroll_y;
        int n = sui_populate_level_from_entry_locked(lv, entry, matched_idx);
        if (n <= 0)
            continue;
        lv->scroll_y = prev_scroll;
        lv->hover_row = (prev_hover >= 0 && prev_hover < lv->row_count &&
                         lv->rows[prev_hover].enabled && !lv->rows[prev_hover].is_sep)
                            ? prev_hover
                            : -1;
        lv->open_child_row =
            (prev_child >= 0 && prev_child < lv->row_count && lv->rows[prev_child].has_submenu)
                ? prev_child
                : -1;
        int anchor_x = lv->x;
        int anchor_y = lv->y;
        int flip_x = (lvl > 0) ? (g_levels[lvl - 1].x + 4) : -1;
        sui_compute_level_geometry_locked(lvl, anchor_x, anchor_y, flip_x);
        CGPoint pt =
            CGPointMake((CGFloat)(lv->x * g_sui.scale_i), (CGFloat)(lv->y * g_sui.scale_i));
        SLSMoveWindow(g_sui.cid, lv->wid, &pt);
        sui_render_level_locked(lvl);
    }
}

/* Dispatch activation for a leaf row: app-published items go over Mach IPC to the app's
 * main thread; synthetic Eden/fallback items fill out_* for sui_execute_menu_action. */
static void sui_prepare_row_activation_locked(int lvl, int row_idx, char *out_label, size_t lsz,
                                              char *out_sc, size_t scsz, int *out_menu_idx,
                                              int *out_is_sub, char *out_path, size_t pathsz,
                                              int *out_action_kind) {
    if (out_path && pathsz > 0)
        out_path[0] = '\0';
    if (out_action_kind)
        *out_action_kind = SUI_ROW_ACTION_NONE;
    if (lvl < 0 || lvl >= g_open_depth || row_idx < 0 || row_idx >= g_levels[lvl].row_count)
        return;
    const sui_menu_row_t *r = &g_levels[lvl].rows[row_idx];
    if (r->uid != 0) {
        const sui_app_menu_entry_t *entry =
            sui_menu_store_find(&g_sui.app_menus, g_mb_active_pid, g_mb_active_app);
        if (entry != NULL) {
            (void)sui_menu_store_send_activate(entry, r->uid);
            fprintf(stderr, "SYSTEMUISERVER: activated app menu item uid=%u title='%s'\n", r->uid,
                    r->label);
            return;
        }
    }
    *out_menu_idx = g_active_menu_idx;
    *out_is_sub = (lvl > 0) ? 1 : 0;
    snprintf(out_label, lsz, "%s", r->label);
    snprintf(out_sc, scsz, "%s", r->shortcut);
    if (out_path && pathsz > 0)
        snprintf(out_path, pathsz, "%s", r->action_path);
    if (out_action_kind)
        *out_action_kind = r->action_kind;
    fprintf(stderr, "SYSTEMUISERVER: activated synthetic menu item='%s'\n", out_label);
}

void sui_close_popover_locked(void) {
    uint32_t prev_pop = g_sui.active_popover;
    int had_pop = (prev_pop != SUI_POPOVER_NONE);
    int had_hover = (g_sui.hover_builtin != 0 || g_sui.hover_item_id != 0);
    if (!had_pop && !had_hover)
        return;
    g_sui.active_popover = SUI_POPOVER_NONE;
    g_sui.hover_builtin = 0;
    g_sui.hover_item_id = 0;
    if (had_pop && g_sui.popover_host != NULL && g_sui.ui_queue != NULL) {
        SUIPopoverHost *host = g_sui.popover_host;
        dispatch_async(g_sui.ui_queue, ^{
            SUIPopoverHostClose(host);
        });
    }
    sui_render_locked();
}

void sui_dismiss_all_locked(void) {
    uint32_t prev_pop = g_sui.active_popover;
    int any = (g_active_menu_idx >= 0 || g_open_depth > 0 || prev_pop != SUI_POPOVER_NONE);
    g_sui.hover_builtin = 0;
    g_sui.hover_item_id = 0;
    sui_close_menu_locked(0);
    if (prev_pop != SUI_POPOVER_NONE) {
        g_sui.active_popover = SUI_POPOVER_NONE;
        if (g_sui.popover_host != NULL && g_sui.ui_queue != NULL) {
            SUIPopoverHost *host = g_sui.popover_host;
            dispatch_async(g_sui.ui_queue, ^{
                SUIPopoverHostClose(host);
            });
        }
    }
    /* Always redraw and flush the top-bar strip so no gray highlight pill stays stuck on Esc. */
    sui_render_locked();
    if (any) {
        g_sui.dismiss_count++;
        sui_write_ready_locked();
    }
}

void sui_set_locked_locked(int locked) {
    bool want_locked = (locked != 0);
    if (g_sui.locked == want_locked)
        return;

    if (want_locked) {
        /* Set locked BEFORE dismissing so any reentrant open during dismissal is refused. */
        g_sui.locked = true;
        sui_dismiss_all_locked();
        if (g_sui.hud_osd != NULL)
            SUIHudOSDSetLocked(g_sui.hud_osd, true);
        if (g_leftbar_wid != 0 && g_sui.cid != 0)
            SLSOrderWindow(g_sui.cid, g_leftbar_wid, kCGSOrderOut, 0);
        SUIStatusStripSnapshot clean_snap;
        SUIStatusStripClientItem clients[SUI_MAX_CLIENT_ITEMS];
        sui_build_strip_snapshot_locked(&clean_snap, clients, true);
        if (g_sui.status_strip != NULL) {
            SUIStatusStripSetLocked(g_sui.status_strip, true, &clean_snap);
            SUIStatusStripLayout layout = SUIStatusStripGetLayout(g_sui.status_strip);
            if (layout.widthPt > 0.0)
                sui_sync_strip_layout_locked(&layout);
        }
        sui_write_ready_locked();
        fprintf(stderr, "SYSTEMUISERVER: shielded for lock screen (kept strip alive wid=%u)\n",
                (unsigned)SUIStatusStripGetWindowID(g_sui.status_strip));
    } else {
        g_sui.locked = false;
        if (g_sui.hud_osd != NULL)
            SUIHudOSDSetLocked(g_sui.hud_osd, false);
        sui_apply_window_materials_locked();
        SUIStatusStripSnapshot snap;
        SUIStatusStripClientItem clients[SUI_MAX_CLIENT_ITEMS];
        sui_build_strip_snapshot_locked(&snap, clients, false);
        if (g_sui.status_strip != NULL) {
            SUIStatusStripSetLocked(g_sui.status_strip, false, &snap);
            SUIStatusStripLayout layout = SUIStatusStripGetLayout(g_sui.status_strip);
            if (layout.widthPt > 0.0)
                sui_sync_strip_layout_locked(&layout);
        }
        if (g_leftbar_wid != 0 && g_sui.cid != 0) {
            sui_render_leftbar_locked();
            SLSOrderWindow(g_sui.cid, g_leftbar_wid, kCGSOrderAbove, 0);
        }
        sui_write_ready_locked();
        fprintf(
            stderr,
            "SYSTEMUISERVER: restored top bar after unlock (rendered before order-above wid=%u)\n",
            (unsigned)SUIStatusStripGetWindowID(g_sui.status_strip));
    }
}

/* ---- Click Delivery Worker ---- */

typedef struct sui_click_job {
    uint32_t item_id;
    mach_port_t cb_port;
    int sx, sy;
    char title[SUI_TITLE_MAX];
} sui_click_job_t;

static void *sui_click_worker(void *arg) {
    sui_click_job_t *job = (sui_click_job_t *)arg;
    if (!job)
        return NULL;
    sui_msg_clicked_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    msg.header.msgh_size = sizeof(msg);
    msg.header.msgh_remote_port = job->cb_port;
    msg.header.msgh_id = SUI_MSG_ITEM_CLICKED;
    msg.item_id = job->item_id;
    msg.screen_x = job->sx;
    msg.screen_y = job->sy;
    msg.click_count = 1;
    kern_return_t kr = mach_msg(&msg.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0,
                                MACH_PORT_NULL, 100, MACH_PORT_NULL);
    fprintf(stderr, "SYSTEMUISERVER: clicked NSStatusItem id=%u title='%s' at (%d,%d) kr=%d\n",
            job->item_id, job->title, job->sx, job->sy, (int)kr);
    if (kr == MACH_SEND_INVALID_DEST || kr == MACH_SEND_INVALID_RIGHT) {
        pthread_mutex_lock(&g_sui.lock);
        sui_reap_item_by_id_locked(job->item_id);
        pthread_mutex_unlock(&g_sui.lock);
    }
    if (job->cb_port != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), job->cb_port);
    free(job);
    return NULL;
}

static void sui_dispatch_item_click(uint32_t item_id, mach_port_t cb_port, const char *title,
                                    int sx, int sy) {
    if (item_id == 0 || cb_port == MACH_PORT_NULL)
        return;
    sui_click_job_t *job = (sui_click_job_t *)calloc(1, sizeof(sui_click_job_t));
    if (!job) {
        mach_port_deallocate(mach_task_self(), cb_port);
        return;
    }
    job->item_id = item_id;
    job->cb_port = cb_port;
    job->sx = sx;
    job->sy = sy;
    if (title)
        strncpy(job->title, title, SUI_TITLE_MAX - 1);
    pthread_t th;
    if (pthread_create(&th, NULL, sui_click_worker, job) == 0)
        pthread_detach(th);
    else
        sui_click_worker(job);
}

/* ---- com.apple.systemuiserver Mach IPC Server + MACH_NOTIFY_DEAD_NAME ---- */

static int sui_add_item_locked(mach_port_t cb_port, int32_t pid, float length, uint32_t visible,
                               const char *title, IOSurfaceRef icon_surface, uint32_t *out_id,
                               int32_t *out_x, int32_t *out_w) {
    int slot = -1;
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (!g_sui.items[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        if (cb_port != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), cb_port);
        return -1;
    }

    if (cb_port != MACH_PORT_NULL && g_sui.dead_port != MACH_PORT_NULL) {
        mach_port_t prev = MACH_PORT_NULL;
        kern_return_t nkr =
            mach_port_request_notification(mach_task_self(), cb_port, MACH_NOTIFY_DEAD_NAME, 0,
                                           g_sui.dead_port, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
        if (prev != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), prev);
        if (nkr == KERN_INVALID_ARGUMENT) {
            mach_port_deallocate(mach_task_self(), cb_port);
            return -1;
        }
    }

    sui_client_item_t *it = &g_sui.items[slot];
    memset(it, 0, sizeof(*it));
    it->used = 1;
    it->item_id = g_sui.next_item_id++;
    it->pid = pid;
    it->callback_port = cb_port;
    it->length = length;
    it->visible = visible ? 1u : 0u;
    it->icon_surface = icon_surface;
    it->icon_surface_id = icon_surface ? (uint32_t)IOSurfaceGetID(icon_surface) : 0u;
    if (title)
        strncpy(it->title, title, SUI_TITLE_MAX - 1);
    sui_render_locked();

    *out_id = it->item_id;
    *out_x = g_sui.strip_x + it->local_x;
    *out_w = it->local_w;
    fprintf(stderr, "SYSTEMUISERVER: added NSStatusItem id=%u pid=%d title='%s' sid=%u x=%d w=%d\n",
            it->item_id, it->pid, it->title, it->icon_surface_id, *out_x, *out_w);
    return 0;
}

static void sui_reap_item_by_id_locked(uint32_t item_id) {
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_sui.items[i].used && g_sui.items[i].item_id == item_id) {
            fprintf(stderr,
                    "SYSTEMUISERVER: reaped dead-send NSStatusItem id=%u pid=%d title='%s'\n",
                    g_sui.items[i].item_id, g_sui.items[i].pid, g_sui.items[i].title);
            if ((uint32_t)g_sui.hover_item_id == g_sui.items[i].item_id)
                g_sui.hover_item_id = 0;
            if (g_sui.items[i].callback_port != MACH_PORT_NULL) {
                mach_port_t prev = MACH_PORT_NULL;
                (void)mach_port_request_notification(mach_task_self(), g_sui.items[i].callback_port,
                                                     MACH_NOTIFY_DEAD_NAME, 0, MACH_PORT_NULL,
                                                     MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
                if (prev != MACH_PORT_NULL)
                    mach_port_deallocate(mach_task_self(), prev);
                mach_port_deallocate(mach_task_self(), g_sui.items[i].callback_port);
            }
            if (g_sui.items[i].icon_surface != NULL) {
                CFRelease(g_sui.items[i].icon_surface);
                g_sui.items[i].icon_surface = NULL;
            }
            memset(&g_sui.items[i], 0, sizeof(g_sui.items[i]));
            g_sui.dead_reap_count++;
            sui_render_locked();
            return;
        }
    }
}

static void sui_reap_dead_port_locked(mach_port_t dead_port) {
    int reaped = 0;
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_sui.items[i].used && g_sui.items[i].callback_port == dead_port) {
            fprintf(stderr, "SYSTEMUISERVER: reaped dead NSStatusItem id=%u pid=%d title='%s'\n",
                    g_sui.items[i].item_id, g_sui.items[i].pid, g_sui.items[i].title);
            if ((uint32_t)g_sui.hover_item_id == g_sui.items[i].item_id)
                g_sui.hover_item_id = 0;
            mach_port_deallocate(mach_task_self(), g_sui.items[i].callback_port);
            if (g_sui.items[i].icon_surface != NULL) {
                CFRelease(g_sui.items[i].icon_surface);
                g_sui.items[i].icon_surface = NULL;
            }
            memset(&g_sui.items[i], 0, sizeof(g_sui.items[i]));
            g_sui.dead_reap_count++;
            reaped++;
        }
    }
    mach_port_deallocate(mach_task_self(), dead_port);
    if (reaped > 0)
        sui_render_locked();
}

static int32_t sui_msg_sender_pid(const mach_msg_header_t *h, size_t buf_sz) {
    if (!h || h->msgh_size > buf_sz)
        return -1;
    mach_msg_size_t off = (h->msgh_size + 3u) & ~3u;
    if ((size_t)off + sizeof(mach_msg_audit_trailer_t) > buf_sz)
        return -1;
    const mach_msg_audit_trailer_t *tr =
        (const mach_msg_audit_trailer_t *)((const unsigned char *)h + off);
    if (tr->msgh_trailer_type != MACH_MSG_TRAILER_FORMAT_0 ||
        tr->msgh_trailer_size < sizeof(mach_msg_audit_trailer_t))
        return -1;
    /* Darwin audit_token_t layout: val[5] is sender PID */
    return (int32_t)tr->msgh_audit.val[5];
}

static void *sui_ipc_thread(void *arg) {
    mach_port_t svc = *(mach_port_t *)arg;
    mach_port_t pset = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &pset) != KERN_SUCCESS)
        return NULL;
    (void)mach_port_move_member(mach_task_self(), svc, pset);
    if (g_sui.dead_port != MACH_PORT_NULL)
        (void)mach_port_move_member(mach_task_self(), g_sui.dead_port, pset);

    const mach_msg_option_t rcv_opts = MACH_RCV_MSG | MACH_RCV_TIMEOUT |
                                       MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
                                       MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT);
    unsigned char buf[4096];
    while (!g_sui.stop) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        kern_return_t kr = mach_msg(h, rcv_opts, 0, sizeof(buf), pset, 200, MACH_PORT_NULL);
        if (kr == MACH_RCV_TIMED_OUT)
            continue;
        if (kr != KERN_SUCCESS)
            break;

        int32_t sender_pid = sui_msg_sender_pid(h, sizeof(buf));
        NSAutoreleasePool *ipc_pool = [[NSAutoreleasePool alloc] init];
        if (h->msgh_id == MACH_NOTIFY_DEAD_NAME) {
            mach_dead_name_notification_t *dn = (mach_dead_name_notification_t *)h;
            pthread_mutex_lock(&g_sui.lock);
            if (sui_menu_store_reap_dead_port(&g_sui.app_menus, dn->not_port) > 0) {
                sui_sync_menubar_titles_locked();
            }
            sui_reap_dead_port_locked(dn->not_port);
            pthread_mutex_unlock(&g_sui.lock);
        } else if (h->msgh_id == SUI_MSG_APP_MENU_PUBLISH) {
            sui_msg_app_menu_publish_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_APP_MENU_PUBLISH + 100;
            rep.status = -1;

            const sui_msg_app_menu_publish_req_t *req = NULL;
            if (sui_menu_validate_publish_msg(h, sizeof(buf), sender_pid, &req) == 0) {
                rep.generation = req->generation;
                char safe_app_name[SUI_MENU_APP_NAME_MAX];
                memcpy(safe_app_name, req->app_name, SUI_MENU_APP_NAME_MAX);
                safe_app_name[SUI_MENU_APP_NAME_MAX - 1] = '\0';

                const sui_app_menu_node_t *nodes =
                    (const sui_app_menu_node_t *)req->nodes_ool.address;
                pthread_mutex_lock(&g_sui.lock);
                rep.status = sui_menu_store_publish(&g_sui.app_menus, sender_pid, req->generation,
                                                    req->callback_port.name, g_sui.dead_port,
                                                    safe_app_name, nodes, req->node_count);
                if (rep.status == 0) {
                    int is_active = (sender_pid == g_mb_active_pid) ||
                                    (g_mb_active_pid <= 0 && safe_app_name[0] != '\0' &&
                                     strcasecmp(safe_app_name, g_mb_active_app) == 0);
                    if (is_active) {
                        sui_sync_menubar_titles_locked();
                        if (g_open_depth > 0)
                            sui_refresh_open_app_menus_locked();
                    }
                }
                pthread_mutex_unlock(&g_sui.lock);

                if (req->nodes_ool.address != NULL && req->nodes_ool.size > 0) {
                    (void)vm_deallocate(mach_task_self(), (vm_address_t)req->nodes_ool.address,
                                        (vm_size_t)req->nodes_ool.size);
                }
            } else {
                /* Safely clean up descriptors only if message is actually complex and sized. */
                if ((h->msgh_bits & MACH_MSGH_BITS_COMPLEX) != 0 &&
                    h->msgh_size >= sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t)) {
                    const mach_msg_body_t *body = (const mach_msg_body_t *)(h + 1);
                    const uint8_t *p = (const uint8_t *)(body + 1);
                    const uint8_t *end = (const uint8_t *)h +
                                         (h->msgh_size < sizeof(buf) ? h->msgh_size : sizeof(buf));
                    for (mach_msg_size_t di = 0; di < body->msgh_descriptor_count && di < 8; di++) {
                        if (p + sizeof(mach_msg_type_descriptor_t) > end)
                            break;
                        const mach_msg_type_descriptor_t *td =
                            (const mach_msg_type_descriptor_t *)p;
                        if (td->type == MACH_MSG_PORT_DESCRIPTOR &&
                            p + sizeof(mach_msg_port_descriptor_t) <= end) {
                            const mach_msg_port_descriptor_t *pd =
                                (const mach_msg_port_descriptor_t *)p;
                            if (pd->name != MACH_PORT_NULL)
                                mach_port_deallocate(mach_task_self(), pd->name);
                            p += sizeof(mach_msg_port_descriptor_t);
                        } else if (td->type == MACH_MSG_OOL_DESCRIPTOR &&
                                   p + sizeof(mach_msg_ool_descriptor_t) <= end) {
                            const mach_msg_ool_descriptor_t *od =
                                (const mach_msg_ool_descriptor_t *)p;
                            if (od->address != NULL && od->size > 0)
                                (void)vm_deallocate(mach_task_self(), (vm_address_t)od->address,
                                                    (vm_size_t)od->size);
                            p += sizeof(mach_msg_ool_descriptor_t);
                        } else {
                            break;
                        }
                    }
                }
            }
            if (rep.header.msgh_remote_port != MACH_PORT_NULL) {
                mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                         MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
            }
        } else if (h->msgh_id == SUI_MSG_APP_MENU_UNREGISTER) {
            sui_msg_app_menu_unreg_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_APP_MENU_UNREGISTER + 100;
            rep.status = -1;
            if (h->msgh_size >= sizeof(sui_msg_app_menu_unreg_req_t) && sender_pid > 0) {
                pthread_mutex_lock(&g_sui.lock);
                rep.status = sui_menu_store_unregister(&g_sui.app_menus, sender_pid);
                if (sender_pid == g_mb_active_pid) {
                    if (g_open_depth > 0)
                        sui_close_menu_locked(0);
                    sui_sync_menubar_titles_locked();
                }
                pthread_mutex_unlock(&g_sui.lock);
            }
            if (rep.header.msgh_remote_port != MACH_PORT_NULL) {
                mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                         MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
            }
        } else if (h->msgh_id == SUI_MSG_APP_MENU_QUERY_TREE) {
            sui_msg_app_menu_query_req_t *req = (sui_msg_app_menu_query_req_t *)h;
            sui_msg_app_menu_query_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits =
                MACH_MSGH_BITS_COMPLEX | MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_APP_MENU_QUERY_TREE + 100;
            rep.body.msgh_descriptor_count = 1;
            rep.nodes_ool.type = MACH_MSG_OOL_DESCRIPTOR;
            rep.nodes_ool.copy = MACH_MSG_VIRTUAL_COPY;
            rep.nodes_ool.deallocate = TRUE;
            rep.status = -1;

            sui_app_menu_node_t *copy_buf = NULL;
            vm_size_t copy_sz = 0;
            pthread_mutex_lock(&g_sui.lock);
            int32_t qpid = (req->pid > 0) ? req->pid : g_mb_active_pid;
            const sui_app_menu_entry_t *entry = sui_menu_store_find(
                &g_sui.app_menus, qpid, (req->pid > 0) ? NULL : g_mb_active_app);
            if (entry != NULL) {
                rep.status = 0;
                rep.active_pid = entry->pid;
                rep.generation = entry->generation;
                rep.node_count = entry->node_count;
                snprintf(rep.app_name, sizeof(rep.app_name), "%s", entry->app_name);
                if (entry->node_count > 0 && entry->nodes != NULL) {
                    copy_sz = (vm_size_t)entry->node_count * sizeof(sui_app_menu_node_t);
                    vm_address_t addr = 0;
                    if (vm_allocate(mach_task_self(), &addr, copy_sz, VM_FLAGS_ANYWHERE) ==
                        KERN_SUCCESS) {
                        copy_buf = (sui_app_menu_node_t *)addr;
                        memcpy(copy_buf, entry->nodes, copy_sz);
                        rep.nodes_ool.address = copy_buf;
                        rep.nodes_ool.size = (mach_msg_size_t)copy_sz;
                    }
                }
            }
            pthread_mutex_unlock(&g_sui.lock);
            if (mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                         MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL) != KERN_SUCCESS &&
                copy_buf != NULL) {
                (void)vm_deallocate(mach_task_self(), (vm_address_t)copy_buf, copy_sz);
            }
        } else if (h->msgh_id == SUI_MSG_ADD_ITEM || h->msgh_id == SUI_MSG_ADD_ITEM_EX) {
            sui_msg_add_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = h->msgh_id + 100;

            sui_msg_add_req_t *req = (sui_msg_add_req_t *)h;
            pthread_mutex_lock(&g_sui.lock);
            rep.status =
                sui_add_item_locked(req->callback_port.name, req->pid, req->length, req->visible,
                                    req->title, NULL, &rep.item_id, &rep.screen_x, &rep.screen_w);
            pthread_mutex_unlock(&g_sui.lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_ADD_ITEM_PORT) {
            sui_msg_add_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_ADD_ITEM_PORT + 100;

            sui_msg_add_port_req_t *req = (sui_msg_add_port_req_t *)h;
            IOSurfaceRef icon_surf = NULL;
            if ((h->msgh_bits & MACH_MSGH_BITS_COMPLEX) && req->body.msgh_descriptor_count >= 2 &&
                req->icon_surface_port.name != MACH_PORT_NULL) {
                icon_surf = IOSurfaceLookupFromMachPort(req->icon_surface_port.name);
                mach_port_deallocate(mach_task_self(), req->icon_surface_port.name);
            }
            pthread_mutex_lock(&g_sui.lock);
            rep.status = sui_add_item_locked(req->callback_port.name, req->pid, req->length,
                                             req->visible, req->title, icon_surf, &rep.item_id,
                                             &rep.screen_x, &rep.screen_w);
            pthread_mutex_unlock(&g_sui.lock);
            if (rep.status != 0 && icon_surf != NULL)
                CFRelease(icon_surf);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_UPDATE_ITEM || h->msgh_id == SUI_MSG_UPDATE_ITEM_EX) {
            sui_msg_update_req_t *req = (sui_msg_update_req_t *)h;
            sui_msg_update_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = h->msgh_id + 100;
            rep.status = -1;

            pthread_mutex_lock(&g_sui.lock);
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                if (g_sui.items[i].used && g_sui.items[i].item_id == req->item_id) {
                    g_sui.items[i].length = req->length;
                    g_sui.items[i].visible = req->visible ? 1u : 0u;
                    strncpy(g_sui.items[i].title, req->title, SUI_TITLE_MAX - 1);
                    g_sui.items[i].title[SUI_TITLE_MAX - 1] = '\0';
                    sui_render_locked();
                    rep.status = 0;
                    rep.screen_x = g_sui.strip_x + g_sui.items[i].local_x;
                    rep.screen_w = g_sui.items[i].local_w;
                    fprintf(
                        stderr, "SYSTEMUISERVER: updated NSStatusItem id=%u title='%s' x=%d w=%d\n",
                        g_sui.items[i].item_id, g_sui.items[i].title, rep.screen_x, rep.screen_w);
                    break;
                }
            }
            pthread_mutex_unlock(&g_sui.lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_UPDATE_ITEM_PORT) {
            sui_msg_update_port_req_t *req = (sui_msg_update_port_req_t *)h;
            sui_msg_update_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_UPDATE_ITEM_PORT + 100;
            rep.status = -1;

            IOSurfaceRef icon_surf = NULL;
            if ((h->msgh_bits & MACH_MSGH_BITS_COMPLEX) && req->body.msgh_descriptor_count >= 1 &&
                req->icon_surface_port.name != MACH_PORT_NULL) {
                icon_surf = IOSurfaceLookupFromMachPort(req->icon_surface_port.name);
                mach_port_deallocate(mach_task_self(), req->icon_surface_port.name);
            }

            pthread_mutex_lock(&g_sui.lock);
            int updated = 0;
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                if (g_sui.items[i].used && g_sui.items[i].item_id == req->item_id) {
                    g_sui.items[i].length = req->length;
                    g_sui.items[i].visible = req->visible ? 1u : 0u;
                    strncpy(g_sui.items[i].title, req->title, SUI_TITLE_MAX - 1);
                    g_sui.items[i].title[SUI_TITLE_MAX - 1] = '\0';
                    if (g_sui.items[i].icon_surface != NULL)
                        CFRelease(g_sui.items[i].icon_surface);
                    g_sui.items[i].icon_surface = icon_surf;
                    g_sui.items[i].icon_surface_id =
                        icon_surf ? (uint32_t)IOSurfaceGetID(icon_surf) : 0u;
                    updated = 1;
                    sui_render_locked();
                    rep.status = 0;
                    rep.screen_x = g_sui.strip_x + g_sui.items[i].local_x;
                    rep.screen_w = g_sui.items[i].local_w;
                    fprintf(
                        stderr, "SYSTEMUISERVER: updated NSStatusItem id=%u title='%s' x=%d w=%d\n",
                        g_sui.items[i].item_id, g_sui.items[i].title, rep.screen_x, rep.screen_w);
                    break;
                }
            }
            pthread_mutex_unlock(&g_sui.lock);
            if (!updated && icon_surf != NULL)
                CFRelease(icon_surf);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_REMOVE_ITEM) {
            sui_msg_remove_req_t *req = (sui_msg_remove_req_t *)h;
            sui_msg_remove_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_REMOVE_ITEM + 100;
            rep.status = -1;

            pthread_mutex_lock(&g_sui.lock);
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                if (g_sui.items[i].used && g_sui.items[i].item_id == req->item_id) {
                    if ((uint32_t)g_sui.hover_item_id == g_sui.items[i].item_id)
                        g_sui.hover_item_id = 0;
                    if (g_sui.items[i].callback_port != MACH_PORT_NULL) {
                        mach_port_t prev = MACH_PORT_NULL;
                        (void)mach_port_request_notification(
                            mach_task_self(), g_sui.items[i].callback_port, MACH_NOTIFY_DEAD_NAME,
                            0, MACH_PORT_NULL, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
                        if (prev != MACH_PORT_NULL)
                            mach_port_deallocate(mach_task_self(), prev);
                        mach_port_deallocate(mach_task_self(), g_sui.items[i].callback_port);
                    }
                    if (g_sui.items[i].icon_surface != NULL) {
                        CFRelease(g_sui.items[i].icon_surface);
                        g_sui.items[i].icon_surface = NULL;
                    }
                    memset(&g_sui.items[i], 0, sizeof(g_sui.items[i]));
                    sui_render_locked();
                    rep.status = 0;
                    break;
                }
            }
            pthread_mutex_unlock(&g_sui.lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_QUERY) {
            sui_refresh_system_status();
            sui_msg_query_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_QUERY + 100;

            pthread_mutex_lock(&g_sui.lock);
            rep.strip_x = g_sui.strip_x;
            rep.strip_w = g_sui.strip_w;
            rep.wifi_up = g_sui.wifi_up || g_sui.net_up;
            rep.audio_muted = g_sui.audio_muted;
            rep.audio_volume = g_sui.audio_vol;
            strncpy(rep.clock_str, g_sui.clock_str, sizeof(rep.clock_str) - 1);
            int order[SUI_MAX_CLIENT_ITEMS];
            int cnt = sui_collect_sorted_visible_items_locked(order);
            uint32_t n = 0;
            for (int k = 0; k < cnt; k++) {
                sui_client_item_t *it = &g_sui.items[order[k]];
                if (it->local_w <= 0)
                    continue;
                rep.item_ids[n] = it->item_id;
                rep.item_x[n] = g_sui.strip_x + it->local_x;
                rep.item_w[n] = it->local_w;
                strncpy(rep.item_titles[n], it->title, SUI_TITLE_MAX - 1);
                n++;
            }
            rep.item_count = n;
            pthread_mutex_unlock(&g_sui.lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_QUERY_EX) {
            sui_refresh_system_status();
            sui_msg_query_ex_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_QUERY_EX + 100;

            pthread_mutex_lock(&g_sui.lock);
            rep.strip_x = g_sui.strip_x;
            rep.strip_w = g_sui.strip_w;
            rep.dark_mode = g_sui.dark_mode;
            rep.active_popover = g_sui.active_popover;
            rep.wifi_up = g_sui.wifi_up;
            rep.net_up = g_sui.net_up;
            rep.wifi_rssi = g_sui.wifi_rssi;
            rep.audio_muted = g_sui.audio_muted;
            rep.audio_volume = g_sui.audio_vol;
            rep.dead_reap_count = g_sui.dead_reap_count;
            rep.theme_change_count = g_sui.theme_change_count;
            rep.audio_callback_count = g_sui.audio_callback_count;
            strncpy(rep.clock_str, g_sui.clock_str, sizeof(rep.clock_str) - 1);
            strncpy(rep.date_str, g_sui.date_str, sizeof(rep.date_str) - 1);
            strncpy(rep.tz_str, g_sui.tz_str, sizeof(rep.tz_str) - 1);
            strncpy(rep.ipv4_str, g_sui.ipv4_str, sizeof(rep.ipv4_str) - 1);
            strncpy(rep.dns_str, g_sui.dns_str, sizeof(rep.dns_str) - 1);
            strncpy(rep.wifi_ssid, g_sui.wifi_ssid, sizeof(rep.wifi_ssid) - 1);
            int order[SUI_MAX_CLIENT_ITEMS];
            int cnt = sui_collect_sorted_visible_items_locked(order);
            uint32_t n = 0;
            for (int k = 0; k < cnt; k++) {
                sui_client_item_t *it = &g_sui.items[order[k]];
                if (it->local_w <= 0)
                    continue;
                rep.item_ids[n] = it->item_id;
                rep.item_x[n] = g_sui.strip_x + it->local_x;
                rep.item_w[n] = it->local_w;
                rep.item_surface_ids[n] = it->icon_surface_id;
                strncpy(rep.item_titles[n], it->title, SUI_TITLE_MAX - 1);
                n++;
            }
            rep.item_count = n;
            pthread_mutex_unlock(&g_sui.lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_QUERY_UX) {
            sui_msg_query_ux_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_QUERY_UX + 100;

            pthread_mutex_lock(&g_sui.lock);
            sui_sync_menubar_titles_locked();
            rep.status = 0;
            rep.active_menu_idx = g_active_menu_idx;
            rep.active_submenu_row = (g_open_depth > 1) ? g_levels[0].open_child_row : -1;
            rep.active_popover = g_sui.active_popover;
            rep.open_surface_count = ((g_open_depth > 0) ? 1u : 0u) +
                                     ((g_sui.active_popover != SUI_POPOVER_NONE) ? 1u : 0u);
            rep.menu_switch_count = g_menu_switch_count;
            rep.menu_flicker_order_outs = g_menu_flicker_order_outs;
            rep.dismiss_count = g_sui.dismiss_count;
            rep.menubar_title_count = (uint32_t)g_mb_title_count;
            rep.menu_popup_x = g_levels[0].x;
            rep.menu_popup_y = g_levels[0].y;
            rep.menu_popup_w = g_levels[0].w;
            rep.menu_popup_h = g_levels[0].h;
            rep.submenu_popup_x = g_levels[1].x;
            rep.submenu_popup_y = g_levels[1].y;
            rep.submenu_popup_w = g_levels[1].w;
            rep.submenu_popup_h = g_levels[1].h;
            for (int i = 0; i < g_mb_title_count && i < SUI_MAX_MENUBAR_TITLES; i++) {
                rep.menubar_x[i] = g_mb_titles[i].x;
                rep.menubar_w[i] = g_mb_titles[i].w;
                strncpy(rep.menubar_titles[i], g_mb_titles[i].title, 31);
            }
            if (g_active_menu_idx >= 0 && g_active_menu_idx < g_mb_title_count)
                strncpy(rep.active_menu_title, g_mb_titles[g_active_menu_idx].title, 31);
            pthread_mutex_unlock(&g_sui.lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_DISPATCH_ACTION) {
            sui_msg_action_req_t *req = (sui_msg_action_req_t *)h;
            sui_msg_action_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_DISPATCH_ACTION + 100;
            rep.status = 0;

            if (req->action == SUI_ACT_CLICK_ITEM) {
                uint32_t hit_id = 0;
                mach_port_t cb = MACH_PORT_NULL;
                char title[SUI_TITLE_MAX] = "";
                int sx = 0, sy = SUI_STRIP_H / 2;
                pthread_mutex_lock(&g_sui.lock);
                if (g_sui.locked) {
                    rep.status = -1;
                } else {
                    sui_dismiss_all_locked();
                    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                        if (g_sui.items[i].used && g_sui.items[i].item_id == req->arg1 &&
                            g_sui.items[i].callback_port != MACH_PORT_NULL) {
                            if (mach_port_mod_refs(mach_task_self(), g_sui.items[i].callback_port,
                                                   MACH_PORT_RIGHT_SEND, 1) == KERN_SUCCESS) {
                                hit_id = g_sui.items[i].item_id;
                                cb = g_sui.items[i].callback_port;
                                strncpy(title, g_sui.items[i].title, SUI_TITLE_MAX - 1);
                                sx = g_sui.strip_x + g_sui.items[i].local_x +
                                     g_sui.items[i].local_w / 2;
                            }
                            break;
                        }
                    }
                }
                pthread_mutex_unlock(&g_sui.lock);
                if (hit_id != 0)
                    sui_dispatch_item_click(hit_id, cb, title, sx, sy);
                else
                    rep.status = -1;
            } else if (req->action == SUI_ACT_OPEN_POPOVER) {
                uint32_t kind = req->arg1;
                if (kind == SUI_POPOVER_NONE) {
                    if (g_sui.popover_host != NULL)
                        SUIPopoverHostClose(g_sui.popover_host);
                    pthread_mutex_lock(&g_sui.lock);
                    sui_close_popover_locked();
                    pthread_mutex_unlock(&g_sui.lock);
                } else if (SUIPopoverHostHasProvider(g_sui.popover_host, kind)) {
                    int allowed = 0;
                    int anchor_x = 0;
                    pthread_mutex_lock(&g_sui.lock);
                    if (!g_sui.locked) {
                        allowed = 1;
                        if (g_open_depth > 0)
                            sui_close_menu_locked(0);
                        anchor_x = sui_popover_anchor_x_locked(kind);
                    }
                    pthread_mutex_unlock(&g_sui.lock);
                    if (!allowed) {
                        rep.status = -1;
                    } else if (SUIPopoverHostOpen(g_sui.popover_host, kind, anchor_x)) {
                        int px = 0, py = 0, pw = 0, ph = 0;
                        SUIPopoverHostGetRectPt(g_sui.popover_host, &px, &py, &pw, &ph);
                        pthread_mutex_lock(&g_sui.lock);
                        g_sui.active_popover = kind;
                        g_sui.pop_x = px;
                        g_sui.pop_y = py;
                        g_sui.pop_w = pw;
                        g_sui.pop_h = ph;
                        sui_render_locked();
                        sui_write_ready_locked();
                        pthread_mutex_unlock(&g_sui.lock);
                    } else {
                        rep.status = -1;
                    }
                } else {
                    rep.status = -1;
                }
            } else if (req->action == SUI_ACT_CLOSE_POPOVER) {
                if (g_sui.popover_host != NULL)
                    SUIPopoverHostClose(g_sui.popover_host);
                pthread_mutex_lock(&g_sui.lock);
                sui_close_popover_locked();
                pthread_mutex_unlock(&g_sui.lock);
            } else if (req->action == SUI_ACT_TOGGLE_APPEARANCE) {
                int cur = g_sui.dark_mode;
                sui_apply_appearance_toggle(!cur);
            } else if (req->action == SUI_ACT_SET_VOLUME) {
                rep.status = sui_set_hal_volume(req->fval);
            } else if (req->action == SUI_ACT_SET_MUTE) {
                rep.status = sui_set_hal_mute(req->arg1 ? 1 : 0);
            } else if (req->action == SUI_ACT_REFRESH_NOW) {
                sui_refresh_system_status();
                if (g_sui.wifi_popover != NULL)
                    SUIWiFiPopoverTriggerRefreshAsync(g_sui.wifi_popover, false);
                if (g_sui.clock_popover != NULL)
                    (void)SUIClockPopoverRefreshTime(g_sui.clock_popover, false);
                int redraw_host = 0;
                pthread_mutex_lock(&g_sui.lock);
                sui_sync_menubar_titles_locked();
                sui_apply_window_materials_locked();
                sui_render_locked();
                if (g_sui.active_popover != SUI_POPOVER_NONE)
                    redraw_host = 1;
                if (g_open_depth > 0)
                    sui_render_menu_locked();
                if (g_open_depth > 1)
                    sui_render_submenu_locked();
                pthread_mutex_unlock(&g_sui.lock);
                if (redraw_host && g_sui.popover_host != NULL)
                    (void)SUIPopoverHostRedraw(g_sui.popover_host);
            } else if (req->action == SUI_ACT_OPEN_MENU) {
                pthread_mutex_lock(&g_sui.lock);
                if (g_sui.locked) {
                    rep.status = -1;
                } else {
                    sui_sync_menubar_titles_locked();
                    if ((int)req->arg1 >= 0 && (int)req->arg1 < g_mb_title_count)
                        sui_open_or_scrub_menu_locked((int)req->arg1, 0);
                    else
                        rep.status = -1;
                }
                pthread_mutex_unlock(&g_sui.lock);
            } else if (req->action == SUI_ACT_SCRUB_MENU) {
                pthread_mutex_lock(&g_sui.lock);
                if (g_sui.locked) {
                    rep.status = -1;
                } else {
                    sui_sync_menubar_titles_locked();
                    if ((int)req->arg1 >= 0 && (int)req->arg1 < g_mb_title_count)
                        sui_open_or_scrub_menu_locked((int)req->arg1, 1);
                    else
                        rep.status = -1;
                }
                pthread_mutex_unlock(&g_sui.lock);
            } else if (req->action == SUI_ACT_OPEN_SUBMENU) {
                pthread_mutex_lock(&g_sui.lock);
                if (!g_sui.locked && g_open_depth > 0 && (int)req->arg1 >= 0 &&
                    (int)req->arg1 < g_levels[0].row_count &&
                    g_levels[0].rows[req->arg1].has_submenu) {
                    sui_open_submenu_locked((int)req->arg1);
                } else {
                    rep.status = -1;
                }
                pthread_mutex_unlock(&g_sui.lock);
            } else if (req->action == SUI_ACT_DISMISS_ALL) {
                pthread_mutex_lock(&g_sui.lock);
                sui_dismiss_all_locked();
                pthread_mutex_unlock(&g_sui.lock);
            } else if (req->action == SUI_ACT_ACTIVATE_MENU_ROW) {
                char act_label[SUI_MENU_NODE_TITLE_MAX] = "";
                char act_shortcut[32] = "";
                char act_path[PATH_MAX] = "";
                int act_kind = SUI_ROW_ACTION_NONE;
                int act_menu = -1;
                int act_sub = 0;
                pthread_mutex_lock(&g_sui.lock);
                int row = (int)req->arg1;
                if (!g_sui.locked && g_open_depth > 0 && row >= 0 && row < g_levels[0].row_count &&
                    !g_levels[0].rows[row].is_sep && g_levels[0].rows[row].enabled &&
                    !g_levels[0].rows[row].has_submenu) {
                    sui_prepare_row_activation_locked(
                        0, row, act_label, sizeof(act_label), act_shortcut, sizeof(act_shortcut),
                        &act_menu, &act_sub, act_path, sizeof(act_path), &act_kind);
                    sui_close_menu_locked(1);
                } else {
                    rep.status = -1;
                }
                pthread_mutex_unlock(&g_sui.lock);
                if (act_menu >= 0 && act_label[0])
                    rep.status = sui_execute_menu_action(act_menu, act_label, act_shortcut, act_sub,
                                                         act_path, act_kind);
            } else {
                rep.status = -1;
            }

            pthread_mutex_lock(&g_sui.lock);
            rep.active_popover = g_sui.active_popover;
            rep.dark_mode = g_sui.dark_mode;
            rep.audio_muted = g_sui.audio_muted;
            rep.audio_volume = g_sui.audio_vol;
            pthread_mutex_unlock(&g_sui.lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }
        [ipc_pool release];
    }
    mach_port_destroy(mach_task_self(), pset);
    return NULL;
}

/* ---- Pointer & Keyboard HID Routing ---- */

static uint32_t sui_combine_buttons(uint64_t sid, uint32_t mask) {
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

static int sui_query_cursor(int *out_x, int *out_y) {
    if (g_sui.carender == MACH_PORT_NULL)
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
    u.req.header.msgh_remote_port = g_sui.carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;
    int rc = -1;
    if (mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, 200, MACH_PORT_NULL) == KERN_SUCCESS &&
        u.rep.status == 0) {
        int s = (g_sui.scale_i > 1) ? g_sui.scale_i : 1;
        *out_x = u.rep.cursor_x / s;
        *out_y = u.rep.cursor_y / s;
        g_rel_carry_x = 0.0;
        g_rel_carry_y = 0.0;
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static void sui_hid_cb_impl(IOHIDEventRef event) {
    if (!event || g_sui.locked)
        return;

    uint32_t etype = (uint32_t)IOHIDEventGetType(event);
    if (etype == kIOHIDEventTypeKeyboard) {
        if (g_sui.dispatching_synth_key)
            return;
        int64_t usage_page = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsagePage);
        int64_t usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        int64_t down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        static eden_hidd_fn_state_t s_sui_fn_state = {.fn_held = false, .fn_standard_fkeys = false};
        if (usage_page == EDEN_HID_PAGE_CONSUMER || usage_page == EDEN_HID_PAGE_APPLE_TOPCASE ||
            usage_page == EDEN_HID_PAGE_APPLE_VENDOR_KBD) {
            eden_hidd_media_action_t act = eden_hidd_fn_process_key(
                &s_sui_fn_state, 0, (uint16_t)usage_page, (uint16_t)usage, down != 0, NULL, NULL);
            if (act != EDEN_MEDIA_NONE) {
                sui_handle_media_key((int)act, down != 0);
                return;
            }
        }
        if (usage == 0xE1 || usage == 0xE5) {
            if (down != 0)
                g_kbd_mods |= 1u;
            else
                g_kbd_mods &= ~1u;
            return;
        }
        if (down == 0)
            return;
        if (g_sui.popover_host != NULL && SUIPopoverHostGetActiveKind(g_sui.popover_host) != 0) {
            if (SUIPopoverHostHandleKeyDown(g_sui.popover_host, (uint32_t)usage, g_kbd_mods))
                return;
            char utf8[4];
            if (sui_hid_usage_to_utf8((uint32_t)usage, g_kbd_mods, utf8) &&
                SUIPopoverHostHandleTextInput(g_sui.popover_host, utf8))
                return;
            if (usage == 0x29) {
                SUIPopoverHostClose(g_sui.popover_host);
                pthread_mutex_lock(&g_sui.lock);
                if (!g_sui.locked)
                    sui_dismiss_all_locked();
                pthread_mutex_unlock(&g_sui.lock);
            }
            return;
        }
        /* Keyboard navigation when a menu is open (exact macOS 26.0 behaviour) */
        char act_label[SUI_MENU_NODE_TITLE_MAX] = "";
        char act_shortcut[32] = "";
        char act_path[PATH_MAX] = "";
        int act_kind = SUI_ROW_ACTION_NONE;
        int act_menu_idx = -1;
        int act_is_sub = 0;
        pthread_mutex_lock(&g_sui.lock);
        if (!g_sui.locked && g_open_depth > 0) {
            sui_menu_level_t *top = &g_levels[g_open_depth - 1];
            if (usage == 0x29) { /* Escape: close one submenu level at a time */
                if (g_open_depth > 1)
                    sui_close_levels_from_locked(g_open_depth - 1);
                else
                    sui_close_menu_locked(1);
            } else if (usage == 0x51 || usage == 0x52) { /* Down / Up */
                int dir = (usage == 0x51) ? 1 : -1;
                int next = sui_step_enabled_row_locked(top, top->hover_row, dir);
                if (next >= 0) {
                    top->hover_row = next;
                    sui_ensure_row_visible_locked(top, next);
                    sui_render_level_locked(g_open_depth - 1);
                }
            } else if (usage == 0x4F) { /* Right */
                int hr = top->hover_row;
                if (hr >= 0 && hr < top->row_count && top->rows[hr].has_submenu &&
                    top->rows[hr].enabled) {
                    sui_open_child_level_locked(g_open_depth - 1, hr);
                    if (g_open_depth > 1) {
                        sui_menu_level_t *child = &g_levels[g_open_depth - 1];
                        int first = sui_first_enabled_row_locked(child);
                        if (first >= 0) {
                            child->hover_row = first;
                            sui_render_level_locked(g_open_depth - 1);
                        }
                    }
                } else if (g_mb_title_count > 1 && g_active_menu_idx >= 0) {
                    int next_idx = (g_active_menu_idx + 1) % g_mb_title_count;
                    sui_open_or_scrub_menu_locked(next_idx, 1);
                    if (g_open_depth > 0) {
                        int first = sui_first_enabled_row_locked(&g_levels[0]);
                        if (first >= 0) {
                            g_levels[0].hover_row = first;
                            sui_render_level_locked(0);
                        }
                    }
                }
            } else if (usage == 0x50) { /* Left */
                if (g_open_depth > 1) {
                    sui_close_levels_from_locked(g_open_depth - 1);
                } else if (g_mb_title_count > 1 && g_active_menu_idx >= 0) {
                    int prev_idx = (g_active_menu_idx - 1 + g_mb_title_count) % g_mb_title_count;
                    sui_open_or_scrub_menu_locked(prev_idx, 1);
                    if (g_open_depth > 0) {
                        int first = sui_first_enabled_row_locked(&g_levels[0]);
                        if (first >= 0) {
                            g_levels[0].hover_row = first;
                            sui_render_level_locked(0);
                        }
                    }
                }
            } else if (usage == 0x28 || usage == 0x58) { /* Return / Keypad Enter */
                int hr = top->hover_row;
                if (hr >= 0 && hr < top->row_count && !top->rows[hr].is_sep &&
                    top->rows[hr].enabled) {
                    if (top->rows[hr].has_submenu) {
                        sui_open_child_level_locked(g_open_depth - 1, hr);
                        if (g_open_depth > 1) {
                            sui_menu_level_t *child = &g_levels[g_open_depth - 1];
                            int first = sui_first_enabled_row_locked(child);
                            if (first >= 0) {
                                child->hover_row = first;
                                sui_render_level_locked(g_open_depth - 1);
                            }
                        }
                    } else {
                        sui_prepare_row_activation_locked(
                            g_open_depth - 1, hr, act_label, sizeof(act_label), act_shortcut,
                            sizeof(act_shortcut), &act_menu_idx, &act_is_sub, act_path,
                            sizeof(act_path), &act_kind);
                        sui_close_menu_locked(1);
                    }
                }
            }
        } else if (!g_sui.locked && usage == 0x29) {
            sui_dismiss_all_locked();
        }
        pthread_mutex_unlock(&g_sui.lock);
        if (act_menu_idx >= 0 && act_label[0])
            (void)sui_execute_menu_action(act_menu_idx, act_label, act_shortcut, act_is_sub,
                                          act_path, act_kind);
        return;
    }

    if (etype == kIOHIDEventTypeScroll) {
        double dy = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldScrollY);
        if (g_sui.popover_host != NULL && SUIPopoverHostGetActiveKind(g_sui.popover_host) != 0) {
            (void)SUIPopoverHostHandleScroll(g_sui.popover_host, (double)g_cur_x, (double)g_cur_y,
                                             dy);
            return;
        }
        pthread_mutex_lock(&g_sui.lock);
        if (!g_sui.locked && g_open_depth > 0) {
            for (int lvl = g_open_depth - 1; lvl >= 0; lvl--) {
                if (sui_point_in_level_locked(lvl, g_cur_x, g_cur_y) && g_levels[lvl].scrollable) {
                    sui_menu_level_t *lv = &g_levels[lvl];
                    int max_scroll = lv->content_h - (lv->h - 2 * SUI_MENU_SCROLL_BTN_H);
                    if (max_scroll < 0)
                        max_scroll = 0;
                    int next_scroll = lv->scroll_y - (int)llround(dy * 24.0);
                    if (next_scroll < 0)
                        next_scroll = 0;
                    if (next_scroll > max_scroll)
                        next_scroll = max_scroll;
                    if (next_scroll != lv->scroll_y) {
                        lv->scroll_y = next_scroll;
                        sui_render_level_locked(lvl);
                    }
                    break;
                }
            }
        }
        pthread_mutex_unlock(&g_sui.lock);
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
        int max_x = (g_sui.disp_w > 1) ? (g_sui.disp_w - 1) : 0;
        int max_y = (g_sui.disp_h > 1) ? (g_sui.disp_h - 1) : 0;
        g_cur_x = (int)llround(rx * (double)max_x);
        g_cur_y = (int)llround(ry * (double)max_y);
        g_rel_carry_x = 0.0;
        g_rel_carry_y = 0.0;
        if (g_cur_x < 0)
            g_cur_x = 0;
        if (g_cur_y < 0)
            g_cur_y = 0;
        if (g_cur_x > max_x)
            g_cur_x = max_x;
        if (g_cur_y > max_y)
            g_cur_y = max_y;
    } else if (rx != 0.0 || ry != 0.0) {
        /* Carry the fraction: at 2x a slow mouse moves half a point per event. */
        double sc = hm_clamp_scale(g_sui.scale);
        g_rel_carry_x += hm_px_to_pt(rx, sc);
        g_rel_carry_y += hm_px_to_pt(ry, sc);
        int dx = (int)trunc(g_rel_carry_x);
        int dy = (int)trunc(g_rel_carry_y);
        g_cur_x += dx;
        g_cur_y += dy;
        g_rel_carry_x -= (double)dx;
        g_rel_carry_y -= (double)dy;
        if (g_cur_x < 0) {
            g_cur_x = 0;
            g_rel_carry_x = 0.0;
        }
        if (g_cur_y < 0) {
            g_cur_y = 0;
            g_rel_carry_y = 0.0;
        }
        if (g_cur_x >= g_sui.disp_w) {
            g_cur_x = g_sui.disp_w - 1;
            g_rel_carry_x = 0.0;
        }
        if (g_cur_y >= g_sui.disp_h) {
            g_cur_y = g_sui.disp_h - 1;
            g_rel_carry_y = 0.0;
        }
    }
    uint32_t combined = sui_combine_buttons(sid, btn);
    int left_down = (combined & 1u) && !(g_prev_btn & 1u);
    int left_drag = (combined & 1u) && (g_prev_btn & 1u);
    int left_up = !(combined & 1u) && (g_prev_btn & 1u);
    int right_down = (combined & 2u) && !(g_prev_btn & 2u);
    g_prev_btn = combined;

    if (right_down) {
        if (g_sui.popover_host != NULL && SUIPopoverHostGetActiveKind(g_sui.popover_host) != 0)
            SUIPopoverHostClose(g_sui.popover_host);
        pthread_mutex_lock(&g_sui.lock);
        if (g_open_depth > 0 || g_sui.active_popover != SUI_POPOVER_NONE)
            sui_dismiss_all_locked();
        pthread_mutex_unlock(&g_sui.lock);
        return;
    }

    if (g_sui.popover_host != NULL && SUIPopoverHostGetActiveKind(g_sui.popover_host) != 0) {
        if (left_drag) {
            if (SUIPopoverHostHandlePointerMove(g_sui.popover_host, (double)g_cur_x,
                                                (double)g_cur_y, true))
                return;
        } else if (left_up) {
            if (SUIPopoverHostHandlePointerUp(g_sui.popover_host, (double)g_cur_x, (double)g_cur_y))
                return;
        } else if (!left_down) {
            if (SUIPopoverHostHandlePointerMove(g_sui.popover_host, (double)g_cur_x,
                                                (double)g_cur_y, false))
                return;
        }
    }

    if (left_up) {
        char act_label[SUI_MENU_NODE_TITLE_MAX] = "";
        char act_shortcut[32] = "";
        char act_path[PATH_MAX] = "";
        int act_kind = SUI_ROW_ACTION_NONE;
        int act_menu_idx = -1;
        int act_is_sub = 0;
        pthread_mutex_lock(&g_sui.lock);
        if (g_open_depth > 0) {
            int hit_lvl = -1;
            for (int lvl = g_open_depth - 1; lvl >= 0; lvl--) {
                if (sui_point_in_level_locked(lvl, g_cur_x, g_cur_y)) {
                    hit_lvl = lvl;
                    break;
                }
            }
            int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
            if (hit_lvl >= 0) {
                sui_menu_level_t *lv = &g_levels[hit_lvl];
                int r = sui_hit_level_row_locked(hit_lvl, g_cur_x, g_cur_y);
                if (r >= 0) {
                    if (!lv->rows[r].enabled) {
                        /* Disabled item: no-op and keep menu open (macOS 26.0 behaviour). */
                    } else if (lv->rows[r].has_submenu) {
                        sui_open_child_level_locked(hit_lvl, r);
                    } else {
                        sui_prepare_row_activation_locked(hit_lvl, r, act_label, sizeof(act_label),
                                                          act_shortcut, sizeof(act_shortcut),
                                                          &act_menu_idx, &act_is_sub, act_path,
                                                          sizeof(act_path), &act_kind);
                        sui_close_menu_locked(1);
                    }
                } else if (lv->scrollable) {
                    int ly = g_cur_y - lv->y;
                    int max_scroll = lv->content_h - (lv->h - 2 * SUI_MENU_SCROLL_BTN_H);
                    if (max_scroll < 0)
                        max_scroll = 0;
                    if (ly < SUI_MENU_SCROLL_BTN_H && lv->scroll_y > 0) {
                        lv->scroll_y -= SUI_MENU_ROW_H * 3;
                        if (lv->scroll_y < 0)
                            lv->scroll_y = 0;
                        sui_render_level_locked(hit_lvl);
                    } else if (ly >= lv->h - SUI_MENU_SCROLL_BTN_H && lv->scroll_y < max_scroll) {
                        lv->scroll_y += SUI_MENU_ROW_H * 3;
                        if (lv->scroll_y > max_scroll)
                            lv->scroll_y = max_scroll;
                        sui_render_level_locked(hit_lvl);
                    }
                }
            } else if (mb_idx >= 0 && mb_idx == g_menu_pressed_idx && g_menu_opened_on_down) {
                /* Click-release on the title that just opened the menu: keep menu open */
            } else if (mb_idx < 0 && g_menu_pressed_idx >= 0) {
                sui_close_menu_locked(1);
            }
            g_menu_pressed_idx = -1;
            g_menu_opened_on_down = 0;
        }
        pthread_mutex_unlock(&g_sui.lock);
        if (act_menu_idx >= 0 && act_label[0])
            (void)sui_execute_menu_action(act_menu_idx, act_label, act_shortcut, act_is_sub,
                                          act_path, act_kind);
        return;
    }

    if (!left_down) {
        pthread_mutex_lock(&g_sui.lock);
        if (g_open_depth > 0) {
            int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
            if (mb_idx >= 0 && mb_idx != g_active_menu_idx) {
                SUIMenuGrabStateOnExternalOpen(&g_menu_grab, mb_idx, true);
                sui_open_or_scrub_menu_locked(mb_idx, 1);
            } else {
                int hit_lvl = -1;
                for (int lvl = g_open_depth - 1; lvl >= 0; lvl--) {
                    if (sui_point_in_level_locked(lvl, g_cur_x, g_cur_y)) {
                        hit_lvl = lvl;
                        break;
                    }
                }
                if (hit_lvl >= 0) {
                    SUIMenuGrabStateClearHoverScrub(&g_menu_grab);
                    if (g_diag_active && hit_lvl > g_diag_level)
                        g_diag_active = 0;
                    sui_menu_level_t *lv = &g_levels[hit_lvl];
                    int r = sui_hit_level_row_locked(hit_lvl, g_cur_x, g_cur_y);
                    int eff_r = (r >= 0 && lv->rows[r].enabled) ? r : -1;
                    if (eff_r != lv->hover_row) {
                        if (g_diag_active && hit_lvl == g_diag_level &&
                            eff_r != lv->open_child_row &&
                            sui_point_in_diag_safe_zone_locked(g_cur_x, g_cur_y)) {
                            /* Diagonal safe-zone toward child submenu: keep submenu open ~200 ms */
                            sui_schedule_submenu_close_locked(hit_lvl, eff_r, 200);
                        } else {
                            g_diag_active = 0;
                            g_sub_timer_gen++;
                            lv->hover_row = eff_r;
                            if (eff_r >= 0 && lv->rows[eff_r].has_submenu) {
                                if (lv->open_child_row != eff_r) {
                                    if (g_open_depth > hit_lvl + 1)
                                        sui_close_levels_from_locked(hit_lvl + 1);
                                    sui_schedule_submenu_open_locked(hit_lvl, eff_r);
                                }
                            } else if (g_open_depth > hit_lvl + 1) {
                                sui_close_levels_from_locked(hit_lvl + 1);
                            }
                            sui_render_level_locked(hit_lvl);
                        }
                    }
                } else {
                    sui_menu_level_t *deep = &g_levels[g_open_depth - 1];
                    if (deep->hover_row >= 0) {
                        deep->hover_row = -1;
                        sui_render_level_locked(g_open_depth - 1);
                    }
                }
            }
            pthread_mutex_unlock(&g_sui.lock);
            return;
        }

        int new_hover = 0, new_builtin = 0;
        if (g_sui.status_strip != NULL) {
            SUIStatusStripHitResult hit =
                SUIStatusStripHitTest(g_sui.status_strip, (double)g_cur_x, (double)g_cur_y);
            if (hit.kind == SUI_STRIP_HIT_BUILTIN)
                new_builtin = (int)hit.builtinPopover;
            else if (hit.kind == SUI_STRIP_HIT_CLIENT_ITEM)
                new_hover = (int)hit.clientItemId;
        }
        if (new_hover != g_sui.hover_item_id || new_builtin != g_sui.hover_builtin) {
            g_sui.hover_item_id = new_hover;
            g_sui.hover_builtin = new_builtin;
            sui_render_locked();
        }
        pthread_mutex_unlock(&g_sui.lock);
        return;
    }

    int qx = g_cur_x, qy = g_cur_y;
    if (sui_query_cursor(&qx, &qy) == 0) {
        g_cur_x = qx;
        g_cur_y = qy;
    }

    {
        char act_label[SUI_MENU_NODE_TITLE_MAX] = "";
        char act_shortcut[32] = "";
        char act_path[PATH_MAX] = "";
        int act_kind = SUI_ROW_ACTION_NONE;
        int act_menu_idx = -1;
        int act_is_sub = 0;
        int menu_handled = 0;
        pthread_mutex_lock(&g_sui.lock);
        if (g_open_depth > 0) {
            int hit_lvl = -1;
            for (int lvl = g_open_depth - 1; lvl >= 0; lvl--) {
                if (sui_point_in_level_locked(lvl, g_cur_x, g_cur_y)) {
                    hit_lvl = lvl;
                    break;
                }
            }
            if (hit_lvl >= 0) {
                sui_menu_level_t *lv = &g_levels[hit_lvl];
                int r = sui_hit_level_row_locked(hit_lvl, g_cur_x, g_cur_y);
                if (r >= 0) {
                    if (!lv->rows[r].enabled) {
                        /* Disabled item click: keep menu open and do nothing. */
                    } else if (lv->rows[r].has_submenu) {
                        sui_open_child_level_locked(hit_lvl, r);
                    } else {
                        sui_prepare_row_activation_locked(hit_lvl, r, act_label, sizeof(act_label),
                                                          act_shortcut, sizeof(act_shortcut),
                                                          &act_menu_idx, &act_is_sub, act_path,
                                                          sizeof(act_path), &act_kind);
                        sui_close_menu_locked(1);
                    }
                } else if (lv->scrollable) {
                    int ly = g_cur_y - lv->y;
                    int max_scroll = lv->content_h - (lv->h - 2 * SUI_MENU_SCROLL_BTN_H);
                    if (max_scroll < 0)
                        max_scroll = 0;
                    if (ly < SUI_MENU_SCROLL_BTN_H && lv->scroll_y > 0) {
                        lv->scroll_y -= SUI_MENU_ROW_H * 3;
                        if (lv->scroll_y < 0)
                            lv->scroll_y = 0;
                        sui_render_level_locked(hit_lvl);
                    } else if (ly >= lv->h - SUI_MENU_SCROLL_BTN_H && lv->scroll_y < max_scroll) {
                        lv->scroll_y += SUI_MENU_ROW_H * 3;
                        if (lv->scroll_y > max_scroll)
                            lv->scroll_y = max_scroll;
                        sui_render_level_locked(hit_lvl);
                    }
                }
                menu_handled = 1;
            } else {
                int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
                uint64_t now_ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
                SUIMenuClickTarget target =
                    (mb_idx >= 0) ? SUI_MENU_CLICK_TITLE : SUI_MENU_CLICK_OUTSIDE;
                SUIMenuGrabAction act =
                    SUIMenuGrabStateOnMouseDown(&g_menu_grab, target, mb_idx, now_ns);
                if (act == SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB && mb_idx >= 0) {
                    g_menu_pressed_idx = mb_idx;
                    g_menu_opened_on_down = 1;
                    if (mb_idx != g_active_menu_idx)
                        sui_open_or_scrub_menu_locked(mb_idx, 1);
                    if (g_sui.cid != 0 && g_levels[0].wid != 0) {
                        (void)SLSAcquireInputGrab(g_sui.cid, g_levels[0].wid, kSLSInputGrabDefault);
                    }
                    menu_handled = 1;
                } else {
                    sui_close_menu_internal_locked(1, 1, 0);
                    if (mb_idx >= 0 || g_cur_y >= SUI_STRIP_H || g_cur_x < g_sui.strip_x)
                        menu_handled = 1;
                }
            }
        }
        pthread_mutex_unlock(&g_sui.lock);
        if (act_menu_idx >= 0 && act_label[0])
            (void)sui_execute_menu_action(act_menu_idx, act_label, act_shortcut, act_is_sub,
                                          act_path, act_kind);
        if (menu_handled)
            return;
    }

    if (g_cur_y < SUI_STRIP_H && g_cur_x < g_sui.strip_x) {
        pthread_mutex_lock(&g_sui.lock);
        if (!g_sui.locked) {
            sui_sync_menubar_titles_locked();
            int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
            uint64_t now_ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            if (mb_idx >= 0) {
                SUIMenuGrabAction act =
                    SUIMenuGrabStateOnMouseDown(&g_menu_grab, SUI_MENU_CLICK_TITLE, mb_idx, now_ns);
                if (act == SUI_MENU_GRAB_ACTION_OPEN_NEW) {
                    g_menu_pressed_idx = mb_idx;
                    g_menu_opened_on_down = 1;
                    sui_open_or_scrub_menu_locked(mb_idx, 0);
                }
            } else {
                (void)SUIMenuGrabStateOnMouseDown(&g_menu_grab, SUI_MENU_CLICK_OUTSIDE, -1, now_ns);
                if (g_sui.active_popover != SUI_POPOVER_NONE)
                    sui_dismiss_all_locked();
            }
        }
        pthread_mutex_unlock(&g_sui.lock);
        return;
    }

    /* Any non-menubar-title click while menus are closed consumes any pending
     * Order-B grab-dismiss record so it cannot affect a later title click. */
    pthread_mutex_lock(&g_sui.lock);
    (void)SUIMenuGrabStateOnMouseDown(&g_menu_grab, SUI_MENU_CLICK_OUTSIDE, -1,
                                      clock_gettime_nsec_np(CLOCK_UPTIME_RAW));
    pthread_mutex_unlock(&g_sui.lock);

    if (g_sui.popover_host != NULL && SUIPopoverHostGetActiveKind(g_sui.popover_host) != 0) {
        if (SUIPopoverHostHandlePointerDown(g_sui.popover_host, (double)g_cur_x, (double)g_cur_y))
            return;
        if (g_cur_y >= SUI_STRIP_H) {
            SUIPopoverHostClose(g_sui.popover_host);
            return;
        }
    }

    if (g_cur_y >= SUI_STRIP_H || g_cur_x < g_sui.strip_x)
        return;

    uint32_t hit_id = 0;
    mach_port_t cb_port = MACH_PORT_NULL;
    char hit_title[SUI_TITLE_MAX] = "";
    uint32_t target_pop = SUI_POPOVER_NONE;
    int close_only = 0;

    pthread_mutex_lock(&g_sui.lock);
    if (g_sui.locked) {
        pthread_mutex_unlock(&g_sui.lock);
        return;
    }
    SUIStatusStripHitResult hit;
    memset(&hit, 0, sizeof(hit));
    if (g_sui.status_strip != NULL)
        hit = SUIStatusStripHitTest(g_sui.status_strip, (double)g_cur_x, (double)g_cur_y);

    if (hit.kind == SUI_STRIP_HIT_BUILTIN) {
        if (g_sui.active_popover == hit.builtinPopover)
            close_only = 1;
        else
            target_pop = hit.builtinPopover;
    } else if (hit.kind == SUI_STRIP_HIT_CLIENT_ITEM) {
        sui_dismiss_all_locked();
        for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
            sui_client_item_t *it = &g_sui.items[i];
            if (!it->used || !it->visible || it->item_id != hit.clientItemId)
                continue;
            if (it->callback_port != MACH_PORT_NULL &&
                mach_port_mod_refs(mach_task_self(), it->callback_port, MACH_PORT_RIGHT_SEND, 1) ==
                    KERN_SUCCESS) {
                hit_id = it->item_id;
                cb_port = it->callback_port;
                strncpy(hit_title, it->title, SUI_TITLE_MAX - 1);
            }
            break;
        }
    } else {
        sui_dismiss_all_locked();
    }
    if (close_only) {
        if (SUIPopoverHostHasProvider(g_sui.popover_host, g_sui.active_popover)) {
            pthread_mutex_unlock(&g_sui.lock);
            SUIPopoverHostClose(g_sui.popover_host);
            return;
        }
        sui_close_popover_locked();
    }
    pthread_mutex_unlock(&g_sui.lock);

    if (target_pop != SUI_POPOVER_NONE) {
        if (SUIPopoverHostHasProvider(g_sui.popover_host, target_pop)) {
            int anchor_x = 0;
            int allowed = 0;
            pthread_mutex_lock(&g_sui.lock);
            if (!g_sui.locked) {
                allowed = 1;
                if (g_open_depth > 0)
                    sui_close_menu_locked(0);
                anchor_x = sui_popover_anchor_x_locked(target_pop);
            }
            pthread_mutex_unlock(&g_sui.lock);
            if (allowed && SUIPopoverHostOpen(g_sui.popover_host, target_pop, anchor_x)) {
                int px = 0, py = 0, pw = 0, ph = 0;
                SUIPopoverHostGetRectPt(g_sui.popover_host, &px, &py, &pw, &ph);
                pthread_mutex_lock(&g_sui.lock);
                g_sui.active_popover = target_pop;
                g_sui.pop_x = px;
                g_sui.pop_y = py;
                g_sui.pop_w = pw;
                g_sui.pop_h = ph;
                sui_render_locked();
                sui_write_ready_locked();
                pthread_mutex_unlock(&g_sui.lock);
            }
        }
        return;
    }
    if (hit_id != 0 && cb_port != MACH_PORT_NULL)
        sui_dispatch_item_click(hit_id, cb_port, hit_title, g_cur_x, g_cur_y);
}

static void sui_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)target;
    (void)refcon;
    (void)sender;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    sui_hid_cb_impl(event);
    [pool release];
}

/* Dynamically reflow strip, popovers, and menus whenever SkyLight display
 * resolution or HiDPI backing scale changes (e.g., Displays -> Apply Mode). */
static int sui_sync_display_geometry_locked(int new_w_px, int new_h_px, double new_scale) {
    if (new_w_px <= 0 || new_h_px <= 0)
        return 0;
    double clamped_scale = hm_clamp_scale(new_scale);
    int new_scale_i = (int)llround(clamped_scale);
    if (new_w_px == g_sui.disp_w_px && new_h_px == g_sui.disp_h_px &&
        fabs(clamped_scale - g_sui.scale) < 1e-4)
        return 0;

    int scale_changed = (fabs(clamped_scale - g_sui.scale) >= 1e-4);
    g_sui.disp_w_px = new_w_px;
    g_sui.disp_h_px = new_h_px;
    g_sui.scale = clamped_scale;
    g_sui.scale_i = new_scale_i;
    g_sui.disp_w = (int)llround(hm_px_to_pt((double)g_sui.disp_w_px, g_sui.scale));
    g_sui.disp_h = (int)llround(hm_px_to_pt((double)g_sui.disp_h_px, g_sui.scale));

    sui_dismiss_all_locked();

    if (g_sui.status_strip != NULL)
        (void)SUIStatusStripSetDisplayMetrics(g_sui.status_strip, (double)g_sui.disp_w,
                                              g_sui.scale);

    if (scale_changed) {
        /* Force leftbar & menu surfaces to reallocate at the new scale on next render */
        g_leftbar_surf_w = 0;
        g_leftbar_surf_h = 0;
        for (int i = 0; i < SUI_MAX_MENU_DEPTH; i++) {
            g_levels[i].surf_w = 0;
            g_levels[i].surf_h = 0;
        }
        sui_gfx_reload_fonts_locked();
        sui_invalidate_sym_cache_locked();
        sui_apply_window_materials_locked();
        sui_sync_menubar_titles_locked();
    }

    sui_render_locked();

    fprintf(stderr,
            "SYSTEMUISERVER: display geometry updated %dx%d@%.1fx -> logical=%dx%d strip=(%d,%d)\n",
            g_sui.disp_w_px, g_sui.disp_h_px, g_sui.scale, g_sui.disp_w, g_sui.disp_h,
            g_sui.strip_x, g_sui.strip_w);
    return 1;
}

static void sui_sound_state_changed_cb(void *ctx, uint32_t deviceId, float volume, bool muted,
                                       bool stripRedrawNeeded) {
    (void)ctx;
    pthread_mutex_lock(&g_sui.lock);
    if (deviceId != 0)
        g_sui.audio_dev = (AudioDeviceID)deviceId;
    g_sui.audio_vol = volume;
    g_sui.audio_muted = muted ? 1 : 0;
    if (stripRedrawNeeded)
        sui_render_locked();
    else
        sui_write_ready_locked();
    pthread_mutex_unlock(&g_sui.lock);
}

static void sui_wifi_state_changed_cb(void *ctx, const SUIWiFiSnapshot *snap) {
    (void)ctx;
    if (!snap)
        return;
    pthread_mutex_lock(&g_sui.lock);
    int new_wifi = (snap->hasHardware && snap->powerOn) ? 1 : 0;
    int new_net = (snap->ethernet.active || snap->connected) ? 1 : 0;
    int strip_changed = (g_sui.wifi_up != new_wifi || g_sui.net_up != new_net);
    g_sui.wifi_up = new_wifi;
    g_sui.net_up = new_net;
    g_sui.wifi_rssi = snap->connected ? snap->connectedRssi : 0;
    strncpy(g_sui.wifi_ssid, snap->connected ? snap->connectedSsid : "",
            sizeof(g_sui.wifi_ssid) - 1);
    g_sui.wifi_ssid[sizeof(g_sui.wifi_ssid) - 1] = '\0';
    if (snap->connected && snap->wifiIpv4[0] != '\0') {
        strncpy(g_sui.ipv4_str, snap->wifiIpv4, sizeof(g_sui.ipv4_str) - 1);
    } else if (snap->ethernet.active && snap->ethernet.ipv4[0] != '\0') {
        strncpy(g_sui.ipv4_str, snap->ethernet.ipv4, sizeof(g_sui.ipv4_str) - 1);
    } else {
        strncpy(g_sui.ipv4_str, "Not Connected", sizeof(g_sui.ipv4_str) - 1);
    }
    g_sui.ipv4_str[sizeof(g_sui.ipv4_str) - 1] = '\0';
    if (snap->ethernet.ifName[0] != '\0') {
        strncpy(g_sui.if_name, snap->ethernet.ifName, sizeof(g_sui.if_name) - 1);
        g_sui.if_name[sizeof(g_sui.if_name) - 1] = '\0';
    }
    if (snap->ethernet.dns[0] != '\0') {
        strncpy(g_sui.dns_str, snap->ethernet.dns, sizeof(g_sui.dns_str) - 1);
        g_sui.dns_str[sizeof(g_sui.dns_str) - 1] = '\0';
    }
    if (strip_changed)
        sui_render_locked();
    else
        sui_write_ready_locked();
    pthread_mutex_unlock(&g_sui.lock);
}

static void sui_popover_host_dismissed_cb(uint32_t closedKind, HSUIOverlayDismissReason reason,
                                          void *userCtx) {
    (void)reason;
    (void)userCtx;
    pthread_mutex_lock(&g_sui.lock);
    if (g_sui.active_popover == closedKind) {
        g_sui.active_popover = SUI_POPOVER_NONE;
        g_sui.hover_builtin = 0;
        g_sui.dismiss_count++;
        sui_render_locked();
        sui_write_ready_locked();
    }
    pthread_mutex_unlock(&g_sui.lock);
}

static void sui_popover_host_lock_state_cb(bool locked, void *userCtx) {
    (void)userCtx;
    pthread_mutex_lock(&g_sui.lock);
    sui_set_locked_locked(locked ? 1 : 0);
    pthread_mutex_unlock(&g_sui.lock);
}

static int sui_popover_anchor_x_locked(uint32_t kind) {
    int anchor_x = g_sui.strip_x + g_sui.clock_x + g_sui.clock_w / 2;
    if (kind == SUI_POPOVER_SOUND)
        anchor_x = g_sui.strip_x + g_sui.vol_x + g_sui.vol_w / 2;
    else if (kind == SUI_POPOVER_NETWORK)
        anchor_x = g_sui.strip_x + g_sui.wifi_x + g_sui.wifi_w / 2;
    else if (kind == SUI_POPOVER_APPEARANCE)
        anchor_x = g_sui.strip_x + g_sui.theme_x + g_sui.theme_w / 2;
    else if (kind == SUI_POPOVER_POWER_CONFIRM)
        anchor_x = g_sui.disp_w / 2;
    return anchor_x;
}

static bool sui_hid_usage_to_utf8(uint32_t usage, uint32_t mods, char out[4]) {
    bool shift = (mods & 1u) != 0;
    char ch = 0;
    if (usage >= 0x04 && usage <= 0x1D) {
        ch = (char)((shift ? 'A' : 'a') + (int)(usage - 0x04));
    } else if (usage >= 0x1E && usage <= 0x26) {
        static const char kShiftDigits[] = "!@#$%^&*(";
        ch = shift ? kShiftDigits[usage - 0x1E] : (char)('1' + (int)(usage - 0x1E));
    } else if (usage == 0x27) {
        ch = shift ? ')' : '0';
    } else if (usage == 0x2C) {
        ch = ' ';
    } else if (usage == 0x2D) {
        ch = shift ? '_' : '-';
    } else if (usage == 0x2E) {
        ch = shift ? '+' : '=';
    } else if (usage == 0x2F) {
        ch = shift ? '{' : '[';
    } else if (usage == 0x30) {
        ch = shift ? '}' : ']';
    } else if (usage == 0x31) {
        ch = shift ? '|' : '\\';
    } else if (usage == 0x33) {
        ch = shift ? ':' : ';';
    } else if (usage == 0x34) {
        ch = shift ? '"' : '\'';
    } else if (usage == 0x35) {
        ch = shift ? '~' : '`';
    } else if (usage == 0x36) {
        ch = shift ? '<' : ',';
    } else if (usage == 0x37) {
        ch = shift ? '>' : '.';
    } else if (usage == 0x38) {
        ch = shift ? '?' : '/';
    }
    if (ch == 0)
        return false;
    out[0] = ch;
    out[1] = '\0';
    return true;
}

int sui_server_bootstrap_windows(void) {
    /* Wait (bounded up to 90s, 200ms backoff, returning immediately on first valid display)
     * for SkyLightServer to publish live display dimensions on slow amd64 TCG cold boots
     * (P1-LIVE-35 / QA-69), adding 0ms latency on fast arm64 HVF boots. */
    int disp_ready = 0;
    for (int attempt = 0; attempt < 450 && !g_sui.stop; attempt++) {
        int q_w = 0, q_h = 0;
        double q_scale = 1.0;
        if (sui_query_display_geometry(&q_w, &q_h, &q_scale) == 0 && q_w > 0 && q_h > 0) {
            g_sui.disp_w_px = q_w;
            g_sui.disp_h_px = q_h;
            g_sui.scale = q_scale;
            disp_ready = 1;
            break;
        }
        if (attempt > 0 && (attempt % 25) == 0)
            (void)sui_refresh_carender_port();
        usleep(200000);
    }
    if (!disp_ready) {
        double backing_scale = 1.0;
        if (SLSGetDisplayBackingScaleFactor(0, &backing_scale) == kSLSErrorSuccess &&
            backing_scale >= 1.0)
            g_sui.scale = hm_clamp_scale(backing_scale);
        else
            g_sui.scale = hm_clamp_scale(1.0);
        fprintf(stderr, "SYSTEMUISERVER: display query timed out; falling back to %dx%d@%.1fx\n",
                g_sui.disp_w_px, g_sui.disp_h_px, g_sui.scale);
    }
    g_sui.scale_i = (int)llround(g_sui.scale);

    /* Keep all internal layout & hit-test coordinates in logical points;
     * scale to physical pixels at the SkyLight window/shape/move/flush boundary. */
    g_sui.disp_w = (int)llround(hm_px_to_pt((double)g_sui.disp_w_px, g_sui.scale));
    g_sui.disp_h = (int)llround(hm_px_to_pt((double)g_sui.disp_h_px, g_sui.scale));

    /* Wait for SkyLight connection (bounded up to 30s = 150 * 200ms for slow TCG boots). */
    for (int attempt = 0; attempt < 150 && !g_sui.stop; attempt++) {
        g_sui.cid = SLSMainConnectionID();
        if (g_sui.cid != 0)
            break;
        usleep(200000);
    }
    if (g_sui.cid == 0) {
        fprintf(stderr, "SYSTEMUISERVER: SLSMainConnectionID failed; exiting\n");
        return 1;
    }

    /* Initialize CoreGraphics / CoreText / CoreUI and load initial Harmony theme before
     * creating the dynamic status strip and popover host. */
    sui_gfx_init();
    {
        int init_dark = 0;
        uint32_t fam = CUIHarmonyThemeFamilyModern, acc = CUIHarmonyAccentTeal, blur = 0;
        (void)sui_sync_harmony_prefs(-1, &init_dark, &fam, &acc, &blur);
        g_sui.dark_mode = init_dark;
        g_sui.last_sls_dark = init_dark;
        g_sui.harmony_family = fam;
        g_sui.harmony_accent = acc;
        g_sui.harmony_blur = blur;
        HSUITheme init_theme;
        memset(&init_theme, 0, sizeof(init_theme));
        if (HSUIThemeLoadFor((CUIHarmonyThemeFamily)fam,
                             init_dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                             (CUIHarmonyAccent)acc, blur != 0, false, &init_theme)) {
            g_sui.hsui_theme = init_theme;
            g_sui.hsui_theme_valid = true;
        }
    }

    /* Create dynamic-width status strip backed by HarmonyShellUI HSUISurfaceWindow. */
    {
        SUIStatusStripConfig strip_cfg;
        memset(&strip_cfg, 0, sizeof(strip_cfg));
        strip_cfg.displayWidthPt = (double)g_sui.disp_w;
        strip_cfg.heightPt = (double)SUI_STRIP_H;
        strip_cfg.backingScale = g_sui.scale;
        strip_cfg.windowLevel = 26;
        strip_cfg.initialTheme = g_sui.hsui_theme_valid ? &g_sui.hsui_theme : NULL;
        strip_cfg.windowOps = NULL;
        for (int attempt = 0; attempt < 25 && !g_sui.stop; attempt++) {
            g_sui.status_strip = SUIStatusStripCreate(&strip_cfg);
            if (g_sui.status_strip != NULL)
                break;
            usleep(200000);
        }
        if (g_sui.status_strip == NULL) {
            fprintf(stderr, "SYSTEMUISERVER: SUIStatusStripCreate failed; exiting\n");
            return 1;
        }
        uint32_t strip_wid = SUIStatusStripGetWindowID(g_sui.status_strip);
        if (strip_wid != 0) {
            sui_sls_set_attrs(strip_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_MENUBAR_EXTRA, 26, 1);
            sui_sls_set_attrs(strip_wid, CA_WIN_ATTR_OPAQUE, 26, 0);
        }
        (void)SUIStatusStripOrderAbove(g_sui.status_strip);
    }

    /* Create left menu bar window (level 26, ordered above) + level-0 menu dropdown window */
    {
        int lb_w = (g_sui.strip_x > 0) ? g_sui.strip_x : g_sui.disp_w;
        if (lb_w < 200)
            lb_w = 200;
        CGRect lbR = CGRectMake(0, 0, lb_w * g_sui.scale_i, SUI_STRIP_H * g_sui.scale_i);
        CGSRegionRef lbrgn = NULL;
        if (SLSNewRegionWithRect(&lbR, &lbrgn) == kSLSErrorSuccess && lbrgn) {
            if (SLSNewWindow(g_sui.cid, 2, 0.0f, 0.0f, lbrgn, &g_leftbar_wid) == kSLSErrorSuccess &&
                g_leftbar_wid != 0) {
                sui_sls_set_attrs(g_leftbar_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_MENUBAR_EXTRA, 26,
                                  1);
                sui_sls_set_attrs(g_leftbar_wid, CA_WIN_ATTR_OPAQUE, 26, 0);
                SLSOrderWindow(g_sui.cid, g_leftbar_wid, kCGSOrderAbove, 0);
            }
            SLSReleaseRegion(lbrgn);
        }
        (void)sui_ensure_level_window_locked(0);
    }

    /* Initialize HarmonyShellUI popover host with SkyLight's stateful lock-shield
     * topic and modal input-grab dismissal topic. */
    {
        SUIPopoverHostConfig hcfg;
        memset(&hcfg, 0, sizeof(hcfg));
        hcfg.callbackQueue = g_sui.ui_queue;
        hcfg.shieldStateTopic = CA_SHIELD_STATE_NOTIFY_NAME;
        hcfg.inputGrabDismissedTopic = CA_INPUT_GRAB_DISMISSED_NOTIFY_NAME;
        hcfg.backingScale = g_sui.scale;
        hcfg.displayWidthPt = g_sui.disp_w;
        hcfg.menubarHeightPt = SUI_STRIP_H;
        hcfg.initialTheme = g_sui.hsui_theme_valid ? &g_sui.hsui_theme : NULL;
        hcfg.onDismissed = sui_popover_host_dismissed_cb;
        hcfg.onDismissedCtx = NULL;
        hcfg.onLockStateChanged = sui_popover_host_lock_state_cb;
        hcfg.onLockStateChangedCtx = NULL;
        g_sui.popover_host = SUIPopoverHostCreate(&hcfg);
        if (g_sui.popover_host) {
            SUISoundBackendOps sops;
            memset(&sops, 0, sizeof(sops));
            sops.onStateChanged = sui_sound_state_changed_cb;
            SUISoundPopoverConfig scfg;
            memset(&scfg, 0, sizeof(scfg));
            scfg.backend = &sops;
            scfg.initialVolume = g_sui.audio_vol;
            scfg.initialMuted = (g_sui.audio_muted != 0);
            scfg.initialDeviceId = (uint32_t)g_sui.audio_dev;
            g_sui.sound_popover = SUISoundPopoverCreate(&scfg);
            if (g_sui.sound_popover) {
                SUIPopoverProvider sprov = SUISoundPopoverMakeProvider(g_sui.sound_popover);
                SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_SOUND, &sprov);
            }

            SUIWiFiBackendOps wops;
            memset(&wops, 0, sizeof(wops));
            wops.onStateChanged = sui_wifi_state_changed_cb;
            SUIWiFiPopoverConfig wcfg;
            memset(&wcfg, 0, sizeof(wcfg));
            wcfg.backend = &wops;
            g_sui.wifi_popover = SUIWiFiPopoverCreate(&wcfg);
            if (g_sui.wifi_popover) {
                SUIPopoverProvider wprov = SUIWiFiPopoverMakeProvider(g_sui.wifi_popover);
                SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_NETWORK, &wprov);
            }

            SUIClockPopoverConfig ccfg;
            memset(&ccfg, 0, sizeof(ccfg));
            g_sui.clock_popover = SUIClockPopoverCreate(&ccfg);
            if (g_sui.clock_popover) {
                SUIPopoverProvider cprov = SUIClockPopoverMakeProvider(g_sui.clock_popover);
                SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_CLOCK, &cprov);
            }

            SUIAppearancePopoverConfig acfg;
            memset(&acfg, 0, sizeof(acfg));
            acfg.initialDark = (g_sui.dark_mode != 0);
            acfg.initialFamily = g_sui.harmony_family;
            acfg.initialBlur = (g_sui.harmony_blur != 0);
            g_sui.appearance_popover = SUIAppearancePopoverCreate(&acfg);
            if (g_sui.appearance_popover) {
                SUIPopoverProvider aprov =
                    SUIAppearancePopoverMakeProvider(g_sui.appearance_popover);
                SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_APPEARANCE, &aprov);
            }

            SUIConfirmBackendOps confirm_ops;
            memset(&confirm_ops, 0, sizeof(confirm_ops));
            confirm_ops.onConfirm = sui_confirm_backend_on_confirm;
            SUIConfirmPopoverConfig confirm_cfg;
            memset(&confirm_cfg, 0, sizeof(confirm_cfg));
            confirm_cfg.backend = &confirm_ops;
            confirm_cfg.initialAction = SUI_CONFIRM_SHUTDOWN;
            g_confirm_popover = SUIConfirmPopoverCreate(&confirm_cfg);
            if (g_confirm_popover) {
                SUIPopoverProvider pprov = SUIConfirmPopoverMakeProvider(g_confirm_popover);
                SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_POWER_CONFIRM, &pprov);
            }
        }
        if (g_sui.hud_osd == NULL) {
            SUIHudOSDConfig ocfg;
            memset(&ocfg, 0, sizeof(ocfg));
            ocfg.initialTheme = g_sui.hsui_theme_valid ? &g_sui.hsui_theme : NULL;
            ocfg.displayWidthPt = g_sui.disp_w;
            ocfg.displayHeightPt = g_sui.disp_h;
            ocfg.backingScale = g_sui.scale;
            g_sui.hud_osd = SUIHudOSDCreate(&ocfg);
        }
        int init_locked = 0;
        if (g_sui.popover_host && SUIPopoverHostIsLocked(g_sui.popover_host))
            init_locked = 1;
        else {
            int sls_locked = -1;
            if (sui_query_comp_state(NULL, &sls_locked) == 0 && sls_locked == 1)
                init_locked = 1;
        }
        if (init_locked) {
            pthread_mutex_lock(&g_sui.lock);
            sui_set_locked_locked(1);
            pthread_mutex_unlock(&g_sui.lock);
        }
    }

    return 0;
}

static mach_port_t g_svc_port_storage = MACH_PORT_NULL;

static int8_t sui_read_wallpaper_top_dark_tok(int tok) {
    if (tok == NOTIFY_TOKEN_INVALID)
        return 0;
    uint64_t st = 0;
    if (notify_get_state(tok, &st) != NOTIFY_STATUS_OK)
        return 0;
    return (st == 1u || st == 2u) ? (int8_t)st : 0;
}

static void sui_handle_wallpaper_top_notify(int tok) {
    if (g_sui.stop)
        return;
    int8_t next = sui_read_wallpaper_top_dark_tok(tok);
    pthread_mutex_lock(&g_sui.lock);
    if (g_sui.wallpaper_top_dark != next) {
        g_sui.wallpaper_top_dark = next;
        if (!g_sui.locked) {
            sui_render_locked();
            sui_render_leftbar_locked();
        }
    }
    pthread_mutex_unlock(&g_sui.lock);
}

static void sui_handle_harmony_notify(void) {
    if (g_sui.stop)
        return;
    /* The compositor's comp-stats appearance field is the last *composited* frame, so
     * right after a theme switch it still reports the old appearance. Read the live
     * preference instead, and push it to SkyLight so the menu bar backdrop follows. */
    int cur_dark = sui_read_cf_dark_mode();
    uint32_t cur_fam = g_sui.harmony_family, cur_acc = g_sui.harmony_accent,
             cur_blur = g_sui.harmony_blur;
    (void)sui_sync_harmony_prefs(cur_dark, &cur_dark, &cur_fam, &cur_acc, &cur_blur);
    if (g_sui.cid != 0)
        (void)SLSSetAppearanceMode(g_sui.cid, cur_dark);

    HSUITheme refreshed;
    memset(&refreshed, 0, sizeof(refreshed));
    bool got_theme =
        HSUIThemeLoadFor((CUIHarmonyThemeFamily)cur_fam,
                         cur_dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                         (CUIHarmonyAccent)cur_acc, cur_blur != 0, false, &refreshed);

    pthread_mutex_lock(&g_sui.lock);
    if (g_sui.hsui_theme_valid && g_sui.dark_mode == cur_dark && g_sui.harmony_family == cur_fam &&
        g_sui.harmony_accent == cur_acc && g_sui.harmony_blur == cur_blur) {
        pthread_mutex_unlock(&g_sui.lock);
        return;
    }
    g_sui.dark_mode = cur_dark;
    g_sui.last_sls_dark = cur_dark;
    g_sui.harmony_family = cur_fam;
    g_sui.harmony_accent = cur_acc;
    g_sui.harmony_blur = cur_blur;
    if (got_theme) {
        g_sui.hsui_theme = refreshed;
        g_sui.hsui_theme_valid = true;
        if (g_sui.status_strip != NULL)
            (void)SUIStatusStripApplyTheme(g_sui.status_strip, &refreshed);
    }
    g_sui.theme_change_count++;
    sui_invalidate_sym_cache_locked();
    sui_apply_window_materials_locked();
    if (!g_sui.locked) {
        sui_render_locked();
        sui_render_leftbar_locked();
        for (int lvl = 0; lvl < g_open_depth; lvl++)
            sui_render_level_locked(lvl);
    }
    pthread_mutex_unlock(&g_sui.lock);

    if (g_sui.popover_host && got_theme)
        SUIPopoverHostApplyTheme(g_sui.popover_host, &refreshed);
    if (g_sui.hud_osd && got_theme)
        SUIHudOSDApplyTheme(g_sui.hud_osd, &refreshed);
    fprintf(stderr,
            "SYSTEMUISERVER: synced live Harmony state dark=%d family=%u accent=%u blur=%u\n",
            cur_dark, cur_fam, cur_acc, cur_blur);
}

static void sui_handle_display_geometry_notify(void) {
    if (g_sui.stop)
        return;
    int cur_w_px = 0, cur_h_px = 0;
    double cur_scale = g_sui.scale;
    if (sui_query_display_geometry(&cur_w_px, &cur_h_px, &cur_scale) != 0)
        return;

    int geom_changed = 0;
    int disp_w_snap = 0;
    int disp_h_snap = 0;
    double scale_snap = 1.0;
    pthread_mutex_lock(&g_sui.lock);
    if (sui_sync_display_geometry_locked(cur_w_px, cur_h_px, cur_scale)) {
        geom_changed = 1;
        disp_w_snap = g_sui.disp_w;
        disp_h_snap = g_sui.disp_h;
        scale_snap = g_sui.scale;
    }
    pthread_mutex_unlock(&g_sui.lock);

    if (geom_changed && g_sui.popover_host)
        SUIPopoverHostSetDisplayMetrics(g_sui.popover_host, disp_w_snap, scale_snap);
    if (geom_changed && g_sui.hud_osd)
        SUIHudOSDSetDisplayMetrics(g_sui.hud_osd, disp_w_snap, disp_h_snap, scale_snap);
}

static void sui_handle_menubar_notify(void) {
    if (g_sui.stop)
        return;
    int32_t cur_pid = 0;
    char cur_app[64] = "";
    char cur_menu[256] = "";
    if (sui_query_wm_active_menu(&cur_pid, cur_app, sizeof(cur_app), cur_menu, sizeof(cur_menu)) !=
        0)
        return;

    pthread_mutex_lock(&g_sui.lock);
    if (cur_pid != g_mb_active_pid || strcmp(cur_app, g_mb_active_app) != 0 ||
        strcmp(cur_menu, g_mb_active_menu) != 0) {
        if (g_open_depth > 0)
            sui_close_menu_locked(0);
        sui_sync_menubar_titles_locked();
        sui_write_ready_locked();
    }
    pthread_mutex_unlock(&g_sui.lock);
}

static void sui_handle_grab_dismiss_notify(int token) {
    if (g_sui.stop)
        return;
    uint64_t state = 0;
    if (notify_get_state(token, &state) != NOTIFY_STATUS_OK)
        return;
    uint32_t reason = CA_GRAB_DISMISS_REASON(state);
    uint32_t wid = CA_GRAB_DISMISS_WID(state);

    pthread_mutex_lock(&g_sui.lock);
    if (g_levels[0].wid != 0 && wid == (uint32_t)g_levels[0].wid) {
        bool reacquire_grab = false;
        uint64_t now_ns = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        SUIMenuGrabAction act = SUIMenuGrabStateOnGrabDismiss(
            &g_menu_grab, (reason == CA_GRAB_DISMISS_OUTSIDE_CLICK), now_ns, &reacquire_grab);
        if (act == SUI_MENU_GRAB_ACTION_CLOSE) {
            sui_close_menu_internal_locked(1, 0, 0);
        } else if (reacquire_grab && g_open_depth > 0 && g_sui.cid != 0) {
            (void)SLSAcquireInputGrab(g_sui.cid, g_levels[0].wid, kSLSInputGrabDefault);
        }
    }
    pthread_mutex_unlock(&g_sui.lock);
}

static double sui_clock_now_epoch_sec(void *ctx) {
    (void)ctx;
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) == 0)
        return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
    return (double)time(NULL);
}

static void sui_clock_timer_cb(CFRunLoopTimerRef timer, void *info);

static void sui_clock_rearm_timer(void *ctx, double delay_s) {
    (void)ctx;
    if (g_sui.stop || g_sui.main_runloop == NULL)
        return;
    pthread_mutex_lock(&g_sui.lock);
    int show_sec = g_sui.clock_show_seconds;
    pthread_mutex_unlock(&g_sui.lock);
    if (show_sec && delay_s > 1.0) {
        double now = sui_clock_now_epoch_sec(NULL);
        double rem = fmod(now, 1.0);
        if (rem < 0.0)
            rem += 1.0;
        delay_s = (rem < 1e-6) ? 1.0 : (1.0 - rem);
        if (delay_s < 0.05)
            delay_s = 0.05;
    }
    CFAbsoluteTime fire_at = CFAbsoluteTimeGetCurrent() + delay_s;
    if (g_sui.clock_timer == NULL) {
        /* Use a large fallback interval (1 day) so the timer stays valid while
         * every real tick is explicitly re-armed to the exact next minute
         * boundary via CFRunLoopTimerSetNextFireDate(). */
        g_sui.clock_timer = CFRunLoopTimerCreate(kCFAllocatorDefault, fire_at, 86400.0, 0, 0,
                                                 sui_clock_timer_cb, NULL);
        if (g_sui.clock_timer != NULL)
            CFRunLoopAddTimer(g_sui.main_runloop, g_sui.clock_timer, kCFRunLoopDefaultMode);
    } else {
        CFRunLoopTimerSetNextFireDate(g_sui.clock_timer, fire_at);
    }
}

static void sui_clock_refresh_cb(void *ctx, SUIClockEventKind reason) {
    (void)ctx;
    if (g_sui.stop)
        return;
    if (reason == SUI_CLOCK_EVENT_TIMEZONE_CHANGE)
        tzset();

    char prev_clock[24], prev_date[48], prev_tz[32];
    pthread_mutex_lock(&g_sui.lock);
    strncpy(prev_clock, g_sui.clock_str, sizeof(prev_clock) - 1);
    prev_clock[sizeof(prev_clock) - 1] = '\0';
    strncpy(prev_date, g_sui.date_str, sizeof(prev_date) - 1);
    prev_date[sizeof(prev_date) - 1] = '\0';
    strncpy(prev_tz, g_sui.tz_str, sizeof(prev_tz) - 1);
    prev_tz[sizeof(prev_tz) - 1] = '\0';
    pthread_mutex_unlock(&g_sui.lock);

    sui_refresh_clock_only();

    char cur_clock[24], cur_date[48], cur_tz[32];
    pthread_mutex_lock(&g_sui.lock);
    strncpy(cur_clock, g_sui.clock_str, sizeof(cur_clock) - 1);
    cur_clock[sizeof(cur_clock) - 1] = '\0';
    strncpy(cur_date, g_sui.date_str, sizeof(cur_date) - 1);
    cur_date[sizeof(cur_date) - 1] = '\0';
    strncpy(cur_tz, g_sui.tz_str, sizeof(cur_tz) - 1);
    cur_tz[sizeof(cur_tz) - 1] = '\0';
    pthread_mutex_unlock(&g_sui.lock);

    bool changed = (strcmp(prev_clock, cur_clock) != 0 || strcmp(prev_date, cur_date) != 0 ||
                    strcmp(prev_tz, cur_tz) != 0 || reason != SUI_CLOCK_EVENT_TIMER_FIRE);
    if (changed) {
        if (g_sui.clock_popover != NULL)
            (void)SUIClockPopoverRefreshTime(g_sui.clock_popover,
                                             reason != SUI_CLOCK_EVENT_TIMER_FIRE);
        pthread_mutex_lock(&g_sui.lock);
        if (!g_sui.locked)
            sui_render_locked();
        else
            sui_write_ready_locked();
        pthread_mutex_unlock(&g_sui.lock);
    }
}

static void sui_dispatch_clock_system_event(SUIClockEventKind reason) {
    if (g_sui.stop || g_sui.main_runloop == NULL)
        return;
    CFRunLoopRef rl = g_sui.main_runloop;
    CFRunLoopPerformBlock(rl, kCFRunLoopDefaultMode, ^{
        if (g_sui.stop)
            return;
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        SUIClockSchedulerOnSystemEvent(&g_sui.clock_sched, reason);
        [pool release];
    });
    CFRunLoopWakeUp(rl);
}

static void sui_cf_clock_change_cb(CFNotificationCenterRef center, void *observer,
                                   CFNotificationName name, const void *object,
                                   CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)name;
    (void)object;
    (void)userInfo;
    sui_dispatch_clock_system_event(SUI_CLOCK_EVENT_CLOCK_CHANGE);
}

static void sui_cf_tz_change_cb(CFNotificationCenterRef center, void *observer,
                                CFNotificationName name, const void *object,
                                CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)name;
    (void)object;
    (void)userInfo;
    sui_dispatch_clock_system_event(SUI_CLOCK_EVENT_TIMEZONE_CHANGE);
}

static void sui_cf_wake_cb(CFNotificationCenterRef center, void *observer, CFNotificationName name,
                           const void *object, CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)name;
    (void)object;
    (void)userInfo;
    sui_dispatch_clock_system_event(SUI_CLOCK_EVENT_WAKE);
}

static void sui_clock_timer_cb(CFRunLoopTimerRef timer, void *info) {
    (void)timer;
    (void)info;
    if (g_sui.stop)
        return;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    SUIClockSchedulerOnTimerFire(&g_sui.clock_sched);
    [pool release];
}

static void sui_net_reach_cb(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags flags,
                             void *info) {
    (void)target;
    (void)flags;
    (void)info;
    if (g_sui.stop)
        return;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int prev_net = g_sui.net_up;
    int prev_wifi = g_sui.wifi_up;
    sui_refresh_system_status();
    if (g_sui.wifi_popover != NULL)
        SUIWiFiPopoverTriggerRefreshAsync(g_sui.wifi_popover, false);
    if (prev_net != g_sui.net_up || prev_wifi != g_sui.wifi_up) {
        pthread_mutex_lock(&g_sui.lock);
        if (!g_sui.locked)
            sui_render_locked();
        else
            sui_write_ready_locked();
        pthread_mutex_unlock(&g_sui.lock);
    }
    [pool release];
}

void sui_server_start_services(mach_port_t svc) {
    /* Wire strictly event-driven CoreAudio, Harmony theme, display geometry,
     * menubar state, window list, input-grab dismissal, server restart, minute
     * boundary clock timer, and SCNetworkReachability callbacks (zero polling). */
    sui_start_brightness_persistence();
    sui_init_audio_listeners();

    (void)notify_register_dispatch("org.edenos.harmony.themeChanged", &g_sui.harmony_notify_tok,
                                   g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       NSAutoreleasePool *p = [[NSAutoreleasePool alloc] init];
                                       sui_handle_harmony_notify();
                                       [p release];
                                   });

    g_sui.wallpaper_top_notify_tok = NOTIFY_TOKEN_INVALID;
    if (notify_register_dispatch("org.edenos.skylight.menubarBackdropDark",
                                 &g_sui.wallpaper_top_notify_tok, g_sui.ui_queue, ^(int tok) {
                                     NSAutoreleasePool *p = [[NSAutoreleasePool alloc] init];
                                     sui_handle_wallpaper_top_notify(tok);
                                     [p release];
                                 }) == NOTIFY_STATUS_OK) {
        int8_t initial_top = sui_read_wallpaper_top_dark_tok(g_sui.wallpaper_top_notify_tok);
        if (initial_top != 0) {
            pthread_mutex_lock(&g_sui.lock);
            g_sui.wallpaper_top_dark = initial_top;
            if (!g_sui.locked) {
                sui_render_locked();
                sui_render_leftbar_locked();
            }
            pthread_mutex_unlock(&g_sui.lock);
        }
    }

    (void)notify_register_dispatch(CA_DISPLAY_GEOMETRY_NOTIFY_NAME, &g_sui.display_geom_notify_tok,
                                   g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       NSAutoreleasePool *p = [[NSAutoreleasePool alloc] init];
                                       sui_handle_display_geometry_notify();
                                       [p release];
                                   });

    (void)notify_register_dispatch(CA_MENUBAR_STATE_NOTIFY_NAME, &g_sui.menubar_state_notify_tok,
                                   g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       NSAutoreleasePool *p = [[NSAutoreleasePool alloc] init];
                                       sui_handle_menubar_notify();
                                       [p release];
                                   });

    (void)notify_register_dispatch(CA_WINDOW_LIST_NOTIFY_NAME, &g_sui.window_list_notify_tok,
                                   g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       NSAutoreleasePool *p = [[NSAutoreleasePool alloc] init];
                                       sui_handle_menubar_notify();
                                       [p release];
                                   });

    (void)notify_register_dispatch(CA_INPUT_GRAB_DISMISSED_NOTIFY_NAME,
                                   &g_sui.grab_dismiss_notify_tok, g_sui.ui_queue, ^(int tok) {
                                       NSAutoreleasePool *p = [[NSAutoreleasePool alloc] init];
                                       sui_handle_grab_dismiss_notify(tok);
                                       [p release];
                                   });

    (void)notify_register_dispatch("org.edenos.skylight.serverRestarted",
                                   &g_sui.server_restart_notify_tok, g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       fprintf(stderr,
                                               "SYSTEMUISERVER: SkyLightServer restarted; exiting "
                                               "for clean reconnect\n");
                                       g_sui.stop = 1;
                                       if (g_sui.main_runloop != NULL)
                                           CFRunLoopStop(g_sui.main_runloop);
                                   });

    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterAddObserver(dist, NULL, sui_theme_changed_cb,
                                        CFSTR("AppleInterfaceThemeChangedNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
        CFNotificationCenterAddObserver(dist, NULL, sui_cf_clock_change_cb,
                                        CFSTR("NSSystemClockDidChangeNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
        CFNotificationCenterAddObserver(dist, NULL, sui_cf_tz_change_cb,
                                        CFSTR("NSSystemTimeZoneDidChangeNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
        CFNotificationCenterAddObserver(dist, NULL, sui_cf_wake_cb,
                                        CFSTR("NSWorkspaceDidWakeNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
    }
    CFNotificationCenterRef local_nc = CFNotificationCenterGetLocalCenter();
    if (local_nc != NULL) {
        CFNotificationCenterAddObserver(local_nc, NULL, sui_cf_clock_change_cb,
                                        CFSTR("NSSystemClockDidChangeNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
        CFNotificationCenterAddObserver(local_nc, NULL, sui_cf_tz_change_cb,
                                        kCFTimeZoneSystemTimeZoneDidChangeNotification, NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
        CFNotificationCenterAddObserver(local_nc, NULL, sui_cf_tz_change_cb,
                                        CFSTR("NSSystemTimeZoneDidChangeNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
        CFNotificationCenterAddObserver(local_nc, NULL, sui_cf_wake_cb,
                                        CFSTR("NSWorkspaceDidWakeNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
    }

    (void)notify_register_dispatch(
        "com.apple.system.clock_set", &g_sui.clock_change_notify_tok, g_sui.ui_queue, ^(int tok) {
            (void)tok;
            sui_dispatch_clock_system_event(SUI_CLOCK_EVENT_CLOCK_CHANGE);
        });
    (void)notify_register_dispatch("org.edenos.system.clockChanged",
                                   &g_sui.eden_clock_change_notify_tok, g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       sui_dispatch_clock_system_event(
                                           SUI_CLOCK_EVENT_CLOCK_CHANGE);
                                   });
    (void)notify_register_dispatch(
        "com.apple.system.timezone", &g_sui.tz_change_notify_tok, g_sui.ui_queue, ^(int tok) {
            (void)tok;
            sui_dispatch_clock_system_event(SUI_CLOCK_EVENT_TIMEZONE_CHANGE);
        });
    (void)notify_register_dispatch("org.edenos.system.timeZoneChanged",
                                   &g_sui.eden_tz_change_notify_tok, g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       sui_dispatch_clock_system_event(
                                           SUI_CLOCK_EVENT_TIMEZONE_CHANGE);
                                   });
    (void)notify_register_dispatch("com.apple.system.powermanagement.wake", &g_sui.wake_notify_tok,
                                   g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       sui_dispatch_clock_system_event(SUI_CLOCK_EVENT_WAKE);
                                   });
    (void)notify_register_dispatch("org.edenos.power.wake", &g_sui.eden_wake_notify_tok,
                                   g_sui.ui_queue, ^(int tok) {
                                       (void)tok;
                                       sui_dispatch_clock_system_event(SUI_CLOCK_EVENT_WAKE);
                                   });
    (void)notify_register_dispatch(
        SUI_SCREENSHOT_NOTIFY_NAME, &g_sui.screenshot_notify_tok,
        dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(int tok) {
            (void)tok;
            static volatile int32_t s_capturing = 0;
            if (!__sync_bool_compare_and_swap(&s_capturing, 0, 1))
                return;
            uint32_t w = 0, h = 0, bpr = 0;
            uint8_t *bgra = NULL;
            uint64_t nonblack = 0;
            if (SUIScreenshotCaptureDisplay(&w, &h, &bpr, &bgra, &nonblack) == 0 && bgra != NULL) {
                char desktop_path[PATH_MAX];
                char usb_path[PATH_MAX];
                size_t png_bytes = 0;
                if (SUIScreenshotSaveToDesktopAndUSB(bgra, bpr, w, h, NULL, "/Volumes", NULL,
                                                     desktop_path, sizeof(desktop_path), usb_path,
                                                     sizeof(usb_path), &png_bytes) == 0) {
                    fprintf(stderr,
                            "SYSTEMUISERVER: screenshot saved path=%s usb=%s size=%ux%u "
                            "bytes=%zu nonblack=%llu\n",
                            desktop_path, usb_path[0] ? usb_path : "(none)", w, h, png_bytes,
                            (unsigned long long)nonblack);
                    if (g_sui.ui_queue != NULL) {
                        dispatch_async(g_sui.ui_queue, ^{
                            if (g_sui.hud_osd != NULL)
                                SUIHudOSDShow(g_sui.hud_osd, SUI_HUD_SCREENSHOT, 1.0f, false);
                        });
                    }
                } else {
                    fprintf(stderr, "SYSTEMUISERVER: screenshot save failed\n");
                }
                free(bgra);
            } else {
                fprintf(stderr, "SYSTEMUISERVER: screenshot capture failed\n");
            }
            __sync_lock_release(&s_capturing);
        });

    /* Minute-boundary clock scheduler: re-arms to the exact next minute boundary
     * on every fire as well as on clock step, wake, and time zone change. */
    if (g_sui.main_runloop != NULL) {
        SUIClockSchedulerOps clk_ops = {
            .ctx = NULL,
            .nowEpochSec = sui_clock_now_epoch_sec,
            .rearmAfterSec = sui_clock_rearm_timer,
            .refreshClock = sui_clock_refresh_cb,
        };
        SUIClockSchedulerInit(&g_sui.clock_sched, &clk_ops);
        SUIClockSchedulerStart(&g_sui.clock_sched);

        struct sockaddr_in zero_addr;
        memset(&zero_addr, 0, sizeof(zero_addr));
        zero_addr.sin_len = sizeof(zero_addr);
        zero_addr.sin_family = AF_INET;
        g_sui.net_reach = SCNetworkReachabilityCreateWithAddress(
            kCFAllocatorDefault, (const struct sockaddr *)&zero_addr);
        if (g_sui.net_reach != NULL) {
            if (SCNetworkReachabilitySetCallback(g_sui.net_reach, sui_net_reach_cb, NULL)) {
                (void)SCNetworkReachabilityScheduleWithRunLoop(g_sui.net_reach, g_sui.main_runloop,
                                                               kCFRunLoopDefaultMode);
            }
        }
    }

    sui_refresh_system_status();
    if (g_sui.wifi_popover != NULL)
        SUIWiFiPopoverTriggerRefreshAsync(g_sui.wifi_popover, false);
    pthread_mutex_lock(&g_sui.lock);
    sui_apply_window_materials_locked();
    sui_sync_menubar_titles_locked();
    sui_render_locked();
    pthread_mutex_unlock(&g_sui.lock);

    fprintf(stderr,
            "SYSTEMUISERVER: ready pid=%d strip=(%d,0 %dx%d) scale=%.1f dark=%d clock=\"%s\" "
            "net=%d wifi=%d vol=%.2f menus=%d\n",
            (int)getpid(), g_sui.strip_x, g_sui.strip_w, SUI_STRIP_H, g_sui.scale, g_sui.dark_mode,
            g_sui.clock_str, g_sui.net_up, g_sui.wifi_up, g_sui.audio_vol, g_mb_title_count);

    g_svc_port_storage = svc;
    pthread_t ipc_th;
    if (g_svc_port_storage != MACH_PORT_NULL) {
        pthread_create(&ipc_th, NULL, sui_ipc_thread, &g_svc_port_storage);
        pthread_detach(ipc_th);
        (void)notify_post("org.edenos.systemuiserver.ready");
    }

    IOHIDEventSystemClientRef hid = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (hid != NULL) {
        pthread_mutex_lock(&g_sui.lock);
        g_sui.hid_client = hid;
        pthread_mutex_unlock(&g_sui.lock);
        IOHIDEventSystemClientRegisterEventCallback(hid, sui_hid_cb, NULL, NULL);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, CFRunLoopGetCurrent(),
                                                  kCFRunLoopDefaultMode);
    }
}

void sui_server_shutdown(void) {
    sui_stop_brightness_persistence();
    SUIClockSchedulerStop(&g_sui.clock_sched);
    if (g_sui.clock_timer != NULL) {
        CFRunLoopTimerInvalidate(g_sui.clock_timer);
        CFRelease(g_sui.clock_timer);
        g_sui.clock_timer = NULL;
    }
    if (g_sui.net_reach != NULL) {
        if (g_sui.main_runloop != NULL) {
            (void)SCNetworkReachabilityUnscheduleFromRunLoop(g_sui.net_reach, g_sui.main_runloop,
                                                             kCFRunLoopDefaultMode);
        }
        (void)SCNetworkReachabilitySetCallback(g_sui.net_reach, NULL, NULL);
        CFRelease(g_sui.net_reach);
        g_sui.net_reach = NULL;
    }

    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterRemoveObserver(dist, NULL,
                                           CFSTR("AppleInterfaceThemeChangedNotification"), NULL);
        CFNotificationCenterRemoveObserver(dist, NULL, CFSTR("NSSystemClockDidChangeNotification"),
                                           NULL);
        CFNotificationCenterRemoveObserver(dist, NULL,
                                           CFSTR("NSSystemTimeZoneDidChangeNotification"), NULL);
        CFNotificationCenterRemoveObserver(dist, NULL, CFSTR("NSWorkspaceDidWakeNotification"),
                                           NULL);
    }
    CFNotificationCenterRef local_nc = CFNotificationCenterGetLocalCenter();
    if (local_nc != NULL) {
        CFNotificationCenterRemoveObserver(local_nc, NULL,
                                           CFSTR("NSSystemClockDidChangeNotification"), NULL);
        CFNotificationCenterRemoveObserver(local_nc, NULL,
                                           kCFTimeZoneSystemTimeZoneDidChangeNotification, NULL);
        CFNotificationCenterRemoveObserver(local_nc, NULL,
                                           CFSTR("NSSystemTimeZoneDidChangeNotification"), NULL);
        CFNotificationCenterRemoveObserver(local_nc, NULL, CFSTR("NSWorkspaceDidWakeNotification"),
                                           NULL);
    }

    if (g_sui.clock_change_notify_tok >= 0) {
        (void)notify_cancel(g_sui.clock_change_notify_tok);
        g_sui.clock_change_notify_tok = -1;
    }
    if (g_sui.eden_clock_change_notify_tok >= 0) {
        (void)notify_cancel(g_sui.eden_clock_change_notify_tok);
        g_sui.eden_clock_change_notify_tok = -1;
    }
    if (g_sui.tz_change_notify_tok >= 0) {
        (void)notify_cancel(g_sui.tz_change_notify_tok);
        g_sui.tz_change_notify_tok = -1;
    }
    if (g_sui.eden_tz_change_notify_tok >= 0) {
        (void)notify_cancel(g_sui.eden_tz_change_notify_tok);
        g_sui.eden_tz_change_notify_tok = -1;
    }
    if (g_sui.wake_notify_tok >= 0) {
        (void)notify_cancel(g_sui.wake_notify_tok);
        g_sui.wake_notify_tok = -1;
    }
    if (g_sui.eden_wake_notify_tok >= 0) {
        (void)notify_cancel(g_sui.eden_wake_notify_tok);
        g_sui.eden_wake_notify_tok = -1;
    }

    if (g_sui.harmony_notify_tok >= 0) {
        (void)notify_cancel(g_sui.harmony_notify_tok);
        g_sui.harmony_notify_tok = -1;
    }
    if (g_sui.display_geom_notify_tok >= 0) {
        (void)notify_cancel(g_sui.display_geom_notify_tok);
        g_sui.display_geom_notify_tok = -1;
    }
    if (g_sui.menubar_state_notify_tok >= 0) {
        (void)notify_cancel(g_sui.menubar_state_notify_tok);
        g_sui.menubar_state_notify_tok = -1;
    }
    if (g_sui.window_list_notify_tok >= 0) {
        (void)notify_cancel(g_sui.window_list_notify_tok);
        g_sui.window_list_notify_tok = -1;
    }
    if (g_sui.grab_dismiss_notify_tok >= 0) {
        (void)notify_cancel(g_sui.grab_dismiss_notify_tok);
        g_sui.grab_dismiss_notify_tok = -1;
    }
    if (g_sui.server_restart_notify_tok >= 0) {
        (void)notify_cancel(g_sui.server_restart_notify_tok);
        g_sui.server_restart_notify_tok = -1;
    }

    IOHIDEventSystemClientRef hid = NULL;
    pthread_mutex_lock(&g_sui.lock);
    hid = g_sui.hid_client;
    g_sui.hid_client = NULL;
    pthread_mutex_unlock(&g_sui.lock);
    if (hid != NULL) {
        IOHIDEventSystemClientUnscheduleWithRunLoop(hid, CFRunLoopGetCurrent(),
                                                    kCFRunLoopDefaultMode);
        CFRelease(hid);
    }
    if (g_sui.popover_host != NULL) {
        SUIPopoverHostClose(g_sui.popover_host);
        SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_SOUND, NULL);
        SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_NETWORK, NULL);
        SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_CLOCK, NULL);
        SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_APPEARANCE, NULL);
        SUIPopoverHostRegister(g_sui.popover_host, SUI_POPOVER_POWER_CONFIRM, NULL);
    }
    if (g_sui.sound_popover != NULL) {
        SUISoundPopoverDestroy(g_sui.sound_popover);
        g_sui.sound_popover = NULL;
    }
    if (g_sui.wifi_popover != NULL) {
        SUIWiFiPopoverDestroy(g_sui.wifi_popover);
        g_sui.wifi_popover = NULL;
    }
    if (g_sui.clock_popover != NULL) {
        SUIClockPopoverDestroy(g_sui.clock_popover);
        g_sui.clock_popover = NULL;
    }
    if (g_sui.appearance_popover != NULL) {
        SUIAppearancePopoverDestroy(g_sui.appearance_popover);
        g_sui.appearance_popover = NULL;
    }
    if (g_confirm_popover != NULL) {
        SUIConfirmPopoverDestroy(g_confirm_popover);
        g_confirm_popover = NULL;
    }
    if (g_sui.hud_osd != NULL) {
        SUIHudOSDDestroy(g_sui.hud_osd);
        g_sui.hud_osd = NULL;
    }

    pthread_mutex_lock(&g_sui.lock);
    if (g_leftbar_wid != 0) {
        SLSOrderWindow(g_sui.cid, g_leftbar_wid, kCGSOrderOut, 0);
        g_leftbar_wid = 0;
    }
    if (g_leftbar_surf) {
        CFRelease(g_leftbar_surf);
        g_leftbar_surf = NULL;
    }
    for (int lvl = SUI_MAX_MENU_DEPTH - 1; lvl >= 0; lvl--) {
        if (g_levels[lvl].wid != 0) {
            if (lvl == 0 && g_open_depth > 0 && g_sui.cid != 0)
                (void)SLSReleaseInputGrab(g_sui.cid, g_levels[0].wid);
            SLSOrderWindow(g_sui.cid, g_levels[lvl].wid, kCGSOrderOut, 0);
            g_levels[lvl].wid = 0;
        }
        if (g_levels[lvl].surf) {
            CFRelease(g_levels[lvl].surf);
            g_levels[lvl].surf = NULL;
        }
        free(g_levels[lvl].rows);
        g_levels[lvl].rows = NULL;
        g_levels[lvl].row_count = 0;
        g_levels[lvl].row_cap = 0;
    }
    g_open_depth = 0;
    if (g_sui.status_strip != NULL) {
        SUIStatusStripDestroy(g_sui.status_strip);
        g_sui.status_strip = NULL;
    }
    pthread_mutex_unlock(&g_sui.lock);
    if (g_sui.dead_port != MACH_PORT_NULL) {
        mach_port_destroy(mach_task_self(), g_sui.dead_port);
        g_sui.dead_port = MACH_PORT_NULL;
    }
}
