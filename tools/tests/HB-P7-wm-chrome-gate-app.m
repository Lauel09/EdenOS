/* SPDX-License-Identifier: MPL-2.0
 * HB-P7-wm-chrome-gate-app.m -- Dual-arch SkyLight/Compositor verification
 * helper for Phase 7 P7-T2 + P7-T4 (window chrome, traffic lights, live
 * drag/resize, zoom/minimize/restore, Cmd+Tab HUD, and SIGKILL teardown).
 */
#import <stdio.h>
#import <stdlib.h>
#import <string.h>
#import <stdint.h>
#import <stdbool.h>
#import <unistd.h>
#import <signal.h>
#import <mach/mach.h>
#import <servers/bootstrap.h>
#import <CoreFoundation/CoreFoundation.h>
#import <IOSurface/IOSurfaceRef.h>
#import "SkyLight.h"
#import "CARenderProto.h"

static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_want_restore = 0;

static void on_sigterm(int sig)
{
    (void)sig;
    g_stop = 1;
}

static void on_sigusr1(int sig)
{
    (void)sig;
    g_want_restore = 1;
}

static mach_port_t lookup_carender(void)
{
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 40; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL)
            return p;
        usleep(100000);
    }
    return MACH_PORT_NULL;
}

static int query_wm(mach_port_t ca_port, uint32_t wid, ca_msg_wm_query_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_wm_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca_port;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WM_QUERY;
    req.wid = wid;

    struct {
        ca_msg_wm_query_rep_t rep;
        uint8_t pad[64];
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));

    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG, sizeof(req), 0,
                                MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
                      sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_destruct(mach_task_self(), reply, 0, 0);
    if (kr != KERN_SUCCESS)
        return -2;
    *out = rbuf.rep;
    return 0;
}

static int query_stats(mach_port_t ca_port, ca_msg_comp_stats_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_comp_stats_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca_port;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_COMP_STATS;

    struct {
        ca_msg_comp_stats_rep_t rep;
        uint8_t pad[64];
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));

    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG, sizeof(req), 0,
                                MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
                      sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_destruct(mach_task_self(), reply, 0, 0);
    if (kr != KERN_SUCCESS)
        return -2;
    *out = rbuf.rep;
    return 0;
}

