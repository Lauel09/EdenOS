/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionViewGridLayout — grid layout configuration for NSCollectionView. */
#ifndef EDEN_NS_COLLECTION_VIEW_GRID_LAYOUT_H
#define EDEN_NS_COLLECTION_VIEW_GRID_LAYOUT_H

#import <AppKit/NSCollectionViewLayout.h>

NS_ASSUME_NONNULL_BEGIN

@class NSColor;

@interface NSCollectionViewGridLayout : NSCollectionViewLayout

@property NSUInteger maximumNumberOfRows;
@property NSUInteger maximumNumberOfColumns;
@property NSSize minimumItemSize;
@property NSSize maximumItemSize;
@property NSEdgeInsets margins;
@property CGFloat minimumInteritemSpacing;
@property CGFloat minimumLineSpacing;
@property (nullable, copy) NSArray<NSColor *> *backgroundColors;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_COLLECTION_VIEW_GRID_LAYOUT_H */
