/*
 * MTLCompat.h - Metal Capture, Counters, Events, Function Constants,
 *               Arguments, Blit/Compute Pass & Pipeline, and Indirect Command
 *               Buffer descriptors and APIs.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>
#import <Metal/MTLResource.h>
#import <Metal/MTLTexture.h>
#import <Metal/MTLTypes.h>
#include <dispatch/dispatch.h>

@protocol MTLDevice;
@protocol MTLBuffer;
@protocol MTLCommandQueue;
@protocol MTLFunction;
@protocol MTLArgumentEncoder;
@protocol MTLComputePipelineState;

/* ------------------------------------------------------------------------- */
/* Data Types & Binding Access                                               */
/* ------------------------------------------------------------------------- */

typedef NS_ENUM(NSUInteger, MTLDataType) {
    MTLDataTypeNone = 0,
    MTLDataTypeStruct = 1,
    MTLDataTypeArray  = 2,
    MTLDataTypeFloat  = 3,
    MTLDataTypeFloat2 = 4,
    MTLDataTypeFloat3 = 5,
    MTLDataTypeFloat4 = 6,
    MTLDataTypeFloat2x2 = 7,
    MTLDataTypeFloat2x3 = 8,
    MTLDataTypeFloat2x4 = 9,
    MTLDataTypeFloat3x2 = 10,
    MTLDataTypeFloat3x3 = 11,
    MTLDataTypeFloat3x4 = 12,
    MTLDataTypeFloat4x2 = 13,
    MTLDataTypeFloat4x3 = 14,
    MTLDataTypeFloat4x4 = 15,
    MTLDataTypeHalf  = 16,
    MTLDataTypeHalf2 = 17,
    MTLDataTypeHalf3 = 18,
    MTLDataTypeHalf4 = 19,
    MTLDataTypeHalf2x2 = 20,
    MTLDataTypeHalf2x3 = 21,
    MTLDataTypeHalf2x4 = 22,
    MTLDataTypeHalf3x2 = 23,
    MTLDataTypeHalf3x3 = 24,
    MTLDataTypeHalf3x4 = 25,
    MTLDataTypeHalf4x2 = 26,
    MTLDataTypeHalf4x3 = 27,
    MTLDataTypeHalf4x4 = 28,
    MTLDataTypeInt  = 29,
    MTLDataTypeInt2 = 30,
    MTLDataTypeInt3 = 31,
    MTLDataTypeInt4 = 32,
    MTLDataTypeUInt  = 33,
    MTLDataTypeUInt2 = 34,
    MTLDataTypeUInt3 = 35,
    MTLDataTypeUInt4 = 36,
    MTLDataTypeShort  = 37,
    MTLDataTypeShort2 = 38,
    MTLDataTypeShort3 = 39,
    MTLDataTypeShort4 = 40,
    MTLDataTypeUShort  = 41,
    MTLDataTypeUShort2 = 42,
    MTLDataTypeUShort3 = 43,
    MTLDataTypeUShort4 = 44,
    MTLDataTypeChar  = 45,
    MTLDataTypeChar2 = 46,
    MTLDataTypeChar3 = 47,
    MTLDataTypeChar4 = 48,
    MTLDataTypeUChar  = 49,
    MTLDataTypeUChar2 = 50,
    MTLDataTypeUChar3 = 51,
    MTLDataTypeUChar4 = 52,
    MTLDataTypeBool  = 53,
    MTLDataTypeBool2 = 54,
    MTLDataTypeBool3 = 55,
    MTLDataTypeBool4 = 56,
    MTLDataTypeTexture = 58,
    MTLDataTypeSampler = 59,
    MTLDataTypePointer = 60,
    MTLDataTypeR8Unorm         = 62,
    MTLDataTypeR8Snorm         = 63,
    MTLDataTypeR16Unorm        = 64,
    MTLDataTypeR16Snorm        = 65,
    MTLDataTypeRG8Unorm        = 66,
    MTLDataTypeRG8Snorm        = 67,
    MTLDataTypeRG16Unorm       = 68,
    MTLDataTypeRG16Snorm       = 69,
    MTLDataTypeRGBA8Unorm      = 70,
    MTLDataTypeRGBA8Unorm_sRGB = 71,
    MTLDataTypeRGBA8Snorm      = 72,
    MTLDataTypeRGBA16Unorm     = 73,
    MTLDataTypeRGBA16Snorm     = 74,
    MTLDataTypeRGB10A2Unorm    = 75,
    MTLDataTypeRG11B10Float    = 76,
    MTLDataTypeRGB9E5Float     = 77,
    MTLDataTypeRenderPipeline  = 78,
    MTLDataTypeComputePipeline = 79,
    MTLDataTypeIndirectCommandBuffer = 80,
    MTLDataTypeLong   = 81,
    MTLDataTypeLong2  = 82,
    MTLDataTypeLong3  = 83,
    MTLDataTypeLong4  = 84,
    MTLDataTypeULong  = 85,
    MTLDataTypeULong2 = 86,
    MTLDataTypeULong3 = 87,
    MTLDataTypeULong4 = 88,
};

