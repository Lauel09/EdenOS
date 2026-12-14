/* SPDX-License-Identifier: MPL-2.0 */
/* F77 IOSurface offscreen breadth 4 (CANON Phase 3, arm64).
   After F71's 156 checks: bulk attachments and property mutation after
   create, purgeable residency transitions, use-count atomicity and global
   accounting, base address across lock/unlock cycles, mach-port lifetime
   edges and plane layout for more pixel formats.  Same source runs on the
   macOS host (system IOSurface) and in the guest (Eden IOSurface).  Every
   golden line is "F77 <group> <key>=<value>", deterministic and free of
   addresses, IDs, port names and pids.  Lines prefixed F77X are diagnostic
   edge facts excluded from the golden (documented deviations).
   Usage: F77-probe [golden] */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>

extern const CFStringRef kIOSurfaceName;
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);
extern int IOSurfaceGetCacheMode(IOSurfaceRef);
extern void IOSurfaceIncrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern void IOSurfaceDecrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForAnyOtherCategory(IOSurfaceRef, uint32_t);
extern size_t IOSurfaceGetNumberOfUseCountCategories(void);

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
    /* Unbuffered: the guest serial log must show the last line before a crash. */
    fwrite(outbuf + flushed, 1, outlen - flushed, stdout);
    fflush(stdout);
    flushed = outlen;
}

static unsigned long long fnv(const unsigned char *p, size_t n) {
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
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
static CFMutableDictionaryRef plane_dict(size_t w, size_t h, size_t bpe) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfacePlaneWidth, (long long)w);
    dict_int(d, kIOSurfacePlaneHeight, (long long)h);
    dict_int(d, kIOSurfacePlaneBytesPerElement, (long long)bpe);
    return d;
}
static IOSurfaceRef mk_surface(long long w, long long h, uint32_t fmt, long long bpe,
                               int planes, int global, const char *name) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, w);
    dict_int(d, kIOSurfaceHeight, h);
    dict_int(d, kIOSurfacePixelFormat, fmt);
    dict_int(d, kIOSurfaceBytesPerElement, bpe);
    if (global) dict_bool(d, kIOSurfaceIsGlobal, 1);
    if (name) dict_str(d, kIOSurfaceName, name);
    if (planes) {
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < planes; i++) {
            CFMutableDictionaryRef p = plane_dict(i == 0 ? (size_t)w : (size_t)((w + 1) / 2),
                i == 0 ? (size_t)h : (size_t)((h + 1) / 2), i == 0 ? 1 : 2);
            CFArrayAppendValue(a, p);
            CFRelease(p);
        }
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        CFRelease(a);
    }
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}
static void fill_pattern(unsigned char *b, size_t n, unsigned mult, unsigned add) {
    if (!b) return;
    for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(i * mult + add);
}

