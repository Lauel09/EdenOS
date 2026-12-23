/*
 * MetalKit.m - EdenOS MetalKit.framework backed by CAMetalLayer + IOSurface
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <MetalKit/MetalKit.h>
#include <stdlib.h>
#include <string.h>

MTKTextureLoaderError const MTKTextureLoaderErrorDomain = @"MTKTextureLoaderErrorDomain";
MTKTextureLoaderError const MTKTextureLoaderErrorKey = @"MTKTextureLoaderErrorKey";

MTKTextureLoaderOption const MTKTextureLoaderOptionAllocateMipmaps =
    @"MTKTextureLoaderOptionAllocateMipmaps";
MTKTextureLoaderOption const MTKTextureLoaderOptionGenerateMipmaps =
    @"MTKTextureLoaderOptionGenerateMipmaps";
MTKTextureLoaderOption const MTKTextureLoaderOptionSRGB = @"MTKTextureLoaderOptionSRGB";
MTKTextureLoaderOption const MTKTextureLoaderOptionTextureUsage =
    @"MTKTextureLoaderOptionTextureUsage";
MTKTextureLoaderOption const MTKTextureLoaderOptionTextureCPUCacheMode =
    @"MTKTextureLoaderOptionTextureCPUCacheMode";
MTKTextureLoaderOption const MTKTextureLoaderOptionTextureStorageMode =
    @"MTKTextureLoaderOptionTextureStorageMode";
MTKTextureLoaderOption const MTKTextureLoaderOptionCubeLayout =
    @"MTKTextureLoaderOptionCubeLayout";
MTKTextureLoaderOption const MTKTextureLoaderOptionOrigin = @"MTKTextureLoaderOptionOrigin";
MTKTextureLoaderOption const MTKTextureLoaderOptionLoadAsArray =
    @"MTKTextureLoaderOptionLoadAsArray";

MTKTextureLoaderCubeLayout const MTKTextureLoaderCubeLayoutVertical =
    @"MTKTextureLoaderCubeLayoutVertical";

MTKTextureLoaderOrigin const MTKTextureLoaderOriginTopLeft = @"MTKTextureLoaderOriginTopLeft";
MTKTextureLoaderOrigin const MTKTextureLoaderOriginBottomLeft = @"MTKTextureLoaderOriginBottomLeft";
MTKTextureLoaderOrigin const MTKTextureLoaderOriginFlippedVertically =
    @"MTKTextureLoaderOriginFlippedVertically";

static NSError *mtk_loader_error(NSString *reason) {
    NSString *msg = reason ? reason : @"MTKTextureLoader error";
    NSDictionary *info = [NSDictionary dictionaryWithObjectsAndKeys:
        msg, MTKTextureLoaderErrorKey,
        msg, NSLocalizedDescriptionKey,
        nil];
    return [NSError errorWithDomain:MTKTextureLoaderErrorDomain code:0 userInfo:info];
}

static NSUInteger mtk_mip_levels(NSUInteger width, NSUInteger height) {
    NSUInteger dim = width > height ? width : height;
    NSUInteger levels = 1;
    while (dim > 1) {
        dim >>= 1;
        levels++;
    }
    return levels;
}

@implementation MTKView {
    id<MTKViewDelegate> _delegate;
    id<MTLDevice> _device;
    CGRect _frame;
    CGSize _drawableSize;
    MTLPixelFormat _colorPixelFormat;
    MTLPixelFormat _depthStencilPixelFormat;
    MTLClearColor _clearColor;
    double _clearDepth;
    NSInteger _preferredFramesPerSecond;
    BOOL _paused;
    BOOL _enableSetNeedsDisplay;
    BOOL _framebufferOnly;
    CAMetalLayer *_metalLayer;
    id<CAMetalDrawable> _currentDrawable;
}

@synthesize delegate = _delegate, device = _device, frame = _frame,
            drawableSize = _drawableSize, colorPixelFormat = _colorPixelFormat,
            depthStencilPixelFormat = _depthStencilPixelFormat,
            clearColor = _clearColor, clearDepth = _clearDepth,
            preferredFramesPerSecond = _preferredFramesPerSecond,
            paused = _paused, enableSetNeedsDisplay = _enableSetNeedsDisplay,
            framebufferOnly = _framebufferOnly;

- (instancetype)initWithFrame:(CGRect)frameRect device:(id<MTLDevice>)device {
    self = [super init];
    if (!self) {
        return nil;
    }
    _frame = frameRect;
    _drawableSize = frameRect.size;
    _device = device ? [device retain] : MTLCreateSystemDefaultDevice();
    _colorPixelFormat = MTLPixelFormatBGRA8Unorm;
    _depthStencilPixelFormat = MTLPixelFormatInvalid;
    _clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    _clearDepth = 1.0;
    _preferredFramesPerSecond = 60;
    _paused = NO;
    _enableSetNeedsDisplay = NO;
    _framebufferOnly = NO;
    _metalLayer = [[CAMetalLayer alloc] init];
    _metalLayer.device = _device;
    _metalLayer.pixelFormat = _colorPixelFormat;
    _metalLayer.drawableSize = _drawableSize;
    _metalLayer.framebufferOnly = NO;
    return self;
}

- (instancetype)init {
    return [self initWithFrame:CGRectMake(0, 0, 640, 480) device:nil];
}

- (void)dealloc {
    [_currentDrawable release];
    [_metalLayer release];
    [_device release];
    [super dealloc];
}

- (CAMetalLayer *)metalLayer {
    return _metalLayer;
}

- (void)_ensureDrawable {
    NSUInteger w = _drawableSize.width > 0 ? (NSUInteger)_drawableSize.width : 1;
    NSUInteger h = _drawableSize.height > 0 ? (NSUInteger)_drawableSize.height : 1;
    _metalLayer.device = _device;
    _metalLayer.pixelFormat = _colorPixelFormat;
    _metalLayer.drawableSize = CGSizeMake((CGFloat)w, (CGFloat)h);
    _metalLayer.framebufferOnly = _framebufferOnly;

    if (!_currentDrawable ||
        _currentDrawable.texture.width != w ||
        _currentDrawable.texture.height != h ||
        _currentDrawable.texture.pixelFormat != _colorPixelFormat) {
        [_currentDrawable release];
        _currentDrawable = [[_metalLayer nextDrawable] retain];
    }
}

- (id<MTLDrawable>)currentDrawable {
    [self _ensureDrawable];
    return _currentDrawable;
}

- (MTLRenderPassDescriptor *)currentRenderPassDescriptor {
    [self _ensureDrawable];
    if (!_currentDrawable || !_currentDrawable.texture) {
        return nil;
    }
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = _currentDrawable.texture;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
    rpd.colorAttachments[0].clearColor = _clearColor;
    return rpd;
}

- (void)draw {
    if (_delegate && [_delegate respondsToSelector:@selector(drawInMTKView:)]) {
        [_delegate drawInMTKView:self];
    }
}

- (void)releaseDrawables {
    [_currentDrawable release];
    _currentDrawable = nil;
}
@end

@implementation MTKTextureLoader {
    id<MTLDevice> _device;
}
@synthesize device = _device;

- (instancetype)initWithDevice:(id<MTLDevice>)device {
    self = [super init];
    if (self) {
        _device = device ? [device retain] : MTLCreateSystemDefaultDevice();
    }
    return self;
}

- (void)dealloc {
    [_device release];
    [super dealloc];
}

- (id<MTLTexture>)_newTextureFromRGBA:(const uint8_t *)rgba
                                width:(NSUInteger)width
                               height:(NSUInteger)height
                              options:(NSDictionary *)options
                                error:(NSError **)error {
    if (!_device) {
        if (error) {
            *error = mtk_loader_error(@"No Metal device");
        }
        return nil;
    }
    if (!rgba || width == 0 || height == 0) {
        if (error) {
            *error = mtk_loader_error(@"Invalid texture dimensions or pixel buffer");
        }
        return nil;
    }

    BOOL useSRGB = NO;
    id srgbObj = options ? [options objectForKey:MTKTextureLoaderOptionSRGB] : nil;
    if ([srgbObj isKindOfClass:[NSNumber class]]) {
        useSRGB = [srgbObj boolValue];
    }

    BOOL allocMips = NO;
    id allocMipsObj = options ? [options objectForKey:MTKTextureLoaderOptionAllocateMipmaps] : nil;
    if ([allocMipsObj isKindOfClass:[NSNumber class]] && [allocMipsObj boolValue]) {
        allocMips = YES;
    }
    id genMipsObj = options ? [options objectForKey:MTKTextureLoaderOptionGenerateMipmaps] : nil;
    if ([genMipsObj isKindOfClass:[NSNumber class]] && [genMipsObj boolValue]) {
        allocMips = YES;
    }

    MTLPixelFormat fmt = useSRGB ? MTLPixelFormatRGBA8Unorm_sRGB : MTLPixelFormatRGBA8Unorm;
    MTLTextureDescriptor *desc =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt
                                                           width:width
                                                          height:height
                                                       mipmapped:allocMips];
    if (allocMips) {
        desc.mipmapLevelCount = mtk_mip_levels(width, height);
    }

    MTLStorageMode storageMode = MTLStorageModeShared;
    id storageObj =
        options ? [options objectForKey:MTKTextureLoaderOptionTextureStorageMode] : nil;
    if ([storageObj isKindOfClass:[NSNumber class]]) {
        storageMode = (MTLStorageMode)[storageObj unsignedIntegerValue];
    }

    MTLTextureUsage usage = MTLTextureUsageShaderRead;
    id usageObj = options ? [options objectForKey:MTKTextureLoaderOptionTextureUsage] : nil;
    if ([usageObj isKindOfClass:[NSNumber class]]) {
        usage = (MTLTextureUsage)[usageObj unsignedIntegerValue];
    }

    MTLCPUCacheMode cpuCacheMode = MTLCPUCacheModeDefaultCache;
    id cacheObj =
        options ? [options objectForKey:MTKTextureLoaderOptionTextureCPUCacheMode] : nil;
    if ([cacheObj isKindOfClass:[NSNumber class]]) {
        cpuCacheMode = (MTLCPUCacheMode)[cacheObj unsignedIntegerValue];
    }

    desc.storageMode = storageMode;
    desc.usage = usage;
    desc.resourceOptions = (((MTLResourceOptions)storageMode & 0xFu) << 4) |
                           ((MTLResourceOptions)cpuCacheMode & 0xFu);

    id<MTLTexture> tex = [_device newTextureWithDescriptor:desc];
    if (!tex) {
        if (error) {
            *error = mtk_loader_error(@"Failed to allocate Metal texture");
        }
        return nil;
    }

    BOOL flipVertical = NO;
    id originObj = options ? [options objectForKey:MTKTextureLoaderOptionOrigin] : nil;
    if ([originObj isKindOfClass:[NSString class]]) {
        NSString *originStr = (NSString *)originObj;
        if ([originStr isEqualToString:MTKTextureLoaderOriginFlippedVertically] ||
            [originStr isEqualToString:MTKTextureLoaderOriginBottomLeft]) {
            flipVertical = YES;
        }
    }

    NSUInteger bytesPerRow = width * 4;
    const uint8_t *uploadPtr = rgba;
    uint8_t *flipped = NULL;
    if (flipVertical && height > 1) {
        flipped = (uint8_t *)malloc(bytesPerRow * height);
        if (flipped) {
            for (NSUInteger y = 0; y < height; y++) {
                memcpy(flipped + y * bytesPerRow,
                       rgba + (height - 1 - y) * bytesPerRow,
                       bytesPerRow);
            }
            uploadPtr = flipped;
        }
    }

    MTLRegion reg = MTLRegionMake2D(0, 0, width, height);
    [tex replaceRegion:reg mipmapLevel:0 withBytes:uploadPtr bytesPerRow:bytesPerRow];
    if (flipped) {
        free(flipped);
    }
    return tex;
}

- (id<MTLTexture>)newTextureWithCGImage:(CGImageRef)cgImage
                                options:(NSDictionary *)options
                                  error:(NSError **)error {
    if (error) {
        *error = nil;
    }
    if (!_device || !cgImage) {
        if (error) {
            *error = mtk_loader_error(@"Invalid device or CGImage");
        }
        return nil;
    }

    size_t width = CGImageGetWidth(cgImage);
    size_t height = CGImageGetHeight(cgImage);
    if (width == 0 || height == 0) {
        if (error) {
            *error = mtk_loader_error(@"CGImage has zero width or height");
        }
        return nil;
    }

    size_t bytesPerRow = width * 4;
    uint8_t *rgba = (uint8_t *)calloc(height, bytesPerRow);
    if (!rgba) {
        if (error) {
            *error = mtk_loader_error(@"Out of memory decoding CGImage");
        }
        return nil;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        rgba, width, height, 8, bytesPerRow, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(rgba);
        if (error) {
            *error = mtk_loader_error(@"Failed to create bitmap context");
        }
        return nil;
    }

    CGContextDrawImage(ctx, CGRectMake(0.0, 0.0, (CGFloat)width, (CGFloat)height), cgImage);
    CGContextRelease(ctx);

    id<MTLTexture> tex = [self _newTextureFromRGBA:rgba
                                             width:(NSUInteger)width
                                            height:(NSUInteger)height
                                           options:options
                                             error:error];
    free(rgba);
    return tex;
}

- (id<MTLTexture>)newTextureWithData:(NSData *)data
                             options:(NSDictionary *)options
                               error:(NSError **)error {
    if (error) {
        *error = nil;
    }
    if (!_device || !data || [data length] == 0) {
        if (error) {
            *error = mtk_loader_error(@"Invalid device or empty image data");
        }
        return nil;
    }

    CGImageSourceRef src = CGImageSourceCreateWithData((CFDataRef)data, NULL);
    if (src) {
        CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
        CFRelease(src);
        if (img) {
            id<MTLTexture> tex = [self newTextureWithCGImage:img options:options error:error];
            CGImageRelease(img);
            return tex;
        }
    }

    if (error) {
        *error = mtk_loader_error(@"Image decoding failed");
    }
    return nil;
}

- (id<MTLTexture>)newTextureWithContentsOfURL:(NSURL *)URL
                                      options:(NSDictionary *)options
                                        error:(NSError **)error {
    if (error) {
        *error = nil;
    }
    if (!_device || !URL) {
        if (error) {
            *error = mtk_loader_error(@"Invalid device or nil URL");
        }
        return nil;
    }

    NSError *readErr = nil;
    NSData *data = [NSData dataWithContentsOfURL:URL options:0 error:&readErr];
    if (!data) {
        if (error) {
            *error = mtk_loader_error(readErr ? [readErr localizedDescription]
                                              : @"Failed to read texture URL");
        }
        return nil;
    }
    return [self newTextureWithData:data options:options error:error];
}

- (NSArray *)newTexturesWithContentsOfURLs:(NSArray *)URLs
                                   options:(NSDictionary *)options
                                                     error:(NSError **)error {
    if (error) {
        *error = nil;
    }
    NSMutableArray *results = [[NSMutableArray alloc] initWithCapacity:[URLs count]];
    NSError *lastErr = nil;
    for (NSURL *url in URLs) {
        NSError *itemErr = nil;
        id<MTLTexture> tex = [self newTextureWithContentsOfURL:url options:options error:&itemErr];
        if (tex) {
            [results addObject:tex];
            [tex release];
        } else {
            [results addObject:[NSNull null]];
            if (itemErr) {
                lastErr = itemErr;
            }
        }
    }
    if (error && lastErr) {
        *error = lastErr;
    }
    return results;
}

- (void)newTextureWithContentsOfURL:(NSURL *)URL
                            options:(NSDictionary *)options
                  completionHandler:(MTKTextureLoaderCallback)completionHandler {
    NSError *err = nil;
    id<MTLTexture> tex = [self newTextureWithContentsOfURL:URL options:options error:&err];
    if (completionHandler) {
        completionHandler(tex, err);
    }
    [tex release];
}

- (void)newTextureWithData:(NSData *)data
                   options:(NSDictionary *)options
         completionHandler:(MTKTextureLoaderCallback)completionHandler {
    NSError *err = nil;
    id<MTLTexture> tex = [self newTextureWithData:data options:options error:&err];
    if (completionHandler) {
        completionHandler(tex, err);
    }
    [tex release];
}

- (void)newTextureWithCGImage:(CGImageRef)cgImage
                      options:(NSDictionary *)options
            completionHandler:(MTKTextureLoaderCallback)completionHandler {
    NSError *err = nil;
    id<MTLTexture> tex = [self newTextureWithCGImage:cgImage options:options error:&err];
    if (completionHandler) {
        completionHandler(tex, err);
    }
    [tex release];
}
@end
