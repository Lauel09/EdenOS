/* SPDX-License-Identifier: MPL-2.0 */
/* F155 diagnostics: exp value source, NSInvocation/msgSendv with pointer args,
   KVC validateValue. Every section prints a DBGn marker before it runs so a
   crash location is the last marker. */
#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <objc/message.h>
#include <math.h>
#include <stdarg.h>

extern id NSobjc_msgSendv(id, SEL, ...);

@interface Db : NSObject
@end

@implementation Db
- (BOOL)isActive { printf("  in isActive\n"); return YES; }
- (BOOL)one:(id *)a { printf("  in one a=%p *a=%p\n", a, a ? *a : 0); return YES; }
- (BOOL)two:(id *)a error:(NSError **)b { printf("  in two a=%p b=%p *a=%p\n", a, b, a ? *a : 0); return YES; }
- (BOOL)validateScore:(id *)io error:(NSError **)err { printf("  in validateScore io=%p err=%p *io=%p\n", io, err, io ? *io : 0); return YES; }
@end

static long callv(id t, SEL sel, int nargs, ...) {
    void *frame[8] = {0};
    va_list ap;
    va_start(ap, nargs);
    frame[0] = t; frame[1] = sel;
    for (int i = 0; i < nargs; i++) frame[2 + i] = va_arg(ap, void *);
    va_end(ap);
    long (*f)(id, SEL, size_t, void *) = (long (*)(id, SEL, size_t, void *))NSobjc_msgSendv;
    return f(t, sel, (nargs + 2) * 8, frame);
}

static void invCall(id t, SEL sel, int nargs, ...) {
    NSMethodSignature *sig = [t methodSignatureForSelector:sel];
    NSInvocation *inv = [NSInvocation invocationWithMethodSignature:sig];
    va_list ap;
    va_start(ap, nargs);
    void *vals[4];
    for (int i = 0; i < nargs; i++) vals[i] = va_arg(ap, void *);
    va_end(ap);
    [inv setSelector:sel];
    [inv setTarget:t];
    for (int i = 0; i < nargs; i++) [inv setArgument:vals[i] atIndex:2 + i];
    printf("  inv target=%p selector=%s nargs=%lu\n", [inv target], sel_getName([inv selector]), (unsigned long)[sig numberOfArguments]);
    for (NSUInteger i = 0; i < [sig numberOfArguments]; i++) {
        void *raw = 0;
        [inv getArgument:&raw atIndex:i];
        printf("  inv arg%lu type=%s raw=%p\n", (unsigned long)i, [sig getArgumentTypeAtIndex:i], raw);
    }
    [inv invoke];
    long ret = 0;
    [inv getReturnValue:&ret];
    printf("  inv ret=%ld\n", ret);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("DBG0 exp\n");
    double e1 = exp(1.0);
    printf("exp1 hex=%a g17=%.17g\n", e1, e1);
    printf("exp1 desc=%s num=%s\n", [[@(e1) description] UTF8String], [[NSNumber numberWithDouble:e1] stringValue].UTF8String);

    Db *d = [Db new];
    id v = @-3;
    NSError *e = nil;

    printf("DBG1 direct msgSendv 0arg\n");
    printf("  ret=%ld\n", callv(d, @selector(isActive), 0));
    printf("DBG2 direct msgSendv 1arg\n");
    printf("  ret=%ld\n", callv(d, @selector(one:), 1, &v));
    printf("DBG3 direct msgSendv 2args\n");
    printf("  ret=%ld\n", callv(d, @selector(two:error:), 2, &v, &e));

    printf("DBG4 invocation 0arg\n");
    invCall(d, @selector(isActive), 0);
    printf("DBG5 invocation 1arg\n");
    invCall(d, @selector(one:), 1, &v);
    printf("DBG6 invocation 2args\n");
    invCall(d, @selector(two:error:), 2, &v, &e);

    printf("DBG7 validateValue\n");
    @try {
        NSError *ve = nil; id vv = @-3;
        BOOL ok = [d validateValue:&vv forKey:@"score" error:&ve];
        printf("  validate ok=%d err=%s\n", ok, ve ? [[ve description] UTF8String] : "(nil)");
    } @catch (NSException *ex) { printf("  validate EXC %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }

    printf("F155-DBG DONE\n");
    return 0;
}
