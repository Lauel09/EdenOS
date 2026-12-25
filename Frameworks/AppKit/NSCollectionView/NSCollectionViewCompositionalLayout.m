/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSCollectionViewCompositionalLayout.m — Modern macOS 10.15+ Compositional Layout
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSCollectionViewCompositionalLayout.h>
#import <AppKit/NSCollectionView.h>
#import <AppKit/NSCollectionLayoutDecorationItem.h>
#import <math.h>

@interface _EdenLayoutContainer : NSObject <NSCollectionLayoutContainer> {
    NSSize _contentSize;
    NSDirectionalEdgeInsets _contentInsets;
}
- (id)initWithContentSize:(NSSize)size contentInsets:(NSDirectionalEdgeInsets)insets;
@end

@implementation _EdenLayoutContainer
- (id)initWithContentSize:(NSSize)size contentInsets:(NSDirectionalEdgeInsets)insets {
    self = [super init];
    if (self != nil) {
        _contentSize = size;
        _contentInsets = insets;
    }
    return self;
}
- (NSSize)contentSize { return _contentSize; }
- (NSDirectionalEdgeInsets)contentInsets { return _contentInsets; }
- (NSDirectionalEdgeInsets)effectiveContentInsets { return _contentInsets; }
- (NSSize)effectiveContentSize {
    return NSMakeSize(MAX(0.0, _contentSize.width - _contentInsets.leading - _contentInsets.trailing),
                      MAX(0.0, _contentSize.height - _contentInsets.top - _contentInsets.bottom));
}
@end

@interface _EdenLayoutEnvironment : NSObject <NSCollectionLayoutEnvironment> {
    id<NSCollectionLayoutContainer> _container;
}
- (id)initWithContainer:(id<NSCollectionLayoutContainer>)container;
@end

@implementation _EdenLayoutEnvironment
- (id)initWithContainer:(id<NSCollectionLayoutContainer>)container {
    self = [super init];
    if (self != nil) {
        _container = [container retain];
    }
    return self;
}
- (void)dealloc {
    [_container release];
    [super dealloc];
}
- (id<NSCollectionLayoutContainer>)container { return _container; }
@end

#pragma mark - NSCollectionLayoutDimension

@implementation NSCollectionLayoutDimension

+ (instancetype)fractionalWidthDimension:(CGFloat)fractionalWidth {
    NSCollectionLayoutDimension *d = [[[self alloc] init] autorelease];
    d->_dimension = fractionalWidth;
    d->_semantic = 0;
    return d;
}

+ (instancetype)fractionalHeightDimension:(CGFloat)fractionalHeight {
    NSCollectionLayoutDimension *d = [[[self alloc] init] autorelease];
    d->_dimension = fractionalHeight;
    d->_semantic = 1;
    return d;
}

+ (instancetype)absoluteDimension:(CGFloat)absoluteDimension {
    NSCollectionLayoutDimension *d = [[[self alloc] init] autorelease];
    d->_dimension = absoluteDimension;
    d->_semantic = 2;
    return d;
}

+ (instancetype)estimatedDimension:(CGFloat)estimatedDimension {
    NSCollectionLayoutDimension *d = [[[self alloc] init] autorelease];
    d->_dimension = estimatedDimension;
    d->_semantic = 3;
    return d;
}

- (BOOL)isFractionalWidth { return _semantic == 0; }
- (BOOL)isFractionalHeight { return _semantic == 1; }
- (BOOL)isAbsolute { return _semantic == 2; }
- (BOOL)isEstimated { return _semantic == 3; }
- (CGFloat)dimension { return _dimension; }

- (CGFloat)_resolvedValueForContainerSize:(NSSize)containerSize {
    switch (_semantic) {
        case 0: return containerSize.width * _dimension;
        case 1: return containerSize.height * _dimension;
        case 2:
        case 3:
        default: return _dimension;
    }
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutDimension *c = [[[self class] allocWithZone:zone] init];
    c->_dimension = _dimension;
    c->_semantic = _semantic;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSCollectionLayoutDimension class]])
        return NO;
    NSCollectionLayoutDimension *other = (NSCollectionLayoutDimension *)object;
    return _semantic == other->_semantic && _dimension == other->_dimension;
}

@end

#pragma mark - NSCollectionLayoutSize

@implementation NSCollectionLayoutSize

+ (instancetype)sizeWithWidthDimension:(NSCollectionLayoutDimension *)width
                       heightDimension:(NSCollectionLayoutDimension *)height {
    NSCollectionLayoutSize *s = [[[self alloc] init] autorelease];
    s->_widthDimension = [width retain];
    s->_heightDimension = [height retain];
    return s;
}

- (void)dealloc {
    [_widthDimension release];
    [_heightDimension release];
    [super dealloc];
}

- (NSCollectionLayoutDimension *)widthDimension { return _widthDimension; }
- (NSCollectionLayoutDimension *)heightDimension { return _heightDimension; }

- (NSSize)_resolvedSizeForContainerSize:(NSSize)containerSize {
    CGFloat w = [_widthDimension _resolvedValueForContainerSize:containerSize];
    CGFloat h = [_heightDimension _resolvedValueForContainerSize:containerSize];
    return NSMakeSize(MAX(0.0, w), MAX(0.0, h));
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutSize *c = [[[self class] allocWithZone:zone] init];
    c->_widthDimension = [_widthDimension retain];
    c->_heightDimension = [_heightDimension retain];
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSCollectionLayoutSize class]])
        return NO;
    NSCollectionLayoutSize *other = (NSCollectionLayoutSize *)object;
    return (_widthDimension == other->_widthDimension ||
            [_widthDimension isEqual:other->_widthDimension]) &&
           (_heightDimension == other->_heightDimension ||
            [_heightDimension isEqual:other->_heightDimension]);
}

@end

#pragma mark - NSCollectionLayoutSpacing & EdgeSpacing

@implementation NSCollectionLayoutSpacing

+ (instancetype)flexibleSpacing:(CGFloat)flexibleSpacing {
    NSCollectionLayoutSpacing *s = [[[self alloc] init] autorelease];
    s->_spacing = flexibleSpacing;
    s->_isFlexible = YES;
    return s;
}

