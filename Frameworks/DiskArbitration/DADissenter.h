/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * DiskArbitration.framework - DADissenter.h
 * Apple-compatible Disk Arbitration dissenter interface for EdenOS.
 */

#ifndef __DISKARBITRATION_DADISSENTER__
#define __DISKARBITRATION_DADISSENTER__

#include <mach/error.h>
#include <CoreFoundation/CoreFoundation.h>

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

#define err_local_diskarbitration err_sub(0x368)

enum {
    kDAReturnSuccess         = 0,
    kDAReturnError           = err_local | err_local_diskarbitration | 0x01, /* 0xF8DA0001 */
    kDAReturnBusy            = err_local | err_local_diskarbitration | 0x02, /* 0xF8DA0002 */
    kDAReturnBadArgument     = err_local | err_local_diskarbitration | 0x03, /* 0xF8DA0003 */
    kDAReturnExclusiveAccess = err_local | err_local_diskarbitration | 0x04, /* 0xF8DA0004 */
    kDAReturnNoResources     = err_local | err_local_diskarbitration | 0x05, /* 0xF8DA0005 */
    kDAReturnNotFound        = err_local | err_local_diskarbitration | 0x06, /* 0xF8DA0006 */
    kDAReturnNotMounted      = err_local | err_local_diskarbitration | 0x07, /* 0xF8DA0007 */
    kDAReturnNotPermitted    = err_local | err_local_diskarbitration | 0x08, /* 0xF8DA0008 */
    kDAReturnNotPrivileged   = err_local | err_local_diskarbitration | 0x09, /* 0xF8DA0009 */
    kDAReturnNotReady        = err_local | err_local_diskarbitration | 0x0A, /* 0xF8DA000A */
    kDAReturnNotWritable     = err_local | err_local_diskarbitration | 0x0B, /* 0xF8DA000B */
    kDAReturnUnsupported     = err_local | err_local_diskarbitration | 0x0C  /* 0xF8DA000C */
};

typedef mach_error_t DAReturn;

#ifndef __DISKARBITRATIOND__

typedef const struct CF_BRIDGED_TYPE(id) __DADissenter *DADissenterRef;

extern DADissenterRef DADissenterCreate(CFAllocatorRef __nullable allocator,
                                        DAReturn status,
                                        CFStringRef __nullable string);

extern DAReturn DADissenterGetStatus(DADissenterRef dissenter);

extern CFStringRef __nullable DADissenterGetStatusString(DADissenterRef dissenter);

extern CFTypeID DADissenterGetTypeID(void);

extern pid_t DADissenterGetProcessID(DADissenterRef dissenter);

#endif /* !__DISKARBITRATIOND__ */

CF_IMPLICIT_BRIDGING_DISABLED
CF_ASSUME_NONNULL_END

#ifdef __cplusplus
}
#endif

#endif /* !__DISKARBITRATION_DADISSENTER__ */
