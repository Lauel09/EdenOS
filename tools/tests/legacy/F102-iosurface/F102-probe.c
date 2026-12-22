/* SPDX-License-Identifier: MPL-2.0 */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>

extern IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef, CFDictionaryRef);
extern IOSurfaceID IOSurfaceGetParentID(IOSurfaceRef);
extern uint32_t IOSurfaceGetWiringAssertionCount(IOSurfaceRef);

static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); fflush(stdout); }
static const char *exname(id e) {
    id n = ((id (*)(id, SEL))objc_msgSend)(e, sel_registerName("name"));
    id d = ((id (*)(id, SEL))objc_msgSend)(n, sel_registerName("description"));
    return d ? (const char *)((const char *(*)(id, SEL))objc_msgSend)(d, sel_registerName("UTF8String")) : "?";
}
static id msg0(id o, const char *s) { return ((id (*)(id, SEL))objc_msgSend)(o, sel_registerName(s)); }
static long msgL(id o, const char *s) { return ((long (*)(id, SEL))objc_msgSend)(o, sel_registerName(s)); }
static unsigned msgU(id o, const char *s) { return ((unsigned (*)(id, SEL))objc_msgSend)(o, sel_registerName(s)); }
static int msgB(id o, const char *s) { return ((BOOL (*)(id, SEL))objc_msgSend)(o, sel_registerName(s)); }
static long msgLI(id o, const char *s, long a) { return ((long (*)(id, SEL, long))objc_msgSend)(o, sel_registerName(s), a); }
static int msgUB(id o, const char *s, unsigned a) { return ((BOOL (*)(id, SEL, unsigned))objc_msgSend)(o, sel_registerName(s), a); }
static id msgA(id o, const char *s, id a) { return ((id (*)(id, SEL, id))objc_msgSend)(o, sel_registerName(s), a); }
static CFMutableDictionaryRef nd(void) { return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
static void di(CFMutableDictionaryRef d, CFStringRef k, long long v) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v); if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); } }

/* Normalize a description: addresses and ids become tokens so the golden
   pins structure only (never an address or a per-process id). */
static void normdesc(CFStringRef desc, char *out, size_t cap) {
    char buf[1024] = "";
    if (desc) CFStringGetCString(desc, buf, sizeof(buf), kCFStringEncodingUTF8);
    size_t j = 0;
    for (size_t i = 0; buf[i] && j + 10 < cap;) {
        if (buf[i] == '0' && buf[i + 1] == 'x') {
            out[j++] = '0'; out[j++] = 'x'; out[j++] = 'A';
            i += 2;
            while (buf[i] && strchr("0123456789abcdefABCDEF", buf[i])) i++;
        } else if (!strncmp(buf + i, "name = ", 7)) {
            i += 7;
            while (buf[i] && buf[i] != '\n') i++;
            memcpy(out + j, "NAME", 4); j += 4;
        } else if (!strncmp(buf + i, "name = ", 7)) {
            i += 7;
            while (buf[i] && buf[i] != '\n') i++;
            memcpy(out + j, "NAME", 4); j += 4;
        } else if (buf[i] == '\n') { out[j++] = '|'; i++; }
        else out[j++] = buf[i++];
    }
    out[j] = 0;
}

static Class surfCls;

static id surfNew(CFMutableDictionaryRef props) {
    id o = msgA((id)surfCls, "alloc", nil);
    return msgA(o, "initWithProperties:", (id)props);
}
static CFMutableDictionaryRef props16(void) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    di(d, kIOSurfacePixelFormat, 'BGRA');
    return d;
}
static id surf16(void) { CFMutableDictionaryRef d = props16(); id o = surfNew(d); CFRelease(d); return o; }

