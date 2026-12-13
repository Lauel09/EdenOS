/* SPDX-License-Identifier: MPL-2.0
 * NEON-cgdisplay-probe.c -- Host-vs-guest differential probe for CANON Phase 4D(a):
 * CGMainDisplayID, CGDisplayBounds, CGGetActiveDisplayList backed by SkyLight
 * (no ravynOS rpc.h WindowServer dependency; runtime display geometry).
 *
 * Built once on macOS arm64 against real CoreGraphics/SkyLight and run
 * unmodified in EdenOS guest. Every NEON-CGD-CHK line checks deterministic
 * invariants (booleans, error codes, consistency between CG and SL APIs).
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <CoreGraphics/CoreGraphics.h>

extern unsigned int SLMainDisplayID(void);
extern CGRect SLDisplayBounds(unsigned int display);
extern int SLSGetActiveDisplayList(unsigned int maxDisplays, void *list,
                                   unsigned int *count);

static int g_fail = 0;

static void chk(const char *name, long got, long want)
{
    printf("NEON-CGD-CHK %s %ld\n", name, got);
    if (got != want)
        g_fail++;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    CGDirectDisplayID mainID = CGMainDisplayID();
    unsigned int slMain = SLMainDisplayID();
    chk("main-eq-sl", mainID == (CGDirectDisplayID)slMain, 1);
    chk("main-stable", CGMainDisplayID() == mainID, 1);

    /* Display presence: in a graphical session (macOS host desktop or guest
     * with -device ramfb), mainID != 0 and bounds are positive. */
    int has_disp = (mainID != 0);
    chk("has-display", has_disp, 1);

    CGRect cgBounds = CGDisplayBounds(mainID);
    CGRect slBounds = SLDisplayBounds(slMain);
    chk("bounds-eq-sl",
        cgBounds.origin.x == slBounds.origin.x &&
        cgBounds.origin.y == slBounds.origin.y &&
        cgBounds.size.width == slBounds.size.width &&
        cgBounds.size.height == slBounds.size.height, 1);
    chk("bounds-origin-zero",
        cgBounds.origin.x == 0 && cgBounds.origin.y == 0, 1);
    chk("bounds-positive",
        cgBounds.size.width > 0 && cgBounds.size.height > 0, 1);
    chk("pixels-wide-eq-bounds",
        CGDisplayPixelsWide(mainID) == (size_t)cgBounds.size.width, 1);
    chk("pixels-high-eq-bounds",
        CGDisplayPixelsHigh(mainID) == (size_t)cgBounds.size.height, 1);

    /* Invalid display IDs must return zero bounds */
    CGRect b0 = CGDisplayBounds(0);
    CGRect bbad = CGDisplayBounds(0xdeadbeefu);
    chk("bounds-zero-id",
        b0.origin.x == 0 && b0.origin.y == 0 &&
        b0.size.width == 0 && b0.size.height == 0, 1);
    chk("bounds-bad-id",
        bbad.origin.x == 0 && bbad.origin.y == 0 &&
        bbad.size.width == 0 && bbad.size.height == 0, 1);

    /* CGGetActiveDisplayList edge cases & parity with SLS */
    uint32_t cnt = 99;
    CGError e1 = CGGetActiveDisplayList(0, NULL, &cnt);
    chk("active-null-rc", e1, kCGErrorSuccess);
    chk("active-count-ge1", cnt >= 1, 1);

    CGDirectDisplayID sentinel = 0x12345678u;
    uint32_t cnt2 = 99;
    CGError e2 = CGGetActiveDisplayList(0, &sentinel, &cnt2);
    chk("active-max0-rc", e2, kCGErrorSuccess);
    chk("active-max0-count-eq", cnt2 == cnt, 1);
    chk("active-max0-buf-untouched", sentinel == 0x12345678u, 1);

    CGDirectDisplayID list[8] = {0};
    uint32_t cnt3 = 99;
    CGError e3 = CGGetActiveDisplayList(8, list, &cnt3);
    chk("active-list-rc", e3, kCGErrorSuccess);
    chk("active-list-count-eq", cnt3 == cnt, 1);
    int found_main = 0;
    for (uint32_t i = 0; i < cnt3 && i < 8; i++)
        if (list[i] == mainID)
            found_main = 1;
    chk("active-list-has-main", found_main, 1);

    /* NULL displayCount must succeed (host-measured: returns 0) */
    CGError e4 = CGGetActiveDisplayList(8, list, NULL);
    chk("active-null-count-rc", e4, kCGErrorSuccess);

    /* Parity with SLSGetActiveDisplayList */
    unsigned int slCnt = 99;
    CGDirectDisplayID slList[8] = {0};
    int slRc = SLSGetActiveDisplayList(8, slList, &slCnt);
    chk("sl-active-rc", slRc, 0);
    chk("sl-active-count-eq", slCnt == cnt3, 1);
    chk("sl-active-first-eq", cnt3 > 0 && slList[0] == list[0], 1);

    /* Display predicates */
    chk("is-main", CGDisplayIsMain(mainID) ? 1 : 0, 1);
    chk("is-active", CGDisplayIsActive(mainID) ? 1 : 0, 1);
    chk("is-online", CGDisplayIsOnline(mainID) ? 1 : 0, 1);
    chk("bad-not-main", CGDisplayIsMain(0xdeadbeefu) ? 1 : 0, 0);

    printf("NEON-CGD-INFO main=%u bounds=%.0fx%.0f active=%u\n",
           mainID, cgBounds.size.width, cgBounds.size.height, cnt3);
    printf("NEON-CGD-DONE fail=%d\n", g_fail);
    return g_fail ? 1 : 0;
}
