/* SPDX-License-Identifier: MPL-2.0 */
#import "NSPersistentHistory-Private.h"
#import <CoreData/NSAttributeDescription.h>
#import <CoreData/NSEntityDescription.h>
#import <CoreData/NSManagedObjectContext.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSString.h>

static NSAttributeDescription *HistChangeAttr(NSString *name, NSAttributeType type) {
    NSAttributeDescription *attr = [[NSAttributeDescription alloc] init];
    [attr setName:name];
    [attr setAttributeType:type];
    [attr setOptional:YES];
    return attr;
}

@implementation NSPersistentHistoryChange

+ (NSEntityDescription *)entityDescriptionWithContext:(NSManagedObjectContext *)context {
    if (context == nil)
        return nil;
    NSEntityDescription *entity = [[NSEntityDescription alloc] init];
    [entity setName:@"Change"];
    [entity setManagedObjectClassName:@"NSPersistentHistoryChange"];
    [entity setProperties:[NSArray arrayWithObjects:
        HistChangeAttr(@"changeID", NSInteger64AttributeType),
        HistChangeAttr(@"changeType", NSInteger16AttributeType),
        HistChangeAttr(@"tombstone", NSBinaryDataAttributeType), nil]];
    return [entity autorelease];
}

+ (NSEntityDescription *)entityDescription {
    return nil;
}

+ (NSFetchRequest *)fetchRequest {
    return nil;
}

- (id)_initWithChangeID:(int64_t)changeID changedObjectID:(NSManagedObjectID *)objectID changeType:(NSPersistentHistoryChangeType)type tombstone:(NSDictionary *)tombstone updatedProperties:(NSSet *)updated transaction:(NSPersistentHistoryTransaction *)transaction {
    _changeID = changeID;
    _changedObjectID = [objectID copy];
    _changeType = type;
    _tombstone = [tombstone copy];
    _updatedProperties = [updated copy];
    _transaction = [transaction retain];
    return self;
}

- (void)dealloc {
    [_changedObjectID release];
    [_tombstone release];
    [_updatedProperties release];
    [_transaction release];
    [super dealloc];
}

- (void)_setChangeID:(int64_t)changeID { _changeID = changeID; }
- (void)_setTransaction:(NSPersistentHistoryTransaction *)transaction {
    transaction = [transaction retain];
    [_transaction release];
    _transaction = transaction;
}

- (int64_t)changeID { return _changeID; }
- (NSManagedObjectID *)changedObjectID { return _changedObjectID; }
- (NSPersistentHistoryChangeType)changeType { return _changeType; }
- (NSDictionary *)tombstone { return _tombstone; }
- (NSPersistentHistoryTransaction *)transaction { return _transaction; }
- (NSSet *)updatedProperties { return _updatedProperties; }

- (id)copyWithZone:(NSZone *)zone {
    return [[NSPersistentHistoryChange allocWithZone:zone] _initWithChangeID:_changeID changedObjectID:_changedObjectID changeType:_changeType tombstone:_tombstone updatedProperties:_updatedProperties transaction:_transaction];
}

@end
