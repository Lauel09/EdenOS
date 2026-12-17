/* SPDX-License-Identifier: MPL-2.0 */
/* NSPointerArray: an array of void * that may hold NULLs, backed by
   NSPointerFunctions. Weak slots keep their values zeroing. */

#import <Foundation/NSPointerArray.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSException.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSSet.h>
#import <objc/runtime.h>
#import <stdlib.h>
#import <string.h>

@implementation NSPointerArray {
    NSPointerFunctions *_functions;
    void **_items;
    NSUInteger _count;
    NSUInteger _capacity;
    BOOL _weak;
    NSUInteger _numSlots;
}

- (instancetype)initWithOptions:(NSPointerFunctionsOptions)options {
    return [self initWithPointerFunctions:[NSPointerFunctions pointerFunctionsWithOptions:options]];
}

- (instancetype)initWithPointerFunctions:(NSPointerFunctions *)functions {
    self = [super init];
    if (self != nil) {
        _functions = [functions copy];
        _weak = [_functions usesWeakReadAndWriteBarriers];
    }
    return self;
}

+ (NSPointerArray *)pointerArrayWithOptions:(NSPointerFunctionsOptions)options {
    return [[[self alloc] initWithOptions:options] autorelease];
}

+ (NSPointerArray *)pointerArrayWithPointerFunctions:(NSPointerFunctions *)functions {
    return [[[self alloc] initWithPointerFunctions:functions] autorelease];
}

+ (NSPointerArray *)strongObjectsPointerArray {
    return [self pointerArrayWithOptions:NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPersonality];
}

+ (NSPointerArray *)weakObjectsPointerArray {
    return [self pointerArrayWithOptions:NSPointerFunctionsWeakMemory | NSPointerFunctionsObjectPersonality];
}

- (NSPointerFunctions *)pointerFunctions {
    return _functions;
}

- (void)dealloc {
    for (NSUInteger i = 0; i < _count; i++)
        [self f37_clear:i];
    free(_items);
    [_functions release];
    [super dealloc];
}

- (void)f37_reserve:(NSUInteger)capacity {
    if (capacity <= _capacity)
        return;
    NSUInteger newCapacity = _capacity != 0 ? _capacity : 4;
    while (newCapacity < capacity)
        newCapacity *= 2;
    void **items = calloc(newCapacity, sizeof(void *));
    for (NSUInteger i = 0; i < _count; i++) {
        if (_weak) {
            id value = objc_loadWeak((id *)&_items[i]);
            objc_storeWeak((id *)&items[i], value);
            objc_storeWeak((id *)&_items[i], nil);
        } else {
            items[i] = _items[i];
        }
    }
    free(_items);
    _items = items;
    _capacity = newCapacity;
}

- (void)f37_store:(void *)item at:(NSUInteger)index {
    if (_weak) {
        objc_storeWeak((id *)&_items[index], (id)item);
        return;
    }
    void *(*acquire)(const void *, NSUInteger (*)(const void *), BOOL) = [_functions acquireFunction];
    _items[index] = acquire != NULL ? acquire(item, [_functions sizeFunction], NO) : item;
}

- (void)f37_clear:(NSUInteger)index {
    if (_weak) {
        objc_storeWeak((id *)&_items[index], nil);
        return;
    }
    void (*relinquish)(const void *, NSUInteger (*)(const void *)) = [_functions relinquishFunction];
    if (relinquish != NULL && _items[index] != NULL)
        relinquish(_items[index], [_functions sizeFunction]);
    _items[index] = NULL;
}

- (void *)f37_load:(NSUInteger)index {
    if (_weak)
        return objc_loadWeak((id *)&_items[index]);
    return _items[index];
}

- (void *)pointerAtIndex:(NSUInteger)index {
    if (index >= _count)
        [NSException raise:NSRangeException
                    format:@"*** -[%@ pointerAtIndex:]: attempt to access pointer at index %lu beyond bounds %lu",
                           [self class], (unsigned long)index, (unsigned long)_count];
    return [self f37_load:index];
}

- (void)addPointer:(void *)pointer {
    [self f37_reserve:_count + 1];
    [self f37_store:pointer at:_count];
    _count++;
    if (_numSlots < _count)
        _numSlots = _count;
}

