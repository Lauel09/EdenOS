/* Copyright (c) 2009 Christopher J. W. Lloyd
                 2026 EdenOS Contributors (Modern macOS 10.11+ & 10.15+ NSCollectionView)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSCollectionView.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSScrollView.h>
#import <AppKit/NSClipView.h>
#import <AppKit/NSNib.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSRaise.h>
#import <math.h>
#import <AppKit/NSView+AutoLayout.h>

static const NSUInteger kEdenCVMaxPoolPerIdentifier = 32;

@implementation NSIndexPath (NSCollectionViewAdditions)

+ (NSIndexPath *)indexPathForItem:(NSInteger)item inSection:(NSInteger)section {
    NSUInteger indexes[2] = { (NSUInteger)section, (NSUInteger)item };
    return [NSIndexPath indexPathWithIndexes:indexes length:2];
}

- (NSInteger)section {
    return ([self length] >= 1) ? (NSInteger)[self indexAtPosition:0] : 0;
}

- (NSInteger)item {
    return ([self length] >= 2) ? (NSInteger)[self indexAtPosition:1] : 0;
}

@end

@implementation NSCollectionView

static NSString *_edenCVSuppPoolKey(NSString *kind, NSString *ident) {
    return [NSString stringWithFormat:@"%@::%@", kind ? kind : @"", ident ? ident : @""];
}

static NSString *_edenCVSuppVisibleKey(NSString *kind, NSIndexPath *path) {
    return [NSString stringWithFormat:@"%@::%ld:%ld", kind ? kind : @"", (long)[path section], (long)[path item]];
}

- (void)_initCollectionViewState {
    _isSelectable = YES;
    _allowsMultipleSelection = NO;
    _allowsEmptySelection = YES;
    _selectionIndexPaths = [[NSMutableSet alloc] init];
    _registeredItemClasses = [[NSMutableDictionary alloc] init];
    _registeredItemNibs = [[NSMutableDictionary alloc] init];
    _registeredSuppClasses = [[NSMutableDictionary alloc] init];
    _registeredSuppNibs = [[NSMutableDictionary alloc] init];
    _itemReusePool = [[NSMutableDictionary alloc] init];
    _suppReusePool = [[NSMutableDictionary alloc] init];
    _visibleItemsByPath = [[NSMutableDictionary alloc] init];
    _visibleSuppViewsByKey = [[NSMutableDictionary alloc] init];
    _orthogonalScrollViewsBySection = [[NSMutableDictionary alloc] init];
    _layoutNeedsPrepare = YES;
    _inLayoutPass = NO;
    _inBatchUpdates = NO;
    _observedClipView = nil;
    _isMarqueeSelecting = NO;
    _marqueeRect = NSZeroRect;
}

- (id)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self != nil) {
        [self _initCollectionViewState];
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        [self _initCollectionViewState];
    }
    return self;
}

- (void)_stopObservingClipView {
    if (_observedClipView != nil) {
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:NSViewBoundsDidChangeNotification
                                                      object:_observedClipView];
        _observedClipView = nil;
    }
}

- (void)dealloc {
    [self _stopObservingClipView];
    [_collectionViewLayout _setCollectionView:nil];
    [_collectionViewLayout release];
    [_selectionIndexPaths release];
    [_registeredItemClasses release];
    [_registeredItemNibs release];
    [_registeredSuppClasses release];
    [_registeredSuppNibs release];
    [_itemReusePool release];
    [_suppReusePool release];
    [_visibleItemsByPath release];
    [_visibleSuppViewsByKey release];
    [_orthogonalScrollViewsBySection release];
    [_content release];
    [_itemPrototype release];
    [_backgroundColors release];
    [_selectionIndexes release];
    [super dealloc];
}

- (BOOL)isFlipped {
    return YES;
}

#pragma mark - Properties

- (id<NSCollectionViewDataSource>)dataSource { return _dataSource; }
- (void)setDataSource:(id<NSCollectionViewDataSource>)dataSource {
    _dataSource = dataSource;
    [self reloadData];
}

- (id<NSCollectionViewDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id<NSCollectionViewDelegate>)delegate {
    _delegate = delegate;
}

- (NSCollectionViewLayout *)collectionViewLayout { return _collectionViewLayout; }
- (void)setCollectionViewLayout:(NSCollectionViewLayout *)layout {
    if (_collectionViewLayout != layout) {
        [_collectionViewLayout _setCollectionView:nil];
        [_collectionViewLayout release];
        _collectionViewLayout = [layout retain];
        [_collectionViewLayout _setCollectionView:self];
        _layoutNeedsPrepare = YES;
        [self reloadData];
    }
}

- (BOOL)isSelectable { return _isSelectable; }
- (void)setSelectable:(BOOL)value { _isSelectable = value; }

- (BOOL)allowsMultipleSelection { return _allowsMultipleSelection; }
- (void)setAllowsMultipleSelection:(BOOL)value { _allowsMultipleSelection = value; }

- (BOOL)allowsEmptySelection { return _allowsEmptySelection; }
- (void)setAllowsEmptySelection:(BOOL)value { _allowsEmptySelection = value; }

- (NSSet *)selectionIndexPaths {
    return [[_selectionIndexPaths copy] autorelease];
}

- (void)setSelectionIndexPaths:(NSSet *)indexPaths {
    [_selectionIndexPaths removeAllObjects];
    if (indexPaths != nil)
        [_selectionIndexPaths unionSet:indexPaths];
    for (NSIndexPath *ip in _visibleItemsByPath) {
        NSCollectionViewItem *item = [_visibleItemsByPath objectForKey:ip];
        [item setSelected:[_selectionIndexPaths containsObject:ip]];
    }
    [self setNeedsDisplay:YES];
}

- (NSArray *)backgroundColors { return _backgroundColors; }
- (void)setBackgroundColors:(NSArray *)value {
    value = [value copy];
    [_backgroundColors release];
    _backgroundColors = value;
    [self setNeedsDisplay:YES];
}

#pragma mark - Registration & Recycling

- (void)registerClass:(Class)itemClass forItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    if (identifier == nil) return;
    if (itemClass == Nil) {
        [_registeredItemClasses removeObjectForKey:identifier];
    } else {
        [_registeredItemClasses setObject:itemClass forKey:identifier];
    }
}

- (void)registerNib:(NSNib *)nib forItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    if (identifier == nil) return;
    if (nib == nil) {
        [_registeredItemNibs removeObjectForKey:identifier];
    } else {
        [_registeredItemNibs setObject:nib forKey:identifier];
    }
}

- (void)registerClass:(Class)viewClass
forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind
       withIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    [self registerClass:viewClass forSupplementaryViewOfKind:kind withReuseIdentifier:identifier];
}

- (void)registerNib:(NSNib *)nib
forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind
     withIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    [self registerNib:nib forSupplementaryViewOfKind:kind withReuseIdentifier:identifier];
}

- (void)registerClass:(Class)viewClass
forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind
  withReuseIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    if (kind == nil || identifier == nil) return;
    NSString *key = _edenCVSuppPoolKey(kind, identifier);
    if (viewClass == Nil) {
        [_registeredSuppClasses removeObjectForKey:key];
    } else {
        [_registeredSuppClasses setObject:viewClass forKey:key];
    }
}

- (void)registerNib:(NSNib *)nib
forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind
withReuseIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    if (kind == nil || identifier == nil) return;
    NSString *key = _edenCVSuppPoolKey(kind, identifier);
    if (nib == nil) {
        [_registeredSuppNibs removeObjectForKey:key];
    } else {
        [_registeredSuppNibs setObject:nib forKey:key];
    }
}

- (NSCollectionViewItem *)makeItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier
                                    forIndexPath:(NSIndexPath *)indexPath {
    (void)indexPath;
    if (identifier == nil) return nil;

    NSMutableArray *pool = [_itemReusePool objectForKey:identifier];
    if (pool != nil && [pool count] > 0) {
        NSCollectionViewItem *item = [[pool lastObject] retain];
        [pool removeLastObject];
        [item prepareForReuse];
        [item _setCollectionView:self];
        return [item autorelease];
    }

    NSCollectionViewItem *item = nil;
    NSNib *nib = [_registeredItemNibs objectForKey:identifier];
    if (nib != nil) {
        NSArray *topLevel = nil;
        if ([nib respondsToSelector:@selector(instantiateWithOwner:topLevelObjects:)]) {
            [nib instantiateWithOwner:self topLevelObjects:&topLevel];
        } else if ([nib respondsToSelector:@selector(instantiateNibWithOwner:topLevelObjects:)]) {
            [nib instantiateNibWithOwner:self topLevelObjects:&topLevel];
        }
        for (id obj in topLevel) {
            if ([obj isKindOfClass:[NSCollectionViewItem class]]) {
                item = [(NSCollectionViewItem *)obj retain];
                break;
            }
        }
    }

    if (item == nil) {
        Class cls = [_registeredItemClasses objectForKey:identifier];
        if (cls == Nil) cls = [NSCollectionViewItem class];
        item = [[cls alloc] initWithNibName:nil bundle:nil];
    }

    [item setIdentifier:identifier];
    [item _setCollectionView:self];
    (void)[item view];
    return [item autorelease];
}

- (NSView *)makeSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind
                         withIdentifier:(NSUserInterfaceItemIdentifier)identifier
                           forIndexPath:(NSIndexPath *)indexPath {
    (void)indexPath;
    if (elementKind == nil || identifier == nil) return nil;
    NSString *key = _edenCVSuppPoolKey(elementKind, identifier);

    NSMutableArray *pool = [_suppReusePool objectForKey:key];
    if (pool != nil && [pool count] > 0) {
        NSView *view = [[pool lastObject] retain];
        [pool removeLastObject];
        [view prepareForReuse];
        return [view autorelease];
    }

    NSView *view = nil;
    NSNib *nib = [_registeredSuppNibs objectForKey:key];
    if (nib != nil) {
        NSArray *topLevel = nil;
        if ([nib respondsToSelector:@selector(instantiateWithOwner:topLevelObjects:)]) {
            [nib instantiateWithOwner:self topLevelObjects:&topLevel];
        } else if ([nib respondsToSelector:@selector(instantiateNibWithOwner:topLevelObjects:)]) {
            [nib instantiateNibWithOwner:self topLevelObjects:&topLevel];
        }
        for (id obj in topLevel) {
            if ([obj isKindOfClass:[NSView class]]) {
                view = [(NSView *)obj retain];
                break;
            }
        }
    }

    if (view == nil) {
        Class cls = [_registeredSuppClasses objectForKey:key];
        if (cls == Nil) cls = [NSView class];
        view = [[cls alloc] initWithFrame:NSZeroRect];
    }

    [view setIdentifier:identifier];
    return [view autorelease];
}

- (void)_recycleItem:(NSCollectionViewItem *)item atIndexPath:(NSIndexPath *)indexPath {
    if (item == nil) return;
    [[item view] removeFromSuperview];
    if (_delegate != nil && [_delegate respondsToSelector:@selector(collectionView:didEndDisplayingItem:forRepresentedObjectAtIndexPath:)]) {
        [_delegate collectionView:self didEndDisplayingItem:item forRepresentedObjectAtIndexPath:indexPath];
    }
    NSUserInterfaceItemIdentifier ident = [item identifier];
    if (ident != nil) {
        NSMutableArray *pool = [_itemReusePool objectForKey:ident];
        if (pool == nil) {
            pool = [NSMutableArray array];
            [_itemReusePool setObject:pool forKey:ident];
        }
        if ([pool count] < kEdenCVMaxPoolPerIdentifier) {
            [pool addObject:item];
        }
    }
}

- (void)_recycleAllVisibleViews {
    NSArray *paths = [[_visibleItemsByPath allKeys] copy];
    for (NSIndexPath *ip in paths) {
        NSCollectionViewItem *item = [[_visibleItemsByPath objectForKey:ip] retain];
        [_visibleItemsByPath removeObjectForKey:ip];
        [self _recycleItem:item atIndexPath:ip];
        [item release];
    }
    [paths release];

    NSArray *suppKeys = [[_visibleSuppViewsByKey allKeys] copy];
    for (NSString *sk in suppKeys) {
        NSView *sv = [[_visibleSuppViewsByKey objectForKey:sk] retain];
        [_visibleSuppViewsByKey removeObjectForKey:sk];
        [sv removeFromSuperview];
        [sv release];
    }
    [suppKeys release];

    for (NSNumber *secNum in _orthogonalScrollViewsBySection) {
        NSScrollView *scroll = [_orthogonalScrollViewsBySection objectForKey:secNum];
        [scroll removeFromSuperview];
    }
    [_orthogonalScrollViewsBySection removeAllObjects];
}

#pragma mark - Data Queries & Layout

- (NSInteger)numberOfSections {
    if (_dataSource == nil) return 0;
    if ([_dataSource respondsToSelector:@selector(numberOfSectionsInCollectionView:)]) {
        NSInteger n = [_dataSource numberOfSectionsInCollectionView:self];
        return MAX(0, n);
    }
    return 1;
}

- (NSInteger)numberOfItemsInSection:(NSInteger)section {
    if (_dataSource == nil || section < 0) return 0;
    NSInteger n = [_dataSource collectionView:self numberOfItemsInSection:section];
    return MAX(0, n);
}

- (void)_noteLayoutInvalidated {
    _layoutNeedsPrepare = YES;
    if (!_inBatchUpdates) {
        [self _performLayoutPass];
    }
}

- (void)_ensureLayoutPrepared {
    if (_collectionViewLayout == nil) return;
    if (_layoutNeedsPrepare) {
        [_collectionViewLayout prepareLayout];
        _layoutNeedsPrepare = NO;
        NSSize contentSize = [_collectionViewLayout collectionViewContentSize];
        NSSize superSize = ([self superview] != nil) ? [[self superview] bounds].size : NSZeroSize;
        NSSize finalSize = NSMakeSize(MAX(contentSize.width, superSize.width),
                                      MAX(contentSize.height, superSize.height));
        if (!NSEqualSizes([self frame].size, finalSize) && finalSize.width > 0.0 && finalSize.height > 0.0) {
            [super setFrameSize:finalSize];
        }
    }
}

- (void)_performLayoutPass {
    if (_collectionViewLayout == nil || _dataSource == nil || _inLayoutPass)
        return;

    _inLayoutPass = YES;
    [self _ensureLayoutPrepared];

    NSRect visRect = ([self superview] != nil) ? [self visibleRect] : [self bounds];
    if (NSIsEmptyRect(visRect))
        visRect = [self bounds];

    /* Expand query rect slightly for smooth scrolling while keeping live pool tightly bounded */
    NSRect queryRect = NSInsetRect(visRect, -20.0, -20.0);
    NSArray *visibleAttrs = [_collectionViewLayout layoutAttributesForElementsInRect:queryRect];

    NSMutableSet *neededItemPaths = [NSMutableSet set];
    NSMutableSet *neededSuppKeys = [NSMutableSet set];

    for (NSCollectionViewLayoutAttributes *attrs in visibleAttrs) {
        if ([attrs representedElementCategory] == NSCollectionElementCategoryItem && [attrs indexPath] != nil) {
            [neededItemPaths addObject:[attrs indexPath]];
        } else if ([attrs representedElementCategory] == NSCollectionElementCategorySupplementaryView &&
                   [attrs indexPath] != nil && [attrs representedElementKind] != nil) {
            [neededSuppKeys addObject:_edenCVSuppVisibleKey([attrs representedElementKind], [attrs indexPath])];
        }
    }

    /* 1. Recycle offscreen items */
    NSArray *curPaths = [[_visibleItemsByPath allKeys] copy];
    for (NSIndexPath *ip in curPaths) {
        if (![neededItemPaths containsObject:ip]) {
            NSCollectionViewItem *item = [[_visibleItemsByPath objectForKey:ip] retain];
            [_visibleItemsByPath removeObjectForKey:ip];
            [self _recycleItem:item atIndexPath:ip];
            [item release];
        }
    }
    [curPaths release];

    /* 2. Remove offscreen supplementary views */
    NSArray *curSupps = [[_visibleSuppViewsByKey allKeys] copy];
    for (NSString *sk in curSupps) {
        if (![neededSuppKeys containsObject:sk]) {
            NSView *sv = [[_visibleSuppViewsByKey objectForKey:sk] retain];
            [_visibleSuppViewsByKey removeObjectForKey:sk];
            [sv removeFromSuperview];
            [sv release];
        }
    }
    [curSupps release];

    /* 3. Materialize & position visible items and supplementary views */
    for (NSCollectionViewLayoutAttributes *attrs in visibleAttrs) {
        if ([attrs representedElementCategory] == NSCollectionElementCategoryItem) {
            NSIndexPath *ip = [attrs indexPath];
            NSCollectionViewItem *item = [_visibleItemsByPath objectForKey:ip];
            if (item == nil) {
                item = [_dataSource collectionView:self itemForRepresentedObjectAtIndexPath:ip];
                if (item != nil) {
                    [item _setCollectionView:self];
                    [item setSelected:[_selectionIndexPaths containsObject:ip]];
                    [item applyLayoutAttributes:attrs];
                    if (_delegate != nil && [_delegate respondsToSelector:@selector(collectionView:willDisplayItem:forRepresentedObjectAtIndexPath:)]) {
                        [_delegate collectionView:self willDisplayItem:item forRepresentedObjectAtIndexPath:ip];
                    }
                    [self addSubview:[item view]];
                    [_visibleItemsByPath setObject:item forKey:ip];
                }
            } else {
                [item applyLayoutAttributes:attrs];
                [item setSelected:[_selectionIndexPaths containsObject:ip]];
            }
        } else if ([attrs representedElementCategory] == NSCollectionElementCategorySupplementaryView) {
            NSString *kind = [attrs representedElementKind];
            NSIndexPath *ip = [attrs indexPath];
            NSString *sk = _edenCVSuppVisibleKey(kind, ip);
            NSView *sv = [_visibleSuppViewsByKey objectForKey:sk];
            if (sv == nil && [_dataSource respondsToSelector:@selector(collectionView:viewForSupplementaryElementOfKind:atIndexPath:)]) {
                sv = [_dataSource collectionView:self viewForSupplementaryElementOfKind:kind atIndexPath:ip];
                if (sv != nil) {
                    [sv setFrame:[attrs frame]];
                    [self addSubview:sv];
                    [_visibleSuppViewsByKey setObject:sv forKey:sk];
                }
            } else if (sv != nil) {
                [sv setFrame:[attrs frame]];
            }
        }
    }

    _inLayoutPass = NO;
}

