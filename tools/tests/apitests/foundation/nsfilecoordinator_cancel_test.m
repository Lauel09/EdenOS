// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// API test for NSFileCoordinator cancel() (#330).
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>

#ifndef NSUserCancelledError
#define NSUserCancelledError 3072
#endif

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *name) {
    if (cond) {
        g_pass++;
    } else {
        fprintf(stderr, "FAIL: %s\n", name);
        g_fail++;
    }
}

int main(void) {
    @autoreleasepool {
        NSString *path = [NSTemporaryDirectory()
            stringByAppendingPathComponent:[NSString stringWithFormat:@"fc_cancel_%d.txt",
                                                                      (int)getpid()]];
        NSURL *url = [NSURL fileURLWithPath:path];
        [@"hello" writeToURL:url atomically:YES encoding:NSUTF8StringEncoding error:nil];

        /* 1. Pre-cancelled reading coordination */
        NSFileCoordinator *c1 = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        [c1 cancel];
        NSError *err1 = nil;
        __block BOOL ran1 = NO;
        [c1 coordinateReadingItemAtURL:url
                               options:0
                                 error:&err1
                            byAccessor:^(NSURL *u) {
                                (void)u;
                                ran1 = YES;
                            }];
        check(!ran1, "pre-cancel read does not run accessor");
        check([[err1 domain] isEqualToString:NSCocoaErrorDomain] &&
                  [err1 code] == NSUserCancelledError,
              "pre-cancel read sets NSUserCancelledError");
        [c1 release];

        /* 2. Pre-cancelled writing coordination */
        NSFileCoordinator *c2 = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        [c2 cancel];
        NSError *err2 = nil;
        __block BOOL ran2 = NO;
        [c2 coordinateWritingItemAtURL:url
                               options:0
                                 error:&err2
                            byAccessor:^(NSURL *u) {
                                (void)u;
                                ran2 = YES;
                            }];
        check(!ran2, "pre-cancel write does not run accessor");
        check([[err2 domain] isEqualToString:NSCocoaErrorDomain] &&
                  [err2 code] == NSUserCancelledError,
              "pre-cancel write sets NSUserCancelledError");
        [c2 release];

        /* 3. Pre-cancelled intents coordination */
        NSFileCoordinator *c3 = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        [c3 cancel];
        __block BOOL ran3 = NO;
        __block NSError *err3 = nil;
        NSFileAccessIntent *intent = [NSFileAccessIntent readingIntentWithURL:url options:0];
        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        [c3 coordinateAccessWithIntents:[NSArray arrayWithObject:intent]
                                  queue:q
                             byAccessor:^(NSError *e) {
                                 ran3 = YES;
                                 err3 = [e retain];
                             }];
        [q waitUntilAllOperationsAreFinished];
        check(ran3, "pre-cancel intents delivers error to accessor");
        check([[err3 domain] isEqualToString:NSCocoaErrorDomain] &&
                  [err3 code] == NSUserCancelledError,
              "pre-cancel intents passes NSUserCancelledError");
        [err3 release];
        [q release];
        [c3 release];

        /* 4. Pre-cancelled prepareForReadingItemsAtURLs */
        NSFileCoordinator *c4 = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        [c4 cancel];
        NSError *err4 = nil;
        __block BOOL ran4 = NO;
        [c4 prepareForReadingItemsAtURLs:[NSArray arrayWithObject:url]
                                 options:0
                      writingItemsAtURLs:[NSArray array]
                                 options:0
                                   error:&err4
                              byAccessor:^(void (^done)(void)) {
                                  ran4 = YES;
                                  done();
                              }];
        check(!ran4, "pre-cancel prepare does not run accessor");
        check([[err4 domain] isEqualToString:NSCocoaErrorDomain] &&
                  [err4 code] == NSUserCancelledError,
              "pre-cancel prepare sets NSUserCancelledError");
        [c4 release];

        [[NSFileManager defaultManager] removeItemAtURL:url error:nil];
    }
    printf("PASS=%d FAILS=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
