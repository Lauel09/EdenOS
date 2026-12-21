/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSOrderedCollectionDifference: clean-room from the public SDK
   header and host behaviour probes (tools/tests/F42-probe/ordered.m). */
#import <Foundation/NSOrderedCollectionDifference.h>
#import <Foundation/NSOrderedCollectionChange.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSIndexSet.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>

@implementation NSOrderedCollectionDifference

- (instancetype)initWithChanges:(NSArray *)changes {
    NSMutableArray *insertions = [NSMutableArray array];
    NSMutableArray *removals = [NSMutableArray array];
    for (NSOrderedCollectionChange *change in changes) {
        if (change.changeType == NSCollectionChangeInsert)
            [insertions addObject:change];
        else
            [removals addObject:change];
    }
    for (NSOrderedCollectionChange *change in insertions) {
        if (change.associatedIndex == NSNotFound) continue;
        BOOL found = NO;
        for (NSOrderedCollectionChange *removal in removals)
            if (removal.index == change.associatedIndex) { found = YES; break; }
        if (!found)
            [NSException raise:NSInvalidArgumentException format:@"Inconsistent associations for moves"];
    }
    return [self initWithInsertIndexes:nil insertedObjects:nil removeIndexes:nil
                       removedObjects:nil additionalChanges:changes];
}

- (instancetype)initWithInsertIndexes:(NSIndexSet *)inserts
                     insertedObjects:(NSArray *)insertedObjects
                       removeIndexes:(NSIndexSet *)removes
                      removedObjects:(NSArray *)removedObjects
                   additionalChanges:(NSArray *)changes {
    self = [super init];
    if (self) {
        NSMutableArray *insertions = [NSMutableArray array];
        NSMutableArray *removals = [NSMutableArray array];
        NSUInteger position = 0;
        if (inserts != nil) {
            NSUInteger index = [inserts firstIndex];
            while (index != NSNotFound) {
                id object = (insertedObjects != nil && position < [insertedObjects count])
                    ? [insertedObjects objectAtIndex:position] : nil;
                [insertions addObject:[NSOrderedCollectionChange changeWithObject:object
                    type:NSCollectionChangeInsert index:index]];
                position++;
                index = [inserts indexGreaterThanIndex:index];
            }
        }
        position = 0;
        if (removes != nil) {
            NSUInteger index = [removes firstIndex];
            while (index != NSNotFound) {
                id object = (removedObjects != nil && position < [removedObjects count])
                    ? [removedObjects objectAtIndex:position] : nil;
                [removals addObject:[NSOrderedCollectionChange changeWithObject:object
                    type:NSCollectionChangeRemove index:index]];
                position++;
                index = [removes indexGreaterThanIndex:index];
            }
        }
        for (NSOrderedCollectionChange *change in changes) {
            if (change.changeType == NSCollectionChangeInsert)
                [insertions addObject:change];
            else
                [removals addObject:change];
        }
        _insertions = [insertions copy];
        _removals = [removals copy];
    }
    return self;
}

- (instancetype)initWithInsertIndexes:(NSIndexSet *)inserts
                     insertedObjects:(NSArray *)insertedObjects
                       removeIndexes:(NSIndexSet *)removes
                      removedObjects:(NSArray *)removedObjects {
    return [self initWithInsertIndexes:inserts insertedObjects:insertedObjects
                         removeIndexes:removes removedObjects:removedObjects
                     additionalChanges:[NSArray array]];
}

- (void)dealloc {
    [_insertions release];
    [_removals release];
    [super dealloc];
}

- (NSArray *)insertions { return _insertions; }
- (NSArray *)removals { return _removals; }
- (BOOL)hasChanges { return [_insertions count] > 0 || [_removals count] > 0; }

- (NSOrderedCollectionDifference *)differenceByTransformingChangesWithBlock:(NSOrderedCollectionChange * (^)(NSOrderedCollectionChange *))block {
    NSMutableArray *changes = [NSMutableArray array];
    for (NSOrderedCollectionChange *change in _removals)
        [changes addObject:block(change)];
    for (NSOrderedCollectionChange *change in _insertions)
        [changes addObject:block(change)];
    return [[[NSOrderedCollectionDifference alloc] initWithChanges:changes] autorelease];
}

- (instancetype)inverseDifference {
    NSMutableArray *flipped = [NSMutableArray array];
    for (NSOrderedCollectionChange *change in _removals)
        [flipped addObject:[NSOrderedCollectionChange changeWithObject:change.object
            type:NSCollectionChangeInsert index:change.index associatedIndex:change.associatedIndex]];
    for (NSOrderedCollectionChange *change in _insertions)
        [flipped addObject:[NSOrderedCollectionChange changeWithObject:change.object
            type:NSCollectionChangeRemove index:change.index associatedIndex:change.associatedIndex]];
    return [[[NSOrderedCollectionDifference alloc] initWithChanges:flipped] autorelease];
}

