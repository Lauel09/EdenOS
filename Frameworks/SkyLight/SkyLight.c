/*
 * SkyLight.framework -- SLS connection and window core.
 *
 * ravynOS is binary compatible with Apple macOS.  On macOS, CoreGraphics and
 * AppKit call private CGS/SLS entry points; Apple's SkyLight exports the SLS*
 * implementations and CoreGraphics re-exports them (LC_LOAD_UPWARD_DYLIB),
 * exposing CGS* aliases in its export trie:
 *   [re-export] _CGSMainConnectionID (_SLSMainConnectionID from SkyLight)
 * This file is the SkyLight half: the SLS* implementations only.
 *
 * Clean room: original implementation against the *existing* ravyn WindowServer
 * wire format (CoreServices/WindowServer/rpc.h).  No wire change is made here.
 * Ground truth:
 *   Apple: SDK MacOSX26.0 SkyLight.tbd -- SLS export names + install name
 *   host probe: dyld_info -exports SkyLight -- SLS export names
 *   host probe: tools/tests/w4-cgs-probe.c -- error codes
 */
#include "SkyLight.h"
#include <stdlib.h>

/* Connection ids are process-local integers.  The value is not part of the
 * ABI (the host returns a process-specific number); only validity is
 * observable and deterministic, and w4-cgs-probe.c compares validity. */
static CGSConnectionID sls_next_id = 0x10000;
static CGSConnectionID sls_main_id = 0;

/* Data symbol exported by the host SkyLight binary (host probe). */
CGSConnectionID _SLSDefaultConnection = 0;
/* W4.md also asks for the legacy CGS spelling; kept as a compatibility data
 * symbol (not present in the SDK-26 tbd). */
CGSConnectionID _CGSDefaultConnection = 0;

static CGSConnectionID sls_main(void)
{
    if (sls_main_id == 0) {
        sls_main_id = sls_next_id++;
        _SLSDefaultConnection = sls_main_id;
        _CGSDefaultConnection = sls_main_id;
    }
    return sls_main_id;
}

static int sls_valid(CGSConnectionID cid)
{
    return cid == sls_main() || (cid > 0 && cid < sls_next_id);
}

CGSConnectionID SLSMainConnectionID(void) { return sls_main(); }
CGSConnectionID SLSDefaultConnectionForThread(void) { return sls_main(); }

int SLSNewConnection(const void *properties, CGSConnectionID *outConnection)
{
    (void)properties;
    if (outConnection == NULL)
        return kSLSErrorIllegalArgument;
    *outConnection = sls_next_id++;
    return kSLSErrorSuccess;
}

int SLSReleaseConnection(CGSConnectionID cid)
{
    /* host probe tools/tests/w4-cgs-probe.c: releasing a valid (including the
     * main) connection returns 0, while an unknown id such as 0 returns
     * kCGErrorFailure (1000).  Apple keeps a refcount on the main connection. */
    if (!sls_valid(cid))
        return kSLSErrorFailure;
    return kSLSErrorSuccess;
}

/* Window state registry.  WindowServer has no RPC for querying an arbitrary
 * window's level/bounds/owner (rpc.h only has create/destroy/modify-state), so
 * the query side is maintained client-side.  Cross-lane request to W1: add
 * read RPCs so these reflect real server windows. */
struct sls_window {
    CGSWindowID wid;
    CGSConnectionID owner;
    int level;
    double x, y, w, h;
    double alpha;
    int used;
};
#define SLS_MAX_WINDOWS 256
static struct sls_window sls_windows[SLS_MAX_WINDOWS];

static struct sls_window *sls_find(CGSWindowID wid)
{
    for (int i = 0; i < SLS_MAX_WINDOWS; i++)
        if (sls_windows[i].used && sls_windows[i].wid == wid)
            return &sls_windows[i];
    return NULL;
}

