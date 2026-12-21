/* SPDX-License-Identifier: MPL-2.0 */
#import <AVFoundation/AVPlayerLayer.h>
#import <CoreVideo/CVPixelBufferIOSurface.h>
#import <IOSurface/IOSurface.h>

AVLayerVideoGravity const AVLayerVideoGravityResizeAspect     = @"AVLayerVideoGravityResizeAspect";
AVLayerVideoGravity const AVLayerVideoGravityResizeAspectFill = @"AVLayerVideoGravityResizeAspectFill";
AVLayerVideoGravity const AVLayerVideoGravityResize           = @"AVLayerVideoGravityResize";

@interface AVPlayer (AVPlayerLayerInternal)
- (void)_attachPlayerLayer:(AVPlayerLayer *)layer;
- (void)_detachPlayerLayer:(AVPlayerLayer *)layer;
@end

@implementation AVPlayerLayer {
    AVPlayer *_player;
    AVLayerVideoGravity _videoGravity;
    BOOL _readyForDisplay;
    CVPixelBufferRef _currentPixelBuffer;
    CGSize _naturalSize;
}

+ (AVPlayerLayer *)playerLayerWithPlayer:(AVPlayer *)player {
    AVPlayerLayer *layer = [[self alloc] init];
    layer.player = player;
    return layer;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _videoGravity = AVLayerVideoGravityResizeAspect;
        _readyForDisplay = NO;
        _currentPixelBuffer = NULL;
        _naturalSize = CGSizeZero;
    }
    return self;
}

- (void)dealloc {
    if (_player) {
        [_player _detachPlayerLayer:self];
    }
    if (_currentPixelBuffer) {
        CVPixelBufferRelease(_currentPixelBuffer);
        _currentPixelBuffer = NULL;
    }
}

- (AVPlayer *)player {
    return _player;
}

- (void)setPlayer:(AVPlayer *)player {
    if (_player == player) return;
    if (_player) {
        [_player _detachPlayerLayer:self];
    }
    _player = player;
    if (_player) {
        [_player _attachPlayerLayer:self];
    } else {
        if (_currentPixelBuffer) {
            CVPixelBufferRelease(_currentPixelBuffer);
            _currentPixelBuffer = NULL;
        }
        self.contents = nil;
        _readyForDisplay = NO;
        _naturalSize = CGSizeZero;
    }
}

- (AVLayerVideoGravity)videoGravity {
    return _videoGravity ?: AVLayerVideoGravityResizeAspect;
}

- (void)setVideoGravity:(AVLayerVideoGravity)videoGravity {
    _videoGravity = videoGravity ? [videoGravity copy] : AVLayerVideoGravityResizeAspect;
    [self setNeedsDisplay];
}

- (BOOL)isReadyForDisplay {
    return _readyForDisplay;
}

- (CGRect)videoRect {
    CGRect b = self.bounds;
    if (!_readyForDisplay || _naturalSize.width <= 0.0 || _naturalSize.height <= 0.0 ||
        b.size.width <= 0.0 || b.size.height <= 0.0) {
        return CGRectZero;
    }
    if ([self.videoGravity isEqualToString:AVLayerVideoGravityResize]) {
        return b;
    }
    CGFloat srcAspect = _naturalSize.width / _naturalSize.height;
    CGFloat dstAspect = b.size.width / b.size.height;
    BOOL fill = [self.videoGravity isEqualToString:AVLayerVideoGravityResizeAspectFill];
    CGFloat w, h;
    if ((!fill && srcAspect > dstAspect) || (fill && srcAspect < dstAspect)) {
        w = b.size.width;
        h = w / srcAspect;
    } else {
        h = b.size.height;
        w = h * srcAspect;
    }
    CGFloat x = b.origin.x + (b.size.width - w) * 0.5;
    CGFloat y = b.origin.y + (b.size.height - h) * 0.5;
    return CGRectMake(x, y, w, h);
}

- (void)_presentPixelBuffer:(CVPixelBufferRef)pb pts:(CMTime)pts {
    (void)pts;
    if (!pb) return;
    CVPixelBufferRetain(pb);
    if (_currentPixelBuffer) {
        CVPixelBufferRelease(_currentPixelBuffer);
    }
    _currentPixelBuffer = pb;
    _naturalSize = CGSizeMake((CGFloat)CVPixelBufferGetWidth(pb), (CGFloat)CVPixelBufferGetHeight(pb));

    IOSurfaceRef surf = CVPixelBufferGetIOSurface(pb);
    if (surf) {
        self.contents = (__bridge id)surf;
    }
    _readyForDisplay = YES;
    [self setNeedsDisplay];
}

@end
