/* Copyright (c) 2008 Dan Knapp

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "NSEntityDescription-Private.h"
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSManagedObjectModel.h>
#import <CoreData/NSPersistentStoreCoordinator.h>
#import <CoreData/NSPropertyDescription.h>
#import <CoreData/NSAttributeDescription.h>
#import <CoreData/NSRelationshipDescription.h>
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSFetchIndexDescription.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSRaise.h>
#import <objc/objc-class.h>
#import <ctype.h>
#import <string.h>
#import <stdint.h>

@interface NSPropertyDescription (private)
- (void)_setEntity:(NSEntityDescription *)entity;
@end

@interface NSFetchIndexDescription (private)
- (void)_setEntity:(NSEntityDescription *)entity;
@end

static NSInteger F27CompareProperties(id a, id b, void *context) {
   return [[a name] compare:[b name]];
}

static uint64_t F27FNV1a(const char *bytes) {
   uint64_t hash=0xcbf29ce484222325ULL;

   while(*bytes){
    hash^=(unsigned char)*bytes++;
    hash*=0x100000001b3ULL;
   }
   return hash;
}

@implementation NSEntityDescription

-init {
   _properties=[[NSMutableDictionary alloc] init];
   _subentities=[[NSMutableDictionary alloc] init];
   _selectorPropertyMap=[[NSMutableDictionary alloc] init];
   return self;
}

static id getValue(id self, SEL selector) {
    NSPropertyDescription *property = [[self entity] _propertyForSelector: selector];
    id result= [self valueForKey:[property name]];
   return result;
}


static void setValue(id self, SEL selector, id newValue) {
    NSPropertyDescription *property = [[self entity] _propertyForSelector: selector];
    [self setValue: newValue forKey:[property name]];
}

static void addObject(id self,SEL selector, id value){
   NSPropertyDescription *property=[[self entity] _propertyForSelector:selector];
   NSMutableSet *set=[self mutableSetValueForKey:[property name]];

   [set addObject:value];
}

static void removeObject(id self,SEL selector, id value){
   NSPropertyDescription *property=[[self entity] _propertyForSelector:selector];
   NSMutableSet *set=[self mutableSetValueForKey:[property name]];
   [set removeObject:value];
}

static void addObjectSet(id self,SEL selector,NSSet *values){
   NSPropertyDescription *property=[[self entity] _propertyForSelector:selector];
   NSMutableSet *set=[self mutableSetValueForKey:[property name]];
   [set unionSet:values];
}

static void removeObjectSet(id self,SEL selector,NSSet *values){
   NSPropertyDescription *property=[[self entity] _propertyForSelector:selector];
   NSMutableSet *set=[self mutableSetValueForKey:[property name]];
   [set minusSet:values];
}

id keyObjectForSelector(SEL selector){
   return [NSNumber numberWithInteger: (NSInteger) selector];
}


static void appendMethodToList(Class class,NSString *selectorName,IMP imp,const char *types,SEL *selectorp){
    
    SEL selector=NSSelectorFromString(selectorName);
    
    class_addMethod(class, selector, imp, types);
    
    *selectorp=selector;
}

static NSString *propertyNameForSelector(SEL selector) {
    NSString *name=NSStringFromSelector(selector);

    if([name hasSuffix:@":"]){
        NSString *base=[name substringToIndex:[name length]-1];
        NSString *prefix=nil;

        if([base hasPrefix:@"set"])
            prefix=@"set";
        else if([base hasPrefix:@"add"])
            prefix=@"add";
        else if([base hasPrefix:@"remove"])
            prefix=@"remove";

        if(prefix!=nil){
            NSString *rest=[base substringFromIndex:[prefix length]];

            if([rest hasSuffix:@"Object"])
                rest=[rest substringToIndex:[rest length]-6];
            if([rest length]>0){
                NSString *first=[[rest substringToIndex:1] lowercaseString];
                return [first stringByAppendingString:[rest substringFromIndex:1]];
            }
        }
    }
    return name;
}

-initWithCoder:(NSCoder *)coder {
    if(![coder allowsKeyedCoding]) {
        [NSException raise: NSInvalidArgumentException format: @"%@ can not initWithCoder:%@", [self class], [coder class]];
        return nil;
    }
    
    _className = [[coder decodeObjectForKey: @"NSClassNameForEntity"] retain];
    _name = [[coder decodeObjectForKey: @"NSEntityName"] retain];
    _model = [coder decodeObjectForKey: @"NSManagedObjectModel"];
    _properties = [[coder decodeObjectForKey: @"NSProperties"] retain];
    _subentities = [[coder decodeObjectForKey: @"NSSubentities"] retain];
    _superentity = [[coder decodeObjectForKey: @"NSSuperentity"] retain];
    _userInfo = [[coder decodeObjectForKey: @"NSUserInfo"] retain];
    _versionHashModifier= [[coder decodeObjectForKey: @"NSVersionHashModifier"] retain];
    
    _selectorPropertyMap = [[NSMutableDictionary alloc] init];
    
    _hasBeenInstantiated = NO;
    
    for(NSPropertyDescription *property in [_properties allValues])
        [property _setEntity:self];
    _indexes=[[coder decodeObjectForKey: @"NSFetchIndexDescriptions"] retain];
    for(NSFetchIndexDescription *index in _indexes)
        [index _setEntity:self];
    for(NSEntityDescription *subentity in [_subentities allValues])
        subentity->_superentity = self;
    
    if(_className) {
        Class class=NSClassFromString(_className);
        
        for(NSPropertyDescription *property in [_properties allValues]) {
            NSString *propertyName=[property name];
            NSString *upperName=[[[propertyName substringToIndex:1] uppercaseString] stringByAppendingString:[propertyName substringFromIndex: 1]];
            NSString *selectorName;
            SEL       selector;
            
            appendMethodToList(class,propertyName,(IMP) getValue,"@@:",&selector);
            [_selectorPropertyMap setObject:property forKey:keyObjectForSelector(selector)];
            
            appendMethodToList(class,[NSString stringWithFormat: @"set%@:",upperName],(IMP) setValue,"v@:@",&selector);     
            [_selectorPropertyMap setObject:property forKey:keyObjectForSelector(selector)];
            
            if([property isKindOfClass: [NSRelationshipDescription class]]) {
                NSRelationshipDescription *relationship= (NSRelationshipDescription *) property;
                
                if([relationship isToMany]){
                    appendMethodToList(class,[NSString stringWithFormat: @"add%@Object:",upperName],(IMP)addObject,"v@:@",&selector);     
                    [_selectorPropertyMap setObject:property forKey:keyObjectForSelector(selector)];
                    
                    appendMethodToList(class,[NSString stringWithFormat: @"remove%@Object:",upperName],(IMP)removeObject,"v@:@",&selector);     
                    [_selectorPropertyMap setObject:property forKey:keyObjectForSelector(selector)];
                    
                    appendMethodToList(class,[NSString stringWithFormat: @"add%@:",upperName],(IMP)addObjectSet,"v@:@",&selector);     
                    [_selectorPropertyMap setObject:property forKey:keyObjectForSelector(selector)];
                    
                    appendMethodToList(class,[NSString stringWithFormat: @"remove%@:",upperName],(IMP)removeObjectSet,"v@:@",&selector);     
                    [_selectorPropertyMap setObject:property forKey:keyObjectForSelector(selector)];
                }
            }
        }
    }
    return self;
}


- (NSString *) description {
    return [NSString stringWithFormat: @"<NSEntityDescription %@>", _name];
}

-(NSPropertyDescription *)_propertyForSelector:(SEL) selector {
   id keyObject=keyObjectForSelector(selector);
   NSEntityDescription *entity;
   
   for(entity = self; entity; entity = [entity superentity]) {
    NSPropertyDescription *result= [entity->_selectorPropertyMap objectForKey:keyObject];
    
	if(result)
     return result;
   }

   NSString *propertyName=propertyNameForSelector(selector);

   for(entity = self; entity; entity = [entity superentity]) {
    NSPropertyDescription *result=[entity->_properties objectForKey:propertyName];

    if(result)
     return result;
   }
   return nil;
}


- (BOOL) _hasBeenInstantiated {
    return _hasBeenInstantiated;
}

/*
- (BOOL) _computeAttribute: (NSAttributeDescription *) attribute
                          getter: (IMP *) getter
                          setter: (IMP *) setter
{
    switch([attribute attributeType]) {
    case NSUndefinedAttributeType:
	NSLog(@"Undefined-type attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
		       
    case NSInteger16AttributeType:
	NSLog(@"Integer 16 attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
		       
    case NSInteger32AttributeType:
	*getter = (IMP) getInt32;
	*setter = (IMP) setInt32;
	return [NSString stringWithUTF8String: @encode(int32_t)];
		       
    case NSInteger64AttributeType:
	NSLog(@"Integer 64 attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
		       
    case NSDecimalAttributeType:
	NSLog(@"Decimal attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
		       
    case NSDoubleAttributeType:
	NSLog(@"Double attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
		       
    case NSFloatAttributeType:
	NSLog(@"Float attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
		       
    case NSStringAttributeType:
	*getter = (IMP) getString;
	*setter = (IMP) setString;
	return [NSString stringWithUTF8String: @encode(NSString *)];
		       
    case NSBooleanAttributeType:
	*getter = (IMP) getBool;
	*setter = (IMP) setBool;
	return [NSString stringWithUTF8String: @encode(BOOL)];
		       
    case NSDateAttributeType:
	NSLog(@"Date attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
		       
    case NSBinaryDataAttributeType:
	NSLog(@"Binary data attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
		       
    case NSTransformableAttributeType:
	NSLog(@"Transformable attributes not implemented for %@.%@",
	      _className, [attribute name]);
	return NO;
	
    default:
	NSLog(@"Unknown attribute type for %@.%@",
	      _className, [attribute name]);
	return NO;
    }
}
*/

