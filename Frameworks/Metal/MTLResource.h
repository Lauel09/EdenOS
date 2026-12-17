/*
 * MTLResource.h - Metal resource options, storage modes, and base protocol
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>

@protocol MTLDevice;

typedef NS_ENUM(NSUInteger, MTLCPUCacheMode) {
    MTLCPUCacheModeDefaultCache  = 0,
    MTLCPUCacheModeWriteCombined = 1,
};

typedef NS_ENUM(NSUInteger, MTLStorageMode) {
    MTLStorageModeShared     = 0,
    MTLStorageModeManaged    = 1,
    MTLStorageModePrivate    = 2,
    MTLStorageModeMemoryless = 3,
};

typedef NS_OPTIONS(NSUInteger, MTLResourceOptions) {
    MTLResourceCPUCacheModeDefaultCache  = MTLCPUCacheModeDefaultCache  << 0,
    MTLResourceCPUCacheModeWriteCombined = MTLCPUCacheModeWriteCombined << 0,
    MTLResourceStorageModeShared         = MTLStorageModeShared         << 4,
    MTLResourceStorageModeManaged        = MTLStorageModeManaged        << 4,
    MTLResourceStorageModePrivate        = MTLStorageModePrivate        << 4,
    MTLResourceStorageModeMemoryless     = MTLStorageModeMemoryless     << 4,
    MTLResourceHazardTrackingModeDefault = 0 << 8,
    MTLResourceHazardTrackingModeUntracked = 1 << 8,
    MTLResourceHazardTrackingModeTracked = 2 << 8,
};

@protocol MTLResource <NSObject>
@property (nullable, copy) NSString *label;
@property (readonly) id<MTLDevice> device;
@property (readonly) MTLCPUCacheMode cpuCacheMode;
@property (readonly) MTLStorageMode storageMode;
@property (readonly) NSUInteger allocatedSize;
@end