typedef NS_ENUM(NSUInteger, MTLBindingAccess) {
    MTLBindingAccessReadOnly   = 0,
    MTLBindingAccessReadWrite  = 1,
    MTLBindingAccessWriteOnly  = 2,
    MTLArgumentAccessReadOnly  = MTLBindingAccessReadOnly,
    MTLArgumentAccessReadWrite = MTLBindingAccessReadWrite,
    MTLArgumentAccessWriteOnly = MTLBindingAccessWriteOnly,
};

typedef MTLBindingAccess MTLArgumentAccess;

typedef NS_ENUM(NSUInteger, MTLDispatchType) {
    MTLDispatchTypeSerial     = 0,
    MTLDispatchTypeConcurrent = 1,
};

typedef NS_OPTIONS(NSUInteger, MTLPipelineOption) {
    MTLPipelineOptionNone                     = 0,
    MTLPipelineOptionArgumentInfo             = 1 << 0,
    MTLPipelineOptionBufferTypeInfo           = 1 << 1,
    MTLPipelineOptionFailOnBinaryArchiveMiss  = 1 << 2,
};

typedef NS_ENUM(NSUInteger, MTLMutability) {
    MTLMutabilityDefault   = 0,
    MTLMutabilityMutable   = 1,
    MTLMutabilityImmutable = 2,
};

/* ------------------------------------------------------------------------- */
/* Device Notifications & Observer                                           */
/* ------------------------------------------------------------------------- */

typedef NSString *MTLDeviceNotificationName;
typedef void (^MTLDeviceNotificationHandler)(id<MTLDevice> device, MTLDeviceNotificationName notifyName);

#ifdef __cplusplus
extern "C" {
#endif

extern MTLDeviceNotificationName const MTLDeviceWasAddedNotification;
extern MTLDeviceNotificationName const MTLDeviceRemovalRequestedNotification;
extern MTLDeviceNotificationName const MTLDeviceWasRemovedNotification;

NSArray<id<MTLDevice>> * _Nonnull MTLCopyAllDevicesWithObserver(
    id<NSObject> _Nullable * _Nonnull observer,
    MTLDeviceNotificationHandler _Nullable handler) NS_RETURNS_RETAINED;
void MTLRemoveDeviceObserver(id<NSObject> _Nullable observer);

/* ------------------------------------------------------------------------- */
/* Counters                                                                  */
/* ------------------------------------------------------------------------- */

#define MTLCounterErrorValue ((uint64_t)~0ULL)
#define MTLCounterDontSample ((NSUInteger)-1)

typedef NSString * const MTLCommonCounter;
typedef NSString * const MTLCommonCounterSet;

extern MTLCommonCounter MTLCommonCounterTimestamp;
extern MTLCommonCounterSet MTLCommonCounterSetTimestamp;
extern NSString * const MTLCounterErrorDomain;

#ifdef __cplusplus
}
#endif

typedef NS_ENUM(NSInteger, MTLCounterSampleBufferError) {
    MTLCounterSampleBufferErrorOutOfMemory = 0,
    MTLCounterSampleBufferErrorInvalid     = 1,
    MTLCounterSampleBufferErrorInternal    = 2,
};

@protocol MTLCounter <NSObject>
@property (readonly, copy) NSString *name;
@end

@protocol MTLCounterSet <NSObject>
@property (readonly, copy) NSString *name;
@property (readonly, copy) NSArray<id<MTLCounter>> *counters;
@end

@interface MTLCounterSampleBufferDescriptor : NSObject <NSCopying>
@property (nullable, readwrite, retain) id<MTLCounterSet> counterSet;
@property (nullable, readwrite, copy) NSString *label;
@property (readwrite) MTLStorageMode storageMode;
@property (readwrite) NSUInteger sampleCount;
@end

