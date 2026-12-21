/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSDiffableDataSource.m — Clean-room Paul Heckel O(N) diffing engine &
 *                          NSDiffableDataSourceSnapshot / TableView / CollectionView
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSDiffableDataSource.h>
#import <AppKit/NSTableColumn.h>
#import <AppKit/NSTableRowView.h>
#import <objc/runtime.h>
#import <stdlib.h>
#import <string.h>

typedef NSUInteger (*_EdenHashIMP)(id, SEL);
typedef BOOL (*_EdenIsEqualIMP)(id, SEL, id);

static inline NSUInteger _edenSafeHash(id obj, Class cachedCls, _EdenHashIMP cachedHashIMP) {
    NSUInteger h = (cachedHashIMP != NULL && object_getClass(obj) == cachedCls)
        ? cachedHashIMP(obj, @selector(hash))
        : [obj hash];
    return h ? h : 1UL;
}

#pragma mark - C-Backed Fast Item Buffer (Zero-Dispatch Raw Buffer + Cached Hashes)

@interface _EdenFastItemArray : NSObject <NSCopying> {
@public
    id *_objs;
    NSUInteger *_hashes;
    NSUInteger _count;
    NSUInteger _cap;
}
- (instancetype)initWithCapacity:(NSUInteger)cap;
- (NSUInteger)count;
- (id)objectAtIndex:(NSUInteger)idx;
- (NSUInteger)indexOfObject:(id)obj;
- (void)addObject:(id)obj hash:(NSUInteger)h;
- (void)insertObjects:(const id *)objs hashes:(const NSUInteger *)hashes count:(NSUInteger)n atIndex:(NSUInteger)idx;
- (void)removeObjectAtIndex:(NSUInteger)idx;
- (void)insertObject:(id)obj hash:(NSUInteger)h atIndex:(NSUInteger)idx;
- (NSArray *)asNSArray;
@end

@implementation _EdenFastItemArray

- (instancetype)init {
    return [self initWithCapacity:16];
}

- (instancetype)initWithCapacity:(NSUInteger)cap {
    self = [super init];
    if (self != nil) {
        _count = 0;
        _cap = (cap > 0) ? cap : 16;
        _objs = (id *)malloc(sizeof(id) * _cap);
        _hashes = (NSUInteger *)malloc(sizeof(NSUInteger) * _cap);
    }
    return self;
}

- (void)dealloc {
    for (NSUInteger i = 0; i < _count; i++) {
        [_objs[i] release];
    }
    free(_objs);
    free(_hashes);
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    _EdenFastItemArray *c = [[[_EdenFastItemArray class] allocWithZone:zone] initWithCapacity:(_count > 0 ? _count : 16)];
    if (_count > 0) {
        for (NSUInteger i = 0; i < _count; i++) {
            c->_objs[i] = [_objs[i] retain];
        }
        memcpy(c->_hashes, _hashes, sizeof(NSUInteger) * _count);
        c->_count = _count;
    }
    return c;
}

- (void)_growTo:(NSUInteger)needed {
    if (needed <= _cap) return;
    NSUInteger newCap = _cap ? _cap : 16;
    while (newCap < needed) newCap *= 2;
    _objs = (id *)realloc(_objs, sizeof(id) * newCap);
    _hashes = (NSUInteger *)realloc(_hashes, sizeof(NSUInteger) * newCap);
    _cap = newCap;
}

- (NSUInteger)count {
    return _count;
}

- (id)objectAtIndex:(NSUInteger)idx {
    if (idx >= _count) {
        [NSException raise:NSRangeException format:@"index %lu out of bounds %lu", (unsigned long)idx, (unsigned long)_count];
    }
    return _objs[idx];
}

- (NSUInteger)indexOfObject:(id)obj {
    if (obj == nil || _count == 0) return NSNotFound;
    NSUInteger h = [obj hash];
    if (h == 0) h = 1UL;
    for (NSUInteger i = 0; i < _count; i++) {
        if (_objs[i] == obj || (_hashes[i] == h && [_objs[i] isEqual:obj])) {
            return i;
        }
    }
    return NSNotFound;
}

- (void)addObject:(id)obj hash:(NSUInteger)h {
    [self _growTo:_count + 1];
    _objs[_count] = [obj retain];
    _hashes[_count] = h ? h : 1UL;
    _count++;
}

- (void)insertObjects:(const id *)objs hashes:(const NSUInteger *)hashes count:(NSUInteger)n atIndex:(NSUInteger)idx {
    if (n == 0 || idx > _count) return;
    [self _growTo:_count + n];
    if (idx < _count) {
        memmove(&_objs[idx + n], &_objs[idx], sizeof(id) * (_count - idx));
        memmove(&_hashes[idx + n], &_hashes[idx], sizeof(NSUInteger) * (_count - idx));
    }
    for (NSUInteger i = 0; i < n; i++) {
        _objs[idx + i] = [objs[i] retain];
        _hashes[idx + i] = hashes[i] ? hashes[i] : 1UL;
    }
    _count += n;
}

- (void)insertObject:(id)obj hash:(NSUInteger)h atIndex:(NSUInteger)idx {
    [self insertObjects:&obj hashes:&h count:1 atIndex:idx];
}

- (void)removeObjectAtIndex:(NSUInteger)idx {
    if (idx >= _count) return;
    [_objs[idx] release];
    if (idx + 1 < _count) {
        memmove(&_objs[idx], &_objs[idx + 1], sizeof(id) * (_count - idx - 1));
        memmove(&_hashes[idx], &_hashes[idx + 1], sizeof(NSUInteger) * (_count - idx - 1));
    }
    _count--;
}

- (NSArray *)asNSArray {
    if (_count == 0) return [NSArray array];
    return [NSArray arrayWithObjects:_objs count:_count];
}

@end

#pragma mark - Clean-Room Paul Heckel O(N) Diff Engine

typedef struct {
    id obj;
    NSUInteger hash;
    NSInteger oldCount;
    NSInteger newCount;
    NSInteger oldIndex;
    NSInteger newIndex;
    uint8_t isReloaded;
} _EdenHeckelEntry;

typedef struct {
    NSInteger fromIndex;
    NSInteger toIndex;
} _EdenHeckelMove;

typedef struct {
    NSMutableIndexSet *deletes;
    NSMutableIndexSet *inserts;
    NSMutableIndexSet *reloads;
    _EdenHeckelMove *moves;
    NSInteger moveCount;
} _EdenHeckelDiffResult;

static inline NSUInteger _edenNextPow2(NSUInteger v) {
    NSUInteger p = 16;
    while (p < v) p <<= 1;
    return p;
}

static inline _EdenHeckelEntry *_edenHeckelLookup(_EdenHeckelEntry *table,
                                                  NSUInteger mask,
                                                  id obj,
                                                  NSUInteger h,
                                                  Class cachedEqCls,
                                                  _EdenIsEqualIMP cachedEqIMP) {
    NSUInteger slot = h & mask;
    while (YES) {
        _EdenHeckelEntry *e = &table[slot];
        if (e->obj == nil) {
            e->obj = obj;
            e->hash = h;
            e->oldCount = 0;
            e->newCount = 0;
            e->oldIndex = -1;
            e->newIndex = -1;
            e->isReloaded = 0;
            return e;
        }
        if (e->obj == obj) {
            return e;
        }
        if (e->hash == h) {
            BOOL eq = (cachedEqIMP != NULL && object_getClass(e->obj) == cachedEqCls)
                ? cachedEqIMP(e->obj, @selector(isEqual:), obj)
                : [e->obj isEqual:obj];
            if (eq) return e;
        }
        slot = (slot + 1) & mask;
    }
}