- (void)_clipViewBoundsDidChange:(NSNotification *)note {
    (void)note;
    if (_collectionViewLayout != nil &&
        [_collectionViewLayout shouldInvalidateLayoutForBoundsChange:[self visibleRect]]) {
        _layoutNeedsPrepare = YES;
    }
    [self _performLayoutPass];
}

- (void)viewDidMoveToSuperview {
    [super viewDidMoveToSuperview];
    [self _stopObservingClipView];
    NSView *sv = [self superview];
    if ([sv isKindOfClass:[NSClipView class]]) {
        _observedClipView = (NSClipView *)sv;
        [_observedClipView setPostsBoundsChangedNotifications:YES];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_clipViewBoundsDidChange:)
                                                     name:NSViewBoundsDidChangeNotification
                                                   object:_observedClipView];
    }
    if (sv != nil) {
        _layoutNeedsPrepare = YES;
        [self _performLayoutPass];
    }
}

- (void)layout {
    [super layout];
    [self _performLayoutPass];
}

- (void)setFrameSize:(NSSize)newSize {
    NSSize oldSize = [self frame].size;
    [super setFrameSize:newSize];
    if (fabs(oldSize.width - newSize.width) > 0.5 || fabs(oldSize.height - newSize.height) > 0.5) {
        if (_collectionViewLayout != nil &&
            [_collectionViewLayout shouldInvalidateLayoutForBoundsChange:NSMakeRect(0, 0, newSize.width, newSize.height)]) {
            _layoutNeedsPrepare = YES;
        }
        [self _performLayoutPass];
    }
}

