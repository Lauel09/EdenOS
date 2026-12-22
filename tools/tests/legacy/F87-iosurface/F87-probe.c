/* SPDX-License-Identifier: MPL-2.0 */
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <objc/runtime.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <xpc/xpc.h>
extern kern_return_t IOSurfaceSetIndexedTimestamp(IOSurfaceRef, uint64_t, uint64_t);
extern uint64_t IOSurfaceGetIndexedTimestamp(IOSurfaceRef, uint64_t);
extern IOSurfaceID IOSurfaceGetParentID(IOSurfaceRef);
extern IOSurfaceRef IOSurfaceCreateChildSurface(IOSurfaceRef, CFDictionaryRef);
extern uint32_t IOSurfaceGetWiringAssertionCount(IOSurfaceRef);
extern void IOSurfaceGetExtendedPixelsOfPlane(IOSurfaceRef, size_t, uint32_t *, uint32_t *, uint32_t *, uint32_t *);
extern uint32_t IOSurfaceGetSeedOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);
extern xpc_object_t IOSurfaceCreateXPCObject(IOSurfaceRef);
extern IOSurfaceRef IOSurfaceLookupFromXPCObject(xpc_object_t);
extern void *IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(IOSurfaceRef, size_t, size_t);
extern size_t IOSurfaceGetSliceCount(IOSurfaceRef);
static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); fflush(stdout); }
static CFMutableDictionaryRef nd(void) { return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
static void di(CFMutableDictionaryRef d, CFStringRef k, long long v) { CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v); if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); } }
static void ds(CFMutableDictionaryRef d, CFStringRef k, const char *v) { CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8); if (s) { CFDictionarySetValue(d, k, s); CFRelease(s); } }
static IOSurfaceRef mk(CFMutableDictionaryRef d) { IOSurfaceRef s = IOSurfaceCreate(d); if (d) CFRelease(d); return s; }
static IOSurfaceRef base16(void) { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); return mk(d); }
static CFMutableDictionaryRef plane(long long w, long long h) { CFMutableDictionaryRef p = nd(); di(p, kIOSurfacePlaneWidth, w); di(p, kIOSurfacePlaneHeight, h); return p; }
static CFMutableArrayRef arr(void) { return CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks); }
static IOSurfaceRef withPlanes(CFMutableArrayRef planes) {
    CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes); return mk(d);
}
static IOSurfaceRef planeSurf(long long pw, long long ph, long long pbpe, long long pew, long long peh, long long psize) {
    CFMutableArrayRef a = arr(); CFMutableDictionaryRef p = plane(pw, ph);
    if (pbpe >= 0) di(p, kIOSurfacePlaneBytesPerElement, pbpe);
    if (pew >= 0) di(p, kIOSurfacePlaneElementWidth, pew);
    if (peh >= 0) di(p, kIOSurfacePlaneElementHeight, peh);
    if (psize >= 0) di(p, kIOSurfacePlaneSize, psize);
    CFArrayAppendValue(a, p); CFRelease(p);
    IOSurfaceRef s = withPlanes(a); CFRelease(a); return s;
}

