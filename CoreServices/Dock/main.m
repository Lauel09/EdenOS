/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/Dock/main.m -- macOS-Grade EdenOS /System/Library/CoreServices/Dock.app
 *
 * Built directly on Foundation + CoreFoundation + CoreGraphics + SkyLight +
 * IOSurface + LaunchServices (LSCopyIconForBundleURLWithInfo) + IOKit HID.
 *
 * Features (P7-T8):
 *  - High-resolution app icons via LaunchServices 4-tier icon cache
 *    (Assets.car -> CFBundleIconFile .icns -> fallback .icns -> generic),
 *    rendered with bilinear scaling and soft drop shadows.
 *  - Appearance-aware frosted Light/Dark glass shelf with specular top rim,
 *    synced live with AppleInterfaceStyle + AppleInterfaceThemeChangedNotification.
 *  - Vertical separators between pinned apps, transient running apps, and
 *    minimized windows / Applications stack.
 *  - Smooth parabolic hover magnification around cursor + centered floating
 *    app-name pill tooltip above hovered tile.
 *  - Live running-app indicator dots & automatic transient tiles for unpinned
 *    running apps (with immediate cleanup on quit / SIGKILL).
 *  - Animated vertical launch bounce on app launch (stops when window appears
 *    or after bounded timeout).
 *  - Interactive Right-Click / Ctrl-Click context menu (Open/Show, Options ->
 *    Keep in Dock / Remove from Dock persisted to ~/Library/Preferences/com.apple.dock.plist,
 *    and Quit via SIGTERM).
 *  - Interactive /Applications stack tile on the right side of the Dock that
 *    opens a grid popup enumerating /Applications .app bundles with high-res
 *    icons, click-to-launch, and outside-click / Esc dismissal.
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
#include <dirent.h>
#include <math.h>
#include <signal.h>
#include <time.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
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
#include "CoreServices/LaunchServices/LaunchServices.h"
#include "../SkyLightServer/CARenderProto.h"
#include "DockIPC.h"

#define DOCK_MAX_TILES      24
#define DOCK_MAX_PINNED     16
#define DOCK_MAX_STACK_APPS 16
#define DOCK_ICON_CACHE_SZ  32
#define DOCK_ICON_TEX_DIM   64

#define DOCK_TILE_BASE      44
#define DOCK_TILE_GAP       10
#define DOCK_PAD_X          16
#define DOCK_PILL_H         62
#define DOCK_HEIGHT         128
#define DOCK_PILL_Y         (DOCK_HEIGHT - DOCK_PILL_H - 6)
#define DOCK_MAG_RADIUS     112.0f
#define DOCK_MAG_BOOST      0.46f

#define CTX_MENU_W          216
#define CTX_ROW_H           26
#define CTX_PAD_Y           8
#define CTX_MAX_ITEMS       6

#define STACK_COLS          4
#define STACK_CELL_W        84
#define STACK_CELL_H        76
#define STACK_HEADER_H      30
#define STACK_PAD_X         14
#define STACK_PAD_Y         12
#define STACK_MAX_W         (STACK_PAD_X * 2 + STACK_COLS * STACK_CELL_W)
#define STACK_MAX_H         (STACK_HEADER_H + STACK_PAD_Y * 2 + 3 * STACK_CELL_H)

typedef enum dock_tile_kind {
    DOCK_TILE_PINNED = 0,
    DOCK_TILE_TRANSIENT = 1,
    DOCK_TILE_MINIMIZED = 2,
    DOCK_TILE_STACK_APPS = 3,
    DOCK_TILE_STACK_DOWNLOADS = 4
} dock_tile_kind_t;

typedef struct dock_tile {
    int  used;
    dock_tile_kind_t kind;
    int  is_pinned;
    int  is_minimized;
    int  is_running;
    uint32_t wid;
    pid_t pid;
    char name[64];
    char exec_name[64];
    char bundle_id[64];
    char app_path[256];
    char badge[DOCK_BADGE_MAX];
    int  base_x;    /* resting center x inside dock surface */
    int  local_x;   /* magnified center x inside dock surface */
    int  draw_size; /* magnified icon size in px */
    float scale;    /* current magnification factor (1.0 .. 1.46) */
    int  icon_src;  /* LSIconSourceKind */
    uint8_t cr, cg, cb;
} dock_tile_t;

typedef struct dock_icon_entry {
    int used;
    char path[256];
    int source_kind;
    uint64_t last_use;
    uint32_t pixels[DOCK_ICON_TEX_DIM * DOCK_ICON_TEX_DIM]; /* premul BGRA */
} dock_icon_entry_t;

typedef struct dock_ctx_item {
    int  action;
    int  enabled;
    int  is_sep;
    char label[48];
    int  y0, y1;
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
    char app_path[256];
    int  icon_src;
    uint8_t cr, cg, cb;
} dock_stack_app_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static dock_tile_t g_tiles[DOCK_MAX_TILES];
static int g_tile_count = 0;
static volatile sig_atomic_t g_stop = 0;

/* Pinned app paths (loaded from / persisted to ~/Library/Preferences/com.apple.dock.plist) */
static char g_pinned_paths[DOCK_MAX_PINNED][256];
static int  g_pinned_count = 0;
static int  g_prefs_loaded = 0;

/* Rasterized LaunchServices icon cache */
static dock_icon_entry_t g_icon_cache[DOCK_ICON_CACHE_SZ];
static uint64_t g_icon_clock = 0;

static mach_port_t g_carender = MACH_PORT_NULL;
static CGSConnectionID g_cid = 0;
static CGSWindowID g_wid = 0;
static IOSurfaceRef g_surf = NULL;

/* Floating Context Menu window */
static CGSWindowID g_ctx_wid = 0;
static IOSurfaceRef g_ctx_surf = NULL;
static int g_ctx_open = 0;
static int g_ctx_x = 0, g_ctx_y = 0, g_ctx_w = CTX_MENU_W, g_ctx_h = 128;
static int g_ctx_tile_idx = -1;
static dock_tile_t g_ctx_target;
static dock_ctx_item_t g_ctx_items[CTX_MAX_ITEMS];
static int g_ctx_item_count = 0;
static int g_ctx_hover_row = -1;

/* Floating Stack Popup window (/Applications or ~/Downloads) */
static CGSWindowID g_stack_wid = 0;
static IOSurfaceRef g_stack_surf = NULL;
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

static void on_sig(int sig) { (void)sig; g_stop = 1; }

static uint64_t dock_now_ms(void)
{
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

/* ---- Minimal 5x7 font & 2D drawing ---- */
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

static inline void put_px(uint8_t *base, size_t bpr, int w, int h,
                          int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (x < 0 || y < 0 || x >= w || y >= h || a == 0) return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
    if (a == 255) {
        row[x] = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    } else {
        uint32_t dst = row[x];
        uint32_t da = (dst >> 24) & 0xFFu;
        if (da == 0) {
            row[x] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        } else {
            uint32_t dr = (dst >> 16) & 0xFFu;
            uint32_t dg = (dst >> 8) & 0xFFu;
            uint32_t db = dst & 0xFFu;
            uint32_t ia = 255u - a;
            uint32_t oa = a + (da * ia) / 255u;
            uint32_t or_ = (r * a + dr * ia) / 255u;
            uint32_t og  = (g * a + dg * ia) / 255u;
            uint32_t ob  = (b * a + db * ia) / 255u;
            row[x] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
        }
    }
}

static void fill_rrect(uint8_t *base, size_t bpr, int w, int h,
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
                    float f = (float)rad + 0.5f - d;
                    if (f < 0.0f) f = 0.0f;
                    if (f > 1.0f) f = 1.0f;
                    pa = (uint8_t)((float)a * f);
                }
                put_px(base, bpr, w, h, rx + x, ry + y, r, g, b, pa);
            } else {
                put_px(base, bpr, w, h, rx + x, ry + y, r, g, b, a);
            }
        }
    }
}

static void fill_circle(uint8_t *base, size_t bpr, int w, int h,
                        int cx, int cy, float rad,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    int ir = (int)ceilf(rad) + 1;
    for (int y = cy - ir; y <= cy + ir; y++) {
        for (int x = cx - ir; x <= cx + ir; x++) {
            float d = sqrtf((float)((x - cx) * (x - cx) + (y - cy) * (y - cy)));
            if (d <= rad + 0.5f) {
                uint8_t pa = a;
                if (d > rad - 0.5f) {
                    float f = rad + 0.5f - d;
                    if (f < 0.0f) f = 0.0f;
                    if (f > 1.0f) f = 1.0f;
                    pa = (uint8_t)((float)a * f);
                }
                put_px(base, bpr, w, h, x, y, r, g, b, pa);
            }
        }
    }
}

static void draw_text(uint8_t *base, size_t bpr, int w, int h,
                      int x, int y, const char *s, int scale,
                      uint8_t r, uint8_t g, uint8_t b)
{
    if (!s || scale <= 0) return;
    int cx = x;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char ch = *p;
        if (ch < 32 || ch > 122) ch = '?';
        const uint8_t *rows = kFont[ch - 32];
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
                if (rows[row] & (1u << (4 - col))) {
                    for (int sy = 0; sy < scale; sy++)
                        for (int sx = 0; sx < scale; sx++)
                            put_px(base, bpr, w, h, cx + col * scale + sx, y + row * scale + sy, r, g, b, 255);
                }
            }
        }
        cx += 6 * scale;
    }
}

static int text_width_px(const char *s, int scale)
{
    return (s && scale > 0) ? (int)strlen(s) * 6 * scale : 0;
}

/* ---- Appearance / Theme Sync (AppleInterfaceStyle) ---- */

