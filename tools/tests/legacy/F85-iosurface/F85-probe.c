/* SPDX-License-Identifier: MPL-2.0 */
/* F85 IOSurface breadth 8 (CANON Phase 3/4B). After F83 (41 checks):
   indexed timestamps and the YCbCr matrix across refs, subsampling
   creation validation and truncation, boolean creation key types
   (numbers/strings ignored) plus MetalSharedTexture / BufferTileFormat /
   plane AddressFormat echo, base-key protections in the value APIs,
   component-array length validation and count source, plane
   BitsPerElement deriving bytes-per-element, child surfaces (shared
   allocation and purge state, independent seed/locks/attachments,
   parent allocation size, grandchild failure, asymmetric zero-dim
   rule), IOSurfaceSetOwnershipIdentity tag/option/token validation,
   use-count category >= 2 raising NSInvalidArgumentException, XPC
   mach-send objects (type, in-use while alive, distinct lookup),
   NULL-surface getter values including the graphics comm page, and
   wrong-type creation values.  Host crashes (NULL property to
   GetPropertyMaximum, NULL out-pointer to GetYCbCrMatrix) are not
   pinned.  F85X lines are diagnostics excluded from the golden:
   token-valid ownership cases (guest has no task_create_identity_token;
   libsystem_kernel stub, kernel lane) and the post-release in-use
   check (stale-kext global use, F83X port-gone carried). */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <xpc/xpc.h>
extern kern_return_t IOSurfaceSetIndexedTimestamp(IOSurfaceRef, uint64_t, uint64_t);
extern uint64_t IOSurfaceGetIndexedTimestamp(IOSurfaceRef, uint64_t);
extern kern_return_t IOSurfaceGetYCbCrMatrix(IOSurfaceRef, uint64_t *);
extern kern_return_t IOSurfaceSetYCbCrMatrix(IOSurfaceRef, uint64_t);
extern IOSurfaceSubsampling IOSurfaceGetSubsampling(IOSurfaceRef);
extern IOSurfaceID IOSurfaceGetParentID(IOSurfaceRef);
extern IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef, CFDictionaryRef);
extern Boolean IOSurfaceIsMetalSharedTexture(IOSurfaceRef);
extern Boolean IOSurfaceIsSysMemOnly(IOSurfaceRef);
extern Boolean IOSurfaceIsDisplayable(IOSurfaceRef);
extern Boolean IOSurfaceIsTiled(IOSurfaceRef);
extern uint32_t IOSurfaceGetTileFormat(IOSurfaceRef);
extern uint32_t IOSurfaceGetProhibitUseCount(IOSurfaceRef);
extern uint32_t IOSurfaceGetWiringAssertionCount(IOSurfaceRef);
extern uint32_t IOSurfaceGetAddressFormatOfPlane(IOSurfaceRef, size_t);
extern uintptr_t IOSurfaceGetGraphicsCommPageAddress(IOSurfaceRef);
extern CFTypeRef IOSurfaceCopyGPUPolicies(IOSurfaceRef);
extern size_t IOSurfaceGetSliceCount(IOSurfaceRef);
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetNumberOfComponentsOfPlane(IOSurfaceRef, size_t);
extern kern_return_t IOSurfaceSetOwnershipIdentity(IOSurfaceRef, task_id_token_t, int, uint32_t);
extern kern_return_t task_create_identity_token(task_t, task_id_token_t *);
extern xpc_object_t IOSurfaceCreateXPCObject(IOSurfaceRef);
extern IOSurfaceRef IOSurfaceLookupFromXPCObject(xpc_object_t);
extern void IOSurfaceIncrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern void IOSurfaceDecrementUseCountForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForCategory(IOSurfaceRef, uint32_t);
extern Boolean IOSurfaceIsInUseForAnyOtherCategory(IOSurfaceRef, uint32_t);
extern size_t IOSurfaceGetNumberOfUseCountCategories(void);
extern uint64_t IOSurfaceGetRegistryID(IOSurfaceRef);
extern uint64_t IOSurfaceGetTraceID(IOSurfaceRef);
extern Boolean IOSurfaceSupportsProtectionOptions(IOSurfaceRef, uint64_t);
extern const CFStringRef kIOSurfaceSysMemOnly;
extern const CFStringRef kIOSurfaceIsDisplayable;
extern const CFStringRef kIOSurfaceMetalSharedTexture;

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
static void ds(CFMutableDictionaryRef d, CFStringRef k, const char *v) {
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
    if (s) { CFDictionarySetValue(d, k, s); CFRelease(s); }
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
static IOSurfaceRef baseA(long long alloc) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    if (alloc) di(d, kIOSurfaceAllocSize, alloc);
    return mk(d);
}

/* ---- group t: indexed timestamps ---- */
static void group_timestamps(void) {
    IOSurfaceRef s = base16();
    IOSurfaceRef w = s ? IOSurfaceLookup(IOSurfaceGetID(s)) : NULL;
    emit("F85 t t0 created=%d init0=%llu init4=%llu\n", s != NULL,
         (unsigned long long)IOSurfaceGetIndexedTimestamp(s, 0),
         (unsigned long long)IOSurfaceGetIndexedTimestamp(s, 4));
    kern_return_t k0 = IOSurfaceSetIndexedTimestamp(s, 0, 111);
    kern_return_t k4 = IOSurfaceSetIndexedTimestamp(s, 4, 444);
    emit("F85 t t0 set kr=%x,%x get0=%llu get4=%llu get5=%llu gethuge=%llu wrap0=%llu\n",
         k0, k4,
         (unsigned long long)IOSurfaceGetIndexedTimestamp(s, 0),
         (unsigned long long)IOSurfaceGetIndexedTimestamp(s, 4),
         (unsigned long long)IOSurfaceGetIndexedTimestamp(s, 5),
         (unsigned long long)IOSurfaceGetIndexedTimestamp(s, 999999),
         (unsigned long long)IOSurfaceGetIndexedTimestamp(w, 0));
    kern_return_t kw = IOSurfaceSetIndexedTimestamp(w, 0, 222);
    emit("F85 t t0 setwrap kr=%x wrapget0=%llu sget0=%llu\n", kw,
         (unsigned long long)IOSurfaceGetIndexedTimestamp(w, 0),
         (unsigned long long)IOSurfaceGetIndexedTimestamp(s, 0));
    emit("F85 t t0 null get=%llu setkr=%x\n",
         (unsigned long long)IOSurfaceGetIndexedTimestamp(NULL, 0),
         (unsigned)IOSurfaceSetIndexedTimestamp(NULL, 0, 1));
    emit("F85X t invkr-nz=%d\n", IOSurfaceSetIndexedTimestamp(s, 5, 555) != 0);
    if (w) CFRelease(w);
    if (s) CFRelease(s);
}

