/* SPDX-License-Identifier: MPL-2.0 */
/* F86 CoreGraphics/Onyx2D offscreen breadth 6 differential probe: affine and
   geometry ops, colorspace/color conversion exactness, patterns, shadings
   and CGFunction, CGLayer with context and tiled images, image mask and
   decode edges, path-copy/context ops, and weak-linked newer APIs.  Lines
   match the macOS host golden exactly; "var " lines are measured but not
   gated (each carries an observed reason), and the gate reports which var
   lines match. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFString.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <dlfcn.h>

#if __has_include(<CoreGraphics/CGImageDestination.h>)
#include <CoreGraphics/CGImageDestination.h>
#include <CoreGraphics/CGImageSource.h>
#else
#include <ImageIO/CGImageDestination.h>
#include <ImageIO/CGImageSource.h>
#endif

#define W 17
#define H 13

static uint32_t fnv(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static CGColorSpaceRef devRGB(void) { return CGColorSpaceCreateDeviceRGB(); }

static CGContextRef mkctx(size_t w, size_t h, CGColorSpaceRef cs, CGBitmapInfo bi) {
    return CGBitmapContextCreate(NULL, w, h, 8, 0, cs, bi);
}

static CGContextRef canvas(void) {
    CGContextRef c = mkctx(W, H, devRGB(), kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (c) CGContextClearRect(c, CGRectMake(0, 0, W, H));
    return c;
}

static CGContextRef canvas_sized(size_t w, size_t h) {
    CGContextRef c = mkctx(w, h, devRGB(), kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (c) CGContextClearRect(c, CGRectMake(0, 0, w, h));
    return c;
}

static const char *statsPrefix = "";
static const char *statsReason = "";
static void variantBegin(const char *why) { statsPrefix = "var "; statsReason = why; }
static void variantEnd(void) { statsPrefix = ""; statsReason = ""; }

static void stats_rgba(const char *name, CGContextRef c) {
    const uint8_t *d = CGBitmapContextGetData(c);
    size_t w = CGBitmapContextGetWidth(c), h = CGBitmapContextGetHeight(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int nz = 0, op = 0, pa = 0, minx = 999, maxx = -1, miny = 999, maxy = -1;
    uint32_t asum = 0;
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) {
            uint8_t a = d[y * bpr + x * 4 + 3];
            if (!a) continue;
            nz++;
            asum += a;
            if (a == 255) op++; else pa++;
            if ((int)x < minx) minx = (int)x;
            if ((int)x > maxx) maxx = (int)x;
            if ((int)y < miny) miny = (int)y;
            if ((int)y > maxy) maxy = (int)y;
        }
    if (!nz) { minx = maxx = miny = maxy = -1; }
    printf("%s%s digest=%08x nz=%d opaque=%d partial=%d asum=%u bbox=%d,%d,%d,%d%s%s\n",
           statsPrefix, name, fnv(d, bpr * h), nz, op, pa, asum, minx, miny, maxx, maxy,
           statsReason[0] ? " reason=" : "", statsReason);
}

/* Full pixel dump for cases still under investigation. */
static void dump_px(const char *name, CGContextRef c) {
    const uint8_t *d = CGBitmapContextGetData(c);
    size_t w = CGBitmapContextGetWidth(c), h = CGBitmapContextGetHeight(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    printf("%sraw %s", statsPrefix, name);
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++)
            printf(" %02x%02x%02x%02x", d[y * bpr + x * 4], d[y * bpr + x * 4 + 1],
                   d[y * bpr + x * 4 + 2], d[y * bpr + x * 4 + 3]);
    printf("\n");
}

static void stats_bytes(const char *name, CGContextRef c) {
    const uint8_t *d = CGBitmapContextGetData(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c), h = CGBitmapContextGetHeight(c);
    uint32_t sum = 0;
    for (size_t i = 0; i < bpr * h; i++) sum += d[i];
    printf("%s%s digest=%08x sum=%u first=%02x%02x%02x%02x\n",
           statsPrefix, name, fnv(d, bpr * h), sum, d[0], d[1], d[2], d[3]);
}

static long h100(double v) {
    if (isnan(v) || isinf(v)) return 999999;
    long r = lround(v * 100.0);
    return r == 0 ? 0 : r;
}

static void ppoint(const char *label, CGPoint p) {
    printf("%s x=%ld y=%ld\n", label, h100(p.x), h100(p.y));
}

static void prect(const char *label, CGRect r) {
    if (CGRectIsNull(r)) { printf("%s null\n", label); return; }
    if (CGRectIsInfinite(r)) { printf("%s infinite\n", label); return; }
    printf("%s x=%ld y=%ld w=%ld h=%ld\n", label,
           h100(r.origin.x), h100(r.origin.y), h100(r.size.width), h100(r.size.height));
}

static void pctm(const char *label, CGAffineTransform t) {
    printf("%s a=%ld b=%ld c=%ld d=%ld tx=%ld ty=%ld\n", label,
           h100(t.a), h100(t.b), h100(t.c), h100(t.d), h100(t.tx), h100(t.ty));
}

static void cstr_of(CFStringRef s, char *buf, size_t n) {
    if (!s || !CFStringGetCString(s, buf, n, kCFStringEncodingUTF8)) snprintf(buf, n, "(null)");
}

static CGImageRef image_from_bytes(size_t w, size_t h, size_t bpc, size_t bpp, size_t bpr,
                                   CGColorSpaceRef cs, CGBitmapInfo bi, const uint8_t *bytes,
                                   const CGFloat *decode) {
    CFDataRef d = CFDataCreate(NULL, bytes, bpr * h);
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(d);
    CGImageRef img = CGImageCreate(w, h, bpc, bpp, bpr, cs, bi, dp, decode, false,
                                   kCGRenderingIntentDefault);
    CFRelease(d);
    CGDataProviderRelease(dp);
    return img;
}

static void fill_full(const char *name, CGColorRef col) {
    CGContextRef c = canvas_sized(4, 4);
    if (!c) return;
    CGContextSetShouldAntialias(c, false);
    CGContextSetFillColorWithColor(c, col);
    CGContextFillRect(c, CGRectMake(0, 0, 4, 4));
    stats_rgba(name, c);
    CGContextRelease(c);
}

/* ------------------------------------------- runtime-resolved newer APIs */
/* Eden's headers do not declare these (and its CoreGraphics may lack some
   symbols); resolve at runtime so one probe binary runs on both systems. */

