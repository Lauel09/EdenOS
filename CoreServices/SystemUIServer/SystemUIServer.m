/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/SystemUIServer/SystemUIServer.m -- EdenOS /System/Library/CoreServices/SystemUIServer
 *
 * Hosts the right-side 26px top menu bar extras:
 *  - Live HH:MM clock
 *  - Network / Wi-Fi status indicator (SystemConfiguration + CoreWLAN)
 *  - Audio volume & mute indicator (CoreAudio)
 *  - NSStatusBar / NSStatusItem Mach IPC host (com.apple.systemuiserver)
 *    so unmodified third-party macOS Cocoa apps can add, update, remove,
 *    and receive clicks on menu bar status items.
 */
#import <Foundation/Foundation.h>
#import <CoreWLAN/CoreWLAN.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <time.h>
#include <math.h>
#include <signal.h>
#include <pthread.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hid/IOHIDEventSystemClientPrivate.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <SystemConfiguration/SCNetworkReachability.h>
#include <CoreAudio/CoreAudio.h>
#include "SkyLight/SkyLight.h"
#include "../SkyLightServer/CARenderProto.h"
#include "StatusBarIPC.h"

#define SUI_STRIP_W 420
#define SUI_STRIP_H CA_MENUBAR_HEIGHT

typedef struct sui_client_item {
    int         used;
    uint32_t    item_id;
    int32_t     pid;
    mach_port_t callback_port;
    float       length;
    uint32_t    visible;
    char        title[SUI_TITLE_MAX];
    int32_t     local_x; /* left edge inside strip */
    int32_t     local_w;
} sui_client_item_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static sui_client_item_t g_items[SUI_MAX_CLIENT_ITEMS];
static uint32_t g_next_item_id = 1;
static volatile sig_atomic_t g_stop = 0;

static mach_port_t g_carender = MACH_PORT_NULL;
static CGSConnectionID g_cid = 0;
static CGSWindowID g_wid = 0;
static IOSurfaceRef g_surf = NULL;
static int g_disp_w = (int)CA_DEFAULT_DISP_WIDTH;
static int g_disp_h = (int)CA_DEFAULT_DISP_HEIGHT;
static int g_strip_x = (int)CA_DEFAULT_DISP_WIDTH - SUI_STRIP_W;
static int g_cur_x = 0, g_cur_y = 0;
static uint32_t g_prev_btn = 0;
static uint64_t g_btn_senders[4];
static uint32_t g_btn_masks[4];
static int g_btn_sender_count = 0;
static int g_vol_x = 0, g_vol_w = 0;
static int g_wifi_x = 0, g_wifi_w = 0;
static int g_hover_item_id = 0;

static char g_clock_str[16] = "00:00";
static int g_wifi_up = 0;
static int g_net_up = 0;
static int g_audio_muted = 0;
static float g_audio_vol = 0.75f;

static void on_sig(int sig) { (void)sig; g_stop = 1; }

/* ---- Minimal 5x7 font & drawing ---- */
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

static void fill_rect(uint8_t *base, size_t bpr, int w, int h,
                      int rx, int ry, int rw, int rh,
                      uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    for (int y = ry; y < ry + rh; y++)
        for (int x = rx; x < rx + rw; x++)
            put_px(base, bpr, w, h, x, y, r, g, b, a);
}

static void draw_text(uint8_t *base, size_t bpr, int w, int h,
                      int x, int y, const char *s,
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
                if (rows[row] & (1u << (4 - col)))
                    put_px(base, bpr, w, h, cx + col, y + row, r, g, b, 255);
            }
        }
        cx += 6;
    }
}

/* ---- System Status Readers (Clock, CoreWLAN/SystemConfiguration, CoreAudio) ---- */

