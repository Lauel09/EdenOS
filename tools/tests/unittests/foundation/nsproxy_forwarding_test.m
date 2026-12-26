/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#import <objc/message.h>
#import <objc/runtime.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

@interface BareProxy : NSProxy
+ (instancetype)make;
@end

@implementation BareProxy
+ (instancetype)make {
    return [self alloc];
}
- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel {
    (void)sel;
    return nil;
}
- (void)forwardInvocation:(NSInvocation *)inv {
    (void)inv;
}
@end

@interface FwdTarget : NSObject
- (NSString *)greet:(NSString *)name;
- (NSInteger)addA:(NSInteger)a toB:(NSInteger)b;
@end

@implementation FwdTarget
- (NSString *)greet:(NSString *)name {
    return [NSString stringWithFormat:@"hello %@", name];
}
- (NSInteger)addA:(NSInteger)a toB:(NSInteger)b {
    return a + b;
}
@end

@interface FastProxy : NSProxy {
    id _target;
}
+ (instancetype)proxyWithTarget:(id)t;
@end

@implementation FastProxy
+ (instancetype)proxyWithTarget:(id)t {
    FastProxy *p = [self alloc];
    p->_target = [t retain];
    return p;
}
- (void)dealloc {
    [_target release];
    [super dealloc];
}
- (id)forwardingTargetForSelector:(SEL)sel {
    return [_target respondsToSelector:sel] ? _target : nil;
}
- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel {
    return [_target methodSignatureForSelector:sel];
}
- (void)forwardInvocation:(NSInvocation *)inv {
    [inv invokeWithTarget:_target];
}
@end

@interface SlowProxy : NSProxy {
    id _target;
}
+ (instancetype)proxyWithTarget:(id)t;
@end

@implementation SlowProxy
+ (instancetype)proxyWithTarget:(id)t {
    SlowProxy *p = [self alloc];
    p->_target = [t retain];
    return p;
}
- (void)dealloc {
    [_target release];
    [super dealloc];
}
- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel {
    return [_target methodSignatureForSelector:sel];
}
- (void)forwardInvocation:(NSInvocation *)inv {
    [inv invokeWithTarget:_target];
}
@end

typedef struct {
    int exited;
    int status;
    int sig;
    char out[4096];
    char err[4096];
} ChildResult;

static int g_pass = 0;
static int g_fail = 0;

static void check(const char *name, int cond, const char *detail) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
        g_pass++;
    } else {
        printf("CHECK %s: FAIL\n", name);
        fprintf(stderr, "FAIL: %s (%s)\n", name, detail ? detail : "");
        g_fail++;
    }
}

static void handle_expected_sigabrt(int sig) {
    _exit(128 + sig);
}

static void read_all(int fd, char *buf, size_t cap) {
    size_t n = 0;
    while (n + 1 < cap) {
        ssize_t r = read(fd, buf + n, cap - 1 - n);
        if (r <= 0)
            break;
        n += (size_t)r;
    }
    buf[n] = '\0';
}

static ChildResult run_child(void (*fn)(void)) {
    ChildResult res;
    memset(&res, 0, sizeof(res));
    int outp[2], errp[2];
    if (pipe(outp) != 0 || pipe(errp) != 0)
        return res;
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        close(outp[0]);
        close(errp[0]);
        dup2(outp[1], STDOUT_FILENO);
        dup2(errp[1], STDERR_FILENO);
        close(outp[1]);
        close(errp[1]);
        @autoreleasepool {
            fn();
        }
        fflush(stdout);
        fflush(stderr);
        _exit(0);
    }
    close(outp[1]);
    close(errp[1]);
    read_all(outp[0], res.out, sizeof(res.out));
    read_all(errp[0], res.err, sizeof(res.err));
    close(outp[0]);
    close(errp[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFEXITED(st)) {
        res.exited = 1;
        res.status = WEXITSTATUS(st);
    } else if (WIFSIGNALED(st)) {
        res.sig = WTERMSIG(st);
    }
    return res;
}

static void child_cls_responds(void) {
    BOOL r1 = [BareProxy respondsToSelector:@selector(alloc)];
    BOOL r2 = [BareProxy respondsToSelector:@selector(make)];
    BOOL r3 = [BareProxy respondsToSelector:@selector(noSuchProxyClassSel)];
    printf("R=%d,%d,%d\n", r1 ? 1 : 0, r2 ? 1 : 0, r3 ? 1 : 0);
}

static void child_cls_unrec_caught(void) {
    @try {
        ((void (*)(id, SEL))objc_msgSend)((id)[BareProxy class], @selector(noSuchProxyClassSel));
        printf("NO_EXC\n");
    } @catch (NSException *e) {
        printf("EXC=%s|%s\n", [[e name] UTF8String], [[e reason] UTF8String]);
    }
}

static void child_bare_inst_unrec_caught(void) {
    BareProxy *p = [BareProxy make];
    @try {
        ((void (*)(id, SEL))objc_msgSend)(p, @selector(noSuchProxyInstSel));
        printf("NO_EXC\n");
    } @catch (NSException *e) {
        printf("EXC=%s|%s\n", [[e name] UTF8String], [[e reason] UTF8String]);
    }
    [p release];
}

