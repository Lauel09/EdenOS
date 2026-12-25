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
#import <CoreWLAN/CoreWLAN.h>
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
#include <arpa/inet.h>
#include <netinet/in.h>
#include <mach/mach.h>
#include <mach/notify.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <SystemConfiguration/SCNetworkReachability.h>
#include <SystemConfiguration/SCDynamicStore.h>
#include <CoreAudio/CoreAudio.h>
#include "SkyLight/SkyLight.h"
#include "../SkyLightServer/CARenderProto.h"
#include "../../include/eden/HarmonyMetrics.h"
#include "../../include/eden/SurfaceBackBuffer.h"
#include "StatusBarIPC.h"
#include "MenuActionDispatch.h"
#include "StatusStripLockState.h"

#ifndef SUI_ACT_ACTIVATE_MENU_ROW
#define SUI_ACT_ACTIVATE_MENU_ROW 12u
#endif

extern char **environ;
extern int SLSSetAppearanceMode(CGSConnectionID cid, int darkMode);

#define SUI_STRIP_W 540
#define SUI_STRIP_H CA_MENUBAR_HEIGHT
#define SUI_POP_W 268
#define SUI_POP_H 192
#define SUI_MENU_W 228
#define SUI_MENU_H 320
#define SUI_SUBMENU_W 196
#define SUI_SUBMENU_H 160
#define SUI_MENU_ROW_H 24
#define SUI_MENU_PAD_Y 7
#define SUI_MAX_MENU_ROWS 16
#define SUI_MAX_SCAN 4

typedef struct sui_menu_row {
    char label[40];
    char shortcut[16];
    int is_sep;
    int has_submenu;
    int enabled;
} sui_menu_row_t;

typedef struct sui_menubar_title {
    char title[32];
    int x;
    int w;
} sui_menubar_title_t;

typedef struct sui_wifi_scan_entry {
    char ssid[48];
    int rssi;
} sui_wifi_scan_entry_t;

typedef struct sui_client_item {
    int used;
    uint32_t item_id;
    int32_t pid;
    mach_port_t callback_port;
    float length;
    uint32_t visible;
    uint32_t icon_surface_id;
    char title[SUI_TITLE_MAX];
    int32_t local_x; /* left edge inside strip */
    int32_t local_w;
} sui_client_item_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static IOHIDEventSystemClientRef g_hid_client = NULL;
static volatile sig_atomic_t g_dispatching_synth_key = 0;
static sui_client_item_t g_items[SUI_MAX_CLIENT_ITEMS];
static uint32_t g_next_item_id = 1;
static volatile sig_atomic_t g_stop = 0;

static mach_port_t g_carender = MACH_PORT_NULL;
static mach_port_t g_dead_port = MACH_PORT_NULL;
static CGSConnectionID g_cid = 0;
static CGSWindowID g_wid = 0;
static IOSurfaceRef g_surf = NULL;
static int g_surf_attached = 0;

static CGSWindowID g_pop_wid = 0;
static IOSurfaceRef g_pop_surf = NULL;
static eden_back_buffer_t g_back; /* guarded by g_lock */
static int g_pop_surf_attached = 0;
static uint32_t g_active_popover = SUI_POPOVER_NONE;
static int g_pop_x = 0, g_pop_y = SUI_STRIP_H + 4;

/* Interactive top-level menu bar dropdown & submenu state */
static CGSWindowID g_menu_wid = 0;
static IOSurfaceRef g_menu_surf = NULL;
static int g_menu_surf_h = 0;
static CGSWindowID g_submenu_wid = 0;
static IOSurfaceRef g_submenu_surf = NULL;
static int g_submenu_surf_h = 0;
static sui_menubar_title_t g_mb_titles[SUI_MAX_MENUBAR_TITLES];
static int g_mb_title_count = 0;
static char g_mb_active_app[64] = "Atlas";
static char g_mb_active_menu[256] = "File   Edit   View   Window   Help";
static int g_active_menu_idx = -1;
static int g_menu_hover_row = -1;
static int g_active_submenu_row = -1;
static int g_submenu_hover_row = -1;
static int g_menu_x = 0, g_menu_y = SUI_STRIP_H, g_menu_w = SUI_MENU_W, g_menu_h = 0;
static int g_submenu_x = 0, g_submenu_y = SUI_STRIP_H, g_submenu_w = SUI_SUBMENU_W, g_submenu_h = 0;
static sui_menu_row_t g_menu_rows[SUI_MAX_MENU_ROWS];
static int g_menu_row_count = 0;
static sui_menu_row_t g_submenu_rows[5];
static int g_submenu_row_count = 0;
static int g_menu_pressed_idx = -1; /* top-level menu index pressed on mouse-down */
static int g_menu_opened_on_down = 0;
static int g_menu_hover_scrubbed_idx = -1;
static uint32_t g_menu_switch_count = 0;
static uint32_t g_menu_flicker_order_outs = 0;
static uint32_t g_dismiss_count = 0;

static int g_disp_w_px = (int)CA_DEFAULT_DISP_WIDTH;
static int g_disp_h_px = (int)CA_DEFAULT_DISP_HEIGHT;
static int g_disp_w = (int)CA_DEFAULT_DISP_WIDTH;
static int g_disp_h = (int)CA_DEFAULT_DISP_HEIGHT;
static int g_strip_x = (int)CA_DEFAULT_DISP_WIDTH - SUI_STRIP_W;
static double g_scale = 1.0;
static int g_scale_i = 1;

static int g_cur_x = 0, g_cur_y = 0;
static double g_rel_carry_x = 0.0, g_rel_carry_y = 0.0;
static uint32_t g_prev_btn = 0;
static uint64_t g_btn_senders[4];
static uint32_t g_btn_masks[4];
static int g_btn_sender_count = 0;

/* Built-in item hit rects (local to strip, in points) */
static int g_clock_x = 0, g_clock_w = 0;
static int g_theme_x = 0, g_theme_w = 0;
static int g_wifi_x = 0, g_wifi_w = 0;
static int g_vol_x = 0, g_vol_w = 0;
static int g_hover_item_id = 0;
static int g_hover_builtin = 0; /* 0=none, 1..4 = SUI_POPOVER_* */

/* Live system state */
static int g_dark_mode = 0;
static int g_last_sls_dark = -1;
static uint32_t g_harmony_family = CUIHarmonyThemeFamilyModern;
static uint32_t g_harmony_accent = CUIHarmonyAccentTeal;
static uint32_t g_harmony_blur = 0;
static int g_harmony_notify_tok = -1;
static int g_lock_notify_tok = -1;
static int g_server_restart_notify_tok = -1;
static sui_lock_state_t g_lock_state = {0, 1, 0, 0};
static char g_clock_str[24] = "Sat 12:00 AM";
static char g_date_str[48] = "Saturday, January 1, 2026";
static char g_tz_str[32] = "UTC";
static int g_wifi_up = 0;
static int g_net_up = 0;
static int g_wifi_rssi = 0;
static char g_wifi_ssid[48] = "";
static char g_ipv4_str[32] = "Not Connected";
static char g_if_name[16] = "en0";
static char g_dns_str[64] = "None";
static sui_wifi_scan_entry_t g_wifi_scans[SUI_MAX_SCAN];
static int g_wifi_scan_count = 0;

static AudioDeviceID g_audio_dev = kAudioObjectUnknown;
static int g_audio_muted = 0;
static float g_audio_vol = 0.75f;

static uint32_t g_dead_reap_count = 0;
static uint32_t g_theme_change_count = 0;
static uint32_t g_audio_callback_count = 0;

static void on_sig(int sig) {
    (void)sig;
    g_stop = 1;
}

/* Forward declarations */
static void sui_render_locked(void);
static void sui_write_ready_locked(void);
static void sui_render_popover_locked(void);
static void sui_close_popover_locked(void);
static void sui_open_popover_locked(uint32_t kind);
static void sui_sync_menubar_titles_locked(void);
static void sui_close_submenu_locked(void);
static void sui_close_menu_locked(int count_dismiss);
static void sui_open_or_scrub_menu_locked(int idx, int is_scrub);
static void sui_open_submenu_locked(int row_idx);
static void sui_dismiss_all_locked(void);
static void sui_render_menu_locked(void);
static void sui_render_submenu_locked(void);
static void sui_reap_item_by_id_locked(uint32_t item_id);
static void sui_apply_window_materials_locked(void);
static void sui_set_locked_locked(int locked);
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
     * Create fonts at physical pixel size (pt * g_scale) so CTLineDraw runs with
     * an identity CTM (matching SLChromeRender.c) and never clips at 2x Retina. */
    double fs = hm_clamp_scale(g_scale);
    g_gfx.font_reg_11 = g_gfx.CTFontCreateUIFontForLanguage(2, HM_FONT_CAPTION_PT * fs, NULL);
    g_gfx.font_bold_11 = g_gfx.CTFontCreateUIFontForLanguage(3, HM_FONT_CAPTION_PT * fs, NULL);
    g_gfx.font_reg_12 = g_gfx.CTFontCreateUIFontForLanguage(2, HM_FONT_MONO_PT * fs, NULL);
    g_gfx.font_bold_12 = g_gfx.CTFontCreateUIFontForLanguage(3, HM_FONT_MONO_PT * fs, NULL);
    g_gfx.font_reg_13 = g_gfx.CTFontCreateUIFontForLanguage(2, HM_FONT_MENUBAR_PT * fs, NULL);
    g_gfx.font_bold_13 = g_gfx.CTFontCreateUIFontForLanguage(3, HM_FONT_MENUBAR_PT * fs, NULL);
    g_gfx.font_bold_20 = g_gfx.CTFontCreateUIFontForLanguage(3, HM_FONT_TITLE2_PT * fs, NULL);
    if (g_gfx.CTFontCreateWithName) {
        g_gfx.font_mb_bold =
            g_gfx.CTFontCreateWithName(CFSTR("Inter-SemiBold"), HM_FONT_MENUBAR_PT * fs, NULL);
        if (!g_gfx.font_mb_bold)
            g_gfx.font_mb_bold =
                g_gfx.CTFontCreateWithName(CFSTR("Helvetica-Bold"), HM_FONT_MENUBAR_PT * fs, NULL);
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
            g_gfx.has_cui, g_scale);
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
    int s = g_scale_i;
    fill_rect_px(base, bpr, W_px, H_px, rx * s, ry * s, rw * s, rh * s, r, g, b, a);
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
    int s = g_scale_i;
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
    int sc = g_scale_i;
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
    return (int)ceil(hm_px_to_pt(w, g_scale));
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

    int sc = (g_scale_i > 1) ? g_scale_i : 1;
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

static void sui_invalidate_sym_cache_locked(void) {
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
    int dx0 = cx_pt * g_scale_i - (int)(iw / 2);
    int dy0 = cy_pt * g_scale_i - (int)(ih / 2);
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
        if (e->used && e->pt_x10 == pt_x10 && e->scale_i == g_scale_i && e->r == r && e->g == g &&
            e->b == b && e->a == a && strcmp(e->name, sym_name) == 0 && e->rgba) {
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

    sui_cg_image_t img = g_gfx.CUICopyTintedSystemSymbolImage(cfName, pt_size, g_scale,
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
                slot->scale_i = g_scale_i;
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
    CUIHarmonyAppearance app = g_dark_mode ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
    if (g_gfx.CUIHarmonyThemeGetAccentColor)
        (void)g_gfx.CUIHarmonyThemeGetAccentColor((CUIHarmonyAccent)g_harmony_accent, app, true, &r,
                                                  &g, &b, &a);
    if (out_r)
        *out_r = (uint8_t)(r * 255.0 + 0.5);
    if (out_g)
        *out_g = (uint8_t)(g * 255.0 + 0.5);
    if (out_b)
        *out_b = (uint8_t)(b * 255.0 + 0.5);
}

static void sui_apply_window_materials_locked(void) {
    if (g_cid == 0)
        return;
    int32_t app = g_dark_mode ? SLBackdropAppearanceDark : SLBackdropAppearanceLight;
    float sf = (float)g_scale_i;
    float pop_rad = ((g_harmony_family == CUIHarmonyThemeFamilyClassic) ? 5.0f : 11.0f) * sf;
    float menu_rad = ((g_harmony_family == CUIHarmonyThemeFamilyClassic) ? 4.0f : 9.0f) * sf;
    float blur_r = (g_harmony_blur ? 24.0f : 0.0f) * sf;

    if (g_wid != 0) {
        (void)SLSWindowSetBackdropMaterial(g_cid, g_wid, SLBackdropMaterialMenu, app, blur_r, 0.0f,
                                           -1.0f);
    }
    if (g_pop_wid != 0) {
        (void)SLSWindowSetBackdropMaterial(g_cid, g_pop_wid, SLBackdropMaterialPopover, app, blur_r,
                                           pop_rad, -1.0f);
        (void)SLSSetWindowShadowAndRimParameters(g_cid, g_pop_wid, 18.0 * sf, 0.42, 0,
                                                 8 * g_scale_i, 0);
    }
    if (g_menu_wid != 0) {
        (void)SLSWindowSetBackdropMaterial(g_cid, g_menu_wid, SLBackdropMaterialMenu, app, blur_r,
                                           menu_rad, -1.0f);
        (void)SLSSetWindowShadowAndRimParameters(g_cid, g_menu_wid, 16.0 * sf, 0.38, 0,
                                                 6 * g_scale_i, 0);
    }
    if (g_submenu_wid != 0) {
        (void)SLSWindowSetBackdropMaterial(g_cid, g_submenu_wid, SLBackdropMaterialMenu, app,
                                           blur_r, menu_rad, -1.0f);
        (void)SLSSetWindowShadowAndRimParameters(g_cid, g_submenu_wid, 16.0 * sf, 0.38, 0,
                                                 6 * g_scale_i, 0);
    }
}

/* Resize menu/submenu window bounds + IOSurface tightly to exact menu height so
 * the compositor's frosted glass, drop shadow, and 1px specular rim hug tightly. */
static int sui_ensure_menu_surface_locked(CGSWindowID wid, IOSurfaceRef *io_surf, int *io_surf_h,
                                          int x, int y, int w, int h) {
    if (wid == 0 || !io_surf || !io_surf_h || w <= 0 || h <= 0)
        return -1;
    int w_px = (int)hm_pt_to_px((double)w, g_scale);
    int h_px = (int)hm_pt_to_px((double)h, g_scale);
    int x_px = (int)hm_pt_to_px((double)x, g_scale);
    int y_px = (int)hm_pt_to_px((double)y, g_scale);
    CGRect mr = CGRectMake(0, 0, (CGFloat)w_px, (CGFloat)h_px);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&mr, &rgn) == kSLSErrorSuccess && rgn) {
        (void)SLSSetWindowShape(g_cid, wid, (float)x_px, (float)y_px, rgn);
        SLSReleaseRegion(rgn);
    }
    if (!*io_surf || *io_surf_h != h) {
        IOSurfaceRef ns = sui_create_surface(w_px, h_px);
        if (ns && sui_sls_set_surface(wid, ns) == 0) {
            if (*io_surf)
                CFRelease(*io_surf);
            *io_surf = ns;
            *io_surf_h = h;
        } else if (ns) {
            CFRelease(ns);
            return -1;
        } else {
            return -1;
        }
    }
    return (*io_surf != NULL && *io_surf_h == h) ? 0 : -1;
}

/* ---- Appearance / Harmony Theme (SkyLight + org.edenos.harmony.themeChanged) ---- */

static int sui_query_comp_state(int *out_dark, int *out_locked) {
    if (out_dark)
        *out_dark = -1;
    if (out_locked)
        *out_locked = -1;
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
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_comp_stats_rep_t rep;
            unsigned char raw[256];
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply, 500,
                     MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.status == 0) {
            if (out_dark)
                *out_dark = rbuf.rep.dark_mode ? 1 : 0;
            if (out_locked)
                *out_locked = (rbuf.rep.shield_active != 0) ? 1 : 0;
            rc = 0;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int sui_sync_harmony_prefs(int pre_dark, int *out_dark, uint32_t *out_family,
                                  uint32_t *out_accent, uint32_t *out_blur) {
    int dark = pre_dark;
    if (dark < 0)
        (void)sui_query_comp_state(&dark, NULL);
    if (dark < 0)
        dark = g_dark_mode;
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

static void sui_apply_appearance_toggle(int new_dark) {
    new_dark = new_dark ? 1 : 0;
    CFTypeRef val = new_dark ? (CFTypeRef)CFSTR("Dark") : NULL;
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), val, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);

    if (g_cid != 0)
        (void)SLSSetAppearanceMode(g_cid, new_dark);

    g_last_sls_dark = new_dark;

    pthread_mutex_lock(&g_lock);
    int changed = (g_dark_mode != new_dark);
    g_dark_mode = new_dark;
    if (changed) {
        g_theme_change_count++;
        sui_invalidate_sym_cache_locked();
    }
    sui_apply_window_materials_locked();
    sui_render_locked();
    if (g_active_popover != SUI_POPOVER_NONE)
        sui_render_popover_locked();
    if (g_active_menu_idx >= 0)
        sui_render_menu_locked();
    if (g_active_submenu_row >= 0)
        sui_render_submenu_locked();
    pthread_mutex_unlock(&g_lock);

    notify_post("org.edenos.harmony.themeChanged");
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterPostNotification(dist, CFSTR("AppleInterfaceThemeChangedNotification"),
                                             NULL, NULL, true);
    }
    fprintf(stderr, "SYSTEMUISERVER: appearance switched to %s\n", new_dark ? "Dark" : "Light");
}

static int sui_read_cf_dark_mode(void) {
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFTypeRef val =
        CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    int dark = 0;
    if (val != NULL) {
        if (CFGetTypeID(val) == CFStringGetTypeID() &&
            CFStringCompare((CFStringRef)val, CFSTR("Dark"), kCFCompareCaseInsensitive) ==
                kCFCompareEqualTo) {
            dark = 1;
        }
        CFRelease(val);
    }
    return dark;
}

static void sui_theme_changed_cb(CFNotificationCenterRef center, void *observer,
                                 CFNotificationName name, const void *object,
                                 CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)object;
    (void)userInfo;
    int dark = g_dark_mode;
    uint32_t fam = g_harmony_family, acc = g_harmony_accent, blur = g_harmony_blur;
    (void)sui_sync_harmony_prefs(-1, &dark, &fam, &acc, &blur);
    if (name != NULL && CFStringCompare(name, CFSTR("AppleInterfaceThemeChangedNotification"), 0) ==
                            kCFCompareEqualTo) {
        int cf_dark = sui_read_cf_dark_mode();
        if (cf_dark != dark) {
            dark = cf_dark;
            if (g_cid != 0)
                (void)SLSSetAppearanceMode(g_cid, dark);
        }
    }
    g_last_sls_dark = dark;
    pthread_mutex_lock(&g_lock);
    g_dark_mode = dark;
    g_harmony_family = fam;
    g_harmony_accent = acc;
    g_harmony_blur = blur;
    g_theme_change_count++;
    sui_invalidate_sym_cache_locked();
    sui_apply_window_materials_locked();
    sui_render_locked();
    if (g_active_popover != SUI_POPOVER_NONE)
        sui_render_popover_locked();
    if (g_active_menu_idx >= 0)
        sui_render_menu_locked();
    if (g_active_submenu_row >= 0)
        sui_render_submenu_locked();
    sui_write_ready_locked();
    pthread_mutex_unlock(&g_lock);
    fprintf(stderr,
            "SYSTEMUISERVER: observed Harmony theme change dark=%d family=%u accent=%u blur=%u\n",
            dark, fam, acc, blur);
}

/* ---- CoreAudio HAL Live Mixer & Property Listener ---- */

static void sui_read_audio_state(AudioDeviceID dev, float *out_vol, int *out_muted) {
    float vol = 0.75f;
    int muted = 0;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
            noErr)
            dev = kAudioObjectUnknown;
    }
    if (dev != kAudioObjectUnknown) {
        Float32 v = 0.75f;
        UInt32 sz = sizeof(v);
        AudioObjectPropertyAddress vaddr = {kAudioDevicePropertyVolumeScalar,
                                            kAudioObjectPropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(dev, &vaddr, 0, NULL, &sz, &v) == noErr)
            vol = v;
        UInt32 m = 0;
        sz = sizeof(m);
        AudioObjectPropertyAddress maddr = {kAudioDevicePropertyMute,
                                            kAudioObjectPropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(dev, &maddr, 0, NULL, &sz, &m) == noErr)
            muted = (m != 0) ? 1 : 0;
    }
    if (out_vol)
        *out_vol = vol;
    if (out_muted)
        *out_muted = muted;
}

static int sui_set_hal_volume(float vol) {
    if (vol < 0.0f)
        vol = 0.0f;
    if (vol > 1.0f)
        vol = 1.0f;
    AudioDeviceID dev = g_audio_dev;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
            noErr)
            return -1;
        g_audio_dev = dev;
    }
    Float32 v = vol;
    AudioObjectPropertyAddress vaddr = {kAudioDevicePropertyVolumeScalar,
                                        kAudioObjectPropertyScopeOutput,
                                        kAudioObjectPropertyElementMain};
    OSStatus st = AudioObjectSetPropertyData(dev, &vaddr, 0, NULL, sizeof(v), &v);
    if (st == noErr) {
        pthread_mutex_lock(&g_lock);
        g_audio_vol = v;
        sui_render_locked();
        if (g_active_popover == SUI_POPOVER_SOUND)
            sui_render_popover_locked();
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    return -1;
}

static int sui_set_hal_mute(int muted) {
    AudioDeviceID dev = g_audio_dev;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                           kAudioObjectPropertyScopeGlobal,
                                           kAudioObjectPropertyElementMain};
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) !=
            noErr)
            return -1;
        g_audio_dev = dev;
    }
    UInt32 m = muted ? 1u : 0u;
    AudioObjectPropertyAddress maddr = {kAudioDevicePropertyMute, kAudioObjectPropertyScopeOutput,
                                        kAudioObjectPropertyElementMain};
    OSStatus st = AudioObjectSetPropertyData(dev, &maddr, 0, NULL, sizeof(m), &m);
    if (st == noErr) {
        pthread_mutex_lock(&g_lock);
        g_audio_muted = (m != 0) ? 1 : 0;
        sui_render_locked();
        if (g_active_popover == SUI_POPOVER_SOUND)
            sui_render_popover_locked();
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    return -1;
}

