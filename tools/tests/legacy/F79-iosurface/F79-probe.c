/* SPDX-License-Identifier: MPL-2.0 */
/* F79 IOSurface offscreen breadth 5 (CANON Phase 3, arm64).
   After F71's 156 checks and F77's 133: creation-property matrix (row-byte
   alignment, element size, explicit stride/offset/allocation, plane counts,
   plane base, component arrays), lock-option edge semantics, lookup paths
   (existing, global, released, bogus, mach port), purgeable old-state matrix
   and cross-ref contents, GetPropertyMaximum/Alignment for the full key set,
   and compressed/tiled plane properties.  Same source runs on the macOS host
   (system IOSurface) and in the guest (Eden IOSurface).  Every golden line is
   "F79 <group> <key>=<value>", deterministic and free of addresses, IDs, port
   names and pids.  Lines prefixed F79X are diagnostic edge facts excluded
   from the golden (documented deviations).
   Usage: F79-probe [golden] */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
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

/* ---- group c: creation-property matrix ---- */
struct CCase { const char *tag; long long w, h, bpe, ew, eh, bpr, off, alloc; };
static void group_create(void) {
    static const struct CCase cases[] = {
        { "1x1e1",   1, 1, 1, 1, 1, -1, -1, -1 },
        { "127e1", 127, 1, 1, 1, 1, -1, -1, -1 },
        { "128e1", 128, 1, 1, 1, 1, -1, -1, -1 },
        { "129e1", 129, 1, 1, 1, 1, -1, -1, -1 },
        { "16x3e4", 16, 3, 4, 1, 1, -1, -1, -1 },
        { "ew2",   33, 5, 2, 2, 1, -1, -1, -1 },
        { "ew4",   64, 4, 4, 4, 1, -1, -1, -1 },
        { "eh2",   64, 4, 2, 1, 2, -1, -1, -1 },
        { "ew3",   65, 2, 1, 3, 1, -1, -1, -1 },
        { "bpr100", 16, 2, 4, 1, 1, 100, -1, -1 },
        { "bpr128", 16, 2, 4, 1, 1, 128, -1, -1 },
        { "bpr4096", 16, 2, 4, 1, 1, 4096, -1, -1 },
        { "bpr63", 16, 2, 4, 1, 1, 63, -1, -1 },
        { "off16k", 16, 2, 4, 1, 1, -1, 16384, 32768 },
        { "off100", 16, 2, 4, 1, 1, -1, 100, -1 },
        { "off16k-noalloc", 16, 2, 4, 1, 1, -1, 16384, -1 },
        { "alloc1k", 16, 2, 4, 1, 1, -1, -1, 1000 },
        { "alloc16k", 16, 2, 4, 1, 1, -1, -1, 16384 },
        { "alloc64k", 16, 2, 4, 1, 1, -1, -1, 65536 },
        { "ew0",   16, 2, 4, 0, 1, -1, -1, -1 },
        { "eh0",   16, 2, 4, 1, 0, -1, -1, -1 },
        { "bpe0",  16, 2, 0, 1, 1, -1, -1, -1 },
        { "negw",  -1, 2, 4, 1, 1, -1, -1, -1 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const struct CCase *c = &cases[i];
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, c->w);
        dict_int(d, kIOSurfaceHeight, c->h);
        dict_int(d, kIOSurfaceBytesPerElement, c->bpe);
        dict_int(d, kIOSurfaceElementWidth, c->ew);
        dict_int(d, kIOSurfaceElementHeight, c->eh);
        if (c->bpr >= 0) dict_int(d, kIOSurfaceBytesPerRow, c->bpr);
        if (c->off >= 0) dict_int(d, kIOSurfaceOffset, c->off);
        if (c->alloc >= 0) dict_int(d, kIOSurfaceAllocSize, c->alloc);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F79 c %s created=%d\n", c->tag, s != NULL);
        if (!s) continue;
        unsigned char *b = IOSurfaceGetBaseAddress(s);
        unsigned char *p0 = IOSurfaceGetBaseAddressOfPlane(s, 0);
        size_t off0 = IOSurfaceGetOffsetOfPlane(s, 0);
        emit("F79 c %s w=%zu h=%zu bpe=%zu ew=%zu eh=%zu bpr=%zu alloc=%zu planes=%zu\n",
             c->tag, IOSurfaceGetWidth(s), IOSurfaceGetHeight(s), IOSurfaceGetBytesPerElement(s),
             IOSurfaceGetElementWidth(s), IOSurfaceGetElementHeight(s), IOSurfaceGetBytesPerRow(s),
             IOSurfaceGetAllocSize(s), IOSurfaceGetPlaneCount(s));
        emit("F79 c %s off0=%zu p0rel=%d base4k=%d\n", c->tag, off0,
             b && p0 ? (int)(p0 - b) : -1, b && ((uintptr_t)b % 4096) == 0);
        CFRelease(s);
    }

    /* plane counts 0..3 with default plane layout */
    for (int n = 0; n <= 3; n++) {
        char tag[16];
        snprintf(tag, sizeof tag, "pl%d", n);
        IOSurfaceRef s = mk_surface(64, 32, '420v', 1, n, 0, NULL);
        emit("F79 c %s created=%d\n", tag, s != NULL);
        if (!s) continue;
        size_t np = IOSurfaceGetPlaneCount(s);
        emit("F79 c %s planes=%zu alloc=%zu\n", tag, np, IOSurfaceGetAllocSize(s));
        for (size_t i = 0; i < np && i < 4; i++) {
            emit("F79 c %s p%zu w=%zu h=%zu bpe=%zu bpr=%zu off=%zu sz=%zu\n", tag, i,
                 IOSurfaceGetWidthOfPlane(s, i), IOSurfaceGetHeightOfPlane(s, i),
                 IOSurfaceGetBytesPerElementOfPlane(s, i), IOSurfaceGetBytesPerRowOfPlane(s, i),
                 IOSurfaceGetOffsetOfPlane(s, i), IOSurfaceGetSizeOfPlane(s, i));
        }
        CFRelease(s);
    }

    /* explicit plane base equal to / different from the offset */
    for (int variant = 0; variant < 3; variant++) {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 32);
        dict_int(d, kIOSurfaceHeight, 16);
        dict_int(d, kIOSurfaceBytesPerElement, 1);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = plane_dict(32, 16, 1);
        dict_int(p, kIOSurfacePlaneOffset, 16384);
        if (variant == 1) dict_int(p, kIOSurfacePlaneBase, 16384);
        if (variant == 2) dict_int(p, kIOSurfacePlaneBase, 32768);
        CFArrayAppendValue(a, p);
        CFRelease(p);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        CFRelease(a);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F79 c pbase%d created=%d\n", variant, s != NULL);
        if (s) {
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            unsigned char *p0 = IOSurfaceGetBaseAddressOfPlane(s, 0);
            emit("F79 c pbase%d off=%zu rel=%d\n", variant, IOSurfaceGetOffsetOfPlane(s, 0),
                 b && p0 ? (int)(p0 - b) : -1);
            CFRelease(s);
        }
    }

    /* component arrays on a plane */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 8);
        dict_int(d, kIOSurfaceHeight, 4);
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = plane_dict(8, 4, 4);
        CFMutableArrayRef depths = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef offs = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef names = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef types = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableArrayRef ranges = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        static const long long dv[4] = { 8, 8, 8, 8 };
        static const long long ov[4] = { 16, 8, 0, 24 };
        static const long long nv[4] = { 1, 2, 3, 4 };
        static const long long tv[4] = { 0, 0, 0, 0 };
        static const long long rv[4] = { 1, 1, 1, 1 };
        for (int i = 0; i < 4; i++) {
            CFNumberRef n;
            n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &dv[i]); CFArrayAppendValue(depths, n); CFRelease(n);
            n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &ov[i]); CFArrayAppendValue(offs, n); CFRelease(n);
            n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &nv[i]); CFArrayAppendValue(names, n); CFRelease(n);
            n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &tv[i]); CFArrayAppendValue(types, n); CFRelease(n);
            n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &rv[i]); CFArrayAppendValue(ranges, n); CFRelease(n);
        }
        CFDictionarySetValue(p, kIOSurfacePlaneComponentBitDepths, depths);
        CFDictionarySetValue(p, kIOSurfacePlaneComponentBitOffsets, offs);
        CFDictionarySetValue(p, kIOSurfacePlaneComponentNames, names);
        CFDictionarySetValue(p, kIOSurfacePlaneComponentTypes, types);
        CFDictionarySetValue(p, kIOSurfacePlaneComponentRanges, ranges);
        CFRelease(depths); CFRelease(offs); CFRelease(names); CFRelease(types); CFRelease(ranges);
        CFArrayAppendValue(a, p);
        CFRelease(p);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        CFRelease(a);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F79 c comp created=%d\n", s != NULL);
        if (s) {
            size_t nc = IOSurfaceGetNumberOfComponentsOfPlane(s, 0);
            emit("F79 c comp n=%zu\n", nc);
            for (size_t i = 0; i < nc && i < 4; i++) {
                emit("F79 c comp %zu depth=%zu off=%zu name=%d type=%d range=%d\n", i,
                     IOSurfaceGetBitDepthOfComponentOfPlane(s, 0, i),
                     IOSurfaceGetBitOffsetOfComponentOfPlane(s, 0, i),
                     (int)IOSurfaceGetNameOfComponentOfPlane(s, 0, i),
                     (int)IOSurfaceGetTypeOfComponentOfPlane(s, 0, i),
                     (int)IOSurfaceGetRangeOfComponentOfPlane(s, 0, i));
            }
            CFRelease(s);
        }
    }
}