static void sui_refresh_system_status(void)
{
    /* 1. Clock */
    time_t now = time(NULL);
    struct tm tm_now;
    char cbuf[16];
    if (localtime_r(&now, &tm_now) != NULL)
        snprintf(cbuf, sizeof(cbuf), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
    else
        snprintf(cbuf, sizeof(cbuf), "00:00");

    /* 2. Network / Wi-Fi (CoreWLAN + SystemConfiguration + ifaddrs) */
    int wifi = 0, net = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CWWiFiClient *wc = [CWWiFiClient sharedWiFiClient];
    CWInterface *iface = wc ? [wc interface] : nil;
    if (iface != nil && [iface powerOn])
        wifi = 1;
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
        for (struct ifaddrs *ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
            if (ifa->ifa_name && strncmp(ifa->ifa_name, "en", 2) == 0 &&
                (ifa->ifa_flags & IFF_UP) && (ifa->ifa_flags & IFF_RUNNING)) {
                net = 1;
                break;
            }
        }
        freeifaddrs(ifap);
    }

    /* 3. Audio Volume (CoreAudio) */
    int muted = 0;
    float vol = 0.75f;
    AudioDeviceID dev = kAudioObjectUnknown;
    UInt32 sz = sizeof(dev);
    AudioObjectPropertyAddress addr = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain
    };
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &sz, &dev) == noErr &&
        dev != kAudioObjectUnknown) {
        Float32 v = 0.75f;
        sz = sizeof(v);
        AudioObjectPropertyAddress vaddr = {
            (AudioObjectPropertySelector)'volm',
            kAudioObjectPropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectGetPropertyData(dev, &vaddr, 0, NULL, &sz, &v) == noErr)
            vol = v;
        UInt32 m = 0;
        sz = sizeof(m);
        AudioObjectPropertyAddress maddr = {
            (AudioObjectPropertySelector)'mute',
            kAudioObjectPropertyScopeOutput,
            kAudioObjectPropertyElementMain
        };
        if (AudioObjectGetPropertyData(dev, &maddr, 0, NULL, &sz, &m) == noErr)
            muted = (m != 0) ? 1 : 0;
    }

    pthread_mutex_lock(&g_lock);
    strncpy(g_clock_str, cbuf, sizeof(g_clock_str) - 1);
    g_wifi_up = wifi;
    g_net_up = net;
    g_audio_muted = muted;
    g_audio_vol = vol;
    pthread_mutex_unlock(&g_lock);
}

/* ---- SkyLightServer IPC helpers ---- */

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

static void sui_sls_mark_menubar_extra(uint32_t wid)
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
    req.mask = CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_MENUBAR_EXTRA;
    req.level = 25;
    req.opaque = 1;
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

/* ---- Rendering top-right menu bar strip ---- */

static void sui_write_ready_locked(void)
{
    FILE *f = fopen("/tmp/systemuiserver.ready", "w");
    if (!f) return;
    fprintf(f, "ready=1 pid=%d x=%d y=0 w=%d h=%d clock=%s net=%d wifi=%d vol=%.2f muted=%d\n",
            (int)getpid(), g_strip_x, SUI_STRIP_W, SUI_STRIP_H,
            g_clock_str, g_net_up, g_wifi_up, g_audio_vol, g_audio_muted);
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_items[i].used && g_items[i].visible) {
            fprintf(f, "item[%u]=%s cx=%d cy=%d w=%d\n",
                    g_items[i].item_id, g_items[i].title,
                    g_strip_x + g_items[i].local_x + g_items[i].local_w / 2,
                    SUI_STRIP_H / 2, g_items[i].local_w);
        }
    }
    fclose(f);
}

