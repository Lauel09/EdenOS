/*
 * MetalKit.m - EdenOS MetalKit.framework implementation
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <MetalKit/MetalKit.h>

MTKTextureLoaderOption const MTKTextureLoaderOptionAllocateMipmaps = @"MTKTextureLoaderOptionAllocateMipmaps";
MTKTextureLoaderOption const MTKTextureLoaderOptionGenerateMipmaps = @"MTKTextureLoaderOptionGenerateMipmaps";
MTKTextureLoaderOption const MTKTextureLoaderOptionSRGB            = @"MTKTextureLoaderOptionSRGB";

@interface EDNMTKDrawable : NSObject <MTLDrawable> {
    id<MTLTexture> _texture;
}
@property (readonly) id<MTLTexture> texture;
- (instancetype)initWithTexture:(id<MTLTexture>)texture;
@end

@implementation EDNMTKDrawable
@synthesize texture = _texture;
- (instancetype)initWithTexture:(id<MTLTexture>)texture {
    self = [super init];
    if (self) _texture = [texture retain];
    return self;
}
- (void)dealloc { [_texture release]; [super dealloc]; }
- (void)present {}
- (void)presentAtTime:(CFTimeInterval)t { (void)t; }
@end

@implementation MTKView {
    id<MTKViewDelegate> _delegate;
    id<MTLDevice>       _device;
    CGRect              _frame;
    CGSize              _drawableSize;
    MTLPixelFormat      _colorPixelFormat;
    MTLPixelFormat      _depthStencilPixelFormat;
    MTLClearColor       _clearColor;
    double              _clearDepth;
    NSInteger           _preferredFramesPerSecond;
    BOOL                _paused;
    BOOL                _enableSetNeedsDisplay;
    BOOL                _framebufferOnly;
    id<MTLTexture>      _colorTexture;
    EDNMTKDrawable     *_drawable;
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
    if (!self) return nil;
    _frame                    = frameRect;
    _drawableSize             = frameRect.size;
    _device                   = device ? [device retain] : MTLCreateSystemDefaultDevice();
    _colorPixelFormat         = MTLPixelFormatBGRA8Unorm;
    _depthStencilPixelFormat  = MTLPixelFormatInvalid;
    _clearColor               = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    _clearDepth               = 1.0;
    _preferredFramesPerSecond = 60;
    _paused                   = NO;
    _enableSetNeedsDisplay    = NO;
    _framebufferOnly          = YES;
    return self;
}

- (instancetype)init {
    return [self initWithFrame:CGRectMake(0, 0, 640, 480) device:nil];
}

- (void)dealloc {
    [_drawable release];
    [_colorTexture release];
    [_device release];
    [super dealloc];
}

- (void)_ensureDrawable {
    NSUInteger w = _drawableSize.width  > 0 ? (NSUInteger)_drawableSize.width  : 1;
    NSUInteger h = _drawableSize.height > 0 ? (NSUInteger)_drawableSize.height : 1;
    if (!_colorTexture || _colorTexture.width != w || _colorTexture.height != h ||
        _colorTexture.pixelFormat != _colorPixelFormat) {
        [_drawable release];
        [_colorTexture release];
        _drawable = nil;
        _colorTexture = nil;
        if (_device) {
            MTLTextureDescriptor *desc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:_colorPixelFormat
                                                                   width:w
                                                                  height:h
                                                               mipmapped:NO];
            desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
            _colorTexture = [_device newTextureWithDescriptor:desc];
            if (_colorTexture)
                _drawable = [[EDNMTKDrawable alloc] initWithTexture:_colorTexture];
        }
    }
}

- (id<MTLDrawable>)currentDrawable {
    [self _ensureDrawable];
    return _drawable;
}

- (MTLRenderPassDescriptor *)currentRenderPassDescriptor {
    [self _ensureDrawable];
    if (!_colorTexture) return nil;
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture     = _colorTexture;
    rpd.colorAttachments[0].loadAction  = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
    rpd.colorAttachments[0].clearColor  = _clearColor;
    return rpd;
}

- (void)draw {
    if (_delegate && [_delegate respondsToSelector:@selector(drawInMTKView:)]) {
        [_delegate drawInMTKView:self];
    }
}

- (void)releaseDrawables {
    [_drawable release];
    [_colorTexture release];
    _drawable = nil;
    _colorTexture = nil;
}
@end

@implementation MTKTextureLoader {
    id<MTLDevice> _device;
}
@synthesize device = _device;

- (instancetype)initWithDevice:(id<MTLDevice>)device {
    self = [super init];
    if (self) _device = device ? [device retain] : MTLCreateSystemDefaultDevice();
    return self;
}

- (void)dealloc {
    [_device release];
    [super dealloc];
}

- (id<MTLTexture>)newTextureWithData:(NSData *)data
                             options:(NSDictionary *)options
                               error:(NSError **)error {
    (void)options;
    if (error) *error = nil;
    if (!_device || !data || [data length] < 4) return nil;
    NSUInteger pixels = [data length] / 4;
    NSUInteger side = 1;
    while ((side + 1) * (side + 1) <= pixels) side++;
    MTLTextureDescriptor *desc =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                           width:side
                                                          height:side
                                                       mipmapped:NO];
    id<MTLTexture> tex = [_device newTextureWithDescriptor:desc];
    if (tex) {
        MTLRegion reg = MTLRegionMake2D(0, 0, side, side);
        [tex replaceRegion:reg mipmapLevel:0 withBytes:[data bytes] bytesPerRow:side * 4];
    }
    return tex;
}
@end
