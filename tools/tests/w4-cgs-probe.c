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
#include <CoreGraphics/CGError.h>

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
/* X2: next CGS/SLS surface.  Signatures from public headers + host probes
 * (tools/tests/X2-sig-probe.c); only integer returns are printed. */
extern int CGSSetWindowTitle(CGSConnectionID, CGSWindowID, const char *);
extern int CGSGetWindowTags(CGSConnectionID, CGSWindowID,
                            unsigned long long *, unsigned int);
extern int CGSSetWindowTags(CGSConnectionID, CGSWindowID,
                            const unsigned long long *, unsigned int);
extern int CGSClearWindowTags(CGSConnectionID, CGSWindowID,
                              const unsigned long long *, unsigned int);
extern int CGSCopyWindowProperty(CGSConnectionID, CGSWindowID,
                                 const void *, void **);
extern int CGSSetWindowProperty(CGSConnectionID, CGSWindowID,
                                const void *, const void *);
extern int CGSGetScreenRectForWindow(CGSConnectionID, CGSWindowID, void *);
extern int CGSSetWindowAlpha(CGSConnectionID, CGSWindowID, float);
extern int CGSSetWindowOpacity(CGSConnectionID, CGSWindowID, float);
extern int CGSGetWindowSharingState(CGSConnectionID, CGSWindowID, int *);
extern int CGSSetWindowSharingState(CGSConnectionID, CGSWindowID, int);
extern int CGSGetWindowResolution(CGSConnectionID, CGSWindowID, int *);
extern int CGSSetWindowResolution(CGSConnectionID, CGSWindowID, int);
extern int CGSSetWindowAutofill(CGSConnectionID, CGSWindowID, int);
extern int CGSGetWindowMouseLocation(CGSConnectionID, CGSWindowID, void *);
extern int CGSGetWindowSubLevel(CGSConnectionID, CGSWindowID, int *);
extern int CGSSetWindowSubLevel(CGSConnectionID, CGSWindowID, int);
extern int CGSGetWindowGeometry(CGSConnectionID, CGSWindowID, void *);
extern int CGSGetWindowFlushSeed(CGSConnectionID, CGSWindowID, unsigned int *);
extern int CGSGetWindowSize(CGSConnectionID, CGSWindowID, void *);
extern int CGSGetWindowEventMask(CGSConnectionID, CGSWindowID, int *);
extern int CGSReleaseWindow(CGSConnectionID, CGSWindowID);
extern int CGSGetWindowList(CGSConnectionID, int, void *, int *);
extern int CGSGetOnScreenWindowCount(CGSConnectionID, void *, int *);
extern int CGSGetWindowType(CGSConnectionID, CGSWindowID, int *);
extern int CGSGetZoomParameters(CGSConnectionID, CGSWindowID, void *);
typedef unsigned int X2DisplayID;
extern int CGSGetDisplayList(unsigned int, void *, unsigned int *);
extern int CGSGetActiveDisplayList(unsigned int, void *, unsigned int *);
extern int CGSGetOnlineDisplayList(unsigned int, void *, unsigned int *);
extern int CGSGetDisplaysWithOpenGLDisplayMask(unsigned int, unsigned int,
                                                void *, unsigned int *);
