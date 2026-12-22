// SPDX-License-Identifier: MPL-2.0
// F47 NSOperationQueue/block diagnostic probe: runs blocks on the queue's
// worker thread, with object and block captures, and prints each step.

#import <Foundation/Foundation.h>
#include <stdio.h>

static NSCondition *gCond = nil;
static int gDone = 0;

static void signalDone(void)
{
    [gCond lock];
    gDone++;
    [gCond broadcast];
    [gCond unlock];
}

static void waitDone(void)
{
    [gCond lock];
    while (gDone == 0)
        [gCond wait];
    gDone = 0;
    [gCond unlock];
}

int main(void)
{
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);
        gCond = [[NSCondition alloc] init];
        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        [q setMaxConcurrentOperationCount:1];
        printf("step1\n");
        NSString *captured = [NSString stringWithFormat:@"hello %d", 42];
        void (^inner)(void) = ^{
            printf("inner %s\n", [captured UTF8String]);
            signalDone();
        };
        printf("step2\n");
        [q addOperation:[NSBlockOperation blockOperationWithBlock:inner]];
        printf("step3\n");
        waitDone();
        printf("step4\n");
        [q addOperation:[NSBlockOperation blockOperationWithBlock:^{
            printf("inner2\n");
            signalDone();
        }]];
        waitDone();
        printf("step5\n");
    }
    printf("after pool\n");
    return 0;
}
