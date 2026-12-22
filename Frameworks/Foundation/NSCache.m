/* ravynOS NSCache, clean-room from the public Foundation/NSCache.h interface
   and host behaviour probes. */
#include <os/lock.h>
#import <Foundation/NSCache.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSNumber.h>

@protocol _EdenDiscardableContent
- (BOOL)beginContentAccess;
- (void)endContentAccess;
- (void)discardContentIfPossible;
- (BOOL)isContentDiscarded;
@end

@implementation NSCache {
    os_unfair_lock _lock;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _lock = OS_UNFAIR_LOCK_INIT;
        _entries = [[NSMutableArray alloc] init];
        _name = @"";
        _totalCost = 0;
        _totalCostLimit = 0;
        _countLimit = 0;
        _evictsObjectsWithDiscardedContent = YES;
    }
    return self;
}

- (void)dealloc {
    [_entries release];
    [_name release];
    [super dealloc];
}

- (NSString *)name {
    os_unfair_lock_lock(&_lock);
    NSString *res = [_name retain];
    os_unfair_lock_unlock(&_lock);
    return [res autorelease];
}

- (void)setName:(NSString *)name {
    NSString *copied = name ? [name copy] : @"";
    os_unfair_lock_lock(&_lock);
    NSString *old = _name;
    _name = copied;
    os_unfair_lock_unlock(&_lock);
    [old release];
}

- (id)delegate {
    os_unfair_lock_lock(&_lock);
    id del = _delegate;
    os_unfair_lock_unlock(&_lock);
    return del;
}

- (void)setDelegate:(id)delegate {
    os_unfair_lock_lock(&_lock);
    _delegate = delegate;
    os_unfair_lock_unlock(&_lock);
}

- (NSUInteger)totalCostLimit {
    os_unfair_lock_lock(&_lock);
    NSUInteger lim = _totalCostLimit;
    os_unfair_lock_unlock(&_lock);
    return lim;
}

- (NSUInteger)countLimit {
    os_unfair_lock_lock(&_lock);
    NSUInteger lim = _countLimit;
    os_unfair_lock_unlock(&_lock);
    return lim;
}

- (BOOL)evictsObjectsWithDiscardedContent {
    os_unfair_lock_lock(&_lock);
    BOOL flag = _evictsObjectsWithDiscardedContent;
    os_unfair_lock_unlock(&_lock);
    return flag;
}

- (void)setEvictsObjectsWithDiscardedContent:(BOOL)flag {
    os_unfair_lock_lock(&_lock);
    _evictsObjectsWithDiscardedContent = flag;
    os_unfair_lock_unlock(&_lock);
}

static NSUInteger entryCost(NSArray *entry) {
    return [[entry objectAtIndex:2] unsignedIntegerValue];
}

- (NSUInteger)_indexOfEntryForKeyLocked:(id)key {
    for (NSUInteger i = [_entries count]; i > 0; i--) {
        if ([[[_entries objectAtIndex:i - 1] objectAtIndex:0] isEqual:key]) {
            return i - 1;
        }
    }
    return NSNotFound;
}

- (NSMutableArray *)_trimLocked {
    NSMutableArray *evicted = nil;
    while (_countLimit > 0 && [_entries count] > _countLimit) {
        NSArray *entry = [_entries objectAtIndex:0];
        if (evicted == nil) {
            evicted = [[NSMutableArray alloc] init];
        }
        [evicted addObject:[entry objectAtIndex:1]];
        _totalCost -= entryCost(entry);
        [_entries removeObjectAtIndex:0];
    }
    while (_totalCostLimit > 0 && _totalCost > _totalCostLimit && [_entries count] > 0) {
        NSArray *entry = [_entries objectAtIndex:0];
        if (evicted == nil) {
            evicted = [[NSMutableArray alloc] init];
        }
        [evicted addObject:[entry objectAtIndex:1]];
        _totalCost -= entryCost(entry);
        [_entries removeObjectAtIndex:0];
    }
    return evicted;
}

- (void)_notifyEvicted:(NSArray *)evicted delegate:(id)del {
    if (evicted == nil) {
        return;
    }
    BOOL responds = (del != nil && [del respondsToSelector:@selector(cache:willEvictObject:)]);
    for (id obj in evicted) {
        if (responds) {
            [del cache:self willEvictObject:obj];
        }
        if ([obj respondsToSelector:@selector(discardContentIfPossible)]) {
            [(id<_EdenDiscardableContent>)obj discardContentIfPossible];
        }
    }
}

