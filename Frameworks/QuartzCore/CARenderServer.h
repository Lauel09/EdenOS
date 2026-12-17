/* SPDX-License-Identifier: MPL-2.0
 * CARenderServer.h -- Minimal CARenderServer client interface (CANON Phase 4D).
 * Clean-room declarations from macOS QuartzCore.tbd exports.
 */
#ifndef _CARENDERSERVER_H_
#define _CARENDERSERVER_H_

#include <stdint.h>
#include <stdbool.h>
#include <mach/mach.h>
#include <CoreFoundation/CFString.h>
#include <CoreGraphics/CGGeometry.h>
#include <IOSurface/IOSurfaceRef.h>
#include <QuartzCore/CABase.h>

#ifdef __cplusplus
extern "C" {
#endif

CA_EXPORT bool CARenderServerIsRunning(void);
CA_EXPORT mach_port_t CARenderServerGetServerPort(void);
CA_EXPORT mach_port_t CARenderServerGetPort(void);
CA_EXPORT CGRect CARenderServerGetDisplayLogicalBounds(mach_port_t port,
                                                       uint32_t displayId);
CA_EXPORT bool CARenderServerRenderLayer(mach_port_t port, uint32_t clientId,
                                         uint64_t layerId, IOSurfaceRef surface,
                                         int32_t ox, int32_t oy);
CA_EXPORT bool CARenderServerRenderDisplay(mach_port_t port,
                                           CFStringRef displayName,
                                           IOSurfaceRef surface,
                                           int32_t ox, int32_t oy);
CA_EXPORT uint32_t CARenderServerGetFrameCounter(mach_port_t port);

/* Eden Phase 4D SkyLight display presentation & diagnostics */
CA_EXPORT bool CARenderServerPresentIOSurface(mach_port_t port,
                                              uint32_t displayId,
                                              IOSurfaceRef surface,
                                              uint32_t *outPresentSeq,
                                              uint32_t *outFrameCRC);

/* Dynamic resolution & 2x HiDPI backing-scale negotiation (HB-L5) */
CA_EXPORT float CARenderServerGetDisplayBackingScaleFactor(mach_port_t port,
                                                           uint32_t displayId);
CA_EXPORT bool CARenderServerSetDisplayBackingScaleFactor(mach_port_t port,
                                                          uint32_t displayId,
                                                          float scaleFactor);
CA_EXPORT bool CARenderServerGetDisplayPixelSize(mach_port_t port,
                                                 uint32_t displayId,
                                                 uint32_t *outWidth,
                                                 uint32_t *outHeight);

/* Internal hook invoked by CATransaction commit/flush */
void _CACommitAllClients(void);

#ifdef __cplusplus
}
#endif

#endif /* _CARENDERSERVER_H_ */