/* ---- group k: lock option edge semantics ---- */
static void group_lock(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F79K");
    emit("F79 k k0 created=%d\n", s != NULL);
    if (!s) return;
    uint32_t sd = 0, ud = 0;
    kern_return_t lk = IOSurfaceLock(s, 0, &sd);
    kern_return_t uk = IOSurfaceUnlock(s, 0, &ud);
    emit("F79 k k0 first lock=%x seed=%u unlock=%x useed=%u\n", lk, sd, uk, ud);

    uint32_t r1 = 0, r2 = 0, ru1 = 0, ru2 = 0;
    kern_return_t rl1 = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &r1);
    kern_return_t rl2 = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &r2);
    kern_return_t rr1 = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &ru1);
    kern_return_t rr2 = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &ru2);
    emit("F79 k k0 r2 lock=%x,%x seed=%u,%u unlock=%x,%x useed=%u,%u\n",
         rl1, rl2, r1, r2, rr1, rr2, ru1, ru2);

    /* mismatched option: read lock released as a write unlock */
    uint32_t mr = 0, mu = 0, mu2 = 0;
    kern_return_t ml = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &mr);
    kern_return_t mu1k = IOSurfaceUnlock(s, 0, &mu);
    kern_return_t mu2k = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &mu2);
    emit("F79 k k0 mism ml=%x mr=%u uw=%x mu=%u ur=%x mu2=%u\n",
         ml, mr, mu1k, mu, mu2k, mu2);

    /* extra unlock after a balanced pair */
    uint32_t w1 = 0, w2 = 0, w3 = 0;
    kern_return_t wl = IOSurfaceLock(s, 0, &w1);
    kern_return_t wu = IOSurfaceUnlock(s, 0, &w2);
    kern_return_t wu2 = IOSurfaceUnlock(s, 0, &w3);
    emit("F79 k k0 extra lock=%x seed=%u unlock=%x,%x seed=%u,%u\n", wl, w1, wu, wu2, w2, w3);

    /* read-only + avoid-sync combined */
    uint32_t cs = 0, cu = 0;
    kern_return_t cl = IOSurfaceLock(s, kIOSurfaceLockReadOnly | kIOSurfaceLockAvoidSync, &cs);
    kern_return_t cr = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly | kIOSurfaceLockAvoidSync, &cu);
    emit("F79 k k0 combo lock=%x seed=%u unlock=%x useed=%u\n", cl, cs, cr, cu);

    /* lock after purgeable transitions */
    uint32_t ps = 0, pu = 0, es = 0, eu = 0;
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, NULL);
    kern_return_t pl = IOSurfaceLock(s, 0, &ps);
    kern_return_t pu2 = IOSurfaceUnlock(s, 0, &pu);
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, NULL);
    kern_return_t el = IOSurfaceLock(s, 0, &es);
    kern_return_t eu2 = IOSurfaceUnlock(s, 0, &eu);
    emit("F79 k k0 purge lock=%x seed=%u unlock=%x useed=%u then=%x,%x seed=%u,%u\n",
         pl, ps, pu2, pu, el, eu2, es, eu);

    /* lock after a purgeable Empty while a read lock is held */
    uint32_t h1 = 0, h2 = 0;
    IOSurfaceLock(s, kIOSurfaceLockReadOnly, &h1);
    uint32_t old = 99;
    kern_return_t hk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    kern_return_t hu = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &h2);
    emit("F79 k k0 rlocked-empty purge=%x old=%u unlock=%x seed=%u\n", hk, old, hu, h2);

    /* seed stability: a read lock does not move it, a write lock does */
    uint32_t seedA = IOSurfaceGetSeed(s);
    IOSurfaceLock(s, kIOSurfaceLockReadOnly, NULL);
    IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, NULL);
    uint32_t seedB = IOSurfaceGetSeed(s);
    IOSurfaceLock(s, 0, NULL);
    uint32_t seedC = IOSurfaceGetSeed(s);
    IOSurfaceUnlock(s, 0, NULL);
    emit("F79 k k0 seeds a=%u b=%u c=%u rd-same=%d wr+1=%d\n", seedA, seedB, seedC,
         seedA == seedB, seedC == seedB + 1);
    CFRelease(s);
}

