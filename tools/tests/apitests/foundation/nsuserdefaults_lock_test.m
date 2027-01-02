// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// NSUserDefaults must notify outside its lock, on the setter thread, and keep
// defaults safe while other threads read and write.

#import <Foundation/Foundation.h>
#include <locale.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_stage = 0;

static void failAlarm(int sig) {
    (void)sig;
    if (g_stage == 2) {
        static const char msg[] = "CHECK concurrent_set_read: FAIL\nFAILS=1\n";
        (void)write(1, msg, sizeof(msg) - 1);
    } else {
        static const char msg[] = "CHECK observer_waits_for_reader: FAIL\nFAILS=1\n";
        (void)write(1, msg, sizeof(msg) - 1);
    }
    _exit(1);
}

static int g_fails = 0;

static void check(const char *key, int ok) {
    printf("CHECK %s: %s\n", key, ok ? "YES" : "FAIL");
    fflush(stdout);
    if (!ok)
        g_fails++;
}

static void checkValue(const char *key, const char *value, const char *expect) {
    printf("CHECK %s: %s\n", key, value ? value : "nil");
    fflush(stdout);
    if (strcmp(value ? value : "nil", expect) != 0)
        g_fails++;
}

@interface Obs : NSObject {
  @public
    NSUserDefaults *ud;
    NSString *key;
    int count;
    BOOL onMain;
    BOOL sameThread;
    pthread_t poster;
    NSString *readBack;
    BOOL waitForReader;
    NSCondition *cond;
    BOOL readerDone;
    BOOL readerFinished;
    NSString *readerValue;
}
- (void)changed:(NSNotification *)note;
- (void)readWorker:(id)arg;
- (void)reset;
@end

@implementation Obs
- (void)reset {
    count = 0;
    onMain = NO;
    sameThread = NO;
    [readBack release];
    readBack = nil;
}
- (void)changed:(NSNotification *)note {
    (void)note;
    if (waitForReader) {
        readerDone = NO;
        readerFinished = NO;
        [NSThread detachNewThreadSelector:@selector(readWorker:) toTarget:self withObject:nil];
        [cond lock];
        while (!readerDone)
            [cond wait];
        readerFinished = YES;
        [cond unlock];
        return;
    }
    count++;
    onMain = [NSThread isMainThread];
    sameThread = pthread_equal(pthread_self(), poster) ? YES : NO;
    NSString *copy = [[ud stringForKey:key] copy];
    [readBack release];
    readBack = copy;
}
- (void)readWorker:(id)arg {
    (void)arg;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *value = [[ud stringForKey:key] copy];
    [cond lock];
    [readerValue release];
    readerValue = value;
    readerDone = YES;
    [cond signal];
    [cond unlock];
    [pool drain];
}
@end

@interface Poster : NSObject {
  @public
    Obs *obs;
    NSString *value;
    NSCondition *cond;
    BOOL done;
}
- (void)run:(id)arg;
@end

@implementation Poster
- (void)run:(id)arg {
    (void)arg;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    obs->poster = pthread_self();
    [obs->ud setObject:value forKey:obs->key];
    [cond lock];
    done = YES;
    [cond signal];
    [cond unlock];
    [pool drain];
}
@end

static NSUserDefaults *gStressUD;
static volatile int gWorkersDone = 0;

@interface Worker : NSObject {
  @public
    BOOL isWriter;
    int index;
}
- (void)run:(id)arg;
@end

