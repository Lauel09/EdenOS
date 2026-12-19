/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/SystemUIServer/SystemUIServer.m -- EdenOS /System/Library/CoreServices/SystemUIServer
 *
 * Polished 24pt top menu bar & SystemUIServer host:
 *  - Live Light / Dark theme awareness (AppleInterfaceStyle + AppleInterfaceThemeChangedNotification)
 *  - Crisp antialiased typography with zero clipped descenders & 1px specular separator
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
#include <unistd.h>
#include <time.h>
#include <math.h>
#include <signal.h>
#include <pthread.h>
#include <ifaddrs.h>
#include <net/if.h>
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
#include "StatusBarIPC.h"

extern int SLSSetAppearanceMode(CGSConnectionID cid, int darkMode);

#define SUI_STRIP_W      540
#define SUI_STRIP_H      CA_MENUBAR_HEIGHT
#define SUI_POP_W        268
#define SUI_POP_H        196
#define SUI_MENU_W       212
#define SUI_MENU_H       220
#define SUI_SUBMENU_W    188
#define SUI_SUBMENU_H    140
#define SUI_MENU_ROW_H   24
#define SUI_MENU_PAD_Y   6
#define SUI_MAX_MENU_ROWS 8
#define SUI_MAX_SCAN     4

typedef struct sui_menu_row {
    char label[40];
    int  is_sep;
    int  has_submenu;
    int  enabled;
} sui_menu_row_t;

typedef struct sui_menubar_title {
    char title[32];
    int  x;
    int  w;
} sui_menubar_title_t;

typedef struct sui_wifi_scan_entry {
    char ssid[48];
    int  rssi;
} sui_wifi_scan_entry_t;

typedef struct sui_client_item {
    int         used;
    uint32_t    item_id;
    int32_t     pid;
    mach_port_t callback_port;
    float       length;
    uint32_t    visible;
    uint32_t    icon_surface_id;
    char        title[SUI_TITLE_MAX];
    int32_t     local_x; /* left edge inside strip */
    int32_t     local_w;
} sui_client_item_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static sui_client_item_t g_items[SUI_MAX_CLIENT_ITEMS];
static uint32_t g_next_item_id = 1;
static volatile sig_atomic_t g_stop = 0;

static mach_port_t g_carender = MACH_PORT_NULL;
static mach_port_t g_dead_port = MACH_PORT_NULL;
static CGSConnectionID g_cid = 0;
static CGSWindowID g_wid = 0;
static IOSurfaceRef g_surf = NULL;

static CGSWindowID g_pop_wid = 0;
static IOSurfaceRef g_pop_surf = NULL;
static uint32_t g_active_popover = SUI_POPOVER_NONE;
static int g_pop_x = 0, g_pop_y = SUI_STRIP_H + 4;

/* Interactive top-level menu bar dropdown & submenu state */
static CGSWindowID g_menu_wid = 0;
static IOSurfaceRef g_menu_surf = NULL;
static CGSWindowID g_submenu_wid = 0;
static IOSurfaceRef g_submenu_surf = NULL;
static sui_menubar_title_t g_mb_titles[SUI_MAX_MENUBAR_TITLES];
static int g_mb_title_count = 0;
static char g_mb_active_app[64] = "Finder";
static char g_mb_active_menu[256] = "File  Edit  View  Window  Help";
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
static uint32_t g_menu_switch_count = 0;
static uint32_t g_menu_flicker_order_outs = 0;
static uint32_t g_dismiss_count = 0;

static int g_disp_w = (int)CA_DEFAULT_DISP_WIDTH;
static int g_disp_h = (int)CA_DEFAULT_DISP_HEIGHT;
static int g_strip_x = (int)CA_DEFAULT_DISP_WIDTH - SUI_STRIP_W;

static int g_cur_x = 0, g_cur_y = 0;
static uint32_t g_prev_btn = 0;
static uint64_t g_btn_senders[4];
static uint32_t g_btn_masks[4];
static int g_btn_sender_count = 0;

/* Built-in item hit rects (local to strip) */
static int g_clock_x = 0, g_clock_w = 0;
static int g_theme_x = 0, g_theme_w = 0;
static int g_wifi_x  = 0, g_wifi_w  = 0;
static int g_vol_x   = 0, g_vol_w   = 0;
static int g_hover_item_id = 0;
static int g_hover_builtin = 0; /* 0=none, 1..4 = SUI_POPOVER_* */

/* Live system state */
static int g_dark_mode = 0;
static char g_clock_str[24] = "Sat 00:00";
static char g_date_str[48]  = "Saturday, January 1, 2026";
static char g_tz_str[32]    = "UTC";
static int g_wifi_up = 0;
static int g_net_up = 0;
static int g_wifi_rssi = 0;
static char g_wifi_ssid[48] = "";
static char g_ipv4_str[32]  = "Not Connected";
static char g_if_name[16]   = "en0";
static char g_dns_str[64]   = "None";
static sui_wifi_scan_entry_t g_wifi_scans[SUI_MAX_SCAN];
static int g_wifi_scan_count = 0;

static AudioDeviceID g_audio_dev = kAudioObjectUnknown;
static int g_audio_muted = 0;
static float g_audio_vol = 0.75f;

static uint32_t g_dead_reap_count = 0;
static uint32_t g_theme_change_count = 0;
static uint32_t g_audio_callback_count = 0;

static void on_sig(int sig) { (void)sig; g_stop = 1; }

/* Forward declarations */
static void sui_render_locked(void);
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

/* ---- Clean 5x7 glyph bitmap with descender awareness + AA rendering ---- */
static const uint8_t kFont[96][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00},{0x04,0x04,0x04,0x04,0x04,0x00,0x04},
    {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00},{0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00},
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04},{0x18,0x19,0x02,0x04,0x08,0x13,0x03},
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D},{0x04,0x04,0x00,0x00,0x00,0x00,0x00},
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02},{0x08,0x04,0x02,0x02,0x02,0x04,0x08},
    {0x00,0x04,0x15,0x0E,0x15,0x04,0x00},{0x00,0x04,0x04,0x1F,0x04,0x04,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x04,0x08},{0x00,0x00,0x00,0x1F,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C},{0x01,0x01,0x02,0x04,0x08,0x10,0x10},
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F},{0x0E,0x11,0x01,0x06,0x01,0x11,0x0E},
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00},{0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08},
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02},{0x00,0x00,0x1F,0x00,0x1F,0x00,0x00},
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08},{0x0E,0x11,0x01,0x06,0x04,0x00,0x04},
    {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E},{0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},{0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},{0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},{0x11,0x12,0x14,0x18,0x14,0x12,0x11},
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},{0x11,0x1B,0x15,0x15,0x11,0x11,0x11},
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11},{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},{0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},{0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E},
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},{0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},{0x11,0x11,0x11,0x15,0x15,0x1B,0x11},
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},{0x11,0x11,0x0A,0x04,0x04,0x04,0x04},
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},{0x0E,0x08,0x08,0x08,0x08,0x08,0x0E},
    {0x10,0x10,0x08,0x04,0x02,0x01,0x01},{0x0E,0x02,0x02,0x02,0x02,0x02,0x0E},
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x00,0x1F},
    {0x08,0x04,0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F},
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E},{0x00,0x00,0x0E,0x10,0x10,0x11,0x0E},
    {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F},{0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E},
    {0x06,0x08,0x1C,0x08,0x08,0x08,0x08},{0x00,0x00,0x0F,0x11,0x0F,0x01,0x0E},
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x11},{0x04,0x00,0x0C,0x04,0x04,0x04,0x0E},
    {0x02,0x00,0x06,0x02,0x02,0x12,0x0C},{0x10,0x10,0x12,0x14,0x18,0x14,0x12},
    {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E},{0x00,0x00,0x1A,0x15,0x15,0x15,0x15},
    {0x00,0x00,0x1E,0x11,0x11,0x11,0x11},{0x00,0x00,0x0E,0x11,0x11,0x11,0x0E},
    {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10},{0x00,0x00,0x0F,0x11,0x0F,0x01,0x01},
    {0x00,0x00,0x16,0x19,0x10,0x10,0x10},{0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E},
    {0x08,0x08,0x1C,0x08,0x08,0x09,0x06},{0x00,0x00,0x11,0x11,0x11,0x13,0x0D},
    {0x00,0x00,0x11,0x11,0x11,0x0A,0x04},{0x00,0x00,0x11,0x11,0x15,0x15,0x0A},
    {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11},{0x00,0x00,0x11,0x11,0x0F,0x01,0x0E},
    {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F},
};

static inline void sui_put_px(uint8_t *base, size_t bpr, int W, int H,
                              int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (x < 0 || y < 0 || x >= W || y >= H || a == 0) return;
    uint32_t *dst = (uint32_t *)(base + (size_t)y * bpr) + x;
    if (a == 255) {
        *dst = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    } else {
        uint32_t d = *dst;
        uint32_t da = (d >> 24) & 0xffu;
        if (da == 0) {
            *dst = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        } else {
            uint32_t inv = 255u - a;
            uint32_t or_ = ((uint32_t)r * a + ((d >> 16) & 0xffu) * inv) / 255u;
            uint32_t og  = ((uint32_t)g * a + ((d >> 8) & 0xffu) * inv) / 255u;
            uint32_t ob  = ((uint32_t)b * a + (d & 0xffu) * inv) / 255u;
            uint32_t oa  = a + (da * inv) / 255u;
            *dst = (oa << 24) | (or_ << 16) | (og << 8) | ob;
        }
    }
}

static void fill_rect(uint8_t *base, size_t bpr, int w, int h,
                      int rx, int ry, int rw, int rh,
                      uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    for (int y = ry; y < ry + rh; y++)
        for (int x = rx; x < rx + rw; x++)
            sui_put_px(base, bpr, w, h, x, y, r, g, b, a);
}

static void fill_rounded_rect(uint8_t *base, size_t bpr, int w, int h,
                              int rx, int ry, int rw, int rh, int rad,
                              uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (rw <= 0 || rh <= 0) return;
    if (rad < 0) rad = 0;
    if (rad * 2 > rw) rad = rw / 2;
    if (rad * 2 > rh) rad = rh / 2;
    for (int y = 0; y < rh; y++) {
        for (int x = 0; x < rw; x++) {
            float dx = 0.0f, dy = 0.0f;
            if (x < rad) dx = (float)(rad - x);
            else if (x >= rw - rad) dx = (float)(x - (rw - rad - 1));
            if (y < rad) dy = (float)(rad - y);
            else if (y >= rh - rad) dy = (float)(y - (rh - rad - 1));
            if (dx > 0.0f && dy > 0.0f) {
                float d = sqrtf(dx * dx + dy * dy);
                if (d > (float)rad + 0.5f) continue;
                uint8_t pa = a;
                if (d > (float)rad - 0.5f) {
                    float f = ((float)rad + 0.5f - d);
                    if (f < 0.0f) f = 0.0f;
                    if (f > 1.0f) f = 1.0f;
                    pa = (uint8_t)((float)a * f);
                }
                sui_put_px(base, bpr, w, h, rx + x, ry + y, r, g, b, pa);
            } else {
                sui_put_px(base, bpr, w, h, rx + x, ry + y, r, g, b, a);
            }
        }
    }
}

static void stroke_rounded_rect(uint8_t *base, size_t bpr, int w, int h,
                                int rx, int ry, int rw, int rh, int rad,
                                uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    for (int x = rx + rad; x < rx + rw - rad; x++) {
        sui_put_px(base, bpr, w, h, x, ry, r, g, b, a);
        sui_put_px(base, bpr, w, h, x, ry + rh - 1, r, g, b, a);
    }
    for (int y = ry + rad; y < ry + rh - rad; y++) {
        sui_put_px(base, bpr, w, h, rx, y, r, g, b, a);
        sui_put_px(base, bpr, w, h, rx + rw - 1, y, r, g, b, a);
    }
}

static int sui_has_descender(unsigned char ch)
{
    return (ch == 'g' || ch == 'j' || ch == 'p' || ch == 'q' || ch == 'y' || ch == ',');
}