/* ---- group y: YCbCr matrix ---- */
static void group_ycbcr(void) {
    IOSurfaceRef s = base16();
    IOSurfaceRef w = s ? IOSurfaceLookup(IOSurfaceGetID(s)) : NULL;
    uint64_t m = 999;
    kern_return_t k0 = IOSurfaceGetYCbCrMatrix(s, &m);
    emit("F85 y y0 created=%d initkr=%x m=%llu\n", s != NULL, (unsigned)k0, (unsigned long long)m);
    IOSurfaceSetYCbCrMatrix(s, 300);
    kern_return_t k1 = IOSurfaceGetYCbCrMatrix(s, &m);
    emit("F85 y y0 set300 kr=%x m=%llu\n", (unsigned)k1, (unsigned long long)m);
    IOSurfaceSetYCbCrMatrix(s, UINT64_MAX);
    IOSurfaceGetYCbCrMatrix(s, &m);
    uint64_t wm = 0;
    IOSurfaceGetYCbCrMatrix(w, &wm);
    emit("F85 y y0 sethuge m=%llu wrap=%llu\n", (unsigned long long)m, (unsigned long long)wm);
    kern_return_t kw = IOSurfaceSetYCbCrMatrix(w, 42);
    IOSurfaceGetYCbCrMatrix(s, &m);
    emit("F85 y y0 setwrap=%x sget=%llu nullget=%x nullset=%x\n", (unsigned)kw,
         (unsigned long long)m, (unsigned)IOSurfaceGetYCbCrMatrix(NULL, &m),
         (unsigned)IOSurfaceSetYCbCrMatrix(NULL, 1));
    if (w) CFRelease(w);
    if (s) CFRelease(s);
}

