#import "NSConstantArray.h"
#import <Foundation/NSZone.h>
#import <Foundation/NSException.h>
#import <Foundation/NSEnumerator.h>

struct __NSArray0Struct __NSArray0__struct = { nil };
/* clang's older literal ABI references __NSArray0__ as an `id` whose value is
   the singleton; the newer ABI references __NSArray0__struct directly. */
id __NSArray0__ = nil;

@implementation __NSArray0

+ (void)load {
    __NSArray0__struct.isa = [__NSArray0 class];
    __NSArray0__ = (id)&__NSArray0__struct;
}
- (NSUInteger)count { return 0; }
- (id)objectAtIndex:(NSUInteger)index {
    [NSException raise:NSRangeException format:@"Object at index %lu is out of bounds", (unsigned long)index];
    return nil;
}
- (id)objectAtIndexedSubscript:(NSUInteger)index { return [self objectAtIndex:index]; }
- (void)getObjects:(id *)objects range:(NSRange)range { (void)objects; (void)range; }
- (NSEnumerator *)objectEnumerator { return [[NSArray alloc] initWithObjects:NULL count:0].objectEnumerator; }
- (id)copyWithZone:(NSZone *)zone { (void)zone; return self; }
- (id)mutableCopyWithZone:(NSZone *)zone { (void)zone; return [[NSMutableArray alloc] initWithObjects:NULL count:0]; }
- (id)retain { return self; }
- (oneway void)release {}
- (id)autorelease { return self; }
- (NSUInteger)retainCount { return UINT_MAX; }
- (BOOL)_tryRetain { return YES; }
- (BOOL)_isDeallocating { return NO; }
- (void)dealloc {}

@end

@implementation NSConstantArray

- (NSUInteger)count { return _count; }
- (id)objectAtIndex:(NSUInteger)index {
    if (index >= _count) {
        [NSException raise:NSRangeException format:@"Object at index %lu is out of bounds", (unsigned long)index];
    }
    return _objects[index];
}
- (id)objectAtIndexedSubscript:(NSUInteger)index { return [self objectAtIndex:index]; }
- (void)getObjects:(id *)objects range:(NSRange)range {
    if (range.location + range.length > _count) {
        [NSException raise:NSRangeException format:@"Range {%lu, %lu} out of bounds", (unsigned long)range.location, (unsigned long)range.length];
    }
    for (NSUInteger i = 0; i < range.length; i++) objects[i] = _objects[range.location + i];
}
- (NSEnumerator *)objectEnumerator {
    return [[[NSArray alloc] initWithObjects:_objects count:_count] objectEnumerator];
}
- (id)initWithObjects:(id *)objects count:(NSUInteger)count {
    return [[NSArray alloc] initWithObjects:objects count:count];
}
- (id)init { return [[NSArray alloc] initWithObjects:NULL count:0]; }
- (id)copyWithZone:(NSZone *)zone { (void)zone; return self; }
- (id)mutableCopyWithZone:(NSZone *)zone {
    return [[NSMutableArray allocWithZone:zone] initWithObjects:_objects count:_count];
}
- (id)retain { return self; }
- (oneway void)release {}
- (id)autorelease { return self; }
- (NSUInteger)retainCount { return UINT_MAX; }
- (BOOL)_tryRetain { return YES; }
- (BOOL)_isDeallocating { return NO; }
- (void)dealloc {}

@end