/* Antialiased text renderer with clean descender offset (zero clipping in 26px bar) */
static void draw_text_aa(uint8_t *base, size_t bpr, int w, int h,
                         int x, int y, const char *s,
                         uint8_t r, uint8_t g, uint8_t b, int bold)
{
    if (!s) return;
    int cx = x;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char ch = *p;
        if (ch < 32 || ch > 122) ch = '?';
        const uint8_t *rows = kFont[ch - 32];
        int dy_off = sui_has_descender(ch) ? 2 : 0;
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
                if (rows[row] & (1u << (4 - col))) {
                    int px = cx + col;
                    int py = y + row + dy_off;
                    sui_put_px(base, bpr, w, h, px, py, r, g, b, 255);
                    if (bold)
                        sui_put_px(base, bpr, w, h, px + 1, py, r, g, b, 196);
                    /* Soft subpixel edge AA on empty neighbors */
                    if (col + 1 < 5 && !(rows[row] & (1u << (4 - (col + 1)))))
                        sui_put_px(base, bpr, w, h, px + 1, py, r, g, b, bold ? 68 : 42);
                    if (row + 1 < 7 && !(rows[row + 1] & (1u << (4 - col))))
                        sui_put_px(base, bpr, w, h, px, py + 1, r, g, b, 36);
                }
            }
        }
        cx += 6;
    }
}

static int text_width_px(const char *s)
{
    return s ? (int)strlen(s) * 6 : 0;
}

/* ---- Appearance / Theme (AppleInterfaceStyle + Distributed Notification) ---- */

static int sui_read_dark_mode_pref(void)
{
    int dark = 0;
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    CFPropertyListRef val = CFPreferencesCopyAppValue(
        CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication);
    if (!val) {
        CFPreferencesAppSynchronize(CFSTR("NSGlobalDomain"));
        val = CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), CFSTR("NSGlobalDomain"));
    }
    if (val) {
        if (CFGetTypeID(val) == CFStringGetTypeID()) {
            char buf[32] = "";
            if (CFStringGetCString((CFStringRef)val, buf, sizeof(buf), kCFStringEncodingUTF8)) {
                if (strcasecmp(buf, "Dark") == 0)
                    dark = 1;
            }
        }
        CFRelease(val);
    }
    return dark;
}

static void sui_apply_appearance_toggle(int new_dark)
{
    new_dark = new_dark ? 1 : 0;
    CFTypeRef val = new_dark ? (CFTypeRef)CFSTR("Dark") : NULL;
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), val,
                          kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                             kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);

    pthread_mutex_lock(&g_lock);
    int changed = (g_dark_mode != new_dark);
    g_dark_mode = new_dark;
    if (changed) g_theme_change_count++;
    sui_render_locked();
    if (g_active_popover != SUI_POPOVER_NONE)
        sui_render_popover_locked();
    pthread_mutex_unlock(&g_lock);

    if (g_cid != 0)
        (void)SLSSetAppearanceMode(g_cid, new_dark);

    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterPostNotification(
            dist, CFSTR("AppleInterfaceThemeChangedNotification"),
            NULL, NULL, true);
    }
    fprintf(stderr, "SYSTEMUISERVER: appearance switched to %s\n",
            new_dark ? "Dark" : "Light");
}

static void sui_theme_changed_cb(CFNotificationCenterRef center,
                                 void *observer,
                                 CFNotificationName name,
                                 const void *object,
                                 CFDictionaryRef userInfo)
{
    (void)center; (void)observer; (void)name; (void)object; (void)userInfo;
    int dark = sui_read_dark_mode_pref();
    pthread_mutex_lock(&g_lock);
    int changed = (g_dark_mode != dark);
    g_dark_mode = dark;
    g_theme_change_count++;
    sui_render_locked();
    if (g_active_popover != SUI_POPOVER_NONE)
        sui_render_popover_locked();
    pthread_mutex_unlock(&g_lock);
    if (changed && g_cid != 0)
        (void)SLSSetAppearanceMode(g_cid, dark);
    fprintf(stderr, "SYSTEMUISERVER: observed AppleInterfaceThemeChangedNotification dark=%d\n", dark);
}

/* ---- CoreAudio HAL Live Mixer & Property Listener ---- */

static void sui_read_audio_state(AudioDeviceID dev, float *out_vol, int *out_muted)
{
    float vol = 0.75f;
    int muted = 0;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {
            kAudioHardwarePropertyDefaultOutputDevice,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) != noErr)
            dev = kAudioObjectUnknown;
    }
    if (dev != kAudioObjectUnknown) {
        Float32 v = 0.75f;
        UInt32 sz = sizeof(v);
        AudioObjectPropertyAddress vaddr = {
            kAudioDevicePropertyVolumeScalar,
            kAudioObjectPropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectGetPropertyData(dev, &vaddr, 0, NULL, &sz, &v) == noErr)
            vol = v;
        UInt32 m = 0;
        sz = sizeof(m);
        AudioObjectPropertyAddress maddr = {
            kAudioDevicePropertyMute,
            kAudioObjectPropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectGetPropertyData(dev, &maddr, 0, NULL, &sz, &m) == noErr)
            muted = (m != 0) ? 1 : 0;
    }
    if (out_vol) *out_vol = vol;
    if (out_muted) *out_muted = muted;
}

static int sui_set_hal_volume(float vol)
{
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;
    AudioDeviceID dev = g_audio_dev;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {
            kAudioHardwarePropertyDefaultOutputDevice,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) != noErr)
            return -1;
        g_audio_dev = dev;
    }
    Float32 v = vol;
    AudioObjectPropertyAddress vaddr = {
        kAudioDevicePropertyVolumeScalar,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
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

static int sui_set_hal_mute(int muted)
{
    AudioDeviceID dev = g_audio_dev;
    if (dev == kAudioObjectUnknown) {
        UInt32 sz = sizeof(dev);
        AudioObjectPropertyAddress addr = {
            kAudioHardwarePropertyDefaultOutputDevice,
            kAudioObjectPropertyScopeGlobal,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) != noErr)
            return -1;
        g_audio_dev = dev;
    }
    UInt32 m = muted ? 1u : 0u;
    AudioObjectPropertyAddress maddr = {
        kAudioDevicePropertyMute,
        kAudioObjectPropertyScopeOutput,
        kAudioObjectPropertyElementMain
    };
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

static OSStatus sui_audio_prop_listener(AudioObjectID inObjectID,
                                        UInt32 inNumberAddresses,
                                        const AudioObjectPropertyAddress inAddresses[],
                                        void *inClientData)
{
    (void)inNumberAddresses; (void)inAddresses; (void)inClientData;
    float vol = 0.75f;
    int muted = 0;
    sui_read_audio_state(inObjectID, &vol, &muted);
    pthread_mutex_lock(&g_lock);
    g_audio_vol = vol;
    g_audio_muted = muted;
    g_audio_callback_count++;
    sui_render_locked();
    if (g_active_popover == SUI_POPOVER_SOUND)
        sui_render_popover_locked();
    pthread_mutex_unlock(&g_lock);
    return noErr;
}

static void sui_init_audio_listeners(void)
{
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    AudioObjectPropertyAddress addr = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) == noErr &&
        dev != kAudioObjectUnknown) {
        g_audio_dev = dev;
        AudioObjectPropertyAddress vaddr = {
            kAudioDevicePropertyVolumeScalar,
            kAudioObjectPropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        AudioObjectPropertyAddress maddr = {
            kAudioDevicePropertyMute,
            kAudioObjectPropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        (void)AudioObjectAddPropertyListener(dev, &vaddr, sui_audio_prop_listener, NULL);
        (void)AudioObjectAddPropertyListener(dev, &maddr, sui_audio_prop_listener, NULL);
    }
}

/* ---- System Status Readers (Clock, CoreWLAN/SystemConfiguration/DNS, CoreAudio, Theme) ---- */

static void sui_read_dns_servers(char *out, size_t out_sz)
{
    out[0] = '\0';
    SCDynamicStoreRef store = SCDynamicStoreCreate(NULL, CFSTR("SystemUIServer"), NULL, NULL);
    if (store != NULL) {
        CFStringRef keys[2] = {
            CFSTR("State:/Network/Global/DNS"),
            CFSTR("Setup:/Network/Global/DNS")
        };
        for (int k = 0; k < 2 && out[0] == '\0'; k++) {
            CFPropertyListRef pl = SCDynamicStoreCopyValue(store, keys[k]);
            if (pl != NULL) {
                if (CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
                    CFArrayRef addrs = (CFArrayRef)CFDictionaryGetValue(
                        (CFDictionaryRef)pl, CFSTR("ServerAddresses"));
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
                    if (strlen(out) > 42) break;
                }
            }
            fclose(f);
        }
    }
    if (out[0] == '\0')
        snprintf(out, out_sz, "None");
}

static void sui_refresh_clock_only(void)
{
    time_t now = time(NULL);
    struct tm tm_now;
    char cbuf[24], dbuf[48], tzbuf[32];
    if (localtime_r(&now, &tm_now) != NULL) {
        strftime(cbuf, sizeof(cbuf), "%a %H:%M", &tm_now);
        strftime(dbuf, sizeof(dbuf), "%A, %B %d, %Y", &tm_now);
        const char *tzn = (tm_now.tm_zone && tm_now.tm_zone[0]) ? tm_now.tm_zone : "UTC";
        snprintf(tzbuf, sizeof(tzbuf), "%s", tzn);
    } else {
        snprintf(cbuf, sizeof(cbuf), "Sat 00:00");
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

static void sui_refresh_system_status(int include_wifi_scan)
{
    sui_refresh_clock_only();

    /* 1. Theme */
    int dark = sui_read_dark_mode_pref();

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
                    if (scan_cnt >= SUI_MAX_SCAN) break;
                    NSString *s = [n ssid];
                    if (s != nil && [s length] > 0) {
                        strncpy(scans[scan_cnt].ssid, [s UTF8String], sizeof(scans[scan_cnt].ssid) - 1);
                        scans[scan_cnt].ssid[sizeof(scans[scan_cnt].ssid) - 1] = '\0';
                        scans[scan_cnt].rssi = (int)[n rssiValue];
                        scan_cnt++;
                    }
                }
            }
        }
    }
    [pool release];

    SCNetworkReachabilityRef reach = SCNetworkReachabilityCreateWithName(NULL, "localhost");
    if (reach != NULL) {
        SCNetworkReachabilityFlags flags = 0;
        if (SCNetworkReachabilityGetFlags(reach, &flags) && (flags & kSCNetworkReachabilityFlagsReachable))
            net = 1;
        CFRelease(reach);
    }

    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) == 0 && ifap != NULL) {
        int found_en_ip = 0;
        for (struct ifaddrs *ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
            if (!ifa->ifa_name) continue;
            int is_en = (strncmp(ifa->ifa_name, "en", 2) == 0);
            if (is_en && (ifa->ifa_flags & IFF_UP) && (ifa->ifa_flags & IFF_RUNNING)) {
                net = 1;
                if (!found_en_ip)
                    strncpy(ifname, ifa->ifa_name, sizeof(ifname) - 1);
            }
            if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET) {
                struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
                char abuf[INET_ADDRSTRLEN] = "";
                if (inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf)) != NULL) {
                    if (is_en && strcmp(abuf, "0.0.0.0") != 0) {
                        strncpy(ipv4, abuf, sizeof(ipv4) - 1);
                        strncpy(ifname, ifa->ifa_name, sizeof(ifname) - 1);
                        found_en_ip = 1;
                        net = 1;
                    } else if (!found_en_ip && strcmp(ipv4, "Not Connected") == 0 &&
                               strcmp(abuf, "0.0.0.0") != 0) {
                        strncpy(ipv4, abuf, sizeof(ipv4) - 1);
                    }
                }
            }
        }
        freeifaddrs(ifap);
    }
    sui_read_dns_servers(dns, sizeof(dns));

    /* 3. Audio Volume (CoreAudio HAL) */
    float vol = 0.75f;
    int muted = 0;
    sui_read_audio_state(g_audio_dev, &vol, &muted);

    pthread_mutex_lock(&g_lock);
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
        for (int i = 0; i < scan_cnt; i++) g_wifi_scans[i] = scans[i];
    }
    g_audio_muted = muted;
    g_audio_vol = vol;
    pthread_mutex_unlock(&g_lock);
}

/* ---- SkyLightServer IPC helpers ---- */

static IOSurfaceRef sui_create_surface(int w, int h)
{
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
    CFRelease(nW); CFRelease(nH); CFRelease(nBPE); CFRelease(nBPR); CFRelease(nPF);
    CFRelease(props);
    return s;
}

static int sui_sls_set_surface(uint32_t wid, IOSurfaceRef surf)
{
    mach_port_t sport = IOSurfaceCreateMachPort(surf);
    if (sport == MACH_PORT_NULL) return -1;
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
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 1000, MACH_PORT_NULL) == KERN_SUCCESS)
            rc = rbuf.rep.status;
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), sport);
    return rc;
}

static void sui_sls_set_attrs(uint32_t wid, uint32_t mask, int32_t level, uint32_t opaque)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) return;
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
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                       0, sizeof(rbuf), reply, 1000, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

