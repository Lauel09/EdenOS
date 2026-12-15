/* ravynOS NSOrderedSet/NSMutableOrderedSet, clean-room from the public
   Foundation/NSOrderedSet.h interface and host behaviour probes. */
#import <Foundation/NSOrderedSet.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSIndexSet.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSZone.h>
#include <stdlib.h>
#include <stdarg.h>

@interface _NSOrderedSetEnumerator : NSEnumerator {
    NSArray *_array;
    NSUInteger _index;
    BOOL _reverse;
}
- (instancetype)initWithArray:(NSArray *)array reverse:(BOOL)reverse;
@end

@implementation _NSOrderedSetEnumerator
- (instancetype)initWithArray:(NSArray *)array reverse:(BOOL)reverse {
    self = [super init];
    if (self) {
        _array = [array retain];
        _reverse = reverse;
        _index = reverse ? [array count] : 0;
    }
    return self;
}
- (void)dealloc {
    [_array release];
    [super dealloc];
}
- (id)nextObject {
    if (_reverse) {
        if (_index == 0) return nil;
        return [_array objectAtIndex:--_index];
    }
    if (_index >= [_array count]) return nil;
    return [_array objectAtIndex:_index++];
}
@end

@implementation NSOrderedSet

+ (instancetype)orderedSet {
    return [[[self alloc] init] autorelease];
}
+ (instancetype)orderedSetWithObject:(id)object {
    return [[[self alloc] initWithObjects:&object count:1] autorelease];
}
+ (instancetype)orderedSetWithObjects:(const id [])objects count:(NSUInteger)cnt {
    return [[[self alloc] initWithObjects:objects count:cnt] autorelease];
}
+ (instancetype)orderedSetWithObjects:(id)firstObj, ... {
    va_list args;
    va_start(args, firstObj);
    NSMutableArray *tmp = [NSMutableArray array];
    id obj = firstObj;
    while (obj != nil) {
        if (![tmp containsObject:obj]) [tmp addObject:obj];
        obj = va_arg(args, id);
    }
    va_end(args);
    return [[[self alloc] initWithArray:tmp] autorelease];
}
+ (instancetype)orderedSetWithOrderedSet:(NSOrderedSet *)set {
    return [[[self alloc] initWithOrderedSet:set] autorelease];
}
+ (instancetype)orderedSetWithArray:(NSArray *)array {
    return [[[self alloc] initWithArray:array] autorelease];
}
+ (instancetype)orderedSetWithSet:(NSSet *)set {
    return [[[self alloc] initWithSet:set] autorelease];
}
+ (instancetype)orderedSetWithOrderedSet:(NSOrderedSet *)set range:(NSRange)range copyItems:(BOOL)flag {
    return [[[self alloc] initWithOrderedSet:set range:range copyItems:flag] autorelease];
}
+ (instancetype)orderedSetWithArray:(NSArray *)array range:(NSRange)range copyItems:(BOOL)flag {
    return [[[self alloc] initWithArray:array range:range copyItems:flag] autorelease];
}
+ (instancetype)orderedSetWithSet:(NSSet *)set copyItems:(BOOL)flag {
    return [[[self alloc] initWithSet:set copyItems:flag] autorelease];
}

- (instancetype)init {
    self = [super init];
    if (self) _objects = [[NSMutableArray alloc] init];
    return self;
}
- (instancetype)initWithObjects:(const id [])objects count:(NSUInteger)cnt {
    self = [self init];
    if (self) {
        for (NSUInteger i = 0; i < cnt; i++) {
            if (objects[i] != nil && ![_objects containsObject:objects[i]])
                [_objects addObject:objects[i]];
        }
    }
    return self;
}
- (instancetype)initWithObject:(id)object {
    return [self initWithObjects:&object count:1];
}
- (instancetype)initWithObjects:(id)firstObj, ... {
    self = [self init];
    if (self) {
        va_list args;
        va_start(args, firstObj);
        id obj = firstObj;
        while (obj != nil) {
            if (![_objects containsObject:obj]) [_objects addObject:obj];
            obj = va_arg(args, id);
        }
        va_end(args);
    }
    return self;
}
- (instancetype)initWithOrderedSet:(NSOrderedSet *)set {
    return [self initWithArray:[set array]];
}
- (instancetype)initWithArray:(NSArray *)array {
    self = [self init];
    if (self) {
        for (id o in array)
            if (![_objects containsObject:o]) [_objects addObject:o];
    }
    return self;
}
- (instancetype)initWithSet:(NSSet *)set {
    return [self initWithArray:[set allObjects]];
}
- (instancetype)initWithArray:(NSArray *)array copyItems:(BOOL)flag {
    if (!flag) return [self initWithArray:array];
    NSMutableArray *copies = [NSMutableArray arrayWithCapacity:[array count]];
    for (id o in array) {
        id c = [o copyWithZone:NULL];
        [copies addObject:c];
        [c release];
    }
    return [self initWithArray:copies];
}
- (instancetype)initWithArray:(NSArray *)array range:(NSRange)range copyItems:(BOOL)flag {
    return [self initWithArray:[array subarrayWithRange:range] copyItems:flag];
}
- (instancetype)initWithOrderedSet:(NSOrderedSet *)set copyItems:(BOOL)flag {
    return [self initWithArray:[set array] copyItems:flag];
}
- (instancetype)initWithOrderedSet:(NSOrderedSet *)set range:(NSRange)range copyItems:(BOOL)flag {
    return [self initWithArray:[[set array] subarrayWithRange:range] copyItems:flag];
}
- (instancetype)initWithSet:(NSSet *)set copyItems:(BOOL)flag {
    return [self initWithArray:[set allObjects] copyItems:flag];
}

