/*
 * SkyLight.framework -- SLS boundary for ravynOS.
 *
 * Clean room: this file declares only symbol names and ABI types observed
 * from the host SDK (.tbd export lists, dyld_info -exports symbol names,
 * public headers and Apple documentation).  No Apple binary was disassembled.
 *
 * Ground truth:
 *   Apple: SDK MacOSX26.0 SkyLight.tbd (SLS names), CoreGraphics.tbd (CGS names)
 *   host probe: tools/tests/w4-cgs-probe.c -- return codes
 */
#ifndef _SKYLIGHT_H_
#define _SKYLIGHT_H_

#include <sys/types.h>
#include <CoreGraphics/CGGeometry.h>

/* ABI types -- CGError is int32_t (plain int on this target), matching
 * Apple's CGError.h.  Avoid <stdint.h> directly: the ravyn SDK's stdint.h
 * assumes sys/_types headers were pulled in by sys/types.h first. */
typedef int SLSError;
typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;
typedef unsigned int CGSSpaceID;

typedef int CGSWindowOrderingMode;
enum {
    kCGSOrderAbove = 0,
    kCGSOrderBelow = -1,
    kCGSOrderOut   = 2,
};

enum {
    kSLSErrorSuccess        = 0,
    kSLSErrorFailure        = 1000,
    kSLSErrorIllegalArgument= 1001,
    kSLSErrorInvalidConnection = 1002,
    kSLSErrorNotImplemented = 1006,
};

#ifdef __cplusplus
extern "C" {
#endif

/* Connection core (SkyLight exports the SLS spellings; CoreGraphics provides
 * the CGS aliases via Frameworks/CoreGraphics/CGSSymbols.c). */
CGSConnectionID SLSMainConnectionID(void);
CGSConnectionID SLSDefaultConnectionForThread(void);
int SLSNewConnection(const void *properties, CGSConnectionID *outConnection);
int SLSReleaseConnection(CGSConnectionID cid);

/* Window core (implemented over the existing rpc.h wire format) */
int SLSGetOnScreenWindowList(CGSConnectionID cid, int workspace, int maxCount,
                             CGSWindowID *list, int *count);
int SLSGetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int *level);
int SLSSetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int level);
int SLSGetWindowBounds(CGSConnectionID cid, CGSWindowID wid, void *bounds);
int SLSMoveWindow(CGSConnectionID cid, CGSWindowID wid, double x, double y);
int SLSOrderWindow(CGSConnectionID cid, CGSWindowID wid,
                   CGSWindowOrderingMode place, CGSWindowID otherWid);
int SLSGetWindowOwner(CGSConnectionID cid, CGSWindowID wid,
                      CGSConnectionID *owner);
int SLSGetWindowAlpha(CGSConnectionID cid, CGSWindowID wid, float *alpha);
int SLSGetWindowOpacity(CGSConnectionID cid, CGSWindowID wid, float *opacity);
int SLSGetWindowDepth(CGSConnectionID cid, CGSWindowID wid, int *depth);
int SLSDefaultKeyboardID(void);

/* X2: next CGS/SLS surface.  Signatures and return values come from host
 * probes (X2-sig-probe.c / X2-host-explore.c) and Apple's public headers;
 * names come from SkyLight.tbd / CoreGraphics.tbd.  No binary was disassembled.
 */
/* Apple: CoreGraphics.tbd CGSSetWindowTitle; host probe Y2-title-explore2.m:
 * the third argument is a CFStringRef (const void * here), wid 0 -> 1000. */
int SLSSetWindowTitle(CGSConnectionID cid, CGSWindowID wid, const void *title);
/* Apple: CGSGetWindowTags / CGSSetWindowTags / CGSClearWindowTags. */
int SLSGetWindowTags(CGSConnectionID cid, CGSWindowID wid,
                     unsigned long long *tags, unsigned int mask);
int SLSSetWindowTags(CGSConnectionID cid, CGSWindowID wid,
                     const unsigned long long *tags, unsigned int mask);
int SLSClearWindowTags(CGSConnectionID cid, CGSWindowID wid,
                       const unsigned long long *tags, unsigned int mask);
