/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_iosurface_test.c -- Differential macOS parity oracle for APP-SHARED-IOSURFACE-1:
 *   - IOSurfaceCreate & validation (single-plane BGRA/RGBA, multi-plane NV12 420v/420f
 *     with explicit & auto-computed plane layout, invalid/zero-dimension/NULL-dict rejection)
 *   - Plane & geometry getters (GetPlaneCount, GetWidth/Height/BytesPerRow/BytesPerElement/
 *     AllocSize/PixelFormat/ID, *OfPlane, GetBaseAddressOfPlane, non-overlapping planes,
 *     out-of-range plane index, NULL surface safety)
 *   - IOSurfaceLock / IOSurfaceUnlock & seed (ReadOnly vs RW, seed out-param, nested lock/unlock,
 *     mismatched-option unlock, unmatched unlock, NULL-surface error)
 *   - Use-count & purgeable (IsInUse, Increment/DecrementUseCount, underflow clamping,
 *     SetPurgeable NonVolatile/Volatile/Empty/KeepCurrent + oldState + invalid state,
 *     cross-ref purgeable & use-count visibility)
 *   - Lookup & Mach port sharing (IOSurfaceLookup, IOSurfaceCreateMachPort ->
 *     IOSurfaceLookupFromMachPort for BGRA & NV12, shared backing bytes, shared attachments,
 *     AllowsPixelSizeCasting parity, Mach port use-count lifetime, 0/invalid ID & MACH_PORT_NULL)
 *   - Attachments & property limits (SetValue/CopyValue/RemoveValue/SetValues/CopyAllValues/
 *     RemoveAllValues, AlignProperty, GetPropertyAlignment, GetPropertyMaximum, GetTypeID)
 *
 * Strictly macOS-clean: identical CHECK output on host macOS and EdenOS.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* libobjc: the pool calls that @autoreleasepool compiles to. */
extern void *objc_autoreleasePoolPush(void);
extern void objc_autoreleasePoolPop(void *pool);

static int g_checks = 0;
static int g_fails = 0;

static void record_check(const char *name, int ok, const char *detail) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    if (detail && *detail) {
        printf("CHECK %s: %s ok=%d\n", name, detail, ok);
    } else {
        printf("CHECK %s: ok=%d\n", name, ok);
    }
}

static void dict_set_i32(CFMutableDictionaryRef d, CFStringRef k, int32_t v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &v);
    if (n) {
        CFDictionarySetValue(d, k, n);
        CFRelease(n);
    }
}

static void dict_set_u32(CFMutableDictionaryRef d, CFStringRef k, uint32_t v) {
    int64_t v64 = (int64_t)v;
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &v64);
    if (n) {
        CFDictionarySetValue(d, k, n);
        CFRelease(n);
    }
}

static CFMutableDictionaryRef make_dict(void) {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
                                     &kCFTypeDictionaryValueCallBacks);
}

static IOSurfaceRef create_bgra_surface(int32_t w, int32_t h, int32_t bpr, int32_t alloc_sz,
                                        int global) {
    CFMutableDictionaryRef d = make_dict();
    dict_set_i32(d, kIOSurfaceWidth, w);
    dict_set_i32(d, kIOSurfaceHeight, h);
    dict_set_i32(d, kIOSurfaceBytesPerElement, 4);
    if (bpr >= 0) {
        dict_set_i32(d, kIOSurfaceBytesPerRow, bpr);
    }
    if (alloc_sz >= 0) {
        dict_set_i32(d, kIOSurfaceAllocSize, alloc_sz);
    }
    dict_set_u32(d, kIOSurfacePixelFormat, (uint32_t)'BGRA');
    if (global) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        CFDictionarySetValue(d, kIOSurfaceIsGlobal, kCFBooleanTrue);
#pragma clang diagnostic pop
    }
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}

static IOSurfaceRef create_nv12_surface(int32_t w, int32_t h, uint32_t pixfmt, int global) {
    int32_t y_bpr = (int32_t)IOSurfaceAlignProperty(kIOSurfacePlaneBytesPerRow, (size_t)w);
    int32_t y_size = y_bpr * h;
    int32_t uv_w = w / 2;
    int32_t uv_h = h / 2;
    int32_t uv_bpr =
        (int32_t)IOSurfaceAlignProperty(kIOSurfacePlaneBytesPerRow, (size_t)(uv_w * 2));
    int32_t uv_off = (int32_t)IOSurfaceAlignProperty(kIOSurfacePlaneOffset, (size_t)y_size);
    int32_t uv_size = uv_bpr * uv_h;
    int32_t total = uv_off + uv_size;

    CFMutableDictionaryRef p0 = make_dict();
    dict_set_i32(p0, kIOSurfacePlaneWidth, w);
    dict_set_i32(p0, kIOSurfacePlaneHeight, h);
    dict_set_i32(p0, kIOSurfacePlaneBytesPerElement, 1);
    dict_set_i32(p0, kIOSurfacePlaneBytesPerRow, y_bpr);
    dict_set_i32(p0, kIOSurfacePlaneOffset, 0);
    dict_set_i32(p0, kIOSurfacePlaneSize, y_size);

    CFMutableDictionaryRef p1 = make_dict();
    dict_set_i32(p1, kIOSurfacePlaneWidth, uv_w);
    dict_set_i32(p1, kIOSurfacePlaneHeight, uv_h);
    dict_set_i32(p1, kIOSurfacePlaneBytesPerElement, 2);
    dict_set_i32(p1, kIOSurfacePlaneBytesPerRow, uv_bpr);
    dict_set_i32(p1, kIOSurfacePlaneOffset, uv_off);
    dict_set_i32(p1, kIOSurfacePlaneSize, uv_size);

    CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 2, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(planes, p0);
    CFArrayAppendValue(planes, p1);
    CFRelease(p0);
    CFRelease(p1);

    CFMutableDictionaryRef d = make_dict();
    dict_set_i32(d, kIOSurfaceWidth, w);
    dict_set_i32(d, kIOSurfaceHeight, h);
    dict_set_u32(d, kIOSurfacePixelFormat, pixfmt);
    dict_set_i32(d, kIOSurfaceAllocSize, total);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
    if (global) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        CFDictionarySetValue(d, kIOSurfaceIsGlobal, kCFBooleanTrue);
#pragma clang diagnostic pop
    }
    CFRelease(planes);

    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}

