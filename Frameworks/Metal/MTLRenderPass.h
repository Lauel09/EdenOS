/*
 * MTLRenderPass.h - Metal render pass descriptor types
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>
#import <Metal/MTLTexture.h>
#import <Metal/MTLTypes.h>

typedef NS_ENUM(NSUInteger, MTLLoadAction) {
    MTLLoadActionDontCare = 0,
    MTLLoadActionLoad     = 1,
    MTLLoadActionClear    = 2,
};

typedef NS_ENUM(NSUInteger, MTLStoreAction) {
    MTLStoreActionDontCare = 0,
    MTLStoreActionStore    = 1,
};

@protocol MTLBuffer;

@interface MTLRenderPassAttachmentDescriptor : NSObject
@property (nullable, retain, nonatomic) id<MTLTexture> texture;
@property (nonatomic) NSUInteger level;
@property (nonatomic) NSUInteger slice;
@property (nonatomic) NSUInteger depthPlane;
@property (nullable, retain, nonatomic) id<MTLTexture> resolveTexture;
@property (nonatomic) NSUInteger resolveLevel;
@property (nonatomic) NSUInteger resolveSlice;
@property (nonatomic) NSUInteger resolveDepthPlane;
@property (nonatomic) MTLLoadAction loadAction;
@property (nonatomic) MTLStoreAction storeAction;
@property (nonatomic) NSUInteger storeActionOptions;
@end

@interface MTLRenderPassColorAttachmentDescriptor : MTLRenderPassAttachmentDescriptor
@property (nonatomic) MTLClearColor clearColor;
@end

@interface MTLRenderPassDepthAttachmentDescriptor : MTLRenderPassAttachmentDescriptor
@property (nonatomic) double clearDepth;
@end

@interface MTLRenderPassStencilAttachmentDescriptor : MTLRenderPassAttachmentDescriptor
@property (nonatomic) uint32_t clearStencil;
@end

@interface MTLRenderPassColorAttachmentDescriptorArray : NSObject
- (MTLRenderPassColorAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)attachmentIndex;
- (void)setObject:(MTLRenderPassColorAttachmentDescriptor *)attachment atIndexedSubscript:(NSUInteger)attachmentIndex;
@end

@interface MTLRenderPassDescriptor : NSObject
@property (readonly) MTLRenderPassColorAttachmentDescriptorArray *colorAttachments;
@property (nonatomic, copy, null_resettable) MTLRenderPassDepthAttachmentDescriptor *depthAttachment;
@property (nonatomic, copy, null_resettable) MTLRenderPassStencilAttachmentDescriptor *stencilAttachment;
@property (nullable, retain, nonatomic) id<MTLBuffer> visibilityResultBuffer;
@property (nonatomic) NSUInteger renderTargetWidth;
@property (nonatomic) NSUInteger renderTargetHeight;
@property (nonatomic) NSUInteger defaultRasterSampleCount;
+ (MTLRenderPassDescriptor *)renderPassDescriptor;
@end