+ (instancetype)fixedSpacing:(CGFloat)fixedSpacing {
    NSCollectionLayoutSpacing *s = [[[self alloc] init] autorelease];
    s->_spacing = fixedSpacing;
    s->_isFlexible = NO;
    return s;
}

- (CGFloat)spacing { return _spacing; }
- (BOOL)isFlexibleSpacing { return _isFlexible; }
- (BOOL)isFixedSpacing { return !_isFlexible; }

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutSpacing *c = [[[self class] allocWithZone:zone] init];
    c->_spacing = _spacing;
    c->_isFlexible = _isFlexible;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSCollectionLayoutSpacing class]])
        return NO;
    NSCollectionLayoutSpacing *other = (NSCollectionLayoutSpacing *)object;
    return _isFlexible == other->_isFlexible && _spacing == other->_spacing;
}

@end

@implementation NSCollectionLayoutEdgeSpacing

+ (instancetype)spacingForLeading:(NSCollectionLayoutSpacing *)leading
                              top:(NSCollectionLayoutSpacing *)top
                         trailing:(NSCollectionLayoutSpacing *)trailing
                           bottom:(NSCollectionLayoutSpacing *)bottom {
    NSCollectionLayoutEdgeSpacing *es = [[[self alloc] init] autorelease];
    es->_leading = [leading retain];
    es->_top = [top retain];
    es->_trailing = [trailing retain];
    es->_bottom = [bottom retain];
    return es;
}

- (void)dealloc {
    [_leading release];
    [_top release];
    [_trailing release];
    [_bottom release];
    [super dealloc];
}

- (NSCollectionLayoutSpacing *)leading { return _leading; }
- (NSCollectionLayoutSpacing *)top { return _top; }
- (NSCollectionLayoutSpacing *)trailing { return _trailing; }
- (NSCollectionLayoutSpacing *)bottom { return _bottom; }

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutEdgeSpacing *c = [[[self class] allocWithZone:zone] init];
    c->_leading = [_leading retain];
    c->_top = [_top retain];
    c->_trailing = [_trailing retain];
    c->_bottom = [_bottom retain];
    return c;
}

static BOOL EdenSpacingEqual(NSCollectionLayoutSpacing *a, NSCollectionLayoutSpacing *b) {
    return a == b || [a isEqual:b];
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSCollectionLayoutEdgeSpacing class]])
        return NO;
    NSCollectionLayoutEdgeSpacing *other = (NSCollectionLayoutEdgeSpacing *)object;
    return EdenSpacingEqual(_leading, other->_leading) &&
           EdenSpacingEqual(_top, other->_top) &&
           EdenSpacingEqual(_trailing, other->_trailing) &&
           EdenSpacingEqual(_bottom, other->_bottom);
}

@end

#pragma mark - NSCollectionLayoutAnchor

@implementation NSCollectionLayoutAnchor

static NSPoint EdenAnchorPointForEdges(NSDirectionalRectEdge edges) {
    CGFloat x = 0.5;
    CGFloat y = 0.5;
    if (edges & NSDirectionalRectEdgeLeading)
        x = 0.0;
    if (edges & NSDirectionalRectEdgeTrailing)
        x = 1.0;
    if (edges & NSDirectionalRectEdgeTop)
        y = 0.0;
    if (edges & NSDirectionalRectEdgeBottom)
        y = 1.0;
    return NSMakePoint(x, y);
}

+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges {
    NSCollectionLayoutAnchor *a = [[[self alloc] init] autorelease];
    a->_edges = edges;
    a->_offset = NSZeroPoint;
    a->_anchorPoint = EdenAnchorPointForEdges(edges);
    a->_isAbsoluteOffset = YES;
    return a;
}

+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges absoluteOffset:(NSPoint)absoluteOffset {
    NSCollectionLayoutAnchor *a = [[[self alloc] init] autorelease];
    a->_edges = edges;
    a->_offset = absoluteOffset;
    a->_anchorPoint = EdenAnchorPointForEdges(edges);
    a->_isAbsoluteOffset = YES;
    return a;
}

+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges fractionalOffset:(NSPoint)fractionalOffset {
    NSCollectionLayoutAnchor *a = [[[self alloc] init] autorelease];
    a->_edges = edges;
    a->_offset = fractionalOffset;
    a->_anchorPoint = EdenAnchorPointForEdges(edges);
    a->_isFractionalOffset = YES;
    return a;
}

- (NSDirectionalRectEdge)edges { return _edges; }
- (NSPoint)offset { return _offset; }
- (NSPoint)anchorPoint { return _anchorPoint; }
- (void)setAnchorPoint:(NSPoint)point { _anchorPoint = point; }
- (void)setOffset:(NSPoint)offset { _offset = offset; }
- (BOOL)isAbsoluteOffset { return _isAbsoluteOffset; }
- (BOOL)isFractionalOffset { return _isFractionalOffset; }

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutAnchor *c = [[[self class] allocWithZone:zone] init];
    c->_edges = _edges;
    c->_offset = _offset;
    c->_anchorPoint = _anchorPoint;
    c->_isAbsoluteOffset = _isAbsoluteOffset;
    c->_isFractionalOffset = _isFractionalOffset;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSCollectionLayoutAnchor class]])
        return NO;
    NSCollectionLayoutAnchor *other = (NSCollectionLayoutAnchor *)object;
    return _edges == other->_edges &&
           _offset.x == other->_offset.x && _offset.y == other->_offset.y &&
           _anchorPoint.x == other->_anchorPoint.x &&
           _anchorPoint.y == other->_anchorPoint.y &&
           _isAbsoluteOffset == other->_isAbsoluteOffset &&
           _isFractionalOffset == other->_isFractionalOffset;
}

@end

#pragma mark - NSCollectionLayoutItem & Supplementary

@interface NSCollectionLayoutItem (EdenLayoutPrivate)
- (void)_replaceLayoutSize:(NSCollectionLayoutSize *)layoutSize;
@end

@implementation NSCollectionLayoutItem