/* ---- group s: subsampling ---- */
static void sub_case(long long v) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    di(d, CFSTR("IOSurfaceSubsampling"), v);
    IOSurfaceRef s = mk(d);
    emit("F85 s sub%lld created=%d get=%d\n", v, s != NULL, s ? (int)IOSurfaceGetSubsampling(s) : -9);
    if (s) CFRelease(s);
}
static void group_subsampling(void) {
    static const long long vs[] = { -1, 0, 1, 5, 6, 99, 255, 256, 257, 65535, 4294967295LL, 4294967296LL };
    for (size_t i = 0; i < sizeof vs / sizeof vs[0]; i++) sub_case(vs[i]);
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    ds(d, CFSTR("IOSurfaceSubsampling"), "420");
    IOSurfaceRef s = mk(d);
    emit("F85 s substr created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceGetSubsampling(s) : -9);
    if (s) CFRelease(s);
    d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    di(d, CFSTR("IOSurfaceSubsampling"), 2);
    s = mk(d);
    long long three = 3;
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &three);
    IOSurfaceSetValue(s, CFSTR("IOSurfaceSubsampling"), n);
    CFRelease(n);
    emit("F85 s subsetval created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceGetSubsampling(s) : -9);
    if (s) CFRelease(s);
}

/* ---- group b: boolean creation keys, tile/address formats ---- */
static IOSurfaceRef bool_surf(CFStringRef k, int kind, long long v) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
    if (kind == 0) CFDictionarySetValue(d, k, v ? kCFBooleanTrue : kCFBooleanFalse);
    else if (kind == 1) di(d, k, v);
    else ds(d, k, "x");
    return mk(d);
}
static void group_boolkeys(void) {
    IOSurfaceRef s;
    s = bool_surf(CFSTR("MetalSharedTexture"), 0, 1);
    emit("F85 b metalbool created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceIsMetalSharedTexture(s) : -1);
    if (s) CFRelease(s);
    s = bool_surf(CFSTR("MetalSharedTexture"), 1, 1);
    emit("F85 b metalnum1 created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceIsMetalSharedTexture(s) : -1);
    if (s) CFRelease(s);
    s = bool_surf(CFSTR("IOSurfaceSysMemOnly"), 0, 1);
    emit("F85 b sysbool created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceIsSysMemOnly(s) : -1);
    if (s) CFRelease(s);
    s = bool_surf(CFSTR("IOSurfaceSysMemOnly"), 1, 1);
    emit("F85 b sysnum1 created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceIsSysMemOnly(s) : -1);
    if (s) CFRelease(s);
    s = bool_surf(CFSTR("IsDisplayable"), 0, 1);
    emit("F85 b dispbool created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceIsDisplayable(s) : -1);
    if (s) CFRelease(s);
    s = bool_surf(CFSTR("IsDisplayable"), 1, 2);
    emit("F85 b dispnum2 created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceIsDisplayable(s) : -1);
    if (s) CFRelease(s);
    s = bool_surf(kIOSurfacePixelSizeCastingAllowed, 0, 0);
    emit("F85 b castbool0 created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceAllowsPixelSizeCasting(s) : -1);
    if (s) CFRelease(s);
    s = bool_surf(kIOSurfacePixelSizeCastingAllowed, 1, 0);
    emit("F85 b castnum0 created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceAllowsPixelSizeCasting(s) : -1);
    if (s) CFRelease(s);
    s = bool_surf(kIOSurfacePixelSizeCastingAllowed, 2, 0);
    emit("F85 b caststr created=%d get=%d\n", s != NULL, s ? (int)IOSurfaceAllowsPixelSizeCasting(s) : -1);
    if (s) CFRelease(s);
    static const long long tvs[] = { 3, 99, -2, 4294967295LL, 4294967296LL };
    for (size_t i = 0; i < sizeof tvs / sizeof tvs[0]; i++) {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        di(d, CFSTR("IOSurfaceBufferTileFormat"), tvs[i]);
        s = mk(d);
        emit("F85 b tilefmt%lld created=%d get=%u tiled=%d\n", tvs[i], s != NULL,
             s ? IOSurfaceGetTileFormat(s) : 99, s ? (int)IOSurfaceIsTiled(s) : -1);
        if (s) CFRelease(s);
    }
    static const long long avs[] = { 9, -1 };
    for (size_t i = 0; i < 2; i++) {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 1);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = nd();
        di(p, kIOSurfacePlaneWidth, 16); di(p, kIOSurfacePlaneHeight, 8); di(p, kIOSurfacePlaneBytesPerElement, 1);
        di(p, CFSTR("IOSurfaceAddressFormat"), avs[i]);
        CFArrayAppendValue(a, p); CFRelease(p);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
        s = mk(d);
        emit("F85 b addrplane%lld created=%d get0=%u get1=%u\n", avs[i], s != NULL,
             s ? IOSurfaceGetAddressFormatOfPlane(s, 0) : 99, s ? IOSurfaceGetAddressFormatOfPlane(s, 1) : 99);
        if (s) CFRelease(s);
    }
}

/* ---- group k: base-key protections ---- */
static long long dict_ll(CFDictionaryRef d, CFStringRef k, long long def) {
    CFTypeRef v = d ? CFDictionaryGetValue(d, k) : NULL;
    long long out = def;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberLongLongType, &out);
    return out;
}
static void group_basekeys(void) {
    IOSurfaceRef s = base16();
    CFDictionaryRef all = s ? IOSurfaceCopyAllValues(s) : NULL;
    emit("F85 k k0 created=%d cnt=%ld hda=%lld\n", s != NULL, all ? (long)CFDictionaryGetCount(all) : -1,
         all ? dict_ll(all, CFSTR("HorizontalDisparityAdjustment"), -9) : -9);
    if (all) CFRelease(all);
    long long nine = 9;
    CFNumberRef n9 = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &nine);
    IOSurfaceSetValue(s, CFSTR("HorizontalDisparityAdjustment"), n9);
    CFRelease(n9);
    CFTypeRef cv = IOSurfaceCopyValue(s, CFSTR("HorizontalDisparityAdjustment"));
    long long hda9 = -9;
    if (cv && CFGetTypeID(cv) == CFNumberGetTypeID()) CFNumberGetValue(cv, kCFNumberLongLongType, &hda9);
    emit("F85 k k0 sethda9 got=%lld\n", hda9);
    if (cv) CFRelease(cv);
    IOSurfaceSetValue(s, CFSTR("CreationProperties"), CFSTR("str"));
    cv = IOSurfaceCopyValue(s, CFSTR("CreationProperties"));
    emit("F85 k k0 setcpstr isdict=%d cpw=%lld\n", cv && CFGetTypeID(cv) == CFDictionaryGetTypeID(),
         cv && CFGetTypeID(cv) == CFDictionaryGetTypeID() ? dict_ll((CFDictionaryRef)cv, kIOSurfaceWidth, -9) : -9);
    if (cv) CFRelease(cv);
    {
        CFMutableDictionaryRef cp2 = nd(); di(cp2, kIOSurfaceWidth, 99);
        IOSurfaceSetValue(s, CFSTR("CreationProperties"), cp2);
        CFMutableDictionaryRef bulk = nd();
        ds(bulk, CFSTR("CreationProperties"), "zz"); ds(bulk, CFSTR("bulkkey"), "bv");
        IOSurfaceSetValues(s, bulk);
        CFRelease(bulk); CFRelease(cp2);
        cv = IOSurfaceCopyValue(s, CFSTR("CreationProperties"));
        CFTypeRef bk = IOSurfaceCopyValue(s, CFSTR("bulkkey"));
        emit("F85 k k0 setcpdict+bulk cpw=%lld bulk=%d\n",
             cv && CFGetTypeID(cv) == CFDictionaryGetTypeID() ? dict_ll((CFDictionaryRef)cv, kIOSurfaceWidth, -9) : -9,
             bk != NULL);
        if (cv) CFRelease(cv);
        if (bk) CFRelease(bk);
    }
    IOSurfaceSetValue(s, CFSTR("normalkey"), CFSTR("nv"));
    IOSurfaceRemoveValue(s, CFSTR("normalkey"));
    IOSurfaceRemoveValue(s, kIOSurfaceName);
    IOSurfaceRemoveValue(s, CFSTR("HorizontalDisparityAdjustment"));
    IOSurfaceRemoveValue(s, CFSTR("CreationProperties"));
    all = IOSurfaceCopyAllValues(s);
    emit("F85 k k0 rmbase cnt=%ld name=%d hda=%lld cp=%d normal=%d\n",
         all ? (long)CFDictionaryGetCount(all) : -1,
         all && CFDictionaryGetValue(all, kIOSurfaceName) != NULL,
         all ? dict_ll(all, CFSTR("HorizontalDisparityAdjustment"), -9) : -9,
         all && CFDictionaryGetValue(all, CFSTR("CreationProperties")) != NULL,
         all && CFDictionaryGetValue(all, CFSTR("normalkey")) != NULL);
    if (all) CFRelease(all);
    IOSurfaceSetValue(s, CFSTR("nullkey"), CFSTR("v"));
    IOSurfaceSetValue(s, CFSTR("nullkey"), NULL);
    emit("F85 k k0 setnull has=%d\n", IOSurfaceCopyValue(s, CFSTR("nullkey")) != NULL);
    IOSurfaceRemoveAllValues(s);
    all = IOSurfaceCopyAllValues(s);
    emit("F85 k k0 rmall cnt=%ld name=%d hda=%d cp=%d\n", all ? (long)CFDictionaryGetCount(all) : -1,
         all && CFDictionaryGetValue(all, kIOSurfaceName) != NULL,
         all && CFDictionaryGetValue(all, CFSTR("HorizontalDisparityAdjustment")) != NULL,
         all && CFDictionaryGetValue(all, CFSTR("CreationProperties")) != NULL);
    if (all) CFRelease(all);
    if (s) CFRelease(s);
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        di(d, kIOSurfaceName, 42);
        IOSurfaceRef t = mk(d);
        CFDictionaryRef a2 = t ? IOSurfaceCopyAllValues(t) : NULL;
        emit("F85 k k0 namenum created=%d cnt=%ld hasname=%d\n", t != NULL,
             a2 ? (long)CFDictionaryGetCount(a2) : -1,
             a2 && CFDictionaryGetValue(a2, kIOSurfaceName) != NULL);
        if (a2) CFRelease(a2);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        ds(d, kIOSurfaceName, "MyName");
        IOSurfaceRef t = mk(d);
        CFTypeRef nv = t ? IOSurfaceCopyValue(t, kIOSurfaceName) : NULL;
        emit("F85 k k0 namestr eq=%d\n", nv && CFEqual(nv, CFSTR("MyName")));
        if (nv) CFRelease(nv);
        if (t) CFRelease(t);
    }
}

/* ---- group c: component arrays ---- */
static void numarr(CFMutableDictionaryRef d, CFStringRef k, const long long *v, int n) {
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; i < n; i++) {
        CFNumberRef nn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v[i]);
        CFArrayAppendValue(a, nn); CFRelease(nn);
    }
    CFDictionarySetValue(d, k, a); CFRelease(a);
}
static IOSurfaceRef comp_surf(long long bpe, const long long *dep, int ndep, int depnum,
                              const long long *nam, int nnam, const long long *off, int noff,
                              int typemode, int rangemode) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 1);
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef p = nd();
    di(p, kIOSurfacePlaneWidth, 16); di(p, kIOSurfacePlaneHeight, 8); di(p, kIOSurfacePlaneBytesPerElement, bpe);
    if (depnum) di(p, kIOSurfacePlaneComponentBitDepths, 8);
    else if (dep) numarr(p, kIOSurfacePlaneComponentBitDepths, dep, ndep);
    if (nam) numarr(p, kIOSurfacePlaneComponentNames, nam, nnam);
    if (off) numarr(p, kIOSurfacePlaneComponentBitOffsets, off, noff);
    if (typemode == 1) { static const long long tv[2] = {1, 1}; numarr(p, kIOSurfacePlaneComponentTypes, tv, 2); }
    if (typemode == 2) { static const long long tv[3] = {1, 1, 1}; numarr(p, kIOSurfacePlaneComponentTypes, tv, 3); }
    if (rangemode) { static const long long rv[2] = {1, 1}; numarr(p, kIOSurfacePlaneComponentRanges, rv, 2); }
    CFArrayAppendValue(a, p); CFRelease(p);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
    return mk(d);
}
static void comp_case(const char *name, IOSurfaceRef t) {
    emit("F85 c %s created=%d ncomp=%zu dep0=%zu name0=%d name1=%d dep2=%zu name99=%d\n", name, t != NULL,
         t ? IOSurfaceGetNumberOfComponentsOfPlane(t, 0) : 99,
         t ? IOSurfaceGetBitDepthOfComponentOfPlane(t, 0, 0) : 99,
         t ? (int)IOSurfaceGetNameOfComponentOfPlane(t, 0, 0) : 99,
         t ? (int)IOSurfaceGetNameOfComponentOfPlane(t, 0, 1) : 99,
         t ? IOSurfaceGetBitDepthOfComponentOfPlane(t, 0, 2) : 99,
         t ? (int)IOSurfaceGetNameOfComponentOfPlane(t, 0, 99) : 99);
    if (t) CFRelease(t);
}
static void group_components(void) {
    static const long long d22[] = {4, 4};
    static const long long d44[] = {2, 2, 2, 2};
    static const long long d88[] = {8, 8};
    static const long long n2[] = {2, 3};
    static const long long n4[] = {2, 3, 4, 1};
    static const long long o2[] = {0, 4};
    static const long long o4[] = {0, 2, 4, 6};
    comp_case("dep2nam4", comp_surf(1, d22, 2, 0, n4, 4, o2, 2, 0, 0));
    comp_case("dep4nam2", comp_surf(1, d44, 4, 0, n2, 2, o2, 2, 0, 0));
    comp_case("dep2off4", comp_surf(1, d22, 2, 0, NULL, 0, o4, 4, 0, 0));
    comp_case("dep2type3", comp_surf(1, d22, 2, 0, n2, 2, o2, 2, 2, 0));
    comp_case("dep2range2", comp_surf(1, d22, 2, 0, n2, 2, o2, 2, 1, 1));
    comp_case("dep88sum16", comp_surf(1, d88, 2, 0, n2, 2, o2, 2, 0, 0));
    comp_case("dep2nam0", comp_surf(1, d22, 2, 0, n2, 0, o2, 2, 0, 0));
    comp_case("onlynam2", comp_surf(1, NULL, 0, 0, n2, 2, NULL, 0, 0, 0));
    comp_case("depnum", comp_surf(1, NULL, 0, 1, n2, 2, o2, 2, 0, 0));
    comp_case("onlydep2", comp_surf(1, d22, 2, 0, NULL, 0, NULL, 0, 0, 0));
    comp_case("emptydep", comp_surf(1, d22, 0, 0, NULL, 0, NULL, 0, 0, 0));
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 1);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = nd();
        di(p, kIOSurfacePlaneWidth, 16); di(p, kIOSurfacePlaneHeight, 8); di(p, kIOSurfacePlaneBytesPerElement, 1);
        CFMutableArrayRef da = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFArrayAppendValue(da, CFSTR("x"));
        CFDictionarySetValue(p, kIOSurfacePlaneComponentBitDepths, da); CFRelease(da);
        CFArrayAppendValue(a, p); CFRelease(p);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
        comp_case("depstr", mk(d));
    }
}

