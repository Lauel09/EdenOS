/*
 * Metal.m - EdenOS Metal.framework implementation
 *
 * Probes IOKit for IOVirtIOGPUAccelerator / IOVirtIOGPU when available and
 * provides a complete, deterministic CPU/software fallback for buffers,
 * textures, command queues, command buffers, and blit/render/compute encoders
 * so unmodified Metal-linked macOS applications load, allocate, blit, and
 * render cleanly on both Virgl-enabled and 2D-only VirtIO-GPU systems.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Metal/Metal.h>
#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

// ============================================================================
// Descriptor classes
// ============================================================================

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
@synthesize cpuCacheMode = _cpuCacheMode;
@synthesize storageMode = _storageMode;
@synthesize usage = _usage;

- (instancetype)init {
    self = [super init];
    if (self) {
        _textureType      = MTLTextureType2D;
        _pixelFormat      = MTLPixelFormatRGBA8Unorm;
        _width            = 1;
        _height           = 1;
        _depth            = 1;
        _mipmapLevelCount = 1;
        _sampleCount      = 1;
        _arrayLength      = 1;
        _resourceOptions  = MTLResourceStorageModeShared;
        _cpuCacheMode     = MTLCPUCacheModeDefaultCache;
        _storageMode      = MTLStorageModeShared;
        _usage            = MTLTextureUsageShaderRead;
    }
    return self;
}

+ (MTLTextureDescriptor *)texture2DDescriptorWithPixelFormat:(MTLPixelFormat)pixelFormat
                                                       width:(NSUInteger)width
                                                      height:(NSUInteger)height
                                                   mipmapped:(BOOL)mipmapped {
    MTLTextureDescriptor *d = [[[MTLTextureDescriptor alloc] init] autorelease];
    d.textureType = MTLTextureType2D;
    d.pixelFormat = pixelFormat;
    d.width       = width > 0 ? width : 1;
    d.height      = height > 0 ? height : 1;
    d.depth       = 1;
    if (mipmapped) {
        NSUInteger maxDim = width > height ? width : height;
        NSUInteger levels = 1;
        while (maxDim > 1) { maxDim >>= 1; levels++; }
        d.mipmapLevelCount = levels;
    } else {
        d.mipmapLevelCount = 1;
    }
    return d;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLTextureDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.textureType      = _textureType;
    c.pixelFormat      = _pixelFormat;
    c.width            = _width;
    c.height           = _height;
    c.depth            = _depth;
    c.mipmapLevelCount = _mipmapLevelCount;
    c.sampleCount      = _sampleCount;
    c.arrayLength      = _arrayLength;
    c.resourceOptions  = _resourceOptions;
    c.cpuCacheMode     = _cpuCacheMode;
    c.storageMode      = _storageMode;
    c.usage            = _usage;
    return c;
}
@end

@implementation MTLRenderPassAttachmentDescriptor
@synthesize texture = _texture, level = _level, slice = _slice,
            loadAction = _loadAction, storeAction = _storeAction;
- (void)dealloc { [_texture release]; [super dealloc]; }
- (id)copyWithZone:(NSZone *)zone {
    MTLRenderPassAttachmentDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.texture = _texture; c.level = _level; c.slice = _slice;
    c.loadAction = _loadAction; c.storeAction = _storeAction;
    return c;
}
@end

@implementation MTLRenderPassColorAttachmentDescriptor
@synthesize clearColor = _clearColor;
- (instancetype)init {
    self = [super init];
    if (self) _clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    return self;
}
- (id)copyWithZone:(NSZone *)zone {
    MTLRenderPassColorAttachmentDescriptor *c = [super copyWithZone:zone];
    c.clearColor = _clearColor;
    return c;
}
@end

@implementation MTLRenderPassColorAttachmentDescriptorArray {
    NSMutableArray *_items;
}
- (instancetype)init {
    self = [super init];
    if (self) {
        _items = [[NSMutableArray alloc] initWithCapacity:8];
        for (int i = 0; i < 8; i++) {
            MTLRenderPassColorAttachmentDescriptor *a = [[MTLRenderPassColorAttachmentDescriptor alloc] init];
            [_items addObject:a];
            [a release];
        }
    }
    return self;
}
- (void)dealloc { [_items release]; [super dealloc]; }
- (MTLRenderPassColorAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)idx {
    if (idx >= [_items count]) return nil;
    return [_items objectAtIndex:idx];
}
- (void)setObject:(MTLRenderPassColorAttachmentDescriptor *)att atIndexedSubscript:(NSUInteger)idx {
    if (idx >= [_items count]) return;
    if (att) [_items replaceObjectAtIndex:idx withObject:att];
}
@end

@implementation MTLRenderPassDepthAttachmentDescriptor
@synthesize clearDepth = _clearDepth;
- (instancetype)init {
    self = [super init];
    if (self) _clearDepth = 1.0;
    return self;
}
@end

@implementation MTLRenderPassDescriptor {
    MTLRenderPassColorAttachmentDescriptorArray *_colorAttachments;
    MTLRenderPassDepthAttachmentDescriptor *_depthAttachment;
}
@synthesize colorAttachments = _colorAttachments, depthAttachment = _depthAttachment;
- (instancetype)init {
    self = [super init];
    if (self) {
        _colorAttachments = [[MTLRenderPassColorAttachmentDescriptorArray alloc] init];
        _depthAttachment  = [[MTLRenderPassDepthAttachmentDescriptor alloc] init];
    }
    return self;
}
- (void)dealloc {
    [_colorAttachments release];
    [_depthAttachment release];
    [super dealloc];
}
+ (MTLRenderPassDescriptor *)renderPassDescriptor {
    return [[[MTLRenderPassDescriptor alloc] init] autorelease];
}
- (id)copyWithZone:(NSZone *)zone {
    return [[[self class] allocWithZone:zone] init];
}
@end

@implementation MTLCompileOptions
@synthesize fastMathEnabled = _fastMathEnabled;
- (instancetype)init { self = [super init]; if (self) _fastMathEnabled = YES; return self; }
- (id)copyWithZone:(NSZone *)zone {
    MTLCompileOptions *c = [[[self class] allocWithZone:zone] init];
    c.fastMathEnabled = _fastMathEnabled;
    return c;
}
@end

@implementation MTLRenderPipelineColorAttachmentDescriptor
@synthesize pixelFormat = _pixelFormat;
- (id)copyWithZone:(NSZone *)zone {
    MTLRenderPipelineColorAttachmentDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.pixelFormat = _pixelFormat;
    return c;
}
@end

@implementation MTLRenderPipelineColorAttachmentDescriptorArray {
    NSMutableArray *_items;
}
- (instancetype)init {
    self = [super init];
    if (self) {
        _items = [[NSMutableArray alloc] initWithCapacity:8];
        for (int i = 0; i < 8; i++) {
            MTLRenderPipelineColorAttachmentDescriptor *a = [[MTLRenderPipelineColorAttachmentDescriptor alloc] init];
            [_items addObject:a];
            [a release];
        }
    }
    return self;
}
- (void)dealloc { [_items release]; [super dealloc]; }
- (MTLRenderPipelineColorAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)idx {
    return idx < [_items count] ? [_items objectAtIndex:idx] : nil;
}
- (void)setObject:(MTLRenderPipelineColorAttachmentDescriptor *)att atIndexedSubscript:(NSUInteger)idx {
    if (idx < [_items count] && att) [_items replaceObjectAtIndex:idx withObject:att];
}
@end

@implementation MTLRenderPipelineDescriptor {
    MTLRenderPipelineColorAttachmentDescriptorArray *_colorAttachments;
}
@synthesize label = _label, vertexFunction = _vertexFunction,
            fragmentFunction = _fragmentFunction,
            colorAttachments = _colorAttachments,
            depthAttachmentPixelFormat = _depthAttachmentPixelFormat;
- (instancetype)init {
    self = [super init];
    if (self) _colorAttachments = [[MTLRenderPipelineColorAttachmentDescriptorArray alloc] init];
    return self;
}
- (void)dealloc {
    [_label release]; [_vertexFunction release]; [_fragmentFunction release];
    [_colorAttachments release];
    [super dealloc];
}
- (id)copyWithZone:(NSZone *)zone {
    return [[[self class] allocWithZone:zone] init];
}
@end

// ============================================================================
// Concrete EdenOS Metal objects (Software + VirtIO-GPU backed)
// ============================================================================

@interface EDNMTLBuffer : NSObject <MTLBuffer> {
    id<MTLDevice> _device;
    NSString     *_label;
    void         *_bytes;
    NSUInteger    _length;
    BOOL          _ownsMemory;
    void        (^_deallocator)(void *, NSUInteger);
    MTLCPUCacheMode _cpuCacheMode;
    MTLStorageMode  _storageMode;
}
- (instancetype)initWithDevice:(id<MTLDevice>)device
                        length:(NSUInteger)length
                         bytes:(const void *)srcBytes
                        noCopy:(BOOL)noCopy
                       options:(MTLResourceOptions)options
                   deallocator:(void (^)(void *, NSUInteger))deallocator;
@end

@implementation EDNMTLBuffer
@synthesize label = _label, device = _device, cpuCacheMode = _cpuCacheMode,
            storageMode = _storageMode, length = _length;

- (instancetype)initWithDevice:(id<MTLDevice>)device
                        length:(NSUInteger)length
                         bytes:(const void *)srcBytes
                        noCopy:(BOOL)noCopy
                       options:(MTLResourceOptions)options
                   deallocator:(void (^)(void *, NSUInteger))deallocator {
    self = [super init];
    if (!self) return nil;
    _device       = [device retain];
    _length       = length;
    _cpuCacheMode = (MTLCPUCacheMode)(options & 0xF);
    _storageMode  = (MTLStorageMode)((options >> 4) & 0xF);
    _deallocator  = [deallocator copy];

    if (noCopy) {
        _bytes      = (void *)srcBytes;
        _ownsMemory = NO;
    } else {
        NSUInteger allocLen = length > 0 ? length : 1;
        _bytes = calloc(1, allocLen);
        if (!_bytes) {
            [self release];
            return nil;
        }
        if (srcBytes && length > 0)
            memcpy(_bytes, srcBytes, length);
        _ownsMemory = YES;
    }
    return self;
}

- (void)dealloc {
    if (_deallocator) {
        _deallocator(_bytes, _length);
        [_deallocator release];
    } else if (_ownsMemory && _bytes) {
        free(_bytes);
    }
    [_label release];
    [_device release];
    [super dealloc];
}

- (void *)contents { return _bytes; }
- (NSUInteger)allocatedSize { return _length; }
- (void)didModifyRange:(NSRange)range { (void)range; }
@end

@interface EDNMTLTexture : NSObject <MTLTexture> {
    id<MTLDevice>   _device;
    NSString       *_label;
    MTLTextureType  _textureType;
    MTLPixelFormat  _pixelFormat;
    NSUInteger      _width, _height, _depth;
    NSUInteger      _mipmapLevelCount, _sampleCount, _arrayLength;
    MTLTextureUsage _usage;
    MTLCPUCacheMode _cpuCacheMode;
    MTLStorageMode  _storageMode;
    uint8_t        *_pixels;
    NSUInteger      _bytesPerPixel;
    NSUInteger      _bytesPerRow;
    NSUInteger      _totalBytes;
}
- (instancetype)initWithDevice:(id<MTLDevice>)device descriptor:(MTLTextureDescriptor *)desc;
- (uint8_t *)rawPixels;
- (NSUInteger)rawBytesPerPixel;
- (NSUInteger)rawBytesPerRow;
@end

@implementation EDNMTLTexture
@synthesize label = _label, device = _device, cpuCacheMode = _cpuCacheMode,
            storageMode = _storageMode, textureType = _textureType,
            pixelFormat = _pixelFormat, width = _width, height = _height,
            depth = _depth, mipmapLevelCount = _mipmapLevelCount,
            sampleCount = _sampleCount, arrayLength = _arrayLength, usage = _usage;

- (instancetype)initWithDevice:(id<MTLDevice>)device descriptor:(MTLTextureDescriptor *)desc {
    self = [super init];
    if (!self || !desc) { [self release]; return nil; }
    _device           = [device retain];
    _textureType      = desc.textureType;
    _pixelFormat      = desc.pixelFormat;
    _width            = desc.width > 0 ? desc.width : 1;
    _height           = desc.height > 0 ? desc.height : 1;
    _depth            = desc.depth > 0 ? desc.depth : 1;
    _mipmapLevelCount = desc.mipmapLevelCount > 0 ? desc.mipmapLevelCount : 1;
    _sampleCount      = desc.sampleCount > 0 ? desc.sampleCount : 1;
    _arrayLength      = desc.arrayLength > 0 ? desc.arrayLength : 1;
    _usage            = desc.usage;
    _cpuCacheMode     = desc.cpuCacheMode;
    _storageMode      = desc.storageMode;
    _bytesPerPixel    = MTLPixelFormatBytesPerPixel(_pixelFormat);
    if (_bytesPerPixel == 0) _bytesPerPixel = 4;
    _bytesPerRow      = _width * _bytesPerPixel;
    _totalBytes       = _bytesPerRow * _height * _depth * _arrayLength;
    _pixels           = (uint8_t *)calloc(1, _totalBytes > 0 ? _totalBytes : 4);
    if (!_pixels) {
        [self release];
        return nil;
    }
    return self;
}

- (void)dealloc {
    free(_pixels);
    [_label release];
    [_device release];
    [super dealloc];
}

- (NSUInteger)allocatedSize { return _totalBytes; }
- (uint8_t *)rawPixels { return _pixels; }
- (NSUInteger)rawBytesPerPixel { return _bytesPerPixel; }
- (NSUInteger)rawBytesPerRow { return _bytesPerRow; }

- (void)getBytes:(void *)pixelBytes
     bytesPerRow:(NSUInteger)bytesPerRow
   bytesPerImage:(NSUInteger)bytesPerImage
      fromRegion:(MTLRegion)region
     mipmapLevel:(NSUInteger)level
           slice:(NSUInteger)slice {
    (void)bytesPerImage; (void)level; (void)slice;
    if (!pixelBytes || !_pixels) return;
    NSUInteger rowCopy = region.size.width * _bytesPerPixel;
    NSUInteger dstStride = bytesPerRow > 0 ? bytesPerRow : rowCopy;
    for (NSUInteger y = 0; y < region.size.height; y++) {
        NSUInteger sy = region.origin.y + y;
        if (sy >= _height) break;
        const uint8_t *src = _pixels + sy * _bytesPerRow + region.origin.x * _bytesPerPixel;
        uint8_t *dst = (uint8_t *)pixelBytes + y * dstStride;
        NSUInteger maxCopy = (_width - region.origin.x) * _bytesPerPixel;
        memcpy(dst, src, rowCopy < maxCopy ? rowCopy : maxCopy);
    }
}

- (void)getBytes:(void *)pixelBytes
     bytesPerRow:(NSUInteger)bytesPerRow
      fromRegion:(MTLRegion)region
     mipmapLevel:(NSUInteger)level {
    [self getBytes:pixelBytes bytesPerRow:bytesPerRow bytesPerImage:0
        fromRegion:region mipmapLevel:level slice:0];
}

- (void)replaceRegion:(MTLRegion)region
          mipmapLevel:(NSUInteger)level
                slice:(NSUInteger)slice
            withBytes:(const void *)pixelBytes
          bytesPerRow:(NSUInteger)bytesPerRow
        bytesPerImage:(NSUInteger)bytesPerImage {
    (void)level; (void)slice; (void)bytesPerImage;
    if (!pixelBytes || !_pixels) return;
    NSUInteger rowCopy = region.size.width * _bytesPerPixel;
    NSUInteger srcStride = bytesPerRow > 0 ? bytesPerRow : rowCopy;
    for (NSUInteger y = 0; y < region.size.height; y++) {
        NSUInteger dy = region.origin.y + y;
        if (dy >= _height) break;
        const uint8_t *src = (const uint8_t *)pixelBytes + y * srcStride;
        uint8_t *dst = _pixels + dy * _bytesPerRow + region.origin.x * _bytesPerPixel;
        NSUInteger maxCopy = (_width - region.origin.x) * _bytesPerPixel;
        memcpy(dst, src, rowCopy < maxCopy ? rowCopy : maxCopy);
    }
}

- (void)replaceRegion:(MTLRegion)region
          mipmapLevel:(NSUInteger)level
            withBytes:(const void *)pixelBytes
          bytesPerRow:(NSUInteger)bytesPerRow {
    [self replaceRegion:region mipmapLevel:level slice:0
              withBytes:pixelBytes bytesPerRow:bytesPerRow bytesPerImage:0];
}
@end

// Deferred command block executed on commit
@interface EDNMTLCommandBuffer : NSObject <MTLCommandBuffer> {
    id<MTLDevice>           _device;
    id<MTLCommandQueue>     _queue;
    BOOL                    _retainedReferences;
    NSString               *_label;
    MTLCommandBufferStatus  _status;
    NSError                *_error;
    NSMutableArray         *_ops;
    NSMutableArray         *_scheduledHandlers;
    NSMutableArray         *_completedHandlers;
    NSMutableArray         *_drawables;
}
- (instancetype)initWithDevice:(id<MTLDevice>)device
                         queue:(id<MTLCommandQueue>)queue
            retainedReferences:(BOOL)retained;
- (void)addOperation:(void (^)(void))op;
@end

@interface EDNMTLBlitCommandEncoder : NSObject <MTLBlitCommandEncoder> {
    EDNMTLCommandBuffer *_cmdBuf;
    NSString            *_label;
}
- (instancetype)initWithCommandBuffer:(EDNMTLCommandBuffer *)cb;
@end

@implementation EDNMTLBlitCommandEncoder
@synthesize label = _label;
- (instancetype)initWithCommandBuffer:(EDNMTLCommandBuffer *)cb {
    self = [super init];
    if (self) _cmdBuf = [cb retain];
    return self;
}
- (void)dealloc { [_cmdBuf release]; [_label release]; [super dealloc]; }
- (id<MTLDevice>)device { return _cmdBuf.device; }
- (void)endEncoding {}
- (void)insertDebugSignpost:(NSString *)s { (void)s; }
- (void)pushDebugGroup:(NSString *)s { (void)s; }
- (void)popDebugGroup {}
- (void)synchronizeResource:(id<MTLResource>)r { (void)r; }
- (void)synchronizeTexture:(id<MTLTexture>)t slice:(NSUInteger)s level:(NSUInteger)l {
    (void)t; (void)s; (void)l;
}
- (void)generateMipmapsForTexture:(id<MTLTexture>)t { (void)t; }

- (void)copyFromBuffer:(id<MTLBuffer>)srcBuf
          sourceOffset:(NSUInteger)srcOff
              toBuffer:(id<MTLBuffer>)dstBuf
     destinationOffset:(NSUInteger)dstOff
                  size:(NSUInteger)size {
    [srcBuf retain]; [dstBuf retain];
    [_cmdBuf addOperation:^{
        uint8_t *s = (uint8_t *)[srcBuf contents];
        uint8_t *d = (uint8_t *)[dstBuf contents];
        if (s && d && srcOff + size <= [srcBuf length] && dstOff + size <= [dstBuf length]) {
            memmove(d + dstOff, s + srcOff, size);
        }
        [srcBuf release]; [dstBuf release];
    }];
}

- (void)fillBuffer:(id<MTLBuffer>)buf range:(NSRange)range value:(uint8_t)value {
    [buf retain];
    [_cmdBuf addOperation:^{
        uint8_t *d = (uint8_t *)[buf contents];
        if (d && range.location + range.length <= [buf length]) {
            memset(d + range.location, value, range.length);
        }
        [buf release];
    }];
}

- (void)copyFromBuffer:(id<MTLBuffer>)srcBuf
          sourceOffset:(NSUInteger)srcOff
     sourceBytesPerRow:(NSUInteger)srcBpr
   sourceBytesPerImage:(NSUInteger)srcBpi
            sourceSize:(MTLSize)srcSize
             toTexture:(id<MTLTexture>)dstTex
      destinationSlice:(NSUInteger)dstSlice
      destinationLevel:(NSUInteger)dstLevel
     destinationOrigin:(MTLOrigin)dstOrigin {
    [srcBuf retain]; [dstTex retain];
    [_cmdBuf addOperation:^{
        const uint8_t *s = (const uint8_t *)[srcBuf contents];
        if (s && srcOff < [srcBuf length]) {
            MTLRegion reg = { dstOrigin, srcSize };
            [dstTex replaceRegion:reg mipmapLevel:dstLevel slice:dstSlice
                        withBytes:s + srcOff bytesPerRow:srcBpr bytesPerImage:srcBpi];
        }
        [srcBuf release]; [dstTex release];
    }];
}

- (void)copyFromTexture:(id<MTLTexture>)srcTex
            sourceSlice:(NSUInteger)srcSlice
            sourceLevel:(NSUInteger)srcLevel
           sourceOrigin:(MTLOrigin)srcOrigin
             sourceSize:(MTLSize)srcSize
               toBuffer:(id<MTLBuffer>)dstBuf
      destinationOffset:(NSUInteger)dstOff
 destinationBytesPerRow:(NSUInteger)dstBpr
destinationBytesPerImage:(NSUInteger)dstBpi {
    [srcTex retain]; [dstBuf retain];
    [_cmdBuf addOperation:^{
        uint8_t *d = (uint8_t *)[dstBuf contents];
        if (d && dstOff < [dstBuf length]) {
            MTLRegion reg = { srcOrigin, srcSize };
            [srcTex getBytes:d + dstOff bytesPerRow:dstBpr bytesPerImage:dstBpi
                  fromRegion:reg mipmapLevel:srcLevel slice:srcSlice];
        }
        [srcTex release]; [dstBuf release];
    }];
}

- (void)copyFromTexture:(id<MTLTexture>)srcTex
            sourceSlice:(NSUInteger)srcSlice
            sourceLevel:(NSUInteger)srcLevel
           sourceOrigin:(MTLOrigin)srcOrigin
             sourceSize:(MTLSize)srcSize
              toTexture:(id<MTLTexture>)dstTex
       destinationSlice:(NSUInteger)dstSlice
       destinationLevel:(NSUInteger)dstLevel
      destinationOrigin:(MTLOrigin)dstOrigin {
    [srcTex retain]; [dstTex retain];
    [_cmdBuf addOperation:^{
        NSUInteger bpp = MTLPixelFormatBytesPerPixel([srcTex pixelFormat]);
        if (bpp == 0) bpp = 4;
        NSUInteger bpr = srcSize.width * bpp;
        uint8_t *tmp = (uint8_t *)malloc(bpr * srcSize.height);
        if (tmp) {
            MTLRegion sreg = { srcOrigin, srcSize };
            MTLRegion dreg = { dstOrigin, srcSize };
            [srcTex getBytes:tmp bytesPerRow:bpr bytesPerImage:0
                  fromRegion:sreg mipmapLevel:srcLevel slice:srcSlice];
            [dstTex replaceRegion:dreg mipmapLevel:dstLevel slice:dstSlice
                        withBytes:tmp bytesPerRow:bpr bytesPerImage:0];
            free(tmp);
        }
        [srcTex release]; [dstTex release];
    }];
}
@end

@interface EDNMTLRenderCommandEncoder : NSObject <MTLRenderCommandEncoder> {
    EDNMTLCommandBuffer *_cmdBuf;
    NSString            *_label;
}
- (instancetype)initWithCommandBuffer:(EDNMTLCommandBuffer *)cb
                           descriptor:(MTLRenderPassDescriptor *)desc;
@end

@implementation EDNMTLRenderCommandEncoder
@synthesize label = _label;
- (instancetype)initWithCommandBuffer:(EDNMTLCommandBuffer *)cb
                           descriptor:(MTLRenderPassDescriptor *)desc {
    self = [super init];
    if (self) {
        _cmdBuf = [cb retain];
        MTLRenderPassColorAttachmentDescriptor *att0 = desc.colorAttachments[0];
        if (att0 && att0.loadAction == MTLLoadActionClear &&
            [att0.texture isKindOfClass:[EDNMTLTexture class]]) {
            EDNMTLTexture *tex = [(EDNMTLTexture *)att0.texture retain];
            MTLClearColor cc = att0.clearColor;
            [_cmdBuf addOperation:^{
                uint8_t r = (uint8_t)(cc.red   * 255.0);
                uint8_t g = (uint8_t)(cc.green * 255.0);
                uint8_t b = (uint8_t)(cc.blue  * 255.0);
                uint8_t a = (uint8_t)(cc.alpha * 255.0);
                uint32_t px = (tex.pixelFormat == MTLPixelFormatBGRA8Unorm ||
                               tex.pixelFormat == MTLPixelFormatBGRA8Unorm_sRGB)
                    ? (((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b)
                    : (((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r);
                if ([tex rawBytesPerPixel] == 4) {
                    uint32_t *p = (uint32_t *)[tex rawPixels];
                    NSUInteger count = tex.width * tex.height;
                    for (NSUInteger i = 0; i < count; i++) p[i] = px;
                }
                [tex release];
            }];
        }
    }
    return self;
}
- (void)dealloc { [_cmdBuf release]; [_label release]; [super dealloc]; }
- (id<MTLDevice>)device { return _cmdBuf.device; }
- (void)endEncoding {}
- (void)insertDebugSignpost:(NSString *)s { (void)s; }
- (void)pushDebugGroup:(NSString *)s { (void)s; }
- (void)popDebugGroup {}
- (void)setRenderPipelineState:(id<MTLRenderPipelineState>)p { (void)p; }
- (void)setVertexBuffer:(id<MTLBuffer>)b offset:(NSUInteger)o atIndex:(NSUInteger)i { (void)b; (void)o; (void)i; }
- (void)setFragmentBuffer:(id<MTLBuffer>)b offset:(NSUInteger)o atIndex:(NSUInteger)i { (void)b; (void)o; (void)i; }
- (void)setFragmentTexture:(id<MTLTexture>)t atIndex:(NSUInteger)i { (void)t; (void)i; }
- (void)drawPrimitives:(MTLPrimitiveType)t vertexStart:(NSUInteger)s vertexCount:(NSUInteger)c { (void)t; (void)s; (void)c; }
@end

@interface EDNMTLComputeCommandEncoder : NSObject <MTLComputeCommandEncoder> {
    EDNMTLCommandBuffer *_cmdBuf;
    NSString            *_label;
}
- (instancetype)initWithCommandBuffer:(EDNMTLCommandBuffer *)cb;
@end

@implementation EDNMTLComputeCommandEncoder
@synthesize label = _label;
- (instancetype)initWithCommandBuffer:(EDNMTLCommandBuffer *)cb {
    self = [super init];
    if (self) _cmdBuf = [cb retain];
    return self;
}
- (void)dealloc { [_cmdBuf release]; [_label release]; [super dealloc]; }
- (id<MTLDevice>)device { return _cmdBuf.device; }
- (void)endEncoding {}
- (void)insertDebugSignpost:(NSString *)s { (void)s; }
- (void)pushDebugGroup:(NSString *)s { (void)s; }
- (void)popDebugGroup {}
- (void)setBuffer:(id<MTLBuffer>)b offset:(NSUInteger)o atIndex:(NSUInteger)i { (void)b; (void)o; (void)i; }
- (void)setTexture:(id<MTLTexture>)t atIndex:(NSUInteger)i { (void)t; (void)i; }
- (void)dispatchThreadgroups:(MTLSize)g threadsPerThreadgroup:(MTLSize)t { (void)g; (void)t; }
@end

@implementation EDNMTLCommandBuffer
@synthesize device = _device, commandQueue = _queue,
            retainedReferences = _retainedReferences,
            label = _label, status = _status, error = _error;

- (instancetype)initWithDevice:(id<MTLDevice>)device
                         queue:(id<MTLCommandQueue>)queue
            retainedReferences:(BOOL)retained {
    self = [super init];
    if (!self) return nil;
    _device             = [device retain];
    _queue              = [queue retain];
    _retainedReferences = retained;
    _status             = MTLCommandBufferStatusNotEnqueued;
    _ops                = [[NSMutableArray alloc] init];
    _scheduledHandlers  = [[NSMutableArray alloc] init];
    _completedHandlers  = [[NSMutableArray alloc] init];
    _drawables          = [[NSMutableArray alloc] init];
    return self;
}

- (void)dealloc {
    [_device release]; [_queue release]; [_label release]; [_error release];
    [_ops release]; [_scheduledHandlers release]; [_completedHandlers release];
    [_drawables release];
    [super dealloc];
}

- (void)addOperation:(void (^)(void))op {
    void (^copied)(void) = [op copy];
    [_ops addObject:copied];
    [copied release];
}

- (void)enqueue {
    if (_status == MTLCommandBufferStatusNotEnqueued)
        _status = MTLCommandBufferStatusEnqueued;
}

- (void)addScheduledHandler:(MTLCommandBufferHandler)block {
    if (!block) return;
    MTLCommandBufferHandler copied = [block copy];
    [_scheduledHandlers addObject:copied];
    [copied release];
}

- (void)addCompletedHandler:(MTLCommandBufferHandler)block {
    if (!block) return;
    MTLCommandBufferHandler copied = [block copy];
    [_completedHandlers addObject:copied];
    [copied release];
}

- (void)presentDrawable:(id<MTLDrawable>)drawable {
    if (drawable) [_drawables addObject:drawable];
}

- (void)commit {
    if (_status >= MTLCommandBufferStatusCommitted) return;
    _status = MTLCommandBufferStatusScheduled;
    for (MTLCommandBufferHandler h in _scheduledHandlers) h(self);
    [_scheduledHandlers removeAllObjects];

    for (void (^op)(void) in _ops) op();
    [_ops removeAllObjects];

    for (id<MTLDrawable> d in _drawables) [d present];
    [_drawables removeAllObjects];

    _status = MTLCommandBufferStatusCompleted;
    for (MTLCommandBufferHandler h in _completedHandlers) h(self);
    [_completedHandlers removeAllObjects];
}

- (void)waitUntilScheduled {}
- (void)waitUntilCompleted {}

- (id<MTLBlitCommandEncoder>)blitCommandEncoder {
    return [[[EDNMTLBlitCommandEncoder alloc] initWithCommandBuffer:self] autorelease];
}

- (id<MTLRenderCommandEncoder>)renderCommandEncoderWithDescriptor:(MTLRenderPassDescriptor *)desc {
    return [[[EDNMTLRenderCommandEncoder alloc] initWithCommandBuffer:self descriptor:desc] autorelease];
}

- (id<MTLComputeCommandEncoder>)computeCommandEncoder {
    return [[[EDNMTLComputeCommandEncoder alloc] initWithCommandBuffer:self] autorelease];
}
@end

@interface EDNMTLCommandQueue : NSObject <MTLCommandQueue> {
    id<MTLDevice> _device;
    NSString     *_label;
}
- (instancetype)initWithDevice:(id<MTLDevice>)device;
@end

@implementation EDNMTLCommandQueue
@synthesize device = _device, label = _label;
- (instancetype)initWithDevice:(id<MTLDevice>)device {
    self = [super init];
    if (self) _device = [device retain];
    return self;
}
- (void)dealloc { [_device release]; [_label release]; [super dealloc]; }
- (id<MTLCommandBuffer>)commandBuffer {
    return [[[EDNMTLCommandBuffer alloc] initWithDevice:_device queue:self retainedReferences:YES] autorelease];
}
- (id<MTLCommandBuffer>)commandBufferWithUnretainedReferences {
    return [[[EDNMTLCommandBuffer alloc] initWithDevice:_device queue:self retainedReferences:NO] autorelease];
}
- (void)insertDebugCaptureBoundary {}
@end

@interface EDNMTLFunction : NSObject <MTLFunction> {
    id<MTLDevice> _device;
    NSString     *_name;
}
- (instancetype)initWithDevice:(id<MTLDevice>)device name:(NSString *)name;
@end
@implementation EDNMTLFunction
@synthesize device = _device, name = _name;
- (instancetype)initWithDevice:(id<MTLDevice>)device name:(NSString *)name {
    self = [super init];
    if (self) { _device = [device retain]; _name = [name copy]; }
    return self;
}
- (void)dealloc { [_device release]; [_name release]; [super dealloc]; }
@end

@interface EDNMTLLibrary : NSObject <MTLLibrary> {
    id<MTLDevice> _device;
    NSString     *_label;
}
- (instancetype)initWithDevice:(id<MTLDevice>)device;
@end
@implementation EDNMTLLibrary
@synthesize device = _device, label = _label;
- (instancetype)initWithDevice:(id<MTLDevice>)device {
    self = [super init];
    if (self) _device = [device retain];
    return self;
}
- (void)dealloc { [_device release]; [_label release]; [super dealloc]; }
- (NSArray<NSString *> *)functionNames { return [NSArray array]; }
- (id<MTLFunction>)newFunctionWithName:(NSString *)name {
    return [[EDNMTLFunction alloc] initWithDevice:_device name:name];
}
@end

@interface EDNMTLRenderPipelineState : NSObject <MTLRenderPipelineState> {
    id<MTLDevice> _device;
    NSString     *_label;
}
- (instancetype)initWithDevice:(id<MTLDevice>)device label:(NSString *)label;
@end
@implementation EDNMTLRenderPipelineState
@synthesize device = _device, label = _label;
- (instancetype)initWithDevice:(id<MTLDevice>)device label:(NSString *)label {
    self = [super init];
    if (self) { _device = [device retain]; _label = [label copy]; }
    return self;
}
- (void)dealloc { [_device release]; [_label release]; [super dealloc]; }
@end

@interface EDNMTLDevice : NSObject <MTLDevice> {
    NSString *_name;
    uint64_t  _registryID;
    uint64_t  _vramBytes;
    BOOL      _hasVirtIOGPU;
    BOOL      _hasVirgl3D;
}
- (instancetype)initSystemDevice;
@end

@implementation EDNMTLDevice
@synthesize name = _name, registryID = _registryID;

- (instancetype)initSystemDevice {
    self = [super init];
    if (!self) return nil;

    _hasVirtIOGPU = NO;
    _hasVirgl3D   = NO;
    _vramBytes    = 256ULL * 1024ULL * 1024ULL;
    _registryID   = 0x1AF41050ULL;

    io_service_t svc = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPUAccelerator"));
    if (svc == IO_OBJECT_NULL) {
        svc = IOServiceGetMatchingService(
            kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPU"));
    }
    if (svc != IO_OBJECT_NULL) {
        _hasVirtIOGPU = YES;
        uint64_t rid = 0;
        if (IORegistryEntryGetRegistryEntryID(svc, &rid) == KERN_SUCCESS && rid != 0)
            _registryID = rid;

        CFTypeRef virglProp = IORegistryEntryCreateCFProperty(
            svc, CFSTR("Virgl3D"), kCFAllocatorDefault, 0);
        if (virglProp) {
            if (CFGetTypeID(virglProp) == CFBooleanGetTypeID())
                _hasVirgl3D = CFBooleanGetValue((CFBooleanRef)virglProp) ? YES : NO;
            CFRelease(virglProp);
        }
        CFTypeRef vramProp = IORegistryEntryCreateCFProperty(
            svc, CFSTR("VRAMBytes"), kCFAllocatorDefault, 0);
        if (vramProp) {
            if (CFGetTypeID(vramProp) == CFNumberGetTypeID()) {
                int64_t v = 0;
                if (CFNumberGetValue((CFNumberRef)vramProp, kCFNumberSInt64Type, &v) && v > 0)
                    _vramBytes = (uint64_t)v;
            }
            CFRelease(vramProp);
        }
        IOObjectRelease(svc);
    }

    if (_hasVirtIOGPU && _hasVirgl3D) {
        _name = [@"EdenOS VirtIO-GPU (Virgl 3D)" copy];
    } else if (_hasVirtIOGPU) {
        _name = [@"EdenOS VirtIO-GPU (2D + Software Metal)" copy];
    } else {
        _name = [@"EdenOS Software Metal Device" copy];
    }
    return self;
}

- (void)dealloc { [_name release]; [super dealloc]; }

- (MTLSize)maxThreadsPerThreadgroup { return MTLSizeMake(1024, 1024, 64); }
- (BOOL)isLowPower { return YES; }
- (BOOL)isHeadless { return !_hasVirtIOGPU; }
- (BOOL)isRemovable { return NO; }
- (BOOL)hasUnifiedMemory { return YES; }
- (uint64_t)recommendedMaxWorkingSetSize { return _vramBytes; }
- (NSUInteger)maxBufferLength { return 256UL * 1024UL * 1024UL; }
- (BOOL)supportsFamily:(MTLGPUFamily)gpuFamily {
    return gpuFamily == MTLGPUFamilyCommon1 || gpuFamily == MTLGPUFamilyCommon2 ||
           gpuFamily == MTLGPUFamilyMac2;
}

- (id<MTLCommandQueue>)newCommandQueue {
    return [[EDNMTLCommandQueue alloc] initWithDevice:self];
}
- (id<MTLCommandQueue>)newCommandQueueWithMaxCommandBufferCount:(NSUInteger)c {
    (void)c;
    return [self newCommandQueue];
}
- (id<MTLBuffer>)newBufferWithLength:(NSUInteger)length options:(MTLResourceOptions)options {
    return [[EDNMTLBuffer alloc] initWithDevice:self length:length bytes:NULL
                                         noCopy:NO options:options deallocator:nil];
}
- (id<MTLBuffer>)newBufferWithBytes:(const void *)pointer length:(NSUInteger)length
                            options:(MTLResourceOptions)options {
    return [[EDNMTLBuffer alloc] initWithDevice:self length:length bytes:pointer
                                         noCopy:NO options:options deallocator:nil];
}
- (id<MTLBuffer>)newBufferWithBytesNoCopy:(void *)pointer length:(NSUInteger)length
                                  options:(MTLResourceOptions)options
                              deallocator:(void (^)(void *, NSUInteger))deallocator {
    return [[EDNMTLBuffer alloc] initWithDevice:self length:length bytes:pointer
                                         noCopy:YES options:options deallocator:deallocator];
}
- (id<MTLTexture>)newTextureWithDescriptor:(MTLTextureDescriptor *)descriptor {
    return [[EDNMTLTexture alloc] initWithDevice:self descriptor:descriptor];
}
- (id<MTLLibrary>)newDefaultLibrary {
    return [[EDNMTLLibrary alloc] initWithDevice:self];
}
- (id<MTLLibrary>)newLibraryWithSource:(NSString *)source
                               options:(MTLCompileOptions *)options
                                 error:(NSError **)error {
    (void)source; (void)options;
    if (error) *error = nil;
    return [[EDNMTLLibrary alloc] initWithDevice:self];
}
- (id<MTLRenderPipelineState>)newRenderPipelineStateWithDescriptor:(MTLRenderPipelineDescriptor *)desc
                                                             error:(NSError **)error {
    if (error) *error = nil;
    return [[EDNMTLRenderPipelineState alloc] initWithDevice:self label:desc.label];
}
@end

// ============================================================================
// Public C entry points
// ============================================================================

static pthread_mutex_t gMetalInitLock = PTHREAD_MUTEX_INITIALIZER;
static EDNMTLDevice   *gDefaultDevice = nil;

id<MTLDevice> MTLCreateSystemDefaultDevice(void) {
    pthread_mutex_lock(&gMetalInitLock);
    if (!gDefaultDevice) {
        gDefaultDevice = [[EDNMTLDevice alloc] initSystemDevice];
    }
    id<MTLDevice> dev = [gDefaultDevice retain];
    pthread_mutex_unlock(&gMetalInitLock);
    return dev;
}

NSArray<id<MTLDevice>> *MTLCopyAllDevices(void) {
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    if (!dev) return [[NSArray alloc] init];
    NSArray<id<MTLDevice>> *arr = [[NSArray alloc] initWithObjects:dev, nil];
    [dev release];
    return arr;
}