static inline _EdenHeckelEntry *_edenHeckelFind(_EdenHeckelEntry *table,
                                                NSUInteger mask,
                                                id obj,
                                                NSUInteger h,
                                                Class cachedEqCls,
                                                _EdenIsEqualIMP cachedEqIMP) {
    NSUInteger slot = h & mask;
    while (YES) {
        _EdenHeckelEntry *e = &table[slot];
        if (e->obj == nil) return NULL;
        if (e->obj == obj) return e;
        if (e->hash == h) {
            BOOL eq = (cachedEqIMP != NULL && object_getClass(e->obj) == cachedEqCls)
                ? cachedEqIMP(e->obj, @selector(isEqual:), obj)
                : [e->obj isEqual:obj];
            if (eq) return e;
        }
        slot = (slot + 1) & mask;
    }
}

static void _edenComputeHeckelDiffRaw(const id *oldObjs,
                                      const NSUInteger *oldHashes,
                                      NSInteger oldCount,
                                      const id *newObjs,
                                      const NSUInteger *newHashes,
                                      NSInteger newCount,
                                      NSSet *reloadedSet,
                                      _EdenHeckelDiffResult *outResult) {
    outResult->deletes = [NSMutableIndexSet indexSet];
    outResult->inserts = [NSMutableIndexSet indexSet];
    outResult->reloads = [NSMutableIndexSet indexSet];
    outResult->moves = NULL;
    outResult->moveCount = 0;

    if (oldCount == 0 && newCount == 0)
        return;

    if (oldCount == 0) {
        [outResult->inserts addIndexesInRange:NSMakeRange(0, (NSUInteger)newCount)];
        return;
    }

    if (newCount == 0) {
        [outResult->deletes addIndexesInRange:NSMakeRange(0, (NSUInteger)oldCount)];
        return;
    }

    NSUInteger tableSize = _edenNextPow2((NSUInteger)(oldCount + newCount) * 2 + 16);
    NSUInteger mask = tableSize - 1;

    _EdenHeckelEntry *table = (_EdenHeckelEntry *)calloc(tableSize, sizeof(_EdenHeckelEntry));
    _EdenHeckelEntry **oldEntries = (_EdenHeckelEntry **)malloc(sizeof(_EdenHeckelEntry *) * (size_t)oldCount);
    _EdenHeckelEntry **newEntries = (_EdenHeckelEntry **)malloc(sizeof(_EdenHeckelEntry *) * (size_t)newCount);
    NSInteger *oldMatch = (NSInteger *)malloc(sizeof(NSInteger) * (size_t)oldCount);
    NSInteger *newMatch = (NSInteger *)malloc(sizeof(NSInteger) * (size_t)newCount);

    for (NSInteger i = 0; i < oldCount; i++) oldMatch[i] = -1;
    for (NSInteger j = 0; j < newCount; j++) newMatch[j] = -1;

    /* Monomorphic IMP cache for fallback hash/isEqual: */
    Class cachedCls = object_getClass(newObjs[0]);
    _EdenHashIMP cachedHashIMP = (_EdenHashIMP)class_getMethodImplementation(cachedCls, @selector(hash));
    _EdenIsEqualIMP cachedEqIMP = (_EdenIsEqualIMP)class_getMethodImplementation(cachedCls, @selector(isEqual:));

    /* Pass 1: Insert all new items (zero ObjC calls when hashes are pre-cached!) */
    for (NSInteger j = 0; j < newCount; j++) {
        id obj = newObjs[j];
        NSUInteger h = (newHashes != NULL) ? newHashes[j] : _edenSafeHash(obj, cachedCls, cachedHashIMP);
        _EdenHeckelEntry *e = _edenHeckelLookup(table, mask, obj, h, cachedCls, cachedEqIMP);
        e->newCount++;
        e->newIndex = j;
        newEntries[j] = e;
    }

    /* Mark reloaded entries directly in the C table (O(|reloads|) instead of O(N) NSSet lookups) */
    BOOL hasReloads = (reloadedSet != nil && [reloadedSet count] > 0);
    if (hasReloads) {
        for (id relObj in reloadedSet) {
            NSUInteger h = _edenSafeHash(relObj, cachedCls, cachedHashIMP);
            _EdenHeckelEntry *e = _edenHeckelFind(table, mask, relObj, h, cachedCls, cachedEqIMP);
            if (e != NULL) {
                e->isReloaded = 1;
            }
        }
    }

    /* Pass 2: Insert all old items (pointer-identity delta fast-path + pre-cached hashes) */
    NSInteger lastDelta = 0;
    for (NSInteger i = 0; i < oldCount; i++) {
        id obj = oldObjs[i];
        _EdenHeckelEntry *e = NULL;
        NSInteger predJ = i + lastDelta;
        if (predJ >= 0 && predJ < newCount && newObjs[predJ] == obj) {
            e = newEntries[predJ];
        } else {
            NSUInteger h = (oldHashes != NULL) ? oldHashes[i] : _edenSafeHash(obj, cachedCls, cachedHashIMP);
            e = _edenHeckelLookup(table, mask, obj, h, cachedCls, cachedEqIMP);
            if (e->newIndex >= 0) {
                lastDelta = e->newIndex - i;
            }
        }
        e->oldCount++;
        e->oldIndex = i;
        oldEntries[i] = e;
    }

    /* Pass 3: Match unique elements present once in both old and new */
    for (NSInteger j = 0; j < newCount; j++) {
        _EdenHeckelEntry *e = newEntries[j];
        if (e->oldCount == 1 && e->newCount == 1) {
            NSInteger i = e->oldIndex;
            newMatch[j] = i;
            oldMatch[i] = j;
        }
    }

    /* Pass 4: Ascending forward expansion */
    for (NSInteger j = 0; j < newCount - 1; j++) {
        NSInteger i = newMatch[j];
        if (i >= 0 && i + 1 < oldCount && oldMatch[i + 1] < 0 && newMatch[j + 1] < 0 &&
            oldEntries[i + 1] == newEntries[j + 1]) {
            newMatch[j + 1] = i + 1;
            oldMatch[i + 1] = j + 1;
        }
    }

    /* Pass 5: Descending backward expansion */
    for (NSInteger j = newCount - 1; j > 0; j--) {
        NSInteger i = newMatch[j];
        if (i > 0 && oldMatch[i - 1] < 0 && newMatch[j - 1] < 0 &&
            oldEntries[i - 1] == newEntries[j - 1]) {
            newMatch[j - 1] = i - 1;
            oldMatch[i - 1] = j - 1;
        }
    }

    /* Emit deletes (contiguous range batching into NSMutableIndexSet) */
    NSInteger *deleteOffsets = (NSInteger *)malloc(sizeof(NSInteger) * (size_t)oldCount);
    NSInteger runningDeletes = 0;
    NSInteger delRangeStart = -1;
    for (NSInteger i = 0; i < oldCount; i++) {
        deleteOffsets[i] = runningDeletes;
        if (oldMatch[i] < 0) {
            if (delRangeStart < 0) delRangeStart = i;
            runningDeletes++;
        } else if (delRangeStart >= 0) {
            [outResult->deletes addIndexesInRange:NSMakeRange((NSUInteger)delRangeStart, (NSUInteger)(i - delRangeStart))];
            delRangeStart = -1;
        }
    }
    if (delRangeStart >= 0) {
        [outResult->deletes addIndexesInRange:NSMakeRange((NSUInteger)delRangeStart, (NSUInteger)(oldCount - delRangeStart))];
    }

    /* Emit inserts (range-batched), moves, and explicit reloads (range-batched) */
    NSInteger moveCap = 0;
    NSInteger runningInserts = 0;
    NSInteger insRangeStart = -1;
    NSInteger relRangeStart = -1;
    for (NSInteger j = 0; j < newCount; j++) {
        NSInteger i = newMatch[j];
        if (i < 0) {
            if (insRangeStart < 0) insRangeStart = j;
            runningInserts++;
            if (relRangeStart >= 0) {
                [outResult->reloads addIndexesInRange:NSMakeRange((NSUInteger)relRangeStart, (NSUInteger)(j - relRangeStart))];
                relRangeStart = -1;
            }
        } else {
            if (insRangeStart >= 0) {
                [outResult->inserts addIndexesInRange:NSMakeRange((NSUInteger)insRangeStart, (NSUInteger)(j - insRangeStart))];
                insRangeStart = -1;
            }
            if ((i - deleteOffsets[i] + runningInserts) != j) {
                if (outResult->moveCount >= moveCap) {
                    moveCap = (moveCap == 0) ? 16 : (moveCap * 2);
                    outResult->moves = (_EdenHeckelMove *)realloc(outResult->moves, sizeof(_EdenHeckelMove) * (size_t)moveCap);
                }
                outResult->moves[outResult->moveCount].fromIndex = i;
                outResult->moves[outResult->moveCount].toIndex = j;
                outResult->moveCount++;
            }
            if (hasReloads && newEntries[j]->isReloaded) {
                if (relRangeStart < 0) relRangeStart = j;
            } else if (relRangeStart >= 0) {
                [outResult->reloads addIndexesInRange:NSMakeRange((NSUInteger)relRangeStart, (NSUInteger)(j - relRangeStart))];
                relRangeStart = -1;
            }
        }
    }
    if (insRangeStart >= 0) {
        [outResult->inserts addIndexesInRange:NSMakeRange((NSUInteger)insRangeStart, (NSUInteger)(newCount - insRangeStart))];
    }
    if (relRangeStart >= 0) {
        [outResult->reloads addIndexesInRange:NSMakeRange((NSUInteger)relRangeStart, (NSUInteger)(newCount - relRangeStart))];
    }

    free(deleteOffsets);
    free(oldMatch);
    free(newMatch);
    free(oldEntries);
    free(newEntries);
    free(table);
}