/* ---- group p: plane BitsPerElement ---- */
static void bits_case(const char *name, long long bits, int hasbpe, long long bpe, int isstr) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 1);
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef p = nd();
    di(p, kIOSurfacePlaneWidth, 16); di(p, kIOSurfacePlaneHeight, 8);
    if (hasbpe) di(p, kIOSurfacePlaneBytesPerElement, bpe);
    if (isstr) ds(p, CFSTR("IOSurfacePlaneBitsPerElement"), "8");
    else di(p, CFSTR("IOSurfacePlaneBitsPerElement"), bits);
    CFArrayAppendValue(a, p); CFRelease(p);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
    IOSurfaceRef t = mk(d);
    emit("F85 p %s created=%d pbpe=%zu\n", name, t != NULL, t ? IOSurfaceGetBytesPerElementOfPlane(t, 0) : 99);
    if (t) CFRelease(t);
}
static void group_planebits(void) {
    bits_case("b8nobpe", 8, 0, 0, 0);
    bits_case("b4nobpe", 4, 0, 0, 0);
    bits_case("b0nobpe", 0, 0, 0, 0);
    bits_case("b16nobpe", 16, 0, 0, 0);
    bits_case("b12nobpe", 12, 0, 0, 0);
    bits_case("b24nobpe", 24, 0, 0, 0);
    bits_case("b0bpe1", 0, 1, 1, 0);
    bits_case("bnegbpe1", -8, 1, 1, 0);
    bits_case("bstrnobpe", 0, 0, 0, 1);
}