/* Apple: CGSSetWindowShadowAndRimParameters. */
int SLSSetWindowShadowAndRimParameters(CGSConnectionID cid, CGSWindowID wid,
        double style, double alpha, double xOff, double yOff, double blur,
        unsigned int options);
/* Apple: CGSCopyWindowProperty / CGSSetWindowProperty. */
int SLSCopyWindowProperty(CGSConnectionID cid, CGSWindowID wid,
                          const void *key, void **value);
int SLSSetWindowProperty(CGSConnectionID cid, CGSWindowID wid,
                         const void *key, const void *value);
int SLSGetScreenRectForWindow(CGSConnectionID cid, CGSWindowID wid, void *rect);
/* Apple: CGSSetWindowAlpha / CGSSetWindowOpacity (host: 0 for wid 0). */
int SLSSetWindowAlpha(CGSConnectionID cid, CGSWindowID wid, float alpha);
int SLSSetWindowOpacity(CGSConnectionID cid, CGSWindowID wid, float opacity);
/* Apple: sharing/resolution/autofill. */
int SLSGetWindowSharingState(CGSConnectionID cid, CGSWindowID wid, int *state);
int SLSSetWindowSharingState(CGSConnectionID cid, CGSWindowID wid, int state);
int SLSGetWindowResolution(CGSConnectionID cid, CGSWindowID wid, int *res);
int SLSSetWindowResolution(CGSConnectionID cid, CGSWindowID wid, int res);
int SLSSetWindowAutofill(CGSConnectionID cid, CGSWindowID wid, int autofill);
/* Apple: window queries (host probe values in X2-sig-probe.c). */
int SLSGetWindowMouseLocation(CGSConnectionID cid, CGSWindowID wid, void *point);
int SLSGetWindowSubLevel(CGSConnectionID cid, CGSWindowID wid, int *level);
int SLSSetWindowSubLevel(CGSConnectionID cid, CGSWindowID wid, int level);
int SLSGetWindowGeometry(CGSConnectionID cid, CGSWindowID wid, void *geometry);
int SLSGetWindowFlushSeed(CGSConnectionID cid, CGSWindowID wid,
                          unsigned int *seed);
int SLSGetWindowSize(CGSConnectionID cid, CGSWindowID wid, void *size);
int SLSGetWindowEventMask(CGSConnectionID cid, CGSWindowID wid, int *mask);
int SLSReleaseWindow(CGSConnectionID cid, CGSWindowID wid);
int SLSGetWindowList(CGSConnectionID cid, int maxCount, void *list, int *count);
int SLSGetOnScreenWindowCount(CGSConnectionID cid, void *workspaces, int *count);
int SLSGetWindowType(CGSConnectionID cid, CGSWindowID wid, int *type);
int SLSGetZoomParameters(CGSConnectionID cid, CGSWindowID wid, void *params);
/* Apple: display list family (public CGGet*DisplayList shapes). */
int SLSGetDisplayList(unsigned int maxDisplays, void *list, unsigned int *count);
int SLSGetActiveDisplayList(unsigned int maxDisplays, void *list,
                            unsigned int *count);
int SLSGetOnlineDisplayList(unsigned int maxDisplays, void *list,
                            unsigned int *count);
int SLSGetDisplaysWithOpenGLDisplayMask(unsigned int mask,
        unsigned int maxDisplays, void *list, unsigned int *count);
int SLSKitVersion(void);
int SLSConnectionHasValidPort(CGSConnectionID cid);

/* Y2: regions.  Apple exports the CGS* spellings from CoreGraphics
 * (SDK CoreGraphics.tbd; host probe Y2-region-explore*).  It exports no SLS*
 * region aliases, so the SLS* names here are ravyn-internal implementations
 * that CoreGraphics' CGSSymbols.c forwards the CGS* names to.  No closed
 * binary was inspected: signatures and results were observed by calling the
 * host frameworks. */
typedef const void *CGSRegionRef;
typedef void *CGSRegionEnumeratorRef;

