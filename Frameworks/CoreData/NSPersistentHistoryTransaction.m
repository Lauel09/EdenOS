/* SPDX-License-Identifier: MPL-2.0 */
#import "NSPersistentHistory-Private.h"
#import <CoreData/NSAttributeDescription.h>
#import <CoreData/NSEntityDescription.h>
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSManagedObjectID.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>

static NSAttributeDescription *HistAttr(NSString *name, NSAttributeType type) {
    NSAttributeDescription *attr = [[NSAttributeDescription alloc] init];
    [attr setName:name];
    [attr setAttributeType:type];
    [attr setOptional:YES];
    return attr;
}

static NSEntityDescription *HistEntity(NSString *name, NSString *className, NSArray *properties) {
    NSEntityDescription *entity = [[NSEntityDescription alloc] init];
    [entity setName:name];
    [entity setManagedObjectClassName:className];
    [entity setProperties:properties];
    return [entity autorelease];
}

@implementation NSPersistentHistoryTransaction

+ (NSEntityDescription *)entityDescriptionWithContext:(NSManagedObjectContext *)context {
    if (context == nil)
        return nil;
    NSArray *properties = [NSArray arrayWithObjects:
        HistAttr(@"timestamp", NSDateAttributeType),
        HistAttr(@"transactionNumber", NSInteger64AttributeType),
        HistAttr(@"storeID", NSStringAttributeType),
        HistAttr(@"bundleID", NSStringAttributeType),
        HistAttr(@"processID", NSStringAttributeType),
        HistAttr(@"contextName", NSStringAttributeType),
        HistAttr(@"author", NSStringAttributeType), nil];
    return HistEntity(@"Transaction", @"NSPersistentHistoryTransaction", properties);
}

+ (NSEntityDescription *)entityDescription {
    return nil;
}

+ (NSFetchRequest *)fetchRequest {
    return nil;
}

- (id)_initWithTimestamp:(NSDate *)timestamp changes:(NSArray *)changes transactionNumber:(int64_t)number storeID:(NSString *)storeID bundleID:(NSString *)bundleID processID:(NSString *)processID contextName:(NSString *)contextName author:(NSString *)author token:(NSPersistentHistoryToken *)token {
    _timestamp = [timestamp copy];
    _changes = [changes copy];
    _transactionNumber = number;
    _storeID = [storeID copy];
    _bundleID = [bundleID copy];
    _processID = [processID copy];
    _contextName = [contextName copy];
    _author = [author copy];
    _token = [token retain];
    return self;
}

- (id)_copyWithoutChanges {
    NSPersistentHistoryTransaction *copy = [[NSPersistentHistoryTransaction alloc] _initWithTimestamp:_timestamp changes:nil transactionNumber:_transactionNumber storeID:_storeID bundleID:_bundleID processID:_processID contextName:_contextName author:_author token:_token];
    return [copy autorelease];
}

- (void)dealloc {
    [_timestamp release];
    [_changes release];
    [_storeID release];
    [_bundleID release];
    [_processID release];
    [_contextName release];
    [_author release];
    [_token release];
    [super dealloc];
}

- (NSDate *)timestamp { return _timestamp; }
- (NSArray *)changes { return _changes; }
- (int64_t)transactionNumber { return _transactionNumber; }
- (NSString *)storeID { return _storeID; }
- (NSString *)bundleID { return _bundleID; }
- (NSString *)processID { return _processID; }
- (NSString *)contextName { return _contextName; }
- (NSString *)author { return _author; }
- (NSPersistentHistoryToken *)token { return _token; }

- (id)copyWithZone:(NSZone *)zone {
    NSPersistentHistoryTransaction *copy = [[NSPersistentHistoryTransaction allocWithZone:zone] _initWithTimestamp:_timestamp changes:nil transactionNumber:_transactionNumber storeID:_storeID bundleID:_bundleID processID:_processID contextName:_contextName author:_author token:_token];
    NSMutableArray *copiedChanges = [NSMutableArray array];
    for (NSPersistentHistoryChange *change in _changes) {
        NSPersistentHistoryChange *changeCopy = [[NSPersistentHistoryChange allocWithZone:zone] _initWithChangeID:[change changeID] changedObjectID:[change changedObjectID] changeType:[change changeType] tombstone:[change tombstone] updatedProperties:[change updatedProperties] transaction:copy];
        [copiedChanges addObject:changeCopy];
        [changeCopy release];
    }
    [copy->_changes release];
    copy->_changes = [copiedChanges copy];
    return copy;
}

- (NSNotification *)objectIDNotification {
    NSMutableDictionary *userInfo = [NSMutableDictionary dictionary];
    for (NSPersistentHistoryChange *change in _changes) {
        NSString *key = nil;
        switch ([change changeType]) {
            case NSPersistentHistoryChangeTypeInsert: key = @"inserted_objectIDs"; break;
            case NSPersistentHistoryChangeTypeUpdate: key = @"updated_objectIDs"; break;
            case NSPersistentHistoryChangeTypeDelete: key = @"deleted_objectIDs"; break;
        }
        NSMutableSet *set = [userInfo objectForKey:key];
        if (set == nil) {
            set = [NSMutableSet set];
            [userInfo setObject:set forKey:key];
        }
        if ([change changedObjectID] != nil)
            [set addObject:[change changedObjectID]];
    }
    return [NSNotification notificationWithName:NSManagedObjectContextDidSaveObjectIDsNotification object:nil userInfo:userInfo];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<NSPersistentHistoryTransaction: %lld, %@, %@, %@, %@, %@, %@>", (long long)_transactionNumber, _timestamp, _bundleID, _processID, _contextName, _author, _changes];
}

@end