static void _edenComputeHeckelDiff(id oldContainer, id newContainer, NSSet *reloadedSet, _EdenHeckelDiffResult *outResult) {
    BOOL oldIsFast = [oldContainer isKindOfClass:[_EdenFastItemArray class]];
    BOOL newIsFast = [newContainer isKindOfClass:[_EdenFastItemArray class]];

    const id *oldObjs = NULL;
    const NSUInteger *oldHashes = NULL;
    NSInteger oldCount = 0;
    id *oldTmp = NULL;

    if (oldIsFast) {
        _EdenFastItemArray *fa = (_EdenFastItemArray *)oldContainer;
        oldObjs = fa->_objs;
        oldHashes = fa->_hashes;
        oldCount = (NSInteger)fa->_count;
    } else {
        NSArray *arr = (NSArray *)oldContainer;
        oldCount = (NSInteger)[arr count];
        if (oldCount > 0) {
            oldTmp = (id *)malloc(sizeof(id) * (size_t)oldCount);
            NSInteger k = 0;
            for (id obj in arr) { oldTmp[k++] = obj; }
            oldObjs = oldTmp;
        }
    }

    const id *newObjs = NULL;
    const NSUInteger *newHashes = NULL;
    NSInteger newCount = 0;
    id *newTmp = NULL;

    if (newIsFast) {
        _EdenFastItemArray *fa = (_EdenFastItemArray *)newContainer;
        newObjs = fa->_objs;
        newHashes = fa->_hashes;
        newCount = (NSInteger)fa->_count;
    } else {
        NSArray *arr = (NSArray *)newContainer;
        newCount = (NSInteger)[arr count];
        if (newCount > 0) {
            newTmp = (id *)malloc(sizeof(id) * (size_t)newCount);
            NSInteger k = 0;
            for (id obj in arr) { newTmp[k++] = obj; }
            newObjs = newTmp;
        }
    }

    _edenComputeHeckelDiffRaw(oldObjs, oldHashes, oldCount, newObjs, newHashes, newCount, reloadedSet, outResult);

    if (oldTmp != NULL) free(oldTmp);
    if (newTmp != NULL) free(newTmp);
}

static void _edenFreeHeckelDiffResult(_EdenHeckelDiffResult *res) {
    if (res->moves != NULL) {
        free(res->moves);
        res->moves = NULL;
    }
    res->moveCount = 0;
}

#pragma mark - NSDiffableDataSourceSnapshot

@implementation NSDiffableDataSourceSnapshot

- (id)init {
    self = [super init];
    if (self != nil) {
        _sectionIdentifiers = [[NSMutableArray alloc] init];
        _sectionSet = [[NSMutableSet alloc] init];
        _itemsBySection = [[NSMutableDictionary alloc] init];
        _itemToSection = nil;
        _reloadedItems = [[NSMutableSet alloc] init];
        _reloadedSections = [[NSMutableSet alloc] init];
        _cachedFlatItems = nil;
        _itemCount = 0;
        _sharedStorage = NO;
    }
    return self;
}

- (void)dealloc {
    [_sectionIdentifiers release];
    [_sectionSet release];
    [_itemsBySection release];
    [_itemToSection release];
    [_reloadedItems release];
    [_reloadedSections release];
    [_cachedFlatItems release];
    [super dealloc];
}

- (void)_detachSharedStorage {
    if (!_sharedStorage) return;
    for (id sec in _sectionIdentifiers) {
        _EdenFastItemArray *srcItems = [_itemsBySection objectForKey:sec];
        _EdenFastItemArray *dstItems = [srcItems copy];
        [_itemsBySection setObject:dstItems forKey:sec];
        [dstItems release];
    }
    _sharedStorage = NO;
}

- (NSMutableDictionary *)_ensureItemToSection {
    if (_itemToSection == nil) {
        _itemToSection = [[NSMutableDictionary alloc] initWithCapacity:(NSUInteger)MAX(_itemCount, 16)];
        for (id sec in _sectionIdentifiers) {
            _EdenFastItemArray *secItems = [_itemsBySection objectForKey:sec];
            if (secItems != nil) {
                for (NSUInteger i = 0; i < secItems->_count; i++) {
                    [_itemToSection setObject:sec forKey:secItems->_objs[i]];
                }
            }
        }
    }
    return _itemToSection;
}

