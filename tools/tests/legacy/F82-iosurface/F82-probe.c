/* SPDX-License-Identifier: MPL-2.0 */
/* F82 IOSurface offscreen breadth 6 (CANON Phase 3, arm64).
   After F71 (156 checks), F77 (133) and F79 (174): purgeable state across
   refs and mach-port refs, use-count categories beyond the basic pair,
   lock option bit semantics and plane locks, plane layout and out-of-range
   plane getters, lookup races under concurrent create/lookup/release, and
   GetPropertyMaximum/Alignment for the remaining property keys.  Same
   source runs on the macOS host (system IOSurface) and in the guest (Eden
   IOSurface).  Every golden line is "F82 <group> <key>=<value>",
   deterministic and free of addresses, IDs, port names and pids.  Lines
   prefixed F82X are diagnostics excluded from the golden. */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <pthread.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>

extern const CFStringRef kIOSurfaceName;
extern int IOSurfaceGetCacheMode(IOSurfaceRef);
/* SPI not declared by the host SDK header; prototypes pinned by F44/F79. */
extern size_t IOSurfaceGetNumberOfUseCountCategories(void);
extern void IOSurfaceIncrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern void IOSurfaceDecrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForAnyOtherCategory(IOSurfaceRef, uint32_t);
extern kern_return_t IOSurfaceLockPlane(IOSurfaceRef, size_t, IOSurfaceLockOptions, uint32_t *);
extern kern_return_t IOSurfaceUnlockPlane(IOSurfaceRef, size_t, IOSurfaceLockOptions, uint32_t *);
extern uint32_t IOSurfaceGetSeedOfPlane(IOSurfaceRef, size_t);
extern void IOSurfaceGetExtendedPixelsOfPlane(IOSurfaceRef, size_t, uint32_t *, uint32_t *, uint32_t *, uint32_t *);
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);
#include "F82-keys.h"

static char outbuf[1 << 20];
static size_t outlen, flushed;
static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...) {
    if (outlen >= sizeof outbuf - 1) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(outbuf + outlen, sizeof outbuf - outlen, fmt, ap);
    va_end(ap);
    if (n > 0) {
        outlen += (size_t)n;
        if (outlen > sizeof outbuf - 1) outlen = sizeof outbuf - 1;
    }
    fwrite(outbuf + flushed, 1, outlen - flushed, stdout);
    fflush(stdout);
    flushed = outlen;
}

/* ---- IOSurface helpers ---- */
static CFMutableDictionaryRef dict_new(void) {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static void dict_int(CFMutableDictionaryRef d, CFStringRef k, long long v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
    if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); }
}
static void dict_bool(CFMutableDictionaryRef d, CFStringRef k, int v) {
    CFDictionarySetValue(d, k, v ? kCFBooleanTrue : kCFBooleanFalse);
}
static void dict_str(CFMutableDictionaryRef d, CFStringRef k, const char *v) {
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
    if (s) { CFDictionarySetValue(d, k, s); CFRelease(s); }
}
static IOSurfaceRef mk_surface(long long w, long long h, uint32_t fmt, long long bpe, int global, const char *name) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, w);
    dict_int(d, kIOSurfaceHeight, h);
    dict_int(d, kIOSurfacePixelFormat, fmt);
    dict_int(d, kIOSurfaceBytesPerElement, bpe);
    if (global) dict_bool(d, kIOSurfaceIsGlobal, 1);
    if (name) dict_str(d, kIOSurfaceName, name);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}