- (void)reloadData {
    [self _recycleAllVisibleViews];
    _layoutNeedsPrepare = YES;
    [self _performLayoutPass];
    [self setNeedsDisplay:YES];
}

- (void)reloadSections:(NSIndexSet *)sections {
    (void)sections;
    if (!_inBatchUpdates) [self reloadData];
}

- (void)reloadItemsAtIndexPaths:(NSSet *)indexPaths {
    if (indexPaths == nil) return;
    if (!_inBatchUpdates) {
        for (NSIndexPath *ip in indexPaths) {
            NSCollectionViewItem *item = [[_visibleItemsByPath objectForKey:ip] retain];
            if (item != nil) {
                [_visibleItemsByPath removeObjectForKey:ip];
                [self _recycleItem:item atIndexPath:ip];
                [item release];
            }
        }
        [self _performLayoutPass];
        [self setNeedsDisplay:YES];
    }
}

- (void)insertSections:(NSIndexSet *)sections { (void)sections; _layoutNeedsPrepare = YES; if (!_inBatchUpdates) [self reloadData]; }
- (void)deleteSections:(NSIndexSet *)sections { (void)sections; _layoutNeedsPrepare = YES; if (!_inBatchUpdates) [self reloadData]; }
- (void)moveSection:(NSInteger)section toSection:(NSInteger)newSection { (void)section; (void)newSection; _layoutNeedsPrepare = YES; if (!_inBatchUpdates) [self reloadData]; }
- (void)insertItemsAtIndexPaths:(NSSet *)indexPaths { (void)indexPaths; _layoutNeedsPrepare = YES; if (!_inBatchUpdates) [self reloadData]; }
- (void)deleteItemsAtIndexPaths:(NSSet *)indexPaths { (void)indexPaths; _layoutNeedsPrepare = YES; if (!_inBatchUpdates) [self reloadData]; }
- (void)moveItemAtIndexPath:(NSIndexPath *)indexPath toIndexPath:(NSIndexPath *)newIndexPath { (void)indexPath; (void)newIndexPath; _layoutNeedsPrepare = YES; if (!_inBatchUpdates) [self reloadData]; }