- (void)dealloc {
    [_objects release];
    [super dealloc];
}

- (NSUInteger)count { return [_objects count]; }
- (id)objectAtIndex:(NSUInteger)idx { return [_objects objectAtIndex:idx]; }
- (NSUInteger)indexOfObject:(id)object { return [_objects indexOfObject:object]; }
- (BOOL)containsObject:(id)object { return [_objects containsObject:object]; }
- (id)objectAtIndexedSubscript:(NSUInteger)idx { return [_objects objectAtIndex:idx]; }
- (id)firstObject { return [_objects firstObject]; }
- (id)lastObject { return [_objects lastObject]; }

- (void)getObjects:(id [])objects range:(NSRange)range {
    [_objects getObjects:objects range:range];
}
- (NSArray *)objectsAtIndexes:(NSIndexSet *)indexes {
    return [_objects objectsAtIndexes:indexes];
}
- (NSArray *)array { return [NSArray arrayWithArray:_objects]; }
- (NSSet *)set { return [NSSet setWithArray:_objects]; }
- (NSOrderedSet *)reversedOrderedSet {
    NSMutableArray *rev = [NSMutableArray arrayWithCapacity:[_objects count]];
    for (NSUInteger i = [_objects count]; i > 0; i--)
        [rev addObject:[_objects objectAtIndex:i - 1]];
    return [NSOrderedSet orderedSetWithArray:rev];
}

- (NSEnumerator *)objectEnumerator {
    return [[[_NSOrderedSetEnumerator alloc] initWithArray:_objects reverse:NO] autorelease];
}
- (NSEnumerator *)reverseObjectEnumerator {
    return [[[_NSOrderedSetEnumerator alloc] initWithArray:_objects reverse:YES] autorelease];
}

- (BOOL)isEqualToOrderedSet:(NSOrderedSet *)other {
    if (other == self) return YES;
    if ([other count] != [_objects count]) return NO;
    for (NSUInteger i = 0; i < [_objects count]; i++) {
        if (![[_objects objectAtIndex:i] isEqual:[other objectAtIndex:i]]) return NO;
    }
    return YES;
}
- (BOOL)intersectsOrderedSet:(NSOrderedSet *)other {
    for (id o in _objects) if ([other containsObject:o]) return YES;
    return NO;
}
- (BOOL)intersectsSet:(NSSet *)set {
    for (id o in _objects) if ([set containsObject:o]) return YES;
    return NO;
}
- (BOOL)isSubsetOfOrderedSet:(NSOrderedSet *)other {
    for (id o in _objects) if (![other containsObject:o]) return NO;
    return YES;
}
- (BOOL)isSubsetOfSet:(NSSet *)set {
    for (id o in _objects) if (![set containsObject:o]) return NO;
    return YES;
}

