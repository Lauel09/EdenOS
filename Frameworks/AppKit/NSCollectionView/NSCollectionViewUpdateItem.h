/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionViewUpdateItem — describes one collection-view update. */
#ifndef EDEN_NS_COLLECTION_VIEW_UPDATE_ITEM_H
#define EDEN_NS_COLLECTION_VIEW_UPDATE_ITEM_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, NSCollectionUpdateAction) {
    NSCollectionUpdateActionInsert = 0,
    NSCollectionUpdateActionDelete = 1,
    NSCollectionUpdateActionReload = 2,
    NSCollectionUpdateActionMove = 3,
    NSCollectionUpdateActionNone = 4,
};

@interface NSCollectionViewUpdateItem : NSObject <NSCopying>

- (instancetype)initWithOldIndexPath:(nullable NSIndexPath *)oldIndexPath
                        newIndexPath:(nullable NSIndexPath *)newIndexPath;

@property (nullable, readonly) NSIndexPath *indexPathBeforeUpdate;
@property (nullable, readonly) NSIndexPath *indexPathAfterUpdate;
@property (readonly) NSCollectionUpdateAction updateAction;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_COLLECTION_VIEW_UPDATE_ITEM_H */
