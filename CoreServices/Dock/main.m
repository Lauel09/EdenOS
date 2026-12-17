/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/Dock/main.m -- Modernized EdenOS /System/Library/CoreServices/Dock.app
 *
 * Built directly on AppKit/Foundation + SkyLight + IOSurface + LaunchServices
 * + IOHIDEventSystemClient (zero legacy WindowServer/GNUstep RPCs).
 *
 * Features:
 *  - Floating macOS-style frosted-glass bottom Dock (level 20).
 *  - Auto-discovers pinned apps (/Applications/Alacritty.app first if present,
 *    plus all /Applications/*.app bundles via Info.plist).
 *  - Polls SkyLightServer (CA_MSG_WIN_LIST) to show running-indicator dots
 *    under running apps, dynamic tiles for non-pinned running windows, and a
 *    vertical divider + minimized window tiles.
 *  - Clicking a non-running app tile launches it via LaunchServices (LSOpenCFURLRef).
 *  - Clicking a running or minimized tile focuses/unminimizes it via SkyLightServer
 *    (CA_MSG_WIN_ACTIVATE).
 *  - Hosts Mach service com.apple.dock.server for NSDockTile badge updates
 *    (DOCK_MSG_SET_BADGE) and diagnostics (DOCK_MSG_QUERY).
 */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <dirent.h>
#include <math.h>
#include <signal.h>
#include <pthread.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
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

#define DOCK_MAX_TILES   16
#define DOCK_TILE_SIZE   44
#define DOCK_TILE_GAP    12
#define DOCK_PAD_X       16
#define DOCK_PILL_Y      24
#define DOCK_PILL_H      62
#define DOCK_HEIGHT      90

typedef struct dock_tile {
    int  used;
    int  is_pinned;
    int  is_minimized;
    int  is_running;
    uint32_t wid;
    char name[64];
    char bundle_id[64];
    char app_path[256];
    char badge[DOCK_BADGE_MAX];
    int  local_x; /* center x inside dock surface */
    uint8_t cr, cg, cb;
} dock_tile_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static dock_tile_t g_tiles[DOCK_MAX_TILES];
static int g_tile_count = 0;
static volatile sig_atomic_t g_stop = 0;

static mach_port_t g_carender = MACH_PORT_NULL;
static CGSConnectionID g_cid = 0;
static CGSWindowID g_wid = 0;
static IOSurfaceRef g_surf = NULL;
static int g_disp_w = (int)CA_DEFAULT_DISP_WIDTH;
static int g_disp_h = (int)CA_DEFAULT_DISP_HEIGHT;
static int g_dock_x = 0, g_dock_y = 0, g_dock_w = 0, g_dock_h = DOCK_HEIGHT;
static int g_cur_x = 0, g_cur_y = 0;
static uint32_t g_prev_btn = 0;
static uint64_t g_btn_senders[4];
static uint32_t g_btn_masks[4];
static int g_btn_sender_count = 0;
static int g_hover_idx = -1;
static int g_press_idx = -1;

/* Persistent badge table keyed by bundle_id / app_name */
static struct {
    int used;
    char key[64];
    char badge[DOCK_BADGE_MAX];
} g_badges[16];

static void on_sig(int sig) { (void)sig; g_stop = 1; }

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
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
    if (a == 255) {
        row[x] = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    } else if (a > 0) {
        uint32_t dst = row[x];
        uint32_t dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF, da = (dst >> 24) & 0xFF;
        uint32_t ia = 255u - a;
        row[x] = ((a + (da * ia) / 255u) << 24) | (((r * a + dr * ia) / 255u) << 16) |
                 (((g * a + dg * ia) / 255u) << 8) | ((b * a + db * ia) / 255u);
    }
}

