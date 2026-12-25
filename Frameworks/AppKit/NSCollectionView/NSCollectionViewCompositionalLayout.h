/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSCollectionViewCompositionalLayout.h — Modern macOS 10.15+ Compositional Layout
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSCollectionViewLayout.h>

#define EDEN_COLLECTION_LAYOUT_SECTION_GROUP_API 1

#ifndef EDEN_NSDIRECTIONALEDGEINSETS_DEFINED
#define EDEN_NSDIRECTIONALEDGEINSETS_DEFINED
typedef struct CVCDirectionalEdgeInsets {
    CGFloat top;
    CGFloat leading;
    CGFloat bottom;
    CGFloat trailing;
} CVCDirectionalEdgeInsets;
typedef CVCDirectionalEdgeInsets NSDirectionalEdgeInsets;

static inline NSDirectionalEdgeInsets NSDirectionalEdgeInsetsMake(CGFloat top, CGFloat leading, CGFloat bottom, CGFloat trailing) {
    NSDirectionalEdgeInsets insets;
    insets.top = top;
    insets.leading = leading;
    insets.bottom = bottom;
    insets.trailing = trailing;
    return insets;
}

static const NSDirectionalEdgeInsets NSDirectionalEdgeInsetsZero = { 0.0, 0.0, 0.0, 0.0 };

typedef NS_OPTIONS(NSUInteger, NSDirectionalRectEdge) {
    NSDirectionalRectEdgeNone = 0,
    NSDirectionalRectEdgeTop = 1 << 0,
    NSDirectionalRectEdgeLeading = 1 << 1,
    NSDirectionalRectEdgeBottom = 1 << 2,
    NSDirectionalRectEdgeTrailing = 1 << 3,
    NSDirectionalRectEdgeAll = NSDirectionalRectEdgeTop | NSDirectionalRectEdgeLeading | NSDirectionalRectEdgeBottom | NSDirectionalRectEdgeTrailing
};

typedef NS_ENUM(NSInteger, NSRectAlignment) {
    NSRectAlignmentNone = 0,
    NSRectAlignmentTop = 1,
    NSRectAlignmentTopLeading = 2,
    NSRectAlignmentLeading = 3,
    NSRectAlignmentBottomLeading = 4,
    NSRectAlignmentBottom = 5,
    NSRectAlignmentBottomTrailing = 6,
    NSRectAlignmentTrailing = 7,
    NSRectAlignmentTopTrailing = 8
};
#endif

@protocol NSCollectionLayoutContainer <NSObject>
@property (readonly) NSSize contentSize;
@property (readonly) NSSize effectiveContentSize;
@property (readonly) NSDirectionalEdgeInsets contentInsets;
@property (readonly) NSDirectionalEdgeInsets effectiveContentInsets;
@end

@protocol NSCollectionLayoutEnvironment <NSObject>
@property (readonly) id<NSCollectionLayoutContainer> container;
@end

@interface NSCollectionLayoutDimension : NSObject <NSCopying> {
    CGFloat _dimension;
    NSInteger _semantic; /* 0=fractionalWidth, 1=fractionalHeight, 2=absolute, 3=estimated */
}
+ (instancetype)fractionalWidthDimension:(CGFloat)fractionalWidth;
+ (instancetype)fractionalHeightDimension:(CGFloat)fractionalHeight;
+ (instancetype)absoluteDimension:(CGFloat)absoluteDimension;
+ (instancetype)estimatedDimension:(CGFloat)estimatedDimension;

@property (readonly) BOOL isFractionalWidth;
@property (readonly) BOOL isFractionalHeight;
@property (readonly) BOOL isAbsolute;
@property (readonly) BOOL isEstimated;
@property (readonly) CGFloat dimension;

- (CGFloat)_resolvedValueForContainerSize:(NSSize)containerSize;
@end

@interface NSCollectionLayoutSize : NSObject <NSCopying> {
    NSCollectionLayoutDimension *_widthDimension;
    NSCollectionLayoutDimension *_heightDimension;
}
+ (instancetype)sizeWithWidthDimension:(NSCollectionLayoutDimension *)width heightDimension:(NSCollectionLayoutDimension *)height;
@property (readonly) NSCollectionLayoutDimension *widthDimension;
@property (readonly) NSCollectionLayoutDimension *heightDimension;
- (NSSize)_resolvedSizeForContainerSize:(NSSize)containerSize;
@end

@interface NSCollectionLayoutSpacing : NSObject <NSCopying> {
    CGFloat _spacing;
    BOOL _isFlexible;
}
+ (instancetype)flexibleSpacing:(CGFloat)flexibleSpacing;
+ (instancetype)fixedSpacing:(CGFloat)fixedSpacing;
@property (readonly) CGFloat spacing;
@property (readonly) BOOL isFlexibleSpacing;
@property (readonly) BOOL isFixedSpacing;
@end

