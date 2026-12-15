/* SPDX-License-Identifier: MPL-2.0 */
/* F83 IOSurface breadth 7 (CANON Phase 3/4B). After F82: >3 planes and the
   20-plane cap, compressed plane key combinations, optional creation
   properties (SysMemOnly, IsDisplayable, ProtectionOptions expansion and
   Supports, SliceCount, shifted CacheMode), nested/NULL-seed/plane-mixed
   locks and write lock on Empty, seed increments under 4-thread lock races,
   longer lookup churn and 4-thread create/lookup stress, purge under a
   write lock, and maximum/alignment for the last uncovered key
   (kIOSurfaceRemoteServiceName). F83X lines are diagnostics (ID reuse and
   the kext port-token lifetime) excluded from the golden. */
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
extern int IOSurfaceGetCacheMode(IOSurfaceRef);
extern size_t IOSurfaceGetSliceCount(IOSurfaceRef);
extern uint32_t IOSurfaceGetTileFormat(IOSurfaceRef);
extern Boolean IOSurfaceIsTiled(IOSurfaceRef);
extern Boolean IOSurfaceIsSysMemOnly(IOSurfaceRef);
extern Boolean IOSurfaceIsDisplayable(IOSurfaceRef);
extern uint64_t IOSurfaceGetProtectionOptions(IOSurfaceRef);
extern Boolean IOSurfaceSupportsProtectionOptions(IOSurfaceRef, uint64_t);
extern uint32_t IOSurfaceGetCompressionTypeOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetCompressedTileWidthOfPlane(IOSurfaceRef, size_t);
extern kern_return_t IOSurfaceLockPlane(IOSurfaceRef, size_t, IOSurfaceLockOptions, uint32_t *);
extern kern_return_t IOSurfaceUnlockPlane(IOSurfaceRef, size_t, IOSurfaceLockOptions, uint32_t *);
extern uint32_t IOSurfaceGetSeedOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);
extern const char *kIOSurfaceRemoteServiceName;
extern const CFStringRef kIOSurfaceSysMemOnly;
extern const CFStringRef kIOSurfaceIsDisplayable;
extern const CFStringRef kIOSurfaceProtectionOptions;
extern const CFStringRef kIOSurfaceSliceCount;

static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);
}
static CFMutableDictionaryRef nd(void) {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static void di(CFMutableDictionaryRef d, CFStringRef k, long long v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
    if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); }
}
static void db(CFMutableDictionaryRef d, CFStringRef k, int v) {
    CFDictionarySetValue(d, k, v ? kCFBooleanTrue : kCFBooleanFalse);
}
static IOSurfaceRef mk(CFMutableDictionaryRef d) { IOSurfaceRef s = IOSurfaceCreate(d); CFRelease(d); return s; }
static IOSurfaceRef base16(void) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    return mk(d);
}

