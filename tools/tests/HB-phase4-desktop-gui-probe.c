/* SPDX-License-Identifier: MPL-2.0
 * HB-phase4-desktop-gui-probe.c -- Cold BULKTEST Interactive + Visual Gate
 * for Phase 4 Desktop GUI Basics:
 *   1. Live loginwindow session startup (non-black wallpaper + 26px top menu bar)
 *   2. Live alpha-blended arrow cursor tracked via com.apple.iohideventsystem
 *   3. Two overlapping titled windows with real titlebars, close/minimize buttons
 *   4. Real QMP cursor move (tablet abs + mouse rel) -> exact cursor pixel check
 *   5. Real QMP click-to-focus/raise -> z-order flip verified in /dev/fb
 *   6. Real QMP titlebar drag-to-move -> window moved & old area cleared in /dev/fb
 *   7. Real QMP close-button click -> window ordered out & cleared in /dev/fb
 *   8. Focused client event wakeup verified on keyboard/pointer events
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/fbio.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include <SkyLight/SkyLight.h>
#include "../../CoreServices/SkyLightServer/CARenderProto.h"

extern int SLSGetEventPort(CGSConnectionID cid, unsigned int *outPort);

static int g_fail = 0;

static void chk(const char *name, int cond)
{
    printf("HB-DGUI %s %s\n", cond ? "OK" : "FAIL", name);
    fflush(stdout);
    if (!cond)
        g_fail++;
}

static double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static IOSurfaceRef create_bgra_surface(int w, int h, uint32_t bgra)
{
    int32_t iw = w, ih = h, bpe = 4, bpr = w * 4, pfmt = 0x42475241;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict == NULL)
        return NULL;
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
    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt);
    CFRelease(dict);
    if (surf == NULL)
        return NULL;
    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t stride = IOSurfaceGetBytesPerRow(surf);
        for (int y = 0; y < h; y++) {
            uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
            for (int x = 0; x < w; x++)
                row[x] = bgra;
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

static void read_fb_rgb(const uint8_t *fb_map, uint32_t depth, uint32_t stride,
                        int x, int y, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (depth == 32) {
        const uint32_t *row = (const uint32_t *)(fb_map + (size_t)y * stride);
        uint32_t px = row[x];
        *b = (uint8_t)(px & 0xffu);
        *g = (uint8_t)((px >> 8) & 0xffu);
        *r = (uint8_t)((px >> 16) & 0xffu);
    } else {
        const uint16_t *row = (const uint16_t *)(fb_map + (size_t)y * stride);
        uint16_t px = row[x];
        *r = (uint8_t)(((px >> 11) & 0x1fu) * 255u / 31u);
        *g = (uint8_t)(((px >> 5) & 0x3fu) * 255u / 63u);
        *b = (uint8_t)((px & 0x1fu) * 255u / 31u);
    }
}

static int rgb_near(uint8_t r, uint8_t g, uint8_t b,
                    int er, int eg, int eb, int tol)
{
    int dr = (int)r - er; if (dr < 0) dr = -dr;
    int dg = (int)g - eg; if (dg < 0) dg = -dg;
    int db = (int)b - eb; if (db < 0) db = -db;
    return dr <= tol && dg <= tol && db <= tol;
}

static int ca_set_title(mach_port_t ca_port, uint32_t wid, int titled, const char *title)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_set_title_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca_port;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_TITLE;
    req.wid = wid;
    req.titled = (uint32_t)(titled ? 1 : 0);
    if (title != NULL)
        strncpy(req.title, title, CA_TITLE_MAX - 1);
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), reply);
        return -1;
    }
    union { ca_msg_win_rep_t rep; unsigned char raw[256]; } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS || rbuf.rep.header.msgh_id != CA_MSG_WIN_SET_TITLE + 100)
        return -1;
    return rbuf.rep.status;
}

static int ca_get_state(mach_port_t ca_port, uint32_t wid, ca_msg_win_state_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_win_get_state_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca_port;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_GET_STATE;
    req.wid = wid;
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), reply);
        return -1;
    }
    union { ca_msg_win_state_rep_t rep; unsigned char raw[512]; } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS || rbuf.rep.header.msgh_id != CA_MSG_WIN_GET_STATE + 100)
        return -1;
    if (out != NULL)
        *out = rbuf.rep;
    return rbuf.rep.status;
}

static int ca_query_desktop(mach_port_t ca_port, ca_msg_desktop_ctrl_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_desktop_ctrl_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca_port;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_DESKTOP_CONTROL;
    req.action = CA_DESKTOP_ACT_QUERY;
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), reply);
        return -1;
    }
    union { ca_msg_desktop_ctrl_rep_t rep; unsigned char raw[256]; } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), reply);
    if (kr != KERN_SUCCESS || rbuf.rep.header.msgh_id != CA_MSG_DESKTOP_CONTROL + 100)
        return -1;
    if (out != NULL)
        *out = rbuf.rep;
    return rbuf.rep.status;
}

static int drain_event_port(mach_port_t evport)
{
    int count = 0;
    for (;;) {
        unsigned char buf[128];
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                    0, sizeof(buf), evport, 0, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS)
            break;
        count++;
    }
    return count;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    printf("HB-PHASE4-DESKTOP-GUI-BEGIN\n");

    /* 1. Verify live LaunchDaemon services */
    static const char *svcs[] = {
        "com.apple.windowserver.active",
        "com.apple.CARenderServer",
        "com.apple.iohideventsystem",
        "com.apple.loginwindow",
    };
    mach_port_t ca_port = MACH_PORT_NULL;
    for (size_t i = 0; i < sizeof(svcs) / sizeof(svcs[0]); i++) {
        mach_port_t p = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_look_up(bootstrap_port, svcs[i], &p);
        char lbl[96];
        snprintf(lbl, sizeof(lbl), "bootstrap:%s", svcs[i]);
        chk(lbl, kr == KERN_SUCCESS && p != MACH_PORT_NULL);
        if (strcmp(svcs[i], "com.apple.CARenderServer") == 0)
            ca_port = p;
        else if (p != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), p);
    }
    if (ca_port == MACH_PORT_NULL) {
        printf("HB-PHASE4-DESKTOP-GUI-FAIL fail=%d\n", g_fail);
        return 1;
    }

    /* Wait briefly for loginwindow session_ready=1 */
    ca_msg_desktop_ctrl_rep_t drep;
    memset(&drep, 0, sizeof(drep));
    double t0 = now_sec();
    while (now_sec() - t0 < 10.0) {
        if (ca_query_desktop(ca_port, &drep) == 0 && drep.session_ready == 1)
            break;
        usleep(100000);
    }
    chk("loginwindow-session-ready", drep.session_ready == 1);
    chk("loginwindow-marker-file", access("/tmp/loginwindow.ready", R_OK) == 0);

    /* 2. Open and mmap /dev/fb */
    int fbfd = open("/dev/fb", O_RDONLY);
    chk("fb-open", fbfd >= 0);
    if (fbfd < 0) {
        printf("HB-PHASE4-DESKTOP-GUI-FAIL fail=%d\n", g_fail);
        return 1;
    }
    struct fbtype fb;
    int stride = 0;
    memset(&fb, 0, sizeof(fb));
    int io_ok = (ioctl(fbfd, FBIOGTYPE, &fb) == 0 &&
                 ioctl(fbfd, FBIO_GETLINEWIDTH, &stride) == 0 &&
                 fb.fb_width > 0 && fb.fb_height > 0);
    chk("fb-geometry", io_ok);
    if (!io_ok) {
        close(fbfd);
        printf("HB-PHASE4-DESKTOP-GUI-FAIL fail=%d\n", g_fail);
        return 1;
    }
    size_t fb_bytes = (size_t)stride * (size_t)fb.fb_height;
    size_t pagesz = (size_t)getpagesize();
    size_t map_bytes = (fb_bytes + pagesz - 1) & ~(pagesz - 1);
    uint8_t *fb_map = mmap(NULL, map_bytes, PROT_READ, MAP_SHARED, fbfd, 0);
    chk("fb-mmap", fb_map != MAP_FAILED);
    if (fb_map == MAP_FAILED) {
        close(fbfd);
        printf("HB-PHASE4-DESKTOP-GUI-FAIL fail=%d\n", g_fail);
        return 1;
    }
    int tol = (fb.fb_depth == 16) ? 10 : 4;
    printf("HB-DGUI fb=%dx%d@%dbpp stride=%d\n",
           fb.fb_width, fb.fb_height, fb.fb_depth, stride);

    /* 3. Verify non-black desktop wallpaper & 26px top menu bar */
    uint8_t r = 0, g = 0, b = 0;
    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride,
                fb.fb_width - 40, fb.fb_height - 40, &r, &g, &b);
    printf("HB-DGUI desktop-bg(%d,%d)=%u,%u,%u\n",
           fb.fb_width - 40, fb.fb_height - 40, r, g, b);
    chk("desktop-wallpaper-nonblack", (r > 15 || g > 15 || b > 40));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride,
                fb.fb_width / 2, 12, &r, &g, &b);
    printf("HB-DGUI menubar(%d,12)=%u,%u,%u\n", fb.fb_width / 2, r, g, b);
    chk("menubar-26px-visible", (r > 190 && g > 195 && b > 200));

    /* 4. Create 2 overlapping titled windows */
    CGSConnectionID cid = 0;
    chk("sls-new-conn", SLSNewConnection(0, &cid) == kSLSErrorSuccess && cid != 0);
    unsigned int evport = MACH_PORT_NULL;
    chk("sls-event-port", SLSGetEventPort(cid, &evport) == kSLSErrorSuccess && evport != MACH_PORT_NULL);

    int win_w = 220, win_h = 160;
    int ax = 80, ay = 90;
    int bx = 170, by = 150;

    CGRect local_r = CGRectMake(0, 0, (CGFloat)win_w, (CGFloat)win_h);
    CGSRegionRef rgnA = NULL, rgnB = NULL;
    chk("rgnA-create", SLSNewRegionWithRect(&local_r, &rgnA) == kSLSErrorSuccess && rgnA != NULL);
    chk("rgnB-create", SLSNewRegionWithRect(&local_r, &rgnB) == kSLSErrorSuccess && rgnB != NULL);

    CGSWindowID widA = 0, widB = 0;
    chk("winA-create", SLSNewWindow(cid, 5, (float)ax, (float)ay, rgnA, &widA) == kSLSErrorSuccess && widA != 0);
    chk("winB-create", SLSNewWindow(cid, 5, (float)bx, (float)by, rgnB, &widB) == kSLSErrorSuccess && widB != 0);
    if (rgnA) SLSReleaseRegion(rgnA);
    if (rgnB) SLSReleaseRegion(rgnB);

    /* Window A: vibrant coral-red (230, 57, 70); Window B: vibrant emerald-teal (29, 185, 138) */
    IOSurfaceRef surfA = create_bgra_surface(win_w, win_h, 0xFFE63946u);
    IOSurfaceRef surfB = create_bgra_surface(win_w, win_h, 0xFF1DB98Au);
    chk("surfA-create", surfA != NULL);
    chk("surfB-create", surfB != NULL);

    chk("winA-surface", SLSSetWindowSurface(cid, widA, surfA) == kSLSErrorSuccess);
    chk("winB-surface", SLSSetWindowSurface(cid, widB, surfB) == kSLSErrorSuccess);
    chk("winA-title", ca_set_title(ca_port, widA, 1, "Alpha") == 0);
    chk("winB-title", ca_set_title(ca_port, widB, 1, "Beta") == 0);
    chk("winA-order", SLSOrderWindow(cid, widA, kCGSOrderAbove, 0) == kSLSErrorSuccess);
    chk("winB-order", SLSOrderWindow(cid, widB, kCGSOrderAbove, 0) == kSLSErrorSuccess);
    chk("win-flush", SLSFlushWindow(cid, widB, NULL, CGRectMake(0, 0, (CGFloat)win_w, (CGFloat)win_h)) == kSLSErrorSuccess);

    /* Verify initial overlap = Window B teal, exposed A = red, B close button = red */
    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, 190, 170, &r, &g, &b);
    printf("HB-DGUI init overlap(190,170)=%u,%u,%u\n", r, g, b);
    chk("init-overlap-is-winB", rgb_near(r, g, b, 29, 185, 138, tol));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, ax + 20, ay + 20, &r, &g, &b);
    printf("HB-DGUI init winA(%d,%d)=%u,%u,%u\n", ax + 20, ay + 20, r, g, b);
    chk("init-winA-red", rgb_near(r, g, b, 230, 57, 70, tol));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, bx + 14, by - 13, &r, &g, &b);
    printf("HB-DGUI init winB-close(%d,%d)=%u,%u,%u\n", bx + 14, by - 13, r, g, b);
    chk("init-winB-close-btn-red", (r > 220 && g < 130 && b < 120));

    drain_event_port(evport);

    /* Signal host QMP driver with exact coordinates */
    printf("HB-DESKTOP-GUI-READY disp=%dx%d ax=%d ay=%d bx=%d by=%d w=%d h=%d\n",
           fb.fb_width, fb.fb_height, ax, ay, bx, by, win_w, win_h);
    fflush(stdout);

    /* STEP 1: Wait for QMP cursor move near (620, 440) and verify cursor pixels */
    ca_msg_win_state_rep_t stA, stB;
    memset(&stA, 0, sizeof(stA));
    memset(&stB, 0, sizeof(stB));
    int step1_ok = 0;
    t0 = now_sec();
    while (now_sec() - t0 < 25.0) {
        if (ca_get_state(ca_port, widA, &stA) == 0 &&
            stA.cursor_x >= 605 && stA.cursor_x <= 635 &&
            stA.cursor_y >= 425 && stA.cursor_y <= 455) {
            step1_ok = 1;
            break;
        }
        usleep(50000);
    }
    printf("HB-DGUI step1 cursor=(%d,%d)\n", stA.cursor_x, stA.cursor_y);
    chk("step1-cursor-moved", step1_ok);

    /* Check framebuffer at cursor position for both white interior and dark border */
    int white_px = 0, dark_px = 0;
    for (int dy = 0; dy < 20; dy++) {
        for (int dx = 0; dx < 14; dx++) {
            int px = stA.cursor_x + dx;
            int py = stA.cursor_y + dy;
            if (px < 0 || py < 0 || px >= fb.fb_width || py >= fb.fb_height)
                continue;
            read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, px, py, &r, &g, &b);
            if (r > 240 && g > 240 && b > 240)
                white_px++;
            if (r < 35 && g < 35 && b < 45)
                dark_px++;
        }
    }
    printf("HB-DGUI step1 cursor-pixels white=%d dark=%d\n", white_px, dark_px);
    chk("step1-cursor-rendered", white_px >= 20 && dark_px >= 20);
    printf("HB-DESKTOP-STEP1-CURSOR-OK\n");
    fflush(stdout);

    /* STEP 2: Wait for QMP click-to-focus/raise Window A */
    int step2_ok = 0;
    t0 = now_sec();
    while (now_sec() - t0 < 25.0) {
        if (ca_get_state(ca_port, widA, &stA) == 0 &&
            ca_get_state(ca_port, widB, &stB) == 0 &&
            stA.focused == 1 && stA.z_order > stB.z_order) {
            step2_ok = 1;
            break;
        }
        usleep(50000);
    }
    printf("HB-DGUI step2 winA focused=%u z=%llu winB z=%llu active='%s'\n",
           stA.focused, (unsigned long long)stA.z_order,
           (unsigned long long)stB.z_order, stA.active_title);
    chk("step2-winA-focused-raised", step2_ok);
    chk("step2-menubar-active-alpha", strcmp(stA.active_title, "Alpha") == 0);

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, 190, 170, &r, &g, &b);
    printf("HB-DGUI step2 overlap(190,170)=%u,%u,%u\n", r, g, b);
    chk("step2-overlap-now-winA-red", rgb_near(r, g, b, 230, 57, 70, tol));
    printf("HB-DESKTOP-STEP2-RAISE-OK\n");
    fflush(stdout);

    /* STEP 3: Wait for QMP titlebar drag of Window A to new origin */
    int step3_ok = 0;
    t0 = now_sec();
    while (now_sec() - t0 < 25.0) {
        if (ca_get_state(ca_port, widA, &stA) == 0 &&
            stA.x >= ax + 100 && stA.y >= ay + 50 && stA.cursor_btn == 0) {
            step3_ok = 1;
            break;
        }
        usleep(50000);
    }
    printf("HB-DGUI step3 winA origin=(%d,%d) (was %d,%d)\n", stA.x, stA.y, ax, ay);
    chk("step3-winA-dragged", step3_ok);

    /* Verify Window A's red pixels at NEW position and cleared at OLD position */
    int nx = stA.x, ny = stA.y;
    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, nx + 30, ny + 30, &r, &g, &b);
    printf("HB-DGUI step3 new-winA(%d,%d)=%u,%u,%u\n", nx + 30, ny + 30, r, g, b);
    chk("step3-new-pos-winA-red", rgb_near(r, g, b, 230, 57, 70, tol));

    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, ax + 20, ay + 20, &r, &g, &b);
    printf("HB-DGUI step3 old-winA(%d,%d)=%u,%u,%u\n", ax + 20, ay + 20, r, g, b);
    chk("step3-old-pos-cleared", !rgb_near(r, g, b, 230, 57, 70, 20));

    printf("HB-DESKTOP-STEP3-DRAG-OK nx=%d ny=%d\n", nx, ny);
    fflush(stdout);

    /* STEP 4: Wait for QMP close-button click on Window A + keyboard event */
    uint32_t prev_ev_seq = stA.event_seq;
    int step4_ok = 0;
    t0 = now_sec();
    while (now_sec() - t0 < 25.0) {
        if (ca_get_state(ca_port, widA, &stA) == 0 &&
            stA.onscreen == 0 && stA.closed_by_wm == 1 &&
            stA.event_seq > prev_ev_seq) {
            step4_ok = 1;
            break;
        }
        usleep(50000);
    }
    printf("HB-DGUI step4 winA onscreen=%u closed_by_wm=%u focused_wid=%u ev_seq=%u\n",
           stA.onscreen, stA.closed_by_wm, stA.focused_wid, stA.event_seq);
    chk("step4-winA-closed-by-wm", step4_ok);
    chk("step4-focus-returned-winB", stA.focused_wid == widB);

    /* Verify closed Window A pixels are cleared at its dragged position (outside B) */
    int check_x = nx + win_w - 20;
    int check_y = ny + win_h - 20;
    if (check_x >= fb.fb_width) check_x = fb.fb_width - 10;
    if (check_y >= fb.fb_height) check_y = fb.fb_height - 10;
    read_fb_rgb(fb_map, (uint32_t)fb.fb_depth, (uint32_t)stride, check_x, check_y, &r, &g, &b);
    printf("HB-DGUI step4 closed-area(%d,%d)=%u,%u,%u\n", check_x, check_y, r, g, b);
    chk("step4-closed-winA-cleared", !rgb_near(r, g, b, 230, 57, 70, 20));

    int wakeups = drain_event_port(evport);
    printf("HB-DGUI step4 client-event-wakeups=%d\n", wakeups);
    chk("step4-client-events-forwarded", wakeups > 0);

    printf("HB-DESKTOP-STEP4-CLOSE-OK\n");
    fflush(stdout);

    /* Give host QMP driver 2s to capture after.png before cleanup */
    sleep(2);

    SLSOrderWindow(cid, widB, kCGSOrderOut, 0);
    CFRelease(surfA);
    CFRelease(surfB);
    SLSReleaseConnection(cid);
    mach_port_deallocate(mach_task_self(), ca_port);
    munmap(fb_map, map_bytes);
    close(fbfd);

    if (g_fail == 0) {
        printf("HB-PHASE4-DESKTOP-GUI-PASS fail=0\n");
        return 0;
    }
    printf("HB-PHASE4-DESKTOP-GUI-FAIL fail=%d\n", g_fail);
    return 1;
}
