/*
 * MTKView.h - MetalKit view class and delegate protocol
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Metal/Metal.h>

@class MTKView;

@protocol MTKViewDelegate <NSObject>
- (void)mtkView:(MTKView *)view drawableSizeWillChange:(CGSize)size;
- (void)drawInMTKView:(MTKView *)view;
@end

@interface MTKView : NSObject
@property (nullable, nonatomic, weak) id<MTKViewDelegate> delegate;
@property (nullable, nonatomic, strong) id<MTLDevice> device;
@property (nonatomic) CGRect frame;
@property (nonatomic) CGSize drawableSize;
@property (nonatomic) MTLPixelFormat colorPixelFormat;
@property (nonatomic) MTLPixelFormat depthStencilPixelFormat;
@property (nonatomic) MTLClearColor clearColor;
@property (nonatomic) double clearDepth;
@property (nonatomic) NSInteger preferredFramesPerSecond;
@property (nonatomic, getter=isPaused) BOOL paused;
@property (nonatomic) BOOL enableSetNeedsDisplay;
@property (nonatomic) BOOL framebufferOnly;
@property (nullable, nonatomic, readonly) MTLRenderPassDescriptor *currentRenderPassDescriptor;
@property (nullable, nonatomic, readonly) id<MTLDrawable> currentDrawable;

- (instancetype)initWithFrame:(CGRect)frameRect device:(nullable id<MTLDevice>)device;
- (void)draw;
- (void)releaseDrawables;
@end