/* ---- group v: more than 3 planes, plane-count cap ---- */
static IOSurfaceRef mkplanes(int n) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 64); di(d, kIOSurfaceHeight, 32); di(d, kIOSurfaceBytesPerElement, 1);
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; i < n; i++) {
        CFMutableDictionaryRef p = nd();
        di(p, kIOSurfacePlaneWidth, 32); di(p, kIOSurfacePlaneHeight, 16);
        di(p, kIOSurfacePlaneBytesPerElement, 1);
        CFArrayAppendValue(a, p); CFRelease(p);
    }
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
    return mk(d);
}
static void group_planes_more(void) {
    IOSurfaceRef s4 = mkplanes(4);
    emit("F83 v p4 created=%d\n", s4 != NULL);
    if (s4) {
        emit("F83 v p4 pc=%zu alloc=%zu\n", IOSurfaceGetPlaneCount(s4), IOSurfaceGetAllocSize(s4));
        emit("F83 v p4 p0 off=%zu sz=%zu w=%zu h=%zu bpe=%zu bpr=%zu\n",
             IOSurfaceGetOffsetOfPlane(s4, 0), IOSurfaceGetSizeOfPlane(s4, 0),
             IOSurfaceGetWidthOfPlane(s4, 0), IOSurfaceGetHeightOfPlane(s4, 0),
             IOSurfaceGetBytesPerElementOfPlane(s4, 0), IOSurfaceGetBytesPerRowOfPlane(s4, 0));
        emit("F83 v p4 p3 off=%zu sz=%zu w=%zu h=%zu bpe=%zu bpr=%zu\n",
             IOSurfaceGetOffsetOfPlane(s4, 3), IOSurfaceGetSizeOfPlane(s4, 3),
             IOSurfaceGetWidthOfPlane(s4, 3), IOSurfaceGetHeightOfPlane(s4, 3),
             IOSurfaceGetBytesPerElementOfPlane(s4, 3), IOSurfaceGetBytesPerRowOfPlane(s4, 3));
        emit("F83 v p4 p4 w=%zu base=%d\n", IOSurfaceGetWidthOfPlane(s4, 4),
             IOSurfaceGetBaseAddressOfPlane(s4, 4) != NULL);
        CFRelease(s4);
    }
    IOSurfaceRef s20 = mkplanes(20);
    emit("F83 v p20 created=%d\n", s20 != NULL);
    if (s20) {
        emit("F83 v p20 pc=%zu alloc=%zu plast=%zu,%zu\n", IOSurfaceGetPlaneCount(s20),
             IOSurfaceGetAllocSize(s20), IOSurfaceGetOffsetOfPlane(s20, 19), IOSurfaceGetSizeOfPlane(s20, 19));
        CFRelease(s20);
    }
    IOSurfaceRef s21 = mkplanes(21);
    emit("F83 v p21 created=%d\n", s21 != NULL);
    if (s21) CFRelease(s21);
}

/* ---- group z: compressed plane key combinations ---- */
static void comp_case(const char *name, int type, int tw, int fp, int hdr) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 64); di(d, kIOSurfaceHeight, 32); di(d, kIOSurfaceBytesPerElement, 1);
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef p = nd();
    di(p, kIOSurfacePlaneWidth, 64); di(p, kIOSurfacePlaneHeight, 32); di(p, kIOSurfacePlaneBytesPerElement, 1);
    if (type >= 0) di(p, CFSTR("IOSurfacePlaneCompressionType"), type);
    if (tw >= 0) di(p, CFSTR("IOSurfacePlaneCompressedTileWidth"), tw);
    if (fp >= 0) di(p, CFSTR("IOSurfacePlaneCompressionFootprint"), fp);
    if (hdr >= 0) di(p, CFSTR("IOSurfacePlaneBytesPerCompressedTileHeader"), hdr);
    CFArrayAppendValue(a, p); CFRelease(p);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
    IOSurfaceRef s = mk(d);
    emit("F83 z %s created=%d", name, s != NULL);
    if (s) {
        emit(" ctype=%u tw=%zu alloc=%zu", IOSurfaceGetCompressionTypeOfPlane(s, 0),
             IOSurfaceGetCompressedTileWidthOfPlane(s, 0), IOSurfaceGetAllocSize(s));
        CFRelease(s);
    }
    emit("\n");
}
static void group_compressed(void) {
    comp_case("t0", 0, -1, -1, -1);
    comp_case("t0all", 0, 16, 4096, 128);
    comp_case("t1", 1, -1, -1, -1);
    comp_case("t1all", 1, 16, 4096, 128);
    comp_case("fp", -1, -1, 4096, -1);
    comp_case("hdr", -1, -1, -1, 128);
}

