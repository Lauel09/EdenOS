/* ravynOS NSCache: API per macOS SDK Foundation/NSCache.h. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>

@class NSCache;
@class NSMutableArray;

@protocol NSCacheDelegate <NSObject>
@optional
- (void)cache:(NSCache *)cache willEvictObject:(id)obj;
@end

@interface NSCache : NSObject {
    NSString *_name;
    id _delegate;
    NSMutableArray *_entries;
    NSUInteger _totalCost;
    NSUInteger _totalCostLimit;
    NSUInteger _countLimit;
    BOOL _evictsObjectsWithDiscardedContent;
}

@property (copy) NSString *name;
@property (assign) id<NSCacheDelegate> delegate;
@property NSUInteger totalCostLimit;
@property NSUInteger countLimit;
@property BOOL evictsObjectsWithDiscardedContent;

- (id)objectForKey:(id)key;
- (void)setObject:(id)obj forKey:(id)key;
- (void)setObject:(id)obj forKey:(id)key cost:(NSUInteger)g;
- (void)removeObjectForKey:(id)key;
- (void)removeAllObjects;

@end
