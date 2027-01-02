/* A3 item 3 gate: CGDisplay cursor entry points (public CoreGraphics API)
 * plus the SLS cursor spellings ravyn adds for AppKit.  Compiled unchanged for
 * host and guest; only return codes and the warped position are printed. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>

int main(void) {
    CGError e;
    printf("A3CURSOR-BEGIN\n");
    e = CGDisplayHideCursor(CGMainDisplayID());
    printf("HIDE_RC=%d\n", (int)e);
    e = CGWarpMouseCursorPosition(CGPointMake(111.0, 222.0));
    printf("WARP_RC=%d\n", (int)e);
    e = CGDisplayShowCursor(CGMainDisplayID());
    printf("SHOW_RC=%d\n", (int)e);
#if defined(__edenos__) || defined(__ravynos__)
    /* Clean-room SkyLight cursor ABI signatures. */
    extern int SLSMainConnectionID(void);
    extern int SLSHideCursor(int), SLSShowCursor(int), SLSWarpCursorPosition(int, float, float);
    extern int SLSGetCurrentCursorLocation(int, CGPoint *);
    CGPoint p;
    int cid = SLSMainConnectionID();
    SLSHideCursor(cid);
    SLSWarpCursorPosition(cid, 333.0f, 444.0f);
    SLSGetCurrentCursorLocation(cid, &p);
    printf("SLS_WARP_X=%.0f Y=%.0f\n", (double)p.x, (double)p.y);
    SLSShowCursor(cid);
#endif
    printf("A3CURSOR-END\n");
    return 0;
}
