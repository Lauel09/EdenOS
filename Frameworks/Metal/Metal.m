/*
 * Metal.m - EdenOS Metal.framework implementation over upstream Darling
 *           Indium + Iridium (0BSD) via libeden_vkmetal.dylib (Vulkan 1.3)
 *
 * Implements:
 *   - MTLDevice (MTLCreateSystemDefaultDevice / MTLCopyAllDevices)
 *   - Precompiled .metallib (MTLB/AIR via Iridium + SHA-256 cache) & runtime MSL
 *   - MTLCommandQueue, MTLCommandBuffer (async timeline-semaphore completion)
 *   - MTLRenderCommandEncoder, MTLComputeCommandEncoder, MTLBlitCommandEncoder
 *   - MTLDepthStencilState, MTLSamplerState, MTLVertexDescriptor, MTLHeap,
 *     MTLArgumentEncoder
 *   - CAMetalLayer with 3-surface IOSurface swapchain ring (bounded allocation,
 *     timeline-semaphore retirement, zero vkQueueWaitIdle)
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Metal/Metal.h>
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <Block.h>
#include <dispatch/dispatch.h>
#include <mach-o/dyld.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eden_vkmetal.h"

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

static NSError *eden_mtl_error(NSInteger code, const char *msg) {
    NSString *desc = msg && *msg
        ? [NSString stringWithUTF8String:msg]
        : @"Metal Vulkan/Indium error";
    NSDictionary *info = [NSDictionary dictionaryWithObject:desc
                                                     forKey:NSLocalizedDescriptionKey];
    return [NSError errorWithDomain:@"MTLLibraryErrorDomain" code:code userInfo:info];
}

static eden_vkm_format_t eden_mtl_to_vkm_format(MTLPixelFormat fmt) {
    switch (fmt) {
        case MTLPixelFormatR8Unorm:               return EDEN_VKM_FMT_R8_UNORM;
        case MTLPixelFormatR32Float:              return EDEN_VKM_FMT_R32_FLOAT;
        case MTLPixelFormatRGBA8Unorm:            return EDEN_VKM_FMT_RGBA8_UNORM;
        case MTLPixelFormatRGBA8Unorm_sRGB:       return EDEN_VKM_FMT_RGBA8_SRGB;
        case MTLPixelFormatBGRA8Unorm:            return EDEN_VKM_FMT_BGRA8_UNORM;
        case MTLPixelFormatBGRA8Unorm_sRGB:       return EDEN_VKM_FMT_BGRA8_SRGB;
        case MTLPixelFormatRGBA16Float:           return EDEN_VKM_FMT_RGBA16_FLOAT;
        case MTLPixelFormatRGBA32Float:           return EDEN_VKM_FMT_RGBA32_FLOAT;
        case MTLPixelFormatDepth32Float:          return EDEN_VKM_FMT_DEPTH32_FLOAT;
        case MTLPixelFormatDepth24Unorm_Stencil8: return EDEN_VKM_FMT_DEPTH24_STENCIL8;
        default:                                  return EDEN_VKM_FMT_INVALID;
    }
}

static eden_vkm_storage_mode_t eden_mtl_storage_mode(MTLResourceOptions opts) {
    MTLStorageMode sm = (MTLStorageMode)((opts >> 4) & 0xF);
    switch (sm) {
        case MTLStorageModePrivate: return EDEN_VKM_STORAGE_PRIVATE;
        case MTLStorageModeManaged: return EDEN_VKM_STORAGE_MANAGED;
        case MTLStorageModeShared:
        default:                    return EDEN_VKM_STORAGE_SHARED;
    }
}

/* ------------------------------------------------------------------------- */
/* Forward Declarations                                                      */
/* ------------------------------------------------------------------------- */

@class EdenMTLDevice;
@class EdenMTLBuffer;
@class EdenMTLTexture;
@class EdenMTLSamplerState;
@class EdenMTLDepthStencilState;
@class EdenMTLHeap;
@class EdenMTLLibrary;
@class EdenMTLFunction;
@class EdenMTLArgumentEncoder;
@class EdenMTLRenderPipelineState;
@class EdenMTLComputePipelineState;
@class EdenMTLCommandQueue;
@class EdenMTLCommandBuffer;
@class EdenCAMetalDrawable;

/* ------------------------------------------------------------------------- */
/* Descriptor Classes                                                        */
/* ------------------------------------------------------------------------- */

@implementation MTLTextureDescriptor
@synthesize textureType = _textureType;
@synthesize pixelFormat = _pixelFormat;
@synthesize width = _width;
@synthesize height = _height;
@synthesize depth = _depth;
@synthesize mipmapLevelCount = _mipmapLevelCount;
@synthesize sampleCount = _sampleCount;
@synthesize arrayLength = _arrayLength;
@synthesize resourceOptions = _resourceOptions;
@synthesize storageMode = _storageMode;
@synthesize usage = _usage;

- (instancetype)init {
    self = [super init];
    if (self) {
        _textureType = MTLTextureType2D;
        _pixelFormat = MTLPixelFormatRGBA8Unorm;
        _width = 1;
        _height = 1;
        _depth = 1;
        _mipmapLevelCount = 1;
        _sampleCount = 1;
        _arrayLength = 1;
        _storageMode = MTLStorageModeShared;
        _resourceOptions = MTLResourceStorageModeShared;
        _usage = MTLTextureUsageShaderRead;
    }
    return self;
}

+ (MTLTextureDescriptor *)texture2DDescriptorWithPixelFormat:(MTLPixelFormat)pixelFormat
                                                       width:(NSUInteger)width
                                                      height:(NSUInteger)height
                                                   mipmapped:(BOOL)mipmapped {
    (void)mipmapped;
    MTLTextureDescriptor *d = [[[MTLTextureDescriptor alloc] init] autorelease];
    d.textureType = MTLTextureType2D;
    d.pixelFormat = pixelFormat;
    d.width = width;
    d.height = height;
    return d;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLTextureDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.textureType = _textureType;
    c.pixelFormat = _pixelFormat;
    c.width = _width;
    c.height = _height;
    c.depth = _depth;
    c.mipmapLevelCount = _mipmapLevelCount;
    c.sampleCount = _sampleCount;
    c.arrayLength = _arrayLength;
    c.resourceOptions = _resourceOptions;
    c.storageMode = _storageMode;
    c.usage = _usage;
    return c;
}
@end

@implementation MTLCompileOptions
@synthesize fastMathEnabled = _fastMathEnabled;
@synthesize languageVersion = _languageVersion;

- (instancetype)init {
    self = [super init];
    if (self) {
        _fastMathEnabled = YES;
        _languageVersion = 0;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLCompileOptions *c = [[[self class] allocWithZone:zone] init];
    c.fastMathEnabled = _fastMathEnabled;
    c.languageVersion = _languageVersion;
    return c;
}
@end

@implementation MTLSamplerDescriptor
@synthesize minFilter = _minFilter;
@synthesize magFilter = _magFilter;
@synthesize sAddressMode = _sAddressMode;
@synthesize tAddressMode = _tAddressMode;
@synthesize rAddressMode = _rAddressMode;
@synthesize normalizedCoordinates = _normalizedCoordinates;

- (instancetype)init {
    self = [super init];
    if (self) {
        _minFilter = MTLSamplerMinMagFilterNearest;
        _magFilter = MTLSamplerMinMagFilterNearest;
        _sAddressMode = MTLSamplerAddressModeClampToEdge;
        _tAddressMode = MTLSamplerAddressModeClampToEdge;
        _rAddressMode = MTLSamplerAddressModeClampToEdge;
        _normalizedCoordinates = YES;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLSamplerDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.minFilter = _minFilter;
    c.magFilter = _magFilter;
    c.sAddressMode = _sAddressMode;
    c.tAddressMode = _tAddressMode;
    c.rAddressMode = _rAddressMode;
    c.normalizedCoordinates = _normalizedCoordinates;
    return c;
}
@end

@implementation MTLDepthStencilDescriptor {
    MTLStencilDescriptor *_frontFaceStencil;
    MTLStencilDescriptor *_backFaceStencil;
}
@synthesize depthCompareFunction = _depthCompareFunction;
@synthesize depthWriteEnabled = _depthWriteEnabled;
@synthesize label = _label;

- (instancetype)init {
    self = [super init];
    if (self) {
        _depthCompareFunction = MTLCompareFunctionAlways;
        _depthWriteEnabled = NO;
        _frontFaceStencil = [[MTLStencilDescriptor alloc] init];
        _backFaceStencil = [[MTLStencilDescriptor alloc] init];
    }
    return self;
}

- (MTLStencilDescriptor *)frontFaceStencil {
    if (!_frontFaceStencil) _frontFaceStencil = [[MTLStencilDescriptor alloc] init];
    return _frontFaceStencil;
}

- (void)setFrontFaceStencil:(MTLStencilDescriptor *)frontFaceStencil {
    [_frontFaceStencil release];
    _frontFaceStencil = frontFaceStencil ? [frontFaceStencil copy] : [[MTLStencilDescriptor alloc] init];
}

- (MTLStencilDescriptor *)backFaceStencil {
    if (!_backFaceStencil) _backFaceStencil = [[MTLStencilDescriptor alloc] init];
    return _backFaceStencil;
}

- (void)setBackFaceStencil:(MTLStencilDescriptor *)backFaceStencil {
    [_backFaceStencil release];
    _backFaceStencil = backFaceStencil ? [backFaceStencil copy] : [[MTLStencilDescriptor alloc] init];
}

- (void)dealloc {
    [_frontFaceStencil release];
    [_backFaceStencil release];
    [_label release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLDepthStencilDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.depthCompareFunction = _depthCompareFunction;
    c.depthWriteEnabled = _depthWriteEnabled;
    c.frontFaceStencil = _frontFaceStencil;
    c.backFaceStencil = _backFaceStencil;
    c.label = _label;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLDepthStencilDescriptor class]]) return NO;
    MTLDepthStencilDescriptor *o = (MTLDepthStencilDescriptor *)object;
    BOOL labelEq = (_label == o->_label) || (_label && [_label isEqualToString:o->_label]);
    return _depthCompareFunction == o->_depthCompareFunction &&
           _depthWriteEnabled == o->_depthWriteEnabled &&
           labelEq &&
           [self.frontFaceStencil isEqual:o.frontFaceStencil] &&
           [self.backFaceStencil isEqual:o.backFaceStencil];
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_depthCompareFunction;
    h = (h * 31u) ^ (NSUInteger)_depthWriteEnabled;
    h = (h * 31u) ^ [_label hash];
    h = (h * 31u) ^ [self.frontFaceStencil hash];
    h = (h * 31u) ^ [self.backFaceStencil hash];
    return h;
}
@end

@implementation MTLVertexAttributeDescriptor
@synthesize format = _format;
@synthesize offset = _offset;
@synthesize bufferIndex = _bufferIndex;