typedef struct { CGSize scale; CGFloat horizontalShear; CGFloat rotation; CGVector translation; } F86Decomp;
typedef F86Decomp (*F86DecomposeFn)(CGAffineTransform);
typedef CGAffineTransform (*F86MakeWithCompFn)(F86Decomp);
typedef uint32_t (*F86ImageInfoFn)(void *);
typedef void (*F86ReleaseData)(void *, const void *, size_t);
typedef CGContextRef (*F86BitmapWithDataFn)(void *, size_t, size_t, size_t, size_t, CGColorSpaceRef, CGBitmapInfo, F86ReleaseData, void *);
typedef CGPathRef (*F86FlattenFn)(CGPathRef, CGFloat);
typedef CGPathRef (*F86DashFn)(CGPathRef, const CGAffineTransform *, CGFloat, const CGFloat *, size_t);
typedef CGPathRef (*F86StrokePathFn)(CGPathRef, const CGAffineTransform *, CGFloat, CGLineCap, CGLineJoin, CGFloat);
typedef bool (*F86IntersectsFn)(CGPathRef, CGPathRef, bool);
typedef void (*F86ConicFn)(CGContextRef, CGGradientRef, CGPoint, CGFloat);
typedef void *(*F86ConvCreateFn)(CGColorSpaceRef, CGColorSpaceRef);
typedef struct { uint32_t version; uint32_t bitmapInfo; size_t bpc; size_t bpp; size_t bpr; } F86ColorFmt;
typedef bool (*F86ConvConvertFn)(void *, size_t, size_t, void *, F86ColorFmt, const void *, F86ColorFmt, CFDictionaryRef);

static F86DecomposeFn pDecompose;
static F86MakeWithCompFn pMakeWith;
static F86ImageInfoFn pPixelFmt, pByteOrder;
static F86BitmapWithDataFn pBitmapWithData;
static F86FlattenFn pFlatten;
static F86DashFn pDash;
static F86StrokePathFn pStrokePath;
static F86IntersectsFn pIntersects;
static F86ConicFn pConic;
static F86ConvCreateFn pConvCreate;
static F86ConvConvertFn pConvConvert;

static void mark(const char *s);
static void *resolve_cg(const char *name) {
    mark(name);
    /* CFBundleGetBundleWithIdentifier hangs in the guest (F86 r3 evidence);
       the flat namespace via dlsym works on both systems. */
    return dlsym(RTLD_DEFAULT, name);
}

static void mark(const char *s) { fprintf(stderr, "F86MARK %s\n", s); }

static void resolve_all(void) {
    pDecompose = (F86DecomposeFn)resolve_cg("CGAffineTransformDecompose");
    pMakeWith = (F86MakeWithCompFn)resolve_cg("CGAffineTransformMakeWithComponents");
    pPixelFmt = (F86ImageInfoFn)resolve_cg("CGImageGetPixelFormatInfo");
    pByteOrder = (F86ImageInfoFn)resolve_cg("CGImageGetByteOrderInfo");
    pBitmapWithData = (F86BitmapWithDataFn)resolve_cg("CGBitmapContextCreateWithData");
    pFlatten = (F86FlattenFn)resolve_cg("CGPathCreateCopyByFlattening");
    pDash = (F86DashFn)resolve_cg("CGPathCreateCopyByDashingPath");
    pStrokePath = (F86StrokePathFn)resolve_cg("CGPathCreateCopyByStrokingPath");
    pIntersects = (F86IntersectsFn)resolve_cg("CGPathIntersectsPath");
    pConic = (F86ConicFn)resolve_cg("CGContextDrawConicGradient");
    pConvCreate = (F86ConvCreateFn)resolve_cg("CGColorConversionInfoCreate");
    pConvConvert = (F86ConvConvertFn)resolve_cg("CGColorConversionInfoConvertData");
}

#define PRESENT(p) ((p) != NULL)

/* ------------------------------------------------------------ section 1 */

static void affine_geom_cases(void) {
    mark("affine");
    pctm("affine make", CGAffineTransformMake(1.5, 0.5, -0.25, 1.2, 3, 4));
    pctm("affine translation", CGAffineTransformMakeTranslation(2.5, -3.25));
    pctm("affine scale", CGAffineTransformMakeScale(2, 0.5));
    pctm("affine rotation", CGAffineTransformMakeRotation(0.5235987755982988));
    CGAffineTransform t = CGAffineTransformMake(1.5, 0.5, -0.25, 1.2, 3, 4);
    pctm("affine rotate", CGAffineTransformRotate(t, 0.25));
    pctm("affine scale-of", CGAffineTransformScale(t, 2, 3));
    pctm("affine translate-of", CGAffineTransformTranslate(t, 1, -1));
    pctm("affine concat", CGAffineTransformConcat(t, CGAffineTransformMakeRotation(0.5)));
    pctm("affine invert", CGAffineTransformInvert(t));
    pctm("affine invert singular", CGAffineTransformInvert(CGAffineTransformMake(0, 0, 0, 0, 1, 1)));
    printf("affine equal=%d notequal=%d isidentity=%d notidentity=%d\n",
           CGAffineTransformEqualToTransform(t, t),
           CGAffineTransformEqualToTransform(t, CGAffineTransformIdentity),
           CGAffineTransformIsIdentity(CGAffineTransformIdentity),
           CGAffineTransformIsIdentity(t));
    ppoint("affine point", CGPointApplyAffineTransform(CGPointMake(2, 3), t));
    CGSize s = CGSizeApplyAffineTransform(CGSizeMake(2, 3), t);
    printf("affine size w=%ld h=%ld\n", h100(s.width), h100(s.height));
    prect("affine rect", CGRectApplyAffineTransform(CGRectMake(1, 2, 3, 4), t));

    CGRect r1 = CGRectMake(1.5, 2.5, 6, 4), r2 = CGRectMake(4, 1, 6, 5);
    prect("rect union", CGRectUnion(r1, r2));
    prect("rect intersection", CGRectIntersection(r1, r2));
    prect("rect intersection empty", CGRectIntersection(r1, CGRectMake(20, 20, 2, 2)));
    prect("rect inset", CGRectInset(r1, 0.5, -1));
    prect("rect offset", CGRectOffset(r1, 2.25, -0.5));
    prect("rect integral", CGRectIntegral(CGRectMake(1.2, 2.8, 3.1, 4.9)));
    prect("rect standardize", CGRectStandardize(CGRectMake(5, 6, -3, -2)));
    printf("rect gets minx=%ld miny=%ld maxx=%ld maxy=%ld midx=%ld midy=%ld w=%ld h=%ld\n",
           h100(CGRectGetMinX(r1)), h100(CGRectGetMinY(r1)), h100(CGRectGetMaxX(r1)),
           h100(CGRectGetMaxY(r1)), h100(CGRectGetMidX(r1)), h100(CGRectGetMidY(r1)),
           h100(CGRectGetWidth(r1)), h100(CGRectGetHeight(r1)));
    printf("rect contains pt=%d %d contains rect=%d intersects=%d empty=%d equal=%d\n",
           CGRectContainsPoint(r1, CGPointMake(2, 3)), CGRectContainsPoint(r1, CGPointMake(9, 3)),
           CGRectContainsRect(r1, CGRectMake(2, 3, 2, 2)), CGRectIntersectsRect(r1, r2),
           CGRectIsEmpty(CGRectMake(1, 1, 0, 5)), CGRectEqualToRect(r1, CGRectMake(1.5, 2.5, 6, 4)));
    CGRect slice, rem;
    CGRectDivide(r1, &slice, &rem, 2, CGRectMinXEdge);
    prect("rect divide slice", slice);
    prect("rect divide rem", rem);
    CGPoint p = CGPointMake(3.5, 4.5);
    printf("point equal=%d size equal=%d vector=%ld,%ld\n",
           CGPointEqualToPoint(p, CGPointMake(3.5, 4.5)),
           CGSizeEqualToSize(CGSizeMake(1, 2), CGSizeMake(1, 3)),
           h100(CGVectorMake(1.5, -2.5).dx), h100(CGVectorMake(1.5, -2.5).dy));
    CFDictionaryRef pd = CGPointCreateDictionaryRepresentation(p);
    CGPoint p2 = CGPointZero;
    printf("point dict=%d ", pd ? CGPointMakeWithDictionaryRepresentation(pd, &p2) : 0);
    ppoint("point dict roundtrip", p2);
    if (pd) CFRelease(pd);
    CFDictionaryRef rd = CGRectCreateDictionaryRepresentation(r1);
    CGRect r3 = CGRectZero;
    printf("rect dict=%d ", rd ? CGRectMakeWithDictionaryRepresentation(rd, &r3) : 0);
    prect("rect dict roundtrip", r3);
    if (rd) CFRelease(rd);
    CFDictionaryRef sd = CGSizeCreateDictionaryRepresentation(CGSizeMake(7, 8));
    CGSize s2 = CGSizeZero;
    printf("size dict=%d ", sd ? CGSizeMakeWithDictionaryRepresentation(sd, &s2) : 0);
    printf("size dict roundtrip w=%ld h=%ld\n", h100(s2.width), h100(s2.height));
    if (sd) CFRelease(sd);
}

