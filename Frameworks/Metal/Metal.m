/*
 * Metal.m - EdenOS Metal.framework backed by Vulkan 1.x (SwiftShader/Lavapipe)
 *           + Khronos glslang SPIR-V + IOSurface + IOVirtIOGPU transport hooks
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Metal/Metal.h>
#import <CoreFoundation/CoreFoundation.h>
#import <IOSurface/IOSurfaceRef.h>
#import <IOKit/IOKitLib.h>
#import <QuartzCore/CALayer.h>

#include <eden_vkmetal.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static NSError *makeMetalError(NSString *msg) {
    return [NSError errorWithDomain:@"EdenMetalErrorDomain"
                               code:-1
                           userInfo:@{ NSLocalizedDescriptionKey: msg ?: @"Metal error" }];
}

static eden_vkm_format_t mapPixelFormat(MTLPixelFormat fmt) {
    switch (fmt) {
    case MTLPixelFormatRGBA8Unorm:    return EDEN_VKM_FMT_RGBA8_UNORM;
    case MTLPixelFormatRGBA32Float:   return EDEN_VKM_FMT_RGBA32_FLOAT;
    case MTLPixelFormatR32Float:      return EDEN_VKM_FMT_R32_FLOAT;
    case MTLPixelFormatR8Unorm:       return EDEN_VKM_FMT_R8_UNORM;
    case MTLPixelFormatBGRA8Unorm:
    default:                          return EDEN_VKM_FMT_BGRA8_UNORM;
    }
}

static NSUInteger pixelFormatBytesPerPixel(MTLPixelFormat fmt) {
    switch (fmt) {
    case MTLPixelFormatRGBA32Float:   return 16;
    case MTLPixelFormatR8Unorm:       return 1;
    default:                          return 4;
    }
}

static eden_vkm_prim_t mapPrimitiveType(MTLPrimitiveType p) {
    switch (p) {
    case MTLPrimitiveTypePoint:         return EDEN_VKM_PRIM_POINT;
    case MTLPrimitiveTypeLine:          return EDEN_VKM_PRIM_LINE;
    case MTLPrimitiveTypeLineStrip:     return EDEN_VKM_PRIM_LINE_STRIP;
    case MTLPrimitiveTypeTriangleStrip: return EDEN_VKM_PRIM_TRIANGLE_STRIP;
    case MTLPrimitiveTypeTriangle:
    default:                            return EDEN_VKM_PRIM_TRIANGLE;
    }
}

// ============================================================================
// Descriptor Classes
// ============================================================================

@implementation MTLTextureDescriptor
+ (MTLTextureDescriptor *)texture2DDescriptorWithPixelFormat:(MTLPixelFormat)pixelFormat
                                                       width:(NSUInteger)width
                                                      height:(NSUInteger)height
                                                   mipmapped:(BOOL)mipmapped {
    MTLTextureDescriptor *d = [[[MTLTextureDescriptor alloc] init] autorelease];
    d.textureType = MTLTextureType2D;
    d.pixelFormat = pixelFormat;
    d.width = width;
    d.height = height;
    d.depth = 1;
    d.mipmapLevelCount = mipmapped ? 1 : 1;
    d.sampleCount = 1;
    d.arrayLength = 1;
    d.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
    return d;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _textureType = MTLTextureType2D;
        _pixelFormat = MTLPixelFormatBGRA8Unorm;
        _width = 1;
        _height = 1;
        _depth = 1;
        _mipmapLevelCount = 1;
        _sampleCount = 1;
        _arrayLength = 1;
        _usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLTextureDescriptor *c = [[MTLTextureDescriptor allocWithZone:zone] init];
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
- (instancetype)init {
    self = [super init];
    if (self) {
        _fastMathEnabled = YES;
        _languageVersion = 0;
    }
    return self;
}
- (id)copyWithZone:(NSZone *)zone {
    MTLCompileOptions *c = [[MTLCompileOptions allocWithZone:zone] init];
    c.fastMathEnabled = _fastMathEnabled;
    c.languageVersion = _languageVersion;
    return c;
}
@end

@implementation MTLSamplerDescriptor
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
    MTLSamplerDescriptor *c = [[MTLSamplerDescriptor allocWithZone:zone] init];
    c.minFilter = _minFilter;
    c.magFilter = _magFilter;
    c.sAddressMode = _sAddressMode;
    c.tAddressMode = _tAddressMode;
    c.rAddressMode = _rAddressMode;
    c.normalizedCoordinates = _normalizedCoordinates;
    return c;
}
@end

@implementation MTLRenderPassAttachmentDescriptor
- (instancetype)init {
    self = [super init];
    if (self) {
        _loadAction = MTLLoadActionDontCare;
        _storeAction = MTLStoreActionStore;
    }
    return self;
}
- (void)dealloc {
    [_texture release];
    [super dealloc];
}
@end

@implementation MTLRenderPassColorAttachmentDescriptor
- (instancetype)init {
    self = [super init];
    if (self) {
        _clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    }
    return self;
}
@end

@implementation MTLRenderPassColorAttachmentDescriptorArray {
    MTLRenderPassColorAttachmentDescriptor *_slots[8];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < 8; i++)
            _slots[i] = [[MTLRenderPassColorAttachmentDescriptor alloc] init];
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < 8; i++)
        [_slots[i] release];
    [super dealloc];
}
- (MTLRenderPassColorAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)idx {
    return (idx < 8) ? _slots[idx] : nil;
}
- (void)setObject:(MTLRenderPassColorAttachmentDescriptor *)att atIndexedSubscript:(NSUInteger)idx {
    if (idx < 8 && att != _slots[idx]) {
        [_slots[idx] release];
        _slots[idx] = [att retain];
    }
}
@end

@implementation MTLRenderPassDescriptor
+ (MTLRenderPassDescriptor *)renderPassDescriptor {
    return [[[MTLRenderPassDescriptor alloc] init] autorelease];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        _colorAttachments = [[MTLRenderPassColorAttachmentDescriptorArray alloc] init];
    }
    return self;
}
- (void)dealloc {
    [_colorAttachments release];
    [super dealloc];
}
@end

@implementation MTLRenderPipelineColorAttachmentDescriptor
- (instancetype)init {
    self = [super init];
    if (self) {
        _pixelFormat = MTLPixelFormatBGRA8Unorm;
        _blendingEnabled = NO;
    }
    return self;
}
- (id)copyWithZone:(NSZone *)zone {
    MTLRenderPipelineColorAttachmentDescriptor *c =
        [[MTLRenderPipelineColorAttachmentDescriptor allocWithZone:zone] init];
    c.pixelFormat = _pixelFormat;
    c.blendingEnabled = _blendingEnabled;
    return c;
}
@end

@implementation MTLRenderPipelineColorAttachmentDescriptorArray {
    MTLRenderPipelineColorAttachmentDescriptor *_slots[8];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < 8; i++)
            _slots[i] = [[MTLRenderPipelineColorAttachmentDescriptor alloc] init];
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < 8; i++)
        [_slots[i] release];
    [super dealloc];
}
- (MTLRenderPipelineColorAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)idx {
    return (idx < 8) ? _slots[idx] : nil;
}
- (void)setObject:(MTLRenderPipelineColorAttachmentDescriptor *)att atIndexedSubscript:(NSUInteger)idx {
    if (idx < 8 && att != _slots[idx]) {
        [_slots[idx] release];
        _slots[idx] = [att retain];
    }
}
@end

@implementation MTLRenderPipelineDescriptor
- (instancetype)init {
    self = [super init];
    if (self) {
        _colorAttachments = [[MTLRenderPipelineColorAttachmentDescriptorArray alloc] init];
        _sampleCount = 1;
    }
    return self;
}
- (void)dealloc {
    [_label release];
    [_vertexFunction release];
    [_fragmentFunction release];
    [_colorAttachments release];
    [super dealloc];
}
- (id)copyWithZone:(NSZone *)zone {
    MTLRenderPipelineDescriptor *c = [[MTLRenderPipelineDescriptor allocWithZone:zone] init];
    c.label = _label;
    c.vertexFunction = _vertexFunction;
    c.fragmentFunction = _fragmentFunction;
    c.depthAttachmentPixelFormat = _depthAttachmentPixelFormat;
    c.sampleCount = _sampleCount;
    for (int i = 0; i < 8; i++) {
        c.colorAttachments[i].pixelFormat = _colorAttachments[i].pixelFormat;
        c.colorAttachments[i].blendingEnabled = _colorAttachments[i].blendingEnabled;
    }
    return c;
}
@end

// ============================================================================
// Forward declarations for internal concrete classes
// ============================================================================

@class EdenMTLDevice;
@class EdenMTLBuffer;
@class EdenMTLTexture;
@class EdenMTLSamplerState;
@class EdenMTLLibrary;
@class EdenMTLFunction;
@class EdenMTLRenderPipelineState;
@class EdenMTLComputePipelineState;
@class EdenMTLCommandQueue;
@class EdenMTLCommandBuffer;

// ============================================================================
// EdenMTLDevice
// ============================================================================

@interface EdenMTLDevice : NSObject <MTLDevice> {
    eden_vkm_device_t *_vkm;
    NSString *_name;
    uint64_t _registryID;
    MTLSize _maxThreads;
    BOOL _virgl3DAvailable;
    uint32_t _virglCapsets;
}
@property (readonly) eden_vkm_device_t *vkmDevice;
@property (readonly) BOOL virgl3DAvailable;
@end

// ============================================================================
// EdenMTLBuffer
// ============================================================================

@interface EdenMTLBuffer : NSObject <MTLBuffer> {
    EdenMTLDevice *_device;
    eden_vkm_buffer_t *_vkmBuf;
    NSUInteger _length;
    MTLStorageMode _storageMode;
    NSString *_label;
}
@property (readonly) eden_vkm_buffer_t *vkmBuf;
- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                        length:(NSUInteger)length
                         bytes:(const void *)bytes
                       options:(MTLResourceOptions)options;
@end

@implementation EdenMTLBuffer
@synthesize device = _device, length = _length, storageMode = _storageMode, label = _label, vkmBuf = _vkmBuf;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                        length:(NSUInteger)length
                         bytes:(const void *)bytes
                       options:(MTLResourceOptions)options {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _length = length;
        _storageMode = (MTLStorageMode)((options >> 4) & 0xF);
        _vkmBuf = eden_vkm_buffer_create(dev.vkmDevice, length, bytes);
        if (!_vkmBuf) {
            [self release];
            return nil;
        }
    }
    return self;
}

- (void)dealloc {
    if (_vkmBuf && _device && _device.vkmDevice)
        eden_vkm_buffer_destroy(_device.vkmDevice, _vkmBuf);
    [_label release];
    [_device release];
    [super dealloc];
}

- (void *)contents {
    return eden_vkm_buffer_contents(_vkmBuf);
}

- (void)didModifyRange:(NSRange)range {
    (void)range;
}
@end

// ============================================================================
// EdenMTLTexture (Vulkan VkImage + optional IOSurfaceRef backing)
// ============================================================================

@interface EdenMTLTexture : NSObject <MTLTexture> {
    EdenMTLDevice *_device;
    eden_vkm_texture_t *_vkmTex;
    MTLTextureType _textureType;
    MTLPixelFormat _pixelFormat;
    NSUInteger _width;
    NSUInteger _height;
    NSUInteger _depth;
    NSUInteger _mipmapLevelCount;
    NSUInteger _arrayLength;
    MTLTextureUsage _usage;
    MTLStorageMode _storageMode;
    NSString *_label;
    IOSurfaceRef _iosurface;
    NSUInteger _iosurfacePlane;
    void *_shadowPixels;
    size_t _shadowStride;
}
@property (readonly) eden_vkm_texture_t *vkmTex;
- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                    descriptor:(MTLTextureDescriptor *)desc
                     iosurface:(IOSurfaceRef)surface
                         plane:(NSUInteger)plane;
@end

@implementation EdenMTLTexture
@synthesize device = _device, textureType = _textureType, pixelFormat = _pixelFormat,
            width = _width, height = _height, depth = _depth,
            mipmapLevelCount = _mipmapLevelCount, arrayLength = _arrayLength,
            usage = _usage, storageMode = _storageMode, label = _label,
            iosurface = _iosurface, iosurfacePlane = _iosurfacePlane, vkmTex = _vkmTex;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                    descriptor:(MTLTextureDescriptor *)desc
                     iosurface:(IOSurfaceRef)surface
                         plane:(NSUInteger)plane {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _textureType = desc.textureType;
        _pixelFormat = desc.pixelFormat;
        _width = desc.width;
        _height = desc.height;
        _depth = desc.depth;
        _mipmapLevelCount = desc.mipmapLevelCount;
        _arrayLength = desc.arrayLength;
        _usage = desc.usage;
        _storageMode = desc.storageMode;
        _iosurfacePlane = plane;

        void *extPtr = NULL;
        size_t extStride = 0;

        if (surface) {
            _iosurface = (IOSurfaceRef)CFRetain(surface);
            IOSurfaceLock(_iosurface, 0, NULL);
            extPtr = IOSurfaceGetBaseAddress(_iosurface);
            extStride = IOSurfaceGetBytesPerRow(_iosurface);
            IOSurfaceUnlock(_iosurface, 0, NULL);
            if (_width == 0) _width = IOSurfaceGetWidth(_iosurface);
            if (_height == 0) _height = IOSurfaceGetHeight(_iosurface);
        } else {
            NSUInteger bpp = pixelFormatBytesPerPixel(_pixelFormat);
            _shadowStride = _width * bpp;
            _shadowPixels = calloc(_height, _shadowStride);
            extPtr = _shadowPixels;
            extStride = _shadowStride;
        }

        _vkmTex = eden_vkm_texture_create(dev.vkmDevice,
                                          (uint32_t)_width,
                                          (uint32_t)_height,
                                          mapPixelFormat(_pixelFormat),
                                          extPtr, extStride);
        if (!_vkmTex) {
            [self release];
            return nil;
        }
    }
    return self;
}

- (void)dealloc {
    if (_vkmTex && _device && _device.vkmDevice)
        eden_vkm_texture_destroy(_device.vkmDevice, _vkmTex);
    if (_iosurface)
        CFRelease(_iosurface);
    if (_shadowPixels)
        free(_shadowPixels);
    [_label release];
    [_device release];
    [super dealloc];
}

- (void)replaceRegion:(MTLRegion)region
          mipmapLevel:(NSUInteger)level
            withBytes:(const void *)pixelBytes
          bytesPerRow:(NSUInteger)bytesPerRow {
    (void)level;
    if (!pixelBytes || !_vkmTex) return;
    eden_vkm_texture_upload(_device.vkmDevice, _vkmTex,
                            (uint32_t)region.origin.x, (uint32_t)region.origin.y,
                            (uint32_t)region.size.width, (uint32_t)region.size.height,
                            pixelBytes, bytesPerRow);
}

- (void)getBytes:(void *)pixelBytes
     bytesPerRow:(NSUInteger)bytesPerRow
      fromRegion:(MTLRegion)region
     mipmapLevel:(NSUInteger)level {
    (void)level;
    if (!pixelBytes || !_vkmTex) return;
    eden_vkm_texture_readback(_device.vkmDevice, _vkmTex,
                              (uint32_t)region.origin.x, (uint32_t)region.origin.y,
                              (uint32_t)region.size.width, (uint32_t)region.size.height,
                              pixelBytes, bytesPerRow);
}
@end

// ============================================================================
// EdenMTLSamplerState
// ============================================================================

@interface EdenMTLSamplerState : NSObject <MTLSamplerState> {
    EdenMTLDevice *_device;
    eden_vkm_sampler_t *_vkmSamp;
    NSString *_label;
}
@property (readonly) eden_vkm_sampler_t *vkmSamp;
- (instancetype)initWithDevice:(EdenMTLDevice *)dev descriptor:(MTLSamplerDescriptor *)desc;
@end

@implementation EdenMTLSamplerState
@synthesize device = _device, label = _label, vkmSamp = _vkmSamp;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev descriptor:(MTLSamplerDescriptor *)desc {
    self = [super init];
    if (self) {
        _device = [dev retain];
        int linMin = (desc.minFilter == MTLSamplerMinMagFilterLinear) ? 1 : 0;
        int linMag = (desc.magFilter == MTLSamplerMinMagFilterLinear) ? 1 : 0;
        int clampS = (desc.sAddressMode == MTLSamplerAddressModeClampToEdge) ? 1 : 0;
        int clampT = (desc.tAddressMode == MTLSamplerAddressModeClampToEdge) ? 1 : 0;
        _vkmSamp = eden_vkm_sampler_create(dev.vkmDevice, linMin, linMag, clampS, clampT);
        if (!_vkmSamp) {
            [self release];
            return nil;
        }
    }
    return self;
}

- (void)dealloc {
    if (_vkmSamp && _device && _device.vkmDevice)
        eden_vkm_sampler_destroy(_device.vkmDevice, _vkmSamp);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

// ============================================================================
// EdenMTLLibrary & EdenMTLFunction
// ============================================================================

@interface EdenMTLFunction : NSObject <MTLFunction> {
    EdenMTLDevice *_device;
    NSString *_name;
    NSString *_source;
    NSData *_binaryData;
}
@property (readonly) NSString *source;
@property (readonly) NSData *binaryData;
- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                          name:(NSString *)name
                        source:(NSString *)source
                    binaryData:(NSData *)binaryData;
@end

@implementation EdenMTLFunction
@synthesize device = _device, name = _name, source = _source, binaryData = _binaryData;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                          name:(NSString *)name
                        source:(NSString *)source
                    binaryData:(NSData *)binaryData {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _name = [name copy];
        _source = [source copy];
        _binaryData = [binaryData copy];
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [_name release];
    [_source release];
    [_binaryData release];
    [super dealloc];
}
@end

@interface EdenMTLLibrary : NSObject <MTLLibrary> {
    EdenMTLDevice *_device;
    NSString *_source;
    NSData *_binaryData;
}
- (instancetype)initWithDevice:(EdenMTLDevice *)dev source:(NSString *)src binaryData:(NSData *)bin;
@end

@implementation EdenMTLLibrary
@synthesize device = _device;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev source:(NSString *)src binaryData:(NSData *)bin {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _source = [src copy];
        _binaryData = [bin copy];
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [_source release];
    [_binaryData release];
    [super dealloc];
}

- (NSArray<NSString *> *)functionNames {
    return @[];
}

- (nullable id<MTLFunction>)newFunctionWithName:(NSString *)functionName {
    if (!functionName || functionName.length == 0) return nil;
    return [[EdenMTLFunction alloc] initWithDevice:_device
                                              name:functionName
                                            source:_source
                                        binaryData:_binaryData];
}
@end

// ============================================================================
// EdenMTLRenderPipelineState & EdenMTLComputePipelineState
// ============================================================================

@interface EdenMTLRenderPipelineState : NSObject <MTLRenderPipelineState> {
    EdenMTLDevice *_device;
    NSString *_label;
    eden_vkm_render_pipe_t *_vkmPipe;
}
@property (readonly) eden_vkm_render_pipe_t *vkmPipe;
- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                    descriptor:(MTLRenderPipelineDescriptor *)desc
                         error:(NSError **)error;
@end

@implementation EdenMTLRenderPipelineState
@synthesize device = _device, label = _label, vkmPipe = _vkmPipe;

static int compileFunctionToSpirv(EdenMTLFunction *fn, eden_vkm_stage_t stage,
                                  uint32_t **outWords, size_t *outCount,
                                  char *errBuf, size_t errCap) {
    if (fn.binaryData && fn.binaryData.length >= 4) {
        return eden_vkm_load_binary_shader(fn.binaryData.bytes, fn.binaryData.length,
                                           fn.name.UTF8String, stage,
                                           outWords, outCount, errBuf, errCap);
    }
    if (fn.source) {
        return eden_vkm_compile_shader(fn.source.UTF8String, fn.name.UTF8String, stage,
                                       outWords, outCount, errBuf, errCap);
    }
    snprintf(errBuf, errCap, "MTLFunction '%s' has neither source nor binary data",
             fn.name ? fn.name.UTF8String : "");
    return -1;
}

- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                    descriptor:(MTLRenderPipelineDescriptor *)desc
                         error:(NSError **)error {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _label = [desc.label copy];

        EdenMTLFunction *vs = (EdenMTLFunction *)desc.vertexFunction;
        EdenMTLFunction *fs = (EdenMTLFunction *)desc.fragmentFunction;
        if (!vs || !fs) {
            if (error) *error = makeMetalError(@"RenderPipelineDescriptor missing vertex or fragment function");
            [self release];
            return nil;
        }

        uint32_t *vsWords = NULL, *fsWords = NULL;
        size_t vsCount = 0, fsCount = 0;
        char errBuf[1024] = {0};

        if (compileFunctionToSpirv(vs, EDEN_VKM_STAGE_VERTEX, &vsWords, &vsCount, errBuf, sizeof(errBuf)) != 0) {
            if (error) *error = makeMetalError([NSString stringWithUTF8String:errBuf]);
            [self release];
            return nil;
        }
        if (compileFunctionToSpirv(fs, EDEN_VKM_STAGE_FRAGMENT, &fsWords, &fsCount, errBuf, sizeof(errBuf)) != 0) {
            eden_vkm_free_spirv(vsWords);
            if (error) *error = makeMetalError([NSString stringWithUTF8String:errBuf]);
            [self release];
            return nil;
        }

        MTLRenderPipelineColorAttachmentDescriptor *ca0 = desc.colorAttachments[0];
        eden_vkm_format_t cfmt = mapPixelFormat(ca0 ? ca0.pixelFormat : MTLPixelFormatBGRA8Unorm);
        int blend = (ca0 && ca0.isBlendingEnabled) ? 1 : 0;

        _vkmPipe = eden_vkm_render_pipeline_create(dev.vkmDevice,
                                                   vsWords, vsCount,
                                                   fsWords, fsCount,
                                                   cfmt, blend,
                                                   errBuf, sizeof(errBuf));
        eden_vkm_free_spirv(vsWords);
        eden_vkm_free_spirv(fsWords);

        if (!_vkmPipe) {
            if (error) *error = makeMetalError([NSString stringWithUTF8String:errBuf]);
            [self release];
            return nil;
        }
    }
    return self;
}

- (void)dealloc {
    if (_vkmPipe && _device && _device.vkmDevice)
        eden_vkm_render_pipeline_destroy(_device.vkmDevice, _vkmPipe);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

@interface EdenMTLComputePipelineState : NSObject <MTLComputePipelineState> {
    EdenMTLDevice *_device;
    NSString *_label;
    eden_vkm_compute_pipe_t *_vkmPipe;
    NSUInteger _maxThreads;
    NSUInteger _threadWidth;
}
@property (readonly) eden_vkm_compute_pipe_t *vkmPipe;
- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                      function:(id<MTLFunction>)fn
                         error:(NSError **)error;
@end

@implementation EdenMTLComputePipelineState
@synthesize device = _device, label = _label, vkmPipe = _vkmPipe,
            maxTotalThreadsPerThreadgroup = _maxThreads, threadExecutionWidth = _threadWidth;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev
                      function:(id<MTLFunction>)fn
                         error:(NSError **)error {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _label = [fn.name copy];
        _maxThreads = 256;
        _threadWidth = 32;

        EdenMTLFunction *cs = (EdenMTLFunction *)fn;
        if (!cs) {
            if (error) *error = makeMetalError(@"Compute function is nil");
            [self release];
            return nil;
        }

        uint32_t *csWords = NULL;
        size_t csCount = 0;
        char errBuf[1024] = {0};

        if (compileFunctionToSpirv(cs, EDEN_VKM_STAGE_COMPUTE, &csWords, &csCount, errBuf, sizeof(errBuf)) != 0) {
            if (error) *error = makeMetalError([NSString stringWithUTF8String:errBuf]);
            [self release];
            return nil;
        }

        _vkmPipe = eden_vkm_compute_pipeline_create(dev.vkmDevice, csWords, csCount, errBuf, sizeof(errBuf));
        eden_vkm_free_spirv(csWords);

        if (!_vkmPipe) {
            if (error) *error = makeMetalError([NSString stringWithUTF8String:errBuf]);
            [self release];
            return nil;
        }
    }
    return self;
}

- (void)dealloc {
    if (_vkmPipe && _device && _device.vkmDevice)
        eden_vkm_compute_pipeline_destroy(_device.vkmDevice, _vkmPipe);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

// ============================================================================
// Recorded Command Operations (Render Pass & Compute Dispatch)
// ============================================================================

@interface EdenRecordedRenderPass : NSObject {
@public
    EdenMTLTexture *colorTarget;
    MTLLoadAction loadAction;
    MTLClearColor clearColor;
    BOOL storeResult;
    NSMutableArray *retainedObjects;
    eden_vkm_draw_call_t *draws;
    uint32_t drawCount;
    uint32_t drawCap;
}
- (void)appendDraw:(const eden_vkm_draw_call_t *)dc;
@end

@implementation EdenRecordedRenderPass
- (instancetype)init {
    self = [super init];
    if (self) {
        retainedObjects = [[NSMutableArray alloc] init];
    }
    return self;
}
- (void)appendDraw:(const eden_vkm_draw_call_t *)dc {
    if (drawCount >= drawCap) {
        uint32_t ncap = drawCap ? drawCap * 2 : 8;
        draws = (eden_vkm_draw_call_t *)realloc(draws, ncap * sizeof(eden_vkm_draw_call_t));
        drawCap = ncap;
    }
    draws[drawCount++] = *dc;
}
- (void)dealloc {
    [colorTarget release];
    [retainedObjects release];
    free(draws);
    [super dealloc];
}
@end

@interface EdenRecordedComputeDispatch : NSObject {
@public
    eden_vkm_compute_dispatch_t dispatch;
    NSMutableArray *retainedObjects;
}
@end

@implementation EdenRecordedComputeDispatch
- (instancetype)init {
    self = [super init];
    if (self) {
        memset(&dispatch, 0, sizeof(dispatch));
        retainedObjects = [[NSMutableArray alloc] init];
    }
    return self;
}
- (void)dealloc {
    [retainedObjects release];
    [super dealloc];
}
@end

// ============================================================================
// EdenMTLRenderCommandEncoder
// ============================================================================

@interface EdenMTLRenderCommandEncoder : NSObject <MTLRenderCommandEncoder> {
    EdenMTLDevice *_device;
    NSString *_label;
    EdenRecordedRenderPass *_pass;
    EdenMTLRenderPipelineState *_curPipe;
    eden_vkm_buffer_binding_t _vbufs[EDEN_VKM_MAX_BUFFERS];
    eden_vkm_buffer_binding_t _fbufs[EDEN_VKM_MAX_BUFFERS];
    eden_vkm_texture_binding_t _ftexs[EDEN_VKM_MAX_TEXTURES];
    MTLViewport _viewport;
    BOOL _hasViewport;
}
- (instancetype)initWithDevice:(EdenMTLDevice *)dev pass:(EdenRecordedRenderPass *)pass;
@end

@implementation EdenMTLRenderCommandEncoder
@synthesize device = _device, label = _label;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev pass:(EdenRecordedRenderPass *)pass {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _pass = [pass retain];
        memset(_vbufs, 0, sizeof(_vbufs));
        memset(_fbufs, 0, sizeof(_fbufs));
        memset(_ftexs, 0, sizeof(_ftexs));
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [_label release];
    [_pass release];
    [_curPipe release];
    [super dealloc];
}

- (void)setRenderPipelineState:(id<MTLRenderPipelineState>)pipelineState {
    if (pipelineState != _curPipe) {
        [_curPipe release];
        _curPipe = [(EdenMTLRenderPipelineState *)pipelineState retain];
        if (_curPipe) [_pass->retainedObjects addObject:_curPipe];
    }
}

- (void)setViewport:(MTLViewport)viewport {
    _viewport = viewport;
    _hasViewport = YES;
}

- (void)setScissorRect:(MTLScissorRect)rect {
    (void)rect;
}

- (void)setVertexBuffer:(nullable id<MTLBuffer>)buffer offset:(NSUInteger)offset atIndex:(NSUInteger)index {
    if (index >= EDEN_VKM_MAX_BUFFERS) return;
    EdenMTLBuffer *b = (EdenMTLBuffer *)buffer;
    _vbufs[index].buffer = b ? b.vkmBuf : NULL;
    _vbufs[index].offset = offset;
    _vbufs[index].length = b ? (b.length - offset) : 0;
    if (b) [_pass->retainedObjects addObject:b];
}

- (void)setVertexBytes:(const void *)bytes length:(NSUInteger)length atIndex:(NSUInteger)index {
    if (!bytes || length == 0 || index >= EDEN_VKM_MAX_BUFFERS) return;
    id<MTLBuffer> tmp = [_device newBufferWithBytes:bytes length:length options:MTLResourceStorageModeShared];
    if (tmp) {
        [self setVertexBuffer:tmp offset:0 atIndex:index];
        [tmp release];
    }
}

- (void)setFragmentBuffer:(nullable id<MTLBuffer>)buffer offset:(NSUInteger)offset atIndex:(NSUInteger)index {
    if (index >= EDEN_VKM_MAX_BUFFERS) return;
    EdenMTLBuffer *b = (EdenMTLBuffer *)buffer;
    _fbufs[index].buffer = b ? b.vkmBuf : NULL;
    _fbufs[index].offset = offset;
    _fbufs[index].length = b ? (b.length - offset) : 0;
    if (b) [_pass->retainedObjects addObject:b];
}

- (void)setFragmentBytes:(const void *)bytes length:(NSUInteger)length atIndex:(NSUInteger)index {
    if (!bytes || length == 0 || index >= EDEN_VKM_MAX_BUFFERS) return;
    id<MTLBuffer> tmp = [_device newBufferWithBytes:bytes length:length options:MTLResourceStorageModeShared];
    if (tmp) {
        [self setFragmentBuffer:tmp offset:0 atIndex:index];
        [tmp release];
    }
}

- (void)setFragmentTexture:(nullable id<MTLTexture>)texture atIndex:(NSUInteger)index {
    if (index >= EDEN_VKM_MAX_TEXTURES) return;
    EdenMTLTexture *t = (EdenMTLTexture *)texture;
    _ftexs[index].texture = t ? t.vkmTex : NULL;
    if (t) [_pass->retainedObjects addObject:t];
}

- (void)setFragmentSamplerState:(nullable id<MTLSamplerState>)sampler atIndex:(NSUInteger)index {
    if (index >= EDEN_VKM_MAX_TEXTURES) return;
    EdenMTLSamplerState *s = (EdenMTLSamplerState *)sampler;
    _ftexs[index].sampler = s ? s.vkmSamp : NULL;
    if (s) [_pass->retainedObjects addObject:s];
}

- (void)drawPrimitives:(MTLPrimitiveType)primitiveType
           vertexStart:(NSUInteger)vertexStart
           vertexCount:(NSUInteger)vertexCount {
    [self drawPrimitives:primitiveType vertexStart:vertexStart vertexCount:vertexCount instanceCount:1];
}

- (void)drawPrimitives:(MTLPrimitiveType)primitiveType
           vertexStart:(NSUInteger)vertexStart
           vertexCount:(NSUInteger)vertexCount
         instanceCount:(NSUInteger)instanceCount {
    if (!_curPipe || vertexCount == 0) return;
    eden_vkm_draw_call_t dc;
    memset(&dc, 0, sizeof(dc));
    dc.pipeline = _curPipe.vkmPipe;
    memcpy(dc.vertex_buffers, _vbufs, sizeof(_vbufs));
    memcpy(dc.fragment_buffers, _fbufs, sizeof(_fbufs));
    memcpy(dc.fragment_textures, _ftexs, sizeof(_ftexs));
    dc.primitive_type = mapPrimitiveType(primitiveType);
    dc.vertex_start = (uint32_t)vertexStart;
    dc.vertex_count = (uint32_t)vertexCount;
    dc.instance_count = (uint32_t)(instanceCount ? instanceCount : 1);
    dc.has_viewport = _hasViewport ? 1 : 0;
    if (_hasViewport) {
        dc.vp_x = (float)_viewport.originX;
        dc.vp_y = (float)_viewport.originY;
        dc.vp_w = (float)_viewport.width;
        dc.vp_h = (float)_viewport.height;
        dc.vp_znear = (float)_viewport.znear;
        dc.vp_zfar = (float)_viewport.zfar;
    }
    [_pass appendDraw:&dc];
}

- (void)endEncoding {
}
@end

// ============================================================================
// EdenMTLComputeCommandEncoder
// ============================================================================

@interface EdenMTLComputeCommandEncoder : NSObject <MTLComputeCommandEncoder> {
    EdenMTLDevice *_device;
    NSString *_label;
    NSMutableArray *_cmdList;
    EdenMTLComputePipelineState *_curPipe;
    eden_vkm_buffer_binding_t _bufs[EDEN_VKM_MAX_BUFFERS];
    eden_vkm_texture_binding_t _texs[EDEN_VKM_MAX_TEXTURES];
    NSMutableArray *_boundObjs;
}
- (instancetype)initWithDevice:(EdenMTLDevice *)dev commandList:(NSMutableArray *)cmdList;
@end

@implementation EdenMTLComputeCommandEncoder
@synthesize device = _device, label = _label;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev commandList:(NSMutableArray *)cmdList {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _cmdList = [cmdList retain];
        _boundObjs = [[NSMutableArray alloc] init];
        memset(_bufs, 0, sizeof(_bufs));
        memset(_texs, 0, sizeof(_texs));
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [_label release];
    [_cmdList release];
    [_curPipe release];
    [_boundObjs release];
    [super dealloc];
}

- (void)setComputePipelineState:(id<MTLComputePipelineState>)state {
    if (state != _curPipe) {
        [_curPipe release];
        _curPipe = [(EdenMTLComputePipelineState *)state retain];
        if (_curPipe) [_boundObjs addObject:_curPipe];
    }
}

- (void)setBuffer:(nullable id<MTLBuffer>)buffer offset:(NSUInteger)offset atIndex:(NSUInteger)index {
    if (index >= EDEN_VKM_MAX_BUFFERS) return;
    EdenMTLBuffer *b = (EdenMTLBuffer *)buffer;
    _bufs[index].buffer = b ? b.vkmBuf : NULL;
    _bufs[index].offset = offset;
    _bufs[index].length = b ? (b.length - offset) : 0;
    if (b) [_boundObjs addObject:b];
}

- (void)setBytes:(const void *)bytes length:(NSUInteger)length atIndex:(NSUInteger)index {
    if (!bytes || length == 0 || index >= EDEN_VKM_MAX_BUFFERS) return;
    id<MTLBuffer> tmp = [_device newBufferWithBytes:bytes length:length options:MTLResourceStorageModeShared];
    if (tmp) {
        [self setBuffer:tmp offset:0 atIndex:index];
        [tmp release];
    }
}

- (void)setTexture:(nullable id<MTLTexture>)texture atIndex:(NSUInteger)index {
    if (index >= EDEN_VKM_MAX_TEXTURES) return;
    EdenMTLTexture *t = (EdenMTLTexture *)texture;
    _texs[index].texture = t ? t.vkmTex : NULL;
    if (t) [_boundObjs addObject:t];
}

- (void)dispatchThreadgroups:(MTLSize)threadgroupsPerGrid
       threadsPerThreadgroup:(MTLSize)threadsPerThreadgroup {
    if (!_curPipe) return;
    EdenRecordedComputeDispatch *rec = [[EdenRecordedComputeDispatch alloc] init];
    rec->dispatch.pipeline = _curPipe.vkmPipe;
    memcpy(rec->dispatch.buffers, _bufs, sizeof(_bufs));
    memcpy(rec->dispatch.textures, _texs, sizeof(_texs));
    rec->dispatch.group_count_x = (uint32_t)(threadgroupsPerGrid.width ? threadgroupsPerGrid.width : 1);
    rec->dispatch.group_count_y = (uint32_t)(threadgroupsPerGrid.height ? threadgroupsPerGrid.height : 1);
    rec->dispatch.group_count_z = (uint32_t)(threadgroupsPerGrid.depth ? threadgroupsPerGrid.depth : 1);
    rec->dispatch.threads_per_group_x = (uint32_t)(threadsPerThreadgroup.width ? threadsPerThreadgroup.width : 1);
    rec->dispatch.threads_per_group_y = (uint32_t)(threadsPerThreadgroup.height ? threadsPerThreadgroup.height : 1);
    rec->dispatch.threads_per_group_z = (uint32_t)(threadsPerThreadgroup.depth ? threadsPerThreadgroup.depth : 1);
    [rec->retainedObjects addObjectsFromArray:_boundObjs];
    [_cmdList addObject:rec];
    [rec release];
}

- (void)dispatchThreads:(MTLSize)threadsPerGrid
  threadsPerThreadgroup:(MTLSize)threadsPerThreadgroup {
    NSUInteger tgx = threadsPerThreadgroup.width ? threadsPerThreadgroup.width : 1;
    NSUInteger tgy = threadsPerThreadgroup.height ? threadsPerThreadgroup.height : 1;
    NSUInteger tgz = threadsPerThreadgroup.depth ? threadsPerThreadgroup.depth : 1;
    MTLSize groups = MTLSizeMake((threadsPerGrid.width + tgx - 1) / tgx,
                                 (threadsPerGrid.height + tgy - 1) / tgy,
                                 (threadsPerGrid.depth + tgz - 1) / tgz);
    [self dispatchThreadgroups:groups threadsPerThreadgroup:MTLSizeMake(tgx, tgy, tgz)];
}

- (void)endEncoding {
}
@end

// ============================================================================
// EdenMTLCommandBuffer & EdenMTLCommandQueue
// ============================================================================

@interface EdenMTLCommandBuffer : NSObject <MTLCommandBuffer> {
    EdenMTLDevice *_device;
    MTLCommandBufferStatus _status;
    NSError *_error;
    NSString *_label;
    NSMutableArray *_commands;
    NSMutableArray *_drawables;
    NSMutableArray *_completedHandlers;
}
- (instancetype)initWithDevice:(EdenMTLDevice *)dev;
@end

@implementation EdenMTLCommandBuffer
@synthesize device = _device, status = _status, error = _error, label = _label;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev {
    self = [super init];
    if (self) {
        _device = [dev retain];
        _status = MTLCommandBufferStatusNotEnqueued;
        _commands = [[NSMutableArray alloc] init];
        _drawables = [[NSMutableArray alloc] init];
        _completedHandlers = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [_error release];
    [_label release];
    [_commands release];
    [_drawables release];
    [_completedHandlers release];
    [super dealloc];
}

- (nullable id<MTLRenderCommandEncoder>)renderCommandEncoderWithDescriptor:(MTLRenderPassDescriptor *)desc {
    if (!desc) return nil;
    MTLRenderPassColorAttachmentDescriptor *ca0 = desc.colorAttachments[0];
    EdenRecordedRenderPass *pass = [[EdenRecordedRenderPass alloc] init];
    pass->colorTarget = [(EdenMTLTexture *)ca0.texture retain];
    pass->loadAction = ca0.loadAction;
    pass->clearColor = ca0.clearColor;
    pass->storeResult = (ca0.storeAction != MTLStoreActionDontCare);
    [_commands addObject:pass];
    EdenMTLRenderCommandEncoder *enc = [[[EdenMTLRenderCommandEncoder alloc] initWithDevice:_device pass:pass] autorelease];
    [pass release];
    return enc;
}

- (nullable id<MTLComputeCommandEncoder>)computeCommandEncoder {
    return [[[EdenMTLComputeCommandEncoder alloc] initWithDevice:_device commandList:_commands] autorelease];
}

- (void)presentDrawable:(id<MTLDrawable>)drawable {
    if (drawable)
        [_drawables addObject:drawable];
}

- (void)addCompletedHandler:(MTLCommandBufferHandler)block {
    if (block) {
        id copy = [block copy];
        [_completedHandlers addObject:copy];
        [copy release];
    }
}

- (void)commit {
    _status = MTLCommandBufferStatusCommitted;
    char errBuf[512] = {0};

    for (id item in _commands) {
        if ([item isKindOfClass:[EdenRecordedRenderPass class]]) {
            EdenRecordedRenderPass *rp = (EdenRecordedRenderPass *)item;
            if (!rp->colorTarget) continue;
            eden_vkm_render_pass_t vkp;
            memset(&vkp, 0, sizeof(vkp));
            vkp.color_target = rp->colorTarget.vkmTex;
            vkp.load_action = (rp->loadAction == MTLLoadActionClear) ? EDEN_VKM_LOAD_CLEAR
                            : (rp->loadAction == MTLLoadActionLoad)  ? EDEN_VKM_LOAD_LOAD
                                                                     : EDEN_VKM_LOAD_DONT_CARE;
            vkp.clear_color[0] = (float)rp->clearColor.red;
            vkp.clear_color[1] = (float)rp->clearColor.green;
            vkp.clear_color[2] = (float)rp->clearColor.blue;
            vkp.clear_color[3] = (float)rp->clearColor.alpha;
            vkp.store_result = rp->storeResult ? 1 : 0;
            vkp.draws = rp->draws;
            vkp.draw_count = rp->drawCount;

            if (eden_vkm_execute_render(_device.vkmDevice, &vkp, errBuf, sizeof(errBuf)) != 0) {
                [_error release];
                _error = [makeMetalError([NSString stringWithUTF8String:errBuf]) retain];
                _status = MTLCommandBufferStatusError;
                break;
            }
        } else if ([item isKindOfClass:[EdenRecordedComputeDispatch class]]) {
            EdenRecordedComputeDispatch *cd = (EdenRecordedComputeDispatch *)item;
            if (eden_vkm_execute_compute(_device.vkmDevice, &cd->dispatch, errBuf, sizeof(errBuf)) != 0) {
                [_error release];
                _error = [makeMetalError([NSString stringWithUTF8String:errBuf]) retain];
                _status = MTLCommandBufferStatusError;
                break;
            }
        }
    }

    if (_status != MTLCommandBufferStatusError) {
        for (id<MTLDrawable> d in _drawables) {
            [d present];
        }
        _status = MTLCommandBufferStatusCompleted;
    }

    for (MTLCommandBufferHandler handler in _completedHandlers) {
        handler(self);
    }
}

- (void)waitUntilCompleted {
    // Synchronous Vulkan queue submission completes in commit.
}
@end

@interface EdenMTLCommandQueue : NSObject <MTLCommandQueue> {
    EdenMTLDevice *_device;
    NSString *_label;
}
- (instancetype)initWithDevice:(EdenMTLDevice *)dev;
@end

@implementation EdenMTLCommandQueue
@synthesize device = _device, label = _label;

- (instancetype)initWithDevice:(EdenMTLDevice *)dev {
    self = [super init];
    if (self) {
        _device = [dev retain];
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [_label release];
    [super dealloc];
}

- (nullable id<MTLCommandBuffer>)commandBuffer {
    return [[[EdenMTLCommandBuffer alloc] initWithDevice:_device] autorelease];
}
@end

// ============================================================================
// EdenMTLDevice implementation
// ============================================================================

@implementation EdenMTLDevice
@synthesize name = _name, registryID = _registryID, maxThreadsPerThreadgroup = _maxThreads,
            vkmDevice = _vkm, virgl3DAvailable = _virgl3DAvailable;

- (instancetype)init {
    self = [super init];
    if (self) {
        char errBuf[512] = {0};
        _vkm = eden_vkm_device_create(errBuf, sizeof(errBuf));
        if (!_vkm) {
            fprintf(stderr, "Metal.framework: eden_vkm_device_create failed: %s\n", errBuf);
            [self release];
            return nil;
        }

        eden_vkm_device_info_t info;
        eden_vkm_device_get_info(_vkm, &info);
        _name = [[NSString stringWithFormat:@"EdenOS Metal/Vulkan (%s)", info.device_name] retain];
        _registryID = 0xED000001ULL;
        _maxThreads = MTLSizeMake(info.max_workgroup_size[0] ? info.max_workgroup_size[0] : 256,
                                  info.max_workgroup_size[1] ? info.max_workgroup_size[1] : 256,
                                  info.max_workgroup_size[2] ? info.max_workgroup_size[2] : 64);

        // Probe IOVirtIOGPUAccelerator for Virgl/Venus 3D transport hook
        io_service_t accel = IOServiceGetMatchingService(kIOMasterPortDefault,
                                                         IOServiceMatching("IOVirtIOGPUAccelerator"));
        if (accel != IO_OBJECT_NULL) {
            io_connect_t conn = IO_OBJECT_NULL;
            if (IOServiceOpen(accel, mach_task_self(), 0, &conn) == KERN_SUCCESS) {
                uint64_t out[4] = {0};
                uint32_t outCnt = 4;
                if (IOConnectCallScalarMethod(conn, 5 /* kVirtIOGPUSelectorAccelInfo */,
                                              NULL, 0, out, &outCnt) == KERN_SUCCESS) {
                    _virgl3DAvailable = (out[0] != 0);
                    _virglCapsets = (uint32_t)out[1];
                }
                IOServiceClose(conn);
            }
            IOObjectRelease(accel);
        }
    }
    return self;
}

