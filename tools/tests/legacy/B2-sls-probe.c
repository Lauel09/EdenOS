/* B2 item 2: SLS cursor functions must reach the CG->WS cursor path.
 * Compiled for the guest (ravyn toolchain) and the host (Apple SDK).  Names
 * come from the SDK SkyLight.tbd; behavior from host probes.  No Apple binary
 * is disassembled. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>

#define P(...) do { printf(__VA_ARGS__); fflush(stdout); } while (0)

int main(void) {
    P("B2SLS-BEGIN\n");
#ifdef __ravynos__
    /* Signatures: Docs/specs/skylight-abi-audit.md sections 1-2 (cid first,
     * CGError return, float warp coordinates). */
    extern int SLSMainConnectionID(void);
    extern int SLSHideCursor(int), SLSShowCursor(int);
    extern int SLSWarpCursorPosition(int, float, float);
    extern int SLSGetCurrentCursorLocation(int, CGPoint *);
    CGPoint p;
    int cid = SLSMainConnectionID();
    p.x = -1; p.y = -1;
    SLSGetCurrentCursorLocation(cid, &p);
    P("SLS_LOC_INITIAL=%.0f,%.0f\n", (double)p.x, (double)p.y);
    SLSWarpCursorPosition(cid, 444.0f, 555.0f);
    SLSGetCurrentCursorLocation(cid, &p);
    P("SLS_LOC_AFTER_SLS_WARP=%.0f,%.0f\n", (double)p.x, (double)p.y);
    SLSHideCursor(cid);
    P("SLS_HIDE_DONE\n");
    SLSShowCursor(cid);
    P("SLS_SHOW_DONE\n");
#else
    /* Host reference: public CG cursor entry points (Apple returns 0).  The
     * SLS spellings are private; their signatures are not in public headers. */
    CGError e = CGDisplayHideCursor(CGMainDisplayID());
    P("HIDE_RC=%d\n", (int)e);
    e = CGWarpMouseCursorPosition(CGPointMake(222.0, 333.0));
    P("WARP_RC=%d\n", (int)e);
    e = CGDisplayShowCursor(CGMainDisplayID());
    P("SHOW_RC=%d\n", (int)e);
    P("HOST_CG_DONE\n");
#endif
    P("B2SLS-END\n");
    return 0;
}
