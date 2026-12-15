/* SPDX-License-Identifier: MPL-2.0 */
/* F145 guest diagnostic: registers at the SIGSEGV inside lookUpImpOrForward
   when it is entered through NSobjc_msgSendv. Prints booleans and raw hex
   only; it is not diffed against a golden, its output is read from the
   serial log. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>
#include <objc/runtime.h>

typedef struct { const char *name; void (*fn)(void); } F145DiagCase;

static uintptr_t g_target, g_sel, g_frame, g_framesize;

static void segv_handler(int sig, siginfo_t *si, void *ctx) {
    ucontext_t *uc = (ucontext_t *)ctx;
    uint64_t *x = uc->uc_mcontext->__ss.__x;
    uint64_t pc = uc->uc_mcontext->__ss.__pc;
    uint64_t lr = uc->uc_mcontext->__ss.__lr;
    uintptr_t isa = 0;
    int isa_read = 0;
    if (g_target) { isa = *(uintptr_t *)g_target; isa_read = 1; }
    printf("DIAG sig=%d addr=%lx pc=%lx lr=%lx\n", sig,
           (unsigned long)si->si_addr, (unsigned long)pc, (unsigned long)lr);
    printf("DIAG x0=%lx x1=%lx x2=%lx x3=%lx x8=%lx x16=%lx\n",
           (unsigned long)x[0], (unsigned long)x[1], (unsigned long)x[2],
           (unsigned long)x[3], (unsigned long)x[8], (unsigned long)x[16]);
    printf("DIAG eq x0t=%d x0s=%d x0f=%d x0fs=%d x2t=%d x2s=%d x2f=%d\n",
           x[0] == g_target, x[0] == g_sel, x[0] == g_frame, x[0] == g_framesize,
           x[2] == g_target, x[2] == g_sel, x[2] == g_frame);
    if (isa_read)
        printf("DIAG isa=%lx gcls=%lx isaeq=%d\n", (unsigned long)isa,
               (unsigned long)object_getClass((id)g_target),
               isa == (uintptr_t)object_getClass((id)g_target));
    _exit(77);
}

static void install_handler(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = segv_handler;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
}

@interface F145Adder : NSObject
- (int)addOne:(int)x;
@end
@implementation F145Adder
- (int)addOne:(int)x { return x + 1; }
@end

static void diag_invoke(void) {
    install_handler();
    F145Adder *a = [[F145Adder alloc] init];
    SEL sel = @selector(addOne:);
    NSMethodSignature *sig = [a methodSignatureForSelector:sel];
    NSUInteger i, n = [sig numberOfArguments];
    printf("DIAG sig n=%lu frame=%lu ret=%s\n", (unsigned long)n,
           (unsigned long)[sig frameLength], [sig methodReturnType]);
    for (i = 0; i < n; i++)
        printf("DIAG t%lu=[%s]\n", (unsigned long)i, [sig getArgumentTypeAtIndex:i]);
    NSInvocation *inv = [NSInvocation invocationWithMethodSignature:sig];
    [inv setTarget:a];
    [inv setSelector:sel];
    int arg = 41;
    [inv setArgument:&arg atIndex:2];
    void *v = NULL;
    object_getInstanceVariable(inv, "_argumentFrame", &v); g_frame = (uintptr_t)v;
    v = NULL; object_getInstanceVariable(inv, "_argumentFrameSize", &v); g_framesize = (uintptr_t)v;
    g_target = (uintptr_t)a;
    g_sel = (uintptr_t)sel;
    printf("DIAG pre target=%d sel=%d cls=%s isa=%s frameSize=%lu\n",
           [inv target] == a, [inv selector] == sel,
           object_getClassName(a), class_getName(object_getClass(a)),
           (unsigned long)g_framesize);
    int ret = 0;
    [inv invoke];
    [inv getReturnValue:&ret];
    printf("DIAG ret=%d\n", ret);
}

extern id NSobjc_msgSendv(id, SEL, ...);

static void diag_msgsendv_int(void) {
    install_handler();
    F145Adder *a = [[F145Adder alloc] init];
    SEL sel = @selector(addOne:);
    struct { id self; SEL sel; long arg; } frame = { a, sel, 41 };
    g_target = (uintptr_t)a; g_sel = (uintptr_t)sel;
    g_frame = (uintptr_t)&frame; g_framesize = sizeof(frame);
    printf("DIAG direct-int\n");
    long ret = ((long (*)(id, SEL, unsigned long, void *))NSobjc_msgSendv)(a, sel, sizeof(frame), &frame);
    printf("DIAG direct-int ret=%ld\n", ret);
}

static void diag_msgsendv_obj(void) {
    install_handler();
    NSMutableString *s = [NSMutableString string];
    SEL sel = @selector(appendString:);
    struct { id self; SEL sel; id arg; } frame = { s, sel, @"xy" };
    g_target = (uintptr_t)s; g_sel = (uintptr_t)sel;
    g_frame = (uintptr_t)&frame; g_framesize = sizeof(frame);
    printf("DIAG direct-obj\n");
    ((void (*)(id, SEL, unsigned long, void *))NSobjc_msgSendv)(s, sel, sizeof(frame), &frame);
    printf("DIAG direct-obj result=%s\n", [s UTF8String]);
}

static void diag_msgsendv_none(void) {
    install_handler();
    NSString *s = @"abc";
    SEL sel = @selector(length);
    struct { id self; SEL sel; } frame = { s, sel };
    g_target = (uintptr_t)s; g_sel = (uintptr_t)sel;
    g_frame = (uintptr_t)&frame; g_framesize = sizeof(frame);
    printf("DIAG direct-none\n");
    long ret = ((long (*)(id, SEL, unsigned long, void *))NSobjc_msgSendv)(s, sel, sizeof(frame), &frame);
    printf("DIAG direct-none ret=%ld\n", ret);
}

static const F145DiagCase diag_cases[] = {
    {"diag-invoke", diag_invoke},
    {"diag-msgsendv-int", diag_msgsendv_int},
    {"diag-msgsendv-obj", diag_msgsendv_obj},
    {"diag-msgsendv-none", diag_msgsendv_none},
    {NULL, NULL}
};

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    int i;
    for (i = 0; diag_cases[i].name; i++) {
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            @autoreleasepool {
                @try { diag_cases[i].fn(); }
                @catch (NSException *e) {
                    printf("DIAG EXC %s: %s\n", [[e name] UTF8String], [[e reason] UTF8String]);
                }
            }
            fflush(stdout);
            _exit(0);
        }
        int status = 0;
        waitpid(pid, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
            printf("DIAG %s child status=%d\n", diag_cases[i].name,
                   WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status));
    }
    return 0;
}