static IOSurfaceRef create_nv12_auto_surface(int32_t w, int32_t h, uint32_t pixfmt) {
    CFMutableDictionaryRef p0 = make_dict();
    dict_set_i32(p0, kIOSurfacePlaneWidth, w);
    dict_set_i32(p0, kIOSurfacePlaneHeight, h);
    dict_set_i32(p0, kIOSurfacePlaneBytesPerElement, 1);

    CFMutableDictionaryRef p1 = make_dict();
    dict_set_i32(p1, kIOSurfacePlaneWidth, w / 2);
    dict_set_i32(p1, kIOSurfacePlaneHeight, h / 2);
    dict_set_i32(p1, kIOSurfacePlaneBytesPerElement, 2);

    CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 2, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(planes, p0);
    CFArrayAppendValue(planes, p1);
    CFRelease(p0);
    CFRelease(p1);

    CFMutableDictionaryRef d = make_dict();
    dict_set_i32(d, kIOSurfaceWidth, w);
    dict_set_i32(d, kIOSurfaceHeight, h);
    dict_set_u32(d, kIOSurfacePixelFormat, pixfmt);
    CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
    CFRelease(planes);

    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}

int main(void) {
    char detail[256];
    CFDictionaryRef null_dict = NULL;
    IOSurfaceRef null_surf = NULL;

    /* 1. Validation: NULL dict, empty dict, zero/negative dimensions, bad BPR, bad AllocSize */
    IOSurfaceRef s_null = IOSurfaceCreate(null_dict);
    CFMutableDictionaryRef empty = make_dict();
    IOSurfaceRef s_empty = IOSurfaceCreate(empty);
    CFRelease(empty);

    IOSurfaceRef s_zero_w = create_bgra_surface(0, 16, -1, -1, 0);
    IOSurfaceRef s_zero_h = create_bgra_surface(16, 0, -1, -1, 0);
    IOSurfaceRef s_neg_w = create_bgra_surface(-4, 16, -1, -1, 0);
    IOSurfaceRef s_neg_h = create_bgra_surface(16, -4, -1, -1, 0);
    IOSurfaceRef s_small_bpr = create_bgra_surface(32, 16, 16, -1, 0);
    IOSurfaceRef s_small_alloc = create_bgra_surface(32, 16, 256, 64, 0);

    CFMutableDictionaryRef d_bpe0 = make_dict();
    dict_set_i32(d_bpe0, kIOSurfaceWidth, 16);
    dict_set_i32(d_bpe0, kIOSurfaceHeight, 16);
    dict_set_i32(d_bpe0, kIOSurfaceBytesPerElement, 0);
    IOSurfaceRef s_bpe0 = IOSurfaceCreate(d_bpe0);
    CFRelease(d_bpe0);

    int val_ok = (s_null == NULL && s_empty == NULL && s_zero_w == NULL && s_zero_h == NULL &&
                  s_neg_w == NULL && s_neg_h == NULL && s_small_bpr == NULL &&
                  s_small_alloc == NULL && s_bpe0 == NULL);
    snprintf(detail, sizeof(detail),
             "null=%d empty=%d zw=%d zh=%d nw=%d nh=%d sbpr=%d salloc=%d bpe0=%d", s_null == NULL,
             s_empty == NULL, s_zero_w == NULL, s_zero_h == NULL, s_neg_w == NULL, s_neg_h == NULL,
             s_small_bpr == NULL, s_small_alloc == NULL, s_bpe0 == NULL);
    record_check("create_validation", val_ok, detail);
    if (s_null)
        CFRelease(s_null);
    if (s_empty)
        CFRelease(s_empty);
    if (s_zero_w)
        CFRelease(s_zero_w);
    if (s_zero_h)
        CFRelease(s_zero_h);
    if (s_neg_w)
        CFRelease(s_neg_w);
    if (s_neg_h)
        CFRelease(s_neg_h);
    if (s_small_bpr)
        CFRelease(s_small_bpr);
    if (s_small_alloc)
        CFRelease(s_small_alloc);
    if (s_bpe0)
        CFRelease(s_bpe0);

    /* 2. TypeID & single-plane BGRA geometry */
    CFTypeID tid = IOSurfaceGetTypeID();
    IOSurfaceRef s_bgra = create_bgra_surface(64, 32, 256, 8192, 1);
    int type_ok = (tid != 0 && s_bgra != NULL && CFGetTypeID(s_bgra) == tid);
    snprintf(detail, sizeof(detail), "tid_nz=%d match=%d", tid != 0, type_ok);
    record_check("type_id", type_ok, detail);

    IOSurfaceID bgra_id = IOSurfaceGetID(s_bgra);
    size_t bgra_w = IOSurfaceGetWidth(s_bgra);
    size_t bgra_h = IOSurfaceGetHeight(s_bgra);
    size_t bgra_bpe = IOSurfaceGetBytesPerElement(s_bgra);
    size_t bgra_bpr = IOSurfaceGetBytesPerRow(s_bgra);
    size_t bgra_alloc = IOSurfaceGetAllocSize(s_bgra);
    OSType bgra_pf = IOSurfaceGetPixelFormat(s_bgra);
    size_t bgra_pc = IOSurfaceGetPlaneCount(s_bgra);
    Boolean bgra_cast = IOSurfaceAllowsPixelSizeCasting(s_bgra);
    int bgra_geom_ok =
        (bgra_id != 0 && bgra_w == 64 && bgra_h == 32 && bgra_bpe == 4 && bgra_bpr == 256 &&
         bgra_alloc == 8192 && bgra_pf == (OSType)'BGRA' && bgra_pc == 0 && bgra_cast);
    snprintf(detail, sizeof(detail),
             "id_nz=%d w=%zu h=%zu bpe=%zu bpr=%zu alloc=%zu pf=%u pc=%zu cast=%d", bgra_id != 0,
             bgra_w, bgra_h, bgra_bpe, bgra_bpr, bgra_alloc, (unsigned)bgra_pf, bgra_pc,
             bgra_cast ? 1 : 0);
    record_check("single_plane_bgra_geom", bgra_geom_ok, detail);

    /* 3. Single-plane *OfPlane & out-of-range plane index */
    size_t sp_w0 = IOSurfaceGetWidthOfPlane(s_bgra, 0);
    size_t sp_h0 = IOSurfaceGetHeightOfPlane(s_bgra, 0);
    size_t sp_bpr0 = IOSurfaceGetBytesPerRowOfPlane(s_bgra, 0);
    size_t sp_bpe0 = IOSurfaceGetBytesPerElementOfPlane(s_bgra, 0);
    void *sp_base = IOSurfaceGetBaseAddress(s_bgra);
    void *sp_base0 = IOSurfaceGetBaseAddressOfPlane(s_bgra, 0);
    size_t sp_w1 = IOSurfaceGetWidthOfPlane(s_bgra, 1);
    size_t sp_h1 = IOSurfaceGetHeightOfPlane(s_bgra, 1);
    size_t sp_bpr1 = IOSurfaceGetBytesPerRowOfPlane(s_bgra, 1);
    size_t sp_bpe1 = IOSurfaceGetBytesPerElementOfPlane(s_bgra, 1);
    void *sp_base1 = IOSurfaceGetBaseAddressOfPlane(s_bgra, 1);
    int sp_plane_ok = (sp_w0 == 64 && sp_h0 == 32 && sp_bpr0 == 256 && sp_bpe0 == 4 &&
                       sp_base != NULL && sp_base0 == sp_base && sp_w1 == 0 && sp_h1 == 0 &&
                       sp_bpr1 == 0 && sp_bpe1 == 0 && sp_base1 == NULL);
    snprintf(detail, sizeof(detail), "p0=(%zu,%zu,%zu,%zu,eq=%d) p1=(%zu,%zu,%zu,%zu,null=%d)",
             sp_w0, sp_h0, sp_bpr0, sp_bpe0, (sp_base != NULL && sp_base0 == sp_base), sp_w1, sp_h1,
             sp_bpr1, sp_bpe1, sp_base1 == NULL);
    record_check("single_plane_of_plane", sp_plane_ok, detail);

    /* 4. Multi-plane NV12 (420v explicit + 420f auto-layout) geometry & non-overlapping planes */
    IOSurfaceRef s_nv12v = create_nv12_surface(128, 64, (uint32_t)'420v', 1);
    IOSurfaceRef s_nv12f = create_nv12_auto_surface(64, 32, (uint32_t)'420f');
    int nv12_ok = 0;
    if (s_nv12v && s_nv12f) {
        size_t pc_v = IOSurfaceGetPlaneCount(s_nv12v);
        size_t pc_f = IOSurfaceGetPlaneCount(s_nv12f);
        size_t w0 = IOSurfaceGetWidthOfPlane(s_nv12v, 0);
        size_t h0 = IOSurfaceGetHeightOfPlane(s_nv12v, 0);
        size_t bpe0 = IOSurfaceGetBytesPerElementOfPlane(s_nv12v, 0);
        size_t bpr0 = IOSurfaceGetBytesPerRowOfPlane(s_nv12v, 0);
        size_t w1 = IOSurfaceGetWidthOfPlane(s_nv12v, 1);
        size_t h1 = IOSurfaceGetHeightOfPlane(s_nv12v, 1);
        size_t bpe1 = IOSurfaceGetBytesPerElementOfPlane(s_nv12v, 1);
        size_t bpr1 = IOSurfaceGetBytesPerRowOfPlane(s_nv12v, 1);
        size_t w2 = IOSurfaceGetWidthOfPlane(s_nv12v, 2);
        size_t h2 = IOSurfaceGetHeightOfPlane(s_nv12v, 2);
        void *base = IOSurfaceGetBaseAddress(s_nv12v);
        void *bp0 = IOSurfaceGetBaseAddressOfPlane(s_nv12v, 0);
        void *bp1 = IOSurfaceGetBaseAddressOfPlane(s_nv12v, 1);
        void *bp2 = IOSurfaceGetBaseAddressOfPlane(s_nv12v, 2);
        ptrdiff_t delta = (bp0 && bp1) ? ((uint8_t *)bp1 - (uint8_t *)bp0) : -1;
        size_t y_min = bpr0 * h0;
        int non_overlap =
            (base != NULL && bp0 == base && bp1 != NULL && delta >= (ptrdiff_t)y_min &&
             (size_t)delta + bpr1 * h1 <= IOSurfaceGetAllocSize(s_nv12v));

        void *fbp0 = IOSurfaceGetBaseAddressOfPlane(s_nv12f, 0);
        void *fbp1 = IOSurfaceGetBaseAddressOfPlane(s_nv12f, 1);
        ptrdiff_t fdelta = (fbp0 && fbp1) ? ((uint8_t *)fbp1 - (uint8_t *)fbp0) : -1;
        int f_non_overlap =
            (fbp0 != NULL && fbp1 != NULL &&
             fdelta >= (ptrdiff_t)(IOSurfaceGetBytesPerRowOfPlane(s_nv12f, 0) * 32));

        int rw_planes_ok = 0;
        if (non_overlap && IOSurfaceLock(s_nv12v, 0, NULL) == kIOSurfaceSuccess) {
            uint8_t *yptr = (uint8_t *)IOSurfaceGetBaseAddressOfPlane(s_nv12v, 0);
            uint8_t *uvptr = (uint8_t *)IOSurfaceGetBaseAddressOfPlane(s_nv12v, 1);
            yptr[0] = 0x11;
            yptr[bpr0 * (h0 - 1) + w0 - 1] = 0x22;
            uvptr[0] = 0xAA;
            uvptr[bpr1 * (h1 - 1) + w1 * 2 - 1] = 0xBB;
            rw_planes_ok = (yptr[0] == 0x11 && yptr[bpr0 * (h0 - 1) + w0 - 1] == 0x22 &&
                            uvptr[0] == 0xAA && uvptr[bpr1 * (h1 - 1) + w1 * 2 - 1] == 0xBB);
            IOSurfaceUnlock(s_nv12v, 0, NULL);
        }

        nv12_ok =
            (pc_v == 2 && pc_f == 2 && IOSurfaceGetPixelFormat(s_nv12v) == (OSType)'420v' &&
             IOSurfaceGetPixelFormat(s_nv12f) == (OSType)'420f' && w0 == 128 && h0 == 64 &&
             bpe0 == 1 && bpr0 >= 128 && w1 == 64 && h1 == 32 && bpe1 == 2 && bpr1 >= 128 &&
             w2 == 0 && h2 == 0 && bp2 == NULL && non_overlap && f_non_overlap && rw_planes_ok);
        snprintf(detail, sizeof(detail),
                 "pc=(%zu,%zu) p0=(%zu,%zu,%zu) p1=(%zu,%zu,%zu) oob=(%zu,%zu,null=%d) "
                 "noov=(%d,%d) rw=%d",
                 pc_v, pc_f, w0, h0, bpe0, w1, h1, bpe1, w2, h2, bp2 == NULL, non_overlap,
                 f_non_overlap, rw_planes_ok);
    } else {
        snprintf(detail, sizeof(detail), "create_failed v=%d f=%d", s_nv12v != NULL,
                 s_nv12f != NULL);
    }
    record_check("multi_plane_nv12", nv12_ok, detail);

    /* 5. Lock / Unlock & seed semantics */
    uint32_t seed0 = IOSurfaceGetSeed(s_bgra);
    uint32_t out_s1 = 999, out_s2 = 999, out_s3 = 999, out_s4 = 999, out_s5 = 999, out_s6 = 999;

    kern_return_t kr_ro1 = IOSurfaceLock(s_bgra, kIOSurfaceLockReadOnly, &out_s1);
    kern_return_t kr_ro2 = IOSurfaceLock(s_bgra, kIOSurfaceLockReadOnly, &out_s2);
    kern_return_t kr_rou2 = IOSurfaceUnlock(s_bgra, kIOSurfaceLockReadOnly, &out_s3);
    kern_return_t kr_rou1 = IOSurfaceUnlock(s_bgra, kIOSurfaceLockReadOnly, &out_s4);
    uint32_t seed_after_ro = IOSurfaceGetSeed(s_bgra);

    kern_return_t kr_rw1 = IOSurfaceLock(s_bgra, 0, &out_s5);
    uint32_t seed_in_rw = IOSurfaceGetSeed(s_bgra);
    kern_return_t kr_mismatch = IOSurfaceUnlock(s_bgra, kIOSurfaceLockReadOnly, NULL);
    kern_return_t kr_rwu1 = IOSurfaceUnlock(s_bgra, 0, &out_s6);
    uint32_t seed_after_rw = IOSurfaceGetSeed(s_bgra);

    uint32_t ns1 = 0, ns2 = 0, nsu2 = 0, nsu1 = 0;
    kern_return_t kr_nrw1 = IOSurfaceLock(s_bgra, 0, &ns1);
    kern_return_t kr_nrw2 = IOSurfaceLock(s_bgra, 0, &ns2);
    kern_return_t kr_nrwu2 = IOSurfaceUnlock(s_bgra, 0, &nsu2);
    kern_return_t kr_nrwu1 = IOSurfaceUnlock(s_bgra, 0, &nsu1);

    kern_return_t kr_unmatched = IOSurfaceUnlock(s_bgra, 0, NULL);
    kern_return_t kr_null_lock = IOSurfaceLock(null_surf, 0, NULL);
    kern_return_t kr_null_unlock = IOSurfaceUnlock(null_surf, 0, NULL);

    int lock_ok =
        (seed0 == 0 && kr_ro1 == kIOSurfaceSuccess && kr_ro2 == kIOSurfaceSuccess &&
         kr_rou2 == kIOSurfaceSuccess && kr_rou1 == kIOSurfaceSuccess && out_s1 == 0 &&
         out_s2 == 0 && out_s3 == 0 && out_s4 == 0 && seed_after_ro == 0 &&
         kr_rw1 == kIOSurfaceSuccess && kr_mismatch != kIOSurfaceSuccess &&
         kr_rwu1 == kIOSurfaceSuccess && out_s5 == 1 && seed_in_rw == 1 && out_s6 == 1 &&
         seed_after_rw == 1 && kr_nrw1 == kIOSurfaceSuccess && kr_nrw2 == kIOSurfaceSuccess &&
         kr_nrwu2 == kIOSurfaceSuccess && kr_nrwu1 == kIOSurfaceSuccess && ns1 == 2 && ns2 == 3 &&
         nsu2 == 3 && nsu1 == 3 && kr_unmatched != kIOSurfaceSuccess &&
         kr_null_lock != kIOSurfaceSuccess && kr_null_unlock != kIOSurfaceSuccess);
    snprintf(detail, sizeof(detail),
             "ro=(%u,%u,%u) rw=(%u,%u,%u) mm=%x nrw=(%u,%u,%u,%u) unm=%x nl=%x nu=%x", seed0,
             out_s1, seed_after_ro, out_s5, seed_in_rw, out_s6, (unsigned)kr_mismatch, ns1, ns2,
             nsu2, nsu1, (unsigned)kr_unmatched, (unsigned)kr_null_lock, (unsigned)kr_null_unlock);
    record_check("lock_unlock_seed", lock_ok, detail);

    /* 6. Use-count & underflow clamping */
    Boolean inuse0 = IOSurfaceIsInUse(s_bgra);
    int32_t uc0 = IOSurfaceGetUseCount(s_bgra);
    IOSurfaceIncrementUseCount(s_bgra);
    Boolean inuse1 = IOSurfaceIsInUse(s_bgra);
    int32_t uc1 = IOSurfaceGetUseCount(s_bgra);
    IOSurfaceIncrementUseCount(s_bgra);
    int32_t uc2 = IOSurfaceGetUseCount(s_bgra);
    IOSurfaceDecrementUseCount(s_bgra);
    Boolean inuse_mid = IOSurfaceIsInUse(s_bgra);
    int32_t uc_mid = IOSurfaceGetUseCount(s_bgra);
    IOSurfaceDecrementUseCount(s_bgra);
    Boolean inuse_end = IOSurfaceIsInUse(s_bgra);
    int32_t uc_end = IOSurfaceGetUseCount(s_bgra);
    IOSurfaceDecrementUseCount(s_bgra);
    IOSurfaceDecrementUseCount(s_bgra);
    Boolean inuse_under = IOSurfaceIsInUse(s_bgra);
    int32_t uc_under = IOSurfaceGetUseCount(s_bgra);

    int uc_ok = (!inuse0 && uc0 == 0 && inuse1 && uc1 == 1 && uc2 == 2 && inuse_mid &&
                 uc_mid == 1 && !inuse_end && uc_end == 0 && !inuse_under && uc_under == 0);
    snprintf(detail, sizeof(detail), "u=(%d,%d,%d,%d,%d,%d) inuse=(%d,%d,%d,%d,%d)", uc0, uc1, uc2,
             uc_mid, uc_end, uc_under, inuse0, inuse1, inuse_mid, inuse_end, inuse_under);
    record_check("use_count_and_underflow", uc_ok, detail);

    /* 7. Purgeable state machine */
    IOSurfaceRef s_pg = create_bgra_surface(32, 32, 128, 4096, 0);
    uint32_t old1 = 99, old2 = 99, old3 = 99, old4 = 99, old5 = 99, old_bad = 99;
    kern_return_t kp_keep = IOSurfaceSetPurgeable(s_pg, kIOSurfacePurgeableKeepCurrent, &old1);
    kern_return_t kp_vol = IOSurfaceSetPurgeable(s_pg, kIOSurfacePurgeableVolatile, &old2);
    kern_return_t kp_emp = IOSurfaceSetPurgeable(s_pg, kIOSurfacePurgeableEmpty, &old3);
    kern_return_t kp_nv = IOSurfaceSetPurgeable(s_pg, kIOSurfacePurgeableNonVolatile, &old4);
    kern_return_t kp_keep2 = IOSurfaceSetPurgeable(s_pg, kIOSurfacePurgeableKeepCurrent, &old5);
    /* State 4u sets an invalid bit outside VM_PURGABLE_STATE_MASK (0..3) and flags. */
    kern_return_t kp_bad = IOSurfaceSetPurgeable(s_pg, 4u, &old_bad);
    kern_return_t kp_null = IOSurfaceSetPurgeable(null_surf, kIOSurfacePurgeableKeepCurrent, NULL);

    int pg_ok =
        (s_pg != NULL && kp_keep == kIOSurfaceSuccess && old1 == kIOSurfacePurgeableNonVolatile &&
         kp_vol == kIOSurfaceSuccess && old2 == kIOSurfacePurgeableNonVolatile &&
         kp_emp == kIOSurfaceSuccess && old3 == kIOSurfacePurgeableVolatile &&
         kp_nv == kIOSurfaceSuccess && old4 == kIOSurfacePurgeableEmpty &&
         kp_keep2 == kIOSurfaceSuccess && old5 == kIOSurfacePurgeableNonVolatile &&
         kp_bad != kIOSurfaceSuccess && old_bad == 0 && kp_null != kIOSurfaceSuccess);
    snprintf(detail, sizeof(detail), "old=(%u,%u,%u,%u,%u) bad_kr=%x null_kr=%x", old1, old2, old3,
             old4, old5, (unsigned)kp_bad, (unsigned)kp_null);
    record_check("purgeable_states", pg_ok, detail);
    if (s_pg)
        CFRelease(s_pg);

    /* 8. Lookup by ID + Mach port sharing (BGRA + NV12) + shared bytes + cast parity + invalid */
    if (IOSurfaceLock(s_bgra, 0, NULL) == kIOSurfaceSuccess) {
        uint8_t *p = (uint8_t *)IOSurfaceGetBaseAddress(s_bgra);
        p[0] = 0xDE;
        p[1] = 0xAD;
        p[2] = 0xBE;
        p[3] = 0xEF;
        IOSurfaceUnlock(s_bgra, 0, NULL);
    }

    IOSurfaceRef s_by_id = IOSurfaceLookup(bgra_id);
    int id_bytes_ok = 0;
    if (s_by_id && IOSurfaceLock(s_by_id, kIOSurfaceLockReadOnly, NULL) == kIOSurfaceSuccess) {
        const uint8_t *p = (const uint8_t *)IOSurfaceGetBaseAddress(s_by_id);
        id_bytes_ok = (p != NULL && p[0] == 0xDE && p[1] == 0xAD && p[2] == 0xBE && p[3] == 0xEF);
        IOSurfaceUnlock(s_by_id, kIOSurfaceLockReadOnly, NULL);
    }
    int id_lookup_ok =
        (s_by_id != NULL && IOSurfaceGetID(s_by_id) == bgra_id && CFEqual(s_bgra, s_by_id) &&
         IOSurfaceGetWidth(s_by_id) == 64 && IOSurfaceGetHeight(s_by_id) == 32 &&
         IOSurfaceAllowsPixelSizeCasting(s_by_id) && id_bytes_ok);
    snprintf(detail, sizeof(detail), "found=%d id_eq=%d cfeq=%d cast=%d bytes=%d", s_by_id != NULL,
             s_by_id ? (IOSurfaceGetID(s_by_id) == bgra_id) : 0,
             s_by_id ? (int)CFEqual(s_bgra, s_by_id) : 0,
             s_by_id ? (int)IOSurfaceAllowsPixelSizeCasting(s_by_id) : 0, id_bytes_ok);
    record_check("lookup_by_id", id_lookup_ok, detail);
    if (s_by_id)
        CFRelease(s_by_id);

    mach_port_t port = IOSurfaceCreateMachPort(s_bgra);
    Boolean inuse_with_port = IOSurfaceIsInUse(s_bgra);
    IOSurfaceRef s_by_port = (port != MACH_PORT_NULL) ? IOSurfaceLookupFromMachPort(port) : NULL;
    int port_bytes_ok = 0;
    int port_write_back_ok = 0;
    Boolean port_cast = FALSE;
    if (s_by_port) {
        port_cast = IOSurfaceAllowsPixelSizeCasting(s_by_port);
        if (IOSurfaceLock(s_by_port, 0, NULL) == kIOSurfaceSuccess) {
            uint8_t *p = (uint8_t *)IOSurfaceGetBaseAddress(s_by_port);
            port_bytes_ok =
                (p != NULL && p[0] == 0xDE && p[1] == 0xAD && p[2] == 0xBE && p[3] == 0xEF);
            if (p) {
                p[4] = 0xCA;
                p[5] = 0xFE;
            }
            IOSurfaceUnlock(s_by_port, 0, NULL);
        }
        if (IOSurfaceLock(s_bgra, kIOSurfaceLockReadOnly, NULL) == kIOSurfaceSuccess) {
            const uint8_t *orig = (const uint8_t *)IOSurfaceGetBaseAddress(s_bgra);
            port_write_back_ok = (orig != NULL && orig[4] == 0xCA && orig[5] == 0xFE);
            IOSurfaceUnlock(s_bgra, kIOSurfaceLockReadOnly, NULL);
        }
    }
    if (s_by_port)
        CFRelease(s_by_port);
    if (port != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), port);
    Boolean inuse_after_port = IOSurfaceIsInUse(s_bgra);
    IOSurfaceRef s_inv0 = IOSurfaceLookup(0);
    IOSurfaceRef s_inv_big = IOSurfaceLookup(0x7FFFFFFEu);
    IOSurfaceRef s_inv_port = IOSurfaceLookupFromMachPort(MACH_PORT_NULL);
    mach_port_t port_null = IOSurfaceCreateMachPort(null_surf);

    int mach_ok = (port != MACH_PORT_NULL && inuse_with_port && !inuse_after_port && port_cast &&
                   port_bytes_ok && port_write_back_ok && s_inv0 == NULL && s_inv_big == NULL &&
                   s_inv_port == NULL && port_null == MACH_PORT_NULL);
    snprintf(detail, sizeof(detail),
             "port_nz=%d inuse=(%d,%d) cast=%d rb=%d wb=%d inv=(%d,%d,%d,%d)",
             port != MACH_PORT_NULL, inuse_with_port ? 1 : 0, inuse_after_port ? 1 : 0,
             port_cast ? 1 : 0, port_bytes_ok, port_write_back_ok, s_inv0 == NULL,
             s_inv_big == NULL, s_inv_port == NULL, port_null == MACH_PORT_NULL);
    record_check("mach_port_sharing", mach_ok, detail);

    /* 9. Multi-plane NV12 Mach port round-trip (plane count, plane geometry, plane 1 bytes) */
    int nv12_port_ok = 0;
    if (s_nv12v) {
        mach_port_t mp_nv12 = IOSurfaceCreateMachPort(s_nv12v);
        IOSurfaceRef s_nv12_p =
            (mp_nv12 != MACH_PORT_NULL) ? IOSurfaceLookupFromMachPort(mp_nv12) : NULL;
        size_t p_pc = s_nv12_p ? IOSurfaceGetPlaneCount(s_nv12_p) : 0;
        size_t p_w1 = s_nv12_p ? IOSurfaceGetWidthOfPlane(s_nv12_p, 1) : 0;
        size_t p_h1 = s_nv12_p ? IOSurfaceGetHeightOfPlane(s_nv12_p, 1) : 0;
        int p_bytes_ok = 0;
        if (s_nv12_p &&
            IOSurfaceLock(s_nv12_p, kIOSurfaceLockReadOnly, NULL) == kIOSurfaceSuccess) {
            const uint8_t *yptr = (const uint8_t *)IOSurfaceGetBaseAddressOfPlane(s_nv12_p, 0);
            const uint8_t *uvptr = (const uint8_t *)IOSurfaceGetBaseAddressOfPlane(s_nv12_p, 1);
            p_bytes_ok = (yptr != NULL && uvptr != NULL && yptr[0] == 0x11 && uvptr[0] == 0xAA);
            IOSurfaceUnlock(s_nv12_p, kIOSurfaceLockReadOnly, NULL);
        }
        nv12_port_ok = (mp_nv12 != MACH_PORT_NULL && s_nv12_p != NULL && p_pc == 2 && p_w1 == 64 &&
                        p_h1 == 32 && p_bytes_ok);
        snprintf(detail, sizeof(detail), "pc=%zu p1=(%zu,%zu) bytes=%d", p_pc, p_w1, p_h1,
                 p_bytes_ok);
        if (s_nv12_p)
            CFRelease(s_nv12_p);
        if (mp_nv12 != MACH_PORT_NULL)
            mach_port_deallocate(mach_task_self(), mp_nv12);
    } else {
        snprintf(detail, sizeof(detail), "nv12_null=1");
    }
    record_check("nv12_mach_port_roundtrip", nv12_port_ok, detail);

    /* 10. Attachments: SetValue / CopyValue / RemoveValue / SetValues / CopyAllValues / RemoveAllValues */
    CFStringRef k1 = CFSTR("TestKeyOne");
    CFStringRef k2 = CFSTR("TestKeyTwo");
    CFStringRef k3 = CFSTR("TestKeyThree");
    IOSurfaceSetValue(s_bgra, k1, CFSTR("HelloIOSurface"));
    CFTypeRef v1 = IOSurfaceCopyValue(s_bgra, k1);
    int v1_ok = (v1 != NULL && CFGetTypeID(v1) == CFStringGetTypeID() &&
                 CFEqual(v1, CFSTR("HelloIOSurface")));
    if (v1)
        CFRelease(v1);

    IOSurfaceRemoveValue(s_bgra, k1);
    CFTypeRef v1_gone = IOSurfaceCopyValue(s_bgra, k1);

    CFMutableDictionaryRef batch = make_dict();
    CFDictionarySetValue(batch, k2, CFSTR("ValTwo"));
    dict_set_i32(batch, k3, 4242);
    IOSurfaceSetValues(s_bgra, batch);
    CFRelease(batch);

    CFDictionaryRef all = IOSurfaceCopyAllValues(s_bgra);
    int all_ok = 0;
    if (all) {
        CFTypeRef a2 = CFDictionaryGetValue(all, k2);
        CFTypeRef a3 = CFDictionaryGetValue(all, k3);
        int32_t n3 = 0;
        if (a3 && CFGetTypeID(a3) == CFNumberGetTypeID()) {
            CFNumberGetValue((CFNumberRef)a3, kCFNumberSInt32Type, &n3);
        }
        all_ok = (a2 != NULL && CFEqual(a2, CFSTR("ValTwo")) && n3 == 4242);
        CFRelease(all);
    }

    IOSurfaceRemoveAllValues(s_bgra);
    CFTypeRef v2_gone = IOSurfaceCopyValue(s_bgra, k2);
    CFTypeRef v3_gone = IOSurfaceCopyValue(s_bgra, k3);

    int att_ok = (v1_ok && v1_gone == NULL && all_ok && v2_gone == NULL && v3_gone == NULL);
    snprintf(detail, sizeof(detail), "set=%d rm=%d batch=%d rmall=(%d,%d)", v1_ok, v1_gone == NULL,
             all_ok, v2_gone == NULL, v3_gone == NULL);
    record_check("attachments_crud", att_ok, detail);
    if (v1_gone)
        CFRelease(v1_gone);
    if (v2_gone)
        CFRelease(v2_gone);
    if (v3_gone)
        CFRelease(v3_gone);

    /* 11. Alignment & property maximums */
    size_t align_bpr = IOSurfaceGetPropertyAlignment(kIOSurfaceBytesPerRow);
    size_t align_off = IOSurfaceGetPropertyAlignment(kIOSurfacePlaneOffset);
    size_t align_w = IOSurfaceGetPropertyAlignment(kIOSurfaceWidth);
    size_t aligned_1 = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, 1);
    size_t aligned_exact = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, align_bpr);
    size_t aligned_plus1 = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, align_bpr + 1);
    size_t max_w = IOSurfaceGetPropertyMaximum(kIOSurfaceWidth);
    size_t max_h = IOSurfaceGetPropertyMaximum(kIOSurfaceHeight);
    size_t max_bpr = IOSurfaceGetPropertyMaximum(kIOSurfaceBytesPerRow);

    int prop_ok = (align_bpr > 0 && (align_bpr & (align_bpr - 1)) == 0 && align_off > 0 &&
                   (align_off & (align_off - 1)) == 0 && align_w == 1 && aligned_1 == align_bpr &&
                   aligned_exact == align_bpr && aligned_plus1 == align_bpr * 2 && max_w >= 16384 &&
                   max_h >= 16384 && max_bpr >= 32768);
    snprintf(detail, sizeof(detail), "abpr=%zu aoff=%zu aw=%zu max=(%zu,%zu,%zu)", align_bpr,
             align_off, align_w, max_w, max_h, max_bpr);
    record_check("property_align_and_max", prop_ok, detail);

    /* 12. Autorelease: the pool releases the surface once, without recursing */
    {
        IOSurfaceRef s = create_bgra_surface(16, 16, -1, -1, 0);
        long before = 0, pooled = 0, after = 0;
        if (s) {
            void *pool = objc_autoreleasePoolPush();
            CFRetain(s);
            before = (long)CFGetRetainCount(s);
            CFAutorelease(s);
            pooled = (long)CFGetRetainCount(s);
            objc_autoreleasePoolPop(pool);
            after = (long)CFGetRetainCount(s);
            CFRelease(s);
        }
        snprintf(detail, sizeof(detail), "retain=(%ld,%ld,%ld)", before, pooled, after);
        record_check("autorelease_pool", s && before == 2 && pooled == 2 && after == 1, detail);
    }

    if (s_nv12v)
        CFRelease(s_nv12v);
    if (s_nv12f)
        CFRelease(s_nv12f);
    if (s_bgra)
        CFRelease(s_bgra);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-IOSURFACE-DONE\n");
    return g_fails ? 1 : 0;
}
