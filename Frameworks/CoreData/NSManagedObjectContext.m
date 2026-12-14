/* Copyright(c)2008 Dan Knapp

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSManagedObjectModel.h>
#import <CoreData/NSFetchRequest.h>
#import <CoreData/NSExpressionDescription.h>
#import <CoreData/NSMergePolicy.h>
#import <CoreData/NSBatchInsertRequest.h>
#import <CoreData/NSBatchUpdateRequest.h>
#import <CoreData/NSBatchDeleteRequest.h>
#import <CoreData/NSPersistentStoreRequest.h>
#import <CoreData/NSPersistentStoreResult.h>
#import "NSPersistentHistory-Private.h"
#import "NSBatchRequests-Private.h"
#import "NSAsynchronousFetch-Private.h"
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSAttributeDescription.h>
#import <CoreData/NSRelationshipDescription.h>
#import <CoreData/NSPersistentStore.h>
#import "NSManagedObject-Private.h"
#import "NSManagedObjectID-Private.h"
#import "NSEntityDescription-Private.h"
#import <CoreData/NSEntityDescription.h>
#import <CoreData/NSAtomicStore.h>
#import <CoreData/NSInMemoryPersistentStore.h>
#import <CoreData/CoreDataErrors.h>
#import "NSPersistentStoreCoordinator-Private.h"
#import <Foundation/NSUndoManager.h>
#import <Foundation/NSExpression.h>
#import <Foundation/NSOrderedSet.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSSortDescriptor.h>

NSString * const NSManagedObjectContextWillSaveNotification=@"NSManagedObjectContextWillSaveNotification";
NSString * const NSManagedObjectContextDidSaveNotification=@"NSManagedObjectContextDidSaveNotification";
NSString * const NSManagedObjectContextDidSaveObjectIDsNotification=@"NSManagedObjectContextDidSaveObjectIDsNotification";

NSString * const NSInsertedObjectsKey=@"NSInsertedObjectsKey";
NSString * const NSUpdatedObjectsKey=@"NSUpdatedObjectsKey";
NSString * const NSDeletedObjectsKey=@"NSDeletedObjectsKey";
NSString * const NSRefreshedObjectsKey=@"NSRefreshedObjectsKey";
NSString * const NSInvalidatedObjectsKey=@"NSInvalidatedObjectsKey";
NSString * const NSInvalidatedAllObjectsKey=@"NSInvalidatedAllObjectsKey";

id NSErrorMergePolicy=nil;
id NSMergeByPropertyStoreTrumpMergePolicy=nil;
id NSMergeByPropertyObjectTrumpMergePolicy=nil;
id NSOverwriteMergePolicy=nil;
id NSRollbackMergePolicy=nil;

@interface NSAtomicStore(private)
-(void)_uniqueObjectID:(NSManagedObjectID *)objectID;
@end

@interface NSManagedObjectContext(F68Private)
-(void)_parentContextDidSave:(NSNotification *)notification;
-(void)_discardConflictingObject:(NSManagedObject *)object;
-(NSArray *)_constraintConflicts;
-(BOOL)_saveToParentContext:(NSError **)errorp;
-(void)_mergeChildObject:(NSManagedObject *)object inserted:(BOOL)inserted;
@end

@implementation NSManagedObjectContext

-init {
   _lock=[[NSLock alloc] init];
   _storeCoordinator=nil;
   _undoManager=[[NSUndoManager alloc] init];
   _registeredObjects=[[NSMutableSet alloc] init];
   _insertedObjects=[[NSMutableSet alloc] init];
   _updatedObjects=[[NSMutableSet alloc] init];
   _deletedObjects=[[NSMutableSet alloc] init];
   
   _objectIdToObject=NSCreateMapTable(NSObjectMapKeyCallBacks,NSObjectMapValueCallBacks,0);
   _requestedProcessPendingChanges = NO;
   _mergePolicy=[[NSMergePolicy errorMergePolicy] retain];
   _concurrencyType=NSConfinementConcurrencyType;
   return self;
}

- (instancetype)initWithConcurrencyType:(NSManagedObjectContextConcurrencyType)concurrencyType {
   if((self=[self init]) != nil)
    _concurrencyType=concurrencyType;
   return self;
}

- (NSManagedObjectContextConcurrencyType)concurrencyType {
   return _concurrencyType;
}

- (void)performBlock:(void (^)(void))block {
   if(block != nil)
    block();
}

- (void)performBlockAndWait:(void (^)(void))block {
   if(block != nil)
    block();
}

-(void)dealloc {
   [_storeCoordinator release];
   [_parentContext release];
   [_undoManager release];
   [_registeredObjects release];
   [_insertedObjects release];
   [_updatedObjects release];
   [_deletedObjects release];
   [_objectIdToObject release];
   [_name release];
   [_transactionAuthor release];
   [super dealloc];
}

-(NSPersistentStoreCoordinator *)persistentStoreCoordinator {
   if(_storeCoordinator == nil && _parentContext != nil)
    return [_parentContext persistentStoreCoordinator];
   return _storeCoordinator;
}

-(NSManagedObjectContext *)parentContext {
   return _parentContext;
}

-(void)setParentContext:(NSManagedObjectContext *)value {
   if(value != nil && [value concurrencyType] == NSConfinementConcurrencyType)
    [NSException raise:NSInvalidArgumentException format:@"Parent NSManagedObjectContext must use either NSPrivateQueueConcurrencyType or NSMainQueueConcurrencyType."];

   if(_automaticallyMergesChangesFromParent && _parentContext != nil)
    [[NSNotificationCenter defaultCenter] removeObserver:self name:NSManagedObjectContextDidSaveNotification object:_parentContext];

   value = [value retain];
   [_parentContext release];
   _parentContext = value;

   if(_automaticallyMergesChangesFromParent && _parentContext != nil)
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(_parentContextDidSave:) name:NSManagedObjectContextDidSaveNotification object:_parentContext];
}

-(BOOL)automaticallyMergesChangesFromParent {
   return _automaticallyMergesChangesFromParent;
}

-(void)setAutomaticallyMergesChangesFromParent:(BOOL)value {
   if(_automaticallyMergesChangesFromParent == value)
    return;

   if(_parentContext != nil)
    [[NSNotificationCenter defaultCenter] removeObserver:self name:NSManagedObjectContextDidSaveNotification object:_parentContext];

   _automaticallyMergesChangesFromParent = value;

   if(_automaticallyMergesChangesFromParent && _parentContext != nil)
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(_parentContextDidSave:) name:NSManagedObjectContextDidSaveNotification object:_parentContext];
}

-(void)_parentContextDidSave:(NSNotification *)notification {
   [self mergeChangesFromContextDidSaveNotification:notification];
}

-(NSUndoManager *)undoManager {
    return _undoManager;
}

-(BOOL)retainsRegisteredObjects {
    return _retainsRegisteredObjects;
}

-(BOOL)propagatesDeletesAtEndOfEvent {
    return _propagatesDeletesAtEndOfEvent;
}

-(NSTimeInterval)stalenessInterval {
    return _stalenessInterval;
}

-mergePolicy {
    return _mergePolicy;
}

- (NSString *)name {
    return _name;
}

- (void)setName:(NSString *)value {
    value = [value copy];
    [_name release];
    _name = value;
}

- (NSString *)transactionAuthor {
    return _transactionAuthor;
}

- (void)setTransactionAuthor:(NSString *)value {
    value = [value copy];
    [_transactionAuthor release];
    _transactionAuthor = value;
}

-(void)persistentStoresDidChange:(NSNotification *)note {
   NSArray *stores=[[note userInfo] objectForKey:NSRemovedPersistentStoresKey];
      
   for(NSPersistentStore *store in stores){
    NSArray *allObjects=NSAllMapTableValues(_objectIdToObject);

    for(NSManagedObject *check in allObjects){
     NSManagedObjectID *objectID=[check objectID];
        
     if([objectID persistentStore]==store){
     
     NSEntityDescription *entity=[check entity];
      NSArray             *properties=[[entity propertiesByName] allKeys];

      for(NSString *key in properties)
       [check removeObserver:self forKeyPath:key];

      [_registeredObjects removeObject:check];
      [_insertedObjects removeObject:check];
      [_updatedObjects removeObject:check];
      [_deletedObjects removeObject:check];
      NSMapRemove(_objectIdToObject,objectID);
     }
    }
   }
}


-(void)setPersistentStoreCoordinator:(NSPersistentStoreCoordinator *)value {
   if(_storeCoordinator!=nil)
    [[NSNotificationCenter defaultCenter] removeObserver:self name:NSPersistentStoreCoordinatorStoresDidChangeNotification object:_storeCoordinator];
    
   value=[value retain];
   [_storeCoordinator release];
   _storeCoordinator=value;

   if(_storeCoordinator!=nil)
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(persistentStoresDidChange:) name:NSPersistentStoreCoordinatorStoresDidChangeNotification object:_storeCoordinator];
}

-(void)setUndoManager:(NSUndoManager *)value {
   value=[value retain];
   [_undoManager release];
   _undoManager=value;
}

-(void)setRetainsRegisteredObjects:(BOOL)value {
   _retainsRegisteredObjects=value;
// FIXME: actually release/retain if needed
   NSUnimplementedMethod();
}

-(void)setPropagatesDeletesAtEndOfEvent:(BOOL)value {
   _propagatesDeletesAtEndOfEvent=value;
}

-(void)setStalenessInterval:(NSTimeInterval)value {
   _stalenessInterval=value;
}

-(void)setMergePolicy:value {
   value=[value retain];
   [_mergePolicy release];
   _mergePolicy=value;
}

-(NSSet *)registeredObjects {
  return _registeredObjects;
}

-(NSSet *)insertedObjects {
    return _insertedObjects;
}

-(NSSet *)updatedObjects {
   return _updatedObjects;
}

-(NSSet *)deletedObjects {
   return _deletedObjects;
}

-(void)_setHasChanges:(BOOL)value {
   _hasChanges=value;
}

-(BOOL)hasChanges {
    if(_hasChanges)
     return YES;

    return [_insertedObjects count]>0 || [_updatedObjects count]>0 || [_deletedObjects count]>0;
}

-(void)lock {
   [_lock lock];
}

-(void)unlock {
   [_lock unlock];
}

-(BOOL)tryLock {
   return [_lock tryLock];
}

-(void)undo {
    NSUnimplementedMethod();
}


-(void)redo {
    NSUnimplementedMethod();
}


-(void)reset {
    [_registeredObjects removeAllObjects];
    [_insertedObjects removeAllObjects];
    [_updatedObjects removeAllObjects];
    [_deletedObjects removeAllObjects];
    NSResetMapTable(_objectIdToObject);
    _hasChanges=NO;
}


-(void)rollback {
    for(NSManagedObject *object in [_insertedObjects allObjects]){
     NSManagedObjectID *objectID=[object objectID];
     NSArray           *properties=[[object entity] propertiesByName];

     for(NSString *key in properties)
      [object removeObserver:self forKeyPath:key];

     [_registeredObjects removeObject:object];
     [_updatedObjects removeObject:object];
     NSMapRemove(_objectIdToObject,objectID);
     [_insertedObjects removeObject:object];
    }

    for(NSManagedObject *object in _updatedObjects)
     [object _rollbackChanges];

    [_updatedObjects removeAllObjects];
    [_deletedObjects removeAllObjects];
    _hasChanges=NO;
}

-(NSAtomicStoreCacheNode *)_cacheNodeForObjectID:(NSManagedObjectID *)objectID {
   NSAtomicStore *store=(NSAtomicStore *)[[self persistentStoreCoordinator] _persistentStoreForObjectID:objectID];

   return [store cacheNodeForObjectID:objectID];
}

-(NSManagedObject *)objectRegisteredForID:(NSManagedObjectID *)objectID {
   return NSMapGet(_objectIdToObject,objectID);
}

-(void)_registerObject:(NSManagedObject *)object {
   [_registeredObjects addObject:object];
   NSMapInsert(_objectIdToObject,[object objectID],object);

   NSEntityDescription *entity=[object entity];
   NSArray             *properties=[[entity propertiesByName] allKeys];

   for(NSString *key in properties){
    [object addObserver:self forKeyPath:key options:NSKeyValueObservingOptionNew|NSKeyValueObservingOptionOld context:nil];
   }
}


-(NSManagedObject *)objectWithID:(NSManagedObjectID *)objectID {
   NSManagedObject *result=NSMapGet(_objectIdToObject,objectID);

   if(result==nil){
    result=[[NSManagedObject alloc] initWithObjectID:objectID managedObjectContext:self];
    NSMapInsert(_objectIdToObject,objectID,result);
    [result release];
    [self _registerObject:result];
   }
   
   return result;
}

static BOOL F59IsAggregateExpression(NSExpression *expression) {
   if([expression expressionType]!=NSFunctionExpressionType)
    return NO;

   NSString *function=[expression function];

   return [function isEqualToString:@"sum:"] || [function isEqualToString:@"count:"] ||
          [function isEqualToString:@"min:"] || [function isEqualToString:@"max:"] ||
          [function isEqualToString:@"average:"];
}

static id F59AggregateExpression(NSExpression *expression, NSArray *objects) {
   NSString     *function=[expression function];
   NSArray      *arguments=[expression arguments];
   NSExpression *argument=[arguments count]>0?[arguments objectAtIndex:0]:nil;

   if([function isEqualToString:@"count:"])
    return [NSNumber numberWithUnsignedInteger:[objects count]];

   NSMutableArray *values=[NSMutableArray array];

   for(NSManagedObject *object in objects){
    id value=argument?[argument expressionValueWithObject:object context:nil]:object;

    if(value!=nil)
     [values addObject:value];
   }

   if([values count]==0)
    return [function isEqualToString:@"sum:"]?[NSNumber numberWithInt:0]:nil;

   if([function isEqualToString:@"sum:"] || [function isEqualToString:@"average:"]){
    double sum=0;
    BOOL   integral=YES;

    for(id value in values){
     double d=[value doubleValue];

     sum+=d;
     if(d!=(double)(long long)d)
      integral=NO;
    }

    if([function isEqualToString:@"average:"])
     return [NSNumber numberWithDouble:sum/[values count]];
    if(integral)
     return [NSNumber numberWithLongLong:(long long)sum];
    return [NSNumber numberWithDouble:sum];
   }

   if([function isEqualToString:@"min:"] || [function isEqualToString:@"max:"]){
    BOOL minimum=[function isEqualToString:@"min:"];
    id   best=[values objectAtIndex:0];

    for(id value in values){
     NSComparisonResult order=[value compare:best];

     if((minimum && order==NSOrderedAscending) || (!minimum && order==NSOrderedDescending))
      best=value;
    }

    return best;
   }

   return nil;
}

-(NSArray *)executeFetchRequest:(NSFetchRequest *)fetchRequest error:(NSError **)error {
   NSArray             *affectedStores=[fetchRequest affectedStores];
   NSPredicate         *predicate=[fetchRequest predicate];
   NSEntityDescription *entity=[fetchRequest _entityOrNil];

   if(entity==nil && [fetchRequest entityName]!=nil){
    entity=[[[[self persistentStoreCoordinator] managedObjectModel] entitiesByName] objectForKey:[fetchRequest entityName]];

    if(entity!=nil)
     [fetchRequest _setResolvedEntity:entity];
   }
   NSArray             *sortDescriptors=[fetchRequest sortDescriptors];
   BOOL                 includesPending=[fetchRequest includesPendingChanges];
   BOOL                 includesSubentities=[fetchRequest includesSubentities];

   if(affectedStores==nil)
    affectedStores=[[self persistentStoreCoordinator] persistentStores];

   NSMutableArray *storeObjects=[NSMutableArray array];

   for(NSAtomicStore *store in affectedStores){
    NSSet *nodes=[store cacheNodes];

    for(NSAtomicStoreCacheNode *node in nodes){
     NSManagedObjectID   *checkID=[node objectID];
     NSEntityDescription *checkEntity=[checkID entity];
     BOOL                 match=includesSubentities ? [checkEntity _isKindOfEntity:entity] : (checkEntity==entity);

     if(!match)
      continue;

     NSManagedObject *check=[self objectWithID:checkID];

     if(![_deletedObjects containsObject:check])
      [storeObjects addObject:check];
    }
   }

   if(predicate!=nil)
    [storeObjects filterUsingPredicate:predicate];
   if(sortDescriptors!=nil)
    [storeObjects sortUsingDescriptors:sortDescriptors];

   NSUInteger offset=[fetchRequest fetchOffset];

   if(offset>0){
    if(offset>=[storeObjects count])
     [storeObjects removeAllObjects];
    else
     [storeObjects removeObjectsInRange:(NSRange){0,offset}];
   }

   NSMutableArray *result=storeObjects;

   if(includesPending){
    NSMutableArray *pending=[NSMutableArray array];

    for(NSManagedObject *check in _insertedObjects){
     NSEntityDescription *checkEntity=[check entity];
     BOOL                 match=includesSubentities ? [checkEntity _isKindOfEntity:entity] : (checkEntity==entity);

     if(!match || [_deletedObjects containsObject:check])
      continue;
     if(![affectedStores containsObject:[[check objectID] persistentStore]])
      continue;

     [pending addObject:check];
    }

    if(predicate!=nil)
     [pending filterUsingPredicate:predicate];

    [result addObjectsFromArray:pending];

    if(sortDescriptors!=nil)
     [result sortUsingDescriptors:sortDescriptors];
   }

   NSUInteger limit=[fetchRequest fetchLimit];

   if(limit>0 && [result count]>limit)
    [result removeObjectsInRange:(NSRange){limit,[result count]-limit}];

   if([fetchRequest resultType]==NSCountResultType)
    return [NSArray arrayWithObject:[NSNumber numberWithUnsignedInteger:[result count]]];

   if([fetchRequest resultType]==NSManagedObjectIDResultType){
    NSMutableArray *identifiers=[NSMutableArray array];

    for(NSManagedObject *object in result)
     [identifiers addObject:[object objectID]];

    return identifiers;
   }

   if([fetchRequest resultType]==NSDictionaryResultType){
    NSArray *keys=[fetchRequest propertiesToFetch];

    if(keys==nil)
     keys=[[entity attributesByName] allKeys];

    BOOL aggregates=NO;

    for(id key in keys)
     if([key isKindOfClass:[NSExpressionDescription class]] && F59IsAggregateExpression([key expression]))
      aggregates=YES;

    if(aggregates){
     NSMutableDictionary *dictionary=[NSMutableDictionary dictionary];
     NSManagedObject       *first=[result count]?[result objectAtIndex:0]:nil;

     for(id key in keys){
      NSString *name;
      id        value=nil;

      if([key isKindOfClass:[NSExpressionDescription class]]){
       name=[key name];
       if(F59IsAggregateExpression([key expression]))
        value=F59AggregateExpression([key expression],result);
       else if(first!=nil)
        value=[[key expression] expressionValueWithObject:first context:nil];
      }
      else {
       name=[key isKindOfClass:[NSPropertyDescription class]]?[key name]:key;
       value=[first valueForKey:name];
      }

      if(value!=nil)
       [dictionary setObject:value forKey:name];
     }

     return [NSArray arrayWithObject:dictionary];
    }

    NSMutableArray *dictionaries=[NSMutableArray array];

    for(NSManagedObject *object in result){
     NSMutableDictionary *dictionary=[NSMutableDictionary dictionary];

     for(id key in keys){
      NSString *name;
      id        value;

      if([key isKindOfClass:[NSExpressionDescription class]]){
       name=[key name];
       value=[[key expression] expressionValueWithObject:object context:nil];
      }
      else {
       name=[key isKindOfClass:[NSPropertyDescription class]]?[key name]:key;
       value=[object valueForKey:name];
      }

      if(value!=nil)
       [dictionary setObject:value forKey:name];
     }

     [dictionaries addObject:dictionary];
    }

    if([fetchRequest returnsDistinctResults]){
     NSMutableArray *distinct=[NSMutableArray array];

     for(NSDictionary *dictionary in dictionaries)
      if(![distinct containsObject:dictionary])
       [distinct addObject:dictionary];

     return distinct;
    }

    return dictionaries;
   }

   return result;
}

static NSError *F31HistoryExpiredError(NSPersistentStore *store) {
   NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
     [NSString stringWithFormat:@"Persistent History Token is expired for store at %@",[[store URL] absoluteString]],@"message",
     [store identifier]!=nil?[store identifier]:@"",@"NSStoreUUID",
     [[store URL] path]!=nil?[[store URL] path]:@"",@"NSFilePath",nil];
   return [NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentHistoryTokenExpiredError userInfo:userInfo];
}

static NSError *F31HistoryErrorForExpiredStore(NSPersistentStore *expiredStore, NSArray *queriedStores, NSPersistentHistoryChangeRequest *request) {
   NSError *direct=[F31HistoryExpiredError(expiredStore) retain];
   NSError *result=direct;
   if([queriedStores count]>1){
    NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
      [NSArray arrayWithObject:direct],@"Underlying errors",
      @"One or more stores returned an error.",@"reason",
      request,@"NSPersistentStoreRequest",nil];
    result=[[NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentStoreOperationError userInfo:userInfo] retain];
    [direct release];
   }
   return [result autorelease];
}

static id F33EvaluateBatchExpression(NSExpression *expression, NSManagedObject *object) {
   if([expression expressionType]==NSFunctionExpressionType){
    NSString *function=[expression function];
    NSArray *arguments=[expression arguments];

    if([function isEqualToString:@"add:to:"] || [function isEqualToString:@"multiply:by:"] || [function isEqualToString:@"from:subtract:"] || [function isEqualToString:@"divide:by:"] || [function isEqualToString:@"modulus:by:"] || [function isEqualToString:@"min:"] || [function isEqualToString:@"max:"]){
     id left=F33EvaluateBatchExpression([arguments objectAtIndex:0], object);
     id right=F33EvaluateBatchExpression([arguments objectAtIndex:1], object);

     if([left isKindOfClass:[NSNumber class]] && [right isKindOfClass:[NSNumber class]]){
      if([function isEqualToString:@"min:"])
       return [left doubleValue]<=[right doubleValue] ? left : right;
      if([function isEqualToString:@"max:"])
       return [left doubleValue]>=[right doubleValue] ? left : right;
      double a=[left doubleValue];
      double b=[right doubleValue];
      double result=a;

      if([function isEqualToString:@"add:to:"])
       result=a+b;
      else if([function isEqualToString:@"multiply:by:"])
       result=a*b;
      else if([function isEqualToString:@"from:subtract:"])
       result=a-b;
      else if([function isEqualToString:@"divide:by:"])
       result=b!=0?a/b:0;
      else if([function isEqualToString:@"modulus:by:"])
       result=b!=0?(double)((long long)a%(long long)b):0;

      if(result==(double)(long long)result && a==(double)(long long)a && b==(double)(long long)b)
       return [NSNumber numberWithLongLong:(long long)result];
      return [NSNumber numberWithDouble:result];
     }
    }
   }
   return [expression expressionValueWithObject:object context:nil];
}

-(id)executeRequest:(NSPersistentStoreRequest *)request error:(NSError **)error {
   if([request isKindOfClass:[NSBatchInsertRequest class]]){
    NSBatchInsertRequest *batch=(NSBatchInsertRequest *)request;
    NSEntityDescription *entity=[batch _resolvedEntity];

    if(entity==nil)
     entity=[NSEntityDescription entityForName:[batch entityName] inManagedObjectContext:self];

    if(entity!=nil)
     [batch _setResolvedEntity:entity];

    NSMutableArray *inserted=[NSMutableArray array];

    for(NSDictionary *values in [batch objects]){
     NSManagedObject *object=[NSEntityDescription insertNewObjectForEntityForName:[entity name] inManagedObjectContext:self];

     for(NSString *key in values)
      [object setValue:[values objectForKey:key] forKey:key];

     [inserted addObject:object];
    }

    if(![self save:error])
     return nil;

    id result;
    NSBatchInsertRequestResultType resultType=[batch resultType];

    if(resultType==NSBatchInsertRequestResultTypeObjectIDs){
     NSMutableArray *ids=[NSMutableArray array];

     for(NSManagedObject *object in inserted)
      [ids addObject:[object objectID]];
     result=ids;
    }
    else if(resultType==NSBatchInsertRequestResultTypeCount)
     result=[NSNumber numberWithUnsignedInteger:[inserted count]];
    else
     result=[NSNumber numberWithBool:YES];

    NSBatchInsertResult *insertResult=[[NSBatchInsertResult alloc] _initWithResult:result resultType:resultType];

    return [insertResult autorelease];
   }

   if([request isKindOfClass:[NSBatchUpdateRequest class]]){
    NSBatchUpdateRequest *batch=(NSBatchUpdateRequest *)request;
    NSEntityDescription *entity=[batch _resolvedEntity];

    if(entity==nil)
     entity=[NSEntityDescription entityForName:[batch entityName] inManagedObjectContext:self];

    if(entity==nil)
     [NSException raise:NSInternalInconsistencyException format:@"Can't find entity for batch update (%@)", [batch entityName]];

    [batch _setResolvedEntity:entity];

    NSDictionary *properties=[batch propertiesToUpdate];

    if(properties==nil || [properties count]==0){
     if(error!=NULL)
      *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentStoreSaveError userInfo:[NSDictionary dictionaryWithObject:@"Empty or Null Dictionary passed to propertiesToUpdate:" forKey:@"Reason"]];
     return nil;
    }

    {
     NSArray *stores=[batch affectedStores];

     if(stores==nil || [stores count]==0)
      stores=[_storeCoordinator persistentStores];

     BOOL allInMemory=[stores count]>0;

     for(NSPersistentStore *store in stores){
      if(![store isKindOfClass:[NSInMemoryPersistentStore class]]){
       allInMemory=NO;
       break;
      }
     }

     if(allInMemory)
      [NSException raise:NSInternalInconsistencyException format:@"Unknown command type %@", request];
    }

    NSFetchRequest *fetch=[[NSFetchRequest alloc] init];

    [fetch setEntity:entity];
    [fetch setPredicate:[batch predicate]];
    [fetch setIncludesSubentities:[batch includesSubentities]];

    NSArray *objects=[self executeFetchRequest:fetch error:error];

    [fetch release];

    if(objects==nil)
     return nil;

    NSMutableDictionary *staleSnapshots=[NSMutableDictionary dictionary];

    for(NSManagedObject *object in objects){
     NSDictionary *snapshot=[object _staleSnapshotIfMaterialized];

     if(snapshot!=nil)
      [staleSnapshots setObject:snapshot forKey:[object objectID]];
    }

    for(NSManagedObject *object in objects){
     for(id key in properties){
      NSString *propertyName;
      NSPropertyDescription *property=nil;

      if([key isKindOfClass:[NSPropertyDescription class]]){
       property=(NSPropertyDescription *)key;
       propertyName=[property name];
      }
      else if([key isKindOfClass:[NSString class]]){
       propertyName=key;
       property=[[[object entity] propertiesByName] objectForKey:propertyName];

       if(property==nil){
        for(NSManagedObject *check in objects)
         [check _restoreStaleSnapshot:[staleSnapshots objectForKey:[check objectID]]];
        [NSException raise:NSInvalidArgumentException format:@"Invalid string key (null) passed to propertiesToUpdate:"];
       }
      }
      else {
       [NSException raise:NSInvalidArgumentException format:@"Invalid string key (null) passed to propertiesToUpdate:"];
      }

      id value=[properties objectForKey:key];

      if([value isKindOfClass:[NSExpression class]])
       value=F33EvaluateBatchExpression(value, object);

      if([property isKindOfClass:[NSAttributeDescription class]]){
       NSAttributeType attributeType=[(NSAttributeDescription *)property attributeType];

       if(value!=nil && [value isKindOfClass:[NSString class]]){
        if(attributeType==NSInteger16AttributeType || attributeType==NSInteger32AttributeType || attributeType==NSInteger64AttributeType || attributeType==NSBooleanAttributeType)
         value=[NSNumber numberWithLongLong:[value longLongValue]];
        else if(attributeType==NSDoubleAttributeType || attributeType==NSFloatAttributeType)
         value=[NSNumber numberWithDouble:[value doubleValue]];
       }

       [object willChangeValueForKey:propertyName];
       [object setPrimitiveValue:value forKey:propertyName];
       [object didChangeValueForKey:propertyName];
      }
      else {
       [object setValue:value forKey:propertyName];
      }
     }
    }

    for(NSManagedObject *object in objects)
     [object _reloadCommittedValues];

    if(![self save:error])
     return nil;

    for(NSManagedObject *object in objects){
     NSDictionary *snapshot=[staleSnapshots objectForKey:[object objectID]];

     if(snapshot!=nil)
      [object _restoreStaleSnapshot:snapshot];
    }

    id result;
    NSBatchUpdateRequestResultType resultType=[batch resultType];

    if(resultType==NSUpdatedObjectIDsResultType){
     NSMutableArray *ids=[NSMutableArray array];

     for(NSManagedObject *object in objects)
      [ids addObject:[object objectID]];
     result=ids;
    }
    else if(resultType==NSUpdatedObjectsCountResultType)
     result=[NSNumber numberWithUnsignedInteger:[objects count]];
    else
     result=[NSNumber numberWithBool:YES];

    NSBatchUpdateResult *updateResult=[[NSBatchUpdateResult alloc] _initWithResult:result resultType:resultType];

    return [updateResult autorelease];
   }

   if([request isKindOfClass:[NSBatchDeleteRequest class]]){
    NSBatchDeleteRequest *batch=(NSBatchDeleteRequest *)request;
    NSArray *stores=[batch affectedStores];

    if(stores==nil || [stores count]==0)
     stores=[_storeCoordinator persistentStores];

    {
     BOOL allInMemory=[stores count]>0;

     for(NSPersistentStore *store in stores){
      if(![store isKindOfClass:[NSInMemoryPersistentStore class]]){
       allInMemory=NO;
       break;
      }
     }

     if(allInMemory)
      [NSException raise:NSInternalInconsistencyException format:@"Unknown command type %@", request];
    }

    NSArray *objects;

    if([batch _objectIDs]!=nil){
     NSMutableArray *fetched=[NSMutableArray array];

     for(NSManagedObjectID *objectID in [batch _objectIDs]){
      NSManagedObject *existing=[self objectRegisteredForID:objectID];

      if(existing!=nil && [existing isInserted])
       [fetched addObject:existing];
      else if([self _cacheNodeForObjectID:objectID]!=nil)
       [fetched addObject:[self objectWithID:objectID]];
     }
     objects=fetched;
    }
    else if([batch fetchRequest]!=nil)
     objects=[self executeFetchRequest:[batch fetchRequest] error:error];
    else
     objects=[NSArray array];

    if(objects==nil)
     return nil;

    NSMutableArray *ids=[NSMutableArray array];
    NSMutableDictionary *staleSnapshots=[NSMutableDictionary dictionary];

    for(NSManagedObject *object in objects){
     NSDictionary *snapshot=[object _staleSnapshotIfMaterialized];

     if(snapshot!=nil)
      [staleSnapshots setObject:snapshot forKey:[object objectID]];
     [ids addObject:[object objectID]];
     [self deleteObject:object];
    }

    if(![self save:error])
     return nil;

    for(NSManagedObject *object in objects){
     NSDictionary *snapshot=[staleSnapshots objectForKey:[object objectID]];

     if(snapshot!=nil){
      [object _setDeleted:NO];
      [object _restoreStaleSnapshot:snapshot];
     }
    }

    id result;
    NSBatchDeleteRequestResultType resultType=[batch resultType];

    if(resultType==NSBatchDeleteResultTypeObjectIDs)
     result=ids;
    else if(resultType==NSBatchDeleteResultTypeCount)
     result=[NSNumber numberWithUnsignedInteger:[objects count]];
    else
     result=[NSNumber numberWithBool:YES];

    NSBatchDeleteResult *deleteResult=[[NSBatchDeleteResult alloc] _initWithResult:result resultType:resultType];

    return [deleteResult autorelease];
   }

   if([request isKindOfClass:[NSAsynchronousFetchRequest class]]){
    NSAsynchronousFetchRequest *asyncRequest=(NSAsynchronousFetchRequest *)request;

    if(_concurrencyType==NSConfinementConcurrencyType)
     [NSException raise:NSInvalidArgumentException format:@"NSConfinementConcurrencyType context <%s: %p> cannot support asynchronous fetch request <%s: %p> with fetch request <%s: %p>", [NSStringFromClass([self class]) UTF8String], self, [NSStringFromClass([asyncRequest class]) UTF8String], asyncRequest, [NSStringFromClass([[asyncRequest fetchRequest] class]) UTF8String], [asyncRequest fetchRequest]];

    {
     NSFetchRequest *fetchRequest=[asyncRequest fetchRequest];
     NSEntityDescription *entity=[fetchRequest _entityOrNil];

     if(entity==nil){
      entity=[[[[self persistentStoreCoordinator] managedObjectModel] entitiesByName] objectForKey:[fetchRequest entityName]];

      if(entity==nil)
       [NSException raise:NSInternalInconsistencyException format:@"NSFetchRequest could not locate an NSEntityDescription for entity name '%@'", [fetchRequest entityName]];

      [fetchRequest _setResolvedEntity:entity];
     }
    }

    NSAsynchronousFetchResult *asyncResult=[[NSAsynchronousFetchResult alloc] init];
    [asyncResult _setManagedObjectContext:self];
    [asyncResult _setFetchRequest:[asyncRequest copy]];

    [NSAsynchronousFetchResult _f33StartFetchWithResult:asyncResult request:asyncRequest context:self];

    return [asyncResult autorelease];
   }

   if([request isKindOfClass:[NSPersistentHistoryChangeRequest class]]){
    NSPersistentHistoryChangeRequest *historyRequest=(NSPersistentHistoryChangeRequest *)request;
    NSPersistentHistoryToken *historyToken=[historyRequest token];
    NSMutableArray *stores=[NSMutableArray array];

    if(historyToken!=nil){
     NSDictionary *numbers=[historyToken _numbers];

     for(NSPersistentStore *store in [_storeCoordinator persistentStores]){
      NSString *storeID=[store identifier];

      if(storeID!=nil && [numbers objectForKey:storeID]!=nil)
       [stores addObject:store];
     }

     for(NSPersistentStore *store in stores){
      if(![store isKindOfClass:[NSAtomicStore class]])
       continue;

      NSAtomicStore *atomicStore=(NSAtomicStore *)store;
      int64_t cutoff=[historyToken _numberForStoreID:[store identifier]];
      int64_t deletedThrough=[atomicStore _historyDeletedThrough];

      if(deletedThrough>0 && cutoff<=deletedThrough){
       if(error!=NULL)
        *error=F31HistoryErrorForExpiredStore(store, stores, historyRequest);
       return nil;
      }
     }
    }
    else {
     NSArray *affected=[historyRequest affectedStores];

     if(affected!=nil && [affected count]>0)
      [stores addObjectsFromArray:affected];
     else
      [stores addObjectsFromArray:[_storeCoordinator persistentStores]];

     NSMutableArray *supported=[NSMutableArray array];
     BOOL sawUnsupportedType=NO;
     BOOL sawTrackingless=NO;

     for(NSPersistentStore *store in stores){
      if([store isKindOfClass:[NSInMemoryPersistentStore class]])
       sawUnsupportedType=YES;
      else if([store isKindOfClass:[NSAtomicStore class]] && [(NSAtomicStore *)store _historyTrackingEnabled])
       [supported addObject:store];
      else if([store isKindOfClass:[NSAtomicStore class]])
       sawTrackingless=YES;
      else
       sawUnsupportedType=YES;
     }

     if([supported count]==0){
      NSString *reason=(sawUnsupportedType && !sawTrackingless) ? @"Store Type does not support Persistent History" : (sawTrackingless && !sawUnsupportedType) ? @"No history tracking option detected on store" : (sawUnsupportedType ? @"Store Type does not support Persistent History" : @"No history tracking option detected on store");

      if(error!=NULL)
       *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentStoreUnsupportedRequestTypeError userInfo:[NSDictionary dictionaryWithObject:reason forKey:@"Reason"]];
      return nil;
     }

     [stores removeAllObjects];
     [stores addObjectsFromArray:supported];
    }

    if([historyRequest _isDelete]){
     NSInteger deleted=0;

     for(NSPersistentStore *store in stores){
      if(![store isKindOfClass:[NSAtomicStore class]])
       continue;

      NSAtomicStore *atomicStore=(NSAtomicStore *)store;
      int64_t number=0;
      NSDate *date=nil;

      if([historyRequest _transaction]!=nil)
       number=[[historyRequest _transaction] transactionNumber];
      else if([historyRequest token]!=nil)
       number=[[historyRequest token] _numberForStoreID:[store identifier]];
      else if([historyRequest _date]!=nil)
       date=[historyRequest _date];

      deleted += [atomicStore _deleteHistoryBeforeNumber:number beforeDate:date];
     }

     NSPersistentHistoryResult *deleteResult=[[NSPersistentHistoryResult alloc] _initWithResult:[NSNumber numberWithInteger:deleted] resultType:[historyRequest resultType]];

     return [deleteResult autorelease];
    }

    NSMutableArray *transactions=[NSMutableArray array];
    NSError *historyError=nil;

    for(NSPersistentStore *store in stores){
     if(![store isKindOfClass:[NSAtomicStore class]])
      continue;

     NSAtomicStore *atomicStore=(NSAtomicStore *)store;
     int64_t cutoffNumber=0;
     NSDate *cutoffDate=nil;
     BOOL hasCutoffNumber=NO;

     if([historyRequest _transaction]!=nil){
      cutoffNumber=[[historyRequest _transaction] transactionNumber];
      hasCutoffNumber=YES;
     }
     else if([historyRequest token]!=nil){
      cutoffNumber=[[historyRequest token] _numberForStoreID:[store identifier]];
      hasCutoffNumber=YES;
     }
     else if([historyRequest _date]!=nil)
      cutoffDate=[historyRequest _date];

     if(hasCutoffNumber && [atomicStore _historyDeletedThrough]>0 && cutoffNumber<=[atomicStore _historyDeletedThrough]){
      historyError=F31HistoryErrorForExpiredStore(store, stores, historyRequest);
      break;
     }

     for(NSPersistentHistoryTransaction *transaction in [atomicStore _historyTransactions]){
      BOOL include=NO;

      if(cutoffDate!=nil)
       include=[[transaction timestamp] timeIntervalSinceReferenceDate]>[cutoffDate timeIntervalSinceReferenceDate];
      else if(hasCutoffNumber)
       include=[transaction transactionNumber]>cutoffNumber;
      else
       include=YES;

      if(include)
       [transactions addObject:transaction];
     }
    }

    if(historyError!=nil){
     if(error!=NULL)
      *error=historyError;
     return nil;
    }

    NSFetchRequest *historyFetch=[historyRequest fetchRequest];

    if(historyFetch!=nil && [historyFetch predicate]!=nil){
     NSMutableArray *filtered=[NSMutableArray array];

     for(NSPersistentHistoryTransaction *transaction in transactions){
      if([[historyFetch predicate] evaluateWithObject:[self _historySnapshotForTransaction:transaction]])
       [filtered addObject:transaction];
     }
     [transactions removeAllObjects];
     [transactions addObjectsFromArray:filtered];
    }

    {
     NSMutableArray *wrapped=[NSMutableArray array];

     for(NSPersistentHistoryTransaction *transaction in transactions)
      [wrapped addObject:[self _historySnapshotForTransaction:transaction]];

     if(historyFetch!=nil && [historyFetch sortDescriptors]!=nil)
      [wrapped sortUsingDescriptors:[historyFetch sortDescriptors]];
     else
      [wrapped sortUsingDescriptors:[NSArray arrayWithObjects:[NSSortDescriptor sortDescriptorWithKey:@"timestamp" ascending:YES],[NSSortDescriptor sortDescriptorWithKey:@"transactionNumber" ascending:YES],nil]];

     [transactions removeAllObjects];
     for(NSDictionary *snapshot in wrapped)
      [transactions addObject:[snapshot objectForKey:@"_tx"]];
    }

    id result=nil;
    NSPersistentHistoryResultType resultType=[historyRequest resultType];

    switch(resultType){
     case NSPersistentHistoryResultTypeStatusOnly:
     case NSPersistentHistoryResultTypeCount:
      result=[NSNumber numberWithUnsignedInteger:[transactions count]];
      break;

     case NSPersistentHistoryResultTypeObjectIDs: {
      NSMutableSet *inserted=[NSMutableSet set];
      NSMutableSet *updated=[NSMutableSet set];
      NSMutableSet *deleted=[NSMutableSet set];

      for(NSPersistentHistoryTransaction *transaction in transactions){
       for(NSPersistentHistoryChange *change in [transaction changes]){
        NSMutableSet *target=([change changeType]==NSPersistentHistoryChangeTypeInsert)?inserted:([change changeType]==NSPersistentHistoryChangeTypeUpdate)?updated:deleted;

        if([change changedObjectID]!=nil)
         [target addObject:[change changedObjectID]];
       }
      }
      [inserted minusSet:deleted];
      [updated minusSet:deleted];
      result=[NSDictionary dictionaryWithObjectsAndKeys:inserted,@"inserted_objectIDs",updated,@"updated_objectIDs",deleted,@"deleted_objectIDs",nil];
      break;
     }

     case NSPersistentHistoryResultTypeTransactionsOnly: {
      NSMutableArray *copies=[NSMutableArray array];

      for(NSPersistentHistoryTransaction *transaction in transactions)
       [copies addObject:[transaction _copyWithoutChanges]];
      result=copies;
      break;
     }

     case NSPersistentHistoryResultTypeChangesOnly: {
      NSMutableArray *changes=[NSMutableArray array];

      for(NSPersistentHistoryTransaction *transaction in transactions)
       [changes addObjectsFromArray:[transaction changes]];
      result=changes;
      break;
     }

     default:
      result=transactions;
      break;
    }

    NSPersistentHistoryResult *historyResult=[[NSPersistentHistoryResult alloc] _initWithResult:result resultType:resultType];

    return [historyResult autorelease];
   }

   if(error!=NULL){
    NSDictionary *userInfo=[NSDictionary dictionaryWithObject:@"Unsupported persistent store request" forKey:NSLocalizedDescriptionKey];

    *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentStoreInvalidTypeError userInfo:userInfo];
   }
   return nil;
}

-(NSUInteger)countForFetchRequest:(NSFetchRequest *)request error:(NSError **)error {
   return [[self executeFetchRequest:request error:error] count];
}

-(void)insertObject:(NSManagedObject *)object {
   NSPersistentStore *store=[_storeCoordinator _persistentStoreForObject:object];
   
   [[object objectID] setStoreIdentifier:[store identifier]];
   [[object objectID] setPersistentStore:store];

   [_insertedObjects addObject:object];
   [_updatedObjects addObject:object];
   [self _registerObject:object];
}

-(void)deleteObject:(NSManagedObject *)object {
   [self _deleteObject:object visited:[NSMutableSet set]];
}

-(void)_deleteObject:(NSManagedObject *)object visited:(NSMutableSet *)visited {
   if(object==nil || [visited containsObject:object])
    return;
   [visited addObject:object];

   for(NSRelationshipDescription *relationship in [[[object entity] relationshipsByName] allValues]){
    NSString *name=[relationship name];
    id value=[object valueForKey:name];

    if(value==nil)
     continue;

    NSArray *destinations;

    if(![relationship isToMany])
     destinations=[NSArray arrayWithObject:value];
    else if([value isKindOfClass:[NSOrderedSet class]])
     destinations=[value array];
    else
     destinations=[value allObjects];

    switch([relationship deleteRule]){
     case NSCascadeDeleteRule:
      for(NSManagedObject *destination in destinations)
       [self _deleteObject:destination visited:visited];
      break;

     case NSNullifyDeleteRule: {
      NSRelationshipDescription *inverse=[relationship inverseRelationship];

      for(NSManagedObject *destination in destinations){
       if(inverse!=nil){
        if([inverse isToMany]){
         id set=[destination primitiveValueForKey:[inverse name]];

         if(set!=nil){
          [destination willChangeValueForKey:[inverse name]];
          if([set isKindOfClass:[NSOrderedSet class]]){
           NSUInteger index=[set indexOfObject:[object objectID]];

           if(index!=NSNotFound)
            [set removeObjectAtIndex:index];
          }
          else
           [set removeObject:[object objectID]];
          [destination didChangeValueForKey:[inverse name]];
         }
        }
        else
         [destination setValue:nil forKey:[inverse name]];
       }
       else
        [object setValue:nil forKey:name];
      }
      break;
     }

     case NSDenyDeleteRule:
     case NSNoActionDeleteRule:
      break;
    }
   }

   [object _setDeleted:YES];
   [_insertedObjects removeObject:object];
   [_deletedObjects addObject:object];
}

-(void)assignObject:object toPersistentStore:(NSPersistentStore *)store {
   [object retain];

   NSMapRemove(_objectIdToObject,[object objectID]);

   [[object objectID] setStoreIdentifier:[store identifier]];

   [[object objectID] setPersistentStore:store];

   NSMapInsert(_objectIdToObject,[object objectID],object);
   [object release];
}

-(void)detectConflictsForObject:(NSManagedObject *)object {
// NOT NEEDED
    NSUnimplementedMethod();
}

-(void)refreshObject:(NSManagedObject *)object mergeChanges:(BOOL)flag {
    if(object==nil)
        return;

    if(!flag)
        [object _rollbackChanges];
    [object _reloadCommittedValues];
}

-(void)refreshAllObjects {
    for(NSManagedObject *object in [[_registeredObjects copy] autorelease])
        [self refreshObject:object mergeChanges:YES];
}

-(NSManagedObject *)existingObjectWithID:(NSManagedObjectID *)objectID error:(NSError **)error {
    NSManagedObject *result = [self objectRegisteredForID:objectID];

    if(result == nil) {
        if([objectID isTemporaryID]) {
            for(NSManagedObject *check in _insertedObjects) {
                if([[check objectID] isEqual:objectID]) {
                    result = check;
                    break;
                }
            }
        } else if([self _cacheNodeForObjectID:objectID] != nil) {
            result = [self objectWithID:objectID];
        }
    }
    if(result == nil && error != NULL)
        *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSManagedObjectReferentialIntegrityError userInfo:nil];
    return result;
}

-(NSQueryGenerationToken *)queryGenerationToken {
    return _queryGenerationToken;
}

-(BOOL)setQueryGenerationFromToken:(NSQueryGenerationToken *)token error:(NSError **)error {
    token = [token retain];
    [_queryGenerationToken release];
    _queryGenerationToken = token;
    return YES;
}

-(void)_requestProcessPendingChanges {
    if(!_requestedProcessPendingChanges){

	NSRunLoop *runLoop = [NSRunLoop mainRunLoop];
	[runLoop performSelector: @selector(_processPendingChangesForRequest)
		 target: self
		 argument: nil
		 order: 0
		 modes: [NSArray arrayWithObject:NSRunLoopCommonModes]];
	_requestedProcessPendingChanges = YES;
   }
}

-(void)_processPendingChanges {
    _requestedProcessPendingChanges = NO;
}

-(void)processPendingChanges {
   if(_requestedProcessPendingChanges){
    [[NSRunLoop mainRunLoop] cancelPerformSelector: @selector(_processPendingChangesForRequest)target: self argument: nil];
   }
   
   [self _processPendingChanges];
}


-(void)_processPendingChangesForRequest {
    [self _processPendingChanges];
}

-(void)observeValueForKeyPath:(NSString *)keyPath ofObject:(id)object change:(NSDictionary *)change context:(void *)context {
   if(NSMapGet(_objectIdToObject,[object objectID])==object)
    [_updatedObjects addObject:object];
}

-(BOOL)obtainPermanentIDsForObjects:(NSArray *)objects error:(NSError **)error {

   for(NSManagedObject *check in objects){
    NSManagedObjectID *checkID=[check objectID];
        
    if([checkID isTemporaryID]){
     NSAtomicStore *store=(NSAtomicStore *)[checkID persistentStore];
     
     NSMapRemove(_objectIdToObject,checkID);

#if 1
     if(store==nil)
      NSLog(@"internal inconsistency , object had no store %@",check);
#else     
     if(store==nil){
      NSString *storeIdentifier=[checkID storeIdentifier];
      
      if(storeIdentifier!=nil)
       store=(NSAtomicStore *)[_storeCoordinator _persistentStoreWithIdentifier:storeIdentifier];
      else {
       store=(NSAtomicStore *)[_storeCoordinator _persistentStoreForObject:check];
       [checkID setStoreIdentifier:[store identifier]];
      }
      
      [checkID setPersistentStore:store];
     }
#endif
               
     id referenceObject=[store newReferenceObjectForManagedObject:check];
     
     [checkID setReferenceObject:referenceObject];
     
     [store _uniqueObjectID:checkID];
     
     NSMapInsert(_objectIdToObject,checkID,check);
    }
   }
   
   return YES;
}

-(NSDictionary *)_snapshotForNode:(NSAtomicStoreCacheNode *)node {
   NSEntityDescription *entity=[[node objectID] entity];
   NSDictionary        *propertyCache=[node propertyCache];
   NSMutableDictionary *result=[NSMutableDictionary dictionary];

   for(NSPropertyDescription *property in [entity properties]){
    NSString *name=[property name];
    id        indirect=[propertyCache objectForKey:name];

    if(indirect==nil)
     continue;

    if([property isKindOfClass:[NSAttributeDescription class]]){
     [result setObject:indirect forKey:name];
    }
    else if([property isKindOfClass:[NSRelationshipDescription class]]){
     NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;

     if(![relationship isToMany])
      [result setObject:[indirect isKindOfClass:[NSManagedObjectID class]]?indirect:[indirect objectID] forKey:name];
     else {
      NSMutableSet *set=[NSMutableSet set];

      for(id related in indirect)
       [set addObject:[related isKindOfClass:[NSManagedObjectID class]]?related:[related objectID]];

      [result setObject:set forKey:name];
     }
    }
   }

   return result;
}

-(NSDictionary *)_historySnapshotForTransaction:(NSPersistentHistoryTransaction *)transaction {
   return [NSDictionary dictionaryWithObjectsAndKeys:
     [transaction timestamp],@"timestamp",
     [NSNumber numberWithLongLong:[transaction transactionNumber]],@"transactionNumber",
     [transaction storeID]!=nil?[transaction storeID]:@"",@"storeID",
     [transaction bundleID]!=nil?[transaction bundleID]:@"",@"bundleID",
     [transaction processID]!=nil?[transaction processID]:@"",@"processID",
     [transaction contextName]!=nil?[transaction contextName]:@"",@"contextName",
     [transaction author]!=nil?[transaction author]:@"",@"author",
     [transaction changes]!=nil?[transaction changes]:[NSArray array],@"changes",
     transaction,@"_tx",nil];
}

-(void)_recordPersistentHistoryWithInserted:(NSArray *)inserted updated:(NSArray *)updated deleted:(NSArray *)deleted tombstones:(NSDictionary *)tombstones {
   if(_storeCoordinator==nil)
    return;

   NSMutableDictionary *changesByStoreID=[NSMutableDictionary dictionary];
   NSMutableDictionary *storesByID=[NSMutableDictionary dictionary];
   NSDate *timestamp=[NSDate date];

   for(NSManagedObject *object in inserted){
    NSAtomicStore *store=(NSAtomicStore *)[_storeCoordinator _persistentStoreForObject:object];

    if(![store isKindOfClass:[NSAtomicStore class]])
     continue;

    NSString *storeID=[store identifier];
    NSMutableArray *changes=[changesByStoreID objectForKey:storeID];

    if(changes==nil){
     changes=[NSMutableArray array];
     [changesByStoreID setObject:changes forKey:storeID];
     [storesByID setObject:store forKey:storeID];
    }
    NSPersistentHistoryChange *change=[[NSPersistentHistoryChange alloc] _initWithChangeID:0 changedObjectID:[object objectID] changeType:NSPersistentHistoryChangeTypeInsert tombstone:nil updatedProperties:nil transaction:nil];
    [changes addObject:change];
    [change release];
   }

   for(NSManagedObject *object in updated){
    if([inserted containsObject:object])
     continue;

    NSAtomicStore *store=(NSAtomicStore *)[_storeCoordinator _persistentStoreForObject:object];

    if(![store isKindOfClass:[NSAtomicStore class]])
     continue;

    NSMutableSet *properties=[NSMutableSet set];
    NSEntityDescription *entity=[object entity];

    for(NSString *key in [[object changedValues] allKeys]){
     id property=entity!=nil?[[entity propertiesByName] objectForKey:key]:nil;

     if(property!=nil)
      [properties addObject:property];
    }

    NSString *storeID=[store identifier];
    NSMutableArray *changes=[changesByStoreID objectForKey:storeID];

    if(changes==nil){
     changes=[NSMutableArray array];
     [changesByStoreID setObject:changes forKey:storeID];
     [storesByID setObject:store forKey:storeID];
    }
    NSPersistentHistoryChange *change=[[NSPersistentHistoryChange alloc] _initWithChangeID:0 changedObjectID:[object objectID] changeType:NSPersistentHistoryChangeTypeUpdate tombstone:nil updatedProperties:properties transaction:nil];
    [changes addObject:change];
    [change release];
   }

   for(NSManagedObject *object in deleted){
    if([[object objectID] isTemporaryID])
     continue;

    NSAtomicStore *store=(NSAtomicStore *)[_storeCoordinator _persistentStoreForObject:object];

    if(![store isKindOfClass:[NSAtomicStore class]])
     continue;

    NSString *storeID=[store identifier];
    NSMutableArray *changes=[changesByStoreID objectForKey:storeID];

    if(changes==nil){
     changes=[NSMutableArray array];
     [changesByStoreID setObject:changes forKey:storeID];
     [storesByID setObject:store forKey:storeID];
    }
    NSPersistentHistoryChange *change=[[NSPersistentHistoryChange alloc] _initWithChangeID:0 changedObjectID:[object objectID] changeType:NSPersistentHistoryChangeTypeDelete tombstone:[tombstones objectForKey:[object objectID]] updatedProperties:nil transaction:nil];
    [changes addObject:change];
    [change release];
   }

   for(NSString *storeID in [changesByStoreID allKeys])
    [[storesByID objectForKey:storeID] _recordHistoryChanges:[changesByStoreID objectForKey:storeID] contextName:_name author:_transactionAuthor timestamp:timestamp];
}

-(BOOL)save:(NSError **)errorp {
   NSMutableArray *errors=[NSMutableArray array];
   NSMutableArray *errorStores=[NSMutableArray array];
   NSError        *idError=nil;
   NSMutableSet   *affectedStores=[NSMutableSet set];
   NSArray        *savedInserted=nil;
   NSArray        *historyDeleted=nil;
   NSDictionary   *historyTombstones=nil;
   
   NSError *validationError=nil;

   for(NSManagedObject *check in [_insertedObjects allObjects]){
    if(![check validateForInsert:&validationError]){
     if(errorp!=NULL) *errorp=validationError;
     return NO;
    }
   }

   for(NSManagedObject *check in [_updatedObjects allObjects]){
    if([_insertedObjects containsObject:check])
     continue;
    if(![check validateForUpdate:&validationError]){
     if(errorp!=NULL) *errorp=validationError;
     return NO;
    }
   }

   for(NSManagedObject *check in [_deletedObjects allObjects]){
    if(![check validateForDelete:&validationError]){
     if(errorp!=NULL) *errorp=validationError;
     return NO;
    }
   }

   // optimistic locking: compare each updated object's committed snapshot with the store
   NSMutableArray *conflicts=[NSMutableArray array];

   for(NSManagedObject *updated in [_updatedObjects allObjects]){
    NSAtomicStore          *store=(NSAtomicStore *)[_storeCoordinator _persistentStoreForObject:updated];
    NSAtomicStoreCacheNode *node=[store cacheNodeForObjectID:[updated objectID]];

    if(node==nil)
     continue;

    NSDictionary *committed=[updated _committedValues];
    NSDictionary *persisted=[self _snapshotForNode:node];

    if(committed==nil || [persisted isEqual:committed])
     continue;

    NSMutableDictionary *cached=[NSMutableDictionary dictionaryWithDictionary:committed];
    [cached addEntriesFromDictionary:[updated changedValues]];

    NSMergeConflict *conflict=[[NSMergeConflict alloc] initWithSource:updated newVersion:1 oldVersion:0
                                                       cachedSnapshot:cached persistedSnapshot:persisted];
    [conflicts addObject:conflict];
    [conflict release];
   }

   if([conflicts count]>0){
    id policy=_mergePolicy!=nil?_mergePolicy:(id)NSErrorMergePolicy;
    NSError *mergeError=nil;

    if(![policy resolveConflicts:conflicts error:&mergeError]){
     if(errorp!=NULL) *errorp=mergeError;
     return NO;
    }
   }

   {
    NSArray *constraintConflicts=[self _constraintConflicts];

    if([constraintConflicts count]>0){
     id policy=_mergePolicy!=nil?_mergePolicy:(id)NSErrorMergePolicy;
     NSError *mergeError=nil;

     if(![policy resolveConstraintConflicts:constraintConflicts error:&mergeError]){
      if(errorp!=NULL) *errorp=mergeError;
      return NO;
     }
    }
   }

   [[NSNotificationCenter defaultCenter] postNotificationName:NSManagedObjectContextWillSaveNotification object:self];

   for(NSManagedObject *pending in [_insertedObjects allObjects])
    [pending willSave];

   for(NSManagedObject *pending in [_updatedObjects allObjects])
    [pending willSave];

   if(_parentContext != nil)
    return [self _saveToParentContext:errorp];
   
// delete cache nodes
   historyDeleted=[_deletedObjects allObjects];

   {
    NSMutableDictionary *tombstones=[NSMutableDictionary dictionary];

    for(NSManagedObject *deletedObject in historyDeleted){
     NSDictionary *committed=[deletedObject _committedValues];

     if(committed!=nil){
      NSMutableDictionary *tombstone=[NSMutableDictionary dictionary];

      for(NSAttributeDescription *attribute in [[[deletedObject entity] attributesByName] allValues]){
       if([attribute preservesValueInHistoryOnDeletion]){
        id value=[committed objectForKey:[attribute name]];

        if(value!=nil)
         [tombstone setObject:value forKey:[attribute name]];
       }
      }

      if([tombstone count]>0)
       [tombstones setObject:tombstone forKey:[deletedObject objectID]];
     }
    }

    historyTombstones=tombstones;
   }

   for(NSManagedObject *deleted in _deletedObjects){
    NSAtomicStore          *store=(NSAtomicStore *)[_storeCoordinator _persistentStoreForObject:deleted];
    NSAtomicStoreCacheNode *node=[store cacheNodeForObjectID:[deleted objectID]];
    
    [store willRemoveCacheNodes:[NSSet setWithObject:node]];

    [affectedStores addObject:store];
    
    // Don't process deleted objects
    NSMapRemove(_objectIdToObject,[deleted objectID]);

    [_insertedObjects removeObject:deleted];
    [_updatedObjects removeObject:deleted];
   }

   if(![self obtainPermanentIDsForObjects:[_insertedObjects allObjects] error:&idError]){
    NSMutableDictionary *userInfo=[NSMutableDictionary dictionary];
   
    [userInfo setObject:@"obtainPermanentIDsForObjects failed" forKey:NSLocalizedDescriptionKey];
   
    if(errorp!=NULL)
     *errorp=[NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentStoreIncompleteSaveError userInfo:userInfo];
     
    return NO;
   }

   for(NSManagedObject *inserted in _insertedObjects){
    NSAtomicStore          *store=(NSAtomicStore *)[_storeCoordinator _persistentStoreForObject:inserted];
    NSAtomicStoreCacheNode *node=[store newCacheNodeForManagedObject:inserted];
    
    [store addCacheNodes:[NSSet setWithObject:node]];
    
    [affectedStores addObject:store];
   }

   savedInserted=[_insertedObjects allObjects];

   [_insertedObjects removeAllObjects];

   for(NSManagedObject *updated in _updatedObjects){
    NSAtomicStore          *store=(NSAtomicStore *)[_storeCoordinator _persistentStoreForObject:updated];
    NSAtomicStoreCacheNode *node=[store cacheNodeForObjectID:[updated objectID]];

    [store updateCacheNode:node fromManagedObject:updated];

    [affectedStores addObject:store];
   }
   
   for(NSPersistentStore *store in affectedStores){
    NSError           *saveError=nil;
    
    if([store isKindOfClass:[NSAtomicStore class]]){
     NSAtomicStore *atomicStore=(NSAtomicStore *)store;
     
     if(![atomicStore save:&saveError]){
      [errorStores addObject:atomicStore];
      [errors addObject:saveError];
     }
    }
   }

   if([errors count]==0){
    NSMutableDictionary *savedInfo=[NSMutableDictionary dictionary];

    [savedInfo setObject:savedInserted forKey:NSInsertedObjectsKey];
    [savedInfo setObject:[_updatedObjects allObjects] forKey:NSUpdatedObjectsKey];
    [savedInfo setObject:[_deletedObjects allObjects] forKey:NSDeletedObjectsKey];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSManagedObjectContextDidSaveNotification object:self userInfo:savedInfo];

    [self _recordPersistentHistoryWithInserted:savedInserted updated:[_updatedObjects allObjects] deleted:historyDeleted tombstones:historyTombstones];

    for(NSManagedObject *saved in savedInserted)
     [saved didSave];

    for(NSManagedObject *saved in [_updatedObjects allObjects])
     [saved didSave];

    [_updatedObjects removeAllObjects];
    [_deletedObjects removeAllObjects];
    _hasChanges=NO;
    return YES;
   }
  
   NSMutableDictionary *userInfo=[NSMutableDictionary dictionary];
   
   [userInfo setObject:@"Unable to save managed object context" forKey:NSLocalizedDescriptionKey];
   [userInfo setObject:errorStores forKey:NSAffectedStoresErrorKey];
   [userInfo setObject:errors forKey:NSDetailedErrorsKey];
   
   if(errorp!=NULL)
    *errorp=[NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentStoreIncompleteSaveError userInfo:userInfo];
  
   return NO;
}

-(void)mergeChangesFromContextDidSaveNotification:(NSNotification *)notification {
    NSDictionary       *info=[notification userInfo];
    NSMutableSet       *refreshed=[NSMutableSet set];
    NSMutableSet       *deleted=[NSMutableSet set];

    for(NSString *key in [NSArray arrayWithObjects:NSInsertedObjectsKey,NSUpdatedObjectsKey,nil]){
     for(NSManagedObject *object in [info objectForKey:key]){
      NSManagedObject *mine=[_objectIdToObject objectForKey:[object objectID]];

      if(mine!=nil){
       [self refreshObject:mine mergeChanges:NO];
       [refreshed addObject:mine];
      }
     }
    }

    for(NSManagedObject *object in [info objectForKey:NSDeletedObjectsKey]){
     NSManagedObject *mine=[_objectIdToObject objectForKey:[object objectID]];

     if(mine!=nil){
      [mine _setDeleted:YES];
      [deleted addObject:mine];
     }
    }

    if([refreshed count]>0 || [deleted count]>0){
     NSMutableDictionary *changed=[NSMutableDictionary dictionary];

     if([refreshed count]>0)
      [changed setObject:refreshed forKey:NSUpdatedObjectsKey];
     if([deleted count]>0)
      [changed setObject:deleted forKey:NSDeletedObjectsKey];

     [[NSNotificationCenter defaultCenter] postNotificationName:NSManagedObjectContextObjectsDidChangeNotification object:self userInfo:changed];
    }
}


-(BOOL)commitEditing {
   NSUnimplementedMethod();
   return NO;
}

-(void)commitEditingWithDelegate:(id)delegate didCommitSelector:(SEL)didCommitSelector contextInfo:(void *)contextInfo {
   NSUnimplementedMethod();
}


-(void)discardEditing {
   NSUnimplementedMethod();
}


-(void)objectDidBeginEditing:(id)editor {
   NSUnimplementedMethod();
}


-(void)objectDidEndEditing:(id)editor {
   NSUnimplementedMethod();
}


-(void)_discardConflictingObject:(NSManagedObject *)object {
   if([_insertedObjects containsObject:object]){
    for(NSPropertyDescription *property in [[object entity] properties])
     [object removeObserver:self forKeyPath:[property name]];

    [_registeredObjects removeObject:object];
    [_updatedObjects removeObject:object];
    [_deletedObjects removeObject:object];
    NSMapRemove(_objectIdToObject,[object objectID]);
    [_insertedObjects removeObject:object];
   }
   else {
    [self deleteObject:object];
   }
}

-(NSArray *)_constraintConflicts {
   NSMutableArray *conflicts=[NSMutableArray array];
   NSMutableArray *candidates=[NSMutableArray arrayWithArray:[_insertedObjects allObjects]];
   NSMutableSet   *handled=[NSMutableSet set];

   for(NSManagedObject *object in _updatedObjects)
    if(![_insertedObjects containsObject:object])
     [candidates addObject:object];

   for(NSManagedObject *object in candidates){
    NSEntityDescription *entity=[object entity];

    for(NSArray *constraint in [entity uniquenessConstraints]){
     NSMutableArray *group=[NSMutableArray array];

     for(NSManagedObject *other in candidates){
      if(![[other entity] isKindOfEntity:entity])
       continue;

      BOOL equal=YES;

      for(NSString *key in constraint){
       id mine=[object valueForKey:key];
       id theirs=[other valueForKey:key];

       if(mine==nil ? theirs!=nil : ![mine isEqual:theirs]){
        equal=NO;
        break;
       }
      }

      if(equal)
       [group addObject:other];
     }

     if([group count]<2)
      continue;

     NSMutableString *groupKey=[NSMutableString string];

     for(NSString *key in constraint)
      [groupKey appendFormat:@"%@,",key];
     for(NSManagedObject *member in group)
      [groupKey appendFormat:@"%@;",[member objectID]];

     if([handled containsObject:groupKey])
      continue;
     [handled addObject:groupKey];

     NSMutableArray *snapshots=[NSMutableArray array];

     for(NSManagedObject *member in group){
      NSDictionary *committed=[member _committedValues];

      [snapshots addObject:committed!=nil?committed:(id)[NSNull null]];
     }

     NSConstraintConflict *conflict=[[NSConstraintConflict alloc] initWithConstraint:constraint databaseObject:nil databaseSnapshot:nil conflictingObjects:group conflictingSnapshots:snapshots];

     [conflicts addObject:conflict];
     [conflict release];
    }
   }

   return conflicts;
}

-(void)_mergeChildObject:(NSManagedObject *)object inserted:(BOOL)inserted {
   NSManagedObject *mine=[self objectRegisteredForID:[object objectID]];

   if(mine==nil)
    mine=[self objectWithID:[object objectID]];

   for(NSPropertyDescription *property in [[object entity] properties]){
    NSString *key=[property name];
    id        value=[object primitiveValueForKey:key];

    if(value!=nil)
     [mine setPrimitiveValue:value forKey:key];
   }

   if(inserted)
    [self insertObject:mine];
   else {
    [_updatedObjects addObject:mine];
    _hasChanges=YES;
   }
}

-(BOOL)_saveToParentContext:(NSError **)errorp {
   NSArray *inserted=[_insertedObjects allObjects];
   NSArray *updated=[_updatedObjects allObjects];
   NSArray *deleted=[_deletedObjects allObjects];

   for(NSManagedObject *object in inserted)
    [_parentContext _mergeChildObject:object inserted:YES];

   for(NSManagedObject *object in updated)
    if(![_insertedObjects containsObject:object])
     [_parentContext _mergeChildObject:object inserted:NO];

   for(NSManagedObject *object in deleted){
    NSManagedObject *mine=[_parentContext objectRegisteredForID:[object objectID]];

    if(mine==nil)
     mine=[_parentContext objectWithID:[object objectID]];

    [_parentContext deleteObject:mine];
   }

   NSMutableDictionary *info=[NSMutableDictionary dictionary];

   if([inserted count]>0)
    [info setObject:inserted forKey:NSInsertedObjectsKey];
   if([updated count]>0)
    [info setObject:updated forKey:NSUpdatedObjectsKey];
   if([deleted count]>0)
    [info setObject:deleted forKey:NSDeletedObjectsKey];

   [[NSNotificationCenter defaultCenter] postNotificationName:NSManagedObjectContextDidSaveNotification object:self userInfo:info];

   for(NSManagedObject *object in inserted)
    [object didSave];
   for(NSManagedObject *object in updated)
    [object didSave];

   [_insertedObjects removeAllObjects];
   [_updatedObjects removeAllObjects];
   [_deletedObjects removeAllObjects];
   _hasChanges=NO;
   return YES;
}

@end
