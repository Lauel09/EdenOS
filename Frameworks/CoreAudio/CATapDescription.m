/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CATapDescription.m -- Clean-room CoreAudio CATapDescription implementation.
 */

#import "CATapDescription.h"

@implementation CATapDescription

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _name = nil;
        _UUID = [[NSUUID UUID] copy];
        _processes = [@[] copy];
        _bundleIDs = [@[] copy];
        _mono = NO;
        _exclusive = NO;
        _mixdown = NO;
        _privateTap = YES;
        _processRestoreEnabled = NO;
        _muteBehavior = CATapUnmuted;
        _deviceUID = nil;
        _stream = nil;
    }
    return self;
}

- (instancetype)initStereoMixdownOfProcesses:(NSArray<NSNumber *> *)processesObjectIDsToIncludeInTap {
    self = [self init];
    if (self != nil) {
        self.processes = processesObjectIDsToIncludeInTap ?: @[];
        self.mono = NO;
        self.exclusive = NO;
        self.mixdown = YES;
    }
    return self;
}

- (instancetype)initStereoGlobalTapButExcludeProcesses:(NSArray<NSNumber *> *)processesObjectIDsToExcludeFromTap {
    self = [self init];
    if (self != nil) {
        self.processes = processesObjectIDsToExcludeFromTap ?: @[];
        self.mono = NO;
        self.exclusive = YES;
        self.mixdown = YES;
    }
    return self;
}

- (instancetype)initMonoMixdownOfProcesses:(NSArray<NSNumber *> *)processesObjectIDsToIncludeInTap {
    self = [self init];
    if (self != nil) {
        self.processes = processesObjectIDsToIncludeInTap ?: @[];
        self.mono = YES;
        self.exclusive = NO;
        self.mixdown = YES;
    }
    return self;
}

- (instancetype)initMonoGlobalTapButExcludeProcesses:(NSArray<NSNumber *> *)processesObjectIDsToExcludeFromTap {
    self = [self init];
    if (self != nil) {
        self.processes = processesObjectIDsToExcludeFromTap ?: @[];
        self.mono = YES;
        self.exclusive = YES;
        self.mixdown = YES;
    }
    return self;
}

- (instancetype)initWithProcesses:(NSArray<NSNumber *> *)processesObjectIDsToIncludeInTap
                     andDeviceUID:(NSString *)deviceUID
                       withStream:(NSInteger)stream {
    self = [self init];
    if (self != nil) {
        self.processes = processesObjectIDsToIncludeInTap ?: @[];
        self.mono = NO;
        self.exclusive = NO;
        self.mixdown = NO;
        self.deviceUID = deviceUID;
        self.stream = @(stream);
    }
    return self;
}

- (instancetype)initExcludingProcesses:(NSArray<NSNumber *> *)processesObjectIDsToExcludeFromTap
                          andDeviceUID:(NSString *)deviceUID
                            withStream:(NSInteger)stream {
    self = [self init];
    if (self != nil) {
        self.processes = processesObjectIDsToExcludeFromTap ?: @[];
        self.mono = NO;
        self.exclusive = YES;
        self.mixdown = NO;
        self.deviceUID = deviceUID;
        self.stream = @(stream);
    }
    return self;
}

- (instancetype)initProcessRestoreWithProcesses:(NSArray<NSNumber *> *)processesObjectIDsToIncludeInTap {
    self = [self init];
    if (self != nil) {
        self.processes = processesObjectIDsToIncludeInTap ?: @[];
        self.processRestoreEnabled = YES;
    }
    return self;
}

#if !__has_feature(objc_arc)
- (void)dealloc {
    [_name release];
    [_UUID release];
    [_processes release];
    [_bundleIDs release];
    [_deviceUID release];
    [_stream release];
    [super dealloc];
}
#endif

@end
