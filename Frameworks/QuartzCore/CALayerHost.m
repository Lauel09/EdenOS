/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CALayerHost.h>

@implementation CALayerHost

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _contextId = 0;
        _preservesFlip = NO;
        _inheritsSecurity = NO;
        _resizesHostedContext = NO;
        _rendersAsynchronously = NO;
        _asynchronousOpaque = NO;
        _transformsToScreenSpace = NO;
        _sequestered = NO;
    }
    return self;
}

- (uint32_t)contextId { return _contextId; }
- (void)setContextId:(uint32_t)contextId { _contextId = contextId; }

- (BOOL)preservesFlip { return _preservesFlip; }
- (void)setPreservesFlip:(BOOL)preservesFlip { _preservesFlip = preservesFlip; }

- (BOOL)inheritsSecurity { return _inheritsSecurity; }
- (void)setInheritsSecurity:(BOOL)inheritsSecurity { _inheritsSecurity = inheritsSecurity; }

- (BOOL)resizesHostedContext { return _resizesHostedContext; }
- (void)setResizesHostedContext:(BOOL)resizesHostedContext { _resizesHostedContext = resizesHostedContext; }

- (BOOL)rendersAsynchronously { return _rendersAsynchronously; }
- (void)setRendersAsynchronously:(BOOL)rendersAsynchronously { _rendersAsynchronously = rendersAsynchronously; }

- (BOOL)asynchronousOpaque { return _asynchronousOpaque; }
- (void)setAsynchronousOpaque:(BOOL)asynchronousOpaque { _asynchronousOpaque = asynchronousOpaque; }

- (BOOL)transformsToScreenSpace { return _transformsToScreenSpace; }
- (void)setTransformsToScreenSpace:(BOOL)transformsToScreenSpace { _transformsToScreenSpace = transformsToScreenSpace; }

- (BOOL)sequestered { return _sequestered; }
- (void)setSequestered:(BOOL)sequestered { _sequestered = sequestered; }

@end
