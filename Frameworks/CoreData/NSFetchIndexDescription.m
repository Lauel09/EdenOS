// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSFetchIndexDescription.h>
#import <CoreData/NSFetchIndexElementDescription.h>
#import <CoreData/NSEntityDescription.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSString.h>
#import <Foundation/NSPredicate.h>
#import <Foundation/NSCoder.h>

@implementation NSFetchIndexDescription

- initWithName:(NSString *)name elements:(NSArray *)elements {
    self=[super init];
    if(self){
        _name=[name copy];
        [self setElements:elements];
    }
    return self;
}

- initWithCoder:(NSCoder *)coder {
    self=[super init];
    if(self){
        _name=[[coder decodeObjectForKey:@"NSIndexName"] copy];
        _partialIndexPredicate=[[coder decodeObjectForKey:@"NSPartialIndexPredicate"] retain];
        [self setElements:[coder decodeObjectForKey:@"NSIndexElements"]];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_name forKey:@"NSIndexName"];
    [coder encodeObject:_elements forKey:@"NSIndexElements"];
    [coder encodeObject:_partialIndexPredicate forKey:@"NSPartialIndexPredicate"];
    if(_entity!=nil)
        [coder encodeObject:_entity forKey:@"NSEntity"];
}

- (id)copyWithZone:(NSZone *)zone {
    NSFetchIndexDescription *copy=[[[self class] allocWithZone:zone] initWithName:_name elements:nil];

    [copy->_partialIndexPredicate release];
    copy->_partialIndexPredicate=[_partialIndexPredicate copy];

    NSMutableArray *elements=[[NSMutableArray alloc] init];
    for(NSFetchIndexElementDescription *element in _elements){
        NSFetchIndexElementDescription *elementCopy=[element copy];

        [elementCopy _setIndexDescription:copy];
        [elements addObject:elementCopy];
        [elementCopy release];
    }
    [copy->_elements release];
    copy->_elements=elements;
    return copy;
}

- (void)dealloc {
    [_name release];
    [_elements release];
    [_partialIndexPredicate release];
    [super dealloc];
}

- (NSString *)name {
    return _name;
}

- (void)setName:(NSString *)value {
    value=[value copy];
    [_name release];
    _name=value;
}

- (NSArray *)elements {
    return _elements;
}

- (void)setElements:(NSArray *)value {
    value=[value copy];
    [_elements release];
    _elements=value;
    for(NSFetchIndexElementDescription *element in _elements)
        [element _setIndexDescription:self];
}

- (NSEntityDescription *)entity {
    return _entity;
}

- (void)_setEntity:(NSEntityDescription *)value {
    _entity=value;
    for(NSFetchIndexElementDescription *element in _elements)
        [element _setProperty:[[value propertiesByName] objectForKey:[element propertyName]]];
}

- (NSPredicate *)partialIndexPredicate {
    return _partialIndexPredicate;
}

- (void)setPartialIndexPredicate:(NSPredicate *)value {
    value=[value copy];
    [_partialIndexPredicate release];
    _partialIndexPredicate=value;
}

@end