@protocol MTLCounterSampleBuffer <NSObject>
@property (readonly) id<MTLDevice> device;
@property (nullable, readonly) NSString *label;
@property (readonly) NSUInteger sampleCount;
- (nullable NSData *)resolveCounterRange:(NSRange)range;
@end

/* ------------------------------------------------------------------------- */
/* Capture Manager & Descriptor                                              */
/* ------------------------------------------------------------------------- */

#ifdef __cplusplus
extern "C" {
#endif
extern NSString * const MTLCaptureErrorDomain;
#ifdef __cplusplus
}
#endif

typedef NS_ENUM(NSInteger, MTLCaptureError) {
    MTLCaptureErrorNotSupported      = 1,
    MTLCaptureErrorAlreadyCapturing  = 2,
    MTLCaptureErrorInvalidDescriptor = 3,
};

typedef NS_ENUM(NSInteger, MTLCaptureDestination) {
    MTLCaptureDestinationDeveloperTools   = 1,
    MTLCaptureDestinationGPUTraceDocument = 2,
};

@protocol MTLCaptureScope <NSObject>
- (void)beginScope;
- (void)endScope;
@property (nullable, copy, atomic) NSString *label;
@property (nonnull, readonly, nonatomic) id<MTLDevice> device;
@property (nullable, readonly, nonatomic) id<MTLCommandQueue> commandQueue;
@end

@interface MTLCaptureDescriptor : NSObject <NSCopying>
@property (nonatomic, retain, nullable) id captureObject;
@property (nonatomic, assign) MTLCaptureDestination destination;
@property (nonatomic, copy, nullable) NSURL *outputURL;
@end

@interface MTLCaptureManager : NSObject
+ (MTLCaptureManager *)sharedCaptureManager;
- (id<MTLCaptureScope>)newCaptureScopeWithDevice:(id<MTLDevice>)device;
- (id<MTLCaptureScope>)newCaptureScopeWithCommandQueue:(id<MTLCommandQueue>)commandQueue;
- (BOOL)supportsDestination:(MTLCaptureDestination)destination;
- (BOOL)startCaptureWithDescriptor:(MTLCaptureDescriptor *)descriptor error:(NSError **)error;
- (void)startCaptureWithDevice:(id<MTLDevice>)device;
- (void)startCaptureWithCommandQueue:(id<MTLCommandQueue>)commandQueue;
- (void)startCaptureWithScope:(id<MTLCaptureScope>)captureScope;
- (void)stopCapture;
@property (nullable, readwrite, retain, atomic) id<MTLCaptureScope> defaultCaptureScope;
@property (readonly) BOOL isCapturing;
@end

/* ------------------------------------------------------------------------- */
/* Function Constant Values                                                  */
/* ------------------------------------------------------------------------- */

@interface MTLFunctionConstantValues : NSObject <NSCopying>
- (void)setConstantValue:(const void *)value type:(MTLDataType)type atIndex:(NSUInteger)index;
- (void)setConstantValues:(const void *)values type:(MTLDataType)type withRange:(NSRange)range;
- (void)setConstantValue:(const void *)value type:(MTLDataType)type withName:(NSString *)name;
- (void)reset;
@end

/* ------------------------------------------------------------------------- */
/* Events & Shared Event Listener                                            */
/* ------------------------------------------------------------------------- */

@protocol MTLEvent <NSObject>
@property (nullable, readonly) id<MTLDevice> device;
@property (nullable, copy, atomic) NSString *label;
@end

@interface MTLSharedEventListener : NSObject
- (instancetype)init;
- (instancetype)initWithDispatchQueue:(dispatch_queue_t)dispatchQueue;
@property (nullable, readonly) dispatch_queue_t dispatchQueue;
+ (MTLSharedEventListener *)sharedListener;
@end

@interface MTLSharedEventHandle : NSObject <NSSecureCoding>
@property (nullable, readonly) NSString *label;
@end

@protocol MTLSharedEvent;
typedef void (^MTLSharedEventNotificationBlock)(id<MTLSharedEvent> event, uint64_t value);

@protocol MTLSharedEvent <MTLEvent>
- (void)notifyListener:(MTLSharedEventListener *)listener
               atValue:(uint64_t)value
                 block:(MTLSharedEventNotificationBlock)block;