- (void)enumerateObjectsUsingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block {
    BOOL stop = NO;
    for (NSUInteger i = 0; i < [_objects count] && !stop; i++)
        block([_objects objectAtIndex:i], i, &stop);
}
- (void)enumerateObjectsWithOptions:(NSEnumerationOptions)opts usingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block {
    BOOL stop = NO;
    if (opts & NSEnumerationReverse) {
        for (NSUInteger i = [_objects count]; i > 0 && !stop; i--)
            block([_objects objectAtIndex:i - 1], i - 1, &stop);
    } else {
        for (NSUInteger i = 0; i < [_objects count] && !stop; i++)
            block([_objects objectAtIndex:i], i, &stop);
    }
}
- (NSUInteger)indexOfObjectPassingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
    BOOL stop = NO;
    for (NSUInteger i = 0; i < [_objects count] && !stop; i++) {
        if (predicate([_objects objectAtIndex:i], i, &stop)) return i;
    }
    return NSNotFound;
}
- (void)enumerateObjectsAtIndexes:(NSIndexSet *)indexes options:(NSEnumerationOptions)opts usingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block {
    BOOL stop = NO;
    if (opts & NSEnumerationReverse) {
        NSUInteger i = [indexes lastIndex];
        while (i != NSNotFound && !stop) {
            block([_objects objectAtIndex:i], i, &stop);
            i = [indexes indexLessThanIndex:i];
        }
    } else {
        for (NSUInteger i = [indexes firstIndex]; i != NSNotFound && !stop; i = [indexes indexGreaterThanIndex:i])
            block([_objects objectAtIndex:i], i, &stop);
    }
}
- (NSUInteger)indexOfObjectWithOptions:(NSEnumerationOptions)opts passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
    __block NSUInteger result = NSNotFound;
    [self enumerateObjectsWithOptions:opts usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
        if (predicate(obj, idx, stop)) { result = idx; *stop = YES; }
    }];
    return result;
}
- (NSUInteger)indexOfObjectAtIndexes:(NSIndexSet *)indexes options:(NSEnumerationOptions)opts passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
    __block NSUInteger result = NSNotFound;
    [self enumerateObjectsAtIndexes:indexes options:opts usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
        if (predicate(obj, idx, stop)) { result = idx; *stop = YES; }
    }];
    return result;
}
- (NSIndexSet *)indexesOfObjectsWithOptions:(NSEnumerationOptions)opts passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
    NSMutableIndexSet *result = [NSMutableIndexSet indexSet];
    [self enumerateObjectsWithOptions:opts usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
        if (predicate(obj, idx, stop)) [result addIndex:idx];
    }];
    return result;
}
- (NSIndexSet *)indexesOfObjectsPassingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
    return [self indexesOfObjectsWithOptions:0 passingTest:predicate];
}
- (NSIndexSet *)indexesOfObjectsAtIndexes:(NSIndexSet *)indexes options:(NSEnumerationOptions)opts passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
    NSMutableIndexSet *result = [NSMutableIndexSet indexSet];
    [self enumerateObjectsAtIndexes:indexes options:opts usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
        if (predicate(obj, idx, stop)) [result addIndex:idx];
    }];
    return result;
}
- (NSArray *)sortedArrayUsingDescriptors:(NSArray *)descriptors {
    return [_objects sortedArrayUsingDescriptors:descriptors];
}

- (NSArray *)sortedArrayUsingComparator:(NSComparator)cmptr {
    return [self sortedArrayWithOptions:0 usingComparator:cmptr];
}
- (NSArray *)sortedArrayWithOptions:(NSSortOptions)opts usingComparator:(NSComparator)cmptr {
    NSUInteger n = [_objects count];
    id *items = malloc(sizeof(id) * (n ? n : 1));
    for (NSUInteger i = 0; i < n; i++) items[i] = [_objects objectAtIndex:i];
    for (NSUInteger i = 1; i < n; i++) {
        id v = items[i];
        NSUInteger j = i;
        while (j > 0 && cmptr(items[j - 1], v) == NSOrderedDescending) {
            items[j] = items[j - 1];
            j--;
        }
        items[j] = v;
    }
    NSArray *result = [NSArray arrayWithObjects:items count:n];
    free(items);
    return result;
}