/* ---- group p: lookup paths ---- */
static void group_lookup(void) {
    IOSurfaceRef s = mk_surface(24, 8, 'BGRA', 4, 0, 0, "F79P");
    emit("F79 p p0 created=%d\n", s != NULL);
    if (!s) return;
    IOSurfaceID id = IOSurfaceGetID(s);
    IOSurfaceRef w = IOSurfaceLookup(id);
    emit("F79 p p0 existing ok=%d same-id=%d distinct=%d\n", w != NULL,
         w && IOSurfaceGetID(w) == id, w && w != s);
    IOSurfaceSetValue(s, CFSTR("lk"), CFSTR("lv"));
    CFTypeRef lv = w ? IOSurfaceCopyValue(w, CFSTR("lk")) : NULL;
    emit("F79 p p0 val-shared=%d\n", lv && CFEqual(lv, CFSTR("lv")));
    if (lv) CFRelease(lv);
    emit("F79 p p0 zero=%d bogus=%d\n", IOSurfaceLookup(0) != NULL,
         IOSurfaceLookup(0x7fffffffu) != NULL);
    if (w) CFRelease(w);
    IOSurfaceRef w2 = IOSurfaceLookup(id);
    emit("F79 p p0 after-orig ok=%d\n", w2 != NULL);
    if (w2) CFRelease(w2);
    CFRelease(s);
    IOSurfaceRef w3 = IOSurfaceLookup(id);
    emit("F79 p p0 released ok=%d\n", w3 != NULL);
    if (w3) CFRelease(w3);

    /* global surface: lookup by ID while alive */
    IOSurfaceRef g = mk_surface(8, 8, 'BGRA', 4, 0, 1, "F79G");
    emit("F79 p p0 global created=%d\n", g != NULL);
    if (g) {
        IOSurfaceID gid = IOSurfaceGetID(g);
        IOSurfaceRef gw = IOSurfaceLookup(gid);
        emit("F79 p p0 global lookup=%d same-id=%d\n", gw != NULL,
             gw && IOSurfaceGetID(gw) == gid);
        if (gw) CFRelease(gw);
        CFRelease(g);
        IOSurfaceRef g2 = IOSurfaceLookup(gid);
        emit("F79 p p0 global released ok=%d\n", g2 != NULL);
        if (g2) CFRelease(g2);
    }

    /* mach port keeps the surface lookupable after the ref is gone */
    IOSurfaceRef s2 = mk_surface(8, 4, 'BGRA', 4, 0, 0, "F79M");
    if (s2) {
        IOSurfaceID id2 = IOSurfaceGetID(s2);
        mach_port_t port = IOSurfaceCreateMachPort(s2);
        CFRelease(s2);
        IOSurfaceRef pl = port != MACH_PORT_NULL ? IOSurfaceLookupFromMachPort(port) : NULL;
        emit("F79 p p0 port ok=%d same-id=%d\n", pl != NULL,
             pl && IOSurfaceGetID(pl) == id2);
        if (pl) CFRelease(pl);
        if (port != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), port);
    }
}