/* ---- group b: bulk attachments and property mutation after create ---- */
#define BULK_N 192
static void bulk_key(char *buf, size_t n, int i) { snprintf(buf, n, "bulk.%03d", i); }
static void bulk_val(char *buf, size_t n, int i) { snprintf(buf, n, "v%03d", i * 7 % 1000); }
static void group_bulk(void) {
    IOSurfaceRef s = mk_surface(32, 16, 'BGRA', 4, 0, 0, "F77B");
    emit("F77 b b0 created=%d\n", s != NULL);
    if (!s) return;
    size_t seed0 = IOSurfaceGetSeed(s);
    CFMutableDictionaryRef bulk = dict_new();
    char kb[32], vb[32];
    for (int i = 0; i < BULK_N; i++) {
        bulk_key(kb, sizeof kb, i);
        bulk_val(vb, sizeof vb, i);
        CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, kb, kCFStringEncodingUTF8);
        CFStringRef v = CFStringCreateWithCString(kCFAllocatorDefault, vb, kCFStringEncodingUTF8);
        if (k && v) CFDictionarySetValue(bulk, k, v);
        if (k) CFRelease(k);
        if (v) CFRelease(v);
    }
    IOSurfaceSetValues(s, bulk);
    CFRelease(bulk);
    CFDictionaryRef all = IOSurfaceCopyAllValues(s);
    emit("F77 b b0 set192 count=%d\n", all ? (int)CFDictionaryGetCount(all) : -1);
    if (all) CFRelease(all);
    CFTypeRef spot = IOSurfaceCopyValue(s, CFSTR("bulk.137"));
    emit("F77 b b0 spot=%d\n", spot && CFEqual(spot, CFSTR("v959")));
    if (spot) CFRelease(spot);

    /* snapshot independence: an old CopyAllValues keeps the old value */
    CFDictionaryRef snap = IOSurfaceCopyAllValues(s);
    CFTypeRef snapv = snap ? CFDictionaryGetValue(snap, CFSTR("bulk.137")) : NULL;
    IOSurfaceSetValue(s, CFSTR("bulk.137"), CFSTR("changed"));
    CFTypeRef nowv = IOSurfaceCopyValue(s, CFSTR("bulk.137"));
    emit("F77 b b0 overwr snap-old=%d now-new=%d\n",
         snapv && CFEqual(snapv, CFSTR("v959")), nowv && CFEqual(nowv, CFSTR("changed")));
    if (nowv) CFRelease(nowv);
    if (snap) CFRelease(snap);
    all = IOSurfaceCopyAllValues(s);
    emit("F77 b b0 overwr count=%d\n", all ? (int)CFDictionaryGetCount(all) : -1);
    if (all) CFRelease(all);

    /* bulk removal through a lookup wrapper is visible from the original */
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    for (int i = 1; i < BULK_N; i += 2) {
        bulk_key(kb, sizeof kb, i);
        CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, kb, kCFStringEncodingUTF8);
        if (k) { IOSurfaceRemoveValue(w ? w : s, k); CFRelease(k); }
    }
    all = IOSurfaceCopyAllValues(s);
    emit("F77 b b0 rm96 wrap=%d count=%d has-137=%d has-138=%d\n", w != NULL,
         all ? (int)CFDictionaryGetCount(all) : -1,
         all ? CFDictionaryContainsKey(all, CFSTR("bulk.137")) : -1,
         all ? CFDictionaryContainsKey(all, CFSTR("bulk.138")) : -1);
    if (all) CFRelease(all);

    /* large data attachment round-trips by value, not by pointer */
    size_t bn = 65536;
    unsigned char *bb = malloc(bn);
    fill_pattern(bb, bn, 13, 1);
    CFDataRef big = CFDataCreate(kCFAllocatorDefault, bb, (CFIndex)bn);
    IOSurfaceSetValue(s, CFSTR("big"), big);
    CFDataRef big2 = (CFDataRef)IOSurfaceCopyValue(s, CFSTR("big"));
    int bigEq = big2 && CFEqual(big, big2);
    int bigLen = big2 ? (int)CFDataGetLength(big2) : -1;
    unsigned long long h1 = big2 ? fnv(CFDataGetBytePtr(big2), (size_t)CFDataGetLength(big2)) : 0;
    unsigned long long h0 = fnv(bb, bn);
    if (big2) CFRelease(big2);
    CFMutableDataRef bm = CFDataCreateMutableCopy(kCFAllocatorDefault, 0, big);
    if (bm && CFDataGetLength(bm)) ((unsigned char *)CFDataGetBytePtr(bm))[0] ^= 0xff;
    CFDataRef big3 = (CFDataRef)IOSurfaceCopyValue(s, CFSTR("big"));
    int stored = big3 && CFDataGetBytePtr(big3)[0] == bb[0];
    if (big3) CFRelease(big3);
    emit("F77 b b0 big len=%d eq=%d fnv-eq=%d mut-safe=%d\n", bigLen,
         bigEq, h1 == h0, stored);
    if (bm) { CFDataRef bmc = CFDataCreate(kCFAllocatorDefault, CFDataGetBytePtr(bm), CFDataGetLength(bm)); (void)bmc; CFRelease(bm); }
    CFRelease(big);
    free(bb);

    /* NULL value: host behavior, and it must not disturb the rest */
    IOSurfaceSetValue(s, CFSTR("bulk.000"), NULL);
    CFTypeRef nullv = IOSurfaceCopyValue(s, CFSTR("bulk.000"));
    emit("F77 b b0 null-set present=%d\n", nullv != NULL);
    if (nullv) CFRelease(nullv);
    emit("F77 b b0 seed-same=%d geom-same=%d\n", IOSurfaceGetSeed(s) == seed0,
         IOSurfaceGetWidth(s) == 32 && IOSurfaceGetHeight(s) == 16);
    if (w) CFRelease(w);
    CFRelease(s);
}

