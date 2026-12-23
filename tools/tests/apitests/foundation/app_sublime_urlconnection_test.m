/* SPDX-License-Identifier: MPL-2.0 */
/* APP-SUBLIME-TEXT-11 differential parity test:
 * NSURLConnection + HTTPS URLProtocol runloop delivery, cancellation,
 * optional delegate method guards, and sendSynchronousRequest: lifecycle. */

#import <Foundation/Foundation.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <unistd.h>

static int g_fails = 0;

static void check_int(const char *name, int got, int want) {
    if (got == want) {
        printf("CHECK %s: %d\n", name, got);
    } else {
        printf("FAIL: %s got=%d want=%d\n", name, got, want);
        g_fails++;
    }
}

static NSURL *make_failing_https_url(NSString *path) {
    NSURLComponents *comp = [[[NSURLComponents alloc] init] autorelease];
    [comp setScheme:@"https"];
    [comp setHost:@"127.0.0.1"];
    [comp setPort:[NSNumber numberWithInt:1]];
    [comp setPath:path];
    return [comp URL];
}

@interface FailingDelegate : NSObject {
  @public
    pthread_t expectedThread;
    atomic_int failCount;
    atomic_int anyCallbackCount;
    atomic_int onExpectedThread;
    atomic_int isMainThreadAtFail;
    atomic_int errorNonNull;
    atomic_int errorValid;
    atomic_int *deallocCounter;
}
@end

@implementation FailingDelegate

- (void)dealloc {
    if (deallocCounter) {
        atomic_fetch_add(deallocCounter, 1);
    }
    [super dealloc];
}

- (void)connection:(NSURLConnection *)connection didReceiveResponse:(NSURLResponse *)response {
    (void)connection;
    (void)response;
    atomic_fetch_add(&anyCallbackCount, 1);
}

- (void)connection:(NSURLConnection *)connection didReceiveData:(NSData *)data {
    (void)connection;
    (void)data;
    atomic_fetch_add(&anyCallbackCount, 1);
}

- (void)connectionDidFinishLoading:(NSURLConnection *)connection {
    (void)connection;
    atomic_fetch_add(&anyCallbackCount, 1);
}

- (void)connection:(NSURLConnection *)connection didFailWithError:(NSError *)error {
    (void)connection;
    atomic_fetch_add(&anyCallbackCount, 1);
    atomic_fetch_add(&failCount, 1);
    if (pthread_equal(pthread_self(), expectedThread) != 0) {
        atomic_store(&onExpectedThread, 1);
    }
    atomic_store(&isMainThreadAtFail, [NSThread isMainThread] ? 1 : 0);
    if (error != nil) {
        atomic_store(&errorNonNull, 1);
        if ([[error domain] length] > 0 && [error code] != 0) {
            atomic_store(&errorValid, 1);
        }
    }
}

@end

@interface MinimalDelegate : NSObject {
  @public
    atomic_int *deallocCounter;
}
@end

@implementation MinimalDelegate

- (void)dealloc {
    if (deallocCounter) {
        atomic_fetch_add(deallocCounter, 1);
    }
    [super dealloc];
}

@end

typedef struct {
    atomic_int done;
    atomic_int failCount;
    atomic_int onWorkerThread;
    atomic_int notMainThread;
    atomic_int errorNonNull;
    atomic_int deallocCount;
} WorkerResult;

