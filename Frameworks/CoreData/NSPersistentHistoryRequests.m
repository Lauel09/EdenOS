/* SPDX-License-Identifier: MPL-2.0 */
#import "NSPersistentHistory-Private.h"
#import <CoreData/NSPersistentStoreRequest.h>

@implementation NSPersistentHistoryChangeRequest

static NSPersistentHistoryChangeRequest *HistRequest(NSPersistentHistoryToken *token, NSDate *date, NSPersistentHistoryTransaction *transaction, NSFetchRequest *fetchRequest, BOOL isDelete) {
    NSPersistentHistoryChangeRequest *request = [[NSPersistentHistoryChangeRequest alloc] init];
    request->_token = [token retain];
    request->_date = [date copy];
    request->_transaction = [transaction retain];
    request->_fetchRequest = [fetchRequest retain];
    request->_isDelete = isDelete;
    request->_resultType = isDelete ? NSPersistentHistoryResultTypeStatusOnly : NSPersistentHistoryResultTypeTransactionsAndChanges;
    return [request autorelease];
}

+ (instancetype)fetchHistoryAfterDate:(NSDate *)date {
    return HistRequest(nil, date, nil, nil, NO);
}

+ (instancetype)fetchHistoryAfterToken:(NSPersistentHistoryToken *)token {
    return HistRequest(token, nil, nil, nil, NO);
}

+ (instancetype)fetchHistoryAfterTransaction:(NSPersistentHistoryTransaction *)transaction {
    return HistRequest([transaction token], nil, transaction, nil, NO);
}

+ (instancetype)fetchHistoryWithFetchRequest:(NSFetchRequest *)fetchRequest {
    return HistRequest(nil, nil, nil, fetchRequest, NO);
}

+ (instancetype)deleteHistoryBeforeDate:(NSDate *)date {
    return HistRequest(nil, date, nil, nil, YES);
}

+ (instancetype)deleteHistoryBeforeToken:(NSPersistentHistoryToken *)token {
    return HistRequest(token, nil, nil, nil, YES);
}

+ (instancetype)deleteHistoryBeforeTransaction:(NSPersistentHistoryTransaction *)transaction {
    return HistRequest([transaction token], nil, transaction, nil, YES);
}

- (void)dealloc {
    [_token release];
    [_date release];
    [_transaction release];
    [_fetchRequest release];
    [super dealloc];
}

- (NSPersistentStoreRequestType)requestType { return 8; }
- (NSPersistentHistoryResultType)resultType { return _resultType; }
- (void)setResultType:(NSPersistentHistoryResultType)value { _resultType = value; }
- (NSPersistentHistoryToken *)token { return _token; }
- (NSFetchRequest *)fetchRequest { return _fetchRequest; }
- (BOOL)_isDelete { return _isDelete; }
- (NSDate *)_date { return _date; }
- (NSPersistentHistoryTransaction *)_transaction { return _transaction; }

@end

@implementation NSPersistentHistoryResult

- (id)_initWithResult:(id)result resultType:(NSPersistentHistoryResultType)type {
    _result = [result retain];
    _resultType = type;
    return self;
}

- (void)dealloc { [_result release]; [super dealloc]; }
- (id)result { return _result; }
- (NSPersistentHistoryResultType)resultType { return _resultType; }

@end