static void groupA(void) {
    id o = surf16();
    emit("F102 A obj=%d kind=%d\n", o != nil, o ? (int)[o isKindOfClass:surfCls] : 0);
    if (!o) return;
    emit("F102 A props alloc=%ld w=%ld h=%ld pf=BGRA bpr=%ld bpe=%ld ew=%ld eh=%ld seed=%u planes=%lu base=%d cast=%d\n",
         msgL(o, "allocationSize"), msgL(o, "width"), msgL(o, "height"),
         msgL(o, "bytesPerRow"), msgL(o, "bytesPerElement"), msgL(o, "elementWidth"), msgL(o, "elementHeight"),
         msgU(o, "seed"), (unsigned long)msgL(o, "planeCount"), msg0(o, "baseAddress") != NULL, msgB(o, "allowsPixelSizeCasting"));
    emit("F102 A idnz=%d pfnz=%d\n", msgU(o, "surfaceID") != 0, msgU(o, "pixelFormat") != 0);
    id w = msgA((id)surfCls, "alloc", nil);
    w = ((id (*)(id, SEL, unsigned))objc_msgSend)(w, sel_registerName("initWithSurfaceID:"), msgU(o, "surfaceID"));
    emit("F102 A wrap ok=%d sameid=%d eq=%d\n", w != nil, w ? (int)(msgU(w, "surfaceID") == msgU(o, "surfaceID")) : 0, w ? (int)[w isEqual:o] : 0);
    if (w) [w release];
    id z = msgA((id)surfCls, "alloc", nil);
    z = ((id (*)(id, SEL, unsigned))objc_msgSend)(z, sel_registerName("initWithSurfaceID:"), 0u);
    emit("F102 A byid0=%d\n", z != nil);
    if (z) [z release];
    z = msgA((id)surfCls, "alloc", nil);
    z = ((id (*)(id, SEL, unsigned))objc_msgSend)(z, sel_registerName("initWithSurfaceID:"), 0x7FFFFFFFu);
    emit("F102 A byidbogus=%d\n", z != nil);
    if (z) [z release];
    mach_port_t p = IOSurfaceCreateMachPort((IOSurfaceRef)o);
    id bp = msgA((id)surfCls, "alloc", nil);
    bp = ((id (*)(id, SEL, unsigned))objc_msgSend)(bp, sel_registerName("initWithMachPort:"), p);
    emit("F102 A byport ok=%d sameid=%d\n", bp != nil, bp ? (int)(msgU(bp, "surfaceID") == msgU(o, "surfaceID")) : 0);
    if (bp) [bp release];
    if (p) mach_port_deallocate(mach_task_self(), p);
    id bn = msgA((id)surfCls, "alloc", nil);
    bn = ((id (*)(id, SEL, unsigned))objc_msgSend)(bn, sel_registerName("initWithMachPort:"), MACH_PORT_NULL);
    emit("F102 A byportnull=%d\n", bn != nil);
    if (bn) [bn release];
    id c = msgA(o, "newChildSurfaceWithProperties:", nil);
    emit("F102 A child ok=%d diffid=%d hasparent=%d\n", c != nil, c ? (int)(msgU(c, "surfaceID") != msgU(o, "surfaceID")) : 0,
         c ? (int)(IOSurfaceGetParentID((IOSurfaceRef)c) == IOSurfaceGetID((IOSurfaceRef)o)) : 0);
    if (c) [c release];
    emit("F102 A wire count0=%u\n", IOSurfaceGetWiringAssertionCount((IOSurfaceRef)o));
    id wa = msg0(o, "newWiringAssertion");
    emit("F102 A wire obj=%d count1=%u\n", wa != nil, IOSurfaceGetWiringAssertionCount((IOSurfaceRef)o));
    [wa release];
    emit("F102 A wire after=%u\n", IOSurfaceGetWiringAssertionCount((IOSurfaceRef)o));
    [o release];
}

