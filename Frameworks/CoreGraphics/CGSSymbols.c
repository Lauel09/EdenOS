/*
 * CoreGraphics' CGS* aliases of SkyLight's SLS* implementations.
 *
 * On Apple, CoreGraphics loads SkyLight with LC_LOAD_UPWARD_DYLIB and its
 * export trie maps CGS names to SLS implementations:
 *   [re-export] _CGSMainConnectionID (_SLSMainConnectionID from SkyLight)
 * These thin forwarders reproduce that ABI for clients linking -framework
 * CoreGraphics.  The build links SkyLight with -upward_library (see the
 * CoreGraphics Makefile), so the SLS names resolve from the re-export.
 *
 * Clean-room implementation for ABI interoperability; no Apple code.
 *
 * Clean room: written from observed export names / public docs only.
 *   Apple: dyld_info -exports CoreGraphics ([re-export] CGS <- SLS from SkyLight)
 *   host probe: tools/tests/w4-cgs-probe.c -- return codes and level constants
 */
#include <sys/types.h>
#include <stdbool.h>
#include <stddef.h>
#include <mach/mach.h>
#include <CoreFoundation/CFArray.h>
#include <CoreGraphics/CGGeometry.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;
typedef int CGSWindowOrderingMode;

extern CGSConnectionID SLSMainConnectionID(void);
extern int SLSNewConnection(int, CGSConnectionID *);
extern int SLSReleaseConnection(CGSConnectionID);
extern int SLSGetOnScreenWindowList(CGSConnectionID, CGSConnectionID, int, CGSWindowID *, int *);
extern int SLSGetWindowLevel(CGSConnectionID, CGSWindowID, int *);
extern int SLSSetWindowLevel(CGSConnectionID, CGSWindowID, int);
extern int SLSGetWindowBounds(CGSConnectionID, CGSWindowID, void *);
extern int SLSMoveWindow(CGSConnectionID, CGSWindowID, const CGPoint *);
extern int SLSOrderWindow(CGSConnectionID, CGSWindowID, CGSWindowOrderingMode,
                          CGSWindowID);
extern int SLSGetWindowOwner(CGSConnectionID, CGSWindowID, CGSConnectionID *);
extern int SLSGetWindowAlpha(CGSConnectionID, CGSWindowID, float *);
extern int SLSGetWindowOpacity(CGSConnectionID, CGSWindowID, bool *);
extern int SLSGetWindowDepth(CGSConnectionID, CGSWindowID, int *);
extern int SLSDefaultKeyboardID(void);

CGSConnectionID CGSMainConnectionID(void) { return SLSMainConnectionID(); }
int CGSNewConnection(int z, CGSConnectionID *c) { return SLSNewConnection(z, c); }
int CGSReleaseConnection(CGSConnectionID c) { return SLSReleaseConnection(c); }
extern int SLSGetEventPort(CGSConnectionID, unsigned int *);
int CGSGetEventPort(CGSConnectionID c, mach_port_t *p)
{ return SLSGetEventPort(c, (unsigned int *)p); }
int CGSGetOnScreenWindowList(CGSConnectionID c, CGSConnectionID t, int m, CGSWindowID *l, int *n)
{ return SLSGetOnScreenWindowList(c, t, m, l, n); }
int CGSGetWindowLevel(CGSConnectionID c, CGSWindowID w, int *l)
{ return SLSGetWindowLevel(c, w, l); }
int CGSSetWindowLevel(CGSConnectionID c, CGSWindowID w, int l)
{ return SLSSetWindowLevel(c, w, l); }
int CGSGetWindowBounds(CGSConnectionID c, CGSWindowID w, void *b)
{ return SLSGetWindowBounds(c, w, b); }
int CGSMoveWindow(CGSConnectionID c, CGSWindowID w, const CGPoint *o)
{ return SLSMoveWindow(c, w, o); }
int CGSOrderWindow(CGSConnectionID c, CGSWindowID w, CGSWindowOrderingMode p,
                   CGSWindowID o)
{ return SLSOrderWindow(c, w, p, o); }
int CGSGetWindowOwner(CGSConnectionID c, CGSWindowID w, CGSConnectionID *o)
{ return SLSGetWindowOwner(c, w, o); }
int CGSGetWindowAlpha(CGSConnectionID c, CGSWindowID w, float *a)
{ return SLSGetWindowAlpha(c, w, a); }
int CGSGetWindowOpacity(CGSConnectionID c, CGSWindowID w, bool *o)
{ return SLSGetWindowOpacity(c, w, o); }
int CGSGetWindowDepth(CGSConnectionID c, CGSWindowID w, int *d)
{ return SLSGetWindowDepth(c, w, d); }
int CGSDefaultKeyboardID(void) { return SLSDefaultKeyboardID(); }

