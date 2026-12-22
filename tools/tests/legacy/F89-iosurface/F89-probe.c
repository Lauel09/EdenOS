/* SPDX-License-Identifier: MPL-2.0 */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <xpc/xpc.h>
#include <dlfcn.h>
extern void IOSurfaceGetExtendedPixelsOfPlane(IOSurfaceRef b, size_t pi, uint32_t *l, uint32_t *r, uint32_t *t, uint32_t *bo);
extern kern_return_t IOSurfaceLockPlane(IOSurfaceRef b, size_t pi, IOSurfaceLockOptions o, uint32_t *seed);
extern kern_return_t IOSurfaceUnlockPlane(IOSurfaceRef b, size_t pi, IOSurfaceLockOptions o, uint32_t *seed);
extern uint32_t IOSurfaceGetSeedOfPlane(IOSurfaceRef b, size_t pi);
extern IOSurfaceID IOSurfaceGetParentID(IOSurfaceRef b);
extern IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef p, CFDictionaryRef d);
extern uint64_t IOSurfaceGetRegistryID(IOSurfaceRef b);
extern uint64_t IOSurfaceGetTraceID(IOSurfaceRef b);
extern uint64_t IOSurfaceGetProtectionOptions(IOSurfaceRef b);
extern int IOSurfaceGetCacheMode(IOSurfaceRef b);
extern Boolean IOSurfaceIsTiled(IOSurfaceRef b);
extern uint32_t IOSurfaceGetProhibitUseCount(IOSurfaceRef b);
extern uint32_t IOSurfaceGetTileFormat(IOSurfaceRef b);
extern size_t IOSurfaceGetSliceCount(IOSurfaceRef b);
extern uint32_t IOSurfaceGetAddressFormatOfPlane(IOSurfaceRef b, size_t pi);
extern size_t IOSurfaceGetCompressedTileWidthOfPlane(IOSurfaceRef b, size_t pi);
extern size_t IOSurfaceGetBytesPerTileDataOfPlane(IOSurfaceRef b, size_t pi);
extern size_t IOSurfaceGetCompressionFootprintOfPlane(IOSurfaceRef b, size_t pi);
extern size_t IOSurfaceGetNumberOfUseCountCategories(void);
extern void IOSurfaceIncrementUseCountForCategory(IOSurfaceRef b, uint32_t c);
extern void IOSurfaceDecrementUseCountForCategory(IOSurfaceRef b, uint32_t c);
extern Boolean IOSurfaceIsInUseForCategory(IOSurfaceRef b, uint32_t c);
extern Boolean IOSurfaceIsInUseForAnyOtherCategory(IOSurfaceRef b, uint32_t c);
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef b, size_t pi);
static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); fflush(stdout); }
static CFMutableDictionaryRef nd(void) { return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
static void di(CFMutableDictionaryRef d, CFStringRef k, long long v) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v); if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); } }
static void ds(CFMutableDictionaryRef d, CFStringRef k, const char *v) { CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8); if (s) { CFDictionarySetValue(d, k, s); CFRelease(s); } }
static void db(CFMutableDictionaryRef d, CFStringRef k, int v) { CFDictionarySetValue(d, k, v ? kCFBooleanTrue : kCFBooleanFalse); }
static IOSurfaceRef mk(CFMutableDictionaryRef d) { IOSurfaceRef s = IOSurfaceCreate(d); if (d) CFRelease(d); return s; }
static IOSurfaceRef base16(void) { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); return mk(d); }
static CFMutableDictionaryRef plane(long long w, long long h) { CFMutableDictionaryRef p = nd(); di(p, kIOSurfacePlaneWidth, w); di(p, kIOSurfacePlaneHeight, h); return p; }
static CFMutableArrayRef arr(void) { return CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks); }
static IOSurfaceRef withPlanes(CFMutableArrayRef planes) { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes); return mk(d); }
static long long numval(CFTypeRef v) { long long x = -999; if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberLongLongType, &x); return x; }
static void gA(void) {
    const char *keys[] = {"IOSurfaceAllocSize","IOSurfaceWidth","IOSurfaceHeight","IOSurfaceBytesPerRow","IOSurfaceBytesPerElement","IOSurfaceElementWidth","IOSurfaceElementHeight","IOSurfaceOffset","IOSurfacePlaneInfo","IOSurfacePlaneWidth","IOSurfacePlaneHeight","IOSurfacePlaneBytesPerRow","IOSurfacePlaneOffset","IOSurfacePlaneSize","IOSurfacePlaneBase","IOSurfacePlaneBitsPerElement","IOSurfacePlaneBytesPerElement","IOSurfacePlaneElementWidth","IOSurfacePlaneElementHeight","IOSurfaceCacheMode","IOSurfaceIsGlobal","IOSurfacePixelFormat","IOSurfacePixelSizeCastingAllowed","IOSurfaceName","IOSurfaceSubsampling","IOSurfaceColorSpace","IOSurfaceProtectionOptions","IOSurfaceSliceCount","IOSurfaceProhibitUseCount","IOSurfaceBufferTileFormat","IOSurfacePlaneCompressionType","NoSuchKeyXYZ"};
    for (unsigned i = 0; i < sizeof(keys)/sizeof(keys[0]); i++) {
        CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, keys[i], kCFStringEncodingUTF8);
        emit("F89 A %s max=%zu align=%zu ap100=%zu\n", keys[i], IOSurfaceGetPropertyMaximum(k), IOSurfaceGetPropertyAlignment(k), IOSurfaceAlignProperty(k, 100));
        CFRelease(k);
    }
}
static void gB(void) {
    IOSurfaceRef s = base16(); IOSurfaceRef t = base16();
    emit("F89 B regnz=%d regstable=%d regdistinct=%d tracen=%d tracestable=%d tracedistinct=%d traceeqid=%d,%d parent0=%d\n",
         IOSurfaceGetRegistryID(s) != 0, IOSurfaceGetRegistryID(s) == IOSurfaceGetRegistryID(s), IOSurfaceGetRegistryID(s) != IOSurfaceGetRegistryID(t),
         IOSurfaceGetTraceID(s) != 0, IOSurfaceGetTraceID(s) == IOSurfaceGetTraceID(s), IOSurfaceGetTraceID(s) != IOSurfaceGetTraceID(t),
         IOSurfaceGetTraceID(s) == IOSurfaceGetID(s), IOSurfaceGetTraceID(t) == IOSurfaceGetID(t), IOSurfaceGetParentID(s) == 0);
    emit("F89 B regnull=%d tracenull=%d\n", IOSurfaceGetRegistryID(NULL) != 0, IOSurfaceGetTraceID(NULL) != 0);
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 8); di(d, kIOSurfaceHeight, 8);
      IOSurfaceRef ch = IOSurfaceCreateChildSurface(s, d); CFRelease(d);
      emit("F89 B child regnz=%d tracen=%d parent=%d regsame=%d tracesame=%d\n", ch && IOSurfaceGetRegistryID(ch) != 0, ch && IOSurfaceGetTraceID(ch) != 0, ch && IOSurfaceGetParentID(ch) == IOSurfaceGetID(s), ch && IOSurfaceGetRegistryID(ch) == IOSurfaceGetRegistryID(s), ch && IOSurfaceGetTraceID(ch) == IOSurfaceGetTraceID(s));
      if (ch) CFRelease(ch); }
    if (s) CFRelease(s); if (t) CFRelease(t);
}
static void gC(void) {
    struct { const char *tag; long long cm; } cms[] = {{"cm0",0},{"cm1",1},{"cm2",2},{"cm5",5},{"cm256",256},{"cm512",512},{"cm1280",1280},{"cm1536",1536},{"cm4096",4096},{"cmneg",-256},{"cmhuge",65535}};
    for (unsigned i = 0; i < sizeof(cms)/sizeof(cms[0]); i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceCacheMode, cms[i].cm);
        IOSurfaceRef s = mk(d);
        emit("F89 C %s created=%d getcm=%d\n", cms[i].tag, s != NULL, IOSurfaceGetCacheMode(s));
        if (s) CFRelease(s);
    }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, CFSTR("IOSurfacePixelFormat"), 0x42475241LL);
      IOSurfaceRef s = mk(d); emit("F89 C pfBGRA created=%d pf=%08x\n", s != NULL, (unsigned)IOSurfaceGetPixelFormat(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); ds(d, CFSTR("IOSurfacePixelFormat"), "BGRA");
      IOSurfaceRef s = mk(d); emit("F89 C pfstr created=%d pf=%08x\n", s != NULL, (unsigned)IOSurfaceGetPixelFormat(s)); if (s) CFRelease(s); }
    { IOSurfaceRef s = base16(); emit("F89 C pfdef=%08x tiled=%d tilefmt=%u prohibit=%u\n", (unsigned)IOSurfaceGetPixelFormat(s), IOSurfaceIsTiled(s), IOSurfaceGetTileFormat(s), IOSurfaceGetProhibitUseCount(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, CFSTR("IOSurfaceBufferTileFormat"), 7); di(d, CFSTR("IOSurfaceProhibitUseCount"), 3);
      IOSurfaceRef s = mk(d); emit("F89 C tile7 created=%d tiled=%d tilefmt=%u prohibit=%u\n", s != NULL, IOSurfaceIsTiled(s), IOSurfaceGetTileFormat(s), IOSurfaceGetProhibitUseCount(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); db(d, CFSTR("IOSurfaceIsGlobal"), 1); ds(d, kIOSurfaceName, "globname");
      IOSurfaceRef s = mk(d); CFTypeRef v = s ? IOSurfaceCopyValue(s, CFSTR("IOSurfaceIsGlobal")) : NULL;
      emit("F89 C global created=%d copyisbool=%d copyval=%d namehas=%d\n", s != NULL, v && CFGetTypeID(v) == CFBooleanGetTypeID(), v && CFBooleanGetValue(v), s && IOSurfaceCopyValue(s, kIOSurfaceName) != NULL);
      if (v) CFRelease(v); if (s) CFRelease(s); }
}
static void gD(void) {
    { IOSurfaceRef s = base16();
      emit("F89 D plain ctw=%zu bptd=%zu footprint=%zu\n", IOSurfaceGetCompressedTileWidthOfPlane(s,0), IOSurfaceGetBytesPerTileDataOfPlane(s,0), IOSurfaceGetCompressionFootprintOfPlane(s,0));
      if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef p = plane(16,8);
      di(p, CFSTR("IOSurfacePlaneCompressionType"), 0); di(p, CFSTR("IOSurfacePlaneCompressedTileWidth"), 128); di(p, CFSTR("IOSurfacePlaneCompressedTileHeight"), 64);
      di(p, CFSTR("IOSurfacePlaneCompressionFootprint"), 4096); di(p, CFSTR("IOSurfacePlaneBytesPerTileData"), 8192);
      CFArrayAppendValue(a, p); CFRelease(p); IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F89 D comp0 created=%d ctw=%zu bptd=%zu footprint=%zu\n", s != NULL, IOSurfaceGetCompressedTileWidthOfPlane(s,0), IOSurfaceGetBytesPerTileDataOfPlane(s,0), IOSurfaceGetCompressionFootprintOfPlane(s,0));
      if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8);
      di(d, CFSTR("IOSurfacePlaneCompressedTileWidth"), 128); di(d, CFSTR("IOSurfacePlaneCompressionFootprint"), 4096);
      IOSurfaceRef s = mk(d);
      emit("F89 D toplevel created=%d ctw=%zu footprint=%zu\n", s != NULL, IOSurfaceGetCompressedTileWidthOfPlane(s,0), IOSurfaceGetCompressionFootprintOfPlane(s,0));
      if (s) CFRelease(s); }
}
static void gF(void) {
    emit("F89 F null cm=%d tiled=%d tilefmt=%u prohibit=%u slice=%zu regnz=%d parent=%u addr0=%u ctw=%zu bptd=%zu footprint=%zu subs=%d pf=%08x bpe=%zu ew=%zu pc=%zu\n",
         IOSurfaceGetCacheMode(NULL), IOSurfaceIsTiled(NULL), IOSurfaceGetTileFormat(NULL), IOSurfaceGetProhibitUseCount(NULL), IOSurfaceGetSliceCount(NULL),
         IOSurfaceGetRegistryID(NULL) != 0, IOSurfaceGetParentID(NULL), IOSurfaceGetAddressFormatOfPlane(NULL,0),
         IOSurfaceGetCompressedTileWidthOfPlane(NULL,0), IOSurfaceGetBytesPerTileDataOfPlane(NULL,0), IOSurfaceGetCompressionFootprintOfPlane(NULL,0),
         (int)IOSurfaceGetSubsampling(NULL), (unsigned)IOSurfaceGetPixelFormat(NULL), IOSurfaceGetBytesPerElement(NULL), IOSurfaceGetElementWidth(NULL), IOSurfaceGetPlaneCount(NULL));
}
static void gG(void) {
    CFMutableArrayRef a = arr(); CFArrayAppendValue(a, plane(16,8)); CFArrayAppendValue(a, plane(16,8));
    IOSurfaceRef s = withPlanes(a); CFRelease(a);
    uint32_t seed = 77; kern_return_t k;
    k = IOSurfaceLockPlane(s, 1, 0, &seed);
    emit("F89 G lp1 kr=%x seed=%u globalseed=%u planeseed1=%u planeseed0=%u\n", k, seed, IOSurfaceGetSeed(s), IOSurfaceGetSeedOfPlane(s,1), IOSurfaceGetSeedOfPlane(s,0));
    seed = 77; k = IOSurfaceLockPlane(s, 1, 0, &seed);
    emit("F89 G lp1again kr=%x seed=%u globalseed=%u\n", k, seed, IOSurfaceGetSeed(s));
    seed = 77; k = IOSurfaceUnlockPlane(s, 1, 0, &seed);
    emit("F89 G up1 kr=%x seed=%u globalseed=%u\n", k, seed, IOSurfaceGetSeed(s));
    seed = 77; k = IOSurfaceUnlockPlane(s, 0, 0, &seed);
    emit("F89 G up0mismatch kr=%x seed=%u\n", k, seed);
    seed = 77; k = IOSurfaceLockPlane(s, 99, 0, &seed);
    emit("F89 G lp99 kr=%x seed=%u\n", k, seed);
    seed = 77; k = IOSurfaceLockPlane(NULL, 0, 0, &seed);
    emit("F89 G lpnull kr=%x seed=%u\n", k, seed);
    seed = 77; k = IOSurfaceUnlockPlane(s, 1, 0, &seed);
    emit("F89 G up1b kr=%x seed=%u globalseed=%u\n", k, seed, IOSurfaceGetSeed(s));
    if (s) CFRelease(s);
}
static void gH(void) {
    IOSurfaceRef s = base16();
    emit("F89 H cats=%zu use0=%d inuse=%d\n", IOSurfaceGetNumberOfUseCountCategories(), IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s));
    IOSurfaceIncrementUseCountForCategory(s, 1);
    emit("F89 H cat1inc use=%d inuse=%d cat=%d,%d anyother1=%d anyother0=%d\n", IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s), IOSurfaceIsInUseForCategory(s,0), IOSurfaceIsInUseForCategory(s,1), IOSurfaceIsInUseForAnyOtherCategory(s,1), IOSurfaceIsInUseForAnyOtherCategory(s,0));
    IOSurfaceDecrementUseCount(s);
    emit("F89 H plaindec use=%d inuse=%d cat=%d,%d\n", IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s), IOSurfaceIsInUseForCategory(s,0), IOSurfaceIsInUseForCategory(s,1));
    IOSurfaceDecrementUseCount(s);
    emit("F89 H plaindec2 use=%d inuse=%d cat=%d,%d\n", IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s), IOSurfaceIsInUseForCategory(s,0), IOSurfaceIsInUseForCategory(s,1));
    IOSurfaceDecrementUseCountForCategory(s, 1);
    emit("F89 H cat1dec use=%d inuse=%d\n", IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s));
    IOSurfaceDecrementUseCountForCategory(s, 1);
    emit("F89 H cat1dec2 use=%d inuse=%d\n", IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s));
    IOSurfaceIncrementUseCount(s);
    emit("F89 H inc use=%d\n", IOSurfaceGetUseCount(s));
    IOSurfaceDecrementUseCountForCategory(s, 1);
    emit("F89 H decwrongcat use=%d inuse=%d cat=%d,%d\n", IOSurfaceGetUseCount(s), IOSurfaceIsInUse(s), IOSurfaceIsInUseForCategory(s,0), IOSurfaceIsInUseForCategory(s,1));
    if (s) CFRelease(s);
}
static void valState(IOSurfaceRef s, CFStringRef k, const char *tag) {
    CFTypeRef v = IOSurfaceCopyValue(s, k);
    emit("F89 M %s has=%d isstr=%d num=%lld isbool=%d isnull=%d\n", tag, v != NULL, v && CFGetTypeID(v) == CFStringGetTypeID(), numval(v), v && CFGetTypeID(v) == CFBooleanGetTypeID(), v == kCFNull);
    if (v) CFRelease(v);
}
static void gM(void) {
    IOSurfaceRef s = base16();
    const char *keys[] = {"IOSurfacePixelFormat","IOSurfaceCacheMode","IOSurfaceSubsampling","IOSurfaceProtectionOptions","IOSurfaceSliceCount","IOSurfaceProhibitUseCount","IOSurfaceBufferTileFormat","IOSurfaceIsGlobal","IOSurfaceYCbCrMatrix","IOSurfaceContentHeadroom"};
    for (unsigned i = 0; i < sizeof(keys)/sizeof(keys[0]); i++) {
        CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, keys[i], kCFStringEncodingUTF8);
        char tag[128];
        IOSurfaceSetValue(s, k, CFSTR("str")); snprintf(tag, sizeof(tag), "%s-str", keys[i]); valState(s, k, tag);
        IOSurfaceSetValue(s, k, kCFBooleanTrue); snprintf(tag, sizeof(tag), "%s-bool", keys[i]); valState(s, k, tag);
        long long nine = 9; CFNumberRef n9 = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &nine);
        IOSurfaceSetValue(s, k, n9); if (n9) CFRelease(n9); snprintf(tag, sizeof(tag), "%s-num9", keys[i]); valState(s, k, tag);
        CFRelease(k);
    }
    if (s) CFRelease(s);
}
static void gJ(void) {
    struct { const char *tag; long long w; } ws[] = {{"wneg",-16},{"w0",0},{"w1",1},{"whuge",100000}};
    for (unsigned i = 0; i < sizeof(ws)/sizeof(ws[0]); i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, ws[i].w); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4);
        IOSurfaceRef s = mk(d); emit("F89 J %s created=%d w=%zu\n", ws[i].tag, s != NULL, IOSurfaceGetWidth(s)); if (s) CFRelease(s);
    }
    { CFMutableDictionaryRef d = nd(); double dv = 16.9; CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &dv); CFDictionarySetValue(d, kIOSurfaceWidth, n); CFRelease(n); di(d, kIOSurfaceHeight, 8);
      IOSurfaceRef s = mk(d); emit("F89 J wdouble created=%d w=%zu\n", s != NULL, IOSurfaceGetWidth(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); CFDictionarySetValue(d, kIOSurfaceWidth, kCFBooleanTrue); di(d, kIOSurfaceHeight, 8);
      IOSurfaceRef s = mk(d); emit("F89 J wbool created=%d w=%zu\n", s != NULL, IOSurfaceGetWidth(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, -8);
      IOSurfaceRef s = mk(d); emit("F89 J hneg created=%d\n", s != NULL); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerRow, -64);
      IOSurfaceRef s = mk(d); emit("F89 J bprneg created=%d bpr=%zu\n", s != NULL, IOSurfaceGetBytesPerRow(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceElementWidth, 0);
      IOSurfaceRef s = mk(d); emit("F89 J ew0 created=%d ew=%zu\n", s != NULL, IOSurfaceGetElementWidth(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceOffset, -16384);
      IOSurfaceRef s = mk(d); emit("F89 J offneg created=%d alloc=%zu baseoff=%ld\n", s != NULL, IOSurfaceGetAllocSize(s), s ? (long)((char*)IOSurfaceGetBaseAddress(s) - (char*)IOSurfaceGetBaseAddress(s)) : -1L); if (s) CFRelease(s); }
}
static void gK(void) {
    IOSurfaceRef s = base16();
    emit("F89 K lookup0=%d lookupmax=%d lookupself=%d\n", IOSurfaceLookup(0) != NULL, IOSurfaceLookup(0xFFFFFFFFu) != NULL, IOSurfaceLookup(IOSurfaceGetID(s)) != NULL);
    CFDictionaryRef all = IOSurfaceCopyAllValues(s);
    const char *keys[] = {"IOSurfaceWidth","IOSurfaceHeight","IOSurfaceBytesPerRow","IOSurfaceBytesPerElement","IOSurfaceAllocSize","IOSurfacePixelFormat","IOSurfaceCacheMode","IOSurfaceIsGlobal","IOSurfaceName","IOSurfaceOffset","CreationProperties","IOSurfacePlaneInfo","HorizontalDisparityAdjustment"};
    for (unsigned i = 0; i < sizeof(keys)/sizeof(keys[0]); i++) {
        CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, keys[i], kCFStringEncodingUTF8);
        CFTypeRef v = all ? CFDictionaryGetValue(all, k) : NULL;
        emit("F89 K all %s present=%d isnum=%d num=%lld\n", keys[i], v != NULL, v && CFGetTypeID(v) == CFNumberGetTypeID(), numval(v));
        CFRelease(k);
    }
    emit("F89 K allcount=%ld\n", all ? CFDictionaryGetCount(all) : -1L);
    if (all) CFRelease(all);
    if (s) CFRelease(s);
}
static void gN(void) {
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef p = plane(16,8); di(p, kIOSurfacePlaneOffset, 16384); CFArrayAppendValue(a,p); CFRelease(p);
      CFMutableDictionaryRef p2 = plane(16,8); di(p2, kIOSurfacePlaneOffset, 32768); di(p2, kIOSurfacePlaneBase, 16384); CFArrayAppendValue(a,p2); CFRelease(p2);
      IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F89 N created=%d off0=%zu off1=%zu base0rel=%ld base1rel=%ld alloc=%zu\n", s != NULL,
           IOSurfaceGetOffsetOfPlane(s,0), IOSurfaceGetOffsetOfPlane(s,1),
           s ? (long)((char*)IOSurfaceGetBaseAddressOfPlane(s,0) - (char*)IOSurfaceGetBaseAddress(s)) : -1L,
           s ? (long)((char*)IOSurfaceGetBaseAddressOfPlane(s,1) - (char*)IOSurfaceGetBaseAddress(s)) : -1L,
           IOSurfaceGetAllocSize(s));
      if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceOffset, 16384);
      IOSurfaceRef s = mk(d);
      emit("F89 N plainoff created=%d alloc=%zu\n", s != NULL, IOSurfaceGetAllocSize(s));
      if (s) CFRelease(s); }
}
static void gO(void) {
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); IOSurfaceRef s = mk(d);
      emit("F89 O wonly created=%d planes=%zu alloc=%zu w=%zu h=%zu\n", s != NULL, IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s), IOSurfaceGetWidth(s), IOSurfaceGetHeight(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceHeight, 8); IOSurfaceRef s = mk(d);
      emit("F89 O honly created=%d planes=%zu alloc=%zu\n", s != NULL, IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceBytesPerRow, 64); IOSurfaceRef s = mk(d);
      emit("F89 O bpronly created=%d planes=%zu alloc=%zu bpr=%zu\n", s != NULL, IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s), IOSurfaceGetBytesPerRow(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); IOSurfaceRef s = mk(d);
      emit("F89 O empty created=%d planes=%zu alloc=%zu\n", s != NULL, IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceAllocSize, 32768); di(d, kIOSurfaceWidth, 16); IOSurfaceRef s = mk(d);
      emit("F89 O allocw created=%d planes=%zu alloc=%zu w=%zu h=%zu\n", s != NULL, IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s), IOSurfaceGetWidth(s), IOSurfaceGetHeight(s)); if (s) CFRelease(s); }
}
static void gL(void) {
    IOSurfaceRef s = base16();
    xpc_object_t o = IOSurfaceCreateXPCObject(s);
    { IOSurfaceRef lr = o ? IOSurfaceLookupFromXPCObject(o) : NULL;
      emit("F89 L objnz=%d lookupid=%d\n", o != NULL, lr && IOSurfaceGetID(lr) == IOSurfaceGetID(s));
      if (lr) CFRelease(lr); }
    if (o) xpc_release(o);
    emit("F89 L nullobj=%d\n", IOSurfaceCreateXPCObject(NULL) != NULL);
    xpc_object_t str = xpc_string_create("x"); emit("F89 L lookupstr=%d\n", IOSurfaceLookupFromXPCObject(str) != NULL); xpc_release(str);
    xpc_object_t arrx = xpc_array_create(NULL, 0); emit("F89 L lookuparr=%d\n", IOSurfaceLookupFromXPCObject(arrx) != NULL); xpc_release(arrx);
    xpc_object_t nul = xpc_null_create(); emit("F89 L lookupnullobj=%d\n", IOSurfaceLookupFromXPCObject(nul) != NULL); xpc_release(nul);
    emit("F89 L lookupNULL=%d\n", IOSurfaceLookupFromXPCObject(NULL) != NULL);
    if (s) CFRelease(s);
}
extern kern_return_t IOSurfaceGetYCbCrMatrix(IOSurfaceRef b, uint64_t *o);
extern kern_return_t IOSurfaceSetYCbCrMatrix(IOSurfaceRef b, uint64_t v);
static void gB2(void) {
    IOSurfaceRef s = base16();
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    emit("F89 B2 lookup tracesame=%d regsame=%d\n", w && IOSurfaceGetTraceID(w) == IOSurfaceGetTraceID(s), w && IOSurfaceGetRegistryID(w) == IOSurfaceGetRegistryID(s));
    if (w) CFRelease(w);
    mach_port_t p = IOSurfaceCreateMachPort(s);
    IOSurfaceRef mp = p ? IOSurfaceLookupFromMachPort(p) : NULL;
    emit("F89 B2 machport tracesame=%d\n", mp && IOSurfaceGetTraceID(mp) == IOSurfaceGetTraceID(s));
    if (mp) CFRelease(mp);
    xpc_object_t o = IOSurfaceCreateXPCObject(s);
    IOSurfaceRef xp = o ? IOSurfaceLookupFromXPCObject(o) : NULL;
    emit("F89 B2 xpc tracesame=%d\n", xp && IOSurfaceGetTraceID(xp) == IOSurfaceGetTraceID(s));
    if (xp) CFRelease(xp); if (o) xpc_release(o);
    if (p) mach_port_deallocate(mach_task_self(), p);
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceAllocSize, 32768); IOSurfaceRef dm = mk(d);
      emit("F89 B2 dimless tracen=%d traceeqid=%d regnz=%d\n", dm && IOSurfaceGetTraceID(dm) != 0, dm && IOSurfaceGetTraceID(dm) == IOSurfaceGetID(dm), dm && IOSurfaceGetRegistryID(dm) != 0);
      if (dm) CFRelease(dm); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); db(d, CFSTR("IOSurfaceIsGlobal"), 1);
      IOSurfaceRef g = mk(d); emit("F89 B2 global regnz=%d tracen=%d\n", g && IOSurfaceGetRegistryID(g) != 0, g && IOSurfaceGetTraceID(g) != 0); if (g) CFRelease(g); }
    if (s) CFRelease(s);
}
static void mkv(CFMutableDictionaryRef d, CFStringRef k, long long v) { di(d, k, v); }
static void gJ2(void) {
    struct { const char *tag; CFStringRef key; long long v; } cs[] = {
        {"ew2p32p2", kIOSurfaceElementWidth, 4294967298LL}, {"eh2p32p2", kIOSurfaceElementHeight, 4294967298LL},
        {"bprneg1", kIOSurfaceBytesPerRow, -1}, {"allocneg1", kIOSurfaceAllocSize, -1},
        {"offneg1", kIOSurfaceOffset, -1}, {"bpeneg1", kIOSurfaceBytesPerElement, -1},
    };
    for (unsigned i = 0; i < sizeof(cs)/sizeof(cs[0]); i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); mkv(d, cs[i].key, cs[i].v);
        if (cs[i].key == kIOSurfaceBytesPerElement) { /* value already set */ }
        IOSurfaceRef s = mk(d);
        emit("F89 J2 %s created=%d ew=%zu eh=%zu bpr=%zu alloc=%zu\n", cs[i].tag, s != NULL, IOSurfaceGetElementWidth(s), IOSurfaceGetElementHeight(s), IOSurfaceGetBytesPerRow(s), IOSurfaceGetAllocSize(s));
        if (s) CFRelease(s);
    }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8); di(pp, kIOSurfacePlaneBytesPerRow, -1); CFArrayAppendValue(a,pp); CFRelease(pp);
      IOSurfaceRef s = withPlanes(a); CFRelease(a); emit("F89 J2 pbprneg1 created=%d\n", s != NULL); if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8); di(pp, kIOSurfacePlaneOffset, -1); CFArrayAppendValue(a,pp); CFRelease(pp);
      IOSurfaceRef s = withPlanes(a); CFRelease(a); emit("F89 J2 poffneg1 created=%d\n", s != NULL); if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8); di(pp, kIOSurfacePlaneSize, -1); CFArrayAppendValue(a,pp); CFRelease(pp);
      IOSurfaceRef s = withPlanes(a); CFRelease(a); emit("F89 J2 pszneg1 created=%d\n", s != NULL); if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8); di(pp, kIOSurfacePlaneElementWidth, 4294967298LL); CFArrayAppendValue(a,pp); CFRelease(pp);
      IOSurfaceRef s = withPlanes(a); CFRelease(a); emit("F89 J2 pewhuge created=%d pew=%zu\n", s != NULL, IOSurfaceGetElementWidthOfPlane(s,0)); if (s) CFRelease(s); }
    { long long ev[] = {255, 256};
      for (unsigned i = 0; i < 2; i++) {
          CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8); di(pp, kIOSurfacePlaneElementWidth, ev[i]); CFArrayAppendValue(a,pp); CFRelease(pp);
          IOSurfaceRef s = withPlanes(a); CFRelease(a); emit("F89 J2 pew%lld created=%d pew=%zu\n", ev[i], s != NULL, IOSurfaceGetElementWidthOfPlane(s,0)); if (s) CFRelease(s);
          CFMutableArrayRef a2 = arr(); CFMutableDictionaryRef pp2 = plane(16,8); di(pp2, kIOSurfacePlaneElementHeight, ev[i]); CFArrayAppendValue(a2,pp2); CFRelease(pp2);
          IOSurfaceRef s2 = withPlanes(a2); CFRelease(a2); emit("F89 J2 peh%lld created=%d peh=%zu\n", ev[i], s2 != NULL, IOSurfaceGetElementHeightOfPlane(s2,0)); if (s2) CFRelease(s2);
      } }
    { long long ev[] = {255, 256};
      for (unsigned i = 0; i < 2; i++) {
          CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceElementWidth, ev[i]);
          IOSurfaceRef s = mk(d); emit("F89 J2 ew%lld created=%d ew=%zu\n", ev[i], s != NULL, IOSurfaceGetElementWidth(s)); if (s) CFRelease(s);
          CFMutableDictionaryRef d2 = nd(); di(d2, kIOSurfaceWidth, 16); di(d2, kIOSurfaceHeight, 8); di(d2, kIOSurfaceBytesPerElement, 4); di(d2, kIOSurfaceElementHeight, ev[i]);
          IOSurfaceRef s2 = mk(d2); emit("F89 J2 eh%lld created=%d eh=%zu\n", ev[i], s2 != NULL, IOSurfaceGetElementHeight(s2)); if (s2) CFRelease(s2);
      } }
}
static void ystate(IOSurfaceRef s, const char *tag) {
    uint64_t m = 777; kern_return_t k = IOSurfaceGetYCbCrMatrix(s, &m);
    CFTypeRef v = IOSurfaceCopyValue(s, CFSTR("IOSurfaceYCbCrMatrix"));
    char buf[64] = "-"; if (v && CFGetTypeID(v) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8);
    emit("F89 Y %s kr=%x get=%llu copyhas=%d isstr=%d str=[%s]\n", tag, k, (unsigned long long)m, v != NULL, v && CFGetTypeID(v) == CFStringGetTypeID(), buf);
    if (v) CFRelease(v);
}
static void gY(void) {
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, CFSTR("IOSurfaceYCbCrMatrix"), 300);
      IOSurfaceRef s = mk(d); emit("F89 Y create300 created=%d\n", s != NULL); if (s) { ystate(s, "create300"); CFRelease(s); } }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); ds(d, CFSTR("IOSurfaceYCbCrMatrix"), "Identity");
      IOSurfaceRef s = mk(d); emit("F89 Y createstr created=%d\n", s != NULL); if (s) { ystate(s, "createstr"); CFRelease(s); } }
    { uint64_t vs[] = {0, 1, 2, 6, 7, 9, 11, 12, 14, 44, 255, 256};
      for (unsigned i = 0; i < sizeof(vs)/sizeof(vs[0]); i++) {
          IOSurfaceRef s = base16(); IOSurfaceSetYCbCrMatrix(s, vs[i]);
          char tag[32]; snprintf(tag, sizeof(tag), "set%llu", (unsigned long long)vs[i]); ystate(s, tag);
          if (s) CFRelease(s);
      } }
    { IOSurfaceRef s = base16(); IOSurfaceSetYCbCrMatrix(s, 300); ystate(s, "seq300");
      long long nine = 9; CFNumberRef n9 = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &nine);
      IOSurfaceSetValue(s, CFSTR("IOSurfaceYCbCrMatrix"), n9); if (n9) CFRelease(n9);
      ystate(s, "seq300-setvalue9");
      { CFMutableDictionaryRef d = nd(); long long six = 6; CFNumberRef n6 = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &six); CFDictionarySetValue(d, CFSTR("IOSurfaceYCbCrMatrix"), n6); if (n6) CFRelease(n6); IOSurfaceSetValues(s, d); CFRelease(d); }
      ystate(s, "seq300-setvalues6");
      CFDictionaryRef all = IOSurfaceCopyAllValues(s);
      emit("F89 Y allhas=%d count=%ld\n", all && CFDictionaryContainsKey(all, CFSTR("IOSurfaceYCbCrMatrix")), all ? CFDictionaryGetCount(all) : -1L);
      if (all) CFRelease(all);
      IOSurfaceRemoveValue(s, CFSTR("IOSurfaceYCbCrMatrix"));
      ystate(s, "seq-removed");
      IOSurfaceSetYCbCrMatrix(s, 44); IOSurfaceSetYCbCrMatrix(s, 0);
      ystate(s, "seq44then0");
      if (s) CFRelease(s); }
}
extern CFTypeID IOSurfaceNotifierGetTypeID(void);
extern CFTypeID IOSurfaceSharedEventGetTypeID(void);
extern CFTypeID IOSurfaceWiringAssertionGetTypeID(void);
static void gT(void) {
    CFTypeID a = IOSurfaceSharedEventGetTypeID(), b = IOSurfaceWiringAssertionGetTypeID(), c = IOSurfaceNotifierGetTypeID(), d = IOSurfaceGetTypeID();
    emit("F89 T shared nz=%d stable=%d wiring nz=%d stable=%d notifier nz=%d stable=%d surface nz=%d stable=%d distinct=%d\n",
         a != 0, a == IOSurfaceSharedEventGetTypeID(), b != 0, b == IOSurfaceWiringAssertionGetTypeID(),
         c != 0, c == IOSurfaceNotifierGetTypeID(), d != 0, d == IOSurfaceGetTypeID(),
         a != b && a != c && a != d && b != c && b != d && c != d);
}
static void gE2(void) {
    CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8);
    di(pp, CFSTR("IOSurfacePlaneExtendedPixelsOnLeft"), 3); di(pp, CFSTR("IOSurfacePlaneExtendedPixelsOnRight"), 5);
    di(pp, CFSTR("IOSurfacePlaneExtendedPixelsOnTop"), 7); di(pp, CFSTR("IOSurfacePlaneExtendedPixelsOnBottom"), 11);
    CFArrayAppendValue(a,pp); CFRelease(pp);
    IOSurfaceRef s = withPlanes(a); CFRelease(a);
    uint32_t l = 91, r = 92, t = 93, b = 94;
    IOSurfaceGetExtendedPixelsOfPlane(s, 0, &l, &r, &t, &b);
    emit("F89 E2 created=%d extpix=%u,%u,%u,%u\n", s != NULL, l, r, t, b);
    l = 91; r = 92; t = 93; b = 94; IOSurfaceGetExtendedPixelsOfPlane(s, 99, &l, &r, &t, &b);
    emit("F89 E2 extpix99=%u,%u,%u,%u\n", l, r, t, b);
    if (s) CFRelease(s);
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8);
      di(d, CFSTR("IOSurfacePlaneExtendedPixelsOnLeft"), 3);
      IOSurfaceRef s2 = mk(d); l = 91; r = 92; t = 93; b = 94; IOSurfaceGetExtendedPixelsOfPlane(s2, 0, &l, &r, &t, &b);
      emit("F89 E2 toplevel created=%d extpix=%u,%u,%u,%u\n", s2 != NULL, l, r, t, b);
      if (s2) CFRelease(s2); }
}
static void gCOMP(void) {
    CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8);
    long long dep[3] = {8,16,32}; long long off[3] = {0,8,16};
    CFMutableArrayRef da = arr(); CFMutableArrayRef oa = arr(); CFMutableArrayRef na = arr(); CFMutableArrayRef ta = arr(); CFMutableArrayRef ra = arr();
    for (int i = 0; i < 3; i++) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &dep[i]); CFArrayAppendValue(da, n); CFRelease(n);
      CFNumberRef o = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &off[i]); CFArrayAppendValue(oa, o); CFRelease(o);
      long long one = i + 1; CFNumberRef nm = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &one); CFArrayAppendValue(na, nm); CFRelease(nm); CFArrayAppendValue(ta, nm); CFArrayAppendValue(ra, nm); CFRelease(nm); }
    CFDictionarySetValue(pp, kIOSurfacePlaneComponentBitDepths, da); CFDictionarySetValue(pp, kIOSurfacePlaneComponentBitOffsets, oa);
    CFDictionarySetValue(pp, kIOSurfacePlaneComponentNames, na); CFDictionarySetValue(pp, kIOSurfacePlaneComponentTypes, ta); CFDictionarySetValue(pp, kIOSurfacePlaneComponentRanges, ra);
    CFRelease(da); CFRelease(oa); CFRelease(na); CFRelease(ta); CFRelease(ra);
    CFArrayAppendValue(a, pp); CFRelease(pp);
    IOSurfaceRef s = withPlanes(a); CFRelease(a);
    emit("F89 COMP created=%d ncomp=%zu\n", s != NULL, IOSurfaceGetNumberOfComponentsOfPlane(s,0));
    for (size_t ci = 0; ci < 4; ci++)
        emit("F89 COMP c%zu name=%d type=%d range=%d depth=%zu off=%zu\n", ci,
             (int)IOSurfaceGetNameOfComponentOfPlane(s,0,ci), (int)IOSurfaceGetTypeOfComponentOfPlane(s,0,ci), (int)IOSurfaceGetRangeOfComponentOfPlane(s,0,ci),
             IOSurfaceGetBitDepthOfComponentOfPlane(s,0,ci), IOSurfaceGetBitOffsetOfComponentOfPlane(s,0,ci));
    emit("F89 COMP plane99 ncomp=%zu name=%d depth=%zu\n", IOSurfaceGetNumberOfComponentsOfPlane(s,99), (int)IOSurfaceGetNameOfComponentOfPlane(s,99,0), IOSurfaceGetBitDepthOfComponentOfPlane(s,99,0));
    if (s) CFRelease(s);
    { CFMutableArrayRef a2 = arr(); CFMutableDictionaryRef p2 = plane(16,8);
      long long big = 4294967301LL; long long neg = -1;
      CFMutableArrayRef da2 = arr(); CFNumberRef bn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &big); CFArrayAppendValue(da2, bn); CFRelease(bn);
      CFNumberRef nn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &neg); CFArrayAppendValue(da2, nn); CFRelease(nn);
      CFArrayAppendValue(da2, CFSTR("str"));
      CFDictionarySetValue(p2, kIOSurfacePlaneComponentBitDepths, da2); CFRelease(da2);
      CFArrayAppendValue(a2, p2); CFRelease(p2);
      IOSurfaceRef s2 = withPlanes(a2); CFRelease(a2);
      emit("F89 COMP2 created=%d n=%zu d0=%zu d1=%zu d2=%zu\n", s2 != NULL, IOSurfaceGetNumberOfComponentsOfPlane(s2,0),
           IOSurfaceGetBitDepthOfComponentOfPlane(s2,0,0), IOSurfaceGetBitDepthOfComponentOfPlane(s2,0,1), IOSurfaceGetBitDepthOfComponentOfPlane(s2,0,2));
      if (s2) CFRelease(s2); }
}
static void depthvariant(const char *tag, CFTypeRef entry) {
    CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8);
    CFMutableArrayRef da = arr(); CFArrayAppendValue(da, entry);
    CFDictionarySetValue(pp, kIOSurfacePlaneComponentBitDepths, da); CFRelease(da);
    CFArrayAppendValue(a, pp); CFRelease(pp);
    IOSurfaceRef s = withPlanes(a); CFRelease(a);
    emit("F89 COMPv %s created=%d n=%zu d0=%zu\n", tag, s != NULL, IOSurfaceGetNumberOfComponentsOfPlane(s,0), IOSurfaceGetBitDepthOfComponentOfPlane(s,0,0));
    if (s) CFRelease(s);
}
static void gCOMPv(void) {
    struct { const char *tag; long long v; } cs[] = {{"d255",255},{"d256",256},{"dneg",-1},{"dbig",4294967301LL},{"dzero",0}};
    for (unsigned i = 0; i < sizeof(cs)/sizeof(cs[0]); i++) {
        CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &cs[i].v);
        depthvariant(cs[i].tag, n); if (n) CFRelease(n);
    }
    depthvariant("dstr", CFSTR("str"));
    depthvariant("dbool", kCFBooleanTrue);
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef pp = plane(16,8);
      CFMutableArrayRef na = arr(); long long big = 4294967301LL; CFNumberRef bn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &big); CFArrayAppendValue(na, bn); CFRelease(bn);
      CFDictionarySetValue(pp, kIOSurfacePlaneComponentNames, na); CFRelease(na);
      CFArrayAppendValue(a, pp); CFRelease(pp);
      IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F89 COMPv namesbig created=%d\n", s != NULL);
      if (s) CFRelease(s); }
}
static const char *exname(id e) {
    id n2 = [e name];
    id d2 = [n2 description];
    return (const char *)[d2 UTF8String];
}
static void gP(void) {
    Class cls = objc_getClass("IOSurface");
    emit("F89 P class=%d\n", cls != nil);
    @try { id o = [[cls alloc] initWithProperties:nil]; emit("F89 P initnil obj=%d\n", o != nil); [o release]; }
    @catch (id e) { emit("F89 P initnil exc=%s\n", exname(e)); }
    @try { CFMutableDictionaryRef empty = nd(); id o = [[cls alloc] initWithProperties:(NSDictionary *)empty]; CFRelease(empty); emit("F89 P initempty obj=%d\n", o != nil); [o release]; }
    @catch (id e) { emit("F89 P initempty exc=%s\n", exname(e)); }
    CFMutableDictionaryRef pd = nd(); di(pd, kIOSurfaceWidth, 16); di(pd, kIOSurfaceHeight, 8); di(pd, kIOSurfaceBytesPerElement, 4);
    id o = [[cls alloc] initWithProperties:(NSDictionary *)pd]; CFRelease(pd);
    emit("F89 P initprops obj=%d w=%ld h=%ld alloc=%ld\n", o != nil, o ? (long)[o width] : -1L, o ? (long)[o height] : -1L, o ? (long)[o allocationSize] : -1L);
    if (o) {
        @try { [o setAttachment:(id)CFSTR("v") forKey:(NSString *)CFSTR("k1")]; emit("F89 P attach=%d\n", [[o attachmentForKey:(NSString *)CFSTR("k1")] isEqual:(id)CFSTR("v")]); }
        @catch (id e) { emit("F89 P attach exc=%s\n", exname(e)); }
        @try { [o setAttachment:nil forKey:(NSString *)CFSTR("k1")]; emit("F89 P attachnil-stays=%d\n", [[o attachmentForKey:(NSString *)CFSTR("k1")] isEqual:(id)CFSTR("v")]); }
        @catch (id e) { emit("F89 P attachnil exc=%s\n", exname(e)); }
        @try { [o setAttachment:(id)CFSTR("v") forKey:nil]; emit("F89 P attachnilkey ok\n"); }
        @catch (id e) { emit("F89 P attachnilkey exc=%s\n", exname(e)); }
        @try { id v = [o attachmentForKey:nil]; emit("F89 P getnilkey=%d\n", v == nil); }
        @catch (id e) { emit("F89 P getnilkey exc=%s\n", exname(e)); }
        @try { id all = [o allAttachments]; emit("F89 P allcount=%lu\n", (unsigned long)[all count]); id mc = [all mutableCopy]; [mc setObject:(id)CFSTR("x") forKey:(NSString *)CFSTR("injected")]; [mc release]; emit("F89 P allcopy=%d\n", [o attachmentForKey:(NSString *)CFSTR("injected")] == nil); }
        @catch (id e) { emit("F89 P all exc=%s\n", exname(e)); }
        @try { [o setAllAttachments:nil]; emit("F89 P setallnil count=%lu\n", (unsigned long)[[o allAttachments] count]); }
        @catch (id e) { emit("F89 P setallnil exc=%s\n", exname(e)); }
        @try { id fd = [o formattedDescription:1]; const char *s = fd ? (const char *)[fd UTF8String] : ""; emit("F89 P fmtdesc1 width=%d has16=%d\n", strstr(s,"width") != NULL, strstr(s,"16") != NULL); }
        @catch (id e) { emit("F89 P fmtdesc1 exc=%s\n", exname(e)); }
        @try { [o setTimestamp:12345 atIndex:0]; emit("F89 P ts=%llu\n", (unsigned long long)[o timestampAtIndex:0]); }
        @catch (id e) { emit("F89 P ts exc=%s\n", exname(e)); }
        @try { uint32_t seed = 0; long k = (long)[o lockWithOptions:0 seed:&seed]; long k2 = (long)[o unlockWithOptions:0 seed:&seed]; emit("F89 P lock kr=%lx,%lx seed=%u\n", k, k2, seed); }
        @catch (id e) { emit("F89 P lock exc=%s\n", exname(e)); }
        [o release];
    }
}
int main(int argc, char **argv) {
    @autoreleasepool {
        const char *g = argc > 1 ? argv[1] : "ALL";
        if (!strcmp(g,"A")||!strcmp(g,"ALL")) gA();
        if (!strcmp(g,"B")||!strcmp(g,"ALL")) gB();
        if (!strcmp(g,"C")||!strcmp(g,"ALL")) gC();
        if (!strcmp(g,"D")||!strcmp(g,"ALL")) gD();
        if (!strcmp(g,"F")||!strcmp(g,"ALL")) gF();
        if (!strcmp(g,"G")||!strcmp(g,"ALL")) gG();
        if (!strcmp(g,"H")||!strcmp(g,"ALL")) gH();
        if (!strcmp(g,"J")||!strcmp(g,"ALL")) gJ();
        if (!strcmp(g,"K")||!strcmp(g,"ALL")) gK();
        if (!strcmp(g,"L")||!strcmp(g,"ALL")) gL();
        if (!strcmp(g,"M")||!strcmp(g,"ALL")) gM();
        if (!strcmp(g,"N")||!strcmp(g,"ALL")) gN();
        if (!strcmp(g,"O")||!strcmp(g,"ALL")) gO();
        if (!strcmp(g,"B2")||!strcmp(g,"ALL")) gB2();
        if (!strcmp(g,"J2")||!strcmp(g,"ALL")) gJ2();
        if (!strcmp(g,"Y")||!strcmp(g,"ALL")) gY();
        if (!strcmp(g,"T")||!strcmp(g,"ALL")) gT();
        if (!strcmp(g,"E2")||!strcmp(g,"ALL")) gE2();
        if (!strcmp(g,"COMP")||!strcmp(g,"ALL")) gCOMP();
        if (!strcmp(g,"COMPv")||!strcmp(g,"ALL")) gCOMPv();
        if (!strcmp(g,"P")||!strcmp(g,"ALL")) gP();
    }
    return 0;
}