static int dock_read_dark_mode_pref(void)
{
    int dark = -1;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/var/root";
    char gpath[512];
    snprintf(gpath, sizeof(gpath), "%s/Library/Preferences/.GlobalPreferences.plist", home);
    NSDictionary *gp = [NSDictionary dictionaryWithContentsOfFile:[NSString stringWithUTF8String:gpath]];
    if (gp && [gp isKindOfClass:[NSDictionary class]]) {
        id style = [gp objectForKey:@"AppleInterfaceStyle"];
        if (style && [style isKindOfClass:[NSString class]]) {
            const char *s = [(NSString *)style UTF8String];
            dark = (s && strcasecmp(s, "Dark") == 0) ? 1 : 0;
        } else {
            dark = 0;
        }
    }
    [pool release];
    if (dark >= 0) return dark;

    dark = 0;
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

static void dock_theme_changed_cb(CFNotificationCenterRef center,
                                  void *observer,
                                  CFNotificationName name,
                                  const void *object,
                                  CFDictionaryRef userInfo)
{
    (void)center; (void)observer; (void)name; (void)object; (void)userInfo;
    int dark = dock_read_dark_mode_pref();
    pthread_mutex_lock(&g_lock);
    g_dark_mode = dark;
    dock_render_locked();
    if (g_ctx_open) dock_render_ctx_locked();
    if (g_stack_open) dock_render_stack_locked();
    pthread_mutex_unlock(&g_lock);
    fprintf(stderr, "DOCK: appearance updated dark=%d\n", dark);
}

/* ---- High-Res App Icons via LaunchServices (LSCopyIconForBundleURLWithInfo) ---- */

static dock_icon_entry_t *dock_load_icon_locked(const char *app_path)
{
    if (!app_path || app_path[0] == '\0') return NULL;
    g_icon_clock++;
    int empty_slot = -1;
    int lru_slot = 0;
    uint64_t lru_clock = UINT64_MAX;
    for (int i = 0; i < DOCK_ICON_CACHE_SZ; i++) {
        if (g_icon_cache[i].used && strcmp(g_icon_cache[i].path, app_path) == 0) {
            g_icon_cache[i].last_use = g_icon_clock;
            return &g_icon_cache[i];
        }
        if (!g_icon_cache[i].used && empty_slot < 0) empty_slot = i;
        if (g_icon_cache[i].used && g_icon_cache[i].last_use < lru_clock) {
            lru_clock = g_icon_cache[i].last_use;
            lru_slot = i;
        }
    }

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app_path, (CFIndex)strlen(app_path), true);
    if (!url) return NULL;

    LSIconResolveInfo info;
    memset(&info, 0, sizeof(info));
    CGImageRef cgImg = (CGImageRef)LSCopyIconForBundleURLWithInfo(url, 64.0, 2.0, &info);
    CFRelease(url);
    if (!cgImg) return NULL;

    int slot = (empty_slot >= 0) ? empty_slot : lru_slot;
    dock_icon_entry_t *e = &g_icon_cache[slot];
    memset(e, 0, sizeof(*e));

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = cs ? CGBitmapContextCreate(
        e->pixels, DOCK_ICON_TEX_DIM, DOCK_ICON_TEX_DIM, 8, DOCK_ICON_TEX_DIM * 4, cs,
        (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little)) : NULL;
    if (cs) CGColorSpaceRelease(cs);
    if (!ctx) {
        CGImageRelease(cgImg);
        return NULL;
    }

    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)DOCK_ICON_TEX_DIM, (CGFloat)DOCK_ICON_TEX_DIM), cgImg);
    CGContextRelease(ctx);
    CGImageRelease(cgImg);

    /* Verify rendered icon has non-empty alpha */
    int non_empty = 0;
    for (int i = 0; i < DOCK_ICON_TEX_DIM * DOCK_ICON_TEX_DIM; i++) {
        if ((e->pixels[i] >> 24) & 0xFFu) { non_empty = 1; break; }
    }
    if (!non_empty) return NULL;

    e->used = 1;
    strncpy(e->path, app_path, sizeof(e->path) - 1);
    e->source_kind = (int)info.sourceKind;
    e->last_use = g_icon_clock;
    return e;
}

static void dock_blit_icon_scaled(uint8_t *base, size_t bpr, int W, int H,
                                  const uint32_t *src, int sw, int sh,
                                  int dx0, int dy0, int dw, int dh)
{
    if (!src || dw <= 0 || dh <= 0) return;
    for (int y = 0; y < dh; y++) {
        float fy = ((float)y + 0.5f) * (float)sh / (float)dh - 0.5f;
        int y0 = (int)floorf(fy);
        int y1 = y0 + 1;
        float wy = fy - (float)y0;
        if (y0 < 0) y0 = 0;
        if (y1 >= sh) y1 = sh - 1;
        for (int x = 0; x < dw; x++) {
            float fx = ((float)x + 0.5f) * (float)sw / (float)dw - 0.5f;
            int x0 = (int)floorf(fx);
            int x1 = x0 + 1;
            float wx = fx - (float)x0;
            if (x0 < 0) x0 = 0;
            if (x1 >= sw) x1 = sw - 1;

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
            if (fa < 1.0f) continue;

            float fr = ((p00 >> 16) & 0xFFu) * w00 + ((p10 >> 16) & 0xFFu) * w10 +
                       ((p01 >> 16) & 0xFFu) * w01 + ((p11 >> 16) & 0xFFu) * w11;
            float fg = ((p00 >> 8)  & 0xFFu) * w00 + ((p10 >> 8)  & 0xFFu) * w10 +
                       ((p01 >> 8)  & 0xFFu) * w01 + ((p11 >> 8)  & 0xFFu) * w11;
            float fb = (p00 & 0xFFu) * w00 + (p10 & 0xFFu) * w10 +
                       (p01 & 0xFFu) * w01 + (p11 & 0xFFu) * w11;

            /* Un-premultiply for put_px straight-alpha blend */
            float inv = 255.0f / fa;
            int r = (int)(fr * inv + 0.5f);
            int g = (int)(fg * inv + 0.5f);
            int b = (int)(fb * inv + 0.5f);
            int a = (int)(fa + 0.5f);
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            if (a > 255) a = 255;
            put_px(base, bpr, W, H, dx0 + x, dy0 + y, (uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a);
        }
    }
}

/* ---- SkyLightServer IPC helpers ---- */

static IOSurfaceRef dock_create_surface(int w, int h)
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

static int dock_sls_set_surface(uint32_t wid, IOSurfaceRef surf)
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

static void dock_sls_set_attrs(uint32_t wid, uint32_t mask, int32_t level, uint32_t opaque)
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

static void dock_sls_flush(uint32_t wid, int w, int h)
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

static int dock_sls_win_list(ca_msg_win_list_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) return -1;
    ca_msg_win_list_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_LIST;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_list_rep_t rep; unsigned char raw[4096]; } rbuf;
        memset(&rbuf, 0, sizeof(rbuf));
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 1000, MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.header.msgh_id == CA_MSG_WIN_LIST + 100 && rbuf.rep.status == 0) {
            *out = rbuf.rep;
            rc = 0;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

static int dock_sls_activate(uint32_t wid, const char *title)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) return -1;
    ca_msg_win_activate_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_ACTIVATE;
    req.wid = wid;
    req.unminimize = 1;
    if (title) strncpy(req.title, title, CA_TITLE_MAX - 1);
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                 sizeof(req), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_activate_rep_t rep; unsigned char raw[128]; } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 1000, MACH_PORT_NULL) == KERN_SUCCESS)
            rc = rbuf.rep.status;
    }
    mach_port_destroy(mach_task_self(), reply);
    return rc;
}

/* ---- Process PID / Bundle Resolution via sysctl(KERN_PROC_ALL) ---- */

