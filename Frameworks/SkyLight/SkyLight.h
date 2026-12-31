/*
 * SkyLight.framework -- SLS boundary for ravynOS.
 *
 * Clean-room implementation for ABI interoperability; no Apple code.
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
#include <stdbool.h>
#include <mach/mach.h>
#include <CoreGraphics/CGGeometry.h>
#include <CoreFoundation/CFBase.h>
#include <IOSurface/IOSurfaceRef.h>

/* ABI types -- CGError is int32_t (plain int on this target), matching
 * Apple's CGError.h.  Avoid <stdint.h> directly: the ravyn SDK's stdint.h
 * assumes sys/_types headers were pulled in by sys/types.h first. */
typedef int SLSError;
typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;
typedef unsigned int CGDirectDisplayID;  /* SDK CGDirectDisplay.h */
typedef unsigned long long CGSSpaceID;   /* spec 2: space IDs are 64-bit */

typedef int CGSWindowOrderingMode;
typedef int CGSSpaceIDInt;          /* 32-bit integer rect coordinate (spec 6.2) */
typedef struct { int x, y, width, height; } SLSIntRect; /* 16-byte packed rect */
typedef struct CGSConfigData CGSConfigData;            /* opaque display config */
enum {
    kCGSOrderAbove = 1,
    kCGSOrderBelow = -1,
    kCGSOrderOut   = 0,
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
/* spec 2: the first argument is an int that callers pass as 0. */
int SLSNewConnection(int zero, CGSConnectionID *outConnection);
/* spec 2: functions, not data (SkyLight exports __SLSDefaultConnection; CoreGraphics
 * exports __CGSDefaultConnection). */
CGSConnectionID _SLSDefaultConnection(void);
int SLSReleaseConnection(CGSConnectionID cid);

/* Window core (implemented over the existing rpc.h wire format) */
/* spec 1: targetCID filters by owning connection: 0 = all connections,
 * a connection id = only its windows (-1 matches none). */
int SLSNewWindow(CGSConnectionID cid, int type, float x, float y,
                 const void *region, CGSWindowID *outWid);
int SLSSetWindowShape(CGSConnectionID cid, CGSWindowID wid, float offsetX,
                      float offsetY, const void *shape);
int SLSGetOnScreenWindowList(CGSConnectionID cid, CGSConnectionID targetCID,
                             int maxCount, CGSWindowID *list, int *outCount);
int SLSGetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int *level);
int SLSSetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int level);
int SLSGetWindowBounds(CGSConnectionID cid, CGSWindowID wid, void *bounds);
int SLSGetWindowBoundsAndLiveResize(CGSConnectionID cid, CGSWindowID wid, void *bounds,
                                    int *outLiveResizing);
int SLSMoveWindow(CGSConnectionID cid, CGSWindowID wid, const CGPoint *origin);
int SLSOrderWindow(CGSConnectionID cid, CGSWindowID wid,
                   CGSWindowOrderingMode place, CGSWindowID otherWid);
int SLSGetWindowOwner(CGSConnectionID cid, CGSWindowID wid,
                      CGSConnectionID *owner);
int SLSGetWindowOnScreen(CGSConnectionID cid, CGSWindowID wid, int *outOnScreen);
int SLSGetWindowAlpha(CGSConnectionID cid, CGSWindowID wid, float *alpha);
int SLSGetWindowOpacity(CGSConnectionID cid, CGSWindowID wid, bool *outIsOpaque);
int SLSGetWindowDepth(CGSConnectionID cid, CGSWindowID wid, int *depth);
int SLSDefaultKeyboardID(void);

/* X2: next CGS/SLS surface.  Signatures and return values come from host
 * probes (X2-sig-probe.c / X2-host-explore.c) and Apple's public headers;
 * names come from SkyLight.tbd / CoreGraphics.tbd.  No binary was disassembled.
 */
/* Apple: CoreGraphics.tbd CGSSetWindowTitle; host probe Y2-title-explore2.m:
 * the third argument is a CFStringRef (const void * here), wid 0 -> 1000. */
int SLSSetWindowTitle(CGSConnectionID cid, CGSWindowID wid, const void *title);
int SLSSetWindowTitleMetadata(CGSConnectionID cid, CGSWindowID wid, const void *title);
/* Apple: CGSGetWindowTags / CGSSetWindowTags / CGSClearWindowTags. */
int SLSGetWindowTags(CGSConnectionID cid, CGSWindowID wid,
                     unsigned long long *tags, unsigned int mask);
int SLSSetWindowTags(CGSConnectionID cid, CGSWindowID wid,
                     const unsigned long long *tags, unsigned int mask);