/* ---- group n: purgeable state across refs and mach-port refs ---- */
static void group_purge_refs(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, "F82N");
    emit("F82 n n0 created=%d\n", s != NULL);
    if (!s) return;
    IOSurfaceID id = IOSurfaceGetID(s);
    IOSurfaceRef w = IOSurfaceLookup(id);
    mach_port_t port = IOSurfaceCreateMachPort(s);
    IOSurfaceRef m = (port != MACH_PORT_NULL) ? IOSurfaceLookupFromMachPort(port) : NULL;
    emit("F82 n n0 refs w=%d m=%d\n", w != NULL, m != NULL);
    if (!w || !m) {
        if (w) CFRelease(w);
        if (m) CFRelease(m);
        if (port != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), port);
        CFRelease(s);
        return;
    }
    unsigned char *b = IOSurfaceGetBaseAddress(s);
    size_t n = IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s);
    if (b) memset(b, 0x5A, n);
    unsigned char *wb = IOSurfaceGetBaseAddress(w);
    unsigned char *mb = IOSurfaceGetBaseAddress(m);
    uint32_t o1 = 99, o2 = 99, o3 = 99;
    kern_return_t k1 = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &o1);
    IOSurfaceSetPurgeable(w, kIOSurfacePurgeableKeepCurrent, &o2);
    IOSurfaceSetPurgeable(m, kIOSurfacePurgeableKeepCurrent, &o3);
    emit("F82 n n0 vol kr=%x old=%u w=%u m=%u\n", k1, o1, o2, o3);

    /* Empty discards the contents, seen through every ref */
    o1 = 99;
    k1 = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &o1);
    o2 = 99; o3 = 99;
    IOSurfaceSetPurgeable(w, kIOSurfacePurgeableKeepCurrent, &o2);
    IOSurfaceSetPurgeable(m, kIOSurfacePurgeableKeepCurrent, &o3);
    emit("F82 n n0 empty kr=%x old=%u w=%u m=%u b=%02x,%02x,%02x\n", k1, o1, o2, o3,
         b ? b[0] : 0xEE, wb ? wb[0] : 0xEE, mb ? mb[0] : 0xEE);

    /* Purge while another ref holds a read lock */
    uint32_t ls = 0, us = 0;
    kern_return_t lk = IOSurfaceLock(w, kIOSurfaceLockReadOnly, &ls);
    o1 = 99;
    k1 = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &o1);
    kern_return_t uk = IOSurfaceUnlock(w, kIOSurfaceLockReadOnly, &us);
    emit("F82 n n0 locked lock=%x purge=%x old=%u unlock=%x seed=%u,%u\n", lk, k1, o1, uk, ls, us);

    /* Volatile while Empty stays Empty */
    o1 = 99;
    k1 = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &o1);
    o2 = 99;
    IOSurfaceSetPurgeable(m, kIOSurfacePurgeableKeepCurrent, &o2);
    emit("F82 n n0 vol-empty kr=%x old=%u now=%u\n", k1, o1, o2);

    /* The port ref keeps the state after the original refs are gone */
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, NULL);
    CFRelease(w);
    CFRelease(s);
    o2 = 99;
    IOSurfaceSetPurgeable(m, kIOSurfacePurgeableKeepCurrent, &o2);
    emit("F82 n n0 port-alive keep=%u\n", o2);
    CFRelease(m);
    mach_port_deallocate(mach_task_self(), port);
}

/* ---- group u: use counts and categories ---- */
static void group_use(void) {
    IOSurfaceRef s = mk_surface(8, 8, 'BGRA', 4, 0, "F82U");
    emit("F82 u u0 created=%d cats=%zu\n", s != NULL, IOSurfaceGetNumberOfUseCountCategories());
    if (!s) return;
    int32_t u0 = IOSurfaceGetUseCount(s);
    int i0 = IOSurfaceIsInUse(s);
    IOSurfaceIncrementUseCount(s);
    IOSurfaceIncrementUseCount(s);
    IOSurfaceIncrementUseCount(s);
    int32_t u3 = IOSurfaceGetUseCount(s);
    int i3 = IOSurfaceIsInUse(s);
    IOSurfaceDecrementUseCount(s);
    IOSurfaceDecrementUseCount(s);
    int32_t u1 = IOSurfaceGetUseCount(s);
    int i1 = IOSurfaceIsInUse(s);
    emit("F82 u u0 use=%d,%d,%d inuse=%d,%d,%d\n", u0, u3, u1, i0, i3, i1);

    IOSurfaceIncrementUseCountForCategory(s, 0);
    IOSurfaceIncrementUseCountForCategory(s, 0);
    IOSurfaceIncrementUseCountForCategory(s, 1);
    emit("F82 u u0 cats c0=%d c1=%d any0=%d any1=%d use=%d inuse=%d\n",
         IOSurfaceIsInUseForCategory(s, 0), IOSurfaceIsInUseForCategory(s, 1),
         IOSurfaceIsInUseForAnyOtherCategory(s, 0), IOSurfaceIsInUseForAnyOtherCategory(s, 1),
         IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s));
    IOSurfaceDecrementUseCountForCategory(s, 0);
    emit("F82 u u0 cat1 c0=%d c1=%d any0=%d any1=%d use=%d\n",
         IOSurfaceIsInUseForCategory(s, 0), IOSurfaceIsInUseForCategory(s, 1),
         IOSurfaceIsInUseForAnyOtherCategory(s, 0), IOSurfaceIsInUseForAnyOtherCategory(s, 1),
         IOSurfaceGetUseCount(s));
    IOSurfaceDecrementUseCountForCategory(s, 1);
    IOSurfaceDecrementUseCountForCategory(s, 0);
    emit("F82 u u0 cat0 c0=%d c1=%d any0=%d any1=%d use=%d inuse=%d\n",
         IOSurfaceIsInUseForCategory(s, 0), IOSurfaceIsInUseForCategory(s, 1),
         IOSurfaceIsInUseForAnyOtherCategory(s, 0), IOSurfaceIsInUseForAnyOtherCategory(s, 1),
         IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s));

    /* Categories are surface state, shared by a lookup wrapper */
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    IOSurfaceIncrementUseCountForCategory(w, 1);
    emit("F82 u u0 wrap c1=%d use=%d\n", IOSurfaceIsInUseForCategory(s, 1), IOSurfaceGetUseCount(s));
    IOSurfaceDecrementUseCountForCategory(w, 1);
    CFRelease(w);

    /* Decrementing below zero clamps */
    IOSurfaceDecrementUseCountForCategory(s, 0);
    IOSurfaceDecrementUseCount(s);
    emit("F82 u u0 under c0=%d use=%d inuse=%d\n",
         IOSurfaceIsInUseForCategory(s, 0), IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s));
    CFRelease(s);
}

