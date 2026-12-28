/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <unistd.h>

@interface DNMainThreadObserver : NSObject
@property (nonatomic, assign) int count;
@property (nonatomic, assign) BOOL onMainThread;
@end

@implementation DNMainThreadObserver
- (void)onNote:(NSNotification *)n {
    (void)n;
    self.count++;
    self.onMainThread = [NSThread isMainThread];
}
@end

int main(void) {
    @autoreleasepool {
        NSString *name = [NSString stringWithFormat:@"org.edenos.test.distmain.%d", (int)getpid()];
        DNMainThreadObserver *obs = [[DNMainThreadObserver alloc] init];
        NSDistributedNotificationCenter *dc = [NSDistributedNotificationCenter defaultCenter];
        [dc addObserver:obs selector:@selector(onNote:) name:name object:nil];

        dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
            [[NSDistributedNotificationCenter defaultCenter]
                postNotificationName:name
                              object:nil
                            userInfo:nil
                  deliverImmediately:YES];
        });

        NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:3.0];
        while (obs.count == 0 && [deadline timeIntervalSinceNow] > 0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
        [dc removeObserver:obs];

        if (obs.count != 1 || !obs.onMainThread) {
            fprintf(stderr, "FAIL: count=%d onMainThread=%d\n", obs.count, (int)obs.onMainThread);
            return 1;
        }
        printf("PASS: NSDistributedNotificationCenter delivers on main thread\n");
        return 0;
    }
}