/* ---- group o: optional creation properties ---- */
static IOSurfaceRef opt_surface(CFStringRef k, long long v, int isbool) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    if (k) { if (isbool) db(d, k, (int)v); else di(d, k, v); }
    return mk(d);
}
static void group_optional(void) {
    IOSurfaceRef s = opt_surface(kIOSurfaceSysMemOnly, 1, 1);
    emit("F83 o sysmem created=%d sys=%d disp=%d tiled=%d slice=%zu tilefmt=%u\n", s != NULL,
         s ? (int)IOSurfaceIsSysMemOnly(s) : -1, s ? (int)IOSurfaceIsDisplayable(s) : -1,
         s ? (int)IOSurfaceIsTiled(s) : -1, s ? IOSurfaceGetSliceCount(s) : 0,
         s ? IOSurfaceGetTileFormat(s) : 0);
    if (s) CFRelease(s);
    s = opt_surface(kIOSurfaceIsDisplayable, 1, 1);
    emit("F83 o disp created=%d sys=%d disp=%d\n", s != NULL,
         s ? (int)IOSurfaceIsSysMemOnly(s) : -1, s ? (int)IOSurfaceIsDisplayable(s) : -1);
    if (s) CFRelease(s);
    s = opt_surface(NULL, 0, 0);
    emit("F83 o plain created=%d sys=%d disp=%d prot=%llu\n", s != NULL,
         s ? (int)IOSurfaceIsSysMemOnly(s) : -1, s ? (int)IOSurfaceIsDisplayable(s) : -1,
         s ? (unsigned long long)IOSurfaceGetProtectionOptions(s) : 0);
    if (s) CFRelease(s);
    static const long long prots[] = { 0, 1, 2, 4, 8, 15, 16 };
    static const uint64_t supbits[] = { 1, 2, 4, 8, 15 };
    for (size_t i = 0; i < sizeof prots / sizeof prots[0]; i++) {
        s = opt_surface(kIOSurfaceProtectionOptions, prots[i], 0);
        emit("F83 o prot%lld created=%d", prots[i], s != NULL);
        if (s) {
            int flags = 0;
            for (size_t b = 0; b < sizeof supbits / sizeof supbits[0]; b++)
                if (IOSurfaceSupportsProtectionOptions(s, supbits[b])) flags |= (1 << b);
            emit(" get=%llu supflags=%d", (unsigned long long)IOSurfaceGetProtectionOptions(s), flags);
            CFRelease(s);
        }
        emit("\n");
    }
    s = opt_surface(kIOSurfaceSliceCount, 2, 0);
    emit("F83 o slice2 created=%d slice=%zu\n", s != NULL, s ? IOSurfaceGetSliceCount(s) : 0);
    if (s) CFRelease(s);
    static const long long caches[] = { 256, 2304, 2560 };
    for (size_t i = 0; i < 3; i++) {
        s = opt_surface(kIOSurfaceCacheMode, caches[i], 0);
        emit("F83 o cache%lld created=%d", caches[i], s != NULL);
        if (s) { emit(" get=%d", IOSurfaceGetCacheMode(s)); CFRelease(s); }
        emit("\n");
    }
}