static void groupB(void) {
    CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 64); di(d, kIOSurfaceHeight, 32); di(d, kIOSurfaceBytesPerElement, 1);
    CFMutableArrayRef pa = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef p0 = nd(); di(p0, kIOSurfacePlaneWidth, 64); di(p0, kIOSurfacePlaneHeight, 32); di(p0, kIOSurfacePlaneBytesPerElement, 1); CFArrayAppendValue(pa, p0); CFRelease(p0);
    CFMutableDictionaryRef p1 = nd(); di(p1, kIOSurfacePlaneWidth, 32); di(p1, kIOSurfacePlaneHeight, 16); di(p1, kIOSurfacePlaneBytesPerElement, 2); CFArrayAppendValue(pa, p1); CFRelease(p1);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, pa); CFRelease(pa);
    id o = surfNew(d); CFRelease(d);
    emit("F102 B planar obj=%d planes=%lu\n", o != nil, o ? (unsigned long)msgL(o, "planeCount") : 0);
    if (o) {
        emit("F102 B p0 w=%ld h=%ld bpe=%ld base=%d\n", msgLI(o, "widthOfPlaneAtIndex:", 0), msgLI(o, "heightOfPlaneAtIndex:", 0),
             msgLI(o, "bytesPerElementOfPlaneAtIndex:", 0), msgLI(o, "baseAddressOfPlaneAtIndex:", 0) != 0);
        emit("F102 B p1 w=%ld h=%ld bpe=%ld base=%d\n", msgLI(o, "widthOfPlaneAtIndex:", 1), msgLI(o, "heightOfPlaneAtIndex:", 1),
             msgLI(o, "bytesPerElementOfPlaneAtIndex:", 1), msgLI(o, "baseAddressOfPlaneAtIndex:", 1) != 0);
        @try { (void)msgLI(o, "widthOfPlaneAtIndex:", 2); emit("F102 B p2 ok\n"); }
        @catch (id e) { emit("F102 B p2 exc=%s\n", exname(e)); }
        [o release];
    }
    CFMutableDictionaryRef d2 = nd(); di(d2, kIOSurfaceAllocSize, 4096);
    id dim = surfNew(d2); CFRelease(d2);
    emit("F102 B dim obj=%d alloc=%ld w=%ld h=%ld bpe=%ld planes=%lu base=%d\n", dim != nil,
         dim ? msgL(dim, "allocationSize") : -1, dim ? msgL(dim, "width") : -1, dim ? msgL(dim, "height") : -1,
         dim ? msgL(dim, "bytesPerElement") : -1, dim ? (unsigned long)msgL(dim, "planeCount") : 0, dim ? msg0(dim, "baseAddress") != NULL : 0);
    if (dim) [dim release];
}

static void groupC(void) {
    id o = surf16();
    if (!o) return;
    emit("F102 C use init=%d,%d\n", msgB(o, "isInUse"), (int)msgL(o, "localUseCount"));
    ((void (*)(id, SEL))objc_msgSend)(o, sel_registerName("incrementUseCount"));
    emit("F102 C use inc=%d,%d\n", msgB(o, "isInUse"), (int)msgL(o, "localUseCount"));
    ((void (*)(id, SEL))objc_msgSend)(o, sel_registerName("decrementUseCount"));
    emit("F102 C use dec=%d,%d\n", msgB(o, "isInUse"), (int)msgL(o, "localUseCount"));
    ((void (*)(id, SEL, unsigned))objc_msgSend)(o, sel_registerName("incrementUseCountForCategory:"), 0u);
    emit("F102 C cat0 n=%d c0=%d c1=%d a0=%d a1=%d\n", (int)msgL(o, "localUseCount"),
         msgUB(o, "isInUseForCategory:", 0), msgUB(o, "isInUseForCategory:", 1),
         msgUB(o, "isInUseForAnyOtherCategory:", 0), msgUB(o, "isInUseForAnyOtherCategory:", 1));
    ((void (*)(id, SEL, unsigned))objc_msgSend)(o, sel_registerName("decrementUseCountForCategory:"), 0u);
    @try { ((void (*)(id, SEL, unsigned))objc_msgSend)(o, sel_registerName("incrementUseCountForCategory:"), 2u); emit("F102 C cat2 ok\n"); }
    @catch (id e) { emit("F102 C cat2 exc=%s\n", exname(e)); }
    [o release];
}

static void groupD(void) {
    id o = surf16();
    if (!o) return;
    unsigned old = 99;
    unsigned kr = ((unsigned (*)(id, SEL, unsigned, unsigned *))objc_msgSend)(o, sel_registerName("setPurgeable:oldState:"), kIOSurfacePurgeableVolatile, &old);
    emit("F102 D purge vol kr=%x old=%u\n", kr, old);
    old = 99;
    kr = ((unsigned (*)(id, SEL, unsigned, unsigned *))objc_msgSend)(o, sel_registerName("setPurgeable:oldState:"), kIOSurfacePurgeableKeepCurrent, &old);
    emit("F102 D purge keep kr=%x old=%u\n", kr, old);
    old = 99;
    kr = ((unsigned (*)(id, SEL, unsigned, unsigned *))objc_msgSend)(o, sel_registerName("setPurgeable:oldState:"), kIOSurfacePurgeableNonVolatile, &old);
    emit("F102 D purge nonvol kr=%x old=%u\n", kr, old);
    old = 99;
    kr = ((unsigned (*)(id, SEL, unsigned, unsigned *))objc_msgSend)(o, sel_registerName("setPurgeable:oldState:"), kIOSurfacePurgeableEmpty, &old);
    emit("F102 D purge empty kr=%x old=%u\n", kr, old);
    [o release];
}