static void fill_rrect(uint8_t *base, size_t bpr, int w, int h,
                       int rx, int ry, int rw, int rh, int rad,
                       uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    for (int y = ry; y < ry + rh; y++) {
        for (int x = rx; x < rx + rw; x++) {
            int dx = 0, dy = 0;
            if (x < rx + rad) dx = (rx + rad) - x;
            else if (x >= rx + rw - rad) dx = x - (rx + rw - rad - 1);
            if (y < ry + rad) dy = (ry + rad) - y;
            else if (y >= ry + rh - rad) dy = y - (ry + rh - rad - 1);
            if (dx * dx + dy * dy <= rad * rad)
                put_px(base, bpr, w, h, x, y, r, g, b, a);
        }
    }
}

static void fill_circle(uint8_t *base, size_t bpr, int w, int h,
                        int cx, int cy, int rad,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    for (int y = cy - rad; y <= cy + rad; y++) {
        for (int x = cx - rad; x <= cx + rad; x++) {
            int dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= rad * rad)
                put_px(base, bpr, w, h, x, y, r, g, b, a);
        }
    }
}

static void draw_text(uint8_t *base, size_t bpr, int w, int h,
                      int x, int y, const char *s, int scale,
                      uint8_t r, uint8_t g, uint8_t b)
{
    if (!s) return;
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

/* ---- SkyLightServer IPC helpers ---- */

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

static void dock_sls_set_level(uint32_t wid, int32_t level)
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
    req.mask = CA_WIN_ATTR_LEVEL;
    req.level = level;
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

static void add_pinned_app_locked(const char *app_path)
{
    if (g_tile_count >= DOCK_MAX_TILES) return;
    for (int i = 0; i < g_tile_count; i++) {
        if (strcmp(g_tiles[i].app_path, app_path) == 0) return;
    }
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *nsPath = [NSString stringWithUTF8String:app_path];
    NSString *plistPath = [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"];
    NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];

    NSString *name = [info objectForKey:@"CFBundleDisplayName"];
    if (!name) name = [info objectForKey:@"CFBundleName"];
    if (!name) name = [[nsPath lastPathComponent] stringByDeletingPathExtension];
    NSString *bid = [info objectForKey:@"CFBundleIdentifier"];

    dock_tile_t *t = &g_tiles[g_tile_count++];
    memset(t, 0, sizeof(*t));
    t->used = 1;
    t->is_pinned = 1;
    strncpy(t->name, [name UTF8String] ?: "App", sizeof(t->name) - 1);
    if (bid) strncpy(t->bundle_id, [bid UTF8String], sizeof(t->bundle_id) - 1);
    strncpy(t->app_path, app_path, sizeof(t->app_path) - 1);
    dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);
    [pool release];
}

