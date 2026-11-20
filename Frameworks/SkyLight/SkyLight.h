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

/* Data symbols (host SkyLight binary). */
extern CGSConnectionID _SLSDefaultConnection;
extern CGSConnectionID _CGSDefaultConnection;

#ifdef __cplusplus
}
#endif
#endif /* _SKYLIGHT_H_ */