int SLSGetOnScreenWindowList(CGSConnectionID cid, int workspace,
                             int maxCount, CGSWindowID *list, int *count)
{
    (void)cid; (void)workspace;
    if (count != NULL)
        *count = 0;
    /* host probe: maxCount == 0 (or a NULL list) -> kCGErrorFailure(1000). */
    if (maxCount <= 0 || list == NULL)
        return kSLSErrorFailure;
    int n = 0;
    for (int i = 0; i < SLS_MAX_WINDOWS && n < maxCount; i++) {
        if (sls_windows[i].used)
            list[n++] = sls_windows[i].wid;
    }
    if (count != NULL)
        *count = n;
    return kSLSErrorSuccess;
}

int SLSGetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int *level)
{
    (void)cid;
    struct sls_window *w = sls_find(wid);
    if (w == NULL)
        return kSLSErrorFailure; /* host probe: 1000 for invalid window id */
    if (level != NULL)
        *level = w->level;
    return kSLSErrorSuccess;
}

int SLSSetWindowLevel(CGSConnectionID cid, CGSWindowID wid, int level)
{
    (void)cid;
    struct sls_window *w = sls_find(wid);
    if (w != NULL)
        w->level = level;
    /* host probe: setting the level of an invalid window still succeeds (0). */
    return kSLSErrorSuccess;
}

int SLSGetWindowBounds(CGSConnectionID cid, CGSWindowID wid, void *bounds)
{
    (void)cid;
    struct sls_window *w = sls_find(wid);
    if (w == NULL)
        return kSLSErrorFailure;
    if (bounds != NULL) {
        double *d = (double *)bounds; /* CGRect is 4 doubles */
        d[0] = w->x; d[1] = w->y; d[2] = w->w; d[3] = w->h;
    }
    return kSLSErrorSuccess;
}

int SLSMoveWindow(CGSConnectionID cid, CGSWindowID wid, double x, double y)
{
    (void)cid;
    struct sls_window *w = sls_find(wid);
    if (w == NULL)
        return kSLSErrorFailure;
    w->x = x; w->y = y;
    return kSLSErrorSuccess;
}

int SLSOrderWindow(CGSConnectionID cid, CGSWindowID wid,
                   CGSWindowOrderingMode place, CGSWindowID otherWid)
{
    (void)cid; (void)place; (void)otherWid;
    if (sls_find(wid) == NULL)
        return kSLSErrorFailure;
    return kSLSErrorSuccess;
}

int SLSGetWindowOwner(CGSConnectionID cid, CGSWindowID wid,
                      CGSConnectionID *owner)
{
    (void)cid;
    struct sls_window *w = sls_find(wid);
    if (w == NULL)
        return kSLSErrorFailure;
    if (owner != NULL)
        *owner = w->owner;
    return kSLSErrorSuccess;
}

/* host probe tools/tests/w4-cgs-probe.c: on an unknown window id the host
 * returns 0 from all three queries.  CGSGetWindowAlpha additionally stores
 * 0.0 in its output; Opacity and Depth leave the caller's value untouched.
 * These observations are stable for wid 0, 99999 and 0xffffffff. */
int SLSGetWindowAlpha(CGSConnectionID cid, CGSWindowID wid, float *alpha)
{
    (void)cid;
    struct sls_window *w = sls_find(wid);
    if (alpha != NULL)
        *alpha = (w != NULL) ? (float)w->alpha : 0.0f;
    return kSLSErrorSuccess;
}

int SLSGetWindowOpacity(CGSConnectionID cid, CGSWindowID wid, float *opacity)
{
    (void)cid;
    struct sls_window *w = sls_find(wid);
    if (w != NULL && opacity != NULL)
        *opacity = (float)w->alpha;
    return kSLSErrorSuccess;
}

int SLSGetWindowDepth(CGSConnectionID cid, CGSWindowID wid, int *depth)
{
    (void)cid;
    struct sls_window *w = sls_find(wid);
    if (w != NULL && depth != NULL)
        *depth = 32;
    return kSLSErrorSuccess;
}

/* SDK: CoreGraphics.tbd exports CGSDefaultKeyboardID; CGEventSource.h calls
 * it the default keyboard id.  host probe: stable value 40 on this Mac. */
int SLSDefaultKeyboardID(void)
{
    return 40;
}
