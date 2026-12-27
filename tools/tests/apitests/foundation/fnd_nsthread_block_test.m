// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// Framework test: NSThread +detachNewThreadWithBlock: and -initWithBlock:
// must start worker threads that execute the block and exit cleanly.

#import <Foundation/Foundation.h>
#include <stdio.h>

int main(void) {
    int failures = 0;
    NSCondition *cond = [[NSCondition alloc] init];
    __block BOOL detachedRan = NO;
    __block BOOL mainThreadInDetached = YES;

    [NSThread detachNewThreadWithBlock:^{
        BOOL main = [NSThread isMainThread];
        [cond lock];
        mainThreadInDetached = main;
        detachedRan = YES;
        [cond signal];
        [cond unlock];
    }];

    [cond lock];
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5.0];
    while (!detachedRan && [deadline timeIntervalSinceNow] > 0) {
        [cond waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    }
    [cond unlock];
    BOOL detachedPass = detachedRan && !mainThreadInDetached;
    printf("CHECK detached_block_ran_off_main: %s\n", detachedPass ? "PASS" : "FAIL");
    if (!detachedPass)
        failures++;

    __block volatile BOOL startedRan = NO;
    __block volatile BOOL startedMain = YES;
    NSThread *thread = [[NSThread alloc] initWithBlock:^{
        startedMain = [NSThread isMainThread];
        startedRan = YES;
    }];
    printf("CHECK init_with_block_non_null: %s\n", thread != nil ? "PASS" : "FAIL");
    if (thread == nil)
        failures++;
    [thread start];
    NSDate *deadline2 = [NSDate dateWithTimeIntervalSinceNow:5.0];
    while (!startedRan && [deadline2 timeIntervalSinceNow] > 0) {
        [NSThread sleepForTimeInterval:0.01];
    }
    BOOL initPass = startedRan && !startedMain;
    printf("CHECK init_with_block_executed_off_main: %s\n", initPass ? "PASS" : "FAIL");
    if (!initPass)
        failures++;
    [thread release];

    printf("FAILS=%d\n", failures);
    printf("HB-FND-NSThread-BLOCK-DONE\n");
    return failures == 0 ? 0 : 1;
}
