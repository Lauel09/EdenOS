/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSBatchInsertRequest.h>
#import <CoreData/NSBatchUpdateRequest.h>
#import <CoreData/NSBatchDeleteRequest.h>
#import <CoreData/NSPersistentStoreResult.h>
#import <CoreData/NSPersistentStoreRequest.h>
#import <CoreData/NSFetchRequest.h>
#import <CoreData/NSEntityDescription.h>
#import "NSBatchRequests-Private.h"
#import <Foundation/NSException.h>
#import <Foundation/NSPredicate.h>
#import <CoreData/NSManagedObjectID.h>

extern NSString *const NSObjectInaccessibleException;

@implementation NSPersistentStoreRequest

- (id)copyWithZone:(NSZone *)zone {
    return [self retain];
}

- (NSArray *)affectedStores { return _affectedStores; }

- (void)setAffectedStores:(NSArray *)value {
    value = [value copy];
    [_affectedStores release];
    _affectedStores = value;
}

- (NSPersistentStoreRequestType)requestType {
    return NSFetchRequestType;
}

@end

@implementation NSBatchInsertRequest

- (instancetype)init {
    return [self initWithEntityName:nil objects:nil];
}

- (instancetype)initWithEntityName:(NSString *)entityName objects:(NSArray *)dictionaries {
    _entityName = [entityName copy];
    _objects = [dictionaries copy];
    return self;
}

- (instancetype)initWithEntity:(NSEntityDescription *)entity objects:(NSArray *)dictionaries {
    if((self = [self initWithEntityName:[entity name] objects:dictionaries]) != nil)
        _entity = [entity retain];
    return self;
}

- (instancetype)initWithEntity:(NSEntityDescription *)entity dictionaryHandler:(BOOL (^)(NSMutableDictionary *obj))handler {
    if((self = [self initWithEntityName:[entity name] objects:nil]) != nil) {
        _entity = [entity retain];
        _handler = [handler copy];
    }
    return self;
}

- (instancetype)initWithEntity:(NSEntityDescription *)entity managedObjectHandler:(BOOL (^)(NSManagedObject *obj))handler {
    if((self = [self initWithEntityName:[entity name] objects:nil]) != nil) {
        _entity = [entity retain];
        _handler = [handler copy];
        _handlerIsManagedObject = YES;
    }
    return self;
}

- (void)dealloc {
    [_entity release];
    [_entityName release];
    [_objects release];
    [_handler release];
    [super dealloc];
}

- (NSPersistentStoreRequestType)requestType { return NSBatchInsertRequestType; }
- (NSBatchInsertRequestResultType)resultType { return _resultType; }
- (NSString *)entityName { return _entityName; }
- (NSEntityDescription *)entity {
    if(_entity==nil && _entityName!=nil)
     [NSException raise:NSObjectInaccessibleException format:@"This batch insert request (%p) was created with a string name (%@), and cannot respond to -entity until used by an NSManagedObjectContext", self, _entityName];
    return _entity;
}
- (NSEntityDescription *)_resolvedEntity { return _entity; }
- (void)_setResolvedEntity:(NSEntityDescription *)entity { entity=[entity retain]; [_entity release]; _entity=entity; }
- (NSArray *)objects { return _objects; }

- (void)setResultType:(NSBatchInsertRequestResultType)value { _resultType = value; }
- (void)setEntityName:(NSString *)value { value=[value copy]; [_entityName release]; _entityName=value; }
- (void)setEntity:(NSEntityDescription *)value { value=[value retain]; [_entity release]; _entity=value; }
- (void)setObjects:(NSArray *)value { value=[value copy]; [_objects release]; _objects=value; }

@end

@implementation NSBatchUpdateRequest

+ (instancetype)batchUpdateRequestWithEntityName:(NSString *)entityName {
    return [[[self alloc] initWithEntityName:entityName] autorelease];
}

- (instancetype)init {
    return [self initWithEntityName:nil];
}

- (instancetype)initWithEntityName:(NSString *)entityName {
    _entityName = [entityName copy];
    _includesSubentities = YES;
    return self;
}

- (instancetype)initWithEntity:(NSEntityDescription *)entity {
    if((self = [self initWithEntityName:[entity name]]) != nil)
        _entity = [entity retain];
    return self;
}