static void dock_rebuild_tiles_locked(const ca_msg_win_list_rep_t *wl)
{
    g_tile_count = 0;
    /* 1. Pin Alacritty.app first if present */
    if (access("/Applications/Alacritty.app", F_OK) == 0)
        add_pinned_app_locked("/Applications/Alacritty.app");

    /* 2. Discover remaining /Applications/*.app bundles */
    DIR *d = opendir("/Applications");
    if (d != NULL) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && g_tile_count < DOCK_MAX_TILES - 4) {
            size_t len = strlen(de->d_name);
            if (len > 4 && strcmp(de->d_name + len - 4, ".app") == 0) {
                char full[256];
                snprintf(full, sizeof(full), "/Applications/%s", de->d_name);
                add_pinned_app_locked(full);
            }
        }
        closedir(d);
    }

    /* 3. Match running & minimized windows from SkyLightServer */
    if (wl != NULL) {
        for (uint32_t i = 0; i < wl->count; i++) {
            const ca_win_info_t *wi = &wl->wins[i];
            if (wi->minimized) {
                if (g_tile_count < DOCK_MAX_TILES) {
                    dock_tile_t *t = &g_tiles[g_tile_count++];
                    memset(t, 0, sizeof(*t));
                    t->used = 1;
                    t->is_minimized = 1;
                    t->is_running = 1;
                    t->wid = wi->wid;
                    strncpy(t->name, wi->title[0] ? wi->title : "Window", sizeof(t->name) - 1);
                    t->cr = 104; t->cg = 118; t->cb = 138;
                }
                continue;
            }
            int matched = 0;
            for (int j = 0; j < g_tile_count; j++) {
                if (!g_tiles[j].is_pinned) continue;
                if (wi->title[0] && (strncasecmp(wi->title, g_tiles[j].name, strlen(g_tiles[j].name)) == 0 ||
                                     strcasestr(wi->title, g_tiles[j].name) != NULL)) {
                    g_tiles[j].is_running = 1;
                    g_tiles[j].wid = wi->wid;
                    matched = 1;
                    break;
                }
            }
            if (!matched && g_tile_count < DOCK_MAX_TILES) {
                dock_tile_t *t = &g_tiles[g_tile_count++];
                memset(t, 0, sizeof(*t));
                t->used = 1;
                t->is_running = 1;
                t->wid = wi->wid;
                strncpy(t->name, wi->title[0] ? wi->title : "App", sizeof(t->name) - 1);
                dock_color_for_name(t->name, &t->cr, &t->cg, &t->cb);
            }
        }
    }

    /* 4. Apply NSDockTile badges & compute horizontally centered tile layout */
    int total_w = 0;
    int has_min_div = 0;
    for (int i = 0; i < g_tile_count; i++) {
        const char *b = lookup_badge_locked(g_tiles[i].bundle_id, g_tiles[i].name);
        strncpy(g_tiles[i].badge, b, DOCK_BADGE_MAX - 1);
        if (g_tiles[i].is_minimized && !has_min_div) {
            has_min_div = 1;
            total_w += 12;
        }
        total_w += DOCK_TILE_SIZE;
        if (i + 1 < g_tile_count) total_w += DOCK_TILE_GAP;
    }
    int x = (g_dock_w > total_w + DOCK_PAD_X * 2) ? (g_dock_w - total_w) / 2 : DOCK_PAD_X;
    int saw_min = 0;
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].is_minimized && !saw_min) {
            saw_min = 1;
            x += 12; /* divider gap */
        }
        g_tiles[i].local_x = x + DOCK_TILE_SIZE / 2;
        x += DOCK_TILE_SIZE + DOCK_TILE_GAP;
    }
}

static void dock_write_ready_file_locked(void)
{
    FILE *f = fopen("/tmp/dock.ready", "w");
    if (!f) return;
    fprintf(f, "ready=1 pid=%d x=%d y=%d w=%d h=%d tiles=%d\n",
            (int)getpid(), g_dock_x, g_dock_y, g_dock_w, g_dock_h, g_tile_count);
    for (int i = 0; i < g_tile_count; i++) {
        fprintf(f, "tile[%d]=%s cx=%d cy=%d running=%d min=%d badge=%s\n",
                i, g_tiles[i].name, g_dock_x + g_tiles[i].local_x,
                g_dock_y + DOCK_PILL_Y + DOCK_PILL_H / 2 - 2, g_tiles[i].is_running,
                g_tiles[i].is_minimized, g_tiles[i].badge);
    }
    fclose(f);
}