static OSStatus sui_audio_prop_listener(AudioObjectID inObjectID, UInt32 inNumberAddresses,
                                        const AudioObjectPropertyAddress inAddresses[],
                                        void *inClientData) {
    (void)inNumberAddresses;
    (void)inAddresses;
    (void)inClientData;
    float vol = 0.75f;
    int muted = 0;
    sui_read_audio_state(inObjectID, &vol, &muted);
    pthread_mutex_lock(&g_lock);
    /* Our own changes come back here too; they are already on screen. */
    int changed = (vol != g_audio_vol || muted != g_audio_muted);
    g_audio_vol = vol;
    g_audio_muted = muted;
    g_audio_callback_count++;
    if (changed) {
        sui_render_locked();
        if (g_active_popover == SUI_POPOVER_SOUND)
            sui_render_popover_locked();
    } else {
        sui_write_ready_locked();
    }
    pthread_mutex_unlock(&g_lock);
    return noErr;
}

static void sui_init_audio_listeners(void) {
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    AudioObjectPropertyAddress addr = {kAudioHardwarePropertyDefaultOutputDevice,
                                       kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) == noErr &&
        dev != kAudioObjectUnknown) {
        g_audio_dev = dev;
        AudioObjectPropertyAddress vaddr = {kAudioDevicePropertyVolumeScalar,
                                            kAudioObjectPropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        AudioObjectPropertyAddress maddr = {kAudioDevicePropertyMute,
                                            kAudioObjectPropertyScopeOutput,
                                            kAudioObjectPropertyElementMain};
        (void)AudioObjectAddPropertyListener(dev, &vaddr, sui_audio_prop_listener, NULL);
        (void)AudioObjectAddPropertyListener(dev, &maddr, sui_audio_prop_listener, NULL);
    }
}

/* ---- System Status Readers (Clock, CoreWLAN/SystemConfiguration/DNS, CoreAudio, Theme) ---- */

static void sui_read_dns_servers(char *out, size_t out_sz) {
    out[0] = '\0';
    SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("SystemUIServer"), NULL, NULL);
    if (store != NULL) {
        CFStringRef keys[2] = {CFSTR("State:/Network/Global/DNS"),
                               CFSTR("Setup:/Network/Global/DNS")};
        for (int k = 0; k < 2 && out[0] == '\0'; k++) {
            CFPropertyListRef pl = SCDynamicStoreCopyValue(store, keys[k]);
            if (pl != NULL) {
                if (CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
                    CFArrayRef addrs = (CFArrayRef)CFDictionaryGetValue((CFDictionaryRef)pl,
                                                                        CFSTR("ServerAddresses"));
                    if (addrs != NULL && CFGetTypeID(addrs) == CFArrayGetTypeID()) {
                        CFIndex cnt = CFArrayGetCount(addrs);
                        for (CFIndex i = 0; i < cnt && i < 3; i++) {
                            CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(addrs, i);
                            char tmp[32] = "";
                            if (s && CFGetTypeID(s) == CFStringGetTypeID() &&
                                CFStringGetCString(s, tmp, sizeof(tmp), kCFStringEncodingUTF8)) {
                                if (out[0] != '\0')
                                    strncat(out, ", ", out_sz - strlen(out) - 1);
                                strncat(out, tmp, out_sz - strlen(out) - 1);
                            }
                        }
                    }
                }
                CFRelease(pl);
            }
        }
        CFRelease(store);
    }
    if (out[0] == '\0') {
        FILE *f = fopen("/etc/resolv.conf", "r");
        if (f != NULL) {
            char line[128];
            while (fgets(line, sizeof(line), f)) {
                char ns[64];
                if (sscanf(line, "nameserver %63s", ns) == 1) {
                    if (out[0] != '\0')
                        strncat(out, ", ", out_sz - strlen(out) - 1);
                    strncat(out, ns, out_sz - strlen(out) - 1);
                    if (strlen(out) > 42)
                        break;
                }
            }
            fclose(f);
        }
    }
    if (out[0] == '\0')
        snprintf(out, out_sz, "None");
}

static void sui_refresh_clock_only(void) {
    time_t now = time(NULL);
    struct tm tm_now;
    char cbuf[24], dbuf[48], tzbuf[32];
    if (localtime_r(&now, &tm_now) != NULL) {
        char daybuf[16];
        strftime(daybuf, sizeof(daybuf), "%a", &tm_now);
        int h12 = tm_now.tm_hour % 12;
        if (h12 == 0)
            h12 = 12;
        const char *ampm = (tm_now.tm_hour >= 12) ? "PM" : "AM";
        snprintf(cbuf, sizeof(cbuf), "%s %02d:%02d %s", daybuf, h12, tm_now.tm_min, ampm);
        strftime(dbuf, sizeof(dbuf), "%A, %B %d, %Y", &tm_now);
        const char *tzn = (tm_now.tm_zone && tm_now.tm_zone[0]) ? tm_now.tm_zone : "UTC";
        snprintf(tzbuf, sizeof(tzbuf), "%s", tzn);
    } else {
        snprintf(cbuf, sizeof(cbuf), "Sat 12:00 AM");
        snprintf(dbuf, sizeof(dbuf), "Saturday, January 1, 2026");
        snprintf(tzbuf, sizeof(tzbuf), "UTC");
    }
    pthread_mutex_lock(&g_lock);
    strncpy(g_clock_str, cbuf, sizeof(g_clock_str) - 1);
    g_clock_str[sizeof(g_clock_str) - 1] = '\0';
    strncpy(g_date_str, dbuf, sizeof(g_date_str) - 1);
    g_date_str[sizeof(g_date_str) - 1] = '\0';
    strncpy(g_tz_str, tzbuf, sizeof(g_tz_str) - 1);
    g_tz_str[sizeof(g_tz_str) - 1] = '\0';
    pthread_mutex_unlock(&g_lock);
}

static void sui_refresh_system_status(int include_wifi_scan) {
    sui_refresh_clock_only();

    /* 1. Theme (sync live SkyLightServer Harmony state) */
    int dark = g_dark_mode;
    uint32_t fam = g_harmony_family, acc = g_harmony_accent, blur = g_harmony_blur;
    (void)sui_sync_harmony_prefs(-1, &dark, &fam, &acc, &blur);
    g_last_sls_dark = dark;
    g_harmony_family = fam;
    g_harmony_accent = acc;
    g_harmony_blur = blur;

    /* 2. Network / Wi-Fi (CoreWLAN + SystemConfiguration + getifaddrs) */
    int wifi = 0, net = 0, rssi = 0;
    char ssid[48] = "";
    char ipv4[32] = "Not Connected";
    char ifname[16] = "en0";
    char dns[64] = "";
    sui_wifi_scan_entry_t scans[SUI_MAX_SCAN];
    int scan_cnt = 0;

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CWWiFiClient *wc = [CWWiFiClient sharedWiFiClient];
    CWInterface *iface = wc ? [wc interface] : nil;
    if (iface != nil && [iface powerOn]) {
        wifi = 1;
        NSString *nsSsid = [iface ssid];
        if (nsSsid != nil && [nsSsid length] > 0)
            strncpy(ssid, [nsSsid UTF8String], sizeof(ssid) - 1);
        rssi = (int)[iface rssiValue];
        if (include_wifi_scan) {
            NSError *err = nil;
            NSSet *nets = [iface scanForNetworksWithSSID:nil error:&err];
            if (nets != nil) {
                for (CWNetwork *n in nets) {
                    if (scan_cnt >= SUI_MAX_SCAN)
                        break;
                    NSString *s = [n ssid];
                    if (s != nil && [s length] > 0) {
                        strncpy(scans[scan_cnt].ssid, [s UTF8String],
                                sizeof(scans[scan_cnt].ssid) - 1);
                        scans[scan_cnt].ssid[sizeof(scans[scan_cnt].ssid) - 1] = '\0';
                        scans[scan_cnt].rssi = (int)[n rssiValue];
                        scan_cnt++;
                    }
                }
            }
        }
    }
    [pool release];

    /* Enumerate live non-loopback IPv4 interfaces via getifaddrs().
     * Never report lo0 / 127.0.0.1 as an active Ethernet/Wi-Fi address. */
    int best_prio = 0;
    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) == 0 && ifap != NULL) {
        for (struct ifaddrs *ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
            if (!ifa->ifa_name)
                continue;
            if ((ifa->ifa_flags & IFF_LOOPBACK) != 0 || strncmp(ifa->ifa_name, "lo", 2) == 0)
                continue;
            int is_en = (strncmp(ifa->ifa_name, "en", 2) == 0);
            int is_up = ((ifa->ifa_flags & IFF_UP) != 0);
            int is_running = ((ifa->ifa_flags & IFF_RUNNING) != 0);
            if (is_en && is_up && is_running && best_prio == 0) {
                strncpy(ifname, ifa->ifa_name, sizeof(ifname) - 1);
                ifname[sizeof(ifname) - 1] = '\0';
            }
            if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET) {
                struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
                uint32_t addr_h = ntohl(sin->sin_addr.s_addr);
                if (addr_h == 0u || (addr_h >> 24) == 127u)
                    continue;
                int is_ll = ((addr_h >> 16) == 0xA9FEu);
                char abuf[INET_ADDRSTRLEN] = "";
                if (inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf)) != NULL) {
                    int prio = 0;
                    if (is_en && is_up && is_running && !is_ll)
                        prio = 5;
                    else if (is_en && is_up && !is_ll)
                        prio = 4;
                    else if (!is_en && is_up && is_running && !is_ll)
                        prio = 3;
                    else if (is_up && !is_ll)
                        prio = 2;
                    else if (is_en && is_up)
                        prio = 1;
                    if (prio > best_prio) {
                        best_prio = prio;
                        strncpy(ipv4, abuf, sizeof(ipv4) - 1);
                        ipv4[sizeof(ipv4) - 1] = '\0';
                        strncpy(ifname, ifa->ifa_name, sizeof(ifname) - 1);
                        ifname[sizeof(ifname) - 1] = '\0';
                        net = 1;
                    }
                }
            }
        }
        freeifaddrs(ifap);
    }

    /* Fallback probe via SIOCGIFADDR on en0/en1 if getifaddrs yielded no non-loopback IPv4 */
    if (best_prio == 0) {
        int sfd = socket(AF_INET, SOCK_DGRAM, 0);
        if (sfd >= 0) {
            static const char *const k_ifnames[] = {"en0", "en1", NULL};
            for (int i = 0; k_ifnames[i] != NULL; i++) {
                struct ifreq ifr;
                memset(&ifr, 0, sizeof(ifr));
                strncpy(ifr.ifr_name, k_ifnames[i], sizeof(ifr.ifr_name) - 1);
                if (ioctl(sfd, SIOCGIFFLAGS, &ifr) != 0)
                    continue;
                if ((ifr.ifr_flags & IFF_UP) == 0 || (ifr.ifr_flags & IFF_LOOPBACK) != 0)
                    continue;
                memset(&ifr, 0, sizeof(ifr));
                strncpy(ifr.ifr_name, k_ifnames[i], sizeof(ifr.ifr_name) - 1);
                if (ioctl(sfd, SIOCGIFADDR, &ifr) == 0 && ifr.ifr_addr.sa_family == AF_INET) {
                    struct sockaddr_in *sin = (struct sockaddr_in *)&ifr.ifr_addr;
                    uint32_t addr_h = ntohl(sin->sin_addr.s_addr);
                    if (addr_h != 0u && (addr_h >> 24) != 127u) {
                        char abuf[INET_ADDRSTRLEN] = "";
                        if (inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf)) != NULL) {
                            strncpy(ipv4, abuf, sizeof(ipv4) - 1);
                            ipv4[sizeof(ipv4) - 1] = '\0';
                            strncpy(ifname, k_ifnames[i], sizeof(ifname) - 1);
                            ifname[sizeof(ifname) - 1] = '\0';
                            best_prio = 4;
                            net = 1;
                            break;
                        }
                    }
                }
            }
            close(sfd);
        }
    }

    /* Fallback probe via SCDynamicStore State:/Network/Interface/en{0,1}/IPv4 */
    if (best_prio == 0 && include_wifi_scan) {
        SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("SystemUIServer"), NULL, NULL);
        if (store != NULL) {
            static const char *const k_sc_ifs[] = {"en0", "en1", NULL};
            for (int i = 0; k_sc_ifs[i] != NULL && best_prio == 0; i++) {
                char kbuf[64];
                snprintf(kbuf, sizeof(kbuf), "State:/Network/Interface/%s/IPv4", k_sc_ifs[i]);
                CFStringRef key = CFStringCreateWithCString(NULL, kbuf, kCFStringEncodingUTF8);
                if (key) {
                    CFPropertyListRef val = SCDynamicStoreCopyValue(store, key);
                    if (val && CFGetTypeID(val) == CFDictionaryGetTypeID()) {
                        CFArrayRef addrs = (CFArrayRef)CFDictionaryGetValue((CFDictionaryRef)val,
                                                                            CFSTR("Addresses"));
                        if (addrs && CFGetTypeID(addrs) == CFArrayGetTypeID() &&
                            CFArrayGetCount(addrs) > 0) {
                            CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(addrs, 0);
                            char abuf[INET_ADDRSTRLEN] = "";
                            if (s && CFGetTypeID(s) == CFStringGetTypeID() &&
                                CFStringGetCString(s, abuf, sizeof(abuf), kCFStringEncodingUTF8)) {
                                struct in_addr ia;
                                if (inet_pton(AF_INET, abuf, &ia) == 1) {
                                    uint32_t addr_h = ntohl(ia.s_addr);
                                    if (addr_h != 0u && (addr_h >> 24) != 127u) {
                                        strncpy(ipv4, abuf, sizeof(ipv4) - 1);
                                        ipv4[sizeof(ipv4) - 1] = '\0';
                                        strncpy(ifname, k_sc_ifs[i], sizeof(ifname) - 1);
                                        ifname[sizeof(ifname) - 1] = '\0';
                                        best_prio = 3;
                                        net = 1;
                                    }
                                }
                            }
                        }
                    }
                    if (val)
                        CFRelease(val);
                    CFRelease(key);
                }
            }
            CFRelease(store);
        }
    }
    sui_read_dns_servers(dns, sizeof(dns));

    /* 3. Audio Volume (CoreAudio HAL) */
    float vol = 0.75f;
    int muted = 0;
    sui_read_audio_state(g_audio_dev, &vol, &muted);

    pthread_mutex_lock(&g_lock);
    int dark_changed = (g_dark_mode != dark);
    g_dark_mode = dark;
    g_wifi_up = wifi;
    g_net_up = net;
    g_wifi_rssi = rssi;
    strncpy(g_wifi_ssid, ssid, sizeof(g_wifi_ssid) - 1);
    g_wifi_ssid[sizeof(g_wifi_ssid) - 1] = '\0';
    strncpy(g_ipv4_str, ipv4, sizeof(g_ipv4_str) - 1);
    g_ipv4_str[sizeof(g_ipv4_str) - 1] = '\0';
    strncpy(g_if_name, ifname, sizeof(g_if_name) - 1);
    g_if_name[sizeof(g_if_name) - 1] = '\0';
    strncpy(g_dns_str, dns, sizeof(g_dns_str) - 1);
    g_dns_str[sizeof(g_dns_str) - 1] = '\0';
    if (include_wifi_scan) {
        g_wifi_scan_count = scan_cnt;
        for (int i = 0; i < scan_cnt; i++)
            g_wifi_scans[i] = scans[i];
    }
    g_audio_muted = muted;
    g_audio_vol = vol;
    if (dark_changed) {
        sui_invalidate_sym_cache_locked();
        sui_apply_window_materials_locked();
    }
    pthread_mutex_unlock(&g_lock);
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
    req.header.msgh_remote_port = g_carender;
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
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_FLUSH;
    req.wid = wid;
    req.dirty_w = w * g_scale_i;
    req.dirty_h = h * g_scale_i;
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

/* ---- Icon Drawing Helpers (CoreUI Vector Symbols + Safe Fallback) ---- */

static inline float sui_sdf_seg(float px, float py, float ax, float ay, float bx, float by) {
    float pax = px - ax, pay = py - ay;
    float bax = bx - ax, bay = by - ay;
    float den = bax * bax + bay * bay;
    float h = (den > 1e-6f) ? ((pax * bax + pay * bay) / den) : 0.0f;
    if (h < 0.0f)
        h = 0.0f;
    else if (h > 1.0f)
        h = 1.0f;
    float dx = pax - bax * h;
    float dy = pay - bay * h;
    return sqrtf(dx * dx + dy * dy);
}

static inline float sui_sdf_arc_cs(float rx, float ry, float radius, float ch, float sh) {
    if (ry * ch < rx * sh)
        return fabsf(sqrtf(rx * rx + ry * ry) - radius);
    float ex = rx - radius * ch;
    float ey = ry - radius * sh;
    return sqrtf(ex * ex + ey * ey);
}

static inline float sui_sdf_rbox(float px, float py, float cx, float cy, float hx, float hy,
                                 float rad) {
    float qx = fabsf(px - cx) - (hx - rad);
    float qy = fabsf(py - cy) - (hy - rad);
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float in_d = fminf(fmaxf(qx, qy), 0.0f);
    return sqrtf(ox * ox + oy * oy) + in_d - rad;
}

static void sui_draw_wifi_icon_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int cx_pt,
                                  int cy_pt, double pt_size, int up, uint8_t r, uint8_t g,
                                  uint8_t b, uint8_t a) {
    if (a == 0 || pt_size <= 0.0)
        return;
    /* Crisp analytical SDF vector Wi-Fi (3 concentric rounded-cap arcs + dot,
     * plus diagonal knockout slash when disconnected) at both 1x and 2x HiDPI. */
    float sc = (float)g_scale_i;
    float sz = (float)pt_size * sc;
    float cx = (float)cx_pt * sc;
    float cy = (float)cy_pt * sc;
    float ox = cx;
    float oy = cy + 0.28f * sz;
    float ht = fmaxf(0.58f, 0.055f * sz);
    float r_dot = fmaxf(1.05f, 0.088f * sz);
    float r1 = 0.24f * sz;
    float r2 = 0.43f * sz;
    float r3 = 0.62f * sz;
    const float ch = 0.7518057f; /* cosf(0.72f) */
    const float sh = 0.6593847f; /* sinf(0.72f) */

    float sx0 = cx - 0.36f * sz, sy0 = cy - 0.32f * sz;
    float sx1 = cx + 0.36f * sz, sy1 = cy + 0.34f * sz;

    int x0 = (int)floorf(cx - 0.62f * sz);
    int x1 = (int)ceilf(cx + 0.62f * sz);
    int y0 = (int)floorf(cy - 0.56f * sz);
    int y1 = (int)ceilf(cy + 0.56f * sz);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 >= W_px)
        x1 = W_px - 1;
    if (y1 >= H_px)
        y1 = H_px - 1;

    for (int py = y0; py <= y1; py++) {
        float fy = (float)py + 0.5f;
        for (int px = x0; px <= x1; px++) {
            float fx = (float)px + 0.5f;
            float d_dot = sqrtf((fx - ox) * (fx - ox) + (fy - oy) * (fy - oy)) - r_dot;
            float arx = -(fy - oy);
            float ary = fabsf(fx - ox);
            float d1 = sui_sdf_arc_cs(arx, ary, r1, ch, sh) - ht;
            float d2 = sui_sdf_arc_cs(arx, ary, r2, ch, sh) - ht;
            float d3 = sui_sdf_arc_cs(arx, ary, r3, ch, sh) - ht;
            float d = fminf(fminf(d_dot, d1), fminf(d2, d3));
            if (!up) {
                float d_sl = sui_sdf_seg(fx, fy, sx0, sy0, sx1, sy1);
                /* Carve a clean gap around the slash before unioning it */
                float gap = ht * 2.1f;
                d = fmaxf(d, gap - d_sl);
                d = fminf(d, d_sl - ht);
            }
            if (d < 0.5f) {
                float cov = 0.5f - d;
                if (cov > 1.0f)
                    cov = 1.0f;
                uint8_t pa = (uint8_t)lroundf(cov * (float)a);
                if (pa > 0)
                    sui_put_px(base, bpr, W_px, H_px, px, py, r, g, b, pa);
            }
        }
    }
}

static void sui_draw_volume_icon_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int cx_pt,
                                    int cy_pt, double pt_size, int muted, float vol, uint8_t r,
                                    uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0 || pt_size <= 0.0)
        return;
    /* Crisp analytical SDF vector Sound icon (speaker cabinet + flared cone +
     * 1-3 curved sound-wave arcs, or diagonal knockout slash when muted). */
    float sc = (float)g_scale_i;
    float sz = (float)pt_size * sc;
    float cx = (float)cx_pt * sc;
    float cy = (float)cy_pt * sc;
    float ht = fmaxf(0.52f, 0.048f * sz);

    /* Speaker rear cabinet */
    float bx = cx - 0.32f * sz;
    float bhx = 0.11f * sz;
    float bhy = 0.14f * sz;
    float brad = fmaxf(0.4f, 0.035f * sz);

    /* Speaker flared acoustic cone (symmetric trapezoid from x0..x1) */
    float cx0 = cx - 0.25f * sz;
    float cx1 = cx - 0.01f * sz;
    float cy0 = 0.14f * sz;
    float cy1 = 0.33f * sz;
    float cdx = cx1 - cx0;
    float cdy = cy1 - cy0;
    float clen = sqrtf(cdx * cdx + cdy * cdy);
    float nx = -cdy / clen;
    float ny = cdx / clen;

    /* Sound-wave arc center */
    float wx = cx - 0.02f * sz;
    float wy = cy;
    int waves = 0;
    if (!muted) {
        if (vol > 0.66f)
            waves = 3;
        else if (vol > 0.33f)
            waves = 2;
        else if (vol > 0.02f)
            waves = 1;
    }

    float sx0 = cx - 0.38f * sz, sy0 = cy - 0.34f * sz;
    float sx1 = cx + 0.38f * sz, sy1 = cy + 0.34f * sz;

    int x0 = (int)floorf(cx - 0.56f * sz);
    int x1 = (int)ceilf(cx + 0.58f * sz);
    int y0 = (int)floorf(cy - 0.52f * sz);
    int y1 = (int)ceilf(cy + 0.52f * sz);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 >= W_px)
        x1 = W_px - 1;
    if (y1 >= H_px)
        y1 = H_px - 1;

    for (int py = y0; py <= y1; py++) {
        float fy = (float)py + 0.5f;
        float ay = fabsf(fy - cy);
        for (int px = x0; px <= x1; px++) {
            float fx = (float)px + 0.5f;
            float d_box = sui_sdf_rbox(fx, fy, bx, cy, bhx, bhy, brad);

            /* Exact SDF of symmetric flared cone */
            float d_l = cx0 - fx;
            float d_r = fx - cx1;
            float d_s = (fx - cx0) * nx + (ay - cy0) * ny;
            float d_cone_in = fmaxf(fmaxf(d_l, d_r), d_s);
            float d_cone;
            if (d_cone_in <= 0.0f) {
                d_cone = d_cone_in;
            } else {
                float e1 = sui_sdf_seg(fx, ay, cx0, cy0, cx1, cy1);
                float e2 = sui_sdf_seg(fx, ay, cx1, 0.0f, cx1, cy1);
                float e3 = sui_sdf_seg(fx, ay, cx0, 0.0f, cx0, cy0);
                d_cone = fminf(fminf(e1, e2), e3);
            }
            d_cone -= fmaxf(0.25f, 0.025f * sz);

            float d = fminf(d_box, d_cone);
            float wrx = fx - wx;
            float wry = fabsf(fy - wy);
            if (waves >= 1) {
                float d1 = sui_sdf_arc_cs(wrx, wry, 0.16f * sz, 0.8138785f, 0.5810352f) - ht;
                d = fminf(d, d1);
            }
            if (waves >= 2) {
                float d2 = sui_sdf_arc_cs(wrx, wry, 0.29f * sz, 0.7775727f, 0.6287930f) - ht;
                d = fminf(d, d2);
            }
            if (waves >= 3) {
                float d3 = sui_sdf_arc_cs(wrx, wry, 0.42f * sz, 0.7518057f, 0.6593847f) - ht;
                d = fminf(d, d3);
            }
            if (muted) {
                float d_sl = sui_sdf_seg(fx, fy, sx0, sy0, sx1, sy1);
                float gap = ht * 2.1f;
                d = fmaxf(d, gap - d_sl);
                d = fminf(d, d_sl - ht);
            }
            if (d < 0.5f) {
                float cov = 0.5f - d;
                if (cov > 1.0f)
                    cov = 1.0f;
                uint8_t pa = (uint8_t)lroundf(cov * (float)a);
                if (pa > 0)
                    sui_put_px(base, bpr, W_px, H_px, px, py, r, g, b, pa);
            }
        }
    }
}

