/*
 * MTLDepthStencil.h - Metal depth/stencil state descriptors and protocols
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>

@protocol MTLDevice;

typedef NS_ENUM(NSUInteger, MTLCompareFunction) {
    MTLCompareFunctionNever        = 0,
    MTLCompareFunctionLess         = 1,
    MTLCompareFunctionEqual        = 2,
    MTLCompareFunctionLessEqual    = 3,
    MTLCompareFunctionGreater      = 4,
    MTLCompareFunctionNotEqual     = 5,
    MTLCompareFunctionGreaterEqual = 6,
    MTLCompareFunctionAlways       = 7,
};

@interface MTLDepthStencilDescriptor : NSObject <NSCopying>
@property (nonatomic) MTLCompareFunction depthCompareFunction;
@property (nonatomic, getter=isDepthWriteEnabled) BOOL depthWriteEnabled;
@property (nullable, copy, nonatomic) NSString *label;
@end

@protocol MTLDepthStencilState <NSObject>
@property (nullable, readonly) NSString *label;
@property (readonly) id<MTLDevice> device;
@end