@interface NSCollectionLayoutEdgeSpacing : NSObject <NSCopying> {
    NSCollectionLayoutSpacing *_leading;
    NSCollectionLayoutSpacing *_top;
    NSCollectionLayoutSpacing *_trailing;
    NSCollectionLayoutSpacing *_bottom;
}
+ (instancetype)spacingForLeading:(NSCollectionLayoutSpacing *)leading
                              top:(NSCollectionLayoutSpacing *)top
                         trailing:(NSCollectionLayoutSpacing *)trailing
                           bottom:(NSCollectionLayoutSpacing *)bottom;
@property (readonly) NSCollectionLayoutSpacing *leading;
@property (readonly) NSCollectionLayoutSpacing *top;
@property (readonly) NSCollectionLayoutSpacing *trailing;
@property (readonly) NSCollectionLayoutSpacing *bottom;
@end

@interface NSCollectionLayoutAnchor : NSObject <NSCopying> {
    NSDirectionalRectEdge _edges;
    NSPoint _offset;
    NSPoint _anchorPoint;
    BOOL _isAbsoluteOffset;
    BOOL _isFractionalOffset;
}
+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges;
+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges absoluteOffset:(NSPoint)absoluteOffset;
+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges fractionalOffset:(NSPoint)fractionalOffset;
@property (readonly) NSDirectionalRectEdge edges;
@property (readonly) NSPoint offset;
@property (readonly) BOOL isAbsoluteOffset;
@property (readonly) BOOL isFractionalOffset;
@property (readonly) NSPoint anchorPoint;
- (void)setAnchorPoint:(NSPoint)point;
- (void)setOffset:(NSPoint)offset;
@end

@interface NSCollectionLayoutItem : NSObject <NSCopying> {
    NSCollectionLayoutSize *_layoutSize;
    NSDirectionalEdgeInsets _contentInsets;
    NSCollectionLayoutEdgeSpacing *_edgeSpacing;
    NSArray *_supplementaryItems;
    NSString *_name;
    id _identifier;
}
+ (instancetype)itemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize;
+ (instancetype)itemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize supplementaryItems:(NSArray *)supplementaryItems;

@property NSDirectionalEdgeInsets contentInsets;
@property (copy) NSCollectionLayoutEdgeSpacing *edgeSpacing;
@property (readonly) NSCollectionLayoutSize *layoutSize;
@property (readonly) NSArray *supplementaryItems;
- (NSCollectionLayoutSize *)size;
- (void)setSize:(NSCollectionLayoutSize *)size;
- (NSString *)name;
- (void)setName:(NSString *)name;
- (id)identifier;
- (void)setIdentifier:(id)identifier;
@end

@interface NSCollectionLayoutSupplementaryItem : NSCollectionLayoutItem {
    NSString *_elementKind;
    NSCollectionLayoutAnchor *_containerAnchor;
    NSCollectionLayoutAnchor *_itemAnchor;
    NSInteger _zIndex;
}
+ (instancetype)supplementaryItemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                    elementKind:(NSString *)elementKind
                                containerAnchor:(NSCollectionLayoutAnchor *)containerAnchor;
+ (instancetype)supplementaryItemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                    elementKind:(NSString *)elementKind
                                containerAnchor:(NSCollectionLayoutAnchor *)containerAnchor
                                     itemAnchor:(NSCollectionLayoutAnchor *)itemAnchor;
@property NSInteger zIndex;
@property (readonly) NSString *elementKind;
@property (readonly) NSCollectionLayoutAnchor *containerAnchor;
@property (readonly) NSCollectionLayoutAnchor *itemAnchor;
@end

@interface NSCollectionLayoutBoundarySupplementaryItem : NSCollectionLayoutSupplementaryItem {
    BOOL _extendsBoundary;
    BOOL _pinToVisibleBounds;
    NSRectAlignment _alignment;
    NSPoint _offset;
}
+ (instancetype)boundarySupplementaryItemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                            elementKind:(NSString *)elementKind
                                              alignment:(NSRectAlignment)alignment;
+ (instancetype)boundarySupplementaryItemWithLayoutSize:(NSCollectionLayoutSize *)layoutSize
                                            elementKind:(NSString *)elementKind
                                              alignment:(NSRectAlignment)alignment
                                         absoluteOffset:(NSPoint)absoluteOffset;
@property BOOL extendsBoundary;
@property BOOL pinToVisibleBounds;
@property (readonly) NSRectAlignment alignment;
@property (readonly) NSPoint offset;
@end

@interface NSCollectionLayoutGroup : NSCollectionLayoutItem {
    NSArray *_subitems;
    NSCollectionLayoutSpacing *_interItemSpacing;
    BOOL _isHorizontal;
    NSInteger _count; /* > 0 when created via subitem:count: */
}
+ (instancetype)horizontalGroupWithLayoutSize:(NSCollectionLayoutSize *)layoutSize subitems:(NSArray *)subitems;
+ (instancetype)horizontalGroupWithLayoutSize:(NSCollectionLayoutSize *)layoutSize subitem:(NSCollectionLayoutItem *)subitem count:(NSInteger)count;
+ (instancetype)verticalGroupWithLayoutSize:(NSCollectionLayoutSize *)layoutSize subitems:(NSArray *)subitems;
+ (instancetype)verticalGroupWithLayoutSize:(NSCollectionLayoutSize *)layoutSize subitem:(NSCollectionLayoutItem *)subitem count:(NSInteger)count;