static void dock_draw_tile_icon(uint8_t *base, size_t bpr, int W, int H,
                                const dock_tile_t *t, int tx, int ty, int pressed)
{
    int sz = DOCK_TILE_SIZE;
    /* Subtle drop shadow under icon */
    fill_rrect(base, bpr, W, H, tx + 1, ty + 3, sz - 2, sz - 1, 10, 8, 14, 28, 76);

    if (strcasecmp(t->name, "Alacritty") == 0 || strcasecmp(t->name, "Terminal") == 0) {
        /* Authentic macOS Terminal / Alacritty icon: dark slate glass + >_ prompt */
        fill_rrect(base, bpr, W, H, tx, ty, sz, sz, 11, 210, 218, 232, 235);
        fill_rrect(base, bpr, W, H, tx + 1, ty + 1, sz - 2, sz - 2, 10, 26, 32, 44, 255);
        /* Subtle top title strip + tiny traffic dots */
        fill_rrect(base, bpr, W, H, tx + 2, ty + 2, sz - 4, 8, 4, 46, 54, 70, 255);
        fill_circle(base, bpr, W, H, tx + 7, ty + 6, 1, 255, 95, 86, 255);
        fill_circle(base, bpr, W, H, tx + 12, ty + 6, 1, 255, 189, 46, 255);
        fill_circle(base, bpr, W, H, tx + 17, ty + 6, 1, 39, 201, 63, 255);
        /* Crisp >_ terminal prompt */
        draw_text(base, bpr, W, H, tx + 8, ty + 18, ">_", 2, 92, 236, 152);
    } else if (strcasecmp(t->name, "Filer") == 0 || strcasecmp(t->name, "Finder") == 0) {
        /* Classic two-tone blue Finder/Filer face icon */
        fill_rrect(base, bpr, W, H, tx, ty, sz, sz, 11, 46, 134, 242, 255);
        fill_rrect(base, bpr, W, H, tx + sz / 2, ty, sz / 2, sz, 9, 138, 204, 255, 255);
        /* Eyes + clean smile */
        fill_rrect(base, bpr, W, H, tx + 13, ty + 13, 3, 6, 1, 18, 38, 72, 255);
        fill_rrect(base, bpr, W, H, tx + 28, ty + 13, 3, 6, 1, 18, 38, 72, 255);
        fill_rrect(base, bpr, W, H, tx + 13, ty + 29, 18, 3, 1, 18, 38, 72, 255);
        fill_rrect(base, bpr, W, H, tx + 11, ty + 27, 3, 3, 1, 18, 38, 72, 255);
        fill_rrect(base, bpr, W, H, tx + 30, ty + 27, 3, 3, 1, 18, 38, 72, 255);
    } else if (strcasecmp(t->name, "HBStatusApp") == 0) {
        /* Vibrant emerald-teal status monitor squircle with crisp pulse emblem */
        fill_rrect(base, bpr, W, H, tx, ty, sz, sz, 11, 24, 158, 168, 255);
        fill_rrect(base, bpr, W, H, tx + 2, ty + 2, sz - 4, sz / 2 - 2, 9, 112, 232, 236, 86);
        fill_circle(base, bpr, W, H, tx + sz / 2, ty + sz / 2, 12, 255, 255, 255, 58);
        draw_text(base, bpr, W, H, tx + 10, ty + 15, "HB", 2, 255, 255, 255);
    } else {
        /* Glossy macOS app squircle with specular sheen + crisp monogram */
        fill_rrect(base, bpr, W, H, tx, ty, sz, sz, 11, t->cr, t->cg, t->cb, 255);
        fill_rrect(base, bpr, W, H, tx + 2, ty + 2, sz - 4, sz / 2 - 2, 9, 255, 255, 255, 48);
        char mono[3] = { t->name[0] ? t->name[0] : 'A', t->name[1] ? t->name[1] : '\0', '\0' };
        int tw = (int)strlen(mono) * 12;
        draw_text(base, bpr, W, H, tx + (sz - tw) / 2 + 1, ty + 15, mono, 2, 255, 255, 255);
    }

    if (pressed) {
        fill_rrect(base, bpr, W, H, tx, ty, sz, sz, 11, 10, 16, 28, 72);
    }
}