/* ---- group r: purgeable residency transitions ---- */
static void group_purge(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F77R");
    emit("F77 r r0 created=%d\n", s != NULL);
    if (!s) return;
    unsigned char *b = IOSurfaceGetBaseAddress(s);
    size_t n = IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s);
    memset(b, 0x5A, n);
    uint32_t old = 99;
    kern_return_t kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
    emit("F77 r r0 init=%x old=%u\n", kr, old);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    emit("F77 r r0 vol=%x old=%u first=%02x\n", kr, old, b[0]);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F77 r r0 empty=%x old=%u first=%02x\n", kr, old, b[0]);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F77 r r0 empty2=%x old=%u\n", kr, old);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
    emit("F77 r r0 keep=%x old=%u\n", kr, old);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    emit("F77 r r0 vol-sticky=%x old=%u\n", kr, old);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, &old);
    emit("F77 r r0 nv=%x old=%u\n", kr, old);
    memset(b, 0x66, n);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    emit("F77 r r0 vol-keep=%x old=%u first=%02x\n", kr, old, b[0]);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F77 r r0 empty3=%x old=%u first=%02x\n", kr, old, b[0]);
    memset(b, 0x77, n);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F77 r r0 empty4=%x old=%u first=%02x\n", kr, old, b[0]);
    old = 77;
    kr = IOSurfaceSetPurgeable(s, 4, &old);
    emit("F77 r r0 bad4=%x old=%u\n", kr, old);
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, NULL);
    emit("F77 r r0 null-old=%x\n", kr);

    /* residency is surface state: a second ref sees and changes it */
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, NULL);
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    old = 99;
    kr = w ? IOSurfaceSetPurgeable(w, kIOSurfacePurgeableKeepCurrent, &old) : -1;
    emit("F77 r r0 wrap=%x old=%u\n", kr, old);
    memset(b, 0x42, n);
    old = 99;
    kr = w ? IOSurfaceSetPurgeable(w, kIOSurfacePurgeableEmpty, &old) : -1;
    emit("F77 r r0 wrapempty=%x old=%u first=%02x\n", kr, old, b[0]);
    if (w) CFRelease(w);

    /* transitions while locked and while in use */
    memset(b, 0x31, n);
    uint32_t ls = 0;
    IOSurfaceLock(s, 0, &ls);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F77 r r0 locked=%x old=%u first=%02x\n", kr, old, b[0]);
    IOSurfaceUnlock(s, 0, NULL);
    memset(b, 0x32, n);
    IOSurfaceIncrementUseCount(s);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F77 r r0 inuse=%x old=%u first=%02x\n", kr, old, b[0]);
    IOSurfaceDecrementUseCount(s);

    /* a live mach port: purge still applies, use stays global */
    mach_port_t port = IOSurfaceCreateMachPort(s);
    old = 99;
    kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    emit("F77 r r0 port=%x old=%u inuse=%d\n", kr, old, (int)IOSurfaceIsInUse(s));
    if (port) mach_port_deallocate(mach_task_self(), port);
    CFRelease(s);
}