/* X2: CGS* aliases of the next SLS* surface.  Apple's CoreGraphics export
 * trie re-exports both spellings from SkyLight (Apple: CoreGraphics.tbd,
 * SkyLight.tbd; host probe: X2-sig-probe.c). */
extern int SLSSetWindowTitle(CGSConnectionID, CGSWindowID, const void *);
extern int SLSGetWindowTags(CGSConnectionID, CGSWindowID, unsigned long long *, unsigned int);
extern int SLSSetWindowTags(CGSConnectionID, CGSWindowID, const unsigned long long *, unsigned int);
extern int SLSClearWindowTags(CGSConnectionID, CGSWindowID, const unsigned long long *, unsigned int);
extern int SLSSetWindowShadowAndRimParameters(CGSConnectionID, CGSWindowID, CGFloat, CGFloat, int, int, int);
extern int SLSCopyWindowProperty(CGSConnectionID, CGSWindowID, const void *, void **);
extern int SLSSetWindowProperty(CGSConnectionID, CGSWindowID, const void *, const void *);
extern int SLSGetScreenRectForWindow(CGSConnectionID, CGSWindowID, void *);
extern int SLSSetWindowAlpha(CGSConnectionID, CGSWindowID, float);
extern int SLSSetWindowOpacity(CGSConnectionID, CGSWindowID, bool);
extern int SLSGetWindowSharingState(CGSConnectionID, CGSWindowID, int *);
extern int SLSSetWindowSharingState(CGSConnectionID, CGSWindowID, int);
extern int SLSGetWindowResolution(CGSConnectionID, CGSWindowID, double *);
extern int SLSSetWindowResolution(CGSConnectionID, CGSWindowID, double);
extern int SLSSetWindowAutofill(CGSConnectionID, CGSWindowID, int);
extern int SLSGetWindowMouseLocation(CGSConnectionID, CGSWindowID, void *);
extern int SLSGetWindowSubLevel(CGSConnectionID, CGSWindowID);
extern int SLSSetWindowSubLevel(CGSConnectionID, CGSWindowID, int);
extern int SLSGetWindowGeometry(CGSConnectionID, CGSWindowID, CGRect *, int *);
extern int SLSGetWindowFlushSeed(CGSConnectionID, CGSWindowID, unsigned int *);
extern CGSize SLSGetWindowSize(CGSConnectionID);  /* spec 6.1 */
extern int SLSGetWindowEventMask(CGSConnectionID, CGSWindowID, int *);
extern int SLSReleaseWindow(CGSConnectionID, CGSWindowID);
extern int SLSGetWindowList(CGSConnectionID, CGSConnectionID, int, CGSWindowID *, int *);
extern int SLSGetOnScreenWindowCount(CGSConnectionID, CGSConnectionID, int *);
extern int SLSGetWindowType(CGSConnectionID, CGSWindowID, int *);
extern int SLSGetZoomParameters(CGSConnectionID, double *, double *, bool *);
extern int SLSGetDisplayList(unsigned int, void *, unsigned int *);
extern int SLSGetActiveDisplayList(unsigned int, void *, unsigned int *);
extern int SLSGetOnlineDisplayList(unsigned int, void *, unsigned int *);
extern int SLSGetDisplaysWithOpenGLDisplayMask(unsigned int, unsigned int, void *, unsigned int *);
extern int SLSKitVersion(void);