int SLSClearWindowTags(CGSConnectionID cid, CGSWindowID wid,
                       const unsigned long long *tags, unsigned int mask);
/* Apple: CGSSetWindowShadowAndRimParameters.
 * stdDev, offsetX and offsetY are in points; the server scales them by the
 * window's backing scale. Callers must pass points, never pixels. */
int SLSSetWindowShadowAndRimParameters(CGSConnectionID cid, CGSWindowID wid,
        CGFloat stdDev, CGFloat density, int offsetX, int offsetY, int flags);
/* Apple: CGSCopyWindowProperty / CGSSetWindowProperty.
 * SLSCopyWindowProperty follows the Copy rule: on success with a stored value
 * it returns a retained CFTypeRef in *value that the caller owns and must
 * CFRelease, even when the value is not the type the caller expects.  An
 * unknown key or a NULL stored value returns success with *value == NULL. */
int SLSCopyWindowProperty(CGSConnectionID cid, CGSWindowID wid,
                          const void *key, void **value);
int SLSSetWindowProperty(CGSConnectionID cid, CGSWindowID wid,
                         const void *key, const void *value);
int SLSGetScreenRectForWindow(CGSConnectionID cid, CGSWindowID wid, void *rect);
/* Apple: CGSSetWindowAlpha / CGSSetWindowOpacity (host: 0 for wid 0). */
int SLSSetWindowAlpha(CGSConnectionID cid, CGSWindowID wid, float alpha);
int SLSSetWindowOpacity(CGSConnectionID cid, CGSWindowID wid, bool isOpaque);
/* Click-through: when true the server omits this window from input queries
 * and hit testing so clicks pass to interactive windows beneath it. */
int SLSSetWindowIgnoresMouseEvents(CGSConnectionID cid, CGSWindowID wid, bool ignores);
/* Apple: sharing/resolution/autofill. */
int SLSGetWindowSharingState(CGSConnectionID cid, CGSWindowID wid, int *state);
int SLSSetWindowSharingState(CGSConnectionID cid, CGSWindowID wid, int state);
int SLSGetWindowResolution(CGSConnectionID cid, CGSWindowID wid, double *outResolution);
int SLSSetWindowResolution(CGSConnectionID cid, CGSWindowID wid, double resolution);
int SLSSetWindowAutofill(CGSConnectionID cid, CGSWindowID wid, int autofill);
/* Apple: window queries (host probe values in X2-sig-probe.c). */
int SLSGetWindowMouseLocation(CGSConnectionID cid, CGSWindowID wid, void *point);
/* spec 2: the sub-level is the return value. */
int SLSGetWindowSubLevel(CGSConnectionID cid, CGSWindowID wid);
int SLSSetWindowSubLevel(CGSConnectionID cid, CGSWindowID wid, int level);
/* spec 2: at least (bounds, 4-byte out); the 4th value is not identified. */
int SLSGetWindowGeometry(CGSConnectionID cid, CGSWindowID wid, CGRect *outBounds,
                         int *out2);
int SLSGetWindowFlushSeed(CGSConnectionID cid, CGSWindowID wid,
                          unsigned int *seed);
/* spec 6.1: CGSize returned by value in two FP registers. */
CGSize SLSGetWindowSize(CGSConnectionID cid);
int SLSGetWindowEventMask(CGSConnectionID cid, CGSWindowID wid, int *mask);
int SLSSetWindowEventMask(CGSConnectionID cid, CGSWindowID wid, int mask);
int SLSReleaseWindow(CGSConnectionID cid, CGSWindowID wid);
int SLSGetWindowList(CGSConnectionID cid, CGSConnectionID targetCID, int maxCount,
                     CGSWindowID *list, int *outCount);
int SLSGetOnScreenWindowCount(CGSConnectionID cid, CGSConnectionID targetCID,
                              int *outCount);
int SLSGetWindowType(CGSConnectionID cid, CGSWindowID wid, int *type);
/* spec 6.1: two doubles in arg 2, one double in arg 3, a bool in arg 4. */
int SLSGetZoomParameters(CGSConnectionID cid, double outXY[2], double *outScale,
                         bool *outFlag);
/* Apple: display list family (public CGGet*DisplayList shapes). */
int SLSGetDisplayList(unsigned int maxDisplays, void *list, unsigned int *count);
int SLSGetActiveDisplayList(unsigned int maxDisplays, void *list,
                            unsigned int *count);
int SLSGetOnlineDisplayList(unsigned int maxDisplays, void *list,
                            unsigned int *count);
