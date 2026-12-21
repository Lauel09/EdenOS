/* Copyright (c) 2009 Christopher J. W. Lloyd
                 2026 EdenOS Contributors (Modern macOS 10.11+ & 10.15+ NSCollectionView)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSView.h>
#import <AppKit/NSCollectionViewItem.h>
#import <AppKit/NSCollectionViewLayout.h>
#import <AppKit/NSCollectionViewFlowLayout.h>
#import <AppKit/NSCollectionViewCompositionalLayout.h>

@class NSNib, NSClipView;

@interface NSIndexPath (NSCollectionViewAdditions)
+ (NSIndexPath *)indexPathForItem:(NSInteger)item inSection:(NSInteger)section;
@property (readonly) NSInteger item;
@property (readonly) NSInteger section;
@end

typedef NS_OPTIONS(NSUInteger, NSCollectionViewScrollPosition) {
    NSCollectionViewScrollPositionNone = 0,
    NSCollectionViewScrollPositionTop = 1 << 0,
    NSCollectionViewScrollPositionCenteredVertically = 1 << 1,
    NSCollectionViewScrollPositionBottom = 1 << 2,
    NSCollectionViewScrollPositionNearestHorizontalEdge = 1 << 9,
    NSCollectionViewScrollPositionLeft = 1 << 3,
    NSCollectionViewScrollPositionCenteredHorizontally = 1 << 4,
    NSCollectionViewScrollPositionRight = 1 << 5,
    NSCollectionViewScrollPositionLeadingEdge = 1 << 6,
    NSCollectionViewScrollPositionTrailingEdge = 1 << 7,
    NSCollectionViewScrollPositionNearestVerticalEdge = 1 << 8
};

@protocol NSCollectionViewDataSource <NSObject>
- (NSInteger)collectionView:(NSCollectionView *)collectionView numberOfItemsInSection:(NSInteger)section;
- (NSCollectionViewItem *)collectionView:(NSCollectionView *)collectionView itemForRepresentedObjectAtIndexPath:(NSIndexPath *)indexPath;
@optional
- (NSInteger)numberOfSectionsInCollectionView:(NSCollectionView *)collectionView;
- (NSView *)collectionView:(NSCollectionView *)collectionView viewForSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)kind atIndexPath:(NSIndexPath *)indexPath;
@end

@protocol NSCollectionViewDelegate <NSObject>
@optional
- (void)collectionView:(NSCollectionView *)collectionView willDisplayItem:(NSCollectionViewItem *)item forRepresentedObjectAtIndexPath:(NSIndexPath *)indexPath;
- (void)collectionView:(NSCollectionView *)collectionView didEndDisplayingItem:(NSCollectionViewItem *)item forRepresentedObjectAtIndexPath:(NSIndexPath *)indexPath;
- (NSSet *)collectionView:(NSCollectionView *)collectionView shouldSelectItemsAtIndexPaths:(NSSet *)indexPaths;
- (NSSet *)collectionView:(NSCollectionView *)collectionView shouldDeselectItemsAtIndexPaths:(NSSet *)indexPaths;
- (void)collectionView:(NSCollectionView *)collectionView didSelectItemsAtIndexPaths:(NSSet *)indexPaths;
- (void)collectionView:(NSCollectionView *)collectionView didDeselectItemsAtIndexPaths:(NSSet *)indexPaths;
@end

@interface NSCollectionView : NSView {
    /* Legacy 10.5 properties */
    NSArray *_content;
    NSCollectionViewItem *_itemPrototype;
    NSSize _minItemSize;
    NSSize _maxItemSize;
    NSUInteger _maxNumberOfRows;
    NSUInteger _maxNumberOfColumns;
    NSArray *_backgroundColors;
    NSIndexSet *_selectionIndexes;

    /* Modern 10.11+ properties */
    id<NSCollectionViewDataSource> _dataSource;
    id<NSCollectionViewDelegate> _delegate;
    NSCollectionViewLayout *_collectionViewLayout;
    BOOL _isSelectable;
    BOOL _allowsMultipleSelection;
    BOOL _allowsEmptySelection;
    NSMutableSet *_selectionIndexPaths;

    NSMutableDictionary *_registeredItemClasses;
    NSMutableDictionary *_registeredItemNibs;
    NSMutableDictionary *_registeredSuppClasses;
    NSMutableDictionary *_registeredSuppNibs;
    NSMutableDictionary *_itemReusePool;
    NSMutableDictionary *_suppReusePool;

    NSMutableDictionary *_visibleItemsByPath;
    NSMutableDictionary *_visibleSuppViewsByKey;
    NSMutableDictionary *_orthogonalScrollViewsBySection;
    BOOL _layoutNeedsPrepare;
    BOOL _inLayoutPass;
    BOOL _inBatchUpdates;
    NSClipView *_observedClipView;

    /* Marquee selection */
    BOOL _isMarqueeSelecting;
    NSRect _marqueeRect;
}