/* host probe: Apple's CGSSetWindowTitle takes a CFStringRef, not a C string. */
int CGSSetWindowTitle(CGSConnectionID c, CGSWindowID w, CFStringRef t)
{ return SLSSetWindowTitle(c, w, t); }
int CGSGetWindowTags(CGSConnectionID c, CGSWindowID w, unsigned long long *t, unsigned int m)
{ return SLSGetWindowTags(c, w, t, m); }
int CGSSetWindowTags(CGSConnectionID c, CGSWindowID w, const unsigned long long *t, unsigned int m)
{ return SLSSetWindowTags(c, w, t, m); }
int CGSClearWindowTags(CGSConnectionID c, CGSWindowID w, const unsigned long long *t, unsigned int m)
{ return SLSClearWindowTags(c, w, t, m); }
int CGSSetWindowShadowAndRimParameters(CGSConnectionID c, CGSWindowID w, CGFloat s, CGFloat d, int x, int y, int f)
{ return SLSSetWindowShadowAndRimParameters(c, w, s, d, x, y, f); }
int CGSCopyWindowProperty(CGSConnectionID c, CGSWindowID w, const void *k, void **v)
{ return SLSCopyWindowProperty(c, w, k, v); }
int CGSSetWindowProperty(CGSConnectionID c, CGSWindowID w, const void *k, const void *v)
{ return SLSSetWindowProperty(c, w, k, v); }
int CGSGetScreenRectForWindow(CGSConnectionID c, CGSWindowID w, void *r)
{ return SLSGetScreenRectForWindow(c, w, r); }
int CGSSetWindowAlpha(CGSConnectionID c, CGSWindowID w, float a)
{ return SLSSetWindowAlpha(c, w, a); }
int CGSSetWindowOpacity(CGSConnectionID c, CGSWindowID w, bool a)
{ return SLSSetWindowOpacity(c, w, a); }
int CGSGetWindowSharingState(CGSConnectionID c, CGSWindowID w, int *s)
{ return SLSGetWindowSharingState(c, w, s); }
int CGSSetWindowSharingState(CGSConnectionID c, CGSWindowID w, int s)
{ return SLSSetWindowSharingState(c, w, s); }
int CGSGetWindowResolution(CGSConnectionID c, CGSWindowID w, double *r)
{ return SLSGetWindowResolution(c, w, r); }
int CGSSetWindowResolution(CGSConnectionID c, CGSWindowID w, double r)
{ return SLSSetWindowResolution(c, w, r); }
int CGSSetWindowAutofill(CGSConnectionID c, CGSWindowID w, int a)
{ return SLSSetWindowAutofill(c, w, a); }
int CGSGetWindowMouseLocation(CGSConnectionID c, CGSWindowID w, void *p)
{ return SLSGetWindowMouseLocation(c, w, p); }
int CGSGetWindowSubLevel(CGSConnectionID c, CGSWindowID w)
{ return SLSGetWindowSubLevel(c, w); }
int CGSSetWindowSubLevel(CGSConnectionID c, CGSWindowID w, int l)
{ return SLSSetWindowSubLevel(c, w, l); }
int CGSGetWindowGeometry(CGSConnectionID c, CGSWindowID w, CGRect *g, int *o)
{ return SLSGetWindowGeometry(c, w, g, o); }
int CGSGetWindowFlushSeed(CGSConnectionID c, CGSWindowID w, unsigned int *s)
{ return SLSGetWindowFlushSeed(c, w, s); }
CGSize CGSGetWindowSize(CGSConnectionID c) { return SLSGetWindowSize(c); }
int CGSGetWindowEventMask(CGSConnectionID c, CGSWindowID w, int *m)
{ return SLSGetWindowEventMask(c, w, m); }
int CGSReleaseWindow(CGSConnectionID c, CGSWindowID w)
{ return SLSReleaseWindow(c, w); }
int CGSGetWindowList(CGSConnectionID c, CGSConnectionID t, int m, CGSWindowID *l, int *n)
{ return SLSGetWindowList(c, t, m, l, n); }
int CGSGetOnScreenWindowCount(CGSConnectionID c, CGSConnectionID t, int *n)
{ return SLSGetOnScreenWindowCount(c, t, n); }
int CGSGetWindowType(CGSConnectionID c, CGSWindowID w, int *t)
{ return SLSGetWindowType(c, w, t); }
int CGSGetZoomParameters(CGSConnectionID c, double *xy, double *s, bool *f)
{ return SLSGetZoomParameters(c, xy, s, f); }
int CGSGetDisplayList(unsigned int m, void *l, unsigned int *n)
{ return SLSGetDisplayList(m, l, n); }
int CGSGetActiveDisplayList(unsigned int m, void *l, unsigned int *n)
{ return SLSGetActiveDisplayList(m, l, n); }
int CGSGetOnlineDisplayList(unsigned int m, void *l, unsigned int *n)
{ return SLSGetOnlineDisplayList(m, l, n); }
int CGSGetDisplaysWithOpenGLDisplayMask(unsigned int m, unsigned int max, void *l, unsigned int *n)
{ return SLSGetDisplaysWithOpenGLDisplayMask(m, max, l, n); }
int CGSKitVersion(void) { return SLSKitVersion(); }

