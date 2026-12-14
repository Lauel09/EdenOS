// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSSet.h>
#import <CoreData/NSPersistentStoreRequest.h>

@class NSManagedObject;

@interface NSSaveChangesRequest : NSPersistentStoreRequest {
    NSSet *_insertedObjects;
    NSSet *_updatedObjects;
    NSSet *_deletedObjects;
    NSSet *_lockedObjects;
}

- (instancetype)initWithInsertedObjects:(NSSet *)insertedObjects updatedObjects:(NSSet *)updatedObjects deletedObjects:(NSSet *)deletedObjects lockedObjects:(NSSet *)lockedObjects;

@property (nullable, readonly, strong) NSSet *insertedObjects;
@property (nullable, readonly, strong) NSSet *updatedObjects;
@property (nullable, readonly, strong) NSSet *deletedObjects;
@property (nullable, readonly, strong) NSSet *lockedObjects;

@end
