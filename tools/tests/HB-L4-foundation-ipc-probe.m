/* SPDX-License-Identifier: MPL-2.0 */
/* HB-L4-foundation-ipc-probe.m -- 2-process Objective-C guest probe verifying:
 *   1. NSDistributedNotificationCenter <-> live distnoted (deliver + payload + removeObserver)
 *   2. NSUserDefaults <-> live cfprefsd (standardUserDefaults + suite + persistentDomainForName)
 */
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSDistributedNotificationCenter.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSUserDefaults.h>
#import <dispatch/dispatch.h>
#import <spawn.h>
#import <stdio.h>
#import <string.h>
#import <sys/wait.h>
#import <unistd.h>

extern char **environ;

static NSString *const kDistName = @"com.eden.hb-l4.distnote";
static NSString *const kDistObj = @"hb-l4-obj";
static NSString *const kSuiteName = @"com.eden.hb-l4.suite";

@interface HBProbeObserver : NSObject {
@public
    int _count;
    NSString *_lastName;
    NSString *_lastObject;
    NSDictionary *_lastUserInfo;
    dispatch_semaphore_t _sem;
}
- (instancetype)initWithSemaphore:(dispatch_semaphore_t)sem;
- (void)onDistNote:(NSNotification *)note;
@end

@implementation HBProbeObserver
- (instancetype)initWithSemaphore:(dispatch_semaphore_t)sem {
    self = [super init];
    if (self) {
        _sem = sem;
    }
    return self;
}
- (void)onDistNote:(NSNotification *)note {
    @synchronized(self) {
        _count++;
        _lastName = [[note name] copy];
        _lastObject = [[note object] copy];
        _lastUserInfo = [[note userInfo] copy];
    }
    if (_sem) dispatch_semaphore_signal(_sem);
}
@end

static int spawn_self(const char *argv0, const char *mode) {
    char *const args[] = { (char *)argv0, (char *)mode, NULL };
    pid_t pid = 0;
    int err = posix_spawn(&pid, argv0, NULL, NULL, args, environ);
    if (err != 0) {
        fprintf(stderr, "FAIL: posix_spawn(%s) err=%d\n", mode, err);
        return -1;
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "FAIL: child(%s) status=0x%x\n", mode, status);
        return -1;
    }
    return 0;
}

static int run_child_post(void) {
    @autoreleasepool {
        NSDistributedNotificationCenter *dc = [NSDistributedNotificationCenter defaultCenter];
        NSDictionary *info = [NSDictionary dictionaryWithObjectsAndKeys:
            @"hello-eden", @"msg",
            [NSNumber numberWithLongLong:42], @"count",
            [NSNumber numberWithBool:YES], @"flag",
            nil];
        [dc postNotificationName:kDistName object:kDistObj userInfo:info deliverImmediately:YES];
        return 0;
    }
}

static int run_child_post_second(void) {
    @autoreleasepool {
        NSDistributedNotificationCenter *dc = [NSDistributedNotificationCenter defaultCenter];
        NSDictionary *info = [NSDictionary dictionaryWithObject:@"after-remove" forKey:@"msg"];
        [dc postNotificationName:kDistName
                          object:kDistObj
                        userInfo:info
                         options:NSDistributedNotificationDeliverImmediately];
        return 0;
    }
}

static int run_child_defaults_write(void) {
    @autoreleasepool {
        NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
        [ud setObject:@"eden-cfprefsd-val" forKey:@"hb_l4_str"];
        [ud setInteger:1337 forKey:@"hb_l4_int"];
        [ud setBool:YES forKey:@"hb_l4_bool"];
        [ud setObject:[NSDictionary dictionaryWithObject:@"nested-ok" forKey:@"k"] forKey:@"hb_l4_dict"];
        if (![ud synchronize]) {
            fprintf(stderr, "FAIL: child standardUserDefaults synchronize returned NO\n");
            return 1;
        }
        NSUserDefaults *suite = [[NSUserDefaults alloc] initWithSuiteName:kSuiteName];
        [suite setObject:@"suite-cfprefsd-val" forKey:@"suite_key"];
        if (![suite synchronize]) {
            fprintf(stderr, "FAIL: child suite synchronize returned NO\n");
            return 1;
        }
        return 0;
    }
}

