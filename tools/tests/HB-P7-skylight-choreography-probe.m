/* SPDX-License-Identifier: MPL-2.0
 * HB-P7-skylight-choreography-probe.m -- Lightweight SkyLight-only probe for
 * Phase 7 P7-T14 SkyLight Shell Choreography:
 *   1. 200ms smooth minimize/restore animation (intermediate anim_frames >= 2)
 *   2. Lock-screen HID input shield (kCGShieldingWindowLevel = 2147483629)
 *   3. Tear-free live 1x <-> 2x HiDPI scale factor relayout & client notify
 *   4. Zero-flicker session reset (SLSSessionReset, 0 leaked windows/surfaces)
 *
 * Links ONLY CoreFoundation, IOSurface, and SkyLight (zero AppKit dependency).
 */
#import <stdio.h>
#import <stdlib.h>
#import <string.h>
#import <stdint.h>
#import <stdbool.h>
#import <unistd.h>
#import <signal.h>
#import <time.h>
#import <mach/mach.h>
#import <servers/bootstrap.h>
#import <CoreFoundation/CoreFoundation.h>
#import <IOSurface/IOSurfaceRef.h>
#import "SkyLight.h"
#import "CARenderProto.h"

static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_reset_counters = 0;

static void on_sigterm(int sig) { (void)sig; g_stop = 1; }
static void on_sigusr1(int sig) { (void)sig; g_reset_counters = 1; }

static int64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)ts.tv_nsec / 1000000LL;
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

    struct { ca_msg_wm_query_rep_t rep; uint8_t pad[64]; } rbuf;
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
    int32_t iw = w, ih = h, bpe = 4, bpr = w * 4, pfmt = 0x42475241; /* 'BGRA' */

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
            for (int x = 0; x < w; x++) row[x] = px;
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

static void write_status_file(const char *path, uint32_t wid, int hid_wakeups,
                              int scale_notifs, float last_scale)
{
    if (!path || !path[0]) return;
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "wid=%u hid_wakeups=%d scale_notifs=%d last_scale=%.2f\n",
            wid, hid_wakeups, scale_notifs, last_scale);
    fclose(f);
    rename(tmp, path);
}

static int run_client(int is_shield, const char *title, int x, int y, int w, int h,
                      uint8_t r, uint8_t g, uint8_t b,
                      const char *ready_file, const char *status_file)
{
    signal(SIGTERM, on_sigterm);
    signal(SIGINT, on_sigterm);
    signal(SIGUSR1, on_sigusr1);

    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        fprintf(stderr, "PROBE_ERR SLSNewConnection failed\n");
        return 1;
    }
    if (!is_shield) {
        SLSSetDockRect(cid, CGRectMake(0, 740, 1280, 60));
    }

    unsigned int ev_port = MACH_PORT_NULL;
    SLSGetEventPort(cid, &ev_port);

    CGRect rect = CGRectMake((CGFloat)x, (CGFloat)y, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != 0 || !rgn) {
        fprintf(stderr, "PROBE_ERR SLSNewRegionWithRect failed\n");
        return 1;
    }

    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        fprintf(stderr, "PROBE_ERR SLSNewWindow failed\n");
        SLSReleaseRegion(rgn);
        return 1;
    }
    SLSReleaseRegion(rgn);

    IOSurfaceRef surf = make_filled_surface(w, h, r, g, b);
    if (!surf) {
        fprintf(stderr, "PROBE_ERR IOSurfaceCreate failed\n");
        return 1;
    }
    SLSSetWindowSurface(cid, wid, surf);
    if (is_shield) {
        SLSSetWindowLevel(cid, wid, CA_SHIELDING_WINDOW_LEVEL);
    } else {
        CFStringRef cfTitle = CFStringCreateWithCString(kCFAllocatorDefault, title, kCFStringEncodingUTF8);
        if (cfTitle) {
            SLSSetWindowTitle(cid, wid, cfTitle);
            CFRelease(cfTitle);
        }
        char appmenu[128];
        snprintf(appmenu, sizeof(appmenu), "%s|File  Edit  View", title);
        SLSWindowPerformWMAction(cid, wid, CA_WM_ACT_SET_APP_MENU, 0, 0, appmenu);
    }
    SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);

    int hid_wakeups = 0;
    int scale_notifs = 0;
    float last_scale = 0.0f;
    write_status_file(status_file, wid, hid_wakeups, scale_notifs, last_scale);

    if (ready_file && ready_file[0]) {
        FILE *rf = fopen(ready_file, "w");
        if (rf) {
            fprintf(rf, "wid=%u pid=%d\n", wid, (int)getpid());
            fclose(rf);
        }
    }
    printf("CLIENT_READY role=%s wid=%u pid=%d\n", is_shield ? "shield" : "app", wid, (int)getpid());
    fflush(stdout);

    while (!g_stop) {
        if (g_reset_counters) {
            g_reset_counters = 0;
            /* Drain any already-queued stale wakeups before zeroing */
            if (ev_port != MACH_PORT_NULL) {
                for (int d = 0; d < 64; d++) {
                    struct { ca_msg_scale_notify_t msg; uint8_t pad[64]; } dbuf;
                    kern_return_t dk = mach_msg(&dbuf.msg.header,
                                                MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                                0, sizeof(dbuf), ev_port, 0, MACH_PORT_NULL);
                    if (dk != KERN_SUCCESS) break;
                }
            }
            hid_wakeups = 0;
            write_status_file(status_file, wid, hid_wakeups, scale_notifs, last_scale);
        }
        if (ev_port != MACH_PORT_NULL) {
            struct { ca_msg_scale_notify_t msg; uint8_t pad[64]; } rbuf;
            memset(&rbuf, 0, sizeof(rbuf));
            kern_return_t kr = mach_msg(&rbuf.msg.header,
                                        MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                        0, sizeof(rbuf), ev_port, 30, MACH_PORT_NULL);
            if (kr == KERN_SUCCESS) {
                if (rbuf.msg.header.msgh_id == CA_NOTIFY_SCALE_CHANGED) {
                    scale_notifs++;
                    last_scale = rbuf.msg.backing_scale;
                } else {
                    hid_wakeups++;
                }
                write_status_file(status_file, wid, hid_wakeups, scale_notifs, last_scale);
            }
        } else {
            usleep(30000);
        }
    }

    SLSOrderWindow(cid, wid, 0, 0);
    CFRelease(surf);
    return 0;
}