int SLSNewRegionWithRect(const CGRect *rect, CGSRegionRef *outRegion);
int SLSNewEmptyRegion(CGSRegionRef *outRegion);
int SLSReleaseRegion(CGSRegionRef region);
int SLSRegionRetain(CGSRegionRef region);
int SLSRegionIsEmpty(CGSRegionRef region);
int SLSRegionIsRectangular(CGSRegionRef region);
int SLSGetRegionRectCount(CGSRegionRef region);
int SLSGetRegionBounds(CGSRegionRef region, CGRect *bounds);
int SLSPointInRegion(CGSRegionRef region, const CGPoint *point);
int SLSRectInRegion(CGSRegionRef region, const CGRect *rect);
int SLSRegionIntersectsRect(CGSRegionRef region, CGRect rect);
int SLSRegionIntersectsRegion(CGSRegionRef a, CGSRegionRef b);
int SLSRegionsEqual(CGSRegionRef a, CGSRegionRef b);
int SLSUnionRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *outRegion);
int SLSIntersectRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *outRegion);
int SLSDiffRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *outRegion);
int SLSXorRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *outRegion);
CGSRegionEnumeratorRef SLSRegionEnumerator(CGSRegionRef region);
CGRect *SLSNextRect(CGSRegionEnumeratorRef enumerator);
int SLSReleaseRegionEnumerator(CGSRegionEnumeratorRef enumerator);

/* Y2: spaces with Apple's one-space observability.  Host probes
 * Y2-spaces-explore{,2,3}.c: ActiveSpace is 1 even for an invalid connection;
 * CopySpaces is an empty CFArray; CurrentSpace is 1 only for a known display;
 * CopyManagedDisplaySpaces is a one-element CFArray of a display dictionary
 * with keys "Current Space"/"Spaces"/"Display Identifier", whose space dicts
 * have keys id64/uuid/type/ManagedSpaceID.  Symbol names: CoreGraphics.tbd
 * and SkyLight exports (names only -- no binary was disassembled). */
unsigned long long SLSGetActiveSpace(CGSConnectionID cid);
void *SLSSpaceCopySpaces(CGSConnectionID cid, unsigned int mask);
unsigned long long SLSManagedDisplayGetCurrentSpace(CGSConnectionID cid, const void *display);
void *SLSCopyManagedDisplaySpaces(CGSConnectionID cid);

/* Y2 item 4: SLS display getters (SkyLight.tbd names), ravyn framebuffer
 * 1280x800; see Y2-display-explore.c for host-observed shapes. */
CGRect SLDisplayBounds(unsigned int display);
size_t SLDisplayPixelsWide(unsigned int display);
size_t SLDisplayPixelsHigh(unsigned int display);
int SLDisplayIsMain(unsigned int display);
int SLDisplayIsActive(unsigned int display);
int SLDisplayIsOnline(unsigned int display);
int SLDisplayIsAsleep(unsigned int display);
int SLDisplayIsBuiltin(unsigned int display);
int SLDisplayIsCaptured(unsigned int display);
double SLDisplayRotation(unsigned int display);
unsigned int SLDisplayUnitNumber(unsigned int display);
unsigned int SLDisplayVendorNumber(unsigned int display);
unsigned int SLDisplayModelNumber(unsigned int display);
unsigned int SLDisplaySerialNumber(unsigned int display);
size_t SLDisplayBitsPerPixel(unsigned int display);
size_t SLDisplayBitsPerSample(unsigned int display);
size_t SLDisplaySamplesPerPixel(unsigned int display);
size_t SLDisplayBytesPerRow(unsigned int display);
unsigned int SLMainDisplayID(void);
unsigned int SLDisplayIDToOpenGLDisplayMask(unsigned int display);
CGSize SLDisplayScreenSize(unsigned int display);

/* Data symbols (host SkyLight binary). */
extern CGSConnectionID _SLSDefaultConnection;
extern CGSConnectionID _CGSDefaultConnection;

#ifdef __cplusplus
}
#endif
#endif /* _SKYLIGHT_H_ */

/* Z2 item 4: next SkyLight exports by real use.  Names: Apple SDK MacOSX26
 * SkyLight.tbd (export names only).  Types follow Apple's public CGS /
 * CGDirectDisplay shapes; values describe the ravyn framebuffer. */
