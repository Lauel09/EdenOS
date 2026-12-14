// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSFetchIndexElementDescription.h>
#import <CoreData/NSFetchIndexDescription.h>
#import <CoreData/NSAttributeDescription.h>
#import <Foundation/NSString.h>
#import <Foundation/NSException.h>
#import <Foundation/NSCoder.h>

@implementation NSFetchIndexElementDescription

- initWithProperty:(NSPropertyDescription *)property collationType:(NSFetchIndexElementType)collationType {
    self=[super init];
    if(self){
        if(collationType==NSFetchIndexElementTypeRTree){
            BOOL valid=NO;

            if([property isKindOfClass:[NSAttributeDescription class]]){
                NSAttributeType type=[(NSAttributeDescription *)property attributeType];

                valid=(type==NSInteger16AttributeType || type==NSInteger32AttributeType || type==NSFloatAttributeType);
            }
            if(!valid)
                [NSException raise:NSInvalidArgumentException format:@"Invalid collation type (rtree indexes can only be created for floats or integers < 32 bit)"];
        }
        _property=[property retain];
        _propertyName=[[property name] copy];
        _collationType=collationType;
        _ascending=YES;
    }
    return self;
}

- initWithCoder:(NSCoder *)coder {
    self=[super init];
    if(self){
        _propertyName=[[coder decodeObjectForKey:@"NSPropertyName"] copy];
        _collationType=(NSFetchIndexElementType)[coder decodeIntForKey:@"NSFetchIndexElementType"];
        _ascending=[coder decodeBoolForKey:@"NSAscending"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_propertyName forKey:@"NSPropertyName"];
    [coder encodeInt:_collationType forKey:@"NSFetchIndexElementType"];
    [coder encodeBool:_ascending forKey:@"NSAscending"];
    if(_indexDescription!=nil)
        [coder encodeObject:_indexDescription forKey:@"NSFetchIndexDescription"];
}

- (id)copyWithZone:(NSZone *)zone {
    NSFetchIndexElementDescription *copy=[[[self class] allocWithZone:zone] init];

    copy->_property=[_property retain];
    copy->_propertyName=[_propertyName copy];
    copy->_collationType=_collationType;
    copy->_ascending=_ascending;
    return copy;
}

- (void)dealloc {
    [_property release];
    [_propertyName release];
    [super dealloc];
}

- (NSPropertyDescription *)property {
    return _property;
}

- (NSString *)propertyName {
    return _propertyName;
}

- (NSFetchIndexElementType)collationType {
    return _collationType;
}

- (void)setCollationType:(NSFetchIndexElementType)value {
    _collationType=value;
}

- (BOOL)isAscending {
    return _ascending;
}

- (void)setAscending:(BOOL)value {
    _ascending=value;
}

- (NSFetchIndexDescription *)indexDescription {
    return _indexDescription;
}

- (void)_setIndexDescription:(NSFetchIndexDescription *)value {
    _indexDescription=value;
}

- (void)_setProperty:(NSPropertyDescription *)value {
    value=[value retain];
    [_property release];
    _property=value;
    [_propertyName release];
    _propertyName=[[value name] copy];
}

@end