@synthesize contentInsets = _contentInsets;
@synthesize edgeSpacing = _edgeSpacing;

+ (instancetype)itemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize {
    return [self itemWithLayoutSize:layoutSize supplementaryItems:[NSArray array]];
}

+ (instancetype)itemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize supplementaryItems:(NSArray *)supplementaryItems {
    NSCollectionLayoutItem *item = [[[self alloc] init] autorelease];
    item->_layoutSize = [layoutSize copy];
    item->_contentInsets = NSDirectionalEdgeInsetsZero;
    NSCollectionLayoutSpacing *zero = [NSCollectionLayoutSpacing fixedSpacing:0];
    item->_edgeSpacing = [[NSCollectionLayoutEdgeSpacing spacingForLeading:zero top:zero trailing:zero bottom:zero] retain];
    item->_supplementaryItems = [supplementaryItems copy];
    item->_name = nil;
    item->_identifier = [[NSUUID UUID] retain];
    return item;
}

- (void)dealloc {
    [_layoutSize release];
    [_edgeSpacing release];
    [_supplementaryItems release];
    [_name release];
    [_identifier release];
    [super dealloc];
}

- (NSCollectionLayoutSize *)layoutSize { return _layoutSize; }
- (NSArray *)supplementaryItems { return _supplementaryItems; }
- (NSCollectionLayoutSize *)size { return _layoutSize; }
- (void)setSize:(NSCollectionLayoutSize *)size {
    [self _replaceLayoutSize:size];
}
- (NSString *)name { return _name; }
- (void)setName:(NSString *)name {
    if (_name == name)
        return;
    [_name release];
    _name = [name retain];
}
- (id)identifier { return _identifier; }
- (void)setIdentifier:(id)identifier {
    if (_identifier == identifier)
        return;
    [identifier retain];
    [_identifier release];
    _identifier = identifier;
}

- (void)_replaceLayoutSize:(NSCollectionLayoutSize *)layoutSize {
    if (_layoutSize == layoutSize)
        return;
    NSCollectionLayoutSize *copy = [layoutSize copy];
    [_layoutSize release];
    _layoutSize = copy;
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutItem *c = [[[self class] allocWithZone:zone] init];
    c->_layoutSize = [_layoutSize copyWithZone:zone];
    c->_contentInsets = _contentInsets;
    c->_edgeSpacing = [_edgeSpacing copyWithZone:zone];
    c->_supplementaryItems = [_supplementaryItems copyWithZone:zone];
    c->_name = [_name copyWithZone:zone];
    c->_identifier = [_identifier retain];
    return c;
}

static BOOL EdenLayoutObjectEqual(id a, id b) {
    return a == b || [a isEqual:b];
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if ([object class] != [self class])
        return NO;
    NSCollectionLayoutItem *other = (NSCollectionLayoutItem *)object;
    return EdenLayoutObjectEqual(_layoutSize, other->_layoutSize) &&
           _contentInsets.top == other->_contentInsets.top &&
           _contentInsets.leading == other->_contentInsets.leading &&
           _contentInsets.bottom == other->_contentInsets.bottom &&
           _contentInsets.trailing == other->_contentInsets.trailing &&
           EdenLayoutObjectEqual(_edgeSpacing, other->_edgeSpacing) &&
           EdenLayoutObjectEqual(_supplementaryItems, other->_supplementaryItems);
}

@end

@implementation NSCollectionLayoutSupplementaryItem

@synthesize zIndex = _zIndex;

+ (instancetype)supplementaryItemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                    elementKind:(NSString *)elementKind
                                containerAnchor:(NSCollectionLayoutAnchor *)containerAnchor {
    return [self supplementaryItemWithLayoutSize:layoutSize elementKind:elementKind containerAnchor:containerAnchor itemAnchor:nil];
}

+ (instancetype)supplementaryItemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                    elementKind:(NSString *)elementKind
                                containerAnchor:(NSCollectionLayoutAnchor *)containerAnchor
                                     itemAnchor:(NSCollectionLayoutAnchor *)itemAnchor {
    NSCollectionLayoutSupplementaryItem *s = [[[self alloc] init] autorelease];
    s->_layoutSize = [layoutSize copy];
    s->_contentInsets = NSDirectionalEdgeInsetsZero;
    NSCollectionLayoutSpacing *zero = [NSCollectionLayoutSpacing fixedSpacing:0];
    s->_edgeSpacing = [[NSCollectionLayoutEdgeSpacing spacingForLeading:zero top:zero trailing:zero bottom:zero] retain];
    s->_supplementaryItems = [[NSArray alloc] init];
    s->_elementKind = [elementKind copy];
    s->_containerAnchor = [containerAnchor retain];
    s->_itemAnchor = [itemAnchor retain];
    s->_zIndex = 1;
    return s;
}

- (void)dealloc {
    [_elementKind release];
    [_containerAnchor release];
    [_itemAnchor release];
    [super dealloc];
}

- (NSString *)elementKind { return _elementKind; }
- (NSCollectionLayoutAnchor *)containerAnchor { return _containerAnchor; }
- (NSCollectionLayoutAnchor *)itemAnchor { return _itemAnchor; }

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutSupplementaryItem *c = [super copyWithZone:zone];
    c->_elementKind = [_elementKind copyWithZone:zone];
    c->_containerAnchor = [_containerAnchor retain];
    c->_itemAnchor = [_itemAnchor retain];
    c->_zIndex = _zIndex;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (![super isEqual:object])
        return NO;
    NSCollectionLayoutSupplementaryItem *other = (NSCollectionLayoutSupplementaryItem *)object;
    return _zIndex == other->_zIndex &&
           EdenLayoutObjectEqual(_elementKind, other->_elementKind) &&
           EdenLayoutObjectEqual(_containerAnchor, other->_containerAnchor) &&
           EdenLayoutObjectEqual(_itemAnchor, other->_itemAnchor);
}

@end

@implementation NSCollectionLayoutBoundarySupplementaryItem

@synthesize extendsBoundary = _extendsBoundary;
@synthesize pinToVisibleBounds = _pinToVisibleBounds;

