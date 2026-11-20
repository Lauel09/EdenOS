/*
 * W4 host-vs-guest probe for the SkyLight/CGS boundary.
 *
 * Compiled unmodified for the macOS host and the ravynOS guest.  Only
 * deterministic observations are printed: error codes for invalid connection
 * and window ids, the window-level constants, and the no-window list case.
 * The raw connection id is intentionally NOT printed (Apple returns a
 * process-specific value); validity is printed as 0/1 instead.
 *
 * Prototypes come from the observed exports (dyld_info -exports SkyLight,
 * SDK CoreGraphics.tbd) and public headers -- no Apple binary was disassembled.
 */
#include <stdio.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;

extern CGSConnectionID CGSMainConnectionID(void);
extern int CGSNewConnection(const void *properties, CGSConnectionID *out);
extern int CGSReleaseConnection(CGSConnectionID cid);
extern int CGSGetOnScreenWindowList(CGSConnectionID cid, int workspace,
                                    int maxCount, CGSWindowID *list, int *count);
extern int CGSGetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int *level);
extern int CGSSetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int level);
extern int CGSGetWindowBounds(CGSConnectionID cid, CGSWindowID wid, void *bounds);
extern int CGSMoveWindow(CGSConnectionID cid, CGSWindowID wid, double x, double y);
extern int CGSOrderWindow(CGSConnectionID cid, CGSWindowID wid, int place,
                          CGSWindowID otherWid);
extern int CGSGetWindowOwner(CGSConnectionID cid, CGSWindowID wid,
                             CGSConnectionID *owner);
extern int CGSGetWindowAlpha(CGSConnectionID cid, CGSWindowID wid, float *alpha);
extern int CGSGetWindowOpacity(CGSConnectionID cid, CGSWindowID wid, float *opacity);
extern int CGSGetWindowDepth(CGSConnectionID cid, CGSWindowID wid, int *depth);
extern int CGSDefaultKeyboardID(void);
/* Public Quartz API (CoreGraphics.framework), level constants. */
typedef int CGWindowLevel;
typedef enum {
    kCGBaseWindowLevelKey = 0, kCGMinimumWindowLevelKey, kCGDesktopWindowLevelKey,
    kCGBackstopMenuLevelKey, kCGNormalWindowLevelKey, kCGFloatingWindowLevelKey,
    kCGTornOffMenuWindowLevelKey, kCGDockWindowLevelKey, kCGMainMenuWindowLevelKey,
    kCGStatusWindowLevelKey, kCGModalPanelWindowLevelKey, kCGPopUpMenuWindowLevelKey,
    kCGDraggingWindowLevelKey, kCGScreenSaverWindowLevelKey, kCGMaximumWindowLevelKey,
    kCGOverlayWindowLevelKey, kCGHelpWindowLevelKey, kCGUtilityWindowLevelKey,
    kCGDesktopIconWindowLevelKey, kCGCursorWindowLevelKey,
    kCGAssistiveTechHighWindowLevelKey
} CGWindowLevelKey;
extern CGWindowLevel CGWindowLevelForKey(CGWindowLevelKey key);

int main(void)
{
    printf("W4-PROBE-BEGIN\n");

    CGSConnectionID main_cid = CGSMainConnectionID();
    printf("CGS_MAIN_VALID=%d\n", main_cid > 0);

    CGSConnectionID new_cid = -1;
    int r = CGSNewConnection(NULL, &new_cid);
    printf("CGS_NEW_RC=%d\n", r);
    printf("CGS_NEW_VALID=%d\n", new_cid > 0 && new_cid != main_cid);

    int level = -1;
    printf("CGS_LEVEL_INVALID=%d\n", CGSGetWindowLevel(main_cid, 0, &level));
    double bounds[4] = {0, 0, 0, 0};
    printf("CGS_BOUNDS_INVALID=%d\n", CGSGetWindowBounds(main_cid, 0, bounds));
    CGSConnectionID owner = -1;
    printf("CGS_OWNER_INVALID=%d\n", CGSGetWindowOwner(main_cid, 0, &owner));
    printf("CGS_MOVE_INVALID=%d\n", CGSMoveWindow(main_cid, 0, 1.0, 2.0));
    printf("CGS_ORDER_INVALID=%d\n", CGSOrderWindow(main_cid, 0, 0, 0));
    printf("CGS_SETLEVEL_INVALID=%d\n", CGSSetWindowLevel(main_cid, 0, 0));

    /* Rank-4 CG.tbd query symbols.  Print booleans/ints so the host and the
     * guest cannot differ on float formatting (host probe: invalid window
     * returns 0; Alpha zeroes its output, Opacity/Depth leave it alone). */
    float alpha = -7.f, opacity = -7.f;
    int depth = -7;
    printf("CGS_ALPHA_RC=%d\n", CGSGetWindowAlpha(main_cid, 0, &alpha));
    printf("CGS_ALPHA_ZERO=%d\n", alpha == 0.f);
    printf("CGS_OPACITY_RC=%d\n", CGSGetWindowOpacity(main_cid, 0, &opacity));
    printf("CGS_OPACITY_UNCHANGED=%d\n", opacity == -7.f);
    printf("CGS_DEPTH_RC=%d\n", CGSGetWindowDepth(main_cid, 0, &depth));
    printf("CGS_DEPTH_UNCHANGED=%d\n", depth == -7);
    printf("CGS_DEFAULT_KEYBOARD_ID=%d\n", CGSDefaultKeyboardID());

    CGSWindowID list[8];
    int count = -1;
    printf("CGS_LIST0_RC=%d\n",
           CGSGetOnScreenWindowList(main_cid, -1, 0, NULL, &count));
    printf("CGS_LIST0_COUNT=%d\n", count);

    printf("LEVEL_BASE=%d\n", CGWindowLevelForKey(kCGBaseWindowLevelKey));
    printf("LEVEL_NORMAL=%d\n", CGWindowLevelForKey(kCGNormalWindowLevelKey));
    printf("LEVEL_FLOAT=%d\n", CGWindowLevelForKey(kCGFloatingWindowLevelKey));
    printf("LEVEL_MODAL=%d\n", CGWindowLevelForKey(kCGModalPanelWindowLevelKey));

    /* Release last: releasing the main connection mutates host state and
     * changes the error codes returned by the queries above. */
    printf("CGS_RELEASE_NEW=%d\n", CGSReleaseConnection(new_cid));
    printf("CGS_RELEASE_MAIN=%d\n", CGSReleaseConnection(main_cid));
    printf("CGS_RELEASE_INVALID=%d\n", CGSReleaseConnection(0));

    printf("W4-PROBE-END\n");
    return 0;
}