static void dock_render_locked(void)
{
    if (!g_surf) return;
    if (IOSurfaceLock(g_surf, 0, NULL) != KERN_SUCCESS) return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(g_surf);
    size_t bpr = IOSurfaceGetBytesPerRow(g_surf);
    int W = g_dock_w, H = g_dock_h;

    memset(base, 0, bpr * (size_t)H);

    /* Compute tight pill width around active tiles (centered inside surface) */
    int pill_y = DOCK_PILL_Y;
    int pill_h = DOCK_PILL_H;
    int pill_x = 4;
    int pill_w = W - 8;
    if (g_tile_count > 0) {
        int left_edge = g_tiles[0].local_x - DOCK_TILE_SIZE / 2 - DOCK_PAD_X;
        int right_edge = g_tiles[g_tile_count - 1].local_x + DOCK_TILE_SIZE / 2 + DOCK_PAD_X;
        if (left_edge < 4) left_edge = 4;
        if (right_edge > W - 4) right_edge = W - 4;
        if (right_edge - left_edge >= 120) {
            pill_x = left_edge;
            pill_w = right_edge - left_edge;
        }
    }

    /* Soft floating drop shadow under Dock pill */
    fill_rrect(base, bpr, W, H, pill_x - 2, pill_y + 3, pill_w + 4, pill_h + 1, 20, 6, 10, 24, 48);
    fill_rrect(base, bpr, W, H, pill_x,     pill_y + 1, pill_w,     pill_h,     18, 8, 14, 30, 56);

    /* Frosted translucent glass Dock pill + crisp 1px specular border */
    fill_rrect(base, bpr, W, H, pill_x,     pill_y,     pill_w,     pill_h,     18, 255, 255, 255, 168);
    fill_rrect(base, bpr, W, H, pill_x + 1, pill_y + 1, pill_w - 2, pill_h - 2, 17, 236, 243, 252, 198);
    fill_rrect(base, bpr, W, H, pill_x + 2, pill_y + 2, pill_w - 4, pill_h / 2 - 2, 15, 255, 255, 255, 52);

    int saw_min = 0;
    for (int i = 0; i < g_tile_count; i++) {
        dock_tile_t *t = &g_tiles[i];
        int hovered = (i == g_hover_idx);
        int pressed = (i == g_press_idx);
        int tx = t->local_x - DOCK_TILE_SIZE / 2;
        int ty = pill_y + 6 + (hovered ? -3 : 0) + (pressed ? 2 : 0);
        if (t->is_minimized && !saw_min) {
            saw_min = 1;
            fill_rrect(base, bpr, W, H, tx - 7, pill_y + 10, 2, pill_h - 20, 1, 130, 148, 174, 210);
        }
        /* Hover glow halo behind tile */
        if (hovered) {
            fill_rrect(base, bpr, W, H, tx - 3, ty - 3, DOCK_TILE_SIZE + 6, DOCK_TILE_SIZE + 6, 13, 255, 255, 255, 118);
        }

        dock_draw_tile_icon(base, bpr, W, H, t, tx, ty, pressed);

        /* Crisp running-indicator dot below icon */
        if (t->is_running) {
            fill_circle(base, bpr, W, H, t->local_x, pill_y + pill_h - 5, 2, 24, 34, 54, 245);
        }

        /* Red NSDockTile notification badge pill (top-right) */
        if (t->badge[0] != '\0') {
            int blen = (int)strlen(t->badge);
            int bw = blen * 6 + 8;
            if (bw < 16) bw = 16;
            int bx = tx + DOCK_TILE_SIZE - bw + 4;
            int by = ty - 4;
            fill_rrect(base, bpr, W, H, bx, by, bw, 15, 7, 236, 48, 48, 255);
            draw_text(base, bpr, W, H, bx + 4, by + 4, t->badge, 1, 255, 255, 255);
        }

        /* Floating hover tooltip label above hovered icon */
        if (hovered && t->name[0] != '\0') {
            int nlen = (int)strlen(t->name);
            int lw = nlen * 6 + 14;
            int lx = t->local_x - lw / 2;
            if (lx < 4) lx = 4;
            if (lx + lw > W - 4) lx = W - 4 - lw;
            int ly = 2;
            fill_rrect(base, bpr, W, H, lx, ly, lw, 17, 8, 24, 30, 44, 224);
            draw_text(base, bpr, W, H, lx + 7, ly + 5, t->name, 1, 246, 250, 255);
        }
    }

    IOSurfaceUnlock(g_surf, 0, NULL);
    dock_sls_flush(g_wid, W, H);
    dock_write_ready_file_locked();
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
            dock_msg_query_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = DOCK_MSG_QUERY + 100;
            pthread_mutex_lock(&g_lock);
            rep.tile_count = (uint32_t)g_tile_count;
            rep.dock_x = g_dock_x; rep.dock_y = g_dock_y;
            rep.dock_w = g_dock_w; rep.dock_h = g_dock_h;
            for (int i = 0; i < g_tile_count && i < 16; i++) {
                if (g_tiles[i].is_running) rep.running_count++;
                if (g_tiles[i].is_minimized) rep.minimized_count++;
                rep.tile_centers_x[i] = g_dock_x + g_tiles[i].local_x;
                strncpy(rep.tile_names[i], g_tiles[i].name, 31);
                strncpy(rep.tile_badges[i], g_tiles[i].badge, 15);
            }
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }
    }
    return NULL;
}

