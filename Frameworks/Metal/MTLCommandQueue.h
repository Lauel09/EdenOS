/*
 * MTLCommandQueue.h - Metal command queue protocol
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Metal/MTLCommandBuffer.h>

@protocol MTLCommandQueue <NSObject>
@property (nullable, copy) NSString *label;
@property (readonly) id<MTLDevice> device;
- (nullable id<MTLCommandBuffer>)commandBuffer;
- (nullable id<MTLCommandBuffer>)commandBufferWithUnretainedReferences;
- (void)insertDebugCaptureBoundary;
@end
