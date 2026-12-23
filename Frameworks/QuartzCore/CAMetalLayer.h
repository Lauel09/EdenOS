/*
 * CAMetalLayer.h - CoreAnimation Metal drawable & layer presentation
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/CALayer.h>

@protocol MTLDevice;
@protocol MTLTexture;
@protocol MTLDrawable;
@class CAMetalLayer;

@protocol CAMetalDrawable <NSObject>
@property (readonly) id<MTLTexture> texture;
@property (readonly) CAMetalLayer *layer;
- (void)present;
@end

@interface CAMetalLayer : CALayer
@property (nullable, retain) id<MTLDevice> device;
@property (nullable, readonly) id<MTLDevice> preferredDevice;
@property NSUInteger pixelFormat;
@property BOOL framebufferOnly;
@property CGSize drawableSize;
@property BOOL presentsWithTransaction;
@property NSUInteger maximumDrawableCount;
@property BOOL displaySyncEnabled;
@property BOOL allowsNextDrawableTimeout;
@property (nullable) CGColorSpaceRef colorspace;
@property BOOL wantsExtendedDynamicRangeContent;

- (nullable id<CAMetalDrawable>)nextDrawable;
@end
