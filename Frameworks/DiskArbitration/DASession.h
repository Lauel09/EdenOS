/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * DiskArbitration.framework - DASession.h
 * Apple-compatible Disk Arbitration session interface for EdenOS.
 */

#ifndef __DISKARBITRATION_DASESSION__
#define __DISKARBITRATION_DASESSION__

#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef __nullable
#define __nullable
#endif

#ifndef CF_ASSUME_NONNULL_BEGIN
#define CF_ASSUME_NONNULL_BEGIN
#define CF_ASSUME_NONNULL_END
#endif

#ifndef CF_IMPLICIT_BRIDGING_ENABLED
#define CF_IMPLICIT_BRIDGING_ENABLED
#define CF_IMPLICIT_BRIDGING_DISABLED
#endif

#ifndef CF_BRIDGED_TYPE
#define CF_BRIDGED_TYPE(T)
#endif

CF_ASSUME_NONNULL_BEGIN
CF_IMPLICIT_BRIDGING_ENABLED

#ifndef __DISKARBITRATIOND__

typedef struct CF_BRIDGED_TYPE(id) __DASession *DASessionRef;

extern CFTypeID DASessionGetTypeID(void);

extern DASessionRef __nullable DASessionCreate(CFAllocatorRef __nullable allocator);

extern void DASessionScheduleWithRunLoop(DASessionRef session,
                                         CFRunLoopRef runLoop,
                                         CFStringRef runLoopMode);

extern void DASessionUnscheduleFromRunLoop(DASessionRef session,
                                           CFRunLoopRef runLoop,
                                           CFStringRef runLoopMode);

extern void DASessionSetDispatchQueue(DASessionRef session,
                                      dispatch_queue_t __nullable queue);

typedef struct CF_BRIDGED_TYPE(id) __DASession *DAApprovalSessionRef;

extern CFTypeID DAApprovalSessionGetTypeID(void);

extern DAApprovalSessionRef __nullable DAApprovalSessionCreate(CFAllocatorRef __nullable allocator);

extern void DAApprovalSessionScheduleWithRunLoop(DAApprovalSessionRef session,
                                                 CFRunLoopRef runLoop,
                                                 CFStringRef runLoopMode);

extern void DAApprovalSessionUnscheduleFromRunLoop(DAApprovalSessionRef session,
                                                   CFRunLoopRef runLoop,
                                                   CFStringRef runLoopMode);

#endif /* !__DISKARBITRATIOND__ */

CF_IMPLICIT_BRIDGING_DISABLED
CF_ASSUME_NONNULL_END

#ifdef __cplusplus
}
#endif

#endif /* !__DISKARBITRATION_DASESSION__ */