/* ---- Pointer click handler ---- */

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
    if (sy < g_dock_y + DOCK_PILL_Y - 4 || sy >= g_dock_y + g_dock_h ||
        sx < g_dock_x || sx >= g_dock_x + g_dock_w)
        return -1;
    int lx = sx - g_dock_x;
    for (int i = 0; i < g_tile_count; i++) {
        int left = g_tiles[i].local_x - DOCK_TILE_SIZE / 2 - 5;
        int right = g_tiles[i].local_x + DOCK_TILE_SIZE / 2 + 5;
        if (lx >= left && lx <= right)
            return i;
    }
    return -1;
}

static void *dock_action_worker(void *arg)
{
    dock_tile_t *chosen = (dock_tile_t *)arg;
    if (!chosen) return NULL;
    if ((chosen->is_running || chosen->is_minimized) && chosen->wid != 0) {
        int rc = dock_sls_activate(chosen->wid, chosen->name);
        fprintf(stderr, "DOCK: click tile=%s activate wid=%u rc=%d\n", chosen->name, chosen->wid, rc);
    } else if (chosen->app_path[0] != '\0') {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)chosen->app_path,
            (CFIndex)strlen(chosen->app_path), true);
        OSStatus st = -1;
        if (url != NULL) {
            st = LSOpenCFURLRef(url, NULL);
            CFRelease(url);
        }
        fprintf(stderr, "DOCK: click tile=%s launched path=%s via LSOpenCFURLRef st=%d\n",
                chosen->name, chosen->app_path, (int)st);
    }
    free(chosen);
    pthread_mutex_lock(&g_lock);
    if (g_press_idx != -1) {
        g_press_idx = -1;
        dock_render_locked();
    }
    pthread_mutex_unlock(&g_lock);
    return NULL;
}

static void dock_handle_click(int sx, int sy)
{
    dock_tile_t *chosen = NULL;
    pthread_mutex_lock(&g_lock);
    int idx = dock_hit_tile_locked(sx, sy);
    if (idx >= 0) {
        chosen = (dock_tile_t *)malloc(sizeof(dock_tile_t));
        if (chosen) *chosen = g_tiles[idx];
        g_press_idx = idx;
        g_hover_idx = idx;
        dock_render_locked();
    }
    pthread_mutex_unlock(&g_lock);

    if (!chosen) return;
    pthread_t th;
    if (pthread_create(&th, NULL, dock_action_worker, chosen) == 0) {
        pthread_detach(th);
    } else {
        dock_action_worker(chosen);
    }
}

