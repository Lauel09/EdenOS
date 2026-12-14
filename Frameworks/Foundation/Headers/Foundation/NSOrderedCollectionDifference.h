/* ravynOS NSOrderedCollectionDifference: API per macOS SDK
   Foundation/NSOrderedCollectionDifference.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSRange.h>
#import <Foundation/NSEnumerator.h>

@class NSArray, NSIndexSet, NSOrderedCollectionChange;

typedef NSUInteger NSOrderedCollectionDifferenceCalculationOptions;
enum {
    NSOrderedCollectionDifferenceCalculationOmitInsertedObjects = (1 << 0UL),
    NSOrderedCollectionDifferenceCalculationOmitRemovedObjects = (1 << 1UL),
    NSOrderedCollectionDifferenceCalculationInferMoves = (1 << 2UL)
};

@interface NSOrderedCollectionDifference : NSObject <NSFastEnumeration> {
    NSArray *_insertions;
    NSArray *_removals;
}

- (instancetype)initWithChanges:(NSArray *)changes;
- (instancetype)initWithInsertIndexes:(NSIndexSet *)inserts
                     insertedObjects:(NSArray *)insertedObjects
                       removeIndexes:(NSIndexSet *)removes
                      removedObjects:(NSArray *)removedObjects
                   additionalChanges:(NSArray *)changes;
- (instancetype)initWithInsertIndexes:(NSIndexSet *)inserts
                     insertedObjects:(NSArray *)insertedObjects
                       removeIndexes:(NSIndexSet *)removes
                      removedObjects:(NSArray *)removedObjects;

@property (readonly, copy) NSArray *insertions;
@property (readonly, copy) NSArray *removals;
@property (readonly) BOOL hasChanges;

- (NSOrderedCollectionDifference *)differenceByTransformingChangesWithBlock:(NSOrderedCollectionChange * (^)(NSOrderedCollectionChange *))block;
- (instancetype)inverseDifference;

@end