static void sui_draw_appearance_icon_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int cx_pt,
                                        int cy_pt, double pt_size, int dark, uint8_t r, uint8_t g,
                                        uint8_t b, uint8_t a) {
    const char *sym = dark ? "moon.fill" : "sun.max.fill";
    if (sui_draw_symbol_pt(base, bpr, W_px, H_px, cx_pt, cy_pt, sym, pt_size, r, g, b, a))
        return;
    int sc = g_scale_i;
    fill_rounded_rect_px(base, bpr, W_px, H_px, (cx_pt - 5) * sc, (cy_pt - 5) * sc, 10 * sc,
                         10 * sc, 5.0f * (float)sc, r, g, b, a);
}

/* Blit an optional client-provided IOSurfaceID icon scaled to 16x16 pt */
static void sui_blit_surface_icon_pt(uint8_t *base, size_t bpr, int W_px, int H_px, int dx0_pt,
                                     int dy0_pt, uint32_t sid) {
    if (sid == 0)
        return;
    IOSurfaceRef icon = IOSurfaceLookup(sid);
    if (!icon)
        return;
    if (IOSurfaceLock(icon, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
        size_t iw = IOSurfaceGetWidth(icon);
        size_t ih = IOSurfaceGetHeight(icon);
        size_t ibpr = IOSurfaceGetBytesPerRow(icon);
        const uint8_t *ibase = (const uint8_t *)IOSurfaceGetBaseAddress(icon);
        if (ibase && iw > 0 && ih > 0 && ibpr >= iw * 4) {
            int tw = 16 * g_scale_i;
            int th = 16 * g_scale_i;
            int dx0 = dx0_pt * g_scale_i;
            int dy0 = dy0_pt * g_scale_i;
            for (int y = 0; y < th; y++) {
                size_t sy = ((size_t)y * ih) / (size_t)th;
                const uint32_t *srow = (const uint32_t *)(ibase + sy * ibpr);
                for (int x = 0; x < tw; x++) {
                    size_t sx = ((size_t)x * iw) / (size_t)tw;
                    uint32_t px = srow[sx];
                    uint8_t a = (uint8_t)((px >> 24) & 0xFF);
                    uint8_t r = (uint8_t)((px >> 16) & 0xFF);
                    uint8_t g = (uint8_t)((px >> 8) & 0xFF);
                    uint8_t b = (uint8_t)(px & 0xFF);
                    if (a > 0)
                        sui_put_px(base, bpr, W_px, H_px, dx0 + x, dy0 + y, r, g, b, a);
                }
            }
        }
        IOSurfaceUnlock(icon, kIOSurfaceLockReadOnly, NULL);
    }
    CFRelease(icon);
}

/* ---- Rendering: Menu Bar Strip & Popovers ---- */

static int sui_collect_sorted_visible_items_locked(int out_indices[SUI_MAX_CLIENT_ITEMS]) {
    int cnt = 0;
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_items[i].used && g_items[i].visible)
            out_indices[cnt++] = i;
    }
    /* Deterministic insertion sort by ascending item_id (immune to slot reuse) */
    for (int i = 1; i < cnt; i++) {
        int key = out_indices[i];
        int j = i - 1;
        while (j >= 0 && g_items[out_indices[j]].item_id > g_items[key].item_id) {
            out_indices[j + 1] = out_indices[j];
            j--;
        }
        out_indices[j + 1] = key;
    }
    return cnt;
}

static void sui_write_ready_locked(void) {
    FILE *f = fopen("/tmp/systemuiserver.ready", "w");
    if (!f)
        return;
    uint32_t open_surf =
        ((g_active_menu_idx >= 0) ? 1u : 0u) + ((g_active_popover != SUI_POPOVER_NONE) ? 1u : 0u);
    fprintf(f,
            "ready=1 pid=%d x=%d y=0 w=%d h=%d disp_w=%d disp_h=%d dark=%d locked=%d scale=%.1f "
            "popover=%u menu=%d submenu=%d open_surfaces=%u hover_builtin=%d hover_item=%d "
            "clock=\"%s\" net=%d wifi=%d ipv4=\"%s\" vol=%.2f muted=%d\n",
            (int)getpid(), g_strip_x, SUI_STRIP_W, SUI_STRIP_H, g_disp_w, g_disp_h, g_dark_mode,
            g_lock_state.locked, g_scale, g_active_popover, g_active_menu_idx, g_active_submenu_row,
            open_surf, g_hover_builtin, g_hover_item_id, g_clock_str, g_net_up, g_wifi_up,
            g_ipv4_str, g_audio_vol, g_audio_muted);
    for (int i = 0; i < g_mb_title_count; i++) {
        fprintf(f, "menubar[%d]=%s cx=%d cy=%d x=%d w=%d\n", i, g_mb_titles[i].title,
                g_mb_titles[i].x + g_mb_titles[i].w / 2, SUI_STRIP_H / 2, g_mb_titles[i].x,
                g_mb_titles[i].w);
    }
    fprintf(f, "builtin sound_cx=%d net_cx=%d theme_cx=%d clock_cx=%d cy=%d\n",
            g_strip_x + g_vol_x + g_vol_w / 2, g_strip_x + g_wifi_x + g_wifi_w / 2,
            g_strip_x + g_theme_x + g_theme_w / 2, g_strip_x + g_clock_x + g_clock_w / 2,
            SUI_STRIP_H / 2);
    int order[SUI_MAX_CLIENT_ITEMS];
    int n = sui_collect_sorted_visible_items_locked(order);
    for (int k = 0; k < n; k++) {
        sui_client_item_t *it = &g_items[order[k]];
        if (it->local_w <= 0)
            continue;
        fprintf(f, "item[%u]=%s cx=%d cy=%d x=%d w=%d sid=%u\n", it->item_id, it->title,
                g_strip_x + it->local_x + it->local_w / 2, SUI_STRIP_H / 2, g_strip_x + it->local_x,
                it->local_w, it->icon_surface_id);
    }
    fclose(f);
}

static void sui_render_locked(void) {
    if (!g_surf && !g_lock_state.locked)
        return;
    int W = SUI_STRIP_W, H = SUI_STRIP_H;
    int do_draw = (g_surf != NULL && g_surf_attached && !g_lock_state.locked);
    uint8_t *base = NULL;
    size_t bpr = 0;
    int W_px = 0, H_px = 0;
    if (do_draw) {
        if (IOSurfaceLock(g_surf, 0, NULL) != KERN_SUCCESS)
            return;
        base = (uint8_t *)IOSurfaceGetBaseAddress(g_surf);
        bpr = IOSurfaceGetBytesPerRow(g_surf);
        W_px = (int)IOSurfaceGetWidth(g_surf);
        H_px = (int)IOSurfaceGetHeight(g_surf);
        if (!base || bpr == 0 || W_px <= 0 || H_px <= 0) {
            IOSurfaceUnlock(g_surf, 0, NULL);
            return;
        }
        /* Transparent surface so SkyLightServer's real frosted translucent menu bar
         * shows seamlessly beneath all CoreUI status icons and CoreText clock. */
        base = eden_back_buffer_begin(&g_back, bpr * (size_t)H_px);
        if (!base) {
            IOSurfaceUnlock(g_surf, 0, NULL);
            return;
        }
    }

    /* High-contrast macOS Light / Dark ink & hover pill tokens
     * Dark Mode: crisp white rgba(255,255,255,0.95) over dark frosted bar
     * Light Mode: crisp dark charcoal rgba(0,0,0,0.89) over light frosted bar */
    uint8_t fg_r = g_dark_mode ? 255 : 0;
    uint8_t fg_g = g_dark_mode ? 255 : 0;
    uint8_t fg_b = g_dark_mode ? 255 : 0;
    uint8_t fg_a = g_dark_mode ? 245 : 230;
    uint8_t dim_r = g_dark_mode ? 172 : 96;
    uint8_t dim_g = g_dark_mode ? 178 : 102;
    uint8_t dim_b = g_dark_mode ? 190 : 114;
    uint8_t hl_r = g_dark_mode ? 255 : 0;
    uint8_t hl_g = g_dark_mode ? 255 : 0;
    uint8_t hl_b = g_dark_mode ? 255 : 0;
    uint8_t hl_a = g_dark_mode ? 36 : 24;
    uint8_t act_a = g_dark_mode ? 58 : 42;

    int rx = W - 10;

    /* 1. Clock (DDD h:mm AM/PM, rightmost, crisp 13pt CoreText).
     * Anchor the slot width to the widest 12-hour string ("Wed 00:00 PM")
     * with a 104pt floor so narrow weekdays ("Fri") or digits ("1:11")
     * never jitter adjacent Wi-Fi/Sound status items or popovers horizontally. */
    int clock_tw =
        do_draw ? sui_measure_text_pt(g_clock_str, 13.0f, 0) : ((int)strlen(g_clock_str) * 7);
    int ref_cw = do_draw ? (sui_measure_text_pt("Wed 00:00 PM", 13.0f, 0) + 14) : 104;
    if (ref_cw < 104)
        ref_cw = 104;
    int cw = clock_tw + 14;
    if (cw < ref_cw)
        cw = ref_cw;
    rx -= cw;
    g_clock_x = rx;
    g_clock_w = cw;
    if (do_draw) {
        if (g_active_popover == SUI_POPOVER_CLOCK || g_hover_builtin == SUI_POPOVER_CLOCK) {
            fill_rounded_rect_pt(base, bpr, W_px, H_px, rx, 3, cw, H - 6, 4.5f, hl_r, hl_g, hl_b,
                                 g_active_popover == SUI_POPOVER_CLOCK ? act_a : hl_a);
        }
        sui_draw_text_pt(base, bpr, W_px, H_px, rx + (cw - clock_tw) / 2, 0, H, g_clock_str, 13.0f,
                         0, fg_r, fg_g, fg_b, fg_a);
    }
    rx -= 4;

    /* 2. Appearance Quick-Toggle (CoreUI moon.fill / sun.max.fill) */
    int aw = 28;
    rx -= aw;
    g_theme_x = rx;
    g_theme_w = aw;
    if (do_draw) {
        if (g_active_popover == SUI_POPOVER_APPEARANCE ||
            g_hover_builtin == SUI_POPOVER_APPEARANCE) {
            fill_rounded_rect_pt(base, bpr, W_px, H_px, rx, 3, aw, H - 6, 4.5f, hl_r, hl_g, hl_b,
                                 g_active_popover == SUI_POPOVER_APPEARANCE ? act_a : hl_a);
        }
        sui_draw_appearance_icon_pt(base, bpr, W_px, H_px, rx + aw / 2, H / 2, 16.0, g_dark_mode,
                                    fg_r, fg_g, fg_b, fg_a);
    }
    rx -= 4;

    /* 3. Network / Wi-Fi Indicator (CoreUI wifi / wifi.slash) */
    int nw = 28;
    rx -= nw;
    g_wifi_x = rx;
    g_wifi_w = nw;
    if (do_draw) {
        if (g_active_popover == SUI_POPOVER_NETWORK || g_hover_builtin == SUI_POPOVER_NETWORK) {
            fill_rounded_rect_pt(base, bpr, W_px, H_px, rx, 3, nw, H - 6, 4.5f, hl_r, hl_g, hl_b,
                                 g_active_popover == SUI_POPOVER_NETWORK ? act_a : hl_a);
        }
        int net_active = (g_wifi_up || g_net_up);
        sui_draw_wifi_icon_pt(base, bpr, W_px, H_px, rx + nw / 2, H / 2, 16.5, net_active,
                              net_active ? fg_r : dim_r, net_active ? fg_g : dim_g,
                              net_active ? fg_b : dim_b, net_active ? fg_a : 210);
    }
    rx -= 4;

    /* 4. Sound / Volume Indicator (CoreUI speaker.wave.*.fill / speaker.slash.fill) */
    int vw = 28;
    rx -= vw;
    g_vol_x = rx;
    g_vol_w = vw;
    if (do_draw) {
        if (g_active_popover == SUI_POPOVER_SOUND || g_hover_builtin == SUI_POPOVER_SOUND) {
            fill_rounded_rect_pt(base, bpr, W_px, H_px, rx, 3, vw, H - 6, 4.5f, hl_r, hl_g, hl_b,
                                 g_active_popover == SUI_POPOVER_SOUND ? act_a : hl_a);
        }
        uint8_t ar = g_audio_muted ? (g_dark_mode ? 255 : 210) : fg_r;
        uint8_t ag = g_audio_muted ? (g_dark_mode ? 105 : 58) : fg_g;
        uint8_t ab = g_audio_muted ? (g_dark_mode ? 97 : 58) : fg_b;
        sui_draw_volume_icon_pt(base, bpr, W_px, H_px, rx + vw / 2, H / 2, 16.5, g_audio_muted,
                                g_audio_vol, ar, ag, ab, fg_a);
    }
    rx -= 6;

    /* Clear all client hit-test rects before packing */
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        g_items[i].local_x = 0;
        g_items[i].local_w = 0;
    }

    int order[SUI_MAX_CLIENT_ITEMS];
    int visible_count = sui_collect_sorted_visible_items_locked(order);

    /* Subtle translucent divider before third-party NSStatusItems */
    if (visible_count > 0) {
        rx -= 2;
        if (do_draw) {
            fill_rect_pt(base, bpr, W_px, H_px, rx, 6, 1, H - 12, g_dark_mode ? 255 : 20,
                         g_dark_mode ? 255 : 24, g_dark_mode ? 255 : 32, g_dark_mode ? 54 : 44);
        }
        rx -= 7;
    }

    /* 5. Third-party NSStatusItem tiles (deterministic ascending item_id, right-to-left) */
    for (int k = 0; k < visible_count; k++) {
        sui_client_item_t *it = &g_items[order[k]];
        int has_icon = (it->icon_surface_id != 0);
        const char *lbl = it->title[0] ? it->title : (has_icon ? "" : "*");
        int tw = do_draw ? sui_measure_text_pt(lbl, 12.0f, 0) : ((int)strlen(lbl) * 7);
        int iw = (has_icon ? 20 : 0) + tw + 14;
        if (it->length > 0.0f && (int)it->length > iw)
            iw = (int)it->length;
        if (iw < 26)
            iw = 26;
        if (rx - iw < 4)
            break;
        rx -= iw;
        it->local_x = rx;
        it->local_w = iw;
        if (do_draw) {
            int hovered = ((int)it->item_id == g_hover_item_id);
            uint8_t acc_r = 15, acc_g = 118, acc_b = 110;
            sui_get_accent_rgb(&acc_r, &acc_g, &acc_b);
            fill_rounded_rect_pt(base, bpr, W_px, H_px, rx, 3, iw, H - 6, 4.5f,
                                 hovered ? acc_r : hl_r, hovered ? acc_g : hl_g,
                                 hovered ? acc_b : hl_b, hovered ? 96 : (g_dark_mode ? 22 : 16));
            int content_x = rx + (iw - ((has_icon ? 20 : 0) + tw)) / 2;
            if (has_icon) {
                sui_blit_surface_icon_pt(base, bpr, W_px, H_px, content_x, (H - 16) / 2,
                                         it->icon_surface_id);
                content_x += 20;
            }
            if (lbl[0])
                sui_draw_text_pt(base, bpr, W_px, H_px, content_x, 0, H, lbl, 12.0f, 0, fg_r, fg_g,
                                 fg_b, fg_a);
        }
        rx -= 6;
    }

    if (do_draw) {
        eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_surf), bpr * (size_t)H_px);
        IOSurfaceUnlock(g_surf, 0, NULL);
        sui_sls_flush(g_wid, W, H);
    }
    sui_write_ready_locked();
}

