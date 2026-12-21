/*
 * MTLHeap.h - Metal sub-allocatable GPU memory heap
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>
#import <Metal/MTLResource.h>
#import <Metal/MTLTexture.h>

@protocol MTLDevice;
@protocol MTLBuffer;

@interface MTLHeapDescriptor : NSObject <NSCopying>
@property (nonatomic) NSUInteger size;
@property (nonatomic) MTLStorageMode storageMode;
@property (nonatomic) MTLCPUCacheMode cpuCacheMode;
@end

@protocol MTLHeap <NSObject>
@property (nullable, copy, nonatomic) NSString *label;
@property (readonly) id<MTLDevice> device;
@property (readonly) MTLStorageMode storageMode;
@property (readonly) NSUInteger size;
@property (readonly) NSUInteger usedSize;
- (nullable id<MTLBuffer>)newBufferWithLength:(NSUInteger)length options:(MTLResourceOptions)options;
- (nullable id<MTLTexture>)newTextureWithDescriptor:(MTLTextureDescriptor *)descriptor;
@end