int SLSGetDisplaysWithOpenGLDisplayMask(unsigned int mask,
        unsigned int maxDisplays, void *list, unsigned int *count);
int SLSKitVersion(void);
bool SLSConnectionHasValidPort(unsigned int connectionID);  /* spec 6.2 */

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
int SLSRegionCreateWithBytes(const void *bytes, size_t length, CGSRegionRef *outRegion);
const void *SLSRegionGetDataBytePtr(CGSRegionRef region);
size_t SLSRegionGetDataLength(CGSRegionRef region);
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
unsigned long long SLSManagedDisplayGetCurrentSpace(CGSConnectionID cid, const void *display);
void *SLSCopyManagedDisplaySpaces(CGSConnectionID cid);

/* Y2 item 4: SLS display getters (SkyLight.tbd names), ravyn framebuffer
 * 1280x800; see Y2-display-explore.c for host-observed shapes. */
CGRect SLDisplayBounds(unsigned int display);
size_t SLDisplayPixelsWide(unsigned int display);
size_t SLDisplayPixelsHigh(unsigned int display);
/* spec 6.2: predicates return bool; numeric ids return int. */
bool SLDisplayIsMain(unsigned int display);
bool SLDisplayIsActive(unsigned int display);
bool SLDisplayIsOnline(unsigned int display);
bool SLDisplayIsAsleep(unsigned int display);
bool SLDisplayIsBuiltin(unsigned int display);
bool SLDisplayIsCaptured(unsigned int display);
double SLDisplayRotation(unsigned int display);
int SLDisplayUnitNumber(unsigned int display);
int SLDisplayVendorNumber(unsigned int display);
int SLDisplayModelNumber(unsigned int display);
int SLDisplaySerialNumber(unsigned int display);
int SLDisplayBitsPerPixel(unsigned int display);
int SLDisplayBitsPerSample(unsigned int display);
int SLDisplaySamplesPerPixel(unsigned int display);
size_t SLDisplayBytesPerRow(unsigned int display);
unsigned int SLMainDisplayID(void);
unsigned int SLDisplayIDToOpenGLDisplayMask(unsigned int display);
CGSize SLDisplayScreenSize(unsigned int display);

#ifdef __cplusplus
}
#endif
#endif /* _SKYLIGHT_H_ */

/* Z2 item 4: next SkyLight exports by real use.  Names: Apple SDK MacOSX26
 * SkyLight.tbd (export names only).  Types follow Apple's public CGS /
 * CGDirectDisplay shapes; values describe the ravyn framebuffer. */
/* spec 6.2: integer rects -- 64-bit args pack two int32 coordinates;
 * intersection writes a 16-byte int32 rect; union returns one by value. */
bool SLSBoundsEqualToBounds(unsigned long long a0, unsigned long long a1,
                            unsigned long long b0, unsigned long long b1);
bool SLSBoundsIntersection(const int (*a)[4], const int (*b)[4], int (*out)[4]);
SLSIntRect SLSBoundsUnion(unsigned long long a0, unsigned long long a1,
                          unsigned long long b0, unsigned long long b1);
int SLSAreEventsCaptured(CGSConnectionID cid, bool *outCaptured);
int SLSAreEventsCapturedReturningMask(CGSConnectionID cid, bool *outCaptured,
                                      unsigned int *outMask);
/* spec 2: argument counts only (R); argument 1's type and both return types
 * are not established.  Args 2 and 3 / 1 and 2 are event records. */
int SLSCanCoalesceEvents(CGSConnectionID cid, const void *event1, const void *event2);
int SLSCoalesceEvents(void *event1, void *event2);
int SLSClearEvent(void *event);
int SLSClearEventOfLength(void *event, size_t length);
int SLSAssociateMouseAndMouseCursorPosition(CGSConnectionID cid, int associated);
int SLSGetCoalesceEventsMask(CGSConnectionID cid, unsigned int *outMask);
int SLSGetBackgroundEventMask(CGSConnectionID cid, int *outMask);
double SLSGetEventTapTimeout(void);   /* spec 6.1: value returned, no out-param */
int SLSShowCursor(CGSConnectionID cid);
int SLSHideCursor(CGSConnectionID cid);
/* Eden extension (Eden-private CARenderServer message, not Apple ABI): set
 * the cursor bitmap the compositor draws, premultiplied RGBA, and its
 * visibility.  Shape artwork lives in AppKit. */
int SLSSetCursorBitmap(CGSConnectionID cid, const void *rgba, int width,
                       int height, int hotX, int hotY);
int SLSSetCursorVisible(CGSConnectionID cid, int visible);
/* spec 2: x and y are single-precision; the leading cid and CGError return
 * follow the public headers. */
