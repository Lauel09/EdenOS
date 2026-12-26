/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionLayoutDecorationItem — background decoration in a
 * compositional collection layout. */
#ifndef EDEN_NS_COLLECTION_LAYOUT_DECORATION_ITEM_H
#define EDEN_NS_COLLECTION_LAYOUT_DECORATION_ITEM_H

#import <AppKit/NSCollectionViewCompositionalLayout.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSCollectionLayoutDecorationItem : NSCollectionLayoutItem {
    NSString *_elementKind;
    NSInteger _zIndex;
}

+ (instancetype)backgroundDecorationItemWithElementKind:(NSString *)elementKind;
@property NSInteger zIndex;
- (NSCollectionLayoutItem *)item;
- (NSCollectionLayoutDecorationItem *)decorationItem;
@property (readonly, copy) NSString *elementKind;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_COLLECTION_LAYOUT_DECORATION_ITEM_H */