static int run_minimize_restore(uint32_t wid)
{
    mach_port_t ca = lookup_carender();
    if (ca == MACH_PORT_NULL) return 1;
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) return 1;

    SLSChoreographyStats s0, s1, s2;
    memset(&s0, 0, sizeof(s0));
    memset(&s1, 0, sizeof(s1));
    memset(&s2, 0, sizeof(s2));
    if (SLSGetChoreographyStats(cid, &s0) != 0) return 2;

    int64_t t_min0 = mono_ms();
    if (SLSWindowPerformWMAction(cid, wid, CA_WM_ACT_MINIMIZE, 0, 0, NULL) != 0) return 3;
    for (int i = 0; i < 80; i++) {
        usleep(25000);
        SLSGetChoreographyStats(cid, &s1);
        if (s1.anim_active == 0 && (s1.anim_frames > s0.anim_frames || i >= 12))
            break;
    }
    int64_t min_ms = mono_ms() - t_min0;
    ca_msg_wm_query_rep_t q_min;
    memset(&q_min, 0, sizeof(q_min));
    query_wm(ca, wid, &q_min);

    int64_t t_res0 = mono_ms();
    if (SLSWindowPerformWMAction(cid, wid, CA_WM_ACT_DEMINIATURIZE, 0, 0, NULL) != 0) return 4;
    ca_msg_wm_query_rep_t q_res;
    memset(&q_res, 0, sizeof(q_res));
    for (int i = 0; i < 80; i++) {
        usleep(25000);
        SLSGetChoreographyStats(cid, &s2);
        query_wm(ca, wid, &q_res);
        if (s2.anim_active == 0 && q_res.onscreen == 1 && q_res.minimized == 0)
            break;
    }
    int64_t res_ms = mono_ms() - t_res0;

    uint64_t min_frames = (s1.anim_frames >= s0.anim_frames) ? (s1.anim_frames - s0.anim_frames) : 0;
    uint64_t res_frames = (s2.anim_frames >= s1.anim_frames) ? (s2.anim_frames - s1.anim_frames) : 0;
    uint64_t tot_frames = (s2.anim_frames >= s0.anim_frames) ? (s2.anim_frames - s0.anim_frames) : 0;

    printf("MINRES min_anim_frames=%llu res_anim_frames=%llu total_anim_frames=%llu "
           "min_ms=%lld res_ms=%lld mid_onscreen=%u mid_minimized=%u "
           "final_onscreen=%u final_minimized=%u max_dirty_rects=%u\n",
           (unsigned long long)min_frames,
           (unsigned long long)res_frames,
           (unsigned long long)tot_frames,
           (long long)min_ms,
           (long long)res_ms,
           q_min.onscreen, q_min.minimized,
           q_res.onscreen, q_res.minimized,
           s2.max_dirty_rects);
    fflush(stdout);
    return 0;
}