- (void)performBatchUpdates:(void (^)(void))updates completionHandler:(void (^)(BOOL finished))completionHandler {
    BOOL wasBatch = _inBatchUpdates;
    _inBatchUpdates = YES;
    if (updates != nil) {
        updates();
    }
    _inBatchUpdates = wasBatch;
    if (!_inBatchUpdates) {
        [self reloadData];
    }
    if (completionHandler != nil) {
        completionHandler(YES);
    }
}

#pragma mark - Visible Queries

- (NSArray *)visibleItems {
    return [_visibleItemsByPath allValues];
}

- (NSSet *)indexPathsForVisibleItems {
    return [NSSet setWithArray:[_visibleItemsByPath allKeys]];
}

- (NSCollectionViewItem *)itemAtIndexPath:(NSIndexPath *)indexPath {
    if (indexPath == nil) return nil;
    return [_visibleItemsByPath objectForKey:indexPath];
}

- (NSView *)supplementaryViewForElementKind:(NSCollectionViewSupplementaryElementKind)elementKind
                                atIndexPath:(NSIndexPath *)indexPath {
    if (elementKind == nil || indexPath == nil) return nil;
    return [_visibleSuppViewsByKey objectForKey:_edenCVSuppVisibleKey(elementKind, indexPath)];
}