- (NSDiffableDataSourceSnapshot *)_copyWithoutReloadTracking {
    NSDiffableDataSourceSnapshot *copy = [[[self class] alloc] init];
    [copy->_sectionIdentifiers addObjectsFromArray:_sectionIdentifiers];
    [copy->_sectionSet unionSet:_sectionSet];
    for (id sec in _sectionIdentifiers) {
        _EdenFastItemArray *srcItems = [_itemsBySection objectForKey:sec];
        if (srcItems != nil) {
            [copy->_itemsBySection setObject:srcItems forKey:sec];
        }
    }
    _sharedStorage = YES;
    copy->_sharedStorage = YES;
    copy->_itemCount = _itemCount;
    copy->_itemToSection = nil;
    return copy;
}

- (id)copyWithZone:(NSZone *)zone {
    NSDiffableDataSourceSnapshot *copy = [[[self class] allocWithZone:zone] init];
    [copy->_sectionIdentifiers addObjectsFromArray:_sectionIdentifiers];
    [copy->_sectionSet unionSet:_sectionSet];
    for (id sec in _sectionIdentifiers) {
        _EdenFastItemArray *srcItems = [_itemsBySection objectForKey:sec];
        if (srcItems != nil) {
            [copy->_itemsBySection setObject:srcItems forKey:sec];
        }
    }
    _sharedStorage = YES;
    copy->_sharedStorage = YES;
    copy->_itemCount = _itemCount;
    copy->_itemToSection = nil;
    if ([_reloadedItems count] > 0)
        [copy->_reloadedItems unionSet:_reloadedItems];
    if ([_reloadedSections count] > 0)
        [copy->_reloadedSections unionSet:_reloadedSections];
    return copy;
}

- (void)_invalidateFlatCache {
    [_cachedFlatItems release];
    _cachedFlatItems = nil;
}

- (NSInteger)numberOfSections {
    return (NSInteger)[_sectionIdentifiers count];
}

- (NSInteger)numberOfItems {
    return _itemCount;
}

- (NSArray *)sectionIdentifiers {
    return [[_sectionIdentifiers copy] autorelease];
}

- (_EdenFastItemArray *)_fastFlatItems {
    if ([_sectionIdentifiers count] == 0) {
        return [[[_EdenFastItemArray alloc] initWithCapacity:1] autorelease];
    }
    if ([_sectionIdentifiers count] == 1) {
        _EdenFastItemArray *only = [_itemsBySection objectForKey:[_sectionIdentifiers objectAtIndex:0]];
        return only ? only : [[[_EdenFastItemArray alloc] initWithCapacity:1] autorelease];
    }
    _EdenFastItemArray *flat = [[[_EdenFastItemArray alloc] initWithCapacity:(NSUInteger)MAX(_itemCount, 16)] autorelease];
    for (id sec in _sectionIdentifiers) {
        _EdenFastItemArray *secItems = [_itemsBySection objectForKey:sec];
        if (secItems != nil && secItems->_count > 0) {
            [flat insertObjects:secItems->_objs hashes:secItems->_hashes count:secItems->_count atIndex:flat->_count];
        }
    }
    return flat;
}

- (NSArray *)itemIdentifiers {
    if (_cachedFlatItems == nil) {
        _EdenFastItemArray *fast = [self _fastFlatItems];
        _cachedFlatItems = [[fast asNSArray] retain];
    }
    return _cachedFlatItems;
}

- (NSInteger)numberOfItemsInSection:(id)sectionIdentifier {
    if (sectionIdentifier == nil) return 0;
    _EdenFastItemArray *items = [_itemsBySection objectForKey:sectionIdentifier];
    return items ? (NSInteger)items->_count : 0;
}

- (NSArray *)itemIdentifiersInSectionWithIdentifier:(id)sectionIdentifier {
    if (sectionIdentifier == nil) return [NSArray array];
    _EdenFastItemArray *items = [_itemsBySection objectForKey:sectionIdentifier];
    return items ? [items asNSArray] : [NSArray array];
}

- (id)sectionIdentifierForSectionContainingItemIdentifier:(id)itemIdentifier {
    if (itemIdentifier == nil) return nil;
    return [[self _ensureItemToSection] objectForKey:itemIdentifier];
}

- (NSInteger)indexOfItemIdentifier:(id)itemIdentifier {
    if (itemIdentifier == nil || [[self _ensureItemToSection] objectForKey:itemIdentifier] == nil)
        return NSNotFound;
    _EdenFastItemArray *fast = [self _fastFlatItems];
    NSUInteger idx = [fast indexOfObject:itemIdentifier];
    return (idx == NSNotFound) ? NSNotFound : (NSInteger)idx;
}

- (NSInteger)indexOfSectionIdentifier:(id)sectionIdentifier {
    if (sectionIdentifier == nil || ![_sectionSet containsObject:sectionIdentifier])
        return NSNotFound;
    NSUInteger idx = [_sectionIdentifiers indexOfObject:sectionIdentifier];
    return (idx == NSNotFound) ? NSNotFound : (NSInteger)idx;
}

- (void)appendSectionsWithIdentifiers:(NSArray *)sectionIdentifiers {
    if (sectionIdentifiers == nil || [sectionIdentifiers count] == 0) return;
    for (id sec in sectionIdentifiers) {
        if (![_sectionSet containsObject:sec]) {
            [_sectionIdentifiers addObject:sec];
            [_sectionSet addObject:sec];
            _EdenFastItemArray *arr = [[_EdenFastItemArray alloc] initWithCapacity:16];
            [_itemsBySection setObject:arr forKey:sec];
            [arr release];
        }
    }
    [self _invalidateFlatCache];
}

- (void)insertSectionsWithIdentifiers:(NSArray *)sectionIdentifiers beforeSectionWithIdentifier:(id)toSectionIdentifier {
    NSUInteger idx = [_sectionIdentifiers indexOfObject:toSectionIdentifier];
    if (idx == NSNotFound) return;
    for (id sec in sectionIdentifiers) {
        if (![_sectionSet containsObject:sec]) {
            [_sectionIdentifiers insertObject:sec atIndex:idx++];
            [_sectionSet addObject:sec];
            _EdenFastItemArray *arr = [[_EdenFastItemArray alloc] initWithCapacity:16];
            [_itemsBySection setObject:arr forKey:sec];
            [arr release];
        }
    }
    [self _invalidateFlatCache];
}

- (void)insertSectionsWithIdentifiers:(NSArray *)sectionIdentifiers afterSectionWithIdentifier:(id)toSectionIdentifier {
    NSUInteger idx = [_sectionIdentifiers indexOfObject:toSectionIdentifier];
    if (idx == NSNotFound) return;
    idx++;
    for (id sec in sectionIdentifiers) {
        if (![_sectionSet containsObject:sec]) {
            [_sectionIdentifiers insertObject:sec atIndex:idx++];
            [_sectionSet addObject:sec];
            _EdenFastItemArray *arr = [[_EdenFastItemArray alloc] initWithCapacity:16];
            [_itemsBySection setObject:arr forKey:sec];
            [arr release];
        }
    }
    [self _invalidateFlatCache];
}

