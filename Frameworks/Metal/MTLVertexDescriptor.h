/*
 * MTLVertexDescriptor.h - Metal vertex input descriptors
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>

typedef NS_ENUM(NSUInteger, MTLVertexFormat) {
    MTLVertexFormatInvalid   = 0,
    MTLVertexFormatUChar2    = 1,
    MTLVertexFormatUChar3    = 2,
    MTLVertexFormatUChar4    = 3,
    MTLVertexFormatUChar4Normalized = 11,
    MTLVertexFormatHalf2     = 25,
    MTLVertexFormatHalf3     = 26,
    MTLVertexFormatHalf4     = 27,
    MTLVertexFormatFloat     = 28,
    MTLVertexFormatFloat2    = 29,
    MTLVertexFormatFloat3    = 30,
    MTLVertexFormatFloat4    = 31,
    MTLVertexFormatInt       = 32,
    MTLVertexFormatInt2      = 33,
    MTLVertexFormatInt3      = 34,
    MTLVertexFormatInt4      = 35,
    MTLVertexFormatUInt      = 36,
    MTLVertexFormatUInt2     = 37,
    MTLVertexFormatUInt3     = 38,
    MTLVertexFormatUInt4     = 39,
};

typedef NS_ENUM(NSUInteger, MTLVertexStepFunction) {
    MTLVertexStepFunctionConstant    = 0,
    MTLVertexStepFunctionPerVertex   = 1,
    MTLVertexStepFunctionPerInstance = 2,
};

@interface MTLVertexAttributeDescriptor : NSObject <NSCopying>
@property (nonatomic) MTLVertexFormat format;
@property (nonatomic) NSUInteger offset;
@property (nonatomic) NSUInteger bufferIndex;
@end

@interface MTLVertexAttributeDescriptorArray : NSObject
- (MTLVertexAttributeDescriptor *)objectAtIndexedSubscript:(NSUInteger)index;
- (void)setObject:(nullable MTLVertexAttributeDescriptor *)attributeDesc atIndexedSubscript:(NSUInteger)index;
@end

@interface MTLVertexBufferLayoutDescriptor : NSObject <NSCopying>
@property (nonatomic) NSUInteger stride;
@property (nonatomic) MTLVertexStepFunction stepFunction;
@property (nonatomic) NSUInteger stepRate;
@end

@interface MTLVertexBufferLayoutDescriptorArray : NSObject
- (MTLVertexBufferLayoutDescriptor *)objectAtIndexedSubscript:(NSUInteger)index;
- (void)setObject:(nullable MTLVertexBufferLayoutDescriptor *)bufferDesc atIndexedSubscript:(NSUInteger)index;
@end

@interface MTLVertexDescriptor : NSObject <NSCopying>
+ (MTLVertexDescriptor *)vertexDescriptor;
@property (readonly) MTLVertexBufferLayoutDescriptorArray *layouts;
@property (readonly) MTLVertexAttributeDescriptorArray *attributes;
- (void)reset;
@end
