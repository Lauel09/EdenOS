/* SPDX-License-Identifier: MPL-2.0 */
/* C32: differential probe of the Objective-C runtime facts unmodified macOS
   arm64 binaries rely on.  Built once with the host SDK and run unchanged on
   the host Mac (golden: C32-probe.host.txt) and in the guest.  Prints only
   deterministic C32-KEY=value lines; Foundation is dlopen'd, never linked,
   so a Foundation gap cannot mask a libobjc fact. */

#import <objc/runtime.h>
#import <objc/message.h>
#import <objc/objc.h>
#import <objc/NSObject.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/wait.h>
#include <dlfcn.h>
#include <math.h>

extern id objc_retain(id);
extern void objc_release(id);
extern id objc_autorelease(id);
extern id objc_retainAutorelease(id);
extern id objc_autoreleaseReturnValue(id);
extern id objc_claimAutoreleasedReturnValue(id);
extern id objc_retainAutoreleasedReturnValue(id);
extern void *objc_autoreleasePoolPush(void);
extern void objc_autoreleasePoolPop(void *);
extern id objc_initWeak(id *location, id obj);
extern id objc_loadWeak(id *location);
extern id objc_loadWeakRetained(id *location);
extern void objc_destroyWeak(id *location);
extern id objc_storeWeak(id *location, id obj);
extern void objc_copyWeak(id *to, id *from);
extern void objc_moveWeak(id *to, id *from);
extern void *_Block_copy(const void *);
extern void _Block_release(const void *);
extern void objc_exception_throw(id);
extern Class objc_opt_class(id);
extern BOOL objc_opt_isKindOfClass(id, Class);
extern BOOL objc_opt_respondsToSelector(id, SEL);
extern id objc_opt_self(id);
extern id objc_opt_new(Class);

static void P(const char *k, long v) { printf("C32-%s=%ld\n", k, v); }
static void PS(const char *k, const char *v) { printf("C32-%s=%s\n", k, v ? v : "(null)"); }
static void PB(const char *k, int v) { printf("C32-%s=%s\n", k, v ? "1" : "0"); }

static int run_child(void (*fn)(void))
{
    fflush(stdout);
    pid_t p = fork();
    if (p == 0) {
        fn();
        fflush(stdout);
        _exit(0);
    }
    int st = 0;
    waitpid(p, &st, 0);
    if (WIFEXITED(st) && WEXITSTATUS(st) == 0) return 0;
    if (WIFSIGNALED(st)) return WTERMSIG(st);
    return 99;
}
static int tramp_available(void)
{
    fflush(stdout);
    pid_t p = fork();
    if (p == 0) {
        id block = ^long(id self) { (void)self; return 0; };
        _exit(imp_implementationWithBlock(block) ? 0 : 7);
    }
    int st = 0;
    waitpid(p, &st, 0);
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}
static void print_child(const char *k, int r)
{
    char buf[32];
    if (r == 0) snprintf(buf, sizeof buf, "ok");
    else if (r < 32) snprintf(buf, sizeof buf, "sig%d", r);
    else snprintf(buf, sizeof buf, "exit%d", r);
    PS(k, buf);
}

/* ------------------------------------------------------------------ */
/* classes and methods                                                  */

typedef struct { long a; } S8;
typedef struct { long a, b; } S16;
typedef struct { char c[17]; } S17;
typedef struct { long a, b, c, d; } S32;
typedef struct { double a, b, c, d; } HFA32;
typedef struct { double d; long l; } MIX16;

@protocol C32Proto <NSObject>
- (long)protoReq;
@optional
- (long)protoOpt;
@end

@interface C32Base : NSObject {
    int _baseIvar;
    id  _baseObj;
}
@property (nonatomic) int baseIvar;
@property (nonatomic, assign) id baseObj;
- (long)add:(long)a b:(long)b;
- (S8)s8;
- (S16)s16;
- (S17)s17;
- (S32)s32;
- (HFA32)hfa32;
- (MIX16)mix16;
- (float)fhalf;
- (double)dval;
- (long double)ldval;
- (long)variadic:(int)n, ...;
- (long)many:(long)a a:(long)b b:(long)c c:(long)d d:(long)e e:(long)f f:(long)g g:(long)h h:(long)i i:(long)j j:(long)k;
- (double)dmany:(double)a a:(double)b b:(double)c c:(double)d d:(double)e e:(double)f f:(double)g g:(double)h h:(double)i;
- (id)echo:(id)o;
- (BOOL)yes;
- (char)chr;
- (short)sh;
- (SEL)sel;
- (long)blockArg:(long (^)(long))b;
- (long)superAdd:(long)a;
- (long)swA;
- (long)swB;
+ (long)cadd:(long)a b:(long)b;
@end