static void sui_sls_flush(uint32_t wid, int w, int h)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) return;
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
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                       0, sizeof(rbuf), reply, 1000, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

/* ---- Icon Drawing Helpers ---- */

static void sui_draw_wifi_arcs(uint8_t *base, size_t bpr, int W, int H,
                               int cx, int cy, uint8_t r, uint8_t g, uint8_t b)
{
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx * dx + dy * dy <= 2)
                sui_put_px(base, bpr, W, H, cx + dx, cy + dy, r, g, b, 255);
    static const float kRadii[3] = { 4.3f, 7.3f, 10.3f };
    for (int dy = -12; dy <= -2; dy++) {
        for (int dx = -10; dx <= 10; dx++) {
            if ((dx < 0 ? -dx : dx) * 10 > (-dy) * 11)
                continue;
            float dist = sqrtf((float)(dx * dx + dy * dy));
            for (int k = 0; k < 3; k++) {
                float diff = fabsf(dist - kRadii[k]);
                if (diff < 0.95f) {
                    uint8_t a = (diff < 0.45f) ? 255 : (uint8_t)((0.95f - diff) * 510.0f);
                    sui_put_px(base, bpr, W, H, cx + dx, cy + dy, r, g, b, a);
                }
            }
        }
    }
}

static void sui_draw_volume_icon(uint8_t *base, size_t bpr, int W, int H,
                                 int x0, int cy, int muted, float vol,
                                 uint8_t r, uint8_t g, uint8_t b)
{
    fill_rect(base, bpr, W, H, x0 + 1, cy - 2, 3, 5, r, g, b, 255);
    for (int i = 0; i < 4; i++)
        fill_rect(base, bpr, W, H, x0 + 4 + i, cy - 2 - i, 1, 5 + 2 * i, r, g, b, 255);

    if (muted) {
        for (int i = 0; i < 11; i++) {
            sui_put_px(base, bpr, W, H, x0 + 2 + i, cy - 5 + i, 224, 62, 66, 255);
            sui_put_px(base, bpr, W, H, x0 + 3 + i, cy - 5 + i, 224, 62, 66, 200);
        }
    } else if (vol > 0.02f) {
        int wcx = x0 + 7;
        int waves = (vol > 0.66f) ? 3 : (vol > 0.33f ? 2 : 1);
        static const float kWR[3] = { 3.0f, 5.5f, 8.0f };
        for (int dy = -7; dy <= 7; dy++) {
            for (int dx = 2; dx <= 9; dx++) {
                if ((dy < 0 ? -dy : dy) * 10 > dx * 11) continue;
                float dist = sqrtf((float)(dx * dx + dy * dy));
                for (int k = 0; k < waves; k++) {
                    float diff = fabsf(dist - kWR[k]);
                    if (diff < 0.85f) {
                        uint8_t a = (diff < 0.4f) ? 255 : (uint8_t)((0.85f - diff) * 560.0f);
                        sui_put_px(base, bpr, W, H, wcx + dx, cy + dy, r, g, b, a);
                    }
                }
            }
        }
    }
}

/* Half-filled contrast circle icon for Light / Dark appearance toggle */
static void sui_draw_appearance_icon(uint8_t *base, size_t bpr, int W, int H,
                                     int cx, int cy, int dark,
                                     uint8_t r, uint8_t g, uint8_t b)
{
    const float rad = 5.5f;
    for (int dy = -7; dy <= 7; dy++) {
        for (int dx = -7; dx <= 7; dx++) {
            float d = sqrtf((float)(dx * dx + dy * dy));
            float ring = fabsf(d - rad);
            if (ring < 0.95f) {
                uint8_t a = (ring < 0.45f) ? 255 : (uint8_t)((0.95f - ring) * 510.0f);
                sui_put_px(base, bpr, W, H, cx + dx, cy + dy, r, g, b, a);
            } else if (d < rad) {
                int fill_side = dark ? (dx >= 0) : (dx <= 0);
                if (fill_side)
                    sui_put_px(base, bpr, W, H, cx + dx, cy + dy, r, g, b, 230);
            }
        }
    }
}

/* Blit an optional client-provided IOSurfaceID icon scaled to 16x16 */
static void sui_blit_surface_icon(uint8_t *base, size_t bpr, int W, int H,
                                  int dx0, int dy0, uint32_t sid)
{
    if (sid == 0) return;
    IOSurfaceRef icon = IOSurfaceLookup(sid);
    if (!icon) return;
    if (IOSurfaceLock(icon, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
        size_t iw = IOSurfaceGetWidth(icon);
        size_t ih = IOSurfaceGetHeight(icon);
        size_t ibpr = IOSurfaceGetBytesPerRow(icon);
        const uint8_t *ibase = (const uint8_t *)IOSurfaceGetBaseAddress(icon);
        if (ibase && iw > 0 && ih > 0) {
            const int tw = 16, th = 16;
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
                        sui_put_px(base, bpr, W, H, dx0 + x, dy0 + y, r, g, b, a);
                }
            }
        }
        IOSurfaceUnlock(icon, kIOSurfaceLockReadOnly, NULL);
    }
    CFRelease(icon);
}

/* ---- Rendering: Menu Bar Strip & Popovers ---- */