/* ---- group g: use-count atomicity and global accounting ---- */
struct GArg { IOSurfaceRef s; int n; int inc; };
static void *g_thread(void *p) {
    struct GArg *a = (struct GArg *)p;
    for (int i = 0; i < a->n; i++) {
        if (a->inc) IOSurfaceIncrementUseCount(a->s);
        else IOSurfaceDecrementUseCount(a->s);
    }
    return NULL;
}
static void g_threads(IOSurfaceRef s, int nth, int per, int inc) {
    pthread_t th[8];
    struct GArg a = { s, per, inc };
    for (int i = 0; i < nth; i++) pthread_create(&th[i], NULL, g_thread, &a);
    for (int i = 0; i < nth; i++) pthread_join(th[i], NULL);
}
static void group_use(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F77U");
    emit("F77 g g0 created=%d\n", s != NULL);
    if (!s) return;
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    emit("F77 g g0 start use=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    IOSurfaceIncrementUseCount(s);
    emit("F77 g g0 w1 use-s=%d use-w=%d inuse-s=%d inuse-w=%d\n", IOSurfaceGetUseCount(s),
         IOSurfaceGetUseCount(w), (int)IOSurfaceIsInUse(s), (int)IOSurfaceIsInUse(w));
    IOSurfaceIncrementUseCount(w);
    emit("F77 g g0 w2 use=%d\n", IOSurfaceGetUseCount(s));
    IOSurfaceDecrementUseCount(s);
    emit("F77 g g0 dec1 use=%d\n", IOSurfaceGetUseCount(w));
    IOSurfaceDecrementUseCount(w);
    emit("F77 g g0 dec2 use=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    g_threads(s, 4, 250, 1);
    emit("F77 g g0 thr-inc use=%d\n", IOSurfaceGetUseCount(s));
    g_threads(s, 4, 250, 0);
    emit("F77 g g0 thr-dec use=%d\n", IOSurfaceGetUseCount(s));

    /* categories are per surface, visible through any ref */
    IOSurfaceIncrementUseCountForCategory(w, 0);
    emit("F77 g g0 cat0 use=%d c0s=%d c0w=%d any=%d\n", IOSurfaceGetUseCount(s),
         (int)IOSurfaceIsInUseForCategory(s, 0), (int)IOSurfaceIsInUseForCategory(w, 0),
         (int)IOSurfaceIsInUseForAnyOtherCategory(s, 0));
    IOSurfaceIncrementUseCountForCategory(s, 1);
    emit("F77 g g0 cat1 use=%d c1=%d\n", IOSurfaceGetUseCount(s),
         (int)IOSurfaceIsInUseForCategory(w, 1));
    IOSurfaceDecrementUseCountForCategory(w, 0);
    IOSurfaceDecrementUseCountForCategory(s, 1);
    emit("F77 g g0 catend use=%d c0=%d c1=%d\n", IOSurfaceGetUseCount(s),
         (int)IOSurfaceIsInUseForCategory(s, 0), (int)IOSurfaceIsInUseForCategory(s, 1));
    emit("F77 g g0 ncat=%d\n", (int)IOSurfaceGetNumberOfUseCountCategories());

    /* a live mach port is global use, not local use count */
    mach_port_t port = IOSurfaceCreateMachPort(s);
    emit("F77 g g0 port use=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    if (port) mach_port_deallocate(mach_task_self(), port);
    emit("F77X g portgone inuse=%d\n", (int)IOSurfaceIsInUse(s));
    if (w) CFRelease(w);
    CFRelease(s);
}

/* ---- group a: base address across lock/unlock cycles ---- */
static void group_base(void) {
    IOSurfaceRef s = mk_surface(32, 16, 'BGRA', 4, 0, 0, "F77A");
    emit("F77 a a0 created=%d\n", s != NULL);
    if (!s) return;
    unsigned char *b0 = IOSurfaceGetBaseAddress(s);
    uint32_t prev = IOSurfaceGetSeed(s);
    int mono = 1, bases = 1, planesb = 1;
    unsigned char *p0 = IOSurfaceGetBaseAddressOfPlane(s, 0);
    for (int i = 0; i < 5; i++) {
        uint32_t ls = 0, us = 0;
        IOSurfaceLock(s, 0, &ls);
        if (ls != prev + 1) mono = 0;
        us = ls;
        IOSurfaceUnlock(s, 0, &us);
        if (us != ls) mono = 0;
        prev = us;
        if (IOSurfaceGetBaseAddress(s) != b0) bases = 0;
        if (IOSurfaceGetBaseAddressOfPlane(s, 0) != p0) planesb = 0;
    }
    emit("F77 a a0 cycles mono=%d base-stable=%d plane-stable=%d seed=%u\n", mono, bases, planesb, prev);
    uint32_t rs1 = 0, rs2 = 0;
    IOSurfaceLock(s, kIOSurfaceLockReadOnly, &rs1);
    IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &rs2);
    emit("F77 a a0 rlock seed=%u,%u same=%d\n", rs1, rs2, rs1 == rs2 && rs1 == prev);

    /* lock on one ref, unlock on another: the kernel lock state is the surface's */
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    uint32_t cs = 0, cu = 0;
    kern_return_t cl = w ? IOSurfaceLock(s, 0, &cs) : -1;
    kern_return_t cr = w ? IOSurfaceUnlock(w, 0, &cu) : -1;
    emit("F77 a a0 cross lock=%x unlock=%x seed=%u,%u\n", cl, cr, cs, cu);

    /* base address relation to plane 0 and across a purge */
    size_t off = IOSurfaceGetOffsetOfPlane(s, 0);
    unsigned char *bp = IOSurfaceGetBaseAddressOfPlane(s, 0);
    emit("F77 a a0 plane0 rel=%d off=%zu\n", b0 && bp ? (bp - b0) == (long)off : -1, off);
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, NULL);
    emit("F77 a a0 purge base-same=%d\n", IOSurfaceGetBaseAddress(s) == b0);
    if (w) CFRelease(w);
    CFRelease(s);
}

/* ---- group m: mach-port lifetime edges ---- */
static void group_port(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F77M");
    emit("F77 m m0 created=%d\n", s != NULL);
    if (!s) return;
    mach_port_t p = IOSurfaceCreateMachPort(s);
    emit("F77 m m0 port=%d\n", p != MACH_PORT_NULL);
    if (p == MACH_PORT_NULL) { CFRelease(s); return; }
    IOSurfaceRef w1 = IOSurfaceLookupFromMachPort(p);
    IOSurfaceRef w2 = IOSurfaceLookupFromMachPort(p);
    emit("F77 m m0 double w1=%d w2=%d same-id=%d distinct=%d\n", w1 != NULL, w2 != NULL,
         w1 && w2 && IOSurfaceGetID(w1) == IOSurfaceGetID(w2), w1 != w2);
    if (w1) IOSurfaceSetValue(w1, CFSTR("mk"), CFSTR("mv"));
    CFTypeRef mv = w2 ? IOSurfaceCopyValue(w2, CFSTR("mk")) : NULL;
    emit("F77 m m0 meta-share=%d\n", mv && CFEqual(mv, CFSTR("mv")));
    if (mv) CFRelease(mv);
    if (w1) { CFRelease(w1); }
    emit("F77 m m0 rel-w1 w2-geom=%d\n", w2 && IOSurfaceGetWidth(w2) == 16);

    /* two ports for one surface stay independent */
    mach_port_t p2 = IOSurfaceCreateMachPort(s);
    emit("F77 m m0 two ports=%d distinct=%d\n", p2 != MACH_PORT_NULL, p2 != p);
    if (p2) mach_port_deallocate(mach_task_self(), p2);
    IOSurfaceRef w3 = IOSurfaceLookupFromMachPort(p);
    emit("F77 m m0 dealloc-one lookup=%d\n", w3 != NULL);
    if (w3) CFRelease(w3);

    /* dead and bogus names */
    emit("F77 m m0 dead-name lookup=%d\n", IOSurfaceLookupFromMachPort(MACH_PORT_DEAD) != NULL);
    emit("F77 m m0 bogus lookup=%d\n", IOSurfaceLookupFromMachPort(0x12345) != NULL);

    /* right transfer failure: sending to a dead destination fails and the
       surface port stays usable */
    mach_port_t gone = MACH_PORT_NULL;
    mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &gone);
    mach_port_mod_refs(mach_task_self(), gone, MACH_PORT_RIGHT_RECEIVE, -1);
    struct { mach_msg_header_t h; mach_msg_body_t b; mach_msg_port_descriptor_t d[1]; } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_bits = MACH_MSGH_BITS_COMPLEX | MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
    msg.h.msgh_remote_port = gone;
    msg.h.msgh_id = 0x77;
    msg.b.msgh_descriptor_count = 1;
    msg.d[0].name = p;
    msg.d[0].disposition = MACH_MSG_TYPE_COPY_SEND;
    msg.d[0].type = MACH_MSG_PORT_DESCRIPTOR;
    msg.h.msgh_size = sizeof(msg);
    kern_return_t xkr = mach_msg(&msg.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(msg), 0, MACH_PORT_NULL, 100, MACH_PORT_NULL);
    IOSurfaceRef wa = IOSurfaceLookupFromMachPort(p);
    emit("F77 m m0 xfer-fail skr-nz=%d lookup=%d\n", xkr != KERN_SUCCESS, wa != NULL);
    if (wa) CFRelease(wa);

    /* dropping the last send right ends the surface port name */
    mach_port_deallocate(mach_task_self(), p);
    IOSurfaceRef wgone = IOSurfaceLookupFromMachPort(p);
    emit("F77 m m0 death lookup=%d\n", wgone != NULL);
    if (wgone) CFRelease(wgone);
    if (w2) CFRelease(w2);
    CFRelease(s);
}