/* ---- group u: purgeable old-state matrix and cross-ref contents ---- */
static void group_purge(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F79U");
    emit("F79 u u0 created=%d\n", s != NULL);
    if (!s) return;
    unsigned char *b = IOSurfaceGetBaseAddress(s);
    size_t n = IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s);
    uint32_t old = 0, now = 0;
    kern_return_t kr = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
    emit("F79 u u0 init=%x old=%u now=%u\n", kr, old, IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &now));
    memset(b, 0x5A, n);
    static const uint32_t seq[] = { kIOSurfacePurgeableVolatile, kIOSurfacePurgeableEmpty,
        kIOSurfacePurgeableKeepCurrent, kIOSurfacePurgeableNonVolatile, kIOSurfacePurgeableEmpty,
        kIOSurfacePurgeableVolatile, kIOSurfacePurgeableKeepCurrent };
    for (size_t i = 0; i < sizeof seq / sizeof seq[0]; i++) {
        old = 99; now = 99;
        kr = IOSurfaceSetPurgeable(s, seq[i], &old);
        IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &now);
        emit("F79 u u0 t%zu to=%u kr=%x old=%u now=%u first=%02x\n", i, seq[i], kr, old, now, b[0]);
    }

    /* Empty discards contents, and a second ref sees the same zeroed bytes */
    memset(b, 0x33, n);
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, NULL);
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    unsigned char *wb = w ? IOSurfaceGetBaseAddress(w) : NULL;
    size_t wn = w ? IOSurfaceGetBytesPerRow(w) * IOSurfaceGetHeight(w) : 0;
    unsigned long long h0 = fnv(b, n), h1 = wb ? fnv(wb, wn) : 0;
    emit("F79 u u0 empty-share wrap=%d eq=%d zero=%d\n", w != NULL,
         wb != NULL && wn == n && h0 == h1, h0 == fnv((const unsigned char *)"\0\0", 0) || b[0] == 0);
    if (w) CFRelease(w);

    /* seed does not move across purgeable transitions */
    uint32_t s0 = IOSurfaceGetSeed(s);
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, NULL);
    IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, NULL);
    emit("F79 u u0 seed stable=%d\n", s0 == IOSurfaceGetSeed(s));

    /* invalid state reports oldState 0; NULL oldState is accepted */
    old = 77;
    kr = IOSurfaceSetPurgeable(s, 4, &old);
    kern_return_t nk = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, NULL);
    emit("F79 u u0 bad kr=%x old=%u null=%x\n", kr, old, nk);
    CFRelease(s);
}