static int sui_collect_sorted_visible_items_locked(int out_indices[SUI_MAX_CLIENT_ITEMS])
{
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

static void sui_write_ready_locked(void)
{
    FILE *f = fopen("/tmp/systemuiserver.ready", "w");
    if (!f) return;
    uint32_t open_surf = ((g_active_menu_idx >= 0) ? 1u : 0u) +
                         ((g_active_popover != SUI_POPOVER_NONE) ? 1u : 0u);
    fprintf(f, "ready=1 pid=%d x=%d y=0 w=%d h=%d dark=%d popover=%u menu=%d submenu=%d open_surfaces=%u clock=\"%s\" net=%d wifi=%d vol=%.2f muted=%d\n",
            (int)getpid(), g_strip_x, SUI_STRIP_W, SUI_STRIP_H,
            g_dark_mode, g_active_popover, g_active_menu_idx, g_active_submenu_row,
            open_surf, g_clock_str,
            g_net_up, g_wifi_up, g_audio_vol, g_audio_muted);
    for (int i = 0; i < g_mb_title_count; i++) {
        fprintf(f, "menubar[%d]=%s cx=%d cy=%d x=%d w=%d\n",
                i, g_mb_titles[i].title,
                g_mb_titles[i].x + g_mb_titles[i].w / 2, SUI_STRIP_H / 2,
                g_mb_titles[i].x, g_mb_titles[i].w);
    }
    fprintf(f, "builtin sound_cx=%d net_cx=%d theme_cx=%d clock_cx=%d cy=%d\n",
            g_strip_x + g_vol_x + g_vol_w / 2,
            g_strip_x + g_wifi_x + g_wifi_w / 2,
            g_strip_x + g_theme_x + g_theme_w / 2,
            g_strip_x + g_clock_x + g_clock_w / 2,
            SUI_STRIP_H / 2);
    int order[SUI_MAX_CLIENT_ITEMS];
    int n = sui_collect_sorted_visible_items_locked(order);
    for (int k = 0; k < n; k++) {
        sui_client_item_t *it = &g_items[order[k]];
        if (it->local_w <= 0) continue;
        fprintf(f, "item[%u]=%s cx=%d cy=%d x=%d w=%d sid=%u\n",
                it->item_id, it->title,
                g_strip_x + it->local_x + it->local_w / 2,
                SUI_STRIP_H / 2, g_strip_x + it->local_x, it->local_w,
                it->icon_surface_id);
    }
    fclose(f);
}

static void sui_render_locked(void)
{
    if (!g_surf) return;
    if (IOSurfaceLock(g_surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_surf);
    int W = SUI_STRIP_W, H = SUI_STRIP_H;

    /* Transparent background so SkyLightServer's frosted translucent menu bar
     * shows seamlessly beneath all status icons and clock. */
    memset(base, 0, bpr * (size_t)H);

    /* Theme-adaptive ink and highlight colors */
    uint8_t fg_r = g_dark_mode ? 242 : 20;
    uint8_t fg_g = g_dark_mode ? 245 : 24;
    uint8_t fg_b = g_dark_mode ? 250 : 34;
    uint8_t dim_r = g_dark_mode ? 136 : 128;
    uint8_t dim_g = g_dark_mode ? 142 : 138;
    uint8_t dim_b = g_dark_mode ? 156 : 156;
    uint8_t hl_r = g_dark_mode ? 255 : 0;
    uint8_t hl_g = g_dark_mode ? 255 : 0;
    uint8_t hl_b = g_dark_mode ? 255 : 0;
    uint8_t hl_a = g_dark_mode ? 38  : 26;
    uint8_t act_a = g_dark_mode ? 58 : 42;

    /* 1px specular bottom separator along the strip edge */
    if (g_dark_mode)
        fill_rect(base, bpr, W, H, 0, H - 1, W, 1, 255, 255, 255, 34);
    else
        fill_rect(base, bpr, W, H, 0, H - 1, W, 1, 0, 0, 0, 28);

    /* Vertically centered 9px text box (7px ascent + 2px descender -> 0 clipping) */
    int text_y = (H - 9) / 2;
    int rx = W - 10;

    /* 1. Clock (DDD HH:MM, rightmost) */
    int cw = text_width_px(g_clock_str) + 12;
    rx -= cw;
    g_clock_x = rx; g_clock_w = cw;
    if (g_active_popover == SUI_POPOVER_CLOCK || g_hover_builtin == SUI_POPOVER_CLOCK) {
        fill_rounded_rect(base, bpr, W, H, rx, 3, cw, H - 6, 4,
                          hl_r, hl_g, hl_b,
                          g_active_popover == SUI_POPOVER_CLOCK ? act_a : hl_a);
    }
    draw_text_aa(base, bpr, W, H, rx + 6, text_y, g_clock_str, fg_r, fg_g, fg_b, 1);
    rx -= 6;

    /* 2. Appearance Quick-Toggle (Light <-> Dark) */
    int aw = 24;
    rx -= aw;
    g_theme_x = rx; g_theme_w = aw;
    if (g_active_popover == SUI_POPOVER_APPEARANCE || g_hover_builtin == SUI_POPOVER_APPEARANCE) {
        fill_rounded_rect(base, bpr, W, H, rx, 3, aw, H - 6, 4,
                          hl_r, hl_g, hl_b,
                          g_active_popover == SUI_POPOVER_APPEARANCE ? act_a : hl_a);
    }
    sui_draw_appearance_icon(base, bpr, W, H, rx + aw / 2, H / 2, g_dark_mode, fg_r, fg_g, fg_b);
    rx -= 4;

    /* 3. Network / Wi-Fi Indicator */
    int nw = 24;
    rx -= nw;
    g_wifi_x = rx; g_wifi_w = nw;
    if (g_active_popover == SUI_POPOVER_NETWORK || g_hover_builtin == SUI_POPOVER_NETWORK) {
        fill_rounded_rect(base, bpr, W, H, rx, 3, nw, H - 6, 4,
                          hl_r, hl_g, hl_b,
                          g_active_popover == SUI_POPOVER_NETWORK ? act_a : hl_a);
    }
    uint8_t nr = (g_wifi_up || g_net_up) ? fg_r : dim_r;
    uint8_t ng = (g_wifi_up || g_net_up) ? fg_g : dim_g;
    uint8_t nb = (g_wifi_up || g_net_up) ? fg_b : dim_b;
    sui_draw_wifi_arcs(base, bpr, W, H, rx + nw / 2, H - 7, nr, ng, nb);
    rx -= 4;

    /* 4. Sound / Volume Indicator */
    int vw = 24;
    rx -= vw;
    g_vol_x = rx; g_vol_w = vw;
    if (g_active_popover == SUI_POPOVER_SOUND || g_hover_builtin == SUI_POPOVER_SOUND) {
        fill_rounded_rect(base, bpr, W, H, rx, 3, vw, H - 6, 4,
                          hl_r, hl_g, hl_b,
                          g_active_popover == SUI_POPOVER_SOUND ? act_a : hl_a);
    }
    uint8_t ar = g_audio_muted ? (g_dark_mode ? 240 : 186) : fg_r;
    uint8_t ag = g_audio_muted ? (g_dark_mode ? 96  : 54)  : fg_g;
    uint8_t ab = g_audio_muted ? (g_dark_mode ? 98  : 58)  : fg_b;
    sui_draw_volume_icon(base, bpr, W, H, rx + 3, H / 2, g_audio_muted, g_audio_vol, ar, ag, ab);
    rx -= 8;

    /* Clear all client hit-test rects before packing so hidden/overflowed items never
     * retain stale hit-test bounds. */
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        g_items[i].local_x = 0;
        g_items[i].local_w = 0;
    }

    int order[SUI_MAX_CLIENT_ITEMS];
    int visible_count = sui_collect_sorted_visible_items_locked(order);

    /* Subtle translucent divider before third-party NSStatusItems */
    if (visible_count > 0) {
        rx -= 1;
        fill_rect(base, bpr, W, H, rx, 6, 1, H - 12,
                  g_dark_mode ? 255 : 40, g_dark_mode ? 255 : 52, g_dark_mode ? 255 : 74, 72);
        rx -= 8;
    }

    /* 5. Third-party NSStatusItem tiles (deterministic ascending item_id, right-to-left, strictly non-overlapping) */
    for (int k = 0; k < visible_count; k++) {
        sui_client_item_t *it = &g_items[order[k]];
        int has_icon = (it->icon_surface_id != 0);
        const char *lbl = it->title[0] ? it->title : (has_icon ? "" : "*");
        int tw = text_width_px(lbl);
        int iw = (has_icon ? 20 : 0) + tw + 14;
        if (it->length > 0.0f && (int)it->length > iw)
            iw = (int)it->length;
        if (iw < 26) iw = 26;
        if (rx - iw < 4) break;
        rx -= iw;
        it->local_x = rx;
        it->local_w = iw;
        int hovered = ((int)it->item_id == g_hover_item_id);
        fill_rounded_rect(base, bpr, W, H, rx, 3, iw, H - 6, 4,
                          hovered ? 48 : hl_r, hovered ? 132 : hl_g, hovered ? 242 : hl_b,
                          hovered ? 76 : (g_dark_mode ? 24 : 18));
        int content_x = rx + (iw - ((has_icon ? 20 : 0) + tw)) / 2;
        if (has_icon) {
            sui_blit_surface_icon(base, bpr, W, H, content_x, (H - 16) / 2, it->icon_surface_id);
            content_x += 20;
        }
        if (lbl[0])
            draw_text_aa(base, bpr, W, H, content_x, text_y, lbl, fg_r, fg_g, fg_b, 0);
        rx -= 6;
    }

    IOSurfaceUnlock(g_surf, 0, NULL);
    sui_sls_flush(g_wid, W, H);
    sui_write_ready_locked();
}

static void sui_render_popover_locked(void)
{
    if (!g_pop_surf || g_pop_wid == 0 || g_active_popover == SUI_POPOVER_NONE) return;
    if (IOSurfaceLock(g_pop_surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_pop_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_pop_surf);
    int W = SUI_POP_W, H = SUI_POP_H;
    memset(base, 0, bpr * (size_t)H);

    /* Frosted popover panel colors */
    uint8_t bg_r = g_dark_mode ? 36  : 246;
    uint8_t bg_g = g_dark_mode ? 39  : 248;
    uint8_t bg_b = g_dark_mode ? 46  : 252;
    uint8_t bd_r = g_dark_mode ? 78  : 192;
    uint8_t bd_g = g_dark_mode ? 84  : 200;
    uint8_t bd_b = g_dark_mode ? 98  : 214;
    uint8_t fg_r = g_dark_mode ? 242 : 20;
    uint8_t fg_g = g_dark_mode ? 245 : 24;
    uint8_t fg_b = g_dark_mode ? 250 : 34;
    uint8_t sub_r = g_dark_mode ? 168 : 96;
    uint8_t sub_g = g_dark_mode ? 174 : 104;
    uint8_t sub_b = g_dark_mode ? 188 : 120;
    uint8_t card_r = g_dark_mode ? 52  : 232;
    uint8_t card_g = g_dark_mode ? 56  : 236;
    uint8_t card_b = g_dark_mode ? 66  : 244;

    fill_rounded_rect(base, bpr, W, H, 0, 0, W, H, 10, bg_r, bg_g, bg_b, 246);
    stroke_rounded_rect(base, bpr, W, H, 0, 0, W, H, 10, bd_r, bd_g, bd_b, 220);
    /* Header divider */
    fill_rect(base, bpr, W, H, 14, 34, W - 28, 1, bd_r, bd_g, bd_b, 140);

    if (g_active_popover == SUI_POPOVER_SOUND) {
        draw_text_aa(base, bpr, W, H, 16, 13, "Sound", fg_r, fg_g, fg_b, 1);
        char pct[24];
        snprintf(pct, sizeof(pct), "%d%%", g_audio_muted ? 0 : (int)llroundf(g_audio_vol * 100.0f));
        draw_text_aa(base, bpr, W, H, W - 16 - text_width_px(pct), 13, pct, sub_r, sub_g, sub_b, 0);

        draw_text_aa(base, bpr, W, H, 16, 48, "Output Volume", sub_r, sub_g, sub_b, 0);
        /* Interactive slider track: x=18..250, y=68..80 */
        int sx = 18, sw = W - 36, sy = 70, sh = 8;
        fill_rounded_rect(base, bpr, W, H, sx, sy, sw, sh, 4, card_r, card_g, card_b, 255);
        float eff = g_audio_muted ? 0.0f : g_audio_vol;
        if (eff < 0.0f) eff = 0.0f;
        if (eff > 1.0f) eff = 1.0f;
        int fw = (int)llroundf((float)sw * eff);
        if (fw > 4)
            fill_rounded_rect(base, bpr, W, H, sx, sy, fw, sh, 4, 42, 132, 244, 255);
        int kx = sx + fw;
        if (kx < sx + 7) kx = sx + 7;
        if (kx > sx + sw - 7) kx = sx + sw - 7;
        fill_rounded_rect(base, bpr, W, H, kx - 7, sy - 4, 14, 16, 7, 252, 252, 254, 255);

        /* Interactive Mute button: x=18..250, y=104..134 */
        fill_rounded_rect(base, bpr, W, H, 18, 104, W - 36, 30, 6,
                          g_audio_muted ? 210 : card_r,
                          g_audio_muted ? 64  : card_g,
                          g_audio_muted ? 68  : card_b, 255);
        const char *mlbl = g_audio_muted ? "Muted (Click to Unmute)" : "Mute Output";
        draw_text_aa(base, bpr, W, H, (W - text_width_px(mlbl)) / 2, 114, mlbl,
                     g_audio_muted ? 255 : fg_r,
                     g_audio_muted ? 255 : fg_g,
                     g_audio_muted ? 255 : fg_b, 1);

        draw_text_aa(base, bpr, W, H, 16, 154, "Device: CoreAudio HAL", sub_r, sub_g, sub_b, 0);
        draw_text_aa(base, bpr, W, H, 16, 170, "Esc or click outside to close", sub_r, sub_g, sub_b, 0);
    } else if (g_active_popover == SUI_POPOVER_NETWORK) {
        draw_text_aa(base, bpr, W, H, 16, 13, "Network", fg_r, fg_g, fg_b, 1);
        const char *st = (g_wifi_up || g_net_up) ? "Connected" : "Offline";
        draw_text_aa(base, bpr, W, H, W - 16 - text_width_px(st), 13, st,
                     (g_wifi_up || g_net_up) ? 46 : sub_r,
                     (g_wifi_up || g_net_up) ? 182 : sub_g,
                     (g_wifi_up || g_net_up) ? 104 : sub_b, 1);

        char line[64];
        if (g_wifi_up && g_wifi_ssid[0]) {
            snprintf(line, sizeof(line), "Wi-Fi: %.24s (%ddBm)", g_wifi_ssid, g_wifi_rssi);
        } else if (g_net_up) {
            snprintf(line, sizeof(line), "Ethernet (%s): Active", g_if_name);
        } else {
            snprintf(line, sizeof(line), "No Wi-Fi / Ethernet active");
        }
        draw_text_aa(base, bpr, W, H, 16, 46, line, fg_r, fg_g, fg_b, 1);

        snprintf(line, sizeof(line), "IPv4: %.28s", g_ipv4_str);
        draw_text_aa(base, bpr, W, H, 16, 68, line, sub_r, sub_g, sub_b, 0);

        snprintf(line, sizeof(line), "DNS: %.30s", g_dns_str);
        draw_text_aa(base, bpr, W, H, 16, 86, line, sub_r, sub_g, sub_b, 0);

        fill_rect(base, bpr, W, H, 14, 108, W - 28, 1, bd_r, bd_g, bd_b, 110);
        if (g_wifi_scan_count > 0) {
            draw_text_aa(base, bpr, W, H, 16, 118, "Nearby Wi-Fi:", sub_r, sub_g, sub_b, 0);
            for (int i = 0; i < g_wifi_scan_count && i < 3; i++) {
                snprintf(line, sizeof(line), "%.22s (%ddBm)", g_wifi_scans[i].ssid, g_wifi_scans[i].rssi);
                draw_text_aa(base, bpr, W, H, 18, 134 + i * 16, line, fg_r, fg_g, fg_b, 0);
            }
        } else {
            draw_text_aa(base, bpr, W, H, 16, 122, "Wi-Fi: No adapter attached", sub_r, sub_g, sub_b, 0);
            draw_text_aa(base, bpr, W, H, 16, 140, "Using wired Ethernet status", sub_r, sub_g, sub_b, 0);
        }
    } else if (g_active_popover == SUI_POPOVER_APPEARANCE) {
        draw_text_aa(base, bpr, W, H, 16, 13, "Appearance", fg_r, fg_g, fg_b, 1);
        const char *mode = g_dark_mode ? "Dark" : "Light";
        draw_text_aa(base, bpr, W, H, W - 16 - text_width_px(mode), 13, mode, sub_r, sub_g, sub_b, 0);

        /* Light card: x=18..126, y=54..120 */
        fill_rounded_rect(base, bpr, W, H, 18, 54, 108, 66, 8,
                          !g_dark_mode ? 42 : card_r,
                          !g_dark_mode ? 132 : card_g,
                          !g_dark_mode ? 244 : card_b, 255);
        draw_text_aa(base, bpr, W, H, 56, 82, "Light",
                     !g_dark_mode ? 255 : fg_r, !g_dark_mode ? 255 : fg_g, !g_dark_mode ? 255 : fg_b, 1);

        /* Dark card: x=142..250, y=54..120 */
        fill_rounded_rect(base, bpr, W, H, 142, 54, 108, 66, 8,
                          g_dark_mode ? 42 : card_r,
                          g_dark_mode ? 132 : card_g,
                          g_dark_mode ? 244 : card_b, 255);
        draw_text_aa(base, bpr, W, H, 182, 82, "Dark",
                     g_dark_mode ? 255 : fg_r, g_dark_mode ? 255 : fg_g, g_dark_mode ? 255 : fg_b, 1);

        draw_text_aa(base, bpr, W, H, 16, 142, "Updates NSGlobalDomain &", sub_r, sub_g, sub_b, 0);
        draw_text_aa(base, bpr, W, H, 16, 158, "AppleInterfaceStyle live", sub_r, sub_g, sub_b, 0);
    } else if (g_active_popover == SUI_POPOVER_CLOCK) {
        draw_text_aa(base, bpr, W, H, 16, 13, "Date & Time", fg_r, fg_g, fg_b, 1);
        draw_text_aa(base, bpr, W, H, 16, 52, g_clock_str, fg_r, fg_g, fg_b, 1);
        draw_text_aa(base, bpr, W, H, 16, 78, g_date_str, fg_r, fg_g, fg_b, 0);
        char tzline[48];
        snprintf(tzline, sizeof(tzline), "Timezone: %.28s", g_tz_str);
        draw_text_aa(base, bpr, W, H, 16, 102, tzline, sub_r, sub_g, sub_b, 0);
        draw_text_aa(base, bpr, W, H, 16, 162, "Esc or click outside to close", sub_r, sub_g, sub_b, 0);
    }

    IOSurfaceUnlock(g_pop_surf, 0, NULL);
    sui_sls_flush(g_pop_wid, W, H);
}

/* ---- Top-Level Menu Bar Model, Dropdown & Submenu State Machine ---- */

static int sui_query_wm_active_menu(char *out_app, size_t app_sz,
                                    char *out_menu, size_t menu_sz)
{
    if (g_carender == MACH_PORT_NULL) return -1;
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
            const char *a = u.rep.active_app[0] ? u.rep.active_app : "Finder";
            strncpy(out_app, a, app_sz - 1);
            out_app[app_sz - 1] = '\0';
        }
        if (out_menu && menu_sz > 0) {
            const char *m = u.rep.active_menu[0] ? u.rep.active_menu : "File  Edit  View  Window  Help";
            strncpy(out_menu, m, menu_sz - 1);
            out_menu[menu_sz - 1] = '\0';
        }
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static void sui_sync_menubar_titles_locked(void)
{
    char app_buf[64] = "Finder";
    char menu_buf[256] = "File  Edit  View  Window  Help";
    if (sui_query_wm_active_menu(app_buf, sizeof(app_buf), menu_buf, sizeof(menu_buf)) == 0) {
        strncpy(g_mb_active_app, app_buf, sizeof(g_mb_active_app) - 1);
        g_mb_active_app[sizeof(g_mb_active_app) - 1] = '\0';
        strncpy(g_mb_active_menu, menu_buf, sizeof(g_mb_active_menu) - 1);
        g_mb_active_menu[sizeof(g_mb_active_menu) - 1] = '\0';
    }

    g_mb_title_count = 0;
    /* Index 0: Eden / Apple menu mark (matches CARenderServerCore.c x=2..26) */
    snprintf(g_mb_titles[g_mb_title_count].title, sizeof(g_mb_titles[0].title), "Apple");
    g_mb_titles[g_mb_title_count].x = 2;
    g_mb_titles[g_mb_title_count].w = 24;
    g_mb_title_count++;

    /* Index 1: Active application menu (matches CARenderServerCore.c cur_x=28) */
    int cur_x = 28;
    const char *app = g_mb_active_app[0] ? g_mb_active_app : "Finder";
    int app_w = text_width_px(app);
    snprintf(g_mb_titles[g_mb_title_count].title, sizeof(g_mb_titles[0].title), "%.31s", app);
    g_mb_titles[g_mb_title_count].x = cur_x - 2;
    g_mb_titles[g_mb_title_count].w = app_w + 8;
    g_mb_title_count++;
    cur_x += app_w + 14;

    /* Index 2..N: Parse active_menu tokens separated by 2+ spaces (or single space if needed) */
    const char *p = g_mb_active_menu[0] ? g_mb_active_menu : "File  Edit  View  Window  Help";
    while (*p && g_mb_title_count < SUI_MAX_MENUBAR_TITLES) {
        while (*p == ' ') { cur_x += 6; p++; }
        if (!*p) break;
        const char *start = p;
        while (*p) {
            if (p[0] == ' ' && p[1] == ' ') break;
            p++;
        }
        size_t len = (size_t)(p - start);
        while (len > 0 && start[len - 1] == ' ') len--;
        if (len > 0) {
            if (len >= sizeof(g_mb_titles[0].title))
                len = sizeof(g_mb_titles[0].title) - 1;
            memcpy(g_mb_titles[g_mb_title_count].title, start, len);
            g_mb_titles[g_mb_title_count].title[len] = '\0';
            int tw = (int)len * 6;
            g_mb_titles[g_mb_title_count].x = cur_x - 3;
            g_mb_titles[g_mb_title_count].w = tw + 6;
            g_mb_title_count++;
            cur_x += (int)(p - start) * 6;
        }
    }
}

static int sui_hit_menubar_title_locked(int sx, int sy)
{
    if (sy < 0 || sy >= SUI_STRIP_H || sx < 0 || sx >= g_strip_x)
        return -1;
    for (int i = 0; i < g_mb_title_count; i++) {
        if (sx >= g_mb_titles[i].x && sx < g_mb_titles[i].x + g_mb_titles[i].w)
            return i;
    }
    return -1;
}

static void sui_populate_menu_rows_locked(int idx)
{
    g_menu_row_count = 0;
    memset(g_menu_rows, 0, sizeof(g_menu_rows));
    const char *title = (idx >= 0 && idx < g_mb_title_count) ? g_mb_titles[idx].title : "Menu";

    if (idx == 0) {
        static const sui_menu_row_t kApple[] = {
            {"About EdenOS", 0, 0, 1},
            {"", 1, 0, 0},
            {"System Settings...", 0, 0, 1},
            {"Recent Items", 0, 1, 1},
            {"", 1, 0, 0},
            {"Sleep", 0, 0, 1},
            {"Restart...", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kApple) / sizeof(kApple[0]));
        memcpy(g_menu_rows, kApple, sizeof(kApple));
    } else if (idx == 1) {
        snprintf(g_menu_rows[0].label, sizeof(g_menu_rows[0].label), "About %.24s", title);
        g_menu_rows[0].enabled = 1;
        g_menu_rows[1].is_sep = 1;
        snprintf(g_menu_rows[2].label, sizeof(g_menu_rows[2].label), "Settings...");
        g_menu_rows[2].enabled = 1;
        snprintf(g_menu_rows[3].label, sizeof(g_menu_rows[3].label), "Services");
        g_menu_rows[3].has_submenu = 1; g_menu_rows[3].enabled = 1;
        g_menu_rows[4].is_sep = 1;
        snprintf(g_menu_rows[5].label, sizeof(g_menu_rows[5].label), "Hide %.24s", title);
        g_menu_rows[5].enabled = 1;
        snprintf(g_menu_rows[6].label, sizeof(g_menu_rows[6].label), "Quit %.24s", title);
        g_menu_rows[6].enabled = 1;
        g_menu_row_count = 7;
    } else if (strcasecmp(title, "File") == 0) {
        static const sui_menu_row_t kFile[] = {
            {"New Window", 0, 0, 1},
            {"New Tab", 0, 0, 1},
            {"Open...", 0, 0, 1},
            {"Open Recent", 0, 1, 1},
            {"", 1, 0, 0},
            {"Close Window", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kFile) / sizeof(kFile[0]));
        memcpy(g_menu_rows, kFile, sizeof(kFile));
    } else if (strcasecmp(title, "Edit") == 0) {
        static const sui_menu_row_t kEdit[] = {
            {"Undo", 0, 0, 1},
            {"Redo", 0, 0, 1},
            {"", 1, 0, 0},
            {"Cut", 0, 0, 1},
            {"Copy", 0, 0, 1},
            {"Paste", 0, 0, 1},
            {"Find", 0, 1, 1},
        };
        g_menu_row_count = (int)(sizeof(kEdit) / sizeof(kEdit[0]));
        memcpy(g_menu_rows, kEdit, sizeof(kEdit));
    } else if (strcasecmp(title, "View") == 0) {
        static const sui_menu_row_t kView[] = {
            {"as Icons", 0, 0, 1},
            {"as List", 0, 0, 1},
            {"Sort By", 0, 1, 1},
            {"", 1, 0, 0},
            {"Show Path Bar", 0, 0, 1},
            {"Enter Full Screen", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kView) / sizeof(kView[0]));
        memcpy(g_menu_rows, kView, sizeof(kView));
    } else if (strcasecmp(title, "Window") == 0) {
        static const sui_menu_row_t kWin[] = {
            {"Minimize", 0, 0, 1},
            {"Zoom", 0, 0, 1},
            {"Move & Resize", 0, 1, 1},
            {"", 1, 0, 0},
            {"Bring All to Front", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kWin) / sizeof(kWin[0]));
        memcpy(g_menu_rows, kWin, sizeof(kWin));
    } else {
        static const sui_menu_row_t kHelp[] = {
            {"EdenOS Help", 0, 0, 1},
            {"Keyboard Shortcuts", 0, 0, 1},
            {"", 1, 0, 0},
            {"Release Notes", 0, 0, 1},
        };
        g_menu_row_count = (int)(sizeof(kHelp) / sizeof(kHelp[0]));
        memcpy(g_menu_rows, kHelp, sizeof(kHelp));
    }

    int h = SUI_MENU_PAD_Y * 2;
    for (int i = 0; i < g_menu_row_count; i++)
        h += g_menu_rows[i].is_sep ? 9 : SUI_MENU_ROW_H;
    if (h > SUI_MENU_H) h = SUI_MENU_H;
    g_menu_w = SUI_MENU_W;
    g_menu_h = h;
}

static void sui_populate_submenu_rows_locked(const char *parent_label)
{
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
        snprintf(g_submenu_rows[1].label, sizeof(g_submenu_rows[1].label), "Find Next");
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
    if (h > SUI_SUBMENU_H) h = SUI_SUBMENU_H;
    g_submenu_w = SUI_SUBMENU_W;
    g_submenu_h = h;
}

static int sui_menu_row_y_locked(int row_idx)
{
    int y = SUI_MENU_PAD_Y;
    for (int i = 0; i < row_idx && i < g_menu_row_count; i++)
        y += g_menu_rows[i].is_sep ? 9 : SUI_MENU_ROW_H;
    return y;
}

static int sui_hit_menu_row_locked(int sx, int sy)
{
    if (g_active_menu_idx < 0) return -1;
    if (sx < g_menu_x || sx >= g_menu_x + g_menu_w ||
        sy < g_menu_y || sy >= g_menu_y + g_menu_h)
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

static int sui_hit_submenu_row_locked(int sx, int sy)
{
    if (g_active_submenu_row < 0) return -1;
    if (sx < g_submenu_x || sx >= g_submenu_x + g_submenu_w ||
        sy < g_submenu_y || sy >= g_submenu_y + g_submenu_h)
        return -1;
    int ly = sy - g_submenu_y - SUI_MENU_PAD_Y;
    if (ly < 0) return -1;
    int r = ly / SUI_MENU_ROW_H;
    return (r >= 0 && r < g_submenu_row_count) ? r : -1;
}

static void sui_render_menu_locked(void)
{
    if (!g_menu_surf || g_menu_wid == 0 || g_active_menu_idx < 0) return;
    if (IOSurfaceLock(g_menu_surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_menu_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_menu_surf);
    int W = SUI_MENU_W, H = SUI_MENU_H;
    memset(base, 0, bpr * (size_t)H);

    int box_h = g_menu_h;
    if (box_h > H) box_h = H;
    uint8_t bg_r = g_dark_mode ? 36  : 246;
    uint8_t bg_g = g_dark_mode ? 39  : 248;
    uint8_t bg_b = g_dark_mode ? 46  : 252;
    uint8_t bd_r = g_dark_mode ? 78  : 192;
    uint8_t bd_g = g_dark_mode ? 84  : 200;
    uint8_t bd_b = g_dark_mode ? 98  : 214;
    uint8_t fg_r = g_dark_mode ? 242 : 20;
    uint8_t fg_g = g_dark_mode ? 245 : 24;
    uint8_t fg_b = g_dark_mode ? 250 : 34;

    fill_rounded_rect(base, bpr, W, H, 0, 0, W, box_h, 8, bg_r, bg_g, bg_b, 246);
    stroke_rounded_rect(base, bpr, W, H, 0, 0, W, box_h, 8, bd_r, bd_g, bd_b, 220);

    int y = SUI_MENU_PAD_Y;
    for (int i = 0; i < g_menu_row_count; i++) {
        if (g_menu_rows[i].is_sep) {
            fill_rect(base, bpr, W, H, 10, y + 4, W - 20, 1, bd_r, bd_g, bd_b, 150);
            y += 9;
            continue;
        }
        int hov = (i == g_menu_hover_row || i == g_active_submenu_row);
        if (hov) {
            fill_rounded_rect(base, bpr, W, H, 5, y + 1, W - 10, SUI_MENU_ROW_H - 2, 5,
                              42, 132, 244, 245);
        }
        uint8_t tr = hov ? 255 : fg_r;
        uint8_t tg = hov ? 255 : fg_g;
        uint8_t tb = hov ? 255 : fg_b;
        draw_text_aa(base, bpr, W, H, 14, y + (SUI_MENU_ROW_H - 9) / 2,
                     g_menu_rows[i].label, tr, tg, tb, 0);
        if (g_menu_rows[i].has_submenu) {
            draw_text_aa(base, bpr, W, H, W - 18, y + (SUI_MENU_ROW_H - 9) / 2,
                         ">", tr, tg, tb, 1);
        }
        y += SUI_MENU_ROW_H;
    }

    IOSurfaceUnlock(g_menu_surf, 0, NULL);
    sui_sls_flush(g_menu_wid, W, H);
    sui_write_ready_locked();
}

static void sui_render_submenu_locked(void)
{
    if (!g_submenu_surf || g_submenu_wid == 0 || g_active_submenu_row < 0) return;
    if (IOSurfaceLock(g_submenu_surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_submenu_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_submenu_surf);
    int W = SUI_SUBMENU_W, H = SUI_SUBMENU_H;
    memset(base, 0, bpr * (size_t)H);

    int box_h = g_submenu_h;
    if (box_h > H) box_h = H;
    uint8_t bg_r = g_dark_mode ? 36  : 246;
    uint8_t bg_g = g_dark_mode ? 39  : 248;
    uint8_t bg_b = g_dark_mode ? 46  : 252;
    uint8_t bd_r = g_dark_mode ? 78  : 192;
    uint8_t bd_g = g_dark_mode ? 84  : 200;
    uint8_t bd_b = g_dark_mode ? 98  : 214;
    uint8_t fg_r = g_dark_mode ? 242 : 20;
    uint8_t fg_g = g_dark_mode ? 245 : 24;
    uint8_t fg_b = g_dark_mode ? 250 : 34;

    fill_rounded_rect(base, bpr, W, H, 0, 0, W, box_h, 8, bg_r, bg_g, bg_b, 246);
    stroke_rounded_rect(base, bpr, W, H, 0, 0, W, box_h, 8, bd_r, bd_g, bd_b, 220);

    int y = SUI_MENU_PAD_Y;
    for (int i = 0; i < g_submenu_row_count; i++) {
        int hov = (i == g_submenu_hover_row);
        if (hov) {
            fill_rounded_rect(base, bpr, W, H, 5, y + 1, W - 10, SUI_MENU_ROW_H - 2, 5,
                              42, 132, 244, 245);
        }
        draw_text_aa(base, bpr, W, H, 14, y + (SUI_MENU_ROW_H - 9) / 2,
                     g_submenu_rows[i].label,
                     hov ? 255 : fg_r, hov ? 255 : fg_g, hov ? 255 : fg_b, 0);
        y += SUI_MENU_ROW_H;
    }

    IOSurfaceUnlock(g_submenu_surf, 0, NULL);
    sui_sls_flush(g_submenu_wid, W, H);
    sui_write_ready_locked();
}

static void sui_close_submenu_locked(void)
{
    if (g_active_submenu_row < 0) return;
    g_active_submenu_row = -1;
    g_submenu_hover_row = -1;
    if (g_submenu_wid != 0)
        SLSOrderWindow(g_cid, g_submenu_wid, kCGSOrderOut, 0);
}

static void sui_close_menu_locked(int count_dismiss)
{
    int was_open = (g_active_menu_idx >= 0 || g_active_submenu_row >= 0);
    sui_close_submenu_locked();
    g_active_menu_idx = -1;
    g_menu_hover_row = -1;
    g_menu_pressed_idx = -1;
    g_menu_opened_on_down = 0;
    if (was_open && g_menu_wid != 0)
        SLSOrderWindow(g_cid, g_menu_wid, kCGSOrderOut, 0);
    if (was_open && count_dismiss)
        g_dismiss_count++;
    if (was_open)
        sui_write_ready_locked();
}

static void sui_open_submenu_locked(int row_idx)
{
    if (g_active_menu_idx < 0 || row_idx < 0 || row_idx >= g_menu_row_count) {
        sui_close_submenu_locked();
        return;
    }
    if (!g_menu_rows[row_idx].has_submenu) {
        sui_close_submenu_locked();
        return;
    }
    if (g_submenu_wid == 0 || !g_submenu_surf) return;

    sui_populate_submenu_rows_locked(g_menu_rows[row_idx].label);
    int sx = g_menu_x + g_menu_w - 4;
    if (sx + g_submenu_w > g_disp_w - 8)
        sx = g_menu_x - g_submenu_w + 4;
    if (sx < 4) sx = 4;
    int sy = g_menu_y + sui_menu_row_y_locked(row_idx) - SUI_MENU_PAD_Y;
    if (sy + g_submenu_h > g_disp_h - 8)
        sy = g_disp_h - g_submenu_h - 8;
    if (sy < SUI_STRIP_H) sy = SUI_STRIP_H;

    int already_open = (g_active_submenu_row >= 0);
    g_active_submenu_row = row_idx;
    g_submenu_hover_row = -1;
    g_submenu_x = sx;
    g_submenu_y = sy;

    CGPoint pt = CGPointMake((CGFloat)g_submenu_x, (CGFloat)g_submenu_y);
    SLSMoveWindow(g_cid, g_submenu_wid, &pt);
    sui_render_submenu_locked();
    if (!already_open)
        SLSOrderWindow(g_cid, g_submenu_wid, kCGSOrderAbove, 0);
    sui_render_menu_locked();
}

static void sui_open_or_scrub_menu_locked(int idx, int is_scrub)
{
    if (g_mb_title_count == 0)
        sui_sync_menubar_titles_locked();
    if (idx < 0 || idx >= g_mb_title_count || g_menu_wid == 0 || !g_menu_surf)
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
    g_menu_hover_row = -1;
    sui_populate_menu_rows_locked(idx);

    int mx = g_mb_titles[idx].x;
    if (mx + g_menu_w > g_disp_w - 8) mx = g_disp_w - g_menu_w - 8;
    if (mx < 2) mx = 2;
    g_menu_x = mx;
    g_menu_y = SUI_STRIP_H;

    /* Atomic zero-flicker switch: render + move in place without ordering out g_menu_wid */
    sui_render_menu_locked();
    CGPoint pt = CGPointMake((CGFloat)g_menu_x, (CGFloat)g_menu_y);
    SLSMoveWindow(g_cid, g_menu_wid, &pt);
    if (!was_open) {
        SLSOrderWindow(g_cid, g_menu_wid, kCGSOrderAbove, 0);
    } else if (is_scrub) {
        g_menu_switch_count++;
    }
    fprintf(stderr, "SYSTEMUISERVER: %s menu idx=%d title='%s' rect=(%d,%d %dx%d)\n",
            was_open ? "scrubbed" : "opened", idx, g_mb_titles[idx].title,
            g_menu_x, g_menu_y, g_menu_w, g_menu_h);
}

static void sui_close_popover_locked(void)
{
    if (g_active_popover == SUI_POPOVER_NONE) return;
    g_active_popover = SUI_POPOVER_NONE;
    if (g_pop_wid != 0)
        SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderOut, 0);
    sui_render_locked();
}

static void sui_dismiss_all_locked(void)
{
    int any = (g_active_menu_idx >= 0 || g_active_submenu_row >= 0 ||
               g_active_popover != SUI_POPOVER_NONE);
    sui_close_menu_locked(0);
    sui_close_popover_locked();
    if (any) {
        g_dismiss_count++;
        sui_write_ready_locked();
    }
}

static void sui_open_popover_locked(uint32_t kind)
{
    if (kind == SUI_POPOVER_NONE) {
        sui_close_popover_locked();
        return;
    }
    if (g_pop_wid == 0 || !g_pop_surf) return;

    /* Strict mutual exclusion: opening a status popover closes any open menu/submenu */
    if (g_active_menu_idx >= 0 || g_active_submenu_row >= 0)
        sui_close_menu_locked(0);

    int anchor_x = g_strip_x + g_clock_x + g_clock_w / 2;
    if (kind == SUI_POPOVER_SOUND) anchor_x = g_strip_x + g_vol_x + g_vol_w / 2;
    else if (kind == SUI_POPOVER_NETWORK) anchor_x = g_strip_x + g_wifi_x + g_wifi_w / 2;
    else if (kind == SUI_POPOVER_APPEARANCE) anchor_x = g_strip_x + g_theme_x + g_theme_w / 2;

    int px = anchor_x - SUI_POP_W / 2;
    if (px + SUI_POP_W > g_disp_w - 8) px = g_disp_w - SUI_POP_W - 8;
    if (px < 8) px = 8;
    g_pop_x = px;
    g_pop_y = SUI_STRIP_H + 4;
    int was_open = (g_active_popover != SUI_POPOVER_NONE);
    g_active_popover = kind;

    CGPoint pt = CGPointMake((CGFloat)g_pop_x, (CGFloat)g_pop_y);
    SLSMoveWindow(g_cid, g_pop_wid, &pt);
    sui_render_popover_locked();
    if (!was_open)
        SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderAbove, 0);
    sui_render_locked();
}

/* ---- Click Delivery Worker ---- */

typedef struct sui_click_job {
    uint32_t item_id;
    mach_port_t cb_port;
    int sx, sy;
    char title[SUI_TITLE_MAX];
} sui_click_job_t;

static void *sui_click_worker(void *arg)
{
    sui_click_job_t *job = (sui_click_job_t *)arg;
    if (!job) return NULL;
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
    kern_return_t kr = mach_msg(&msg.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(msg), 0, MACH_PORT_NULL, 100, MACH_PORT_NULL);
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

static void sui_dispatch_item_click(uint32_t item_id, mach_port_t cb_port,
                                    const char *title, int sx, int sy)
{
    if (item_id == 0 || cb_port == MACH_PORT_NULL) return;
    /* Caller already holds a dedicated send-right reference in cb_port */
    sui_click_job_t *job = (sui_click_job_t *)calloc(1, sizeof(sui_click_job_t));
    if (!job) {
        mach_port_deallocate(mach_task_self(), cb_port);
        return;
    }
    job->item_id = item_id;
    job->cb_port = cb_port;
    job->sx = sx;
    job->sy = sy;
    if (title) strncpy(job->title, title, SUI_TITLE_MAX - 1);
    pthread_t th;
    if (pthread_create(&th, NULL, sui_click_worker, job) == 0)
        pthread_detach(th);
    else
        sui_click_worker(job);
}

/* ---- com.apple.systemuiserver Mach IPC Server + MACH_NOTIFY_DEAD_NAME ---- */

static int sui_add_item_locked(mach_port_t cb_port, int32_t pid, float length,
                               uint32_t visible, const char *title,
                               uint32_t icon_surface_id,
                               uint32_t *out_id, int32_t *out_x, int32_t *out_w)
{
    int slot = -1;
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (!g_items[i].used) { slot = i; break; }
    }
    if (slot < 0) {
        if (cb_port != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), cb_port);
        return -1;
    }

    /* Register MACH_NOTIFY_DEAD_NAME on callback_port so SIGKILL'd clients
     * are reaped automatically within <100ms with zero leaked Mach ports. */
    if (cb_port != MACH_PORT_NULL && g_dead_port != MACH_PORT_NULL) {
        mach_port_t prev = MACH_PORT_NULL;
        kern_return_t nkr = mach_port_request_notification(
            mach_task_self(), cb_port, MACH_NOTIFY_DEAD_NAME, 0,
            g_dead_port, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
        if (prev != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), prev);
        if (nkr == KERN_INVALID_ARGUMENT) {
            /* Port is already dead on arrival; drop cleanly. */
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
    if (title) strncpy(it->title, title, SUI_TITLE_MAX - 1);
    sui_render_locked();

    *out_id = it->item_id;
    *out_x = g_strip_x + it->local_x;
    *out_w = it->local_w;
    fprintf(stderr, "SYSTEMUISERVER: added NSStatusItem id=%u pid=%d title='%s' sid=%u x=%d w=%d\n",
            it->item_id, it->pid, it->title, it->icon_surface_id, *out_x, *out_w);
    return 0;
}

static void sui_reap_item_by_id_locked(uint32_t item_id)
{
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_items[i].used && g_items[i].item_id == item_id) {
            fprintf(stderr, "SYSTEMUISERVER: reaped dead-send NSStatusItem id=%u pid=%d title='%s'\n",
                    g_items[i].item_id, g_items[i].pid, g_items[i].title);
            if ((uint32_t)g_hover_item_id == g_items[i].item_id)
                g_hover_item_id = 0;
            if (g_items[i].callback_port != MACH_PORT_NULL) {
                mach_port_t prev = MACH_PORT_NULL;
                (void)mach_port_request_notification(
                    mach_task_self(), g_items[i].callback_port,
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

static void sui_reap_dead_port_locked(mach_port_t dead_port)
{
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
    /* Release the extra dead-name reference granted by MACH_NOTIFY_DEAD_NAME. */
    mach_port_deallocate(mach_task_self(), dead_port);
    if (reaped > 0)
        sui_render_locked();
}

static void *sui_ipc_thread(void *arg)
{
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
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                    0, sizeof(buf), pset, 200, MACH_PORT_NULL);
        if (kr == MACH_RCV_TIMED_OUT) continue;
        if (kr != KERN_SUCCESS) break;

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
            rep.status = sui_add_item_locked(
                req->callback_port.name, req->pid, req->length,
                req->visible, req->title, sid,
                &rep.item_id, &rep.screen_x, &rep.screen_w);
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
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
                    if (has_ex) g_items[i].icon_surface_id = sid;
                    sui_render_locked();
                    rep.status = 0;
                    rep.screen_x = g_strip_x + g_items[i].local_x;
                    rep.screen_w = g_items[i].local_w;
                    fprintf(stderr, "SYSTEMUISERVER: updated NSStatusItem id=%u title='%s' x=%d w=%d\n",
                            g_items[i].item_id, g_items[i].title, rep.screen_x, rep.screen_w);
                    break;
                }
            }
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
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
                            mach_task_self(), g_items[i].callback_port,
                            MACH_NOTIFY_DEAD_NAME, 0, MACH_PORT_NULL,
                            MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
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
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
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
                if (it->local_w <= 0) continue;
                rep.item_ids[n] = it->item_id;
                rep.item_x[n] = g_strip_x + it->local_x;
                rep.item_w[n] = it->local_w;
                strncpy(rep.item_titles[n], it->title, SUI_TITLE_MAX - 1);
                n++;
            }
            rep.item_count = n;
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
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
                if (it->local_w <= 0) continue;
                rep.item_ids[n] = it->item_id;
                rep.item_x[n] = g_strip_x + it->local_x;
                rep.item_w[n] = it->local_w;
                rep.item_surface_ids[n] = it->icon_surface_id;
                strncpy(rep.item_titles[n], it->title, SUI_TITLE_MAX - 1);
                n++;
            }
            rep.item_count = n;
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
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
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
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
                sui_open_popover_locked(req->arg1);
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_CLOSE_POPOVER) {
                pthread_mutex_lock(&g_lock);
                sui_close_popover_locked();
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_TOGGLE_APPEARANCE) {
                int cur = sui_read_dark_mode_pref();
                sui_apply_appearance_toggle(!cur);
            } else if (req->action == SUI_ACT_SET_VOLUME) {
                rep.status = sui_set_hal_volume(req->fval);
            } else if (req->action == SUI_ACT_SET_MUTE) {
                rep.status = sui_set_hal_mute(req->arg1 ? 1 : 0);
            } else if (req->action == SUI_ACT_REFRESH_NOW) {
                sui_refresh_system_status(0);
                pthread_mutex_lock(&g_lock);
                sui_sync_menubar_titles_locked();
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
                sui_sync_menubar_titles_locked();
                if ((int)req->arg1 >= 0 && (int)req->arg1 < g_mb_title_count)
                    sui_open_or_scrub_menu_locked((int)req->arg1, 0);
                else
                    rep.status = -1;
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_SCRUB_MENU) {
                pthread_mutex_lock(&g_lock);
                sui_sync_menubar_titles_locked();
                if ((int)req->arg1 >= 0 && (int)req->arg1 < g_mb_title_count)
                    sui_open_or_scrub_menu_locked((int)req->arg1, 1);
                else
                    rep.status = -1;
                pthread_mutex_unlock(&g_lock);
            } else if (req->action == SUI_ACT_OPEN_SUBMENU) {
                pthread_mutex_lock(&g_lock);
                if (g_active_menu_idx >= 0 && (int)req->arg1 >= 0 &&
                    (int)req->arg1 < g_menu_row_count &&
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
            } else {
                rep.status = -1;
            }

            pthread_mutex_lock(&g_lock);
            rep.active_popover = g_active_popover;
            rep.dark_mode = g_dark_mode;
            rep.audio_muted = g_audio_muted;
            rep.audio_volume = g_audio_vol;
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }
    }
    mach_port_destroy(mach_task_self(), pset);
    return NULL;
}