- (void)dealloc {
    if (_vkm) eden_vkm_device_destroy(_vkm);
    [_name release];
    [super dealloc];
}

- (BOOL)isLowPower { return YES; }
- (BOOL)isHeadless { return NO; }
- (BOOL)hasUnifiedMemory { return YES; }

- (nullable id<MTLCommandQueue>)newCommandQueue {
    return [[EdenMTLCommandQueue alloc] initWithDevice:self];
}

- (nullable id<MTLBuffer>)newBufferWithLength:(NSUInteger)length options:(MTLResourceOptions)options {
    return [[EdenMTLBuffer alloc] initWithDevice:self length:length bytes:NULL options:options];
}

- (nullable id<MTLBuffer>)newBufferWithBytes:(const void *)pointer
                                      length:(NSUInteger)length
                                     options:(MTLResourceOptions)options {
    return [[EdenMTLBuffer alloc] initWithDevice:self length:length bytes:pointer options:options];
}

- (nullable id<MTLTexture>)newTextureWithDescriptor:(MTLTextureDescriptor *)descriptor {
    if (!descriptor) return nil;
    return [[EdenMTLTexture alloc] initWithDevice:self descriptor:descriptor iosurface:NULL plane:0];
}

- (nullable id<MTLTexture>)newTextureWithDescriptor:(MTLTextureDescriptor *)descriptor
                                          iosurface:(IOSurfaceRef)iosurface
                                              plane:(NSUInteger)plane {
    if (!descriptor || !iosurface) return nil;
    return [[EdenMTLTexture alloc] initWithDevice:self descriptor:descriptor iosurface:iosurface plane:plane];
}

