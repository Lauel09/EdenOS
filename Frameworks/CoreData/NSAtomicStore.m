#import <CoreData/NSAtomicStore.h>
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSAtomicStoreCacheNode.h>
#import "NSManagedObjectID-Private.h"
#import "NSManagedObject-Private.h"
#import <Foundation/NSMutableSet.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSProcessInfo.h>
#import "NSPersistentHistory-Private.h"
#import <CoreData/NSPersistentStoreCoordinator.h>

@implementation NSAtomicStore

-initWithPersistentStoreCoordinator:(NSPersistentStoreCoordinator *)coordinator configurationName:(NSString *)configurationName URL:(NSURL *)url options:(NSDictionary *)options {
   if([super initWithPersistentStoreCoordinator:coordinator configurationName:configurationName URL:url options:options]==nil)
    return nil;

   _metadata=[[NSDictionary alloc] init];
   _cacheNodes=[[NSMutableSet alloc] init];
   _objectIDToCacheNode=[[NSMutableDictionary alloc] init];
   _objectIDTable=[[NSMutableDictionary alloc] init];
   _historyTransactions=[[NSMutableArray alloc] init];
   _nextHistoryTransactionNumber=1;
   _nextHistoryChangeID=1;
   _historyDeletedThrough=0;
   return self;
}

-(void)dealloc {
   [_metadata release];
   [_cacheNodes release];
   [_objectIDToCacheNode release];
   [_objectIDTable release];
   [_historyTransactions release];
   [super dealloc];
}

-(NSSet *)cacheNodes {
   return _cacheNodes;
}

-(NSDictionary *)metadata {
   return _metadata;
}

-(void)setMetadata:(NSDictionary *)value {
   value=[value copy];
   [_metadata release];
   _metadata=value;
}

-(void)addCacheNodes:(NSSet *)values {
   for(NSAtomicStoreCacheNode *node in values){

    [_objectIDToCacheNode setObject:node forKey:[node objectID]];
   }
   [_cacheNodes unionSet:values];
}

-(NSAtomicStoreCacheNode *)cacheNodeForObjectID:(NSManagedObjectID *)objectID {
   NSAtomicStoreCacheNode *result= [_objectIDToCacheNode objectForKey:objectID];

   return result;
}

-(NSAtomicStoreCacheNode *)newCacheNodeForManagedObject:(NSManagedObject *)managedObject {
   return [[NSAtomicStoreCacheNode alloc] initWithObjectID:[managedObject objectID]];
}

-(NSManagedObjectID *)objectIDForEntity:(NSEntityDescription *)entity referenceObject:referenceObject {
   NSMutableDictionary *refTable=[_objectIDTable objectForKey:[entity name]];

   if(refTable==nil){
    refTable=[NSMutableDictionary dictionary];
    [_objectIDTable setObject:refTable forKey:[entity name]];
   }
   
   NSManagedObjectID *result=[refTable objectForKey:referenceObject];
   
   if(result==nil){
    result=[[[NSManagedObjectID alloc] initWithEntity:entity] autorelease];
   
    [result setReferenceObject:referenceObject];
    [result setStoreIdentifier:[self identifier]];
    [result setPersistentStore:self];

    [refTable setObject:result forKey:referenceObject];
   }
   
   return result;
}

-(void)_uniqueObjectID:(NSManagedObjectID *)objectID {
   NSEntityDescription *entity=[objectID entity];
   NSMutableDictionary *refTable=[_objectIDTable objectForKey:[entity name]];
   
   if(refTable==nil){
    refTable=[NSMutableDictionary dictionary];
    [_objectIDTable setObject:refTable forKey:[entity name]];
   }
   
   id referenceObject=[objectID referenceObject];

   [refTable setObject:objectID forKey:referenceObject];
}

-referenceObjectForObjectID:(NSManagedObjectID *)objectID {   
   return [objectID referenceObject];
}

-(void)willRemoveCacheNodes:(NSSet *)cacheNodes {
   for(NSAtomicStoreCacheNode *node in cacheNodes){
    if(node==nil)
     continue;
    [_objectIDToCacheNode removeObjectForKey:[node objectID]];
    [_cacheNodes removeObject:node];
   }
}

