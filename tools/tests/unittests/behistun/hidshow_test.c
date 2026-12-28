/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific cross-process process hide/show proof (#183).
 *   child: create a red SkyLight window and stay alive.
 *   hide <pid> <wid> / show <pid> <wid>: call ShowHideProcess and verify
 *   IsProcessVisible, SLSGetProcessHidden and server SLSGetWindowOnScreen.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include <SkyLight/SkyLight.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Process Manager ABI from HIServices.h (declared here because the SDK's
 * HIServices and SkyLight headers both include unguarded CGGeometry.h). */
extern int16_t GetProcessForPID(int pid, ProcessSerialNumber *PSN);
extern unsigned char IsProcessVisible(const ProcessSerialNumber *PSN);
extern int16_t ShowHideProcess(const ProcessSerialNumber *PSN, unsigned char visible);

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

static int run_child(void) {
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        printf("child connect failed\n");
        return 1;
    }
    CGRect rect = CGRectMake(320.0, 220.0, 480.0, 320.0);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != 0 || rgn == NULL) {
        printf("child region failed\n");
        return 1;
    }
    CGSWindowID wid = 0;
    int rc = SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid);
    SLSReleaseRegion(rgn);
    if (rc != 0 || wid == 0) {
        printf("child window failed rc=%d\n", rc);
        return 1;
    }
    IOSurfaceRef surf = make_red_surface(480, 320);
    if (surf == NULL) {
        printf("child surface failed\n");
        return 1;
    }
    rc = SLSSetWindowSurface(cid, wid, surf);
    if (rc != 0) {
        printf("child set surface failed rc=%d\n", rc);
        return 1;
    }
    rc = SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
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
    fprintf(stderr, "usage: %s child | hide|show <pid> <wid>\n", argv[0]);
    return 2;
}