@implementation Worker
- (void)run:(id)arg {
    (void)arg;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *key = @"StressKey";
    int i;
    if (isWriter) {
        for (i = 0; i < 120; i++) {
            if (i & 1) {
                [gStressUD setObject:[NSString stringWithFormat:@"value-%d-%d", index, i]
                              forKey:key];
            } else {
                [gStressUD removeObjectForKey:key];
            }
        }
    } else {
        for (i = 0; i < 120; i++) {
            NSDictionary *rep = [gStressUD dictionaryRepresentation];
            (void)[rep objectForKey:key];
            (void)[rep count];
            (void)[gStressUD objectForKey:key];
            (void)[gStressUD stringForKey:key];
        }
    }
    [pool drain];
    __sync_add_and_fetch(&gWorkersDone, 1);
}
@end

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = failAlarm;
    sigaction(SIGALRM, &sa, NULL);
    alarm(10);

    NSString *suite =
        [NSString stringWithFormat:@"eden.defaults.lock.%d.%ld", (int)getpid(), (long)time(NULL)];
    NSUserDefaults *ud = [[NSUserDefaults alloc] initWithSuiteName:suite];
    Obs *obs = [[Obs alloc] init];
    obs->ud = ud;
    obs->key = @"LockProbeKey";
    obs->cond = [[NSCondition alloc] init];
    [[NSNotificationCenter defaultCenter] addObserver:obs
                                             selector:@selector(changed:)
                                                 name:NSUserDefaultsDidChangeNotification
                                               object:ud];

    obs->poster = pthread_self();
    [ud setObject:@"one" forKey:obs->key];
    check("notification_same_thread_as_setter", obs->sameThread);
    check("notification_on_main_when_set_on_main", obs->onMain);
    check("set_new_value_notifies_once", obs->count == 1);
    checkValue("observer_readback_on_set", [obs->readBack UTF8String], "one");

    [obs reset];
    obs->poster = pthread_self();
    [ud setObject:@"one" forKey:obs->key];
    check("equal_value_sends_notification", obs->count == 1);
    checkValue("observer_readback_on_equal_set", [obs->readBack UTF8String], "one");

    [obs reset];
    obs->poster = pthread_self();
    [ud removeObjectForKey:obs->key];
    check("remove_existing_key_sends_notification", obs->count == 1);
    checkValue("observer_readback_after_remove", [obs->readBack UTF8String], "nil");

    [obs reset];
    obs->poster = pthread_self();
    [ud removeObjectForKey:obs->key];
    check("remove_missing_key_sends_notification", obs->count == 1);

    [obs reset];
    Poster *poster = [[Poster alloc] init];
    poster->obs = obs;
    poster->value = @"two";
    poster->cond = obs->cond;
    [NSThread detachNewThreadSelector:@selector(run:) toTarget:poster withObject:nil];
    [obs->cond lock];
    while (!poster->done)
        [obs->cond wait];
    [obs->cond unlock];
    check("notification_same_thread_on_background", obs->sameThread);
    check("notification_not_on_main_from_background", !obs->onMain);
    checkValue("observer_readback_on_background_set", [obs->readBack UTF8String], "two");
    [poster release];

    alarm(0);
    g_stage = 1;
    alarm(10);
    [obs reset];
    obs->waitForReader = YES;
    obs->readerDone = NO;
    obs->readerFinished = NO;
    [obs->readerValue release];
    obs->readerValue = nil;
    [ud setObject:@"three" forKey:obs->key];
    alarm(0);
    BOOL readerOk = obs->readerFinished && [obs->readerValue isEqualToString:@"three"];
    check("observer_waits_for_reader", readerOk);
    obs->waitForReader = NO;

    [[NSNotificationCenter defaultCenter] removeObserver:obs];
    g_stage = 2;
    alarm(30);
    gStressUD = ud;
    gWorkersDone = 0;
    int i;
    for (i = 0; i < 8; i++) {
        Worker *w = [[Worker alloc] init];
        w->isWriter = (i % 2 == 0);
        w->index = i;
        [NSThread detachNewThreadSelector:@selector(run:) toTarget:w withObject:nil];
        [w release];
    }
    while (__sync_add_and_fetch(&gWorkersDone, 0) < 8) {
        [NSThread sleepForTimeInterval:0.001];
    }
    alarm(0);
    check("concurrent_set_read", __sync_add_and_fetch(&gWorkersDone, 0) == 8);

    [ud removePersistentDomainForName:suite];

    /* #333: initializing NSUserDefaults must not mutate the process C locale. */
    const char *locBefore = setlocale(LC_ALL, NULL);
    char savedLoc[128];
    snprintf(savedLoc, sizeof(savedLoc), "%s", locBefore ? locBefore : "");
    NSUserDefaults *freshUD = [[NSUserDefaults alloc] init];
    const char *locAfter = setlocale(LC_ALL, NULL);
    check("locale_unchanged_after_init", locAfter != NULL && strcmp(savedLoc, locAfter) == 0);
    [freshUD release];

    printf("FAILS=%d\n", g_fails);
    printf("FND-NSUSERDEFAULTS-LOCK-PROBE-DONE\n");
    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