static void sui_render_popover_locked(void) {
    if (!g_pop_surf || !g_pop_surf_attached || g_pop_wid == 0 ||
        g_active_popover == SUI_POPOVER_NONE)
        return;
    if (IOSurfaceLock(g_pop_surf, 0, NULL) != KERN_SUCCESS)
        return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_pop_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_pop_surf);
    int W_px = (int)IOSurfaceGetWidth(g_pop_surf);
    int H_px = (int)IOSurfaceGetHeight(g_pop_surf);
    if (!base || bpr == 0 || W_px <= 0 || H_px <= 0) {
        IOSurfaceUnlock(g_pop_surf, 0, NULL);
        return;
    }
    int W = SUI_POP_W, H = SUI_POP_H;

    /* Transparent surface: SkyLight compositor renders real frosted popover backdrop,
     * AA 11pt rounded corners, two-layer drop shadow, and 1px specular rim! */
    base = eden_back_buffer_begin(&g_back, bpr * (size_t)H_px);
    if (!base) {
        IOSurfaceUnlock(g_pop_surf, 0, NULL);
        return;
    }

    /* Semantic macOS Light / Dark tokens over frosted popover glass */
    uint8_t fg_r = g_dark_mode ? 255 : 18;
    uint8_t fg_g = g_dark_mode ? 255 : 22;
    uint8_t fg_b = g_dark_mode ? 255 : 30;
    uint8_t sub_r = g_dark_mode ? 198 : 74;
    uint8_t sub_g = g_dark_mode ? 204 : 82;
    uint8_t sub_b = g_dark_mode ? 216 : 96;
    uint8_t sep_r = g_dark_mode ? 255 : 0;
    uint8_t sep_g = g_dark_mode ? 255 : 0;
    uint8_t sep_b = g_dark_mode ? 255 : 0;
    uint8_t sep_a = g_dark_mode ? 34 : 28;
    uint8_t card_r = g_dark_mode ? 255 : 0;
    uint8_t card_g = g_dark_mode ? 255 : 0;
    uint8_t card_b = g_dark_mode ? 255 : 0;
    uint8_t card_a = g_dark_mode ? 28 : 18;
    uint8_t acc_r = 15, acc_g = 118, acc_b = 110;
    sui_get_accent_rgb(&acc_r, &acc_g, &acc_b);

    /* Subtle 1px translucent header divider */
    fill_rect_pt(base, bpr, W_px, H_px, 14, 36, W - 28, 1, sep_r, sep_g, sep_b, sep_a);

    if (g_active_popover == SUI_POPOVER_SOUND) {
        sui_draw_volume_icon_pt(base, bpr, W_px, H_px, 22, 19, 15.5, g_audio_muted, g_audio_vol,
                                fg_r, fg_g, fg_b, 255);
        sui_draw_text_pt(base, bpr, W_px, H_px, 36, 8, 22, "Sound", 13.0f, 1, fg_r, fg_g, fg_b,
                         255);

        char pct[24];
        snprintf(pct, sizeof(pct), "%d%%", g_audio_muted ? 0 : (int)llroundf(g_audio_vol * 100.0f));
        int pw = sui_measure_text_pt(pct, 12.0f, 0);
        sui_draw_text_pt(base, bpr, W_px, H_px, W - 16 - pw, 8, 22, pct, 12.0f, 0, sub_r, sub_g,
                         sub_b, 255);

        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 44, 18, "Output Volume", 11.0f, 1, sub_r, sub_g,
                         sub_b, 255);

        /* Modern macOS Control Center rounded slider track: x=18..250, y=70..78 */
        int sx = 18, sw = W - 36, sy = 70, sh = 8;
        fill_rounded_rect_pt(base, bpr, W_px, H_px, sx, sy, sw, sh, 4.0f, card_r, card_g, card_b,
                             g_dark_mode ? 42 : 34);
        float eff = g_audio_muted ? 0.0f : g_audio_vol;
        if (eff < 0.0f)
            eff = 0.0f;
        if (eff > 1.0f)
            eff = 1.0f;
        int fw = (int)llroundf((float)sw * eff);
        if (fw > 4)
            fill_rounded_rect_pt(base, bpr, W_px, H_px, sx, sy, fw, sh, 4.0f, acc_r, acc_g, acc_b,
                                 255);
        /* Crisp circular white thumb with subtle dark shadow ring */
        int kx = sx + fw;
        if (kx < sx + 8)
            kx = sx + 8;
        if (kx > sx + sw - 8)
            kx = sx + sw - 8;
        fill_rounded_rect_pt(base, bpr, W_px, H_px, kx - 9, sy - 5, 18, 18, 9.0f, 0, 0, 0, 48);
        fill_rounded_rect_pt(base, bpr, W_px, H_px, kx - 8, sy - 4, 16, 16, 8.0f, 255, 255, 255,
                             255);

        /* Interactive Mute button: x=18..250, y=104..134 with subtle 1px border rim */
        if (!g_audio_muted) {
            fill_rounded_rect_pt(base, bpr, W_px, H_px, 17, 103, W - 34, 32, 8.0f, sep_r, sep_g,
                                 sep_b, g_dark_mode ? 34 : 26);
        }
        fill_rounded_rect_pt(base, bpr, W_px, H_px, 18, 104, W - 36, 30, 7.0f,
                             g_audio_muted ? 226 : card_r, g_audio_muted ? 62 : card_g,
                             g_audio_muted ? 66 : card_b, g_audio_muted ? 240 : card_a);
        const char *mlbl = g_audio_muted ? "Muted (Click to Unmute)" : "Mute Output";
        int mw = sui_measure_text_pt(mlbl, 12.0f, 1);
        sui_draw_text_pt(base, bpr, W_px, H_px, (W - mw) / 2, 104, 30, mlbl, 12.0f, 1,
                         g_audio_muted ? 255 : fg_r, g_audio_muted ? 255 : fg_g,
                         g_audio_muted ? 255 : fg_b, 255);

        fill_rect_pt(base, bpr, W_px, H_px, 14, 142, W - 28, 1, sep_r, sep_g, sep_b, sep_a);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 150, 16, "Output: CoreAudio HAL", 11.0f, 0,
                         sub_r, sub_g, sub_b, 255);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 168, 16, "Press Esc or click outside to close",
                         11.0f, 0, sub_r, sub_g, sub_b, 210);
    } else if (g_active_popover == SUI_POPOVER_NETWORK) {
        int up = (g_wifi_up || g_net_up);
        sui_draw_wifi_icon_pt(base, bpr, W_px, H_px, 22, 19, 15.5, up, fg_r, fg_g, fg_b, 255);
        sui_draw_text_pt(base, bpr, W_px, H_px, 36, 8, 22, "Wi-Fi", 13.0f, 1, fg_r, fg_g, fg_b,
                         255);

        /* Interactive Wi-Fi Power / Rescan pill: x=W-78..W-14, y=8..28 */
        const char *btn_lbl = g_wifi_up ? "Wi-Fi On" : "Rescan";
        fill_rounded_rect_pt(base, bpr, W_px, H_px, W - 78, 8, 64, 20, 10.0f,
                             g_wifi_up ? acc_r : card_r, g_wifi_up ? acc_g : card_g,
                             g_wifi_up ? acc_b : card_b, g_wifi_up ? 235 : card_a);
        int btw = sui_measure_text_pt(btn_lbl, 11.0f, 1);
        sui_draw_text_pt(base, bpr, W_px, H_px, W - 78 + (64 - btw) / 2, 8, 20, btn_lbl, 11.0f, 1,
                         g_wifi_up ? 255 : fg_r, g_wifi_up ? 255 : fg_g, g_wifi_up ? 255 : fg_b,
                         255);

        /* Active connection pill row */
        fill_rounded_rect_pt(base, bpr, W_px, H_px, 12, 43, W - 24, 28, 7.0f, acc_r, acc_g, acc_b,
                             up ? 235 : 44);
        sui_draw_wifi_icon_pt(base, bpr, W_px, H_px, 26, 57, 13.0, up, up ? 255 : fg_r,
                              up ? 255 : fg_g, up ? 255 : fg_b, 255);
        char line[64];
        if (g_wifi_up && g_wifi_ssid[0])
            snprintf(line, sizeof(line), "%.22s (%ddBm)", g_wifi_ssid, g_wifi_rssi);
        else if (g_net_up)
            snprintf(line, sizeof(line), "Ethernet (%s)", g_if_name);
        else
            snprintf(line, sizeof(line), "No Active Connection");
        sui_draw_text_pt(base, bpr, W_px, H_px, 39, 43, 28, line, 12.0f, 1, up ? 255 : fg_r,
                         up ? 255 : fg_g, up ? 255 : fg_b, 255);
        if (up) {
            sui_draw_symbol_pt(base, bpr, W_px, H_px, W - 24, 57, "checkmark", 11.0, 255, 255, 255,
                               240);
        }

        snprintf(line, sizeof(line), "IPv4: %.28s", g_ipv4_str);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 77, 16, line, 11.0f, 0, sub_r, sub_g, sub_b,
                         255);
        snprintf(line, sizeof(line), "DNS: %.30s", g_dns_str);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 94, 16, line, 11.0f, 0, sub_r, sub_g, sub_b,
                         255);

        fill_rect_pt(base, bpr, W_px, H_px, 14, 114, W - 28, 1, sep_r, sep_g, sep_b, sep_a);
        if (g_wifi_scan_count > 0) {
            sui_draw_text_pt(base, bpr, W_px, H_px, 16, 120, 16, "Other Networks", 11.0f, 1, sub_r,
                             sub_g, sub_b, 255);
            for (int i = 0; i < g_wifi_scan_count && i < 3; i++) {
                int ry = 138 + i * 18;
                sui_draw_wifi_icon_pt(base, bpr, W_px, H_px, 24, ry + 8, 11.0, 1, fg_r, fg_g, fg_b,
                                      220);
                snprintf(line, sizeof(line), "%.20s", g_wifi_scans[i].ssid);
                sui_draw_text_pt(base, bpr, W_px, H_px, 36, ry, 16, line, 12.0f, 0, fg_r, fg_g,
                                 fg_b, 255);
                sui_draw_symbol_pt(base, bpr, W_px, H_px, W - 22, ry + 8, "lock.fill", 10.0, sub_r,
                                   sub_g, sub_b, 200);
            }
        } else {
            sui_draw_text_pt(base, bpr, W_px, H_px, 16, 120, 16, "Wi-Fi: No wireless adapter",
                             11.0f, 0, sub_r, sub_g, sub_b, 255);
            sui_draw_text_pt(base, bpr, W_px, H_px, 16, 136, 16,
                             g_net_up ? "Using wired Ethernet interface"
                                      : "No active Ethernet or Wi-Fi link",
                             11.0f, 0, sub_r, sub_g, sub_b, 220);
            /* Interactive Refresh / Scan button: x=18..W-18, y=156..182 */
            fill_rounded_rect_pt(base, bpr, W_px, H_px, 18, 156, W - 36, 26, 7.0f, card_r, card_g,
                                 card_b, card_a);
            const char *rlbl = "Refresh Network Status";
            int rw = sui_measure_text_pt(rlbl, 11.0f, 1);
            sui_draw_text_pt(base, bpr, W_px, H_px, (W - rw) / 2, 156, 26, rlbl, 11.0f, 1, fg_r,
                             fg_g, fg_b, 255);
        }
    } else if (g_active_popover == SUI_POPOVER_APPEARANCE) {
        sui_draw_appearance_icon_pt(base, bpr, W_px, H_px, 22, 19, 15.5, g_dark_mode, fg_r, fg_g,
                                    fg_b, 255);
        sui_draw_text_pt(base, bpr, W_px, H_px, 36, 8, 22, "Appearance", 13.0f, 1, fg_r, fg_g, fg_b,
                         255);
        const char *mode = g_dark_mode ? "Dark" : "Light";
        int mw = sui_measure_text_pt(mode, 12.0f, 1);
        sui_draw_text_pt(base, bpr, W_px, H_px, W - 16 - mw, 8, 22, mode, 12.0f, 1, sub_r, sub_g,
                         sub_b, 255);

        /* Light card: x=18..126, y=50..116 */
        fill_rounded_rect_pt(base, bpr, W_px, H_px, 18, 50, 108, 66, 9.0f,
                             !g_dark_mode ? acc_r : card_r, !g_dark_mode ? acc_g : card_g,
                             !g_dark_mode ? acc_b : card_b, !g_dark_mode ? 245 : card_a);
        sui_draw_appearance_icon_pt(base, bpr, W_px, H_px, 72, 72, 18.0, 0,
                                    !g_dark_mode ? 255 : fg_r, !g_dark_mode ? 255 : fg_g,
                                    !g_dark_mode ? 255 : fg_b, 255);
        int lw = sui_measure_text_pt("Light", 12.0f, 1);
        sui_draw_text_pt(base, bpr, W_px, H_px, 18 + (108 - lw) / 2, 92, 20, "Light", 12.0f, 1,
                         !g_dark_mode ? 255 : fg_r, !g_dark_mode ? 255 : fg_g,
                         !g_dark_mode ? 255 : fg_b, 255);

        /* Dark card: x=142..250, y=50..116 */
        fill_rounded_rect_pt(base, bpr, W_px, H_px, 142, 50, 108, 66, 9.0f,
                             g_dark_mode ? acc_r : card_r, g_dark_mode ? acc_g : card_g,
                             g_dark_mode ? acc_b : card_b, g_dark_mode ? 245 : card_a);
        sui_draw_appearance_icon_pt(base, bpr, W_px, H_px, 196, 72, 18.0, 1,
                                    g_dark_mode ? 255 : fg_r, g_dark_mode ? 255 : fg_g,
                                    g_dark_mode ? 255 : fg_b, 255);
        int dw = sui_measure_text_pt("Dark", 12.0f, 1);
        sui_draw_text_pt(base, bpr, W_px, H_px, 142 + (108 - dw) / 2, 92, 20, "Dark", 12.0f, 1,
                         g_dark_mode ? 255 : fg_r, g_dark_mode ? 255 : fg_g,
                         g_dark_mode ? 255 : fg_b, 255);

        fill_rect_pt(base, bpr, W_px, H_px, 14, 130, W - 28, 1, sep_r, sep_g, sep_b, sep_a);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 142, 16, "Updates EdenOS Harmony", 11.0f, 0,
                         sub_r, sub_g, sub_b, 255);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 160, 16, "appearance & theme live", 11.0f, 0,
                         sub_r, sub_g, sub_b, 255);
    } else if (g_active_popover == SUI_POPOVER_CLOCK) {
        sui_draw_symbol_pt(base, bpr, W_px, H_px, 22, 19, "clock", 15.5, fg_r, fg_g, fg_b, 255);
        sui_draw_text_pt(base, bpr, W_px, H_px, 36, 8, 22, "Date & Time", 13.0f, 1, fg_r, fg_g,
                         fg_b, 255);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 48, 28, g_clock_str, 20.0f, 1, fg_r, fg_g, fg_b,
                         255);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 84, 20, g_date_str, 12.0f, 0, fg_r, fg_g, fg_b,
                         240);
        char tzline[48];
        snprintf(tzline, sizeof(tzline), "Timezone: %.28s", g_tz_str);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 110, 18, tzline, 11.0f, 0, sub_r, sub_g, sub_b,
                         255);
        fill_rect_pt(base, bpr, W_px, H_px, 14, 140, W - 28, 1, sep_r, sep_g, sep_b, sep_a);
        sui_draw_text_pt(base, bpr, W_px, H_px, 16, 152, 18, "Press Esc or click outside to close",
                         11.0f, 0, sub_r, sub_g, sub_b, 210);
    }

    eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_pop_surf), bpr * (size_t)H_px);
    IOSurfaceUnlock(g_pop_surf, 0, NULL);
    if (g_pop_surf_attached)
        sui_sls_flush(g_pop_wid, W, H);
}

/* ---- Top-Level Menu Bar Model, Dropdown & Submenu State Machine ---- */

static int sui_query_wm_active_menu(char *out_app, size_t app_sz, char *out_menu, size_t menu_sz) {
    if (g_carender == MACH_PORT_NULL)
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
    u.req.header.msgh_remote_port = g_carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_WM_QUERY;
    u.req.wid = 0;
    int rc = -1;
    if (mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, 200, MACH_PORT_NULL) == KERN_SUCCESS &&
        u.rep.status == 0) {
        if (out_app && app_sz > 0) {
            const char *a = u.rep.active_app[0] ? u.rep.active_app : "Atlas";
            strncpy(out_app, a, app_sz - 1);
            out_app[app_sz - 1] = '\0';
        }
        if (out_menu && menu_sz > 0) {
            const char *m =
                u.rep.active_menu[0] ? u.rep.active_menu : "File   Edit   View   Window   Help";
            strncpy(out_menu, m, menu_sz - 1);
            out_menu[menu_sz - 1] = '\0';
        }
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static void sui_sync_menubar_titles_locked(void) {
    char app_buf[64] = "Atlas";
    char menu_buf[256] = "File   Edit   View   Window   Help";
    if (sui_query_wm_active_menu(app_buf, sizeof(app_buf), menu_buf, sizeof(menu_buf)) == 0) {
        strncpy(g_mb_active_app, app_buf, sizeof(g_mb_active_app) - 1);
        g_mb_active_app[sizeof(g_mb_active_app) - 1] = '\0';
        strncpy(g_mb_active_menu, menu_buf, sizeof(g_mb_active_menu) - 1);
        g_mb_active_menu[sizeof(g_mb_active_menu) - 1] = '\0';
    }

    const int pad_xs = (int)HM_SPACING_XS_PT;
    const int gap_lg = (int)HM_SPACING_LG_PT;
    const int min_hit = (int)HM_MIN_HIT_TARGET_PT;

    g_mb_title_count = 0;
    /* Index 0: Eden Leaf menu mark (matches CARenderServerCore.c x=2..26 pt) */
    snprintf(g_mb_titles[g_mb_title_count].title, sizeof(g_mb_titles[0].title), "EdenOS");
    g_mb_titles[g_mb_title_count].x = 2;
    g_mb_titles[g_mb_title_count].w = (24 >= min_hit) ? 24 : min_hit;
    g_mb_title_count++;

    /* Index 1: Active application menu (matches CARenderServerCore.c cur_x=28, +HM_SPACING_LG_PT gap) */
    int cur_x = (int)HM_MENUBAR_HEIGHT_PT;
    const char *app = g_mb_active_app[0] ? g_mb_active_app : "Atlas";
    int app_w = sui_measure_menubar_text_pt(app, 1);
    if (app_w <= 0)
        app_w = (int)strlen(app) * 7;
    int app_box_w = app_w + pad_xs * 2;
    if (app_box_w < min_hit)
        app_box_w = min_hit;
    int app_x = cur_x - 2;
    int eden_end = g_mb_titles[0].x + g_mb_titles[0].w;
    if (app_x < eden_end)
        app_x = eden_end;
    snprintf(g_mb_titles[g_mb_title_count].title, sizeof(g_mb_titles[0].title), "%.31s", app);
    g_mb_titles[g_mb_title_count].x = app_x;
    g_mb_titles[g_mb_title_count].w = app_box_w;
    g_mb_title_count++;
    cur_x += app_w + gap_lg;

    /* Index 2..N: Measure actual CoreText prefix & token widths using the exact
     * Inter-Medium menubar font so hit boxes align with CARenderServerCore.c
     * across Atlas, Alacritty, and System Settings at both 1x and 2x Retina. */
    const char *menu_str =
        g_mb_active_menu[0] ? g_mb_active_menu : "File   Edit   View   Window   Help";
    int menu_base_x = cur_x;
    const char *p = menu_str;
    while (*p && g_mb_title_count < SUI_MAX_MENUBAR_TITLES) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        const char *start = p;
        while (*p) {
            if (p[0] == ' ' && p[1] == ' ')
                break;
            p++;
        }
        size_t len = (size_t)(p - start);
        while (len > 0 && start[len - 1] == ' ')
            len--;
        if (len > 0) {
            if (len >= sizeof(g_mb_titles[0].title))
                len = sizeof(g_mb_titles[0].title) - 1;
            memcpy(g_mb_titles[g_mb_title_count].title, start, len);
            g_mb_titles[g_mb_title_count].title[len] = '\0';

            int prefix_w = 0;
            size_t plen = (size_t)(start - menu_str);
            if (plen > 0) {
                char pbuf[256];
                if (plen >= sizeof(pbuf))
                    plen = sizeof(pbuf) - 1;
                memcpy(pbuf, menu_str, plen);
                pbuf[plen] = '\0';
                prefix_w = sui_measure_menubar_text_pt(pbuf, 0);
            }
            int tw = sui_measure_menubar_text_pt(g_mb_titles[g_mb_title_count].title, 0);
            if (tw <= 0)
                tw = (int)len * 7;

            int tx = menu_base_x + prefix_w - pad_xs;
            int tw_box = tw + pad_xs * 2;
            if (tw_box < min_hit)
                tw_box = min_hit;
            int prev_end =
                g_mb_titles[g_mb_title_count - 1].x + g_mb_titles[g_mb_title_count - 1].w;
            if (tx < prev_end) {
                int d = prev_end - tx;
                tx = prev_end;
                if (tw_box > d + pad_xs)
                    tw_box -= d;
                if (tw_box < min_hit)
                    tw_box = min_hit;
            }
            if (g_strip_x > 0 && tx + tw_box > g_strip_x) {
                tw_box = g_strip_x - tx;
                if (tw_box < 0)
                    tw_box = 0;
            }
            g_mb_titles[g_mb_title_count].x = tx;
            g_mb_titles[g_mb_title_count].w = tw_box;
            g_mb_title_count++;
        }
    }
}

static int sui_hit_menubar_title_locked(int sx, int sy) {
    if (sy < 0 || sy >= SUI_STRIP_H || sx < 0 || sx >= g_strip_x)
        return -1;
    for (int i = 0; i < g_mb_title_count; i++) {
        if (sx >= g_mb_titles[i].x && sx < g_mb_titles[i].x + g_mb_titles[i].w)
            return i;
    }
    return -1;
}

static void sui_populate_menu_rows_locked(int idx) {
    g_menu_row_count = 0;
    memset(g_menu_rows, 0, sizeof(g_menu_rows));
    const char *title = (idx >= 0 && idx < g_mb_title_count) ? g_mb_titles[idx].title : "Menu";

    if (idx == 0) {
        static const sui_menu_row_t kEdenMenu[] = {
            {"About This Eden", "", 0, 0, 1},
            {"", "", 1, 0, 0},
            {"System Settings...", "\xE2\x8C\x98,", 0, 0, 1},
            {"Recent Items", "", 0, 1, 1},
            {"", "", 1, 0, 0},
            {"Sleep", "", 0, 0, 1},
            {"Restart...", "", 0, 0, 1},
            {"Shut Down...", "", 0, 0, 1},
            {"", "", 1, 0, 0},
            {"Lock Screen", "", 0, 0, 1},
            {"Log Out", "", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kEdenMenu) / sizeof(kEdenMenu[0]));
        memcpy(g_menu_rows, kEdenMenu, sizeof(kEdenMenu));
    } else if (idx == 1) {
        snprintf(g_menu_rows[0].label, sizeof(g_menu_rows[0].label), "About %.24s", title);
        g_menu_rows[0].enabled = 1;
        g_menu_rows[1].is_sep = 1;
        snprintf(g_menu_rows[2].label, sizeof(g_menu_rows[2].label), "Settings...");
        snprintf(g_menu_rows[2].shortcut, sizeof(g_menu_rows[2].shortcut), "\xE2\x8C\x98,");
        g_menu_rows[2].enabled = 1;
        snprintf(g_menu_rows[3].label, sizeof(g_menu_rows[3].label), "Services");
        g_menu_rows[3].has_submenu = 1;
        g_menu_rows[3].enabled = 1;
        g_menu_rows[4].is_sep = 1;
        snprintf(g_menu_rows[5].label, sizeof(g_menu_rows[5].label), "Hide %.24s", title);
        snprintf(g_menu_rows[5].shortcut, sizeof(g_menu_rows[5].shortcut), "\xE2\x8C\x98H");
        g_menu_rows[5].enabled = 1;
        snprintf(g_menu_rows[6].label, sizeof(g_menu_rows[6].label), "Quit %.24s", title);
        snprintf(g_menu_rows[6].shortcut, sizeof(g_menu_rows[6].shortcut), "\xE2\x8C\x98Q");
        g_menu_rows[6].enabled = 1;
        g_menu_row_count = 7;
    } else if (strcasecmp(title, "File") == 0) {
        static const sui_menu_row_t kFile[] = {
            {"New Window", "\xE2\x8C\x98N", 0, 0, 1},
            {"New Tab", "\xE2\x8C\x98T", 0, 0, 1},
            {"Open...", "\xE2\x8C\x98O", 0, 0, 1},
            {"Open Recent", "", 0, 1, 1},
            {"", "", 1, 0, 0},
            {"Close Window", "\xE2\x8C\x98W", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kFile) / sizeof(kFile[0]));
        memcpy(g_menu_rows, kFile, sizeof(kFile));
    } else if (strcasecmp(title, "Edit") == 0) {
        static const sui_menu_row_t kEdit[] = {
            {"Undo", "\xE2\x8C\x98Z", 0, 0, 1},
            {"Redo", "\xE2\x87\xA7\xE2\x8C\x98Z", 0, 0, 0},
            {"", "", 1, 0, 0},
            {"Cut", "\xE2\x8C\x98X", 0, 0, 1},
            {"Copy",
             "\xE2\x8C\x98"
             "C",
             0, 0, 1},
            {"Paste", "\xE2\x8C\x98V", 0, 0, 1},
            {"Select All",
             "\xE2\x8C\x98"
             "A",
             0, 0, 1},
            {"", "", 1, 0, 0},
            {"Find", "", 0, 1, 1},
        };
        g_menu_row_count = (int)(sizeof(kEdit) / sizeof(kEdit[0]));
        memcpy(g_menu_rows, kEdit, sizeof(kEdit));
    } else if (strcasecmp(title, "View") == 0) {
        static const sui_menu_row_t kView[] = {
            {"as Icons",
             "\xE2\x8C\x98"
             "1",
             0, 0, 1},
            {"as List",
             "\xE2\x8C\x98"
             "2",
             0, 0, 1},
            {"Sort By", "", 0, 1, 1},
            {"", "", 1, 0, 0},
            {"Show Path Bar", "", 0, 0, 1},
            {"Enter Full Screen", "", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kView) / sizeof(kView[0]));
        memcpy(g_menu_rows, kView, sizeof(kView));
    } else if (strcasecmp(title, "Window") == 0) {
        static const sui_menu_row_t kWin[] = {
            {"Minimize", "\xE2\x8C\x98M", 0, 0, 1}, {"Zoom", "", 0, 0, 1},
            {"Move & Resize", "", 0, 1, 1},         {"", "", 1, 0, 0},
            {"Bring All to Front", "", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kWin) / sizeof(kWin[0]));
        memcpy(g_menu_rows, kWin, sizeof(kWin));
    } else {
        static const sui_menu_row_t kHelp[] = {
            {"EdenOS Help", "", 0, 0, 1},
            {"Keyboard Shortcuts", "", 0, 0, 1},
            {"", "", 1, 0, 0},
            {"Release Notes", "", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kHelp) / sizeof(kHelp[0]));
        memcpy(g_menu_rows, kHelp, sizeof(kHelp));
    }

    int h = SUI_MENU_PAD_Y * 2;
    for (int i = 0; i < g_menu_row_count; i++)
        h += g_menu_rows[i].is_sep ? 9 : SUI_MENU_ROW_H;
    if (h > SUI_MENU_H)
        h = SUI_MENU_H;
    g_menu_w = SUI_MENU_W;
    g_menu_h = h;
}