/* Legacy entry point ravyn's AppKit calls.  Apple removed it from SDK 26, so
 * there is no tbd declaration; it must still resolve for old binaries.  The
 * CFArray is toll-free bridged to the NSArray AppKit expects. */
static void *cgs_empty_numbers;
void *CGSOrderedWindowNumbers(void)
{
    if (cgs_empty_numbers == NULL) {
        CFArrayCallBacks cb = {0};
        cgs_empty_numbers = (void *)CFArrayCreate(NULL, NULL, 0, &cb);
    }
    return cgs_empty_numbers;
}

/* Y2: CGS region API.  Apple exports these names from CoreGraphics
 * (SDK CoreGraphics.tbd); the host exports no SLS* region aliases, so the
 * implementations live in SkyLight under ravyn-internal SLS spellings and
 * these thin forwarders provide the Apple ABI. */
typedef const void *CGSRegionRef;
typedef void *CGSRegionEnumeratorRef;

extern int SLSNewRegionWithRect(const CGRect *, CGSRegionRef *);
extern int SLSNewEmptyRegion(CGSRegionRef *);
extern int SLSRegionCreateWithBytes(const void *, size_t, CGSRegionRef *);
extern const void *SLSRegionGetDataBytePtr(CGSRegionRef);
extern size_t SLSRegionGetDataLength(CGSRegionRef);
extern int SLSReleaseRegion(CGSRegionRef);
extern int SLSRegionRetain(CGSRegionRef);
extern int SLSRegionIsEmpty(CGSRegionRef);
extern int SLSRegionIsRectangular(CGSRegionRef);
extern int SLSGetRegionRectCount(CGSRegionRef);
extern int SLSGetRegionBounds(CGSRegionRef, CGRect *);
extern int SLSPointInRegion(CGSRegionRef, const CGPoint *);
extern int SLSRectInRegion(CGSRegionRef, const CGRect *);
extern int SLSRegionIntersectsRect(CGSRegionRef, CGRect);
extern int SLSRegionIntersectsRegion(CGSRegionRef, CGSRegionRef);
extern int SLSRegionsEqual(CGSRegionRef, CGSRegionRef);
extern int SLSUnionRegion(CGSRegionRef, CGSRegionRef, CGSRegionRef *);
extern int SLSIntersectRegion(CGSRegionRef, CGSRegionRef, CGSRegionRef *);
extern int SLSDiffRegion(CGSRegionRef, CGSRegionRef, CGSRegionRef *);
extern int SLSXorRegion(CGSRegionRef, CGSRegionRef, CGSRegionRef *);
extern CGSRegionEnumeratorRef SLSRegionEnumerator(CGSRegionRef);
extern CGRect *SLSNextRect(CGSRegionEnumeratorRef);
extern int SLSReleaseRegionEnumerator(CGSRegionEnumeratorRef);