/* ---- group x: GetPropertyMaximum / Alignment for the key set ---- */
struct PKey { const char *name; CFStringRef key; };
static void group_props(void) {
    static const struct PKey keys[] = {
        { "AllocSize", CFSTR("IOSurfaceAllocSize") },
        { "Width", CFSTR("IOSurfaceWidth") },
        { "Height", CFSTR("IOSurfaceHeight") },
        { "BytesPerRow", CFSTR("IOSurfaceBytesPerRow") },
        { "BytesPerElement", CFSTR("IOSurfaceBytesPerElement") },
        { "ElementWidth", CFSTR("IOSurfaceElementWidth") },
        { "ElementHeight", CFSTR("IOSurfaceElementHeight") },
        { "Offset", CFSTR("IOSurfaceOffset") },
        { "PlaneInfo", CFSTR("IOSurfacePlaneInfo") },
        { "PlaneWidth", CFSTR("IOSurfacePlaneWidth") },
        { "PlaneHeight", CFSTR("IOSurfacePlaneHeight") },
        { "PlaneBytesPerRow", CFSTR("IOSurfacePlaneBytesPerRow") },
        { "PlaneOffset", CFSTR("IOSurfacePlaneOffset") },
        { "PlaneSize", CFSTR("IOSurfacePlaneSize") },
        { "PlaneBase", CFSTR("IOSurfacePlaneBase") },
        { "PlaneBitsPerElement", CFSTR("IOSurfacePlaneBitsPerElement") },
        { "PlaneBytesPerElement", CFSTR("IOSurfacePlaneBytesPerElement") },
        { "PlaneElementWidth", CFSTR("IOSurfacePlaneElementWidth") },
        { "PlaneElementHeight", CFSTR("IOSurfacePlaneElementHeight") },
        { "PixelFormat", CFSTR("IOSurfacePixelFormat") },
        { "CacheMode", CFSTR("IOSurfaceCacheMode") },
        { "IsGlobal", CFSTR("IOSurfaceIsGlobal") },
        { "Name", CFSTR("IOSurfaceName") },
        { "PixelSizeCastingAllowed", CFSTR("IOSurfacePixelSizeCastingAllowed") },
        { "Subsampling", CFSTR("IOSurfaceSubsampling") },
        { "ColorSpace", CFSTR("IOSurfaceColorSpace") },
        { "ICCProfile", CFSTR("IOSurfaceICCProfile") },
        { "AddressFormat", CFSTR("IOSurfaceAddressFormat") },
        { "AllocateFromSuperbuffer", CFSTR("IOSurfaceAllocateFromSuperbuffer") },
        { "ContentHeadroom", CFSTR("IOSurfaceContentHeadroom") },
        { "PlaneCompressionType", CFSTR("IOSurfacePlaneCompressionType") },
        { "PlaneCompressedTileWidth", CFSTR("IOSurfacePlaneCompressedTileWidth") },
        { "PlaneCompressedTileHeight", CFSTR("IOSurfacePlaneCompressedTileHeight") },
        { "PlaneCompressionFootprint", CFSTR("IOSurfacePlaneCompressionFootprint") },
        { "PlaneBytesPerCompressedTileHeader", CFSTR("IOSurfacePlaneBytesPerCompressedTileHeader") },
        { "PlaneBytesPerRowOfTileData", CFSTR("IOSurfacePlaneBytesPerRowOfTileData") },
        { "PlaneBytesPerTileData", CFSTR("IOSurfacePlaneBytesPerTileData") },
        { "PlaneDataRegionBytesPerSlice", CFSTR("IOSurfacePlaneDataRegionBytesPerSlice") },
        { "PlaneHeaderRegionBytesPerSlice", CFSTR("IOSurfacePlaneHeaderRegionBytesPerSlice") },
        { "SliceCount", CFSTR("IOSurfaceSliceCount") },
        { "MemoryPoolSize", CFSTR("IOSurfaceMemoryPoolSize") },
        { "PurgeWhenNotInUse", CFSTR("IOSurfacePurgeWhenNotInUse") },
        { "NonPurgeable", CFSTR("IOSurfaceNonPurgeable") },
        { "ProtectionOptions", CFSTR("IOSurfaceProtectionOptions") },
        { "SysMemOnly", CFSTR("IOSurfaceSysMemOnly") },
        { "IsDisplayable", CFSTR("IsDisplayable") },
        { "NoSuchProperty", CFSTR("NoSuchProperty") },
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        CFStringRef k = keys[i].key;
        emit("F79 x %s max=%zu align=%zu a1=%zu a100=%zu a32k=%zu\n", keys[i].name,
             IOSurfaceGetPropertyMaximum(k), IOSurfaceGetPropertyAlignment(k),
             IOSurfaceAlignProperty(k, 1), IOSurfaceAlignProperty(k, 100),
             IOSurfaceAlignProperty(k, 32768));
    }
    /* NULL property: the host dereferences it (crash), so it is not probed. */
}