/* ---- group l: plane layout breadth ---- */
struct LCase2 { uint32_t fmt; int bpe; int planes; };
static void group_layout(void) {
    static const struct LCase2 cases[] = {
        { 'ARGB', 4, 0 }, { 'ABGR', 4, 0 }, { '422f', 2, 0 }, { '444f', 2, 0 },
        { 'L008', 1, 0 }, { 'A008', 1, 0 }, { 'yuvs', 2, 0 }, { 0, 4, 0 },
    };
    static const int widths[] = { 4, 33, 129 };
    for (size_t ci = 0; ci < sizeof cases / sizeof cases[0]; ci++) {
        for (size_t wi = 0; wi < sizeof widths / sizeof widths[0]; wi++) {
            uint32_t f = cases[ci].fmt;
            char tag[40];
            snprintf(tag, sizeof tag, "%08x.%d.%d", f, cases[ci].bpe, widths[wi]);
            IOSurfaceRef s = mk_surface(widths[wi], 9, f, cases[ci].bpe, cases[ci].planes, 0, NULL);
            emit("F77 l %s created=%d\n", tag, s != NULL);
            if (!s) continue;
            size_t bpr = IOSurfaceGetBytesPerRow(s), alloc = IOSurfaceGetAllocSize(s);
            size_t w = IOSurfaceGetWidth(s);
            unsigned char *base = IOSurfaceGetBaseAddress(s);
            unsigned char *p0 = IOSurfaceGetBaseAddressOfPlane(s, 0);
            emit("F77 l %s bpr=%zu bpr128=%d bprge=%d alloc16k=%d base4k=%d p0rel=%d\n", tag, bpr,
                 bpr % 128 == 0, bpr >= w * IOSurfaceGetBytesPerElement(s),
                 alloc % 16384 == 0, base && ((uintptr_t)base % 4096) == 0,
                 base && p0 ? (int)(p0 - base) : -1);
            size_t np = IOSurfaceGetPlaneCount(s);
            size_t prevEnd = 0;
            int mono = 1, page = 1, szok = 1;
            for (size_t i = 0; i < np; i++) {
                size_t off = IOSurfaceGetOffsetOfPlane(s, i), sz = IOSurfaceGetSizeOfPlane(s, i);
                size_t pbpr = IOSurfaceGetBytesPerRowOfPlane(s, i);
                size_t ph = IOSurfaceGetHeightOfPlane(s, i);
                if (off < prevEnd) mono = 0;
                if (off % 16384) page = 0;
                if (sz < pbpr * ph) szok = 0;
                prevEnd = off + sz;
            }
            emit("F77 l %s planes=%zu mono=%d page=%d szok=%d fit=%d zeq=%d\n", tag, np, mono,
                 page, szok, prevEnd <= alloc,
                 np ? IOSurfaceGetBytesPerRowOfPlane(s, 0) == bpr : -1);
            CFRelease(s);
        }
    }

    /* explicit three-plane layout with fixed offsets */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 64);
        dict_int(d, kIOSurfaceHeight, 32);
        dict_int(d, kIOSurfacePixelFormat, '420v');
        dict_int(d, kIOSurfaceBytesPerElement, 1);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < 3; i++) {
            CFMutableDictionaryRef p = plane_dict(i ? 32 : 64, i ? 16 : 32, 1);
            dict_int(p, kIOSurfacePlaneOffset, i ? (i == 1 ? 16384 : 24576) : 0);
            dict_int(p, kIOSurfacePlaneBytesPerRow, 128);
            CFArrayAppendValue(a, p);
            CFRelease(p);
        }
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        CFRelease(a);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F77 l 3plane created=%d\n", s != NULL);
        if (s) {
            emit("F77 l 3plane planes=%zu alloc=%zu off=%zu,%zu,%zu sz=%zu,%zu,%zu\n",
                 IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s),
                 IOSurfaceGetOffsetOfPlane(s, 0), IOSurfaceGetOffsetOfPlane(s, 1),
                 IOSurfaceGetOffsetOfPlane(s, 2), IOSurfaceGetSizeOfPlane(s, 0),
                 IOSurfaceGetSizeOfPlane(s, 1), IOSurfaceGetSizeOfPlane(s, 2));
            CFRelease(s);
        }
    }

    /* degenerate geometry with an explicit allocation */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 0);
        dict_int(d, kIOSurfaceHeight, 0);
        dict_int(d, kIOSurfaceAllocSize, 16384);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F77 l zero created=%d\n", s != NULL);
        if (s) {
            emit("F77 l zero w=%zu h=%zu alloc=%zu bpr=%zu base=%d\n", IOSurfaceGetWidth(s),
                 IOSurfaceGetHeight(s), IOSurfaceGetAllocSize(s), IOSurfaceGetBytesPerRow(s),
                 IOSurfaceGetBaseAddress(s) != NULL);
            CFRelease(s);
        }
    }
}