+(NSEntityDescription *)entityForName: (NSString *)entityName inManagedObjectContext:(NSManagedObjectContext *)context {
   NSDictionary *entities=[[[context persistentStoreCoordinator] managedObjectModel] entitiesByName];
    
   return [entities objectForKey:entityName];
}


+ insertNewObjectForEntityForName:(NSString *)entityName inManagedObjectContext:(NSManagedObjectContext *)context {
   NSEntityDescription *entity=[self entityForName:entityName inManagedObjectContext:context];
   NSString            *className=[entity managedObjectClassName];
   Class                class;

   entity->_hasBeenInstantiated=YES;
 
   if(className)
    class = NSClassFromString(className);
   else {
    NSLog(@"Unable to find class %@ specified by entity %@ in the runtime",className,[entity name]);
    
    class = [NSManagedObject class];
   }
   
   return [[class alloc] initWithEntity: entity insertIntoManagedObjectContext: context];
}


-(NSManagedObjectModel *)managedObjectModel {
   return _model;
}

-(void)_setModel:(NSManagedObjectModel *)model {
   _model=model;
}

-(NSString *)name {
   return _name;
}

-(NSString *)renamingIdentifier {
   return _renamingIdentifier != nil ? _renamingIdentifier : _name;
}

-(void)setRenamingIdentifier:(NSString *)value {
   value=[value copy];
   [_renamingIdentifier release];
   _renamingIdentifier=value;
}


