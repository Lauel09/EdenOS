/* Copyright(c)2008 Dan Knapp

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSLock.h>
#import <CoreData/CoreDataExports.h>

@class NSSet, NSMutableSet, NSNotification, NSUndoManager, NSMapTable;
@class NSManagedObject, NSManagedObjectID, NSFetchRequest, NSPersistentStore, NSPersistentStoreCoordinator, NSPersistentStoreRequest, NSQueryGenerationToken;

COREDATA_EXPORT NSString *const NSManagedObjectContextWillSaveNotification;
COREDATA_EXPORT NSString *const NSManagedObjectContextDidSaveNotification;
COREDATA_EXPORT NSString *const NSManagedObjectContextDidSaveObjectIDsNotification;

COREDATA_EXPORT NSString *const NSInsertedObjectsKey;
COREDATA_EXPORT NSString *const NSUpdatedObjectsKey;
COREDATA_EXPORT NSString *const NSDeletedObjectsKey;
COREDATA_EXPORT NSString *const NSRefreshedObjectsKey;
COREDATA_EXPORT NSString *const NSInvalidatedObjectsKey;
COREDATA_EXPORT NSString *const NSInvalidatedAllObjectsKey;
COREDATA_EXPORT NSString * const NSDeletedObjectIDsKey;
COREDATA_EXPORT NSString * const NSInsertedObjectIDsKey;
COREDATA_EXPORT NSString * const NSInvalidatedObjectIDsKey;
COREDATA_EXPORT NSString * const NSManagedObjectContextDidMergeChangesObjectIDsNotification;
COREDATA_EXPORT NSString * const NSManagedObjectContextObjectsDidChangeNotification;
COREDATA_EXPORT NSString * const NSManagedObjectContextQueryGenerationKey;
COREDATA_EXPORT NSString * const NSRefreshedObjectIDsKey;
COREDATA_EXPORT NSString * const NSUpdatedObjectIDsKey;

COREDATA_EXPORT id NSErrorMergePolicy;
COREDATA_EXPORT id NSMergeByPropertyStoreTrumpMergePolicy;
COREDATA_EXPORT id NSMergeByPropertyObjectTrumpMergePolicy;
COREDATA_EXPORT id NSOverwriteMergePolicy;
COREDATA_EXPORT id NSRollbackMergePolicy;

typedef enum {
    NSConfinementConcurrencyType = 0,
    NSPrivateQueueConcurrencyType = 1,
    NSMainQueueConcurrencyType = 2
} NSManagedObjectContextConcurrencyType;

@interface NSManagedObjectContext : NSObject <NSLocking> {
    NSManagedObjectContextConcurrencyType _concurrencyType;
    NSLock *_lock;
    NSPersistentStoreCoordinator *_storeCoordinator;
    NSManagedObjectContext *_parentContext;
    BOOL _automaticallyMergesChangesFromParent;
    NSUndoManager *_undoManager;
    BOOL _retainsRegisteredObjects;
    BOOL _propagatesDeletesAtEndOfEvent;
    NSTimeInterval _stalenessInterval;
    id _mergePolicy;
    NSString *_name;
    NSString *_transactionAuthor;
    NSQueryGenerationToken *_queryGenerationToken;

    NSMutableSet *_registeredObjects;

    NSMutableSet *_insertedObjects;
    NSMutableSet *_updatedObjects;
    NSMutableSet *_deletedObjects;

    NSMapTable *_objectIdToObject;

    BOOL _hasChanges;

    //
    BOOL _requestedProcessPendingChanges;
}

- (NSPersistentStoreCoordinator *)persistentStoreCoordinator;
- (NSManagedObjectContext *)parentContext;
- (void)setParentContext:(NSManagedObjectContext *)value;
- (BOOL)automaticallyMergesChangesFromParent;
- (void)setAutomaticallyMergesChangesFromParent:(BOOL)value;
- (NSUndoManager *)undoManager;
- (BOOL)retainsRegisteredObjects;
- (BOOL)propagatesDeletesAtEndOfEvent;
- (NSTimeInterval)stalenessInterval;
- (id)mergePolicy;

- (void)setPersistentStoreCoordinator:(NSPersistentStoreCoordinator *)value;
- (void)setUndoManager:(NSUndoManager *)value;
- (void)setRetainsRegisteredObjects:(BOOL)value;
- (void)setPropagatesDeletesAtEndOfEvent:(BOOL)value;
- (void)setStalenessInterval:(NSTimeInterval)value;
- (void)setMergePolicy:(id)value;
- (NSString *)name;
- (void)setName:(NSString *)value;
- (NSString *)transactionAuthor;
- (void)setTransactionAuthor:(NSString *)value;

- (NSSet *)registeredObjects;
- (NSSet *)insertedObjects;
- (NSSet *)updatedObjects;
- (NSSet *)deletedObjects;

- (BOOL)hasChanges;

- (void)lock;
- (void)unlock;
- (BOOL)tryLock;

- (void)undo;
- (void)redo;
- (void)reset;
- (void)rollback;

- (instancetype)initWithConcurrencyType:(NSManagedObjectContextConcurrencyType)concurrencyType;
- (NSManagedObjectContextConcurrencyType)concurrencyType;
- (void)performBlock:(void (^)(void))block;
- (void)performBlockAndWait:(void (^)(void))block;

- (NSManagedObject *)objectRegisteredForID:(NSManagedObjectID *)objectID;

- (NSManagedObject *)objectWithID:(NSManagedObjectID *)objectID;
- (NSManagedObject *)existingObjectWithID:(NSManagedObjectID *)objectID error:(NSError **)error;
- (NSQueryGenerationToken *)queryGenerationToken;
- (BOOL)setQueryGenerationFromToken:(NSQueryGenerationToken *)token error:(NSError **)error;

- (NSArray *)executeFetchRequest:(NSFetchRequest *)request error:(NSError **)error;
- (id)executeRequest:(NSPersistentStoreRequest *)request error:(NSError **)error;
- (NSUInteger)countForFetchRequest:(NSFetchRequest *)request error:(NSError **)error;

- (void)insertObject:(NSManagedObject *)object;
- (void)deleteObject:(NSManagedObject *)object;

- (void)assignObject:object toPersistentStore:(NSPersistentStore *)store;

- (void)detectConflictsForObject:(NSManagedObject *)object;

- (void)refreshObject:(NSManagedObject *)object mergeChanges:(BOOL)flag;
- (void)refreshAllObjects;

- (void)processPendingChanges;

- (BOOL)obtainPermanentIDsForObjects:(NSArray *)objects error:(NSError **)error;
- (BOOL)save:(NSError **)error;
- (void)mergeChangesFromContextDidSaveNotification:(NSNotification *)notification;

- (BOOL)commitEditing;
- (void)commitEditingWithDelegate:(id)delegate didCommitSelector:(SEL)didCommitSelector contextInfo:(void *)contextInfo;
- (void)discardEditing;
- (void)objectDidBeginEditing:(id)editor;
- (void)objectDidEndEditing:(id)editor;

@end