int SLSWarpCursorPosition(CGSConnectionID cid, float x, float y);
int SLSGetCurrentCursorLocation(CGSConnectionID cid, CGPoint *outPoint);
int SLSGetCurrentMouseButtonState(int ignored, unsigned int *outState);
/* Eden extension (not Apple ABI): lock-free read of the server's combined
 * hardware input state.  buttons uses HID/CGMouseButton bits (bit 0 left,
 * 1 right, 2 center); keys is a 128-bit bitset of macOS virtual keycodes;
 * flags uses CGEventFlags modifier bits. */
typedef struct SLSInputState {
    uint32_t buttons;
    uint32_t reserved;
    uint64_t flags;
    uint64_t keys[2];
} SLSInputState;
int SLSGetCurrentInputState(SLSInputState *outState);
/* Eden extension: snapshot of the server-owned pointer position (logical
 * points, top-left origin), last motion delta (logical points), association
 * state and backing scale.  x/y/delta come from the same input-state reply. */
typedef struct SLSPointerState {
    double x;
    double y;
    double delta_x;
    double delta_y;
    double display_width;
    double display_height;
    double backing_scale;
    int associated;
} SLSPointerState;
int SLSGetPointerState(SLSPointerState *outState);
int SLSGetLastMouseDelta(int32_t *deltaX, int32_t *deltaY);
/* out-pointer is a mach_port_t. */
int SLSGetEventPort(CGSConnectionID cid, unsigned int *outPort);
/* Process-wide application hide/show state (WindowServer-backed). */
int SLSSetProcessHidden(int pid, int hidden);
int SLSGetProcessHidden(int pid, int *hidden);
int SLSConnectionGetPID(CGSConnectionID cid, int *pid);
int SLSConnectionGetPIDAndVersion(CGSConnectionID cid, int *pid, int *version);
int SLSConnectionSetSpinning(CGSConnectionID cid, int spinning);
void SLSConnectionBarrier(void);  /* spec 6.2: no arguments */
/* spec 6.1: five arguments; three 32-bit words through args 3-5. */
int SLSConnectionGetHeldWindowRights(CGSConnectionID cid, int unused,
                                     int *outA, int *outB, int *outC);
int SLSGetWindowCount(CGSConnectionID cid, CGSConnectionID targetCID, int *outCount);
void SLSGetWindowAutofill(CGSConnectionID cid, CGSWindowID wid, bool *outAutofill);
int SLSGetWindowEventReceiver(CGSConnectionID cid, CGSWindowID wid, void *receiver);
int SLSGetWindowPresenter(CGSConnectionID cid, CGSWindowID wid, void *presenter);
/* spec 6.1: no out-parameter and no CGError return (the integer return
 * register holds an internal status). */
void SLSGetWindowFrameBounds(CGSConnectionID cid, CGSWindowID wid);
int SLSGetWindowAccelerationCapability(CGSConnectionID cid, CGSWindowID wid, int *capability);
/* spec 6.3: nine arguments -- connection ids, capacity, list, two unknown
 * ints, two uint64 out-pointers, tag size. */
int SLSGetWindowListWithTags(CGSConnectionID cid, CGSConnectionID targetCID,
                             int maxCount, CGSWindowID *list, int workspace,
                             int options, unsigned long long *outTags,
                             unsigned long long *outTags2, int tagSize);
/* spec 6.1: no arguments; the value 1006 is returned directly. */
int SLSGetWindowResizeState(void);
/* spec 6.1: returns a pointer (NULL for an ordinary window); no out-param. */
void *SLSGetWindowLayerContext(CGSConnectionID cid, CGSWindowID wid);
int SLSGetWindowBackingStorePixelDimensionsHint(CGSConnectionID cid, CGSWindowID wid, CGSize *size);
int SLSGetWindowBackingStoreOverrideResolution(CGSConnectionID cid, CGSWindowID wid, int *resolution);
/* spec 6.1: five 32-bit out-pointers in integer registers; field order
 * matches the public header. */
int SLSGetWindowShadowAndRimParameters(CGSConnectionID cid, CGSWindowID wid,
        int *stdDev, int *density, int *offsetX, int *offsetY, int *flags);
/* spec 6.2: third argument is a region pointer, fourth a by-value CGRect. */
int SLSFlushWindow(CGSConnectionID cid, CGSWindowID wid, CGSRegionRef region,
                   CGRect flushRect);