- (nullable id<MTLSamplerState>)newSamplerStateWithDescriptor:(MTLSamplerDescriptor *)descriptor {
    if (!descriptor) return nil;
    return [[EdenMTLSamplerState alloc] initWithDevice:self descriptor:descriptor];
}

- (nullable id<MTLLibrary>)newDefaultLibrary {
    return [[EdenMTLLibrary alloc] initWithDevice:self source:@"" binaryData:nil];
}

- (nullable id<MTLLibrary>)newLibraryWithSource:(NSString *)source
                                        options:(nullable MTLCompileOptions *)options
                                          error:(NSError **)error {
    (void)options;
    if (!source || source.length == 0) {
        if (error) *error = makeMetalError(@"Empty shader source");
        return nil;
    }
    return [[EdenMTLLibrary alloc] initWithDevice:self source:source binaryData:nil];
}

- (nullable id<MTLLibrary>)newLibraryWithData:(dispatch_data_t)data error:(NSError **)error {
    if (!data) {
        if (error) *error = makeMetalError(@"Nil library data");
        return nil;
    }
    const void *buf = NULL;
    size_t sz = 0;
    dispatch_data_t contig = dispatch_data_create_map(data, &buf, &sz);
    NSData *nsd = (buf && sz > 0) ? [NSData dataWithBytes:buf length:sz] : nil;
    if (contig) dispatch_release(contig);
    if (!nsd) {
        if (error) *error = makeMetalError(@"Failed to map library data");
        return nil;
    }
    return [[EdenMTLLibrary alloc] initWithDevice:self source:nil binaryData:nsd];
}