/* ---- group l: lock option bits and plane locks ---- */
static void group_lock_opts(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, "F82L");
    emit("F82 l l0 created=%d\n", s != NULL);
    if (!s) return;
    static const uint32_t opts[] = { 4u, 8u, 0x80000000u, 0xffffffffu };
    for (size_t i = 0; i < sizeof opts / sizeof opts[0]; i++) {
        uint32_t a = 0, b = 0;
        kern_return_t lk = IOSurfaceLock(s, opts[i], &a);
        kern_return_t uk = IOSurfaceUnlock(s, opts[i], &b);
        emit("F82 l l0 opt%x lock=%x seed=%u unlock=%x useed=%u\n", opts[i], lk, a, uk, b);
    }
    uint32_t a = 0, b = 0;
    kern_return_t lk = IOSurfaceLock(s, kIOSurfaceLockAvoidSync, &a);
    kern_return_t uk = IOSurfaceUnlock(s, kIOSurfaceLockAvoidSync, &b);
    emit("F82 l l0 avoid lock=%x seed=%u unlock=%x useed=%u\n", lk, a, uk, b);

    lk = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &a);
    uk = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly | kIOSurfaceLockAvoidSync, &b);
    emit("F82 l l0 ro-combo lock=%x unlock=%x seed=%u\n", lk, uk, b);

    lk = IOSurfaceLock(s, 0, &a);
    uk = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &b);
    emit("F82 l l0 wr-ro lock=%x unlock=%x\n", lk, uk);
    uk = IOSurfaceUnlock(s, 0, &b);
    emit("F82 l l0 wr-release unlock=%x seed=%u\n", uk, b);

    a = 0; b = 0;
    kern_return_t plk = IOSurfaceLockPlane(s, 0, kIOSurfaceLockReadOnly, &a);
    kern_return_t puk = IOSurfaceUnlockPlane(s, 0, kIOSurfaceLockReadOnly, &b);
    emit("F82 l l0 plane lock=%x seed=%u unlock=%x useed=%u seedpl=%u\n",
         plk, a, puk, b, IOSurfaceGetSeedOfPlane(s, 0));
    a = 0; b = 0;
    plk = IOSurfaceLockPlane(s, 5, 0, &a);
    uint32_t sp = IOSurfaceGetSeedOfPlane(s, 5);
    puk = IOSurfaceUnlockPlane(s, 5, 0, &b);
    emit("F82 l l0 plane5 lock=%x seed=%u unlock=%x useed=%u seedpl=%u\n", plk, a, puk, b, sp);

    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, NULL);
    lk = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &a);
    uk = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &b);
    emit("F82 l l0 empty-ro lock=%x unlock=%x\n", lk, uk);
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, NULL);
    CFRelease(s);
}