- (NSUInteger)indexOfObject:(id)object inSortedRange:(NSRange)range options:(NSBinarySearchingOptions)opts usingComparator:(NSComparator)cmp {
    NSUInteger lo = range.location, hi = range.location + range.length;
    NSUInteger found = NSNotFound;
    while (lo < hi) {
        NSUInteger mid = lo + (hi - lo) / 2;
        NSComparisonResult r = cmp([_objects objectAtIndex:mid], object);
        if (r == NSOrderedSame) {
            found = mid;
            if (opts & NSBinarySearchingLastEqual) lo = mid + 1;
            else hi = mid;
        } else if (r == NSOrderedAscending) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (found == NSNotFound && (opts & NSBinarySearchingInsertionIndex)) return lo;
    if (found != NSNotFound && (opts & NSBinarySearchingFirstEqual)) {
        while (found > range.location && cmp([_objects objectAtIndex:found - 1], object) == NSOrderedSame)
            found--;
    }
    return found;
}

- (NSString *)description {
    return [self descriptionWithLocale:nil indent:0];
}
- (NSString *)descriptionWithLocale:(id)locale {
    return [self descriptionWithLocale:locale indent:0];
}
- (NSString *)descriptionWithLocale:(id)locale indent:(NSUInteger)level {
    NSMutableString *s = [NSMutableString stringWithString:@"{(\n"];
    NSUInteger n = [_objects count];
    for (NSUInteger i = 0; i < n; i++) {
        id o = [_objects objectAtIndex:i];
        NSString *d = [o respondsToSelector:@selector(descriptionWithLocale:indent:)]
            ? [o descriptionWithLocale:locale indent:level + 1] : [o description];
        [s appendFormat:@"    %@%@\n", d, i + 1 < n ? @"," : @""];
    }
    [s appendString:@")}"];
    return s;
}

- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state objects:(id *)stackbuf count:(NSUInteger)len {
    NSUInteger n = 0;
    while (state->state < [_objects count] && n < len)
        stackbuf[n++] = [_objects objectAtIndex:state->state++];
    state->itemsPtr = stackbuf;
    state->mutationsPtr = (unsigned long *)&state->extra[0];
    return n;
}

- (id)copyWithZone:(NSZone *)zone {
    return [[NSOrderedSet allocWithZone:zone] initWithOrderedSet:self];
}
- (id)mutableCopyWithZone:(NSZone *)zone {
    return [[NSMutableOrderedSet allocWithZone:zone] initWithOrderedSet:self];
}

+ (BOOL)supportsSecureCoding { return YES; }
- (Class)classForCoder { return [NSOrderedSet class]; }
- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_objects forKey:@"NS.objects"];
}
- (instancetype)initWithCoder:(NSCoder *)coder {
    NSArray *objects = [coder decodeObjectForKey:@"NS.objects"];
    return [self initWithArray:objects ? objects : [NSArray array]];
}

@end

@implementation NSMutableOrderedSet

- (instancetype)initWithCapacity:(NSUInteger)numItems {
    return [self init];
}