+ (instancetype)boundarySupplementaryItemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                            elementKind:(NSString *)elementKind
                                              alignment:(NSRectAlignment)alignment {
    return [self boundarySupplementaryItemWithLayoutSize:layoutSize elementKind:elementKind alignment:alignment absoluteOffset:NSZeroPoint];
}

+ (instancetype)boundarySupplementaryItemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                            elementKind:(NSString *)elementKind
                                              alignment:(NSRectAlignment)alignment
                                         absoluteOffset:(NSPoint)absoluteOffset {
    NSCollectionLayoutBoundarySupplementaryItem *b = [[[self alloc] init] autorelease];
    b->_layoutSize = [layoutSize copy];
    b->_contentInsets = NSDirectionalEdgeInsetsZero;
    NSCollectionLayoutSpacing *zero = [NSCollectionLayoutSpacing fixedSpacing:0];
    b->_edgeSpacing = [[NSCollectionLayoutEdgeSpacing spacingForLeading:zero top:zero trailing:zero bottom:zero] retain];
    b->_supplementaryItems = [[NSArray alloc] init];
    b->_elementKind = [elementKind copy];
    b->_alignment = alignment;
    b->_offset = absoluteOffset;
    b->_extendsBoundary = YES;
    b->_pinToVisibleBounds = NO;
    b->_zIndex = 1;
    return b;
}

- (NSRectAlignment)alignment { return _alignment; }
- (NSPoint)offset { return _offset; }

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutBoundarySupplementaryItem *c = [super copyWithZone:zone];
    c->_extendsBoundary = _extendsBoundary;
    c->_pinToVisibleBounds = _pinToVisibleBounds;
    c->_alignment = _alignment;
    c->_offset = _offset;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (![super isEqual:object])
        return NO;
    NSCollectionLayoutBoundarySupplementaryItem *other = (NSCollectionLayoutBoundarySupplementaryItem *)object;
    return _extendsBoundary == other->_extendsBoundary &&
           _pinToVisibleBounds == other->_pinToVisibleBounds &&
           _alignment == other->_alignment &&
           _offset.x == other->_offset.x && _offset.y == other->_offset.y;
}

@end

#pragma mark - NSCollectionLayoutGroup

static NSArray *EdenCopySubitems(NSArray *subitems) {
    NSMutableArray *copied = [[NSMutableArray alloc] initWithCapacity:[subitems count]];
    NSEnumerator *enumerator = [subitems objectEnumerator];
    id subitem;
    while ((subitem = [enumerator nextObject]) != nil) {
        id copy = [subitem copy];
        [copied addObject:copy];
        [copy release];
    }
    NSArray *result = [[NSArray alloc] initWithArray:copied];
    [copied release];
    return result;
}

@implementation NSCollectionLayoutGroup

@synthesize interItemSpacing = _interItemSpacing;

+ (instancetype)horizontalGroupWithLayoutSize:(NSCollectionLayoutSize *)layoutSize subitems:(NSArray *)subitems {
    NSCollectionLayoutGroup *g = [[[self alloc] init] autorelease];
    g->_layoutSize = [layoutSize copy];
    g->_contentInsets = NSDirectionalEdgeInsetsZero;
    NSCollectionLayoutSpacing *zero = [NSCollectionLayoutSpacing fixedSpacing:0];
    g->_edgeSpacing = [[NSCollectionLayoutEdgeSpacing spacingForLeading:zero top:zero trailing:zero bottom:zero] retain];
    g->_supplementaryItems = [[NSArray alloc] init];
    g->_subitems = EdenCopySubitems(subitems);
    g->_interItemSpacing = [[NSCollectionLayoutSpacing fixedSpacing:0] retain];
    g->_isHorizontal = YES;
    g->_count = 0;
    return g;
}

+ (instancetype)horizontalGroupWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                      subitem:(NSCollectionLayoutItem *)subitem
                                        count:(NSInteger)count {
    NSCollectionLayoutGroup *g = [[[self alloc] init] autorelease];
    g->_layoutSize = [layoutSize copy];
    g->_contentInsets = NSDirectionalEdgeInsetsZero;
    NSCollectionLayoutSpacing *zero = [NSCollectionLayoutSpacing fixedSpacing:0];
    g->_edgeSpacing = [[NSCollectionLayoutEdgeSpacing spacingForLeading:zero top:zero trailing:zero bottom:zero] retain];
    g->_supplementaryItems = [[NSArray alloc] init];
    NSCollectionLayoutItem *copied = [subitem copy];
    NSInteger clamped = MAX(1, count);
    NSCollectionLayoutSize *oldSize = [copied layoutSize];
    NSCollectionLayoutSize *newSize = [NSCollectionLayoutSize
        sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1.0 / (CGFloat)clamped]
               heightDimension:oldSize.heightDimension];
    [copied _replaceLayoutSize:newSize];
    g->_subitems = [[NSArray alloc] initWithObjects:copied, nil];
    [copied release];
    g->_interItemSpacing = [[NSCollectionLayoutSpacing fixedSpacing:0] retain];
    g->_isHorizontal = YES;
    g->_count = clamped;
    return g;
}

+ (instancetype)verticalGroupWithLayoutSize:(NSCollectionLayoutSize *)layoutSize subitems:(NSArray *)subitems {
    NSCollectionLayoutGroup *g = [[[self alloc] init] autorelease];
    g->_layoutSize = [layoutSize copy];
    g->_contentInsets = NSDirectionalEdgeInsetsZero;
    NSCollectionLayoutSpacing *zero = [NSCollectionLayoutSpacing fixedSpacing:0];
    g->_edgeSpacing = [[NSCollectionLayoutEdgeSpacing spacingForLeading:zero top:zero trailing:zero bottom:zero] retain];
    g->_supplementaryItems = [[NSArray alloc] init];
    g->_subitems = EdenCopySubitems(subitems);
    g->_interItemSpacing = [[NSCollectionLayoutSpacing fixedSpacing:0] retain];
    g->_isHorizontal = NO;
    g->_count = 0;
    return g;
}