/* ---- group l: nested locks, NULL seed, plane mix, write lock on Empty ---- */
static void group_lock_edges(void) {
    IOSurfaceRef s = base16();
    emit("F83 l l0 created=%d seed0=%u\n", s != NULL, s ? IOSurfaceGetSeed(s) : 99);
    if (!s) return;
    uint32_t a = 0, b = 0, c = 0, u1 = 0, u2 = 0, u3 = 0;
    kern_return_t k1 = IOSurfaceLock(s, 0, &a);
    kern_return_t k2 = IOSurfaceLock(s, 0, &b);
    kern_return_t k3 = IOSurfaceLock(s, 0, &c);
    kern_return_t x1 = IOSurfaceUnlock(s, 0, &u1);
    kern_return_t x2 = IOSurfaceUnlock(s, 0, &u2);
    kern_return_t x3 = IOSurfaceUnlock(s, 0, &u3);
    emit("F83 l l0 nest lock=%x,%x,%x seeds=%u,%u,%u unlock=%x,%x,%x useeds=%u,%u,%u seed=%u\n",
         k1, k2, k3, a, b, c, x1, x2, x3, u1, u2, u3, IOSurfaceGetSeed(s));
    kern_return_t nk = IOSurfaceLock(s, 0, NULL);
    kern_return_t nu = IOSurfaceUnlock(s, 0, NULL);
    emit("F83 l l0 nullseed lock=%x unlock=%x seed=%u\n", nk, nu, IOSurfaceGetSeed(s));
    uint32_t ps = 0, pu = 0;
    kern_return_t lk = IOSurfaceLock(s, 0, &ps);
    kern_return_t puk = IOSurfaceUnlockPlane(s, 0, 0, &pu);
    uint32_t sp99 = IOSurfaceGetSeedOfPlane(s, 99);
    kern_return_t uk = IOSurfaceUnlock(s, 0, &pu);
    emit("F83 l l0 planemix lock=%x/%u unlockplane=%x/%u seedpl99=%u unlock=%x seed=%u\n",
         lk, ps, puk, pu, sp99, uk, IOSurfaceGetSeed(s));
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, NULL);
    uint32_t ea = 0, eb = 0;
    kern_return_t ew = IOSurfaceLock(s, 0, &ea);
    kern_return_t er = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &eb);
    kern_return_t eu1 = IOSurfaceUnlock(s, 0, &ea);
    kern_return_t eu2 = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &eb);
    emit("F83 l l0 emptywr lock=%x/%u read=%x unlocks=%x,%x seed=%u\n", ew, ea, er, eu1, eu2, IOSurfaceGetSeed(s));
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, NULL);
    CFRelease(s);
}

/* ---- group s: seed increments under concurrent write locks ---- */
struct lockjob { IOSurfaceRef s; int iters; int bad; };
static void *lock_worker(void *arg) {
    struct lockjob *j = (struct lockjob *)arg;
    uint32_t sd = 0;
    for (int i = 0; i < j->iters; i++) {
        if (IOSurfaceLock(j->s, 0, &sd) != 0) j->bad++;
        if (IOSurfaceUnlock(j->s, 0, &sd) != 0) j->bad++;
    }
    return NULL;
}
static void group_seed_race(void) {
    IOSurfaceRef s = base16();
    emit("F83 s s0 created=%d\n", s != NULL);
    if (!s) return;
    uint32_t before = IOSurfaceGetSeed(s);
    struct lockjob jobs[4];
    pthread_t th[4];
    for (int i = 0; i < 4; i++) { jobs[i].s = s; jobs[i].iters = 250; jobs[i].bad = 0; }
    for (int i = 0; i < 4; i++) pthread_create(&th[i], NULL, lock_worker, &jobs[i]);
    for (int i = 0; i < 4; i++) pthread_join(th[i], NULL);
    uint32_t after = IOSurfaceGetSeed(s);
    emit("F83 s s0 race delta=%u bad=%d,%d,%d,%d\n", after - before,
         jobs[0].bad, jobs[1].bad, jobs[2].bad, jobs[3].bad);
    CFRelease(s);
}

/* ---- group n: purge to Empty under a write lock ---- */
static void group_purge_writelocked(void) {
    IOSurfaceRef s = base16();
    emit("F83 n n0 created=%d\n", s != NULL);
    if (!s) return;
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    unsigned char *b = IOSurfaceGetBaseAddress(s);
    size_t n = IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s);
    if (b) memset(b, 0xA5, n);
    unsigned char *wb = w ? IOSurfaceGetBaseAddress(w) : NULL;
    uint32_t ls = 0, us = 0;
    kern_return_t lk = IOSurfaceLock(w, 0, &ls);
    uint32_t old = 99;
    kern_return_t pk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    kern_return_t uk = IOSurfaceUnlock(w, 0, &us);
    uint32_t now = 99;
    IOSurfaceSetPurgeable(w, kIOSurfacePurgeableKeepCurrent, &now);
    emit("F83 n n0 wlocked lock=%x/%u purge=%x old=%u unlock=%x/%u now=%u first=%02x,%02x\n",
         lk, ls, pk, old, uk, us, now, b ? b[0] : 0xEE, wb ? wb[0] : 0xEE);
    if (w) CFRelease(w);
    CFRelease(s);
}