/* ---- group h: child surfaces ---- */
static CFMutableDictionaryRef geomd(long long w, long long h, long long bpe) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, w); di(d, kIOSurfaceHeight, h); di(d, kIOSurfaceBytesPerElement, bpe);
    return d;
}
static void group_child(void) {
    IOSurfaceRef p = base16();
    emit("F85 h plain parentid=%u\n", (unsigned)IOSurfaceGetParentID(p));
    IOSurfaceRef c = IOSurfaceCreateChildSurface(p, NULL);
    emit("F85 h nullchild created=%d parent-eq=%d w=%zu h=%zu bpe=%zu alloc=%zu base-eq=%d lookup=%d\n",
         c != NULL, c && IOSurfaceGetParentID(c) == IOSurfaceGetID(p),
         c ? IOSurfaceGetWidth(c) : 99, c ? IOSurfaceGetHeight(c) : 99,
         c ? IOSurfaceGetBytesPerElement(c) : 99, c ? IOSurfaceGetAllocSize(c) : 99,
         c && IOSurfaceGetBaseAddress(c) == IOSurfaceGetBaseAddress(p),
         c ? IOSurfaceLookup(IOSurfaceGetID(c)) != NULL : 0);
    if (c) {
        unsigned char *pb = IOSurfaceGetBaseAddress(p);
        unsigned char *cb = IOSurfaceGetBaseAddress(c);
        if (cb) cb[0] = 0x33;
        uint32_t sd = 0;
        IOSurfaceLock(c, 0, &sd);
        IOSurfaceSetValue(c, CFSTR("ck"), CFSTR("cv"));
        CFTypeRef v = IOSurfaceCopyValue(p, CFSTR("ck"));
        emit("F85 h nullchild byteparent=%02x lockseed=%u pseed=%u attachparent=%d\n",
             pb ? pb[0] : 0xEE, sd, IOSurfaceGetSeed(p), v != NULL);
        if (v) CFRelease(v);
        IOSurfaceRef cw = IOSurfaceLookup(IOSurfaceGetID(c));
        uint32_t sd2 = 0;
        IOSurfaceLock(c, 0, &sd2);
        emit("F85 h childwrap seed2=%u wrapseed=%u\n", sd2, cw ? IOSurfaceGetSeed(cw) : 99);
        if (cw) CFRelease(cw);
        uint32_t u = 0;
        IOSurfaceUnlock(c, 0, &u);
        IOSurfaceUnlock(c, 0, &u);
        IOSurfaceRef g = IOSurfaceCreateChildSurface(c, NULL);
        emit("F85 h grandchild created=%d\n", g != NULL);
        if (g) CFRelease(g);
        CFRelease(c);
    }
    {
        CFMutableDictionaryRef d = nd();
        IOSurfaceRef e = IOSurfaceCreateChildSurface(p, d);
        CFRelease(d);
        emit("F85 h emptchild created=%d alloc=%zu\n", e != NULL, e ? IOSurfaceGetAllocSize(e) : 99);
        if (e) CFRelease(e);
    }
    {
        CFMutableDictionaryRef d = geomd(32, 2, 1);
        di(d, kIOSurfaceAllocSize, 32768);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(p, d);
        CFRelease(d);
        emit("F85 h diffgeom created=%d w=%zu h=%zu alloc=%zu base-eq=%d\n", cg != NULL,
             cg ? IOSurfaceGetWidth(cg) : 99, cg ? IOSurfaceGetHeight(cg) : 99,
             cg ? IOSurfaceGetAllocSize(cg) : 99,
             cg && IOSurfaceGetBaseAddress(cg) == IOSurfaceGetBaseAddress(p));
        if (cg) CFRelease(cg);
    }
    {
        CFMutableDictionaryRef d = geomd(128, 64, 4);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(p, d);
        CFRelease(d);
        emit("F85 h bigchild created=%d\n", cg != NULL);
        if (cg) CFRelease(cg);
    }
    {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 4);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(p, d);
        CFRelease(d);
        emit("F85 h wonly created=%d\n", cg != NULL);
        if (cg) CFRelease(cg);
    }
    {
        CFMutableDictionaryRef d = geomd(0, 8, 4);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(p, d);
        CFRelease(d);
        emit("F85 h w0h8 created=%d w=%zu h=%zu alloc=%zu\n", cg != NULL,
             cg ? IOSurfaceGetWidth(cg) : 99, cg ? IOSurfaceGetHeight(cg) : 99,
             cg ? IOSurfaceGetAllocSize(cg) : 99);
        if (cg) CFRelease(cg);
    }
    {
        CFMutableDictionaryRef d = geomd(8, 0, 4);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(p, d);
        CFRelease(d);
        emit("F85 h w8h0 created=%d\n", cg != NULL);
        if (cg) CFRelease(cg);
    }
    {
        CFMutableDictionaryRef d = geomd(-1, 8, 4);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(p, d);
        CFRelease(d);
        emit("F85 h negw created=%d\n", cg != NULL);
        if (cg) CFRelease(cg);
    }
    {
        CFMutableDictionaryRef d = geomd(8, 8, 4);
        di(d, kIOSurfaceCacheMode, 2560);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(p, d);
        CFRelease(d);
        emit("F85 h badcache created=%d\n", cg != NULL);
        if (cg) CFRelease(cg);
    }
    emit("F85 h nullparent=%d\n", IOSurfaceCreateChildSurface(NULL, NULL) != NULL);
    if (p) CFRelease(p);
    {
        IOSurfaceRef bp = baseA(65536);
        CFMutableDictionaryRef d = geomd(8, 4, 1);
        di(d, kIOSurfaceAllocSize, 32768);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(bp, d);
        CFRelease(d);
        emit("F85 h bigparent-explicit created=%d alloc=%zu\n", cg != NULL, cg ? IOSurfaceGetAllocSize(cg) : 99);
        if (cg) CFRelease(cg);
        d = geomd(16, 8, 1);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < 2; i++) {
            CFMutableDictionaryRef pp = nd();
            di(pp, kIOSurfacePlaneWidth, 16); di(pp, kIOSurfacePlaneHeight, 8); di(pp, kIOSurfacePlaneBytesPerElement, 1);
            CFArrayAppendValue(a, pp); CFRelease(pp);
        }
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
        cg = IOSurfaceCreateChildSurface(bp, d);
        CFRelease(d);
        emit("F85 h planfit created=%d planes=%zu alloc=%zu p1rel=%ld\n", cg != NULL,
             cg ? IOSurfaceGetPlaneCount(cg) : 99, cg ? IOSurfaceGetAllocSize(cg) : 99,
             cg ? (long)((char *)IOSurfaceGetBaseAddressOfPlane(cg, 1) - (char *)IOSurfaceGetBaseAddress(cg)) : -1);
        if (cg) CFRelease(cg);
        if (bp) CFRelease(bp);
    }
    {
        IOSurfaceRef sp = base16();
        CFMutableDictionaryRef d = geomd(16, 8, 1);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < 2; i++) {
            CFMutableDictionaryRef pp = nd();
            di(pp, kIOSurfacePlaneWidth, 16); di(pp, kIOSurfacePlaneHeight, 8); di(pp, kIOSurfacePlaneBytesPerElement, 1);
            CFArrayAppendValue(a, pp); CFRelease(pp);
        }
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(sp, d);
        CFRelease(d);
        emit("F85 h plansmall created=%d\n", cg != NULL);
        if (cg) CFRelease(cg);
        if (sp) CFRelease(sp);
    }
    {
        CFMutableDictionaryRef d = geomd(16, 8, 4);
        di(d, kIOSurfaceOffset, 16384);
        IOSurfaceRef op = mk(d);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(op, NULL);
        emit("F85 h offsetparent created=%d baserel=%ld off0=%zu\n", cg != NULL,
             cg ? (long)((char *)IOSurfaceGetBaseAddress(cg) - (char *)IOSurfaceGetBaseAddress(op)) : 99,
             cg ? IOSurfaceGetOffsetOfPlane(cg, 0) : 99);
        if (cg) CFRelease(cg);
        if (op) CFRelease(op);
    }
    {
        IOSurfaceRef bp = baseA(65536);
        CFMutableDictionaryRef d = geomd(8, 8, 4);
        di(d, kIOSurfaceOffset, 1024);
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(bp, d);
        CFRelease(d);
        emit("F85 h offset1024 created=%d baserel=%ld\n", cg != NULL,
             cg ? (long)((char *)IOSurfaceGetBaseAddress(cg) - (char *)IOSurfaceGetBaseAddress(bp)) : 99);
        if (cg) CFRelease(cg);
        if (bp) CFRelease(bp);
    }
    {
        IOSurfaceRef pp = base16();
        unsigned char *pb = IOSurfaceGetBaseAddress(pp);
        if (pb) pb[0] = 0x77;
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(pp, NULL);
        kern_return_t kr = IOSurfaceSetPurgeable(cg, kIOSurfacePurgeableEmpty, NULL);
        uint32_t pold = 99, cold = 99;
        IOSurfaceSetPurgeable(pp, kIOSurfacePurgeableKeepCurrent, &pold);
        IOSurfaceSetPurgeable(cg, kIOSurfacePurgeableKeepCurrent, &cold);
        emit("F85 h childpurge kr=%x parentbyte=%02x pold=%u cold=%u\n", (unsigned)kr,
             pb ? pb[0] : 0xEE, pold, cold);
        IOSurfaceIncrementUseCount(cg);
        emit("F85 h childuse cuse=%d cinuse=%d puse=%d pinuse=%d\n",
             IOSurfaceGetUseCount(cg), (int)IOSurfaceIsInUse(cg),
             IOSurfaceGetUseCount(pp), (int)IOSurfaceIsInUse(pp));
        if (cg) CFRelease(cg);
        if (pp) CFRelease(pp);
    }
    {
        IOSurfaceRef pp = base16();
        unsigned char *pb = IOSurfaceGetBaseAddress(pp);
        if (pb) pb[0] = 0x66;
        IOSurfaceRef cg = IOSurfaceCreateChildSurface(pp, NULL);
        CFRelease(pp);
        unsigned char *cb = cg ? IOSurfaceGetBaseAddress(cg) : NULL;
        emit("F85 h parentgone created=%d byte=%02x w=%zu\n", cg != NULL, cb ? cb[0] : 0xEE,
             cg ? IOSurfaceGetWidth(cg) : 99);
        if (cg) CFRelease(cg);
    }
}

