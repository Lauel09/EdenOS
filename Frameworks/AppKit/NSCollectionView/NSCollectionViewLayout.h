/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSCollectionViewLayout.h — Modern macOS 10.11+ NSCollectionView layout base classes
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>
#import <AppKit/NSTableCellView.h>
#import <CoreGraphics/CGAffineTransform.h>

#define EDEN_LAYOUT_ATTRIBUTES_CENTER_API 1

@class NSCollectionView, NSIndexPath;

typedef NSString *NSCollectionViewSupplementaryElementKind;

typedef NS_ENUM(NSInteger, NSCollectionElementCategory) {
    NSCollectionElementCategoryItem = 0,
    NSCollectionElementCategorySupplementaryView = 1,
    NSCollectionElementCategoryDecorationView = 2,
    NSCollectionElementCategoryInterItemGap = 3
};

typedef NS_ENUM(NSInteger, NSCollectionViewScrollDirection) {
    NSCollectionViewScrollDirectionVertical = 0,
    NSCollectionViewScrollDirectionHorizontal = 1
};

@interface NSCollectionViewLayoutAttributes : NSObject <NSCopying> {
    NSRect _frame;
    CGFloat _alpha;
    NSInteger _zIndex;
    BOOL _hidden;
    BOOL _floating;
    NSIndexPath *_indexPath;
    NSCollectionElementCategory _representedElementCategory;
    NSCollectionViewSupplementaryElementKind _representedElementKind;
    CGAffineTransform _transform;
}

@property NSRect frame;
@property NSSize size;
@property NSPoint center;
@property NSRect bounds;
@property CGFloat alpha;
@property NSInteger zIndex;
@property (getter=isHidden) BOOL hidden;
@property (getter=isFloating) BOOL floating;
@property (retain) NSIndexPath *indexPath;
@property (readonly) NSCollectionElementCategory representedElementCategory;
@property (readonly) NSCollectionViewSupplementaryElementKind representedElementKind;
@property CGAffineTransform transform;

+ (instancetype)layoutAttributesForItemWithIndexPath:(NSIndexPath *)indexPath;
+ (instancetype)layoutAttributesForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind withIndexPath:(NSIndexPath *)indexPath;
+ (instancetype)layoutAttributesForDecorationViewOfKind:(NSString *)decorationViewKind withIndexPath:(NSIndexPath *)indexPath;

@end

@interface NSCollectionViewLayoutInvalidationContext : NSObject {
    BOOL _invalidateEverything;
    BOOL _invalidateDataSourceCounts;
    NSMutableSet *_invalidatedItemIndexPaths;
    NSMutableDictionary *_invalidatedSupplementaryIndexPaths;
    NSPoint _contentOffsetAdjustment;
    NSSize _contentSizeAdjustment;
}

@property (readonly) BOOL invalidateEverything;
@property (readonly) BOOL invalidateDataSourceCounts;
@property (readonly) NSSet *invalidatedItemIndexPaths;
@property (readonly) NSDictionary *invalidatedSupplementaryIndexPaths;
@property NSPoint contentOffsetAdjustment;
@property NSSize contentSizeAdjustment;

- (void)invalidateItemsAtIndexPaths:(NSSet *)indexPaths;
- (void)invalidateSupplementaryElementsOfKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPaths:(NSSet *)indexPaths;

/* Internal setters */
- (void)_setInvalidateEverything:(BOOL)flag;
- (void)_setInvalidateDataSourceCounts:(BOOL)flag;

@end

@interface NSCollectionViewLayout : NSObject <NSCoding> {
    NSCollectionView *_collectionView;
}

@property (readonly, assign) NSCollectionView *collectionView;
@property (readonly) NSSize collectionViewContentSize;

- (NSCollectionView *)collectionView;
- (void)_setCollectionView:(NSCollectionView *)collectionView;

- (void)invalidateLayout;
- (void)invalidateLayoutWithContext:(NSCollectionViewLayoutInvalidationContext *)context;
+ (Class)invalidationContextClass;

- (void)prepareLayout;
- (NSSize)collectionViewContentSize;
- (NSArray *)layoutAttributesForElementsInRect:(NSRect)rect;
- (NSCollectionViewLayoutAttributes *)layoutAttributesForItemAtIndexPath:(NSIndexPath *)indexPath;
- (NSCollectionViewLayoutAttributes *)layoutAttributesForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPath:(NSIndexPath *)indexPath;
- (NSCollectionViewLayoutAttributes *)layoutAttributesForDecorationViewOfKind:(NSString *)decorationViewKind atIndexPath:(NSIndexPath *)indexPath;

- (BOOL)shouldInvalidateLayoutForBoundsChange:(NSRect)newBounds;
- (NSCollectionViewLayoutInvalidationContext *)invalidationContextForBoundsChange:(NSRect)newBounds;

@end