static void gA(void) {
    emit("F87 A unk max=%zu align=%zu ap=%zu\n", IOSurfaceGetPropertyMaximum(CFSTR("NoSuchKeyXYZ")), IOSurfaceGetPropertyAlignment(CFSTR("NoSuchKeyXYZ")), IOSurfaceAlignProperty(CFSTR("NoSuchKeyXYZ"), 0x1234));
    emit("F87 A case max=%zu align=%zu\n", IOSurfaceGetPropertyMaximum(CFSTR("iosurfacewidth")), IOSurfaceGetPropertyAlignment(CFSTR("IOSURFACEBYTESPERROW")));
    size_t vals[] = {0, 1, 127, 128, 129, 32769, (size_t)0x7FFFFFFF, (size_t)0x80000000ULL, (size_t)0xFFFFFFFFULL, ((size_t)1 << 32), ((size_t)1 << 32) + 1, ((size_t)1 << 40), SIZE_MAX};
    for (unsigned i = 0; i < sizeof(vals) / sizeof(vals[0]); i++)
        emit("F87 A align%zu bpr=%zu off=%zu unk=%zu\n", vals[i], IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, vals[i]), IOSurfaceAlignProperty(kIOSurfaceOffset, vals[i]), IOSurfaceAlignProperty(CFSTR("NoSuchKeyXYZ"), vals[i]));
    emit("F87 A maxw=%zu maxpw=%zu maxh=%zu maxbpr=%zu maxoff=%zu maxbpe=%zu maxpbpe=%zu maxpsize=%zu\n",
         IOSurfaceGetPropertyMaximum(kIOSurfaceWidth), IOSurfaceGetPropertyMaximum(kIOSurfacePlaneWidth),
         IOSurfaceGetPropertyMaximum(kIOSurfaceHeight), IOSurfaceGetPropertyMaximum(kIOSurfaceBytesPerRow),
         IOSurfaceGetPropertyMaximum(kIOSurfaceOffset), IOSurfaceGetPropertyMaximum(kIOSurfaceBytesPerElement),
         IOSurfaceGetPropertyMaximum(kIOSurfacePlaneBytesPerElement), IOSurfaceGetPropertyMaximum(kIOSurfacePlaneSize));
}
static IOSurfaceRef bcase(long long ew, long long eh, long long w, long long h, long long bpe, long long off) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, w); di(d, kIOSurfaceHeight, h); di(d, kIOSurfaceBytesPerElement, bpe);
    di(d, kIOSurfaceElementWidth, ew); di(d, kIOSurfaceElementHeight, eh);
    if (off) di(d, kIOSurfaceOffset, off);
    return mk(d);
}
static void gB(void) {
    struct { const char *tag; long long ew, eh, w, h, bpe, off; } cases[] = {
        {"ew2w7",2,1,7,4,2,0},{"ewgtw",8,1,3,4,2,0},{"eh2h7",1,2,16,7,4,0},{"eh3h7",1,3,16,7,4,0},
        {"off8192",1,1,16,8,4,8192},{"off16k",1,1,16,8,4,16384},{"off1",1,1,16,8,4,1},
        {"ew2eh2",2,2,7,7,4,0},{"bpe0w",1,1,16,8,0,0},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        IOSurfaceRef s = bcase(cases[i].ew, cases[i].eh, cases[i].w, cases[i].h, cases[i].bpe, cases[i].off);
        emit("F87 B %s created=%d bpr=%zu alloc=%zu ew=%zu eh=%zu\n", cases[i].tag, s != NULL,
             IOSurfaceGetBytesPerRow(s), IOSurfaceGetAllocSize(s), IOSurfaceGetElementWidth(s), IOSurfaceGetElementHeight(s));
        if (s) CFRelease(s);
    }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceBytesPerRow, 64); IOSurfaceRef s = mk(d);
      emit("F87 B bpr64 created=%d bpr=%zu alloc=%zu\n", s != NULL, IOSurfaceGetBytesPerRow(s), IOSurfaceGetAllocSize(s)); if (s) CFRelease(s); }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceBytesPerRow, 63); IOSurfaceRef s = mk(d);
      emit("F87 B bpr63 created=%d bpr=%zu\n", s != NULL, IOSurfaceGetBytesPerRow(s)); if (s) CFRelease(s); }
    long long allocs[] = {959, 960};
    for (unsigned i = 0; i < 2; i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceAllocSize, allocs[i]);
        IOSurfaceRef s = mk(d);
        emit("F87 B alloc%lld created=%d alloc=%zu\n", allocs[i], s != NULL, IOSurfaceGetAllocSize(s));
        if (s) CFRelease(s);
    }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 105472); IOSurfaceRef s = mk(d);
      emit("F87 B bpehuge created=%d bpr=%zu alloc=%zu\n", s != NULL, IOSurfaceGetBytesPerRow(s), IOSurfaceGetAllocSize(s)); if (s) CFRelease(s); }
    long long ehallocs[] = {447, 448, 831, 832};
    for (unsigned i = 0; i < 4; i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 7); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceElementHeight, 2); di(d, kIOSurfaceAllocSize, ehallocs[i]);
        IOSurfaceRef s = mk(d);
        emit("F87 B ehalloc%lld created=%d alloc=%zu\n", ehallocs[i], s != NULL, IOSurfaceGetAllocSize(s));
        if (s) CFRelease(s);
    }
    long long ewallocs[] = {391, 392};
    for (unsigned i = 0; i < 2; i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 7); di(d, kIOSurfaceHeight, 4); di(d, kIOSurfaceBytesPerElement, 2); di(d, kIOSurfaceElementWidth, 2); di(d, kIOSurfaceAllocSize, ewallocs[i]);
        IOSurfaceRef s = mk(d);
        emit("F87 B ewalloc%lld created=%d\n", ewallocs[i], s != NULL);
        if (s) CFRelease(s);
    }
    long long ewehs[] = {399, 400};
    for (unsigned i = 0; i < 2; i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 7); di(d, kIOSurfaceHeight, 7); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceElementWidth, 2); di(d, kIOSurfaceElementHeight, 2); di(d, kIOSurfaceAllocSize, ewehs[i]);
        IOSurfaceRef s = mk(d);
        emit("F87 B ewehall%lld created=%d\n", ewehs[i], s != NULL);
        if (s) CFRelease(s);
    }
    long long offallocs[] = {9151, 9152};
    for (unsigned i = 0; i < 2; i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceOffset, 8192); di(d, kIOSurfaceAllocSize, offallocs[i]);
        IOSurfaceRef s = mk(d);
        emit("F87 B offalloc%lld created=%d alloc=%zu\n", offallocs[i], s != NULL, IOSurfaceGetAllocSize(s));
        if (s) CFRelease(s);
    }
    long long offehs[] = {8639, 8640};
    for (unsigned i = 0; i < 2; i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 7); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceElementHeight, 2); di(d, kIOSurfaceOffset, 8192); di(d, kIOSurfaceAllocSize, offehs[i]);
        IOSurfaceRef s = mk(d);
        emit("F87 B offehalloc%lld created=%d\n", offehs[i], s != NULL);
        if (s) CFRelease(s);
    }
    long long b64s[] = {511, 512};
    for (unsigned i = 0; i < 2; i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceBytesPerRow, 64); di(d, kIOSurfaceAllocSize, b64s[i]);
        IOSurfaceRef s = mk(d);
        emit("F87 B bpr64alloc%lld created=%d bpr=%zu\n", b64s[i], s != NULL, IOSurfaceGetBytesPerRow(s));
        if (s) CFRelease(s);
    }
    long long bpes[] = {5, 100, 2048, 32768, 65535, 65536};
    for (unsigned i = 0; i < 6; i++) {
        CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, bpes[i]);
        IOSurfaceRef s = mk(d);
        emit("F87 B bpe%lld created=%d bpr=%zu alloc=%zu\n", bpes[i], s != NULL, IOSurfaceGetBytesPerRow(s), IOSurfaceGetAllocSize(s));
        if (s) CFRelease(s);
    }
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 1048576); di(d, kIOSurfaceHeight, 2); di(d, kIOSurfaceBytesPerElement, 1); IOSurfaceRef s = mk(d);
      emit("F87 B w1m created=%d bpr=%zu alloc=%zu\n", s != NULL, IOSurfaceGetBytesPerRow(s), IOSurfaceGetAllocSize(s)); if (s) CFRelease(s); }
    /* child alloc fit counts element rows (parent alloc 960) */
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); di(d, kIOSurfaceBytesPerElement, 4); di(d, kIOSurfaceAllocSize, 960); IOSurfaceRef par = mk(d);
      long long chs[] = {16, 17};
      for (unsigned i = 0; i < 2; i++) { CFMutableDictionaryRef cd = nd(); di(cd, kIOSurfaceWidth, 16); di(cd, kIOSurfaceHeight, chs[i]); di(cd, kIOSurfaceBytesPerElement, 4); di(cd, kIOSurfaceElementHeight, 2); IOSurfaceRef ch = IOSurfaceCreateChildSurface(par, cd); CFRelease(cd);
        emit("F87 B childefit h=%lld created=%d\n", chs[i], ch != NULL); if (ch) CFRelease(ch); }
      if (par) CFRelease(par); }
}
static void gC(void) {
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef p = plane(16, 8); di(p, kIOSurfacePlaneSize, 999999); CFArrayAppendValue(a, p); CFRelease(p);
      IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F87 C psizebig created=%d alloc=%zu psize=%zu p1off=%zu\n", s != NULL, IOSurfaceGetAllocSize(s), IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetOffsetOfPlane(s, 1));
      if (s) CFRelease(s); }
    { IOSurfaceRef s = planeSurf(16, 8, -1, -1, -1, 100);
      emit("F87 C psize100 created=%d alloc=%zu psize=%zu\n", s != NULL, IOSurfaceGetAllocSize(s), IOSurfaceGetSizeOfPlane(s, 0)); if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFArrayAppendValue(a, plane(16, 8)); CFMutableDictionaryRef p2 = plane(16, 8); di(p2, kIOSurfacePlaneOffset, 100); CFArrayAppendValue(a, p2); CFRelease(p2);
      IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F87 C overlap created=%d off1=%zu\n", s != NULL, IOSurfaceGetOffsetOfPlane(s, 1)); if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFArrayAppendValue(a, plane(16, 8)); CFMutableDictionaryRef p2 = plane(16, 8); di(p2, kIOSurfacePlaneOffset, 65536); CFArrayAppendValue(a, p2); CFRelease(p2);
      IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F87 C gap created=%d off1=%zu alloc=%zu base1rel=%ld\n", s != NULL, IOSurfaceGetOffsetOfPlane(s, 1), IOSurfaceGetAllocSize(s),
           s ? (long)((char *)IOSurfaceGetBaseAddressOfPlane(s, 1) - (char *)IOSurfaceGetBaseAddress(s)) : -1L);
      if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef p = nd(); CFArrayAppendValue(a, p); CFRelease(p);
      IOSurfaceRef s = withPlanes(a); CFRelease(a); emit("F87 C emptydict created=%d\n", s != NULL); if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFArrayAppendValue(a, kCFNull);
      IOSurfaceRef s = withPlanes(a); CFRelease(a); emit("F87 C nullentry created=%d\n", s != NULL); if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef p = plane(16, 8); di(p, kIOSurfacePlaneOffset, 16384); di(p, kIOSurfacePlaneBase, 0); CFArrayAppendValue(a, p); CFRelease(p);
      IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F87 C base0off16k created=%d off0=%zu\n", s != NULL, IOSurfaceGetOffsetOfPlane(s, 0));
      if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef p = plane(7, 4); di(p, kIOSurfacePlaneElementWidth, 2); di(p, kIOSurfacePlaneBytesPerElement, 2); CFArrayAppendValue(a, p); CFRelease(p);
      IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F87 C pew2 created=%d pbpr=%zu psize=%zu alloc=%zu\n", s != NULL, IOSurfaceGetBytesPerRowOfPlane(s, 0), IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetAllocSize(s));
      if (s) CFRelease(s); }
    long long psizes[] = {911, 912};
    for (unsigned i = 0; i < 2; i++) { IOSurfaceRef s = planeSurf(16, 8, -1, -1, -1, psizes[i]);
      emit("F87 C psize%lld created=%d psize=%zu alloc=%zu\n", psizes[i], s != NULL, IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetAllocSize(s)); if (s) CFRelease(s); }
    long long pp[] = {959, 960};
    for (unsigned i = 0; i < 2; i++) { IOSurfaceRef s = planeSurf(16, 8, 4, -1, -1, pp[i]);
      emit("F87 C psizepbpe4-%lld created=%d psize=%zu pbpe=%zu pbpr=%zu\n", pp[i], s != NULL, IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetBytesPerElementOfPlane(s, 0), IOSurfaceGetBytesPerRowOfPlane(s, 0)); if (s) CFRelease(s); }
    long long pehsizes[] = {447, 448};
    for (unsigned i = 0; i < 2; i++) { IOSurfaceRef s = planeSurf(16, 7, 4, -1, 2, pehsizes[i]);
      emit("F87 C peh%lld created=%d psize=%zu\n", pehsizes[i], s != NULL, IOSurfaceGetSizeOfPlane(s, 0)); if (s) CFRelease(s); }
    long long ppe[] = {399, 400};
    for (unsigned i = 0; i < 2; i++) { IOSurfaceRef s = planeSurf(7, 7, 4, 2, 2, ppe[i]);
      emit("F87 C pewe%lld created=%d psize=%zu pbpr=%zu\n", ppe[i], s != NULL, IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetBytesPerRowOfPlane(s, 0)); if (s) CFRelease(s); }
    { IOSurfaceRef s = planeSurf(16, 8, -1, -1, -1, -1);
      emit("F87 C pdef created=%d psize=%zu pbpr=%zu\n", s != NULL, IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetBytesPerRowOfPlane(s, 0)); if (s) CFRelease(s); }
    { IOSurfaceRef s = planeSurf(16, 7, 4, -1, 2, -1);
      emit("F87 C pdefpeh created=%d psize=%zu pbpr=%zu\n", s != NULL, IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetBytesPerRowOfPlane(s, 0)); if (s) CFRelease(s); }
    { IOSurfaceRef s = planeSurf(7, 7, 4, 2, 2, -1);
      emit("F87 C pdefpewe created=%d psize=%zu pbpr=%zu\n", s != NULL, IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetBytesPerRowOfPlane(s, 0)); if (s) CFRelease(s); }
    { IOSurfaceRef s = planeSurf(16, 8, 65536, -1, -1, -1);
      emit("F87 C pbpe65536 created=%d pbpr=%zu\n", s != NULL, IOSurfaceGetBytesPerRowOfPlane(s, 0)); if (s) CFRelease(s); }
    { CFMutableArrayRef a = arr(); CFMutableDictionaryRef p = plane(16, 8); di(p, kIOSurfacePlaneBitsPerElement, 524288); CFArrayAppendValue(a, p); CFRelease(p);
      IOSurfaceRef s = withPlanes(a); CFRelease(a);
      emit("F87 C pbits524288 created=%d pbpe=%zu\n", s != NULL, IOSurfaceGetBytesPerElementOfPlane(s, 0)); if (s) CFRelease(s); }
}
static void valState(IOSurfaceRef s, CFStringRef k, const char *tag) {
    CFTypeRef v = IOSurfaceCopyValue(s, k);
    long long num = -777; int isnum = v && CFGetTypeID(v) == CFNumberGetTypeID();
    if (isnum) CFNumberGetValue(v, kCFNumberLongLongType, &num);
    emit("F87 D %s has=%d isstr=%d isnum=%d num=%lld isbool=%d\n", tag, v != NULL,
         v && CFGetTypeID(v) == CFStringGetTypeID(), isnum, num, v && CFGetTypeID(v) == CFBooleanGetTypeID());
    if (v) CFRelease(v);
}
static void gD(void) {
    IOSurfaceRef s = base16();
    CFTypeRef v = IOSurfaceCopyValue(s, CFSTR("NoSuch"));
    emit("F87 D missing=%d\n", v == NULL);
    IOSurfaceSetValue(s, CFSTR("NumKey"), kCFNull);
    CFTypeRef v2 = IOSurfaceCopyValue(s, CFSTR("NumKey"));
    emit("F87 D setnull-obj has=%d isnull=%d\n", v2 != NULL, v2 == kCFNull);
    if (v2) CFRelease(v2);
    IOSurfaceSetValue(s, CFSTR("HorizontalDisparityAdjustment"), CFSTR("str"));
    valState(s, CFSTR("HorizontalDisparityAdjustment"), "hda-str");
    IOSurfaceSetValue(s, CFSTR("HorizontalDisparityAdjustment"), kCFBooleanTrue);
    valState(s, CFSTR("HorizontalDisparityAdjustment"), "hda-bool");
    { long long nine = 9; CFNumberRef n9 = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &nine);
      IOSurfaceSetValue(s, CFSTR("HorizontalDisparityAdjustment"), n9); CFRelease(n9); }
    valState(s, CFSTR("HorizontalDisparityAdjustment"), "hda-num9");
    IOSurfaceSetValue(s, CFSTR("HorizontalDisparityAdjustment"), NULL);
    valState(s, CFSTR("HorizontalDisparityAdjustment"), "hda-null");
    { long long nine = 9; CFNumberRef n9 = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &nine);
      IOSurfaceSetValue(s, kIOSurfaceName, n9); CFRelease(n9); }
    valState(s, kIOSurfaceName, "name-num");
    IOSurfaceSetValue(s, kIOSurfaceName, CFSTR("hello"));
    valState(s, kIOSurfaceName, "name-str");
    IOSurfaceSetValue(s, CFSTR("IOSurfaceWidth"), CFSTR("str"));
    valState(s, CFSTR("IOSurfaceWidth"), "width-str");
    IOSurfaceSetValue(s, CFSTR("CustomKey"), CFSTR("str"));
    valState(s, CFSTR("CustomKey"), "custom-str");
    { CFMutableDictionaryRef d = nd(); ds(d, CFSTR("HorizontalDisparityAdjustment"), "x"); ds(d, CFSTR("BulkK"), "y");
      IOSurfaceSetValues(s, d); CFRelease(d); }
    valState(s, CFSTR("HorizontalDisparityAdjustment"), "hda-setvalues-str");
    valState(s, CFSTR("BulkK"), "bulk-str");
    { CFMutableDictionaryRef d = nd(); ds(d, CFSTR("CreationProperties"), "x");
      IOSurfaceSetValues(s, d); CFRelease(d);
      CFTypeRef cp = IOSurfaceCopyValue(s, CFSTR("CreationProperties"));
      emit("F87 D setvalues-cp cpisdict=%d\n", cp != NULL && CFGetTypeID(cp) == CFDictionaryGetTypeID());
      if (cp) CFRelease(cp); }
    IOSurfaceSetValues(s, NULL);
    CFDictionaryRef all2 = IOSurfaceCopyAllValues(s);
    emit("F87 D setvaluesnull cnt=%ld\n", all2 ? CFDictionaryGetCount(all2) : -1L);
    if (all2) CFRelease(all2);
    if (s) CFRelease(s);
    /* creation-time HDA string is ignored */
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); ds(d, CFSTR("HorizontalDisparityAdjustment"), "str");
      IOSurfaceRef s2 = mk(d);
      emit("F87 D hdacreation created=%d\n", s2 != NULL);
      if (s2) { valState(s2, CFSTR("HorizontalDisparityAdjustment"), "hda-create-str"); CFRelease(s2); } }
}
static void gE(void) {
    IOSurfaceRef s = base16();
    uint32_t seed = 77;
    kern_return_t k;
    k = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &seed);
    emit("F87 E rdlock kr=%x seed=%u getseed=%u\n", k, seed, IOSurfaceGetSeed(s));
    seed = 77; k = IOSurfaceUnlock(s, 0, &seed);
    emit("F87 E unlockwr kr=%x seed=%u\n", k, seed);
    seed = 77; k = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &seed);
    emit("F87 E unlockrd kr=%x seed=%u\n", k, seed);
    k = IOSurfaceLock(s, 0, NULL);
    seed = 77; k = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &seed);
    emit("F87 E wr-then-unlockrd kr=%x seed=%u\n", k, seed);
    seed = 77; k = IOSurfaceUnlock(s, 0, &seed);
    emit("F87 E unlockwr2 kr=%x seed=%u getseed=%u\n", k, seed, IOSurfaceGetSeed(s));
    uint32_t old = 55;
    k = IOSurfaceSetPurgeable(s, 4, &old); emit("F87 E purge4 kr=%x old=%u\n", k, old);
    old = 55; k = IOSurfaceSetPurgeable(s, 0xFFFFFFFFu, &old); emit("F87 E purgehuge kr=%x old=%u\n", k, old);
    k = IOSurfaceSetPurgeable(s, 2, NULL); emit("F87 E purge2nullold kr=%x\n", k);
    old = 55; k = IOSurfaceSetPurgeable(s, 3, &old); emit("F87 E purgekeep kr=%x old=%u\n", k, old);
    seed = 77; k = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &seed);
    emit("F87 E lockrd-empty kr=%x seed=%u getseed=%u\n", k, seed, IOSurfaceGetSeed(s));
    seed = 77; k = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &seed);
    emit("F87 E unlockrd-empty kr=%x seed=%u\n", k, seed);
    if (s) CFRelease(s);
}
static void gF(void) {
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceAllocSize, 32768); IOSurfaceRef s = mk(d);
      emit("F87 F dimless created=%d planes=%zu w0=%zu h0=%zu bpe0=%zu bpr0=%zu psize0=%zu off0=%zu base0eq=%d\n", s != NULL,
           IOSurfaceGetPlaneCount(s), IOSurfaceGetWidthOfPlane(s, 0), IOSurfaceGetHeightOfPlane(s, 0),
           IOSurfaceGetBytesPerElementOfPlane(s, 0), IOSurfaceGetBytesPerRowOfPlane(s, 0),
           IOSurfaceGetSizeOfPlane(s, 0), IOSurfaceGetOffsetOfPlane(s, 0), IOSurfaceGetBaseAddressOfPlane(s, 0) == IOSurfaceGetBaseAddress(s));
      uint32_t l = 91, r = 92, t = 93, b = 94;
      IOSurfaceGetExtendedPixelsOfPlane(s, 0, &l, &r, &t, &b);
      emit("F87 F dimless-extpix=%u,%u,%u,%u\n", l, r, t, b);
      l = 91; r = 92; t = 93; b = 94;
      IOSurfaceGetExtendedPixelsOfPlane(s, 99, &l, &r, &t, &b);
      emit("F87 F dimless-extpix99=%u,%u,%u,%u\n", l, r, t, b);
      if (s) CFRelease(s); }
    IOSurfaceRef s = base16();
    uint32_t l = 91, r = 92, t = 93, b = 94;
    IOSurfaceGetExtendedPixelsOfPlane(s, 99, &l, &r, &t, &b);
    emit("F87 F plain-extpix99=%u,%u,%u,%u\n", l, r, t, b);
    l = 91; IOSurfaceGetExtendedPixelsOfPlane(s, 0, &l, NULL, NULL, NULL);
    emit("F87 F plain-extpix0nulls l=%u\n", l);
    emit("F87 F seedplane-null=%u seedplane99=%u seedplane0=%u\n", IOSurfaceGetSeedOfPlane(NULL, 0), IOSurfaceGetSeedOfPlane(s, 99), IOSurfaceGetSeedOfPlane(s, 0));
    for (uint64_t ix = 0; ix < 8; ix++) {
        kern_return_t kr = IOSurfaceSetIndexedTimestamp(s, ix, 100 + ix);
        emit("F87 F ts%llu krnz=%d get=%llu\n", (unsigned long long)ix, kr != 0, (unsigned long long)IOSurfaceGetIndexedTimestamp(s, ix));
    }
    { kern_return_t kr = IOSurfaceSetIndexedTimestamp(s, 0xFFFFFFFFFFFFFFFFULL, 1);
      emit("F87 F ts-huge krnz=%d get=%llu\n", kr != 0, (unsigned long long)IOSurfaceGetIndexedTimestamp(s, 0xFFFFFFFFFFFFFFFFULL)); }
    { uint64_t m = 123456; kern_return_t kr = (kern_return_t)-1;
      extern kern_return_t IOSurfaceGetYCbCrMatrix(IOSurfaceRef, uint64_t *);
      kr = IOSurfaceGetYCbCrMatrix(NULL, &m);
      emit("F87 F ycbcr-null kr=%x m=%llu\n", kr, (unsigned long long)m); }
    if (s) CFRelease(s);
}
static void gG(void) {
    IOSurfaceRef s = base16();
    IOSurfaceRef r0 = IOSurfaceLookupFromMachPort(MACH_PORT_NULL);
    IOSurfaceRef rt = IOSurfaceLookupFromMachPort(mach_task_self());
    mach_port_t rp = MACH_PORT_NULL; mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
    IOSurfaceRef rr = IOSurfaceLookupFromMachPort(rp);
    emit("F87 G null=%d task=%d recvonly=%d\n", r0 != NULL, rt != NULL, rr != NULL);
    if (rp != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), rp);
    mach_port_t p1 = IOSurfaceCreateMachPort(s);
    mach_port_t p2 = IOSurfaceCreateMachPort(s);
    IOSurfaceRef a = p1 ? IOSurfaceLookupFromMachPort(p1) : NULL;
    IOSurfaceRef b2 = p2 ? IOSurfaceLookupFromMachPort(p2) : NULL;
    emit("F87 G twoports distinct=%d sameid=%d,%d\n", p1 != p2, a && IOSurfaceGetID(a) == IOSurfaceGetID(s), b2 && IOSurfaceGetID(b2) == IOSurfaceGetID(s));
    emit("F87 G createport-null=%u\n", (unsigned)IOSurfaceCreateMachPort(NULL));
    if (p1 != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), p1);
    IOSurfaceRef c = p2 ? IOSurfaceLookupFromMachPort(p2) : NULL;
    emit("F87 G afterdrop1-otherstill=%d\n", c != NULL && IOSurfaceGetID(c) == IOSurfaceGetID(s));
    if (a) CFRelease(a); if (b2) CFRelease(b2); if (c) CFRelease(c);
    if (s) CFRelease(s);
}
static void gH(void) {
    typedef xpc_object_t (*mkfn)(mach_port_t);
    mkfn f = (mkfn)dlsym(RTLD_DEFAULT, "xpc_mach_send_create");
    emit("F87 H fn=%d\n", f != NULL);
    if (f) {
        xpc_object_t o = f(mach_task_self());
        emit("F87 H taskobj=%d lookup=%d\n", o != NULL, o ? IOSurfaceLookupFromXPCObject(o) != NULL : -1);
        if (o) xpc_release(o);
        xpc_object_t o2 = xpc_dictionary_create(NULL, NULL, 0);
        xpc_dictionary_set_uint64(o2, "IOSurfaceID", 1);
        emit("F87 H dictlookup=%d\n", IOSurfaceLookupFromXPCObject(o2) != NULL);
        xpc_release(o2);
        xpc_object_t o3 = f(MACH_PORT_NULL);
        emit("F87 H nullportobj=%d lookup=%d\n", o3 != NULL, o3 ? IOSurfaceLookupFromXPCObject(o3) != NULL : -1);
        if (o3) xpc_release(o3);
    }
}
static const char *exname(id e) {
    id n = [e name];
    id d = [n description];
    return (const char *)[d UTF8String];
}
static void gI(void) {
    IOSurfaceRef s = base16();
    id obj = (id)s;
    Class surfCls = objc_getClass("IOSurface");
    emit("F87 I class=%s iskind=%d\n", surfCls ? object_getClassName(obj) : "(nil)", surfCls && [obj isKindOfClass:surfCls]);
    @try { NSInteger w = (NSInteger)[obj widthOfPlaneAtIndex:0]; emit("F87 I plainplane0 w=%ld\n", (long)w); }
    @catch (id e) { emit("F87 I plainplane0 exc=%s\n", exname(e)); }
    @try { NSInteger w = (NSInteger)[obj widthOfPlaneAtIndex:5]; emit("F87 I plainplane5 w=%ld\n", (long)w); }
    @catch (id e) { emit("F87 I plainplane5 exc=%s\n", exname(e)); }
    @try { void *p = [obj baseAddressOfPlaneAtIndex:0]; emit("F87 I plainbase0eq=%d\n", p == [obj baseAddress]); }
    @catch (id e) { emit("F87 I plainbase0 exc=%s\n", exname(e)); }
    emit("F87 I wirecount0=%u\n", IOSurfaceGetWiringAssertionCount(s));
    emit("F87 I wirenull=%u\n", IOSurfaceGetWiringAssertionCount(NULL));
    id wa = [obj newWiringAssertion];
    emit("F87 I wireobj=%d class=%s count1=%u\n", wa != nil, wa ? (const char *)[[[wa class] description] UTF8String] : "?", IOSurfaceGetWiringAssertionCount(s));
    emit("F87 I wiretypeid-diff=%d\n", wa ? (CFGetTypeID((CFTypeRef)wa) != (CFTypeID)IOSurfaceGetTypeID()) : 0);
    [wa release];
    emit("F87 I wirecount2=%u\n", IOSurfaceGetWiringAssertionCount(s));
    id wa2 = [obj newWiringAssertion];
    id wa3 = [obj newWiringAssertion];
    emit("F87 I wirecount3=%u\n", IOSurfaceGetWiringAssertionCount(s));
    [wa2 release]; [wa3 release];
    emit("F87 I wirecount4=%u\n", IOSurfaceGetWiringAssertionCount(s));
    id bog = [[surfCls alloc] initWithSurfaceID:0x7FFFFFFF];
    emit("F87 I initbogus=%d\n", bog != nil);
    if (bog) [bog release];
    id bp = [[surfCls alloc] initWithMachPort:MACH_PORT_NULL];
    emit("F87 I initportnull=%d\n", bp != nil);
    if (bp) [bp release];
    id fd = [obj formattedDescription:0];
    const char *fds = fd ? (const char *)[fd UTF8String] : "";
    emit("F87 I fmtdesc haswidth=%d has16=%d\n", strstr(fds, "width") != NULL, strstr(fds, "16") != NULL);
    @try { id nd2 = [[surfCls alloc] initWithCoder:nil]; emit("F87 I decode obj=%d\n", nd2 != nil); if (nd2) [nd2 release]; }
    @catch (id e) { emit("F87 I decode exc=%s\n", exname(e)); }
    @try { [obj encodeWithCoder:nil]; emit("F87 I encode ok\n"); }
    @catch (id e) { emit("F87 I encode exc=%s\n", exname(e)); }
    if (s) CFRelease(s);
}
static void gJ(void) {
    IOSurfaceRef s = base16();
    IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
    emit("F87 J eq-self=%d eq-wrap=%d eq-str=%d eq-dict=%d hash-eq=%d\n",
         CFEqual(s, s), CFEqual(s, w), CFEqual(s, CFSTR("IOSurfaceWidth")), CFEqual(s, CFSTR("x")),
         CFHash(s) == CFHash(w));
    CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 32); di(d, kIOSurfaceHeight, 8);
    IOSurfaceRef s2 = mk(d);
    emit("F87 J eq-other=%d hash-other-diff=%d\n", CFEqual(s, s2), CFHash(s) != CFHash(s2));
    emit("F87 J typeid-eq=%d retain=%d\n", CFGetTypeID(s) == IOSurfaceGetTypeID(), (int)CFGetRetainCount(s) >= 1);
    if (s) CFRelease(s); if (w) CFRelease(w); if (s2) CFRelease(s2);
}
static void gK(void) {
    IOSurfaceRef s = base16();
    IOSurfaceRef wrap = IOSurfaceLookup(IOSurfaceGetID(s));
    { CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 8); di(d, kIOSurfaceHeight, 8);
      IOSurfaceRef ch = IOSurfaceCreateChildSurface(wrap, d); CFRelease(d);
      emit("F87 K childviawrap created=%d parentid-eq=%d distinct=%d\n", ch != NULL, IOSurfaceGetParentID(ch) == IOSurfaceGetID(s), ch != NULL && IOSurfaceGetID(ch) != IOSurfaceGetID(s));
      IOSurfaceRef lw = ch ? IOSurfaceLookup(IOSurfaceGetID(ch)) : NULL;
      emit("F87 K childlookup=%d parentid-eq=%d\n", lw != NULL, IOSurfaceGetParentID(lw) == IOSurfaceGetID(s));
      if (ch) CFRelease(ch); if (lw) CFRelease(lw); }
    { CFMutableArrayRef a = arr(); CFArrayAppendValue(a, plane(16, 8));
      CFMutableDictionaryRef d = nd(); di(d, kIOSurfaceWidth, 16); di(d, kIOSurfaceHeight, 8); CFDictionarySetValue(d, kIOSurfacePlaneInfo, a); CFRelease(a);
      IOSurfaceRef ch = IOSurfaceCreateChildSurface(s, d); CFRelease(d);
      emit("F87 K childplanes created=%d planes=%zu pw=%zu\n", ch != NULL, IOSurfaceGetPlaneCount(ch), IOSurfaceGetWidthOfPlane(ch, 0));
      if (ch) CFRelease(ch); }
    if (wrap) CFRelease(wrap);
    if (s) CFRelease(s);
}
static void gL(void) {
    CFMutableArrayRef a2 = arr(); CFMutableDictionaryRef p1 = plane(16, 8); CFMutableDictionaryRef p2 = plane(16, 8);
    CFArrayAppendValue(a2, p1); CFArrayAppendValue(a2, p2); CFRelease(p1); CFRelease(p2);
    IOSurfaceRef s = withPlanes(a2); CFRelease(a2);
    emit("F87 L created=%d slice0p1=%d slice1p0=%d slice0p2=%d\n", s != NULL,
         IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(s, 0, 1) == IOSurfaceGetBaseAddress(s),
         IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(s, 1, 0) != NULL,
         IOSurfaceGetBaseAddressOfCompressedTileDataRegionOfSliceAndPlane(s, 0, 2) != NULL);
    emit("F87 L slicecount=%zu\n", IOSurfaceGetSliceCount(s));
    if (s) CFRelease(s);
}
int main(int argc, char **argv) {
    @autoreleasepool {
        const char *g = argc > 1 ? argv[1] : "ALL";
        if (!strcmp(g, "A") || !strcmp(g, "ALL")) gA();
        if (!strcmp(g, "B") || !strcmp(g, "ALL")) gB();
        if (!strcmp(g, "C") || !strcmp(g, "ALL")) gC();
        if (!strcmp(g, "D") || !strcmp(g, "ALL")) gD();
        if (!strcmp(g, "E") || !strcmp(g, "ALL")) gE();
        if (!strcmp(g, "F") || !strcmp(g, "ALL")) gF();
        if (!strcmp(g, "G") || !strcmp(g, "ALL")) gG();
        if (!strcmp(g, "H") || !strcmp(g, "ALL")) gH();
        if (!strcmp(g, "I") || !strcmp(g, "ALL")) gI();
        if (!strcmp(g, "J") || !strcmp(g, "ALL")) gJ();
        if (!strcmp(g, "K") || !strcmp(g, "ALL")) gK();
        if (!strcmp(g, "L") || !strcmp(g, "ALL")) gL();
        if (strcmp(g, "ALL") && strcmp(g, "A") && strcmp(g, "B") && strcmp(g, "C") && strcmp(g, "D") && strcmp(g, "E") && strcmp(g, "F") && strcmp(g, "G") && strcmp(g, "H") && strcmp(g, "I") && strcmp(g, "J") && strcmp(g, "K") && strcmp(g, "L")) emit("F87 unknown group\n");
    }
    return 0;
}