- (nullable MTLSharedEventHandle *)newSharedEventHandle;
- (BOOL)waitUntilSignaledValue:(uint64_t)value timeoutMS:(uint64_t)milliseconds;
@property (readwrite) uint64_t signaledValue;
@end

/* ------------------------------------------------------------------------- */
/* Argument Descriptor                                                       */
/* ------------------------------------------------------------------------- */

@interface MTLArgumentDescriptor : NSObject <NSCopying>
+ (MTLArgumentDescriptor *)argumentDescriptor;
@property (nonatomic) MTLDataType dataType;
@property (nonatomic) NSUInteger index;
@property (nonatomic) NSUInteger arrayLength;
@property (nonatomic) MTLBindingAccess access;
@property (nonatomic) MTLTextureType textureType;
@property (nonatomic) NSUInteger constantBlockAlignment;
@end

/* ------------------------------------------------------------------------- */
/* Blit Pass & Compute Pass Descriptors                                      */
/* ------------------------------------------------------------------------- */

@interface MTLBlitPassSampleBufferAttachmentDescriptor : NSObject <NSCopying>
@property (nullable, nonatomic, retain) id<MTLCounterSampleBuffer> sampleBuffer;
@property (nonatomic) NSUInteger startOfEncoderSampleIndex;
@property (nonatomic) NSUInteger endOfEncoderSampleIndex;
@end

@interface MTLBlitPassSampleBufferAttachmentDescriptorArray : NSObject
- (MTLBlitPassSampleBufferAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)attachmentIndex;
- (void)setObject:(nullable MTLBlitPassSampleBufferAttachmentDescriptor *)attachment atIndexedSubscript:(NSUInteger)attachmentIndex;
@end

@interface MTLBlitPassDescriptor : NSObject <NSCopying>
+ (MTLBlitPassDescriptor *)blitPassDescriptor;
@property (readonly) MTLBlitPassSampleBufferAttachmentDescriptorArray *sampleBufferAttachments;
@end

@interface MTLComputePassSampleBufferAttachmentDescriptor : NSObject <NSCopying>
@property (nullable, nonatomic, retain) id<MTLCounterSampleBuffer> sampleBuffer;
@property (nonatomic) NSUInteger startOfEncoderSampleIndex;
@property (nonatomic) NSUInteger endOfEncoderSampleIndex;
@end

@interface MTLComputePassSampleBufferAttachmentDescriptorArray : NSObject
- (MTLComputePassSampleBufferAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)attachmentIndex;
- (void)setObject:(nullable MTLComputePassSampleBufferAttachmentDescriptor *)attachment atIndexedSubscript:(NSUInteger)attachmentIndex;
@end

@interface MTLComputePassDescriptor : NSObject <NSCopying>
+ (MTLComputePassDescriptor *)computePassDescriptor;
@property (nonatomic) MTLDispatchType dispatchType;
@property (readonly) MTLComputePassSampleBufferAttachmentDescriptorArray *sampleBufferAttachments;
@end

/* ------------------------------------------------------------------------- */
/* Compute Pipeline Descriptor                                               */
/* ------------------------------------------------------------------------- */

@interface MTLPipelineBufferDescriptor : NSObject <NSCopying>
@property (nonatomic) MTLMutability mutability;
@end

@interface MTLPipelineBufferDescriptorArray : NSObject
- (MTLPipelineBufferDescriptor *)objectAtIndexedSubscript:(NSUInteger)bufferIndex;
- (void)setObject:(nullable MTLPipelineBufferDescriptor *)buffer atIndexedSubscript:(NSUInteger)bufferIndex;
@end

@interface MTLComputePipelineReflection : NSObject
@property (nonnull, readonly) NSArray *bindings;
@property (nonnull, readonly) NSArray *arguments;
@end

@interface MTLComputePipelineDescriptor : NSObject <NSCopying>
@property (nullable, copy, nonatomic) NSString *label;
@property (nullable, readwrite, nonatomic, retain) id<MTLFunction> computeFunction;
@property (readwrite, nonatomic) BOOL threadGroupSizeIsMultipleOfThreadExecutionWidth;
@property (readwrite, nonatomic) NSUInteger maxTotalThreadsPerThreadgroup;
@property (readonly) MTLPipelineBufferDescriptorArray *buffers;
@property (readwrite, nonatomic) BOOL supportIndirectCommandBuffers;
@property (readwrite, nullable, nonatomic, copy) NSArray *insertLibraries;
@property (readwrite, nonnull, nonatomic, copy) NSArray *preloadedLibraries;
@property (readwrite, nullable, nonatomic, copy) NSArray *binaryArchives;
@property (readwrite, nonatomic) BOOL supportAddingBinaryFunctions;
@property (readwrite, nonatomic) NSUInteger maxCallStackDepth;
- (void)reset;
@end