static void sui_put_px(uint8_t *base, size_t bpr, int W, int H,
                       int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    uint32_t *dst = (uint32_t *)(base + (size_t)y * bpr) + x;
    if (a == 255) {
        *dst = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    } else if (a > 0) {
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

/* Clean drawn Wi-Fi concentric arcs icon (16px wide, centered at cx, bottom dot at cy) */
static void sui_draw_wifi_arcs(uint8_t *base, size_t bpr, int W, int H,
                               int cx, int cy, uint8_t r, uint8_t g, uint8_t b)
{
    /* Bottom signal dot */
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx * dx + dy * dy <= 2)
                sui_put_px(base, bpr, W, H, cx + dx, cy + dy, r, g, b, 255);
    /* 3 concentric upper-quadrant arcs (radii 4.5, 7.5, 10.5) */
    static const float kRadii[3] = { 4.3f, 7.3f, 10.3f };
    for (int dy = -12; dy <= -2; dy++) {
        for (int dx = -10; dx <= 10; dx++) {
            /* Keep within ~48-degree cone upward: |dx| <= -dy * 1.15 */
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

/* Clean drawn speaker + curved sound-wave arcs (or mute slash) */
static void sui_draw_volume_icon(uint8_t *base, size_t bpr, int W, int H,
                                 int x0, int cy, int muted, float vol,
                                 uint8_t r, uint8_t g, uint8_t b)
{
    /* Speaker base rectangle + flaring cone */
    fill_rect(base, bpr, W, H, x0 + 1, cy - 2, 3, 5, r, g, b, 255);
    for (int i = 0; i < 4; i++) {
        fill_rect(base, bpr, W, H, x0 + 4 + i, cy - 2 - i, 1, 5 + 2 * i, r, g, b, 255);
    }
    if (muted) {
        /* Diagonal mute slash */
        for (int i = 0; i < 11; i++) {
            sui_put_px(base, bpr, W, H, x0 + 2 + i, cy - 5 + i, 206, 48, 52, 255);
            sui_put_px(base, bpr, W, H, x0 + 3 + i, cy - 5 + i, 206, 48, 52, 200);
        }
    } else if (vol > 0.05f) {
        /* Curved sound waves to the right of cone */
        int wcx = x0 + 7;
        int waves = (vol > 0.45f) ? 2 : 1;
        static const float kWR[2] = { 3.5f, 6.3f };
        for (int dy = -6; dy <= 6; dy++) {
            for (int dx = 2; dx <= 8; dx++) {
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

    int text_y = (H - 7) / 2;
    int rx = W - 12;

    /* 1. Crisp bold-styled Live HH:MM Clock (rightmost) */
    int cw = (int)strlen(g_clock_str) * 6;
    rx -= cw;
    draw_text(base, bpr, W, H, rx, text_y, g_clock_str, 18, 26, 40);
    draw_text(base, bpr, W, H, rx + 1, text_y, g_clock_str, 18, 26, 40);
    rx -= 16;

    /* 2. Clean drawn Wi-Fi arcs indicator */
    rx -= 18;
    g_wifi_x = rx; g_wifi_w = 18;
    uint8_t nr = (g_wifi_up || g_net_up) ? 22 : 128;
    uint8_t ng = (g_wifi_up || g_net_up) ? 30 : 138;
    uint8_t nb = (g_wifi_up || g_net_up) ? 46 : 156;
    sui_draw_wifi_arcs(base, bpr, W, H, rx + 9, H - 7, nr, ng, nb);
    rx -= 12;

    /* 3. Clean drawn Speaker / Volume indicator (click to toggle mute) */
    rx -= 18;
    g_vol_x = rx; g_vol_w = 18;
    uint8_t ar = g_audio_muted ? 164 : 22;
    uint8_t ag = g_audio_muted ? 54  : 30;
    uint8_t ab = g_audio_muted ? 58  : 46;
    sui_draw_volume_icon(base, bpr, W, H, rx + 1, H / 2, g_audio_muted, g_audio_vol, ar, ag, ab);
    rx -= 10;

    /* Subtle translucent divider before third-party NSStatusItems */
    int has_client = 0;
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        if (g_items[i].used && g_items[i].visible) { has_client = 1; break; }
    }
    if (has_client) {
        rx -= 1;
        fill_rect(base, bpr, W, H, rx, 6, 1, H - 12, 80, 96, 124, 96);
        rx -= 8;
    }

    /* 4. Third-party NSStatusItem tiles (right-to-left) */
    for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
        sui_client_item_t *it = &g_items[i];
        if (!it->used || !it->visible) continue;
        const char *lbl = it->title[0] ? it->title : "*";
        int tw = (int)strlen(lbl) * 6;
        int iw = tw + 16;
        if (it->length > 0.0f && (int)it->length > iw)
            iw = (int)it->length;
        if (iw < 26) iw = 26;
        if (rx - iw < 4) break;
        rx -= iw;
        it->local_x = rx;
        it->local_w = iw;
        int hovered = ((int)it->item_id == g_hover_item_id);
        fill_rect(base, bpr, W, H, rx, 3, iw, H - 6,
                  hovered ? 38 : 24, hovered ? 126 : 36, hovered ? 232 : 58,
                  hovered ? 58 : 26);
        draw_text(base, bpr, W, H, rx + (iw - tw) / 2, text_y, lbl, 18, 26, 40);
        rx -= 6;
    }

    IOSurfaceUnlock(g_surf, 0, NULL);
    sui_sls_flush(g_wid, W, H);
    sui_write_ready_locked();
}

/* ---- com.apple.systemuiserver Mach IPC Server ---- */

static void *sui_ipc_thread(void *arg)
{
    mach_port_t svc = *(mach_port_t *)arg;
    unsigned char buf[2048];
    while (!g_stop) {
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        memset(buf, 0, sizeof(buf));
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                    0, sizeof(buf), svc, 500, MACH_PORT_NULL);
        if (kr == MACH_RCV_TIMED_OUT) continue;
        if (kr != KERN_SUCCESS) break;

        if (h->msgh_id == SUI_MSG_ADD_ITEM) {
            sui_msg_add_req_t *req = (sui_msg_add_req_t *)h;
            sui_msg_add_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_ADD_ITEM + 100;

            pthread_mutex_lock(&g_lock);
            int slot = -1;
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                if (!g_items[i].used) { slot = i; break; }
            }
            if (slot >= 0) {
                sui_client_item_t *it = &g_items[slot];
                memset(it, 0, sizeof(*it));
                it->used = 1;
                it->item_id = g_next_item_id++;
                it->pid = req->pid;
                it->callback_port = req->callback_port.name;
                it->length = req->length;
                it->visible = req->visible ? 1u : 0u;
                strncpy(it->title, req->title, SUI_TITLE_MAX - 1);
                sui_render_locked();
                rep.status = 0;
                rep.item_id = it->item_id;
                rep.screen_x = g_strip_x + it->local_x;
                rep.screen_w = it->local_w;
                fprintf(stderr, "SYSTEMUISERVER: added NSStatusItem id=%u pid=%d title='%s' x=%d w=%d\n",
                        it->item_id, it->pid, it->title, rep.screen_x, rep.screen_w);
            } else {
                rep.status = -1;
            }
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_UPDATE_ITEM) {
            sui_msg_update_req_t *req = (sui_msg_update_req_t *)h;
            sui_msg_update_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = SUI_MSG_UPDATE_ITEM + 100;
            rep.status = -1;

            pthread_mutex_lock(&g_lock);
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                if (g_items[i].used && g_items[i].item_id == req->item_id) {
                    g_items[i].length = req->length;
                    g_items[i].visible = req->visible ? 1u : 0u;
                    strncpy(g_items[i].title, req->title, SUI_TITLE_MAX - 1);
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
                    if (g_items[i].callback_port != MACH_PORT_NULL)
                        mach_port_deallocate(mach_task_self(), g_items[i].callback_port);
                    memset(&g_items[i], 0, sizeof(g_items[i]));
                    sui_render_locked();
                    rep.status = 0;
                    break;
                }
            }
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        } else if (h->msgh_id == SUI_MSG_QUERY) {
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
            uint32_t n = 0;
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                if (g_items[i].used && g_items[i].visible) {
                    rep.item_ids[n] = g_items[i].item_id;
                    rep.item_x[n] = g_strip_x + g_items[i].local_x;
                    rep.item_w[n] = g_items[i].local_w;
                    strncpy(rep.item_titles[n], g_items[i].title, SUI_TITLE_MAX - 1);
                    n++;
                }
            }
            rep.item_count = n;
            pthread_mutex_unlock(&g_lock);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        }
    }
    return NULL;
}

/* ---- Pointer click routing for NSStatusItems ---- */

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
    free(job);
    return NULL;
}

