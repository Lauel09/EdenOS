/* SPDX-License-Identifier: MPL-2.0 */
#import "NSIBUserDefinedRuntimeAttributesConnector.h"
#import <Foundation/NSKeyValueCoding.h>

@implementation NSIBUserDefinedRuntimeAttributesConnector

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil && [coder allowsKeyedCoding]) {
        _object = [[coder decodeObjectForKey:@"NSObject"] retain];
        _keyPaths = [[coder decodeObjectForKey:@"NSKeyPaths"] retain];
        _values = [[coder decodeObjectForKey:@"NSValues"] retain];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeObject:_object forKey:@"NSObject"];
        [coder encodeObject:_keyPaths forKey:@"NSKeyPaths"];
        [coder encodeObject:_values forKey:@"NSValues"];
    }
}

- (void)dealloc {
    [_object release];
    [_keyPaths release];
    [_values release];
    [super dealloc];
}

- (id)object {
    return _object;
}

- (void)setObject:(id)object {
    if (_object != object) {
        [_object release];
        _object = [object retain];
    }
}

- (NSArray *)keyPaths {
    return _keyPaths;
}

- (void)setKeyPaths:(NSArray *)keyPaths {
    if (_keyPaths != keyPaths) {
        [_keyPaths release];
        _keyPaths = [keyPaths retain];
    }
}

- (NSArray *)values {
    return _values;
}

- (void)setValues:(NSArray *)values {
    if (_values != values) {
        [_values release];
        _values = [values retain];
    }
}

- (void)replaceObject:(id)oldObject withObject:(id)newObject {
    if (_object == oldObject) {
        [self setObject:newObject];
    }
}

- (void)establishConnection {
    if (_object == nil || _keyPaths == nil || _values == nil) {
        return;
    }

    NSUInteger count = [_keyPaths count];
    NSUInteger valuesCount = [_values count];
    if (valuesCount < count) {
        count = valuesCount;
    }

    for (NSUInteger i = 0; i < count; i++) {
        id keyPath = [_keyPaths objectAtIndex:i];
        id value = [_values objectAtIndex:i];
        if ([keyPath isKindOfClass:[NSString class]] && [(NSString *)keyPath length] > 0) {
            [_object setValue:value forKeyPath:(NSString *)keyPath];
        }
    }
}

@end