@implementation C32Base
@synthesize baseIvar = _baseIvar;
@synthesize baseObj = _baseObj;
- (long)add:(long)a b:(long)b { return a + b; }
- (S8)s8 { S8 s = { 8 }; return s; }
- (S16)s16 { S16 s = { 16, 17 }; return s; }
- (S17)s17 { S17 s; for (int i = 0; i < 17; i++) s.c[i] = (char)('a' + i); return s; }
- (S32)s32 { S32 s = { 1, 2, 3, 4 }; return s; }
- (HFA32)hfa32 { HFA32 s = { 1.5, 2.5, 3.5, 4.5 }; return s; }
- (MIX16)mix16 { MIX16 s = { 2.5, 9 }; return s; }
- (float)fhalf { return 1.25f; }
- (double)dval { return 2.5; }
- (long double)ldval { return 3.5L; }
- (long)variadic:(int)n, ... { va_list ap; va_start(ap, n); long s = 0; for (int i = 0; i < n; i++) s += va_arg(ap, long); va_end(ap); return s; }
- (long)many:(long)a a:(long)b b:(long)c c:(long)d d:(long)e e:(long)f f:(long)g g:(long)h h:(long)i i:(long)j j:(long)k
{ return a + b + c + d + e + f + g + h + i + j + k; }
- (double)dmany:(double)a a:(double)b b:(double)c c:(double)d d:(double)e e:(double)f f:(double)g g:(double)h h:(double)i
{ return a + b + c + d + e + f + g + h + i; }
- (id)echo:(id)o { return o; }
- (BOOL)yes { return YES; }
- (char)chr { return 'z'; }
- (short)sh { return 1234; }
- (SEL)sel { return @selector(add:b:); }
- (long)blockArg:(long (^)(long))b { return b(20); }
- (long)superAdd:(long)a { return a + 1; }
- (long)swA { return 1; }
- (long)swB { return 2; }
+ (long)cadd:(long)a b:(long)b { return a + b; }
@end

@interface C32Sub : C32Base @end
@implementation C32Sub
- (long)superAdd:(long)a { return [super superAdd:a] + 10; }
@end

static long dynamicImp(id self, SEL _cmd) { (void)self; (void)_cmd; return 99; }

@interface C32Base (C32Resolve)
@end
@implementation C32Base (C32Resolve)
+ (BOOL)resolveInstanceMethod:(SEL)sel
{
    if (sel_isEqual(sel, @selector(dynamic))) {
        class_addMethod([C32Base class], sel, (IMP)dynamicImp, "q@:");
        return YES;
    }
    return NO;
}
@end

@interface C32Base (C32Cat)
- (long)catMethod;
@end
@implementation C32Base (C32Cat)
- (long)catMethod { return 31; }
@end

@interface C32Prop : NSObject {
    int _num;
    id  _obj;
}
@property (nonatomic) int num;
@property (nonatomic, copy) id obj;
@end
@implementation C32Prop
@synthesize num = _num;
@synthesize obj = _obj;
@end

@interface C32ProtoImpl : NSObject <C32Proto> @end
@implementation C32ProtoImpl
- (long)protoReq { return 7; }
@end

/* ------------------------------------------------------------------ */
/* +initialize */

static char initOrder[16];
static int  initOrderN;
static int  initSuperCount, initSubCount;

@interface C32InitSuper : NSObject @end
@implementation C32InitSuper
+ (void)initialize {
    if (self == [C32InitSuper class]) { initSuperCount++; if (initOrderN < 15) { initOrder[initOrderN++] = 'S'; initOrder[initOrderN] = 0; } }
}
@end
@interface C32InitSub : C32InitSuper @end
@implementation C32InitSub
+ (void)initialize {
    if (self == [C32InitSub class]) { initSubCount++; if (initOrderN < 15) { initOrder[initOrderN++] = 'U'; initOrder[initOrderN] = 0; } }
}
@end

/* ------------------------------------------------------------------ */
/* counters used by the dealloc-based checks */

static int assocDeallocCount;
static int blockDeallocCount;

@interface C32Tracker : NSObject @end
@implementation C32Tracker
- (void)dealloc { assocDeallocCount++; [super dealloc]; }
@end

@interface C32BlockTracker : NSObject @end
@implementation C32BlockTracker
- (void)dealloc { blockDeallocCount++; [super dealloc]; }
@end

@interface C32Copyable : NSObject @end
@implementation C32Copyable
- (id)copyWithZone:(void *)zone { (void)zone; return [C32Copyable new]; }
@end

@interface C32Exc : NSObject @end
@implementation C32Exc @end

/* ------------------------------------------------------------------ */

