/* ravynOS NSCache, clean-room from the public Foundation/NSCache.h interface
   and host behaviour probes. */
#import <Foundation/NSCache.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSNumber.h>

@implementation NSCache

- (instancetype)init {
    self = [super init];
    if (self) {
        _entries = [[NSMutableArray alloc] init];
        _name = @"";
        _evictsObjectsWithDiscardedContent = YES;
    }
    return self;
}
- (void)dealloc {
    [_entries release];
    [_name release];
    [super dealloc];
}

- (NSString *)name { return _name; }
- (void)setName:(NSString *)name {
    if (_name != name) {
        [_name release];
        _name = [name copy];
    }
}
- (id)delegate { return _delegate; }
- (void)setDelegate:(id)delegate { _delegate = delegate; }
- (NSUInteger)totalCostLimit { return _totalCostLimit; }
- (void)setTotalCostLimit:(NSUInteger)limit { _totalCostLimit = limit; }
- (NSUInteger)countLimit { return _countLimit; }
- (void)setCountLimit:(NSUInteger)limit { _countLimit = limit; }
- (BOOL)evictsObjectsWithDiscardedContent { return _evictsObjectsWithDiscardedContent; }
- (void)setEvictsObjectsWithDiscardedContent:(BOOL)flag { _evictsObjectsWithDiscardedContent = flag; }

static NSUInteger entryCost(NSArray *entry) {
    return [[entry objectAtIndex:2] unsignedIntegerValue];
}

- (void)evictEntryAtIndex:(NSUInteger)idx {
    NSArray *entry = [[_entries objectAtIndex:idx] retain];
    _totalCost -= entryCost(entry);
    [_entries removeObjectAtIndex:idx];
    if ([_delegate respondsToSelector:@selector(cache:willEvictObject:)])
        [_delegate cache:self willEvictObject:[entry objectAtIndex:1]];
    [entry release];
}

- (void)trim {
    while (_countLimit > 0 && [_entries count] > _countLimit) [self evictEntryAtIndex:0];
    while (_totalCostLimit > 0 && _totalCost > _totalCostLimit && [_entries count] > 0)
        [self evictEntryAtIndex:0];
}

- (NSUInteger)indexOfEntryForKey:(id)key {
    for (NSUInteger i = [_entries count]; i > 0; i--) {
        if ([[[_entries objectAtIndex:i - 1] objectAtIndex:0] isEqual:key]) return i - 1;
    }
    return NSNotFound;
}

- (id)objectForKey:(id)key {
    NSUInteger idx = [self indexOfEntryForKey:key];
    if (idx == NSNotFound) return nil;
    NSArray *entry = [[_entries objectAtIndex:idx] retain];
    [_entries removeObjectAtIndex:idx];
    [_entries addObject:entry];
    [entry release];
    return [entry objectAtIndex:1];
}

- (void)setObject:(id)obj forKey:(id)key cost:(NSUInteger)g {
    if (obj == nil || key == nil) return;
    NSUInteger idx = [self indexOfEntryForKey:key];
    if (idx != NSNotFound) {
        _totalCost -= entryCost([_entries objectAtIndex:idx]);
        [_entries removeObjectAtIndex:idx];
    }
    [_entries addObject:[NSMutableArray arrayWithObjects:key, obj,
        [NSNumber numberWithUnsignedInteger:g], nil]];
    _totalCost += g;
    [self trim];
}
- (void)setObject:(id)obj forKey:(id)key {
    [self setObject:obj forKey:key cost:0];
}

- (void)removeObjectForKey:(id)key {
    NSUInteger idx = [self indexOfEntryForKey:key];
    if (idx != NSNotFound) [self evictEntryAtIndex:idx];
}
- (void)removeAllObjects {
    while ([_entries count] > 0) [self evictEntryAtIndex:0];
}

@end