/* ---- group o: ownership identity ---- */
static void own_case(task_id_token_t tok, const char *name, int tag, uint32_t opt) {
    IOSurfaceRef s = base16();
    kern_return_t kr = IOSurfaceSetOwnershipIdentity(s, tok, tag, opt);
    emit("F85X o %s kr=%x\n", name, (unsigned)kr);
    if (s) CFRelease(s);
}
static void group_ownership(void) {
    task_id_token_t tok = 0;
    kern_return_t tkr = task_create_identity_token(mach_task_self(), &tok);
    emit("F85X o token kr=%x nz=%d\n", (unsigned)tkr, tok != 0);
    if (tkr == 0 && tok) {
    static const int tags[] = { -1, 0, 1, 2, 3, 4, 5, 6, 99 };
    for (size_t i = 0; i < sizeof tags / sizeof tags[0]; i++) {
        char name[24];
        snprintf(name, sizeof name, "tag%d", tags[i]);
        own_case(tok, name, tags[i], 0);
    }
    static const uint32_t opts[] = { 1, 2, 4, 8, 99 };
    for (size_t i = 0; i < sizeof opts / sizeof opts[0]; i++) {
        char name[24];
        snprintf(name, sizeof name, "opt%u", opts[i]);
        own_case(tok, name, 1, opts[i]);
    }
    own_case(tok, "tag99opt1", 99, 1);
    own_case(tok, "tag2opt8", 2, 8);
    }
    {
        IOSurfaceRef s = base16();
        emit("F85 o nulltok kr=%x bogus=%x taskself=%x\n",
             (unsigned)IOSurfaceSetOwnershipIdentity(s, 0, 1, 0),
             (unsigned)IOSurfaceSetOwnershipIdentity(s, 99999, 1, 0),
             (unsigned)IOSurfaceSetOwnershipIdentity(s, mach_task_self(), 1, 0));
        mach_port_t plain = 0;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &plain) == KERN_SUCCESS) {
            mach_port_insert_right(mach_task_self(), plain, plain, MACH_MSG_TYPE_MAKE_SEND);
            emit("F85 o plainport kr=%x\n", (unsigned)IOSurfaceSetOwnershipIdentity(s, plain, 1, 0));
            mach_port_deallocate(mach_task_self(), plain);
        }
        emit("F85 o nullsurf kr=%x\n", (unsigned)IOSurfaceSetOwnershipIdentity(NULL, tok, 1, 0));
        if (s) CFRelease(s);
    }
    if (tok) mach_port_deallocate(mach_task_self(), tok);
}