- (nullable id<MTLLibrary>)newLibraryWithFile:(NSString *)filepath error:(NSError **)error {
    NSData *nsd = [NSData dataWithContentsOfFile:filepath options:0 error:error];
    if (!nsd) return nil;
    return [[EdenMTLLibrary alloc] initWithDevice:self source:nil binaryData:nsd];
}

- (nullable id<MTLRenderPipelineState>)newRenderPipelineStateWithDescriptor:(MTLRenderPipelineDescriptor *)descriptor
                                                                      error:(NSError **)error {
    return [[EdenMTLRenderPipelineState alloc] initWithDevice:self descriptor:descriptor error:error];
}

- (nullable id<MTLComputePipelineState>)newComputePipelineStateWithFunction:(id<MTLFunction>)computeFunction
                                                                      error:(NSError **)error {
    return [[EdenMTLComputePipelineState alloc] initWithDevice:self function:computeFunction error:error];
}
@end

static EdenMTLDevice *gDefaultDevice = nil;

id<MTLDevice> MTLCreateSystemDefaultDevice(void) {
    if (!gDefaultDevice) {
        gDefaultDevice = [[EdenMTLDevice alloc] init];
    }
    return [gDefaultDevice retain];
}

NSArray<id<MTLDevice>> *MTLCopyAllDevices(void) {
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    if (!dev) return @[];
    NSArray *arr = @[dev];
    [dev release];
    return arr;
}

