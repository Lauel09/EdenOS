/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSCollectionViewFlowLayout.m — Modern macOS 10.11+ NSCollectionViewFlowLayout
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSCollectionViewFlowLayout.h>
#import <AppKit/NSCollectionView.h>
#import <math.h>

NSCollectionViewSupplementaryElementKind const NSCollectionElementKindSectionHeader = @"UICollectionElementKindSectionHeader";
NSCollectionViewSupplementaryElementKind const NSCollectionElementKindSectionFooter = @"UICollectionElementKindSectionFooter";

@implementation NSCollectionViewFlowLayout

@synthesize minimumLineSpacing = _minimumLineSpacing;
@synthesize minimumInteritemSpacing = _minimumInteritemSpacing;
@synthesize itemSize = _itemSize;
@synthesize estimatedItemSize = _estimatedItemSize;
@synthesize scrollDirection = _scrollDirection;
@synthesize headerReferenceSize = _headerReferenceSize;
@synthesize footerReferenceSize = _footerReferenceSize;
@synthesize sectionInset = _sectionInset;
@synthesize sectionHeadersPinToVisibleBounds = _sectionHeadersPinToVisibleBounds;
@synthesize sectionFootersPinToVisibleBounds = _sectionFootersPinToVisibleBounds;

- (id)init {
    self = [super init];
    if (self != nil) {
        _minimumLineSpacing = 10.0;
        _minimumInteritemSpacing = 10.0;
        _itemSize = NSMakeSize(50.0, 50.0);
        _estimatedItemSize = NSZeroSize;
        _scrollDirection = NSCollectionViewScrollDirectionVertical;
        _headerReferenceSize = NSZeroSize;
        _footerReferenceSize = NSZeroSize;
        _sectionInset = (NSEdgeInsets){0.0, 0.0, 0.0, 0.0};
        _sectionHeadersPinToVisibleBounds = NO;
        _sectionFootersPinToVisibleBounds = NO;
        _allAttributes = [[NSMutableArray alloc] init];
        _itemAttributesByPath = [[NSMutableDictionary alloc] init];
        _headerAttributesBySection = [[NSMutableDictionary alloc] init];
        _footerAttributesBySection = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil && [coder allowsKeyedCoding]) {
        _minimumLineSpacing = [coder decodeDoubleForKey:@"NSMinimumLineSpacing"];
        _minimumInteritemSpacing = [coder decodeDoubleForKey:@"NSMinimumInteritemSpacing"];
        _itemSize = [coder decodeSizeForKey:@"NSItemSize"];
        _estimatedItemSize = [coder decodeSizeForKey:@"NSEstimatedItemSize"];
        _scrollDirection = (NSCollectionViewScrollDirection)[coder decodeIntegerForKey:@"NSScrollDirection"];
        _headerReferenceSize = [coder decodeSizeForKey:@"NSHeaderReferenceSize"];
        _footerReferenceSize = [coder decodeSizeForKey:@"NSFooterReferenceSize"];
        _sectionInset.top = [coder decodeDoubleForKey:@"NSSectionInsetTop"];
        _sectionInset.left = [coder decodeDoubleForKey:@"NSSectionInsetLeft"];
        _sectionInset.bottom = [coder decodeDoubleForKey:@"NSSectionInsetBottom"];
        _sectionInset.right = [coder decodeDoubleForKey:@"NSSectionInsetRight"];
        _sectionHeadersPinToVisibleBounds = [coder decodeBoolForKey:@"NSSectionHeadersPinToVisibleBounds"];
        _sectionFootersPinToVisibleBounds = [coder decodeBoolForKey:@"NSSectionFootersPinToVisibleBounds"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if (![coder allowsKeyedCoding])
        return;
    [coder encodeDouble:_minimumLineSpacing forKey:@"NSMinimumLineSpacing"];
    [coder encodeDouble:_minimumInteritemSpacing forKey:@"NSMinimumInteritemSpacing"];
    [coder encodeSize:_itemSize forKey:@"NSItemSize"];
    [coder encodeSize:_estimatedItemSize forKey:@"NSEstimatedItemSize"];
    [coder encodeInteger:(NSInteger)_scrollDirection forKey:@"NSScrollDirection"];
    [coder encodeSize:_headerReferenceSize forKey:@"NSHeaderReferenceSize"];
    [coder encodeSize:_footerReferenceSize forKey:@"NSFooterReferenceSize"];
    [coder encodeDouble:_sectionInset.top forKey:@"NSSectionInsetTop"];
    [coder encodeDouble:_sectionInset.left forKey:@"NSSectionInsetLeft"];
    [coder encodeDouble:_sectionInset.bottom forKey:@"NSSectionInsetBottom"];
    [coder encodeDouble:_sectionInset.right forKey:@"NSSectionInsetRight"];
    [coder encodeBool:_sectionHeadersPinToVisibleBounds forKey:@"NSSectionHeadersPinToVisibleBounds"];
    [coder encodeBool:_sectionFootersPinToVisibleBounds forKey:@"NSSectionFootersPinToVisibleBounds"];
}

- (void)dealloc {
    [_allAttributes release];
    [_itemAttributesByPath release];
    [_headerAttributesBySection release];
    [_footerAttributesBySection release];
    [super dealloc];
}

- (BOOL)shouldInvalidateLayoutForBoundsChange:(NSRect)newBounds {
    NSCollectionView *cv = [self collectionView];
    if (cv == nil) return NO;
    NSSize oldSize = [cv bounds].size;
    if (_scrollDirection == NSCollectionViewScrollDirectionVertical)
        return (fabs(newBounds.size.width - oldSize.width) > 0.5) || _sectionHeadersPinToVisibleBounds;
    return (fabs(newBounds.size.height - oldSize.height) > 0.5) || _sectionHeadersPinToVisibleBounds;
}

- (void)prepareLayout {
    [_allAttributes removeAllObjects];
    [_itemAttributesByPath removeAllObjects];
    [_headerAttributesBySection removeAllObjects];
    [_footerAttributesBySection removeAllObjects];

    NSCollectionView *cv = [self collectionView];
    if (cv == nil) {
        _cachedContentSize = NSZeroSize;
        return;
    }

    id delegate = [cv delegate];
    NSInteger numSections = [cv numberOfSections];
    NSSize boundsSize = ([cv superview] != nil) ? [[cv superview] bounds].size : [cv bounds].size;
    if (boundsSize.width <= 0.0) boundsSize.width = [cv bounds].size.width;
    if (boundsSize.height <= 0.0) boundsSize.height = [cv bounds].size.height;

    BOOL isVertical = (_scrollDirection == NSCollectionViewScrollDirectionVertical);
    CGFloat cursor = 0.0;

    for (NSInteger sec = 0; sec < numSections; sec++) {
        NSEdgeInsets inset = _sectionInset;
        if (delegate != nil && [delegate respondsToSelector:@selector(collectionView:layout:insetForSectionAtIndex:)]) {
            inset = [delegate collectionView:cv layout:self insetForSectionAtIndex:sec];
        }

        CGFloat lineSpacing = _minimumLineSpacing;
        if (delegate != nil && [delegate respondsToSelector:@selector(collectionView:layout:minimumLineSpacingForSectionAtIndex:)]) {
            lineSpacing = [delegate collectionView:cv layout:self minimumLineSpacingForSectionAtIndex:sec];
        }

        CGFloat interitemSpacing = _minimumInteritemSpacing;
        if (delegate != nil && [delegate respondsToSelector:@selector(collectionView:layout:minimumInteritemSpacingForSectionAtIndex:)]) {
            interitemSpacing = [delegate collectionView:cv layout:self minimumInteritemSpacingForSectionAtIndex:sec];
        }

        NSSize headerSize = _headerReferenceSize;
        if (delegate != nil && [delegate respondsToSelector:@selector(collectionView:layout:referenceSizeForHeaderInSection:)]) {
            headerSize = [delegate collectionView:cv layout:self referenceSizeForHeaderInSection:sec];
        }

        NSSize footerSize = _footerReferenceSize;
        if (delegate != nil && [delegate respondsToSelector:@selector(collectionView:layout:referenceSizeForFooterInSection:)]) {
            footerSize = [delegate collectionView:cv layout:self referenceSizeForFooterInSection:sec];
        }

        /* Section Header */
        if ((isVertical && headerSize.height > 0.0) || (!isVertical && headerSize.width > 0.0)) {
            NSIndexPath *hp = [NSIndexPath indexPathForItem:0 inSection:sec];
            NSCollectionViewLayoutAttributes *hattrs =
                [NSCollectionViewLayoutAttributes layoutAttributesForSupplementaryViewOfKind:NSCollectionElementKindSectionHeader
                                                                                withIndexPath:hp];
            if (isVertical) {
                [hattrs setFrame:NSMakeRect(0.0, cursor, boundsSize.width, headerSize.height)];
                cursor += headerSize.height;
            } else {
                [hattrs setFrame:NSMakeRect(cursor, 0.0, headerSize.width, boundsSize.height)];
                cursor += headerSize.width;
            }
            [hattrs setZIndex:10];
            [_allAttributes addObject:hattrs];
            [_headerAttributesBySection setObject:hattrs forKey:[NSNumber numberWithInteger:sec]];
        }

        NSInteger numItems = [cv numberOfItemsInSection:sec];
        if (isVertical) {
            cursor += inset.top;
            CGFloat availW = MAX(1.0, boundsSize.width - inset.left - inset.right);
            NSMutableArray *lineAttrs = [NSMutableArray array];
            CGFloat lineSumW = 0.0;
            CGFloat lineMaxH = 0.0;

            for (NSInteger item = 0; item < numItems; item++) {
                NSIndexPath *ip = [NSIndexPath indexPathForItem:item inSection:sec];
                NSSize sz = _itemSize;
                if (delegate != nil && [delegate respondsToSelector:@selector(collectionView:layout:sizeForItemAtIndexPath:)]) {
                    sz = [delegate collectionView:cv layout:self sizeForItemAtIndexPath:ip];
                }
                NSUInteger lc = [lineAttrs count];
                CGFloat needed = (lc > 0) ? (lineSumW + interitemSpacing * (CGFloat)lc + sz.width) : sz.width;
                if (lc > 0 && needed > availW + 0.01) {
                    /* Flush full line with justified inter-item spacing (matching macOS NSCollectionViewFlowLayout) */
                    CGFloat gap = (lc > 1) ? MAX(interitemSpacing, (availW - lineSumW) / (CGFloat)(lc - 1)) : interitemSpacing;
                    CGFloat lx = inset.left;
                    for (NSUInteger k = 0; k < lc; k++) {
                        NSCollectionViewLayoutAttributes *la = [lineAttrs objectAtIndex:k];
                        NSRect f = [la frame];
                        f.origin.x = lx;
                        f.origin.y = cursor;
                        [la setFrame:f];
                        lx += f.size.width + gap;
                    }
                    cursor += lineMaxH + lineSpacing;
                    [lineAttrs removeAllObjects];
                    lineSumW = 0.0;
                    lineMaxH = 0.0;
                }
                NSCollectionViewLayoutAttributes *attrs = [NSCollectionViewLayoutAttributes layoutAttributesForItemWithIndexPath:ip];
                [attrs setFrame:NSMakeRect(inset.left, cursor, sz.width, sz.height)];
                [_allAttributes addObject:attrs];
                [_itemAttributesByPath setObject:attrs forKey:ip];
                [lineAttrs addObject:attrs];
                lineSumW += sz.width;
                if (sz.height > lineMaxH) lineMaxH = sz.height;
            }
            if ([lineAttrs count] > 0) {
                NSUInteger lc = [lineAttrs count];
                CGFloat lx = inset.left;
                for (NSUInteger k = 0; k < lc; k++) {
                    NSCollectionViewLayoutAttributes *la = [lineAttrs objectAtIndex:k];
                    NSRect f = [la frame];
                    f.origin.x = lx;
                    f.origin.y = cursor;
                    [la setFrame:f];
                    lx += f.size.width + interitemSpacing;
                }
                cursor += lineMaxH;
            }
            cursor += inset.bottom;
        } else {
            cursor += inset.left;
            CGFloat availH = MAX(1.0, boundsSize.height - inset.top - inset.bottom);
            CGFloat y = inset.top;
            CGFloat colMaxW = 0.0;

            for (NSInteger item = 0; item < numItems; item++) {
                NSIndexPath *ip = [NSIndexPath indexPathForItem:item inSection:sec];
                NSSize sz = _itemSize;
                if (delegate != nil && [delegate respondsToSelector:@selector(collectionView:layout:sizeForItemAtIndexPath:)]) {
                    sz = [delegate collectionView:cv layout:self sizeForItemAtIndexPath:ip];
                }
                if (y > inset.top && (y - inset.top + sz.height) > availH + 0.01) {
                    cursor += colMaxW + lineSpacing;
                    y = inset.top;
                    colMaxW = 0.0;
                }
                NSCollectionViewLayoutAttributes *attrs = [NSCollectionViewLayoutAttributes layoutAttributesForItemWithIndexPath:ip];
                [attrs setFrame:NSMakeRect(cursor, y, sz.width, sz.height)];
                [_allAttributes addObject:attrs];
                [_itemAttributesByPath setObject:attrs forKey:ip];

                y += sz.height + interitemSpacing;
                if (sz.width > colMaxW) colMaxW = sz.width;
            }
            if (numItems > 0) {
                cursor += colMaxW;
            }
            cursor += inset.right;
        }

        /* Section Footer */
        if ((isVertical && footerSize.height > 0.0) || (!isVertical && footerSize.width > 0.0)) {
            NSIndexPath *fp = [NSIndexPath indexPathForItem:0 inSection:sec];
            NSCollectionViewLayoutAttributes *fattrs =
                [NSCollectionViewLayoutAttributes layoutAttributesForSupplementaryViewOfKind:NSCollectionElementKindSectionFooter
                                                                                withIndexPath:fp];
            if (isVertical) {
                [fattrs setFrame:NSMakeRect(0.0, cursor, boundsSize.width, footerSize.height)];
                cursor += footerSize.height;
            } else {
                [fattrs setFrame:NSMakeRect(cursor, 0.0, footerSize.width, boundsSize.height)];
                cursor += footerSize.width;
            }
            [fattrs setZIndex:10];
            [_allAttributes addObject:fattrs];
            [_footerAttributesBySection setObject:fattrs forKey:[NSNumber numberWithInteger:sec]];
        }
    }

    if (isVertical) {
        _cachedContentSize = NSMakeSize(boundsSize.width, MAX(cursor, boundsSize.height));
    } else {
        _cachedContentSize = NSMakeSize(MAX(cursor, boundsSize.width), boundsSize.height);
    }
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
    if (indexPath == nil) return nil;
    NSNumber *secKey = [NSNumber numberWithInteger:[indexPath section]];
    if ([elementKind isEqualToString:NSCollectionElementKindSectionHeader]) {
        return [_headerAttributesBySection objectForKey:secKey];
    }
    if ([elementKind isEqualToString:NSCollectionElementKindSectionFooter]) {
        return [_footerAttributesBySection objectForKey:secKey];
    }
    return nil;
}

@end