- (void)deleteSectionsWithIdentifiers:(NSArray *)sectionIdentifiers {
    if (sectionIdentifiers == nil || [sectionIdentifiers count] == 0) return;
    NSSet *delSet = [NSSet setWithArray:sectionIdentifiers];
    NSMutableArray *kept = [[NSMutableArray alloc] initWithCapacity:[_sectionIdentifiers count]];
    for (id sec in _sectionIdentifiers) {
        if ([delSet containsObject:sec]) {
            _EdenFastItemArray *items = [_itemsBySection objectForKey:sec];
            if (items != nil) {
                _itemCount -= (NSInteger)items->_count;
                for (NSUInteger i = 0; i < items->_count; i++) {
                    [_itemToSection removeObjectForKey:items->_objs[i]];
                    [_reloadedItems removeObject:items->_objs[i]];
                }
            }
            [_itemsBySection removeObjectForKey:sec];
            [_sectionSet removeObject:sec];
            [_reloadedSections removeObject:sec];
        } else {
            [kept addObject:sec];
        }
    }
    [_sectionIdentifiers release];
    _sectionIdentifiers = kept;
    [self _invalidateFlatCache];
}

- (void)moveSectionWithIdentifier:(id)fromSectionIdentifier beforeSectionWithIdentifier:(id)toSectionIdentifier {
    if (fromSectionIdentifier == nil || toSectionIdentifier == nil || [fromSectionIdentifier isEqual:toSectionIdentifier])
        return;
    NSUInteger fromIdx = [_sectionIdentifiers indexOfObject:fromSectionIdentifier];
    if (fromIdx == NSNotFound) return;
    id retained = [fromSectionIdentifier retain];
    [_sectionIdentifiers removeObjectAtIndex:fromIdx];
    NSUInteger toIdx = [_sectionIdentifiers indexOfObject:toSectionIdentifier];
    if (toIdx != NSNotFound) {
        [_sectionIdentifiers insertObject:retained atIndex:toIdx];
    } else {
        [_sectionIdentifiers addObject:retained];
    }
    [retained release];
    [self _invalidateFlatCache];
}

- (void)moveSectionWithIdentifier:(id)fromSectionIdentifier afterSectionWithIdentifier:(id)toSectionIdentifier {
    if (fromSectionIdentifier == nil || toSectionIdentifier == nil || [fromSectionIdentifier isEqual:toSectionIdentifier])
        return;
    NSUInteger fromIdx = [_sectionIdentifiers indexOfObject:fromSectionIdentifier];
    if (fromIdx == NSNotFound) return;
    id retained = [fromSectionIdentifier retain];
    [_sectionIdentifiers removeObjectAtIndex:fromIdx];
    NSUInteger toIdx = [_sectionIdentifiers indexOfObject:toSectionIdentifier];
    if (toIdx != NSNotFound) {
        [_sectionIdentifiers insertObject:retained atIndex:toIdx + 1];
    } else {
        [_sectionIdentifiers addObject:retained];
    }
    [retained release];
    [self _invalidateFlatCache];
}

- (void)reloadSectionsWithIdentifiers:(NSArray *)sectionIdentifiers {
    if (sectionIdentifiers != nil) {
        [_reloadedSections addObjectsFromArray:sectionIdentifiers];
    }
}

- (void)appendItemsWithIdentifiers:(NSArray *)identifiers {
    id lastSec = [_sectionIdentifiers lastObject];
    if (lastSec != nil) {
        [self appendItemsWithIdentifiers:identifiers intoSectionWithIdentifier:lastSec];
    }
}

- (void)appendItemsWithIdentifiers:(NSArray *)identifiers intoSectionWithIdentifier:(id)sectionIdentifier {
    if (identifiers == nil || [identifiers count] == 0) return;
    id targetSec = (sectionIdentifier != nil) ? sectionIdentifier : [_sectionIdentifiers lastObject];
    if (targetSec == nil) return;
    [self _detachSharedStorage];
    _EdenFastItemArray *secItems = [_itemsBySection objectForKey:targetSec];
    if (secItems == nil) return;

    NSMutableDictionary *map = [self _ensureItemToSection];
    Class cachedCls = nil;
    _EdenHashIMP cachedHashIMP = NULL;
    for (id item in identifiers) {
        if ([map objectForKey:item] == nil) {
            if (cachedCls == nil) {
                cachedCls = object_getClass(item);
                cachedHashIMP = (_EdenHashIMP)class_getMethodImplementation(cachedCls, @selector(hash));
            }
            NSUInteger h = _edenSafeHash(item, cachedCls, cachedHashIMP);
            [secItems addObject:item hash:h];
            [map setObject:targetSec forKey:item];
            _itemCount++;
        }
    }
    [self _invalidateFlatCache];
}

- (void)insertItemsWithIdentifiers:(NSArray *)identifiers beforeItemWithIdentifier:(id)itemIdentifier {
    if (identifiers == nil || [identifiers count] == 0 || itemIdentifier == nil) return;
    [self _detachSharedStorage];
    NSMutableDictionary *map = [self _ensureItemToSection];
    id sec = [map objectForKey:itemIdentifier];
    if (sec == nil) return;
    _EdenFastItemArray *secItems = [_itemsBySection objectForKey:sec];
    NSUInteger idx = [secItems indexOfObject:itemIdentifier];
    if (idx == NSNotFound) return;

    NSUInteger nMax = [identifiers count];
    id *insObjs = (id *)malloc(sizeof(id) * nMax);
    NSUInteger *insHashes = (NSUInteger *)malloc(sizeof(NSUInteger) * nMax);
    NSUInteger nIns = 0;
    Class cachedCls = nil;
    _EdenHashIMP cachedHashIMP = NULL;
    for (id item in identifiers) {
        if ([map objectForKey:item] == nil) {
            if (cachedCls == nil) {
                cachedCls = object_getClass(item);
                cachedHashIMP = (_EdenHashIMP)class_getMethodImplementation(cachedCls, @selector(hash));
            }
            insObjs[nIns] = item;
            insHashes[nIns] = _edenSafeHash(item, cachedCls, cachedHashIMP);
            nIns++;
            [map setObject:sec forKey:item];
            _itemCount++;
        }
    }
    if (nIns > 0) {
        [secItems insertObjects:insObjs hashes:insHashes count:nIns atIndex:idx];
        [self _invalidateFlatCache];
    }
    free(insObjs);
    free(insHashes);
}

- (void)insertItemsWithIdentifiers:(NSArray *)identifiers afterItemWithIdentifier:(id)itemIdentifier {
    if (identifiers == nil || [identifiers count] == 0 || itemIdentifier == nil) return;
    [self _detachSharedStorage];
    NSMutableDictionary *map = [self _ensureItemToSection];
    id sec = [map objectForKey:itemIdentifier];
    if (sec == nil) return;
    _EdenFastItemArray *secItems = [_itemsBySection objectForKey:sec];
    NSUInteger idx = [secItems indexOfObject:itemIdentifier];
    if (idx == NSNotFound) return;

    NSUInteger nMax = [identifiers count];
    id *insObjs = (id *)malloc(sizeof(id) * nMax);
    NSUInteger *insHashes = (NSUInteger *)malloc(sizeof(NSUInteger) * nMax);
    NSUInteger nIns = 0;
    Class cachedCls = nil;
    _EdenHashIMP cachedHashIMP = NULL;
    for (id item in identifiers) {
        if ([map objectForKey:item] == nil) {
            if (cachedCls == nil) {
                cachedCls = object_getClass(item);
                cachedHashIMP = (_EdenHashIMP)class_getMethodImplementation(cachedCls, @selector(hash));
            }
            insObjs[nIns] = item;
            insHashes[nIns] = _edenSafeHash(item, cachedCls, cachedHashIMP);
            nIns++;
            [map setObject:sec forKey:item];
            _itemCount++;
        }
    }
    if (nIns > 0) {
        [secItems insertObjects:insObjs hashes:insHashes count:nIns atIndex:idx + 1];
        [self _invalidateFlatCache];
    }
    free(insObjs);
    free(insHashes);
}