static void dock_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event)
{
    (void)target; (void)refcon; (void)sender;
    IOHIDEventRef ev = event;
    if (!ev || IOHIDEventGetType(ev) != kIOHIDEventTypePointer) return;

    double rx = IOHIDEventGetDoubleValue(ev, kIOHIDEventFieldPointerX);
    double ry = IOHIDEventGetDoubleValue(ev, kIOHIDEventFieldPointerY);
    uint32_t btn = (uint32_t)IOHIDEventGetIntegerValue(ev, kIOHIDEventFieldPointerButtonMask);
    uint64_t sid = IOHIDEventGetSenderID(ev);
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
    int left_down = (combined & 1u) && !(g_prev_btn & 1u);
    int left_up   = !(combined & 1u) && (g_prev_btn & 1u);
    g_prev_btn = combined;

    if (left_down) {
        int qx = g_cur_x, qy = g_cur_y;
        if (dock_query_cursor(&qx, &qy) == 0) {
            g_cur_x = qx;
            g_cur_y = qy;
        }
        dock_handle_click(g_cur_x, g_cur_y);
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
    /* Fast-path pointer motion outside the Dock band when not hovering a tile */
    if (g_hover_idx == -1 && (g_cur_y < g_dock_y - 4 || g_cur_x < g_dock_x - 4 || g_cur_x > g_dock_x + g_dock_w + 4))
        return;

    pthread_mutex_lock(&g_lock);
    int nh = dock_hit_tile_locked(g_cur_x, g_cur_y);
    if (nh != g_hover_idx) {
        g_hover_idx = nh;
        dock_render_locked();
    }
    pthread_mutex_unlock(&g_lock);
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

    /* Fixed generous centered Dock surface (480x64) */
    g_dock_w = (g_disp_w >= 520) ? 480 : (g_disp_w - 40);
    g_dock_h = DOCK_HEIGHT;
    g_dock_x = (g_disp_w - g_dock_w) / 2;
    g_dock_y = g_disp_h - g_dock_h - 10;

    g_cid = SLSMainConnectionID();
    CGRect localR = CGRectMake(0, 0, g_dock_w, g_dock_h);
    CGSRegionRef rgn = NULL;
    if (g_cid == 0 || SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn) return 1;
    if (SLSNewWindow(g_cid, 2, (float)g_dock_x, (float)g_dock_y, rgn, &g_wid) != kSLSErrorSuccess || g_wid == 0) {
        SLSReleaseRegion(rgn);
        return 1;
    }
    SLSReleaseRegion(rgn);

    int w = g_dock_w, h = g_dock_h, bpe = 4, bpr = w * bpe, pf = (int)0x42475241;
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
    g_surf = IOSurfaceCreate(props);
    CFRelease(nW); CFRelease(nH); CFRelease(nBPE); CFRelease(nBPR); CFRelease(nPF);
    CFRelease(props);

    if (!g_surf || dock_sls_set_surface(g_wid, g_surf) != 0) return 1;
    dock_sls_set_level(g_wid, 20);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderAbove, 0);

    pthread_mutex_lock(&g_lock);
    ca_msg_win_list_rep_t wl;
    memset(&wl, 0, sizeof(wl));
    dock_sls_win_list(&wl);
    dock_rebuild_tiles_locked(&wl);
    dock_render_locked();
    pthread_mutex_unlock(&g_lock);

    fprintf(stderr, "DOCK: ready pid=%d rect=(%d,%d %dx%d) tiles=%d\n",
            (int)getpid(), g_dock_x, g_dock_y, g_dock_w, g_dock_h, g_tile_count);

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

    uint32_t last_wcount = wl.count;
    uint32_t last_focused = wl.focused_wid;
    while (!g_stop) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.35, false);
        if (g_stop) break;
        ca_msg_win_list_rep_t cur;
        memset(&cur, 0, sizeof(cur));
        if (dock_sls_win_list(&cur) == 0) {
            if (cur.count != last_wcount || cur.focused_wid != last_focused) {
                last_wcount = cur.count;
                last_focused = cur.focused_wid;
                pthread_mutex_lock(&g_lock);
                dock_rebuild_tiles_locked(&cur);
                dock_render_locked();
                pthread_mutex_unlock(&g_lock);
            }
        }
    }

    if (hid != NULL) CFRelease(hid);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderOut, 0);
    if (g_surf) CFRelease(g_surf);
    return 0;
}
