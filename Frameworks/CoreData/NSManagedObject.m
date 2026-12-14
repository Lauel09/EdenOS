/* Copyright (c) 2008 Dan Knapp

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <CoreData/NSManagedObject.h>
#import "NSManagedObjectID-Private.h"
#import "NSManagedObjectContext-Private.h"
#import "NSEntityDescription-Private.h"
#import <CoreData/NSAttributeDescription.h>
#import <CoreData/NSRelationshipDescription.h>
#import <CoreData/NSFetchedPropertyDescription.h>
#import <CoreData/NSFetchRequest.h>
#import <CoreData/CoreDataErrors.h>
#import <CoreData/NSAtomicStoreCacheNode.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSOrderedSet.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSData.h>
#import <Foundation/NSUUID.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSNumber.h>
#import "NSManagedObjectSet.h"
#import "NSManagedObjectSetEnumerator.h"
#import "NSManagedObjectMutableSet.h"

static Class F27AttributeValueClass(NSAttributeType type) {
   switch(type){
    case NSStringAttributeType: return [NSString class];
    case NSDateAttributeType: return [NSDate class];
    case NSBinaryDataAttributeType: return [NSData class];
    case NSInteger16AttributeType:
    case NSInteger32AttributeType:
    case NSInteger64AttributeType:
    case NSDecimalAttributeType:
    case NSDoubleAttributeType:
    case NSFloatAttributeType:
    case NSBooleanAttributeType: return [NSNumber class];
    case NSUUIDAttributeType: return [NSUUID class];
    case NSURIAttributeType: return [NSURL class];
    default: return Nil;
   }
}

@implementation NSManagedObject

-init {
   NSLog(@"Error - can't initialize an NSManagedObject with -init");
   return nil;
}

-initWithObjectID:(NSManagedObjectID *)objectID managedObjectContext:(NSManagedObjectContext *)context {
   NSEntityDescription *entity=[objectID entity];
   NSString            *className=[entity managedObjectClassName];
   Class                class=NSClassFromString(className);
 
   if(class==Nil){
    NSLog(@"Unable to find class %@ specified by entity %@ in the runtime, using NSManagedObject,objectID=%@",className,[entity name],objectID);
    
    class=[NSManagedObject class];
   }
   
   [super dealloc];
   self=[class allocWithZone:NULL];
   
   _objectID=[objectID copy];
   _context=context;
   _committedValues = nil;
   _changedValues = [[NSMutableDictionary alloc] init];
   _isFault=YES;
   return self;
}

-initWithEntity:(NSEntityDescription *)entity insertIntoManagedObjectContext:(NSManagedObjectContext *)context {
   NSManagedObjectID *objectID=[[[NSManagedObjectID alloc] initWithEntity:entity] autorelease];
   
   if((self=[self initWithObjectID:objectID managedObjectContext:context])==nil)
    return nil;

   NSDictionary *attributes=[entity attributesByName];
   NSEnumerator *state=[attributes keyEnumerator];
   NSString     *key;
   
   while((key=[state nextObject])!=nil){
    id object=[attributes objectForKey:key];
    id value=[object defaultValue];
    
    if(value!=nil)
     [self setPrimitiveValue:value forKey:key]; 
   }

   [context insertObject:self];
   
   return self;
}

-(void)dealloc {
   [self didTurnIntoFault];
   
   [_objectID release];
   [_changedValues release];
   [super dealloc];
}

-(NSUInteger)hash {
   return [_objectID hash];
}

-(BOOL)isEqual:otherX {
   if(![otherX isKindOfClass:[NSManagedObject class]])
    return NO;
   
   NSManagedObject *other=otherX;
   
   return [_objectID isEqual:other->_objectID];
}

-(NSEntityDescription *)entity {
   return [_objectID entity];
}

-(NSManagedObjectID *)objectID {
   return _objectID;
}

-self {
   return self;
}

-(NSManagedObjectContext *)managedObjectContext {
   return _context;
}

-(BOOL)isInserted {
   return _isInserted;
}

-(BOOL)isUpdated {
   return _isUpdated;
}

-(BOOL)isDeleted {
   return _isDeleted;
}

-(BOOL)isFault {
   return _isFault;
}

- (BOOL) hasFaultForRelationshipNamed:(NSString *) key {
    return NO;
}

- (void) awakeFromFetch {
}

- (void) awakeFromInsert {
}

-(NSDictionary *)changedValues {
   return _changedValues;
}

-(NSDictionary *)_committedValues {

   if([[self objectID] isTemporaryID])
    return nil;
    
   if(_committedValues==nil){
    NSAtomicStoreCacheNode *node=[_context _cacheNodeForObjectID:[self objectID]];

    if(node==nil)
     return nil;

    NSDictionary           *propertyCache=[node propertyCache];
    NSMutableDictionary    *storedValues=[[NSMutableDictionary alloc] init];
    
    NSArray *properties=[[self entity] properties];
    
    for(NSPropertyDescription *property in properties){
     NSString *name=[property name];
     
     if([property isKindOfClass:[NSAttributeDescription class]]){
      id value=[propertyCache objectForKey:name];
      
      if(value!=nil){
       [storedValues setObject:value forKey:name];
      }
     }
     else if([property isKindOfClass:[NSRelationshipDescription class]]){
      NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;
      id                         indirectValue=[propertyCache objectForKey:name];
 
      if(indirectValue!=nil){
       id value;
             
       if(![relationship isToMany])
        value=[indirectValue isKindOfClass:[NSManagedObjectID class]] ? indirectValue : [indirectValue objectID];
       else if([relationship isOrdered]){
        value=[NSMutableOrderedSet orderedSet];
        
        for(id relNode in indirectValue){
         [value addObject:[relNode isKindOfClass:[NSManagedObjectID class]] ? relNode : [relNode objectID]];
        }
       }
       else {
        value=[NSMutableSet set];
        
        for(id relNode in indirectValue){
         [value addObject:[relNode isKindOfClass:[NSManagedObjectID class]] ? relNode : [relNode objectID]];
        }
       }
       
       [storedValues setObject:value forKey:name];
      }
     }
    }
    
    [_committedValues release];
    _committedValues=storedValues;
   }
   return _committedValues;
}

-(NSDictionary *)committedValuesForKeys:(NSArray *)keys {   
   if(keys==nil)
    return [self _committedValues];
   else {
    NSMutableDictionary *result=[NSMutableDictionary dictionary];
    
    for(NSString *key in keys){
     id object=[[self _committedValues] objectForKey:key];
     
     if(object!=nil){
      [result setObject:object forKey:key];
     }
    }
    
    return result;
   }
}

- (void) didSave {
   [_committedValues release];
   _committedValues=nil;
   [_changedValues removeAllObjects];
}

- (void) willTurnIntoFault {
  // do nothing per doc.s
}

- (void) didTurnIntoFault {
  // do nothing also?
}

- (void) willSave {

}

-valueForKey:(NSString *)key {
   if(!key)
    return [self valueForUndefinedKey:nil];

   NSPropertyDescription *property=[[self entity] _propertyForSelector:NSSelectorFromString(key)];
   NSString *propertyName=[property name];
   
   if([property isKindOfClass:[NSAttributeDescription class]]){
    [self willAccessValueForKey:propertyName];
    
    id result=[self primitiveValueForKey:propertyName];
    
    [self didAccessValueForKey:propertyName];
    
    return result;
   }
   else if([property isKindOfClass:[NSRelationshipDescription class]]){
    NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;
    
    [self willAccessValueForKey:propertyName];

    id result=[self primitiveValueForKey:propertyName];
    
    if(result!=nil){
     if([relationship isToMany]){
      if([relationship isOrdered]){
       NSMutableOrderedSet *ordered=[NSMutableOrderedSet orderedSet];

       for(NSManagedObjectID *relatedID in result)
        [ordered addObject:[_context objectWithID:relatedID]];

       result=ordered;
      }
      else
       result=[[[NSManagedObjectSet alloc] initWithManagedObjectContext:_context set:result] autorelease];
     }
     else
      result=[_context objectWithID:result];
    }
    
    [self didAccessValueForKey:propertyName];
    
    return result;
   }
  
   else if([property isKindOfClass:[NSFetchedPropertyDescription class]]){
    NSFetchedPropertyDescription *fetched=(NSFetchedPropertyDescription *)property;
    NSFetchRequest *fetchRequest=[[fetched fetchRequest] copy];
    NSPredicate    *predicate=[fetchRequest predicate];
    NSDictionary   *variables=[NSDictionary dictionaryWithObjectsAndKeys:
      self, @"FETCH_SOURCE",
      fetched, @"FETCHED_PROPERTY", nil];

    if(predicate!=nil)
     [fetchRequest setPredicate:[predicate predicateWithSubstitutionVariables:variables]];

    NSError *fetchError=nil;
    NSArray *result=[_context executeFetchRequest:fetchRequest error:&fetchError];

    [fetchRequest release];

    if(result==nil)
     result=[NSArray array];

    return result;
   }
  
   return [super valueForKey:key];
}


-(void)setValue:value forKey:(NSString *) key {
   NSPropertyDescription *property= [[self entity] _propertyForSelector:NSSelectorFromString(key)];
   NSString              *propertyName=[property name];
   
   if([property isKindOfClass:[NSAttributeDescription class]]){
    Class valueClass=F27AttributeValueClass([property attributeType]);

    if(value!=nil && valueClass!=Nil && ![value isKindOfClass:valueClass])
     [NSException raise:NSInvalidArgumentException
                 format:@"Unacceptable type of value for attribute: property = \"%@\"; desired type = %@; given type = %@; value = %@.",
                        propertyName,valueClass,[value class],value];

    [self willChangeValueForKey:propertyName];
    [self setPrimitiveValue:value forKey:propertyName];
    [self didChangeValueForKey:propertyName];
    return;
   }
   else if([property isKindOfClass:[NSRelationshipDescription class]]){
    NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;
    NSRelationshipDescription *inverse=[relationship inverseRelationship];
    NSString                  *inverseName=[inverse name];
    id                         valueByID;
        
    if([relationship isToMany]){
     if([relationship isOrdered]){
      NSMutableOrderedSet *set=[NSMutableOrderedSet orderedSet];
      
      for(NSManagedObject *object in value)
       [set addObject:[object objectID]];
       
      valueByID=set;
     }
     else {
      NSMutableSet *set=[NSMutableSet set];
      
      for(NSManagedObject *object in value)
       [set addObject:[object objectID]];
       
      valueByID=set;
     }
    }
    else {
     valueByID=[value objectID];
    }

    if(inverse!=nil){
     id primitivePrevious=[self primitiveValueForKey:key];
     
     if(primitivePrevious!=nil){
      NSSet *allPrevious=[relationship isToMany]?primitivePrevious:[NSSet setWithObject:primitivePrevious];
      
      for(NSManagedObjectID *previousID in allPrevious){
       NSManagedObject *previous=[_context objectWithID:previousID];

     // FIXME: should be using set mutation notifications for to many
       [previous willChangeValueForKey:inverseName];

       if([inverse isToMany])
        [[previous primitiveValueForKey:inverseName] removeObject:[self objectID]];
       else
        [previous setPrimitiveValue:nil forKey:inverseName];
      
       [previous didChangeValueForKey:inverseName];
      }
     }
    }

    [self willChangeValueForKey:propertyName];
    [self setPrimitiveValue:valueByID forKey:propertyName];
    [self didChangeValueForKey:propertyName];

    if(inverse!=nil){     
     NSSet *allValues;

     if([relationship isToMany])
      allValues=valueByID;
     else
      allValues=valueByID?[NSSet setWithObject:valueByID]:[NSSet set];

     for(NSManagedObjectID *valueID in allValues){
      NSManagedObject *value=[_context objectWithID:valueID];

     // FIXME: should be using set mutation notifications for to many
      [value willChangeValueForKey:inverseName];
     
      if([inverse isToMany]){
       NSMutableSet *set=[value primitiveValueForKey:inverseName];
    
       if(set==nil){
        set=[NSMutableSet set];
        [value setPrimitiveValue:set forKey:inverseName];
       }

       [set addObject:[self objectID]];
      }
      else{
       [value setPrimitiveValue:[self objectID] forKey:inverseName];
      }
     
      [value didChangeValueForKey:inverseName];
     }
    }
    return;
   }
   
   [super setValue:value forKey:key];
}

-(NSMutableSet *) mutableSetValueForKey:(NSString *) key {
   return [[[NSManagedObjectMutableSet alloc] initWithManagedObject:self key:key] autorelease];
}

-(NSMutableOrderedSet *) mutableOrderedSetValueForKey:(NSString *) key {
   NSMutableOrderedSet *result=[self primitiveValueForKey:key];

   if(result==nil){
    result=[NSMutableOrderedSet orderedSet];
    [self setPrimitiveValue:result forKey:key];
   }
   return result;
}

-primitiveValueForKey:(NSString *) key {
   id result=[_changedValues objectForKey:key];
   
   if(result==nil)
    result=[[self _committedValues] objectForKey:key];
   
   return result;
}

-(void)setPrimitiveValue:value forKey:(NSString *)key {
   if(value==nil)
    [_changedValues removeObjectForKey:key];
   else {
    [_changedValues setObject:value forKey:key];
   }
}

-(NSDictionary *)_staleSnapshotIfMaterialized {
   if(_committedValues==nil)
    return nil;
   NSMutableDictionary *snapshot=[NSMutableDictionary dictionaryWithDictionary:_committedValues];
   [snapshot addEntriesFromDictionary:_changedValues];
   return snapshot;
}

-(void)_restoreStaleSnapshot:(NSDictionary *)snapshot {
   [_committedValues release];
   _committedValues=[snapshot mutableCopy];
   [_changedValues removeAllObjects];
}

-(void)_reloadCommittedValues {
   [_committedValues release];
   _committedValues=nil;
   (void)[self committedValuesForKeys:nil];
}

-(void)_rollbackChanges {
   [_changedValues removeAllObjects];
}

-(void)_setDeleted:(BOOL)value {
   _isDeleted=value;
}

- (NSError *)_validationErrorForValue:(id)value property:(NSPropertyDescription *)property {
   if(value==nil){
    if(![property isOptional]){
     NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
       self,NSValidationObjectErrorKey,
       [property name],NSValidationKeyErrorKey,
       @"The operation couldn\u2019t be completed. (Cocoa error 1570.)",NSLocalizedDescriptionKey,nil];

     return [NSError errorWithDomain:NSCocoaErrorDomain code:NSValidationMissingMandatoryPropertyError userInfo:userInfo];
    }
    return nil;
   }

   NSArray *predicates=[property validationPredicates];

   if([predicates count]>0){
    NSArray *warnings=[property validationWarnings];
    NSUInteger i=0;

    for(NSPredicate *predicate in predicates){
     if(![predicate evaluateWithObject:value]){
      NSString *warning=i<[warnings count]?[warnings objectAtIndex:i]:@"Validation failed";
      NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
        self,NSValidationObjectErrorKey,
        [property name],NSValidationKeyErrorKey,
        value,NSValidationValueErrorKey,
        predicate,NSValidationPredicateErrorKey,
        warning,NSLocalizedDescriptionKey,nil];

      return [NSError errorWithDomain:NSCocoaErrorDomain code:NSManagedObjectValidationError userInfo:userInfo];
     }
     i++;
    }
   }

   if([property isKindOfClass:[NSRelationshipDescription class]]){
    NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;
    NSUInteger count=[relationship isToMany]?[value count]:1;

    if(count<[relationship minCount]){
     NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
       self,NSValidationObjectErrorKey,[property name],NSValidationKeyErrorKey,nil];

     return [NSError errorWithDomain:NSCocoaErrorDomain code:NSValidationRelationshipLacksMinimumCountError userInfo:userInfo];
    }
   }

   return nil;
}

- (BOOL) _validateForType:(int)type error:(NSError **) error {
   NSMutableArray *errors=[NSMutableArray array];

   for(NSPropertyDescription *property in [[self entity] properties]){
    NSString *name=[property name];
    id value=[self valueForKey:name];
    NSError *check=[self _validationErrorForValue:value property:property];

    if(check!=nil)
     [errors addObject:check];
   }

   if(type==2){
    for(NSRelationshipDescription *relationship in [[[self entity] relationshipsByName] allValues]){
     if([relationship deleteRule]!=NSDenyDeleteRule)
      continue;
     id value=[self valueForKey:[relationship name]];
     if(value!=nil && (![relationship isToMany] || [value count]>0)){
      NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
        self,NSValidationObjectErrorKey,[relationship name],NSValidationKeyErrorKey,
        value,NSValidationValueErrorKey,@"Items cannot be deleted from %{PROPERTY}@.",NSLocalizedDescriptionKey,nil];

      [errors addObject:[NSError errorWithDomain:NSCocoaErrorDomain code:NSValidationRelationshipDeniedDeleteError userInfo:userInfo]];
     }
    }
   }

   if([errors count]==0)
    return YES;

   NSError *result;

   if([errors count]==1)
    result=[errors objectAtIndex:0];
   else {
    NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
      [NSArray arrayWithArray:errors],NSDetailedErrorsKey,
      @"Multiple validation errors occurred.",NSLocalizedDescriptionKey,nil];

    result=[NSError errorWithDomain:NSCocoaErrorDomain code:NSValidationMultipleErrorsError userInfo:userInfo];
   }

   if(error!=NULL)
    *error=result;

   return NO;
}

- (BOOL) validateValue:(id *) value forKey:(NSString *) key error:(NSError **) error {
   NSPropertyDescription *property=[[[self entity] propertiesByName] objectForKey:key];
   NSError *check=[self _validationErrorForValue:(value!=NULL?*value:nil) property:property];

   if(check!=nil){
    if(error!=NULL)
     *error=check;
    return NO;
   }

   return YES;
}


- (BOOL) validateForDelete:(NSError **) error {
   return [self _validateForType:2 error:error];
}


- (BOOL) validateForInsert:(NSError **) error {
   return [self _validateForType:0 error:error];
}


- (BOOL) validateForUpdate:(NSError **) error {
   return [self _validateForType:1 error:error];
}


+(BOOL)automaticallyNotifiesObserversForKey:(NSString *)key {
  // FIXME: Doc.s for NSManagedObject state this returns YES for unmodeled properties.

   return NO;
}

-(void)didAccessValueForKey:(NSString *) key {
}

-(void *)observationInfo {
   return _observationInfo;
}


-(void)setObservationInfo:(void *) value {
   _observationInfo=value;
}

-(void)willAccessValueForKey:(NSString *)key {
}

-(NSString *)description {
   NSMutableDictionary *values=[NSMutableDictionary dictionaryWithDictionary:[self _committedValues]];
   
   [values addEntriesFromDictionary:_changedValues];
   
   return [NSString stringWithFormat:@"<%@ %x:objectID=%@ entity name=%@, values=%@>",[self class],self,_objectID,[self entity],values];
}

@end

