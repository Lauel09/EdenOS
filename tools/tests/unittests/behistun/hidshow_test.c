/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific cross-process process hide/show proof (#183).
 *   child: create a red SkyLight window and stay alive.
 *   hide <pid> <wid> / show <pid> <wid>: call ShowHideProcess and verify
 *   IsProcessVisible, SLSGetProcessHidden and server SLSGetWindowOnScreen.
 *   shield: hidden apps cannot show ordinary windows, but shield windows are
 *   never hidden and can still be shown while hidden.
 *   lw <CMD>: send one command to loginwindow's control socket.
 *   hidepid <pid>: attempt ShowHideProcess(pid, false) and report status.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include <SkyLight/SkyLight.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/* Process Manager ABI from HIServices.h (declared here because the SDK's
 * HIServices and SkyLight headers both include unguarded CGGeometry.h). */
extern int16_t GetProcessForPID(int pid, ProcessSerialNumber *PSN);
extern unsigned char IsProcessVisible(const ProcessSerialNumber *PSN);
extern int16_t ShowHideProcess(const ProcessSerialNumber *PSN, unsigned char visible);

/* CA_SHIELDING_WINDOW_LEVEL in CoreServices/SkyLightServer/CARenderProto.h. */
#define BEHISTUN_SHIELDING_LEVEL 2147483629

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

static IOSurfaceRef make_red_surface(uint32_t w, uint32_t h) {
    uint32_t bpe = 4, bpr = w * bpe;
    int32_t pfmt = (int32_t)'BGRA';
    CFNumberRef nw = CFNumberCreate(NULL, kCFNumberSInt32Type, &w);
    CFNumberRef nh = CFNumberCreate(NULL, kCFNumberSInt32Type, &h);
    CFNumberRef nbpe = CFNumberCreate(NULL, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(NULL, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(NULL, kCFNumberSInt32Type, &pfmt);
    const void *keys[5] = {kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement,
                           kIOSurfaceBytesPerRow, kIOSurfacePixelFormat};
    const void *vals[5] = {nw, nh, nbpe, nbpr, npfmt};
    CFDictionaryRef d = CFDictionaryCreate(NULL, keys, vals, 5,
                                           &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef surf = IOSurfaceCreate(d);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr);
    CFRelease(npfmt); CFRelease(d);
    if (!surf) return NULL;
    IOSurfaceLock(surf, 0, NULL);
    unsigned char *base = (unsigned char *)IOSurfaceGetBaseAddress(surf);
    size_t stride = IOSurfaceGetBytesPerRow(surf);
    for (uint32_t y = 0; y < h; y++) {
        unsigned char *row = base + y * stride;
        for (uint32_t x = 0; x < w; x++) {
            row[x * 4 + 0] = 0;
            row[x * 4 + 1] = 0;
            row[x * 4 + 2] = 0xff;
            row[x * 4 + 3] = 0xff;
        }
    }
    IOSurfaceUnlock(surf, 0, NULL);
    return surf;
}

static int make_window(CGSConnectionID cid, float x, float y, uint32_t w, uint32_t h,
                       CGSWindowID *outWid) {
    CGRect rect = CGRectMake(x, y, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != 0 || rgn == NULL)
        return -1;
    CGSWindowID wid = 0;
    int rc = SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid);
    SLSReleaseRegion(rgn);
    if (rc != 0 || wid == 0)
        return -2;
    IOSurfaceRef surf = make_red_surface(w, h);
    if (surf == NULL)
        return -3;
    rc = SLSSetWindowSurface(cid, wid, surf);
    CFRelease(surf);
    if (rc != 0)
        return -4;
    *outWid = wid;
    return 0;
}

static int run_child(void) {
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        printf("child connect failed\n");
        return 1;
    }
    CGSWindowID wid = 0;
    if (make_window(cid, 320.0f, 220.0f, 480, 320, &wid) != 0) {
        printf("child window failed\n");
        return 1;
    }
    int rc = SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
    if (rc != 0) {
        printf("child order failed rc=%d\n", rc);
        return 1;
    }
    const char *info = "/tmp/behistun183-child.info";
    FILE *f = fopen(info, "w");
    if (f) {
        fprintf(f, "pid=%d wid=%u\n", (int)getpid(), (unsigned)wid);
        fclose(f);
    }
    for (;;) sleep(60);
    return 0;
}

static int run_toggle(int visible, pid_t pid, uint32_t wid) {
    ProcessSerialNumber psn;
    memset(&psn, 0, sizeof(psn));
    OSErr prc = GetProcessForPID(pid, &psn);
    ck("psn_lookup", prc, 0);
    OSErr sh_rc = ShowHideProcess(&psn, visible ? true : false);
    ck("showhide_rc", sh_rc, 0);
    Boolean vis = IsProcessVisible(&psn);
    ck("is_visible", vis ? 1 : 0, visible ? 1 : 0);
    int hidden = -1;
    int hrc = SLSGetProcessHidden((int)pid, &hidden);
    ck("server_hidden_rc", hrc, 0);
    ck("server_hidden", hidden, visible ? 0 : 1);
    CGSConnectionID cid = SLSMainConnectionID();
    int onscreen = -1;
    int orc = SLSGetWindowOnScreen(cid, wid, &onscreen);
    ck("onscreen_rc", orc, 0);
    ck("onscreen", onscreen, visible ? 1 : 0);
    return 0;
}

static int run_shield(void) {
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        printf("shield connect failed\n");
        return 1;
    }
    CGSWindowID normal = 0, shield1 = 0, shield2 = 0;
    int rc = make_window(cid, 260.0f, 190.0f, 420, 260, &normal);
    ck("normal_create", rc, 0);
    rc = make_window(cid, 300.0f, 210.0f, 360, 220, &shield1);
    ck("shield1_create", rc, 0);
    rc = make_window(cid, 340.0f, 230.0f, 300, 180, &shield2);
    ck("shield2_create", rc, 0);
    ck("normal_order", SLSOrderWindow(cid, normal, kCGSOrderAbove, 0), 0);
    ck("shield1_level", SLSSetWindowLevel(cid, shield1, BEHISTUN_SHIELDING_LEVEL), 0);
    ck("shield1_order", SLSOrderWindow(cid, shield1, kCGSOrderAbove, 0), 0);

    ProcessSerialNumber self;
    memset(&self, 0, sizeof(self));
    ck("self_psn", GetProcessForPID(getpid(), &self), 0);
    ck("self_hide", ShowHideProcess(&self, false), 0);
    ck("self_hidden", IsProcessVisible(&self), 0);
    int hidden = -1;
    ck("self_hidden_state_rc", SLSGetProcessHidden((int)getpid(), &hidden), 0);
    ck("self_hidden_state", hidden, 1);

    int onscreen = -1;
    ck("normal_hidden_rc", SLSGetWindowOnScreen(cid, normal, &onscreen), 0);
    ck("normal_hidden", onscreen, 0);
    onscreen = -1;
    ck("shield1_kept_rc", SLSGetWindowOnScreen(cid, shield1, &onscreen), 0);
    ck("shield1_kept", onscreen, 1);

    /* A hidden app must still be able to show a new shield window. */
    ck("shield2_level", SLSSetWindowLevel(cid, shield2, BEHISTUN_SHIELDING_LEVEL), 0);
    ck("shield2_order_hidden", SLSOrderWindow(cid, shield2, kCGSOrderAbove, 0), 0);
    onscreen = -1;
    ck("shield2_onscreen_rc", SLSGetWindowOnScreen(cid, shield2, &onscreen), 0);
    ck("shield2_onscreen", onscreen, 1);
    ck("still_hidden", IsProcessVisible(&self), 0);

    ck("self_show", ShowHideProcess(&self, true), 0);
    onscreen = -1;
    ck("normal_restored_rc", SLSGetWindowOnScreen(cid, normal, &onscreen), 0);
    ck("normal_restored", onscreen, 1);
    onscreen = -1;
    ck("shield1_still_on_rc", SLSGetWindowOnScreen(cid, shield1, &onscreen), 0);
    ck("shield1_still_on", onscreen, 1);
    ck("shown", IsProcessVisible(&self), 1);
    return 0;
}

