/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSPersistentHistoryToken.h>
#import <CoreData/NSPersistentHistoryTransaction.h>
#import <CoreData/NSPersistentHistoryChange.h>
#import <CoreData/NSPersistentHistoryChangeRequest.h>
#import <CoreData/NSAtomicStore.h>

@class NSManagedObjectContext;

@interface NSPersistentHistoryToken (_F27)
- (id)_initWithNumbers:(NSDictionary *)numbers;
- (id)_initWithStoreID:(NSString *)storeID number:(int64_t)number;
- (NSDictionary *)_numbers;
- (int64_t)_numberForStoreID:(NSString *)storeID;
@end

@interface NSPersistentHistoryTransaction (_F27)
- (id)_initWithTimestamp:(NSDate *)timestamp changes:(NSArray *)changes transactionNumber:(int64_t)number storeID:(NSString *)storeID bundleID:(NSString *)bundleID processID:(NSString *)processID contextName:(NSString *)contextName author:(NSString *)author token:(NSPersistentHistoryToken *)token;
- (id)_copyWithoutChanges;
@end

@interface NSPersistentHistoryChange (_F27)
- (id)_initWithChangeID:(int64_t)changeID changedObjectID:(NSManagedObjectID *)objectID changeType:(NSPersistentHistoryChangeType)type tombstone:(NSDictionary *)tombstone updatedProperties:(NSSet *)updated transaction:(NSPersistentHistoryTransaction *)transaction;
- (void)_setChangeID:(int64_t)changeID;
- (void)_setTransaction:(NSPersistentHistoryTransaction *)transaction;
@end

@interface NSPersistentHistoryResult (_F27)
- (id)_initWithResult:(id)result resultType:(NSPersistentHistoryResultType)type;
@end

@interface NSAtomicStore (_F27History)
- (BOOL)_historyTrackingEnabled;
- (NSArray *)_historyTransactions;
- (int64_t)_historyDeletedThrough;
- (int64_t)_currentHistoryNumber;
- (NSPersistentHistoryToken *)_currentHistoryToken;
- (void)_recordHistoryChanges:(NSArray *)changes contextName:(NSString *)contextName author:(NSString *)author timestamp:(NSDate *)timestamp;
- (NSInteger)_deleteHistoryBeforeNumber:(int64_t)number beforeDate:(NSDate *)date;
- (void)_persistHistoryTransaction:(NSPersistentHistoryTransaction *)transaction;
- (void)_persistHistoryDeletionBeforeNumber:(int64_t)number beforeDate:(NSDate *)date deletedThrough:(int64_t)deletedThrough;
- (void)_setLoadedHistoryTransactions:(NSArray *)transactions nextTransaction:(int64_t)nextTransaction nextChangeID:(int64_t)nextChangeID deletedThrough:(int64_t)deletedThrough;
@end

@interface NSPersistentHistoryChangeRequest (_F27)
- (BOOL)_isDelete;
- (NSDate *)_date;
- (NSPersistentHistoryTransaction *)_transaction;
@end