- (NSCollectionViewLayoutAttributes *)layoutAttributesForItemAtIndexPath:(NSIndexPath *)indexPath {
    [self _ensureLayoutPrepared];
    return [_collectionViewLayout layoutAttributesForItemAtIndexPath:indexPath];
}

- (NSCollectionViewLayoutAttributes *)layoutAttributesForSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)kind
                                                                        atIndexPath:(NSIndexPath *)indexPath {
    [self _ensureLayoutPrepared];
    return [_collectionViewLayout layoutAttributesForSupplementaryViewOfKind:kind atIndexPath:indexPath];
}

- (NSIndexPath *)indexPathForItemAtPoint:(NSPoint)point {
    [self _ensureLayoutPrepared];
    NSArray *attrs = [_collectionViewLayout layoutAttributesForElementsInRect:NSMakeRect(point.x, point.y, 1.0, 1.0)];
    for (NSCollectionViewLayoutAttributes *a in attrs) {
        if ([a representedElementCategory] == NSCollectionElementCategoryItem &&
            NSPointInRect(point, [a frame])) {
            return [a indexPath];
        }
    }
    return nil;
}

#pragma mark - Selection & Marquee

- (void)selectItemsAtIndexPaths:(NSSet *)indexPaths scrollPosition:(NSCollectionViewScrollPosition)scrollPosition {
    if (!_isSelectable || indexPaths == nil) return;
    NSSet *toSelect = indexPaths;
    if (_delegate != nil && [_delegate respondsToSelector:@selector(collectionView:shouldSelectItemsAtIndexPaths:)]) {
        toSelect = [_delegate collectionView:self shouldSelectItemsAtIndexPaths:indexPaths];
    }
    if ([toSelect count] == 0) return;

    if (!_allowsMultipleSelection) {
        [_selectionIndexPaths removeAllObjects];
        id first = [toSelect anyObject];
        if (first != nil) [_selectionIndexPaths addObject:first];
    } else {
        [_selectionIndexPaths unionSet:toSelect];
    }

    for (NSIndexPath *ip in _visibleItemsByPath) {
        NSCollectionViewItem *item = [_visibleItemsByPath objectForKey:ip];
        [item setSelected:[_selectionIndexPaths containsObject:ip]];
    }

    if (scrollPosition != NSCollectionViewScrollPositionNone) {
        [self scrollToItemsAtIndexPaths:toSelect scrollPosition:scrollPosition];
    }

    if (_delegate != nil && [_delegate respondsToSelector:@selector(collectionView:didSelectItemsAtIndexPaths:)]) {
        [_delegate collectionView:self didSelectItemsAtIndexPaths:toSelect];
    }
    [self setNeedsDisplay:YES];
}