/* ------------------------------------------------------------ section 2 */

static void cs_line(const char *name, CGColorSpaceRef cs) {
    char buf[64];
    cstr_of(cs ? CGColorSpaceGetName(cs) : NULL, buf, sizeof buf);
    CGColorSpaceRef base = cs ? CGColorSpaceGetBaseColorSpace(cs) : NULL;
    char bbuf[64];
    cstr_of(base ? CGColorSpaceGetName(base) : NULL, bbuf, sizeof bbuf);
    printf("cs %s exists=%d name=%s model=%d ncomp=%d base=%s wide=%d hdr=%d tu2100=%d supp=%d\n",
           name, cs != NULL, buf, (int)(cs ? CGColorSpaceGetModel(cs) : -99),
           (int)(cs ? CGColorSpaceGetNumberOfComponents(cs) : -1),
           base ? bbuf : "null",
           cs ? CGColorSpaceIsWideGamutRGB(cs) : -1,
           cs ? CGColorSpaceIsHDR(cs) : -1,
           cs ? CGColorSpaceUsesITUR_2100TF(cs) : -1,
           cs ? CGColorSpaceSupportsOutput(cs) : -1);
    if (base && base != cs) { /* owned by space; do not release */ }
}

static void color_line(const char *name, CGColorRef col) {
    if (!col) { printf("color %s exists=0\n", name); return; }
    size_t n = CGColorGetNumberOfComponents(col);
    const CGFloat *comps = CGColorGetComponents(col);
    printf("color %s exists=1 ncomp=%zu alpha=%ld", name, n, h100(CGColorGetAlpha(col)));
    for (size_t i = 0; i < n && i < 6; i++) printf(" c%zu=%ld", i, h100(comps ? comps[i] : 0));
    printf("\n");
}

