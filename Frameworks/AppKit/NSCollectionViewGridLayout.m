/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionViewGridLayout implementation. */
#import "NSCollectionViewGridLayout.h"

@implementation NSCollectionViewGridLayout {
    NSUInteger _maximumNumberOfRows;
    NSUInteger _maximumNumberOfColumns;
    NSSize _minimumItemSize;
    NSSize _maximumItemSize;
    NSEdgeInsets _margins;
    CGFloat _minimumInteritemSpacing;
    CGFloat _minimumLineSpacing;
    NSArray *_backgroundColors;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _maximumNumberOfRows = 0;
        _maximumNumberOfColumns = 0;
        _minimumItemSize = NSZeroSize;
        _maximumItemSize = NSZeroSize;
        _margins = NSEdgeInsetsZero;
        _minimumInteritemSpacing = 0.0;
        _minimumLineSpacing = 0.0;
        _backgroundColors = nil;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil && [coder allowsKeyedCoding]) {
        _maximumNumberOfRows = (NSUInteger)[coder decodeIntegerForKey:@"NSMaximumNumberOfRows"];
        _maximumNumberOfColumns = (NSUInteger)[coder decodeIntegerForKey:@"NSMaximumNumberOfColumns"];
        _minimumItemSize = [coder decodeSizeForKey:@"NSMinimumItemSize"];
        _maximumItemSize = [coder decodeSizeForKey:@"NSMaximumItemSize"];
        _margins.top = [coder decodeDoubleForKey:@"NSMarginsTop"];
        _margins.left = [coder decodeDoubleForKey:@"NSMarginsLeft"];
        _margins.bottom = [coder decodeDoubleForKey:@"NSMarginsBottom"];
        _margins.right = [coder decodeDoubleForKey:@"NSMarginsRight"];
        _minimumInteritemSpacing = [coder decodeDoubleForKey:@"NSMinimumInteritemSpacing"];
        _minimumLineSpacing = [coder decodeDoubleForKey:@"NSMinimumLineSpacing"];
        NSArray *colors = [coder decodeObjectForKey:@"NSBackgroundColors"];
        if ([colors isKindOfClass:[NSArray class]])
            _backgroundColors = [colors copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if (![coder allowsKeyedCoding])
        return;
    [coder encodeInteger:(NSInteger)_maximumNumberOfRows forKey:@"NSMaximumNumberOfRows"];
    [coder encodeInteger:(NSInteger)_maximumNumberOfColumns forKey:@"NSMaximumNumberOfColumns"];
    [coder encodeSize:_minimumItemSize forKey:@"NSMinimumItemSize"];
    [coder encodeSize:_maximumItemSize forKey:@"NSMaximumItemSize"];
    [coder encodeDouble:_margins.top forKey:@"NSMarginsTop"];
    [coder encodeDouble:_margins.left forKey:@"NSMarginsLeft"];
    [coder encodeDouble:_margins.bottom forKey:@"NSMarginsBottom"];
    [coder encodeDouble:_margins.right forKey:@"NSMarginsRight"];
    [coder encodeDouble:_minimumInteritemSpacing forKey:@"NSMinimumInteritemSpacing"];
    [coder encodeDouble:_minimumLineSpacing forKey:@"NSMinimumLineSpacing"];
    if (_backgroundColors != nil)
        [coder encodeObject:_backgroundColors forKey:@"NSBackgroundColors"];
}

- (void)dealloc {
    [_backgroundColors release];
    [super dealloc];
}

- (NSUInteger)maximumNumberOfRows {
    return _maximumNumberOfRows;
}

- (void)setMaximumNumberOfRows:(NSUInteger)value {
    if (_maximumNumberOfRows != value) {
        _maximumNumberOfRows = value;
        [self invalidateLayout];
    }
}

- (NSUInteger)maximumNumberOfColumns {
    return _maximumNumberOfColumns;
}

- (void)setMaximumNumberOfColumns:(NSUInteger)value {
    if (_maximumNumberOfColumns != value) {
        _maximumNumberOfColumns = value;
        [self invalidateLayout];
    }
}

- (NSSize)minimumItemSize {
    return _minimumItemSize;
}

- (void)setMinimumItemSize:(NSSize)value {
    if (!NSEqualSizes(_minimumItemSize, value)) {
        _minimumItemSize = value;
        [self invalidateLayout];
    }
}

- (NSSize)maximumItemSize {
    return _maximumItemSize;
}

- (void)setMaximumItemSize:(NSSize)value {
    if (!NSEqualSizes(_maximumItemSize, value)) {
        _maximumItemSize = value;
        [self invalidateLayout];
    }
}

- (NSEdgeInsets)margins {
    return _margins;
}

- (void)setMargins:(NSEdgeInsets)value {
    if (_margins.top != value.top || _margins.left != value.left ||
        _margins.bottom != value.bottom || _margins.right != value.right) {
        _margins = value;
        [self invalidateLayout];
    }
}

- (CGFloat)minimumInteritemSpacing {
    return _minimumInteritemSpacing;
}

- (void)setMinimumInteritemSpacing:(CGFloat)value {
    if (_minimumInteritemSpacing != value) {
        _minimumInteritemSpacing = value;
        [self invalidateLayout];
    }
}

- (CGFloat)minimumLineSpacing {
    return _minimumLineSpacing;
}

- (void)setMinimumLineSpacing:(CGFloat)value {
    if (_minimumLineSpacing != value) {
        _minimumLineSpacing = value;
        [self invalidateLayout];
    }
}

- (NSArray *)backgroundColors {
    return _backgroundColors;
}

- (void)setBackgroundColors:(NSArray *)backgroundColors {
    NSArray *copy = [backgroundColors copy];
    [_backgroundColors release];
    _backgroundColors = copy;
    [self invalidateLayout];
}

@end
