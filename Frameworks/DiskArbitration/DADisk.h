/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * DiskArbitration.framework - DADisk.h
 * Apple-compatible Disk Arbitration disk interface for EdenOS.
 */

#ifndef __DISKARBITRATION_DADISK__
#define __DISKARBITRATION_DADISK__

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <DiskArbitration/DASession.h>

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

extern const CFStringRef kDADiskDescriptionVolumeKindKey;
extern const CFStringRef kDADiskDescriptionVolumeMountableKey;
extern const CFStringRef kDADiskDescriptionVolumeNameKey;
extern const CFStringRef kDADiskDescriptionVolumeNetworkKey;
extern const CFStringRef kDADiskDescriptionVolumePathKey;
extern const CFStringRef kDADiskDescriptionVolumeTypeKey;
extern const CFStringRef kDADiskDescriptionVolumeUUIDKey;
extern const CFStringRef kDADiskDescriptionVolumeLifsURLKey;

extern const CFStringRef kDADiskDescriptionMediaBlockSizeKey;
extern const CFStringRef kDADiskDescriptionMediaBSDMajorKey;
extern const CFStringRef kDADiskDescriptionMediaBSDMinorKey;
extern const CFStringRef kDADiskDescriptionMediaBSDNameKey;
extern const CFStringRef kDADiskDescriptionMediaBSDUnitKey;
extern const CFStringRef kDADiskDescriptionMediaContentKey;
extern const CFStringRef kDADiskDescriptionMediaEjectableKey;
extern const CFStringRef kDADiskDescriptionMediaIconKey;
extern const CFStringRef kDADiskDescriptionMediaKindKey;
extern const CFStringRef kDADiskDescriptionMediaLeafKey;
extern const CFStringRef kDADiskDescriptionMediaMatchKey;
extern const CFStringRef kDADiskDescriptionMediaNameKey;
extern const CFStringRef kDADiskDescriptionMediaPathKey;
extern const CFStringRef kDADiskDescriptionMediaRemovableKey;
extern const CFStringRef kDADiskDescriptionMediaSizeKey;
extern const CFStringRef kDADiskDescriptionMediaTypeKey;
extern const CFStringRef kDADiskDescriptionMediaUUIDKey;
extern const CFStringRef kDADiskDescriptionMediaWholeKey;
extern const CFStringRef kDADiskDescriptionMediaWritableKey;
extern const CFStringRef kDADiskDescriptionMediaEncryptedKey;
extern const CFStringRef kDADiskDescriptionMediaEncryptionDetailKey;

extern const CFStringRef kDADiskDescriptionDeviceGUIDKey;
extern const CFStringRef kDADiskDescriptionDeviceInternalKey;
extern const CFStringRef kDADiskDescriptionDeviceModelKey;
extern const CFStringRef kDADiskDescriptionDevicePathKey;
extern const CFStringRef kDADiskDescriptionDeviceProtocolKey;
extern const CFStringRef kDADiskDescriptionDeviceRevisionKey;
extern const CFStringRef kDADiskDescriptionDeviceUnitKey;
extern const CFStringRef kDADiskDescriptionDeviceVendorKey;
extern const CFStringRef kDADiskDescriptionDeviceTDMLockedKey;

extern const CFStringRef kDADiskDescriptionBusNameKey;
extern const CFStringRef kDADiskDescriptionBusPathKey;

extern const CFStringRef kDADiskDescriptionFSKitPrefix;
extern const CFStringRef kDADiskDescriptionAppearanceTimeKey;
extern const CFStringRef kDADiskDescriptionRepairRunningKey;

#ifndef __DISKARBITRATIOND__

typedef struct CF_BRIDGED_TYPE(id) __DADisk *DADiskRef;

extern CFTypeID DADiskGetTypeID(void);

extern DADiskRef __nullable DADiskCreateFromBSDName(CFAllocatorRef __nullable allocator,
                                                    DASessionRef session,
                                                    const char *name);

extern DADiskRef __nullable DADiskCreateFromIOMedia(CFAllocatorRef __nullable allocator,
                                                    DASessionRef session,
                                                    io_service_t media);

extern DADiskRef __nullable DADiskCreateFromVolumePath(CFAllocatorRef __nullable allocator,
                                                       DASessionRef session,
                                                       CFURLRef path);

extern const char * __nullable DADiskGetBSDName(DADiskRef disk);

extern io_service_t DADiskCopyIOMedia(DADiskRef disk);

extern CFDictionaryRef __nullable DADiskCopyDescription(DADiskRef disk);

extern DADiskRef __nullable DADiskCopyWholeDisk(DADiskRef disk);

#endif /* !__DISKARBITRATIOND__ */

CF_IMPLICIT_BRIDGING_DISABLED
CF_ASSUME_NONNULL_END

#ifdef __cplusplus
}
#endif

#endif /* !__DISKARBITRATION_DADISK__ */