static int run_lw_cmd(const char *cmd) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        printf("ERR socket errno=%d\n", errno);
        return 1;
    }
    struct sockaddr_un sun;
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    snprintf(sun.sun_path, sizeof(sun.sun_path), "/var/run/eden-loginwindow.sock");
    if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) != 0) {
        printf("ERR connect errno=%d\n", errno);
        close(fd);
        return 1;
    }
    char req[256];
    snprintf(req, sizeof(req), "%s\n", cmd);
    (void)write(fd, req, strlen(req));
    char reply[512];
    ssize_t n = read(fd, reply, sizeof(reply) - 1);
    if (n < 0) n = 0;
    reply[n] = '\0';
    char *nl = strpbrk(reply, "\r\n");
    if (nl) *nl = '\0';
    printf("%s\n", reply);
    close(fd);
    return 0;
}

static int run_hidepid(pid_t pid) {
    ProcessSerialNumber psn;
    memset(&psn, 0, sizeof(psn));
    OSErr prc = GetProcessForPID(pid, &psn);
    OSErr hrc = 9999;
    if (prc == 0)
        hrc = ShowHideProcess(&psn, false);
    int hidden = -1;
    int grc = SLSGetProcessHidden((int)pid, &hidden);
    printf("PSN_RC=%d HIDE_RC=%d HIDDEN_RC=%d HIDDEN=%d\n",
           (int)prc, (int)hrc, grc, hidden);
    return 0;
}

int main(int argc, char **argv) {
    setbuf(stdout, NULL);
    if (argc >= 2 && strcmp(argv[1], "child") == 0) {
        return run_child();
    }
    if (argc >= 4 && (strcmp(argv[1], "hide") == 0 || strcmp(argv[1], "show") == 0)) {
        pid_t pid = (pid_t)atoi(argv[2]);
        uint32_t wid = (uint32_t)strtoul(argv[3], NULL, 0);
        run_toggle(strcmp(argv[1], "show") == 0, pid, wid);
        printf("FAILS=%d\n", g_fails);
        printf("BEHISTUN-ISSUE183-EDEN-HIDESHOW-DONE\n");
        return g_fails == 0 ? 0 : 1;
    }
    if (argc >= 2 && strcmp(argv[1], "shield") == 0) {
        run_shield();
        printf("FAILS=%d\n", g_fails);
        printf("BEHISTUN-ISSUE183-EDEN-HIDESHOW-DONE\n");
        return g_fails == 0 ? 0 : 1;
    }
    if (argc >= 3 && strcmp(argv[1], "lw") == 0) {
        return run_lw_cmd(argv[2]);
    }
    if (argc >= 3 && strcmp(argv[1], "hidepid") == 0) {
        return run_hidepid((pid_t)atoi(argv[2]));
    }
    fprintf(stderr, "usage: %s child | hide|show <pid> <wid> | shield | lw <cmd> | hidepid <pid>\n",
            argv[0]);
    return 2;
}