- (void)deleteItemsWithIdentifiers:(NSArray *)identifiers {
    if (identifiers == nil || [identifiers count] == 0) return;
    NSMutableDictionary *map = [self _ensureItemToSection];
    NSSet *delSet = [NSSet setWithArray:identifiers];
    NSMutableSet *affectedSections = [NSMutableSet set];

    for (id item in delSet) {
        id sec = [map objectForKey:item];
        if (sec != nil) {
            [affectedSections addObject:sec];
            [map removeObjectForKey:item];
            [_reloadedItems removeObject:item];
            _itemCount--;
        }
    }

    for (id sec in affectedSections) {
        _EdenFastItemArray *secItems = [_itemsBySection objectForKey:sec];
        _EdenFastItemArray *kept = [[_EdenFastItemArray alloc] initWithCapacity:secItems->_count];
        for (NSUInteger i = 0; i < secItems->_count; i++) {
            id item = secItems->_objs[i];
            if (![delSet containsObject:item]) {
                [kept addObject:item hash:secItems->_hashes[i]];
            }
        }
        [_itemsBySection setObject:kept forKey:sec];
        [kept release];
    }
    [self _invalidateFlatCache];
}

- (void)deleteAllItems {
    [_sectionIdentifiers removeAllObjects];
    [_sectionSet removeAllObjects];
    [_itemsBySection removeAllObjects];
    [_itemToSection removeAllObjects];
    [_reloadedItems removeAllObjects];
    [_reloadedSections removeAllObjects];
    _itemCount = 0;
    _sharedStorage = NO;
    [self _invalidateFlatCache];
}

- (void)moveItemWithIdentifier:(id)fromIdentifier beforeItemWithIdentifier:(id)toIdentifier {
    if (fromIdentifier == nil || toIdentifier == nil || [fromIdentifier isEqual:toIdentifier]) return;
    [self _detachSharedStorage];
    NSMutableDictionary *map = [self _ensureItemToSection];
    id fromSec = [map objectForKey:fromIdentifier];
    id toSec = [map objectForKey:toIdentifier];
    if (fromSec == nil || toSec == nil) return;

    _EdenFastItemArray *fromArr = [_itemsBySection objectForKey:fromSec];
    _EdenFastItemArray *toArr = [_itemsBySection objectForKey:toSec];
    NSUInteger fromIdx = [fromArr indexOfObject:fromIdentifier];
    if (fromIdx == NSNotFound) return;

    id retained = [fromArr->_objs[fromIdx] retain];
    NSUInteger h = fromArr->_hashes[fromIdx];
    [fromArr removeObjectAtIndex:fromIdx];
    NSUInteger toIdx = [toArr indexOfObject:toIdentifier];
    if (toIdx != NSNotFound) {
        [toArr insertObject:retained hash:h atIndex:toIdx];
    } else {
        [toArr addObject:retained hash:h];
    }
    [map setObject:toSec forKey:retained];
    [retained release];
    [self _invalidateFlatCache];
}

- (void)moveItemWithIdentifier:(id)fromIdentifier afterItemWithIdentifier:(id)toIdentifier {
    if (fromIdentifier == nil || toIdentifier == nil || [fromIdentifier isEqual:toIdentifier]) return;
    [self _detachSharedStorage];
    NSMutableDictionary *map = [self _ensureItemToSection];
    id fromSec = [map objectForKey:fromIdentifier];
    id toSec = [map objectForKey:toIdentifier];
    if (fromSec == nil || toSec == nil) return;

    _EdenFastItemArray *fromArr = [_itemsBySection objectForKey:fromSec];
    _EdenFastItemArray *toArr = [_itemsBySection objectForKey:toSec];
    NSUInteger fromIdx = [fromArr indexOfObject:fromIdentifier];
    if (fromIdx == NSNotFound) return;

    id retained = [fromArr->_objs[fromIdx] retain];
    NSUInteger h = fromArr->_hashes[fromIdx];
    [fromArr removeObjectAtIndex:fromIdx];
    NSUInteger toIdx = [toArr indexOfObject:toIdentifier];
    if (toIdx != NSNotFound) {
        [toArr insertObject:retained hash:h atIndex:toIdx + 1];
    } else {
        [toArr addObject:retained hash:h];
    }
    [map setObject:toSec forKey:retained];
    [retained release];
    [self _invalidateFlatCache];
}

- (void)reloadItemsWithIdentifiers:(NSArray *)identifiers {
    if (identifiers != nil) {
        [_reloadedItems addObjectsFromArray:identifiers];
    }
}

- (NSSet *)_reloadedItems { return _reloadedItems; }
- (NSSet *)_reloadedSections { return _reloadedSections; }
- (void)_clearReloadedTracking {
    [_reloadedItems removeAllObjects];
    [_reloadedSections removeAllObjects];
}

@end

#pragma mark - NSTableViewDiffableDataSource

@interface _EdenTableDiffRowEntry : NSObject {
@public
    BOOL isSection;
    id identifier;
}
+ (instancetype)entryWithIdentifier:(id)ident isSection:(BOOL)isSec;
@end

@implementation _EdenTableDiffRowEntry
+ (instancetype)entryWithIdentifier:(id)ident isSection:(BOOL)isSec {
    _EdenTableDiffRowEntry *e = [[[self alloc] init] autorelease];
    e->identifier = [ident retain];
    e->isSection = isSec;
    return e;
}
- (void)dealloc {
    [identifier release];
    [super dealloc];
}
- (NSUInteger)hash {
    return [identifier hash] ^ (isSection ? 0x9e3779b9UL : 0UL);
}
- (BOOL)isEqual:(id)object {
    if (object == self) return YES;
    if (![object isKindOfClass:[_EdenTableDiffRowEntry class]]) return NO;
    _EdenTableDiffRowEntry *o = (_EdenTableDiffRowEntry *)object;
    return (isSection == o->isSection) && [identifier isEqual:o->identifier];
}
@end

@implementation NSTableViewDiffableDataSource

@synthesize sectionHeaderViewProvider = _sectionHeaderViewProvider;
@synthesize rowViewProvider = _rowViewProvider;
@synthesize defaultRowAnimation = _defaultRowAnimation;

- (instancetype)initWithTableView:(NSTableView *)tableView
                     cellProvider:(NSTableViewDiffableDataSourceCellProvider)cellProvider {
    self = [super init];
    if (self != nil) {
        _tableView = tableView;
        _cellProvider = [cellProvider copy];
        _defaultRowAnimation = NSTableViewAnimationEffectFade;
        _currentSnapshot = [[NSDiffableDataSourceSnapshot alloc] init];
        _rowEntries = (NSMutableArray *)[[_EdenFastItemArray alloc] initWithCapacity:16];
        _hasSectionHeaders = NO;
        _lookupMapsDirty = NO;
        _itemToRowMap = [[NSMutableDictionary alloc] init];
        _sectionToRowMap = [[NSMutableDictionary alloc] init];
        [_tableView setDataSource:self];
        [_tableView setDelegate:self];
    }
    return self;
}