/* ---- group x: XPC objects ---- */
typedef mach_port_t (*xpc_get_right_fn)(xpc_object_t);
static void group_xpc(void) {
    IOSurfaceRef s = base16();
    emit("F85 x x0 created=%d preinuse=%d\n", s != NULL, s ? (int)IOSurfaceIsInUse(s) : -1);
    if (!s) return;
    xpc_object_t xo = IOSurfaceCreateXPCObject(s);
    emit("F85 x x0 obj=%d isdict=%d inuse=%d use=%d\n", xo != NULL,
         xo && xpc_get_type(xo) == XPC_TYPE_DICTIONARY, (int)IOSurfaceIsInUse(s), IOSurfaceGetUseCount(s));
    IOSurfaceRef w = xo ? IOSurfaceLookupFromXPCObject(xo) : NULL;
    emit("F85 x x0 lookup=%d sameid=%d distinct=%d\n", w != NULL,
         w && IOSurfaceGetID(w) == IOSurfaceGetID(s), w != NULL && w != s);
    if (w) CFRelease(w);
    xpc_get_right_fn gf = (xpc_get_right_fn)dlsym(RTLD_DEFAULT, "xpc_mach_send_get_right");
    mach_port_t ep = (xo && gf) ? gf(xo) : MACH_PORT_NULL;
    IOSurfaceRef ew = ep != MACH_PORT_NULL ? IOSurfaceLookupFromMachPort(ep) : NULL;
    emit("F85 x x0 extract nz=%d sameid=%d\n", ep != MACH_PORT_NULL,
         ew && IOSurfaceGetID(ew) == IOSurfaceGetID(s));
    if (ew) CFRelease(ew);
    /* ep is borrowed from the xpc object (get_right does not copy). */
    if (xo) xpc_release(xo);
    emit("F85X x x0 afterrel inuse=%d\n", (int)IOSurfaceIsInUse(s));
    emit("F85 x x0 nullsurf=%d nullobj=%d\n", IOSurfaceCreateXPCObject(NULL) != NULL,
         IOSurfaceLookupFromXPCObject(NULL) != NULL);
    xpc_object_t str = xpc_string_create("hi");
    int strlookup = IOSurfaceLookupFromXPCObject(str) != NULL;
    xpc_release(str);
    xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
    int dictlookup = IOSurfaceLookupFromXPCObject(dict) != NULL;
    xpc_release(dict);
    emit("F85 x x0 strlookup=%d emptydict=%d\n", strlookup, dictlookup);
    CFRelease(s);
}

/* ---- group u: use-count categories ---- */
static int name_is_invalid(id e) {
    id nm = [e name];
    const char *p = (const char *)[nm UTF8String];
    return p && strcmp(p, "NSInvalidArgumentException") == 0;
}
static int raised_inc(IOSurfaceRef s, uint32_t c) {
    @try { IOSurfaceIncrementUseCountForCategory(s, c); return 0; }
    @catch (id e) { return name_is_invalid(e) ? 1 : 2; }
}
static int raised_dec(IOSurfaceRef s, uint32_t c) {
    @try { IOSurfaceDecrementUseCountForCategory(s, c); return 0; }
    @catch (id e) { return name_is_invalid(e) ? 1 : 2; }
}
static int raised_isin(IOSurfaceRef s, uint32_t c, int *out) {
    @try { *out = (int)IOSurfaceIsInUseForCategory(s, c); return 0; }
    @catch (id e) { return name_is_invalid(e) ? 1 : 2; }
}
static int raised_any(IOSurfaceRef s, uint32_t c, int *out) {
    @try { *out = (int)IOSurfaceIsInUseForAnyOtherCategory(s, c); return 0; }
    @catch (id e) { return name_is_invalid(e) ? 1 : 2; }
}
static void group_categories(void) {
    IOSurfaceRef s = base16();
    emit("F85 u u0 created=%d cats=%zu\n", s != NULL, IOSurfaceGetNumberOfUseCountCategories());
    if (!s) return;
    int r0 = raised_inc(s, 1);
    int use1 = IOSurfaceGetUseCount(s);
    int r1 = raised_dec(s, 1);
    int v = -1;
    int r2 = raised_isin(s, 1, &v);
    int r3 = raised_any(s, 1, &v);
    emit("F85 u u0 cat1 inc=%d use=%d dec=%d isin=%d/%d any=%d/%d\n", r0, use1, r1, r2, v, r3, v);
    emit("F85 u u0 cat2 inc=%d dec=%d isin=%d any=%d inchuge=%d\n",
         raised_inc(s, 2), raised_dec(s, 2), raised_isin(s, 2, &v), raised_any(s, 2, &v),
         raised_inc(s, 4294967295u));
    emit("F85 u u0 nullcat inc2=%d isin2=%d/%d\n", raised_inc(NULL, 2), raised_isin(NULL, 2, &v), v);
    CFRelease(s);
}