int CGSNewRegionWithRect(const CGRect *r, CGSRegionRef *o) { return SLSNewRegionWithRect(r, o); }
int CGSNewEmptyRegion(CGSRegionRef *o) { return SLSNewEmptyRegion(o); }
int CGSReleaseRegion(CGSRegionRef r) { return SLSReleaseRegion(r); }
int CGSRegionRetain(CGSRegionRef r) { return SLSRegionRetain(r); }
int CGSRegionIsEmpty(CGSRegionRef r) { return SLSRegionIsEmpty(r); }
int CGSRegionIsRectangular(CGSRegionRef r) { return SLSRegionIsRectangular(r); }
int CGSGetRegionRectCount(CGSRegionRef r) { return SLSGetRegionRectCount(r); }
int CGSGetRegionBounds(CGSRegionRef r, CGRect *b) { return SLSGetRegionBounds(r, b); }
int CGSPointInRegion(CGSRegionRef r, const CGPoint *p) { return SLSPointInRegion(r, p); }
int CGSRegionContainsPoint(CGSRegionRef r, const CGPoint *p) { return SLSPointInRegion(r, p); }
int CGSRectInRegion(CGSRegionRef r, const CGRect *q) { return SLSRectInRegion(r, q); }
int CGSRegionIntersectsRect(CGSRegionRef r, CGRect q) { return SLSRegionIntersectsRect(r, q); }
int CGSRegionIntersectsRegion(CGSRegionRef a, CGSRegionRef b) { return SLSRegionIntersectsRegion(a, b); }
int CGSRegionsEqual(CGSRegionRef a, CGSRegionRef b) { return SLSRegionsEqual(a, b); }
int CGSUnionRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *o) { return SLSUnionRegion(a, b, o); }
int CGSIntersectRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *o) { return SLSIntersectRegion(a, b, o); }
int CGSDiffRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *o) { return SLSDiffRegion(a, b, o); }
int CGSXorRegion(CGSRegionRef a, CGSRegionRef b, CGSRegionRef *o) { return SLSXorRegion(a, b, o); }
CGSRegionEnumeratorRef CGSRegionEnumerator(CGSRegionRef r) { return SLSRegionEnumerator(r); }
CGRect *CGSNextRect(CGSRegionEnumeratorRef e) { return SLSNextRect(e); }
int CGSReleaseRegionEnumerator(CGSRegionEnumeratorRef e) { return SLSReleaseRegionEnumerator(e); }

/* Y2: CGS space aliases (CoreGraphics.tbd names; host probes Y2-spaces-*). */
extern unsigned long long SLSGetActiveSpace(CGSConnectionID);
extern void *SLSCopySpaces(CGSConnectionID, unsigned int);
extern unsigned long long SLSManagedDisplayGetCurrentSpace(CGSConnectionID, const void *);
extern void *SLSCopyManagedDisplaySpaces(CGSConnectionID);

unsigned long long CGSGetActiveSpace(CGSConnectionID c)
{ return SLSGetActiveSpace(c); }
void *CGSCopySpaces(CGSConnectionID c, unsigned int m)
{ return SLSCopySpaces(c, m); }
unsigned long long CGSManagedDisplayGetCurrentSpace(CGSConnectionID c, CFStringRef d)
{ return SLSManagedDisplayGetCurrentSpace(c, d); }
void *CGSCopyManagedDisplaySpaces(CGSConnectionID c)
{ return SLSCopyManagedDisplaySpaces(c); }