static IOSurfaceRef make_filled_surface(int w, int h, uint8_t r, uint8_t g, uint8_t b)
{
    if (w < 16) w = 16;
    if (h < 16) h = 16;
    int32_t iw = w;
    int32_t ih = h;
    int32_t bpe = 4;
    int32_t bpr = w * 4;
    int32_t pfmt = 0x42475241; /* 'BGRA' */

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;

    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);

    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    CFDictionarySetValue(dict, kIOSurfaceIsGlobal, kCFBooleanTrue);

    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt);
    CFRelease(dict);
    if (!surf) return NULL;

    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t stride = IOSurfaceGetBytesPerRow(surf);
        uint32_t px = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        for (int y = 0; y < h; y++) {
            uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
            for (int x = 0; x < w; x++) {
                row[x] = px;
            }
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

static int run_window_role(char role)
{
    signal(SIGTERM, on_sigterm);
    signal(SIGINT, on_sigterm);
    signal(SIGUSR1, on_sigusr1);

    int x = (role == 'A') ? 120 : 560;
    int y = (role == 'A') ? 130 : 160;
    int w = 360;
    int h = 240;
    uint8_t cr = (role == 'A') ? 45  : 235;
    uint8_t cg = (role == 'A') ? 130 : 110;
    uint8_t cb = (role == 'A') ? 220 : 75;
    const char *title = (role == 'A') ? "Window A" : "Window B";
    const char *appmenu = (role == 'A') ? "WindowA|File  Edit  View" : "WindowB|File  Edit  View";

    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        fprintf(stderr, "GATE_WIN_ERR role=%c SLSNewConnection failed\n", role);
        return 1;
    }

    /* Register Dock rect along bottom 60px so Zoom respects visibleFrame */
    SLSSetDockRect(cid, CGRectMake(0, 740, 1280, 60));

    CGRect r = CGRectMake((CGFloat)x, (CGFloat)y, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&r, &rgn) != 0 || !rgn) {
        fprintf(stderr, "GATE_WIN_ERR role=%c SLSNewRegionWithRect failed\n", role);
        return 1;
    }

    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        fprintf(stderr, "GATE_WIN_ERR role=%c SLSNewWindow failed\n", role);
        SLSReleaseRegion(rgn);
        return 1;
    }
    SLSReleaseRegion(rgn);

    IOSurfaceRef surf = make_filled_surface(w, h, cr, cg, cb);
    if (!surf) {
        fprintf(stderr, "GATE_WIN_ERR role=%c IOSurfaceCreate failed\n", role);
        return 1;
    }
    SLSSetWindowSurface(cid, wid, surf);

    CFStringRef cfTitle = CFStringCreateWithCString(kCFAllocatorDefault, title, kCFStringEncodingUTF8);
    if (cfTitle) {
        SLSSetWindowTitle(cid, wid, cfTitle);
        CFRelease(cfTitle);
    }
    SLSWindowPerformWMAction(cid, wid, CA_WM_ACT_SET_APP_MENU, 0, 0, appmenu);
    SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);

    printf("GATE_WIN_READY role=%c wid=%u pid=%d x=%d y=%d w=%d h=%d\n",
           role, (unsigned)wid, (int)getpid(), x, y, w, h);
    fflush(stdout);

    mach_port_t ca_port = lookup_carender();
    unsigned int ev_port = MACH_PORT_NULL;
    (void)SLSGetEventPort(cid, &ev_port);

    int cur_w = w;
    int cur_h = h;
    uint8_t evbuf[128];

    while (!g_stop) {
        if (g_want_restore) {
            g_want_restore = 0;
            int rrc = SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
            printf("GATE_RESTORED role=%c wid=%u rc=%d\n", role, (unsigned)wid, rrc);
            fflush(stdout);
        }
        if (ev_port != MACH_PORT_NULL) {
            mach_msg_header_t *eh = (mach_msg_header_t *)evbuf;
            memset(evbuf, 0, sizeof(evbuf));
            (void)mach_msg(eh, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
                           sizeof(evbuf), (mach_port_t)ev_port, 25, MACH_PORT_NULL);
        } else {
            usleep(25000);
        }

        if (ca_port != MACH_PORT_NULL) {
            ca_msg_wm_query_rep_t rep;
            if (query_wm(ca_port, wid, &rep) == 0 && rep.status == 0) {
                if (rep.closed_by_wm) {
                    printf("GATE_WIN_CLOSED role=%c wid=%u\n", role, (unsigned)wid);
                    fflush(stdout);
                    break;
                }
                if (rep.w >= 64 && rep.h >= 64 && (rep.w != cur_w || rep.h != cur_h)) {
                    IOSurfaceRef nsurf = make_filled_surface(rep.w, rep.h, cr, cg, cb);
                    if (nsurf) {
                        SLSSetWindowSurface(cid, wid, nsurf);
                        CFRelease(surf);
                        surf = nsurf;
                        cur_w = rep.w;
                        cur_h = rep.h;
                    }
                }
            }
        }
    }

    SLSReleaseWindow(cid, wid);
    CFRelease(surf);
    SLSReleaseConnection(cid);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--role") == 0) {
        return run_window_role(argv[2][0]);
    }
    if (argc >= 2 && strcmp(argv[1], "--query") == 0) {
        uint32_t wid = (argc >= 3) ? (uint32_t)strtoul(argv[2], NULL, 0) : 0;
        mach_port_t ca = lookup_carender();
        if (ca == MACH_PORT_NULL) {
            fprintf(stderr, "GATE_WM_QUERY_ERR no CARenderServer\n");
            return 1;
        }
        ca_msg_wm_query_rep_t rep;
        if (query_wm(ca, wid, &rep) != 0) {
            fprintf(stderr, "GATE_WM_QUERY_ERR rpc failed\n");
            return 1;
        }
        printf("GATE_WM_QUERY wid=%u status=%d x=%d y=%d w=%d h=%d onscreen=%u minimized=%u zoomed=%u focused=%u closed=%u focused_wid=%u switcher_active=%u switcher_count=%u switcher_sel=%u active_windows=%u active_surfaces=%u\n",
               rep.wid, rep.status, rep.x, rep.y, rep.w, rep.h,
               rep.onscreen, rep.minimized, rep.zoomed, rep.focused, rep.closed_by_wm,
               rep.focused_wid, rep.switcher_active, rep.switcher_count, rep.switcher_selected,
               rep.active_windows, rep.active_surfaces);
        fflush(stdout);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--stats") == 0) {
        mach_port_t ca = lookup_carender();
        if (ca == MACH_PORT_NULL) {
            fprintf(stderr, "GATE_COMP_STATS_ERR no CARenderServer\n");
            return 1;
        }
        ca_msg_comp_stats_rep_t rep;
        if (query_stats(ca, &rep) != 0) {
            fprintf(stderr, "GATE_COMP_STATS_ERR rpc failed\n");
            return 1;
        }
        printf("GATE_COMP_STATS frames=%llu p99_us=%llu last_us=%llu last_dirty=%u max_dirty=%u total_dirty=%llu full_flushes=%llu teardown_us=%llu dead_cleanups=%u\n",
               (unsigned long long)rep.frames_total,
               (unsigned long long)rep.p99_us,
               (unsigned long long)rep.last_frame_us,
               rep.last_dirty_rects,
               rep.max_dirty_rects,
               (unsigned long long)rep.total_dirty_rects,
               (unsigned long long)rep.full_flushes,
               (unsigned long long)rep.last_teardown_us,
               rep.dead_cleanups);
        fflush(stdout);
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "--restore") == 0) {
        uint32_t wid = (uint32_t)strtoul(argv[2], NULL, 0);
        CGSConnectionID cid = 0;
        if (SLSNewConnection(0, &cid) != 0 || cid == 0)
            return 1;
        int rc = SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
        printf("GATE_RESTORE wid=%u rc=%d\n", (unsigned)wid, rc);
        fflush(stdout);
        SLSReleaseConnection(cid);
        return rc == 0 ? 0 : 1;
    }
    if (argc >= 2 && strcmp(argv[1], "--session-ready") == 0) {
        mach_port_t ca = lookup_carender();
        if (ca == MACH_PORT_NULL) return 1;
        mach_port_t reply = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
            return 1;
        ca_msg_desktop_ctrl_req_t req;
        memset(&req, 0, sizeof(req));
        req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        req.header.msgh_size = sizeof(req);
        req.header.msgh_remote_port = ca;
        req.header.msgh_local_port = reply;
        req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
        req.action = CA_DESKTOP_ACT_SESSION_READY;
        strncpy(req.label, "Desktop", sizeof(req.label) - 1);
        ca_msg_desktop_ctrl_rep_t rep;
        memset(&rep, 0, sizeof(rep));
        if (mach_msg(&req.header, MACH_SEND_MSG, sizeof(req), 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL) == KERN_SUCCESS)
            (void)mach_msg(&rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rep), reply, 2000, MACH_PORT_NULL);
        mach_port_destruct(mach_task_self(), reply, 0, 0);
        printf("GATE_SESSION_READY status=%d\n", rep.status);
        fflush(stdout);
        return 0;
    }
    fprintf(stderr, "usage: %s --role A|B | --query <wid> | --stats | --restore <wid> | --session-ready\n", argv[0]);
    return 2;
}