- (NSArray *)allChanges {
    NSMutableArray *all = [NSMutableArray array];
    [all addObjectsFromArray:_removals];
    [all addObjectsFromArray:_insertions];
    return all;
}

- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state
                                 objects:(id *)stackbuf
                                   count:(NSUInteger)length {
    NSArray *all = [self allChanges];
    if (state->state >= [all count]) return 0;
    NSUInteger count = 0;
    while (state->state < [all count] && count < length)
        stackbuf[count++] = [all objectAtIndex:state->state++];
    state->itemsPtr = stackbuf;
    state->mutationsPtr = &state->extra[0];
    return count;
}

static BOOL changesArrayEqual(NSArray *a, NSArray *b) {
    if (a == b) return YES;
    if ([a count] != [b count]) return NO;
    NSUInteger n = [a count];
    for (NSUInteger i = 0; i < n; i++) {
        NSOrderedCollectionChange *ca = [a objectAtIndex:i];
        NSOrderedCollectionChange *cb = [b objectAtIndex:i];
        if (ca.changeType != cb.changeType ||
            ca.index != cb.index ||
            ca.associatedIndex != cb.associatedIndex)
            return NO;
        id oa = ca.object, ob = cb.object;
        if (oa != ob && ![oa isEqual:ob])
            return NO;
    }
    return YES;
}

static NSUInteger changesArrayHash(NSArray *arr) {
    NSUInteger h = [arr count];
    for (NSOrderedCollectionChange *c in arr) {
        h = h * 31 + (NSUInteger)c.changeType;
        h = h * 31 + c.index;
        h = h * 31 + c.associatedIndex;
        h = h * 31 + [c.object hash];
    }
    return h;
}

- (BOOL)isEqual:(id)other {
    if (self == other) return YES;
    if (![other isKindOfClass:[NSOrderedCollectionDifference class]]) return NO;
    NSOrderedCollectionDifference *o = (NSOrderedCollectionDifference *)other;
    return changesArrayEqual(_insertions, o->_insertions) && changesArrayEqual(_removals, o->_removals);
}

- (NSUInteger)hash {
    return (changesArrayHash(_insertions) * 31) ^ changesArrayHash(_removals);
}

- (NSString *)debugDescription {
    NSMutableString *s = [NSMutableString stringWithFormat:@"<%@: %p>(", NSStringFromClass([self class]), self];
    BOOL first = YES;
    for (NSOrderedCollectionChange *c in _removals) {
        if (!first) [s appendString:@", "];
        first = NO;
        [s appendFormat:@"remove(%lu: %@)", (unsigned long)c.index, c.object];
    }
    for (NSOrderedCollectionChange *c in _insertions) {
        if (!first) [s appendString:@", "];
        first = NO;
        [s appendFormat:@"insert(%lu: %@)", (unsigned long)c.index, c.object];
    }
    [s appendString:@")"];
    return s;
}

- (NSString *)description {
    return [self debugDescription];
}

@end

@implementation NSArray (NSOrderedCollectionDifference)