- (void)deselectItemsAtIndexPaths:(NSSet *)indexPaths {
    if (indexPaths == nil) return;
    NSSet *toDeselect = indexPaths;
    if (_delegate != nil && [_delegate respondsToSelector:@selector(collectionView:shouldDeselectItemsAtIndexPaths:)]) {
        toDeselect = [_delegate collectionView:self shouldDeselectItemsAtIndexPaths:indexPaths];
    }
    if ([toDeselect count] == 0) return;

    [_selectionIndexPaths minusSet:toDeselect];
    for (NSIndexPath *ip in toDeselect) {
        NSCollectionViewItem *item = [_visibleItemsByPath objectForKey:ip];
        [item setSelected:NO];
    }

    if (_delegate != nil && [_delegate respondsToSelector:@selector(collectionView:didDeselectItemsAtIndexPaths:)]) {
        [_delegate collectionView:self didDeselectItemsAtIndexPaths:toDeselect];
    }
    [self setNeedsDisplay:YES];
}

- (void)selectAll:(id)sender {
    (void)sender;
    if (!_isSelectable || !_allowsMultipleSelection) return;
    NSMutableSet *all = [NSMutableSet set];
    NSInteger numSec = [self numberOfSections];
    for (NSInteger s = 0; s < numSec; s++) {
        NSInteger n = [self numberOfItemsInSection:s];
        for (NSInteger i = 0; i < n; i++) {
            [all addObject:[NSIndexPath indexPathForItem:i inSection:s]];
        }
    }
    [self selectItemsAtIndexPaths:all scrollPosition:NSCollectionViewScrollPositionNone];
}

