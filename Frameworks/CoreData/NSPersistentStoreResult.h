/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>

@class NSManagedObjectContext, NSError, NSProgress, NSFetchRequest, NSAsynchronousFetchRequest;

typedef enum {
    NSBatchInsertRequestResultTypeStatusOnly = 0x0,
    NSBatchInsertRequestResultTypeObjectIDs = 0x1,
    NSBatchInsertRequestResultTypeCount = 0x2
} NSBatchInsertRequestResultType;

typedef enum {
    NSStatusOnlyResultType = 0x0,
    NSUpdatedObjectIDsResultType = 0x1,
    NSUpdatedObjectsCountResultType = 0x2
} NSBatchUpdateRequestResultType;

typedef enum {
    NSBatchDeleteResultTypeStatusOnly = 0x0,
    NSBatchDeleteResultTypeObjectIDs = 0x1,
    NSBatchDeleteResultTypeCount = 0x2
} NSBatchDeleteRequestResultType;

typedef enum {
    NSPersistentHistoryResultTypeStatusOnly = 0x0,
    NSPersistentHistoryResultTypeObjectIDs = 0x1,
    NSPersistentHistoryResultTypeCount = 0x2,
    NSPersistentHistoryResultTypeTransactionsOnly = 0x3,
    NSPersistentHistoryResultTypeChangesOnly = 0x4,
    NSPersistentHistoryResultTypeTransactionsAndChanges = 0x5
} NSPersistentHistoryResultType;

@interface NSPersistentStoreResult : NSObject

@end

@interface NSPersistentStoreAsynchronousResult : NSPersistentStoreResult {
    NSManagedObjectContext *_managedObjectContext;
    NSError *_operationError;
    NSProgress *_progress;
    BOOL _cancelled;
}

- (NSManagedObjectContext *)managedObjectContext;
- (NSError *)operationError;
- (NSProgress *)progress;
- (void)cancel;
- (BOOL)_isCancelled;
- (void)_setOperationError:(NSError *)value;
- (void)_setManagedObjectContext:(NSManagedObjectContext *)value;

@end

@interface NSAsynchronousFetchResult : NSPersistentStoreAsynchronousResult {
    id _fetchRequest;
    NSArray *_finalResult;
}

- (id)fetchRequest;
- (NSArray *)finalResult;
- (void)_setFetchRequest:(id)value;
- (void)_setFinalResult:(NSArray *)value;

@end

@interface NSBatchInsertResult : NSPersistentStoreResult {
    id _result;
    NSBatchInsertRequestResultType _resultType;
}
- (id)result;
- (NSBatchInsertRequestResultType)resultType;
@end

@interface NSBatchUpdateResult : NSPersistentStoreResult {
    id _result;
    NSBatchUpdateRequestResultType _resultType;
}
- (id)result;
- (NSBatchUpdateRequestResultType)resultType;
@end

@interface NSBatchDeleteResult : NSPersistentStoreResult {
    id _result;
    NSBatchDeleteRequestResultType _resultType;
}
- (id)result;
- (NSBatchDeleteRequestResultType)resultType;
@end

@interface NSPersistentHistoryResult : NSPersistentStoreResult {
    id _result;
    NSPersistentHistoryResultType _resultType;
}
- (id)result;
- (NSPersistentHistoryResultType)resultType;
@end
