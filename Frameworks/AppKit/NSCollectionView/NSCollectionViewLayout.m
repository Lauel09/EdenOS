/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSCollectionViewLayout.m — Modern macOS 10.11+ NSCollectionView layout base classes
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSCollectionViewLayout.h>
#import <AppKit/NSCollectionView.h>

@implementation NSCollectionViewLayoutAttributes

@synthesize frame = _frame;
@synthesize alpha = _alpha;
@synthesize zIndex = _zIndex;
@synthesize hidden = _hidden;
@synthesize floating = _floating;
@synthesize indexPath = _indexPath;
@synthesize representedElementCategory = _representedElementCategory;
@synthesize representedElementKind = _representedElementKind;

- (id)init {
    self = [super init];
    if (self != nil) {
        _frame = NSZeroRect;
        _alpha = 1.0;
        _zIndex = 0;
        _hidden = NO;
        _floating = NO;
        _representedElementCategory = NSCollectionElementCategoryItem;
        _transform = CGAffineTransformIdentity;
    }
    return self;
}

- (void)dealloc {
    [_indexPath release];
    [_representedElementKind release];
    [super dealloc];
}

+ (instancetype)layoutAttributesForItemWithIndexPath:(NSIndexPath *)indexPath {
    NSCollectionViewLayoutAttributes *attrs = [[[self alloc] init] autorelease];
    attrs->_indexPath = [indexPath retain];
    attrs->_representedElementCategory = NSCollectionElementCategoryItem;
    return attrs;
}

+ (instancetype)layoutAttributesForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind
                                             withIndexPath:(NSIndexPath *)indexPath {
    NSCollectionViewLayoutAttributes *attrs = [[[self alloc] init] autorelease];
    attrs->_indexPath = [indexPath retain];
    attrs->_representedElementCategory = NSCollectionElementCategorySupplementaryView;
    attrs->_representedElementKind = [elementKind copy];
    return attrs;
}

+ (instancetype)layoutAttributesForDecorationViewOfKind:(NSString *)decorationViewKind
                                          withIndexPath:(NSIndexPath *)indexPath {
    NSCollectionViewLayoutAttributes *attrs = [[[self alloc] init] autorelease];
    attrs->_indexPath = [indexPath retain];
    attrs->_representedElementCategory = NSCollectionElementCategoryDecorationView;
    attrs->_representedElementKind = [decorationViewKind copy];
    return attrs;
}

- (NSSize)size {
    return _frame.size;
}

- (NSPoint)center {
    return NSMakePoint(NSMidX(_frame), NSMidY(_frame));
}

- (void)setCenter:(NSPoint)center {
    _frame.origin.x = center.x - _frame.size.width / 2.0;
    _frame.origin.y = center.y - _frame.size.height / 2.0;
}

- (void)setSize:(NSSize)size {
    NSPoint center = [self center];
    _frame.size = size;
    _frame.origin.x = center.x - size.width / 2.0;
    _frame.origin.y = center.y - size.height / 2.0;
}

- (NSRect)bounds {
    return NSMakeRect(0.0, 0.0, _frame.size.width, _frame.size.height);
}

- (void)setBounds:(NSRect)bounds {
    if (bounds.origin.x != 0.0 || bounds.origin.y != 0.0)
        [NSException raise:NSInternalInconsistencyException
                    format:@"NSCollectionViewLayoutAttributes bounds must be set with a (0,0) origin"];
    [self setSize:bounds.size];
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionViewLayoutAttributes *copy = [[[self class] allocWithZone:zone] init];
    copy->_frame = _frame;
    copy->_alpha = _alpha;
    copy->_zIndex = _zIndex;
    copy->_hidden = _hidden;
    copy->_floating = _floating;
    copy->_indexPath = [_indexPath copyWithZone:zone];
    copy->_representedElementCategory = _representedElementCategory;
    copy->_representedElementKind = [_representedElementKind copyWithZone:zone];
    copy->_transform = _transform;
    return copy;
}

- (BOOL)isEqual:(id)object {
    if (object == self) return YES;
    if (![object isKindOfClass:[NSCollectionViewLayoutAttributes class]]) return NO;
    NSCollectionViewLayoutAttributes *other = (NSCollectionViewLayoutAttributes *)object;
    if (_representedElementCategory != other->_representedElementCategory) return NO;
    if (!NSEqualRects(_frame, other->_frame)) return NO;
    if (_alpha != other->_alpha || _zIndex != other->_zIndex ||
        _hidden != other->_hidden || _floating != other->_floating) return NO;
    if (_indexPath != other->_indexPath && ![_indexPath isEqual:other->_indexPath]) return NO;
    if (_representedElementKind != other->_representedElementKind &&
        ![_representedElementKind isEqualToString:other->_representedElementKind]) return NO;
    if (!CGAffineTransformEqualToTransform(_transform, other->_transform)) return NO;
    return YES;
}