static void sui_populate_submenu_rows_locked(const char *parent_label) {
    g_submenu_row_count = 0;
    memset(g_submenu_rows, 0, sizeof(g_submenu_rows));
    if (parent_label && strcasecmp(parent_label, "Recent Items") == 0) {
        snprintf(g_submenu_rows[0].label, sizeof(g_submenu_rows[0].label), "Alacritty.app");
        snprintf(g_submenu_rows[1].label, sizeof(g_submenu_rows[1].label), "TextEdit.app");
        snprintf(g_submenu_rows[2].label, sizeof(g_submenu_rows[2].label), "SystemSettings.app");
        g_submenu_rows[0].enabled = g_submenu_rows[1].enabled = g_submenu_rows[2].enabled = 1;
        g_submenu_row_count = 3;
    } else if (parent_label && strcasecmp(parent_label, "Find") == 0) {
        snprintf(g_submenu_rows[0].label, sizeof(g_submenu_rows[0].label), "Find...");
        snprintf(g_submenu_rows[0].shortcut, sizeof(g_submenu_rows[0].shortcut),
                 "\xE2\x8C\x98"
                 "F");
        snprintf(g_submenu_rows[1].label, sizeof(g_submenu_rows[1].label), "Find Next");
        snprintf(g_submenu_rows[1].shortcut, sizeof(g_submenu_rows[1].shortcut), "\xE2\x8C\x98G");
        snprintf(g_submenu_rows[2].label, sizeof(g_submenu_rows[2].label), "Find Previous");
        g_submenu_rows[0].enabled = g_submenu_rows[1].enabled = g_submenu_rows[2].enabled = 1;
        g_submenu_row_count = 3;
    } else if (parent_label && strcasecmp(parent_label, "Sort By") == 0) {
        snprintf(g_submenu_rows[0].label, sizeof(g_submenu_rows[0].label), "Name");
        snprintf(g_submenu_rows[1].label, sizeof(g_submenu_rows[1].label), "Date Modified");
        snprintf(g_submenu_rows[2].label, sizeof(g_submenu_rows[2].label), "Size");
        g_submenu_rows[0].enabled = g_submenu_rows[1].enabled = g_submenu_rows[2].enabled = 1;
        g_submenu_row_count = 3;
    } else {
        snprintf(g_submenu_rows[0].label, sizeof(g_submenu_rows[0].label), "Default Item 1");
        snprintf(g_submenu_rows[1].label, sizeof(g_submenu_rows[1].label), "Default Item 2");
        snprintf(g_submenu_rows[2].label, sizeof(g_submenu_rows[2].label), "Clear Menu");
        g_submenu_rows[0].enabled = g_submenu_rows[1].enabled = g_submenu_rows[2].enabled = 1;
        g_submenu_row_count = 3;
    }
    int h = SUI_MENU_PAD_Y * 2 + g_submenu_row_count * SUI_MENU_ROW_H;
    if (h > SUI_SUBMENU_H)
        h = SUI_SUBMENU_H;
    g_submenu_w = SUI_SUBMENU_W;
    g_submenu_h = h;
}

static int sui_menu_row_y_locked(int row_idx) {
    int y = SUI_MENU_PAD_Y;
    for (int i = 0; i < row_idx && i < g_menu_row_count; i++)
        y += g_menu_rows[i].is_sep ? 9 : SUI_MENU_ROW_H;
    return y;
}

static int sui_hit_menu_row_locked(int sx, int sy) {
    if (g_active_menu_idx < 0)
        return -1;
    if (sx < g_menu_x || sx >= g_menu_x + g_menu_w || sy < g_menu_y || sy >= g_menu_y + g_menu_h)
        return -1;
    int ly = sy - g_menu_y;
    int y = SUI_MENU_PAD_Y;
    for (int i = 0; i < g_menu_row_count; i++) {
        int rh = g_menu_rows[i].is_sep ? 9 : SUI_MENU_ROW_H;
        if (ly >= y && ly < y + rh)
            return g_menu_rows[i].is_sep ? -1 : i;
        y += rh;
    }
    return -1;
}

static int sui_hit_submenu_row_locked(int sx, int sy) {
    if (g_active_submenu_row < 0)
        return -1;
    if (sx < g_submenu_x || sx >= g_submenu_x + g_submenu_w || sy < g_submenu_y ||
        sy >= g_submenu_y + g_submenu_h)
        return -1;
    int ly = sy - g_submenu_y - SUI_MENU_PAD_Y;
    if (ly < 0)
        return -1;
    int r = ly / SUI_MENU_ROW_H;
    return (r >= 0 && r < g_submenu_row_count) ? r : -1;
}

static void sui_render_menu_rows_surface(IOSurfaceRef surf, CGSWindowID wid, int W, int H,
                                         const sui_menu_row_t *rows, int row_count, int hover_row,
                                         int active_sub_row) {
    if (!surf || wid == 0 || W <= 0 || H <= 0)
        return;
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS)
        return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    int W_px = (int)IOSurfaceGetWidth(surf);
    int H_px = (int)IOSurfaceGetHeight(surf);
    if (!base || bpr == 0 || W_px <= 0 || H_px <= 0) {
        IOSurfaceUnlock(surf, 0, NULL);
        return;
    }

    /* Transparent surface over SkyLight SLBackdropMaterialMenu frosted glass */
    base = eden_back_buffer_begin(&g_back, bpr * (size_t)H_px);
    if (!base) {
        IOSurfaceUnlock(surf, 0, NULL);
        return;
    }

    uint8_t fg_r = g_dark_mode ? 255 : 18;
    uint8_t fg_g = g_dark_mode ? 255 : 22;
    uint8_t fg_b = g_dark_mode ? 255 : 30;
    uint8_t dim_r = g_dark_mode ? 172 : 92;
    uint8_t dim_g = g_dark_mode ? 178 : 98;
    uint8_t dim_b = g_dark_mode ? 190 : 110;
    uint8_t key_r = g_dark_mode ? 186 : 82;
    uint8_t key_g = g_dark_mode ? 192 : 90;
    uint8_t key_b = g_dark_mode ? 206 : 104;
    uint8_t sep_r = g_dark_mode ? 255 : 0;
    uint8_t sep_g = g_dark_mode ? 255 : 0;
    uint8_t sep_b = g_dark_mode ? 255 : 0;
    uint8_t sep_a = g_dark_mode ? 34 : 28;
    uint8_t acc_r = 15, acc_g = 118, acc_b = 110;
    sui_get_accent_rgb(&acc_r, &acc_g, &acc_b);

    int y = SUI_MENU_PAD_Y;
    for (int i = 0; i < row_count; i++) {
        if (rows[i].is_sep) {
            fill_rect_pt(base, bpr, W_px, H_px, 12, y + 4, W - 24, 1, sep_r, sep_g, sep_b, sep_a);
            y += 9;
            continue;
        }
        int en = rows[i].enabled;
        int hov = en && (i == hover_row || i == active_sub_row);
        if (hov) {
            fill_rounded_rect_pt(base, bpr, W_px, H_px, 5, y + 1, W - 10, SUI_MENU_ROW_H - 2, 5.0f,
                                 acc_r, acc_g, acc_b, 245);
        }
        uint8_t tr = hov ? 255 : (en ? fg_r : dim_r);
        uint8_t tg = hov ? 255 : (en ? fg_g : dim_g);
        uint8_t tb = hov ? 255 : (en ? fg_b : dim_b);
        uint8_t ta = en ? 255 : 195;
        sui_draw_text_pt(base, bpr, W_px, H_px, 14, y, SUI_MENU_ROW_H, rows[i].label, 13.0f, 0, tr,
                         tg, tb, ta);
        if (rows[i].has_submenu) {
            if (!sui_draw_symbol_pt(base, bpr, W_px, H_px, W - 16, y + SUI_MENU_ROW_H / 2,
                                    "chevron.right", 12.5, tr, tg, tb, ta)) {
                sui_draw_text_pt(base, bpr, W_px, H_px, W - 18, y, SUI_MENU_ROW_H, ">", 12.0f, 1,
                                 tr, tg, tb, ta);
            }
        } else if (rows[i].shortcut[0]) {
            int kw = sui_measure_shortcut_pt(rows[i].shortcut, 12.0f);
            uint8_t kr = hov ? 255 : (en ? key_r : dim_r);
            uint8_t kg = hov ? 255 : (en ? key_g : dim_g);
            uint8_t kb = hov ? 255 : (en ? key_b : dim_b);
            sui_draw_shortcut_pt(base, bpr, W_px, H_px, W - 14 - kw, y, SUI_MENU_ROW_H,
                                 rows[i].shortcut, 12.0f, kr, kg, kb, hov ? 235 : ta);
        }
        y += SUI_MENU_ROW_H;
    }

    eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(surf), bpr * (size_t)H_px);
    IOSurfaceUnlock(surf, 0, NULL);
    sui_sls_flush(wid, W, H);
    sui_write_ready_locked();
}

static void sui_render_menu_locked(void) {
    if (g_menu_wid == 0 || g_active_menu_idx < 0)
        return;
    if (sui_ensure_menu_surface_locked(g_menu_wid, &g_menu_surf, &g_menu_surf_h, g_menu_x, g_menu_y,
                                       g_menu_w, g_menu_h) != 0)
        return;
    sui_render_menu_rows_surface(g_menu_surf, g_menu_wid, g_menu_w, g_menu_h, g_menu_rows,
                                 g_menu_row_count, g_menu_hover_row, g_active_submenu_row);
}

static void sui_render_submenu_locked(void) {
    if (g_submenu_wid == 0 || g_active_submenu_row < 0)
        return;
    if (sui_ensure_menu_surface_locked(g_submenu_wid, &g_submenu_surf, &g_submenu_surf_h,
                                       g_submenu_x, g_submenu_y, g_submenu_w, g_submenu_h) != 0)
        return;
    sui_render_menu_rows_surface(g_submenu_surf, g_submenu_wid, g_submenu_w, g_submenu_h,
                                 g_submenu_rows, g_submenu_row_count, g_submenu_hover_row, -1);
}

static void sui_close_submenu_locked(void) {
    if (g_active_submenu_row < 0)
        return;
    g_active_submenu_row = -1;
    g_submenu_hover_row = -1;
    if (g_submenu_wid != 0)
        SLSOrderWindow(g_cid, g_submenu_wid, kCGSOrderOut, 0);
}

static void sui_close_menu_locked(int count_dismiss) {
    int was_open = (g_active_menu_idx >= 0 || g_active_submenu_row >= 0);
    sui_close_submenu_locked();
    g_active_menu_idx = -1;
    g_menu_hover_row = -1;
    g_menu_pressed_idx = -1;
    g_menu_opened_on_down = 0;
    g_menu_hover_scrubbed_idx = -1;
    if (was_open && g_menu_wid != 0)
        SLSOrderWindow(g_cid, g_menu_wid, kCGSOrderOut, 0);
    if (was_open && count_dismiss)
        g_dismiss_count++;
    if (was_open)
        sui_write_ready_locked();
}

/* Refresh g_carender send right if NULL or invalidated by a SkyLight restart. */
static int sui_refresh_carender_port(void) {
    mach_port_t fresh = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &fresh) != KERN_SUCCESS ||
        fresh == MACH_PORT_NULL)
        return -1;
    if (g_carender != MACH_PORT_NULL && g_carender != fresh)
        mach_port_deallocate(mach_task_self(), g_carender);
    g_carender = fresh;
    return 0;
}

/* Find an existing running process PID matching app_name or exec_name via sysctl. */
static pid_t sui_find_running_pid(const char *app_name, const char *exec_name) {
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
        if (p <= 1 || p == my_pid)
            continue;
        const char *comm = procs[i].kp_proc.p_comm;
        if (!comm[0])
            continue;
        if ((app_name && app_name[0] && strcasecmp(comm, app_name) == 0) ||
            (exec_name && exec_name[0] && strcasecmp(comm, exec_name) == 0)) {
            found = p;
            break;
        }
    }
    free(procs);
    return found;
}

/* Focus/raise an existing app window via SkyLight CA_MSG_WIN_LIST + CA_MSG_WIN_ACTIVATE
 * (matching Dock's running-app activation path). Returns 0 if activated, -1 otherwise. */
static int sui_focus_app_window(const char *title_primary, const char *title_alt,
                                uint32_t *out_wid) {
    if (out_wid)
        *out_wid = 0;
    if (g_carender == MACH_PORT_NULL && sui_refresh_carender_port() != 0)
        return -1;

    uint32_t target_wid = 0;
    mach_port_t lrep = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &lrep) == KERN_SUCCESS) {
        ca_msg_win_list_req_t lreq;
        memset(&lreq, 0, sizeof(lreq));
        lreq.header.msgh_bits =
            MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        lreq.header.msgh_size = sizeof(lreq);
        lreq.header.msgh_remote_port = g_carender;
        lreq.header.msgh_local_port = lrep;
        lreq.header.msgh_id = CA_MSG_WIN_LIST;
        if (mach_msg(&lreq.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(lreq), 0,
                     MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
            union {
                ca_msg_win_list_rep_t rep;
                unsigned char raw[4096];
            } rbuf;
            memset(&rbuf, 0, sizeof(rbuf));
            if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), lrep,
                         1000, MACH_PORT_NULL) == KERN_SUCCESS &&
                rbuf.rep.header.msgh_id == CA_MSG_WIN_LIST + 100 && rbuf.rep.status == 0) {
                uint32_t n = rbuf.rep.count;
                if (n > CA_WIN_LIST_MAX)
                    n = CA_WIN_LIST_MAX;
                for (uint32_t i = 0; i < n; i++) {
                    const ca_win_info_t *wi = &rbuf.rep.wins[i];
                    if (wi->wid == 0 || wi->level >= 20 || !wi->title[0])
                        continue;
                    if ((title_primary &&
                         strncasecmp(wi->title, title_primary, strlen(title_primary)) == 0) ||
                        (title_alt && strncasecmp(wi->title, title_alt, strlen(title_alt)) == 0)) {
                        target_wid = wi->wid;
                        break;
                    }
                }
            }
        }
        mach_port_destroy(mach_task_self(), lrep);
    }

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
    req.wid = target_wid;
    req.unminimize = 1;
    if (title_primary && title_primary[0])
        strncpy(req.title, title_primary, CA_TITLE_MAX - 1);

    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_activate_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     1000, MACH_PORT_NULL) == KERN_SUCCESS) {
            rc = rbuf.rep.status;
            if (out_wid)
                *out_wid = rbuf.rep.wid ? rbuf.rep.wid : target_wid;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

/* Launch a guest application asynchronously without blocking the HID/IPC loops.
 * SIGCHLD is ignored in main() so spawned apps auto-reap with zero zombies. */
static int sui_spawn_app_async(const char *const *candidates) {
    if (!candidates)
        return -1;
    for (int i = 0; candidates[i] != NULL; i++) {
        const char *path = candidates[i];
        if (access(path, X_OK) != 0)
            continue;
        pid_t pid = 0;
        char *argv[2] = {(char *)path, NULL};
        int rc = posix_spawn(&pid, path, NULL, NULL, argv, environ);
        if (rc == 0) {
            fprintf(stderr, "SYSTEMUISERVER: launched '%s' pid=%d\n", path, (int)pid);
            return 0;
        }
        fprintf(stderr, "SYSTEMUISERVER: posix_spawn('%s') failed rc=%d\n", path, rc);
    }
    return -1;
}

/* Single-instance activation for System Settings (P2-LIVE-17 / QA-72): if already running,
 * focus/raise its existing SkyLight window instead of spawning a duplicate PID. */
static int sui_launch_or_focus_settings(const char *const *candidates) {
    pid_t existing = sui_find_running_pid("System Settings", "SystemSettings");
    if (existing > 0) {
        uint32_t wid = 0;
        int rc = sui_focus_app_window("System Settings", "SystemSettings", &wid);
        fprintf(stderr, "SYSTEMUISERVER: focused existing 'System Settings' pid=%d wid=%u rc=%d\n",
                (int)existing, wid, rc);
        return 0;
    }
    return sui_spawn_app_async(candidates);
}

static int sui_hid_emit_key_event(uint32_t usage_page, uint32_t usage, int down, void *ctx) {
    IOHIDEventSystemClientRef client = (IOHIDEventSystemClientRef)ctx;
    if (!client)
        return 0;
    uint64_t ts = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    IOHIDEventRef ev = IOHIDEventCreateKeyboardEvent(kCFAllocatorDefault, ts, usage_page, usage,
                                                     down ? true : false, 0);
    if (!ev)
        return 0;
    IOHIDEventSystemClientDispatchEvent(client, ev);
    CFRelease(ev);
    usleep(8000);
    return 1;
}

static pid_t sui_query_wm_active_pid(void) {
    if (g_carender == MACH_PORT_NULL)
        return 0;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return 0;
    union {
        ca_msg_wm_query_req_t req;
        ca_msg_wm_query_rep_t rep;
        uint8_t pad[sizeof(ca_msg_wm_query_rep_t) + 64];
    } u;
    memset(&u, 0, sizeof(u));
    u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    u.req.header.msgh_size = sizeof(u.req);
    u.req.header.msgh_remote_port = g_carender;
    u.req.header.msgh_local_port = reply;
    u.req.header.msgh_id = CA_MSG_WM_QUERY;
    u.req.wid = 0;
    pid_t pid = 0;
    if (mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), reply, 200, MACH_PORT_NULL) == KERN_SUCCESS &&
        u.rep.status == 0) {
        pid = (pid_t)u.rep.active_pid;
    }
    mach_port_destroy(mach_task_self(), reply);
    return pid;
}

static int sui_post_appkit_menu_action(const char *selector_name) {
    if (!selector_name || !selector_name[0])
        return -1;
    const char *notif_name = NULL;
    if (strcmp(selector_name, "performZoom:") == 0) {
        notif_name = "org.edenos.appkit.menuAction.performZoom";
    } else if (strcmp(selector_name, "arrangeInFront:") == 0) {
        notif_name = "org.edenos.appkit.menuAction.arrangeInFront";
    } else {
        return -1;
    }
    pid_t active_pid = sui_query_wm_active_pid();
    int tok = 0;
    if (notify_register_check(notif_name, &tok) == NOTIFY_STATUS_OK) {
        (void)notify_set_state(tok, (uint64_t)(active_pid > 0 ? active_pid : 0));
        (void)notify_post(notif_name);
        (void)notify_cancel(tok);
    } else {
        (void)notify_post(notif_name);
    }
    fprintf(stderr, "SYSTEMUISERVER: dispatched AppKit menuAction '%s' to pid=%d\n", selector_name,
            (int)active_pid);
    fflush(stderr);
    return 0;
}

static int sui_execute_menu_action(int menu_idx, const char *label, const char *shortcut,
                                   int is_submenu) {
    if (!label || !label[0])
        return -1;
    static const char *const kSystemSettingsPaths[] = {
        "/System/Applications/System Settings.app/Contents/MacOS/System Settings",
        "/Applications/System Settings.app/Contents/MacOS/System Settings",
        "/System/Applications/SystemSettings.app/Contents/MacOS/SystemSettings",
        "/Applications/SystemSettings.app/Contents/MacOS/SystemSettings", NULL};
    static const char *const kAlacrittyPaths[] = {
        "/Applications/Alacritty.app/Contents/MacOS/alacritty",
        "/System/Applications/Alacritty.app/Contents/MacOS/alacritty", NULL};

    if (!is_submenu && menu_idx == 0) {
        if (strcmp(label, "System Settings...") == 0 || strcmp(label, "About This Eden") == 0) {
            return sui_launch_or_focus_settings(kSystemSettingsPaths);
        }
        if (strcmp(label, "Lock Screen") == 0) {
            pthread_mutex_lock(&g_lock);
            sui_set_locked_locked(1);
            pthread_mutex_unlock(&g_lock);
            (void)notify_post("org.edenos.loginwindow.lockScreen");
            (void)notify_post("org.edenos.screenlock");
            fprintf(stderr, "SYSTEMUISERVER: posted Lock Screen notification\n");
            return 0;
        }
    } else if (is_submenu) {
        if (strcmp(label, "SystemSettings.app") == 0 || strcmp(label, "System Settings.app") == 0) {
            return sui_launch_or_focus_settings(kSystemSettingsPaths);
        }
        if (strcmp(label, "Alacritty.app") == 0) {
            return sui_spawn_app_async(kAlacrittyPaths);
        }
    }

    if (!is_submenu) {
        if (strcmp(label, "Zoom") == 0) {
            return sui_post_appkit_menu_action("performZoom:");
        }
        if (strcmp(label, "Bring All to Front") == 0) {
            return sui_post_appkit_menu_action("arrangeInFront:");
        }
    }

    sui_menu_hid_action_t act;
    if (sui_menu_lookup_hid_action(menu_idx, label, shortcut, is_submenu, &act)) {
        pthread_mutex_lock(&g_lock);
        IOHIDEventSystemClientRef client = g_hid_client;
        if (client != NULL)
            CFRetain(client);
        pthread_mutex_unlock(&g_lock);
        if (client == NULL) {
            fprintf(stderr, "SYSTEMUISERVER: menu action '%s' skipped (no HID client)\n", label);
            return -1;
        }
        g_dispatching_synth_key = 1;
        int ok = sui_menu_dispatch_hid_sequence(&act, sui_hid_emit_key_event, client);
        g_dispatching_synth_key = 0;
        CFRelease(client);
        fprintf(stderr,
                "SYSTEMUISERVER: dispatched menu action '%s' -> hid_usage=0x%02x mods=0x%x\n",
                label, act.usage, act.mods);
        fflush(stderr);
        return ok ? 0 : -1;
    }
    return 0;
}

static void sui_open_submenu_locked(int row_idx) {
    if (!sui_lock_input_allowed(&g_lock_state))
        return;
    if (g_active_menu_idx < 0 || row_idx < 0 || row_idx >= g_menu_row_count) {
        sui_close_submenu_locked();
        return;
    }
    if (!g_menu_rows[row_idx].has_submenu) {
        sui_close_submenu_locked();
        return;
    }
    if (g_submenu_wid == 0)
        return;

    sui_populate_submenu_rows_locked(g_menu_rows[row_idx].label);
    int sx = g_menu_x + g_menu_w - 4;
    if (sx + g_submenu_w > g_disp_w - 8)
        sx = g_menu_x - g_submenu_w + 4;
    if (sx < 4)
        sx = 4;
    int sy = g_menu_y + sui_menu_row_y_locked(row_idx) - SUI_MENU_PAD_Y;
    if (sy + g_submenu_h > g_disp_h - 8)
        sy = g_disp_h - g_submenu_h - 8;
    if (sy < SUI_STRIP_H)
        sy = SUI_STRIP_H;

    int already_open = (g_active_submenu_row >= 0);
    g_active_submenu_row = row_idx;
    g_submenu_hover_row = -1;
    g_submenu_x = sx;
    g_submenu_y = sy;

    CGPoint pt =
        CGPointMake((CGFloat)(g_submenu_x * g_scale_i), (CGFloat)(g_submenu_y * g_scale_i));
    SLSMoveWindow(g_cid, g_submenu_wid, &pt);
    sui_render_submenu_locked();
    if (!already_open)
        SLSOrderWindow(g_cid, g_submenu_wid, kCGSOrderAbove, 0);
    sui_render_menu_locked();
}