- (void)dealloc {
    [_cellProvider release];
    [_sectionHeaderViewProvider release];
    [_rowViewProvider release];
    [_currentSnapshot release];
    [_rowEntries release];
    [_itemToRowMap release];
    [_sectionToRowMap release];
    [super dealloc];
}

- (NSDiffableDataSourceSnapshot *)snapshot {
    return [[_currentSnapshot copy] autorelease];
}

- (id)_buildRowEntriesForSnapshot:(NSDiffableDataSourceSnapshot *)snap includeHeaders:(BOOL)includeHeaders {
    if (!includeHeaders) {
        return [snap _fastFlatItems];
    }
    NSArray *sections = [snap sectionIdentifiers];
    NSMutableArray *entries = [NSMutableArray arrayWithCapacity:(NSUInteger)([snap numberOfItems] + [sections count])];
    for (id sec in sections) {
        [entries addObject:[_EdenTableDiffRowEntry entryWithIdentifier:sec isSection:YES]];
        NSArray *items = [snap itemIdentifiersInSectionWithIdentifier:sec];
        for (id item in items) {
            [entries addObject:[_EdenTableDiffRowEntry entryWithIdentifier:item isSection:NO]];
        }
    }
    return entries;
}

- (void)_ensureLookupMaps {
    if (!_lookupMapsDirty) return;
    [_itemToRowMap removeAllObjects];
    [_sectionToRowMap removeAllObjects];
    NSInteger count = (NSInteger)[_rowEntries count];
    if (_hasSectionHeaders) {
        for (NSInteger r = 0; r < count; r++) {
            _EdenTableDiffRowEntry *e = [_rowEntries objectAtIndex:(NSUInteger)r];
            NSNumber *rowNum = [NSNumber numberWithInteger:r];
            if (e->isSection) {
                [_sectionToRowMap setObject:rowNum forKey:e->identifier];
            } else {
                [_itemToRowMap setObject:rowNum forKey:e->identifier];
            }
        }
    } else if ([_rowEntries isKindOfClass:[_EdenFastItemArray class]]) {
        _EdenFastItemArray *fa = (_EdenFastItemArray *)_rowEntries;
        for (NSUInteger r = 0; r < fa->_count; r++) {
            [_itemToRowMap setObject:[NSNumber numberWithInteger:(NSInteger)r] forKey:fa->_objs[r]];
        }
    } else {
        for (NSInteger r = 0; r < count; r++) {
            id item = [_rowEntries objectAtIndex:(NSUInteger)r];
            [_itemToRowMap setObject:[NSNumber numberWithInteger:r] forKey:item];
        }
    }
    _lookupMapsDirty = NO;
}

- (void)applySnapshot:(NSDiffableDataSourceSnapshot *)snapshot animatingDifferences:(BOOL)animatingDifferences {
    [self applySnapshot:snapshot animatingDifferences:animatingDifferences completion:nil];
}

- (void)applySnapshot:(NSDiffableDataSourceSnapshot *)snapshot
 animatingDifferences:(BOOL)animatingDifferences
           completion:(void (^)(void))completion {
    if (snapshot == nil) {
        if (completion != nil) completion();
        return;
    }

    NSDiffableDataSourceSnapshot *nextSnap = [snapshot _copyWithoutReloadTracking];
    NSSet *reloadedItems = [snapshot _reloadedItems];

    BOOL nextHasHeaders = (_sectionHeaderViewProvider != nil);
    id newEntries = [self _buildRowEntriesForSnapshot:nextSnap includeHeaders:nextHasHeaders];

    NSSet *reloadedForDiff = nil;
    if ([reloadedItems count] > 0) {
        if (nextHasHeaders) {
            NSMutableSet *ms = [NSMutableSet setWithCapacity:[reloadedItems count]];
            for (id item in reloadedItems) {
                [ms addObject:[_EdenTableDiffRowEntry entryWithIdentifier:item isSection:NO]];
            }
            reloadedForDiff = ms;
        } else {
            reloadedForDiff = reloadedItems;
        }
    }

    BOOL canDiff = (_hasSectionHeaders == nextHasHeaders);
    _EdenHeckelDiffResult diff;
    if (canDiff) {
        _edenComputeHeckelDiff(_rowEntries, newEntries, reloadedForDiff, &diff);
    } else {
        memset(&diff, 0, sizeof(diff));
    }

    /* Commit new snapshot & entries */
    [_currentSnapshot release];
    _currentSnapshot = nextSnap;
    [_rowEntries release];
    _rowEntries = [newEntries retain];
    _hasSectionHeaders = nextHasHeaders;
    _lookupMapsDirty = YES;

    if (_tableView != nil) {
        if (animatingDifferences && canDiff) {
            [_tableView beginUpdates];
            if ([diff.deletes count] > 0) {
                [_tableView removeRowsAtIndexes:diff.deletes withAnimation:_defaultRowAnimation];
            }
            if ([diff.inserts count] > 0) {
                [_tableView insertRowsAtIndexes:diff.inserts withAnimation:_defaultRowAnimation];
            }
            if (diff.moveCount > 0 && diff.moveCount <= 256) {
                for (NSInteger m = 0; m < diff.moveCount; m++) {
                    [_tableView moveRowAtIndex:diff.moves[m].fromIndex toIndex:diff.moves[m].toIndex];
                }
            }
            [_tableView endUpdates];
            if ([diff.reloads count] > 0) {
                NSInteger nCols = [_tableView numberOfColumns];
                NSIndexSet *allCols = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, (NSUInteger)MAX(nCols, 0))];
                [_tableView reloadDataForRowIndexes:diff.reloads columnIndexes:allCols];
            }
        } else {
            [_tableView reloadData];
        }
    }


    if (canDiff) {
        _edenFreeHeckelDiffResult(&diff);
    }

    if (completion != nil) {
        completion();
    }
}

- (id)itemIdentifierForRow:(NSInteger)row {
    if (row < 0 || row >= (NSInteger)[_rowEntries count])
        return nil;
    if (!_hasSectionHeaders) {
        return [_rowEntries objectAtIndex:(NSUInteger)row];
    }
    _EdenTableDiffRowEntry *e = [_rowEntries objectAtIndex:(NSUInteger)row];
    return e->isSection ? nil : e->identifier;
}

- (NSInteger)rowForItemIdentifier:(id)identifier {
    if (identifier == nil) return -1;
    [self _ensureLookupMaps];
    NSNumber *n = [_itemToRowMap objectForKey:identifier];
    return (n != nil) ? [n integerValue] : -1;
}

- (id)sectionIdentifierForRow:(NSInteger)row {
    if (!_hasSectionHeaders || row < 0 || row >= (NSInteger)[_rowEntries count])
        return nil;
    _EdenTableDiffRowEntry *e = [_rowEntries objectAtIndex:(NSUInteger)row];
    return e->isSection ? e->identifier : nil;
}

- (NSInteger)rowForSectionIdentifier:(id)identifier {
    if (!_hasSectionHeaders || identifier == nil) return -1;
    [self _ensureLookupMaps];
    NSNumber *n = [_sectionToRowMap objectForKey:identifier];
    return (n != nil) ? [n integerValue] : -1;
}