@end

@implementation NSCollectionViewLayoutInvalidationContext

@synthesize invalidateEverything = _invalidateEverything;
@synthesize invalidateDataSourceCounts = _invalidateDataSourceCounts;
@synthesize contentOffsetAdjustment = _contentOffsetAdjustment;
@synthesize contentSizeAdjustment = _contentSizeAdjustment;

- (id)init {
    self = [super init];
    if (self != nil) {
        _invalidatedItemIndexPaths = [[NSMutableSet alloc] init];
        _invalidatedSupplementaryIndexPaths = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_invalidatedItemIndexPaths release];
    [_invalidatedSupplementaryIndexPaths release];
    [super dealloc];
}

- (NSSet *)invalidatedItemIndexPaths {
    return [[_invalidatedItemIndexPaths copy] autorelease];
}

- (NSDictionary *)invalidatedSupplementaryIndexPaths {
    return [[_invalidatedSupplementaryIndexPaths copy] autorelease];
}

- (void)invalidateItemsAtIndexPaths:(NSSet *)indexPaths {
    if (indexPaths != nil)
        [_invalidatedItemIndexPaths unionSet:indexPaths];
}

- (void)invalidateSupplementaryElementsOfKind:(NSCollectionViewSupplementaryElementKind)elementKind
                                 atIndexPaths:(NSSet *)indexPaths {
    if (elementKind == nil || indexPaths == nil)
        return;
    NSMutableSet *set = [_invalidatedSupplementaryIndexPaths objectForKey:elementKind];
    if (set == nil) {
        set = [NSMutableSet set];
        [_invalidatedSupplementaryIndexPaths setObject:set forKey:elementKind];
    }
    [set unionSet:indexPaths];
}

- (void)_setInvalidateEverything:(BOOL)flag {
    _invalidateEverything = flag;
}

- (void)_setInvalidateDataSourceCounts:(BOOL)flag {
    _invalidateDataSourceCounts = flag;
}

@end

@implementation NSCollectionViewLayout

- (id)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self init];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (NSCollectionView *)collectionView {
    return _collectionView;
}

- (void)_setCollectionView:(NSCollectionView *)collectionView {
    _collectionView = collectionView;
}

+ (Class)invalidationContextClass {
    return [NSCollectionViewLayoutInvalidationContext class];
}

- (void)invalidateLayout {
    NSCollectionViewLayoutInvalidationContext *ctx = [[[[self class] invalidationContextClass] alloc] init];
    [ctx _setInvalidateEverything:YES];
    [self invalidateLayoutWithContext:ctx];
    [ctx release];
}

- (void)invalidateLayoutWithContext:(NSCollectionViewLayoutInvalidationContext *)context {
    (void)context;
    if (_collectionView != nil) {
        [_collectionView _noteLayoutInvalidated];
    }
}

- (void)prepareLayout {
    /* Subclasses override to compute layout geometry. */
}

- (NSSize)collectionViewContentSize {
    return NSZeroSize;
}

- (NSArray *)layoutAttributesForElementsInRect:(NSRect)rect {
    (void)rect;
    return [NSArray array];
}

- (NSCollectionViewLayoutAttributes *)layoutAttributesForItemAtIndexPath:(NSIndexPath *)indexPath {
    (void)indexPath;
    return nil;
}

- (NSCollectionViewLayoutAttributes *)layoutAttributesForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind
                                                                   atIndexPath:(NSIndexPath *)indexPath {
    (void)elementKind;
    (void)indexPath;
    return nil;
}

- (NSCollectionViewLayoutAttributes *)layoutAttributesForDecorationViewOfKind:(NSString *)decorationViewKind
                                                                atIndexPath:(NSIndexPath *)indexPath {
    (void)decorationViewKind;
    (void)indexPath;
    return nil;
}

- (BOOL)shouldInvalidateLayoutForBoundsChange:(NSRect)newBounds {
    (void)newBounds;
    return NO;
}

- (NSCollectionViewLayoutInvalidationContext *)invalidationContextForBoundsChange:(NSRect)newBounds {
    (void)newBounds;
    return [[[[[self class] invalidationContextClass] alloc] init] autorelease];
}

@end