-(BOOL)isAbstract {
   return _isAbstract;
}


-(NSString *)managedObjectClassName {
// should probably init _className like this but initWithCoder logic needs to be changed
   if(_className==nil)
    return @"NSManagedObject";
    
   return _className;
}


-(NSArray *)properties {
   return [_properties allValues];
}


-(NSArray *)indexes {
   return _indexes;
}


-(void)setIndexes:(NSArray *)value {
   value=[value copy];
   [_indexes release];
   _indexes=value;
   for(NSFetchIndexDescription *index in _indexes)
    [index _setEntity:self];
}


-(NSArray *)uniquenessConstraints {
   return _uniquenessConstraints;
}


-(void)setUniquenessConstraints:(NSArray *)value {
   value=[value copy];
   [_uniquenessConstraints release];
   _uniquenessConstraints=value;
}


-(NSArray *)subentities {
   return [_subentities allValues];
}


-(NSDictionary *)userInfo {
   return _userInfo;
}


-(void)setName:(NSString *)value {
   if(_hasBeenInstantiated) {
    NSLog(@"Attempt to modify entity after instantiating it.");
    return;
   }
   
   value=[value copy];
   [_name release];
   _name=value;
}


- (void) setAbstract: (BOOL) value {
    if(_hasBeenInstantiated) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    
    _isAbstract=value;
}


- (void) setManagedObjectClassName: (NSString *) value {
    if(_hasBeenInstantiated) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    
    value=[value copy];
    [_className release];
    _className=value;
}


- (void) setProperties: (NSArray *) value {
   if(_hasBeenInstantiated) {
    NSLog(@"Attempt to modify entity after instantiating it.");
    return;
   }

   NSMutableDictionary *properties=[[NSMutableDictionary alloc] init];

   for(NSPropertyDescription *property in value){
    [property _setEntity:self];

    NSString *name=[property name];

    if(name!=nil)
     [properties setObject:property forKey:name];
   }

   [_properties release];
   _properties=properties;
}


- (void) setSubentities: (NSArray *) value {
    if(_hasBeenInstantiated) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }

    NSMutableDictionary *subentities=[[NSMutableDictionary alloc] init];

    for(NSEntityDescription *subentity in value){
     subentity->_superentity=self;

     NSString *name=[subentity name];

     if(name!=nil)
      [subentities setObject:subentity forKey:name];
    }

    [_subentities release];
    _subentities=subentities;
}


- (void) setUserInfo: (NSDictionary *) value {
    if(_hasBeenInstantiated) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    
    value=[value copy];
    [_userInfo release];
    _userInfo=value;
}