static void groupE(void) {
    id o = surf16();
    if (!o) return;
    uint32_t seed = 0;
    unsigned lk = ((unsigned (*)(id, SEL, unsigned, uint32_t *))objc_msgSend)(o, sel_registerName("lockWithOptions:seed:"), 0u, &seed);
    emit("F102 E lock kr=%x seed=%u prop=%u\n", lk, seed, msgU(o, "seed"));
    seed = 0;
    unsigned uk = ((unsigned (*)(id, SEL, unsigned, uint32_t *))objc_msgSend)(o, sel_registerName("unlockWithOptions:seed:"), 0u, &seed);
    emit("F102 E unlock kr=%x seed=%u\n", uk, seed);
    seed = 0;
    uk = ((unsigned (*)(id, SEL, unsigned, uint32_t *))objc_msgSend)(o, sel_registerName("unlockWithOptions:seed:"), 0u, &seed);
    emit("F102 E mismatch kr=%x\n", uk);
    [o release];
}

static void groupF(void) {
    id o = surf16();
    if (!o) return;
    ((void (*)(id, SEL, unsigned long long, unsigned long long))objc_msgSend)(o, sel_registerName("setTimestamp:atIndex:"), 777ULL, 0ULL);
    emit("F102 F ts t0=%llu t4=%llu\n", (unsigned long long)msgLI(o, "timestampAtIndex:", 0), (unsigned long long)msgLI(o, "timestampAtIndex:", 4));
    emit("F102 F cats=%u\n", (unsigned)((unsigned (*)(id, SEL))objc_msgSend)(surfCls, sel_registerName("numberOfUseCountCategories")));
    emit("F102 F spi reg=%llu tracen z=%d prot=%llu sup0=%d disp=%d sysmem=%d\n",
         (unsigned long long)msgL(o, "registryID"), msgL(o, "traceID") != 0, (unsigned long long)msgL(o, "protectionOptions"),
         (int)((BOOL (*)(id, SEL, unsigned long long))objc_msgSend)(o, sel_registerName("supportsProtectionOptions:"), 0ULL),
         msgB(o, "isDisplayable"), msgB(o, "isSysMemOnly"));
    [o release];
}

static void groupG(void) {
    id o = surf16();
    if (!o) return;
    char cf[1024], ob[1024];
    CFStringRef cd = CFCopyDescription((CFTypeRef)o);
    normdesc(cd, cf, sizeof(cf));
    if (cd) CFRelease(cd);
    id od = msg0(o, "description");
    normdesc((CFStringRef)od, ob, sizeof(ob));
    emit("F102 G cfdesc=%s\n", cf);
    emit("F102 G objdesc=%s\n", ob);
    emit("F102 G same=%d\n", strcmp(cf, ob) == 0);
    id fd = ((id (*)(id, SEL, unsigned long long))objc_msgSend)(o, sel_registerName("formattedDescription:"), 0ULL);
    char fb[1024];
    normdesc((CFStringRef)fd, fb, sizeof(fb));
    emit("F102 G fmtsame=%d\n", strcmp(fb, ob) == 0);
    emit("F102 G cftype-diff=%d eqself=%d eqstr=%d hashself=%d\n",
         CFGetTypeID((CFTypeRef)o) != CFStringGetTypeID(), CFEqual((CFTypeRef)o, (CFTypeRef)o),
         CFEqual((CFTypeRef)o, CFSTR("x")), CFHash((CFTypeRef)o) == CFHash((CFTypeRef)o));
    [o release];
}


static void groupH(void) {
    CFMutableDictionaryRef d = props16();
    IOSurfaceRef s = IOSurfaceCreate(d); CFRelease(d);
    if (!s) { emit("F102 H create=0\n"); return; }
    char nb[1024];
    CFStringRef cd = CFCopyDescription(s);
    normdesc(cd, nb, sizeof(nb));
    emit("F102 H cfdesc [%s]\n", nb);
    if (cd) CFRelease(cd);
    CFRelease(s);
}

int main(void) {
    @autoreleasepool {
        surfCls = objc_getClass("IOSurface");
        emit("F102 CLS found=%d\n", surfCls != NULL);
        if (!surfCls) return 1;
        groupA();
        groupB();
        groupC();
        groupD();
        groupE();
        groupF();
        groupG();
        groupH();
    }
    return 0;
}