/* ---- group z: compressed/tiled plane properties ---- */
static void group_compress(void) {
    static const struct { const char *tag; long long type, tw, th, fp; } cases[] = {
        { "plain", 0, 0, 0, 0 },
        { "t8", 1, 8, 8, 0 },
        { "t16", 2, 16, 16, 1 },
        { "t0", -1, 0, 0, 0 },
        { "tw8", 0, 8, 0, 0 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 64);
        dict_int(d, kIOSurfaceHeight, 32);
        dict_int(d, kIOSurfaceBytesPerElement, 1);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = plane_dict(64, 32, 1);
        if (cases[i].type > 0) dict_int(p, CFSTR("IOSurfacePlaneCompressionType"), cases[i].type);
        if (cases[i].type < 0) dict_int(p, CFSTR("IOSurfacePlaneCompressionType"), 0);
        if (cases[i].tw) dict_int(p, CFSTR("IOSurfacePlaneCompressedTileWidth"), cases[i].tw);
        if (cases[i].th) dict_int(p, CFSTR("IOSurfacePlaneCompressedTileHeight"), cases[i].th);
        if (cases[i].fp) dict_int(p, CFSTR("IOSurfacePlaneCompressionFootprint"), cases[i].fp);
        CFArrayAppendValue(a, p);
        CFRelease(p);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        CFRelease(a);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F79 z %s created=%d\n", cases[i].tag, s != NULL);
        if (!s) continue;
        emit("F79 z %s planes=%zu bpr0=%zu sz0=%zu off0=%zu\n", cases[i].tag,
             IOSurfaceGetPlaneCount(s), IOSurfaceGetBytesPerRowOfPlane(s, 0),
             IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetOffsetOfPlane(s, 0));
        CFRelease(s);
    }

    /* bits-per-element and slice count properties */
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, 32);
    dict_int(d, kIOSurfaceHeight, 8);
    dict_int(d, kIOSurfaceBytesPerElement, 2);
    dict_int(d, CFSTR("IOSurfaceSliceCount"), 2);
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef p = plane_dict(32, 8, 2);
    dict_int(p, CFSTR("IOSurfacePlaneBitsPerElement"), 10);
    CFArrayAppendValue(a, p);
    CFRelease(p);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
    CFRelease(a);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    emit("F79 z bits created=%d\n", s != NULL);
    if (s) {
        CFTypeRef v = IOSurfaceCopyValue(s, CFSTR("IOSurfaceSliceCount"));
        emit("F79 z bits planes=%zu bpr=%zu slice-prop=%d\n", IOSurfaceGetPlaneCount(s),
             IOSurfaceGetBytesPerRowOfPlane(s, 0), v != NULL);
        if (v) CFRelease(v);
        CFRelease(s);
    }
}