/* A3: remaining ranked CGS.tbd aliases (Apple: CoreGraphics.tbd, SkyLight.tbd;
 * names from tools/tests/w4-cgs-targets.txt).  Thin forwarders to the SLS
 * implementations in SkyLight, matching CoreGraphics' re-export ABI. */
extern CGSConnectionID SLSDefaultConnectionForThread(void);
extern int SLSGetWindowAccelerationCapability(CGSConnectionID, CGSWindowID, int *);
extern void SLSGetWindowAutofill(CGSConnectionID, CGSWindowID, bool *);  /* spec 6.1 */
extern int SLSGetWindowCount(CGSConnectionID, CGSConnectionID, int *);
extern int SLSGetWindowEventReceiver(CGSConnectionID, CGSWindowID, void *);
extern int SLSGetWindowListWithTags(CGSConnectionID, CGSConnectionID, int,
        CGSWindowID *, int, int, unsigned long long *, unsigned long long *, int);
extern int SLSGetWindowPresenter(CGSConnectionID, CGSWindowID, void *);
extern int SLSGetWindowResizeState(void);  /* spec 6.1: no arguments */
extern void *SLSGetWindowLayerContext(CGSConnectionID, CGSWindowID);
extern int SLSGetWindowBackingStoreOverrideResolution(CGSConnectionID, CGSWindowID, int *);
extern int SLSGetWindowShadowAndRimParameters(CGSConnectionID, CGSWindowID,
        int *, int *, int *, int *, int *);  /* spec 6.1: five 32-bit outs */
extern CGSConnectionID _SLSDefaultConnection(void);

CGSConnectionID CGSDefaultConnection(void) { return SLSMainConnectionID(); }
CGSConnectionID CGSDefaultConnectionForThread(void) { return SLSDefaultConnectionForThread(); }
/* spec 2: CoreGraphics exports _CGSDefaultConnection as a function returning
 * the main connection (SDK CoreGraphics.tbd: __CGSDefaultConnection). */
CGSConnectionID _CGSDefaultConnection(void) { return _SLSDefaultConnection(); }
int CGSGetWindowBackingStoreOverrideResolution(CGSConnectionID c, CGSWindowID w, int *v)
{ return SLSGetWindowBackingStoreOverrideResolution(c, w, v); }
int CGSGetWindowAccelerationCapability(CGSConnectionID c, CGSWindowID w, int *v)
{ return SLSGetWindowAccelerationCapability(c, w, v); }
void CGSGetWindowAutofill(CGSConnectionID c, CGSWindowID w, bool *v)
{ SLSGetWindowAutofill(c, w, v); }
int CGSGetWindowCount(CGSConnectionID c, CGSConnectionID t, int *v)
{ return SLSGetWindowCount(c, t, v); }
int CGSGetWindowEventReceiver(CGSConnectionID c, CGSWindowID w, void *v)
{ return SLSGetWindowEventReceiver(c, w, v); }
int CGSGetWindowListWithTags(CGSConnectionID c, CGSConnectionID t, int max,
        CGSWindowID *l, int ws, int opt, unsigned long long *ot,
        unsigned long long *ot2, int size)
{ return SLSGetWindowListWithTags(c, t, max, l, ws, opt, ot, ot2, size); }
int CGSGetWindowPresenter(CGSConnectionID c, CGSWindowID w, void *v)
{ return SLSGetWindowPresenter(c, w, v); }
int CGSGetWindowResizeState(void) { return SLSGetWindowResizeState(); }
void *CGSGetWindowLayerContext(CGSConnectionID c, CGSWindowID w)
{ return SLSGetWindowLayerContext(c, w); }
int CGSGetWindowShadowAndRimParameters(CGSConnectionID c, CGSWindowID w,
        int *s, int *d, int *x, int *y, int *f)
{ return SLSGetWindowShadowAndRimParameters(c, w, s, d, x, y, f); }

int CGSSetWindowBackgroundBlurRadius(CGSConnectionID c, CGSWindowID w, int radius)
{ (void)c; (void)w; (void)radius; return 0; }