/* ---- group r: longer lookup stress and ID reuse ---- */
struct createjob { int iters; int mism; };
static void *create_worker(void *arg) {
    struct createjob *j = (struct createjob *)arg;
    int mism = 0;
    for (int i = 0; i < j->iters; i++) {
        IOSurfaceRef s = base16();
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
static void group_stress(void) {
    int ok = 0;
    for (int i = 0; i < 200; i++) {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 32); di(d, kIOSurfaceHeight, 4); di(d, kIOSurfaceBytesPerElement, 4);
        IOSurfaceRef s = mk(d);
        if (!s) break;
        IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
        if (w) { ok++; CFRelease(w); }
        CFRelease(s);
    }
    emit("F83 r r0 churn ok=%d\n", ok);
    struct createjob jobs[4];
    pthread_t th[4];
    for (int i = 0; i < 4; i++) { jobs[i].iters = 200; jobs[i].mism = 0; }
    for (int i = 0; i < 4; i++) pthread_create(&th[i], NULL, create_worker, &jobs[i]);
    for (int i = 0; i < 4; i++) pthread_join(th[i], NULL);
    emit("F83 r r0 create4 mism=%d,%d,%d,%d\n", jobs[0].mism, jobs[1].mism, jobs[2].mism, jobs[3].mism);
    /* ID reuse is a diagnostic: the host allocates the lowest free ID, so a
       create after a release reuses it. */
    IOSurfaceRef a = base16();
    IOSurfaceID ida = a ? IOSurfaceGetID(a) : 0;
    if (a) CFRelease(a);
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 32); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    IOSurfaceRef bsurf = mk(d);
    IOSurfaceID idb = bsurf ? IOSurfaceGetID(bsurf) : 0;
    IOSurfaceRef viaA = IOSurfaceLookup(ida);
    emit("F83X r reuse sameid=%d lookupA=%d width=%zu\n", ida == idb && ida != 0, viaA != NULL,
         viaA ? IOSurfaceGetWidth(viaA) : 0);
    if (viaA) CFRelease(viaA);
    if (bsurf) CFRelease(bsurf);
    emit("F83 r r0 gone lookup=%d\n", IOSurfaceLookup(idb) != NULL);
}

/* ---- group x: last uncovered key ---- */
/* kIOSurfaceRemoteServiceName is a const char *, not a CFStringRef property
   key (SDK .tbd has no property-keys entry for it as CFString; passing it to
   IOSurfaceGetPropertyMaximum crashes the host).  Pin its string value. */
static void group_props_last(void) {
    emit("F83 x RemoteServiceName value=%s\n", kIOSurfaceRemoteServiceName);
}

/* ---- group g: diagnostics (notifier type ID, port lifetime) ---- */
static void group_diag(void) {
    IOSurfaceRef s = base16();
    mach_port_t port = s ? IOSurfaceCreateMachPort(s) : MACH_PORT_NULL;
    if (port != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), port);
    emit("F83X g portgone inuse=%d\n", s ? (int)IOSurfaceIsInUse(s) : -1);
    if (s) CFRelease(s);
    typedef CFTypeID (*typeid_fn)(void);
    typeid_fn f = (typeid_fn)dlsym(RTLD_DEFAULT, "IOSurfaceNotifierGetTypeID");
    CFTypeID t1 = f ? f() : 0, t2 = f ? f() : 0;
    emit("F83X g notifier nonzero=%d stable=%d distinct=%d\n", t1 != 0, t1 == t2, t1 != IOSurfaceGetTypeID());
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    group_planes_more();
    group_compressed();
    group_optional();
    group_lock_edges();
    group_seed_race();
    group_purge_writelocked();
    group_stress();
    group_props_last();
    group_diag();
    return 0;
}
