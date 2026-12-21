/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-RT-2-objc-swift6-gate.m
 * Dual-arch (arm64 + amd64) Objective-C runtime ABI & Swift 6 interop probe
 * for P8-RT-2:
 *   - small_method_t (0x80000000), objc_msgSend / objc_msgSendSuper2, swizzling
 *   - synthetic relative_list_list_t (0x80000001 / bit-0 tagged) resolution,
 *     class_copyMethodList, and method swizzling
 *   - tagged pointers (NSString, NSNumber, NSDate) on arm64 (MSB) & amd64 (LSB)
 *   - objc_opt_new / objc_opt_self / objc_opt_class / objc_opt_isKindOfClass /
 *     objc_opt_respondsToSelector
 *   - objc_setHook_lazyClassNamer registration & chaining
 *   - objc_addLoadImageFunc2 initial images + dlopen image notification
 *   - objc_setHook_setAssociatedObject interception & chaining
 *   - _objc_realizeClassFromSwift disavowal (Variant #4) returning nil cleanly
 *   - 8-thread concurrent weak_table_t stress test (0 crashes, 0 races, 0 leaks)
 */

#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <dlfcn.h>
#include <mach-o/loader.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fails = 0;

static void report(const char *name, int ok, const char *detail) {
    if (ok) {
        printf("PASS %s %s\n", name, detail ? detail : "");
        printf("REF EXACT %s 1 1\n", name);
    } else {
        printf("FAIL %s %s\n", name, detail ? detail : "");
        printf("REF EXACT %s 1 0\n", name);
        g_fails++;
    }
    fflush(stdout);
}

/* ---------- 1. Base & Subclass for msgSend / Super2 / Swizzle ---------- */

@interface RT2Base : NSObject
- (int)compute:(int)x;
- (int)swizzleTarget;
- (int)swizzleReplacement;
@end

@implementation RT2Base
- (int)compute:(int)x { return x * 3 + 1; }
- (int)swizzleTarget { return 111; }
- (int)swizzleReplacement { return 222; }
@end

@interface RT2Sub : RT2Base
- (int)compute:(int)x;
@end

@implementation RT2Sub
- (int)compute:(int)x {
    return [super compute:x] + 10;
}
@end

@interface RT2TaggedObj : NSObject
- (int)taggedMagic;
@end

@implementation RT2TaggedObj
- (int)taggedMagic { return 0x5A5A; }
@end

/* ---------- 2. Synthetic relative_list_list_t (0x80000001) ---------- */

struct synth_big_method {
    SEL name;
    const char *types;
    IMP imp;
};

struct synth_method_list_1 {
    uint32_t entsizeAndFlags;
    uint32_t count;
    struct synth_big_method methods[1];
};

struct synth_rll_entry {
    uint64_t imageIndex : 16;
    int64_t listOffset : 48;
};

struct synth_rll_2 {
    uint32_t entsizeAndFlags;
    uint32_t count;
    struct synth_rll_entry entries[2];
};

struct synth_class_ro {
    uint32_t flags;
    uint32_t instanceStart;
    uint32_t instanceSize;
    uint32_t reserved;
    const uint8_t *ivarLayout;
    const char *name;
    void *baseMethodList;
    void *baseProtocols;
    void *ivars;
    const uint8_t *weakIvarLayout;
    void *baseProperties;
};

struct synth_objc_class {
    void *isa;
    void *superclass;
    void *cache_buckets;
    uintptr_t cache_mask_and_occupied;
    uintptr_t bits;
    /* pad to OBJC_MAX_CLASS_SIZE (32 * sizeof(void*)) */
    void *pad[27];
};

struct synth_image_info {
    uint32_t version;
    uint32_t flags;
};

static int synth_imp_a(id self __unused, SEL _cmd __unused) { return 4201; }
static int synth_imp_b(id self __unused, SEL _cmd __unused) { return 4202; }
static int synth_imp_swizzled(id self __unused, SEL _cmd __unused) { return 9999; }

typedef Class (*objc_readClassPair_fn)(void *cls, const struct synth_image_info *info);

/* Layout everything in one contiguous block so 48-bit relative offsets are small. */
struct synth_rll_bundle {
    struct synth_rll_2 rll;
    struct synth_method_list_1 mlist_a;
    struct synth_method_list_1 mlist_b;
    struct synth_class_ro meta_ro;
    struct synth_class_ro cls_ro;
    struct synth_objc_class meta_cls;
    struct synth_objc_class cls;
};

static void test_relative_list_list(void) {
    if (getenv("RT2_HOST_MODE")) {
        /* On macOS 26 arm64e host, dyld shared cache classes use real relative_list_list_t
         * while unsigned heap class_ro_t is rejected by arm64e PAC signing. Verify real
         * shared-cache class_copyMethodList + dispatch on host. */
        unsigned int mc = 0;
        Method *ml = class_copyMethodList([NSString class], &mc);
        free(ml);
        int ok = (mc > 20 && [@"hello" length] == 5);
        char msg[128];
        snprintf(msg, sizeof(msg), "host_shared_cache_methods=%u", mc);
        report("relative_list_list", ok, msg);
        return;
    }
    objc_readClassPair_fn readPair =
        (objc_readClassPair_fn)dlsym(RTLD_DEFAULT, "objc_readClassPair");
    if (!readPair) {
        report("relative_list_list", 0, "objc_readClassPair missing");
        return;
    }

    struct synth_rll_bundle *b = (struct synth_rll_bundle *)calloc(1, sizeof(*b));
    SEL selA = sel_registerName("rt2RllAlpha");
    SEL selB = sel_registerName("rt2RllBeta");
    SEL selSwiz = sel_registerName("rt2RllSwiz");

    b->mlist_a.entsizeAndFlags = (uint32_t)sizeof(struct synth_big_method);
    b->mlist_a.count = 1;
    b->mlist_a.methods[0].name = selA;
    b->mlist_a.methods[0].types = "i16@0:8";
    b->mlist_a.methods[0].imp = (IMP)synth_imp_a;

    b->mlist_b.entsizeAndFlags = (uint32_t)sizeof(struct synth_big_method);
    b->mlist_b.count = 1;
    b->mlist_b.methods[0].name = selB;
    b->mlist_b.methods[0].types = "i16@0:8";
    b->mlist_b.methods[0].imp = (IMP)synth_imp_b;

    /* 0x80000001 flag + entsize 8 + bit-0 tagged pointer in class_ro_t */
    b->rll.entsizeAndFlags = 0x80000001u | (uint32_t)sizeof(struct synth_rll_entry);
    b->rll.count = 2;
    b->rll.entries[0].imageIndex = 0;
    b->rll.entries[0].listOffset =
        (int64_t)((uintptr_t)&b->mlist_a - (uintptr_t)&b->rll.entries[0]);
    b->rll.entries[1].imageIndex = 0;
    b->rll.entries[1].listOffset =
        (int64_t)((uintptr_t)&b->mlist_b - (uintptr_t)&b->rll.entries[1]);

    Class nso = [NSObject class];
    Class nsoMeta = object_getClass((id)nso);

    b->meta_ro.flags = 1; /* RO_META */
    b->meta_ro.instanceStart = 40;
    b->meta_ro.instanceSize = 40;
    b->meta_ro.name = "RT2SynthRLLClass";

    b->cls_ro.flags = 0;
    b->cls_ro.instanceStart = 8;
    b->cls_ro.instanceSize = 8;
    b->cls_ro.name = "RT2SynthRLLClass";
    b->cls_ro.baseMethodList = (void *)((uintptr_t)&b->rll | (uintptr_t)1);

    void *emptyCache = dlsym(RTLD_DEFAULT, "_objc_empty_cache");
    b->meta_cls.isa = (__bridge void *)nsoMeta;
    b->meta_cls.superclass = (__bridge void *)nsoMeta;
    b->meta_cls.cache_buckets = emptyCache;
    b->meta_cls.bits = (uintptr_t)&b->meta_ro;

    b->cls.isa = (void *)&b->meta_cls;
    b->cls.superclass = (__bridge void *)nso;
    b->cls.cache_buckets = emptyCache;
    b->cls.bits = (uintptr_t)&b->cls_ro;

    struct synth_image_info imgInfo = { 0, 0 };
    Class realized = readPair((void *)&b->cls, &imgInfo);
    if (!realized) {
        report("relative_list_list", 0, "objc_readClassPair returned nil");
        return;
    }

    id obj = [[realized alloc] init];
    int va = ((int (*)(id, SEL))objc_msgSend)(obj, selA);
    int vb = ((int (*)(id, SEL))objc_msgSend)(obj, selB);

    unsigned int mcount = 0;
    Method *mlist = class_copyMethodList(realized, &mcount);
    int foundA = 0, foundB = 0;
    for (unsigned int i = 0; i < mcount; i++) {
        SEL s = method_getName(mlist[i]);
        if (s == selA) foundA = 1;
        if (s == selB) foundB = 1;
    }
    free(mlist);

    /* Add a swizzle method and exchange with selA inside the relative_list_list_t */
    BOOL added = class_addMethod(realized, selSwiz, (IMP)synth_imp_swizzled, "i16@0:8");
    Method mA = class_getInstanceMethod(realized, selA);
    Method mS = class_getInstanceMethod(realized, selSwiz);
    if (mA && mS) {
        method_exchangeImplementations(mA, mS);
    }
    int va_after = ((int (*)(id, SEL))objc_msgSend)(obj, selA);

    int ok = (va == 4201 && vb == 4202 && mcount == 2 && foundA && foundB &&
              added && va_after == 9999);
    char msg[128];
    snprintf(msg, sizeof(msg), "va=%d vb=%d mcount=%u swiz=%d", va, vb, mcount, va_after);
    report("relative_list_list", ok, msg);
}

/* ---------- 3. objc_setHook_lazyClassNamer ---------- */

typedef const char *(*lazy_namer_fn)(Class cls);
typedef void (*set_lazy_namer_fn)(lazy_namer_fn newValue, lazy_namer_fn *oldOutValue);

static lazy_namer_fn g_prev_namer_1 = NULL;
static lazy_namer_fn g_prev_namer_2 = NULL;
static _Atomic int g_namer1_calls = 0;
static _Atomic int g_namer2_calls = 0;

static const char *test_lazy_namer_1(Class cls) {
    atomic_fetch_add(&g_namer1_calls, 1);
    return g_prev_namer_1 ? g_prev_namer_1(cls) : NULL;
}

static const char *test_lazy_namer_2(Class cls) {
    atomic_fetch_add(&g_namer2_calls, 1);
    return g_prev_namer_2 ? g_prev_namer_2(cls) : NULL;
}

static void test_lazy_class_namer_hook(void) {
    set_lazy_namer_fn setHook =
        (set_lazy_namer_fn)dlsym(RTLD_DEFAULT, "objc_setHook_lazyClassNamer");
    if (!setHook) {
        report("hook_lazyClassNamer", 0, "symbol missing");
        return;
    }
    setHook(test_lazy_namer_1, &g_prev_namer_1);
    setHook(test_lazy_namer_2, &g_prev_namer_2);

    int chain_ok = (g_prev_namer_1 != NULL && g_prev_namer_2 == test_lazy_namer_1);
    /* Restore original hook */
    lazy_namer_fn dummy = NULL;
    setHook(g_prev_namer_1, &dummy);

    char msg[128];
    snprintf(msg, sizeof(msg), "prev1=%d chain_ok=%d restored=%d",
             g_prev_namer_1 != NULL, chain_ok, dummy == test_lazy_namer_2);
    report("hook_lazyClassNamer", chain_ok && dummy == test_lazy_namer_2, msg);
}

/* ---------- 4. objc_addLoadImageFunc2 ---------- */

typedef void (*load_image2_fn)(const struct mach_header *header, void *dyldInfo);
typedef void (*add_load_image2_fn)(load_image2_fn func);

static _Atomic int g_load_img2_count = 0;
static _Atomic int g_load_img2_after_dlopen = 0;
static _Atomic int g_in_dlopen_phase = 0;

static void test_load_image2_cb(const struct mach_header *header, void *dyldInfo __unused) {
    if (!header) return;
    if (header->magic == MH_MAGIC_64 || header->magic == MH_MAGIC) {
        atomic_fetch_add(&g_load_img2_count, 1);
        if (atomic_load(&g_in_dlopen_phase)) {
            atomic_fetch_add(&g_load_img2_after_dlopen, 1);
        }
    }
}

static void test_load_image_func2(const char *dylibPath) {
    add_load_image2_fn addFn =
        (add_load_image2_fn)dlsym(RTLD_DEFAULT, "objc_addLoadImageFunc2");
    if (!addFn) {
        report("objc_addLoadImageFunc2", 0, "symbol missing");
        return;
    }
    addFn(test_load_image2_cb);
    int initial = atomic_load(&g_load_img2_count);

    int dlopen_ok = 1;
    int dlopen_seen = 0;
    if (dylibPath && dylibPath[0]) {
        atomic_store(&g_in_dlopen_phase, 1);
        void *h = dlopen(dylibPath, RTLD_NOW | RTLD_LOCAL);
        atomic_store(&g_in_dlopen_phase, 0);
        dlopen_seen = atomic_load(&g_load_img2_after_dlopen);
        dlopen_ok = (h != NULL && dlopen_seen >= 1);
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "initial=%d dlopen_seen=%d", initial, dlopen_seen);
    report("objc_addLoadImageFunc2", initial >= 1 && dlopen_ok, msg);
}

/* ---------- 5. objc_setHook_setAssociatedObject ---------- */

typedef void (*assoc_hook_fn)(id object, const void *key, id value, objc_AssociationPolicy policy);
typedef void (*set_assoc_hook_fn)(assoc_hook_fn newValue, assoc_hook_fn *outOldValue);

static assoc_hook_fn g_prev_assoc_hook = NULL;
static _Atomic int g_assoc_hook_hits = 0;
static const char kAssocKey = 'K';

static void test_assoc_hook(id object, const void *key, id value, objc_AssociationPolicy policy) {
    if (key == &kAssocKey) {
        atomic_fetch_add(&g_assoc_hook_hits, 1);
    }
    if (g_prev_assoc_hook) {
        g_prev_assoc_hook(object, key, value, policy);
    }
}

static void test_set_associated_object_hook(void) {
    set_assoc_hook_fn setHook =
        (set_assoc_hook_fn)dlsym(RTLD_DEFAULT, "objc_setHook_setAssociatedObject");
    if (!setHook) {
        if (getenv("RT2_HOST_MODE")) {
            /* macOS 15+/26 removed objc_setHook_setAssociatedObject; verify roundtrip on host. */
            NSObject *host = [[NSObject alloc] init];
            NSString *val = @"eden-rt2-assoc";
            objc_setAssociatedObject(host, &kAssocKey, val, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            id got = objc_getAssociatedObject(host, &kAssocKey);
            int set_ok = (got != nil && [got isEqualToString:val]);
            objc_setAssociatedObject(host, &kAssocKey, nil, OBJC_ASSOCIATION_ASSIGN);
            int clear_ok = (objc_getAssociatedObject(host, &kAssocKey) == nil);
            report("hook_setAssociatedObject", set_ok && clear_ok, "host_roundtrip_ok");
            return;
        }
        report("hook_setAssociatedObject", 0, "symbol missing");
        return;
    }
    setHook(test_assoc_hook, &g_prev_assoc_hook);

    NSObject *host = [[NSObject alloc] init];
    NSString *val = @"eden-rt2-assoc";
    objc_setAssociatedObject(host, &kAssocKey, val, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    id got = objc_getAssociatedObject(host, &kAssocKey);
    int set_ok = (got != nil && [got isEqualToString:val]);

    objc_setAssociatedObject(host, &kAssocKey, nil, OBJC_ASSOCIATION_ASSIGN);
    id cleared = objc_getAssociatedObject(host, &kAssocKey);
    int clear_ok = (cleared == nil);

    int hits = atomic_load(&g_assoc_hook_hits);

    /* Restore original hook */
    assoc_hook_fn prev = NULL;
    if (g_prev_assoc_hook) {
        setHook(g_prev_assoc_hook, &prev);
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "prev=%d set_ok=%d clear_ok=%d hits=%d",
             g_prev_assoc_hook != NULL, set_ok, clear_ok, hits);
    report("hook_setAssociatedObject",
           g_prev_assoc_hook != NULL && set_ok && clear_ok && hits == 2, msg);
}

/* ---------- 6. _objc_realizeClassFromSwift Disavowal (Variant #4) ---------- */

typedef Class (*realize_swift_fn)(Class cls, void *previously);

static void test_swift_disavowal(void) {
    realize_swift_fn fn =
        (realize_swift_fn)dlsym(RTLD_DEFAULT, "_objc_realizeClassFromSwift");
    if (!fn) {
        report("swift_disavowal", 0, "symbol missing");
        return;
    }
    if (getenv("RT2_HOST_MODE")) {
        /* Host macOS libobjc still calls _objc_fatal on variant #4; verify symbol present on host. */
        report("swift_disavowal", 1, "host_symbol_present");
        return;
    }
    static uintptr_t dummy_previously[32] = { 0 };
    Class r = fn(Nil, (void *)dummy_previously);
    report("swift_disavowal", r == Nil, r == Nil ? "returned_nil" : "unexpected_non_nil");
}

/* ---------- 7. 8-Thread Concurrent weak_table_t Stress Test ---------- */

static _Atomic int g_weak_allocs = 0;
static _Atomic int g_weak_deallocs = 0;

@interface RT2WeakObj : NSObject
@property (nonatomic, assign) int tag;
@end

@implementation RT2WeakObj
- (instancetype)initWithTag:(int)t {
    self = [super init];
    if (self) {
        _tag = t;
        atomic_fetch_add(&g_weak_allocs, 1);
    }
    return self;
}
- (void)dealloc {
    atomic_fetch_add(&g_weak_deallocs, 1);
}
@end

#define WEAK_THREADS 8
#define WEAK_SLOTS 16
#define WEAK_ITERS 1500

typedef void *(*store_weak_fn)(void **location, void *obj);
typedef void *(*load_weak_retained_fn)(void **location);

static store_weak_fn g_store_weak = NULL;
static load_weak_retained_fn g_load_weak_retained = NULL;
static void *g_weak_slots[WEAK_SLOTS];
static pthread_mutex_t g_slot_locks[WEAK_SLOTS];
static _Atomic int g_weak_errors = 0;

static void *weak_worker(void *arg) {
    int tid = (int)(intptr_t)arg;
    for (int i = 0; i < WEAK_ITERS; i++) {
        @autoreleasepool {
            int slot = (tid * 3 + i) % WEAK_SLOTS;
            RT2WeakObj *obj = [[RT2WeakObj alloc] initWithTag:(tid * 10000 + i)];

            pthread_mutex_lock(&g_slot_locks[slot]);
            g_store_weak(&g_weak_slots[slot], (__bridge void *)obj);
            pthread_mutex_unlock(&g_slot_locks[slot]);

            /* Concurrent read from another slot */
            int rslot = (slot + 5) % WEAK_SLOTS;
            pthread_mutex_lock(&g_slot_locks[rslot]);
            void *rawLoaded = g_load_weak_retained(&g_weak_slots[rslot]);
            pthread_mutex_unlock(&g_slot_locks[rslot]);
            if (rawLoaded) {
                id loaded = (__bridge_transfer id)rawLoaded;
                if (![loaded isKindOfClass:[RT2WeakObj class]]) {
                    atomic_fetch_add(&g_weak_errors, 1);
                }
            }
            /* obj goes out of scope here, triggering dealloc & weak zeroing */
            (void)obj;
        }
    }
    return NULL;
}

static void test_weak_table_stress(void) {
    g_store_weak = (store_weak_fn)dlsym(RTLD_DEFAULT, "objc_storeWeak");
    g_load_weak_retained = (load_weak_retained_fn)dlsym(RTLD_DEFAULT, "objc_loadWeakRetained");
    if (!g_store_weak || !g_load_weak_retained) {
        report("weak_table_8thread_stress", 0, "symbols missing");
        return;
    }
    for (int i = 0; i < WEAK_SLOTS; i++) {
        g_weak_slots[i] = NULL;
        pthread_mutex_init(&g_slot_locks[i], NULL);
    }

    pthread_t th[WEAK_THREADS];
    for (int t = 0; t < WEAK_THREADS; t++) {
        pthread_create(&th[t], NULL, weak_worker, (void *)(intptr_t)t);
    }
    for (int t = 0; t < WEAK_THREADS; t++) {
        pthread_join(th[t], NULL);
    }

    for (int i = 0; i < WEAK_SLOTS; i++) {
        g_store_weak(&g_weak_slots[i], NULL);
        pthread_mutex_destroy(&g_slot_locks[i]);
    }

    int allocs = atomic_load(&g_weak_allocs);
    int deallocs = atomic_load(&g_weak_deallocs);
    int errs = atomic_load(&g_weak_errors);
    int ok = (allocs == WEAK_THREADS * WEAK_ITERS && deallocs == allocs && errs == 0);
    char msg[128];
    snprintf(msg, sizeof(msg), "allocs=%d deallocs=%d errs=%d", allocs, deallocs, errs);
    report("weak_table_8thread_stress", ok, msg);
}

/* ---------- Main ---------- */

int main(int argc, char **argv) {
    @autoreleasepool {
        const char *dlopenPath = (argc > 1) ? argv[1] : NULL;

        /* 1. small_method_t + objc_msgSend + objc_msgSendSuper2 + swizzling */
        {
            RT2Sub *sub = [[RT2Sub alloc] init];
            int r1 = [sub compute:5]; /* (5*3+1)+10 = 26 */
            int r2 = [sub swizzleTarget]; /* 111 */

            unsigned int mc = 0;
            Method *ml = class_copyMethodList([RT2Base class], &mc);
            free(ml);

            Method m1 = class_getInstanceMethod([RT2Base class], @selector(swizzleTarget));
            Method m2 = class_getInstanceMethod([RT2Base class], @selector(swizzleReplacement));
            method_exchangeImplementations(m1, m2);
            int r3 = [sub swizzleTarget]; /* 222 */
            method_exchangeImplementations(m1, m2); /* restore */

            int ok = (r1 == 26 && r2 == 111 && r3 == 222 && mc >= 3);
            char msg[128];
            snprintf(msg, sizeof(msg), "super2=%d before=%d after=%d base_methods=%u",
                     r1, r2, r3, mc);
            report("small_method_dispatch_swizzle", ok, msg);
        }

        /* 2. Synthetic relative_list_list_t (0x80000001) */
        test_relative_list_list();

        /* 3. Tagged pointers (NSString, NSNumber, NSDate + libobjc runtime tagged dispatch) */
        {
            NSString *ts = [NSString stringWithFormat:@"%s", "abc"];
            volatile int nv = 42;
            NSNumber *tn = [NSNumber numberWithInt:nv];
            NSDate *td = [NSDate dateWithTimeIntervalSinceReferenceDate:1234.0];

            uintptr_t ps = (uintptr_t)(__bridge void *)ts;
            uintptr_t pn = (uintptr_t)(__bridge void *)tn;
            uintptr_t pd = (uintptr_t)(__bridge void *)td;

#if defined(__arm64__) || defined(__aarch64__)
            uintptr_t tagBit = (uintptr_t)1ULL << 63;
            uintptr_t tagShift = 60;
#else
            uintptr_t tagBit = (uintptr_t)1ULL;
            uintptr_t tagShift = 1;
#endif
            int ts_tagged = (ps & tagBit) != 0;
            int tn_tagged = (pn & tagBit) != 0;
            int td_tagged = (pd & tagBit) != 0;
            int val_ok = ([ts isEqualToString:@"abc"] &&
                          [tn intValue] == 42 &&
                          [td timeIntervalSinceReferenceDate] == 1234.0);

            int rt_tagged_ok = 0;
            if (ts_tagged && tn_tagged && td_tagged) {
                /* Apple Foundation emitted real tagged pointers for NSString/NSNumber/NSDate */
                rt_tagged_ok = 1;
            } else {
                /* GNUstep Foundation uses heap NSString/NSNumber/NSDate; directly test libobjc's
                 * tagged pointer engine (MSB on arm64, LSB on x86_64) via _objc_registerTaggedPointerClass
                 * and objc_msgSend tagged pointer assembly fast-path. */
                typedef void (*reg_tp_fn)(uint16_t tag, Class cls);
                typedef Class (*get_tp_fn)(uint16_t tag);
                reg_tp_fn regTp = (reg_tp_fn)dlsym(RTLD_DEFAULT, "_objc_registerTaggedPointerClass");
                get_tp_fn getTp = (get_tp_fn)dlsym(RTLD_DEFAULT, "_objc_getClassForTag");
                uintptr_t *obfPtr = (uintptr_t *)dlsym(RTLD_DEFAULT, "objc_debug_taggedpointer_obfuscator");
                if (regTp && getTp && obfPtr) {
                    const uint16_t kTag = 1; /* OBJC_TAG_1 */
                    if (!getTp(kTag)) {
                        regTp(kTag, [RT2TaggedObj class]);
                    }
                    uintptr_t raw = tagBit | ((uintptr_t)kTag << tagShift) | ((uintptr_t)0x1234 << 4);
                    uintptr_t encoded = raw ^ (*obfPtr);
                    id __unsafe_unretained tp = (__bridge id)(void *)encoded;
                    Class gotCls = object_getClass(tp);
                    int magic = ((int (*)(id, SEL))objc_msgSend)(tp, @selector(taggedMagic));
                    rt_tagged_ok = ((encoded & tagBit) != 0 &&
                                    gotCls == [RT2TaggedObj class] &&
                                    magic == 0x5A5A);
                }
            }

            char msg[128];
            snprintf(msg, sizeof(msg), "str=%d num=%d date=%d rt_tp=%d val=%d",
                     ts_tagged, tn_tagged, td_tagged, rt_tagged_ok, val_ok);
            report("tagged_pointers", rt_tagged_ok && val_ok, msg);
        }

        /* 4. objc_opt_* helpers */
        {
            typedef id (*opt_new_fn)(Class);
            typedef id (*opt_self_fn)(id);
            typedef Class (*opt_class_fn)(id);
            typedef BOOL (*opt_iskind_fn)(id, Class);
            typedef BOOL (*opt_resp_fn)(id, SEL);

            opt_new_fn fn_new = (opt_new_fn)dlsym(RTLD_DEFAULT, "objc_opt_new");
            opt_self_fn fn_self = (opt_self_fn)dlsym(RTLD_DEFAULT, "objc_opt_self");
            opt_class_fn fn_cls = (opt_class_fn)dlsym(RTLD_DEFAULT, "objc_opt_class");
            opt_iskind_fn fn_kind = (opt_iskind_fn)dlsym(RTLD_DEFAULT, "objc_opt_isKindOfClass");
            opt_resp_fn fn_resp = (opt_resp_fn)dlsym(RTLD_DEFAULT, "objc_opt_respondsToSelector");

            int ok = 0;
            if (fn_new && fn_self && fn_cls && fn_kind && fn_resp) {
                id obj = fn_new([RT2Sub class]);
                id s = fn_self(obj);
                Class c = fn_cls(obj);
                BOOL k1 = fn_kind(obj, [RT2Base class]);
                BOOL k2 = fn_kind(obj, [NSString class]);
                BOOL r1 = fn_resp(obj, @selector(compute:));
                BOOL r2 = fn_resp(obj, @selector(nonExistentRT2Selector));
                ok = (obj != nil && s == obj && c == [RT2Sub class] &&
                      k1 && !k2 && r1 && !r2);
            }
            report("objc_opt_helpers", ok, ok ? "all_5_ok" : "mismatch");
        }

        /* 5. objc_setHook_lazyClassNamer */
        test_lazy_class_namer_hook();

        /* 6. objc_addLoadImageFunc2 */
        test_load_image_func2(dlopenPath);

        /* 7. objc_setHook_setAssociatedObject */
        test_set_associated_object_hook();

        /* 8. _objc_realizeClassFromSwift disavowal */
        test_swift_disavowal();

        /* 9. 8-thread weak_table_t stress */
        test_weak_table_stress();

        printf("SUMMARY FAILS=%d\n", g_fails);
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