static void sui_open_or_scrub_menu_locked(int idx, int is_scrub) {
    if (!sui_lock_input_allowed(&g_lock_state))
        return;
    if (g_mb_title_count == 0)
        sui_sync_menubar_titles_locked();
    if (idx < 0 || idx >= g_mb_title_count || g_menu_wid == 0)
        return;

    /* Strict mutual exclusion: opening any top-level menu closes any open status popover */
    if (g_active_popover != SUI_POPOVER_NONE)
        sui_close_popover_locked();

    int was_open = (g_active_menu_idx >= 0);
    if (was_open && g_active_menu_idx == idx)
        return;

    /* Dismiss any open submenu when switching top-level menus */
    sui_close_submenu_locked();

    g_active_menu_idx = idx;
    sui_populate_menu_rows_locked(idx);
    g_menu_hover_row = -1;

    int mx = g_mb_titles[idx].x;
    if (mx + g_menu_w > g_disp_w - 8)
        mx = g_disp_w - g_menu_w - 8;
    if (mx < 4)
        mx = 4;
    g_menu_x = mx;
    g_menu_y = SUI_STRIP_H + 2;

    /* Atomic zero-flicker switch: resize/render + move in place without ordering out g_menu_wid */
    sui_render_menu_locked();
    CGPoint pt = CGPointMake((CGFloat)(g_menu_x * g_scale_i), (CGFloat)(g_menu_y * g_scale_i));
    SLSMoveWindow(g_cid, g_menu_wid, &pt);
    if (!was_open) {
        SLSOrderWindow(g_cid, g_menu_wid, kCGSOrderAbove, 0);
    } else if (is_scrub) {
        g_menu_switch_count++;
    }
    fprintf(stderr, "SYSTEMUISERVER: %s menu idx=%d title='%s' rect=(%d,%d %dx%d)\n",
            was_open ? "scrubbed" : "opened", idx, g_mb_titles[idx].title, g_menu_x, g_menu_y,
            g_menu_w, g_menu_h);
}

static void sui_close_popover_locked(void) {
    int had_pop = (g_active_popover != SUI_POPOVER_NONE);
    int had_hover = (g_hover_builtin != 0 || g_hover_item_id != 0);
    if (!had_pop && !had_hover)
        return;
    g_active_popover = SUI_POPOVER_NONE;
    g_hover_builtin = 0;
    g_hover_item_id = 0;
    if (had_pop && g_pop_wid != 0)
        SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderOut, 0);
    sui_render_locked();
}

static void sui_dismiss_all_locked(void) {
    int any = (g_active_menu_idx >= 0 || g_active_submenu_row >= 0 ||
               g_active_popover != SUI_POPOVER_NONE);
    g_hover_builtin = 0;
    g_hover_item_id = 0;
    g_menu_hover_row = -1;
    g_submenu_hover_row = -1;
    sui_close_menu_locked(0);
    if (g_active_popover != SUI_POPOVER_NONE) {
        g_active_popover = SUI_POPOVER_NONE;
        if (g_pop_wid != 0)
            SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderOut, 0);
    }
    /* Always redraw and flush the top-bar strip so no gray highlight pill stays stuck on Esc. */
    sui_render_locked();
    if (any) {
        g_dismiss_count++;
        sui_write_ready_locked();
    }
}

static void sui_lock_cb_dismiss(void *ctx) {
    (void)ctx;
    sui_dismiss_all_locked();
}

static void sui_lock_cb_refresh_materials(void *ctx) {
    (void)ctx;
    sui_apply_window_materials_locked();
}

static void sui_lock_cb_render_strip(void *ctx) {
    (void)ctx;
    sui_render_locked();
}

static void sui_lock_cb_order_above(void *ctx) {
    (void)ctx;
    if (g_wid != 0)
        SLSOrderWindow(g_cid, g_wid, kCGSOrderAbove, 0);
}

static void sui_lock_cb_write_ready(void *ctx) {
    (void)ctx;
    sui_write_ready_locked();
}

static void sui_set_locked_locked(int locked) {
    static const sui_lock_ops_t kLockOps = {
        .dismiss_overlays = sui_lock_cb_dismiss,
        .refresh_materials = sui_lock_cb_refresh_materials,
        .render_strip = sui_lock_cb_render_strip,
        .order_strip_above = sui_lock_cb_order_above,
        .write_ready = sui_lock_cb_write_ready,
    };
    if (!sui_lock_transition(&g_lock_state, locked, &kLockOps, NULL))
        return;
    if (g_lock_state.locked) {
        fprintf(stderr, "SYSTEMUISERVER: shielded for lock screen (kept strip alive wid=%u)\n",
                (unsigned)g_wid);
    } else {
        fprintf(
            stderr,
            "SYSTEMUISERVER: restored top bar after unlock (rendered before order-above wid=%u)\n",
            (unsigned)g_wid);
    }
}

static void sui_open_popover_locked(uint32_t kind) {
    if (!sui_lock_input_allowed(&g_lock_state))
        return;
    if (kind == SUI_POPOVER_NONE) {
        sui_close_popover_locked();
        return;
    }
    if (g_pop_wid == 0 || !g_pop_surf)
        return;

    /* Strict mutual exclusion: opening a status popover closes any open menu/submenu */
    if (g_active_menu_idx >= 0 || g_active_submenu_row >= 0)
        sui_close_menu_locked(0);

    int anchor_x = g_strip_x + g_clock_x + g_clock_w / 2;
    if (kind == SUI_POPOVER_SOUND)
        anchor_x = g_strip_x + g_vol_x + g_vol_w / 2;
    else if (kind == SUI_POPOVER_NETWORK)
        anchor_x = g_strip_x + g_wifi_x + g_wifi_w / 2;
    else if (kind == SUI_POPOVER_APPEARANCE)
        anchor_x = g_strip_x + g_theme_x + g_theme_w / 2;

    int px = anchor_x - SUI_POP_W / 2;
    if (px + SUI_POP_W > g_disp_w - 8)
        px = g_disp_w - SUI_POP_W - 8;
    if (px < 8)
        px = 8;
    g_pop_x = px;
    g_pop_y = SUI_STRIP_H + 4;
    int was_open = (g_active_popover != SUI_POPOVER_NONE);
    g_active_popover = kind;

    if (g_pop_surf_attached) {
        CGPoint pt = CGPointMake((CGFloat)(g_pop_x * g_scale_i), (CGFloat)(g_pop_y * g_scale_i));
        SLSMoveWindow(g_cid, g_pop_wid, &pt);
        sui_render_popover_locked();
        if (!was_open)
            SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderAbove, 0);
    }
    sui_render_locked();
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
        pthread_mutex_lock(&g_lock);
        sui_reap_item_by_id_locked(job->item_id);
        pthread_mutex_unlock(&g_lock);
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
                               const char *title, uint32_t icon_surface_id, uint32_t *out_id,
                               int32_t *out_x, int32_t *out_w) {
    int slot = -1;
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (!g_items[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        if (cb_port != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), cb_port);
        return -1;
    }

    if (cb_port != MACH_PORT_NULL && g_dead_port != MACH_PORT_NULL) {
        mach_port_t prev = MACH_PORT_NULL;
        kern_return_t nkr =
            mach_port_request_notification(mach_task_self(), cb_port, MACH_NOTIFY_DEAD_NAME, 0,
                                           g_dead_port, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
        if (prev != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), prev);
        if (nkr == KERN_INVALID_ARGUMENT) {
            mach_port_deallocate(mach_task_self(), cb_port);
            return -1;
        }
    }

    sui_client_item_t *it = &g_items[slot];
    memset(it, 0, sizeof(*it));
    it->used = 1;
    it->item_id = g_next_item_id++;
    it->pid = pid;
    it->callback_port = cb_port;
    it->length = length;
    it->visible = visible ? 1u : 0u;
    it->icon_surface_id = icon_surface_id;
    if (title)
        strncpy(it->title, title, SUI_TITLE_MAX - 1);
    sui_render_locked();

    *out_id = it->item_id;
    *out_x = g_strip_x + it->local_x;
    *out_w = it->local_w;
    fprintf(stderr, "SYSTEMUISERVER: added NSStatusItem id=%u pid=%d title='%s' sid=%u x=%d w=%d\n",
            it->item_id, it->pid, it->title, it->icon_surface_id, *out_x, *out_w);
    return 0;
}

static void sui_reap_item_by_id_locked(uint32_t item_id) {
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_items[i].used && g_items[i].item_id == item_id) {
            fprintf(stderr,
                    "SYSTEMUISERVER: reaped dead-send NSStatusItem id=%u pid=%d title='%s'\n",
                    g_items[i].item_id, g_items[i].pid, g_items[i].title);
            if ((uint32_t)g_hover_item_id == g_items[i].item_id)
                g_hover_item_id = 0;
            if (g_items[i].callback_port != MACH_PORT_NULL) {
                mach_port_t prev = MACH_PORT_NULL;
                (void)mach_port_request_notification(mach_task_self(), g_items[i].callback_port,
                                                     MACH_NOTIFY_DEAD_NAME, 0, MACH_PORT_NULL,
                                                     MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
                if (prev != MACH_PORT_NULL)
                    mach_port_deallocate(mach_task_self(), prev);
                mach_port_deallocate(mach_task_self(), g_items[i].callback_port);
            }
            memset(&g_items[i], 0, sizeof(g_items[i]));
            g_dead_reap_count++;
            sui_render_locked();
            return;
        }
    }
}

static void sui_reap_dead_port_locked(mach_port_t dead_port) {
    int reaped = 0;
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_items[i].used && g_items[i].callback_port == dead_port) {
            fprintf(stderr, "SYSTEMUISERVER: reaped dead NSStatusItem id=%u pid=%d title='%s'\n",
                    g_items[i].item_id, g_items[i].pid, g_items[i].title);
            if ((uint32_t)g_hover_item_id == g_items[i].item_id)
                g_hover_item_id = 0;
            mach_port_deallocate(mach_task_self(), g_items[i].callback_port);
            memset(&g_items[i], 0, sizeof(g_items[i]));
            g_dead_reap_count++;
            reaped++;
        }
    }
    mach_port_deallocate(mach_task_self(), dead_port);
    if (reaped > 0)
        sui_render_locked();
}

