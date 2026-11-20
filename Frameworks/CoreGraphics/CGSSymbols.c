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
 * Clean room: written from observed export names / public docs only.
 *   Apple: dyld_info -exports CoreGraphics ([re-export] CGS <- SLS from SkyLight)
 *   host probe: tools/tests/w4-cgs-probe.c -- return codes and level constants
 */
#include <sys/types.h>
#include <CoreFoundation/CFArray.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;
typedef int CGSWindowOrderingMode;

extern CGSConnectionID SLSMainConnectionID(void);
extern int SLSNewConnection(const void *, CGSConnectionID *);
extern int SLSReleaseConnection(CGSConnectionID);
extern int SLSGetOnScreenWindowList(CGSConnectionID, int, int, CGSWindowID *, int *);
extern int SLSGetWindowLevel(CGSConnectionID, CGSWindowID, int *);
extern int SLSSetWindowLevel(CGSConnectionID, CGSWindowID, int);
extern int SLSGetWindowBounds(CGSConnectionID, CGSWindowID, void *);
extern int SLSMoveWindow(CGSConnectionID, CGSWindowID, double, double);
extern int SLSOrderWindow(CGSConnectionID, CGSWindowID, CGSWindowOrderingMode,
                          CGSWindowID);
extern int SLSGetWindowOwner(CGSConnectionID, CGSWindowID, CGSConnectionID *);
extern int SLSGetWindowAlpha(CGSConnectionID, CGSWindowID, float *);
extern int SLSGetWindowOpacity(CGSConnectionID, CGSWindowID, float *);
extern int SLSGetWindowDepth(CGSConnectionID, CGSWindowID, int *);
extern int SLSDefaultKeyboardID(void);

CGSConnectionID CGSMainConnectionID(void) { return SLSMainConnectionID(); }
int CGSNewConnection(const void *p, CGSConnectionID *c) { return SLSNewConnection(p, c); }
int CGSReleaseConnection(CGSConnectionID c) { return SLSReleaseConnection(c); }
int CGSGetOnScreenWindowList(CGSConnectionID c, int w, int m, CGSWindowID *l, int *n)
{ return SLSGetOnScreenWindowList(c, w, m, l, n); }
int CGSGetWindowLevel(CGSConnectionID c, CGSWindowID w, int *l)
{ return SLSGetWindowLevel(c, w, l); }
int CGSSetWindowLevel(CGSConnectionID c, CGSWindowID w, int l)
{ return SLSSetWindowLevel(c, w, l); }
int CGSGetWindowBounds(CGSConnectionID c, CGSWindowID w, void *b)
{ return SLSGetWindowBounds(c, w, b); }
int CGSMoveWindow(CGSConnectionID c, CGSWindowID w, double x, double y)
{ return SLSMoveWindow(c, w, x, y); }
int CGSOrderWindow(CGSConnectionID c, CGSWindowID w, CGSWindowOrderingMode p,
                   CGSWindowID o)
{ return SLSOrderWindow(c, w, p, o); }
int CGSGetWindowOwner(CGSConnectionID c, CGSWindowID w, CGSConnectionID *o)
{ return SLSGetWindowOwner(c, w, o); }
int CGSGetWindowAlpha(CGSConnectionID c, CGSWindowID w, float *a)
{ return SLSGetWindowAlpha(c, w, a); }
int CGSGetWindowOpacity(CGSConnectionID c, CGSWindowID w, float *o)
{ return SLSGetWindowOpacity(c, w, o); }
int CGSGetWindowDepth(CGSConnectionID c, CGSWindowID w, int *d)
{ return SLSGetWindowDepth(c, w, d); }
int CGSDefaultKeyboardID(void) { return SLSDefaultKeyboardID(); }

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