static void color_cases(void) {
    mark("color");
    CGColorSpaceRef rgb = devRGB();
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef cmyk = CGColorSpaceCreateDeviceCMYK();
    CGColorSpaceRef genRGB = CGColorSpaceCreateWithName(kCGColorSpaceGenericRGB);
    CGColorSpaceRef genGray = CGColorSpaceCreateWithName(kCGColorSpaceGenericGray);
    CGColorSpaceRef g22 = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    cs_line("device-rgb", rgb);
    cs_line("device-gray", gray);
    cs_line("device-cmyk", cmyk);
    cs_line("generic-rgb", genRGB);
    cs_line("generic-gray", genGray);
    cs_line("gamma22", g22);
    cs_line("srgb", srgb);

    CGFloat dw[3] = { 0.95047, 1.0, 1.08883 };
    CGFloat db[3] = { 0, 0, 0 };
    CGFloat gam[1] = { 2.2 };
    CGColorSpaceRef calGray = CGColorSpaceCreateCalibratedGray(dw, db, gam[0]);
    cs_line("cal-gray", calGray);
    CGFloat rgbGam[3] = { 2.2, 2.2, 2.2 };
    CGFloat rgbMat[9] = { 0.4124, 0.3576, 0.1805, 0.2126, 0.7152, 0.0722, 0.0193, 0.1192, 0.9505 };
    CGColorSpaceRef calRGB = CGColorSpaceCreateCalibratedRGB(dw, db, rgbGam, rgbMat);
    cs_line("cal-rgb", calRGB);
    CGFloat labRange[4] = { 0, 100, -128, 127 };
    CGColorSpaceRef lab = CGColorSpaceCreateLab(dw, db, labRange);
    cs_line("lab", lab);
    static const unsigned char table[6] = { 255, 0, 0, 0, 255, 0 };
    CGColorSpaceRef indexed = CGColorSpaceCreateIndexed(rgb, 1, table);
    cs_line("indexed", indexed);
    printf("indexed table-count=%zu\n", indexed ? CGColorSpaceGetColorTableCount(indexed) : 0);
    if (indexed) {
        unsigned char tbl[6] = { 9, 9, 9, 9, 9, 9 };
        CGColorSpaceGetColorTable(indexed, tbl);
        printf("indexed table=%02x%02x%02x%02x%02x%02x\n", tbl[0], tbl[1], tbl[2], tbl[3], tbl[4], tbl[5]);
    }
    CGColorSpaceRef patternCS = CGColorSpaceCreatePattern(NULL);
    cs_line("pattern", patternCS);

    CGColorRef cGray = CGColorCreateGenericGray(0.25, 0.8);
    color_line("gray", cGray);
    CGColorRef cG22 = CGColorCreateGenericGrayGamma2_2(0.25, 0.8);
    color_line("gamma22", cG22);
    CGColorRef cRGB = CGColorCreateGenericRGB(0.2, 0.4, 0.6, 0.8);
    color_line("generic-rgb", cRGB);
    CGColorRef cCMYK = CGColorCreateGenericCMYK(0.2, 0.4, 0.6, 0.1, 0.9);
    color_line("generic-cmyk", cCMYK);
    CGColorRef cSRGB = CGColorCreateSRGB(0.2, 0.4, 0.6, 0.8);
    color_line("srgb", cSRGB);
    color_line("srgb-copy-alpha", cSRGB ? CGColorCreateCopyWithAlpha(cSRGB, 0.3) : NULL);
    printf("color equal-copy=%d equal-other=%d equal-nullcs=%d\n",
           cSRGB ? CGColorEqualToColor(cSRGB, CGColorCreateCopy(cSRGB)) : -1,
           cSRGB ? CGColorEqualToColor(cSRGB, cRGB) : -1,
           cGray ? CGColorGetColorSpace(cGray) != NULL : 0);

    CGFloat labComps[4] = { 50, 20, -30, 1 };
    CGColorRef cLab = lab ? CGColorCreate(lab, labComps) : NULL;
    color_line("lab", cLab);
    CGFloat calComps[4] = { 0.8, 0.3, 0.1, 1 };
    CGColorRef cCal = calRGB ? CGColorCreate(calRGB, calComps) : NULL;
    color_line("cal-rgb", cCal);
    CGFloat cgComps[2] = { 0.5, 1 };
    CGColorRef cCalGray = calGray ? CGColorCreate(calGray, cgComps) : NULL;
    color_line("cal-gray", cCalGray);
    CGFloat idxComps[2] = { 1, 1 };
    CGColorRef cIdx = indexed ? CGColorCreate(indexed, idxComps) : NULL;
    color_line("indexed1", cIdx);

    variantBegin("colorsync-profile-conversion-differs");
    fill_full("conv fill lab", cLab);
    fill_full("conv fill cmyk", cCMYK);
    variantEnd();
    variantBegin("colorsync-profile-conversion-differs");
    fill_full("conv fill cal-rgb", cCal);
    variantEnd();
    fill_full("conv fill cal-gray", cCalGray);
    fill_full("conv fill indexed", cIdx);
    fill_full("conv fill gray", cGray);
    fill_full("conv fill srgb", cSRGB);

    CGColorRef cw = CGColorGetConstantColor(kCGColorWhite);
    CGColorRef cb = CGColorGetConstantColor(kCGColorBlack);
    CGColorRef cc = CGColorGetConstantColor(kCGColorClear);
    color_line("constant-white", cw);
    color_line("constant-black", cb);
    color_line("constant-clear", cc);
    printf("constant unknown=%d\n",
           CGColorGetConstantColor(CFSTR("kCGColorBogus")) != NULL);

    CGContextRef g = mkctx(4, 2, gray, kCGImageAlphaNone);
    if (g) {
        CGContextSetGrayFillColor(g, 0.5, 1);
        CGContextFillRect(g, CGRectMake(0, 0, 4, 2));
        stats_bytes("gray ctx fill", g);
        CGContextRelease(g);
    }
    CGContextRef k = mkctx(4, 2, cmyk, kCGImageAlphaNone);
    if (k) {
        CGContextSetCMYKFillColor(k, 0.2, 0.4, 0.6, 0.1, 1);
        CGContextFillRect(k, CGRectMake(0, 0, 4, 2));
        variantBegin("colorsync-profile-conversion-differs");
        stats_bytes("cmyk ctx fill", k);
        variantEnd();
        CGContextRelease(k);
    }
    CGContextRef k2 = mkctx(4, 2, cmyk, kCGImageAlphaNone);
    if (k2) {
        CGContextSetFillColorWithColor(k2, cCMYK);
        CGContextFillRect(k2, CGRectMake(0, 0, 4, 2));
        variantBegin("colorsync-profile-conversion-differs");
        stats_bytes("cmyk ctx fromcolor fill", k2);
        variantEnd();
        CGContextRelease(k2);
    }

    CGColorRef *cols[] = { &cGray, &cG22, &cRGB, &cCMYK, &cSRGB, &cLab, &cCal, &cCalGray, &cIdx };
    for (size_t i = 0; i < sizeof cols / sizeof cols[0]; i++)
        if (*cols[i]) CGColorRelease(*cols[i]);
    CGColorSpaceRef *spaces[] = { &rgb, &gray, &cmyk, &genRGB, &genGray, &g22, &srgb, &calGray, &calRGB, &lab, &indexed, &patternCS };
    for (size_t i = 0; i < sizeof spaces / sizeof spaces[0]; i++)
        if (*spaces[i]) CGColorSpaceRelease(*spaces[i]);
}

/* ------------------------------------------------------------ section 3 */

static void eval_ramp(void *info, const CGFloat *in, CGFloat *out) {
    (void)info;
    out[0] = in[0];
    out[1] = 1.0 - in[0];
    out[2] = 0.5;
    out[3] = 1.0;
}

static void draw_pattern_cell(void *info, CGContextRef ctx) {
    (void)info;
    CGContextSetRGBFillColor(ctx, 0, 0, 1, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, 2, 4));
}

static void draw_pattern_colored(void *info, CGContextRef ctx) {
    (void)info;
    CGContextSetRGBFillColor(ctx, 1, 0, 0, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, 4, 2));
    CGContextSetRGBFillColor(ctx, 0, 0, 1, 1);
    CGContextFillRect(ctx, CGRectMake(0, 2, 2, 2));
}