static void *worker_thread_main(void *ctx) {
    WorkerResult *wr = (WorkerResult *)ctx;
    @autoreleasepool {
        NSURL *url = make_failing_https_url(@"/fail-worker");
        NSURLRequest *req = [NSURLRequest requestWithURL:url
                                             cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                         timeoutInterval:2.0];
        FailingDelegate *del = [[FailingDelegate alloc] init];
        del->expectedThread = pthread_self();
        del->deallocCounter = &wr->deallocCount;

        NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                                delegate:del
                                                        startImmediately:NO];
        [conn scheduleInRunLoop:[NSRunLoop currentRunLoop] forMode:NSDefaultRunLoopMode];
        [conn start];

        NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5.0];
        while (atomic_load(&del->failCount) == 0 && [deadline timeIntervalSinceNow] > 0.0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }

        atomic_store(&wr->failCount, atomic_load(&del->failCount));
        atomic_store(&wr->onWorkerThread, atomic_load(&del->onExpectedThread));
        atomic_store(&wr->notMainThread, atomic_load(&del->isMainThreadAtFail) == 0 ? 1 : 0);
        atomic_store(&wr->errorNonNull, atomic_load(&del->errorNonNull));

        [conn release];
        [del release];

        NSDate *deallocDeadline = [NSDate dateWithTimeIntervalSinceNow:1.0];
        while (atomic_load(&wr->deallocCount) == 0 &&
               [deallocDeadline timeIntervalSinceNow] > 0.0) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
    }
    atomic_store(&wr->done, 1);
    return NULL;
}