static int run_scale_cycle(void)
{
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) return 1;
    SLSChoreographyStats s0, s1, s2;
    memset(&s0, 0, sizeof(s0));
    memset(&s1, 0, sizeof(s1));
    memset(&s2, 0, sizeof(s2));

    if (SLSGetChoreographyStats(cid, &s0) != 0) return 2;
    if (SLSSetDisplayBackingScaleFactor(0, 2.0) != 0) return 3;
    usleep(120000);
    if (SLSGetChoreographyStats(cid, &s1) != 0) return 4;
    if (SLSSetDisplayBackingScaleFactor(0, 1.0) != 0) return 5;
    usleep(120000);
    if (SLSGetChoreographyStats(cid, &s2) != 0) return 6;

    printf("SCALE s0=%.1f s1=%.1f s2=%.1f changes0=%u changes1=%u changes2=%u\n",
           s0.backing_scale, s1.backing_scale, s2.backing_scale,
           s0.scale_changes, s1.scale_changes, s2.scale_changes);
    fflush(stdout);
    return 0;
}

static int run_session_reset(void)
{
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) return 1;
    SLSChoreographyStats s0, s1;
    memset(&s0, 0, sizeof(s0));
    memset(&s1, 0, sizeof(s1));

    if (SLSGetChoreographyStats(cid, &s0) != 0) return 2;
    if (SLSSessionReset(cid, 0) != 0) return 3;
    usleep(100000);
    if (SLSGetChoreographyStats(cid, &s1) != 0) return 4;

    printf("RESET wins_before=%u surfs_before=%u wins_after=%u surfs_after=%u "
           "resets_before=%u resets_after=%u\n",
           s0.active_windows, s0.active_surfaces,
           s1.active_windows, s1.active_surfaces,
           s0.session_resets, s1.session_resets);
    fflush(stdout);
    return 0;
}

static int run_stats(void)
{
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) return 1;
    SLSChoreographyStats s;
    memset(&s, 0, sizeof(s));
    if (SLSGetChoreographyStats(cid, &s) != 0) return 2;
    uint32_t fwid = 0, wcnt = 0, vcnt = 0, sw = 0;
    SLSQueryWMState(cid, &fwid, &wcnt, &vcnt, &sw, NULL, 0, NULL, 0);
    printf("STATS frames=%llu p99_us=%llu scale=%.1f scale_changes=%u anim_frames=%llu "
           "anim_active=%u shield_active=%u shield_blocked=%u resets=%u "
           "active_wins=%u active_surfs=%u focused_wid=%u hud_active=%u\n",
           (unsigned long long)s.frames_total, (unsigned long long)s.p99_us,
           s.backing_scale, s.scale_changes, (unsigned long long)s.anim_frames,
           s.anim_active, s.shield_active, s.shield_blocked_events, s.session_resets,
           s.active_windows, s.active_surfaces, fwid, sw);
    fflush(stdout);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s --app-client|--shield-client|--minimize-restore|--scale-cycle|--session-reset|--stats\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "--app-client") == 0 && argc >= 12) {
        return run_client(0, argv[2], atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), atoi(argv[6]),
                          (uint8_t)atoi(argv[7]), (uint8_t)atoi(argv[8]), (uint8_t)atoi(argv[9]),
                          argv[10], argv[11]);
    }
    if (strcmp(argv[1], "--shield-client") == 0 && argc >= 6) {
        return run_client(1, "LockScreenShield", 0, 0, atoi(argv[2]), atoi(argv[3]),
                          24, 36, 56, argv[4], argv[5]);
    }
    if (strcmp(argv[1], "--minimize-restore") == 0 && argc >= 3) {
        return run_minimize_restore((uint32_t)strtoul(argv[2], NULL, 10));
    }
    if (strcmp(argv[1], "--scale-cycle") == 0) {
        return run_scale_cycle();
    }
    if (strcmp(argv[1], "--session-reset") == 0) {
        return run_session_reset();
    }
    if (strcmp(argv[1], "--stats") == 0) {
        return run_stats();
    }
    fprintf(stderr, "unknown mode: %s\n", argv[1]);
    return 2;
}