@property (assign) id<NSCollectionViewDataSource> dataSource;
@property (assign) id<NSCollectionViewDelegate> delegate;
@property (retain) NSCollectionViewLayout *collectionViewLayout;
@property (getter=isSelectable) BOOL selectable;
@property BOOL allowsMultipleSelection;
@property BOOL allowsEmptySelection;
@property (copy) NSSet *selectionIndexPaths;
@property (copy) NSArray *backgroundColors;
@property (readonly) NSInteger numberOfSections;

/* Registration & Recycling */
- (void)registerClass:(Class)itemClass forItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier;
- (void)registerNib:(NSNib *)nib forItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier;
- (void)registerClass:(Class)viewClass forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind withIdentifier:(NSUserInterfaceItemIdentifier)identifier;
- (void)registerNib:(NSNib *)nib forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind withIdentifier:(NSUserInterfaceItemIdentifier)identifier;
- (void)registerClass:(Class)viewClass forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind withReuseIdentifier:(NSUserInterfaceItemIdentifier)identifier;
- (void)registerNib:(NSNib *)nib forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind withReuseIdentifier:(NSUserInterfaceItemIdentifier)identifier;

- (NSCollectionViewItem *)makeItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier forIndexPath:(NSIndexPath *)indexPath;
- (NSView *)makeSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind withIdentifier:(NSUserInterfaceItemIdentifier)identifier forIndexPath:(NSIndexPath *)indexPath;

/* Data & Batch Updates */
- (NSInteger)numberOfSections;
- (NSInteger)numberOfItemsInSection:(NSInteger)section;
- (void)reloadData;
- (void)reloadSections:(NSIndexSet *)sections;
- (void)reloadItemsAtIndexPaths:(NSSet *)indexPaths;
- (void)insertSections:(NSIndexSet *)sections;
- (void)deleteSections:(NSIndexSet *)sections;
- (void)moveSection:(NSInteger)section toSection:(NSInteger)newSection;
- (void)insertItemsAtIndexPaths:(NSSet *)indexPaths;
- (void)deleteItemsAtIndexPaths:(NSSet *)indexPaths;
- (void)moveItemAtIndexPath:(NSIndexPath *)indexPath toIndexPath:(NSIndexPath *)newIndexPath;
- (void)performBatchUpdates:(void (^)(void))updates completionHandler:(void (^)(BOOL finished))completionHandler;

/* Visible Items & Layout Queries */
- (NSArray *)visibleItems;
- (NSSet *)indexPathsForVisibleItems;
- (NSCollectionViewItem *)itemAtIndexPath:(NSIndexPath *)indexPath;
- (NSView *)supplementaryViewForElementKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPath:(NSIndexPath *)indexPath;
- (NSCollectionViewLayoutAttributes *)layoutAttributesForItemAtIndexPath:(NSIndexPath *)indexPath;
- (NSCollectionViewLayoutAttributes *)layoutAttributesForSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)kind atIndexPath:(NSIndexPath *)indexPath;
- (NSIndexPath *)indexPathForItemAtPoint:(NSPoint)point;

/* Selection */
- (void)selectItemsAtIndexPaths:(NSSet *)indexPaths scrollPosition:(NSCollectionViewScrollPosition)scrollPosition;
- (void)deselectItemsAtIndexPaths:(NSSet *)indexPaths;
- (void)selectAll:(id)sender;
- (void)deselectAll:(id)sender;
- (void)scrollToItemsAtIndexPaths:(NSSet *)indexPaths scrollPosition:(NSCollectionViewScrollPosition)scrollPosition;

/* Legacy 10.5 APIs */
- (NSArray *)content;
- (NSCollectionViewItem *)itemPrototype;
- (NSSize)minItemSize;
- (NSSize)maxItemSize;
- (NSUInteger)maxNumberOfRows;
- (NSUInteger)maxNumberOfColumns;
- (NSIndexSet *)selectionIndexes;
- (void)setContent:(NSArray *)value;
- (void)setItemPrototype:(NSCollectionViewItem *)value;
- (void)setMinItemSize:(NSSize)value;
- (void)setMaxItemSize:(NSSize)value;
- (void)setMaxNumberOfRows:(NSUInteger)value;
- (void)setMaxNumberOfColumns:(NSUInteger)value;
- (void)setSelectionIndexes:(NSIndexSet *)value;
- (BOOL)isFirstResponder;
- (NSCollectionViewItem *)newItemForRepresentedObject:(id)object;

/* Internal layout hook */
- (void)_noteLayoutInvalidated;

@end