- (id)copyWithZone:(NSZone *)zone {
    MTLVertexAttributeDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.format = _format;
    c.offset = _offset;
    c.bufferIndex = _bufferIndex;
    return c;
}
@end

@implementation MTLVertexAttributeDescriptorArray {
    MTLVertexAttributeDescriptor *_items[31];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < 31; i++) _items[i] = [[MTLVertexAttributeDescriptor alloc] init];
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < 31; i++) [_items[i] release];
    [super dealloc];
}
- (MTLVertexAttributeDescriptor *)objectAtIndexedSubscript:(NSUInteger)index {
    return (index < 31) ? _items[index] : nil;
}
- (void)setObject:(MTLVertexAttributeDescriptor *)desc atIndexedSubscript:(NSUInteger)index {
    if (index >= 31) return;
    [_items[index] release];
    _items[index] = desc ? [desc copy] : [[MTLVertexAttributeDescriptor alloc] init];
}
@end

@implementation MTLVertexBufferLayoutDescriptor
@synthesize stride = _stride;
@synthesize stepFunction = _stepFunction;
@synthesize stepRate = _stepRate;

- (instancetype)init {
    self = [super init];
    if (self) {
        _stride = 0;
        _stepFunction = MTLVertexStepFunctionPerVertex;
        _stepRate = 1;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLVertexBufferLayoutDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.stride = _stride;
    c.stepFunction = _stepFunction;
    c.stepRate = _stepRate;
    return c;
}
@end

@implementation MTLVertexBufferLayoutDescriptorArray {
    MTLVertexBufferLayoutDescriptor *_items[31];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < 31; i++) _items[i] = [[MTLVertexBufferLayoutDescriptor alloc] init];
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < 31; i++) [_items[i] release];
    [super dealloc];
}
- (MTLVertexBufferLayoutDescriptor *)objectAtIndexedSubscript:(NSUInteger)index {
    return (index < 31) ? _items[index] : nil;
}
- (void)setObject:(MTLVertexBufferLayoutDescriptor *)desc atIndexedSubscript:(NSUInteger)index {
    if (index >= 31) return;
    [_items[index] release];
    _items[index] = desc ? [desc copy] : [[MTLVertexBufferLayoutDescriptor alloc] init];
}
@end

@implementation MTLVertexDescriptor {
    MTLVertexBufferLayoutDescriptorArray *_layouts;
    MTLVertexAttributeDescriptorArray *_attributes;
}
@synthesize layouts = _layouts;
@synthesize attributes = _attributes;

+ (MTLVertexDescriptor *)vertexDescriptor {
    return [[[MTLVertexDescriptor alloc] init] autorelease];
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _layouts = [[MTLVertexBufferLayoutDescriptorArray alloc] init];
        _attributes = [[MTLVertexAttributeDescriptorArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_layouts release];
    [_attributes release];
    [super dealloc];
}

- (void)reset {
    for (NSUInteger i = 0; i < 31; i++) {
        _attributes[i].format = MTLVertexFormatInvalid;
        _attributes[i].offset = 0;
        _attributes[i].bufferIndex = 0;
        _layouts[i].stride = 0;
        _layouts[i].stepFunction = MTLVertexStepFunctionPerVertex;
        _layouts[i].stepRate = 1;
    }
}

- (id)copyWithZone:(NSZone *)zone {
    MTLVertexDescriptor *c = [[[self class] allocWithZone:zone] init];
    for (NSUInteger i = 0; i < 31; i++) {
        c.attributes[i] = _attributes[i];
        c.layouts[i] = _layouts[i];
    }
    return c;
}
@end

@implementation MTLHeapDescriptor
@synthesize size = _size;
@synthesize storageMode = _storageMode;
@synthesize cpuCacheMode = _cpuCacheMode;

- (instancetype)init {
    self = [super init];
    if (self) {
        _size = 0;
        _storageMode = MTLStorageModeShared;
        _cpuCacheMode = MTLCPUCacheModeDefaultCache;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLHeapDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.size = _size;
    c.storageMode = _storageMode;
    c.cpuCacheMode = _cpuCacheMode;
    return c;
}
@end

@implementation MTLRenderPipelineColorAttachmentDescriptor
@synthesize pixelFormat = _pixelFormat;
@synthesize blendingEnabled = _blendingEnabled;

- (id)copyWithZone:(NSZone *)zone {
    MTLRenderPipelineColorAttachmentDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.pixelFormat = _pixelFormat;
    c.blendingEnabled = _blendingEnabled;
    return c;
}
@end

@implementation MTLRenderPipelineColorAttachmentDescriptorArray {
    MTLRenderPipelineColorAttachmentDescriptor *_items[8];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < 8; i++) _items[i] = [[MTLRenderPipelineColorAttachmentDescriptor alloc] init];
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < 8; i++) [_items[i] release];
    [super dealloc];
}
- (MTLRenderPipelineColorAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)index {
    return (index < 8) ? _items[index] : nil;
}
- (void)setObject:(MTLRenderPipelineColorAttachmentDescriptor *)att atIndexedSubscript:(NSUInteger)index {
    if (index >= 8) return;
    [_items[index] release];
    _items[index] = att ? [att copy] : [[MTLRenderPipelineColorAttachmentDescriptor alloc] init];
}
@end

@implementation MTLRenderPipelineDescriptor {
    MTLRenderPipelineColorAttachmentDescriptorArray *_colorAttachments;
}
@synthesize label = _label;
@synthesize vertexFunction = _vertexFunction;
@synthesize fragmentFunction = _fragmentFunction;
@synthesize vertexDescriptor = _vertexDescriptor;
@synthesize colorAttachments = _colorAttachments;
@synthesize depthAttachmentPixelFormat = _depthAttachmentPixelFormat;
@synthesize sampleCount = _sampleCount;

- (instancetype)init {
    self = [super init];
    if (self) {
        _colorAttachments = [[MTLRenderPipelineColorAttachmentDescriptorArray alloc] init];
        _depthAttachmentPixelFormat = MTLPixelFormatInvalid;
        _sampleCount = 1;
    }
    return self;
}

- (void)dealloc {
    [_label release];
    [_vertexFunction release];
    [_fragmentFunction release];
    [_vertexDescriptor release];
    [_colorAttachments release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLRenderPipelineDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.label = _label;
    c.vertexFunction = _vertexFunction;
    c.fragmentFunction = _fragmentFunction;
    c.vertexDescriptor = _vertexDescriptor;
    c.depthAttachmentPixelFormat = _depthAttachmentPixelFormat;
    c.sampleCount = _sampleCount;
    for (NSUInteger i = 0; i < 8; i++) c.colorAttachments[i] = _colorAttachments[i];
    return c;
}
@end

@implementation MTLRenderPassAttachmentDescriptor
@synthesize texture = _texture;
@synthesize level = _level;
@synthesize slice = _slice;
@synthesize loadAction = _loadAction;
@synthesize storeAction = _storeAction;

- (void)dealloc {
    [_texture release];
    [super dealloc];
}
@end

@implementation MTLRenderPassColorAttachmentDescriptor
@synthesize clearColor = _clearColor;
- (instancetype)init {
    self = [super init];
    if (self) {
        _clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
        self.loadAction = MTLLoadActionDontCare;
        self.storeAction = MTLStoreActionStore;
    }
    return self;
}
@end

@implementation MTLRenderPassDepthAttachmentDescriptor
@synthesize clearDepth = _clearDepth;
- (instancetype)init {
    self = [super init];
    if (self) {
        _clearDepth = 1.0;
        self.loadAction = MTLLoadActionClear;
        self.storeAction = MTLStoreActionDontCare;
    }
    return self;
}
- (id)copyWithZone:(NSZone *)zone {
    MTLRenderPassDepthAttachmentDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.texture = self.texture;
    c.level = self.level;
    c.slice = self.slice;
    c.loadAction = self.loadAction;
    c.storeAction = self.storeAction;
    c.clearDepth = _clearDepth;
    return c;
}
@end

@implementation MTLRenderPassColorAttachmentDescriptorArray {
    MTLRenderPassColorAttachmentDescriptor *_items[8];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < 8; i++) _items[i] = [[MTLRenderPassColorAttachmentDescriptor alloc] init];
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < 8; i++) [_items[i] release];
    [super dealloc];
}
- (MTLRenderPassColorAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)index {
    return (index < 8) ? _items[index] : nil;
}
- (void)setObject:(MTLRenderPassColorAttachmentDescriptor *)att atIndexedSubscript:(NSUInteger)index {
    if (index >= 8) return;
    [_items[index] release];
    _items[index] = [att retain];
}
@end

@implementation MTLRenderPassDescriptor {
    MTLRenderPassColorAttachmentDescriptorArray *_colorAttachments;
    MTLRenderPassDepthAttachmentDescriptor *_depthAttachment;
}
@synthesize colorAttachments = _colorAttachments;