static void sui_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event)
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
    uint32_t combined = sui_combine_buttons(sid, btn);
    int left_down = (combined & 1u) && !(g_prev_btn & 1u);
    g_prev_btn = combined;

    if (!left_down) {
        int new_hover = 0;
        if (g_cur_y < SUI_STRIP_H && g_cur_x >= g_strip_x) {
            int lx = g_cur_x - g_strip_x;
            pthread_mutex_lock(&g_lock);
            for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
                sui_client_item_t *it = &g_items[i];
                if (it->used && it->visible && lx >= it->local_x && lx < it->local_x + it->local_w) {
                    new_hover = (int)it->item_id;
                    break;
                }
            }
            if (new_hover != g_hover_item_id) {
                g_hover_item_id = new_hover;
                sui_render_locked();
            }
            pthread_mutex_unlock(&g_lock);
        } else if (g_hover_item_id != 0) {
            pthread_mutex_lock(&g_lock);
            g_hover_item_id = 0;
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
    if (g_cur_y >= SUI_STRIP_H || g_cur_x < g_strip_x)
        return;

    int lx = g_cur_x - g_strip_x;
    uint32_t hit_id = 0;
    mach_port_t cb_port = MACH_PORT_NULL;
    char hit_title[SUI_TITLE_MAX] = "";
    int toggled_vol = 0;

    pthread_mutex_lock(&g_lock);
    if (lx >= g_vol_x && lx < g_vol_x + g_vol_w) {
        g_audio_muted = !g_audio_muted;
        toggled_vol = 1;
        sui_render_locked();
    } else {
        for (int i = 0; i < SUI_MAX_CLIENT_ITEMS; i++) {
            sui_client_item_t *it = &g_items[i];
            if (!it->used || !it->visible) continue;
            if (lx >= it->local_x && lx < it->local_x + it->local_w) {
                hit_id = it->item_id;
                cb_port = it->callback_port;
                strncpy(hit_title, it->title, SUI_TITLE_MAX - 1);
                break;
            }
        }
    }
    pthread_mutex_unlock(&g_lock);

    if (toggled_vol) {
        fprintf(stderr, "SYSTEMUISERVER: toggled volume mute=%d at (%d,%d)\n",
                g_audio_muted, g_cur_x, g_cur_y);
        return;
    }

    if (hit_id != 0 && cb_port != MACH_PORT_NULL) {
        sui_click_job_t *job = (sui_click_job_t *)calloc(1, sizeof(sui_click_job_t));
        if (job) {
            job->item_id = hit_id;
            job->cb_port = cb_port;
            job->sx = g_cur_x;
            job->sy = g_cur_y;
            strncpy(job->title, hit_title, SUI_TITLE_MAX - 1);
            pthread_t th;
            if (pthread_create(&th, NULL, sui_click_worker, job) == 0)
                pthread_detach(th);
            else
                sui_click_worker(job);
        }
    }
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
    CGRect localR = CGRectMake(0, 0, SUI_STRIP_W, SUI_STRIP_H);
    CGSRegionRef rgn = NULL;
    if (g_cid == 0 || SLSNewRegionWithRect(&localR, &rgn) != kSLSErrorSuccess || !rgn) return 1;
    if (SLSNewWindow(g_cid, 2, (float)g_strip_x, 0.0f, rgn, &g_wid) != kSLSErrorSuccess || g_wid == 0) {
        SLSReleaseRegion(rgn);
        return 1;
    }
    SLSReleaseRegion(rgn);

    int w = SUI_STRIP_W, h = SUI_STRIP_H, bpe = 4, bpr = w * bpe, pf = (int)0x42475241;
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

    if (!g_surf || sui_sls_set_surface(g_wid, g_surf) != 0) return 1;
    sui_sls_mark_menubar_extra(g_wid);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderAbove, 0);

    sui_refresh_system_status();
    pthread_mutex_lock(&g_lock);
    sui_render_locked();
    pthread_mutex_unlock(&g_lock);

    fprintf(stderr, "SYSTEMUISERVER: ready pid=%d strip=(%d,0 %dx%d) clock=%s net=%d wifi=%d vol=%.2f\n",
            (int)getpid(), g_strip_x, SUI_STRIP_W, SUI_STRIP_H,
            g_clock_str, g_net_up, g_wifi_up, g_audio_vol);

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

    int ticks = 0;
    while (!g_stop) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.5, false);
        if (g_stop) break;
        if (++ticks >= 4) {
            ticks = 0;
            char prev_clock[16];
            int prev_net = g_net_up, prev_wifi = g_wifi_up, prev_mut = g_audio_muted;
            strncpy(prev_clock, g_clock_str, sizeof(prev_clock));
            sui_refresh_system_status();
            if (strcmp(prev_clock, g_clock_str) != 0 ||
                prev_net != g_net_up || prev_wifi != g_wifi_up || prev_mut != g_audio_muted) {
                pthread_mutex_lock(&g_lock);
                sui_render_locked();
                pthread_mutex_unlock(&g_lock);
            }
        }
    }

    if (hid != NULL) CFRelease(hid);
    SLSOrderWindow(g_cid, g_wid, kCGSOrderOut, 0);
    if (g_surf) CFRelease(g_surf);
    return 0;
}
