#import <Foundation/Foundation.h>
#import "probeutil.h"

@interface DiffObserver : NSObject {
    int _count;
    NSString *_lastName;
    id _lastObject;
    NSDictionary *_lastInfo;
}
- (int)count;
- (NSString *)lastName;
- (id)lastObject;
- (NSDictionary *)lastInfo;
@end

@implementation DiffObserver
- (void)note:(NSNotification *)n {
    _count++;
    [_lastName release];
    _lastName = [[n name] copy];
    _lastObject = [[n object] retain];
    [_lastInfo release];
    _lastInfo = [[n userInfo] copy];
}
- (int)count { return _count; }
- (NSString *)lastName { return _lastName; }
- (id)lastObject { return _lastObject; }
- (NSDictionary *)lastInfo { return _lastInfo; }
- (void)dealloc { [_lastName release]; [_lastObject release]; [_lastInfo release]; [super dealloc]; }
@end

int main(void) {
    @autoreleasepool {
        NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
        printf("default same=%d\n", nc == [NSNotificationCenter defaultCenter]);
        DiffObserver *obs = [[DiffObserver alloc] init];
        [nc addObserver:obs selector:@selector(note:) name:@"diffcf.n1" object:nil];

        [nc postNotificationName:@"diffcf.n1" object:nil];
        printf("n1 count=%d name=%s\n", [obs count], [[obs lastName] UTF8String]);
        [nc postNotificationName:@"diffcf.n2" object:nil];
        printf("n2 count=%d\n", [obs count]);
        [nc postNotificationName:@"diffcf.n1" object:@"foo" userInfo:@{@"b": @(2), @"a": @(1)}];
        printf("n1b count=%d object=%s infoa=%ld infob=%ld\n", [obs count],
            [[obs lastObject] UTF8String],
            (long)[[[obs lastInfo] objectForKey:@"a"] integerValue],
            (long)[[[obs lastInfo] objectForKey:@"b"] integerValue]);

        [nc removeObserver:obs name:@"diffcf.n1" object:nil];
        [nc postNotificationName:@"diffcf.n1" object:nil];
        printf("removed count=%d\n", [obs count]);

        __block int blockCount = 0;
        id token = [nc addObserverForName:@"diffcf.block" object:nil queue:nil usingBlock:^(NSNotification *n) {
            blockCount++;
        }];
        [nc postNotificationName:@"diffcf.block" object:nil];
        printf("block count=%d\n", blockCount);
        [nc removeObserver:token];
        [nc postNotificationName:@"diffcf.block" object:nil];
        printf("blockRemoved count=%d\n", blockCount);

        NSNotification *note = [NSNotification notificationWithName:@"diffcf.n3" object:nil userInfo:@{@"k": @"v"}];
        DiffObserver *obs2 = [[DiffObserver alloc] init];
        [nc addObserver:obs2 selector:@selector(note:) name:@"diffcf.n3" object:nil];
        [nc postNotification:note];
        printf("n3 count=%d info=%s\n", [obs2 count], [[[[obs2 lastInfo] objectForKey:@"k"] description] UTF8String]);
        [nc removeObserver:obs2];

        [obs release];
        [obs2 release];
    }
    return 0;
}
