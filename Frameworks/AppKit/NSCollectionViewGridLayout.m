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
    return [self init];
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
