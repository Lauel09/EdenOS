/* Copyright (c) 2008 Dan Knapp

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <CoreData/NSAttributeDescription.h>
#import <CoreData/NSEntityDescription.h>
#import <Foundation/NSKeyedUnarchiver.h>
#include <string.h>
#include <stdint.h>

@implementation NSAttributeDescription

-init {
   self=[super init];
   _attributeType=NSUndefinedAttributeType;
   return self;
}

-initWithCoder:(NSCoder *)coder {
   if(![coder allowsKeyedCoding])
    [NSException raise: NSInvalidArgumentException format: @"%@ can not initWithCoder:%@", [self class], [coder class]];

   [super initWithCoder:coder];

   _attributeType = [coder decodeIntForKey: @"NSAttributeType"];
   _valueClassName= [[coder decodeObjectForKey: @"NSAttributeValueClassName"] retain];
   _defaultValue = [[coder decodeObjectForKey: @"NSDefaultValue"] retain];
   _valueTransformerName= [[coder decodeObjectForKey: @"NSValueTransformerName"] retain];
   if(_valueTransformerName!=nil)
    NSLog(@"UNIMPLEMENTED _valueTransformerName=%@",_valueTransformerName);
    
   return self;
}


-copyWithZone: (NSZone *) zone {
   return [self retain];
}


-(void)dealloc {
   [_valueClassName release];
   [_defaultValue release];
   [_valueTransformerName release];
   [super dealloc];
}


- (NSString *) description {
    return [NSString stringWithFormat: @"<NSAttributeDescription: %@ %@>",_valueClassName, _propertyName];
}


- (NSString *) attributeValueClassName {
    if(_valueClassName!=nil)
     return _valueClassName;
    switch(_attributeType){
     case NSInteger16AttributeType:
     case NSInteger32AttributeType:
     case NSInteger64AttributeType:
     case NSDoubleAttributeType:
     case NSFloatAttributeType:
     case NSBooleanAttributeType: return @"NSNumber";
     case NSStringAttributeType: return @"NSString";
     case NSDateAttributeType: return @"NSDate";
     case NSBinaryDataAttributeType: return @"NSData";
     case NSDecimalAttributeType: return @"NSDecimalNumber";
     case NSUUIDAttributeType: return @"NSUUID";
     case NSURIAttributeType: return @"NSURL";
     default: return nil;
    }
}

- (void) setAttributeValueClassName:(NSString *)value {
    if([_entity _hasBeenInstantiated]) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    value=[value copy];
    [_valueClassName release];
    _valueClassName=value;
}

- (NSData *) versionHash {
    NSMutableString *canonical=[NSMutableString stringWithFormat:@"%@:%lu:%d:%d:%d:%d;", _propertyName, (unsigned long)_attributeType, [self isOptional], [self isTransient], _preservesValueInHistoryOnDeletion, _allowsExternalBinaryDataStorage];
    const char *bytes=[canonical UTF8String];
    uint64_t hash=1469598103934665603ULL;
    for(const char *p=bytes; p!=NULL && *p; p++){
     hash^=(unsigned char)*p;
     hash*=1099511628211ULL;
    }
    unsigned char digest[32];
    uint64_t base=hash;
    for(int i=0;i<4;i++){
     uint64_t block=hash^(base+(uint64_t)i*0x9e3779b97f4a7c15ULL);
     block^=block>>33;
     block*=0xff51afd7ed558ccdULL;
     block^=block>>33;
     memcpy(digest+i*8,&block,8);
    }
    return [NSData dataWithBytes:digest length:sizeof(digest)];
}

- (NSString *) valueTransformerName {
    return _valueTransformerName;
}

- (void) setValueTransformerName:(NSString *)value {
    if([_entity _hasBeenInstantiated]) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    value=[value copy];
    [_valueTransformerName release];
    _valueTransformerName=value;
}

- (BOOL) preservesValueInHistoryOnDeletion {
    return _preservesValueInHistoryOnDeletion;
}

- (void) setPreservesValueInHistoryOnDeletion:(BOOL)value {
    if([_entity _hasBeenInstantiated]) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    _preservesValueInHistoryOnDeletion=value;
}

- (BOOL) allowsExternalBinaryDataStorage {
    return _allowsExternalBinaryDataStorage;
}

- (void) setAllowsExternalBinaryDataStorage:(BOOL)value {
    if([_entity _hasBeenInstantiated]) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    _allowsExternalBinaryDataStorage=value;
}

- (BOOL) allowsCloudEncryption {
    return _allowsCloudEncryption;
}

- (void) setAllowsCloudEncryption:(BOOL)value {
    if([_entity _hasBeenInstantiated]) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    _allowsCloudEncryption=value;
}


- (NSAttributeType) attributeType {
    return _attributeType;
}


- (id) defaultValue {
    return _defaultValue;
}


- (void) setAttributeType: (NSAttributeType) value {
    if([_entity _hasBeenInstantiated]) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    
    _attributeType = value;
}


- (void) setDefaultValue: (id) value {
    if([_entity _hasBeenInstantiated]) {
	NSLog(@"Attempt to modify entity after instantiating it.");
	return;
    }
    
    value=[value retain];
    [_defaultValue release];
    _defaultValue=value;
}

@end