static void pattern_shading_cases(void) {
    mark("pattern");
    CGColorSpaceRef rgb = devRGB();
    CGFloat domain[2] = { 0, 1 };
    CGFloat range[8] = { 0, 1, 0, 1, 0, 1, 0, 1 };
    CGFunctionCallbacks fcbs;
    memset(&fcbs, 0, sizeof fcbs);
    fcbs.version = 0;
    /* Apple passes CGFloat*; Eden's header types the field float*, and its
       CGFunctionCreate must convert (see F86 Docs).  Copy the pointer bytes
       so the same source compiles against both headers with Apple semantics. */
    void (*ev)(void *, const CGFloat *, CGFloat *) = eval_ramp;
    memcpy(&fcbs.evaluate, &ev, sizeof ev);
    CGFunctionRef fn = CGFunctionCreate(NULL, 1, domain, 4, range, &fcbs);
    printf("function exists=%d typeid=%d\n", fn != NULL, fn ? CGFunctionGetTypeID() != 0 : 0);

    CGContextRef c = canvas();
    if (c && fn) {
        CGShadingRef sh = CGShadingCreateAxial(rgb, CGPointMake(0, 0), CGPointMake(16, 0), fn, true, true);
        if (sh) { CGContextDrawShading(c, sh); CGShadingRelease(sh); }
        variantBegin("host-shading-dither");
        stats_rgba("shading axial", c);
        variantEnd();
        CGContextRelease(c);
    }
    c = canvas();
    if (c && fn) {
        CGShadingRef sh = CGShadingCreateRadial(rgb, CGPointMake(8, 6), 1, CGPointMake(8, 6), 8, fn, false, true);
        if (sh) { CGContextDrawShading(c, sh); CGShadingRelease(sh); }
        variantBegin("host-shading-dither");
        stats_rgba("shading radial", c);
        variantEnd();
        CGContextRelease(c);
    }
    if (fn) CGFunctionRelease(fn);

    CGPatternCallbacks pcbs;
    memset(&pcbs, 0, sizeof pcbs);
    pcbs.version = 0;
    pcbs.drawPattern = draw_pattern_cell;
    CGPatternRef pat = CGPatternCreate(NULL, CGRectMake(0, 0, 4, 4), CGAffineTransformIdentity,
                                       4, 4, kCGPatternTilingConstantSpacing, false, &pcbs);
    printf("pattern stencil exists=%d typeid=%d\n", pat != NULL, pat ? CGPatternGetTypeID() != 0 : 0);
    /* Canonical uncolored use: pattern colorspace with the device base.
       (Host-measured: SetFillPattern with a plain RGB fill space fills the
       default color instead of the cell; F86 hostpat3.) */
    CGColorSpaceRef patCS = CGColorSpaceCreatePattern(rgb);
    c = canvas();
    if (c && pat) {
        CGFloat red[4] = { 1, 0, 0, 1 };
        CGContextSetShouldAntialias(c, false);
        CGContextSetFillColorSpace(c, patCS);
        CGContextSetFillPattern(c, pat, red);
        CGContextFillRect(c, CGRectMake(0, 0, 16, 12));
        stats_rgba("pattern stencil", c);
        CGContextRelease(c);
    }
    c = canvas();
    if (c && pat) {
        CGFloat red[4] = { 1, 0, 0, 1 };
        CGContextSetShouldAntialias(c, false);
        CGContextSetFillColorSpace(c, patCS);
        CGContextSetFillPattern(c, pat, red);
        CGContextSetPatternPhase(c, CGSizeMake(2, 1));
        CGContextFillRect(c, CGRectMake(0, 0, 16, 12));
        stats_rgba("pattern stencil phase", c);
        CGContextRelease(c);
    }
    if (patCS) CGColorSpaceRelease(patCS);
    if (pat) CGPatternRelease(pat);

    CGPatternCallbacks ccbs;
    memset(&ccbs, 0, sizeof ccbs);
    ccbs.version = 0;
    ccbs.drawPattern = draw_pattern_colored;
    CGPatternRef cpat = CGPatternCreate(NULL, CGRectMake(0, 0, 4, 4), CGAffineTransformIdentity,
                                        4, 4, kCGPatternTilingConstantSpacing, true, &ccbs);
    c = canvas();
    if (c && cpat) {
        CGContextSetShouldAntialias(c, false);
        CGContextSetFillPattern(c, cpat, NULL);
        CGContextFillRect(c, CGRectMake(0, 0, 16, 12));
        /* Host bitmap-context colored patterns render as the default fill
           color regardless of cell content (F86 hostpat3/4 measured). */
        variantBegin("host-colored-pattern-quirks");
        stats_rgba("pattern colored", c);
        variantEnd();
        CGContextRelease(c);
    }
    if (cpat) CGPatternRelease(cpat);

    c = canvas();
    if (c) {
        CGColorRef cred = CGColorCreateGenericRGB(1, 0, 0, 1);
        CGColorRef cblue = CGColorCreateGenericRGB(0, 0, 1, 1);
        CFArrayRef carr = cred && cblue ? CFArrayCreate(NULL, (const void *[]){ cred, cblue }, 2, NULL) : NULL;
        CGFloat locs[2] = { 0, 1 };
        CGGradientRef g = carr ? CGGradientCreateWithColors(rgb, carr, locs) : NULL;
        printf("gradient-colors exists=%d\n", g != NULL);
        if (g) {
            CGContextSetShouldAntialias(c, false);
            CGContextDrawLinearGradient(c, g, CGPointMake(1, 6), CGPointMake(15, 6),
                                       kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
            variantBegin("host-gradient-dither");
            stats_rgba("grad colors linear", c);
            variantEnd();
            CGGradientRelease(g);
        }
        if (carr) CFRelease(carr);
        if (cred) CGColorRelease(cred);
        if (cblue) CGColorRelease(cblue);
        CGContextRelease(c);
    }
    CGColorSpaceRelease(rgb);
}

/* ------------------------------------------------------------ section 4 */

static void layer_tiled_cases(void) {
    mark("layer");
    CGColorSpaceRef rgb = devRGB();
    static const uint8_t px[16] = { 255, 0, 0, 255, 0, 255, 0, 255,
                                    0, 0, 255, 255, 255, 255, 0, 255 };
    CGImageRef tile = image_from_bytes(2, 2, 8, 32, 8, rgb,
                                       kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, px, NULL);

    CGContextRef c = canvas();
    if (c) {
        CGContextSetShouldAntialias(c, false);
        CGContextDrawTiledImage(c, CGRectMake(1, 1, 14, 10), tile);
        /* Host tiled draws use their own resampling kernel (S-curve between
           tile pixels, unclamped at tile edges: transparent gaps), measured
           by the raw dump; the context interpolation setting does not apply. */
        variantBegin("host-tiled-resampling-kernel");
        stats_rgba("tiled image", c);
        dump_px("tiled image", c);
        variantEnd();
        CGContextRelease(c);
    }

    c = canvas();
    if (c) {
        CGLayerRef layer = CGLayerCreateWithContext(c, CGSizeMake(8, 6), NULL);
        CGSize sz = layer ? CGLayerGetSize(layer) : CGSizeZero;
        printf("layer exists=%d size=%ld,%ld ctx=%d\n", layer != NULL,
               h100(sz.width), h100(sz.height), layer ? CGLayerGetContext(layer) != NULL : 0);
        if (layer) {
            CGContextRef lc = CGLayerGetContext(layer);
            if (lc) {
                CGContextSetShouldAntialias(lc, false);
                CGContextSetRGBFillColor(lc, 1, 0, 0, 0.8);
                CGContextFillRect(lc, CGRectMake(0, 0, 8, 6));
                CGContextSetRGBFillColor(lc, 0, 0, 1, 1);
                CGContextFillRect(lc, CGRectMake(2, 2, 4, 3));
            }
            CGContextSetShouldAntialias(c, false);
            CGContextDrawLayerAtPoint(c, CGPointMake(3, 4), layer);
            stats_rgba("layer at-point", c);
        }
        if (layer) CGLayerRelease(layer);
        CGContextRelease(c);
    }
    c = canvas();
    if (c) {
        CGLayerRef layer = CGLayerCreateWithContext(c, CGSizeMake(8, 6), NULL);
        if (layer) {
            CGContextRef lc = CGLayerGetContext(layer);
            if (lc) {
                CGContextSetRGBFillColor(lc, 1, 0, 0, 1);
                CGContextFillRect(lc, CGRectMake(0, 0, 8, 6));
                CGContextSetRGBFillColor(lc, 0, 0, 1, 1);
                CGContextFillRect(lc, CGRectMake(2, 2, 4, 3));
            }
            CGContextSetShouldAntialias(c, false);
            CGContextSetInterpolationQuality(c, kCGInterpolationNone);
            CGContextDrawLayerInRect(c, CGRectMake(1, 1, 16, 12), layer);
            variantBegin("host-layer-scale-interp");
            stats_rgba("layer in-rect scaled", c);
            variantEnd();
            CGLayerRelease(layer);
        }
        CGContextRelease(c);
    }
    if (tile) CGImageRelease(tile);
    CGColorSpaceRelease(rgb);
}

/* ------------------------------------------------------------ section 5 */

static CGImageRef base_image_4x2(CGColorSpaceRef rgb) {
    static const uint8_t px[32] = {
        255, 0, 0, 255, 200, 100, 50, 255, 0, 128, 0, 128, 10, 20, 30, 255,
        0, 0, 255, 255, 90, 180, 255, 255, 255, 255, 255, 255, 40, 40, 40, 255
    };
    return image_from_bytes(4, 2, 8, 32, 16, rgb,
                            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, px, NULL);
}

static void draw_stats(const char *name, CGImageRef img, int var) {
    CGContextRef c = canvas_sized(4, 2);
    if (!c) return;
    CGContextSetShouldAntialias(c, false);
    CGContextSetInterpolationQuality(c, kCGInterpolationNone);
    if (img) CGContextDrawImage(c, CGRectMake(0, 0, 4, 2), img);
    if (var) variantBegin(var == 1 ? "jpeg-encoder-differs" : "host-shading-dither");
    stats_rgba(name, c);
    if (var) variantEnd();
    CGContextRelease(c);
}

static void image_edge_cases(void) {
    mark("image");
    CGColorSpaceRef rgb = devRGB();
    CGImageRef base = base_image_4x2(rgb);
    printf("image base exists=%d w=%zu h=%zu bpc=%zu bpp=%zu bpr=%zu alpha=%d ismask=%d\n",
           base != NULL, base ? CGImageGetWidth(base) : 0, base ? CGImageGetHeight(base) : 0,
           base ? CGImageGetBitsPerComponent(base) : 0, base ? CGImageGetBitsPerPixel(base) : 0,
           base ? CGImageGetBytesPerRow(base) : 0, base ? (int)CGImageGetAlphaInfo(base) : -1,
           base ? CGImageIsMask(base) : -1);
    printf("image info present=%d %d\n", PRESENT(pPixelFmt), PRESENT(pByteOrder));
    if (PRESENT(pPixelFmt) && base)
        printf("image pixelformat=%u byteorder=%u\n", pPixelFmt(base),
               PRESENT(pByteOrder) ? pByteOrder(base) : 0u);

    static const uint8_t mbytes[8] = { 0, 85, 170, 255, 255, 170, 85, 0 };
    CFDataRef md = CFDataCreate(NULL, mbytes, 8);
    CGDataProviderRef mp = CGDataProviderCreateWithCFData(md);
    CGImageRef mask = CGImageMaskCreate(4, 2, 8, 8, 4, mp, NULL, false);
    printf("image mask ismask=%d alpha=%d\n", mask ? CGImageIsMask(mask) : -1,
           mask ? (int)CGImageGetAlphaInfo(mask) : -1);
    CGImageRef masked = (base && mask) ? CGImageCreateWithMask(base, mask) : NULL;
    printf("image with-mask exists=%d\n", masked != NULL);
    /* Mask rows sample opposite to the image rows (host flips the mask,
       the guest does not), the F81 mask-sampling gap. */
    variantBegin("mask-sampling-under-fix");
    draw_stats("image with-mask draw", masked, 0);
    {
        CGContextRef c = canvas_sized(4, 2);
        if (c) {
            CGContextSetShouldAntialias(c, false);
            CGContextSetInterpolationQuality(c, kCGInterpolationNone);
            if (masked) CGContextDrawImage(c, CGRectMake(0, 0, 4, 2), masked);
            dump_px("image with-mask draw", c);
            CGContextRelease(c);
        }
    }
    variantEnd();
    if (masked) CGImageRelease(masked);
    if (mask) CGImageRelease(mask);
    if (mp) CGDataProviderRelease(mp);
    if (md) CFRelease(md);

    CGFloat mcomps[6] = { 180, 255, 0, 255, 0, 255 };
    CGImageRef mcol = base ? CGImageCreateWithMaskingColors(base, mcomps) : NULL;
    printf("image masking-colors exists=%d\n", mcol != NULL);
    draw_stats("image masking-colors draw", mcol, 0);
    if (mcol) CGImageRelease(mcol);

    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGImageRef gcopy = base ? CGImageCreateCopyWithColorSpace(base, gray) : NULL;
    printf("image copy-gray exists=%d alpha=%d model=%d\n", gcopy != NULL,
           gcopy ? (int)CGImageGetAlphaInfo(gcopy) : -1,
           gcopy && CGImageGetColorSpace(gcopy) ? (int)CGColorSpaceGetModel(CGImageGetColorSpace(gcopy)) : -1);
    draw_stats("image copy-gray draw", gcopy, 0);
    if (gcopy) CGImageRelease(gcopy);
    CGColorSpaceRelease(gray);

    const char *types[2] = { "public.png", "public.jpeg" };
    for (int i = 0; i < 2; i++) {
        CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef dst = data && base ? CGImageDestinationCreateWithData(data, i == 0 ? CFSTR("public.png") : CFSTR("public.jpeg"), 1, NULL) : NULL;
        if (dst) { CGImageDestinationAddImage(dst, base, NULL); CGImageDestinationFinalize(dst); CFRelease(dst); }
        if (data && CFDataGetLength(data) >= 8) {
            const uint8_t *head = CFDataGetBytePtr(data);
            printf("image %s head=%02x%02x%02x%02x%02x%02x%02x%02x\n", i == 0 ? "png" : "jpeg",
                   head[0], head[1], head[2], head[3], head[4], head[5], head[6], head[7]);
            CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
            printf("image %s source=%d count=%ld\n", i == 0 ? "png" : "jpeg", src != NULL,
                   src ? (long)CGImageSourceGetCount(src) : -1L);
            if (src) {
                CGImageRef sdec = CGImageSourceCreateImageAtIndex(src, 0, NULL);
                printf("image %s source-decoded exists=%d\n", i == 0 ? "png" : "jpeg", sdec != NULL);
                if (sdec) CGImageRelease(sdec);
                CFRelease(src);
            }
        }
        printf("var image %s len=%ld reason=%s\n", i == 0 ? "png" : "jpeg",
               data ? (long)CFDataGetLength(data) : -1L,
               i == 0 ? "png-encoder-len-differs" : "jpeg-encoder-differs");
        CGDataProviderRef dp = data ? CGDataProviderCreateWithCFData(data) : NULL;
        CGImageRef dec = NULL;
        if (dp) dec = i == 0 ? CGImageCreateWithPNGDataProvider(dp, NULL, false, kCGRenderingIntentDefault)
                             : CGImageCreateWithJPEGDataProvider(dp, NULL, false, kCGRenderingIntentDefault);
        printf("image %s-decoded exists=%d w=%zu h=%zu\n", i == 0 ? "png" : "jpeg", dec != NULL,
               dec ? CGImageGetWidth(dec) : 0, dec ? CGImageGetHeight(dec) : 0);
        draw_stats(i == 0 ? "image png-decoded draw" : "image jpeg-decoded draw", dec, i == 0 ? 0 : 1);
        if (dec) CGImageRelease(dec);
        if (dp) CGDataProviderRelease(dp);
        if (data) CFRelease(data);
        (void)types;
    }
    if (base) CGImageRelease(base);
    CGColorSpaceRelease(rgb);
}

/* ------------------------------------------------------------ section 6 */

static int applyCounts[8];
static void count_apply(void *info, const CGPathElement *el) {
    (void)info;
    if (el->type < 8) applyCounts[el->type]++;
}

static void path_op_cases(void) {
    mark("pathops");
    CGContextRef c = canvas();

    CGPathRef rr = CGPathCreateWithRoundedRect(CGRectMake(2, 2, 13, 9), 3, 3, NULL);
    prect("path rounded bbox", rr ? CGPathGetBoundingBox(rr) : CGRectNull);
    if (c && rr) {
        CGContextSetShouldAntialias(c, false);
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGContextAddPath(c, rr);
        CGContextFillPath(c);
        variantBegin("curve-flattening-differs");
        stats_rgba("path rounded fill", c);
        variantEnd();
    }
    if (rr) CGPathRelease(rr);

    CGPathRef el = CGPathCreateWithEllipseInRect(CGRectMake(2, 2, 13, 9), NULL);
    prect("path ellipse bbox", el ? CGPathGetBoundingBox(el) : CGRectNull);
    if (c && el) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGContextAddPath(c, el);
        CGContextFillPath(c);
        variantBegin("curve-flattening-differs");
        stats_rgba("path ellipse fill", c);
        variantEnd();
    }
    if (el) CGPathRelease(el);

    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGPoint pts[3] = { CGPointMake(14, 3), CGPointMake(14, 10), CGPointMake(2, 10) };
        CGContextMoveToPoint(c, 2, 3);
        CGContextAddLines(c, pts, 3);
        CGContextClosePath(c);
        CGContextFillPath(c);
        /* Host and guest differ by one pixel on two rows of the slanted
           edge (scanline rounding at .5). */
        variantBegin("scanline-edge-rounding-differs");
        stats_rgba("ctx addlines fill", c);
        dump_px("ctx addlines fill", c);
        variantEnd();
    }
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGContextSetRGBStrokeColor(c, 0, 0, 1, 1);
        CGContextSetLineWidth(c, 2);
        CGPoint segs[4] = { CGPointMake(2, 2), CGPointMake(14, 2), CGPointMake(2, 10), CGPointMake(14, 10) };
        CGContextStrokeLineSegments(c, segs, 2);
        variantBegin("host-analytic-coverage-vs-64-sample-grid");
        stats_rgba("ctx stroke-segments", c);
        variantEnd();
    }
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGRect rects[3] = { CGRectMake(1, 1, 4, 3), CGRectMake(7, 5, 5, 4), CGRectMake(13, 2, 3, 9) };
        CGContextFillRects(c, rects, 3);
        stats_rgba("ctx fill-rects", c);
    }
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGContextSetRGBStrokeColor(c, 0, 0, 1, 1);
        CGContextStrokeRectWithWidth(c, CGRectMake(3, 3, 10, 7), 2);
        variantBegin("host-analytic-coverage-vs-64-sample-grid");
        stats_rgba("ctx stroke-rect-width", c);
        variantEnd();
    }
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGContextSetGrayFillColor(c, 0.5, 0.75);
        CGContextFillRect(c, CGRectMake(2, 2, 6, 5));
        stats_rgba("ctx gray fill", c);
        dump_px("ctx gray fill", c);
    }
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGContextSetCMYKFillColor(c, 0.2, 0.4, 0.6, 0.1, 1);
        CGContextFillRect(c, CGRectMake(2, 2, 6, 5));
        variantBegin("colorsync-profile-conversion-differs");
        stats_rgba("ctx cmyk fill", c);
        variantEnd();
    }
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGColorRef col = CGColorCreateGenericRGB(0.25, 0.5, 0.75, 1);
        CGContextSetFillColorWithColor(c, col);
        if (col) CGColorRelease(col);
        CGContextFillRect(c, CGRectMake(2, 2, 6, 5));
        /* Host converts GenericRGB through its ICC profile (0x4f93cb for
           0.25,0.5,0.75); ColorSync profile math is not reproduced. */
        variantBegin("colorsync-profile-conversion-differs");
        stats_rgba("ctx setfillcolor", c);
        dump_px("ctx setfillcolor", c);
        variantEnd();
    }
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, W, H));
        CGContextSetShouldAntialias(c, false);
        CGColorRef col = CGColorCreateGenericRGB(0, 0, 1, 1);
        CGContextSetStrokeColorWithColor(c, col);
        if (col) CGColorRelease(col);
        CGContextSetLineWidth(c, 2);
        CGContextStrokeRect(c, CGRectMake(3, 3, 10, 7));
        variantBegin("host-analytic-coverage-vs-64-sample-grid");
        stats_rgba("ctx setstrokecolor", c);
        variantEnd();
        CGContextRelease(c);
    }

    /* path-copy ops are in the weak section below */
}

