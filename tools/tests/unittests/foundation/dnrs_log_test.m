/*
 * SPDX-License-Identifier: MPL-2.0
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

@interface DNRSProbeObj : NSObject
@end
@implementation DNRSProbeObj
@end

@interface DNRSProbeProxy : NSProxy
@end
@implementation DNRSProbeProxy
- (instancetype)init {
    return self;
}
- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel {
    (void)sel;
    return nil;
}
- (void)forwardInvocation:(NSInvocation *)inv {
    (void)inv;
}
@end

typedef struct {
    int exited;
    int exit_code;
    int signaled;
    int term_sig;
    char out[4096];
    char err[8192];
} case_result_t;

static int g_pass = 0;
static int g_fail = 0;

static case_result_t run_isolated(void (*fn)(void)) {
    case_result_t res;
    memset(&res, 0, sizeof(res));

    int outp[2], errp[2];
    if (pipe(outp) != 0 || pipe(errp) != 0) {
        perror("pipe");
        exit(2);
    }

    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        exit(2);
    }
    if (pid == 0) {
        dup2(outp[1], STDOUT_FILENO);
        dup2(errp[1], STDERR_FILENO);
        close(outp[0]);
        close(outp[1]);
        close(errp[0]);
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

    size_t on = 0, en = 0;
    ssize_t r;
    while (on + 1 < sizeof(res.out) &&
           (r = read(outp[0], res.out + on, sizeof(res.out) - 1 - on)) > 0) {
        on += (size_t)r;
    }
    while (en + 1 < sizeof(res.err) &&
           (r = read(errp[0], res.err + en, sizeof(res.err) - 1 - en)) > 0) {
        en += (size_t)r;
    }
    res.out[on] = '\0';
    res.err[en] = '\0';
    close(outp[0]);
    close(errp[0]);

    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFEXITED(st)) {
        res.exited = 1;
        res.exit_code = WEXITSTATUS(st);
    } else if (WIFSIGNALED(st)) {
        res.signaled = 1;
        res.term_sig = WTERMSIG(st);
    }
    return res;
}

static void check(const char *name, int cond, const char *detail, const case_result_t *r) {
    if (cond) {
        printf("PASS: %s\n", name);
        g_pass++;
    } else {
        printf("FAIL: %s (%s)\n", name, detail);
        if (r) {
            printf("  exited=%d code=%d signaled=%d sig=%d\n", r->exited, r->exit_code, r->signaled,
                   r->term_sig);
            printf("  stdout: [%s]\n", r->out);
            printf("  stderr: [%s]\n", r->err);
        }
        g_fail++;
    }
}

static void case_nsobj_class_caught(void) {
    SEL s = sel_registerName("missingClassSel:");
    @try {
        ((void (*)(id, SEL, id))objc_msgSend)((id)[DNRSProbeObj class], s, nil);
    } @catch (NSException *ex) {
        printf("NAME=%s\nREASON=%s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
}

static void case_nsobj_inst_caught(void) {
    SEL s = sel_registerName("missingInstanceSel");
    DNRSProbeObj *obj = [[DNRSProbeObj alloc] init];
    @try {
        ((void (*)(id, SEL))objc_msgSend)(obj, s);
    } @catch (NSException *ex) {
        printf("NAME=%s\nREASON=%s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
    [obj release];
}

static void case_nsobj_direct_class_caught(void) {
    SEL s = sel_registerName("directClassSel");
    @try {
        [DNRSProbeObj doesNotRecognizeSelector:s];
    } @catch (NSException *ex) {
        printf("NAME=%s\nREASON=%s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
}

static void case_nsobj_direct_inst_caught(void) {
    SEL s = sel_registerName("directInstSel");
    DNRSProbeObj *obj = [[DNRSProbeObj alloc] init];
    @try {
        [obj doesNotRecognizeSelector:s];
    } @catch (NSException *ex) {
        printf("NAME=%s\nREASON=%s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
    [obj release];
}

static void case_nsobj_null_sel_caught(void) {
    DNRSProbeObj *obj = [[DNRSProbeObj alloc] init];
    @try {
        [obj doesNotRecognizeSelector:NULL];
    } @catch (NSException *ex) {
        printf("NAME=%s\nREASON=%s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
    [obj release];
}

static void case_nsproxy_class_caught(void) {
    SEL s = sel_registerName("missingProxyClassSel:");
    @try {
        ((void (*)(id, SEL, id))objc_msgSend)((id)[DNRSProbeProxy class], s, nil);
    } @catch (NSException *ex) {
        printf("NAME=%s\nREASON=%s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
}

static void case_nsproxy_inst_caught(void) {
    SEL s = sel_registerName("missingProxyInstSel");
    DNRSProbeProxy *proxy = [[DNRSProbeProxy alloc] init];
    @try {
        ((void (*)(id, SEL))objc_msgSend)(proxy, s);
    } @catch (NSException *ex) {
        printf("NAME=%s\nREASON=%s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
    [proxy release];
}

static void case_nsobj_class_uncaught(void) {
    SEL s = sel_registerName("missingClassSel:");
    ((void (*)(id, SEL, id))objc_msgSend)((id)[DNRSProbeObj class], s, nil);
}

static void case_nsobj_inst_uncaught(void) {
    SEL s = sel_registerName("missingInstanceSel");
    DNRSProbeObj *obj = [[DNRSProbeObj alloc] init];
    ((void (*)(id, SEL))objc_msgSend)(obj, s);
}

static void case_nsproxy_class_uncaught(void) {
    SEL s = sel_registerName("missingProxyClassSel:");
    ((void (*)(id, SEL, id))objc_msgSend)((id)[DNRSProbeProxy class], s, nil);
}

static void case_nsproxy_inst_uncaught(void) {
    SEL s = sel_registerName("missingProxyInstSel");
    DNRSProbeProxy *proxy = [[DNRSProbeProxy alloc] init];
    ((void (*)(id, SEL))objc_msgSend)(proxy, s);
}

int main(int argc, char **argv) {
    int expect_caught_log = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--expect-caught-log") == 0) {
            expect_caught_log = 1;
        }
    }

    case_result_t r;

    /* 1. NSObject class method, caught */
    r = run_isolated(case_nsobj_class_caught);
    check("nsobj_class_caught_reason",
          r.exited && r.exit_code == 0 &&
              strstr(r.out, "NAME=NSInvalidArgumentException") != NULL &&
              strstr(r.out, "REASON=+[DNRSProbeObj missingClassSel:]: unrecognized selector sent "
                            "to class 0x") != NULL,
          "expected NSInvalidArgumentException with class unrecognized selector reason", &r);
    if (expect_caught_log) {
        check("nsobj_class_caught_stderr",
              strstr(r.err,
                     "+[DNRSProbeObj missingClassSel:]: unrecognized selector sent to class 0x") !=
                  NULL,
              "expected caught class selector message logged to stderr before raising", &r);
    }

    /* 2. NSObject instance method, caught */
    r = run_isolated(case_nsobj_inst_caught);
    check("nsobj_inst_caught_reason",
          r.exited && r.exit_code == 0 &&
              strstr(r.out, "NAME=NSInvalidArgumentException") != NULL &&
              strstr(r.out, "REASON=-[DNRSProbeObj missingInstanceSel]: unrecognized selector sent "
                            "to instance 0x") != NULL,
          "expected NSInvalidArgumentException with instance unrecognized selector reason", &r);
    if (expect_caught_log) {
        check(
            "nsobj_inst_caught_stderr",
            strstr(
                r.err,
                "-[DNRSProbeObj missingInstanceSel]: unrecognized selector sent to instance 0x") !=
                NULL,
            "expected caught instance selector message logged to stderr before raising", &r);
    }

    /* 3. NSObject direct +doesNotRecognizeSelector:, caught */
    r = run_isolated(case_nsobj_direct_class_caught);
    check(
        "nsobj_direct_class_caught",
        r.exited && r.exit_code == 0 &&
            strstr(
                r.out,
                "REASON=+[DNRSProbeObj directClassSel]: unrecognized selector sent to class 0x") !=
                NULL &&
            (!expect_caught_log ||
             strstr(r.err,
                    "+[DNRSProbeObj directClassSel]: unrecognized selector sent to class 0x") !=
                 NULL),
        "expected direct +doesNotRecognizeSelector: reason (and stderr log on EdenOS)", &r);

    /* 4. NSObject direct -doesNotRecognizeSelector:, caught */
    r = run_isolated(case_nsobj_direct_inst_caught);
    check("nsobj_direct_inst_caught",
          r.exited && r.exit_code == 0 &&
              strstr(r.out, "REASON=-[DNRSProbeObj directInstSel]: unrecognized selector sent to "
                            "instance 0x") != NULL &&
              (!expect_caught_log ||
               strstr(r.err,
                      "-[DNRSProbeObj directInstSel]: unrecognized selector sent to instance 0x") !=
                   NULL),
          "expected direct -doesNotRecognizeSelector: reason (and stderr log on EdenOS)", &r);

    /* 5. NSObject NULL selector, caught */
    r = run_isolated(case_nsobj_null_sel_caught);
    check(
        "nsobj_null_sel_caught",
        r.exited && r.exit_code == 0 &&
            strstr(r.out, "REASON=-[DNRSProbeObj (null selector)]: unrecognized selector sent to "
                          "instance 0x") != NULL &&
            (!expect_caught_log ||
             strstr(r.err,
                    "-[DNRSProbeObj (null selector)]: unrecognized selector sent to instance 0x") !=
                 NULL),
        "expected (null selector) format", &r);

    /* 6. NSProxy class method, caught (macOS logs via NSLog before raising too) */
    r = run_isolated(case_nsproxy_class_caught);
    check("nsproxy_class_caught",
          r.exited && r.exit_code == 0 &&
              strstr(r.out, "NAME=NSInvalidArgumentException") != NULL &&
              strstr(r.out, "REASON=*** +[DNRSProbeProxy missingProxyClassSel:]: unrecognized "
                            "selector sent to class 0x") != NULL &&
              strstr(r.err, "*** +[DNRSProbeProxy missingProxyClassSel:]: unrecognized selector "
                            "sent to class 0x") != NULL,
          "expected NSProxy class unrecognized selector logged to stderr and raised", &r);

    /* 7. NSProxy instance method, caught */
    r = run_isolated(case_nsproxy_inst_caught);
    check(
        "nsproxy_inst_caught",
        r.exited && r.exit_code == 0 && strstr(r.out, "NAME=NSInvalidArgumentException") != NULL &&
            strstr(r.out,
                   "REASON=*** -[NSProxy doesNotRecognizeSelector:missingProxyInstSel] called!") !=
                NULL &&
            (!expect_caught_log ||
             strstr(r.err, "*** -[NSProxy doesNotRecognizeSelector:missingProxyInstSel] called!") !=
                 NULL),
        "expected NSProxy instance doesNotRecognizeSelector reason (and stderr log on EdenOS)", &r);

    /* 8. NSObject class method, uncaught */
    r = run_isolated(case_nsobj_class_uncaught);
    check("nsobj_class_uncaught",
          r.signaled && r.term_sig == SIGABRT &&
              strstr(r.err,
                     "Terminating app due to uncaught exception 'NSInvalidArgumentException'") !=
                  NULL &&
              strstr(r.err,
                     "+[DNRSProbeObj missingClassSel:]: unrecognized selector sent to class 0x") !=
                  NULL,
          "expected SIGABRT and uncaught exception stderr output for class method", &r);

    /* 9. NSObject instance method, uncaught */
    r = run_isolated(case_nsobj_inst_uncaught);
    check(
        "nsobj_inst_uncaught",
        r.signaled && r.term_sig == SIGABRT &&
            strstr(r.err,
                   "Terminating app due to uncaught exception 'NSInvalidArgumentException'") !=
                NULL &&
            strstr(
                r.err,
                "-[DNRSProbeObj missingInstanceSel]: unrecognized selector sent to instance 0x") !=
                NULL,
        "expected SIGABRT and uncaught exception stderr output for instance method", &r);

    /* 10. NSProxy class method, uncaught */
    r = run_isolated(case_nsproxy_class_uncaught);
    check("nsproxy_class_uncaught",
          r.signaled && r.term_sig == SIGABRT &&
              strstr(r.err,
                     "Terminating app due to uncaught exception 'NSInvalidArgumentException'") !=
                  NULL &&
              strstr(r.err, "*** +[DNRSProbeProxy missingProxyClassSel:]: unrecognized selector "
                            "sent to class 0x") != NULL,
          "expected SIGABRT and uncaught exception stderr output for NSProxy class method", &r);

    /* 11. NSProxy instance method, uncaught */
    r = run_isolated(case_nsproxy_inst_uncaught);
    check("nsproxy_inst_uncaught",
          r.signaled && r.term_sig == SIGABRT &&
              strstr(r.err,
                     "Terminating app due to uncaught exception 'NSInvalidArgumentException'") !=
                  NULL &&
              strstr(r.err,
                     "*** -[NSProxy doesNotRecognizeSelector:missingProxyInstSel] called!") != NULL,
          "expected SIGABRT and uncaught exception stderr output for NSProxy instance method", &r);

    printf("\nSummary: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