static void *sui_ipc_thread(void *arg) {
    mach_port_t svc = *(mach_port_t *)arg;
    mach_port_t pset = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &pset) != KERN_SUCCESS)
        return NULL;
    (void)mach_port_move_member(mach_task_self(), svc, pset);
    if (g_dead_port != MACH_PORT_NULL)
        (void)mach_port_move_member(mach_task_self(), g_dead_port, pset);

    unsigned char buf[4096];
    while (!g_stop) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        kern_return_t kr =
            mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf), pset, 200, MACH_PORT_NULL);
        if (kr == MACH_RCV_TIMED_OUT)
            continue;
        if (kr != KERN_SUCCESS)
            break;

        NSAutoreleasePool *ipc_pool = [[NSAutoreleasePool alloc] init];
        if (h->msgh_id == MACH_NOTIFY_DEAD_NAME) {
            mach_dead_name_notification_t *dn = (mach_dead_name_notification_t *)h;
            pthread_mutex_lock(&g_lock);
            sui_reap_dead_port_locked(dn->not_port);
            pthread_mutex_unlock(&g_lock);
        } else if (h->msgh_id == SUI_MSG_ADD_ITEM || h->msgh_id == SUI_MSG_ADD_ITEM_EX) {
            sui_msg_add_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = h->msgh_id + 100;

            uint32_t sid = 0;
            sui_msg_add_req_t *req = (sui_msg_add_req_t *)h;
            if (h->msgh_id == SUI_MSG_ADD_ITEM_EX && h->msgh_size >= sizeof(sui_msg_add_ex_req_t))
                sid = ((sui_msg_add_ex_req_t *)h)->icon_surface_id;

            pthread_mutex_lock(&g_lock);
            rep.status =
                sui_add_item_locked(req->callback_port.name, req->pid, req->length, req->visible,
                                    req->title, sid, &rep.item_id, &rep.screen_x, &rep.screen_w);
            pthread_mutex_unlock(&g_lock);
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

            int has_ex = (h->msgh_id == SUI_MSG_UPDATE_ITEM_EX &&
                          h->msgh_size >= sizeof(sui_msg_update_ex_req_t));
            uint32_t sid = has_ex ? ((sui_msg_update_ex_req_t *)h)->icon_surface_id : 0;

            pthread_mutex_lock(&g_lock);
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                if (g_items[i].used && g_items[i].item_id == req->item_id) {
                    g_items[i].length = req->length;
                    g_items[i].visible = req->visible ? 1u : 0u;
                    strncpy(g_items[i].title, req->title, SUI_TITLE_MAX - 1);
                    g_items[i].title[SUI_TITLE_MAX - 1] = '\0';
                    if (has_ex)
                        g_items[i].icon_surface_id = sid;
                    sui_render_locked();
                    rep.status = 0;
                    rep.screen_x = g_strip_x + g_items[i].local_x;
                    rep.screen_w = g_items[i].local_w;
                    fprintf(stderr,
                            "SYSTEMUISERVER: updated NSStatusItem id=%u title='%s' x=%d w=%d\n",
                            g_items[i].item_id, g_items[i].title, rep.screen_x, rep.screen_w);
                    break;
                }
            }
            pthread_mutex_unlock(&g_lock);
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

            pthread_mutex_lock(&g_lock);
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                if (g_items[i].used && g_items[i].item_id == req->item_id) {
                    if ((uint32_t)g_hover_item_id == g_items[i].item_id)
                        g_hover_item_id = 0;
                    if (g_items[i].callback_port != MACH_PORT_NULL) {
                        mach_port_t prev = MACH_PORT_NULL;
                        (void)mach_port_request_notification(
                            mach_task_self(), g_items[i].callback_port, MACH_NOTIFY_DEAD_NAME, 0,
                            MACH_PORT_NULL, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
                        if (prev != MACH_PORT_NULL)
                            mach_port_deallocate(mach_task_self(), prev);
                        mach_port_deallocate(mach_task_self(), g_items[i].callback_port);
                    }
                    memset(&g_items[i], 0, sizeof(g_items[i]));
                    sui_render_locked();
                    rep.status = 0;
                    break;
                }
            }
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_QUERY) {
            sui_refresh_system_status(0);
            sui_msg_query_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_QUERY + 100;

            pthread_mutex_lock(&g_lock);
            rep.strip_x = g_strip_x;
            rep.strip_w = SUI_STRIP_W;
            rep.wifi_up = g_wifi_up || g_net_up;
            rep.audio_muted = g_audio_muted;
            rep.audio_volume = g_audio_vol;
            strncpy(rep.clock_str, g_clock_str, sizeof(rep.clock_str) - 1);
            int order[SUI_MAX_CLIENT_ITEMS];
            int cnt = sui_collect_sorted_visible_items_locked(order);
            uint32_t n = 0;
            for (int k = 0; k < cnt; k++) {
                sui_client_item_t *it = &g_items[order[k]];
                if (it->local_w <= 0)
                    continue;
                rep.item_ids[n] = it->item_id;
                rep.item_x[n] = g_strip_x + it->local_x;
                rep.item_w[n] = it->local_w;
                strncpy(rep.item_titles[n], it->title, SUI_TITLE_MAX - 1);
                n++;
            }
            rep.item_count = n;
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_QUERY_EX) {
            sui_refresh_system_status(0);
            sui_msg_query_ex_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_QUERY_EX + 100;

            pthread_mutex_lock(&g_lock);
            rep.strip_x = g_strip_x;
            rep.strip_w = SUI_STRIP_W;
            rep.dark_mode = g_dark_mode;
            rep.active_popover = g_active_popover;
            rep.wifi_up = g_wifi_up;
            rep.net_up = g_net_up;
            rep.wifi_rssi = g_wifi_rssi;
            rep.audio_muted = g_audio_muted;
            rep.audio_volume = g_audio_vol;
            rep.dead_reap_count = g_dead_reap_count;
            rep.theme_change_count = g_theme_change_count;
            rep.audio_callback_count = g_audio_callback_count;
            strncpy(rep.clock_str, g_clock_str, sizeof(rep.clock_str) - 1);
            strncpy(rep.date_str, g_date_str, sizeof(rep.date_str) - 1);
            strncpy(rep.tz_str, g_tz_str, sizeof(rep.tz_str) - 1);
            strncpy(rep.ipv4_str, g_ipv4_str, sizeof(rep.ipv4_str) - 1);
            strncpy(rep.dns_str, g_dns_str, sizeof(rep.dns_str) - 1);
            strncpy(rep.wifi_ssid, g_wifi_ssid, sizeof(rep.wifi_ssid) - 1);
            int order[SUI_MAX_CLIENT_ITEMS];
            int cnt = sui_collect_sorted_visible_items_locked(order);
            uint32_t n = 0;
            for (int k = 0; k < cnt; k++) {
                sui_client_item_t *it = &g_items[order[k]];
                if (it->local_w <= 0)
                    continue;
                rep.item_ids[n] = it->item_id;
                rep.item_x[n] = g_strip_x + it->local_x;
                rep.item_w[n] = it->local_w;
                rep.item_surface_ids[n] = it->icon_surface_id;
                strncpy(rep.item_titles[n], it->title, SUI_TITLE_MAX - 1);
                n++;
            }
            rep.item_count = n;
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL,
                     MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_QUERY_UX) {
            sui_msg_query_ux_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_QUERY_UX + 100;

            pthread_mutex_lock(&g_lock);
            sui_sync_menubar_titles_locked();
            rep.status = 0;
            rep.active_menu_idx = g_active_menu_idx;
            rep.active_submenu_row = g_active_submenu_row;
            rep.active_popover = g_active_popover;
            rep.open_surface_count = ((g_active_menu_idx >= 0) ? 1u : 0u) +
                                     ((g_active_popover != SUI_POPOVER_NONE) ? 1u : 0u);
            rep.menu_switch_count = g_menu_switch_count;
            rep.menu_flicker_order_outs = g_menu_flicker_order_outs;
            rep.dismiss_count = g_dismiss_count;
            rep.menubar_title_count = (uint32_t)g_mb_title_count;
            rep.menu_popup_x = g_menu_x;
            rep.menu_popup_y = g_menu_y;
            rep.menu_popup_w = g_menu_w;
            rep.menu_popup_h = g_menu_h;
            rep.submenu_popup_x = g_submenu_x;
            rep.submenu_popup_y = g_submenu_y;
            rep.submenu_popup_w = g_submenu_w;
            rep.submenu_popup_h = g_submenu_h;
            for (int i = 0; i < g_mb_title_count && i < SUI_MAX_MENUBAR_TITLES; i++) {
                rep.menubar_x[i] = g_mb_titles[i].x;
                rep.menubar_w[i] = g_mb_titles[i].w;
                strncpy(rep.menubar_titles[i], g_mb_titles[i].title, 31);
            }
            if (g_active_menu_idx >= 0 && g_active_menu_idx < g_mb_title_count)
                strncpy(rep.active_menu_title, g_mb_titles[g_active_menu_idx].title, 31);
            pthread_mutex_unlock(&g_lock);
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
                pthread_mutex_lock(&g_lock);
                if (!sui_lock_input_allowed(&g_lock_state)) {
                    rep.status = -1;
                } else {
                    sui_dismiss_all_locked();
                    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                        if (g_items[i].used && g_items[i].item_id == req->arg1 &&
                            g_items[i].callback_port != MACH_PORT_NULL) {
                            if (mach_port_mod_refs(mach_task_self(), g_items[i].callback_port,
                                                   MACH_PORT_RIGHT_SEND, 1) == KERN_SUCCESS) {
                                hit_id = g_items[i].item_id;
                                cb = g_items[i].callback_port;
                                strncpy(title, g_items[i].title, SUI_TITLE_MAX - 1);
                                sx = g_strip_x + g_items[i].local_x + g_items[i].local_w / 2;
                            }
                            break;
                        }
                    }
                }
                pthread_mutex_unlock(&g_lock);
                if (hit_id != 0)
                    sui_dispatch_item_click(hit_id, cb, title, sx, sy);
                else
                    rep.status = -1;
            } else if (req->action == SUI_ACT_OPEN_POPOVER) {
                if (req->arg1 == SUI_POPOVER_NETWORK)
                    sui_refresh_system_status(1);
                else
                    sui_refresh_system_status(0);
                pthread_mutex_lock(&g_lock);
                if (!sui_lock_input_allowed(&g_lock_state))
                    rep.status = -1;
                else
                    sui_open_popover_locked(req->arg1);
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_CLOSE_POPOVER) {
                pthread_mutex_lock(&g_lock);
                sui_close_popover_locked();
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_TOGGLE_APPEARANCE) {
                int cur = g_dark_mode;
                sui_apply_appearance_toggle(!cur);
            } else if (req->action == SUI_ACT_SET_VOLUME) {
                rep.status = sui_set_hal_volume(req->fval);
            } else if (req->action == SUI_ACT_SET_MUTE) {
                rep.status = sui_set_hal_mute(req->arg1 ? 1 : 0);
            } else if (req->action == SUI_ACT_REFRESH_NOW) {
                sui_refresh_system_status(0);
                pthread_mutex_lock(&g_lock);
                sui_sync_menubar_titles_locked();
                sui_apply_window_materials_locked();
                sui_render_locked();
                if (g_active_popover != SUI_POPOVER_NONE)
                    sui_render_popover_locked();
                if (g_active_menu_idx >= 0)
                    sui_render_menu_locked();
                if (g_active_submenu_row >= 0)
                    sui_render_submenu_locked();
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_OPEN_MENU) {
                pthread_mutex_lock(&g_lock);
                if (!sui_lock_input_allowed(&g_lock_state)) {
                    rep.status = -1;
                } else {
                    sui_sync_menubar_titles_locked();
                    if ((int)req->arg1 >= 0 && (int)req->arg1 < g_mb_title_count)
                        sui_open_or_scrub_menu_locked((int)req->arg1, 0);
                    else
                        rep.status = -1;
                }
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_SCRUB_MENU) {
                pthread_mutex_lock(&g_lock);
                if (!sui_lock_input_allowed(&g_lock_state)) {
                    rep.status = -1;
                } else {
                    sui_sync_menubar_titles_locked();
                    if ((int)req->arg1 >= 0 && (int)req->arg1 < g_mb_title_count)
                        sui_open_or_scrub_menu_locked((int)req->arg1, 1);
                    else
                        rep.status = -1;
                }
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_OPEN_SUBMENU) {
                pthread_mutex_lock(&g_lock);
                if (sui_lock_input_allowed(&g_lock_state) && g_active_menu_idx >= 0 &&
                    (int)req->arg1 >= 0 && (int)req->arg1 < g_menu_row_count &&
                    g_menu_rows[req->arg1].has_submenu) {
                    sui_open_submenu_locked((int)req->arg1);
                } else {
                    rep.status = -1;
                }
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_DISMISS_ALL) {
                pthread_mutex_lock(&g_lock);
                sui_dismiss_all_locked();
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_ACTIVATE_MENU_ROW) {
                char act_label[40] = "";
                char act_shortcut[16] = "";
                int act_menu = -1;
                pthread_mutex_lock(&g_lock);
                int row = (int)req->arg1;
                if (sui_lock_input_allowed(&g_lock_state) && g_active_menu_idx >= 0 && row >= 0 &&
                    row < g_menu_row_count && !g_menu_rows[row].is_sep &&
                    g_menu_rows[row].enabled && !g_menu_rows[row].has_submenu) {
                    act_menu = g_active_menu_idx;
                    strncpy(act_label, g_menu_rows[row].label, sizeof(act_label) - 1);
                    act_label[sizeof(act_label) - 1] = '\0';
                    strncpy(act_shortcut, g_menu_rows[row].shortcut, sizeof(act_shortcut) - 1);
                    act_shortcut[sizeof(act_shortcut) - 1] = '\0';
                    fprintf(stderr, "SYSTEMUISERVER: ipc activated menu item='%s'\n", act_label);
                    sui_close_menu_locked(1);
                } else {
                    rep.status = -1;
                }
                pthread_mutex_unlock(&g_lock);
                if (act_menu >= 0 && act_label[0])
                    rep.status = sui_execute_menu_action(act_menu, act_label, act_shortcut, 0);
            } else {
                rep.status = -1;
            }

            pthread_mutex_lock(&g_lock);
            rep.active_popover = g_active_popover;
            rep.dark_mode = g_dark_mode;
            rep.audio_muted = g_audio_muted;
            rep.audio_volume = g_audio_vol;
            pthread_mutex_unlock(&g_lock);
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
                 sizeof(u.req), sizeof(u), reply, 200, MACH_PORT_NULL) == KERN_SUCCESS &&
        u.rep.status == 0) {
        int s = (g_scale_i > 1) ? g_scale_i : 1;
        *out_x = u.rep.cursor_x / s;
        *out_y = u.rep.cursor_y / s;
        g_rel_carry_x = 0.0;
        g_rel_carry_y = 0.0;
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static void sui_handle_popover_click(int px, int py) {
    if (!sui_lock_input_allowed(&g_lock_state))
        return;
    uint32_t pop = g_active_popover;
    if (pop == SUI_POPOVER_SOUND) {
        /* Volume slider hit box: x=14..254, y=62..90 */
        if (px >= 14 && px <= SUI_POP_W - 14 && py >= 62 && py <= 90) {
            float frac = (float)(px - 18) / (float)(SUI_POP_W - 36);
            if (frac < 0.0f)
                frac = 0.0f;
            if (frac > 1.0f)
                frac = 1.0f;
            if (g_audio_muted && frac > 0.01f)
                sui_set_hal_mute(0);
            sui_set_hal_volume(frac);
            return;
        }
        /* Mute toggle button: x=18..250, y=104..134 */
        if (px >= 18 && px <= SUI_POP_W - 18 && py >= 104 && py <= 134) {
            sui_set_hal_mute(!g_audio_muted);
            return;
        }
    } else if (pop == SUI_POPOVER_APPEARANCE) {
        if (py >= 50 && py <= 116) {
            if (px >= 18 && px <= 126)
                sui_apply_appearance_toggle(0);
            else if (px >= 142 && px <= 250)
                sui_apply_appearance_toggle(1);
        }
    } else if (pop == SUI_POPOVER_NETWORK) {
        int hit_action = 0;
        /* Top-right Wi-Fi toggle / Rescan pill: x=W-82..W-12, y=6..32 */
        if (px >= SUI_POP_W - 82 && px <= SUI_POP_W - 12 && py >= 6 && py <= 32) {
            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
            CWWiFiClient *wc = [CWWiFiClient sharedWiFiClient];
            CWInterface *iface = wc ? [wc interface] : nil;
            if (iface != nil && [iface respondsToSelector:@selector(setPower:error:)]) {
                NSError *err = nil;
                BOOL next_pwr = ![iface powerOn];
                [iface setPower:next_pwr error:&err];
                fprintf(stderr, "SYSTEMUISERVER: Wi-Fi power toggled -> %d\n", (int)next_pwr);
            }
            [pool release];
            hit_action = 1;
        } else if (px >= 12 && px <= SUI_POP_W - 12 && py >= 43 && py <= 71) {
            /* Active connection row: refresh live link/IP status */
            hit_action = 1;
        } else if (g_wifi_scan_count > 0 && px >= 14 && px <= SUI_POP_W - 14 && py >= 136 &&
                   py < 136 + 3 * 18) {
            int idx = (py - 136) / 18;
            if (idx >= 0 && idx < g_wifi_scan_count) {
                fprintf(stderr, "SYSTEMUISERVER: Wi-Fi scan row clicked ssid='%s'\n",
                        g_wifi_scans[idx].ssid);
                hit_action = 1;
            }
        } else if (g_wifi_scan_count == 0 && px >= 18 && px <= SUI_POP_W - 18 && py >= 154 &&
                   py <= 184) {
            /* Refresh Network Status button */
            hit_action = 1;
        }
        if (hit_action) {
            sui_refresh_system_status(1);
            pthread_mutex_lock(&g_lock);
            if (g_active_popover == SUI_POPOVER_NETWORK)
                sui_render_popover_locked();
            sui_render_locked();
            pthread_mutex_unlock(&g_lock);
        }
    }
}

static void sui_hid_cb_impl(IOHIDEventRef event) {
    if (!event || !sui_lock_input_allowed(&g_lock_state))
        return;

    uint32_t etype = (uint32_t)IOHIDEventGetType(event);
    if (etype == kIOHIDEventTypeKeyboard) {
        if (g_dispatching_synth_key)
            return;
        int64_t usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        int64_t down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        /* Escape key (HID Usage 0x29) dismisses any open menu, submenu, and popover cleanly */
        if (usage == 0x29 && down != 0) {
            pthread_mutex_lock(&g_lock);
            if (sui_lock_input_allowed(&g_lock_state))
                sui_dismiss_all_locked();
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
        double sc = hm_clamp_scale(g_scale);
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
        if (g_cur_x >= g_disp_w) {
            g_cur_x = g_disp_w - 1;
            g_rel_carry_x = 0.0;
        }
        if (g_cur_y >= g_disp_h) {
            g_cur_y = g_disp_h - 1;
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
        pthread_mutex_lock(&g_lock);
        if (g_active_menu_idx >= 0 || g_active_submenu_row >= 0 ||
            g_active_popover != SUI_POPOVER_NONE)
            sui_dismiss_all_locked();
        pthread_mutex_unlock(&g_lock);
        return;
    }

    if (left_drag || left_up) {
        pthread_mutex_lock(&g_lock);
        int is_sound_pop = (g_active_popover == SUI_POPOVER_SOUND);
        int pop_x = g_pop_x;
        int pop_y = g_pop_y;
        int muted = g_audio_muted;
        pthread_mutex_unlock(&g_lock);
        /* hidd waits for slow clients, so setting the volume for every event would delay the
         * pointer everywhere. Follow it at about 30 Hz; the release sets the final value. */
        static uint64_t last_set_ns;
        static int dragging;
        uint64_t now_ns = clock_gettime_nsec_np(CLOCK_MONOTONIC);
        if (left_drag && is_sound_pop) {
            dragging = 1;
            if (now_ns - last_set_ns < 33000000ull)
                return;
        }
        int finish = left_up && dragging;
        if (left_up)
            dragging = 0;
        if (is_sound_pop && (left_drag || finish)) {
            int qx = g_cur_x, qy = g_cur_y;
            if (!(absolute && (rx != 0.0 || ry != 0.0)) && sui_query_cursor(&qx, &qy) == 0) {
                g_cur_x = qx;
                g_cur_y = qy;
            }
            int px = g_cur_x - pop_x;
            int py = g_cur_y - pop_y;
            if (px >= 14 && px <= SUI_POP_W - 14 && py >= 56 && py <= 96) {
                float frac = (float)(px - 18) / (float)(SUI_POP_W - 36);
                if (frac < 0.0f)
                    frac = 0.0f;
                if (frac > 1.0f)
                    frac = 1.0f;
                if (muted && frac > 0.01f)
                    sui_set_hal_mute(0);
                sui_set_hal_volume(frac);
                last_set_ns = clock_gettime_nsec_np(CLOCK_MONOTONIC);
            }
            if (left_drag)
                return;
        }
    }

    if (left_up) {
        char act_label[40] = "";
        char act_shortcut[16] = "";
        int act_menu_idx = -1;
        int act_is_sub = 0;
        pthread_mutex_lock(&g_lock);
        if (g_active_menu_idx >= 0) {
            int sub_r = sui_hit_submenu_row_locked(g_cur_x, g_cur_y);
            int menu_r = sui_hit_menu_row_locked(g_cur_x, g_cur_y);
            int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
            if (sub_r >= 0) {
                if (g_submenu_rows[sub_r].enabled) {
                    act_menu_idx = g_active_menu_idx;
                    act_is_sub = 1;
                    strncpy(act_label, g_submenu_rows[sub_r].label, sizeof(act_label) - 1);
                    act_label[sizeof(act_label) - 1] = '\0';
                    strncpy(act_shortcut, g_submenu_rows[sub_r].shortcut, sizeof(act_shortcut) - 1);
                    act_shortcut[sizeof(act_shortcut) - 1] = '\0';
                    fprintf(stderr, "SYSTEMUISERVER: activated submenu item='%s'\n", act_label);
                }
                sui_close_menu_locked(1);
            } else if (menu_r >= 0 && !g_menu_rows[menu_r].has_submenu) {
                if (g_menu_rows[menu_r].enabled) {
                    act_menu_idx = g_active_menu_idx;
                    strncpy(act_label, g_menu_rows[menu_r].label, sizeof(act_label) - 1);
                    act_label[sizeof(act_label) - 1] = '\0';
                    strncpy(act_shortcut, g_menu_rows[menu_r].shortcut, sizeof(act_shortcut) - 1);
                    act_shortcut[sizeof(act_shortcut) - 1] = '\0';
                    fprintf(stderr, "SYSTEMUISERVER: activated menu item='%s'\n", act_label);
                }
                sui_close_menu_locked(1);
            } else if (mb_idx >= 0 && mb_idx == g_menu_pressed_idx && g_menu_opened_on_down) {
                /* Click-release on the title that just opened the menu: keep menu open */
            } else if (mb_idx < 0 && menu_r < 0 && sub_r < 0 && g_menu_pressed_idx >= 0) {
                sui_close_menu_locked(1);
            }
            g_menu_pressed_idx = -1;
            g_menu_opened_on_down = 0;
        }
        pthread_mutex_unlock(&g_lock);
        if (act_menu_idx >= 0 && act_label[0])
            (void)sui_execute_menu_action(act_menu_idx, act_label, act_shortcut, act_is_sub);
        return;
    }

    if (!left_down) {
        pthread_mutex_lock(&g_lock);
        if (g_active_menu_idx >= 0) {
            int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
            if (mb_idx >= 0 && mb_idx != g_active_menu_idx) {
                g_menu_hover_scrubbed_idx = mb_idx;
                sui_open_or_scrub_menu_locked(mb_idx, 1);
            } else if (g_active_submenu_row >= 0 && g_cur_x >= g_submenu_x &&
                       g_cur_x < g_submenu_x + g_submenu_w && g_cur_y >= g_submenu_y &&
                       g_cur_y < g_submenu_y + g_submenu_h) {
                g_menu_hover_scrubbed_idx = -1;
                int sr = sui_hit_submenu_row_locked(g_cur_x, g_cur_y);
                if (sr != g_submenu_hover_row) {
                    g_submenu_hover_row = sr;
                    sui_render_submenu_locked();
                }
            } else {
                int mr = sui_hit_menu_row_locked(g_cur_x, g_cur_y);
                if (mr >= 0)
                    g_menu_hover_scrubbed_idx = -1;
                if (mr != g_menu_hover_row) {
                    g_menu_hover_row = mr;
                    if (mr >= 0 && g_menu_rows[mr].has_submenu) {
                        sui_open_submenu_locked(mr);
                    } else if (mr >= 0 && g_active_submenu_row >= 0) {
                        sui_close_submenu_locked();
                        sui_render_menu_locked();
                    } else {
                        sui_render_menu_locked();
                    }
                }
            }
            pthread_mutex_unlock(&g_lock);
            return;
        }

        int new_hover = 0, new_builtin = 0;
        if (g_cur_y < SUI_STRIP_H && g_cur_x >= g_strip_x) {
            int lx = g_cur_x - g_strip_x;
            if (lx >= g_clock_x && lx < g_clock_x + g_clock_w)
                new_builtin = SUI_POPOVER_CLOCK;
            else if (lx >= g_theme_x && lx < g_theme_x + g_theme_w)
                new_builtin = SUI_POPOVER_APPEARANCE;
            else if (lx >= g_wifi_x && lx < g_wifi_x + g_wifi_w)
                new_builtin = SUI_POPOVER_NETWORK;
            else if (lx >= g_vol_x && lx < g_vol_x + g_vol_w)
                new_builtin = SUI_POPOVER_SOUND;
            else {
                for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                    sui_client_item_t *it = &g_items[i];
                    if (it->used && it->visible && it->local_w > 0 && lx >= it->local_x &&
                        lx < it->local_x + it->local_w) {
                        new_hover = (int)it->item_id;
                        break;
                    }
                }
            }
            if (new_hover != g_hover_item_id || new_builtin != g_hover_builtin) {
                g_hover_item_id = new_hover;
                g_hover_builtin = new_builtin;
                sui_render_locked();
            }
        } else if (g_hover_item_id != 0 || g_hover_builtin != 0) {
            g_hover_item_id = 0;
            g_hover_builtin = 0;
            sui_render_locked();
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }

    int qx = g_cur_x, qy = g_cur_y;
    if (sui_query_cursor(&qx, &qy) == 0) {
        g_cur_x = qx;
        g_cur_y = qy;
    }

    {
        char act_label[40] = "";
        char act_shortcut[16] = "";
        int act_menu_idx = -1;
        int act_is_sub = 0;
        int menu_handled = 0;
        pthread_mutex_lock(&g_lock);
        if (g_active_menu_idx >= 0) {
            int sub_r = sui_hit_submenu_row_locked(g_cur_x, g_cur_y);
            if (sub_r >= 0) {
                if (g_submenu_rows[sub_r].enabled) {
                    act_menu_idx = g_active_menu_idx;
                    act_is_sub = 1;
                    strncpy(act_label, g_submenu_rows[sub_r].label, sizeof(act_label) - 1);
                    act_label[sizeof(act_label) - 1] = '\0';
                    strncpy(act_shortcut, g_submenu_rows[sub_r].shortcut, sizeof(act_shortcut) - 1);
                    act_shortcut[sizeof(act_shortcut) - 1] = '\0';
                    fprintf(stderr, "SYSTEMUISERVER: clicked submenu item='%s'\n", act_label);
                }
                sui_close_menu_locked(1);
                menu_handled = 1;
            } else {
                int menu_r = sui_hit_menu_row_locked(g_cur_x, g_cur_y);
                if (menu_r >= 0) {
                    if (g_menu_rows[menu_r].has_submenu) {
                        sui_open_submenu_locked(menu_r);
                    } else {
                        if (g_menu_rows[menu_r].enabled) {
                            act_menu_idx = g_active_menu_idx;
                            strncpy(act_label, g_menu_rows[menu_r].label, sizeof(act_label) - 1);
                            act_label[sizeof(act_label) - 1] = '\0';
                            strncpy(act_shortcut, g_menu_rows[menu_r].shortcut,
                                    sizeof(act_shortcut) - 1);
                            act_shortcut[sizeof(act_shortcut) - 1] = '\0';
                            fprintf(stderr, "SYSTEMUISERVER: clicked menu item='%s'\n", act_label);
                        }
                        sui_close_menu_locked(1);
                    }
                    menu_handled = 1;
                } else {
                    int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
                    if (mb_idx >= 0) {
                        if (mb_idx == g_active_menu_idx) {
                            if (mb_idx == g_menu_hover_scrubbed_idx) {
                                /* Pointer hovered onto adjacent title and clicked: keep switched menu open */
                                g_menu_hover_scrubbed_idx = -1;
                                g_menu_pressed_idx = mb_idx;
                                g_menu_opened_on_down = 1;
                            } else {
                                sui_close_menu_locked(1);
                            }
                        } else {
                            g_menu_hover_scrubbed_idx = -1;
                            g_menu_pressed_idx = mb_idx;
                            g_menu_opened_on_down = 1;
                            sui_open_or_scrub_menu_locked(mb_idx, 1);
                        }
                        menu_handled = 1;
                    } else {
                        sui_close_menu_locked(1);
                        if (g_cur_y >= SUI_STRIP_H || g_cur_x < g_strip_x)
                            menu_handled = 1;
                    }
                }
            }
        }
        pthread_mutex_unlock(&g_lock);
        if (act_menu_idx >= 0 && act_label[0])
            (void)sui_execute_menu_action(act_menu_idx, act_label, act_shortcut, act_is_sub);
        if (menu_handled)
            return;
    }

    {
        int pop_click = 0;
        int pop_dismiss_ret = 0;
        int pop_lx = 0, pop_ly = 0;
        pthread_mutex_lock(&g_lock);
        if (g_active_popover != SUI_POPOVER_NONE) {
            if (g_cur_x >= g_pop_x && g_cur_x < g_pop_x + SUI_POP_W && g_cur_y >= g_pop_y &&
                g_cur_y < g_pop_y + SUI_POP_H) {
                pop_click = 1;
                pop_lx = g_cur_x - g_pop_x;
                pop_ly = g_cur_y - g_pop_y;
            } else {
                sui_close_popover_locked();
                g_dismiss_count++;
                sui_write_ready_locked();
                if (g_cur_y >= SUI_STRIP_H)
                    pop_dismiss_ret = 1;
            }
        }
        pthread_mutex_unlock(&g_lock);
        if (pop_click) {
            sui_handle_popover_click(pop_lx, pop_ly);
            return;
        }
        if (pop_dismiss_ret)
            return;
    }

    if (g_cur_y < SUI_STRIP_H && g_cur_x < g_strip_x) {
        pthread_mutex_lock(&g_lock);
        if (sui_lock_input_allowed(&g_lock_state)) {
            sui_sync_menubar_titles_locked();
            int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
            if (mb_idx >= 0) {
                g_menu_pressed_idx = mb_idx;
                g_menu_opened_on_down = 1;
                sui_open_or_scrub_menu_locked(mb_idx, 0);
            }
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }

    if (g_cur_y >= SUI_STRIP_H || g_cur_x < g_strip_x)
        return;

    int lx = g_cur_x - g_strip_x;
    uint32_t hit_id = 0;
    mach_port_t cb_port = MACH_PORT_NULL;
    char hit_title[SUI_TITLE_MAX] = "";
    uint32_t target_pop = SUI_POPOVER_NONE;
    int close_only = 0;

    pthread_mutex_lock(&g_lock);
    if (!sui_lock_input_allowed(&g_lock_state)) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    if (lx >= g_vol_x && lx < g_vol_x + g_vol_w) {
        if (g_active_popover == SUI_POPOVER_SOUND)
            close_only = 1;
        else
            target_pop = SUI_POPOVER_SOUND;
    } else if (lx >= g_wifi_x && lx < g_wifi_x + g_wifi_w) {
        if (g_active_popover == SUI_POPOVER_NETWORK)
            close_only = 1;
        else
            target_pop = SUI_POPOVER_NETWORK;
    } else if (lx >= g_theme_x && lx < g_theme_x + g_theme_w) {
        if (g_active_popover == SUI_POPOVER_APPEARANCE)
            close_only = 1;
        else
            target_pop = SUI_POPOVER_APPEARANCE;
    } else if (lx >= g_clock_x && lx < g_clock_x + g_clock_w) {
        if (g_active_popover == SUI_POPOVER_CLOCK)
            close_only = 1;
        else
            target_pop = SUI_POPOVER_CLOCK;
    } else {
        sui_dismiss_all_locked();
        for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
            sui_client_item_t *it = &g_items[i];
            if (!it->used || !it->visible || it->local_w <= 0)
                continue;
            if (lx >= it->local_x && lx < it->local_x + it->local_w &&
                it->callback_port != MACH_PORT_NULL) {
                if (mach_port_mod_refs(mach_task_self(), it->callback_port, MACH_PORT_RIGHT_SEND,
                                       1) == KERN_SUCCESS) {
                    hit_id = it->item_id;
                    cb_port = it->callback_port;
                    strncpy(hit_title, it->title, SUI_TITLE_MAX - 1);
                }
                break;
            }
        }
    }
    if (close_only)
        sui_close_popover_locked();
    pthread_mutex_unlock(&g_lock);

    if (target_pop != SUI_POPOVER_NONE) {
        sui_refresh_system_status(target_pop == SUI_POPOVER_NETWORK ? 1 : 0);
        pthread_mutex_lock(&g_lock);
        sui_open_popover_locked(target_pop);
        pthread_mutex_unlock(&g_lock);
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

static int sui_query_display_geometry(int *out_w_px, int *out_h_px, double *out_scale) {
    if (g_carender == MACH_PORT_NULL && sui_refresh_carender_port() != 0)
        return -1;

    mach_port_t rp = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp) != KERN_SUCCESS)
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
    u.req.header.msgh_local_port = rp;
    u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    u.req.action = CA_DESKTOP_ACT_QUERY;
    kern_return_t kr =
        mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                 sizeof(u.req), sizeof(u), rp, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), rp);
    if (kr != KERN_SUCCESS) {
        if (kr == MACH_SEND_INVALID_DEST || kr == MACH_SEND_INVALID_RIGHT)
            (void)sui_refresh_carender_port();
        return -1;
    }
    if (u.rep.disp_width == 0 || u.rep.disp_height == 0)
        return -1;

    if (out_w_px)
        *out_w_px = (int)u.rep.disp_width;
    if (out_h_px)
        *out_h_px = (int)u.rep.disp_height;
    if (out_scale) {
        double backing_scale = 1.0;
        if (SLSGetDisplayBackingScaleFactor(0, &backing_scale) == kSLSErrorSuccess &&
            backing_scale >= 1.5)
            *out_scale = hm_clamp_scale(2.0);
        else
            *out_scale = hm_clamp_scale(1.0);
    }
    return 0;
}

/* Dynamically reflow strip, popovers, and menus whenever SkyLight display
 * resolution or HiDPI backing scale changes (e.g., Displays -> Apply Mode). */
static int sui_sync_display_geometry_locked(int new_w_px, int new_h_px, double new_scale) {
    if (new_w_px <= 0 || new_h_px <= 0)
        return 0;
    double clamped_scale = hm_clamp_scale(new_scale);
    int new_scale_i = (int)llround(clamped_scale);
    if (new_w_px == g_disp_w_px && new_h_px == g_disp_h_px && new_scale_i == g_scale_i)
        return 0;

    int scale_changed = (new_scale_i != g_scale_i);
    g_disp_w_px = new_w_px;
    g_disp_h_px = new_h_px;
    g_scale = clamped_scale;
    g_scale_i = new_scale_i;
    g_disp_w = (int)llround(hm_px_to_pt((double)g_disp_w_px, g_scale));
    g_disp_h = (int)llround(hm_px_to_pt((double)g_disp_h_px, g_scale));
    g_strip_x = g_disp_w - SUI_STRIP_W;
    if (g_strip_x < 0)
        g_strip_x = 0;

    sui_dismiss_all_locked();

    float strip_x_px = (float)hm_pt_to_px((double)g_strip_x, g_scale);
    if (scale_changed) {
        int sw_px = (int)hm_pt_to_px((double)SUI_STRIP_W, g_scale);
        int sh_px = (int)hm_pt_to_px((double)SUI_STRIP_H, g_scale);
        if (g_wid != 0) {
            CGRect sr = CGRectMake(0, 0, (CGFloat)sw_px, (CGFloat)sh_px);
            CGSRegionRef rgn = NULL;
            if (SLSNewRegionWithRect(&sr, &rgn) == kSLSErrorSuccess && rgn) {
                (void)SLSSetWindowShape(g_cid, g_wid, strip_x_px, 0.0f, rgn);
                SLSReleaseRegion(rgn);
            }
            IOSurfaceRef ns = sui_create_surface(sw_px, sh_px);
            if (ns && sui_sls_set_surface(g_wid, ns) == 0) {
                if (g_surf)
                    CFRelease(g_surf);
                g_surf = ns;
                g_surf_attached = 1;
            } else if (ns) {
                CFRelease(ns);
            }
        }
        if (g_pop_wid != 0) {
            int pw_px = (int)hm_pt_to_px((double)SUI_POP_W, g_scale);
            int ph_px = (int)hm_pt_to_px((double)SUI_POP_H, g_scale);
            int px_pt = g_disp_w - SUI_POP_W - 8;
            if (px_pt < 0)
                px_pt = 0;
            CGRect pr = CGRectMake(0, 0, (CGFloat)pw_px, (CGFloat)ph_px);
            CGSRegionRef prgn = NULL;
            if (SLSNewRegionWithRect(&pr, &prgn) == kSLSErrorSuccess && prgn) {
                (void)SLSSetWindowShape(
                    g_cid, g_pop_wid, (float)hm_pt_to_px((double)px_pt, g_scale),
                    (float)hm_pt_to_px((double)(SUI_STRIP_H + 4), g_scale), prgn);
                SLSReleaseRegion(prgn);
            }
            IOSurfaceRef nps = sui_create_surface(pw_px, ph_px);
            if (nps && sui_sls_set_surface(g_pop_wid, nps) == 0) {
                if (g_pop_surf)
                    CFRelease(g_pop_surf);
                g_pop_surf = nps;
                g_pop_surf_attached = 1;
            } else if (nps) {
                CFRelease(nps);
            }
        }
        /* Force menu & submenu surfaces to reallocate at the new scale on next open */
        g_menu_surf_h = 0;
        g_submenu_surf_h = 0;
        sui_gfx_reload_fonts_locked();
        sui_invalidate_sym_cache_locked();
        sui_apply_window_materials_locked();
        sui_sync_menubar_titles_locked();
    } else if (g_wid != 0) {
        CGPoint pt = CGPointMake((CGFloat)strip_x_px, 0.0f);
        SLSMoveWindow(g_cid, g_wid, &pt);
    }

    fprintf(stderr,
            "SYSTEMUISERVER: display geometry updated %dx%d@%dx -> logical=%dx%d strip_x=%d\n",
            g_disp_w_px, g_disp_h_px, g_scale_i, g_disp_w, g_disp_h, g_strip_x);
    return 1;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    for (int i = 0; i < 150 && !g_stop; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &g_carender) ==
                KERN_SUCCESS &&
            g_carender != MACH_PORT_NULL)
            break;
        usleep(200000);
    }
    if (g_carender == MACH_PORT_NULL) {
        fprintf(stderr, "SYSTEMUISERVER: CARenderServer unavailable; exiting\n");
        return 1;
    }

    mach_port_t svc = MACH_PORT_NULL;
    if (bootstrap_check_in(bootstrap_port, EDEN_SUI_SERVICE_NAME, &svc) != KERN_SUCCESS) {
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &svc) == KERN_SUCCESS) {
            mach_port_insert_right(mach_task_self(), svc, svc, MACH_MSG_TYPE_MAKE_SEND);
            kern_return_t kr = bootstrap_register(bootstrap_port, EDEN_SUI_SERVICE_NAME, svc);
            fprintf(stderr, "SYSTEMUISERVER: registered %s kr=%d port=%u\n", EDEN_SUI_SERVICE_NAME,
                    (int)kr, svc);
        }
    } else {
        fprintf(stderr, "SYSTEMUISERVER: checked in %s port=%u\n", EDEN_SUI_SERVICE_NAME, svc);
    }

    (void)mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &g_dead_port);

    /* Wait (bounded up to 90s, 200ms backoff, returning immediately on first valid display)
     * for SkyLightServer to publish live display dimensions on slow amd64 TCG cold boots
     * (P1-LIVE-35 / QA-69), adding 0ms latency on fast arm64 HVF boots. */
    int disp_ready = 0;
    for (int attempt = 0; attempt < 450 && !g_stop; attempt++) {
        int q_w = 0, q_h = 0;
        double q_scale = 1.0;
        if (sui_query_display_geometry(&q_w, &q_h, &q_scale) == 0 && q_w > 0 && q_h > 0) {
            g_disp_w_px = q_w;
            g_disp_h_px = q_h;
            g_scale = q_scale;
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
            backing_scale >= 1.5)
            g_scale = hm_clamp_scale(2.0);
        else
            g_scale = hm_clamp_scale(1.0);
        fprintf(stderr, "SYSTEMUISERVER: display query timed out; falling back to %dx%d@%.1fx\n",
                g_disp_w_px, g_disp_h_px, g_scale);
    }
    g_scale_i = (int)llround(g_scale);

    /* Keep all internal layout & hit-test coordinates in logical points;
     * scale to physical pixels at the SkyLight window/shape/move/flush boundary. */
    g_disp_w = (int)llround(hm_px_to_pt((double)g_disp_w_px, g_scale));
    g_disp_h = (int)llround(hm_px_to_pt((double)g_disp_h_px, g_scale));
    g_strip_x = g_disp_w - SUI_STRIP_W;
    if (g_strip_x < 0)
        g_strip_x = 0;

    /* Create menu bar strip window (bounded up to 30s = 150 * 200ms for slow TCG boots;
     * re-fetches SLSMainConnectionID() on each attempt). */
    CGRect localR = CGRectMake(0, 0, (CGFloat)hm_pt_to_px((double)SUI_STRIP_W, g_scale),
                               (CGFloat)hm_pt_to_px((double)SUI_STRIP_H, g_scale));
    for (int attempt = 0; attempt < 150 && !g_stop; attempt++) {
        g_cid = SLSMainConnectionID();
        CGSRegionRef rgn = NULL;
        if (g_cid != 0 && SLSNewRegionWithRect(&localR, &rgn) == kSLSErrorSuccess && rgn) {
            if (SLSNewWindow(g_cid, 2, (float)hm_pt_to_px((double)g_strip_x, g_scale), 0.0f, rgn,
                             &g_wid) == kSLSErrorSuccess &&
                g_wid != 0) {
                SLSReleaseRegion(rgn);
                break;
            }
            SLSReleaseRegion(rgn);
        }
        usleep(200000);
    }
    if (g_cid == 0 || g_wid == 0) {
        fprintf(stderr, "SYSTEMUISERVER: SLSNewWindow failed (cid=%u wid=%u); exiting\n", g_cid,
                g_wid);
        return 1;
    }

    g_surf_attached = 0;
    for (int attempt = 0; attempt < 6 && !g_stop; attempt++) {
        if (g_surf) {
            CFRelease(g_surf);
            g_surf = NULL;
        }
        g_surf = sui_create_surface(SUI_STRIP_W * g_scale_i, SUI_STRIP_H * g_scale_i);
        if (g_surf && sui_sls_set_surface(g_wid, g_surf) == 0) {
            g_surf_attached = 1;
            break;
        }
        usleep(200000);
    }
    if (!g_surf) {
        fprintf(stderr, "SYSTEMUISERVER: sui_create_surface failed; exiting\n");
        return 1;
    }
    if (!g_surf_attached) {
        fprintf(stderr,
                "SYSTEMUISERVER: sui_sls_set_surface failed; continuing with fallback surface\n");
    }
    sui_sls_set_attrs(g_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_MENUBAR_EXTRA, 26, 1);
    sui_sls_set_attrs(g_wid, CA_WIN_ATTR_OPAQUE, 26, 0);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderAbove, 0);

    /* Create reusable floating popover window (ordered out until clicked) */
    CGRect popR = CGRectMake(0, 0, SUI_POP_W * g_scale_i, SUI_POP_H * g_scale_i);
    CGSRegionRef prgn = NULL;
    if (SLSNewRegionWithRect(&popR, &prgn) == kSLSErrorSuccess && prgn) {
        if (SLSNewWindow(g_cid, 2, (float)((g_disp_w - SUI_POP_W - 8) * g_scale_i),
                         (float)((SUI_STRIP_H + 4) * g_scale_i), prgn,
                         &g_pop_wid) == kSLSErrorSuccess &&
            g_pop_wid != 0) {
            g_pop_surf = sui_create_surface(SUI_POP_W * g_scale_i, SUI_POP_H * g_scale_i);
            if (g_pop_surf && sui_sls_set_surface(g_pop_wid, g_pop_surf) == 0) {
                g_pop_surf_attached = 1;
                sui_sls_set_attrs(g_pop_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 27, 0);
                SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderOut, 0);
            }
        }
        SLSReleaseRegion(prgn);
    }

    /* Create reusable top-level menu dropdown & submenu windows (ordered out until clicked) */
    {
        CGRect menuR = CGRectMake(0, 0, SUI_MENU_W * g_scale_i, SUI_MENU_H * g_scale_i);
        CGSRegionRef mrgn = NULL;
        if (SLSNewRegionWithRect(&menuR, &mrgn) == kSLSErrorSuccess && mrgn) {
            if (SLSNewWindow(g_cid, 2, (float)(4 * g_scale_i),
                             (float)((SUI_STRIP_H + 2) * g_scale_i), mrgn,
                             &g_menu_wid) == kSLSErrorSuccess &&
                g_menu_wid != 0) {
                g_menu_surf = sui_create_surface(SUI_MENU_W * g_scale_i, SUI_MENU_H * g_scale_i);
                g_menu_surf_h = SUI_MENU_H;
                if (g_menu_surf && sui_sls_set_surface(g_menu_wid, g_menu_surf) == 0) {
                    sui_sls_set_attrs(g_menu_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 27, 0);
                    SLSOrderWindow(g_cid, g_menu_wid, kCGSOrderOut, 0);
                }
            }
            SLSReleaseRegion(mrgn);
        }
        CGRect subR = CGRectMake(0, 0, SUI_SUBMENU_W * g_scale_i, SUI_SUBMENU_H * g_scale_i);
        CGSRegionRef srgn = NULL;
        if (SLSNewRegionWithRect(&subR, &srgn) == kSLSErrorSuccess && srgn) {
            if (SLSNewWindow(g_cid, 2, (float)(200 * g_scale_i),
                             (float)((SUI_STRIP_H + 2) * g_scale_i), srgn,
                             &g_submenu_wid) == kSLSErrorSuccess &&
                g_submenu_wid != 0) {
                g_submenu_surf =
                    sui_create_surface(SUI_SUBMENU_W * g_scale_i, SUI_SUBMENU_H * g_scale_i);
                g_submenu_surf_h = SUI_SUBMENU_H;
                if (g_submenu_surf && sui_sls_set_surface(g_submenu_wid, g_submenu_surf) == 0) {
                    sui_sls_set_attrs(g_submenu_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 27, 0);
                    SLSOrderWindow(g_cid, g_submenu_wid, kCGSOrderOut, 0);
                }
            }
            SLSReleaseRegion(srgn);
        }
    }

    /* Initialize CoreGraphics / CoreText / CoreUI after SkyLight & IOSurface setup */
    sui_gfx_init();

    /* Wire live CoreAudio property listeners + Harmony theme notifications */
    sui_init_audio_listeners();
    (void)notify_register_check("org.edenos.harmony.themeChanged", &g_harmony_notify_tok);
    if (notify_register_check("org.edenos.loginwindow.lockScreen", &g_lock_notify_tok) ==
        NOTIFY_STATUS_OK) {
        int chk = 0;
        (void)notify_check(g_lock_notify_tok, &chk);
    } else {
        g_lock_notify_tok = -1;
    }
    if (notify_register_check("org.edenos.skylight.serverRestarted",
                              &g_server_restart_notify_tok) == NOTIFY_STATUS_OK) {
        int chk = 0;
        (void)notify_check(g_server_restart_notify_tok, &chk);
    } else {
        g_server_restart_notify_tok = -1;
    }
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterAddObserver(dist, NULL, sui_theme_changed_cb,
                                        CFSTR("AppleInterfaceThemeChangedNotification"), NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
    }

    {
        int init_dark = 0;
        uint32_t fam = CUIHarmonyThemeFamilyModern, acc = CUIHarmonyAccentTeal, blur = 0;
        (void)sui_sync_harmony_prefs(-1, &init_dark, &fam, &acc, &blur);
        g_dark_mode = init_dark;
        g_last_sls_dark = init_dark;
        g_harmony_family = fam;
        g_harmony_accent = acc;
        g_harmony_blur = blur;
    }

    sui_refresh_system_status(0);
    pthread_mutex_lock(&g_lock);
    sui_apply_window_materials_locked();
    sui_sync_menubar_titles_locked();
    sui_render_locked();
    pthread_mutex_unlock(&g_lock);

    fprintf(stderr,
            "SYSTEMUISERVER: ready pid=%d strip=(%d,0 %dx%d) scale=%.1f dark=%d clock=\"%s\" "
            "net=%d wifi=%d vol=%.2f menus=%d\n",
            (int)getpid(), g_strip_x, SUI_STRIP_W, SUI_STRIP_H, g_scale, g_dark_mode, g_clock_str,
            g_net_up, g_wifi_up, g_audio_vol, g_mb_title_count);

    pthread_t ipc_th;
    if (svc != MACH_PORT_NULL) {
        pthread_create(&ipc_th, NULL, sui_ipc_thread, &svc);
        pthread_detach(ipc_th);
    }

    IOHIDEventSystemClientRef hid = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (hid != NULL) {
        pthread_mutex_lock(&g_lock);
        g_hid_client = hid;
        pthread_mutex_unlock(&g_lock);
        IOHIDEventSystemClientRegisterEventCallback(hid, sui_hid_cb, NULL, NULL);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, CFRunLoopGetCurrent(),
                                                  kCFRunLoopDefaultMode);
    }

    /* Minute-boundary clock update loop (no busy-polling) */
    time_t last_net_poll = time(NULL);
    time_t last_geom_poll = last_net_poll;
    while (!g_stop) {
        NSAutoreleasePool *loop_pool = [[NSAutoreleasePool alloc] init];
        time_t now = time(NULL);
        int secs_to_min = 60 - (int)(now % 60);
        if (secs_to_min <= 0 || secs_to_min > 60)
            secs_to_min = 60;
        double wait_s = (secs_to_min < 1) ? (double)secs_to_min : 0.25;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, wait_s, false);
        if (g_stop) {
            [loop_pool release];
            break;
        }
        if (g_server_restart_notify_tok >= 0) {
            int srv_chk = 0;
            if (notify_check(g_server_restart_notify_tok, &srv_chk) == NOTIFY_STATUS_OK &&
                srv_chk) {
                fprintf(stderr,
                        "SYSTEMUISERVER: SkyLightServer restarted; exiting for clean reconnect\n");
                g_stop = 1;
                [loop_pool release];
                break;
            }
        }

        int lock_notified = 0;
        if (g_lock_notify_tok >= 0) {
            int chk = 0;
            if (notify_check(g_lock_notify_tok, &chk) == NOTIFY_STATUS_OK && chk)
                lock_notified = 1;
        }
        int sls_dark = -1, sls_locked = -1;
        (void)sui_query_comp_state(&sls_dark, &sls_locked);
        if (lock_notified || sls_locked >= 0) {
            int want_locked = (lock_notified || sls_locked == 1) ? 1 : 0;
            pthread_mutex_lock(&g_lock);
            sui_set_locked_locked(want_locked);
            pthread_mutex_unlock(&g_lock);
        }

        char prev_clock[24];
        int prev_dark = g_dark_mode;
        pthread_mutex_lock(&g_lock);
        strncpy(prev_clock, g_clock_str, sizeof(prev_clock));
        pthread_mutex_unlock(&g_lock);

        sui_refresh_clock_only();
        int need_render = (strcmp(prev_clock, g_clock_str) != 0);
        int harmony_notified = 0;
        if (g_harmony_notify_tok >= 0) {
            int chk = 0;
            if (notify_check(g_harmony_notify_tok, &chk) == NOTIFY_STATUS_OK && chk)
                harmony_notified = 1;
        }
        int cur_dark = g_dark_mode;
        uint32_t cur_fam = g_harmony_family, cur_acc = g_harmony_accent, cur_blur = g_harmony_blur;
        int harmony_changed =
            sui_sync_harmony_prefs(sls_dark, &cur_dark, &cur_fam, &cur_acc, &cur_blur);
        if (harmony_notified || harmony_changed || cur_dark != prev_dark) {
            pthread_mutex_lock(&g_lock);
            g_dark_mode = cur_dark;
            g_last_sls_dark = cur_dark;
            g_harmony_family = cur_fam;
            g_harmony_accent = cur_acc;
            g_harmony_blur = cur_blur;
            g_theme_change_count++;
            sui_invalidate_sym_cache_locked();
            sui_apply_window_materials_locked();
            if (g_active_popover != SUI_POPOVER_NONE)
                sui_render_popover_locked();
            if (g_active_menu_idx >= 0)
                sui_render_menu_locked();
            if (g_active_submenu_row >= 0)
                sui_render_submenu_locked();
            pthread_mutex_unlock(&g_lock);
            fprintf(
                stderr,
                "SYSTEMUISERVER: synced live Harmony state dark=%d family=%u accent=%u blur=%u\n",
                cur_dark, cur_fam, cur_acc, cur_blur);
            need_render = 1;
        }

        {
            char cur_app[64] = "";
            char cur_menu[256] = "";
            if (sui_query_wm_active_menu(cur_app, sizeof(cur_app), cur_menu, sizeof(cur_menu)) ==
                0) {
                int mb_changed = 0;
                pthread_mutex_lock(&g_lock);
                if (strcmp(cur_app, g_mb_active_app) != 0 ||
                    strcmp(cur_menu, g_mb_active_menu) != 0) {
                    if (g_active_menu_idx >= 0)
                        sui_close_menu_locked(0);
                    sui_sync_menubar_titles_locked();
                    mb_changed = 1;
                }
                pthread_mutex_unlock(&g_lock);
                if (mb_changed)
                    need_render = 1;
            }
        }

        time_t now2 = time(NULL);
        if (now2 - last_geom_poll >= 1) {
            last_geom_poll = now2;
            int cur_w_px = 0, cur_h_px = 0;
            double cur_scale = g_scale;
            if (sui_query_display_geometry(&cur_w_px, &cur_h_px, &cur_scale) == 0) {
                pthread_mutex_lock(&g_lock);
                if (sui_sync_display_geometry_locked(cur_w_px, cur_h_px, cur_scale))
                    need_render = 1;
                pthread_mutex_unlock(&g_lock);
            }
        }
        if (now2 - last_net_poll >= 10) {
            last_net_poll = now2;
            int prev_net = g_net_up, prev_wifi = g_wifi_up;
            sui_refresh_system_status(0);
            if (prev_net != g_net_up || prev_wifi != g_wifi_up)
                need_render = 1;
        }

        if (need_render && sui_lock_input_allowed(&g_lock_state)) {
            pthread_mutex_lock(&g_lock);
            sui_render_locked();
            if (g_active_popover != SUI_POPOVER_NONE)
                sui_render_popover_locked();
            if (g_active_menu_idx >= 0)
                sui_render_menu_locked();
            if (g_active_submenu_row >= 0)
                sui_render_submenu_locked();
            pthread_mutex_unlock(&g_lock);
        }
        [loop_pool release];
    }

    if (hid != NULL) {
        pthread_mutex_lock(&g_lock);
        g_hid_client = NULL;
        pthread_mutex_unlock(&g_lock);
        IOHIDEventSystemClientUnscheduleWithRunLoop(hid, CFRunLoopGetCurrent(),
                                                    kCFRunLoopDefaultMode);
        CFRelease(hid);
    }
    pthread_mutex_lock(&g_lock);
    if (g_submenu_wid != 0) {
        SLSOrderWindow(g_cid, g_submenu_wid, kCGSOrderOut, 0);
        g_submenu_wid = 0;
    }
    if (g_submenu_surf) {
        CFRelease(g_submenu_surf);
        g_submenu_surf = NULL;
    }
    if (g_menu_wid != 0) {
        SLSOrderWindow(g_cid, g_menu_wid, kCGSOrderOut, 0);
        g_menu_wid = 0;
    }
    if (g_menu_surf) {
        CFRelease(g_menu_surf);
        g_menu_surf = NULL;
    }
    if (g_pop_wid != 0) {
        SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderOut, 0);
        g_pop_wid = 0;
    }
    g_pop_surf_attached = 0;
    if (g_pop_surf) {
        CFRelease(g_pop_surf);
        g_pop_surf = NULL;
    }
    if (g_wid != 0) {
        SLSOrderWindow(g_cid, g_wid, kCGSOrderOut, 0);
        g_wid = 0;
    }
    g_surf_attached = 0;
    if (g_surf) {
        CFRelease(g_surf);
        g_surf = NULL;
    }
    pthread_mutex_unlock(&g_lock);
    if (g_lock_notify_tok >= 0)
        (void)notify_cancel(g_lock_notify_tok);
    if (g_server_restart_notify_tok >= 0)
        (void)notify_cancel(g_server_restart_notify_tok);
    if (g_dead_port != MACH_PORT_NULL)
        mach_port_destroy(mach_task_self(), g_dead_port);
    return 0;
}