/* ---- group p: plane layout, out-of-range getters, extended pixels ---- */
static void group_planes(void) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, 64);
    dict_int(d, kIOSurfaceHeight, 32);
    dict_int(d, kIOSurfaceBytesPerElement, 1);
    dict_int(d, kIOSurfaceAllocSize, 65536);
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    static const long long offs[3] = { 0, 16384, 32768 };
    for (int i = 0; i < 3; i++) {
        CFMutableDictionaryRef p = dict_new();
        dict_int(p, kIOSurfacePlaneWidth, 32 >> i);
        dict_int(p, kIOSurfacePlaneHeight, 16 >> i);
        dict_int(p, kIOSurfacePlaneBytesPerElement, 1);
        dict_int(p, kIOSurfacePlaneOffset, offs[i]);
        dict_int(p, kIOSurfacePlaneSize, 8192);
        CFArrayAppendValue(a, p);
        CFRelease(p);
    }
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
    CFRelease(a);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    emit("F82 p p0 created=%d\n", s != NULL);
    if (s) {
        unsigned char *base = IOSurfaceGetBaseAddress(s);
        emit("F82 p p0 planes=%zu alloc=%zu\n", IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s));
        for (size_t i = 0; i < 3; i++) {
            unsigned char *pb = IOSurfaceGetBaseAddressOfPlane(s, i);
            emit("F82 p p0 p%zu w=%zu h=%zu bpe=%zu bpr=%zu off=%zu sz=%zu rel=%d ew=%zu eh=%zu\n", i,
                 IOSurfaceGetWidthOfPlane(s, i), IOSurfaceGetHeightOfPlane(s, i),
                 IOSurfaceGetBytesPerElementOfPlane(s, i), IOSurfaceGetBytesPerRowOfPlane(s, i),
                 IOSurfaceGetOffsetOfPlane(s, i), IOSurfaceGetSizeOfPlane(s, i),
                 base && pb ? (int)(pb - base) : -1,
                 IOSurfaceGetElementWidthOfPlane(s, i), IOSurfaceGetElementHeightOfPlane(s, i));
        }
        static const size_t bad[2] = { 3, 99 };
        for (int i = 0; i < 2; i++) {
            size_t ix = bad[i];
            emit("F82 p p0 p%zu w=%zu h=%zu bpe=%zu bpr=%zu off=%zu sz=%zu base=%d\n", ix,
                 IOSurfaceGetWidthOfPlane(s, ix), IOSurfaceGetHeightOfPlane(s, ix),
                 IOSurfaceGetBytesPerElementOfPlane(s, ix), IOSurfaceGetBytesPerRowOfPlane(s, ix),
                 IOSurfaceGetOffsetOfPlane(s, ix), IOSurfaceGetSizeOfPlane(s, ix),
                 IOSurfaceGetBaseAddressOfPlane(s, ix) != NULL);
        }
        uint32_t l = 0, r = 0, t = 0, b = 0;
        IOSurfaceGetExtendedPixelsOfPlane(s, 0, &l, &r, &t, &b);
        emit("F82 p p0 ext=%u,%u,%u,%u\n", l, r, t, b);
        CFRelease(s);
    }

    /* Extended pixels round-trip from the creation dictionary */
    CFMutableDictionaryRef d2 = dict_new();
    dict_int(d2, kIOSurfaceWidth, 16);
    dict_int(d2, kIOSurfaceHeight, 8);
    dict_int(d2, kIOSurfaceBytesPerElement, 4);
    CFMutableArrayRef a2 = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef p2 = dict_new();
    dict_int(p2, kIOSurfacePlaneWidth, 16);
    dict_int(p2, kIOSurfacePlaneHeight, 8);
    dict_int(p2, kIOSurfacePlaneBytesPerElement, 4);
    dict_int(p2, CFSTR("IOSurfacePlaneExtendedPixelsOnLeft"), 3);
    dict_int(p2, CFSTR("IOSurfacePlaneExtendedPixelsOnRight"), 5);
    dict_int(p2, CFSTR("IOSurfacePlaneExtendedPixelsOnTop"), 7);
    dict_int(p2, CFSTR("IOSurfacePlaneExtendedPixelsOnBottom"), 9);
    CFArrayAppendValue(a2, p2);
    CFRelease(p2);
    CFDictionarySetValue(d2, kIOSurfacePlaneInfo, a2);
    CFRelease(a2);
    IOSurfaceRef s2 = IOSurfaceCreate(d2);
    CFRelease(d2);
    emit("F82 p p1 created=%d\n", s2 != NULL);
    if (s2) {
        uint32_t l = 0, r = 0, t = 0, b = 0;
        IOSurfaceGetExtendedPixelsOfPlane(s2, 0, &l, &r, &t, &b);
        emit("F82 p p1 ext=%u,%u,%u,%u\n", l, r, t, b);
        CFRelease(s2);
    }
}

