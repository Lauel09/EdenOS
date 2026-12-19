/*
 * MetalKit.m - EdenOS MetalKit.framework backed by CAMetalLayer + IOSurface
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <MetalKit/MetalKit.h>

MTKTextureLoaderOption const MTKTextureLoaderOptionAllocateMipmaps = @"MTKTextureLoaderOptionAllocateMipmaps";
MTKTextureLoaderOption const MTKTextureLoaderOptionGenerateMipmaps = @"MTKTextureLoaderOptionGenerateMipmaps";
MTKTextureLoaderOption const MTKTextureLoaderOptionSRGB            = @"MTKTextureLoaderOptionSRGB";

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
    CAMetalLayer       *_metalLayer;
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
    _framebufferOnly          = NO;
    _metalLayer               = [[CAMetalLayer alloc] init];
    _metalLayer.device        = _device;
    _metalLayer.pixelFormat   = _colorPixelFormat;
    _metalLayer.drawableSize  = _drawableSize;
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
    NSUInteger w = _drawableSize.width  > 0 ? (NSUInteger)_drawableSize.width  : 1;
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
    if (!_currentDrawable || !_currentDrawable.texture) return nil;
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture     = _currentDrawable.texture;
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