int main(int argc, char **argv) {
    group_bulk();
    group_purge();
    group_use();
    group_base();
    group_port();
    group_layout();
    if (argc == 2) {
        FILE *g = fopen(argv[1], "r");
        if (g) {
            static char gold[4096][256];
            int gn = 0;
            while (gn < 4096 && fgets(gold[gn], sizeof gold[gn], g)) {
                size_t l = strlen(gold[gn]);
                if (l && gold[gn][l-1] == '\n') gold[gn][l-1] = 0;
                gn++;
            }
            fclose(g);
            int gi = 0, bad = 0, matched = 0;
            char *p = outbuf;
            while (p < outbuf + outlen) {
                char *nl = memchr(p, '\n', (size_t)(outbuf + outlen - p));
                size_t len = nl ? (size_t)(nl - p) : (size_t)(outbuf + outlen - p);
                if (len >= 3 && !strncmp(p, "F77 ", 4)) {
                    int ok = gi < gn && strlen(gold[gi]) == len && !strncmp(gold[gi], p, len);
                    if (ok) matched++; else { bad++; fprintf(stderr, "DIFF line %d: [%.*s]\n", gi + 1, (int)len, p); }
                    gi++;
                }
                p += len + (nl ? 1 : 0);
            }
            fprintf(stderr, "F77-REPORT golden=%d matched=%d bad=%d\n", gn, matched, bad);
        }
    }
    return 0;
}
