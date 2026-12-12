#import "NSConstantDictionary.h"
#import <Foundation/NSZone.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSException.h>
#import <Foundation/NSArray.h>

struct __NSDictionary0Struct __NSDictionary0__struct = { nil };
/* See NSConstantArray.m: __NSDictionary0__ is an `id` in the older ABI. */
id __NSDictionary0__ = nil;

@implementation __NSDictionary0

+ (void)load {
    __NSDictionary0__struct.isa = [__NSDictionary0 class];
    __NSDictionary0__ = (id)&__NSDictionary0__struct;
}
- (NSUInteger)count { return 0; }
- (id)objectForKey:(id)key { (void)key; return nil; }
- (id)objectForKeyedSubscript:(id)key { return [self objectForKey:key]; }
- (NSArray *)allKeys { return [[NSArray alloc] initWithObjects:NULL count:0]; }
- (NSArray *)allValues { return [[NSArray alloc] initWithObjects:NULL count:0]; }
- (NSEnumerator *)keyEnumerator { return [[NSArray alloc] initWithObjects:NULL count:0].objectEnumerator; }
- (NSEnumerator *)objectEnumerator { return [[NSArray alloc] initWithObjects:NULL count:0].objectEnumerator; }
- (void)getObjects:(id *)objects andKeys:(id *)keys count:(NSUInteger)count { (void)objects; (void)keys; (void)count; }
- (id)copyWithZone:(NSZone *)zone { (void)zone; return self; }
- (id)mutableCopyWithZone:(NSZone *)zone { (void)zone; return [[NSMutableDictionary alloc] initWithObjects:NULL forKeys:NULL count:0]; }
- (id)retain { return self; }
- (oneway void)release {}
- (id)autorelease { return self; }
- (NSUInteger)retainCount { return UINT_MAX; }
- (BOOL)_tryRetain { return YES; }
- (BOOL)_isDeallocating { return NO; }
- (void)dealloc {}

@end

@implementation NSConstantDictionary

- (NSUInteger)count { return _count; }
- (id)objectForKey:(id)key {
    if (key == nil) {
        [NSException raise:NSInvalidArgumentException format:@"objectForKey: key is nil"];
    }
    for (NSUInteger i = 0; i < _count; i++) {
        if (_keys[i] == key || [_keys[i] isEqual:key]) return _objects[i];
    }
    return nil;
}
- (id)objectForKeyedSubscript:(id)key { return [self objectForKey:key]; }
- (NSArray *)allKeys { return [[NSArray alloc] initWithObjects:_keys count:_count]; }
- (NSArray *)allValues { return [[NSArray alloc] initWithObjects:_objects count:_count]; }
- (NSEnumerator *)keyEnumerator {
    return [[[NSArray alloc] initWithObjects:_keys count:_count] objectEnumerator];
}
- (NSEnumerator *)objectEnumerator {
    return [[[NSArray alloc] initWithObjects:_objects count:_count] objectEnumerator];
}
- (void)getObjects:(id *)objects andKeys:(id *)keys count:(NSUInteger)count {
    NSUInteger n = count < _count ? count : _count;
    for (NSUInteger i = 0; i < n; i++) {
        if (objects) objects[i] = _objects[i];
        if (keys) keys[i] = _keys[i];
    }
}
- (id)initWithObjects:(id *)objects forKeys:(id *)keys count:(NSUInteger)count {
    return [[NSDictionary alloc] initWithObjects:objects forKeys:keys count:count];
}
- (id)init { return [[NSDictionary alloc] initWithObjects:NULL forKeys:NULL count:0]; }
- (id)copyWithZone:(NSZone *)zone { (void)zone; return self; }
- (id)mutableCopyWithZone:(NSZone *)zone {
    return [[NSMutableDictionary allocWithZone:zone] initWithObjects:_objects forKeys:_keys count:_count];
}
- (id)retain { return self; }
- (oneway void)release {}
- (id)autorelease { return self; }
- (NSUInteger)retainCount { return UINT_MAX; }
- (BOOL)_tryRetain { return YES; }
- (BOOL)_isDeallocating { return NO; }
- (void)dealloc {}

@end
