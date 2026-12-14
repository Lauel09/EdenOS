/* ravynOS NSOrderedCollectionChange: API per macOS SDK
   Foundation/NSOrderedCollectionChange.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSObjCRuntime.h>

typedef NSInteger NSCollectionChangeType;
enum {
    NSCollectionChangeInsert,
    NSCollectionChangeRemove
};

@interface NSOrderedCollectionChange : NSObject {
    id _object;
    NSCollectionChangeType _changeType;
    NSUInteger _index;
    NSUInteger _associatedIndex;
}

+ (NSOrderedCollectionChange *)changeWithObject:(id)anObject
                                           type:(NSCollectionChangeType)type
                                          index:(NSUInteger)index;
+ (NSOrderedCollectionChange *)changeWithObject:(id)anObject
                                           type:(NSCollectionChangeType)type
                                          index:(NSUInteger)index
                                associatedIndex:(NSUInteger)associatedIndex;

@property (readonly) id object;
@property (readonly) NSCollectionChangeType changeType;
@property (readonly) NSUInteger index;
@property (readonly) NSUInteger associatedIndex;

@end