static pid_t dock_find_pid_for_app(const char *app_name, const char *exec_name,
                                   char *out_bundle_path, size_t out_sz)
{
    if (out_bundle_path && out_sz > 0) out_bundle_path[0] = '\0';
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t sz = 0;
    if (sysctl(mib, 3, NULL, &sz, NULL, 0) != 0 || sz == 0) return 0;
    sz += sz / 8 + sizeof(struct kinfo_proc) * 4;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(sz);
    if (!procs) return 0;
    if (sysctl(mib, 3, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return 0;
    }
    int count = (int)(sz / sizeof(struct kinfo_proc));
    pid_t my_pid = getpid();
    pid_t found = 0;

    for (int i = 0; i < count; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || p == my_pid) continue;
        const char *comm = procs[i].kp_proc.p_comm;
        if (!comm[0]) continue;

        int match = 0;
        if (exec_name && exec_name[0] && strcasecmp(comm, exec_name) == 0)
            match = 1;
        else if (app_name && app_name[0]) {
            size_t alen = strlen(app_name);
            size_t clen = strlen(comm);
            if (strcasecmp(comm, app_name) == 0 ||
                (clen >= 4 && strncasecmp(app_name, comm, clen) == 0) ||
                (alen >= 4 && strncasecmp(comm, app_name, alen) == 0))
                match = 1;
        }
        if (match) {
            found = p;
            if (out_bundle_path && out_sz > 0 && g_proc_pidpath_fn) {
                char pbuf[1024];
                memset(pbuf, 0, sizeof(pbuf));
                if (g_proc_pidpath_fn((int)p, pbuf, sizeof(pbuf)) > 0) {
                    char *cm = strstr(pbuf, ".app/Contents/");
                    if (cm) {
                        size_t blen = (size_t)(cm - pbuf) + 4;
                        if (blen < out_sz) {
                            memcpy(out_bundle_path, pbuf, blen);
                            out_bundle_path[blen] = '\0';
                        }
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

static void dock_prefs_path(char *buf, size_t sz)
{
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/var/root";
    snprintf(buf, sz, "%s/Library/Preferences/com.apple.dock.plist", home);
}

static void dock_save_prefs_locked(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    char ppath[512];
    dock_prefs_path(ppath, sizeof(ppath));

    /* Ensure ~/Library/Preferences exists */
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/var/root";
    char dir1[512], dir2[512];
    snprintf(dir1, sizeof(dir1), "%s/Library", home);
    snprintf(dir2, sizeof(dir2), "%s/Library/Preferences", home);
    mkdir(dir1, 0755);
    mkdir(dir2, 0755);

    NSMutableArray *arr = [NSMutableArray arrayWithCapacity:(NSUInteger)g_pinned_count];
    for (int i = 0; i < g_pinned_count; i++) {
        NSString *path = [NSString stringWithUTF8String:g_pinned_paths[i]];
        NSString *urlStr = [NSString stringWithFormat:@"file://%@", path];
        NSDictionary *fileData = [NSDictionary dictionaryWithObjectsAndKeys:
            urlStr, @"_CFURLString",
            [NSNumber numberWithInt:15], @"_CFURLStringType",
            nil];
        NSDictionary *tileData = [NSDictionary dictionaryWithObjectsAndKeys:
            fileData, @"file-data",
            [[path lastPathComponent] stringByDeletingPathExtension], @"file-label",
            nil];
        NSDictionary *entry = [NSDictionary dictionaryWithObjectsAndKeys:
            tileData, @"tile-data",
            @"file-tile", @"tile-type",
            nil];
        [arr addObject:entry];
    }
    NSDictionary *plist = [NSDictionary dictionaryWithObjectsAndKeys:
        arr, @"persistent-apps",
        [NSNumber numberWithBool:YES], @"magnification",
        [NSNumber numberWithInt:DOCK_TILE_BASE], @"tilesize",
        nil];
    NSString *nsPath = [NSString stringWithUTF8String:ppath];
    BOOL ok = [plist writeToFile:nsPath atomically:YES];
    fprintf(stderr, "DOCK: saved com.apple.dock.plist path=%s pins=%d ok=%d\n",
            ppath, g_pinned_count, (int)ok);
    [pool release];
}

static void dock_normalize_path(const char *in, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!in || !in[0]) return;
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

static void dock_add_pin_path_locked(const char *path)
{
    if (!path || !path[0] || g_pinned_count >= DOCK_MAX_PINNED) return;
    char norm[256];
    dock_normalize_path(path, norm, sizeof(norm));
    if (!norm[0]) return;
    for (int i = 0; i < g_pinned_count; i++) {
        if (strcmp(g_pinned_paths[i], norm) == 0) return;
    }
    strncpy(g_pinned_paths[g_pinned_count], norm, sizeof(g_pinned_paths[0]) - 1);
    g_pinned_paths[g_pinned_count][sizeof(g_pinned_paths[0]) - 1] = '\0';
    g_pinned_count++;
}

static int dock_remove_pin_path_locked(const char *path)
{
    if (!path || !path[0]) return 0;
    char norm[256];
    dock_normalize_path(path, norm, sizeof(norm));
    int removed = 0;
    for (int i = 0; i < g_pinned_count; ) {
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

static int cmp_cstr(const void *a, const void *b)
{
    return strcasecmp((const char *)a, (const char *)b);
}

static void dock_init_pinned_apps_locked(void)
{
    if (g_prefs_loaded) return;
    g_prefs_loaded = 1;
    g_pinned_count = 0;

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    char ppath[512];
    dock_prefs_path(ppath, sizeof(ppath));
    NSDictionary *plist = [NSDictionary dictionaryWithContentsOfFile:
        [NSString stringWithUTF8String:ppath]];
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
        /* Fresh boot default: Alacritty.app pinned first, then sorted /Applications bundles */
        if (access("/Applications/Alacritty.app", F_OK) == 0)
            dock_add_pin_path_locked("/Applications/Alacritty.app");

        char found[16][256];
        int nfound = 0;
        DIR *d = opendir("/Applications");
        if (d != NULL) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL && nfound < 16) {
                size_t len = strlen(de->d_name);
                if (len > 4 && strcmp(de->d_name + len - 4, ".app") == 0) {
                    snprintf(found[nfound], sizeof(found[0]), "/Applications/%s", de->d_name);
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

static void dock_color_for_name(const char *name, uint8_t *r, uint8_t *g, uint8_t *b)
{
    static const uint8_t pal[][3] = {
        { 38, 126, 232 },  /* Azure */
        { 238, 92, 74 },   /* Coral */
        { 46, 178, 114 },  /* Emerald */
        { 142, 86, 224 },  /* Violet */
        { 240, 156, 38 },  /* Amber */
        { 38, 168, 198 },  /* Teal */
    };
    unsigned h = 0;
    for (const char *p = name; p && *p; p++) h = h * 31u + (unsigned char)*p;
    const uint8_t *c = pal[h % 6];
    *r = c[0]; *g = c[1]; *b = c[2];
}

static const char *lookup_badge_locked(const char *bundle_id, const char *name)
{
    for (int i = 0; i < 16; i++) {
        if (!g_badges[i].used) continue;
        if ((bundle_id && bundle_id[0] && strcasecmp(g_badges[i].key, bundle_id) == 0) ||
            (name && name[0] && strcasecmp(g_badges[i].key, name) == 0))
            return g_badges[i].badge;
    }
    return "";
}

static void populate_tile_from_bundle(dock_tile_t *t, const char *app_path)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *nsPath = [NSString stringWithUTF8String:app_path];
    NSString *plistPath = [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"];
    NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];

    NSString *name = [info objectForKey:@"CFBundleDisplayName"];
    if (!name) name = [info objectForKey:@"CFBundleName"];
    if (!name) name = [[nsPath lastPathComponent] stringByDeletingPathExtension];
    NSString *bid = [info objectForKey:@"CFBundleIdentifier"];
    NSString *exe = [info objectForKey:@"CFBundleExecutable"];

    strncpy(t->name, [name UTF8String] ?: "App", sizeof(t->name) - 1);
    if (bid) strncpy(t->bundle_id, [bid UTF8String], sizeof(t->bundle_id) - 1);
    if (exe) strncpy(t->exec_name, [exe UTF8String], sizeof(t->exec_name) - 1);
    strncpy(t->app_path, app_path, sizeof(t->app_path) - 1);
    dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);
    [pool release];
}

static void dock_compute_layout_locked(void)
{
    /* Compute resting positions first */
    int total_rest = 0;
    int prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED) ? 0 :
                  (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1 : 2;
        if (prev_group != -1 && grp != prev_group)
            total_rest += 14; /* separator gap */
        prev_group = grp;
        total_rest += DOCK_TILE_BASE;
        if (i + 1 < g_tile_count) total_rest += DOCK_TILE_GAP;
    }
    int rx = (g_dock_w > total_rest + DOCK_PAD_X * 2) ? (g_dock_w - total_rest) / 2 : DOCK_PAD_X;
    prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED) ? 0 :
                  (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1 : 2;
        if (prev_group != -1 && grp != prev_group) rx += 14;
        prev_group = grp;
        g_tiles[i].base_x = rx + DOCK_TILE_BASE / 2;
        rx += DOCK_TILE_BASE + DOCK_TILE_GAP;
    }

    /* Parabolic hover magnification around g_hover_local_x */
    int total_mag = 0;
    prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        float sc = 1.0f;
        if (g_hover_active && g_hover_local_x >= 0) {
            float d = fabsf((float)(g_hover_local_x - g_tiles[i].base_x));
            if (d < DOCK_MAG_RADIUS) {
                float u = 1.0f - (d / DOCK_MAG_RADIUS);
                sc = 1.0f + DOCK_MAG_BOOST * (u * u);
            }
        }
        g_tiles[i].scale = sc;
        g_tiles[i].draw_size = (int)llroundf((float)DOCK_TILE_BASE * sc);

        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED) ? 0 :
                  (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1 : 2;
        if (prev_group != -1 && grp != prev_group) total_mag += 14;
        prev_group = grp;
        total_mag += g_tiles[i].draw_size;
        if (i + 1 < g_tile_count) total_mag += DOCK_TILE_GAP;
    }

    int x = (g_dock_w > total_mag + DOCK_PAD_X * 2) ? (g_dock_w - total_mag) / 2 : DOCK_PAD_X;
    prev_group = -1;
    for (int i = 0; i < g_tile_count; i++) {
        int grp = (g_tiles[i].kind == DOCK_TILE_PINNED) ? 0 :
                  (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1 : 2;
        if (prev_group != -1 && grp != prev_group) x += 14;
        prev_group = grp;
        g_tiles[i].local_x = x + g_tiles[i].draw_size / 2;
        x += g_tiles[i].draw_size + DOCK_TILE_GAP;
    }
}

static void dock_rebuild_tiles_locked(const ca_msg_win_list_rep_t *wl)
{
    dock_init_pinned_apps_locked();
    g_tile_count = 0;

    /* 1. Pinned apps (from com.apple.dock.plist or default Alacritty-first list) */
    for (int i = 0; i < g_pinned_count && g_tile_count < DOCK_MAX_TILES - 4; i++) {
        if (access(g_pinned_paths[i], F_OK) != 0) continue;
        dock_tile_t *t = &g_tiles[g_tile_count++];
        memset(t, 0, sizeof(*t));
        t->used = 1;
        t->kind = DOCK_TILE_PINNED;
        t->is_pinned = 1;
        populate_tile_from_bundle(t, g_pinned_paths[i]);
        dock_icon_entry_t *ic = dock_load_icon_locked(t->app_path);
        t->icon_src = ic ? ic->source_kind : 0;
    }

    /* 2. Match running windows from SkyLightServer -> mark pinned running or add transient */
    if (wl != NULL) {
        for (uint32_t i = 0; i < wl->count; i++) {
            const ca_win_info_t *wi = &wl->wins[i];
            if (wi->minimized) continue;
            int matched = 0;
            for (int j = 0; j < g_tile_count; j++) {
                if (g_tiles[j].kind != DOCK_TILE_PINNED && g_tiles[j].kind != DOCK_TILE_TRANSIENT)
                    continue;
                if (wi->title[0] &&
                    (strncasecmp(wi->title, g_tiles[j].name, strlen(g_tiles[j].name)) == 0 ||
                     strcasestr(wi->title, g_tiles[j].name) != NULL ||
                     (g_tiles[j].exec_name[0] && strcasestr(wi->title, g_tiles[j].exec_name) != NULL))) {
                    g_tiles[j].is_running = 1;
                    g_tiles[j].wid = wi->wid;
                    if (g_tiles[j].pid == 0)
                        g_tiles[j].pid = dock_find_pid_for_app(g_tiles[j].name, g_tiles[j].exec_name, NULL, 0);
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
                t->is_running = 1;
                t->wid = wi->wid;
                strncpy(t->name, wi->title[0] ? wi->title : "App", sizeof(t->name) - 1);
                dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);

                char bpath[256] = "";
                t->pid = dock_find_pid_for_app(t->name, NULL, bpath, sizeof(bpath));
                if (!bpath[0]) {
                    /* Fallback: check /Applications/<name>.app and /usr/local/share/<name>.app */
                    char cand[256];
                    snprintf(cand, sizeof(cand), "/Applications/%s.app", t->name);
                    if (access(cand, F_OK) == 0) {
                        strncpy(bpath, cand, sizeof(bpath) - 1);
                    } else {
                        snprintf(cand, sizeof(cand), "/usr/local/share/%s.app", t->name);
                        if (access(cand, F_OK) == 0)
                            strncpy(bpath, cand, sizeof(bpath) - 1);
                    }
                }
                if (bpath[0]) {
                    populate_tile_from_bundle(t, bpath);
                    dock_icon_entry_t *ic = dock_load_icon_locked(t->app_path);
                    t->icon_src = ic ? ic->source_kind : 0;
                }
            }
        }
    }

    /* 3. Minimized window tiles (right of divider) */
    if (wl != NULL) {
        for (uint32_t i = 0; i < wl->count && g_tile_count < DOCK_MAX_TILES - 2; i++) {
            const ca_win_info_t *wi = &wl->wins[i];
            if (!wi->minimized) continue;
            dock_tile_t *t = &g_tiles[g_tile_count++];
            memset(t, 0, sizeof(*t));
            t->used = 1;
            t->kind = DOCK_TILE_MINIMIZED;
            t->is_minimized = 1;
            t->is_running = 1;
            t->wid = wi->wid;
            strncpy(t->name, wi->title[0] ? wi->title : "Window", sizeof(t->name) - 1);
            t->cr = 104; t->cg = 118; t->cb = 138;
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
        st->cr = 52; st->cg = 148; st->cb = 242;
    }
    if (g_tile_count < DOCK_MAX_TILES) {
        const char *home = getenv("HOME");
        if (!home || !home[0]) home = "/var/root";
        dock_tile_t *dl = &g_tiles[g_tile_count++];
        memset(dl, 0, sizeof(*dl));
        dl->used = 1;
        dl->kind = DOCK_TILE_STACK_DOWNLOADS;
        dl->is_pinned = 1;
        strncpy(dl->name, "Downloads", sizeof(dl->name) - 1);
        snprintf(dl->app_path, sizeof(dl->app_path), "%s/Downloads", home);
        dl->cr = 62; dl->cg = 166; dl->cb = 244;
    }

    /* 5. Stop launch bounce cleanly once the launched app is running */
    if (g_bounce_active) {
        for (int i = 0; i < g_tile_count; i++) {
            if (g_tiles[i].is_running &&
                ((g_bounce_path[0] && strcmp(g_tiles[i].app_path, g_bounce_path) == 0) ||
                 (g_bounce_name[0] && strcasecmp(g_tiles[i].name, g_bounce_name) == 0))) {
                g_bounce_active = 0;
                g_bounce_offset_y = 0;
                fprintf(stderr, "DOCK: launch bounce complete app=%s (window appeared)\n", g_tiles[i].name);
                break;
            }
        }
    }

    /* 6. Clamp/reset stale hover, press, and context-menu state when tile set changes */
    if (!g_hover_active || g_hover_idx >= g_tile_count) {
        g_hover_idx = -1;
        if (!g_hover_active) g_hover_local_x = -1;
    }
    if (g_press_idx >= g_tile_count)
        g_press_idx = -1;
    if (g_ctx_open && (g_ctx_target.kind == DOCK_TILE_TRANSIENT || g_ctx_target.kind == DOCK_TILE_MINIMIZED)) {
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
        if (g_tiles[i].kind != DOCK_TILE_STACK_APPS && g_tiles[i].kind != DOCK_TILE_STACK_DOWNLOADS) {
            const char *b = lookup_badge_locked(g_tiles[i].bundle_id, g_tiles[i].name);
            strncpy(g_tiles[i].badge, b, DOCK_BADGE_MAX - 1);
        }
    }
    dock_compute_layout_locked();
}

static void dock_write_ready_file_locked(void)
{
    FILE *f = fopen("/tmp/dock.ready", "w");
    if (!f) return;
    int app_tile_count = 0;
    int stack_idx = -1;
    int downloads_idx = -1;
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == DOCK_TILE_STACK_APPS) stack_idx = i;
        else if (g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS) downloads_idx = i;
        else app_tile_count++;
    }
    fprintf(f, "ready=1 pid=%d x=%d y=%d w=%d h=%d tiles=%d dark=%d hover=%d bounce=%d ctx=%d stack=%d\n",
            (int)getpid(), g_dock_x, g_dock_y, g_dock_w, g_dock_h, app_tile_count,
            g_dark_mode, g_hover_idx, g_bounce_active, g_ctx_open, g_stack_open);
    int ti = 0;
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == DOCK_TILE_STACK_APPS || g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS) continue;
        fprintf(f, "tile[%d]=%s cx=%d cy=%d running=%d min=%d badge=%s pinned=%d scale=%.2f icon_src=%d pid=%d\n",
                ti++, g_tiles[i].name, g_dock_x + g_tiles[i].local_x,
                g_dock_y + DOCK_PILL_Y + DOCK_PILL_H / 2 - 2, g_tiles[i].is_running,
                g_tiles[i].is_minimized, g_tiles[i].badge, g_tiles[i].is_pinned,
                g_tiles[i].scale, g_tiles[i].icon_src, (int)g_tiles[i].pid);
    }
    if (stack_idx >= 0) {
        int apps_open = (g_stack_open && g_stack_kind == DOCK_TILE_STACK_APPS) ? 1 : 0;
        fprintf(f, "stack=Applications cx=%d cy=%d open=%d items=%d popup_x=%d popup_y=%d popup_w=%d popup_h=%d\n",
                g_dock_x + g_tiles[stack_idx].local_x,
                g_dock_y + DOCK_PILL_Y + DOCK_PILL_H / 2 - 2,
                apps_open, apps_open ? g_stack_app_count : 0,
                g_stack_x, g_stack_y, g_stack_w, g_stack_h);
    }
    if (downloads_idx >= 0) {
        int dl_open = (g_stack_open && g_stack_kind == DOCK_TILE_STACK_DOWNLOADS) ? 1 : 0;
        fprintf(f, "stack_downloads=Downloads cx=%d cy=%d open=%d items=%d popup_x=%d popup_y=%d popup_w=%d popup_h=%d\n",
                g_dock_x + g_tiles[downloads_idx].local_x,
                g_dock_y + DOCK_PILL_Y + DOCK_PILL_H / 2 - 2,
                dl_open, dl_open ? g_stack_app_count : 0,
                g_stack_x, g_stack_y, g_stack_w, g_stack_h);
    }
    if (g_hover_idx >= 0 && g_hover_idx < g_tile_count) {
        fprintf(f, "tooltip visible=1 text=%s scale=%.2f\n",
                g_tiles[g_hover_idx].name, g_tiles[g_hover_idx].scale);
    }
    if (g_ctx_open) {
        fprintf(f, "ctx_menu open=1 tile=%s x=%d y=%d w=%d h=%d items=%d\n",
                g_ctx_target.name, g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h, g_ctx_item_count);
        for (int i = 0; i < g_ctx_item_count; i++) {
            if (!g_ctx_items[i].is_sep) {
                fprintf(f, "ctx_item[%d]=%s action=%d cx=%d cy=%d\n",
                        i, g_ctx_items[i].label, g_ctx_items[i].action,
                        g_ctx_x + g_ctx_w / 2,
                        g_ctx_y + (g_ctx_items[i].y0 + g_ctx_items[i].y1) / 2);
            }
        }
    }
    fclose(f);
}

/* ---- Icon Rendering ---- */

static void dock_draw_stack_folder_icon(uint8_t *base, size_t bpr, int W, int H,
                                        int tx, int ty, int sz, int pressed,
                                        const char *emblem)
{
    int rad = sz / 5;
    /* Drop shadow */
    fill_rrect(base, bpr, W, H, tx + 1, ty + 3, sz - 2, sz - 1, rad, 6, 10, 22, 82);
    /* Back folder tab */
    fill_rrect(base, bpr, W, H, tx + 2, ty + 3, sz / 2, sz / 3, 5, 58, 138, 226, 255);
    /* Back folder body */
    fill_rrect(base, bpr, W, H, tx + 1, ty + 8, sz - 2, sz - 9, rad - 1, 64, 152, 240, 255);
    /* Mini stacked app cards peeking out */
    fill_rrect(base, bpr, W, H, tx + 6, ty + 11, sz - 12, 8, 3, 244, 248, 255, 220);
    /* Front folder flap */
    fill_rrect(base, bpr, W, H, tx + 1, ty + 15, sz - 2, sz - 16, rad - 1, 92, 180, 252, 255);
    /* Subtle top specular sheen on front flap */
    fill_rrect(base, bpr, W, H, tx + 3, ty + 16, sz - 6, 5, 2, 255, 255, 255, 72);
    /* Crisp stack emblem ('A' for Applications, 'D' for Downloads) */
    const char *lbl = (emblem && emblem[0]) ? emblem : "A";
    int sc = (sz >= 54) ? 2 : 1;
    int tw = text_width_px(lbl, sc);
    int th = 7 * sc;
    draw_text(base, bpr, W, H, tx + (sz - tw) / 2, ty + 16 + (sz - 17 - th) / 2, lbl, sc, 255, 255, 255);
    if (pressed)
        fill_rrect(base, bpr, W, H, tx, ty + 3, sz, sz - 3, rad, 10, 16, 28, 72);
}

static void dock_draw_tile_icon_locked(uint8_t *base, size_t bpr, int W, int H,
                                       const dock_tile_t *t, int tx, int ty, int sz, int pressed)
{
    if (t->kind == DOCK_TILE_STACK_APPS || t->kind == DOCK_TILE_STACK_DOWNLOADS) {
        dock_draw_stack_folder_icon(base, bpr, W, H, tx, ty, sz, pressed,
                                    t->kind == DOCK_TILE_STACK_DOWNLOADS ? "D" : "A");
        return;
    }

    int rad = sz / 4;
    /* Subtle drop shadow under icon */
    fill_rrect(base, bpr, W, H, tx + 1, ty + 3, sz - 2, sz - 1, rad, 6, 10, 22, 80);

    /* Primary path: high-res LaunchServices cached icon (Assets.car / .icns / generic) */
    dock_icon_entry_t *ic = t->app_path[0] ? dock_load_icon_locked(t->app_path) : NULL;
    if (ic != NULL) {
        dock_blit_icon_scaled(base, bpr, W, H, ic->pixels, DOCK_ICON_TEX_DIM, DOCK_ICON_TEX_DIM,
                              tx, ty, sz, sz);
    } else {
        /* Fallback glossy squircle for non-bundle windows */
        fill_rrect(base, bpr, W, H, tx, ty, sz, sz, rad, t->cr, t->cg, t->cb, 255);
        fill_rrect(base, bpr, W, H, tx + 2, ty + 2, sz - 4, sz / 2 - 2, rad - 2, 255, 255, 255, 52);
        char mono[3] = { t->name[0] ? t->name[0] : 'A', t->name[1] ? t->name[1] : '\0', '\0' };
        int sc = (sz >= 54) ? 2 : 2;
        int tw = text_width_px(mono, sc);
        draw_text(base, bpr, W, H, tx + (sz - tw) / 2, ty + (sz - 7 * sc) / 2, mono, sc, 255, 255, 255);
    }

    if (pressed)
        fill_rrect(base, bpr, W, H, tx, ty, sz, sz, rad, 10, 16, 28, 76);
}

static void dock_render_locked(void)
{
    if (!g_surf) return;
    dock_compute_layout_locked();

    if (IOSurfaceLock(g_surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_surf);
    int W = g_dock_w, H = g_dock_h;

    memset(base, 0, bpr * (size_t)H);

    /* Compute tight glass shelf pill around tiles */
    int pill_y = DOCK_PILL_Y;
    int pill_h = DOCK_PILL_H;
    int pill_x = 6;
    int pill_w = W - 12;
    if (g_tile_count > 0) {
        int left_edge = g_tiles[0].local_x - g_tiles[0].draw_size / 2 - DOCK_PAD_X;
        int right_edge = g_tiles[g_tile_count - 1].local_x + g_tiles[g_tile_count - 1].draw_size / 2 + DOCK_PAD_X;
        if (left_edge < 6) left_edge = 6;
        if (right_edge > W - 6) right_edge = W - 6;
        if (right_edge - left_edge >= 120) {
            pill_x = left_edge;
            pill_w = right_edge - left_edge;
        }
    }

    /* Soft floating drop shadow under Dock shelf */
    fill_rrect(base, bpr, W, H, pill_x - 2, pill_y + 3, pill_w + 4, pill_h + 2, 20, 4, 8, 18, g_dark_mode ? 96 : 52);
    fill_rrect(base, bpr, W, H, pill_x,     pill_y + 1, pill_w,     pill_h + 1, 18, 6, 10, 22, g_dark_mode ? 84 : 46);

    /* Appearance-aware frosted glass shelf */
    if (g_dark_mode) {
        /* Dark Mode: deep obsidian glass + subtle top specular rim */
        fill_rrect(base, bpr, W, H, pill_x,     pill_y,     pill_w,     pill_h,     18, 255, 255, 255, 68);
        fill_rrect(base, bpr, W, H, pill_x + 1, pill_y + 1, pill_w - 2, pill_h - 2, 17, 30, 34, 44, 218);
        fill_rrect(base, bpr, W, H, pill_x + 2, pill_y + 2, pill_w - 4, pill_h / 2 - 2, 15, 255, 255, 255, 22);
    } else {
        /* Light Mode: frosted pearlescent glass + crisp specular highlight */
        fill_rrect(base, bpr, W, H, pill_x,     pill_y,     pill_w,     pill_h,     18, 255, 255, 255, 198);
        fill_rrect(base, bpr, W, H, pill_x + 1, pill_y + 1, pill_w - 2, pill_h - 2, 17, 236, 243, 252, 204);
        fill_rrect(base, bpr, W, H, pill_x + 2, pill_y + 2, pill_w - 4, pill_h / 2 - 2, 15, 255, 255, 255, 64);
    }

    int prev_group = -1;
    int baseline_y = pill_y + pill_h - 11; /* bottom of resting icons above running dots */

    for (int i = 0; i < g_tile_count; i++) {
        dock_tile_t *t = &g_tiles[i];
        int grp = (t->kind == DOCK_TILE_PINNED) ? 0 :
                  (t->kind == DOCK_TILE_TRANSIENT) ? 1 : 2;
        int sz = t->draw_size;
        int tx = t->local_x - sz / 2;

        /* Vertical separator between pinned, transient running, and stacks/minimized */
        if (prev_group != -1 && grp != prev_group) {
            int sx = tx - 8;
            if (g_dark_mode)
                fill_rrect(base, bpr, W, H, sx, pill_y + 11, 2, pill_h - 22, 1, 255, 255, 255, 76);
            else
                fill_rrect(base, bpr, W, H, sx, pill_y + 11, 2, pill_h - 22, 1, 88, 106, 134, 150);
        }
        prev_group = grp;

        int hovered = (i == g_hover_idx);
        int pressed = (i == g_press_idx);
        int bounce_y = 0;
        if (g_bounce_active &&
            ((g_bounce_path[0] && strcmp(t->app_path, g_bounce_path) == 0) ||
             (g_bounce_name[0] && strcasecmp(t->name, g_bounce_name) == 0))) {
            bounce_y = g_bounce_offset_y;
        }

        int ty = baseline_y - sz + (pressed ? 2 : 0) + bounce_y;
        if (ty < 24) ty = 24;

        /* Subtle hover glow halo */
        if (hovered) {
            fill_rrect(base, bpr, W, H, tx - 3, ty - 3, sz + 6, sz + 6, sz / 4 + 2,
                       255, 255, 255, g_dark_mode ? 54 : 112);
        }

        dock_draw_tile_icon_locked(base, bpr, W, H, t, tx, ty, sz, pressed);

        /* Crisp running-indicator dot below active apps */
        if (t->is_running && t->kind != DOCK_TILE_STACK_APPS) {
            if (g_dark_mode)
                fill_circle(base, bpr, W, H, t->local_x, pill_y + pill_h - 5, 2.4f, 236, 242, 252, 245);
            else
                fill_circle(base, bpr, W, H, t->local_x, pill_y + pill_h - 5, 2.4f, 26, 36, 54, 240);
        }

        /* Red NSDockTile notification badge pill (top-right) */
        if (t->badge[0] != '\0') {
            int blen = (int)strlen(t->badge);
            int bw = blen * 6 + 8;
            if (bw < 16) bw = 16;
            int bx = tx + sz - bw + 4;
            int by = ty - 4;
            fill_rrect(base, bpr, W, H, bx, by, bw, 15, 7, 236, 48, 48, 255);
            draw_text(base, bpr, W, H, bx + 4, by + 4, t->badge, 1, 255, 255, 255);
        }

        /* Centered floating pill tooltip above hovered tile */
        if (hovered && t->name[0] != '\0' && !g_ctx_open) {
            int lw = text_width_px(t->name, 1) + 18;
            int lx = t->local_x - lw / 2;
            if (lx < 4) lx = 4;
            if (lx + lw > W - 4) lx = W - 4 - lw;
            int ly = ty - 25;
            if (ly < 2) ly = 2;

            if (g_dark_mode) {
                fill_rrect(base, bpr, W, H, lx,     ly,     lw,     19, 9, 255, 255, 255, 74);
                fill_rrect(base, bpr, W, H, lx + 1, ly + 1, lw - 2, 17, 8, 34, 38, 48, 242);
                draw_text(base, bpr, W, H, lx + 9, ly + 6, t->name, 1, 246, 248, 252);
            } else {
                fill_rrect(base, bpr, W, H, lx,     ly,     lw,     19, 9, 180, 192, 210, 210);
                fill_rrect(base, bpr, W, H, lx + 1, ly + 1, lw - 2, 17, 8, 246, 249, 254, 244);
                draw_text(base, bpr, W, H, lx + 9, ly + 6, t->name, 1, 24, 30, 44);
            }
            /* Small downward pointer nib centered on tile */
            int px = t->local_x;
            for (int r = 0; r < 4; r++) {
                for (int dx = -(3 - r); dx <= (3 - r); dx++) {
                    if (g_dark_mode)
                        put_px(base, bpr, W, H, px + dx, ly + 19 + r, 34, 38, 48, 238);
                    else
                        put_px(base, bpr, W, H, px + dx, ly + 19 + r, 246, 249, 254, 240);
                }
            }
        }
    }

    IOSurfaceUnlock(g_surf, 0, NULL);
    dock_sls_flush(g_wid, W, H);
    dock_write_ready_file_locked();
}

/* ---- Right-Click Context Menu Rendering & Actions ---- */

static void dock_render_ctx_locked(void)
{
    if (!g_ctx_surf || g_ctx_wid == 0 || !g_ctx_open) return;
    if (IOSurfaceLock(g_ctx_surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_ctx_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_ctx_surf);
    int W = g_ctx_w, H = g_ctx_h;
    memset(base, 0, bpr * (size_t)H);

    uint8_t bg_r = g_dark_mode ? 36  : 248;
    uint8_t bg_g = g_dark_mode ? 40  : 250;
    uint8_t bg_b = g_dark_mode ? 50  : 254;
    uint8_t bd_r = g_dark_mode ? 88  : 186;
    uint8_t bd_g = g_dark_mode ? 94  : 196;
    uint8_t bd_b = g_dark_mode ? 108 : 212;
    uint8_t fg_r = g_dark_mode ? 242 : 22;
    uint8_t fg_g = g_dark_mode ? 245 : 28;
    uint8_t fg_b = g_dark_mode ? 250 : 40;
    uint8_t dim_r = g_dark_mode ? 120 : 148;
    uint8_t dim_g = g_dark_mode ? 126 : 156;
    uint8_t dim_b = g_dark_mode ? 138 : 170;

    fill_rrect(base, bpr, W, H, 0, 0, W, H, 10, bd_r, bd_g, bd_b, 230);
    fill_rrect(base, bpr, W, H, 1, 1, W - 2, H - 2, 9, bg_r, bg_g, bg_b, 246);

    for (int i = 0; i < g_ctx_item_count; i++) {
        dock_ctx_item_t *it = &g_ctx_items[i];
        if (it->is_sep) {
            int sy = (it->y0 + it->y1) / 2;
            fill_rrect(base, bpr, W, H, 10, sy, W - 20, 1, 0, bd_r, bd_g, bd_b, 160);
            continue;
        }
        int hov = (i == g_ctx_hover_row && it->enabled);
        if (hov) {
            fill_rrect(base, bpr, W, H, 6, it->y0 + 1, W - 12, (it->y1 - it->y0) - 2, 5, 42, 132, 244, 245);
        }
        uint8_t tr = hov ? 255 : (it->enabled ? fg_r : dim_r);
        uint8_t tg = hov ? 255 : (it->enabled ? fg_g : dim_g);
        uint8_t tb = hov ? 255 : (it->enabled ? fg_b : dim_b);
        draw_text(base, bpr, W, H, 14, it->y0 + (it->y1 - it->y0 - 7) / 2, it->label, 1, tr, tg, tb);
    }

    IOSurfaceUnlock(g_ctx_surf, 0, NULL);
    dock_sls_flush(g_ctx_wid, W, H);
    dock_write_ready_file_locked();
}

static void dock_close_ctx_locked(void)
{
    if (!g_ctx_open) return;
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

static void dock_open_ctx_locked(int tile_idx)
{
    if (tile_idx < 0 || tile_idx >= g_tile_count || g_ctx_wid == 0 || !g_ctx_surf) return;
    if (g_tiles[tile_idx].kind == DOCK_TILE_STACK_APPS ||
        g_tiles[tile_idx].kind == DOCK_TILE_STACK_DOWNLOADS) return;
    dock_close_stack_locked();

    g_ctx_tile_idx = tile_idx;
    g_ctx_target = g_tiles[tile_idx];
    g_ctx_item_count = 0;
    g_ctx_hover_row = -1;

    int y = CTX_PAD_Y;
    /* Row 0: Open or Show */
    dock_ctx_item_t *it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_OPEN_OR_SHOW;
    it->enabled = 1;
    snprintf(it->label, sizeof(it->label), "%s", g_ctx_target.is_running ? "Show" : "Open");
    it->y0 = y; it->y1 = y + CTX_ROW_H; y += CTX_ROW_H;

    /* Separator */
    it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->is_sep = 1;
    it->y0 = y; it->y1 = y + 8; y += 8;

    /* Options -> Keep in Dock / Remove from Dock */
    it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    if (g_ctx_target.is_pinned) {
        it->action = CTX_ACT_REMOVE_FROM_DOCK;
        it->enabled = (g_ctx_target.app_path[0] != '\0');
        snprintf(it->label, sizeof(it->label), "Options: Remove from Dock");
    } else {
        it->action = CTX_ACT_KEEP_IN_DOCK;
        it->enabled = (g_ctx_target.app_path[0] != '\0');
        snprintf(it->label, sizeof(it->label), "Options: Keep in Dock");
    }
    it->y0 = y; it->y1 = y + CTX_ROW_H; y += CTX_ROW_H;

    /* Quit (when running) */
    if (g_ctx_target.is_running) {
        it = &g_ctx_items[g_ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->is_sep = 1;
        it->y0 = y; it->y1 = y + 8; y += 8;

        it = &g_ctx_items[g_ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->action = CTX_ACT_QUIT;
        it->enabled = 1;
        snprintf(it->label, sizeof(it->label), "Quit");
        it->y0 = y; it->y1 = y + CTX_ROW_H; y += CTX_ROW_H;
    }

    g_ctx_h = y + CTX_PAD_Y;
    if (g_ctx_h > 160) g_ctx_h = 160;

    int anchor_x = g_dock_x + g_ctx_target.local_x;
    int px = anchor_x - g_ctx_w / 2;
    if (px < 8) px = 8;
    if (px + g_ctx_w > g_disp_w - 8) px = g_disp_w - g_ctx_w - 8;
    int py = g_dock_y + DOCK_PILL_Y - g_ctx_h - 10;
    if (py < CA_MENUBAR_HEIGHT + 8) py = CA_MENUBAR_HEIGHT + 8;
    g_ctx_x = px;
    g_ctx_y = py;
    g_ctx_open = 1;

    CGPoint pt = CGPointMake((CGFloat)g_ctx_x, (CGFloat)g_ctx_y);
    SLSMoveWindow(g_cid, g_ctx_wid, &pt);
    dock_render_ctx_locked();
    SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderAbove, 0);
    dock_render_locked();
    fprintf(stderr, "DOCK: context menu opened tile=%s rect=(%d,%d %dx%d)\n",
            g_ctx_target.name, g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h);
}

/* ---- /Applications Stack Popup Rendering & Enumeration ---- */

static void dock_scan_applications_stack_locked(void)
{
    g_stack_app_count = 0;
    char paths[DOCK_MAX_STACK_APPS][256];
    int n = 0;
    DIR *d = opendir("/Applications");
    if (d != NULL) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && n < DOCK_MAX_STACK_APPS) {
            size_t len = strlen(de->d_name);
            if (len > 4 && strcmp(de->d_name + len - 4, ".app") == 0) {
                snprintf(paths[n], sizeof(paths[0]), "/Applications/%s", de->d_name);
                n++;
            }
        }
        closedir(d);
    }
    if (n > 1)
        qsort(paths, (size_t)n, sizeof(paths[0]), cmp_cstr);

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    for (int i = 0; i < n && g_stack_app_count < 12; i++) {
        dock_stack_app_t *sa = &g_stack_apps[g_stack_app_count++];
        memset(sa, 0, sizeof(*sa));
        strncpy(sa->app_path, paths[i], sizeof(sa->app_path) - 1);
        NSString *nsPath = [NSString stringWithUTF8String:paths[i]];
        NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:
            [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"]];
        NSString *name = [info objectForKey:@"CFBundleDisplayName"];
        if (!name) name = [info objectForKey:@"CFBundleName"];
        if (!name) name = [[nsPath lastPathComponent] stringByDeletingPathExtension];
        strncpy(sa->name, [name UTF8String] ?: "App", sizeof(sa->name) - 1);
        dock_color_for_name(sa->name, &sa->cr, &sa->cg, &sa->cb);
        dock_icon_entry_t *ic = dock_load_icon_locked(sa->app_path);
        sa->icon_src = ic ? ic->source_kind : 0;
    }
    [pool release];
}

static void dock_scan_downloads_stack_locked(void)
{
    g_stack_app_count = 0;
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/var/root";
    char dl_dir[256];
    snprintf(dl_dir, sizeof(dl_dir), "%s/Downloads", home);

    char names[DOCK_MAX_STACK_APPS][128];
    int n = 0;
    DIR *d = opendir(dl_dir);
    if (d != NULL) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && n < DOCK_MAX_STACK_APPS) {
            if (de->d_name[0] == '.') continue;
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

static void dock_render_stack_locked(void)
{
    if (!g_stack_surf || g_stack_wid == 0 || !g_stack_open) return;
    if (IOSurfaceLock(g_stack_surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_stack_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_stack_surf);
    int W = STACK_MAX_W, H = STACK_MAX_H;
    memset(base, 0, bpr * (size_t)H);

    int rows = (g_stack_app_count + STACK_COLS - 1) / STACK_COLS;
    if (rows < 1) rows = 1;
    if (rows > 3) rows = 3;
    int box_h = STACK_HEADER_H + STACK_PAD_Y * 2 + rows * STACK_CELL_H;
    if (box_h > H) box_h = H;
    int box_y = H - box_h; /* anchor to bottom of popup window right above Dock */

    uint8_t bg_r = g_dark_mode ? 34  : 246;
    uint8_t bg_g = g_dark_mode ? 38  : 249;
    uint8_t bg_b = g_dark_mode ? 48  : 254;
    uint8_t bd_r = g_dark_mode ? 88  : 184;
    uint8_t bd_g = g_dark_mode ? 96  : 196;
    uint8_t bd_b = g_dark_mode ? 112 : 212;
    uint8_t fg_r = g_dark_mode ? 242 : 22;
    uint8_t fg_g = g_dark_mode ? 246 : 28;
    uint8_t fg_b = g_dark_mode ? 252 : 40;
    uint8_t sub_r = g_dark_mode ? 164 : 96;
    uint8_t sub_g = g_dark_mode ? 172 : 108;
    uint8_t sub_b = g_dark_mode ? 186 : 126;

    fill_rrect(base, bpr, W, H, 0, box_y, W, box_h, 14, bd_r, bd_g, bd_b, 224);
    fill_rrect(base, bpr, W, H, 1, box_y + 1, W - 2, box_h - 2, 13, bg_r, bg_g, bg_b, 244);

    /* Header */
    char hdr[64];
    const char *sname = (g_stack_kind == DOCK_TILE_STACK_DOWNLOADS) ? "Downloads" : "Applications";
    snprintf(hdr, sizeof(hdr), "%s (%d)", sname, g_stack_app_count);
    draw_text(base, bpr, W, H, STACK_PAD_X, box_y + 11, hdr, 1, fg_r, fg_g, fg_b);
    fill_rrect(base, bpr, W, H, STACK_PAD_X, box_y + STACK_HEADER_H - 2, W - STACK_PAD_X * 2, 1, 0, bd_r, bd_g, bd_b, 140);

    if (g_stack_app_count == 0) {
        const char *empty_msg = "Folder is empty";
        int ew = text_width_px(empty_msg, 1);
        draw_text(base, bpr, W, H, (W - ew) / 2, box_y + STACK_HEADER_H + STACK_PAD_Y + 26,
                  empty_msg, 1, sub_r, sub_g, sub_b);
    }

    for (int i = 0; i < g_stack_app_count; i++) {
        int col = i % STACK_COLS;
        int row = i / STACK_COLS;
        int cx0 = STACK_PAD_X + col * STACK_CELL_W;
        int cy0 = box_y + STACK_HEADER_H + STACK_PAD_Y + row * STACK_CELL_H;

        if (i == g_stack_hover_idx) {
            fill_rrect(base, bpr, W, H, cx0 + 2, cy0 + 2, STACK_CELL_W - 4, STACK_CELL_H - 4, 8,
                       42, 132, 244, g_dark_mode ? 96 : 64);
        }

        int isz = 44;
        int ix = cx0 + (STACK_CELL_W - isz) / 2;
        int iy = cy0 + 6;
        dock_icon_entry_t *ic = (g_stack_kind == DOCK_TILE_STACK_APPS || g_stack_apps[i].icon_src != 0)
            ? dock_load_icon_locked(g_stack_apps[i].app_path) : NULL;
        if (ic) {
            dock_blit_icon_scaled(base, bpr, W, H, ic->pixels, DOCK_ICON_TEX_DIM, DOCK_ICON_TEX_DIM,
                                  ix, iy, isz, isz);
        } else {
            fill_rrect(base, bpr, W, H, ix, iy, isz, isz, 10,
                       g_stack_apps[i].cr, g_stack_apps[i].cg, g_stack_apps[i].cb, 255);
        }

        /* Truncated centered label */
        char lbl[13];
        strncpy(lbl, g_stack_apps[i].name, 12);
        lbl[12] = '\0';
        int tw = text_width_px(lbl, 1);
        draw_text(base, bpr, W, H, cx0 + (STACK_CELL_W - tw) / 2, iy + isz + 8, lbl, 1,
                  (i == g_stack_hover_idx) ? fg_r : sub_r,
                  (i == g_stack_hover_idx) ? fg_g : sub_g,
                  (i == g_stack_hover_idx) ? fg_b : sub_b);
    }

    IOSurfaceUnlock(g_stack_surf, 0, NULL);
    dock_sls_flush(g_stack_wid, W, H);
    dock_write_ready_file_locked();
}

static void dock_close_stack_locked(void)
{
    if (!g_stack_open) return;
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

static void dock_open_stack_locked(dock_tile_kind_t kind)
{
    if (g_stack_wid == 0 || !g_stack_surf) return;
    dock_close_ctx_locked();
    g_stack_kind = kind;
    if (kind == DOCK_TILE_STACK_DOWNLOADS)
        dock_scan_downloads_stack_locked();
    else
        dock_scan_applications_stack_locked();

    /* Find stack tile center */
    int anchor_x = g_dock_x + g_dock_w - 40;
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == kind) {
            anchor_x = g_dock_x + g_tiles[i].local_x;
            break;
        }
    }
    int px = anchor_x - STACK_MAX_W / 2;
    if (px + STACK_MAX_W > g_disp_w - 8) px = g_disp_w - STACK_MAX_W - 8;
    if (px < 8) px = 8;
    int py = g_dock_y + DOCK_PILL_Y - STACK_MAX_H - 10;
    if (py < CA_MENUBAR_HEIGHT + 8) py = CA_MENUBAR_HEIGHT + 8;

    g_stack_x = px;
    g_stack_y = py;
    g_stack_w = STACK_MAX_W;
    g_stack_h = STACK_MAX_H;
    g_stack_hover_idx = -1;
    g_stack_open = 1;

    CGPoint pt = CGPointMake((CGFloat)g_stack_x, (CGFloat)g_stack_y);
    SLSMoveWindow(g_cid, g_stack_wid, &pt);
    dock_render_stack_locked();
    SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderAbove, 0);
    dock_render_locked();
    fprintf(stderr, "DOCK: %s stack popup opened count=%d rect=(%d,%d %dx%d)\n",
            kind == DOCK_TILE_STACK_DOWNLOADS ? "Downloads" : "Applications",
            g_stack_app_count, g_stack_x, g_stack_y, g_stack_w, g_stack_h);
}

/* ---- com.apple.dock.server Mach IPC Thread ---- */

static void *dock_ipc_thread(void *arg)
{
    mach_port_t svc = *(mach_port_t *)arg;
    unsigned char buf[1024];
    while (!g_stop) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                    0, sizeof(buf), svc, 500, MACH_PORT_NULL);
        if (kr == MACH_RCV_TIMED_OUT) continue;
        if (kr != KERN_SUCCESS) break;

        if (h->msgh_id == DOCK_MSG_SET_BADGE) {
            dock_msg_set_badge_req_t *req = (dock_msg_set_badge_req_t *)h;
            const char *key = req->bundle_id[0] ? req->bundle_id : req->app_name;
            pthread_mutex_lock(&g_lock);
            int slot = -1;
            for (int i = 0; i < 16; i++) {
                if (g_badges[i].used && strcasecmp(g_badges[i].key, key) == 0) {
                    slot = i; break;
                }
                if (!g_badges[i].used && slot < 0) slot = i;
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
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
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
            rep.dock_x = g_dock_x; rep.dock_y = g_dock_y;
            rep.dock_w = g_dock_w; rep.dock_h = g_dock_h;
            uint32_t out_n = 0;
            for (int i = 0; i < g_tile_count && out_n < 16; i++) {
                if (g_tiles[i].kind == DOCK_TILE_STACK_APPS ||
                    g_tiles[i].kind == DOCK_TILE_STACK_DOWNLOADS) continue;
                if (g_tiles[i].is_running) rep.running_count++;
                if (g_tiles[i].is_minimized) rep.minimized_count++;
                rep.tile_centers_x[out_n] = g_dock_x + g_tiles[i].local_x;
                strncpy(rep.tile_names[out_n], g_tiles[i].name, 31);
                strncpy(rep.tile_badges[out_n], g_tiles[i].badge, 15);
                out_n++;
            }
            rep.tile_count = out_n;
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }
    }
    return NULL;
}

/* ---- Pointer & Keyboard Input Routing ---- */

static uint32_t dock_combine_buttons(uint64_t sid, uint32_t mask)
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

static int dock_query_cursor(int *out_x, int *out_y)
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

static int dock_hit_tile_locked(int sx, int sy)
{
    if (sy < g_dock_y + DOCK_PILL_Y - 18 || sy >= g_dock_y + g_dock_h ||
        sx < g_dock_x || sx >= g_dock_x + g_dock_w)
        return -1;
    int lx = sx - g_dock_x;
    for (int i = 0; i < g_tile_count; i++) {
        int half = g_tiles[i].draw_size / 2 + 5;
        if (lx >= g_tiles[i].local_x - half && lx <= g_tiles[i].local_x + half)
            return i;
    }
    return -1;
}

static void *dock_action_worker(void *arg)
{
    dock_tile_t *chosen = (dock_tile_t *)arg;
    if (!chosen) return NULL;
    int did_activate = 0;
    if ((chosen->is_running || chosen->is_minimized) && chosen->wid != 0) {
        int rc = dock_sls_activate(chosen->wid, chosen->name);
        fprintf(stderr, "DOCK: click tile=%s activate wid=%u rc=%d\n", chosen->name, chosen->wid, rc);
        did_activate = 1;
    } else if (chosen->app_path[0] != '\0') {
        struct stat sb;
        Boolean is_dir = (stat(chosen->app_path, &sb) == 0 && S_ISDIR(sb.st_mode)) ? true : false;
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

static void dock_launch_tile_async(const dock_tile_t *src, int start_bounce)
{
    dock_tile_t *chosen = (dock_tile_t *)malloc(sizeof(dock_tile_t));
    if (!chosen) return;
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

static void dock_execute_ctx_action(int action, const dock_tile_t *target)
{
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
        pid_t pid = target->pid;
        if (pid <= 1)
            pid = dock_find_pid_for_app(target->name, target->exec_name, NULL, 0);
        if (pid > 1) {
            int krc = kill(pid, SIGTERM);
            fprintf(stderr, "DOCK: context menu Quit name=%s pid=%d rc=%d\n",
                    target->name, (int)pid, krc);
        } else {
            fprintf(stderr, "DOCK: context menu Quit name=%s pid=not_found\n", target->name);
        }
    }
}

static void dock_handle_left_click(int sx, int sy)
{
    /* 1. If context menu is open, handle item click or outside dismiss */
    int ctx_act = CTX_ACT_NONE;
    dock_tile_t ctx_tgt;
    memset(&ctx_tgt, 0, sizeof(ctx_tgt));
    int handled_ctx = 0;

    pthread_mutex_lock(&g_lock);
    if (g_ctx_open) {
        if (sx >= g_ctx_x && sx < g_ctx_x + g_ctx_w &&
            sy >= g_ctx_y && sy < g_ctx_y + g_ctx_h) {
            int ly = sy - g_ctx_y;
            for (int i = 0; i < g_ctx_item_count; i++) {
                if (!g_ctx_items[i].is_sep && g_ctx_items[i].enabled &&
                    ly >= g_ctx_items[i].y0 && ly < g_ctx_items[i].y1) {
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

    /* 2. If /Applications stack popup is open, handle app click or outside dismiss */
    dock_tile_t stack_launch;
    int do_stack_launch = 0;
    int handled_stack = 0;
    pthread_mutex_lock(&g_lock);
    if (g_stack_open) {
        int rows = (g_stack_app_count + STACK_COLS - 1) / STACK_COLS;
        if (rows < 1) rows = 1;
        if (rows > 3) rows = 3;
        int box_h = STACK_HEADER_H + STACK_PAD_Y * 2 + rows * STACK_CELL_H;
        int box_y = STACK_MAX_H - box_h;
        if (sx >= g_stack_x && sx < g_stack_x + g_stack_w &&
            sy >= g_stack_y + box_y && sy < g_stack_y + g_stack_h) {
            int lx = sx - g_stack_x - STACK_PAD_X;
            int ly = sy - (g_stack_y + box_y + STACK_HEADER_H + STACK_PAD_Y);
            if (lx >= 0 && ly >= 0) {
                int col = lx / STACK_CELL_W;
                int row = ly / STACK_CELL_H;
                int idx = row * STACK_COLS + col;
                if (col >= 0 && col < STACK_COLS && idx >= 0 && idx < g_stack_app_count) {
                    memset(&stack_launch, 0, sizeof(stack_launch));
                    strncpy(stack_launch.name, g_stack_apps[idx].name, sizeof(stack_launch.name) - 1);
                    strncpy(stack_launch.app_path, g_stack_apps[idx].app_path, sizeof(stack_launch.app_path) - 1);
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

static void dock_handle_right_click(int sx, int sy)
{
    pthread_mutex_lock(&g_lock);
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

static void dock_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event)
{
    (void)target; (void)refcon; (void)sender;
    if (!event) return;

    uint32_t etype = (uint32_t)IOHIDEventGetType(event);
    if (etype == kIOHIDEventTypeKeyboard) {
        int64_t usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        int64_t down  = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        if (usage == 0xE0) g_ctrl_left = (down != 0);
        else if (usage == 0xE4) g_ctrl_right = (down != 0);
        else if (usage == 0x29 && down != 0) {
            /* Escape key dismisses context menu and /Applications stack popup */
            pthread_mutex_lock(&g_lock);
            dock_close_ctx_locked();
            dock_close_stack_locked();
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

    uint32_t combined = dock_combine_buttons(sid, btn);
    int left_down  = (combined & 1u) && !(g_prev_btn & 1u);
    int left_up    = !(combined & 1u) && (g_prev_btn & 1u);
    int right_down = (combined & 2u) && !(g_prev_btn & 2u);
    g_prev_btn = combined;

    if (right_down || (left_down && (g_ctrl_left || g_ctrl_right))) {
        int qx = g_cur_x, qy = g_cur_y;
        if (dock_query_cursor(&qx, &qy) == 0) { g_cur_x = qx; g_cur_y = qy; }
        dock_handle_right_click(g_cur_x, g_cur_y);
        return;
    }
    if (left_down) {
        int qx = g_cur_x, qy = g_cur_y;
        if (dock_query_cursor(&qx, &qy) == 0) { g_cur_x = qx; g_cur_y = qy; }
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
        if (g_cur_x >= g_ctx_x && g_cur_x < g_ctx_x + g_ctx_w &&
            g_cur_y >= g_ctx_y && g_cur_y < g_ctx_y + g_ctx_h) {
            int ly = g_cur_y - g_ctx_y;
            for (int i = 0; i < g_ctx_item_count; i++) {
                if (!g_ctx_items[i].is_sep && g_ctx_items[i].enabled &&
                    ly >= g_ctx_items[i].y0 && ly < g_ctx_items[i].y1) {
                    nr = i; break;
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

    /* Hover tracking for /Applications Stack Popup */
    if (g_stack_open) {
        pthread_mutex_lock(&g_lock);
        int ns = -1;
        int rows = (g_stack_app_count + STACK_COLS - 1) / STACK_COLS;
        if (rows < 1) rows = 1;
        if (rows > 3) rows = 3;
        int box_h = STACK_HEADER_H + STACK_PAD_Y * 2 + rows * STACK_CELL_H;
        int box_y = STACK_MAX_H - box_h;
        if (g_cur_x >= g_stack_x && g_cur_x < g_stack_x + g_stack_w &&
            g_cur_y >= g_stack_y + box_y && g_cur_y < g_stack_y + g_stack_h) {
            int lx = g_cur_x - g_stack_x - STACK_PAD_X;
            int ly = g_cur_y - (g_stack_y + box_y + STACK_HEADER_H + STACK_PAD_Y);
            if (lx >= 0 && ly >= 0) {
                int col = lx / STACK_CELL_W;
                int row = ly / STACK_CELL_H;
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
    int in_band = (g_cur_y >= g_dock_y + DOCK_PILL_Y - 18 && g_cur_y < g_dock_y + g_dock_h &&
                   g_cur_x >= g_dock_x && g_cur_x < g_dock_x + g_dock_w);
    if (!g_hover_active && !in_band)
        return;

    pthread_mutex_lock(&g_lock);
    if (in_band) {
        int new_lx = g_cur_x - g_dock_x;
        int old_hover = g_hover_idx;
        int old_lx = g_hover_local_x;
        g_hover_active = 1;
        g_hover_local_x = new_lx;
        dock_compute_layout_locked();
        g_hover_idx = dock_hit_tile_locked(g_cur_x, g_cur_y);
        if (g_hover_idx != old_hover || abs(new_lx - old_lx) >= 2)
            dock_render_locked();
    } else if (g_hover_active) {
        g_hover_active = 0;
        g_hover_local_x = -1;
        g_hover_idx = -1;
        dock_render_locked();
    }
    pthread_mutex_unlock(&g_lock);
}

static uint32_t hash_win_list(const ca_msg_win_list_rep_t *wl)
{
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

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    g_proc_pidpath_fn = (int (*)(int, void *, uint32_t))dlsym(RTLD_DEFAULT, "proc_pidpath");

    for (int i = 0; i < 40 && !g_stop; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &g_carender) == KERN_SUCCESS &&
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
            fprintf(stderr, "DOCK: registered %s kr=%d port=%u\n", EDEN_DOCK_SERVICE_NAME, (int)kr, svc);
        }
    } else {
        fprintf(stderr, "DOCK: checked in %s port=%u\n", EDEN_DOCK_SERVICE_NAME, svc);
    }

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

    /* Generous centered Dock surface supporting magnification, bounce & tooltips */
    g_dock_w = (g_disp_w >= 860) ? 820 : (g_disp_w - 40);
    g_dock_h = DOCK_HEIGHT;
    g_dock_x = (g_disp_w - g_dock_w) / 2;
    g_dock_y = g_disp_h - g_dock_h - 4;

    g_cid = SLSMainConnectionID();
    CGRect localR = CGRectMake(0, 0, g_dock_w, g_dock_h);
    CGSRegionRef rgn = NULL;
    if (g_cid == 0 || SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn) return 1;
    if (SLSNewWindow(g_cid, 2, (float)g_dock_x, (float)g_dock_y, rgn, &g_wid) != kSLSErrorSuccess || g_wid == 0) {
        SLSReleaseRegion(rgn);
        return 1;
    }
    SLSReleaseRegion(rgn);

    g_surf = dock_create_surface(g_dock_w, g_dock_h);
    if (!g_surf || dock_sls_set_surface(g_wid, g_surf) != 0) return 1;
    dock_sls_set_attrs(g_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 20, 0);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderAbove, 0);
    (void)SLSSetDockRect(g_cid, CGRectMake(g_dock_x, g_dock_y + DOCK_PILL_Y, g_dock_w, DOCK_PILL_H));

    /* Reusable Context Menu floating window (ordered out until right-click) */
    {
        CGRect cr = CGRectMake(0, 0, CTX_MENU_W, 160);
        CGSRegionRef crgn = NULL;
        if (SLSNewRegionWithRect(&cr, &crgn) == kSLSErrorSuccess && crgn) {
            if (SLSNewWindow(g_cid, 2, 0.0f, 0.0f, crgn, &g_ctx_wid) == kSLSErrorSuccess && g_ctx_wid != 0) {
                g_ctx_surf = dock_create_surface(CTX_MENU_W, 160);
                if (g_ctx_surf && dock_sls_set_surface(g_ctx_wid, g_ctx_surf) == 0) {
                    dock_sls_set_attrs(g_ctx_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 28, 0);
                    SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
                }
            }
            SLSReleaseRegion(crgn);
        }
    }

    /* Reusable /Applications Stack floating popup window (ordered out until clicked) */
    {
        CGRect sr = CGRectMake(0, 0, STACK_MAX_W, STACK_MAX_H);
        CGSRegionRef srgn = NULL;
        if (SLSNewRegionWithRect(&sr, &srgn) == kSLSErrorSuccess && srgn) {
            if (SLSNewWindow(g_cid, 2, 0.0f, 0.0f, srgn, &g_stack_wid) == kSLSErrorSuccess && g_stack_wid != 0) {
                g_stack_surf = dock_create_surface(STACK_MAX_W, STACK_MAX_H);
                if (g_stack_surf && dock_sls_set_surface(g_stack_wid, g_stack_surf) == 0) {
                    dock_sls_set_attrs(g_stack_wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, 27, 0);
                    SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderOut, 0);
                }
            }
            SLSReleaseRegion(srgn);
        }
    }

    /* Observe live Light/Dark appearance changes */
    g_dark_mode = dock_read_dark_mode_pref();
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterAddObserver(
            dist, NULL, dock_theme_changed_cb,
            CFSTR("AppleInterfaceThemeChangedNotification"),
            NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    }

    pthread_mutex_lock(&g_lock);
    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    dock_sls_win_list(&wl);
    dock_rebuild_tiles_locked(&wl);
    dock_render_locked();
    pthread_mutex_unlock(&g_lock);

    fprintf(stderr, "DOCK: ready pid=%d rect=(%d,%d %dx%d) tiles=%d dark=%d\n",
            (int)getpid(), g_dock_x, g_dock_y, g_dock_w, g_dock_h, g_tile_count, g_dark_mode);

    pthread_t ipc_th;
    if (svc != MACH_PORT_NULL) {
        pthread_create(&ipc_th, NULL, dock_ipc_thread, &svc);
        pthread_detach(ipc_th);
    }

    IOHIDEventSystemClientRef hid = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (hid != NULL) {
        IOHIDEventSystemClientRegisterEventCallback(hid, dock_hid_cb, NULL, NULL);
        IOHIDEventSystemClientScheduleWithRunLoop(hid, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    }

    uint32_t last_wl_hash = hash_win_list(&wl);
    uint64_t last_poll_ms = dock_now_ms();
    while (!g_stop) {
        double slice = g_bounce_active ? 0.033 : 0.25;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, slice, false);
        if (g_stop) break;

        uint64_t now_ms = dock_now_ms();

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

        /* Poll SkyLight window list, cursor-hover sanity & AppleInterfaceStyle every ~220ms */
        if (now_ms - last_poll_ms >= 220) {
            last_poll_ms = now_ms;
            int cur_dark = dock_read_dark_mode_pref();
            int theme_changed = (cur_dark != g_dark_mode);

            /* Guard against stuck magnification or stale tooltip after rapid pointer sweeps */
            int hover_cleared = 0;
            if (g_hover_active && !g_ctx_open && !g_stack_open) {
                int qx = g_cur_x, qy = g_cur_y;
                if (dock_query_cursor(&qx, &qy) == 0) {
                    int in_band = (qy >= g_dock_y + DOCK_PILL_Y - 18 && qy < g_dock_y + g_dock_h &&
                                   qx >= g_dock_x && qx < g_dock_x + g_dock_w);
                    if (!in_band) {
                        pthread_mutex_lock(&g_lock);
                        g_hover_active = 0;
                        g_hover_local_x = -1;
                        g_hover_idx = -1;
                        hover_cleared = 1;
                        pthread_mutex_unlock(&g_lock);
                    }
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
                if (wl_ok) dock_rebuild_tiles_locked(&cur);
                dock_render_locked();
                if (g_ctx_open) dock_render_ctx_locked();
                if (g_stack_open) dock_render_stack_locked();
                pthread_mutex_unlock(&g_lock);
            }
        }
    }

    if (hid != NULL) CFRelease(hid);
    if (g_ctx_wid != 0) SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
    if (g_ctx_surf) CFRelease(g_ctx_surf);
    if (g_stack_wid != 0) SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderOut, 0);
    if (g_stack_surf) CFRelease(g_stack_surf);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderOut, 0);
    if (g_surf) CFRelease(g_surf);
    return 0;
}
