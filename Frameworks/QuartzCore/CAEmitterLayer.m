/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CAEmitterLayer.h>

CAEmitterLayerEmitterShape const kCAEmitterLayerPoint = @"point";
CAEmitterLayerEmitterShape const kCAEmitterLayerLine = @"line";
CAEmitterLayerEmitterShape const kCAEmitterLayerRectangle = @"rectangle";
CAEmitterLayerEmitterShape const kCAEmitterLayerCuboid = @"cuboid";
CAEmitterLayerEmitterShape const kCAEmitterLayerCircle = @"circle";
CAEmitterLayerEmitterShape const kCAEmitterLayerSphere = @"sphere";

CAEmitterLayerEmitterMode const kCAEmitterLayerPoints = @"points";
CAEmitterLayerEmitterMode const kCAEmitterLayerOutline = @"outline";
CAEmitterLayerEmitterMode const kCAEmitterLayerSurface = @"surface";
CAEmitterLayerEmitterMode const kCAEmitterLayerVolume = @"volume";

CAEmitterLayerRenderMode const kCAEmitterLayerUnordered = @"unordered";
CAEmitterLayerRenderMode const kCAEmitterLayerOldestFirst = @"oldestFirst";
CAEmitterLayerRenderMode const kCAEmitterLayerOldestLast = @"oldestLast";
CAEmitterLayerRenderMode const kCAEmitterLayerBackToFront = @"backToFront";
CAEmitterLayerRenderMode const kCAEmitterLayerAdditive = @"additive";

@implementation CAEmitterLayer

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _birthRate = 1.0f;
        _lifetime = 1.0f;
        _emitterPosition = CGPointZero;
        _emitterZPosition = 0.0;
        _emitterSize = CGSizeZero;
        _emitterDepth = 0.0;
        _emitterShape = [kCAEmitterLayerPoint copy];
        _emitterMode = [kCAEmitterLayerVolume copy];
        _renderMode = [kCAEmitterLayerUnordered copy];
        _preservesDepth = NO;
        _velocity = 1.0f;
        _scale = 1.0f;
        _spin = 1.0f;
        _seed = 0;
    }
    return self;
}

- (void)dealloc {
    [_emitterCells release];
    [_emitterShape release];
    [_emitterMode release];
    [_renderMode release];
    [super dealloc];
}

- (NSArray *)emitterCells { return _emitterCells; }
- (void)setEmitterCells:(NSArray *)emitterCells {
    NSArray *copied = [emitterCells copy];
    [_emitterCells release];
    _emitterCells = copied;
}

- (float)birthRate { return _birthRate; }
- (void)setBirthRate:(float)birthRate { _birthRate = birthRate; }

- (float)lifetime { return _lifetime; }
- (void)setLifetime:(float)lifetime { _lifetime = lifetime; }

- (CGPoint)emitterPosition { return _emitterPosition; }
- (void)setEmitterPosition:(CGPoint)emitterPosition { _emitterPosition = emitterPosition; }

- (CGFloat)emitterZPosition { return _emitterZPosition; }
- (void)setEmitterZPosition:(CGFloat)emitterZPosition { _emitterZPosition = emitterZPosition; }

- (CGSize)emitterSize { return _emitterSize; }
- (void)setEmitterSize:(CGSize)emitterSize { _emitterSize = emitterSize; }

- (CGFloat)emitterDepth { return _emitterDepth; }
- (void)setEmitterDepth:(CGFloat)emitterDepth { _emitterDepth = emitterDepth; }

- (CAEmitterLayerEmitterShape)emitterShape { return _emitterShape; }
- (void)setEmitterShape:(CAEmitterLayerEmitterShape)emitterShape {
    NSString *copied = [emitterShape copy];
    [_emitterShape release];
    _emitterShape = copied;
}

- (CAEmitterLayerEmitterMode)emitterMode { return _emitterMode; }
- (void)setEmitterMode:(CAEmitterLayerEmitterMode)emitterMode {
    NSString *copied = [emitterMode copy];
    [_emitterMode release];
    _emitterMode = copied;
}

- (CAEmitterLayerRenderMode)renderMode { return _renderMode; }
- (void)setRenderMode:(CAEmitterLayerRenderMode)renderMode {
    NSString *copied = [renderMode copy];
    [_renderMode release];
    _renderMode = copied;
}

- (BOOL)preservesDepth { return _preservesDepth; }
- (void)setPreservesDepth:(BOOL)preservesDepth { _preservesDepth = preservesDepth; }

- (float)velocity { return _velocity; }
- (void)setVelocity:(float)velocity { _velocity = velocity; }

- (float)scale { return _scale; }
- (void)setScale:(float)scale { _scale = scale; }

- (float)spin { return _spin; }
- (void)setSpin:(float)spin { _spin = spin; }

- (unsigned int)seed { return _seed; }
- (void)setSeed:(unsigned int)seed { _seed = seed; }

@end
