/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* CALayer category for properties referenced by Firefox without modifying
 * CALayer.m (which is active on track/sublime-glsl).
 *
 * Defaults match host macOS 26.3.1:
 *   maskedCorners         = 0xF (all four corners)
 *   edgeAntialiasingMask  = 0xF (all four edges)
 *   contentsOpaque        = NO
 *   isGeometryFlipped     = NO
 *   preferredDynamicRange = @"standard"
 *
 * Rendering gaps: CALayer.m does not yet consume maskedCorners,
 * edgeAntialiasingMask, contentsOpaque, preferredDynamicRange, or
 * geometryFlipped during rendering/compositing. */

#import <QuartzCore/CALayer.h>
#import <objc/runtime.h>

static const char kEdenCALayerMaskedCornersKey = 0;
static const char kEdenCALayerEdgeAntialiasingMaskKey = 0;
static const char kEdenCALayerContentsOpaqueKey = 0;
static const char kEdenCALayerGeometryFlippedKey = 0;
static const char kEdenCALayerPreferredDynamicRangeKey = 0;

@implementation CALayer (EdenFirefoxProperties)

- (NSUInteger)maskedCorners {
    NSNumber *v = objc_getAssociatedObject(self, &kEdenCALayerMaskedCornersKey);
    return v != nil ? [v unsignedIntegerValue] : (NSUInteger)0xFu;
}

- (void)setMaskedCorners:(NSUInteger)corners {
    objc_setAssociatedObject(self, &kEdenCALayerMaskedCornersKey,
                             [NSNumber numberWithUnsignedInteger:corners],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (unsigned int)edgeAntialiasingMask {
    NSNumber *v = objc_getAssociatedObject(self, &kEdenCALayerEdgeAntialiasingMaskKey);
    return v != nil ? [v unsignedIntValue] : 0xFu;
}

- (void)setEdgeAntialiasingMask:(unsigned int)mask {
    objc_setAssociatedObject(self, &kEdenCALayerEdgeAntialiasingMaskKey,
                             [NSNumber numberWithUnsignedInt:mask],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (BOOL)contentsOpaque {
    NSNumber *v = objc_getAssociatedObject(self, &kEdenCALayerContentsOpaqueKey);
    return v != nil ? [v boolValue] : NO;
}

- (void)setContentsOpaque:(BOOL)opaque {
    objc_setAssociatedObject(self, &kEdenCALayerContentsOpaqueKey,
                             [NSNumber numberWithBool:(opaque ? YES : NO)],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (BOOL)isGeometryFlipped {
    NSNumber *v = objc_getAssociatedObject(self, &kEdenCALayerGeometryFlippedKey);
    return v != nil ? [v boolValue] : NO;
}

- (void)setGeometryFlipped:(BOOL)value {
    BOOL flipped = value ? YES : NO;
    BOOL prev = [self isGeometryFlipped];
    if (prev != flipped) {
        objc_setAssociatedObject(self, &kEdenCALayerGeometryFlippedKey,
                                 [NSNumber numberWithBool:flipped],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [self setNeedsLayout];
    }
}

- (NSString *)preferredDynamicRange {
    NSString *v = objc_getAssociatedObject(self, &kEdenCALayerPreferredDynamicRangeKey);
    return v != nil ? v : @"standard";
}

- (void)setPreferredDynamicRange:(NSString *)range {
    objc_setAssociatedObject(self, &kEdenCALayerPreferredDynamicRangeKey, range,
                             OBJC_ASSOCIATION_COPY_NONATOMIC);
}

@end
