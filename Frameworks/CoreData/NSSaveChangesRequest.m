// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSSaveChangesRequest.h>
#import <Foundation/NSZone.h>

@implementation NSSaveChangesRequest

- (instancetype)initWithInsertedObjects:(NSSet *)insertedObjects updatedObjects:(NSSet *)updatedObjects deletedObjects:(NSSet *)deletedObjects lockedObjects:(NSSet *)lockedObjects {
    self = [super init];
    if (self) {
        _insertedObjects = [insertedObjects copy];
        _updatedObjects = [updatedObjects copy];
        _deletedObjects = [deletedObjects copy];
        _lockedObjects = [lockedObjects copy];
    }
    return self;
}

- (void)dealloc {
    [_insertedObjects release];
    [_updatedObjects release];
    [_deletedObjects release];
    [_lockedObjects release];
    [super dealloc];
}

- (NSSet *)insertedObjects { return _insertedObjects; }
- (NSSet *)updatedObjects { return _updatedObjects; }
- (NSSet *)deletedObjects { return _deletedObjects; }
- (NSSet *)lockedObjects { return _lockedObjects; }

- (NSPersistentStoreRequestType)requestType {
    return NSSaveRequestType;
}

- (id)copyWithZone:(NSZone *)zone {
    NSSaveChangesRequest *copy = [[NSSaveChangesRequest allocWithZone:zone] initWithInsertedObjects:_insertedObjects updatedObjects:_updatedObjects deletedObjects:_deletedObjects lockedObjects:_lockedObjects];
    [copy setAffectedStores:[self affectedStores]];
    return copy;
}

@end