+ (instancetype)verticalGroupWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                    subitem:(NSCollectionLayoutItem *)subitem
                                      count:(NSInteger)count {
    NSCollectionLayoutGroup *g = [[[self alloc] init] autorelease];
    g->_layoutSize = [layoutSize copy];
    g->_contentInsets = NSDirectionalEdgeInsetsZero;
    NSCollectionLayoutSpacing *zero = [NSCollectionLayoutSpacing fixedSpacing:0];
    g->_edgeSpacing = [[NSCollectionLayoutEdgeSpacing spacingForLeading:zero top:zero trailing:zero bottom:zero] retain];
    g->_supplementaryItems = [[NSArray alloc] init];
    NSCollectionLayoutItem *copied = [subitem copy];
    NSInteger clamped = MAX(1, count);
    NSCollectionLayoutSize *oldSize = [copied layoutSize];
    NSCollectionLayoutSize *newSize = [NSCollectionLayoutSize
        sizeWithWidthDimension:oldSize.widthDimension
               heightDimension:[NSCollectionLayoutDimension fractionalHeightDimension:1.0 / (CGFloat)clamped]];
    [copied _replaceLayoutSize:newSize];
    g->_subitems = [[NSArray alloc] initWithObjects:copied, nil];
    [copied release];
    g->_interItemSpacing = [[NSCollectionLayoutSpacing fixedSpacing:0] retain];
    g->_isHorizontal = NO;
    g->_count = clamped;
    return g;
}

- (void)dealloc {
    [_subitems release];
    [_interItemSpacing release];
    [super dealloc];
}

- (NSArray *)subitems { return _subitems; }
- (void)setSubitems:(NSArray *)subitems {
    if (_subitems == subitems)
        return;
    [subitems retain];
    [_subitems release];
    _subitems = subitems;
}
- (NSInteger)count { return _count; }
- (void)setCount:(NSInteger)count { _count = count; }
- (BOOL)_isHorizontal { return _isHorizontal; }
- (NSInteger)_explicitCount { return _count; }

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutGroup *c = [super copyWithZone:zone];
    c->_subitems = EdenCopySubitems(_subitems);
    c->_interItemSpacing = [_interItemSpacing copyWithZone:zone];
    c->_isHorizontal = _isHorizontal;
    c->_count = _count;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (![super isEqual:object])
        return NO;
    NSCollectionLayoutGroup *other = (NSCollectionLayoutGroup *)object;
    return _isHorizontal == other->_isHorizontal && _count == other->_count &&
           EdenLayoutObjectEqual(_subitems, other->_subitems) &&
           EdenLayoutObjectEqual(_interItemSpacing, other->_interItemSpacing);
}

@end

#pragma mark - NSCollectionLayoutSection & Configuration

@implementation NSCollectionLayoutSection

@synthesize contentInsets = _contentInsets;
@synthesize interGroupSpacing = _interGroupSpacing;
@synthesize orthogonalScrollingBehavior = _orthogonalScrollingBehavior;
@synthesize boundarySupplementaryItems = _boundarySupplementaryItems;
@synthesize supplementariesFollowContentInsets = _supplementariesFollowContentInsets;
@synthesize visibleItemsInvalidationHandler = _visibleItemsInvalidationHandler;

+ (instancetype)sectionWithGroup:(NSCollectionLayoutGroup *)group {
    NSCollectionLayoutSection *sec = [[[self alloc] init] autorelease];
    sec->_group = [group copy];
    sec->_contentSize = NSZeroSize;
    sec->_contentInsets = NSDirectionalEdgeInsetsZero;
    sec->_interGroupSpacing = 0.0;
    sec->_orthogonalScrollingBehavior = NSCollectionLayoutSectionOrthogonalScrollingBehaviorNone;
    sec->_boundarySupplementaryItems = [[NSArray alloc] init];
    sec->_supplementariesFollowContentInsets = YES;
    sec->_decorationItems = [[NSArray alloc] init];
    return sec;
}

- (void)dealloc {
    [_group release];
    [_boundarySupplementaryItems release];
    [_decorationItems release];
    [_visibleItemsInvalidationHandler release];
    [super dealloc];
}

- (NSCollectionLayoutGroup *)group { return _group; }
- (void)setGroup:(NSCollectionLayoutGroup *)group {
    if (_group == group)
        return;
    NSCollectionLayoutGroup *copy = [group copy];
    [_group release];
    _group = copy;
}
- (NSSize)contentSize { return _contentSize; }
- (void)setContentSize:(NSSize)size { _contentSize = size; }

- (NSArray *)decorationItems {
    return _decorationItems;
}

- (void)setDecorationItems:(NSArray *)items {
    if (items != nil) {
        NSEnumerator *enumerator = [items objectEnumerator];
        id item;
        while ((item = [enumerator nextObject]) != nil) {
            if (![item isKindOfClass:[NSCollectionLayoutDecorationItem class]])
                [NSException raise:NSInvalidArgumentException
                            format:@"decorationItems must contain NSCollectionLayoutDecorationItem instances"];
        }
    }
    NSArray *copy = [items copy];
    [_decorationItems release];
    _decorationItems = copy;
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutSection *c = [[[self class] allocWithZone:zone] init];
    c->_group = [_group copyWithZone:zone];
    c->_contentSize = _contentSize;
    c->_contentInsets = _contentInsets;
    c->_interGroupSpacing = _interGroupSpacing;
    c->_orthogonalScrollingBehavior = _orthogonalScrollingBehavior;
    c->_boundarySupplementaryItems = [_boundarySupplementaryItems copyWithZone:zone];
    c->_supplementariesFollowContentInsets = _supplementariesFollowContentInsets;
    NSMutableArray *decorationCopies = [[NSMutableArray alloc] initWithCapacity:[_decorationItems count]];
    NSEnumerator *decorationEnumerator = [_decorationItems objectEnumerator];
    id decoration;
    while ((decoration = [decorationEnumerator nextObject]) != nil) {
        id copy = [decoration copyWithZone:zone];
        [decorationCopies addObject:copy];
        [copy release];
    }
    c->_decorationItems = [[NSArray alloc] initWithArray:decorationCopies];
    [decorationCopies release];
    c->_visibleItemsInvalidationHandler = [_visibleItemsInvalidationHandler copy];
    return c;
}