/* Eden Phase 4C/D: attach a client IOSurface (via Mach port) as window backing store. */
int SLSSetWindowSurface(CGSConnectionID cid, CGSWindowID wid, IOSurfaceRef surface);
int SLSSetWindowSurfacePort(CGSConnectionID cid, CGSWindowID wid, mach_port_t surfacePort);
int SLSSetWindowSurfaceInRect(CGSConnectionID cid, CGSWindowID wid, IOSurfaceRef surface,
                              CGRect dirtyRect);
int SLSSetWindowSurfacePortInRect(CGSConnectionID cid, CGSWindowID wid, mach_port_t surfacePort,
                                  CGRect dirtyRect);
int SLSDropWindowCachedSurface(CGSConnectionID cid, CGSWindowID wid);
int SLSDisableUpdate(CGSConnectionID cid);
/* spec 2: five arguments; arguments 3-5 are not identified. */
void *SLSCopyWindowGroup(CGSConnectionID cid, CGSWindowID wid, long arg3,
                         long arg4, long arg5);
void *SLSCopySpaces(CGSConnectionID cid, unsigned int mask);
void *SLSCopyManagedDisplays(CGSConnectionID cid);
/* spec 2: return the display UUID string. */
void *SLSCopyBestManagedDisplayForPoint(CGSConnectionID cid, CGPoint point);
void *SLSCopyBestManagedDisplayForRect(CGSConnectionID cid, CGRect rect);
void *SLSCopyManagedDisplayForSpace(CGSConnectionID cid, unsigned long long space);
void *SLSCopyManagedDisplayForWindow(CGSConnectionID cid, CGSWindowID wid);
/* spec 2: CGError (did, CFUUIDRef *out); *out is cleared first. */
int SLSCopyDisplayUUID(unsigned int display, void **outUUID);
int SLSGetDisplayBounds(unsigned int display, CGRect *outRect);
/* spec 6.1: float value in s0, display id second, no out-pointer. */
int SLSGetDisplayBrightness(float value, CGDirectDisplayID did);
int SLSGetDisplayDepth(unsigned int display, int *depth);
int SLSGetDisplayRowBytes(unsigned int display, int *outRowBytes);
int SLSGetDisplayOpenGLDisplayMask(unsigned int display);
/* spec 2 says 8 bytes (a double); a host probe shows a 16-byte write of two
 * doubles (16384.0, 16384.0), i.e. a CGSize. */
int SLSGetDisplayMaxOpenGLSurfaceSize(unsigned int display, CGSize *outSize);
int SLSGetDisplayMenubarHeight(unsigned int display, unsigned int *outHeight);
int SLSGetDebugOptions(int *outOptions);
int SLSGetDenyWindowServerConnections(void);
int SLSGetAppearanceThemeSwitchesAutomatically(void);
int SLSGetActiveMenuBarDrawingStyle(CGSConnectionID cid, int *outStyle);
/* spec 2: the host writes one byte. */
int SLSGetMenuBarAutohideEnabled(CGSConnectionID cid, bool *outEnabled);
int SLSGetGlobalHotKeyOperatingMode(CGSConnectionID cid, int *outMode);
int SLSGetLoginName(char *outName);  /* spec 6.1: writes NUL at outName[0] */

/* --- Additional SLS functions imported by Apple frameworks (clean-room
 * ABI interoperability; no Apple code). --- */
int SLSGetAppearanceThemeLegacy(void);
/* settled: a 16-byte struct (its two 64-bit words) + three 64-bit values +
 * an int display id + a uint64 out[4] pointer.  Field names are not claimed. */
void SLSGetDisplayAppleThemeLegacyRect(unsigned long long rect0,
        unsigned long long rect1, unsigned long long a3, unsigned long long a4,
        unsigned long long a5, int displayID, unsigned long long *out);
bool SLSGetMenuBarUsesRTLLayoutOnDisplayLegacy(const void *displayUUID);
int SLSGetMenuBarVisibilityOverrideOnDisplay(const void *displayUUID,
                                             unsigned int *out);
int SLSGetSpaceNeedsSafeAperture(unsigned long long spaceID,
                                 unsigned long long *out);
bool SLSGetSystemUIHasRTLDirectionLegacy(void);
int SLSGetUnifiedKeyMapping(unsigned long long *out);
CGSize SLSStatusBarGetRequiredSpace(void);
/* spec rows 9-14: data symbols, not functions. */
extern CFStringRef kSLMenuBarIsRevealedKey;
extern CFStringRef kSLMenuBarRevealDurationKey;
extern CFStringRef kSLSMenuBarHasHiddenUserspaceBarKey;
extern CFStringRef kSLSMenuBarIncreasedContrast;
extern CFStringRef kSLSMenuBarRTLKey;          /* value: "menuBarRTL" */
extern CFStringRef kSLSMenuBarReduceTransparency;

