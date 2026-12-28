/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 CoreGraphics parity probe: display modes, legacy CGS mode table,
 * cursor/display queries, and event posting/tap access. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <ApplicationServices/ApplicationServices.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern boolean_t CGCursorIsVisible(void);
extern size_t CGDisplayBitsPerPixel(CGDirectDisplayID display);
extern boolean_t CGDisplayIsCaptured(CGDirectDisplayID display);
extern CFDictionaryRef CGDisplayBestModeForParametersAndRefreshRate(
    CGDirectDisplayID display, size_t bitsPerPixel, size_t width, size_t height,
    double refreshRate, boolean_t *outExactMatch);

static double num(CFDictionaryRef d, CFStringRef key) {
    CFNumberRef n = d ? (CFNumberRef)CFDictionaryGetValue(d, key) : NULL;
    double v = 0.0;
    if (n && CFGetTypeID(n) == CFNumberGetTypeID())
        CFNumberGetValue(n, kCFNumberDoubleType, &v);
    return v;
}

int main(void) {
    setbuf(stdout, NULL);
    CGDirectDisplayID maind = CGMainDisplayID();
    printf("CHECK main_nonzero: %d\n", maind != 0);
    int initial_vis = CGCursorIsVisible() ? 1 : 0;
    CGError he = CGDisplayHideCursor(kCGNullDirectDisplay);
    int hidden_vis = CGCursorIsVisible() ? 1 : 0;
    CGError se = CGDisplayShowCursor(kCGNullDirectDisplay);
    int shown_vis = CGCursorIsVisible() ? 1 : 0;
    printf("CHECK cursor_hide_show: %d %d %d %d\n", (int)he, (int)se,
           !hidden_vis, shown_vis == initial_vis);
    printf("CHECK bpp_main_32: %d\n", CGDisplayBitsPerPixel(maind) == 32);
    printf("CHECK bpp_zero_32: %d\n", CGDisplayBitsPerPixel(0) == 32);
    printf("CHECK captured_zero: %d %d\n", (int)CGDisplayIsCaptured(maind),
           (int)CGDisplayIsCaptured(0));

    size_t w = CGDisplayPixelsWide(maind), h = CGDisplayPixelsHigh(maind);
    printf("CHECK main_size_pos: %d\n", w > 0 && h > 0);
    boolean_t exact = 0;
    CFDictionaryRef bm = CGDisplayBestModeForParametersAndRefreshRate(maind, 32, w, h, 0, &exact);
    printf("CHECK best_nonnull: %d\n", bm != NULL);
    if (bm) {
        printf("CHECK best_fields: w_pos=%d h_pos=%d bpp32=%d refresh_pos=%d has_mode=%d\n",
               num(bm, CFSTR("Width")) > 0, num(bm, CFSTR("Height")) > 0,
               num(bm, CFSTR("BitsPerPixel")) == 32, num(bm, CFSTR("RefreshRate")) > 0,
               CFDictionaryContainsKey(bm, CFSTR("Mode")));
        CFRelease(bm);
    }
    CGDisplayConfigRef cfg = NULL;
    CGError be = CGBeginDisplayConfiguration(&cfg);
    printf("CHECK begin_cfg: %d nonnull=%d\n", (int)be, cfg != NULL);
    if (cfg) {
        printf("CHECK cfg_null_mode: %d\n", (int)CGConfigureDisplayMode(cfg, maind, NULL));
        printf("CHECK cfg_null_cfg: %d\n", (int)CGConfigureDisplayMode(NULL, maind, NULL));
        printf("CHECK cancel_cfg: %d\n", (int)CGCancelDisplayConfiguration(cfg));
    }

    int (*getn)(CGDirectDisplayID, int *) = dlsym(RTLD_DEFAULT, "CGSGetNumberOfDisplayModes");
    int (*getdesc)(CGDirectDisplayID, int, void *, int) =
        dlsym(RTLD_DEFAULT, "CGSGetDisplayModeDescriptionOfLength");
    int (*cfgmode)(void *, CGDirectDisplayID, int) =
        dlsym(RTLD_DEFAULT, "CGSConfigureDisplayMode");
    printf("CHECK cgs_syms: %d %d %d\n", getn != NULL, getdesc != NULL, cfgmode != NULL);
    if (getn && getdesc) {
        int n = -1;
        int r = getn(maind, &n);
        printf("CHECK cgs_getn: r=%d pos=%d\n", r, n > 0);
        unsigned char buf[256];
        memset(buf, 0, sizeof(buf));
        int r2 = getdesc(maind, 0, buf, sizeof(buf));
        printf("CHECK cgs_desc0: r=%d\n", r2);
        if (r2 == 0) {
            unsigned int *u = (unsigned int *)buf;
            printf("CHECK cgs_desc_fields: idx=%u w_pos=%d h_pos=%d bpc8=%d bpp32=%d row_pos=%d\n",
                   u[0], u[2] > 0, u[3] > 0, u[4] == 8, u[6] == 32, u[5] > 0);
            printf("CHECK cgs_desc_encoding: %.32s\n", (char *)(buf + 48));
        }
        memset(buf, 0, sizeof(buf));
        printf("CHECK cgs_desc_oob: %d\n", getdesc(maind, n + 5, buf, sizeof(buf)));
        memset(buf, 0, sizeof(buf));
        printf("CHECK cgs_desc_short: %d\n", getdesc(maind, 0, buf, 8));
        if (cfgmode) {
            printf("CHECK cgs_cfg_null: %d\n", cfgmode(NULL, maind, 0));
        }
    }

    printf("CHECK preflight_post: %d\n", CGPreflightPostEventAccess() ? 1 : 0);
    CFMachPortRef tap0 = CGEventTapCreateForPid(0, kCGHeadInsertEventTap,
                                                kCGEventTapOptionListenOnly,
                                                kCGEventMaskForAllEvents, NULL, NULL);
    printf("CHECK tappid_0_null: %d\n", tap0 == NULL);
    if (tap0) CFRelease(tap0);
    CGEventRef ev = CGEventCreateMouseEvent(NULL, kCGEventMouseMoved,
                                            CGPointMake(10, 10), kCGMouseButtonLeft);
    printf("CHECK ev_nonnull: %d type5=%d\n", ev != NULL, ev && CGEventGetType(ev) == 5);
    if (ev) {
        CGEventPostToPid(getpid(), ev);
        CGEventPostToPid(-1, ev);
        printf("CHECK post_to_pid: ok=1\n");
        CFRelease(ev);
    }
    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-COREGRAPHICS-DONE\n");
    return 0;
}