- (void)dealloc {
    [_entity release];
    [_entityName release];
    [_predicate release];
    [_propertiesToUpdate release];
    [super dealloc];
}

- (NSPersistentStoreRequestType)requestType { return NSBatchUpdateRequestType; }
- (NSString *)entityName { return _entityName; }
- (NSEntityDescription *)entity {
    if(_entity==nil && _entityName!=nil)
     [NSException raise:NSObjectInaccessibleException format:@"This batch update request (%p) was created with a string name (%@), and cannot respond to -entity until used by an NSManagedObjectContext", self, _entityName];
    return _entity;
}
- (NSEntityDescription *)_resolvedEntity { return _entity; }
- (void)_setResolvedEntity:(NSEntityDescription *)entity { entity=[entity retain]; [_entity release]; _entity=entity; }
- (NSPredicate *)predicate { return _predicate; }
- (BOOL)includesSubentities { return _includesSubentities; }
- (NSBatchUpdateRequestResultType)resultType { return _resultType; }
- (NSDictionary *)propertiesToUpdate { return _propertiesToUpdate; }

- (void)setPredicate:(NSPredicate *)value { value=[value retain]; [_predicate release]; _predicate=value; }
- (void)setIncludesSubentities:(BOOL)value { _includesSubentities=value; }
- (void)setResultType:(NSBatchUpdateRequestResultType)value { _resultType=value; }
- (void)setPropertiesToUpdate:(NSDictionary *)value { value=[value copy]; [_propertiesToUpdate release]; _propertiesToUpdate=value; }

@end

@implementation NSBatchDeleteRequest

- (instancetype)init {
    return [self initWithFetchRequest:nil];
}

- (instancetype)initWithFetchRequest:(NSFetchRequest *)fetch {
    _fetchRequest = [fetch copy];
    return self;
}

- (instancetype)initWithObjectIDs:(NSArray *)objects {
    if([objects count]==0)
     [NSException raise:NSInvalidArgumentException format:@"Must supply a non-zero number of objectIDs to request during initialization"];
    if((self = [self init]) != nil) {
        _objectIDs = [objects copy];
        NSManagedObjectID *firstID = [objects objectAtIndex:0];
        NSFetchRequest *fetch = [[NSFetchRequest alloc] init];
        [fetch setEntity:[firstID entity]];
        [fetch setPredicate:[NSPredicate predicateWithFormat:@"SELF IN %@", objects]];
        _fetchRequest = fetch;
    }
    return self;
}

- (void)dealloc {
    [_fetchRequest release];
    [_objectIDs release];
    [super dealloc];
}

- (NSPersistentStoreRequestType)requestType { return NSBatchDeleteRequestType; }
- (NSArray *)_objectIDs { return _objectIDs; }
- (NSBatchDeleteRequestResultType)resultType { return _resultType; }
- (NSFetchRequest *)fetchRequest { return _fetchRequest; }

- (void)setResultType:(NSBatchDeleteRequestResultType)value { _resultType=value; }

@end

@implementation NSPersistentStoreResult
@end

@implementation NSBatchInsertResult

- (id)_initWithResult:(id)result resultType:(NSBatchInsertRequestResultType)type {
    _result = [result retain];
    _resultType = type;
    return self;
}

- (void)dealloc { [_result release]; [super dealloc]; }
- (id)result { return _result; }
- (NSBatchInsertRequestResultType)resultType { return _resultType; }

@end

@implementation NSBatchUpdateResult

- (id)_initWithResult:(id)result resultType:(NSBatchUpdateRequestResultType)type {
    _result = [result retain];
    _resultType = type;
    return self;
}

- (void)dealloc { [_result release]; [super dealloc]; }
- (id)result { return _result; }
- (NSBatchUpdateRequestResultType)resultType { return _resultType; }

@end

@implementation NSBatchDeleteResult

- (id)_initWithResult:(id)result resultType:(NSBatchDeleteRequestResultType)type {
    _result = [result retain];
    _resultType = type;
    return self;
}

- (void)dealloc { [_result release]; [super dealloc]; }
- (id)result { return _result; }
- (NSBatchDeleteRequestResultType)resultType { return _resultType; }

@end