// ============================================================================
// CAMetalLayer & EdenCAMetalDrawable (IOSurface-backed presentation)
// ============================================================================

@interface EdenCAMetalDrawable : NSObject <CAMetalDrawable> {
    id<MTLTexture> _texture;
    CAMetalLayer *_layer;
    IOSurfaceRef _surface;
}
- (instancetype)initWithLayer:(CAMetalLayer *)layer texture:(id<MTLTexture>)tex surface:(IOSurfaceRef)surf;
@end

@implementation EdenCAMetalDrawable
@synthesize texture = _texture, layer = _layer;

- (instancetype)initWithLayer:(CAMetalLayer *)layer texture:(id<MTLTexture>)tex surface:(IOSurfaceRef)surf {
    self = [super init];
    if (self) {
        _layer = [layer retain];
        _texture = [tex retain];
        _surface = surf ? (IOSurfaceRef)CFRetain(surf) : NULL;
    }
    return self;
}

- (void)dealloc {
    [_layer release];
    [_texture release];
    if (_surface) CFRelease(_surface);
    [super dealloc];
}

- (void)present {
    if (_layer && _surface) {
        // Assign IOSurface directly to CALayer.contents so SkyLight/CARenderServer composites it
        _layer.contents = (id)_surface;
    }
}
@end

