/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CATapDescription.h -- Clean-room CoreAudio process audio tap description.
 *
 * Matches macOS CoreAudio/CATapDescription.h API surface.
 */

#ifdef __OBJC__

#ifndef EDEN_COREAUDIO_CATAPDESCRIPTION_H
#define EDEN_COREAUDIO_CATAPDESCRIPTION_H

#import <Foundation/Foundation.h>

#ifdef NS_ASSUME_NONNULL_BEGIN
NS_ASSUME_NONNULL_BEGIN
#endif

typedef NS_ENUM(NSInteger, CATapMuteBehavior) {
    CATapUnmuted = 0,
    CATapMuted = 1,
    CATapMutedWhenTapped = 2
};

__attribute__((visibility("default")))
@interface CATapDescription : NSObject

- (instancetype)init;

- (instancetype)initStereoMixdownOfProcesses:(NSArray<NSNumber *> *)processesObjectIDsToIncludeInTap;
- (instancetype)initStereoGlobalTapButExcludeProcesses:(NSArray<NSNumber *> *)processesObjectIDsToExcludeFromTap;
- (instancetype)initMonoMixdownOfProcesses:(NSArray<NSNumber *> *)processesObjectIDsToIncludeInTap;
- (instancetype)initMonoGlobalTapButExcludeProcesses:(NSArray<NSNumber *> *)processesObjectIDsToExcludeFromTap;
- (instancetype)initWithProcesses:(NSArray<NSNumber *> *)processesObjectIDsToIncludeInTap
                     andDeviceUID:(NSString *)deviceUID
                       withStream:(NSInteger)stream;
- (instancetype)initExcludingProcesses:(NSArray<NSNumber *> *)processesObjectIDsToExcludeFromTap
                          andDeviceUID:(NSString *)deviceUID
                            withStream:(NSInteger)stream;
- (instancetype)initProcessRestoreWithProcesses:(NSArray<NSNumber *> *)processesObjectIDsToIncludeInTap;

@property (atomic, copy, nullable) NSString *name;
@property (atomic, copy) NSUUID *UUID;
@property (atomic, copy, readwrite) NSArray<NSNumber *> *processes;
@property (atomic, copy, readwrite) NSArray<NSString *> *bundleIDs;
@property (atomic, readwrite, getter=isMono) BOOL mono;
@property (atomic, readwrite, getter=isExclusive) BOOL exclusive;
@property (atomic, readwrite, getter=isMixdown) BOOL mixdown;
@property (atomic, readwrite, getter=isPrivate, setter=setPrivate:) BOOL privateTap;
@property (atomic, readwrite, getter=isProcessRestoreEnabled) BOOL processRestoreEnabled;
@property (atomic, readwrite, getter=isMuted) CATapMuteBehavior muteBehavior;
@property (atomic, copy, nullable) NSString *deviceUID;
@property (atomic, copy, nullable) NSNumber *stream;

@end

#ifdef NS_ASSUME_NONNULL_END
NS_ASSUME_NONNULL_END
#endif

#endif /* EDEN_COREAUDIO_CATAPDESCRIPTION_H */

#endif /* __OBJC__ */
