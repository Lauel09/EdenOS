/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * DiskArbitration.framework - DiskArbitration.h
 * Apple-compatible Disk Arbitration umbrella interface for EdenOS.
 */

#ifndef __DISKARBITRATION_DISKARBITRATION__
#define __DISKARBITRATION_DISKARBITRATION__

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DADisk.h>
#include <DiskArbitration/DADissenter.h>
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

CF_ASSUME_NONNULL_BEGIN
CF_IMPLICIT_BRIDGING_ENABLED

enum {
    kDADiskMountOptionDefault  = 0x00000000,
    kDADiskMountOptionWhole    = 0x00000001,
    kDADiskMountOptionNoFollow = 0x00000002
};
typedef UInt32 DADiskMountOptions;

enum {
    kDADiskRenameOptionDefault = 0x00000000
};
typedef UInt32 DADiskRenameOptions;

enum {
    kDADiskUnmountOptionDefault = 0x00000000,
    kDADiskUnmountOptionForce   = 0x00080000,
    kDADiskUnmountOptionWhole   = 0x00000001
};
typedef UInt32 DADiskUnmountOptions;

enum {
    kDADiskEjectOptionDefault = 0x00000000
};
typedef UInt32 DADiskEjectOptions;

enum {
    kDADiskClaimOptionDefault = 0x00000000
};
typedef UInt32 DADiskClaimOptions;

enum {
    kDADiskOptionDefault = 0x00000000
};
typedef UInt32 DADiskOptions;

extern const CFStringRef kDAApprovalRunLoopMode;

extern CFDictionaryRef kDADiskDescriptionMatchMediaUnformatted;
extern CFDictionaryRef kDADiskDescriptionMatchMediaWhole;
extern CFDictionaryRef kDADiskDescriptionMatchVolumeMountable;
extern CFDictionaryRef kDADiskDescriptionMatchVolumeUnrecognized;

extern CFArrayRef kDADiskDescriptionWatchVolumeName;
extern CFArrayRef kDADiskDescriptionWatchVolumePath;

#ifndef __DISKARBITRATIOND__

typedef void (*DADiskAppearedCallback)(DADiskRef disk, void * __nullable context);

extern void DARegisterDiskAppearedCallback(DASessionRef session,
                                           CFDictionaryRef __nullable match,
                                           DADiskAppearedCallback callback,
                                           void * __nullable context);

typedef void (*DADiskDescriptionChangedCallback)(DADiskRef disk,
                                                 CFArrayRef keys,
                                                 void * __nullable context);

extern void DARegisterDiskDescriptionChangedCallback(DASessionRef session,
                                                     CFDictionaryRef __nullable match,
                                                     CFArrayRef __nullable watch,
                                                     DADiskDescriptionChangedCallback callback,
                                                     void * __nullable context);

typedef void (*DADiskDisappearedCallback)(DADiskRef disk, void * __nullable context);

extern void DARegisterDiskDisappearedCallback(DASessionRef session,
                                              CFDictionaryRef __nullable match,
                                              DADiskDisappearedCallback callback,
                                              void * __nullable context);

typedef void (*DADiskMountCallback)(DADiskRef disk,
                                    DADissenterRef __nullable dissenter,
                                    void * __nullable context);

extern void DADiskMount(DADiskRef disk,
                        CFURLRef __nullable path,
                        DADiskMountOptions options,
                        DADiskMountCallback __nullable callback,
                        void * __nullable context);

extern void DADiskMountWithArguments(DADiskRef disk,
                                     CFURLRef __nullable path,
                                     DADiskMountOptions options,
                                     DADiskMountCallback __nullable callback,
                                     void * __nullable context,
                                     CFStringRef __nullable arguments[_Nullable]);

typedef DADissenterRef __nullable (*DADiskMountApprovalCallback)(DADiskRef disk,
                                                                 void * __nullable context);

extern void DARegisterDiskMountApprovalCallback(DASessionRef session,
                                                CFDictionaryRef __nullable match,
                                                DADiskMountApprovalCallback callback,
                                                void * __nullable context);

typedef void (*DADiskRenameCallback)(DADiskRef disk,
                                     DADissenterRef __nullable dissenter,
                                     void * __nullable context);

extern void DADiskRename(DADiskRef disk,
                         CFStringRef name,
                         DADiskRenameOptions options,
                         DADiskRenameCallback __nullable callback,
                         void * __nullable context);

typedef void (*DADiskUnmountCallback)(DADiskRef disk,
                                      DADissenterRef __nullable dissenter,
                                      void * __nullable context);

extern void DADiskUnmount(DADiskRef disk,
                          DADiskUnmountOptions options,
                          DADiskUnmountCallback __nullable callback,
                          void * __nullable context);

typedef DADissenterRef __nullable (*DADiskUnmountApprovalCallback)(DADiskRef disk,
                                                                   void * __nullable context);

extern void DARegisterDiskUnmountApprovalCallback(DASessionRef session,
                                                  CFDictionaryRef __nullable match,
                                                  DADiskUnmountApprovalCallback callback,
                                                  void * __nullable context);

typedef void (*DADiskEjectCallback)(DADiskRef disk,
                                    DADissenterRef __nullable dissenter,
                                    void * __nullable context);

extern void DADiskEject(DADiskRef disk,
                        DADiskEjectOptions options,
                        DADiskEjectCallback __nullable callback,
                        void * __nullable context);

typedef DADissenterRef __nullable (*DADiskEjectApprovalCallback)(DADiskRef disk,
                                                                 void * __nullable context);

extern void DARegisterDiskEjectApprovalCallback(DASessionRef session,
                                                CFDictionaryRef __nullable match,
                                                DADiskEjectApprovalCallback callback,
                                                void * __nullable context);

typedef void (*DADiskClaimCallback)(DADiskRef disk,
                                    DADissenterRef __nullable dissenter,
                                    void * __nullable context);

typedef DADissenterRef __nullable (*DADiskClaimReleaseCallback)(DADiskRef disk,
                                                                void * __nullable context);

extern void DADiskClaim(DADiskRef disk,
                        DADiskClaimOptions options,
                        DADiskClaimReleaseCallback __nullable release,
                        void * __nullable releaseContext,
                        DADiskClaimCallback __nullable callback,
                        void * __nullable callbackContext);

extern Boolean DADiskIsClaimed(DADiskRef disk);

extern void DADiskUnclaim(DADiskRef disk);

typedef void (*DADiskPeekCallback)(DADiskRef disk, void * __nullable context);

extern void DARegisterDiskPeekCallback(DASessionRef session,
                                       CFDictionaryRef __nullable match,
                                       CFIndex order,
                                       DADiskPeekCallback callback,
                                       void * __nullable context);

extern DADiskOptions DADiskGetOptions(DADiskRef disk);

extern DAReturn DADiskSetOptions(DADiskRef disk, DADiskOptions options, Boolean value);

extern void DAUnregisterCallback(DASessionRef session,
                                 void *callback,
                                 void * __nullable context);

extern void DAUnregisterApprovalCallback(DASessionRef session,
                                         void *callback,
                                         void * __nullable context);

#endif /* !__DISKARBITRATIOND__ */

CF_IMPLICIT_BRIDGING_DISABLED
CF_ASSUME_NONNULL_END

#ifdef __cplusplus
}
#endif

#endif /* !__DISKARBITRATION_DISKARBITRATION__ */