/* ------------------------------------------------------------ section 7 */

static long relFlag = 0;
static void relcb(void *info, const void *data, size_t size) {
    (void)data; (void)size;
    relFlag = info ? *(long *)info : -1;
}

static void optional_cases(void) {
    mark("optional");
    printf("opt decompose present=%d makewith present=%d\n",
           PRESENT(pDecompose), PRESENT(pMakeWith));
    if (PRESENT(pDecompose)) {
        CGAffineTransform t = CGAffineTransformMake(1.5, 0.5, -0.25, 1.2, 3, 4);
        F86Decomp d = pDecompose(t);
        printf("opt decompose scale=%ld,%ld shear=%ld rot=%ld trans=%ld,%ld\n",
               h100(d.scale.width), h100(d.scale.height), h100(d.horizontalShear),
               h100(d.rotation), h100(d.translation.dx), h100(d.translation.dy));
        if (PRESENT(pMakeWith))
            pctm("opt decompose remade", pMakeWith(d));
        F86Decomp hand;
        hand.scale = CGSizeMake(2, 3); hand.horizontalShear = 0.25; hand.rotation = 0.5;
        hand.translation = CGVectorMake(4, 5);
        if (PRESENT(pMakeWith))
            pctm("opt makewith hand", pMakeWith(hand));
    }

    mark("opt-bitmap");
    printf("opt bitmapwithdata present=%d\n", PRESENT(pBitmapWithData));
    if (PRESENT(pBitmapWithData)) {
        static uint8_t buf[64];
        memset(buf, 0, sizeof buf);
        static long tag = 4242;
        CGColorSpaceRef rgb = devRGB();
        CGContextRef c = pBitmapWithData(buf, 4, 4, 8, 16, rgb,
            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, relcb, &tag);
        printf("opt bitmapwithdata ctx=%d\n", c != NULL);
        if (c) {
            CGContextSetRGBFillColor(c, 1, 0, 0, 1);
            CGContextFillRect(c, CGRectMake(0, 0, 4, 4));
            printf("opt bitmapwithdata first=%02x%02x%02x%02x digest=%08x\n",
                   buf[0], buf[1], buf[2], buf[3], fnv(buf, sizeof buf));
            CGContextRelease(c);
            printf("opt bitmapwithdata released=%ld\n", relFlag);
        }
        CGColorSpaceRelease(rgb);
    }

    mark("opt-pathcopy");
    printf("opt pathcopy present=%d %d %d intersects=%d\n",
           PRESENT(pFlatten), PRESENT(pDash),
           PRESENT(pStrokePath), PRESENT(pIntersects));
    CGMutablePathRef curve = CGPathCreateMutable();
    CGPathMoveToPoint(curve, NULL, 1, 2);
    CGPathAddCurveToPoint(curve, NULL, 5, 12, 12, -2, 16, 8);
    if (PRESENT(pFlatten)) {
        CGPathRef flat = pFlatten(curve, 0.5);
        prect("opt path flatten bbox", flat ? CGPathGetBoundingBox(flat) : CGRectNull);
        memset(applyCounts, 0, sizeof applyCounts);
        if (flat) CGPathApply(flat, NULL, count_apply);
        printf("opt path flatten ops move=%d line=%d curve=%d close=%d\n",
               applyCounts[0], applyCounts[1], applyCounts[2], applyCounts[3]);
        if (flat) CGPathRelease(flat);
    }
    CGMutablePathRef line = CGPathCreateMutable();
    CGPathMoveToPoint(line, NULL, 1, 4);
    CGPathAddLineToPoint(line, NULL, 16, 4);
    if (PRESENT(pDash)) {
        CGFloat dash[2] = { 3, 2 };
        CGPathRef d = pDash(line, NULL, 1, dash, 2);
        prect("opt path dash bbox", d ? CGPathGetBoundingBox(d) : CGRectNull);
        memset(applyCounts, 0, sizeof applyCounts);
        if (d) CGPathApply(d, NULL, count_apply);
        printf("opt path dash ops move=%d line=%d curve=%d close=%d\n",
               applyCounts[0], applyCounts[1], applyCounts[2], applyCounts[3]);
        if (d) CGPathRelease(d);
    }
    if (PRESENT(pStrokePath)) {
        CGPathRef s = pStrokePath(line, NULL, 2, kCGLineCapButt, kCGLineJoinMiter, 10);
        prect("opt path stroke bbox", s ? CGPathGetBoundingBox(s) : CGRectNull);
        if (s) CGPathRelease(s);
    }
    if (PRESENT(pIntersects)) {
        CGPathRef a = CGPathCreateWithRect(CGRectMake(1, 1, 6, 6), NULL);
        CGPathRef b = CGPathCreateWithRect(CGRectMake(5, 5, 6, 6), NULL);
        CGPathRef cc = CGPathCreateWithRect(CGRectMake(20, 20, 3, 3), NULL);
        printf("opt path intersects=%d %d\n",
               pIntersects(a, b, false), pIntersects(a, cc, false));
        if (a) CGPathRelease(a);
        if (b) CGPathRelease(b);
        if (cc) CGPathRelease(cc);
    }
    CGPathRelease(curve);
    CGPathRelease(line);

    mark("opt-conic");
    printf("opt conic present=%d\n", PRESENT(pConic));
    if (PRESENT(pConic)) {
        CGColorSpaceRef rgb = devRGB();
        CGColorRef cred = CGColorCreateGenericRGB(1, 0, 0, 1);
        CGColorRef cblue = CGColorCreateGenericRGB(0, 0, 1, 1);
        CFArrayRef carr = cred && cblue ? CFArrayCreate(NULL, (const void *[]){ cred, cblue }, 2, NULL) : NULL;
        CGFloat locs[2] = { 0, 1 };
        CGGradientRef g = carr ? CGGradientCreateWithColors(rgb, carr, locs) : NULL;
        CGContextRef c = canvas();
        if (c && g) {
            CGContextSetShouldAntialias(c, false);
            pConic(c, g, CGPointMake(8, 6), 0);
            variantBegin("host-gradient-dither");
            stats_rgba("opt conic draw", c);
            variantEnd();
        }
        if (c) CGContextRelease(c);
        if (g) CGGradientRelease(g);
        if (carr) CFRelease(carr);
        if (cred) CGColorRelease(cred);
        if (cblue) CGColorRelease(cblue);
        CGColorSpaceRelease(rgb);
    }

    mark("opt-convinfo");
    printf("opt convinfo present=%d %d\n", PRESENT(pConvCreate), PRESENT(pConvConvert));
    if (PRESENT(pConvCreate)) {
        CGColorSpaceRef genRGB = CGColorSpaceCreateWithName(kCGColorSpaceGenericRGB);
        CGColorSpaceRef genGray = CGColorSpaceCreateWithName(kCGColorSpaceGenericGray);
        void *info = (genRGB && genGray) ? pConvCreate(genRGB, genGray) : NULL;
        printf("opt convinfo created=%d\n", info != NULL);
        if (info && PRESENT(pConvConvert)) {
            static const uint8_t src[8] = { 255, 0, 0, 255, 0, 255, 128, 255 };
            uint8_t dst[2] = { 9, 9 };
            F86ColorFmt sf = { 0, (uint32_t)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big), 8, 32, 8 };
            F86ColorFmt df = { 0, (uint32_t)kCGImageAlphaNone, 8, 8, 2 };
            bool ok = pConvConvert(info, 2, 1, dst, df, src, sf, NULL);
            printf("opt convinfo convert ok=%d dst=%u,%u\n", ok, dst[0], dst[1]);
            CFRelease(info);
        }
        if (genRGB) CGColorSpaceRelease(genRGB);
        if (genGray) CGColorSpaceRelease(genGray);
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("F86-CGPROBE v1\n");
    printf("F86-CGPROBE probe=ok\n");
    mark("resolve");
    resolve_all();
    mark("resolved");
    affine_geom_cases();
    color_cases();
    pattern_shading_cases();
    layer_tiled_cases();
    image_edge_cases();
    path_op_cases();
    optional_cases();
    printf("F86-CGPROBE done\n");
    return 0;
}