static void child_bare_inst_unrec_uncaught(void) {
    signal(SIGABRT, handle_expected_sigabrt);
    BareProxy *p = [BareProxy make];
    ((void (*)(id, SEL))objc_msgSend)(p, @selector(noSuchProxyInstSel));
}

static void child_base_method_sig(void) {
    NSProxy *p = [NSProxy alloc];
    @try {
        [p methodSignatureForSelector:@selector(description)];
        printf("NO_EXC\n");
    } @catch (NSException *e) {
        printf("EXC=%s|%s\n", [[e name] UTF8String], [[e reason] UTF8String]);
    }
    [p release];
}

static void child_fast_proxy(void) {
    FwdTarget *t = [[FwdTarget alloc] init];
    FastProxy *p = [FastProxy proxyWithTarget:t];
    NSString *s = [(id)p greet:@"fast"];
    NSInteger sum = [(id)p addA:17 toB:25];
    printf("FAST=%s|%ld\n", [s UTF8String], (long)sum);
    [p release];
    [t release];
}

static void child_slow_proxy(void) {
    FwdTarget *t = [[FwdTarget alloc] init];
    SlowProxy *p = [SlowProxy proxyWithTarget:t];
    NSString *s = [(id)p greet:@"slow"];
    NSInteger sum = [(id)p addA:19 toB:23];
    BOOL rYes = [p respondsToSelector:@selector(greet:)];
    BOOL rNo = [p respondsToSelector:@selector(noSuchProxyInstSel)];
    BOOL kind = [p isKindOfClass:[FwdTarget class]];
    BOOL mem = [p isMemberOfClass:[FwdTarget class]];
    /* Workaround for APP-COTEDITOR-2: @protocol(NSObject) crashes in
     * libobjc remapProtocolRef on arm64. Restore @protocol(NSObject)
     * once APP-COTEDITOR-2 is merged. */
    Protocol *nsObjProto = objc_getProtocol("NSObject");
    BOOL conf = (nsObjProto != NULL) && [p conformsToProtocol:nsObjProto];
    printf("SLOW=%s|%ld|%d,%d,%d,%d,%d\n", [s UTF8String], (long)sum, rYes ? 1 : 0, rNo ? 1 : 0,
           kind ? 1 : 0, mem ? 1 : 0, conf ? 1 : 0);
    [p release];
    [t release];
}

int main(void) {
    ChildResult r;

    r = run_child(child_cls_responds);
    check("nsproxy_cls_respondsToSelector",
          r.exited && r.status == 0 && strstr(r.out, "R=1,1,0") != NULL, r.out);

    r = run_child(child_cls_unrec_caught);
    check("nsproxy_cls_unrec_caught",
          r.exited && r.status == 0 && strstr(r.out, "EXC=NSInvalidArgumentException|") != NULL &&
              strstr(r.out,
                     "+[BareProxy noSuchProxyClassSel]: unrecognized selector sent to class ") !=
                  NULL &&
              strstr(r.err,
                     "+[BareProxy noSuchProxyClassSel]: unrecognized selector sent to class ") !=
                  NULL,
          r.out);

    const char *logEnv = getenv("EDEN_LOG_UNRECOGNIZED_SELECTOR");
    int expectCaughtLog = (logEnv != NULL && logEnv[0] != '\0' && strcmp(logEnv, "0") != 0);

    r = run_child(child_bare_inst_unrec_caught);
    check(
        "nsproxy_inst_unrec_caught",
        r.exited && r.status == 0 &&
            strstr(r.out, "EXC=NSInvalidArgumentException|*** -[NSProxy "
                          "doesNotRecognizeSelector:noSuchProxyInstSel] called!") != NULL &&
            (expectCaughtLog
                 ? strstr(r.err,
                          "-[NSProxy doesNotRecognizeSelector:noSuchProxyInstSel] called!") != NULL
                 : r.err[0] == '\0'),
        expectCaughtLog ? r.err : r.out);

    r = run_child(child_bare_inst_unrec_uncaught);
    check("nsproxy_inst_unrec_uncaught",
          ((r.exited && r.status == 128 + SIGABRT) || (!r.exited && r.sig == SIGABRT)) &&
              strstr(r.err, "NSInvalidArgumentException") != NULL &&
              strstr(r.err, "doesNotRecognizeSelector:noSuchProxyInstSel") != NULL,
          r.err);

    r = run_child(child_base_method_sig);
    check("nsproxy_base_methodSignatureForSelector",
          r.exited && r.status == 0 &&
              strstr(r.out, "EXC=NSInvalidArgumentException|*** -[NSProxy "
                            "methodSignatureForSelector:] called!") != NULL,
          r.out);

    r = run_child(child_fast_proxy);
    check("nsproxy_fast_forwarding",
          r.exited && r.status == 0 && strstr(r.out, "FAST=hello fast|42") != NULL, r.out);

    r = run_child(child_slow_proxy);
    check("nsproxy_slow_forwarding_and_introspection",
          r.exited && r.status == 0 && strstr(r.out, "SLOW=hello slow|42|1,0,1,1,1") != NULL,
          r.out);

    printf("CHECKS=%d\n", g_pass + g_fail);
    printf("FAILS=%d\n", g_fail);
    printf("FND-NSPROXY-FORWARDING-PROBE-DONE\n");
    fflush(stdout);
    return g_fail == 0 ? 0 : 1;
}