static BOOL EdenSectionObjectEqual(id a, id b) {
    return a == b || [a isEqual:b];
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSCollectionLayoutSection class]])
        return NO;
    NSCollectionLayoutSection *other = (NSCollectionLayoutSection *)object;
    return EdenSectionObjectEqual(_group, other->_group) &&
           _contentSize.width == other->_contentSize.width &&
           _contentSize.height == other->_contentSize.height &&
           _contentInsets.top == other->_contentInsets.top &&
           _contentInsets.leading == other->_contentInsets.leading &&
           _contentInsets.bottom == other->_contentInsets.bottom &&
           _contentInsets.trailing == other->_contentInsets.trailing &&
           _interGroupSpacing == other->_interGroupSpacing &&
           _orthogonalScrollingBehavior == other->_orthogonalScrollingBehavior &&
           _supplementariesFollowContentInsets == other->_supplementariesFollowContentInsets &&
           EdenSectionObjectEqual(_boundarySupplementaryItems, other->_boundarySupplementaryItems) &&
           EdenSectionObjectEqual(_decorationItems, other->_decorationItems) &&
           _visibleItemsInvalidationHandler == other->_visibleItemsInvalidationHandler;
}

@end

@implementation NSCollectionViewCompositionalLayoutConfiguration

@synthesize scrollDirection = _scrollDirection;
@synthesize interSectionSpacing = _interSectionSpacing;
@synthesize boundarySupplementaryItems = _boundarySupplementaryItems;

- (id)init {
    self = [super init];
    if (self != nil) {
        _scrollDirection = NSCollectionViewScrollDirectionVertical;
        _interSectionSpacing = 0.0;
        _boundarySupplementaryItems = nil;
    }
    return self;
}