int main(int argc, char **argv) {
    if (argc >= 2) {
        if (strcmp(argv[1], "--child-post") == 0) return run_child_post();
        if (strcmp(argv[1], "--child-post-2") == 0) return run_child_post_second();
        if (strcmp(argv[1], "--child-defaults") == 0) return run_child_defaults_write();
    }

    @autoreleasepool {
        /* Pre-instantiate standardUserDefaults in Process B BEFORE Process A writes */
        NSUserDefaults *std = [NSUserDefaults standardUserDefaults];
        [std removeObjectForKey:@"hb_l4_str"];
        [std removeObjectForKey:@"hb_l4_int"];
        [std removeObjectForKey:@"hb_l4_bool"];
        [std removeObjectForKey:@"hb_l4_dict"];
        [std synchronize];

        /* --- Part 1: NSDistributedNotificationCenter <-> live distnoted --- */
        NSDistributedNotificationCenter *dc = [NSDistributedNotificationCenter defaultCenter];
        if (!dc || dc != [NSDistributedNotificationCenter notificationCenterForType:NSLocalNotificationCenterType]) {
            fprintf(stderr, "FAIL: defaultCenter singleton mismatch\n");
            return 1;
        }
        [dc setSuspended:YES];
        if (![dc suspended]) {
            fprintf(stderr, "FAIL: setSuspended:YES did not stick\n");
            return 1;
        }
        [dc setSuspended:NO];
        if ([dc suspended]) {
            fprintf(stderr, "FAIL: setSuspended:NO did not stick\n");
            return 1;
        }

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        HBProbeObserver *obs = [[HBProbeObserver alloc] initWithSemaphore:sem];
        [dc addObserver:obs selector:@selector(onDistNote:) name:kDistName object:kDistObj];

        /* Spawn Process A to post live distributed notification */
        if (spawn_self(argv[0], "--child-post") != 0) return 1;

        long waited = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 10LL * NSEC_PER_SEC));
        if (waited != 0) {
            fprintf(stderr, "FAIL: timed out waiting for distributed notification\n");
            return 1;
        }
        if (obs->_count != 1) {
            fprintf(stderr, "FAIL: expected count=1 got %d\n", obs->_count);
            return 1;
        }
        if (![obs->_lastName isEqualToString:kDistName] || ![obs->_lastObject isEqualToString:kDistObj]) {
            fprintf(stderr, "FAIL: name/object mismatch\n");
            return 1;
        }
        NSString *msg = [obs->_lastUserInfo objectForKey:@"msg"];
        NSNumber *cnt = [obs->_lastUserInfo objectForKey:@"count"];
        NSNumber *flg = [obs->_lastUserInfo objectForKey:@"flag"];
        if (![msg isEqualToString:@"hello-eden"] || [cnt longLongValue] != 42 || ![flg boolValue]) {
            fprintf(stderr, "FAIL: userInfo mismatch msg=%s cnt=%lld flag=%d\n",
                    msg ? [msg UTF8String] : "(nil)",
                    cnt ? [cnt longLongValue] : -1LL,
                    flg ? (int)[flg boolValue] : -1);
            return 1;
        }
        printf("PASS: NSDistributedNotificationCenter cross-process delivery + userInfo\n");

        /* Remove observer and verify delivery stops */
        [dc removeObserver:obs name:kDistName object:kDistObj];
        if (spawn_self(argv[0], "--child-post-2") != 0) return 1;
        long secondWait = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 1500LL * NSEC_PER_MSEC));
        if (secondWait == 0 || obs->_count != 1) {
            fprintf(stderr, "FAIL: observer still fired after removeObserver (count=%d)\n", obs->_count);
            return 1;
        }
        printf("PASS: NSDistributedNotificationCenter removeObserver stops delivery\n");

        /* --- Part 2: NSUserDefaults <-> live cfprefsd --- */
        if (spawn_self(argv[0], "--child-defaults") != 0) return 1;

        NSString *sval = [std stringForKey:@"hb_l4_str"];
        NSInteger ival = [std integerForKey:@"hb_l4_int"];
        BOOL bval = [std boolForKey:@"hb_l4_bool"];
        NSDictionary *dval = [std dictionaryForKey:@"hb_l4_dict"];
        if (![sval isEqualToString:@"eden-cfprefsd-val"] || ival != 1337 || !bval ||
            ![[dval objectForKey:@"k"] isEqualToString:@"nested-ok"]) {
            fprintf(stderr, "FAIL: standardUserDefaults cross-process read mismatch str=%s int=%ld bool=%d\n",
                    sval ? [sval UTF8String] : "(nil)", (long)ival, (int)bval);
            return 1;
        }
        printf("PASS: NSUserDefaults standardUserDefaults cross-process cfprefsd sync\n");

        NSUserDefaults *suite = [[NSUserDefaults alloc] initWithSuiteName:kSuiteName];
        NSString *suiteVal = [suite stringForKey:@"suite_key"];
        NSDictionary *pdom = [std persistentDomainForName:kSuiteName];
        if (![suiteVal isEqualToString:@"suite-cfprefsd-val"] ||
            ![[pdom objectForKey:@"suite_key"] isEqualToString:@"suite-cfprefsd-val"]) {
            fprintf(stderr, "FAIL: suite/persistentDomainForName mismatch suiteVal=%s\n",
                    suiteVal ? [suiteVal UTF8String] : "(nil)");
            return 1;
        }
        printf("PASS: NSUserDefaults initWithSuiteName + persistentDomainForName cfprefsd sync\n");

        printf("HB-L4-FOUNDATION-IPC-GATE ALL-PASS\n");
        fflush(stdout);
        return 0;
    }
}