static void section_basics(void)
{
    C32Base *o = [C32Base new];
    P("CLASS-SEL-REG", sel_isEqual(@selector(add:b:), sel_registerName("add:b:")));
    PS("SEL-NAME", sel_getName(@selector(add:b:)));
    PB("CLASS-LOOKUP", objc_getClass("C32Base") == [C32Base class]);
    PB("CLASS-LOOKUP2", objc_lookUpClass("C32Base") == objc_getClass("C32Base"));
    PS("CLASS-NAME", class_getName([C32Base class]));
    PB("CLASS-SUPER", class_getSuperclass([C32Base class]) == [NSObject class]);
    PB("CLASS-ISMETA", class_isMetaClass(object_getClass([C32Base class])));
    PB("CLASS-ISMETA-INST", class_isMetaClass(object_getClass(o)));
    P("CLASS-INSTSIZE", (long)class_getInstanceSize([C32Base class]));
    P("CLASS-INSTSIZE-NSOBJECT", (long)class_getInstanceSize([NSObject class]));
    P("CLASS-VERSION", (long)class_getVersion([C32Base class]));
    PB("CLASS-RESPONDS", class_respondsToSelector([C32Base class], @selector(add:b:)));
    PB("OBJ-RESPONDS", [o respondsToSelector:@selector(add:b:)]);
    PB("OBJ-KIND", [o isKindOfClass:[NSObject class]]);
    PB("OBJ-MEMBER", [o isMemberOfClass:[C32Base class]]);
    PS("OBJ-CLASSNAME", object_getClassName(o));
    PB("OBJ-GETCLASS", object_getClass(o) == [C32Base class]);

    C32Sub *s = [C32Sub new];
    PB("SUBCLASS-KIND", [s isKindOfClass:[C32Base class]]);
    PB("SUBCLASS-MEMBER", [s isMemberOfClass:[C32Base class]]);

    C32Prop *p = [C32Prop new];
    p.num = 5;
    C32Copyable *cp = [C32Copyable new];
    p.obj = cp;
    P("PROP-NUM", (long)p.num);
    PB("PROP-OBJ", p.obj != nil);
    objc_release(cp);

    unsigned int n = 0;
    Ivar *ivs = class_copyIvarList([C32Prop class], &n);
    P("IVAR-COUNT", (long)n);
    long numOff = -1, objOff = -1;
    for (int i = 0; i < n; i++) {
        const char *nm = ivar_getName(ivs[i]);
        if (nm && strcmp(nm, "_num") == 0) numOff = (long)ivar_getOffset(ivs[i]);
        if (nm && strcmp(nm, "_obj") == 0) objOff = (long)ivar_getOffset(ivs[i]);
    }
    P("IVAR-NUM-OFF", numOff);
    P("IVAR-OBJ-OFF", objOff);
    free(ivs);

    Ivar bi = class_getInstanceVariable([C32Base class], "_baseIvar");
    PB("IVAR-FIND", bi != NULL);
    if (bi) { PS("IVAR-TYPE", ivar_getTypeEncoding(bi)); }

    objc_property_t pr = class_getProperty([C32Prop class], "num");
    PB("PROP-FIND", pr != NULL);
    if (pr) { PS("PROP-NAME", property_getName(pr)); PS("PROP-ATTR", property_getAttributes(pr)); }
    objc_property_t pr2 = class_getProperty([C32Prop class], "obj");
    if (pr2) { PS("PROP2-ATTR", property_getAttributes(pr2)); }

    Method m = class_getInstanceMethod([C32Base class], @selector(add:b:));
    PB("METHOD-FIND", m != NULL);
    if (m) {
        P("METHOD-NARGS", (long)method_getNumberOfArguments(m));
        PS("METHOD-TYPE", method_getTypeEncoding(m));
        PB("METHOD-IMP", method_getImplementation(m) != NULL);
        PB("METHOD-IMP-EQ", method_getImplementation(m) == class_getMethodImplementation([C32Base class], @selector(add:b:)));
    }
    PB("META-METHOD", class_getClassMethod([C32Base class], @selector(cadd:b:)) != NULL);

    unsigned int mc = 0;
    Method *ml = class_copyMethodList([C32Base class], &mc);
    PB("METHOD-LIST", ml != NULL && mc > 10);
    free(ml);

    int cc = objc_getClassList(NULL, 0);
    PB("CLASSLIST-COUNT", cc > 0);
    Class *cs = malloc(sizeof(Class) * (size_t)cc);
    int cc2 = objc_getClassList(cs, cc);
    int found = 0;
    for (int i = 0; i < cc2; i++) if (cs[i] == [C32Base class]) found = 1;
    PB("CLASSLIST-FOUND", found);
    free(cs);

    const char *img = class_getImageName([C32Base class]);
    PB("IMAGE-NONNULL", img != NULL);
    PB("IMAGE-SELF", img != NULL && strstr(img, "C32-probe") != NULL);

    PB("OPT-CLASS", objc_opt_class(o) == [C32Base class]);
    PB("OPT-KIND", objc_opt_isKindOfClass(o, [NSObject class]));
    PB("OPT-RESPONDS", objc_opt_respondsToSelector(o, @selector(add:b:)));
    PB("OPT-SELF", objc_opt_self([C32Base class]) == [C32Base class]);
    id optNew = objc_opt_new([C32Base class]);
    PB("OPT-NEW", optNew != nil && object_getClass(optNew) == [C32Base class]);
    objc_release(optNew);
    objc_release(p);
    objc_release(s);
    objc_release(o);
}