- (void)dealloc {
    [_boundarySupplementaryItems release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionViewCompositionalLayoutConfiguration *c = [[[self class] allocWithZone:zone] init];
    c->_scrollDirection = _scrollDirection;
    c->_interSectionSpacing = _interSectionSpacing;
    if (_boundarySupplementaryItems != nil)
        c->_boundarySupplementaryItems = [_boundarySupplementaryItems copyWithZone:zone];
    else
        c->_boundarySupplementaryItems = [[NSArray alloc] init];
    return c;
}

@end

#pragma mark - NSCollectionViewCompositionalLayout

@implementation NSCollectionViewCompositionalLayout

@synthesize configuration = _configuration;

- (void)_initCompStorage {
    _allAttributes = [[NSMutableArray alloc] init];
    _itemAttributesByPath = [[NSMutableDictionary alloc] init];
    _suppAttributesByKey = [[NSMutableDictionary alloc] init];
    _orthogonalSectionRects = [[NSMutableDictionary alloc] init];
    _orthogonalSectionContentSizes = [[NSMutableDictionary alloc] init];
}

- (instancetype)initWithSection:(NSCollectionLayoutSection *)section {
    return [self initWithSection:section configuration:[[[NSCollectionViewCompositionalLayoutConfiguration alloc] init] autorelease]];
}

- (instancetype)initWithSection:(NSCollectionLayoutSection *)section
                  configuration:(NSCollectionViewCompositionalLayoutConfiguration *)configuration {
    self = [super init];
    if (self != nil) {
        [self _initCompStorage];
        _singleSection = [section copy];
        _configuration = (configuration != nil) ? [configuration copy] : [[NSCollectionViewCompositionalLayoutConfiguration alloc] init];
    }
    return self;
}

- (instancetype)initWithSectionProvider:(NSCollectionViewCompositionalLayoutSectionProvider)sectionProvider {
    return [self initWithSectionProvider:sectionProvider configuration:[[[NSCollectionViewCompositionalLayoutConfiguration alloc] init] autorelease]];
}

- (instancetype)initWithSectionProvider:(NSCollectionViewCompositionalLayoutSectionProvider)sectionProvider
                          configuration:(NSCollectionViewCompositionalLayoutConfiguration *)configuration {
    self = [super init];
    if (self != nil) {
        [self _initCompStorage];
        _sectionProvider = [sectionProvider copy];
        _configuration = (configuration != nil) ? [configuration copy] : [[NSCollectionViewCompositionalLayoutConfiguration alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_singleSection release];
    [_sectionProvider release];
    [_configuration release];
    [_allAttributes release];
    [_itemAttributesByPath release];
    [_suppAttributesByKey release];
    [_orthogonalSectionRects release];
    [_orthogonalSectionContentSizes release];
    [super dealloc];
}

static NSString *_edenSuppKey(NSString *kind, NSIndexPath *path) {
    return [NSString stringWithFormat:@"%@::%ld:%ld", kind, (long)[path section], (long)[path item]];
}

- (BOOL)shouldInvalidateLayoutForBoundsChange:(NSRect)newBounds {
    NSCollectionView *cv = [self collectionView];
    if (cv == nil) return NO;
    return (fabs(newBounds.size.width - [cv bounds].size.width) > 0.5);
}

/* Recursively lay out items inside a group, advancing *itemIndexPtr up to numItems. */
- (void)_layoutGroup:(NSCollectionLayoutGroup *)group
             inFrame:(NSRect)groupFrame
             section:(NSInteger)sec
           itemIndex:(NSInteger *)itemIndexPtr
            numItems:(NSInteger)numItems {
    NSDirectionalEdgeInsets gInsets = [group contentInsets];
    NSRect inner = NSMakeRect(groupFrame.origin.x + gInsets.leading,
                              groupFrame.origin.y + gInsets.top,
                              MAX(0.0, groupFrame.size.width - gInsets.leading - gInsets.trailing),
                              MAX(0.0, groupFrame.size.height - gInsets.top - gInsets.bottom));

    BOOL horiz = [group _isHorizontal];
    NSInteger explicitCount = [group _explicitCount];
    NSArray *subitems = [group subitems];
    CGFloat spacing = ([group interItemSpacing] != nil) ? [[group interItemSpacing] spacing] : 0.0;

    if (explicitCount > 0 && [subitems count] > 0) {
        NSCollectionLayoutItem *proto = [subitems objectAtIndex:0];
        CGFloat slotW = horiz ? MAX(0.0, (inner.size.width - spacing * (explicitCount - 1)) / (CGFloat)explicitCount) : inner.size.width;
        CGFloat slotH = horiz ? inner.size.height : MAX(0.0, (inner.size.height - spacing * (explicitCount - 1)) / (CGFloat)explicitCount);

        for (NSInteger k = 0; k < explicitCount && *itemIndexPtr < numItems; k++) {
            NSRect slotFrame = horiz
                ? NSMakeRect(inner.origin.x + k * (slotW + spacing), inner.origin.y, slotW, slotH)
                : NSMakeRect(inner.origin.x, inner.origin.y + k * (slotH + spacing), slotW, slotH);

            if ([proto isKindOfClass:[NSCollectionLayoutGroup class]]) {
                [self _layoutGroup:(NSCollectionLayoutGroup *)proto inFrame:slotFrame section:sec itemIndex:itemIndexPtr numItems:numItems];
            } else {
                NSDirectionalEdgeInsets ci = [proto contentInsets];
                NSRect itemFrame = NSMakeRect(slotFrame.origin.x + ci.leading,
                                              slotFrame.origin.y + ci.top,
                                              MAX(0.0, slotFrame.size.width - ci.leading - ci.trailing),
                                              MAX(0.0, slotFrame.size.height - ci.top - ci.bottom));
                NSIndexPath *ip = [NSIndexPath indexPathForItem:*itemIndexPtr inSection:sec];
                NSCollectionViewLayoutAttributes *attrs = [NSCollectionViewLayoutAttributes layoutAttributesForItemWithIndexPath:ip];
                [attrs setFrame:itemFrame];
                [_allAttributes addObject:attrs];
                [_itemAttributesByPath setObject:attrs forKey:ip];
                (*itemIndexPtr)++;
            }
        }
        return;
    }

    /* Heterogeneous subitems list */
    CGFloat cursor = horiz ? inner.origin.x : inner.origin.y;
    NSUInteger subCount = [subitems count];
    for (NSUInteger k = 0; k < subCount && *itemIndexPtr < numItems; k++) {
        NSCollectionLayoutItem *sub = [subitems objectAtIndex:k];
        NSSize subSize = [[sub layoutSize] _resolvedSizeForContainerSize:inner.size];
        NSRect subFrame = horiz
            ? NSMakeRect(cursor, inner.origin.y, subSize.width, subSize.height)
            : NSMakeRect(inner.origin.x, cursor, subSize.width, subSize.height);

        if ([sub isKindOfClass:[NSCollectionLayoutGroup class]]) {
            [self _layoutGroup:(NSCollectionLayoutGroup *)sub inFrame:subFrame section:sec itemIndex:itemIndexPtr numItems:numItems];
        } else {
            NSDirectionalEdgeInsets ci = [sub contentInsets];
            NSRect itemFrame = NSMakeRect(subFrame.origin.x + ci.leading,
                                          subFrame.origin.y + ci.top,
                                          MAX(0.0, subFrame.size.width - ci.leading - ci.trailing),
                                          MAX(0.0, subFrame.size.height - ci.top - ci.bottom));
            NSIndexPath *ip = [NSIndexPath indexPathForItem:*itemIndexPtr inSection:sec];
            NSCollectionViewLayoutAttributes *attrs = [NSCollectionViewLayoutAttributes layoutAttributesForItemWithIndexPath:ip];
            [attrs setFrame:itemFrame];
            [_allAttributes addObject:attrs];
            [_itemAttributesByPath setObject:attrs forKey:ip];
            (*itemIndexPtr)++;
        }

        cursor += (horiz ? subSize.width : subSize.height) + spacing;
    }
}

- (void)prepareLayout {
    [_allAttributes removeAllObjects];
    [_itemAttributesByPath removeAllObjects];
    [_suppAttributesByKey removeAllObjects];
    [_orthogonalSectionRects removeAllObjects];
    [_orthogonalSectionContentSizes removeAllObjects];

    NSCollectionView *cv = [self collectionView];
    if (cv == nil) {
        _cachedContentSize = NSZeroSize;
        return;
    }

    NSSize viewportSize = ([cv superview] != nil) ? [[cv superview] bounds].size : [cv bounds].size;
    if (viewportSize.width <= 0.0) viewportSize.width = [cv bounds].size.width;
    if (viewportSize.height <= 0.0) viewportSize.height = [cv bounds].size.height;

    NSInteger numSections = [cv numberOfSections];
    CGFloat cursorY = 0.0;
    CGFloat interSection = (_configuration != nil) ? [_configuration interSectionSpacing] : 0.0;

    for (NSInteger sec = 0; sec < numSections; sec++) {
        _EdenLayoutContainer *container = [[_EdenLayoutContainer alloc] initWithContentSize:viewportSize
                                                                              contentInsets:NSDirectionalEdgeInsetsZero];
        _EdenLayoutEnvironment *env = [[_EdenLayoutEnvironment alloc] initWithContainer:container];
        NSCollectionLayoutSection *section = (_sectionProvider != nil) ? _sectionProvider(sec, env) : _singleSection;
        [env release];
        [container release];

        if (section == nil)
            continue;

        if (sec > 0)
            cursorY += interSection;

        NSDirectionalEdgeInsets secInsets = [section contentInsets];
        NSSize effContainerSize = NSMakeSize(MAX(1.0, viewportSize.width - secInsets.leading - secInsets.trailing),
                                             MAX(1.0, viewportSize.height - secInsets.top - secInsets.bottom));

        /* Top boundary supplementary items */
        NSArray *boundaries = [section boundarySupplementaryItems];
        for (NSCollectionLayoutBoundarySupplementaryItem *b in boundaries) {
            if ([b alignment] == NSRectAlignmentTop || [b alignment] == NSRectAlignmentTopLeading || [b alignment] == NSRectAlignmentTopTrailing) {
                NSSize bSize = [[b layoutSize] _resolvedSizeForContainerSize:effContainerSize];
                NSIndexPath *bp = [NSIndexPath indexPathForItem:0 inSection:sec];
                NSCollectionViewLayoutAttributes *ba = [NSCollectionViewLayoutAttributes layoutAttributesForSupplementaryViewOfKind:[b elementKind]
                                                                                                                      withIndexPath:bp];
                [ba setFrame:NSMakeRect(secInsets.leading + [b offset].x, cursorY + [b offset].y, bSize.width, bSize.height)];
                [ba setZIndex:[b zIndex]];
                [_allAttributes addObject:ba];
                [_suppAttributesByKey setObject:ba forKey:_edenSuppKey([b elementKind], bp)];
                if ([b extendsBoundary])
                    cursorY += bSize.height;
            }
        }

        cursorY += secInsets.top;

        NSCollectionLayoutGroup *group = [section group];
        NSSize groupSize = [[group layoutSize] _resolvedSizeForContainerSize:effContainerSize];
        NSInteger numItems = [cv numberOfItemsInSection:sec];
        NSInteger itemIdx = 0;
        CGFloat interGroup = [section interGroupSpacing];

        BOOL isOrthogonal = ([section orthogonalScrollingBehavior] != NSCollectionLayoutSectionOrthogonalScrollingBehaviorNone);

        if (isOrthogonal) {
            /* Orthogonal horizontal strip: groups lay out left-to-right; vertical cursor advances by one group height. */
            CGFloat stripX = secInsets.leading;
            CGFloat stripY = cursorY;
            while (itemIdx < numItems) {
                NSInteger before = itemIdx;
                NSRect gFrame = NSMakeRect(stripX, stripY, groupSize.width, groupSize.height);
                [self _layoutGroup:group inFrame:gFrame section:sec itemIndex:&itemIdx numItems:numItems];
                if (itemIdx == before)
                    break;
                stripX += groupSize.width + interGroup;
            }
            CGFloat totalStripW = MAX(viewportSize.width, stripX - interGroup + secInsets.trailing);
            NSRect orthoRect = NSMakeRect(0.0, stripY, viewportSize.width, groupSize.height);
            [_orthogonalSectionRects setObject:[NSValue valueWithRect:orthoRect] forKey:[NSNumber numberWithInteger:sec]];
            [_orthogonalSectionContentSizes setObject:[NSValue valueWithSize:NSMakeSize(totalStripW, groupSize.height)]
                                               forKey:[NSNumber numberWithInteger:sec]];
            if (numItems > 0)
                cursorY += groupSize.height;
        } else {
            /* Standard vertical stacking of groups */
            NSInteger groupRow = 0;
            while (itemIdx < numItems) {
                NSInteger before = itemIdx;
                if (groupRow > 0)
                    cursorY += interGroup;
                NSRect gFrame = NSMakeRect(secInsets.leading, cursorY, groupSize.width, groupSize.height);
                [self _layoutGroup:group inFrame:gFrame section:sec itemIndex:&itemIdx numItems:numItems];
                if (itemIdx == before)
                    break;
                cursorY += groupSize.height;
                groupRow++;
            }
        }

        cursorY += secInsets.bottom;

        /* Bottom boundary supplementary items */
        for (NSCollectionLayoutBoundarySupplementaryItem *b in boundaries) {
            if ([b alignment] == NSRectAlignmentBottom || [b alignment] == NSRectAlignmentBottomLeading || [b alignment] == NSRectAlignmentBottomTrailing) {
                NSSize bSize = [[b layoutSize] _resolvedSizeForContainerSize:effContainerSize];
                NSIndexPath *bp = [NSIndexPath indexPathForItem:0 inSection:sec];
                NSCollectionViewLayoutAttributes *ba = [NSCollectionViewLayoutAttributes layoutAttributesForSupplementaryViewOfKind:[b elementKind]
                                                                                                                      withIndexPath:bp];
                [ba setFrame:NSMakeRect(secInsets.leading + [b offset].x, cursorY + [b offset].y, bSize.width, bSize.height)];
                [ba setZIndex:[b zIndex]];
                [_allAttributes addObject:ba];
                [_suppAttributesByKey setObject:ba forKey:_edenSuppKey([b elementKind], bp)];
                if ([b extendsBoundary])
                    cursorY += bSize.height;
            }
        }
    }

    _cachedContentSize = NSMakeSize(viewportSize.width, MAX(cursorY, viewportSize.height));
}

- (NSSize)collectionViewContentSize {
    return _cachedContentSize;
}

- (NSArray *)layoutAttributesForElementsInRect:(NSRect)rect {
    NSMutableArray *result = [NSMutableArray array];
    NSUInteger count = [_allAttributes count];
    for (NSUInteger i = 0; i < count; i++) {
        NSCollectionViewLayoutAttributes *attrs = [_allAttributes objectAtIndex:i];
        if (NSIntersectsRect([attrs frame], rect)) {
            [result addObject:attrs];
        }
    }
    return result;
}

- (NSCollectionViewLayoutAttributes *)layoutAttributesForItemAtIndexPath:(NSIndexPath *)indexPath {
    return [_itemAttributesByPath objectForKey:indexPath];
}

- (NSCollectionViewLayoutAttributes *)layoutAttributesForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind
                                                                   atIndexPath:(NSIndexPath *)indexPath {
    if (elementKind == nil || indexPath == nil)
        return nil;
    return [_suppAttributesByKey objectForKey:_edenSuppKey(elementKind, indexPath)];
}

- (BOOL)_isSectionOrthogonal:(NSInteger)section {
    return ([_orthogonalSectionRects objectForKey:[NSNumber numberWithInteger:section]] != nil);
}

- (NSRect)_orthogonalFrameForSection:(NSInteger)section {
    NSValue *v = [_orthogonalSectionRects objectForKey:[NSNumber numberWithInteger:section]];
    return v ? [v rectValue] : NSZeroRect;
}

- (NSSize)_orthogonalContentSizeForSection:(NSInteger)section {
    NSValue *v = [_orthogonalSectionContentSizes objectForKey:[NSNumber numberWithInteger:section]];
    return v ? [v sizeValue] : NSZeroSize;
}

@end