@implementation CAMetalLayer

- (instancetype)init {
    self = [super init];
    if (self) {
        _pixelFormat = MTLPixelFormatBGRA8Unorm;
        _framebufferOnly = NO;
        _drawableSize = CGSizeMake(256, 256);
        _maximumDrawableCount = 2;
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [super dealloc];
}

- (nullable id<CAMetalDrawable>)nextDrawable {
    id<MTLDevice> dev = _device ?: MTLCreateSystemDefaultDevice();
    if (!dev) return nil;

    NSUInteger w = (_drawableSize.width >= 1.0) ? (NSUInteger)_drawableSize.width : (NSUInteger)self.bounds.size.width;
    NSUInteger h = (_drawableSize.height >= 1.0) ? (NSUInteger)_drawableSize.height : (NSUInteger)self.bounds.size.height;
    if (w == 0) w = 256;
    if (h == 0) h = 256;

    NSUInteger bpp = pixelFormatBytesPerPixel(_pixelFormat);
    NSUInteger bpr = ((w * bpp) + 63) & ~(NSUInteger)63;
    uint32_t pixFmt = 'BGRA';

    NSDictionary *props = @{
        (id)kIOSurfaceWidth: @(w),
        (id)kIOSurfaceHeight: @(h),
        (id)kIOSurfaceBytesPerElement: @(bpp),
        (id)kIOSurfaceBytesPerRow: @(bpr),
        (id)kIOSurfaceAllocSize: @(bpr * h),
        (id)kIOSurfacePixelFormat: @(pixFmt),
    };
    IOSurfaceRef surf = IOSurfaceCreate((CFDictionaryRef)props);
    if (!surf) {
        if (!_device) [dev release];
        return nil;
    }

    MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:_pixelFormat
                                                                                    width:w
                                                                                   height:h
                                                                                mipmapped:NO];
    desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    id<MTLTexture> tex = [dev newTextureWithDescriptor:desc iosurface:surf plane:0];
    if (!_device) [dev release];
    if (!tex) {
        CFRelease(surf);
        return nil;
    }

    EdenCAMetalDrawable *drawable = [[[EdenCAMetalDrawable alloc] initWithLayer:self texture:tex surface:surf] autorelease];
    [tex release];
    CFRelease(surf);
    return drawable;
}
@end
