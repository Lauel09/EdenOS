#import <CoreData/NSAtomicStore.h>

@interface NSInMemoryPersistentStore : NSAtomicStore {
    NSInteger _nextReferenceObject;
}

@end
