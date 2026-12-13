#import <Foundation/Foundation.h>
#import "probeutil.h"

@interface EvictLog : NSObject <NSCacheDelegate> {
    NSMutableArray *_evicted;
}
- (NSArray *)evicted;
@end
@implementation EvictLog
- (instancetype)init {
    self = [super init];
    _evicted = [[NSMutableArray alloc] init];
    return self;
}
- (void)cache:(NSCache *)cache willEvictObject:(id)obj {
    [_evicted addObject:[NSString stringWithFormat:@"%s:%@", canonClass(obj), obj]];
}
- (NSArray *)evicted { return _evicted; }
@end

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        NSCache *c = [[NSCache alloc] init];
        printf("empty %d count %lu\n", [c objectForKey:@"k"] == nil, (unsigned long)0);
        printf("name0 %s\n", [[c name] UTF8String] ?: "(null)");
        [c setName:@"cache-name"];
        printf("name %s\n", [[c name] UTF8String]);
        [c setObject:@"v1" forKey:@"k1"];
        [c setObject:@"v2" forKey:@"k2" cost:5];
        printf("get %s %s miss %d\n", [[c objectForKey:@"k1"] UTF8String],
            [[c objectForKey:@"k2"] UTF8String], [c objectForKey:@"nope"] == nil);
        [c removeObjectForKey:@"k1"];
        printf("removed %d\n", [c objectForKey:@"k1"] == nil);

        NSMutableString *mk = [NSMutableString stringWithString:@"key"];
        [c setObject:@"copied" forKey:mk];
        [mk appendString:@"-changed"];
        printf("keycopy %s %s\n", [[c objectForKey:@"key"] UTF8String],
            [c objectForKey:@"key-changed"] == nil ? "nil" : "found");

        EvictLog *log = [[EvictLog alloc] init];
        [c setDelegate:log];
        [c removeObjectForKey:@"k2"];
        printf("del-after-remove %lu\n", (unsigned long)[[log evicted] count]);
        [c removeAllObjects];
        printf("all %d del %lu\n", [c objectForKey:@"key"] == nil, (unsigned long)[[log evicted] count]);

        NSCache *lim = [[NSCache alloc] init];
        EvictLog *log2 = [[EvictLog alloc] init];
        [lim setDelegate:log2];
        [lim setCountLimit:2];
        [lim setObject:@"a" forKey:@"a"];
        [lim setObject:@"b" forKey:@"b"];
        [lim setObject:@"c" forKey:@"c"];
        printf("lim count %lu a %d c %s evict %lu\n",
            (unsigned long)([lim objectForKey:@"a"] != nil) + ([lim objectForKey:@"b"] != nil) + ([lim objectForKey:@"c"] != nil),
            [lim objectForKey:@"a"] == nil, [[lim objectForKey:@"c"] UTF8String],
            (unsigned long)[[log2 evicted] count]);

        NSCache *cost = [[NSCache alloc] init];
        [cost setTotalCostLimit:10];
        [cost setObject:@"x" forKey:@"x" cost:6];
        [cost setObject:@"y" forKey:@"y" cost:6];
        printf("cost x %d y %d\n", [cost objectForKey:@"x"] == nil, [cost objectForKey:@"y"] == nil);
        printf("defaults %lu %lu %d\n", (unsigned long)[lim countLimit],
            (unsigned long)[lim totalCostLimit], [lim evictsObjectsWithDiscardedContent]);
    }
    return 0;
}