@property (copy) NSCollectionLayoutSpacing *interItemSpacing;
@property (readonly) NSArray *subitems;
- (NSInteger)count;
- (void)setCount:(NSInteger)count;
- (void)setSubitems:(NSArray *)subitems;

- (BOOL)_isHorizontal;
- (NSInteger)_explicitCount;
@end

typedef NS_ENUM(NSInteger, NSCollectionLayoutSectionOrthogonalScrollingBehavior) {
    NSCollectionLayoutSectionOrthogonalScrollingBehaviorNone = 0,
    NSCollectionLayoutSectionOrthogonalScrollingBehaviorContinuous = 1,
    NSCollectionLayoutSectionOrthogonalScrollingBehaviorContinuousGroupLeadingBoundary = 2,
    NSCollectionLayoutSectionOrthogonalScrollingBehaviorPaging = 3,
    NSCollectionLayoutSectionOrthogonalScrollingBehaviorGroupPaging = 4,
    NSCollectionLayoutSectionOrthogonalScrollingBehaviorGroupPagingCentered = 5
};

typedef void (^NSCollectionLayoutSectionVisibleItemsInvalidationHandler)(NSArray *visibleItems, NSPoint contentOffset, id<NSCollectionLayoutEnvironment> layoutEnvironment);

@interface NSCollectionLayoutSection : NSObject <NSCopying> {
    NSCollectionLayoutGroup *_group;
    NSSize _contentSize;
    NSDirectionalEdgeInsets _contentInsets;
    CGFloat _interGroupSpacing;
    NSCollectionLayoutSectionOrthogonalScrollingBehavior _orthogonalScrollingBehavior;
    NSArray *_boundarySupplementaryItems;
    NSCollectionLayoutSectionVisibleItemsInvalidationHandler _visibleItemsInvalidationHandler;
    BOOL _supplementariesFollowContentInsets;
    NSArray *_decorationItems;
}
+ (instancetype)sectionWithGroup:(NSCollectionLayoutGroup *)group;

@property NSDirectionalEdgeInsets contentInsets;
@property CGFloat interGroupSpacing;
@property NSCollectionLayoutSectionOrthogonalScrollingBehavior orthogonalScrollingBehavior;
@property (copy) NSArray *boundarySupplementaryItems;
@property BOOL supplementariesFollowContentInsets;
@property (copy) NSArray *decorationItems;
@property (copy) NSCollectionLayoutSectionVisibleItemsInvalidationHandler visibleItemsInvalidationHandler;
@property (readonly) NSCollectionLayoutGroup *group;
@property NSSize contentSize;
- (void)setGroup:(NSCollectionLayoutGroup *)group;
@end

@interface NSCollectionViewCompositionalLayoutConfiguration : NSObject <NSCopying> {
    NSCollectionViewScrollDirection _scrollDirection;
    CGFloat _interSectionSpacing;
    NSArray *_boundarySupplementaryItems;
}
@property NSCollectionViewScrollDirection scrollDirection;
@property CGFloat interSectionSpacing;
@property (copy) NSArray *boundarySupplementaryItems;
@end

typedef NSCollectionLayoutSection *(^NSCollectionViewCompositionalLayoutSectionProvider)(NSInteger sectionIndex, id<NSCollectionLayoutEnvironment> layoutEnvironment);

@interface NSCollectionViewCompositionalLayout : NSCollectionViewLayout {
    NSCollectionLayoutSection *_singleSection;
    NSCollectionViewCompositionalLayoutSectionProvider _sectionProvider;
    NSCollectionViewCompositionalLayoutConfiguration *_configuration;

    NSSize _cachedContentSize;
    NSMutableArray *_allAttributes;
    NSMutableDictionary *_itemAttributesByPath;
    NSMutableDictionary *_suppAttributesByKey;
    NSMutableDictionary *_orthogonalSectionRects; /* NSNumber(section) -> NSValue(NSRect) */
    NSMutableDictionary *_orthogonalSectionContentSizes; /* NSNumber(section) -> NSValue(NSSize) */
}

- (instancetype)initWithSection:(NSCollectionLayoutSection *)section;
- (instancetype)initWithSection:(NSCollectionLayoutSection *)section configuration:(NSCollectionViewCompositionalLayoutConfiguration *)configuration;
- (instancetype)initWithSectionProvider:(NSCollectionViewCompositionalLayoutSectionProvider)sectionProvider;
- (instancetype)initWithSectionProvider:(NSCollectionViewCompositionalLayoutSectionProvider)sectionProvider configuration:(NSCollectionViewCompositionalLayoutConfiguration *)configuration;

@property (copy) NSCollectionViewCompositionalLayoutConfiguration *configuration;

/* Internal orthogonal section metadata for NSCollectionView */
- (BOOL)_isSectionOrthogonal:(NSInteger)section;
- (NSRect)_orthogonalFrameForSection:(NSInteger)section;
- (NSSize)_orthogonalContentSizeForSection:(NSInteger)section;

@end