/* APP-VLC-COREGRAPHICS: CGS SPIs required by vlc, firefox, and vscodium. */
typedef struct CGColorSpace *CGColorSpaceRef;
typedef void *CGContextRef;
typedef struct CGImage *CGImageRef;
typedef struct CGAffineTransform {
    CGFloat a, b, c, d, tx, ty;
} CGAffineTransform;

extern CGColorSpaceRef CGColorSpaceCreateDeviceRGB(void);
extern void CGColorSpaceRelease(CGColorSpaceRef space);
extern CGContextRef CGBitmapContextCreate(void *data, size_t width, size_t height,
                                          size_t bitsPerComponent, size_t bytesPerRow,
                                          CGColorSpaceRef space, uint32_t bitmapInfo);
extern CGImageRef CGBitmapContextCreateImage(CGContextRef context);
extern void CGContextRelease(CGContextRef context);

int CGSCreateRegisteredCursorImage(CGSConnectionID cid, const char *cursorName,
                                   CGImageRef *imageOut)
{
    (void)cid;
    if (cursorName == NULL || cursorName[0] == '\0' || imageOut == NULL)
        return 1001; /* kCGErrorIllegalArgument */

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs == NULL)
        return 1000; /* kCGErrorFailure */

    /* kCGImageAlphaPremultipliedLast == 1 */
    CGContextRef ctx = CGBitmapContextCreate(NULL, 16, 16, 8, 16 * 4, cs, 1);
    CGColorSpaceRelease(cs);
    if (ctx == NULL)
        return 1000; /* kCGErrorFailure */

    CGImageRef img = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    if (img == NULL)
        return 1000; /* kCGErrorFailure */

    *imageOut = img;
    return 0; /* kCGErrorSuccess */
}

int CGSSetDenyWindowServerConnections(bool deny)
{
    (void)deny;
    return 0; /* kCGErrorSuccess */
}

int CGSSetWindowTransform(CGSConnectionID cid, CGSWindowID wid,
                          CGAffineTransform transform)
{
    (void)cid;
    (void)wid;
    (void)transform;
    return 0; /* kCGErrorSuccess */
}

int CGSShutdownServerConnections(void)
{
    return 0; /* kCGErrorSuccess */
}

/* APP-VSCODIUM-COREGRAPHICS: remaining CGS/CG region & window SPIs for vscodium. */
CGSRegionRef CGRegionCreateWithRect(CGRect rect)
{
    CGSRegionRef region = NULL;
    if (SLSNewRegionWithRect(&rect, &region) == 0 && region != NULL)
        return region;
    if (SLSNewEmptyRegion(&region) == 0)
        return region;
    return NULL;
}

CGSRegionRef CGRegionCreateWithBytes(const void *bytes, size_t length)
{
    CGSRegionRef region = NULL;
    if (SLSRegionCreateWithBytes(bytes, length, &region) == 0 && region != NULL)
        return region;
    return NULL;
}

const void *CGRegionGetDataBytePtr(CGSRegionRef region)
{
    return SLSRegionGetDataBytePtr(region);
}

size_t CGRegionGetDataLength(CGSRegionRef region)
{
    return SLSRegionGetDataLength(region);
}

int CGSSetWindowCaptureExcludeShape(CGSConnectionID cid, CGSWindowID wid,
                                    CGSRegionRef shape)
{
    (void)wid;
    (void)shape;
    if (cid == 0)
        return 1002; /* kCGErrorInvalidConnection */
    return 0; /* kCGErrorSuccess */
}

int CGSSetWindowWarp(CGSConnectionID cid, CGSWindowID wid, int w, int h,
                     const void *mesh)
{
    (void)cid;
    (void)wid;
    if (w < 0 || h < 0)
        return 1001; /* kCGErrorIllegalArgument */
    if (w > 0 && h > 0 && mesh == NULL)
        return 1001; /* kCGErrorIllegalArgument */
    return 0; /* kCGErrorSuccess */
}