+ (MTLRenderPassDescriptor *)renderPassDescriptor {
    return [[[MTLRenderPassDescriptor alloc] init] autorelease];
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _colorAttachments = [[MTLRenderPassColorAttachmentDescriptorArray alloc] init];
        _depthAttachment = [[MTLRenderPassDepthAttachmentDescriptor alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_colorAttachments release];
    [_depthAttachment release];
    [super dealloc];
}

- (MTLRenderPassDepthAttachmentDescriptor *)depthAttachment {
    if (!_depthAttachment) _depthAttachment = [[MTLRenderPassDepthAttachmentDescriptor alloc] init];
    return _depthAttachment;
}

- (void)setDepthAttachment:(MTLRenderPassDepthAttachmentDescriptor *)depthAttachment {
    [_depthAttachment release];
    _depthAttachment = depthAttachment ? [depthAttachment copy] : [[MTLRenderPassDepthAttachmentDescriptor alloc] init];
}
@end

/* ------------------------------------------------------------------------- */
/* Concrete Indium-backed Metal Objects                                      */
/* ------------------------------------------------------------------------- */

@interface EdenMTLDevice : NSObject <MTLDevice> {
@public
    eden_vkm_device_t *_vkm;
    eden_vkm_device_info_t _info;
    NSString *_name;
}
@end

@interface EdenMTLBuffer : NSObject <MTLBuffer> {
@public
    EdenMTLDevice *_device;
    eden_vkm_buffer_t *_vkm;
    NSUInteger _length;
    MTLStorageMode _storageMode;
    MTLCPUCacheMode _cpuCacheMode;
    NSString *_label;
}
@end

@interface EdenMTLTexture : NSObject <MTLTexture> {
@public
    EdenMTLDevice *_device;
    eden_vkm_texture_t *_vkm;
    MTLTextureType _textureType;
    MTLPixelFormat _pixelFormat;
    NSUInteger _width;
    NSUInteger _height;
    NSUInteger _depth;
    NSUInteger _mipmapLevelCount;
    NSUInteger _sampleCount;
    NSUInteger _arrayLength;
    MTLTextureUsage _usage;
    MTLStorageMode _storageMode;
    MTLCPUCacheMode _cpuCacheMode;
    IOSurfaceRef _iosurface;
    NSString *_label;
}
- (void)syncToIOSurface;
@end

@interface EdenMTLSamplerState : NSObject <MTLSamplerState> {
@public
    EdenMTLDevice *_device;
    eden_vkm_sampler_t *_vkm;
    NSString *_label;
}
@end

@interface EdenMTLDepthStencilState : NSObject <MTLDepthStencilState> {
@public
    EdenMTLDevice *_device;
    eden_vkm_depth_stencil_t *_vkm;
    NSString *_label;
}
@end

@interface EdenMTLHeap : NSObject <MTLHeap> {
@public
    EdenMTLDevice *_device;
    eden_vkm_heap_t *_vkm;
    MTLStorageMode _storageMode;
    NSString *_label;
}
@end

@interface EdenMTLLibrary : NSObject <MTLLibrary> {
@public
    EdenMTLDevice *_device;
    eden_vkm_library_t *_vkm;
}
@end

@interface EdenMTLFunction : NSObject <MTLFunction> {
@public
    EdenMTLDevice *_device;
    EdenMTLLibrary *_library;
    eden_vkm_function_t *_vkm;
    NSString *_name;
}
@end

@interface EdenMTLArgumentEncoder : NSObject <MTLArgumentEncoder> {
@public
    EdenMTLDevice *_device;
    eden_vkm_arg_encoder_t *_vkm;
    NSString *_label;
}
@end

@interface EdenMTLRenderPipelineState : NSObject <MTLRenderPipelineState> {
@public
    EdenMTLDevice *_device;
    eden_vkm_render_pipe_t *_vkm;
    NSString *_label;
}
@end

@interface EdenMTLComputePipelineState : NSObject <MTLComputePipelineState> {
@public
    EdenMTLDevice *_device;
    eden_vkm_compute_pipe_t *_vkm;
    NSString *_label;
}
@end

@interface EdenMTLCommandQueue : NSObject <MTLCommandQueue> {
@public
    EdenMTLDevice *_device;
    eden_vkm_cmd_queue_t *_vkm;
    NSString *_label;
}
@end

@interface EdenMTLRenderCommandEncoder : NSObject <MTLRenderCommandEncoder> {
@public
    EdenMTLDevice *_device;
    EdenMTLCommandBuffer *_cmdBuf;
    eden_vkm_render_enc_t *_vkm;
    NSString *_label;
    BOOL _ended;
}
@end

@interface EdenMTLComputeCommandEncoder : NSObject <MTLComputeCommandEncoder> {
@public
    EdenMTLDevice *_device;
    EdenMTLCommandBuffer *_cmdBuf;
    eden_vkm_compute_enc_t *_vkm;
    NSString *_label;
    BOOL _ended;
}
@end

@interface EdenMTLBlitCommandEncoder : NSObject <MTLBlitCommandEncoder> {
@public
    EdenMTLDevice *_device;
    EdenMTLCommandBuffer *_cmdBuf;
    eden_vkm_blit_enc_t *_vkm;
    NSString *_label;
    BOOL _ended;
}
@end

@interface EdenMTLCommandBuffer : NSObject <MTLCommandBuffer> {
@public
    EdenMTLDevice *_device;
    EdenMTLCommandQueue *_queue;
    eden_vkm_cmd_buf_t *_vkm;
    MTLCommandBufferStatus _status;
    NSError *_error;
    NSString *_label;
    NSMutableArray *_retainedObjects;
    NSMutableArray *_drawablesToPresent;
    pthread_mutex_t _cbLock;
    pthread_cond_t _cbCond;
    int _pendingCallbacks;
}
@end

/* ------------------------------------------------------------------------- */
/* Buffer                                                                    */
/* ------------------------------------------------------------------------- */

@implementation EdenMTLBuffer
@synthesize label = _label;
@synthesize storageMode = _storageMode;
@synthesize cpuCacheMode = _cpuCacheMode;
@synthesize length = _length;

- (id<MTLDevice>)device { return _device; }
- (void *)contents { return _vkm ? eden_vkm_buffer_contents(_vkm) : NULL; }
- (void)didModifyRange:(NSRange)range { (void)range; }

- (void)dealloc {
    if (_vkm && _device) eden_vkm_buffer_destroy(_device->_vkm, _vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

/* ------------------------------------------------------------------------- */
/* Texture                                                                   */
/* ------------------------------------------------------------------------- */

@implementation EdenMTLTexture
@synthesize label = _label;
@synthesize storageMode = _storageMode;
@synthesize cpuCacheMode = _cpuCacheMode;
@synthesize textureType = _textureType;
@synthesize pixelFormat = _pixelFormat;
@synthesize width = _width;
@synthesize height = _height;
@synthesize depth = _depth;
@synthesize mipmapLevelCount = _mipmapLevelCount;
@synthesize sampleCount = _sampleCount;
@synthesize arrayLength = _arrayLength;
@synthesize usage = _usage;
@synthesize iosurface = _iosurface;

- (id<MTLDevice>)device { return _device; }

- (void)replaceRegion:(MTLRegion)region
          mipmapLevel:(NSUInteger)level
            withBytes:(const void *)pixelBytes
          bytesPerRow:(NSUInteger)bytesPerRow {
    (void)level;
    if (!_vkm || !pixelBytes) return;
    eden_vkm_texture_upload(_device->_vkm, _vkm,
                            (uint32_t)region.origin.x, (uint32_t)region.origin.y,
                            (uint32_t)region.size.width, (uint32_t)region.size.height,
                            pixelBytes, bytesPerRow);
    if (_iosurface) {
        IOSurfaceLock(_iosurface, 0, NULL);
        uint8_t *dstBase = (uint8_t *)IOSurfaceGetBaseAddress(_iosurface);
        size_t dstStride = IOSurfaceGetBytesPerRow(_iosurface);
        size_t bpp = MTLPixelFormatBytesPerPixel(_pixelFormat);
        size_t copyBytes = region.size.width * bpp;
        if (dstBase && copyBytes > 0) {
            for (NSUInteger row = 0; row < region.size.height; row++) {
                memcpy(dstBase + (region.origin.y + row) * dstStride + region.origin.x * bpp,
                       (const uint8_t *)pixelBytes + row * bytesPerRow,
                       copyBytes);
            }
        }
        IOSurfaceUnlock(_iosurface, 0, NULL);
    }
}

- (void)getBytes:(void *)pixelBytes
     bytesPerRow:(NSUInteger)bytesPerRow
      fromRegion:(MTLRegion)region
     mipmapLevel:(NSUInteger)level {
    (void)level;
    if (!_vkm || !pixelBytes) return;
    eden_vkm_texture_readback(_device->_vkm, _vkm,
                              (uint32_t)region.origin.x, (uint32_t)region.origin.y,
                              (uint32_t)region.size.width, (uint32_t)region.size.height,
                              pixelBytes, bytesPerRow);
}

- (void)syncToIOSurface {
    if (!_iosurface || !_vkm) return;
    IOSurfaceLock(_iosurface, 0, NULL);
    void *base = IOSurfaceGetBaseAddress(_iosurface);
    size_t stride = IOSurfaceGetBytesPerRow(_iosurface);
    if (base && stride > 0) {
        eden_vkm_texture_readback(_device->_vkm, _vkm,
                                  0, 0, (uint32_t)_width, (uint32_t)_height,
                                  base, stride);
    }
    IOSurfaceUnlock(_iosurface, 0, NULL);
}

- (void)dealloc {
    if (_vkm && _device) eden_vkm_texture_destroy(_device->_vkm, _vkm);
    if (_iosurface) CFRelease(_iosurface);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

/* ------------------------------------------------------------------------- */
/* Sampler / DepthStencil / Heap / Library / Function / ArgumentEncoder      */
/* ------------------------------------------------------------------------- */

@implementation EdenMTLSamplerState
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }
- (void)dealloc {
    if (_vkm && _device) eden_vkm_sampler_destroy(_device->_vkm, _vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLDepthStencilState
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }
- (void)dealloc {
    if (_vkm && _device) eden_vkm_depth_stencil_destroy(_device->_vkm, _vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLHeap
@synthesize label = _label;
@synthesize storageMode = _storageMode;

- (id<MTLDevice>)device { return _device; }
- (NSUInteger)size { return _vkm ? eden_vkm_heap_size(_vkm) : 0; }
- (NSUInteger)usedSize { return _vkm ? eden_vkm_heap_used_size(_vkm) : 0; }

- (id<MTLBuffer>)newBufferWithLength:(NSUInteger)length options:(MTLResourceOptions)options {
    if (!_vkm || length == 0) return nil;
    eden_vkm_buffer_t *b = eden_vkm_heap_new_buffer(_device->_vkm, _vkm, length,
                                                    eden_mtl_storage_mode(options));
    if (!b) return nil;
    EdenMTLBuffer *buf = [[EdenMTLBuffer alloc] init];
    buf->_device = [_device retain];
    buf->_vkm = b;
    buf->_length = length;
    buf->_storageMode = _storageMode;
    return buf;
}

- (id<MTLTexture>)newTextureWithDescriptor:(MTLTextureDescriptor *)descriptor {
    if (!_vkm || !descriptor) return nil;
    eden_vkm_format_t fmt = eden_mtl_to_vkm_format(descriptor.pixelFormat);
    if (fmt == EDEN_VKM_FMT_INVALID) return nil;
    eden_vkm_texture_t *t = eden_vkm_heap_new_texture(_device->_vkm, _vkm,
                                                      (uint32_t)descriptor.width,
                                                      (uint32_t)descriptor.height,
                                                      fmt, (uint32_t)descriptor.usage,
                                                      eden_mtl_storage_mode(descriptor.resourceOptions));
    if (!t) return nil;
    EdenMTLTexture *tex = [[EdenMTLTexture alloc] init];
    tex->_device = [_device retain];
    tex->_vkm = t;
    tex->_textureType = descriptor.textureType;
    tex->_pixelFormat = descriptor.pixelFormat;
    tex->_width = descriptor.width;
    tex->_height = descriptor.height;
    tex->_depth = 1;
    tex->_mipmapLevelCount = 1;
    tex->_sampleCount = 1;
    tex->_arrayLength = 1;
    tex->_usage = descriptor.usage;
    tex->_storageMode = _storageMode;
    return tex;
}

- (void)dealloc {
    if (_vkm && _device) eden_vkm_heap_destroy(_device->_vkm, _vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLArgumentEncoder
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }
- (NSUInteger)encodedLength { return _vkm ? eden_vkm_arg_encoder_encoded_length(_vkm) : 0; }
- (NSUInteger)alignment { return _vkm ? eden_vkm_arg_encoder_alignment(_vkm) : 8; }

- (void)setArgumentBuffer:(id<MTLBuffer>)argumentBuffer offset:(NSUInteger)offset {
    EdenMTLBuffer *b = (EdenMTLBuffer *)argumentBuffer;
    eden_vkm_arg_encoder_set_arg_buffer(_vkm, b ? b->_vkm : NULL, offset);
}
- (void)setBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)offset atIndex:(NSUInteger)index {
    EdenMTLBuffer *b = (EdenMTLBuffer *)buffer;
    eden_vkm_arg_encoder_set_buffer(_vkm, b ? b->_vkm : NULL, offset, index);
}
- (void)setTexture:(id<MTLTexture>)texture atIndex:(NSUInteger)index {
    EdenMTLTexture *t = (EdenMTLTexture *)texture;
    eden_vkm_arg_encoder_set_texture(_vkm, t ? t->_vkm : NULL, index);
}
- (void)setSamplerState:(id<MTLSamplerState>)sampler atIndex:(NSUInteger)index {
    EdenMTLSamplerState *s = (EdenMTLSamplerState *)sampler;
    eden_vkm_arg_encoder_set_sampler(_vkm, s ? s->_vkm : NULL, index);
}
- (void *)constantDataAtIndex:(NSUInteger)index {
    return eden_vkm_arg_encoder_constant_data(_vkm, index);
}

- (void)dealloc {
    if (_vkm) eden_vkm_arg_encoder_destroy(_vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLFunction
@synthesize name = _name;
- (id<MTLDevice>)device { return _device; }
- (MTLFunctionType)functionType {
    if (!_vkm) return MTLFunctionTypeVertex;
    switch (eden_vkm_function_stage(_vkm)) {
        case EDEN_VKM_STAGE_FRAGMENT: return MTLFunctionTypeFragment;
        case EDEN_VKM_STAGE_COMPUTE:  return MTLFunctionTypeKernel;
        case EDEN_VKM_STAGE_VERTEX:
        default:                      return MTLFunctionTypeVertex;
    }
}
- (id<MTLArgumentEncoder>)newArgumentEncoderWithBufferIndex:(NSUInteger)bufferIndex {
    if (!_vkm) return nil;
    eden_vkm_arg_encoder_t *e = eden_vkm_arg_encoder_create(_vkm, bufferIndex);
    if (!e) return nil;
    EdenMTLArgumentEncoder *enc = [[EdenMTLArgumentEncoder alloc] init];
    enc->_device = [_device retain];
    enc->_vkm = e;
    return enc;
}
- (void)dealloc {
    if (_vkm) eden_vkm_function_destroy(_vkm);
    [_name release];
    [_library release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLLibrary
- (id<MTLDevice>)device { return _device; }
- (NSArray<NSString *> *)functionNames {
    NSMutableArray *arr = [NSMutableArray array];
    if (_vkm) {
        size_t n = eden_vkm_library_function_count(_vkm);
        for (size_t i = 0; i < n; i++) {
            const char *s = eden_vkm_library_function_name_at(_vkm, i);
            if (s) [arr addObject:[NSString stringWithUTF8String:s]];
        }
    }
    return arr;
}
- (id<MTLFunction>)newFunctionWithName:(NSString *)functionName {
    if (!_vkm || !functionName) return nil;
    char err[256] = {0};
    eden_vkm_function_t *fn = eden_vkm_library_new_function(_vkm, [functionName UTF8String],
                                                            err, sizeof(err));
    if (!fn) return nil;
    EdenMTLFunction *f = [[EdenMTLFunction alloc] init];
    f->_device = [_device retain];
    f->_library = [self retain];
    f->_vkm = fn;
    f->_name = [functionName copy];
    return f;
}
- (id<MTLFunction>)newFunctionWithName:(NSString *)name
                        constantValues:(MTLFunctionConstantValues *)constantValues
                                 error:(NSError **)error {
    (void)constantValues;
    id<MTLFunction> fn = [self newFunctionWithName:name];
    if (!fn && error) {
        *error = eden_mtl_error(11, "function not found in library");
    }
    return fn;
}
- (void)newFunctionWithName:(NSString *)name
             constantValues:(MTLFunctionConstantValues *)constantValues
          completionHandler:(void (^)(id<MTLFunction>, NSError *))completionHandler {
    NSError *err = nil;
    id<MTLFunction> fn = [self newFunctionWithName:name constantValues:constantValues error:&err];
    if (completionHandler) {
        completionHandler(fn, err);
    }
    [fn release];
}
- (void)dealloc {
    if (_vkm) eden_vkm_library_destroy(_vkm);
    [_device release];
    [super dealloc];
}
@end

/* ------------------------------------------------------------------------- */
/* Pipelines                                                                 */
/* ------------------------------------------------------------------------- */

@implementation EdenMTLRenderPipelineState
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }
- (void)dealloc {
    if (_vkm) eden_vkm_render_pipeline_destroy(_vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLComputePipelineState
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }
- (NSUInteger)maxTotalThreadsPerThreadgroup {
    return _vkm ? eden_vkm_compute_pipeline_max_threads(_vkm) : 256;
}
- (NSUInteger)threadExecutionWidth { return 32; }
- (void)dealloc {
    if (_vkm) eden_vkm_compute_pipeline_destroy(_vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

/* ------------------------------------------------------------------------- */
/* Encoders                                                                  */
/* ------------------------------------------------------------------------- */

@implementation EdenMTLRenderCommandEncoder
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }

- (void)setRenderPipelineState:(id<MTLRenderPipelineState>)pipelineState {
    if (_ended || !_vkm) return;
    EdenMTLRenderPipelineState *p = (EdenMTLRenderPipelineState *)pipelineState;
    if (p) {
        [_cmdBuf->_retainedObjects addObject:p];
        eden_vkm_render_enc_set_pipeline(_vkm, p->_vkm);
    }
}

- (void)setDepthStencilState:(id<MTLDepthStencilState>)depthStencilState {
    if (_ended || !_vkm) return;
    EdenMTLDepthStencilState *ds = (EdenMTLDepthStencilState *)depthStencilState;
    if (ds) {
        [_cmdBuf->_retainedObjects addObject:ds];
        eden_vkm_render_enc_set_depth_stencil(_vkm, ds->_vkm);
    }
}

- (void)setViewport:(MTLViewport)vp {
    if (_ended || !_vkm) return;
    eden_vkm_render_enc_set_viewport(_vkm, vp.originX, vp.originY, vp.width, vp.height, vp.znear, vp.zfar);
}

- (void)setScissorRect:(MTLScissorRect)r {
    if (_ended || !_vkm) return;
    eden_vkm_render_enc_set_scissor(_vkm, (uint32_t)r.x, (uint32_t)r.y, (uint32_t)r.width, (uint32_t)r.height);
}

- (void)setVertexBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)offset atIndex:(NSUInteger)index {
    if (_ended || !_vkm) return;
    EdenMTLBuffer *b = (EdenMTLBuffer *)buffer;
    if (b) [_cmdBuf->_retainedObjects addObject:b];
    eden_vkm_render_enc_set_vertex_buffer(_vkm, b ? b->_vkm : NULL, offset, index);
}

- (void)setVertexBytes:(const void *)bytes length:(NSUInteger)length atIndex:(NSUInteger)index {
    if (_ended || !_vkm || !bytes || length == 0) return;
    eden_vkm_render_enc_set_vertex_bytes(_vkm, bytes, length, index);
}

- (void)setFragmentBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)offset atIndex:(NSUInteger)index {
    if (_ended || !_vkm) return;
    EdenMTLBuffer *b = (EdenMTLBuffer *)buffer;
    if (b) [_cmdBuf->_retainedObjects addObject:b];
    eden_vkm_render_enc_set_fragment_buffer(_vkm, b ? b->_vkm : NULL, offset, index);
}

- (void)setFragmentBytes:(const void *)bytes length:(NSUInteger)length atIndex:(NSUInteger)index {
    if (_ended || !_vkm || !bytes || length == 0) return;
    eden_vkm_render_enc_set_fragment_bytes(_vkm, bytes, length, index);
}

- (void)setFragmentTexture:(id<MTLTexture>)texture atIndex:(NSUInteger)index {
    if (_ended || !_vkm) return;
    EdenMTLTexture *t = (EdenMTLTexture *)texture;
    if (t) [_cmdBuf->_retainedObjects addObject:t];
    eden_vkm_render_enc_set_fragment_texture(_vkm, t ? t->_vkm : NULL, index);
}

- (void)setFragmentSamplerState:(id<MTLSamplerState>)sampler atIndex:(NSUInteger)index {
    if (_ended || !_vkm) return;
    EdenMTLSamplerState *s = (EdenMTLSamplerState *)sampler;
    if (s) [_cmdBuf->_retainedObjects addObject:s];
    eden_vkm_render_enc_set_fragment_sampler(_vkm, s ? s->_vkm : NULL, index);
}

- (void)drawPrimitives:(MTLPrimitiveType)primitiveType vertexStart:(NSUInteger)vertexStart vertexCount:(NSUInteger)vertexCount {
    [self drawPrimitives:primitiveType vertexStart:vertexStart vertexCount:vertexCount instanceCount:1];
}

- (void)drawPrimitives:(MTLPrimitiveType)primitiveType vertexStart:(NSUInteger)vertexStart vertexCount:(NSUInteger)vertexCount instanceCount:(NSUInteger)instanceCount {
    if (_ended || !_vkm) return;
    eden_vkm_render_enc_draw(_vkm, (eden_vkm_prim_t)primitiveType, vertexStart, vertexCount, instanceCount);
}

- (void)drawIndexedPrimitives:(MTLPrimitiveType)primitiveType indexCount:(NSUInteger)indexCount indexType:(MTLIndexType)indexType indexBuffer:(id<MTLBuffer>)indexBuffer indexBufferOffset:(NSUInteger)indexBufferOffset {
    [self drawIndexedPrimitives:primitiveType indexCount:indexCount indexType:indexType indexBuffer:indexBuffer indexBufferOffset:indexBufferOffset instanceCount:1];
}

- (void)drawIndexedPrimitives:(MTLPrimitiveType)primitiveType indexCount:(NSUInteger)indexCount indexType:(MTLIndexType)indexType indexBuffer:(id<MTLBuffer>)indexBuffer indexBufferOffset:(NSUInteger)indexBufferOffset instanceCount:(NSUInteger)instanceCount {
    if (_ended || !_vkm || !indexBuffer) return;
    EdenMTLBuffer *b = (EdenMTLBuffer *)indexBuffer;
    [_cmdBuf->_retainedObjects addObject:b];
    eden_vkm_render_enc_draw_indexed(_vkm, (eden_vkm_prim_t)primitiveType, indexCount,
                                     (eden_vkm_index_type_t)indexType, b->_vkm,
                                     indexBufferOffset, instanceCount);
}

- (void)endEncoding {
    if (_ended) return;
    _ended = YES;
    if (_vkm) {
        eden_vkm_render_enc_end(_vkm);
        _vkm = NULL;
    }
}

- (void)dealloc {
    [self endEncoding];
    [_label release];
    [_cmdBuf release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLComputeCommandEncoder
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }

- (void)setComputePipelineState:(id<MTLComputePipelineState>)state {
    if (_ended || !_vkm) return;
    EdenMTLComputePipelineState *p = (EdenMTLComputePipelineState *)state;
    if (p) {
        [_cmdBuf->_retainedObjects addObject:p];
        eden_vkm_compute_enc_set_pipeline(_vkm, p->_vkm);
    }
}

- (void)setBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)offset atIndex:(NSUInteger)index {
    if (_ended || !_vkm) return;
    EdenMTLBuffer *b = (EdenMTLBuffer *)buffer;
    if (b) [_cmdBuf->_retainedObjects addObject:b];
    eden_vkm_compute_enc_set_buffer(_vkm, b ? b->_vkm : NULL, offset, index);
}

- (void)setBytes:(const void *)bytes length:(NSUInteger)length atIndex:(NSUInteger)index {
    if (_ended || !_vkm || !bytes || length == 0) return;
    eden_vkm_compute_enc_set_bytes(_vkm, bytes, length, index);
}

- (void)setTexture:(id<MTLTexture>)texture atIndex:(NSUInteger)index {
    if (_ended || !_vkm) return;
    EdenMTLTexture *t = (EdenMTLTexture *)texture;
    if (t) [_cmdBuf->_retainedObjects addObject:t];
    eden_vkm_compute_enc_set_texture(_vkm, t ? t->_vkm : NULL, index);
}

- (void)dispatchThreadgroups:(MTLSize)grid threadsPerThreadgroup:(MTLSize)tg {
    if (_ended || !_vkm) return;
    eden_vkm_compute_enc_dispatch_threadgroups(_vkm, grid.width, grid.height, grid.depth,
                                               tg.width, tg.height, tg.depth);
}

- (void)dispatchThreads:(MTLSize)grid threadsPerThreadgroup:(MTLSize)tg {
    if (_ended || !_vkm) return;
    eden_vkm_compute_enc_dispatch_threads(_vkm, grid.width, grid.height, grid.depth,
                                          tg.width, tg.height, tg.depth);
}

- (void)endEncoding {
    if (_ended) return;
    _ended = YES;
    if (_vkm) {
        eden_vkm_compute_enc_end(_vkm);
        _vkm = NULL;
    }
}

- (void)dealloc {
    [self endEncoding];
    [_label release];
    [_cmdBuf release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLBlitCommandEncoder
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }

- (void)copyFromBuffer:(id<MTLBuffer>)sourceBuffer
          sourceOffset:(NSUInteger)sourceOffset
              toBuffer:(id<MTLBuffer>)destinationBuffer
     destinationOffset:(NSUInteger)destinationOffset
                  size:(NSUInteger)size {
    if (_ended || !_vkm || !sourceBuffer || !destinationBuffer || size == 0) return;
    EdenMTLBuffer *s = (EdenMTLBuffer *)sourceBuffer;
    EdenMTLBuffer *d = (EdenMTLBuffer *)destinationBuffer;
    [_cmdBuf->_retainedObjects addObject:s];
    [_cmdBuf->_retainedObjects addObject:d];
    eden_vkm_blit_enc_copy_buffer(_vkm, s->_vkm, sourceOffset, d->_vkm, destinationOffset, size);
}

- (void)copyFromTexture:(id<MTLTexture>)sourceTexture
            sourceSlice:(NSUInteger)sourceSlice
            sourceLevel:(NSUInteger)sourceLevel
           sourceOrigin:(MTLOrigin)sourceOrigin
             sourceSize:(MTLSize)sourceSize
              toTexture:(id<MTLTexture>)destinationTexture
       destinationSlice:(NSUInteger)destinationSlice
       destinationLevel:(NSUInteger)destinationLevel
      destinationOrigin:(MTLOrigin)destinationOrigin {
    (void)sourceSlice; (void)sourceLevel; (void)destinationSlice; (void)destinationLevel;
    if (_ended || !_vkm || !sourceTexture || !destinationTexture) return;
    EdenMTLTexture *s = (EdenMTLTexture *)sourceTexture;
    EdenMTLTexture *d = (EdenMTLTexture *)destinationTexture;
    [_cmdBuf->_retainedObjects addObject:s];
    [_cmdBuf->_retainedObjects addObject:d];
    eden_vkm_blit_enc_copy_texture(_vkm, s->_vkm, (uint32_t)sourceOrigin.x, (uint32_t)sourceOrigin.y,
                                   d->_vkm, (uint32_t)destinationOrigin.x, (uint32_t)destinationOrigin.y,
                                   (uint32_t)sourceSize.width, (uint32_t)sourceSize.height);
}

- (void)fillBuffer:(id<MTLBuffer>)buffer range:(NSRange)range value:(uint8_t)value {
    if (_ended || !_vkm || !buffer || range.length == 0) return;
    EdenMTLBuffer *b = (EdenMTLBuffer *)buffer;
    [_cmdBuf->_retainedObjects addObject:b];
    eden_vkm_blit_enc_fill_buffer(_vkm, b->_vkm, range.location, range.length, value);
}

- (void)endEncoding {
    if (_ended) return;
    _ended = YES;
    if (_vkm) {
        eden_vkm_blit_enc_end(_vkm);
        _vkm = NULL;
    }
}

- (void)dealloc {
    [self endEncoding];
    [_label release];
    [_cmdBuf release];
    [_device release];
    [super dealloc];
}
@end

/* ------------------------------------------------------------------------- */
/* CommandBuffer & CommandQueue                                              */
/* ------------------------------------------------------------------------- */

struct EdenCompletedCtx {
    EdenMTLCommandBuffer *cb;
    MTLCommandBufferHandler block;
};

static void eden_vkm_user_completed_trampoline(void *ctx) {
    struct EdenCompletedCtx *c = (struct EdenCompletedCtx *)ctx;
    if (!c) return;
    EdenMTLCommandBuffer *cb = c->cb;
    MTLCommandBufferHandler blk = c->block;
    free(c);

    cb->_status = MTLCommandBufferStatusCompleted;
    if (blk) {
        blk(cb);
        Block_release(blk);
    }

    pthread_mutex_lock(&cb->_cbLock);
    cb->_pendingCallbacks--;
    pthread_cond_broadcast(&cb->_cbCond);
    pthread_mutex_unlock(&cb->_cbLock);
    [cb release];
}

static void eden_vkm_present_trampoline(void *ctx) {
    EdenMTLCommandBuffer *cb = (EdenMTLCommandBuffer *)ctx;
    if (!cb) return;
    cb->_status = MTLCommandBufferStatusCompleted;
    for (id<MTLDrawable> d in cb->_drawablesToPresent) {
        [d present];
    }
    [cb->_drawablesToPresent removeAllObjects];

    pthread_mutex_lock(&cb->_cbLock);
    cb->_pendingCallbacks--;
    pthread_cond_broadcast(&cb->_cbCond);
    pthread_mutex_unlock(&cb->_cbLock);
    [cb release];
}

@implementation EdenMTLCommandBuffer
@synthesize status = _status;
@synthesize error = _error;
@synthesize label = _label;

- (instancetype)init {
    self = [super init];
    if (self) {
        _retainedObjects = [[NSMutableArray alloc] init];
        _drawablesToPresent = [[NSMutableArray alloc] init];
        pthread_mutex_init(&_cbLock, NULL);
        pthread_cond_init(&_cbCond, NULL);
        _pendingCallbacks = 0;
    }
    return self;
}

- (id<MTLDevice>)device { return _device; }

- (id<MTLRenderCommandEncoder>)renderCommandEncoderWithDescriptor:(MTLRenderPassDescriptor *)desc {
    if (!_vkm || !desc) return nil;
    MTLRenderPassColorAttachmentDescriptor *ca = desc.colorAttachments[0];
    MTLRenderPassDepthAttachmentDescriptor *da = desc.depthAttachment;
    EdenMTLTexture *colorTex = (EdenMTLTexture *)ca.texture;
    EdenMTLTexture *depthTex = (EdenMTLTexture *)da.texture;

    eden_vkm_render_pass_desc_t rpd;
    memset(&rpd, 0, sizeof(rpd));
    if (colorTex) {
        [_retainedObjects addObject:colorTex];
        rpd.color_target = colorTex->_vkm;
        rpd.color_load = (eden_vkm_load_action_t)ca.loadAction;
        rpd.color_store = (eden_vkm_store_action_t)ca.storeAction;
        rpd.clear_color[0] = ca.clearColor.red;
        rpd.clear_color[1] = ca.clearColor.green;
        rpd.clear_color[2] = ca.clearColor.blue;
        rpd.clear_color[3] = ca.clearColor.alpha;
    }
    if (depthTex) {
        [_retainedObjects addObject:depthTex];
        rpd.depth_target = depthTex->_vkm;
        rpd.depth_load = (eden_vkm_load_action_t)da.loadAction;
        rpd.depth_store = (eden_vkm_store_action_t)da.storeAction;
        rpd.clear_depth = da.clearDepth;
    }

    char err[256] = {0};
    eden_vkm_render_enc_t *re = eden_vkm_render_enc_begin(_vkm, &rpd, err, sizeof(err));
    if (!re) return nil;
    EdenMTLRenderCommandEncoder *enc = [[[EdenMTLRenderCommandEncoder alloc] init] autorelease];
    enc->_device = [_device retain];
    enc->_cmdBuf = [self retain];
    enc->_vkm = re;
    return enc;
}

- (id<MTLComputeCommandEncoder>)computeCommandEncoder {
    if (!_vkm) return nil;
    eden_vkm_compute_enc_t *ce = eden_vkm_compute_enc_begin(_vkm);
    if (!ce) return nil;
    EdenMTLComputeCommandEncoder *enc = [[[EdenMTLComputeCommandEncoder alloc] init] autorelease];
    enc->_device = [_device retain];
    enc->_cmdBuf = [self retain];
    enc->_vkm = ce;
    return enc;
}

- (id<MTLComputeCommandEncoder>)computeCommandEncoderWithDescriptor:(MTLComputePassDescriptor *)computePassDescriptor {
    (void)computePassDescriptor;
    return [self computeCommandEncoder];
}

- (id<MTLComputeCommandEncoder>)computeCommandEncoderWithDispatchType:(MTLDispatchType)dispatchType {
    (void)dispatchType;
    return [self computeCommandEncoder];
}

- (id<MTLBlitCommandEncoder>)blitCommandEncoder {
    if (!_vkm) return nil;
    eden_vkm_blit_enc_t *be = eden_vkm_blit_enc_begin(_vkm);
    if (!be) return nil;
    EdenMTLBlitCommandEncoder *enc = [[[EdenMTLBlitCommandEncoder alloc] init] autorelease];
    enc->_device = [_device retain];
    enc->_cmdBuf = [self retain];
    enc->_vkm = be;
    return enc;
}

- (id<MTLBlitCommandEncoder>)blitCommandEncoderWithDescriptor:(MTLBlitPassDescriptor *)blitPassDescriptor {
    (void)blitPassDescriptor;
    return [self blitCommandEncoder];
}

- (void)encodeSignalEvent:(id<MTLEvent>)event value:(uint64_t)value {
    if (!event) return;
    if ([event conformsToProtocol:@protocol(MTLSharedEvent)]) {
        id<MTLSharedEvent> se = [(id<MTLSharedEvent>)event retain];
        [self addCompletedHandler:^(id<MTLCommandBuffer> cb) {
            (void)cb;
            se.signaledValue = value;
            [se release];
        }];
    }
}

- (void)encodeWaitForEvent:(id<MTLEvent>)event value:(uint64_t)value {
    (void)event;
    (void)value;
}

- (void)presentDrawable:(id<MTLDrawable>)drawable {
    if (drawable) [_drawablesToPresent addObject:drawable];
}

- (void)addCompletedHandler:(MTLCommandBufferHandler)block {
    if (!_vkm || !block) return;
    struct EdenCompletedCtx *ctx = (struct EdenCompletedCtx *)malloc(sizeof(*ctx));
    if (!ctx) return;
    ctx->cb = [self retain];
    ctx->block = Block_copy(block);
    pthread_mutex_lock(&_cbLock);
    _pendingCallbacks++;
    pthread_mutex_unlock(&_cbLock);
    eden_vkm_cmdbuf_add_completed_handler(_vkm, eden_vkm_user_completed_trampoline, ctx);
}

- (void)commit {
    if (!_vkm) return;
    if ([_drawablesToPresent count] > 0) {
        pthread_mutex_lock(&_cbLock);
        _pendingCallbacks++;
        pthread_mutex_unlock(&_cbLock);
        eden_vkm_cmdbuf_add_completed_handler(_vkm, eden_vkm_present_trampoline, [self retain]);
    }
    _status = MTLCommandBufferStatusCommitted;
    eden_vkm_cmdbuf_commit(_vkm);
}

- (void)waitUntilCompleted {
    if (!_vkm) return;
    eden_vkm_cmdbuf_wait_until_completed(_vkm);
    pthread_mutex_lock(&_cbLock);
    while (_pendingCallbacks > 0) {
        pthread_cond_wait(&_cbCond, &_cbLock);
    }
    pthread_mutex_unlock(&_cbLock);
    _status = MTLCommandBufferStatusCompleted;
}

- (void)dealloc {
    if (_vkm) eden_vkm_cmdbuf_destroy(_vkm);
    pthread_cond_destroy(&_cbCond);
    pthread_mutex_destroy(&_cbLock);
    [_drawablesToPresent release];
    [_retainedObjects release];
    [_error release];
    [_label release];
    [_queue release];
    [_device release];
    [super dealloc];
}
@end

@implementation EdenMTLCommandQueue
@synthesize label = _label;
- (id<MTLDevice>)device { return _device; }

- (id<MTLCommandBuffer>)commandBuffer {
    if (!_vkm) return nil;
    eden_vkm_cmd_buf_t *cb = eden_vkm_cmdbuf_create(_vkm);
    if (!cb) return nil;
    EdenMTLCommandBuffer *buf = [[[EdenMTLCommandBuffer alloc] init] autorelease];
    buf->_device = [_device retain];
    buf->_queue = [self retain];
    buf->_vkm = cb;
    buf->_status = MTLCommandBufferStatusNotEnqueued;
    return buf;
}

- (void)dealloc {
    if (_vkm) eden_vkm_queue_destroy(_vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

/* ------------------------------------------------------------------------- */
/* Device                                                                    */
/* ------------------------------------------------------------------------- */

@implementation EdenMTLDevice

- (instancetype)initWithVKM:(eden_vkm_device_t *)vkm {
    self = [super init];
    if (self) {
        _vkm = vkm;
        eden_vkm_device_get_info(_vkm, &_info);
        _name = [[NSString alloc] initWithUTF8String:_info.device_name[0]
                    ? _info.device_name : "EdenOS Vulkan 1.3 (Indium)"];
    }
    return self;
}

- (NSString *)name { return _name; }
- (uint64_t)registryID { return ((uint64_t)_info.vendor_id << 32) | (uint64_t)_info.device_id; }
- (MTLSize)maxThreadsPerThreadgroup {
    return MTLSizeMake(_info.max_workgroup_size[0] ? _info.max_workgroup_size[0] : 256,
                       _info.max_workgroup_size[1] ? _info.max_workgroup_size[1] : 256,
                       _info.max_workgroup_size[2] ? _info.max_workgroup_size[2] : 64);
}
- (BOOL)isLowPower { return NO; }
- (BOOL)isHeadless { return NO; }
- (BOOL)hasUnifiedMemory { return YES; }

- (id<MTLCommandQueue>)newCommandQueue {
    eden_vkm_cmd_queue_t *q = eden_vkm_queue_create(_vkm);
    if (!q) return nil;
    EdenMTLCommandQueue *queue = [[EdenMTLCommandQueue alloc] init];
    queue->_device = [self retain];
    queue->_vkm = q;
    return queue;
}

- (id<MTLBuffer>)newBufferWithLength:(NSUInteger)length options:(MTLResourceOptions)options {
    if (length == 0) return nil;
    eden_vkm_buffer_t *b = eden_vkm_buffer_create(_vkm, length, NULL, eden_mtl_storage_mode(options));
    if (!b) return nil;
    EdenMTLBuffer *buf = [[EdenMTLBuffer alloc] init];
    buf->_device = [self retain];
    buf->_vkm = b;
    buf->_length = length;
    buf->_storageMode = (MTLStorageMode)((options >> 4) & 0xF);
    return buf;
}

- (id<MTLBuffer>)newBufferWithBytes:(const void *)pointer length:(NSUInteger)length options:(MTLResourceOptions)options {
    if (!pointer || length == 0) return nil;
    eden_vkm_buffer_t *b = eden_vkm_buffer_create(_vkm, length, pointer, eden_mtl_storage_mode(options));
    if (!b) return nil;
    EdenMTLBuffer *buf = [[EdenMTLBuffer alloc] init];
    buf->_device = [self retain];
    buf->_vkm = b;
    buf->_length = length;
    buf->_storageMode = (MTLStorageMode)((options >> 4) & 0xF);
    return buf;
}

- (id<MTLTexture>)newTextureWithDescriptor:(MTLTextureDescriptor *)descriptor {
    return [self newTextureWithDescriptor:descriptor iosurface:NULL plane:0];
}

- (id<MTLTexture>)newTextureWithDescriptor:(MTLTextureDescriptor *)descriptor
                                 iosurface:(IOSurfaceRef)iosurface
                                     plane:(NSUInteger)plane {
    (void)plane;
    if (!descriptor) return nil;
    eden_vkm_format_t fmt = eden_mtl_to_vkm_format(descriptor.pixelFormat);
    if (fmt == EDEN_VKM_FMT_INVALID) return nil;

    void *extPtr = NULL;
    size_t extStride = 0;
    if (iosurface) {
        extPtr = IOSurfaceGetBaseAddress(iosurface);
        extStride = IOSurfaceGetBytesPerRow(iosurface);
    }

    eden_vkm_texture_t *t = eden_vkm_texture_create(_vkm,
                                                    (uint32_t)descriptor.width,
                                                    (uint32_t)descriptor.height,
                                                    fmt, (uint32_t)descriptor.usage,
                                                    eden_mtl_storage_mode(descriptor.resourceOptions),
                                                    extPtr, extStride);
    if (!t) return nil;
    EdenMTLTexture *tex = [[EdenMTLTexture alloc] init];
    tex->_device = [self retain];
    tex->_vkm = t;
    tex->_textureType = descriptor.textureType;
    tex->_pixelFormat = descriptor.pixelFormat;
    tex->_width = descriptor.width;
    tex->_height = descriptor.height;
    tex->_depth = descriptor.depth ? descriptor.depth : 1;
    tex->_mipmapLevelCount = descriptor.mipmapLevelCount ? descriptor.mipmapLevelCount : 1;
    tex->_sampleCount = descriptor.sampleCount ? descriptor.sampleCount : 1;
    tex->_arrayLength = descriptor.arrayLength ? descriptor.arrayLength : 1;
    tex->_usage = descriptor.usage;
    tex->_storageMode = descriptor.storageMode;
    if (iosurface) {
        CFRetain(iosurface);
        tex->_iosurface = iosurface;
    }
    return tex;
}

- (id<MTLSamplerState>)newSamplerStateWithDescriptor:(MTLSamplerDescriptor *)descriptor {
    if (!descriptor) return nil;
    eden_vkm_sampler_t *s = eden_vkm_sampler_create(_vkm,
                                                    descriptor.minFilter == MTLSamplerMinMagFilterLinear,
                                                    descriptor.magFilter == MTLSamplerMinMagFilterLinear,
                                                    descriptor.sAddressMode == MTLSamplerAddressModeClampToEdge,
                                                    descriptor.tAddressMode == MTLSamplerAddressModeClampToEdge,
                                                    descriptor.normalizedCoordinates ? 1 : 0);
    if (!s) return nil;
    EdenMTLSamplerState *samp = [[EdenMTLSamplerState alloc] init];
    samp->_device = [self retain];
    samp->_vkm = s;
    return samp;
}

- (id<MTLDepthStencilState>)newDepthStencilStateWithDescriptor:(MTLDepthStencilDescriptor *)descriptor {
    if (!descriptor) return nil;
    eden_vkm_depth_stencil_t *ds = eden_vkm_depth_stencil_create(
        _vkm, (eden_vkm_compare_fn_t)descriptor.depthCompareFunction,
        descriptor.depthWriteEnabled ? 1 : 0);
    if (!ds) return nil;
    EdenMTLDepthStencilState *st = [[EdenMTLDepthStencilState alloc] init];
    st->_device = [self retain];
    st->_vkm = ds;
    st->_label = [descriptor.label copy];
    return st;
}

- (id<MTLHeap>)newHeapWithDescriptor:(MTLHeapDescriptor *)descriptor {
    if (!descriptor || descriptor.size == 0) return nil;
    eden_vkm_storage_mode_t sm = (descriptor.storageMode == MTLStorageModePrivate)
        ? EDEN_VKM_STORAGE_PRIVATE : EDEN_VKM_STORAGE_SHARED;
    eden_vkm_heap_t *h = eden_vkm_heap_create(_vkm, descriptor.size, sm);
    if (!h) return nil;
    EdenMTLHeap *heap = [[EdenMTLHeap alloc] init];
    heap->_device = [self retain];
    heap->_vkm = h;
    heap->_storageMode = descriptor.storageMode;
    return heap;
}

- (id<MTLLibrary>)newDefaultLibrary {
    NSString *path = [[NSBundle mainBundle] pathForResource:@"default" ofType:@"metallib"];
    if (!path) {
        char exe[1024];
        uint32_t sz = sizeof(exe);
        if (_NSGetExecutablePath(exe, &sz) == 0) {
            NSString *dir = [[NSString stringWithUTF8String:exe] stringByDeletingLastPathComponent];
            NSString *cand = [dir stringByAppendingPathComponent:@"default.metallib"];
            if ([[NSFileManager defaultManager] fileExistsAtPath:cand]) {
                path = cand;
            }
        }
    }
    if (!path) return nil;
    return [self newLibraryWithFile:path error:NULL];
}

- (id<MTLLibrary>)newLibraryWithSource:(NSString *)source
                               options:(MTLCompileOptions *)options
                                 error:(NSError **)error {
    (void)options;
    if (!source) {
        if (error) *error = eden_mtl_error(1, "nil MSL source");
        return nil;
    }
    char err[1024] = {0};
    eden_vkm_library_t *lib = eden_vkm_library_create_from_source(_vkm, [source UTF8String],
                                                                  err, sizeof(err));
    if (!lib) {
        if (error) *error = eden_mtl_error(2, err);
        return nil;
    }
    EdenMTLLibrary *m = [[EdenMTLLibrary alloc] init];
    m->_device = [self retain];
    m->_vkm = lib;
    return m;
}

- (id<MTLLibrary>)newLibraryWithBytes:(const void *)bytes length:(size_t)len error:(NSError **)error {
    if (!bytes || len < 4) {
        if (error) *error = eden_mtl_error(3, "empty library data");
        return nil;
    }
    char err[1024] = {0};
    const uint8_t *p = (const uint8_t *)bytes;
    eden_vkm_library_t *lib = NULL;
    if (p[0] == 'M' && p[1] == 'T' && p[2] == 'L' && p[3] == 'B') {
        lib = eden_vkm_library_create_from_metallib(_vkm, bytes, len, err, sizeof(err));
    } else {
        char *str = (char *)malloc(len + 1);
        if (str) {
            memcpy(str, bytes, len);
            str[len] = '\0';
            lib = eden_vkm_library_create_from_source(_vkm, str, err, sizeof(err));
            free(str);
        }
    }
    if (!lib) {
        if (error) *error = eden_mtl_error(4, err);
        return nil;
    }
    EdenMTLLibrary *m = [[EdenMTLLibrary alloc] init];
    m->_device = [self retain];
    m->_vkm = lib;
    return m;
}

- (id<MTLLibrary>)newLibraryWithData:(dispatch_data_t)data error:(NSError **)error {
    if (!data) {
        if (error) *error = eden_mtl_error(3, "nil dispatch_data");
        return nil;
    }
    size_t total = dispatch_data_get_size(data);
    if (total < 4) {
        if (error) *error = eden_mtl_error(3, "library data too short");
        return nil;
    }
    uint8_t *buf = (uint8_t *)malloc(total);
    if (!buf) {
        if (error) *error = eden_mtl_error(5, "out of memory");
        return nil;
    }
    dispatch_data_apply(data, ^bool(dispatch_data_t region, size_t offset, const void *buffer, size_t size) {
        (void)region;
        memcpy(buf + offset, buffer, size);
        return true;
    });
    id<MTLLibrary> res = [self newLibraryWithBytes:buf length:total error:error];
    free(buf);
    return res;
}

- (id<MTLLibrary>)newLibraryWithFile:(NSString *)filepath error:(NSError **)error {
    if (!filepath) {
        if (error) *error = eden_mtl_error(6, "nil filepath");
        return nil;
    }
    NSData *d = [NSData dataWithContentsOfFile:filepath options:0 error:error];
    if (!d) return nil;
    return [self newLibraryWithBytes:[d bytes] length:[d length] error:error];
}

- (id<MTLLibrary>)newLibraryWithURL:(NSURL *)url error:(NSError **)error {
    if (!url) {
        if (error) *error = eden_mtl_error(6, "nil URL");
        return nil;
    }
    return [self newLibraryWithFile:[url path] error:error];
}

- (id<MTLRenderPipelineState>)newRenderPipelineStateWithDescriptor:(MTLRenderPipelineDescriptor *)descriptor
                                                             error:(NSError **)error {
    if (!descriptor || !descriptor.vertexFunction) {
        if (error) *error = eden_mtl_error(7, "missing vertexFunction");
        return nil;
    }
    EdenMTLFunction *vs = (EdenMTLFunction *)descriptor.vertexFunction;
    EdenMTLFunction *fs = (EdenMTLFunction *)descriptor.fragmentFunction;

    eden_vkm_render_pipe_desc_t rpd;
    memset(&rpd, 0, sizeof(rpd));
    rpd.vs_fn = vs->_vkm;
    rpd.fs_fn = fs ? fs->_vkm : NULL;
    MTLRenderPipelineColorAttachmentDescriptor *ca0 = descriptor.colorAttachments[0];
    rpd.color_fmt = eden_mtl_to_vkm_format(ca0.pixelFormat);
    rpd.depth_fmt = eden_mtl_to_vkm_format(descriptor.depthAttachmentPixelFormat);
    rpd.blend_enable = ca0.blendingEnabled ? 1 : 0;

    eden_vkm_vertex_attr_t attrs[EDEN_VKM_MAX_VERT_ATTRS];
    eden_vkm_vertex_layout_t layouts[EDEN_VKM_MAX_VERT_BUFS];
    uint32_t na = 0, nl = 0;
    MTLVertexDescriptor *vd = descriptor.vertexDescriptor;
    if (vd) {
        for (uint32_t i = 0; i < EDEN_VKM_MAX_VERT_ATTRS; i++) {
            MTLVertexAttributeDescriptor *a = vd.attributes[i];
            if (a && a.format != MTLVertexFormatInvalid) {
                attrs[na].index = i;
                attrs[na].format = (uint32_t)a.format;
                attrs[na].offset = (uint32_t)a.offset;
                attrs[na].buffer_index = (uint32_t)a.bufferIndex;
                na++;
            }
        }
        for (uint32_t i = 0; i < EDEN_VKM_MAX_VERT_BUFS; i++) {
            MTLVertexBufferLayoutDescriptor *l = vd.layouts[i];
            if (l && l.stride > 0) {
                layouts[nl].buffer_index = i;
                layouts[nl].stride = (uint32_t)l.stride;
                layouts[nl].step_function = (uint32_t)l.stepFunction;
                layouts[nl].step_rate = (uint32_t)(l.stepRate ? l.stepRate : 1);
                nl++;
            }
        }
    }
    rpd.attr_count = na;
    rpd.attrs = na ? attrs : NULL;
    rpd.layout_count = nl;
    rpd.layouts = nl ? layouts : NULL;

    char err[512] = {0};
    eden_vkm_render_pipe_t *p = eden_vkm_render_pipeline_create(_vkm, &rpd, err, sizeof(err));
    if (!p) {
        if (error) *error = eden_mtl_error(8, err);
        return nil;
    }
    EdenMTLRenderPipelineState *pso = [[EdenMTLRenderPipelineState alloc] init];
    pso->_device = [self retain];
    pso->_vkm = p;
    pso->_label = [descriptor.label copy];
    return pso;
}

- (id<MTLComputePipelineState>)newComputePipelineStateWithFunction:(id<MTLFunction>)computeFunction
                                                             error:(NSError **)error {
    if (!computeFunction) {
        if (error) *error = eden_mtl_error(9, "missing computeFunction");
        return nil;
    }
    EdenMTLFunction *cs = (EdenMTLFunction *)computeFunction;
    char err[512] = {0};
    eden_vkm_compute_pipe_t *p = eden_vkm_compute_pipeline_create(_vkm, cs->_vkm, err, sizeof(err));
    if (!p) {
        if (error) *error = eden_mtl_error(10, err);
        return nil;
    }
    EdenMTLComputePipelineState *pso = [[EdenMTLComputePipelineState alloc] init];
    pso->_device = [self retain];
    pso->_vkm = p;
    return pso;
}

- (id<MTLComputePipelineState>)newComputePipelineStateWithFunction:(id<MTLFunction>)computeFunction
                                                           options:(MTLPipelineOption)options
                                                        reflection:(MTLComputePipelineReflection **)reflection
                                                             error:(NSError **)error {
    (void)options;
    id<MTLComputePipelineState> pso = [self newComputePipelineStateWithFunction:computeFunction error:error];
    if (pso && reflection) {
        *reflection = [[[MTLComputePipelineReflection alloc] init] autorelease];
    }
    return pso;
}

- (id<MTLComputePipelineState>)newComputePipelineStateWithDescriptor:(MTLComputePipelineDescriptor *)descriptor
                                                             options:(MTLPipelineOption)options
                                                          reflection:(MTLComputePipelineReflection **)reflection
                                                               error:(NSError **)error {
    if (!descriptor || !descriptor.computeFunction) {
        if (error) *error = eden_mtl_error(9, "missing computeFunction in descriptor");
        return nil;
    }
    id<MTLComputePipelineState> pso = [self newComputePipelineStateWithFunction:descriptor.computeFunction
                                                                        options:options
                                                                     reflection:reflection
                                                                          error:error];
    if (pso && descriptor.label) {
        ((EdenMTLComputePipelineState *)pso)->_label = [descriptor.label copy];
    }
    return pso;
}

- (void)newComputePipelineStateWithDescriptor:(MTLComputePipelineDescriptor *)descriptor
                                      options:(MTLPipelineOption)options
                            completionHandler:(void (^)(id<MTLComputePipelineState>, MTLComputePipelineReflection *, NSError *))completionHandler {
    NSError *err = nil;
    MTLComputePipelineReflection *refl = nil;
    id<MTLComputePipelineState> pso = [self newComputePipelineStateWithDescriptor:descriptor
                                                                          options:options
                                                                       reflection:&refl
                                                                            error:&err];
    if (completionHandler) {
        completionHandler(pso, refl, err);
    }
    [pso release];
}

- (id<MTLArgumentEncoder>)newArgumentEncoderWithArguments:(NSArray<MTLArgumentDescriptor *> *)arguments {
    return _EdenMTLCreateArgumentEncoderWithArguments(self, arguments);
}

- (id<MTLIndirectCommandBuffer>)newIndirectCommandBufferWithDescriptor:(MTLIndirectCommandBufferDescriptor *)descriptor
                                                       maxCommandCount:(NSUInteger)maxCount
                                                               options:(MTLResourceOptions)options {
    return _EdenMTLCreateIndirectCommandBuffer(self, descriptor, maxCount, options);
}

- (id<MTLCounterSampleBuffer>)newCounterSampleBufferWithDescriptor:(MTLCounterSampleBufferDescriptor *)descriptor
                                                             error:(NSError **)error {
    return _EdenMTLCreateCounterSampleBuffer(self, descriptor, error);
}

- (id<MTLEvent>)newEvent {
    return _EdenMTLCreateEvent(self);
}

- (id<MTLSharedEvent>)newSharedEvent {
    return _EdenMTLCreateSharedEvent(self);
}

- (NSArray<id<MTLCounterSet>> *)counterSets {
    id<MTLCounterSet> ts = _EdenMTLCreateTimestampCounterSet();
    NSArray<id<MTLCounterSet>> *arr = [NSArray arrayWithObject:ts];
    [ts release];
    return arr;
}

- (void)dealloc {
    if (_vkm) eden_vkm_device_destroy(_vkm);
    [_name release];
    [super dealloc];
}
@end

/* ------------------------------------------------------------------------- */
/* Global Device Factory                                                     */
/* ------------------------------------------------------------------------- */

static pthread_mutex_t g_device_lock = PTHREAD_MUTEX_INITIALIZER;
static EdenMTLDevice *g_default_device = nil;

id<MTLDevice> MTLCreateSystemDefaultDevice(void) {
    pthread_mutex_lock(&g_device_lock);
    if (!g_default_device) {
        char err[512] = {0};
        eden_vkm_device_t *vkm = eden_vkm_device_create(err, sizeof(err));
        if (vkm) {
            g_default_device = [[EdenMTLDevice alloc] initWithVKM:vkm];
        } else {
            fprintf(stderr, "Metal.framework: MTLCreateSystemDefaultDevice failed: %s\n", err);
        }
    }
    id<MTLDevice> dev = [g_default_device retain];
    pthread_mutex_unlock(&g_device_lock);
    return dev;
}

NSArray<id<MTLDevice>> *MTLCopyAllDevices(void) {
    id<MTLDevice> d = MTLCreateSystemDefaultDevice();
    if (!d) return [[NSArray alloc] init];
    NSArray *arr = [[NSArray alloc] initWithObjects:&d count:1];
    [d release];
    return arr;
}

/* ------------------------------------------------------------------------- */
/* CAMetalLayer: 3-Surface IOSurface Swapchain Ring                          */
/* ------------------------------------------------------------------------- */

#define EDEN_SWAPCHAIN_MAX_SLOTS 3

typedef struct {
    IOSurfaceRef surface;
    EdenMTLTexture *texture;
    BOOL inUse;
} EdenSwapchainSlot;

@interface CAMetalLayer ()
- (void)_retireSlotIndex:(NSUInteger)slotIndex;
@end

@interface EdenCAMetalDrawable : NSObject <CAMetalDrawable> {
@public
    CAMetalLayer *_layer;
    EdenMTLTexture *_texture;
    NSUInteger _slotIndex;
    BOOL _presented;
}
@end

@implementation EdenCAMetalDrawable
- (id<MTLTexture>)texture { return _texture; }
- (CAMetalLayer *)layer { return _layer; }

- (void)present {
    if (_presented) return;
    _presented = YES;
    [_texture syncToIOSurface];
    if (_texture && _texture->_iosurface) {
        _layer.contents = (id)_texture->_iosurface;
    }
    [_layer _retireSlotIndex:_slotIndex];
}

- (void)dealloc {
    if (!_presented && _layer) {
        [_layer _retireSlotIndex:_slotIndex];
    }
    [_texture release];
    [_layer release];
    [super dealloc];
}
@end

@implementation CAMetalLayer {
    id<MTLDevice> _device;
    MTLPixelFormat _pixelFormat;
    BOOL _framebufferOnly;
    CGSize _drawableSize;
    BOOL _presentsWithTransaction;
    NSUInteger _maximumDrawableCount;

    pthread_mutex_t _ringLock;
    pthread_cond_t _ringCond;
    EdenSwapchainSlot _slots[EDEN_SWAPCHAIN_MAX_SLOTS];
    NSUInteger _nextCursor;
    uint32_t _ringWidth;
    uint32_t _ringHeight;
    MTLPixelFormat _ringFormat;
}

@synthesize device = _device;
@synthesize pixelFormat = _pixelFormat;
@synthesize framebufferOnly = _framebufferOnly;
@synthesize drawableSize = _drawableSize;
@synthesize presentsWithTransaction = _presentsWithTransaction;

- (instancetype)init {
    self = [super init];
    if (self) {
        _pixelFormat = MTLPixelFormatBGRA8Unorm;
        _framebufferOnly = YES;
        _maximumDrawableCount = 3;
        pthread_mutex_init(&_ringLock, NULL);
        pthread_cond_init(&_ringCond, NULL);
        memset(_slots, 0, sizeof(_slots));
    }
    return self;
}

- (NSUInteger)maximumDrawableCount {
    return _maximumDrawableCount;
}

- (void)setMaximumDrawableCount:(NSUInteger)count {
    if (count < 2) count = 2;
    if (count > EDEN_SWAPCHAIN_MAX_SLOTS) count = EDEN_SWAPCHAIN_MAX_SLOTS;
    _maximumDrawableCount = count;
}

- (void)_resetRingLocked {
    for (NSUInteger i = 0; i < EDEN_SWAPCHAIN_MAX_SLOTS; i++) {
        [_slots[i].texture release];
        _slots[i].texture = nil;
        if (_slots[i].surface) {
            CFRelease(_slots[i].surface);
            _slots[i].surface = NULL;
        }
        _slots[i].inUse = NO;
    }
    _nextCursor = 0;
}

- (void)_retireSlotIndex:(NSUInteger)slotIndex {
    pthread_mutex_lock(&_ringLock);
    if (slotIndex < EDEN_SWAPCHAIN_MAX_SLOTS) {
        _slots[slotIndex].inUse = NO;
        pthread_cond_signal(&_ringCond);
    }
    pthread_mutex_unlock(&_ringLock);
}

static IOSurfaceRef eden_create_swapchain_iosurface(uint32_t w, uint32_t h, MTLPixelFormat fmt) {
    uint32_t bpp = (uint32_t)MTLPixelFormatBytesPerPixel(fmt);
    if (bpp == 0) bpp = 4;
    uint32_t bpr = ((w * bpp) + 63u) & ~63u;
    uint32_t allocSize = bpr * h;
    uint32_t fourcc = (fmt == MTLPixelFormatRGBA8Unorm || fmt == MTLPixelFormatRGBA8Unorm_sRGB)
        ? 0x52474241u /* 'RGBA' */
        : 0x42475241u /* 'BGRA' */;

    NSDictionary *props = [NSDictionary dictionaryWithObjectsAndKeys:
        [NSNumber numberWithUnsignedInt:w],         (id)kIOSurfaceWidth,
        [NSNumber numberWithUnsignedInt:h],         (id)kIOSurfaceHeight,
        [NSNumber numberWithUnsignedInt:bpp],       (id)kIOSurfaceBytesPerElement,
        [NSNumber numberWithUnsignedInt:bpr],       (id)kIOSurfaceBytesPerRow,
        [NSNumber numberWithUnsignedInt:allocSize], (id)kIOSurfaceAllocSize,
        [NSNumber numberWithUnsignedInt:fourcc],    (id)kIOSurfacePixelFormat,
        nil];
    return IOSurfaceCreate((CFDictionaryRef)props);
}

- (id<CAMetalDrawable>)nextDrawable {
    id<MTLDevice> dev = _device;
    if (!dev) {
        dev = [MTLCreateSystemDefaultDevice() autorelease];
        self.device = dev;
    }
    if (!dev) return nil;

    uint32_t w = (uint32_t)_drawableSize.width;
    uint32_t h = (uint32_t)_drawableSize.height;
    if (w == 0 || h == 0) {
        CGRect b = self.bounds;
        CGFloat scale = self.contentsScale > 0.0 ? self.contentsScale : 1.0;
        w = (uint32_t)(b.size.width * scale);
        h = (uint32_t)(b.size.height * scale);
    }
    if (w == 0) w = 1;
    if (h == 0) h = 1;

    MTLPixelFormat fmt = _pixelFormat ? _pixelFormat : MTLPixelFormatBGRA8Unorm;
    NSUInteger ringCount = _maximumDrawableCount ? _maximumDrawableCount : 3;
    if (ringCount > EDEN_SWAPCHAIN_MAX_SLOTS) ringCount = EDEN_SWAPCHAIN_MAX_SLOTS;

    pthread_mutex_lock(&_ringLock);

    if (_ringWidth != w || _ringHeight != h || _ringFormat != fmt) {
        [self _resetRingLocked];
        _ringWidth = w;
        _ringHeight = h;
        _ringFormat = fmt;
    }

    NSUInteger chosen = NSNotFound;
    while (chosen == NSNotFound) {
        for (NSUInteger i = 0; i < ringCount; i++) {
            NSUInteger idx = (_nextCursor + i) % ringCount;
            if (!_slots[idx].inUse) {
                chosen = idx;
                break;
            }
        }
        if (chosen == NSNotFound) {
            /* Wait for a retired surface via timeline-semaphore completion handler */
            pthread_cond_wait(&_ringCond, &_ringLock);
        }
    }

    if (!_slots[chosen].surface) {
        IOSurfaceRef surf = eden_create_swapchain_iosurface(w, h, fmt);
        if (!surf) {
            pthread_mutex_unlock(&_ringLock);
            return nil;
        }
        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt
                                                                                      width:w
                                                                                     height:h
                                                                                  mipmapped:NO];
        td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        td.storageMode = MTLStorageModeShared;
        td.resourceOptions = MTLResourceStorageModeShared;
        EdenMTLTexture *tex = (EdenMTLTexture *)[dev newTextureWithDescriptor:td iosurface:surf plane:0];
        if (!tex) {
            CFRelease(surf);
            pthread_mutex_unlock(&_ringLock);
            return nil;
        }
        _slots[chosen].surface = surf;
        _slots[chosen].texture = tex;
    }

    _slots[chosen].inUse = YES;
    _nextCursor = (chosen + 1) % ringCount;
    EdenMTLTexture *slotTex = [_slots[chosen].texture retain];

    pthread_mutex_unlock(&_ringLock);

    EdenCAMetalDrawable *drawable = [[[EdenCAMetalDrawable alloc] init] autorelease];
    drawable->_layer = [self retain];
    drawable->_texture = slotTex;
    drawable->_slotIndex = chosen;
    drawable->_presented = NO;
    return drawable;
}

- (void)dealloc {
    pthread_mutex_lock(&_ringLock);
    [self _resetRingLocked];
    pthread_mutex_unlock(&_ringLock);
    pthread_cond_destroy(&_ringCond);
    pthread_mutex_destroy(&_ringLock);
    [_device release];
    [super dealloc];
}
@end