static void section_msgsend(void)
{
    C32Base *o = [C32Base new];
    P("MSG-ADD", ((long(*)(id,SEL,long,long))objc_msgSend)(o, @selector(add:b:), 2, 3));
    P("MSG-CADD", ((long(*)(id,SEL,long,long))objc_msgSend)((id)[C32Base class], @selector(cadd:b:), 4, 5));
    S8 s8 = ((S8(*)(id,SEL))objc_msgSend)(o, @selector(s8)); P("MSG-S8", s8.a);
    S16 s16 = ((S16(*)(id,SEL))objc_msgSend)(o, @selector(s16)); P("MSG-S16", s16.a * 100 + s16.b);
    S17 s17 = ((S17(*)(id,SEL))objc_msgSend)(o, @selector(s17)); long sum17 = 0; for (int i = 0; i < 17; i++) sum17 += s17.c[i]; P("MSG-S17", sum17);
    S32 s32 = ((S32(*)(id,SEL))objc_msgSend)(o, @selector(s32)); P("MSG-S32", s32.a * 1000 + s32.b * 100 + s32.c * 10 + s32.d);
    HFA32 h = ((HFA32(*)(id,SEL))objc_msgSend)(o, @selector(hfa32)); P("MSG-HFA", (long)(h.a * 10 + h.b * 10 + h.c * 10 + h.d * 10));
    MIX16 mx = ((MIX16(*)(id,SEL))objc_msgSend)(o, @selector(mix16)); P("MSG-MIX", (long)(mx.d * 10) + mx.l);
    float f = ((float(*)(id,SEL))objc_msgSend)(o, @selector(fhalf)); P("MSG-FLOAT", (long)(f * 100));
    double d = ((double(*)(id,SEL))objc_msgSend)(o, @selector(dval)); P("MSG-DOUBLE", (long)(d * 100));
    long double ld = ((long double(*)(id,SEL))objc_msgSend)(o, @selector(ldval)); P("MSG-LDOUBLE", (long)(ld * 100));
    P("MSG-VARIADIC", ((long(*)(id,SEL,int,...))objc_msgSend)(o, @selector(variadic:), 3, 5L, 7L, 9L));
    P("MSG-MANY", ((long(*)(id,SEL,long,long,long,long,long,long,long,long,long,long,long))objc_msgSend)(o, @selector(many:a:b:c:d:e:f:g:h:i:j:), 1,2,3,4,5,6,7,8,9,10,11));
    double dm = ((double(*)(id,SEL,double,double,double,double,double,double,double,double,double))objc_msgSend)(o, @selector(dmany:a:b:c:d:e:f:g:h:), 1,2,3,4,5,6,7,8,9);
    P("MSG-DMANY", (long)(dm * 10));
    PB("MSG-ID", ((id(*)(id,SEL,id))objc_msgSend)(o, @selector(echo:), o) == o);
    PB("MSG-BOOL", ((BOOL(*)(id,SEL))objc_msgSend)(o, @selector(yes)));
    P("MSG-CHAR", (long)((char(*)(id,SEL))objc_msgSend)(o, @selector(chr)));
    P("MSG-SHORT", (long)((short(*)(id,SEL))objc_msgSend)(o, @selector(sh)));
    PB("MSG-SEL", sel_isEqual(((SEL(*)(id,SEL))objc_msgSend)(o, @selector(sel)), @selector(add:b:)));
    long (^blk)(long) = ^long(long x) { return x * 3; };
    P("MSG-BLOCKARG", ((long(*)(id,SEL,long(^)(long)))objc_msgSend)(o, @selector(blockArg:), blk));

    C32Sub *s = [C32Sub new];
    P("MSG-SUPER", ((long(*)(id,SEL,long))objc_msgSend)(s, @selector(superAdd:), 1));
    struct objc_super sup = { s, [C32Base class] };
    P("MSG-SUPER-EXPLICIT", ((long(*)(struct objc_super*,SEL,long))objc_msgSendSuper)(&sup, @selector(superAdd:), 1));

    P("MSG-NIL-INT", ((long(*)(id,SEL,long,long))objc_msgSend)(nil, @selector(add:b:), 2, 3));
    P("MSG-NIL-FLOAT", (long)((float(*)(id,SEL))objc_msgSend)(nil, @selector(fhalf)));
    S16 sn = { 99, 99 };
    sn = ((S16(*)(id,SEL))objc_msgSend)(nil, @selector(s16));
    P("MSG-NIL-S16", sn.a + sn.b);
    /* No >16-byte nil struct check: the compiler passes a fresh indirect
       buffer and copies it back, so the bytes are undefined, not a runtime
       fact.  S16 (register-returned, zeroed by the nil path) pins the rest. */

    PB("MSG-CACHE", ((long(*)(id,SEL,long,long))objc_msgSend)(o, @selector(add:b:), 1, 1) == 2);
    PB("MSGSEND-SYM", dlsym(RTLD_DEFAULT, "objc_msgSend") != NULL);
    PB("MSGSEND-STRET-SYM", dlsym(RTLD_DEFAULT, "objc_msgSend_stret") != NULL);
    PB("MSGSEND-FPRET-SYM", dlsym(RTLD_DEFAULT, "objc_msgSend_fpret") != NULL);

    /* isa swizzling */
    C32Base *x = [C32Base new];
    object_setClass(x, [C32Sub class]);
    PB("OBJ-SETCLASS", object_getClass(x) == [C32Sub class]);
    P("OBJ-SETCLASS-SUPER", ((long(*)(id,SEL,long))objc_msgSend)(x, @selector(superAdd:), 1));
    object_setClass(x, [C32Base class]);
    objc_release(x);
    objc_release(s);
    objc_release(o);
}

static void dnr_child(void)
{
    C32Base *o = [C32Base new];
    BOOL caught = NO;
    @try { ((void(*)(id,SEL))objc_msgSend)(o, @selector(notHereAtAll)); }
    @catch (id e) { caught = YES; }
    PB("FWD-DNR-CAUGHT", caught);
    objc_release(o);
}

static void section_forward(void)
{
    C32Base *o = [C32Base new];
    PB("FWD-IMP-NONNULL", class_getMethodImplementation([C32Base class], @selector(notHereAtAll)) != NULL);
    int r = run_child(dnr_child);
    print_child("FWD-DNR-CHILD", r);
    PB("RESOLVE-STATIC", [o respondsToSelector:@selector(dynamic)] == NO);
    P("RESOLVE-DYNAMIC", ((long(*)(id,SEL))objc_msgSend)(o, @selector(dynamic)));
    PB("RESOLVE-NOW", [o respondsToSelector:@selector(dynamic)]);
    objc_release(o);
}

