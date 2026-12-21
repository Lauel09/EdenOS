/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSCollectionViewFlowLayout.h — Modern macOS 10.11+ NSCollectionViewFlowLayout
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSCollectionViewLayout.h>

APPKIT_EXPORT NSCollectionViewSupplementaryElementKind const NSCollectionElementKindSectionHeader;
APPKIT_EXPORT NSCollectionViewSupplementaryElementKind const NSCollectionElementKindSectionFooter;

@protocol NSCollectionViewDelegateFlowLayout <NSObject>
@optional
- (NSSize)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout *)collectionViewLayout sizeForItemAtIndexPath:(NSIndexPath *)indexPath;
- (NSEdgeInsets)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout *)collectionViewLayout insetForSectionAtIndex:(NSInteger)section;
- (CGFloat)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout *)collectionViewLayout minimumLineSpacingForSectionAtIndex:(NSInteger)section;
- (CGFloat)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout *)collectionViewLayout minimumInteritemSpacingForSectionAtIndex:(NSInteger)section;
- (NSSize)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout *)collectionViewLayout referenceSizeForHeaderInSection:(NSInteger)section;
- (NSSize)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout *)collectionViewLayout referenceSizeForFooterInSection:(NSInteger)section;
@end

@interface NSCollectionViewFlowLayout : NSCollectionViewLayout {
    CGFloat _minimumLineSpacing;
    CGFloat _minimumInteritemSpacing;
    NSSize _itemSize;
    NSSize _estimatedItemSize;
    NSCollectionViewScrollDirection _scrollDirection;
    NSSize _headerReferenceSize;
    NSSize _footerReferenceSize;
    NSEdgeInsets _sectionInset;
    BOOL _sectionHeadersPinToVisibleBounds;
    BOOL _sectionFootersPinToVisibleBounds;

    NSSize _cachedContentSize;
    NSMutableArray *_allAttributes;
    NSMutableDictionary *_itemAttributesByPath;
    NSMutableDictionary *_headerAttributesBySection;
    NSMutableDictionary *_footerAttributesBySection;
}

@property CGFloat minimumLineSpacing;
@property CGFloat minimumInteritemSpacing;
@property NSSize itemSize;
@property NSSize estimatedItemSize;
@property NSCollectionViewScrollDirection scrollDirection;
@property NSSize headerReferenceSize;
@property NSSize footerReferenceSize;
@property NSEdgeInsets sectionInset;
@property BOOL sectionHeadersPinToVisibleBounds;
@property BOOL sectionFootersPinToVisibleBounds;

@end