- (void)deselectAll:(id)sender {
    (void)sender;
    NSSet *prev = [[_selectionIndexPaths copy] autorelease];
    [self deselectItemsAtIndexPaths:prev];
}

- (void)scrollToItemsAtIndexPaths:(NSSet *)indexPaths scrollPosition:(NSCollectionViewScrollPosition)scrollPosition {
    (void)scrollPosition;
    NSIndexPath *first = [indexPaths anyObject];
    if (first == nil) return;
    NSCollectionViewLayoutAttributes *attrs = [self layoutAttributesForItemAtIndexPath:first];
    if (attrs != nil) {
        [self scrollRectToVisible:[attrs frame]];
        [self _performLayoutPass];
    }
}

- (void)mouseDown:(NSEvent *)event {
    if (!_isSelectable) {
        [super mouseDown:event];
        return;
    }

    NSPoint startPt = [self convertPoint:[event locationInWindow] fromView:nil];
    NSIndexPath *hit = [self indexPathForItemAtPoint:startPt];
    BOOL extend = (([event modifierFlags] & (NSCommandKeyMask | NSShiftKeyMask)) != 0) && _allowsMultipleSelection;

    if (hit != nil) {
        if (extend && [_selectionIndexPaths containsObject:hit]) {
            [self deselectItemsAtIndexPaths:[NSSet setWithObject:hit]];
        } else {
            if (!extend) {
                [self deselectAll:nil];
            }
            [self selectItemsAtIndexPaths:[NSSet setWithObject:hit] scrollPosition:NSCollectionViewScrollPositionNone];
        }
        return;
    }

    /* Empty-space click: clear selection and support drag marquee if multi-select enabled */
    if (!extend && _allowsEmptySelection) {
        [self deselectAll:nil];
    }

    if (_allowsMultipleSelection && [self window] != nil) {
        _isMarqueeSelecting = YES;
        _marqueeRect = NSMakeRect(startPt.x, startPt.y, 0.0, 0.0);
        while (YES) {
            NSEvent *next = [[self window] nextEventMatchingMask:(NSLeftMouseDraggedMask | NSLeftMouseUpMask)];
            if (next == nil || [next type] == NSLeftMouseUp)
                break;
            NSPoint cur = [self convertPoint:[next locationInWindow] fromView:nil];
            _marqueeRect = NSMakeRect(MIN(startPt.x, cur.x), MIN(startPt.y, cur.y),
                                      fabs(cur.x - startPt.x), fabs(cur.y - startPt.y));
            NSArray *inMarquee = [_collectionViewLayout layoutAttributesForElementsInRect:_marqueeRect];
            NSMutableSet *sel = [NSMutableSet set];
            for (NSCollectionViewLayoutAttributes *a in inMarquee) {
                if ([a representedElementCategory] == NSCollectionElementCategoryItem && [a indexPath] != nil) {
                    [sel addObject:[a indexPath]];
                }
            }
            [self setSelectionIndexPaths:sel];
            [self setNeedsDisplay:YES];
        }
        _isMarqueeSelecting = NO;
        _marqueeRect = NSZeroRect;
        [self setNeedsDisplay:YES];
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    NSColor *bg = ([_backgroundColors count] > 0) ? [_backgroundColors objectAtIndex:0] : [NSColor controlBackgroundColor];
    if (bg != nil && [bg alphaComponent] > 0.001) {
        [bg setFill];
        NSRectFillUsingOperation(dirtyRect, NSCompositeSourceOver);
    }

    [self _performLayoutPass];

    if (_isMarqueeSelecting && !NSIsEmptyRect(_marqueeRect)) {
        NSColor *accent = [NSColor controlAccentColor];
        [[accent colorWithAlphaComponent:0.16] setFill];
        NSRectFillUsingOperation(_marqueeRect, NSCompositeSourceOver);
        [[accent colorWithAlphaComponent:0.75] setStroke];
        NSFrameRectWithWidth(_marqueeRect, 1.0);
    }
}

#pragma mark - Legacy 10.5 Accessors

- (NSArray *)content { return _content; }
- (NSCollectionViewItem *)itemPrototype { return _itemPrototype; }
- (NSSize)minItemSize { return _minItemSize; }
- (NSSize)maxItemSize { return _maxItemSize; }
- (NSUInteger)maxNumberOfRows { return _maxNumberOfRows; }
- (NSUInteger)maxNumberOfColumns { return _maxNumberOfColumns; }
- (NSIndexSet *)selectionIndexes { return _selectionIndexes; }

- (void)setContent:(NSArray *)value {
    value = [value retain];
    [_content release];
    _content = value;
}

- (void)setItemPrototype:(NSCollectionViewItem *)value {
    value = [value retain];
    [_itemPrototype release];
    _itemPrototype = value;
}

- (void)setMinItemSize:(NSSize)value { _minItemSize = value; }
- (void)setMaxItemSize:(NSSize)value { _maxItemSize = value; }
- (void)setMaxNumberOfRows:(NSUInteger)value { _maxNumberOfRows = value; }
- (void)setMaxNumberOfColumns:(NSUInteger)value { _maxNumberOfColumns = value; }

- (void)setSelectionIndexes:(NSIndexSet *)value {
    value = [value copy];
    [_selectionIndexes release];
    _selectionIndexes = value;
}

- (BOOL)isFirstResponder {
    return ([[self window] firstResponder] == self) ? YES : NO;
}

- (NSCollectionViewItem *)newItemForRepresentedObject:(id)object {
    NSCollectionViewItem *item = [_itemPrototype copy];
    [item setRepresentedObject:object];
    return item;
}

@end