- (void)setTotalCostLimit:(NSUInteger)limit {
    os_unfair_lock_lock(&_lock);
    _totalCostLimit = limit;
    NSMutableArray *evicted = [self _trimLocked];
    id del = _delegate;
    os_unfair_lock_unlock(&_lock);

    [self _notifyEvicted:evicted delegate:del];
    [evicted release];
}

- (void)setCountLimit:(NSUInteger)limit {
    os_unfair_lock_lock(&_lock);
    _countLimit = limit;
    NSMutableArray *evicted = [self _trimLocked];
    id del = _delegate;
    os_unfair_lock_unlock(&_lock);

    [self _notifyEvicted:evicted delegate:del];
    [evicted release];
}

- (id)objectForKey:(id)key {
    if (key == nil) {
        return nil;
    }
    id result = nil;
    id discardedObj = nil;
    id del = nil;

    os_unfair_lock_lock(&_lock);
    NSUInteger idx = [self _indexOfEntryForKeyLocked:key];
    if (idx != NSNotFound) {
        NSArray *entry = [[_entries objectAtIndex:idx] retain];
        id obj = [entry objectAtIndex:1];
        if (_evictsObjectsWithDiscardedContent &&
            [obj respondsToSelector:@selector(isContentDiscarded)] &&
            [(id<_EdenDiscardableContent>)obj isContentDiscarded]) {
            discardedObj = [obj retain];
            del = _delegate;
            _totalCost -= entryCost(entry);
            [_entries removeObjectAtIndex:idx];
        } else {
            [_entries removeObjectAtIndex:idx];
            [_entries addObject:entry];
            result = [obj retain];
        }
        [entry release];
    }
    os_unfair_lock_unlock(&_lock);

    if (discardedObj != nil) {
        if (del != nil && [del respondsToSelector:@selector(cache:willEvictObject:)]) {
            [del cache:self willEvictObject:discardedObj];
        }
        [discardedObj release];
        return nil;
    }
    return [result autorelease];
}

- (void)setObject:(id)obj forKey:(id)key cost:(NSUInteger)g {
    if (obj == nil || key == nil) {
        return;
    }
    os_unfair_lock_lock(&_lock);
    NSUInteger idx = [self _indexOfEntryForKeyLocked:key];
    if (idx != NSNotFound) {
        _totalCost -= entryCost([_entries objectAtIndex:idx]);
        [_entries removeObjectAtIndex:idx];
    }
    NSArray *entry = [[NSArray alloc] initWithObjects:key, obj,
                      [NSNumber numberWithUnsignedInteger:g], nil];
    [_entries addObject:entry];
    [entry release];
    _totalCost += g;
    NSMutableArray *evicted = [self _trimLocked];
    id del = _delegate;
    os_unfair_lock_unlock(&_lock);

    [self _notifyEvicted:evicted delegate:del];
    [evicted release];
}

- (void)setObject:(id)obj forKey:(id)key {
    [self setObject:obj forKey:key cost:0];
}

- (void)removeObjectForKey:(id)key {
    if (key == nil) {
        return;
    }
    id evictedObj = nil;
    id del = nil;

    os_unfair_lock_lock(&_lock);
    NSUInteger idx = [self _indexOfEntryForKeyLocked:key];
    if (idx != NSNotFound) {
        NSArray *entry = [_entries objectAtIndex:idx];
        evictedObj = [[entry objectAtIndex:1] retain];
        _totalCost -= entryCost(entry);
        [_entries removeObjectAtIndex:idx];
        del = _delegate;
    }
    os_unfair_lock_unlock(&_lock);

    if (evictedObj != nil) {
        if (del != nil && [del respondsToSelector:@selector(cache:willEvictObject:)]) {
            [del cache:self willEvictObject:evictedObj];
        }
        if ([evictedObj respondsToSelector:@selector(discardContentIfPossible)]) {
            [(id<_EdenDiscardableContent>)evictedObj discardContentIfPossible];
        }
        [evictedObj release];
    }
}

- (void)removeAllObjects {
    NSMutableArray *evicted = nil;
    id del = nil;

    os_unfair_lock_lock(&_lock);
    if ([_entries count] > 0) {
        evicted = [[NSMutableArray alloc] initWithCapacity:[_entries count]];
        for (NSArray *entry in _entries) {
            [evicted addObject:[entry objectAtIndex:1]];
        }
        [_entries removeAllObjects];
        _totalCost = 0;
        del = _delegate;
    }
    os_unfair_lock_unlock(&_lock);

    [self _notifyEvicted:evicted delegate:del];
    [evicted release];
}

@end