-newReferenceObjectForManagedObject:(NSManagedObject *)managedObject {
   NSInvalidAbstractInvocation();
   return 0;
}

-(void)updateCacheNode:(NSAtomicStoreCacheNode *)node fromManagedObject:(NSManagedObject *)managedObject {
   NSInvalidAbstractInvocation();
}

-(BOOL)load:(NSError **)error {
   NSInvalidAbstractInvocation();
   return 0;
}

-(BOOL)save:(NSError **)error {
   NSInvalidAbstractInvocation();
   return 0;
}

- (BOOL)_historyTrackingEnabled {
    return [[[self options] objectForKey:NSPersistentHistoryTrackingKey] boolValue];
}

- (NSArray *)_historyTransactions {
    return _historyTransactions;
}

- (int64_t)_historyDeletedThrough {
    return _historyDeletedThrough;
}

- (int64_t)_currentHistoryNumber {
    return _nextHistoryTransactionNumber - 1;
}

- (NSPersistentHistoryToken *)_currentHistoryToken {
    if(![self _historyTrackingEnabled])
        return nil;
    return [[NSPersistentHistoryToken alloc] _initWithStoreID:[self identifier] number:[self _currentHistoryNumber]];
}

- (void)_recordHistoryChanges:(NSArray *)changes contextName:(NSString *)contextName author:(NSString *)author timestamp:(NSDate *)timestamp {
    if([changes count] == 0 || ![self _historyTrackingEnabled])
        return;
    int64_t number = _nextHistoryTransactionNumber++;
    NSString *processName = [[NSProcessInfo processInfo] processName];
    NSPersistentHistoryToken *token = [[NSPersistentHistoryToken alloc] _initWithStoreID:[self identifier] number:number];
    NSPersistentHistoryTransaction *transaction = [[NSPersistentHistoryTransaction alloc] _initWithTimestamp:timestamp changes:changes transactionNumber:number storeID:[self identifier] bundleID:processName processID:processName contextName:contextName author:author token:token];
    [token release];
    for(NSPersistentHistoryChange *change in changes) {
        [change _setChangeID:_nextHistoryChangeID++];
        [change _setTransaction:transaction];
    }
    [_historyTransactions addObject:transaction];
    [self _persistHistoryTransaction:transaction];
    [transaction release];
}

- (NSInteger)_deleteHistoryBeforeNumber:(int64_t)number beforeDate:(NSDate *)date {
    NSMutableArray *remaining = [NSMutableArray array];
    NSInteger deleted = 0;
    int64_t maxDeleted = _historyDeletedThrough;
    for(NSPersistentHistoryTransaction *transaction in _historyTransactions) {
        BOOL drop = NO;
        if(date != nil)
            drop = [[transaction timestamp] timeIntervalSinceReferenceDate] < [date timeIntervalSinceReferenceDate];
        else if(number > 0)
            drop = [transaction transactionNumber] < number;
        if(drop) {
            deleted++;
            if([transaction transactionNumber] > maxDeleted)
                maxDeleted = [transaction transactionNumber];
        }
        else
            [remaining addObject:transaction];
    }
    if(deleted > 0) {
        [_historyTransactions removeAllObjects];
        [_historyTransactions addObjectsFromArray:remaining];
        _historyDeletedThrough = maxDeleted;
        [self _persistHistoryDeletionBeforeNumber:number beforeDate:date deletedThrough:_historyDeletedThrough];
    }
    return deleted;
}

- (void)_persistHistoryTransaction:(NSPersistentHistoryTransaction *)transaction {
}

- (void)_persistHistoryDeletionBeforeNumber:(int64_t)number beforeDate:(NSDate *)date deletedThrough:(int64_t)deletedThrough {
}

- (void)_setLoadedHistoryTransactions:(NSArray *)transactions nextTransaction:(int64_t)nextTransaction nextChangeID:(int64_t)nextChangeID deletedThrough:(int64_t)deletedThrough {
    [_historyTransactions removeAllObjects];
    if(transactions != nil)
        [_historyTransactions addObjectsFromArray:transactions];
    _nextHistoryTransactionNumber = nextTransaction > 0 ? nextTransaction : 1;
    _nextHistoryChangeID = nextChangeID > 0 ? nextChangeID : 1;
    _historyDeletedThrough = deletedThrough;
}

@end