extern int CGSKitVersion(void);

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

    /* X2: invalid connection / invalid window / null pointers / constants.
     * All values below were confirmed on the host with X2-sig-probe.c and
     * X2-nulls2.c; only deterministic integers are printed. */
    unsigned long long tags = 0;
    void *scratch[64] = {0};   /* CGSGetWindowList writes past maxCount */
    int iv = -7;
    unsigned int uv = 7;
    /* Window-list query first: later calls mutate host CGS connection state
     * such that CGSGetWindowList faults (host probe observation). */
    printf("X2_WINLIST=%d\n", CGSGetWindowList(main_cid, 8, scratch, &iv));
    printf("X2_WINLIST_NULL=%d\n", CGSGetWindowList(main_cid, 0, NULL, &iv));
    /* Setting on a valid connection but invalid window id 0. */
    printf("X2_TITLE=%d\n", CGSSetWindowTitle(main_cid, 0, "t"));
    printf("X2_TAGS=%d\n", CGSGetWindowTags(main_cid, 0, &tags, 0));
    printf("X2_TAGS_NULL=%d\n", CGSGetWindowTags(main_cid, 0, NULL, 0));
    printf("X2_SETTAGS=%d\n", CGSSetWindowTags(main_cid, 0, &tags, 0));
    printf("X2_CLEARTAGS=%d\n", CGSClearWindowTags(main_cid, 0, &tags, 0));
    printf("X2_COPYPROP=%d\n", CGSCopyWindowProperty(main_cid, 0, "k", scratch));
    printf("X2_COPYPROP_NULL=%d\n",
           CGSCopyWindowProperty(main_cid, 0, NULL, NULL));
    printf("X2_SETPROP=%d\n", CGSSetWindowProperty(main_cid, 0, "k", scratch));
    printf("X2_SCREENRECT=%d\n", CGSGetScreenRectForWindow(main_cid, 0, scratch));
    printf("X2_SETALPHA=%d\n", CGSSetWindowAlpha(main_cid, 0, 0.5f));
    printf("X2_SETALPHA_BADCONN=%d\n", CGSSetWindowAlpha((CGSConnectionID)0,
                                                        0, 0.5f));
    printf("X2_SETOPACITY=%d\n", CGSSetWindowOpacity(main_cid, 0, 0.5f));
    printf("X2_SHARING=%d\n", CGSGetWindowSharingState(main_cid, 0, &iv));
    printf("X2_SETSHARING=%d\n", CGSSetWindowSharingState(main_cid, 0, 1));
    printf("X2_RESOLUTION=%d\n", CGSGetWindowResolution(main_cid, 0, &iv));
    printf("X2_SETRESOLUTION=%d\n", CGSSetWindowResolution(main_cid, 0, 1));
    printf("X2_SETAUTOFILL=%d\n", CGSSetWindowAutofill(main_cid, 0, 1));
    printf("X2_MOUSELOC=%d\n", CGSGetWindowMouseLocation(main_cid, 0, scratch));
    printf("X2_SUBLEVEL=%d\n", CGSGetWindowSubLevel(main_cid, 0, &iv));
    printf("X2_SETSUBLEVEL=%d\n", CGSSetWindowSubLevel(main_cid, 0, 1));
    printf("X2_GEOMETRY=%d\n", CGSGetWindowGeometry(main_cid, 0, scratch));
    printf("X2_FLUSHSEED=%d\n", CGSGetWindowFlushSeed(main_cid, 0, &uv));
    printf("X2_SIZE=%d\n", CGSGetWindowSize(main_cid, 0, scratch));
    printf("X2_EVENTMASK=%d\n", CGSGetWindowEventMask(main_cid, 0, &iv));
    printf("X2_RELEASEWIN=%d\n", CGSReleaseWindow(main_cid, 0));
    printf("X2_ONSCREENCOUNT=%d\n",
           CGSGetOnScreenWindowCount(main_cid, NULL, &iv));
    printf("X2_TYPE=%d\n", CGSGetWindowType(main_cid, 0, &iv));
    printf("X2_ZOOMPARAMS=%d\n", CGSGetZoomParameters(main_cid, 0, scratch));
    /* Display list family: return codes only.  The counts are host-specific
     * (3 total / 1 active on the probe Mac) and are validated in the guest
     * display probe instead (X2-display-probe.sh). */
    printf("X2_DISPLAYLIST=%d\n", CGSGetDisplayList(8, scratch, &uv));
    printf("X2_DISPLAYLIST_NULL=%d\n", CGSGetDisplayList(0, NULL, &uv));
    printf("X2_ACTIVEDISPLAYS=%d\n", CGSGetActiveDisplayList(8, scratch, &uv));
    printf("X2_ONLINEDISPLAYS=%d\n", CGSGetOnlineDisplayList(8, scratch, &uv));
    printf("X2_GLMASK=%d\n",
           CGSGetDisplaysWithOpenGLDisplayMask(1, 8, scratch, &uv));
    printf("X2_KITVERSION=%d\n", CGSKitVersion());
    /* Error constants come from the SDK header on each side; this checks
     * ravyn's CGError.h against Apple's. */
    printf("X2_ERR_FAILURE=%d\n", (int)kCGErrorFailure);
    printf("X2_ERR_ILLEGALARG=%d\n", (int)kCGErrorIllegalArgument);
    printf("X2_ERR_NOTIMPL=%d\n", (int)kCGErrorNotImplemented);

    /* Release last: releasing the main connection mutates host state and
     * changes the error codes returned by the queries above. */
    printf("CGS_RELEASE_NEW=%d\n", CGSReleaseConnection(new_cid));
    printf("CGS_RELEASE_MAIN=%d\n", CGSReleaseConnection(main_cid));
    printf("CGS_RELEASE_INVALID=%d\n", CGSReleaseConnection(0));

    printf("W4-PROBE-END\n");
    return 0;
}
