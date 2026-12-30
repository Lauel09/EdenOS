/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionViewTransitionLayout implementation. */
#import "NSCollectionViewTransitionLayout.h"
#import <objc/runtime.h>
static char kCollectionTransitionAnimatedValuesKey;

@implementation NSCollectionViewTransitionLayout {
    NSCollectionViewLayout *_fromLayout;
    NSCollectionViewLayout *_toLayout;
    CGFloat _transitionProgress;
}

- (instancetype)init {
    [NSException raise:NSInternalInconsistencyException
                format:@"-[UICollectionViewTransitionLayout init] is not a valid initializer - use -initWithCurrentLayout:nextLayout: instead"];
    return nil;
}

- (instancetype)initWithCurrentLayout:(NSCollectionViewLayout *)currentLayout
                           nextLayout:(NSCollectionViewLayout *)newLayout {
    self = [super init];
    if (self != nil) {
        _fromLayout = [currentLayout retain];
        _toLayout = [newLayout retain];
        _transitionProgress = 0.0;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil && [coder allowsKeyedCoding]) {
        _fromLayout = [[coder decodeObjectForKey:@"NSCurrentLayout"] retain];
        _toLayout = [[coder decodeObjectForKey:@"NSNextLayout"] retain];
        _transitionProgress = [coder decodeDoubleForKey:@"NSTransitionProgress"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if (![coder allowsKeyedCoding])
        return;
    if (_fromLayout != nil)
        [coder encodeObject:_fromLayout forKey:@"NSCurrentLayout"];
    if (_toLayout != nil)
        [coder encodeObject:_toLayout forKey:@"NSNextLayout"];
    [coder encodeDouble:_transitionProgress forKey:@"NSTransitionProgress"];
}

- (void)dealloc {
    [_fromLayout release];
    [_toLayout release];
    [super dealloc];
}

- (NSCollectionViewLayout *)currentLayout {
    return _fromLayout;
}

- (NSCollectionViewLayout *)nextLayout {
    return _toLayout;
}

- (CGFloat)transitionProgress {
    return _transitionProgress;
}

- (void)setTransitionProgress:(CGFloat)progress {
    _transitionProgress = progress;
    [self invalidateLayout];
}

- (void)updateValue:(CGFloat)value forAnimatedKey:(NSString *)key {
    if (key == nil)
        return;
    NSMutableDictionary *values = objc_getAssociatedObject(self, &kCollectionTransitionAnimatedValuesKey);
    if (values == nil) {
        values = [NSMutableDictionary dictionary];
        objc_setAssociatedObject(self, &kCollectionTransitionAnimatedValuesKey, values, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    [values setObject:[NSNumber numberWithDouble:(double)value] forKey:key];
    [self invalidateLayout];
}

- (CGFloat)valueForAnimatedKey:(NSString *)key {
    NSDictionary *values = objc_getAssociatedObject(self, &kCollectionTransitionAnimatedValuesKey);
    NSNumber *value = [values objectForKey:key];
    return value != nil ? (CGFloat)[value doubleValue] : 0.0;
}

- (NSCollectionViewLayoutAttributes *)interpolatedLayoutAttributesFromLayoutAttributes:
                                                  (NSCollectionViewLayoutAttributes *)fromAttributes
                                                                toLayoutAttributes:
                                                  (NSCollectionViewLayoutAttributes *)toAttributes
                                                                          progress:(CGFloat)progress {
    NSCollectionViewLayoutAttributes *base = fromAttributes ?: toAttributes;
    if (base == nil)
        return nil;
    NSCollectionViewLayoutAttributes *out =
        [NSCollectionViewLayoutAttributes layoutAttributesForItemWithIndexPath:base.indexPath];
    if (fromAttributes != nil && toAttributes != nil) {
        NSRect f = fromAttributes.frame;
        NSRect g = toAttributes.frame;
        out.frame = NSMakeRect(f.origin.x + (g.origin.x - f.origin.x) * progress,
                               f.origin.y + (g.origin.y - f.origin.y) * progress,
                               f.size.width + (g.size.width - f.size.width) * progress,
                               f.size.height + (g.size.height - f.size.height) * progress);
        out.alpha = fromAttributes.alpha +
                    (toAttributes.alpha - fromAttributes.alpha) * progress;
        out.zIndex = (progress < 0.5) ? fromAttributes.zIndex : toAttributes.zIndex;
    } else {
        out.frame = base.frame;
        out.alpha = base.alpha;
        out.zIndex = base.zIndex;
    }
    return out;
}

- (NSSize)collectionViewContentSize {
    if ([self collectionView] == nil)
        return NSZeroSize;
    NSSize a = [_fromLayout collectionViewContentSize];
    NSSize b = [_toLayout collectionViewContentSize];
    CGFloat t = _transitionProgress;
    return NSMakeSize(a.width + (b.width - a.width) * t,
                      a.height + (b.height - a.height) * t);
}

@end