/* NSTableViewDataSource / NSTableViewDelegate */

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    (void)tableView;
    return (NSInteger)[_rowEntries count];
}

- (BOOL)tableView:(NSTableView *)tableView isGroupRow:(NSInteger)row {
    (void)tableView;
    if (!_hasSectionHeaders || row < 0 || row >= (NSInteger)[_rowEntries count]) return NO;
    _EdenTableDiffRowEntry *e = [_rowEntries objectAtIndex:(NSUInteger)row];
    return e->isSection;
}

- (NSTableRowView *)tableView:(NSTableView *)tableView rowViewForRow:(NSInteger)row {
    if (_rowViewProvider != nil && row >= 0 && row < (NSInteger)[_rowEntries count]) {
        if (!_hasSectionHeaders) {
            return _rowViewProvider(tableView, row, [_rowEntries objectAtIndex:(NSUInteger)row]);
        }
        _EdenTableDiffRowEntry *e = [_rowEntries objectAtIndex:(NSUInteger)row];
        if (!e->isSection) {
            return _rowViewProvider(tableView, row, e->identifier);
        }
    }
    return nil;
}

- (NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    if (row < 0 || row >= (NSInteger)[_rowEntries count])
        return nil;
    if (!_hasSectionHeaders) {
        return _cellProvider ? _cellProvider(tableView, tableColumn, row, [_rowEntries objectAtIndex:(NSUInteger)row]) : nil;
    }
    _EdenTableDiffRowEntry *e = [_rowEntries objectAtIndex:(NSUInteger)row];
    if (e->isSection) {
        if (_sectionHeaderViewProvider != nil) {
            return _sectionHeaderViewProvider(tableView, row, e->identifier);
        }
        return nil;
    }
    if (_cellProvider != nil) {
        return _cellProvider(tableView, tableColumn, row, e->identifier);
    }
    return nil;
}

@end

#pragma mark - NSCollectionViewDiffableDataSource

@implementation NSCollectionViewDiffableDataSource

@synthesize supplementaryViewProvider = _supplementaryViewProvider;

- (instancetype)initWithCollectionView:(NSCollectionView *)collectionView
                          itemProvider:(NSCollectionViewDiffableDataSourceItemProvider)itemProvider {
    self = [super init];
    if (self != nil) {
        _collectionView = collectionView;
        _itemProvider = [itemProvider copy];
        _currentSnapshot = [[NSDiffableDataSourceSnapshot alloc] init];
        [_collectionView setDataSource:self];
    }
    return self;
}

- (void)dealloc {
    [_itemProvider release];
    [_supplementaryViewProvider release];
    [_currentSnapshot release];
    [super dealloc];
}

- (NSDiffableDataSourceSnapshot *)snapshot {
    return [[_currentSnapshot copy] autorelease];
}

- (void)applySnapshot:(NSDiffableDataSourceSnapshot *)snapshot animatingDifferences:(BOOL)animatingDifferences {
    [self applySnapshot:snapshot animatingDifferences:animatingDifferences completion:nil];
}

- (void)applySnapshot:(NSDiffableDataSourceSnapshot *)snapshot
 animatingDifferences:(BOOL)animatingDifferences
           completion:(void (^)(void))completion {
    if (snapshot == nil) {
        if (completion != nil) completion();
        return;
    }

    NSDiffableDataSourceSnapshot *oldSnap = _currentSnapshot;
    NSDiffableDataSourceSnapshot *nextSnap = [snapshot _copyWithoutReloadTracking];
    NSSet *reloadedItems = [snapshot _reloadedItems];

    _EdenHeckelDiffResult secDiff;
    _edenComputeHeckelDiff([oldSnap sectionIdentifiers], [nextSnap sectionIdentifiers], nil, &secDiff);

    _EdenHeckelDiffResult itemDiff;
    _edenComputeHeckelDiff([oldSnap _fastFlatItems], [nextSnap _fastFlatItems], reloadedItems, &itemDiff);

    _currentSnapshot = nextSnap;
    [oldSnap release];

    if (_collectionView != nil) {
        if (animatingDifferences) {
            [_collectionView performBatchUpdates:^{
                if ([secDiff.deletes count] > 0)
                    [_collectionView deleteSections:secDiff.deletes];
                if ([secDiff.inserts count] > 0)
                    [_collectionView insertSections:secDiff.inserts];
            } completionHandler:^(BOOL finished) {
                (void)finished;
                if (completion != nil) completion();
            }];
        } else {
            [_collectionView reloadData];
            if (completion != nil) completion();
        }
    } else if (completion != nil) {
        completion();
    }

    _edenFreeHeckelDiffResult(&secDiff);
    _edenFreeHeckelDiffResult(&itemDiff);
}

- (id)itemIdentifierForIndexPath:(NSIndexPath *)indexPath {
    if (indexPath == nil) return nil;
    NSArray *sections = [_currentSnapshot sectionIdentifiers];
    NSInteger sec = [indexPath section];
    NSInteger item = [indexPath item];
    if (sec < 0 || sec >= (NSInteger)[sections count]) return nil;
    NSArray *items = [_currentSnapshot itemIdentifiersInSectionWithIdentifier:[sections objectAtIndex:(NSUInteger)sec]];
    if (item < 0 || item >= (NSInteger)[items count]) return nil;
    return [items objectAtIndex:(NSUInteger)item];
}

- (NSIndexPath *)indexPathForItemIdentifier:(id)identifier {
    if (identifier == nil) return nil;
    id sec = [_currentSnapshot sectionIdentifierForSectionContainingItemIdentifier:identifier];
    if (sec == nil) return nil;
    NSInteger secIdx = [_currentSnapshot indexOfSectionIdentifier:sec];
    NSArray *items = [_currentSnapshot itemIdentifiersInSectionWithIdentifier:sec];
    NSUInteger itemIdx = [items indexOfObject:identifier];
    if (secIdx == NSNotFound || itemIdx == NSNotFound) return nil;
    return [NSIndexPath indexPathForItem:(NSInteger)itemIdx inSection:secIdx];
}

/* NSCollectionViewDataSource */

- (NSInteger)numberOfSectionsInCollectionView:(NSCollectionView *)collectionView {
    (void)collectionView;
    return [_currentSnapshot numberOfSections];
}

- (NSInteger)collectionView:(NSCollectionView *)collectionView numberOfItemsInSection:(NSInteger)section {
    (void)collectionView;
    NSArray *sections = [_currentSnapshot sectionIdentifiers];
    if (section < 0 || section >= (NSInteger)[sections count]) return 0;
    return [_currentSnapshot numberOfItemsInSection:[sections objectAtIndex:(NSUInteger)section]];
}

- (NSCollectionViewItem *)collectionView:(NSCollectionView *)collectionView itemForRepresentedObjectAtIndexPath:(NSIndexPath *)indexPath {
    id ident = [self itemIdentifierForIndexPath:indexPath];
    if (_itemProvider != nil && ident != nil) {
        return _itemProvider(collectionView, indexPath, ident);
    }
    return nil;
}

- (NSView *)collectionView:(NSCollectionView *)collectionView
viewForSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)kind
               atIndexPath:(NSIndexPath *)indexPath {
    if (_supplementaryViewProvider != nil) {
        return _supplementaryViewProvider(collectionView, kind, indexPath);
    }
    return nil;
}

@end
