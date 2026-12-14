/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSPersistentStoreRequest.h>
#import <CoreData/NSPersistentStoreResult.h>
#import <Foundation/NSDate.h>

@class NSPersistentHistoryToken, NSPersistentHistoryTransaction, NSFetchRequest;

@interface NSPersistentHistoryChangeRequest : NSPersistentStoreRequest {
    NSPersistentHistoryResultType _resultType;
    NSPersistentHistoryToken *_token;
    NSFetchRequest *_fetchRequest;
    NSDate *_date;
    NSPersistentHistoryTransaction *_transaction;
    BOOL _isDelete;
}
+ (instancetype)fetchHistoryAfterDate:(NSDate *)date;
+ (instancetype)fetchHistoryAfterToken:(NSPersistentHistoryToken *)token;
+ (instancetype)fetchHistoryAfterTransaction:(NSPersistentHistoryTransaction *)transaction;
+ (instancetype)fetchHistoryWithFetchRequest:(NSFetchRequest *)fetchRequest;
+ (instancetype)deleteHistoryBeforeDate:(NSDate *)date;
+ (instancetype)deleteHistoryBeforeToken:(NSPersistentHistoryToken *)token;
+ (instancetype)deleteHistoryBeforeTransaction:(NSPersistentHistoryTransaction *)transaction;
- (NSPersistentHistoryResultType)resultType;
- (void)setResultType:(NSPersistentHistoryResultType)value;
- (NSPersistentHistoryToken *)token;
- (NSFetchRequest *)fetchRequest;
@end