/* ---- group g: port-backed use count, kept as a diagnostic ---- */
static void group_port(void) {
    IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0, "F79G");
    emit("F79 g g0 created=%d\n", s != NULL);
    if (!s) return;
    mach_port_t port = IOSurfaceCreateMachPort(s);
    emit("F79 g g0 port=%d use=%d inuse=%d\n", port != MACH_PORT_NULL,
         IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
    if (port) mach_port_deallocate(mach_task_self(), port);
    emit("F79X g portgone inuse=%d\n", (int)IOSurfaceIsInUse(s));
    CFRelease(s);
}

int main(int argc, char **argv) {
    group_create();
    group_lock();
    group_lookup();
    group_purge();
    group_props();
    group_compress();
    group_port();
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
                if (len >= 3 && !strncmp(p, "F79 ", 4)) {
                    int ok = gi < gn && strlen(gold[gi]) == len && !strncmp(gold[gi], p, len);
                    if (ok) matched++; else { bad++; fprintf(stderr, "DIFF line %d: [%.*s]\n", gi + 1, (int)len, p); }
                    gi++;
                }
                p += len + (nl ? 1 : 0);
            }
            fprintf(stderr, "F79-REPORT golden=%d matched=%d bad=%d\n", gn, matched, bad);
        }
    }
    return 0;
}