int main(void) {
    @autoreleasepool {
        /* (a1) Failing HTTPS request on main NSRunLoop delivers didFailWithError: on main thread. */
        {
            atomic_int mainDealloc = 0;
            int failCount = 0;
            int onMain = 0;
            int isMain = 0;
            int errNonNull = 0;
            int errValid = 0;

            @autoreleasepool {
                NSURL *url = make_failing_https_url(@"/fail-main");
                NSURLRequest *req =
                    [NSURLRequest requestWithURL:url
                                     cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                 timeoutInterval:2.0];
                FailingDelegate *del = [[FailingDelegate alloc] init];
                del->expectedThread = pthread_self();
                del->deallocCounter = &mainDealloc;

                NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                                        delegate:del
                                                                startImmediately:YES];

                NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5.0];
                while (atomic_load(&del->failCount) == 0 && [deadline timeIntervalSinceNow] > 0.0) {
                    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                             beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
                }

                failCount = atomic_load(&del->failCount);
                onMain = atomic_load(&del->onExpectedThread);
                isMain = atomic_load(&del->isMainThreadAtFail);
                errNonNull = atomic_load(&del->errorNonNull);
                errValid = atomic_load(&del->errorValid);

                [conn release];
                [del release];
            }

            NSDate *deallocDeadline = [NSDate dateWithTimeIntervalSinceNow:1.0];
            while (atomic_load(&mainDealloc) == 0 && [deallocDeadline timeIntervalSinceNow] > 0.0) {
                [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                         beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
            }

            check_int("main_fail_delivered", failCount, 1);
            check_int("main_fail_on_scheduled_thread", onMain, 1);
            check_int("main_fail_is_main_thread", isMain, 1);
            check_int("main_fail_error_nonnull", errNonNull, 1);
            check_int("main_fail_error_valid", errValid, 1);
            check_int("main_delegate_deallocated", atomic_load(&mainDealloc), 1);
        }

        /* (a2) Failing HTTPS request scheduled on a worker thread NSRunLoop delivers on that worker thread. */
        {
            WorkerResult wr;
            memset(&wr, 0, sizeof(wr));
            pthread_t tid;
            int prc = pthread_create(&tid, NULL, worker_thread_main, &wr);
            if (prc == 0) {
                pthread_join(tid, NULL);
            }
            check_int("worker_thread_done", atomic_load(&wr.done), 1);
            check_int("worker_fail_delivered", atomic_load(&wr.failCount), 1);
            check_int("worker_fail_on_scheduled_thread", atomic_load(&wr.onWorkerThread), 1);
            check_int("worker_fail_not_main_thread", atomic_load(&wr.notMainThread), 1);
            check_int("worker_fail_error_nonnull", atomic_load(&wr.errorNonNull), 1);
            check_int("worker_delegate_deallocated", atomic_load(&wr.deallocCount), 1);
        }

        /* (b) Immediate cancel guarantees zero callbacks and releases delegate cleanly. */
        {
            atomic_int cancelDealloc = 0;
            int cbAfterCancel = -1;

            @autoreleasepool {
                NSURL *url = make_failing_https_url(@"/cancel-immediately");
                NSURLRequest *req =
                    [NSURLRequest requestWithURL:url
                                     cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                 timeoutInterval:2.0];
                FailingDelegate *del = [[FailingDelegate alloc] init];
                del->expectedThread = pthread_self();
                del->deallocCounter = &cancelDealloc;

                NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                                        delegate:del
                                                                startImmediately:YES];
                [conn cancel];
                [conn release];

                /* Spin runloop briefly while keeping del alive to observe any stray callback. */
                NSDate *spinEnd = [NSDate dateWithTimeIntervalSinceNow:0.5];
                while ([spinEnd timeIntervalSinceNow] > 0.0) {
                    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                             beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
                }
                cbAfterCancel = atomic_load(&del->anyCallbackCount);
                [del release];
            }

            /* Run a brief extra spin after delegate is deallocated to prove no UAF / crash. */
            NSDate *postDeallocEnd = [NSDate dateWithTimeIntervalSinceNow:0.2];
            while ([postDeallocEnd timeIntervalSinceNow] > 0.0) {
                [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                         beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
            }

            check_int("cancel_zero_callbacks", cbAfterCancel, 0);
            check_int("cancel_delegate_deallocated", atomic_load(&cancelDealloc), 1);
        }

        /* (c) Delegate missing optional methods (didReceiveData:/didFailWithError:) does not crash. */
        {
            atomic_int minDealloc = 0;
            @autoreleasepool {
                NSURL *url = make_failing_https_url(@"/minimal-delegate");
                NSURLRequest *req =
                    [NSURLRequest requestWithURL:url
                                     cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                 timeoutInterval:2.0];
                MinimalDelegate *del = [[MinimalDelegate alloc] init];
                del->deallocCounter = &minDealloc;

                NSURLConnection *conn = [[NSURLConnection alloc] initWithRequest:req
                                                                        delegate:del
                                                                startImmediately:YES];
                [del release];

                NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:5.0];
                while (atomic_load(&minDealloc) == 0 && [deadline timeIntervalSinceNow] > 0.0) {
                    [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                             beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
                }
                [conn release];
            }
            check_int("minimal_delegate_no_crash", 1, 1);
            check_int("minimal_delegate_deallocated", atomic_load(&minDealloc), 1);
        }

        /* (d) sendSynchronousRequest: on failing URL returns nil + non-nil NSError without double-release. */
        {
            int dataNil = 0;
            int errNonNull = 0;
            int errValid = 0;
            int repeatOk = 0;

            for (int iter = 0; iter < 2; iter++) {
                @autoreleasepool {
                    NSURL *url = make_failing_https_url(@"/sync-fail");
                    NSURLRequest *req =
                        [NSURLRequest requestWithURL:url
                                         cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                     timeoutInterval:2.0];
                    NSURLResponse *resp = nil;
                    NSError *err = nil;
                    NSData *data = [NSURLConnection sendSynchronousRequest:req
                                                         returningResponse:&resp
                                                                     error:&err];
                    if (iter == 0) {
                        dataNil = (data == nil) ? 1 : 0;
                        errNonNull = (err != nil) ? 1 : 0;
                        errValid =
                            (err != nil && [[err domain] length] > 0 && [err code] != 0) ? 1 : 0;
                    } else {
                        repeatOk = (data == nil && err != nil) ? 1 : 0;
                    }
                }
            }

            check_int("sync_fail_data_nil", dataNil, 1);
            check_int("sync_fail_error_nonnull", errNonNull, 1);
            check_int("sync_fail_error_valid", errValid, 1);
            check_int("sync_fail_repeat_no_double_release", repeatOk, 1);
        }
    }

    printf("FAILS=%d\n", g_fails);
    printf("APP-SUBLIME-TEXT-11-PROBE-DONE\n");
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