int SLAcquireDisplayFadeReservation(float fade, unsigned int *outToken);
void SLAssociateMouseAndMouseCursorPosition(int associated);
int SLBeginDisplayConfiguration(void **outConfig);
int SLCancelDisplayConfiguration(void *config);
void SLCaptureAllDisplays(void);
int SLCaptureAllDisplaysWithOptions(unsigned long long options);
int SLCompleteDisplayConfiguration(void);
long SLConfigureDisplayFadeEffect(int a1, int a2, int a3, int a4, int a5,
                                  CGSConfigData *config);
void SLConfigureDisplayMirrorOfDisplay(CGSConfigData *config, int displayID,
                                       int mirrorOfDisplayID);
void SLConfigureDisplayMode(CGSConfigData *config, unsigned long long mode,
                            int displayID);
void SLConfigureDisplayOrigin(CGSConfigData *config, int displayID, int x, int y);

/* Display modeset, HiDPI backing scale, and WM state/action helpers. */
int SLSGetDisplayBackingScaleFactor(unsigned int display, double *outScale);
int SLSSetDisplayBackingScaleFactor(unsigned int display, double scale);
int SLSSetDisplayMode(unsigned int display, unsigned int width, unsigned int height);
int SLSGetDisplayProperties(unsigned int display, unsigned int *outWidth,
                            unsigned int *outHeight, float *outBackingScale,
                            uint32_t *outPresentSeq, uint32_t *outDirtyFrames);
int SLSWindowPerformWMAction(CGSConnectionID cid, CGSWindowID wid,
                             uint32_t action, int32_t arg1, int32_t arg2,
                             const char *text);
int SLSQueryWMState(CGSConnectionID cid, uint32_t *outFocusedWid,
                    uint32_t *outWindowCount, uint32_t *outVisibleCount,
                    uint32_t *outSwitcherActive, char *outActiveApp,
                    size_t activeAppLen, char *outActiveMenu,
                    size_t activeMenuLen);
/* PID of the focused window's owning process, from the same WindowServer
 * state that SLSQueryWMState reports (0 when no ordinary app is focused). */
int SLSGetActivePID(int *outPid);
/* P2-LIVE-63: Darwin notifyd topic posted by SkyLightServer on focus changes.
 * State payload holds the currently focused window ID (0 if none). */
extern const char *const kSLSFocusChangedNotification;

/* Darwin notifyd topic posted by SkyLightServer on lock-shield state changes.
 * State payload holds 1 when locked (active shield onscreen) or 0 when unlocked. */
extern const char *const kSLSShieldStateChangedNotification;

/* Modal input grab API for menus and popovers.
 * While active, outside clicks dismiss the grab without reaching windows below,
 * and SkyLightServer auto-releases the grab on owner exit, screen lock, window
 * hide/destroy, replacement, or session reset. */
extern const char *const kSLSInputGrabDismissedNotification;

/* Event-driven shell notifyd topics (monotonic uint64_t generation counters). */
extern const char *const kSLSWindowListChangedNotification;
extern const char *const kSLSDisplayGeometryChangedNotification;
extern const char *const kSLSMenuBarStateChangedNotification;
extern const char *const kSLSOverlayOpenedNotification;

/* Modal input grab flags for SLSAcquireInputGrab().
 * kSLSInputGrabDefault treats all onscreen windows belonging to the grab
 * owner's connection as inside the grab; an app popup that must dismiss on a
 * click in its own main window therefore needs kSLSInputGrabWindowOnly. */
enum {
    kSLSInputGrabDefault = 0u,
    kSLSInputGrabWindowOnly = (1u << 0),
};

enum {
    kSLSGrabDismissNone = 0u,
    kSLSGrabDismissOutsideClick = 1u,
    kSLSGrabDismissShield = 2u,
    kSLSGrabDismissOwnerExit = 3u,
    kSLSGrabDismissWindowClosed = 4u,
    kSLSGrabDismissReplaced = 5u,
    kSLSGrabDismissSessionReset = 6u,
};

int SLSAcquireInputGrab(CGSConnectionID cid, CGSWindowID wid, uint32_t flags);
int SLSReleaseInputGrab(CGSConnectionID cid, CGSWindowID wid);

/* Fast cached focused-window query backed by notify_register_check /
 * notify_check / notify_get_state. Performs zero Mach IPC to SkyLightServer
 * when focus is unchanged, falling back to SLSQueryWMState only if notifyd
 * state is uninitialized or unavailable. */
int SLSGetFocusedWindowIDCached(CGSConnectionID cid, uint32_t *outFocusedWid);