int SLSBoundsEqualToBounds(CGRect a, CGRect b);
CGRect SLSBoundsIntersection(CGRect a, CGRect b);
CGRect SLSBoundsUnion(CGRect a, CGRect b);
int SLSAreEventsCaptured(void);
int SLSAreEventsCapturedReturningMask(unsigned int *mask);
int SLSCanCoalesceEvents(void);
int SLSCoalesceEvents(void);
int SLSClearEvent(void *event);
int SLSClearEventOfLength(void *event, size_t length);
int SLSAssociateMouseAndMouseCursorPosition(int associated);
int SLSGetCoalesceEventsMask(unsigned int *mask);
int SLSGetBackgroundEventMask(unsigned int *mask);
int SLSGetEventTapTimeout(double *seconds);
void SLSShowCursor(void);
void SLSHideCursor(void);
void SLSWarpCursorPosition(double x, double y);
void SLSGetCurrentCursorLocation(CGPoint *point);
int SLSGetCurrentMouseButtonState(int button, int *state);
int SLSConnectionGetPID(CGSConnectionID cid, int *pid);
int SLSConnectionGetPIDAndVersion(CGSConnectionID cid, int *pid, int *version);
int SLSConnectionSetSpinning(CGSConnectionID cid, int spinning);
int SLSConnectionBarrier(CGSConnectionID cid);
int SLSConnectionGetHeldWindowRights(CGSConnectionID cid, int *count);
int SLSGetWindowCount(CGSConnectionID cid, int *count);
int SLSGetWindowAutofill(CGSConnectionID cid, CGSWindowID wid, int *autofill);
int SLSGetWindowEventReceiver(CGSConnectionID cid, CGSWindowID wid, void *receiver);
int SLSGetWindowPresenter(CGSConnectionID cid, CGSWindowID wid, void *presenter);
int SLSGetWindowFrameBounds(CGSConnectionID cid, CGSWindowID wid, CGRect *bounds);
int SLSGetWindowAccelerationCapability(CGSConnectionID cid, CGSWindowID wid, int *capability);
int SLSGetWindowListWithTags(CGSConnectionID cid, int workspace, int maxCount,
                             CGSWindowID *list, int *count);
int SLSGetWindowResizeState(CGSConnectionID cid, CGSWindowID wid, int *state);
int SLSGetWindowLayerContext(CGSConnectionID cid, CGSWindowID wid, void **context);
int SLSGetWindowBackingStorePixelDimensionsHint(CGSConnectionID cid, CGSWindowID wid, CGSize *size);
int SLSGetWindowBackingStoreOverrideResolution(CGSConnectionID cid, CGSWindowID wid, int *resolution);
int SLSGetWindowShadowAndRimParameters(CGSConnectionID cid, CGSWindowID wid,
        double *style, double *alpha, double *xOff, double *yOff, double *blur,
        unsigned int *options);
int SLSFlushWindow(CGSConnectionID cid, CGSWindowID wid);
int SLSDisableUpdate(CGSConnectionID cid);
void *SLSCopyWindowGroup(CGSConnectionID cid, CGSWindowID wid);
void *SLSCopySpaces(CGSConnectionID cid, unsigned int mask);
void *SLSCopyManagedDisplays(CGSConnectionID cid);
void *SLSCopyBestManagedDisplayForPoint(CGPoint point);
void *SLSCopyBestManagedDisplayForRect(CGRect rect);
void *SLSCopyManagedDisplayForSpace(CGSConnectionID cid, unsigned long long space);
void *SLSCopyManagedDisplayForWindow(CGSConnectionID cid, CGSWindowID wid);
void *SLSCopyDisplayUUID(unsigned int display);
CGRect SLSGetDisplayBounds(unsigned int display);
int SLSGetDisplayBrightness(unsigned int display, float *brightness);
int SLSGetDisplayDepth(unsigned int display, int *depth);
int SLSGetDisplayRowBytes(unsigned int display);
int SLSGetDisplayOpenGLDisplayMask(unsigned int display);
int SLSGetDisplayMaxOpenGLSurfaceSize(unsigned int display);
int SLSGetDisplayMenubarHeight(unsigned int display);
int SLSGetDebugOptions(void);
int SLSGetDenyWindowServerConnections(void);
int SLSGetAppearanceThemeSwitchesAutomatically(void);
int SLSGetActiveMenuBarDrawingStyle(void);
int SLSGetMenuBarAutohideEnabled(void);
int SLSGetGlobalHotKeyOperatingMode(void);
void *SLSGetLoginName(void);