-(NSEntityDescription *)superentity {
   return _superentity;
}

-(BOOL)isKindOfEntity:(NSEntityDescription *)entity {
   NSEntityDescription *check;

   for(check=self; check!=nil; check=[check superentity])
    if(check==entity)
     return YES;

   return NO;
}


-(NSDictionary *)_propertiesIncludingInherited {
   NSMutableDictionary *result=[NSMutableDictionary dictionary];
   NSMutableArray      *chain=[NSMutableArray array];
   NSEntityDescription *check;

   for(check=self; check!=nil; check=[check superentity])
    [chain insertObject:check atIndex:0];

   for(check in chain)
    [result addEntriesFromDictionary:check->_properties];

   return result;
}


-(NSDictionary *)subentitiesByName {
   if(_subentities==nil)
    return [NSDictionary dictionary];

   return _subentities;
}


-(NSDictionary *)attributesByName {
   NSMutableDictionary *result=[NSMutableDictionary dictionary];
   
   for(NSPropertyDescription *check in [[self _propertiesIncludingInherited] allValues]){
    if([check isKindOfClass:[NSAttributeDescription class]]){
     [result setObject:check forKey:[check name]];
    }
   }
      
   return result;
}


-(NSDictionary *)propertiesByName {
   return [self _propertiesIncludingInherited];
}


-(NSDictionary *)relationshipsByName {
   NSMutableDictionary *result=[NSMutableDictionary dictionary];
   
   for(NSPropertyDescription *check in [[self _propertiesIncludingInherited] allValues]){
    if([check isKindOfClass:[NSRelationshipDescription class]])
     [result setObject:check forKey:[check name]];
   }
      
   return result;
}


-(NSData *)versionHash {
   NSMutableString *canonical=[NSMutableString string];
   char buffer[128];
   const char *entityName=[[self name] UTF8String];

   snprintf(buffer,sizeof(buffer),"%s|%d|",entityName?entityName:"",[self isAbstract]);
   [canonical appendString:[NSString stringWithUTF8String:buffer]];

   NSArray *properties=[[[self propertiesByName] allValues] sortedArrayUsingFunction:F27CompareProperties context:NULL];

   for(NSPropertyDescription *property in properties){
    [canonical appendFormat:@"%@:%@:%d:%d;",[property name],NSStringFromClass([property class]),[property isOptional],[property isTransient]];

    if([property isKindOfClass:[NSAttributeDescription class]])
     [canonical appendFormat:@"t%lu:p%d:e%d;",(unsigned long)[(NSAttributeDescription *)property attributeType],[(NSAttributeDescription *)property preservesValueInHistoryOnDeletion],[(NSAttributeDescription *)property allowsExternalBinaryDataStorage]];
    else if([property isKindOfClass:[NSRelationshipDescription class]]){
     NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;

     [canonical appendFormat:@"d%@;i%@;%lu;%lu;%lu;%d;",[[relationship destinationEntity] name],[[relationship inverseRelationship] name],
      (unsigned long)[relationship minCount],(unsigned long)[relationship maxCount],(unsigned long)[relationship deleteRule],[relationship isOrdered]];
    }
   }

   if(_versionHashModifier!=nil)
    [canonical appendFormat:@"m%@;",_versionHashModifier];

   unsigned char digest[32];
   const char *bytes=[canonical UTF8String];
   uint64_t base=F27FNV1a(bytes);

   for(int i=0;i<4;i++){
    uint64_t block=F27FNV1a(bytes)^(base+(uint64_t)i*0x9e3779b97f4a7c15ULL);

    block^=block>>33;
    block*=0xff51afd7ed558ccdULL;
    block^=block>>33;
    memcpy(digest+i*8,&block,8);
   }

   return [NSData dataWithBytes:digest length:sizeof(digest)];
}

-(NSString *)versionHashModifier {
   return _versionHashModifier;
}

-(void)setVersionHashModifier:(NSString *)value {
   value=[value copy];
   [_versionHashModifier release];
   _versionHashModifier=value;
}

-(NSArray *)relationshipsWithDestinationEntity:(NSEntityDescription *)entity {
   NSMutableArray *result=[NSMutableArray array];

   for(NSPropertyDescription *check in [[self _propertiesIncludingInherited] allValues]){
    if([check isKindOfClass:[NSRelationshipDescription class]]){
     if([[check destinationEntity] isEqual:entity])
      [result addObject:check];
    }
   }
   
   return result;
}

-(BOOL)_isKindOfEntity:(NSEntityDescription *)other {
   NSEntityDescription *check=self;
   
   for(;check!=nil;check=check->_superentity)
    if(check==other)
     return YES;
   
   return NO;
}

@end