/* ------------------------------------------------------------------------- */
/* Indirect Command Buffer Descriptor                                        */
/* ------------------------------------------------------------------------- */

typedef NS_OPTIONS(NSUInteger, MTLIndirectCommandType) {
    MTLIndirectCommandTypeDraw                      = (1 << 0),
    MTLIndirectCommandTypeDrawIndexed               = (1 << 1),
    MTLIndirectCommandTypeDrawPatches               = (1 << 2),
    MTLIndirectCommandTypeDrawIndexedPatches        = (1 << 3),
    MTLIndirectCommandTypeConcurrentDispatch        = (1 << 5),
    MTLIndirectCommandTypeConcurrentDispatchThreads = (1 << 6),
    MTLIndirectCommandTypeDrawMeshThreadgroups      = (1 << 7),
    MTLIndirectCommandTypeDrawMeshThreads           = (1 << 8),
};

@interface MTLIndirectCommandBufferDescriptor : NSObject <NSCopying>
@property (readwrite, nonatomic) MTLIndirectCommandType commandTypes;
@property (readwrite, nonatomic) BOOL inheritPipelineState;
@property (readwrite, nonatomic) BOOL inheritBuffers;
@property (readwrite, nonatomic) NSUInteger maxVertexBufferBindCount;
@property (readwrite, nonatomic) NSUInteger maxFragmentBufferBindCount;
@property (readwrite, nonatomic) NSUInteger maxKernelBufferBindCount;
@property (readwrite, nonatomic) NSUInteger maxKernelThreadgroupMemoryBindCount;
@property (readwrite, nonatomic) NSUInteger maxObjectBufferBindCount;
@property (readwrite, nonatomic) NSUInteger maxMeshBufferBindCount;
@property (readwrite, nonatomic) NSUInteger maxObjectThreadgroupMemoryBindCount;
@property (readwrite, nonatomic) BOOL supportRayTracing;
@property (readwrite, nonatomic) BOOL supportDynamicAttributeStride;
@end

@protocol MTLIndirectRenderCommand <NSObject>
- (void)reset;
@end

@protocol MTLIndirectComputeCommand <NSObject>
- (void)reset;
@end

@protocol MTLIndirectCommandBuffer <MTLResource>
@property (readonly) NSUInteger size;
- (void)resetWithRange:(NSRange)range;
- (id<MTLIndirectRenderCommand>)indirectRenderCommandAtIndex:(NSUInteger)commandIndex;
- (id<MTLIndirectComputeCommand>)indirectComputeCommandAtIndex:(NSUInteger)commandIndex;
@end

/* Internal factory helpers implemented in MTLCompat.m */
#ifdef __cplusplus
extern "C" {
#endif
id<MTLCounterSet> _Nonnull _EdenMTLCreateTimestampCounterSet(void);
id<MTLCounterSampleBuffer> _Nullable _EdenMTLCreateCounterSampleBuffer(
    id<MTLDevice> _Nonnull device,
    MTLCounterSampleBufferDescriptor * _Nullable descriptor,
    NSError **error);
id<MTLArgumentEncoder> _Nullable _EdenMTLCreateArgumentEncoderWithArguments(
    id<MTLDevice> _Nonnull device,
    NSArray<MTLArgumentDescriptor *> * _Nullable arguments);
id<MTLIndirectCommandBuffer> _Nullable _EdenMTLCreateIndirectCommandBuffer(
    id<MTLDevice> _Nonnull device,
    MTLIndirectCommandBufferDescriptor * _Nullable descriptor,
    NSUInteger maxCount,
    MTLResourceOptions options);
id<MTLEvent> _Nonnull _EdenMTLCreateEvent(id<MTLDevice> _Nonnull device);
id<MTLSharedEvent> _Nonnull _EdenMTLCreateSharedEvent(id<MTLDevice> _Nonnull device);
id<MTLSharedEvent> _Nullable _EdenMTLCreateSharedEventWithHandle(id<MTLDevice> _Nonnull device,
                                                                 MTLSharedEventHandle * _Nullable handle);
#ifdef __cplusplus
}
#endif