- (void)insertObject:(id)object atIndex:(NSUInteger)idx {
    if (object == nil) return;
    NSUInteger existing = [_objects indexOfObject:object];
    if (existing != NSNotFound) {
        if (existing == idx) return;
        [_objects removeObjectAtIndex:existing];
        if (existing < idx) idx--;
    }
    [_objects insertObject:object atIndex:idx];
}
- (void)removeObjectAtIndex:(NSUInteger)idx { [_objects removeObjectAtIndex:idx]; }
- (void)replaceObjectAtIndex:(NSUInteger)idx withObject:(id)object {
    [_objects replaceObjectAtIndex:idx withObject:object];
}
- (void)addObject:(id)object {
    if (object == nil || [_objects containsObject:object]) return;
    [_objects addObject:object];
}
- (void)addObjects:(const id [])objects count:(NSUInteger)count {
    for (NSUInteger i = 0; i < count; i++) [self addObject:objects[i]];
}
- (void)addObjectsFromArray:(NSArray *)array {
    for (id o in array) [self addObject:o];
}
- (void)exchangeObjectAtIndex:(NSUInteger)idx1 withObjectAtIndex:(NSUInteger)idx2 {
    id a = [[_objects objectAtIndex:idx1] retain];
    id b = [[_objects objectAtIndex:idx2] retain];
    [_objects replaceObjectAtIndex:idx1 withObject:b];
    [_objects replaceObjectAtIndex:idx2 withObject:a];
    [a release];
    [b release];
}
- (void)moveObjectsAtIndexes:(NSIndexSet *)indexes toIndex:(NSUInteger)idx {
    NSArray *moved = [_objects objectsAtIndexes:indexes];
    NSMutableArray *rest = [NSMutableArray array];
    for (NSUInteger i = 0; i < [_objects count]; i++) {
        if ([indexes containsIndex:i]) continue;
        [rest addObject:[_objects objectAtIndex:i]];
    }
    NSUInteger at = idx;
    if (at > [rest count]) at = [rest count];
    for (NSUInteger i = 0; i < [moved count]; i++)
        [rest insertObject:[moved objectAtIndex:i] atIndex:at + i];
    [_objects setArray:rest];
}
- (void)insertObjects:(NSArray *)objects atIndexes:(NSIndexSet *)indexes {
    NSUInteger idx = [indexes firstIndex];
    for (id o in objects) {
        [self insertObject:o atIndex:idx];
        idx = [indexes indexGreaterThanIndex:idx];
    }
}
- (void)setObject:(id)obj atIndex:(NSUInteger)idx {
    [_objects replaceObjectAtIndex:idx withObject:obj];
}
- (void)removeObjectsInRange:(NSRange)range {
    [_objects removeObjectsInRange:range];
}
- (void)removeObjectsAtIndexes:(NSIndexSet *)indexes {
    NSUInteger i = [indexes lastIndex];
    while (i != NSNotFound) {
        [_objects removeObjectAtIndex:i];
        i = [indexes indexLessThanIndex:i];
    }
}
- (void)removeAllObjects { [_objects removeAllObjects]; }
- (void)intersectOrderedSet:(NSOrderedSet *)other {
    for (NSUInteger i = [_objects count]; i > 0; i--) {
        if (![other containsObject:[_objects objectAtIndex:i - 1]])
            [_objects removeObjectAtIndex:i - 1];
    }
}
- (void)minusOrderedSet:(NSOrderedSet *)other {
    for (NSUInteger i = [_objects count]; i > 0; i--) {
        if ([other containsObject:[_objects objectAtIndex:i - 1]])
            [_objects removeObjectAtIndex:i - 1];
    }
}
- (void)unionOrderedSet:(NSOrderedSet *)other {
    for (id o in other) [self addObject:o];
}
- (void)intersectSet:(NSSet *)other {
    for (NSUInteger i = [_objects count]; i > 0; i--) {
        if (![other containsObject:[_objects objectAtIndex:i - 1]])
            [_objects removeObjectAtIndex:i - 1];
    }
}
- (void)minusSet:(NSSet *)other {
    for (NSUInteger i = [_objects count]; i > 0; i--) {
        if ([other containsObject:[_objects objectAtIndex:i - 1]])
            [_objects removeObjectAtIndex:i - 1];
    }
}
- (void)unionSet:(NSSet *)other {
    for (id o in other) [self addObject:o];
}
+ (instancetype)orderedSetWithCapacity:(NSUInteger)numItems {
    return [[[self alloc] initWithCapacity:numItems] autorelease];
}
- (void)setObject:(id)obj atIndexedSubscript:(NSUInteger)idx {
    if ([_objects indexOfObject:obj] != NSNotFound) return;
    [_objects replaceObjectAtIndex:idx withObject:obj];
}
- (void)removeObject:(id)object {
    [_objects removeObject:object];
}
- (void)removeObjectsInArray:(NSArray *)array {
    for (id o in array) [_objects removeObject:o];
}
- (void)replaceObjectsInRange:(NSRange)range withObjects:(const id [])objects count:(NSUInteger)count {
    [_objects removeObjectsInRange:range];
    NSUInteger at = range.location;
    for (NSUInteger i = 0; i < count; i++) {
        if (objects[i] == nil || [_objects containsObject:objects[i]]) continue;
        [_objects insertObject:objects[i] atIndex:at++];
    }
}
- (void)replaceObjectsAtIndexes:(NSIndexSet *)indexes withObjects:(NSArray *)objects {
    NSUInteger idx = [indexes firstIndex];
    for (NSUInteger i = 0; i < [objects count] && idx != NSNotFound; i++) {
        id o = [objects objectAtIndex:i];
        NSUInteger existing = [_objects indexOfObject:o];
        if (existing != NSNotFound && existing != idx) {
            [_objects removeObjectAtIndex:existing];
            if (existing < idx) idx--;
        }
        [_objects replaceObjectAtIndex:idx withObject:o];
        idx = [indexes indexGreaterThanIndex:idx];
    }
}
- (void)sortRange:(NSRange)range options:(NSSortOptions)opts usingComparator:(NSComparator)cmptr {
    NSUInteger end = range.location + range.length;
    for (NSUInteger i = range.location + 1; i < end; i++) {
        id value = [[_objects objectAtIndex:i] retain];
        NSUInteger j = i;
        while (j > range.location && cmptr([_objects objectAtIndex:j - 1], value) == NSOrderedDescending) {
            [_objects replaceObjectAtIndex:j withObject:[_objects objectAtIndex:j - 1]];
            j--;
        }
        [_objects replaceObjectAtIndex:j withObject:value];
        [value release];
    }
}
- (void)sortWithOptions:(NSSortOptions)opts usingComparator:(NSComparator)cmptr {
    [self sortRange:NSMakeRange(0, [_objects count]) options:opts usingComparator:cmptr];
}
- (void)sortUsingComparator:(NSComparator)cmptr {
    [self sortWithOptions:0 usingComparator:cmptr];
}
- (void)sortUsingDescriptors:(NSArray *)descriptors {
    [_objects setArray:[_objects sortedArrayUsingDescriptors:descriptors]];
}
- (Class)classForCoder { return [NSMutableOrderedSet class]; }

@end
