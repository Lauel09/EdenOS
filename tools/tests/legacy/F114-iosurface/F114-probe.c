/* SPDX-License-Identifier: MPL-2.0 */
/* F114 IOSurface breadth 17: geometry arithmetic overflow.  The host
   rejects a creation whose bytesPerRow/size products or page alignment
   wrap size_t; the probe pins that rejection together with ordinary
   geometry that must still be accepted.  Deterministic, no ids or
   addresses pinned. */
#include <IOSurface/IOSurface.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdint.h>

extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);

static void di(CFMutableDictionaryRef d, CFStringRef k, long long v) {
    CFNumberRef n = CFNumberCreate(0, kCFNumberLongLongType, &v);
    CFDictionarySetValue(d, k, n);
    CFRelease(n);
}
static CFMutableDictionaryRef nd(void) {
    return CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static CFMutableDictionaryRef plane(long long w, long long h) {
    CFMutableDictionaryRef p = nd();
    di(p, kIOSurfacePlaneWidth, w);
    di(p, kIOSurfacePlaneHeight, h);
    di(p, kIOSurfacePlaneBytesPerElement, 1);
    return p;
}
/* w/h/bpe/bpr/alloc: -2 leaves the key out.  pw >= 0 adds one plane;
   poff/psize/pbpr apply to it when not -2. */
static IOSurfaceRef mk(long long w, long long h, long long bpe, long long bpr, long long alloc,
                       long long poff, long long psize, long long pbpr, long long pw, long long ph, long long pbpe) {
    CFMutableDictionaryRef d = nd();
    if (w >= 0) di(d, kIOSurfaceWidth, w);
    if (h >= 0) di(d, kIOSurfaceHeight, h);
    if (bpe >= 0) di(d, kIOSurfaceBytesPerElement, bpe);
    if (bpr != -2) di(d, kIOSurfaceBytesPerRow, bpr);
    if (alloc != -2) di(d, kIOSurfaceAllocSize, alloc);
    if (pw >= 0) {
        CFMutableArrayRef a = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p = nd();
        di(p, kIOSurfacePlaneWidth, pw);
        di(p, kIOSurfacePlaneHeight, ph);
        di(p, kIOSurfacePlaneBytesPerElement, pbpe);
        if (poff >= 0) di(p, kIOSurfacePlaneOffset, poff);
        if (psize != -2) di(p, kIOSurfacePlaneSize, psize);
        if (pbpr != -2) di(p, kIOSurfacePlaneBytesPerRow, pbpr);
        CFArrayAppendValue(a, p);
        CFRelease(p);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        CFRelease(a);
    }
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}
static void rej(const char *tag, IOSurfaceRef s) {
    printf("F114 O %s created=%d\n", tag, s != NULL);
    if (s) CFRelease(s);
}
static void ok(const char *tag, IOSurfaceRef s, int planes) {
    if (!s) { printf("F114 N %s created=0\n", tag); return; }
    printf("F114 N %s created=1 alloc=%zu bpr=%zu", tag, IOSurfaceGetAllocSize(s), IOSurfaceGetBytesPerRow(s));
    if (planes) {
        printf(" pc=%zu off0=%zu size0=%zu", IOSurfaceGetPlaneCount(s), IOSurfaceGetOffsetOfPlane(s, 0), IOSurfaceGetSizeOfPlane(s, 0));
        if (IOSurfaceGetPlaneCount(s) > 1)
            printf(" off1=%zu size1=%zu", IOSurfaceGetOffsetOfPlane(s, 1), IOSurfaceGetSizeOfPlane(s, 1));
    }
    printf("\n");
    CFRelease(s);
}
static IOSurfaceRef two_planes(void) {
    CFMutableDictionaryRef d = nd();
    di(d, kIOSurfaceWidth, 64);
    di(d, kIOSurfaceHeight, 32);
    di(d, kIOSurfaceBytesPerElement, 1);
    CFMutableArrayRef a = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; i < 2; i++) {
        CFMutableDictionaryRef p = plane(32, 16);
        CFArrayAppendValue(a, p);
        CFRelease(p);
    }
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
    CFRelease(a);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}
int main(void) {
    const long long W2_61 = 0x2000000000000000LL, W2_62 = 0x4000000000000000LL, WMAX = 0x7FFFFFFFFFFFFFFFLL;
    /* top-level default bytesPerRow overflows */
    rej("topdef-w2^61-h8", mk(W2_61, 8, 4, -2, -2, -2, -2, -2, -2, -2, -2));
    rej("topdef-w2^62-h1", mk(W2_62, 1, 4, -2, -2, -2, -2, -2, -2, -2, -2));
    /* bytesPerRow * height overflows */
    rej("toprows-wmax-h2", mk(WMAX, 2, 4, -2, -2, -2, -2, -2, -2, -2, -2));
    /* explicit bytesPerRow * height overflows */
    rej("topbpr-2^62-h4", mk(16, 4, 4, W2_62, -2, -2, -2, -2, -2, -2, -2));
    /* page alignment of a huge extent overflows */
    rej("topbpr-max-h2", mk(16, 2, 4, WMAX, -2, -2, -2, -2, -2, -2, -2));
    /* width * bytesPerElement overflows the explicit bytesPerRow check */
    rej("topwbpe-w2^62", mk(W2_62, 1, 4, 64, -2, -2, -2, -2, -2, -2, -2));
    /* plane bytesPerRow * rows overflows */
    rej("planebpr-2^62", mk(64, 32, 1, -2, -2, -2, -2, W2_62, 16, 8, 1));
    rej("planebpr-max", mk(64, 32, 1, -2, -2, -2, -2, WMAX, 16, 8, 1));
    /* plane geometry products overflow */
    rej("planew-2^62", mk(64, 32, 1, -2, -2, 0, -2, -2, W2_62, 8, 1));
    rej("planeh-2^62", mk(64, 32, 1, -2, -2, 0, -2, -2, 16, W2_62, 1));
    /* plane offset + size wraps */
    rej("planeoff-wrap", mk(64, 32, 1, -2, -2, WMAX, 16, -2, 16, 8, 1));
    /* ordinary geometry stays accepted */
    ok("plain", mk(16, 8, 4, -2, -2, -2, -2, -2, -2, -2, -2), 0);
    ok("plane", mk(16, 8, 4, -2, -2, -2, -2, -2, 16, 8, 1), 1);
    ok("plane-off8192", mk(1024, 1024, 4, -2, -2, 8192, -2, -2, 16, 8, 1), 1);
    ok("two-planes", two_planes(), 1);
    ok("alloc-64k", mk(16, 8, 4, -2, 65536, -2, -2, -2, -2, -2, -2), 0);
    ok("zerodim", mk(0, 0, 4, -2, 16, -2, -2, -2, -2, -2, -2), 0);
    return 0;
}