/* ---- Pointer & Keyboard HID Routing ---- */

static uint32_t sui_combine_buttons(uint64_t sid, uint32_t mask)
{
    int idx = -1;
    for (int i = 0; i < g_btn_sender_count; i++) {
        if (g_btn_senders[i] == sid) { idx = i; break; }
    }
    if (idx < 0) {
        if (g_btn_sender_count < 4) idx = g_btn_sender_count++;
        else idx = 0;
        g_btn_senders[idx] = sid;
    }
    g_btn_masks[idx] = mask;
    uint32_t combined = 0;
    for (int i = 0; i < g_btn_sender_count; i++)
        combined |= g_btn_masks[i];
    return combined;
}

static int sui_query_cursor(int *out_x, int *out_y)
{
    if (g_carender == MACH_PORT_NULL) return -1;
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
        *out_x = u.rep.cursor_x;
        *out_y = u.rep.cursor_y;
        rc = 0;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static void sui_handle_popover_click(int px, int py)
{
    uint32_t pop = g_active_popover;
    if (pop == SUI_POPOVER_SOUND) {
        /* Volume slider hit box: x=14..254, y=62..90 */
        if (px >= 14 && px <= SUI_POP_W - 14 && py >= 62 && py <= 90) {
            float frac = (float)(px - 18) / (float)(SUI_POP_W - 36);
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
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
        if (py >= 54 && py <= 120) {
            if (px >= 18 && px <= 126)
                sui_apply_appearance_toggle(0);
            else if (px >= 142 && px <= 250)
                sui_apply_appearance_toggle(1);
        }
    }
}

static void sui_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event)
{
    (void)target; (void)refcon; (void)sender;
    if (!event) return;

    uint32_t etype = (uint32_t)IOHIDEventGetType(event);
    if (etype == kIOHIDEventTypeKeyboard) {
        int64_t usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        int64_t down  = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        /* Escape key (HID Usage 0x29) dismisses any open menu, submenu, and popover cleanly */
        if (usage == 0x29 && down != 0) {
            pthread_mutex_lock(&g_lock);
            sui_dismiss_all_locked();
            pthread_mutex_unlock(&g_lock);
        }
        return;
    }

    if (etype != kIOHIDEventTypePointer) return;

    double rx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
    double ry = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
    uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
    uint64_t sid = IOHIDEventGetSenderID(event);
    if (rx >= 0.0 && rx <= 1.0 && ry >= 0.0 && ry <= 1.0 && (rx != 0.0 || ry != 0.0)) {
        g_cur_x = (int)llround(rx * (double)g_disp_w);
        g_cur_y = (int)llround(ry * (double)g_disp_h);
    } else if (rx != 0.0 || ry != 0.0) {
        g_cur_x += (int)llround(rx);
        g_cur_y += (int)llround(ry);
        if (g_cur_x < 0) g_cur_x = 0;
        if (g_cur_y < 0) g_cur_y = 0;
        if (g_cur_x >= g_disp_w) g_cur_x = g_disp_w - 1;
        if (g_cur_y >= g_disp_h) g_cur_y = g_disp_h - 1;
    }
    uint32_t combined = sui_combine_buttons(sid, btn);
    int left_down  = (combined & 1u) && !(g_prev_btn & 1u);
    int left_drag  = (combined & 1u) && (g_prev_btn & 1u);
    int left_up    = !(combined & 1u) && (g_prev_btn & 1u);
    int right_down = (combined & 2u) && !(g_prev_btn & 2u);
    g_prev_btn = combined;

    /* Right-click anywhere outside an open surface dismisses all open menus/popovers cleanly */
    if (right_down) {
        pthread_mutex_lock(&g_lock);
        if (g_active_menu_idx >= 0 || g_active_submenu_row >= 0 || g_active_popover != SUI_POPOVER_NONE)
            sui_dismiss_all_locked();
        pthread_mutex_unlock(&g_lock);
        return;
    }

    /* Live slider drag inside open Sound popover */
    if (left_drag && g_active_popover == SUI_POPOVER_SOUND) {
        int px = g_cur_x - g_pop_x;
        int py = g_cur_y - g_pop_y;
        if (px >= 14 && px <= SUI_POP_W - 14 && py >= 56 && py <= 96) {
            float frac = (float)(px - 18) / (float)(SUI_POP_W - 36);
            if (frac < 0.0f) frac = 0.0f;
            if (frac > 1.0f) frac = 1.0f;
            sui_set_hal_volume(frac);
        }
        return;
    }

    /* Mouse-up handling for menu bar dropdowns & submenus (zero dropped mouse-up) */
    if (left_up) {
        pthread_mutex_lock(&g_lock);
        if (g_active_menu_idx >= 0) {
            int sub_r = sui_hit_submenu_row_locked(g_cur_x, g_cur_y);
            int menu_r = sui_hit_menu_row_locked(g_cur_x, g_cur_y);
            int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
            if (sub_r >= 0) {
                fprintf(stderr, "SYSTEMUISERVER: activated submenu item='%s'\n",
                        g_submenu_rows[sub_r].label);
                sui_close_menu_locked(1);
            } else if (menu_r >= 0 && !g_menu_rows[menu_r].has_submenu) {
                fprintf(stderr, "SYSTEMUISERVER: activated menu item='%s'\n",
                        g_menu_rows[menu_r].label);
                sui_close_menu_locked(1);
            } else if (mb_idx >= 0 && mb_idx == g_menu_pressed_idx && g_menu_opened_on_down) {
                /* Click-release on the title that just opened the menu: keep menu open for hover-scrub */
            } else if (mb_idx < 0 && menu_r < 0 && sub_r < 0 && g_menu_pressed_idx >= 0) {
                /* Released outside after dragging from menu bar -> dismiss cleanly */
                sui_close_menu_locked(1);
            }
            g_menu_pressed_idx = -1;
            g_menu_opened_on_down = 0;
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }

    /* Pointer motion / drag-scrub while not clicking down */
    if (!left_down) {
        /* 1. Active menu bar hover-scrub & submenu hover */
        if (g_active_menu_idx >= 0) {
            pthread_mutex_lock(&g_lock);
            int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
            if (mb_idx >= 0 && mb_idx != g_active_menu_idx) {
                sui_open_or_scrub_menu_locked(mb_idx, 1);
            } else if (g_active_submenu_row >= 0 &&
                       g_cur_x >= g_submenu_x && g_cur_x < g_submenu_x + g_submenu_w &&
                       g_cur_y >= g_submenu_y && g_cur_y < g_submenu_y + g_submenu_h) {
                int sr = sui_hit_submenu_row_locked(g_cur_x, g_cur_y);
                if (sr != g_submenu_hover_row) {
                    g_submenu_hover_row = sr;
                    sui_render_submenu_locked();
                }
            } else {
                int mr = sui_hit_menu_row_locked(g_cur_x, g_cur_y);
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

        /* 2. Right-side status strip hover highlight */
        int new_hover = 0, new_builtin = 0;
        if (g_cur_y < SUI_STRIP_H && g_cur_x >= g_strip_x) {
            int lx = g_cur_x - g_strip_x;
            pthread_mutex_lock(&g_lock);
            if (lx >= g_clock_x && lx < g_clock_x + g_clock_w) new_builtin = SUI_POPOVER_CLOCK;
            else if (lx >= g_theme_x && lx < g_theme_x + g_theme_w) new_builtin = SUI_POPOVER_APPEARANCE;
            else if (lx >= g_wifi_x && lx < g_wifi_x + g_wifi_w) new_builtin = SUI_POPOVER_NETWORK;
            else if (lx >= g_vol_x && lx < g_vol_x + g_vol_w) new_builtin = SUI_POPOVER_SOUND;
            else {
                for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                    sui_client_item_t *it = &g_items[i];
                    if (it->used && it->visible && it->local_w > 0 &&
                        lx >= it->local_x && lx < it->local_x + it->local_w) {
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
            pthread_mutex_unlock(&g_lock);
        } else if (g_hover_item_id != 0 || g_hover_builtin != 0) {
            pthread_mutex_lock(&g_lock);
            g_hover_item_id = 0;
            g_hover_builtin = 0;
            sui_render_locked();
            pthread_mutex_unlock(&g_lock);
        }
        return;
    }

    int qx = g_cur_x, qy = g_cur_y;
    if (sui_query_cursor(&qx, &qy) == 0) {
        g_cur_x = qx;
        g_cur_y = qy;
    }

    /* Check click inside currently open submenu or menu dropdown */
    if (g_active_menu_idx >= 0) {
        pthread_mutex_lock(&g_lock);
        int sub_r = sui_hit_submenu_row_locked(g_cur_x, g_cur_y);
        if (sub_r >= 0) {
            fprintf(stderr, "SYSTEMUISERVER: clicked submenu item='%s'\n",
                    g_submenu_rows[sub_r].label);
            sui_close_menu_locked(1);
            pthread_mutex_unlock(&g_lock);
            return;
        }
        int menu_r = sui_hit_menu_row_locked(g_cur_x, g_cur_y);
        if (menu_r >= 0) {
            if (g_menu_rows[menu_r].has_submenu) {
                sui_open_submenu_locked(menu_r);
            } else {
                fprintf(stderr, "SYSTEMUISERVER: clicked menu item='%s'\n",
                        g_menu_rows[menu_r].label);
                sui_close_menu_locked(1);
            }
            pthread_mutex_unlock(&g_lock);
            return;
        }
        /* Click on top-level menu bar while menu is open */
        int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
        if (mb_idx >= 0) {
            if (mb_idx == g_active_menu_idx) {
                sui_close_menu_locked(1);
            } else {
                g_menu_pressed_idx = mb_idx;
                g_menu_opened_on_down = 1;
                sui_open_or_scrub_menu_locked(mb_idx, 1);
            }
            pthread_mutex_unlock(&g_lock);
            return;
        }
        /* Click outside menu bar and outside dropdown: dismiss menu cleanly.
         * If the click landed on the right-side status strip, fall through so
         * the status item/popover click is NOT eaten. */
        sui_close_menu_locked(1);
        pthread_mutex_unlock(&g_lock);
        if (g_cur_y >= SUI_STRIP_H || g_cur_x < g_strip_x)
            return;
    }

    /* Check click inside currently open status popover */
    if (g_active_popover != SUI_POPOVER_NONE) {
        if (g_cur_x >= g_pop_x && g_cur_x < g_pop_x + SUI_POP_W &&
            g_cur_y >= g_pop_y && g_cur_y < g_pop_y + SUI_POP_H) {
            sui_handle_popover_click(g_cur_x - g_pop_x, g_cur_y - g_pop_y);
            return;
        }
        /* Click outside popover: dismiss cleanly. If click landed on left menu bar
         * or right status strip, fall through so the click opens that menu/popover directly! */
        pthread_mutex_lock(&g_lock);
        sui_close_popover_locked();
        g_dismiss_count++;
        sui_write_ready_locked();
        pthread_mutex_unlock(&g_lock);
        if (g_cur_y >= SUI_STRIP_H)
            return;
    }

    /* Left-side top-level menu bar click */
    if (g_cur_y < SUI_STRIP_H && g_cur_x < g_strip_x) {
        pthread_mutex_lock(&g_lock);
        sui_sync_menubar_titles_locked();
        int mb_idx = sui_hit_menubar_title_locked(g_cur_x, g_cur_y);
        if (mb_idx >= 0) {
            g_menu_pressed_idx = mb_idx;
            g_menu_opened_on_down = 1;
            sui_open_or_scrub_menu_locked(mb_idx, 0);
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
    if (lx >= g_vol_x && lx < g_vol_x + g_vol_w) {
        if (g_active_popover == SUI_POPOVER_SOUND) close_only = 1;
        else target_pop = SUI_POPOVER_SOUND;
    } else if (lx >= g_wifi_x && lx < g_wifi_x + g_wifi_w) {
        if (g_active_popover == SUI_POPOVER_NETWORK) close_only = 1;
        else target_pop = SUI_POPOVER_NETWORK;
    } else if (lx >= g_theme_x && lx < g_theme_x + g_theme_w) {
        if (g_active_popover == SUI_POPOVER_APPEARANCE) close_only = 1;
        else target_pop = SUI_POPOVER_APPEARANCE;
    } else if (lx >= g_clock_x && lx < g_clock_x + g_clock_w) {
        if (g_active_popover == SUI_POPOVER_CLOCK) close_only = 1;
        else target_pop = SUI_POPOVER_CLOCK;
    } else {
        sui_dismiss_all_locked();
        for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
            sui_client_item_t *it = &g_items[i];
            if (!it->used || !it->visible || it->local_w <= 0) continue;
            if (lx >= it->local_x && lx < it->local_x + it->local_w &&
                it->callback_port != MACH_PORT_NULL) {
                if (mach_port_mod_refs(mach_task_self(), it->callback_port,
                                       MACH_PORT_RIGHT_SEND, 1) == KERN_SUCCESS) {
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

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    for (int i = 0; i < 40 && !g_stop; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &g_carender) == KERN_SUCCESS &&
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
            fprintf(stderr, "SYSTEMUISERVER: registered %s kr=%d port=%u\n", EDEN_SUI_SERVICE_NAME, (int)kr, svc);
        }
    } else {
        fprintf(stderr, "SYSTEMUISERVER: checked in %s port=%u\n", EDEN_SUI_SERVICE_NAME, svc);
    }

    /* Dedicated receive port for MACH_NOTIFY_DEAD_NAME notifications */
    (void)mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &g_dead_port);

    /* Query live display dimensions from SkyLightServer */
    {
        union {
            ca_msg_desktop_ctrl_req_t req;
            ca_msg_desktop_ctrl_rep_t rep;
            uint8_t pad[sizeof(ca_msg_desktop_ctrl_rep_t) + 64];
        } u;
        memset(&u, 0, sizeof(u));
        mach_port_t rp = mig_get_reply_port();
        u.req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        u.req.header.msgh_size = sizeof(u.req);
        u.req.header.msgh_remote_port = g_carender;
        u.req.header.msgh_local_port = rp;
        u.req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
        u.req.action = CA_DESKTOP_ACT_QUERY;
        if (mach_msg(&u.req.header, MACH_SEND_MSG | MACH_RCV_MSG | MACH_SEND_TIMEOUT | MACH_RCV_TIMEOUT,
                     sizeof(u.req), sizeof(u), rp, 2000, MACH_PORT_NULL) == KERN_SUCCESS &&
            u.rep.disp_width > 0 && u.rep.disp_height > 0) {
            g_disp_w = (int)u.rep.disp_width;
            g_disp_h = (int)u.rep.disp_height;
        }
    }

    g_strip_x = g_disp_w - SUI_STRIP_W;
    if (g_strip_x < 0) g_strip_x = 0;
    g_cid = SLSMainConnectionID();

    /* Create menu bar strip window */
    CGRect localR = CGRectMake(0, 0, SUI_STRIP_W, SUI_STRIP_H);
    CGSRegionRef rgn = NULL;
    if (g_cid == 0 || SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn) return 1;
    if (SLSNewWindow(g_cid, 2, (float)g_strip_x, 0.0f, rgn, &g_wid) != kSLSErrorSuccess || g_wid == 0) {
        SLSReleaseRegion(rgn);
        return 1;
    }
    SLSReleaseRegion(rgn);

    g_surf = sui_create_surface(SUI_STRIP_W, SUI_STRIP_H);
    if (!g_surf || sui_sls_set_surface(g_wid, g_surf) != 0) return 1;
    sui_sls_set_attrs(g_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_MENUBAR_EXTRA, 25, 1);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderAbove, 0);

    /* Create reusable floating popover window (ordered out until clicked) */
    CGRect popR = CGRectMake(0, 0, SUI_POP_W, SUI_POP_H);
    CGSRegionRef prgn = NULL;
    if (SLSNewRegionWithRect(&popR, &prgn) == kSLSErrorSuccess && prgn) {
        if (SLSNewWindow(g_cid, 2, (float)(g_disp_w - SUI_POP_W - 8), (float)(SUI_STRIP_H + 4),
                         prgn, &g_pop_wid) == kSLSErrorSuccess && g_pop_wid != 0) {
            g_pop_surf = sui_create_surface(SUI_POP_W, SUI_POP_H);
            if (g_pop_surf && sui_sls_set_surface(g_pop_wid, g_pop_surf) == 0) {
                sui_sls_set_attrs(g_pop_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 26, 0);
                SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderOut, 0);
            }
        }
        SLSReleaseRegion(prgn);
    }

    /* Create reusable top-level menu dropdown & submenu windows (ordered out until clicked) */
    {
        CGRect menuR = CGRectMake(0, 0, SUI_MENU_W, SUI_MENU_H);
        CGSRegionRef mrgn = NULL;
        if (SLSNewRegionWithRect(&menuR, &mrgn) == kSLSErrorSuccess && mrgn) {
            if (SLSNewWindow(g_cid, 2, 2.0f, (float)SUI_STRIP_H,
                             mrgn, &g_menu_wid) == kSLSErrorSuccess && g_menu_wid != 0) {
                g_menu_surf = sui_create_surface(SUI_MENU_W, SUI_MENU_H);
                if (g_menu_surf && sui_sls_set_surface(g_menu_wid, g_menu_surf) == 0) {
                    sui_sls_set_attrs(g_menu_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 26, 0);
                    SLSOrderWindow(g_cid, g_menu_wid, kCGSOrderOut, 0);
                }
            }
            SLSReleaseRegion(mrgn);
        }
        CGRect subR = CGRectMake(0, 0, SUI_SUBMENU_W, SUI_SUBMENU_H);
        CGSRegionRef srgn = NULL;
        if (SLSNewRegionWithRect(&subR, &srgn) == kSLSErrorSuccess && srgn) {
            if (SLSNewWindow(g_cid, 2, 200.0f, (float)SUI_STRIP_H,
                             srgn, &g_submenu_wid) == kSLSErrorSuccess && g_submenu_wid != 0) {
                g_submenu_surf = sui_create_surface(SUI_SUBMENU_W, SUI_SUBMENU_H);
                if (g_submenu_surf && sui_sls_set_surface(g_submenu_wid, g_submenu_surf) == 0) {
                    sui_sls_set_attrs(g_submenu_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 27, 0);
                    SLSOrderWindow(g_cid, g_submenu_wid, kCGSOrderOut, 0);
                }
            }
            SLSReleaseRegion(srgn);
        }
    }

    /* Wire live CoreAudio property listeners + distributed theme observer */
    sui_init_audio_listeners();
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterAddObserver(
            dist, NULL, sui_theme_changed_cb,
            CFSTR("AppleInterfaceThemeChangedNotification"),
            NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    }

    sui_refresh_system_status(0);
    pthread_mutex_lock(&g_lock);
    sui_sync_menubar_titles_locked();
    sui_render_locked();
    pthread_mutex_unlock(&g_lock);

    fprintf(stderr, "SYSTEMUISERVER: ready pid=%d strip=(%d,0 %dx%d) dark=%d clock=\"%s\" net=%d wifi=%d vol=%.2f menus=%d\n",
            (int)getpid(), g_strip_x, SUI_STRIP_W, SUI_STRIP_H,
            g_dark_mode, g_clock_str, g_net_up, g_wifi_up, g_audio_vol, g_mb_title_count);

    pthread_t ipc_th;
    if (svc != MACH_PORT_NULL) {
        pthread_create(&ipc_th, NULL, sui_ipc_thread, &svc);
        pthread_detach(ipc_th);
    }

    IOHIDEventSystemClientRef hid = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (hid != NULL) {
        IOHIDEventSystemClientRegisterEventCallback(hid, sui_hid_cb, NULL, NULL);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    }

    /* Minute-boundary clock update loop (no busy-polling) */
    time_t last_net_poll = time(NULL);
    while (!g_stop) {
        time_t now = time(NULL);
        int secs_to_min = 60 - (int)(now % 60);
        if (secs_to_min <= 0 || secs_to_min > 60) secs_to_min = 60;
        /* Sleep up to 2s per runloop slice so CFNotification / HID / SIGTERM stay responsive
         * without busy-polling, and only re-render clock on actual minute boundary. */
        double wait_s = (secs_to_min < 2) ? (double)secs_to_min : 2.0;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, wait_s, false);
        if (g_stop) break;

        char prev_clock[24];
        int prev_dark = g_dark_mode;
        pthread_mutex_lock(&g_lock);
        strncpy(prev_clock, g_clock_str, sizeof(prev_clock));
        pthread_mutex_unlock(&g_lock);

        sui_refresh_clock_only();
        int cur_dark = sui_read_dark_mode_pref();
        int need_render = (strcmp(prev_clock, g_clock_str) != 0);
        if (cur_dark != prev_dark) {
            pthread_mutex_lock(&g_lock);
            g_dark_mode = cur_dark;
            pthread_mutex_unlock(&g_lock);
            need_render = 1;
        }

        time_t now2 = time(NULL);
        if (now2 - last_net_poll >= 10) {
            last_net_poll = now2;
            int prev_net = g_net_up, prev_wifi = g_wifi_up;
            sui_refresh_system_status(0);
            if (prev_net != g_net_up || prev_wifi != g_wifi_up)
                need_render = 1;
        }

        if (need_render) {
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
    }

    if (hid != NULL) CFRelease(hid);
    if (g_submenu_wid != 0) SLSOrderWindow(g_cid, g_submenu_wid, kCGSOrderOut, 0);
    if (g_submenu_surf) CFRelease(g_submenu_surf);
    if (g_menu_wid != 0) SLSOrderWindow(g_cid, g_menu_wid, kCGSOrderOut, 0);
    if (g_menu_surf) CFRelease(g_menu_surf);
    if (g_pop_wid != 0) SLSOrderWindow(g_cid, g_pop_wid, kCGSOrderOut, 0);
    if (g_pop_surf) CFRelease(g_pop_surf);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderOut, 0);
    if (g_surf) CFRelease(g_surf);
    if (g_dead_port != MACH_PORT_NULL) mach_port_destroy(mach_task_self(), g_dead_port);
    return 0;
}