/* Diagnostic counters for SLSGetFocusedWindowIDCached() and SLSQueryWMState(). */
typedef struct SLSFocusCacheStats {
    uint64_t cache_hits;
    uint64_t notify_refreshes;
    uint64_t ipc_fallbacks;
    uint64_t query_wm_state_calls;
} SLSFocusCacheStats;

void SLSGetFocusCacheStats(SLSFocusCacheStats *outStats);

int SLSSetDockRect(CGSConnectionID cid, CGRect dockRect);
int SLSSetAppearanceMode(CGSConnectionID cid, int darkMode);
/* Current NSApplicationActivationPolicy for an app process (0 regular,
 * 1 accessory, 2 prohibited).  SLSGetApplicationActivationPolicy returns
 * kSLSErrorSuccess with *outPolicy == -1 when the app has not set one. */
int SLSSetApplicationActivationPolicy(CGSConnectionID cid, int policy);
int SLSGetApplicationActivationPolicy(CGSConnectionID cid, pid_t pid, int *outPolicy);
int SLSGetCompositorStats(CGSConnectionID cid, uint64_t *outFrames,
                          uint64_t *outP99Us, uint32_t *outLastDirtyRects,
                          uint32_t *outMaxDirtyRects,
                          uint64_t *outLastTeardownUs);

typedef struct SLSChoreographyStats {
    uint64_t frames_total;
    uint64_t p99_us;
    uint32_t last_dirty_rects;
    uint32_t max_dirty_rects;
    uint64_t last_teardown_us;
    uint32_t dark_mode;
    float    backing_scale;
    uint32_t scale_changes;
    uint64_t anim_frames;
    uint32_t anim_active;
    uint32_t shield_active;
    uint32_t shield_blocked_events;
    uint32_t session_resets;
    uint32_t active_windows;
    uint32_t active_surfaces;
} SLSChoreographyStats;

int SLSGetChoreographyStats(CGSConnectionID cid, SLSChoreographyStats *outStats);
int SLSSessionReset(CGSConnectionID cid, uint32_t flags);

/* Phase 7 P7-VF1: Compositor backdrop blur & vibrancy materials */
typedef enum SLBackdropMaterial {
    SLBackdropMaterialNone         = 0,
    SLBackdropMaterialTitlebar     = 1,
    SLBackdropMaterialMenu         = 2,
    SLBackdropMaterialPopover      = 3,
    SLBackdropMaterialSidebar      = 4,
    SLBackdropMaterialHUDWindow    = 5,
    SLBackdropMaterialDock         = 6,
    SLBackdropMaterialFullScreenUI = 7
} SLBackdropMaterial;

typedef enum SLBackdropAppearance {
    SLBackdropAppearanceAuto  = 0,
    SLBackdropAppearanceLight = 1,
    SLBackdropAppearanceDark  = 2
} SLBackdropAppearance;

/* blurRadius and cornerRadius overrides are in backing pixels (pass <= 0 for
 * blur to use the material preset; pass cornerRadius < 0 to use the preset
 * or default radius, or >= 0 for an explicit pixel radius). */
int SLSWindowSetBackdropMaterial(CGSConnectionID cid, CGSWindowID wid,
                                 int32_t material, int32_t appearance,
                                 float blurRadius, float cornerRadius,
                                 float tintOpacity);
int SLSWindowGetBackdropMaterial(CGSConnectionID cid, CGSWindowID wid,
                                 int32_t *outMaterial, int32_t *outAppearance,
                                 float *outBlurRadius, float *outCornerRadius,
                                 float *outTintOpacity);

/* Phase 8 P8-HARM-3: Harmony Preferences & Opt-In Compositor Blur IPC */
typedef enum SLHarmonyThemeFamily {
    SLHarmonyThemeModern  = 0,
    SLHarmonyThemeClassic = 1
} SLHarmonyThemeFamily;

typedef enum SLHarmonyAccentColor {
    SLHarmonyAccentTeal       = 0,
    SLHarmonyAccentSage       = 1,
    SLHarmonyAccentAmber      = 2,
    SLHarmonyAccentTerracotta = 3,
    SLHarmonyAccentIndigo     = 4,
    SLHarmonyAccentGraphite   = 5
} SLHarmonyAccentColor;

enum {
    SLHarmonyPrefThemeFamily      = (1u << 0),
    SLHarmonyPrefAccentColor      = (1u << 1),
    SLHarmonyPrefBackdropBlur     = (1u << 2),
    SLHarmonyPrefReduceMotion     = (1u << 3),
    SLHarmonyPrefIncreaseContrast = (1u << 4),
    SLHarmonyPrefThemeId          = (1u << 6),
    SLHarmonyPrefAll              = 0x1Fu
};