/* ---- group n: NULL-surface getters ---- */
static void group_nullgets(void) {
    IOSurfaceRef s = base16();
    uintptr_t page = IOSurfaceGetGraphicsCommPageAddress(s);
    emit("F85 n null metal=%d tiled=%d tilefmt=%u prohib=%u wiring=%u regid=%llu trace=%llu gpupolnull=%d parentid=%u subsamp=%d slice=%zu addr=%u\n",
         (int)IOSurfaceIsMetalSharedTexture(NULL), (int)IOSurfaceIsTiled(NULL),
         IOSurfaceGetTileFormat(NULL), IOSurfaceGetProhibitUseCount(NULL),
         IOSurfaceGetWiringAssertionCount(NULL),
         (unsigned long long)IOSurfaceGetRegistryID(NULL),
         (unsigned long long)IOSurfaceGetTraceID(NULL),
         IOSurfaceCopyGPUPolicies(NULL) == NULL,
         (unsigned)IOSurfaceGetParentID(NULL), (int)IOSurfaceGetSubsampling(NULL),
         IOSurfaceGetSliceCount(NULL), IOSurfaceGetAddressFormatOfPlane(NULL, 0));
    emit("F85 n null sup0=%d sup1=%d commnz=%d commeq=%d\n",
         (int)IOSurfaceSupportsProtectionOptions(NULL, 0),
         (int)IOSurfaceSupportsProtectionOptions(NULL, 1),
         IOSurfaceGetGraphicsCommPageAddress(NULL) != 0,
         IOSurfaceGetGraphicsCommPageAddress(NULL) == page && page != 0);
    emit("F85 n plain metal=%d gpupolnull=%d commnz=%d trace-rel=%d,%d\n",
         s ? (int)IOSurfaceIsMetalSharedTexture(s) : -1,
         s ? IOSurfaceCopyGPUPolicies(s) == NULL : -1,
         page != 0,
         s ? IOSurfaceGetTraceID(s) != 0 : -1,
         s ? IOSurfaceGetTraceID(s) == IOSurfaceGetTraceID(s) : -1);
    if (s) CFRelease(s);
}

/* ---- group w: wrong-type creation values ---- */
static void group_wrong(void) {
    IOSurfaceRef t = IOSurfaceCreate(NULL);
    emit("F85 w createnull created=%d\n", t != NULL);
    if (t) CFRelease(t);
    {
        CFMutableDictionaryRef d = nd();
        ds(d, kIOSurfaceWidth, "16"); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        t = mk(d);
        emit("F85 w wstr created=%d\n", t != NULL);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); ds(d, kIOSurfaceBytesPerElement, "4");
        t = mk(d);
        emit("F85 w bpestr created=%d bpe=%zu\n", t != NULL, t ? IOSurfaceGetBytesPerElement(t) : 99);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        ds(d, kIOSurfacePixelFormat, "BGRA");
        t = mk(d);
        emit("F85 w fmtstr created=%d fmt=%u\n", t != NULL, t ? (unsigned)IOSurfaceGetPixelFormat(t) : 99);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        ds(d, kIOSurfacePlaneInfo, "x");
        t = mk(d);
        emit("F85 w planesstr created=%d planes=%zu\n", t != NULL, t ? IOSurfaceGetPlaneCount(t) : 99);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        long long seven = 7;
        CFNumberRef nn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &seven);
        CFArrayAppendValue(a, nn); CFRelease(nn);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
        t = mk(d);
        emit("F85 w planeelemnum created=%d\n", t != NULL);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 1);
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = nd();
        ds(p, kIOSurfacePlaneWidth, "16"); di(p, kIOSurfacePlaneHeight, 8); di(p, kIOSurfacePlaneBytesPerElement, 1);
        CFArrayAppendValue(a, p); CFRelease(p);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
        t = mk(d);
        emit("F85 w planewstr created=%d\n", t != NULL);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        ds(d, kIOSurfaceAllocSize, "16384");
        t = mk(d);
        emit("F85 w allocstr created=%d alloc=%zu\n", t != NULL, t ? IOSurfaceGetAllocSize(t) : 99);
        if (t) CFRelease(t);
    }
}

/* ---- group l: zero-dim rule and limits (normal create) ---- */
static void group_limits(void) {
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 0); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        di(d, kIOSurfaceAllocSize, 16384);
        IOSurfaceRef t = mk(d);
        emit("F85 l w0h8alloc created=%d w=%zu h=%zu bpr=%zu alloc=%zu\n", t != NULL,
             t ? IOSurfaceGetWidth(t) : 99, t ? IOSurfaceGetHeight(t) : 99,
             t ? IOSurfaceGetBytesPerRow(t) : 99, t ? IOSurfaceGetAllocSize(t) : 99);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 8); di(d, kIOSurfaceHeight, 0); di(d, kIOSurfaceBytesPerElement, 4);
        di(d, kIOSurfaceAllocSize, 16384);
        IOSurfaceRef t = mk(d);
        emit("F85 l w8h0alloc created=%d\n", t != NULL);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16385); di(d, kIOSurfaceHeight, 1); di(d, kIOSurfaceBytesPerElement, 1);
        IOSurfaceRef t = mk(d);
        emit("F85 l w16385 created=%d bpr=%zu alloc=%zu\n", t != NULL,
             t ? IOSurfaceGetBytesPerRow(t) : 99, t ? IOSurfaceGetAllocSize(t) : 99);
        if (t) CFRelease(t);
    }
    {
        CFMutableDictionaryRef d = nd();
        di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 1); di(d, kIOSurfaceBytesPerElement, 1);
        di(d, kIOSurfaceBytesPerRow, 32769);
        IOSurfaceRef t = mk(d);
        emit("F85 l bpr32769 created=%d bpr=%zu alloc=%zu\n", t != NULL,
             t ? IOSurfaceGetBytesPerRow(t) : 99, t ? IOSurfaceGetAllocSize(t) : 99);
        if (t) CFRelease(t);
    }
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    group_timestamps();
    group_ycbcr();
    group_subsampling();
    group_boolkeys();
    group_basekeys();
    group_components();
    group_planebits();
    group_child();
    group_ownership();
    group_xpc();
    group_categories();
    group_nullgets();
    group_wrong();
    group_limits();
    return 0;
}