- (NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other {
    return [self differenceFromArray:other withOptions:0];
}

- (NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other
                                           withOptions:(NSOrderedCollectionDifferenceCalculationOptions)options {
    return [self differenceFromArray:other
                         withOptions:options
                usingEquivalenceTest:^BOOL(id first, id second) {
                    if (first == second) return YES;
                    return [first isEqual:second];
                }];
}

- (NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other
                                           withOptions:(NSOrderedCollectionDifferenceCalculationOptions)options
                                  usingEquivalenceTest:(BOOL (^)(id first, id second))block {
    NSUInteger m = [other count]; /* source (from) */
    NSUInteger n = [self count];  /* target (to) */
    BOOL omitInserted = (options & NSOrderedCollectionDifferenceCalculationOmitInsertedObjects) != 0;
    BOOL omitRemoved  = (options & NSOrderedCollectionDifferenceCalculationOmitRemovedObjects) != 0;
    BOOL inferMoves   = (options & NSOrderedCollectionDifferenceCalculationInferMoves) != 0;

    NSUInteger cols = n + 1;
    NSUInteger *dp = (NSUInteger *)calloc((m + 1) * cols, sizeof(NSUInteger));
    for (NSUInteger i = m; i > 0; i--) {
        id a = [other objectAtIndex:i - 1];
        for (NSUInteger j = n; j > 0; j--) {
            id b = [self objectAtIndex:j - 1];
            if (block(a, b)) {
                dp[(i - 1) * cols + (j - 1)] = dp[i * cols + j] + 1;
            } else {
                NSUInteger down = dp[i * cols + (j - 1)];
                NSUInteger right = dp[(i - 1) * cols + j];
                dp[(i - 1) * cols + (j - 1)] = (down >= right) ? down : right;
            }
        }
    }

    NSMutableArray *removals = [NSMutableArray array];
    NSMutableArray *insertions = [NSMutableArray array];
    NSUInteger i = 0, j = 0;
    while (i < m && j < n) {
        id a = [other objectAtIndex:i];
        id b = [self objectAtIndex:j];
        if (block(a, b)) {
            i++;
            j++;
        } else if (dp[(i + 1) * cols + j] >= dp[i * cols + (j + 1)]) {
            [removals addObject:[NSOrderedCollectionChange changeWithObject:(omitRemoved ? nil : a)
                                                                       type:NSCollectionChangeRemove
                                                                      index:i]];
            i++;
        } else {
            [insertions addObject:[NSOrderedCollectionChange changeWithObject:(omitInserted ? nil : b)
                                                                         type:NSCollectionChangeInsert
                                                                        index:j]];
            j++;
        }
    }
    while (i < m) {
        id a = [other objectAtIndex:i];
        [removals addObject:[NSOrderedCollectionChange changeWithObject:(omitRemoved ? nil : a)
                                                                   type:NSCollectionChangeRemove
                                                                  index:i]];
        i++;
    }
    while (j < n) {
        id b = [self objectAtIndex:j];
        [insertions addObject:[NSOrderedCollectionChange changeWithObject:(omitInserted ? nil : b)
                                                                     type:NSCollectionChangeInsert
                                                                    index:j]];
        j++;
    }
    free(dp);

    if (inferMoves && [removals count] > 0 && [insertions count] > 0) {
        NSUInteger rCount = [removals count];
        NSUInteger iCount = [insertions count];
        for (NSUInteger r = 0; r < rCount; r++) {
            NSOrderedCollectionChange *rc = [removals objectAtIndex:r];
            id robj = [other objectAtIndex:rc.index];
            NSUInteger rMatches = 0;
            for (NSUInteger r2 = 0; r2 < rCount; r2++) {
                NSOrderedCollectionChange *rc2 = [removals objectAtIndex:r2];
                if (block(robj, [other objectAtIndex:rc2.index])) rMatches++;
            }
            if (rMatches != 1) continue;
            NSUInteger iMatches = 0, matchIdx = NSNotFound;
            for (NSUInteger k = 0; k < iCount; k++) {
                NSOrderedCollectionChange *ic = [insertions objectAtIndex:k];
                if (block(robj, [self objectAtIndex:ic.index])) {
                    iMatches++;
                    matchIdx = k;
                }
            }
            if (iMatches == 1 && matchIdx != NSNotFound) {
                NSOrderedCollectionChange *ic = [insertions objectAtIndex:matchIdx];
                [removals replaceObjectAtIndex:r
                                    withObject:[NSOrderedCollectionChange changeWithObject:rc.object
                                                                                      type:NSCollectionChangeRemove
                                                                                     index:rc.index
                                                                           associatedIndex:ic.index]];
                [insertions replaceObjectAtIndex:matchIdx
                                      withObject:[NSOrderedCollectionChange changeWithObject:ic.object
                                                                                        type:NSCollectionChangeInsert
                                                                                       index:ic.index
                                                                             associatedIndex:rc.index]];
            }
        }
    }

    NSMutableArray *changes = [NSMutableArray arrayWithCapacity:[removals count] + [insertions count]];
    [changes addObjectsFromArray:removals];
    [changes addObjectsFromArray:insertions];
    return [[[NSOrderedCollectionDifference alloc] initWithChanges:changes] autorelease];
}

- (NSArray *)arrayByApplyingDifference:(NSOrderedCollectionDifference *)difference {
    if (difference == nil) return [[self copy] autorelease];
    NSMutableArray *result = [NSMutableArray arrayWithArray:self];

    NSArray *removals = [[difference removals] sortedArrayUsingComparator:^NSComparisonResult(NSOrderedCollectionChange *a, NSOrderedCollectionChange *b) {
        if (a.index > b.index) return NSOrderedAscending;
        if (a.index < b.index) return NSOrderedDescending;
        return NSOrderedSame;
    }];
    for (NSOrderedCollectionChange *c in removals) {
        if (c.index >= [result count]) return nil;
        [result removeObjectAtIndex:c.index];
    }

    NSArray *insertions = [[difference insertions] sortedArrayUsingComparator:^NSComparisonResult(NSOrderedCollectionChange *a, NSOrderedCollectionChange *b) {
        if (a.index < b.index) return NSOrderedAscending;
        if (a.index > b.index) return NSOrderedDescending;
        return NSOrderedSame;
    }];
    for (NSOrderedCollectionChange *c in insertions) {
        if (c.index > [result count]) return nil;
        if (c.object == nil) return nil;
        [result insertObject:c.object atIndex:c.index];
    }

    return [[result copy] autorelease];
}

@end
