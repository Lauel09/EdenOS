/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionViewTransitionLayout implementation. */
#import "NSCollectionViewTransitionLayout.h"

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
    (void)value;
    (void)key;
    /* Host value lookup reports zero while not driving a live transition. */
}

- (CGFloat)valueForAnimatedKey:(NSString *)key {
    (void)key;
    return 0.0;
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