static void section_initialize(void)
{
    C32InitSub *s = [C32InitSub new];
    (void)s;
    P("INIT-SUPER-COUNT", initSuperCount);
    P("INIT-SUB-COUNT", initSubCount);
    PS("INIT-ORDER", initOrder);
    [C32InitSub class];
    [s class];
    P("INIT-SUPER-COUNT2", initSuperCount);
    P("INIT-SUB-COUNT2", initSubCount);
    objc_release(s);
}

static void section_swizzle(void)
{
    C32Base *o = [C32Base new];
    Method a = class_getInstanceMethod([C32Base class], @selector(swA));
    Method b = class_getInstanceMethod([C32Base class], @selector(swB));
    IMP ia = method_getImplementation(a), ib = method_getImplementation(b);
    method_exchangeImplementations(a, b);
    P("SWIZ-EXCHANGE-A", ((long(*)(id,SEL))objc_msgSend)(o, @selector(swA)));
    P("SWIZ-EXCHANGE-B", ((long(*)(id,SEL))objc_msgSend)(o, @selector(swB)));
    method_exchangeImplementations(a, b);
    PB("SWIZ-RESTORE", method_getImplementation(a) == ia && method_getImplementation(b) == ib);
    int ta = tramp_available();
    PB("TRAMP-AVAIL", ta);
    if (ta) {
        IMP newImp = imp_implementationWithBlock(^long(id self) { (void)self; return 77; });
        IMP old = method_setImplementation(a, newImp);
        P("SWIZ-SETIMP", ((long(*)(id,SEL))objc_msgSend)(o, @selector(swA)));
        method_setImplementation(a, old);
        imp_removeBlock(newImp);
        IMP repl = imp_implementationWithBlock(^long(id self) { (void)self; return 78; });
        Method cm = class_getInstanceMethod([C32Base class], @selector(catMethod));
        IMP cmOld = method_getImplementation(cm);
        IMP prev = class_replaceMethod([C32Base class], @selector(catMethod), repl, "q@:");
        P("SWIZ-REPLACE", ((long(*)(id,SEL))objc_msgSend)(o, @selector(catMethod)));
        PB("SWIZ-REPLACE-PREV", prev == cmOld);
        method_setImplementation(cm, prev);
        imp_removeBlock(repl);
    } else {
        P("SWIZ-SETIMP", -1);
        P("SWIZ-REPLACE", -1);
        PB("SWIZ-REPLACE-PREV", 0);
    }
    objc_release(o);
}

