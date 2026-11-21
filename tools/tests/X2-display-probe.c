/*
 * X2 display-services host-vs-guest probe.
 *
 * Compiled unchanged for the macOS host and the ravynOS guest.  Lines named
 * DSP_*OK / DSP_*RC / DSP_*VALID are deterministic observations of Apple's
 * public Quartz Display Services behavior and are compared between host and
 * guest.  DSP_*VALUE lines are machine-specific values; the shell gate checks
 * those against the guest's 1280x800 framebuffer instead.
 *
 * The platform's public CGGeometry.h supplies CGRect/CGSize/CGFloat (its
 * CGFloat is the ABI-correct width: double on Apple 64-bit, float in ravyn's
 * current header).  Function declarations are the public ABI shapes from
 * Apple's CGDirectDisplay.h.  No closed binary was inspected.
 */
#include <stdio.h>
#include <sys/types.h>
#include <CoreGraphics/CGGeometry.h>

typedef int CGError;
typedef unsigned int u32;
typedef unsigned int CGDirectDisplayID;
typedef struct CGDisplayMode *X2DisplayModeRef;

#define kX2NullDisplay 0

extern CGDirectDisplayID CGMainDisplayID(void);
extern CGError CGGetActiveDisplayList(u32 maxDisplays,
        CGDirectDisplayID *activeDisplays, u32 *displayCount);
extern CGRect CGDisplayBounds(CGDirectDisplayID display);
extern size_t CGDisplayPixelsWide(CGDirectDisplayID display);
extern size_t CGDisplayPixelsHigh(CGDirectDisplayID display);
extern X2DisplayModeRef CGDisplayCopyDisplayMode(CGDirectDisplayID display);
extern size_t CGDisplayModeGetWidth(X2DisplayModeRef mode);
extern size_t CGDisplayModeGetHeight(X2DisplayModeRef mode);
extern double CGDisplayModeGetRefreshRate(X2DisplayModeRef mode);
extern int CGDisplayIsMain(CGDirectDisplayID display);
extern CGSize CGDisplayScreenSize(CGDirectDisplayID display);

int main(void)
{
    printf("X2DSP-BEGIN\n");

    CGDirectDisplayID main = CGMainDisplayID();
    printf("DSP_MAIN_VALID=%d\n", main != kX2NullDisplay);

    CGDirectDisplayID list[8] = {0};
    u32 n = 0;
    printf("DSP_ACTIVE_RC=%d\n", CGGetActiveDisplayList(8, list, &n));
    printf("DSP_ACTIVE_COUNT_OK=%d\n", n > 0 && n <= 8);
    u32 n0 = 0;
    printf("DSP_ACTIVE_0_RC=%d\n", CGGetActiveDisplayList(0, list, &n0));
    printf("DSP_ACTIVE_0_COUNT_OK=%d\n", n0 <= 8);

    CGRect b = CGDisplayBounds(main);
    printf("DSP_BOUNDS_ORIGIN0=%d\n", b.origin.x == 0 && b.origin.y == 0);
    printf("DSP_BOUNDS_W_VALUE=%.0f\n", (double)b.size.width);
    printf("DSP_BOUNDS_H_VALUE=%.0f\n", (double)b.size.height);

    size_t pw = CGDisplayPixelsWide(main);
    size_t ph = CGDisplayPixelsHigh(main);
    printf("DSP_PIXW_VALUE=%zu\n", pw);
    printf("DSP_PIXH_VALUE=%zu\n", ph);
    printf("DSP_PIXW_MATCHES_BOUNDS=%d\n", (double)pw == (double)b.size.width);
    printf("DSP_PIXH_MATCHES_BOUNDS=%d\n", (double)ph == (double)b.size.height);

    X2DisplayModeRef mode = CGDisplayCopyDisplayMode(main);
    printf("DSP_MODE_NONNULL=%d\n", mode != NULL);
    printf("DSP_MODE_W_VALUE=%zu\n", mode ? CGDisplayModeGetWidth(mode) : 0);
    printf("DSP_MODE_H_VALUE=%zu\n", mode ? CGDisplayModeGetHeight(mode) : 0);
    printf("DSP_MODE_W0=%zu\n", CGDisplayModeGetWidth(NULL));
    printf("DSP_MODE_H0=%zu\n", CGDisplayModeGetHeight(NULL));
    printf("DSP_MODE_REFRESH0=%d\n", CGDisplayModeGetRefreshRate(NULL) == 0);

    printf("DSP_ISMAIN_MAIN=%d\n", CGDisplayIsMain(main));
    CGSize ss = CGDisplayScreenSize(main);
    printf("DSP_SCREENSIZE_POS=%d\n", ss.width > 0 && ss.height > 0);

    printf("X2DSP-END\n");
    return 0;
}
