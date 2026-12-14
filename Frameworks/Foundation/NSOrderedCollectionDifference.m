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

@end