- (void)removePointerAtIndex:(NSUInteger)index {
    if (index >= _count)
        [NSException raise:NSRangeException
                    format:@"*** -[%@ removePointerAtIndex:]: attempt to remove pointer at index %lu beyond bounds %lu",
                           [self class], (unsigned long)index, (unsigned long)_count];
    [self f37_clear:index];
    if (_weak) {
        for (NSUInteger i = index; i + 1 < _count; i++) {
            id value = objc_loadWeak((id *)&_items[i + 1]);
            objc_storeWeak((id *)&_items[i], value);
            objc_storeWeak((id *)&_items[i + 1], nil);
        }
    } else {
        memmove(&_items[index], &_items[index + 1], (_count - index - 1) * sizeof(void *));
        _items[_count - 1] = NULL;
    }
    _count--;
    if (index < _numSlots)
        _numSlots--;
}

- (void)insertPointer:(void *)item atIndex:(NSUInteger)index {
    if (index > _count)
        [NSException raise:NSRangeException
                    format:@"*** -[%@ insertPointer:atIndex:]: attempt to insert pointer at index %lu beyond bounds %lu",
                           [self class], (unsigned long)index, (unsigned long)_count];
    [self f37_reserve:_count + 1];
    if (_weak) {
        for (NSUInteger i = _count; i > index; i--) {
            id value = objc_loadWeak((id *)&_items[i - 1]);
            objc_storeWeak((id *)&_items[i], value);
            objc_storeWeak((id *)&_items[i - 1], nil);
        }
    } else {
        memmove(&_items[index + 1], &_items[index], (_count - index) * sizeof(void *));
        _items[index] = NULL;
    }
    _count++;
    if (_numSlots < _count)
        _numSlots++;
    [self f37_store:item at:index];
}

- (void)replacePointerAtIndex:(NSUInteger)index withPointer:(void *)item {
    if (index >= _count)
        [NSException raise:NSInvalidArgumentException
                    format:@"*** -[%@ replacePointerAtIndex:withPointer:]: attempt to replace pointer at index %lu beyond bounds %lu",
                           [self class], (unsigned long)index, (unsigned long)_count];
    [self f37_clear:index];
    [self f37_store:item at:index];
}

- (void)compact {
    /* Host: only slots materialized by add/insert/remove compact; nulls that
       are padding from -setCount: stay (host probe: tools/tests/F167-probe). */
    for (NSUInteger i = 0; i < _numSlots; i++) {
        if ([self f37_load:i] == NULL) {
            [self removePointerAtIndex:i];
            i--;
        }
    }
}

- (NSUInteger)count {
    return _count;
}

- (void)setCount:(NSUInteger)count {
    if (count > _count) {
        [self f37_reserve:count];
        for (NSUInteger i = _count; i < count; i++)
            _items[i] = NULL;
    } else {
        for (NSUInteger i = count; i < _count; i++)
            [self f37_clear:i];
        if (_numSlots > count)
            _numSlots = count;
    }
    _count = count;
}

- (NSArray *)allObjects {
    NSMutableArray *result = [NSMutableArray arrayWithCapacity:_count];
    for (NSUInteger i = 0; i < _count; i++) {
        id object = (id)[self f37_load:i];
        if (object != nil)
            [result addObject:object];
    }
    return result;
}

- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state
                                 objects:(id *)buffer
                                   count:(NSUInteger)length {
    if (state->state >= _count)
        return 0;
    NSUInteger n = 0;
    while (state->state < _count && n < length)
        buffer[n++] = (id)[self f37_load:state->state++];
    state->itemsPtr = buffer;
    state->mutationsPtr = (unsigned long *)&_count;
    return n;
}

- (id)copyWithZone:(NSZone *)zone {
    NSPointerArray *copy = [[NSPointerArray allocWithZone:zone] initWithPointerFunctions:_functions];
    for (NSUInteger i = 0; i < _count; i++)
        [copy addPointer:[self f37_load:i]];
    return copy;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:_count forKey:@"NSCount"];
    for (NSUInteger i = 0; i < _count; i++)
        [coder encodeObject:(id)[self f37_load:i]
                     forKey:[NSString stringWithFormat:@"NS.object.%lu", (unsigned long)i]];
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [self initWithPointerFunctions:
        [NSPointerFunctions pointerFunctionsWithOptions:
            NSPointerFunctionsStrongMemory | NSPointerFunctionsObjectPersonality]];
    if (self != nil) {
        NSUInteger count = [coder decodeIntegerForKey:@"NSCount"];
        for (NSUInteger i = 0; i < count; i++) {
            id object = [coder decodeObjectOfClasses:[NSSet setWithObject:[NSObject class]]
                                             forKey:[NSString stringWithFormat:@"NS.object.%lu", (unsigned long)i]];
            [self addPointer:object];
        }
    }
    return self;
}

@end
