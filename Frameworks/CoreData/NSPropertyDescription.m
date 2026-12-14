/* Copyright (c) 2008 Dan Knapp

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <CoreData/NSPropertyDescription.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSCoder.h>

@implementation NSPropertyDescription

-init {
   _isOptional=YES;
   return self;
}

-(void)_setEntity:(NSEntityDescription *)entity {
   _entity=entity;
}

-initWithCoder:(NSCoder *)coder {
   if(![coder allowsKeyedCoding])
    [NSException raise: NSInvalidArgumentException format: @"%@ can not initWithCoder:%@", [self class], [coder class]];

   _entity=[coder decodeObjectForKey: @"NSEntity"];
   _propertyName=[[coder decodeObjectForKey: @"NSPropertyName"] copy];
   
   return self;
}


- (void) encodeWithCoder: (NSCoder *) coder {
    NSInvalidAbstractInvocation();
}


- (BOOL) isEqual: (id) object {
    if(![object isKindOfClass: [NSPropertyDescription class]])
	return NO;
    NSPropertyDescription *property = (NSPropertyDescription *) object;
    if((_entity == [property entity]) &&
       [_propertyName isEqualToString: [property name]])
	return YES;
    else
	return NO;
}


- (id) copyWithZone: (NSZone *) zone {
    return [self retain];
}


- (void) dealloc {
    [_propertyName release];
    [_renamingIdentifier release];
    [_userInfo release];
    [_validationPredicates release];
    [_validationWarnings release];
    [super dealloc];
}


- (NSEntityDescription *) entity {
    return _entity;
}


- (NSString *) name {
    return _propertyName;
}


- (BOOL) isOptional {
    return _isOptional;
}


- (BOOL) isTransient {
    return _isTransient;
}


- (NSDictionary *) userInfo {
    return _userInfo;
}


- (NSArray *) validationPredicates {
    return _validationPredicates;
}


- (NSArray *) validationWarnings {
    return _validationWarnings;
}


- (NSString *) renamingIdentifier {
    return _renamingIdentifier != nil ? _renamingIdentifier : _propertyName;
}

- (void) setRenamingIdentifier: (NSString *) value {
    value=[value copy];
    [_renamingIdentifier release];
    _renamingIdentifier=value;
}

- (void) setName: (NSString *) value {
    value=[value copy];
    [_propertyName release];
    _propertyName=value;
}


- (void) setOptional: (BOOL) value {
    _isOptional=value;
}


- (void) setTransient: (BOOL) value {
    _isTransient=value;
}


- (void) setUserInfo: (NSDictionary *) value {
    value=[value copy];
    [_userInfo release];
    _userInfo=value;
}


- (void) setValidationPredicates: (NSArray *) predicates
	  withValidationWarnings: (NSArray *) warnings
{
    predicates=[predicates copy];
    warnings=[warnings copy];
    [_validationPredicates release];
    [_validationWarnings release];
    _validationPredicates=predicates;
    _validationWarnings=warnings;
}


@end