/* ---- group r: lookup races ---- */
struct racejob { IOSurfaceID id; int iters; int ok; };
static void *race_lookup(void *arg) {
    struct racejob *j = (struct racejob *)arg;
    int ok = 0;
    for (int i = 0; i < j->iters; i++) {
        IOSurfaceRef r = IOSurfaceLookup(j->id);
        if (r) { ok++; CFRelease(r); }
    }
    j->ok = ok;
    return NULL;
}
static void run_race(IOSurfaceID id, int iters, int *ok0, int *ok1) {
    struct racejob a = { id, iters, 0 }, b = { id, iters, 0 };
    pthread_t t0, t1;
    if (pthread_create(&t0, NULL, race_lookup, &a) == 0 &&
        pthread_create(&t1, NULL, race_lookup, &b) == 0) {
        pthread_join(t0, NULL);
        pthread_join(t1, NULL);
    }
    *ok0 = a.ok;
    *ok1 = b.ok;
}
struct createjob { int iters; int mism; };
static void *race_create(void *arg) {
    struct createjob *j = (struct createjob *)arg;
    int mism = 0;
    for (int i = 0; i < j->iters; i++) {
        IOSurfaceRef s = mk_surface(4, 4, 'BGRA', 4, 0, NULL);
        if (!s) { mism++; continue; }
        IOSurfaceID id = IOSurfaceGetID(s);
        IOSurfaceRef w = IOSurfaceLookup(id);
        if (!w || IOSurfaceGetID(w) != id) mism++;
        if (w) CFRelease(w);
        CFRelease(s);
    }
    j->mism = mism;
    return NULL;
}
static void group_race(void) {
    IOSurfaceRef s = mk_surface(8, 8, 'BGRA', 4, 0, "F82R");
    emit("F82 r r0 created=%d\n", s != NULL);
    if (!s) return;
    IOSurfaceID id = IOSurfaceGetID(s);
    int o0 = 0, o1 = 0;
    run_race(id, 200, &o0, &o1);
    emit("F82 r r0 alive=%d,%d\n", o0, o1);
    mach_port_t port = IOSurfaceCreateMachPort(s);
    CFRelease(s);
    run_race(id, 200, &o0, &o1);
    /* A bare port holds the kext reference; a plain lookup by ID is not
       "capable", so the stale kext refuses it where the host allows it. */
    emit("F82X r port-alive=%d,%d\n", o0, o1);
    if (port != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), port);
    run_race(id, 200, &o0, &o1);
    emit("F82X r port-gone=%d,%d\n", o0, o1);

    struct createjob j0 = { 100, 0 }, j1 = { 100, 0 };
    pthread_t t0, t1;
    if (pthread_create(&t0, NULL, race_create, &j0) == 0 &&
        pthread_create(&t1, NULL, race_create, &j1) == 0) {
        pthread_join(t0, NULL);
        pthread_join(t1, NULL);
    }
    emit("F82 r r0 create mism=%d,%d\n", j0.mism, j1.mism);
}

/* ---- group x: property maximum/alignment for the remaining keys ---- */
static void group_props_more(void) {
    for (size_t i = 0; i < sizeof f82_keys / sizeof f82_keys[0]; i++) {
        CFStringRef k = *(CFStringRef *)dlsym(RTLD_DEFAULT, f82_keys[i]);
        if (!k) { emit("F82 x %s missing=1\n", f82_keys[i]); continue; }
        emit("F82 x %s max=%zu align=%zu\n", f82_keys[i],
             IOSurfaceGetPropertyMaximum(k), IOSurfaceGetPropertyAlignment(k));
    }
}

/* ---- group g: port use diagnostic and notifier presence ---- */
static void group_port(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, "F82G");
    emit("F82 g g0 created=%d\n", s != NULL);
    if (!s) return;
    mach_port_t port = IOSurfaceCreateMachPort(s);
    emit("F82 g g0 port=%d use=%d inuse=%d\n", port != MACH_PORT_NULL,
         IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    if (port != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), port);
    emit("F82X g portgone inuse=%d\n", (int)IOSurfaceIsInUse(s));
    CFRelease(s);
    typedef CFTypeID (*typeid_fn)(void);
    typeid_fn f = (typeid_fn)dlsym(RTLD_DEFAULT, "IOSurfaceNotifierGetTypeID");
    emit("F82X g notifier typeid-nonzero=%d\n", f ? (f() != 0) : -1);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    group_purge_refs();
    group_use();
    group_lock_opts();
    group_planes();
    group_race();
    group_props_more();
    group_port();
    return 0;
}