typedef struct SLHarmonyPreferences {
    uint32_t mask;                 /* bitmask of SLHarmonyPref* (0 == All) */
    uint32_t theme_family;         /* legacy SLHarmonyThemeModern / Classic */
    uint32_t accent_color;         /* SLHarmonyAccent* */
    uint32_t enable_backdrop_blur; /* 0 = OFF (default, 0 blur cache bytes), 1 = ON */
    uint32_t reduce_motion;        /* 0 / 1 */
    uint32_t increase_contrast;    /* 0 / 1 */
    char theme_id[64];             /* canonical theme id when mask & SLHarmonyPrefThemeId */
} SLHarmonyPreferences;

typedef struct SLHarmonyCompositorState {
    uint32_t theme_family;
    uint32_t accent_color;
    uint32_t enable_backdrop_blur;
    uint32_t reduce_motion;
    uint32_t increase_contrast;
    uint64_t blur_cache_bytes;
    uint64_t blur_cache_cap_bytes;
    uint32_t prefs_seq;
    char theme_id[64];
} SLHarmonyCompositorState;

int SLSSetHarmonyPreferences(CGSConnectionID cid, const SLHarmonyPreferences *prefs);
int SLSGetHarmonyPreferences(CGSConnectionID cid, SLHarmonyPreferences *outPrefs);
int SLSGetHarmonyCompositorState(CGSConnectionID cid, SLHarmonyCompositorState *outState);

/* Phase 8 P8-DSK-1: Cross-Process Drag-and-Drop IPC */
enum {
    SLSDragEventEnter    = 50310,
    SLSDragEventMove     = 50311,
    SLSDragEventLeave    = 50312,
    SLSDragEventDrop     = 50313,
    SLSDragEventFeedback = 50314,
    SLSDragEventEnd      = 50315
};

typedef struct SLSDragEventMessage {
    mach_msg_header_t header;
    uint32_t          session_id;
    uint32_t          wid;
    int32_t           x;
    int32_t           y;
    uint32_t          allowed_ops;
    uint32_t          operation;
    uint32_t          accepted;
    char              pboard_name[128];
} SLSDragEventMessage;

typedef struct SLSDragState {
    uint32_t active;
    uint32_t session_id;
    uint32_t source_wid;
    uint32_t target_wid;
    int32_t  x;
    int32_t  y;
    uint32_t allowed_ops;
    uint32_t accepted_op;
    int32_t  overlay_w;
    int32_t  overlay_h;
    uint32_t events_sent;
    char     pboard_name[128];
} SLSDragState;

int SLSDragRegisterPort(CGSConnectionID cid, mach_port_t dragRecvPort);
int SLSWindowSetAcceptsDrag(CGSConnectionID cid, CGSWindowID wid, int accepts);
int SLSDragBegin(CGSConnectionID cid, CGSWindowID sourceWid, const char *pboardName,
                 uint32_t allowedOps, int32_t x, int32_t y,
                 IOSurfaceRef dragSurface, int32_t imgW, int32_t imgH,
                 int32_t hotX, int32_t hotY, uint32_t *outSessionID);
int SLSDragMove(CGSConnectionID cid, uint32_t sessionID, int32_t x, int32_t y);
int SLSDragDrop(CGSConnectionID cid, uint32_t sessionID, int32_t x, int32_t y);
int SLSDragReply(CGSConnectionID cid, uint32_t sessionID, CGSWindowID targetWid,
                 uint32_t acceptedOp);
int SLSDragDropResult(CGSConnectionID cid, uint32_t sessionID, CGSWindowID targetWid,
                      int accepted, uint32_t performedOp);
int SLSDragCancel(CGSConnectionID cid, uint32_t sessionID);
int SLSDragQueryState(CGSConnectionID cid, SLSDragState *outState);

/* P1-LIVE-72: Push per-window min/max size limits (in physical backing pixels;
 * 0 = unconstrained) to SkyLightServer. */
int SLSSetWindowSizeLimits(CGSConnectionID cid, CGSWindowID wid,
                           CGSize minSize, CGSize maxSize);

/* Restrict pointer hit-testing for wid to a sub-rect in window-relative
 * top-left physical backing pixels (e.g. Dock pill inside magnification
 * headroom, or popover card inside shadow padding). Pass an empty/zero rect
 * to restore full-window hit-testing. */
int SLSSetWindowInputRect(CGSConnectionID cid, CGSWindowID wid, CGRect inputRect);