static void section_assoc(void)
{
    C32Base *o = [C32Base new];
    C32Tracker *t = [C32Tracker new];
    objc_setAssociatedObject(o, "k1", t, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    PB("ASSOC-GET", objc_getAssociatedObject(o, "k1") == t);
    PB("ASSOC-OTHER", objc_getAssociatedObject(o, "k2") == nil);
    objc_setAssociatedObject(o, "k1", nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    PB("ASSOC-CLEAR", objc_getAssociatedObject(o, "k1") == nil);
    objc_setAssociatedObject(o, "k1", t, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_removeAssociatedObjects(o);
    PB("ASSOC-REMOVEALL", objc_getAssociatedObject(o, "k1") == nil);
    assocDeallocCount = 0;
    C32Tracker *t2 = [C32Tracker new];
    objc_setAssociatedObject(o, "k3", t2, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_release(t2);
    objc_release(o); o = nil;
    P("ASSOC-DEALLOC", assocDeallocCount);

    C32Base *o2 = [C32Base new];
    C32Copyable *c = [C32Copyable new];
    objc_setAssociatedObject(o2, "kc", c, OBJC_ASSOCIATION_COPY_NONATOMIC);
    PB("ASSOC-COPY", objc_getAssociatedObject(o2, "kc") != c);
    PB("ASSOC-COPY-NONNIL", objc_getAssociatedObject(o2, "kc") != nil);
    objc_removeAssociatedObjects(o2);
    objc_release(c);
    objc_release(o2);
}

static void section_arc(void)
{
    id pool = objc_autoreleasePoolPush();
    C32Tracker *t = [C32Tracker new];
    assocDeallocCount = 0;
    PB("ARC-RETAIN-SAME", objc_retain(t) == t);
    objc_release(t);
    PB("ARC-AUTORELEASE-SAME", objc_autorelease(t) == t);
    objc_autoreleasePoolPop(pool);
    P("ARC-POOL-DEALLOC", assocDeallocCount);

    id pool2 = objc_autoreleasePoolPush();
    C32Tracker *t2 = [C32Tracker new];
    id rv = objc_autoreleaseReturnValue(t2);
    PB("ARC-RV-SAME", rv == t2);
    PB("ARC-CLAIM-SAME", objc_claimAutoreleasedReturnValue(rv) == t2);
    id rv2 = objc_autoreleaseReturnValue(t2);
    PB("ARC-RARV-SAME", objc_retainAutoreleasedReturnValue(rv2) == t2);
    objc_autoreleasePoolPop(pool2);

    id pool3 = objc_autoreleasePoolPush();
    C32Tracker *t3 = [C32Tracker new];
    assocDeallocCount = 0;
    PB("ARC-RETAIN-AUTORELEASE", objc_retainAutorelease(t3) == t3);
    objc_release(t3);
    objc_autoreleasePoolPop(pool3);
    P("ARC-RETAIN-AUTORELEASE-DEALLOC", assocDeallocCount);

    int have = 0;
    for (int i = 0; i <= 15; i++) { char nm[24]; snprintf(nm, sizeof nm, "objc_retain_x%d", i); if (dlsym(RTLD_DEFAULT, nm)) have++; }
    for (int i = 19; i <= 28; i++) { char nm[24]; snprintf(nm, sizeof nm, "objc_retain_x%d", i); if (dlsym(RTLD_DEFAULT, nm)) have++; }
    P("ARC-RETAIN-XN", (long)have);
    have = 0;
    for (int i = 0; i <= 15; i++) { char nm[24]; snprintf(nm, sizeof nm, "objc_release_x%d", i); if (dlsym(RTLD_DEFAULT, nm)) have++; }
    for (int i = 19; i <= 28; i++) { char nm[24]; snprintf(nm, sizeof nm, "objc_release_x%d", i); if (dlsym(RTLD_DEFAULT, nm)) have++; }
    P("ARC-RELEASE-XN", (long)have);
    PB("ARC-CLAIM-SYM", dlsym(RTLD_DEFAULT, "objc_claimAutoreleasedReturnValue") != NULL);
    PB("ARC-RV-SYM", dlsym(RTLD_DEFAULT, "objc_autoreleaseReturnValue") != NULL);
    PB("ARC-RETAIN-SYM", dlsym(RTLD_DEFAULT, "objc_retain") != NULL);
    PB("ARC-RELEASE-SYM", dlsym(RTLD_DEFAULT, "objc_release") != NULL);
    PB("ARC-AUTORELEASE-SYM", dlsym(RTLD_DEFAULT, "objc_autorelease") != NULL);
}

static void section_blocks(void)
{
    __block long counter = 0;
    long captured = 5;
    long (^stack)(long) = ^long(long x) { counter += x; return captured + x; };
    P("BLOCK-STACK", stack(3));
    P("BLOCK-BLOCKVAR", counter);
    long (^heap)(long) = (long (^)(long))_Block_copy((const void *)stack);
    P("BLOCK-HEAP", heap(4));
    P("BLOCK-BLOCKVAR2", counter);
    _Block_release((const void *)heap);

    blockDeallocCount = 0;
    C32BlockTracker *t = [C32BlockTracker new];
    long (^b2)(void) = (long (^)(void))_Block_copy(^(void) { return (long)t; });
    objc_release(t);
    PB("BLOCK-CAPTURE-ALIVE", b2() != 0);
    P("BLOCK-CAPTURE-DEALLOC-BEFORE", blockDeallocCount);
    _Block_release((const void *)b2);
    P("BLOCK-CAPTURE-DEALLOC-AFTER", blockDeallocCount);

    __block C32BlockTracker *bt = [C32BlockTracker new];
    blockDeallocCount = 0;
    long (^b3)(void) = (long (^)(void))_Block_copy(^(void) { objc_release(bt); bt = nil; return 1; });
    b3();
    _Block_release((const void *)b3);
    P("BLOCK-BLOCKVAR-OBJ-DEALLOC", blockDeallocCount);
}

static void section_sync(void)
{
    C32Base *o = [C32Base new];
    long n = 0;
    @synchronized (o) { n++; @synchronized (o) { n++; } }
    P("SYNC-NESTED", n);
    objc_release(o);
}

static void unknown_sel_child(void)
{
    BOOL caught = NO;
    @try { ((void(*)(id,SEL))objc_msgSend)([C32Base new], @selector(noSuchMethodExc)); }
    @catch (id r) { caught = (r != nil); }
    PB("EXC-MSG-UNKNOWN-CAUGHT", caught);
}

static void section_exceptions(void)
{
    C32Exc *e = [C32Exc new];
    long caught = 0, finallyN = 0;
    @try { @throw e; }
    @catch (C32Exc *ce) { caught = (ce == e) ? 1 : 2; }
    @finally { finallyN++; }
    P("EXC-CATCH-CLASS", caught);
    P("EXC-FINALLY", finallyN);

    caught = 0;
    @try { @try { @throw e; } @catch (id x) { @throw; } }
    @catch (id y) { caught = (y == e) ? 1 : 2; }
    P("EXC-RETHROW", caught);

    caught = 0; finallyN = 0;
    @try {
        @try { @throw e; } @finally { finallyN++; }
    } @catch (id z) { caught = (z == e); }
    P("EXC-FINALLY-THEN-CATCH", caught * 10 + finallyN);

    caught = 0;
    @try { objc_exception_throw(e); }
    @catch (id q) { caught = (q == e); }
    P("EXC-THROW-FN", caught);

    int ur = run_child(unknown_sel_child);
    print_child("EXC-MSG-UNKNOWN", ur);
    objc_release(e);
}

static void uncaught_child(void)
{
    @throw [C32Exc new];
}

static void section_uncaught(void)
{
    int r = run_child(uncaught_child);
    print_child("EXC-UNCAUGHT", r);
}

/* weak references */
@interface C32WeakObj : NSObject @end
@implementation C32WeakObj @end

static void section_weak(void)
{
    id pool = objc_autoreleasePoolPush();
    C32WeakObj *o = [C32WeakObj new];
    id w = nil;
    objc_initWeak(&w, o);
    PB("WEAK-LOAD", objc_loadWeak(&w) == o);
    id rr = objc_loadWeakRetained(&w);
    PB("WEAK-LOAD-RETAINED", rr == o);
    objc_release(rr);

    id w2 = nil;
    objc_initWeak(&w2, o);
    id w3 = nil;
    objc_moveWeak(&w3, &w2);
    PB("WEAK-MOVE", objc_loadWeak(&w3) == o);
    objc_destroyWeak(&w3);

    id w4 = nil;
    objc_initWeak(&w4, o);
    id w5 = nil;
    objc_copyWeak(&w5, &w4);
    PB("WEAK-COPY", objc_loadWeak(&w5) == o);
    objc_storeWeak(&w5, nil);
    PB("WEAK-STORE-NIL", objc_loadWeak(&w5) == nil);
    objc_destroyWeak(&w5);
    objc_destroyWeak(&w4);

    objc_release(o);
    objc_autoreleasePoolPop(pool);
    PB("WEAK-ZERO-AFTER-DEALLOC", objc_loadWeak(&w) == nil);
    objc_destroyWeak(&w);
}

static void section_protocols(void)
{
    Protocol *p = @protocol(C32Proto);
    PS("PROTO-NAME", protocol_getName(p));
    PB("PROTO-LOOKUP", objc_getProtocol("C32Proto") == p);
    PB("PROTO-CONFORMS-NSOBJECT", protocol_conformsToProtocol(p, objc_getProtocol("NSObject")));
    PB("PROTO-CLASS-CONFORMS", class_conformsToProtocol([C32ProtoImpl class], p));
    struct objc_method_description d = protocol_getMethodDescription(p, @selector(protoReq), YES, YES);
    PB("PROTO-METHOD", d.name != NULL && d.types != NULL);
    unsigned int mn = 0;
    struct objc_method_description *md = protocol_copyMethodDescriptionList(p, YES, YES, &mn);
    P("PROTO-METHOD-COUNT", (long)mn);
    free(md);
    unsigned int pn = 0;
    Protocol *__unsafe_unretained *pl = class_copyProtocolList([C32ProtoImpl class], &pn);
    P("PROTO-CLASS-LIST", (long)pn);
    free(pl);
    PB("PROTO-CAT-METHOD", [C32ProtoImpl conformsToProtocol:p]);
    C32Base *o = [C32Base new];
    PB("CATEGORY-METHOD", [o respondsToSelector:@selector(catMethod)]);
    P("CATEGORY-CALL", ((long(*)(id,SEL))objc_msgSend)(o, @selector(catMethod)));
    objc_release(o);
}

/* ------------------------------------------------------------------ */
/* tagged pointers through a dlopen'd Foundation, isolated in a child */

static void tagged_child(void)
{
    void *h = dlopen("/System/Library/Frameworks/Foundation.framework/Foundation", RTLD_LAZY | RTLD_LOCAL);
    PB("FND-DLOPEN", h != NULL);
    if (!h) return;

    uintptr_t *mask = (uintptr_t *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_mask");
    PB("TAG-MASK-SYM", mask != NULL);
    uintptr_t m = mask ? *mask : ((uintptr_t)1 << 63);
    P("TAG-MASK-MSB", (long)((m >> 63) & 1));
    P("TAG-MASK-LSB", (long)(m & 1));

    Class NSNumberC = objc_getClass("NSNumber");
    Class NSStringC = objc_getClass("NSString");
    Class NSDateC = objc_getClass("NSDate");
    PB("TAG-CLASSES", NSNumberC && NSStringC && NSDateC);

    id n = ((id(*)(id,SEL,int))objc_msgSend)((id)NSNumberC, sel_registerName("numberWithInt:"), 42);
    PB("TAG-NUM-TAGGED", n && (((uintptr_t)n & m) != 0));
    PB("TAG-NUM-INT", n && ((int(*)(id,SEL))objc_msgSend)(n, sel_registerName("intValue")) == 42);
    PB("TAG-NUM-DOUBLE", n && ((double(*)(id,SEL))objc_msgSend)(n, sel_registerName("doubleValue")) == 42.0);
    Class nc = n ? object_getClass(n) : nil;
    PB("TAG-NUM-CLASS", nc != nil);
    PB("TAG-NUM-KIND", n && ((BOOL(*)(id,SEL,Class))objc_msgSend)(n, sel_registerName("isKindOfClass:"), NSNumberC));
    PB("TAG-NUM-RETAIN", objc_retain(n) == n);
    objc_release(n);
    id na = objc_autorelease(n);
    PB("TAG-NUM-AUTORELEASE", na == n);
    id nr = objc_autoreleaseReturnValue(n);
    PB("TAG-NUM-CLAIM", objc_claimAutoreleasedReturnValue(nr) == n);

    id s = ((id(*)(id,SEL,const char*))objc_msgSend)((id)NSStringC, sel_registerName("stringWithUTF8String:"), "abc");
    PB("TAG-STR-TAGGED", s && (((uintptr_t)s & m) != 0));
    PB("TAG-STR-LEN", s && ((unsigned long(*)(id,SEL))objc_msgSend)(s, sel_registerName("length")) == 3);
    PB("TAG-STR-CHAR", s && ((unsigned short(*)(id,SEL,unsigned long))objc_msgSend)(s, sel_registerName("characterAtIndex:"), 1) == 'b');
    PB("TAG-STR-EQUAL", s && ((BOOL(*)(id,SEL,id))objc_msgSend)(s, sel_registerName("isEqual:"), ((id(*)(id,SEL,const char*))objc_msgSend)((id)NSStringC, sel_registerName("stringWithUTF8String:"), "abc")));

    id dt = ((id(*)(id,SEL,double))objc_msgSend)((id)NSDateC, sel_registerName("dateWithTimeIntervalSinceReferenceDate:"), 1234.0);
    PB("TAG-DATE-TAGGED", dt && (((uintptr_t)dt & m) != 0));
    PB("TAG-DATE-TIME", dt && fabs(((double(*)(id,SEL))objc_msgSend)(dt, sel_registerName("timeIntervalSinceReferenceDate")) - 1234.0) < 0.5);

    id big = ((id(*)(id,SEL,long))objc_msgSend)((id)NSNumberC, sel_registerName("numberWithLong:"), 0x123456789L);
    PB("TAG-NUM-BIG-NONTAGGED-OR-OK", big && ((long(*)(id,SEL))objc_msgSend)(big, sel_registerName("longValue")) == 0x123456789L);

}

static void section_tagged(void)
{
    int r = run_child(tagged_child);
    print_child("TAGGED-CHILD", r);
}

/* custom tagged classes: exercises the runtime's own tag registration,
   encoding and msgSend/retain/release on tagged pointers even when the
   guest Foundation has no tagged classes of its own.  Runs in a child
   because a mask/layout mismatch crashes in the messenger. */

@interface C32TagClass : NSObject
- (long)tagValue;
@end
@implementation C32TagClass
- (long)tagValue { return 4242; }
@end

static void custom_tagged_child(void)
{
    void (*reg)(uint16_t, Class) = (void (*)(uint16_t, Class))dlsym(RTLD_DEFAULT, "_objc_registerTaggedPointerClass");
    Class (*getcls)(uint16_t) = (Class (*)(uint16_t))dlsym(RTLD_DEFAULT, "_objc_getClassForTag");
    uintptr_t *mask = (uintptr_t *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_mask");
    uintptr_t *obf = (uintptr_t *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_obfuscator");
    uintptr_t *extMask = (uintptr_t *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_ext_mask");
    unsigned *extShift = (unsigned *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_ext_slot_shift");
    unsigned *extPl = (unsigned *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_ext_payload_lshift");
    unsigned *extPr = (unsigned *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_ext_payload_rshift");
    uintptr_t *basicMask = mask;
    unsigned *basicShift = (unsigned *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_slot_shift");
    unsigned *basicPl = (unsigned *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_payload_lshift");
    unsigned *basicPr = (unsigned *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_payload_rshift");
    PB("TAGC-REG-SYM", reg != NULL && getcls != NULL && mask != NULL && obf != NULL);
    if (!reg || !getcls || !mask || !obf || !extMask || !extShift || !extPl || !extPr) return;
    Class cls = [C32TagClass class];
    uintptr_t value = 0x123;

    reg(200, cls);
    PB("TAGC-EXT-CLASS", getcls(200) == cls);
    uintptr_t enc = *extMask | ((uintptr_t)(200 - 8) << *extShift) | ((value << *extPr) >> *extPl);
    id extObj = (id)(enc ^ *obf);
    PB("TAGC-EXT-TAGGED", ((uintptr_t)extObj & *basicMask) == *basicMask);
    /* No ISA check: getIsa() looks up the obfuscated slot, so a hand-built
       pointer's class depends on the random obfuscator, not on the runtime. */
    PB("TAGC-EXT-RETAIN", objc_retain(extObj) == extObj);
    objc_release(extObj);
    PB("TAGC-EXT-RELEASE", 1);

    if (basicMask && basicShift && basicPl && basicPr) {
        reg(6, cls);
        PB("TAGC-BASIC-CLASS", getcls(6) == cls);
        uintptr_t benc = *basicMask | ((uintptr_t)6 << *basicShift) | ((value << *basicPr) >> *basicPl);
        id basicObj = (id)(benc ^ *obf);
        PB("TAGC-BASIC-TAGGED", ((uintptr_t)basicObj & *basicMask) == *basicMask);
        PB("TAGC-BASIC-RETAIN", objc_retain(basicObj) == basicObj);
        objc_release(basicObj);
        PB("TAGC-BASIC-RELEASE", 1);
    }
}

static void section_custom_tagged(void)
{
    int r = run_child(custom_tagged_child);
    print_child("CUSTOM-TAGGED-CHILD", r);
}

/* ------------------------------------------------------------------ */

/* Each section runs in its own child so one fatal runtime path cannot
   hide the rest of the probe; the parent records how the child ended. */
static void run_section(const char *name, void (*fn)(void))
{
    pid_t p = fork();
    if (p == 0) {
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(p, &st, 0);
    if (WIFEXITED(st) && WEXITSTATUS(st) == 0)
        printf("C32-SECTION-%s=ok\n", name);
    else if (WIFSIGNALED(st))
        printf("C32-SECTION-%s=sig%d\n", name, WTERMSIG(st));
    else
        printf("C32-SECTION-%s=exit%d\n", name, WIFEXITED(st) ? WEXITSTATUS(st) : 99);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("C32-BEGIN\n");
    run_section("BASICS", section_basics);
    run_section("MSGSEND", section_msgsend);
    run_section("FORWARD", section_forward);
    run_section("INIT", section_initialize);
    run_section("SWIZZLE", section_swizzle);
    run_section("ASSOC", section_assoc);
    run_section("ARC", section_arc);
    run_section("BLOCKS", section_blocks);
    run_section("SYNC", section_sync);
    run_section("EXC", section_exceptions);
    run_section("UNCAUGHT", section_uncaught);
    run_section("WEAK", section_weak);
    run_section("PROTO", section_protocols);
    run_section("TAGGED", section_tagged);
    run_section("CUSTOM-TAGGED", section_custom_tagged);
    printf("C32-END\n");
    return 0;
}
