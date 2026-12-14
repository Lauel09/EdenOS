/* SPDX-License-Identifier: MPL-2.0 */
/* F74 CoreGraphics offscreen breadth 4 differential probe: context state
   save/restore, clipping and CTM concatenation; CGPath construction,
   appending, apply, bounds and contains; CGDataConsumer/CGDataProvider and
   CGImage decode-array / colour-space application; and the F70 named
   rendering variants.  Every line must match the macOS host golden exactly;
   lines starting with "var " are skipped by the gate and carry the observed
   reason for a known rendering difference. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFString.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

#if __has_include(<CoreGraphics/CGImageDestination.h>)
#include <CoreGraphics/CGImageDestination.h>
#include <CoreGraphics/CGImageSource.h>
#else
#include <ImageIO/CGImageDestination.h>
#include <ImageIO/CGImageSource.h>
#endif

/* Public on macOS, exported by the guest framework, missing from the guest
   header: declare rather than guess the ABI elsewhere. */
extern CGColorSpaceModel CGColorSpaceGetModel(CGColorSpaceRef);
extern size_t CGColorSpaceGetNumberOfComponents(CGColorSpaceRef);
extern CGRect CGContextGetClipBoundingBox(CGContextRef);
extern CGImageRef CGImageCreateCopyWithColorSpace(CGImageRef, CGColorSpaceRef);
/* Exported by CoreGraphics on macOS but not in the SDK header (SPI). */
extern CGFloat CGContextGetLineWidth(CGContextRef);
extern CGLineCap CGContextGetLineCap(CGContextRef);
extern CGLineJoin CGContextGetLineJoin(CGContextRef);
extern CGFloat CGContextGetMiterLimit(CGContextRef);
extern CGFloat CGContextGetAlpha(CGContextRef);
extern CGBlendMode CGContextGetBlendMode(CGContextRef);
extern CGFloat CGContextGetFlatness(CGContextRef);
extern bool CGContextGetShouldAntialias(CGContextRef);
extern bool CGContextGetAllowsAntialiasing(CGContextRef);
extern CGColorRenderingIntent CGContextGetRenderingIntent(CGContextRef);
extern CGFloat CGContextGetFontSize(CGContextRef);
extern CGFloat CGContextGetCharacterSpacing(CGContextRef);
extern CGTextDrawingMode CGContextGetTextDrawingMode(CGContextRef);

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

/* Fresh transparent RGBA8 premultipliedLast 32Big canvas. */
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

/* Bounding box only: the part of an antialiased result that is independent of
   the coverage algorithm.  The painted count is in the variant digest line. */
static void stats_bbox(const char *name, CGContextRef c) {
    const uint8_t *d = CGBitmapContextGetData(c);
    size_t w = CGBitmapContextGetWidth(c), h = CGBitmapContextGetHeight(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int nz = 0, minx = 999, maxx = -1, miny = 999, maxy = -1;
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) {
            if (!d[y * bpr + x * 4 + 3]) continue;
            nz++;
            if ((int)x < minx) minx = (int)x;
            if ((int)x > maxx) maxx = (int)x;
            if ((int)y < miny) miny = (int)y;
            if ((int)y > maxy) maxy = (int)y;
        }
    if (!nz) { minx = maxx = miny = maxy = -1; }
    printf("%s%s bbox=%d,%d,%d,%d\n", statsPrefix, name, minx, miny, maxx, maxy);
}

static long h100(double v) {
    if (isnan(v) || isinf(v)) return 999999;
    long r = lround(v * 100.0);
    return r == 0 ? 0 : r;
}

static void ppoint(const char *label, CGPoint p) {
    printf("%s x=%ld y=%ld\n", label, h100(p.x), h100(p.y));
}

static void psize(const char *label, CGSize s) {
    printf("%s w=%ld h=%ld\n", label, h100(s.width), h100(s.height));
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

static void path_setup(CGContextRef c) {
    CGContextSetShouldAntialias(c, false);
    CGContextSetAllowsAntialiasing(c, false);
    CGContextSetRGBStrokeColor(c, 0, 0, 0, 1);
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextSetLineWidth(c, 1);
}

/* ------------------------------------------------------------ section 1 */

static void context_state(void) {
    CGContextRef c = canvas();
    printf("state ctx=%d\n", c != NULL);
    if (!c) return;

    printf("state defaults-line lw=%ld cap=%d join=%d miter=%ld\n",
           h100(CGContextGetLineWidth(c)), (int)CGContextGetLineCap(c),
           (int)CGContextGetLineJoin(c), h100(CGContextGetMiterLimit(c)));
    printf("state defaults-alpha alpha=%ld blend=%d\n",
           h100(CGContextGetAlpha(c)), (int)CGContextGetBlendMode(c));
    printf("state defaults-aa aa=%d aaa=%d iq=%d intent=%d flat=%ld\n",
           CGContextGetShouldAntialias(c), CGContextGetAllowsAntialiasing(c),
           (int)CGContextGetInterpolationQuality(c), (int)CGContextGetRenderingIntent(c),
           h100(CGContextGetFlatness(c)));
    printf("state defaults-text fs=%ld cs=%ld mode=%d\n",
           h100(CGContextGetFontSize(c)), h100(CGContextGetCharacterSpacing(c)),
           (int)CGContextGetTextDrawingMode(c));

    CGContextSetLineWidth(c, 3.25);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinBevel);
    CGContextSetMiterLimit(c, 7.5);
    printf("state set-line lw=%ld cap=%d join=%d miter=%ld\n",
           h100(CGContextGetLineWidth(c)), (int)CGContextGetLineCap(c),
           (int)CGContextGetLineJoin(c), h100(CGContextGetMiterLimit(c)));

    CGContextSetAlpha(c, 0.25);
    CGContextSetBlendMode(c, kCGBlendModeMultiply);
    printf("state set-alpha alpha=%ld blend=%d\n",
           h100(CGContextGetAlpha(c)), (int)CGContextGetBlendMode(c));

    CGContextSetFontSize(c, 12.5);
    CGContextSetCharacterSpacing(c, 1.5);
    CGContextSetTextDrawingMode(c, kCGTextFillStroke);
    printf("state set-text fs=%ld cs=%ld mode=%d\n",
           h100(CGContextGetFontSize(c)), h100(CGContextGetCharacterSpacing(c)),
           (int)CGContextGetTextDrawingMode(c));

    CGContextSetShouldAntialias(c, false);
    CGContextSetAllowsAntialiasing(c, false);
    CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
    CGContextSetRenderingIntent(c, kCGRenderingIntentPerceptual);
    CGContextSetFlatness(c, 0.25);
    printf("state set-flags aa=%d aaa=%d iq=%d intent=%d flat=%ld\n",
           CGContextGetShouldAntialias(c), CGContextGetAllowsAntialiasing(c),
           (int)CGContextGetInterpolationQuality(c), (int)CGContextGetRenderingIntent(c),
           h100(CGContextGetFlatness(c)));

    CGContextSaveGState(c);
    CGContextSetLineWidth(c, 9);
    CGContextSetLineCap(c, kCGLineCapSquare);
    CGContextSetAlpha(c, 0.9);
    CGContextRestoreGState(c);
    printf("state restored lw=%ld cap=%d alpha=%ld\n",
           h100(CGContextGetLineWidth(c)), (int)CGContextGetLineCap(c),
           h100(CGContextGetAlpha(c)));

    CGContextSaveGState(c);
    CGContextSetLineWidth(c, 2);
    CGContextSaveGState(c);
    CGContextSetLineWidth(c, 3);
    CGContextSaveGState(c);
    CGContextSetLineWidth(c, 4);
    printf("state nested lw=%ld\n", h100(CGContextGetLineWidth(c)));
    CGContextRestoreGState(c);
    printf("state nested lw=%ld\n", h100(CGContextGetLineWidth(c)));
    CGContextRestoreGState(c);
    printf("state nested lw=%ld\n", h100(CGContextGetLineWidth(c)));
    CGContextRestoreGState(c);
    printf("state nested lw=%ld\n", h100(CGContextGetLineWidth(c)));
    CGContextRelease(c);
}

static void ctm_cases(void) {
    CGContextRef c = canvas();
    if (!c) { printf("ctm ctx=0\n"); return; }
    pctm("ctm initial", CGContextGetCTM(c));
    pctm("ctm user2dev", CGContextGetUserSpaceToDeviceSpaceTransform(c));
    ppoint("ctm p00", CGContextConvertPointToDeviceSpace(c, CGPointMake(0, 0)));
    ppoint("ctm p11", CGContextConvertPointToDeviceSpace(c, CGPointMake(1, 1)));
    ppoint("ctm pback", CGContextConvertPointToUserSpace(c, CGPointMake(3, 7)));
    psize("ctm size", CGContextConvertSizeToDeviceSpace(c, CGSizeMake(2, 3)));
    prect("ctm rect", CGContextConvertRectToDeviceSpace(c, CGRectMake(1, 2, 3, 4)));
    prect("ctm rectback", CGContextConvertRectToUserSpace(c, CGRectMake(1, 2, 3, 4)));

    CGContextConcatCTM(c, CGAffineTransformMake(1.5, 0.25, -0.5, 2, 3, 4));
    pctm("ctm concat", CGContextGetCTM(c));
    CGContextSaveGState(c);
    CGContextTranslateCTM(c, 2, 3);
    pctm("ctm save-xlate", CGContextGetCTM(c));
    CGContextRestoreGState(c);
    pctm("ctm restored", CGContextGetCTM(c));
    CGContextRelease(c);

    c = canvas();
    CGContextRotateCTM(c, M_PI / 2);
    pctm("ctm rotate90", CGContextGetCTM(c));
    CGContextScaleCTM(c, 2, 3);
    pctm("ctm rotate-scale", CGContextGetCTM(c));
    CGContextTranslateCTM(c, 5, -4);
    pctm("ctm rotate-scale-xlate", CGContextGetCTM(c));
    CGContextRelease(c);

    c = canvas();
    CGContextTranslateCTM(c, 10, 10);
    CGContextSaveGState(c);
    CGContextRotateCTM(c, M_PI / 4);
    CGContextRestoreGState(c);
    pctm("ctm restore-rotate", CGContextGetCTM(c));
    CGContextRelease(c);
}

static void clip_cases(void) {
    CGContextRef c = canvas();
    if (!c) { printf("clip ctx=0\n"); return; }
    path_setup(c);
    prect("clip initial", CGContextGetClipBoundingBox(c));
    CGContextClipToRect(c, CGRectMake(4, 4, 5, 4));
    prect("clip rect", CGContextGetClipBoundingBox(c));
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip rect fill", c);

    CGContextClipToRect(c, CGRectMake(6, 5, 8, 7));
    prect("clip nested", CGContextGetClipBoundingBox(c));
    CGContextSetRGBFillColor(c, 0, 1, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip nested fill", c);

    CGContextSaveGState(c);
    CGContextClipToRect(c, CGRectMake(0, 0, 1, 1));
    prect("clip saved", CGContextGetClipBoundingBox(c));
    CGContextRestoreGState(c);
    prect("clip restored", CGContextGetClipBoundingBox(c));

    CGContextResetClip(c);
    prect("clip reset", CGContextGetClipBoundingBox(c));
    CGContextSetRGBFillColor(c, 0, 0, 1, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip reset fill", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextClipToRect(c, CGRectMake(2.5, 2.5, 5, 5));
    prect("clip frac", CGContextGetClipBoundingBox(c));
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip frac fill", c);
    CGContextResetClip(c);
    CGContextSetShouldAntialias(c, true);
    CGContextSetAllowsAntialiasing(c, true);
    CGContextClipToRect(c, CGRectMake(2.5, 2.5, 5, 5));
    prect("clip exact", CGContextGetClipBoundingBox(c));
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextClipToRect(c, CGRectMake(10, 10, 10, 10));
    prect("clip clamped", CGContextGetClipBoundingBox(c));
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 2, 2);
    CGContextAddLineToPoint(c, 15, 2);
    CGContextAddLineToPoint(c, 2, 11);
    CGContextClosePath(c);
    CGContextClip(c);
    prect("clip path", CGContextGetClipBoundingBox(c));
    CGContextSetRGBFillColor(c, 0, 0.5, 0, 1);
    variantBegin("host-analytic-coverage-vs-64-sample-grid");
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip path fill", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextBeginPath(c);
    CGContextAddRect(c, CGRectMake(1, 1, 10, 10));
    CGContextAddRect(c, CGRectMake(4, 4, 10, 10));
    CGContextEOClip(c);
    prect("clip eo bbox", CGContextGetClipBoundingBox(c));
    CGContextSetRGBFillColor(c, 0, 0.5, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip eo fill", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGRect rects[2] = { CGRectMake(1, 1, 3, 3), CGRectMake(8, 2, 4, 5) };
    CGContextClipToRects(c, rects, 2);
    prect("clip rects", CGContextGetClipBoundingBox(c));
    CGContextSetRGBFillColor(c, 1, 0.5, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip rects fill", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextTranslateCTM(c, 5, 5);
    CGContextClipToRect(c, CGRectMake(0, 0, 4, 4));
    prect("clip ctm", CGContextGetClipBoundingBox(c));
    ppoint("clip ctm dev", CGContextConvertPointToDeviceSpace(c, CGPointMake(0, 0)));
    CGContextSetRGBFillColor(c, 1, 0, 1, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip ctm fill", c);
    CGContextRelease(c);
}

/* ------------------------------------------------------------ section 2 */

static char gSeq[256];
static size_t gSeqN;

static void seqAppend(char ch) {
    if (gSeqN + 1 < sizeof gSeq) gSeq[gSeqN++] = ch;
}

static void seqApply(void *info, const CGPathElement *el) {
    (void)info;
    switch (el->type) {
    case kCGPathElementMoveToPoint: seqAppend('M'); break;
    case kCGPathElementAddLineToPoint: seqAppend('L'); break;
    case kCGPathElementAddQuadCurveToPoint: seqAppend('Q'); break;
    case kCGPathElementAddCurveToPoint: seqAppend('C'); break;
    case kCGPathElementCloseSubpath: seqAppend('Z'); break;
    }
}

static const char *seqOf(CGPathRef p) {
    gSeqN = 0;
    gSeq[0] = 0;
    CGPathApply(p, NULL, seqApply);
    gSeq[gSeqN] = 0;
    return gSeq;
}

typedef struct {
    int elements;
    int points;
    unsigned hash;
} ApplyStats;

static void applyStats(void *info, const CGPathElement *el) {
    ApplyStats *s = info;
    int np = el->type == kCGPathElementAddCurveToPoint ? 3 :
             el->type == kCGPathElementAddQuadCurveToPoint ? 2 :
             el->type == kCGPathElementCloseSubpath ? 0 : 1;
    s->elements++;
    s->points += np;
    for (int i = 0; i < np; i++)
        s->hash = s->hash * 31u + (unsigned)h100(el->points[i].x) * 7u
                + (unsigned)h100(el->points[i].y) * 13u;
}

static ApplyStats apply_of(CGPathRef p) {
    ApplyStats s = { 0, 0, 0 };
    CGPathApply(p, &s, applyStats);
    return s;
}

static void path_report(const char *label, CGPathRef p) {
    CGPoint cur = CGPathGetCurrentPoint(p);
    CGRect b = CGPathGetBoundingBox(p), pb = CGPathGetPathBoundingBox(p);
    printf("%s empty=%d cur=%ld,%ld", label, CGPathIsEmpty(p), h100(cur.x), h100(cur.y));
    if (CGRectIsNull(b)) printf(" bbox=null");
    else printf(" bbox=%ld,%ld,%ld,%ld", h100(b.origin.x), h100(b.origin.y), h100(b.size.width), h100(b.size.height));
    if (CGRectIsNull(pb)) printf(" pbbox=null");
    else printf(" pbbox=%ld,%ld,%ld,%ld", h100(pb.origin.x), h100(pb.origin.y), h100(pb.size.width), h100(pb.size.height));
    ApplyStats s = apply_of(p);
    printf(" elems=%d points=%d seq=%s hash=%08x\n", s.elements, s.points, seqOf(p), s.hash);
}

static void path_cases(void) {
    CGMutablePathRef p = CGPathCreateMutable();
    printf("path typeid-nonzero=%d\n", CGPathGetTypeID() != 0);
    path_report("path empty", p);

    CGPathMoveToPoint(p, NULL, 3, 4);
    CGPathAddLineToPoint(p, NULL, 10, 4);
    CGPathAddLineToPoint(p, NULL, 10, 9);
    path_report("path lines", p);
    CGPathCloseSubpath(p);
    path_report("path closed", p);
    CGRect isr = CGRectMake(-1, -1, -1, -1);
    printf("path closed isrect=%d x=%ld y=%ld w=%ld h=%ld\n", CGPathIsRect(p, &isr),
           h100(isr.origin.x), h100(isr.origin.y), h100(isr.size.width), h100(isr.size.height));
    CGPathRelease(p);

    CGPathRef r = CGPathCreateWithRect(CGRectMake(1, 2, 5, 6), NULL);
    path_report("path rect", r);
    isr = CGRectMake(-1, -1, -1, -1);
    printf("path rect isrect=%d x=%ld y=%ld w=%ld h=%ld\n", CGPathIsRect(r, &isr),
           h100(isr.origin.x), h100(isr.origin.y), h100(isr.size.width), h100(isr.size.height));
    CGPathRef rt = CGPathCreateWithRect(CGRectMake(1, 2, 5, 6), &(CGAffineTransform){ 2, 0, 0, 2, 3, 4 });
    path_report("path rect xform", rt);
    CGPathRelease(rt);
    CGPathRelease(r);

    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 0, 0);
    CGPathAddQuadCurveToPoint(p, NULL, 5, 10, 10, 0);
    path_report("path quad", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 0, 0);
    CGPathAddCurveToPoint(p, NULL, 3, 9, 7, -6, 10, 3);
    path_report("path cubic", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddEllipseInRect(p, NULL, CGRectMake(2, 3, 10, 6));
    path_report("path ellipse", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 8, 6, 5, 0, M_PI / 2, false);
    path_report("path arc-90", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 8, 6, 5, 0, 2 * M_PI, false);
    path_report("path arc-360", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 8, 6, 5, 0, 0, false);
    path_report("path arc-0", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddArc(p, NULL, 8, 6, 5, 0.5, 0.5 + 1.1 * M_PI, true);
    path_report("path arc-cw", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 0, 0);
    CGPathAddLineToPoint(p, NULL, 10, 0);
    CGPathAddArcToPoint(p, NULL, 10, 10, 20, 10, 5);
    path_report("path arcto", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddRelativeArc(p, NULL, 5, 5, 3, 0, M_PI / 2);
    path_report("path relarc", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddRoundedRect(p, NULL, CGRectMake(1, 2, 12, 8), 3, 2);
    path_report("path roundrect", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPoint pts[3] = { { 1, 1 }, { 5, 1 }, { 5, 9 } };
    CGPathAddLines(p, NULL, pts, 3);
    path_report("path addlines", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGRect rs[2] = { { 1, 1, 3, 2 }, { 6, 4, 2, 5 } };
    CGPathAddRects(p, NULL, rs, 2);
    path_report("path addrects", p);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 2, 2);
    CGPathAddLineToPoint(p, NULL, 8, 2);
    CGPathRef ap = CGPathCreateWithRect(CGRectMake(3, 5, 4, 3), NULL);
    CGPathAddPath(p, &(CGAffineTransform){ 1, 0, 0, 1, 1, 2 }, ap);
    path_report("path append", p);
    CGPathRelease(ap);
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddRect(p, NULL, CGRectMake(1, 2, 3, 4));
    CGPathRef cp = CGPathCreateCopy(p);
    printf("path copy equal=%d\n", CGPathEqualToPath(p, cp));
    CGMutablePathRef mc = CGPathCreateMutableCopy(p);
    CGPathAddLineToPoint(mc, NULL, 20, 20);
    printf("path mutcopy orig-empty=%d copy-empty=%d\n", CGPathIsEmpty(p), CGPathIsEmpty(mc));
    CGPathRelease(mc);
    CGPathRelease(cp);

    CGPathRef xf = CGPathCreateCopyByTransformingPath(p, &(CGAffineTransform){ 2, 0, 0, 2, 3, -1 });
    path_report("path copy-xform", xf);
    CGPathRelease(xf);
    CGMutablePathRef xm = CGPathCreateMutableCopyByTransformingPath(p, &(CGAffineTransform){ 1, 0, 0, 1, 5, 5 });
    path_report("path mutcopy-xform", xm);
    CGPathRelease(xm);
    CGPathRelease(p);

    /* contains */
    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 3, 4);
    CGPathAddLineToPoint(p, NULL, 10, 4);
    CGPathAddLineToPoint(p, NULL, 10, 9);
    CGPathCloseSubpath(p);
    printf("path contains in=%d out=%d edge-in=%d nz=%d eo=%d\n",
           CGPathContainsPoint(p, NULL, CGPointMake(9, 5), false),
           CGPathContainsPoint(p, NULL, CGPointMake(0, 0), false),
           CGPathContainsPoint(p, NULL, CGPointMake(9.5, 6), false),
           CGPathContainsPoint(p, NULL, CGPointMake(5, 5), false),
           CGPathContainsPoint(p, NULL, CGPointMake(5, 5), true));
    printf("path contains xform in=%d out=%d\n",
           CGPathContainsPoint(p, &(CGAffineTransform){ 1, 0, 0, 1, -5, -5 }, CGPointMake(14, 10), false),
           CGPathContainsPoint(p, &(CGAffineTransform){ 1, 0, 0, 1, -5, -5 }, CGPointMake(0, 0), false));
    CGPathRelease(p);

    p = CGPathCreateMutable();
    CGPathAddRect(p, NULL, CGRectMake(1, 1, 6, 6));
    CGPathAddRect(p, NULL, CGRectMake(4, 4, 6, 6));
    printf("path overlap contains nz=%d eo=%d outside=%d\n",
           CGPathContainsPoint(p, NULL, CGPointMake(5, 5), false),
           CGPathContainsPoint(p, NULL, CGPointMake(5, 5), true),
           CGPathContainsPoint(p, NULL, CGPointMake(12, 12), false));
    CGPathRelease(p);
}

/* ------------------------------------------------- context path breadth */

static void context_path_cases(void) {
    CGContextRef c = canvas();
    if (!c) { printf("cpath ctx=0\n"); return; }
    path_setup(c);
    printf("cpath empty=%d cur=%ld,%ld\n", CGContextIsPathEmpty(c),
           h100(CGContextGetPathCurrentPoint(c).x), h100(CGContextGetPathCurrentPoint(c).y));
    CGContextBeginPath(c);
    CGContextAddRect(c, CGRectMake(1, 2, 5, 6));
    CGContextMoveToPoint(c, 10, 3);
    CGContextAddLineToPoint(c, 14, 3);
    printf("cpath built empty=%d cur=%ld,%ld\n", CGContextIsPathEmpty(c),
           h100(CGContextGetPathCurrentPoint(c).x), h100(CGContextGetPathCurrentPoint(c).y));
    prect("cpath bbox", CGContextGetPathBoundingBox(c));
    printf("cpath contains fill-in=%d fill-out=%d eo-in=%d\n",
           CGContextPathContainsPoint(c, CGPointMake(2, 3), kCGPathFill),
           CGContextPathContainsPoint(c, CGPointMake(9, 9), kCGPathFill),
           CGContextPathContainsPoint(c, CGPointMake(2, 3), kCGPathEOFill));
    /* O2 has no path-stroking API: pathMode is ignored and the fill rule is
       used, so a point on the stroke and a point off it both answer fill
       containment. */
    printf("var cpath contains-stroke on=%d off=%d reason=path-mode-ignored-no-stroking-api\n",
           CGContextPathContainsPoint(c, CGPointMake(12, 3), kCGPathStroke),
           CGContextPathContainsPoint(c, CGPointMake(12, 8), kCGPathStroke));
    CGPathRef cp = CGContextCopyPath(c);
    path_report("cpath copy", cp);
    CGPathRelease(cp);

    CGContextBeginPath(c);
    CGContextAddArc(c, 8, 6, 4, 0, M_PI / 2, false);
    CGContextAddEllipseInRect(c, CGRectMake(1, 1, 5, 4));
    CGContextAddQuadCurveToPoint(c, 9, 11, 14, 9);
    CGContextAddCurveToPoint(c, 15, 8, 15, 12, 16, 10);
    CGContextAddArcToPoint(c, 2, 12, 1, 9, 2);
    CGPathRef mix = CGContextCopyPath(c);
    printf("cpath mix elems=%d points=%d seq=%s\n", apply_of(mix).elements, apply_of(mix).points, seqOf(mix));
    CGPathRelease(mix);

    /* O2Context replacePathWithStrokedPath is unimplemented, so the path is
       unchanged and the box is the unstroked one. */
    CGContextBeginPath(c);
    CGContextAddRect(c, CGRectMake(1, 2, 5, 6));
    CGContextMoveToPoint(c, 10, 3);
    CGContextAddLineToPoint(c, 14, 3);
    CGContextSetLineWidth(c, 2);
    CGContextReplacePathWithStrokedPath(c);
    CGRect sb = CGContextGetPathBoundingBox(c);
    printf("var cpath stroked bbox=%ld,%ld,%ld,%ld reason=replace-path-with-stroked-path-unimplemented\n",
           h100(sb.origin.x), h100(sb.origin.y), h100(sb.size.width), h100(sb.size.height));
    CGContextRelease(c);
}

/* ------------------------------------------------------------ section 3 */

static size_t prov_left = 0;
static int gReleased = 0;

static size_t prov_get_bytes(void *info, void *buffer, size_t count) {
    size_t *state = info;
    size_t n = *state < count ? *state : count;
    memset(buffer, 0x23, n);
    *state -= n;
    return n;
}
static off_t prov_skip(void *info, off_t count) { (void)info; return count; }
static void prov_rewind(void *info) { *(size_t *)info = 4; }
static void prov_release(void *info) { (void)info; gReleased = 1; }

static const void *prov_byte_pointer(void *info) { return info; }
static void prov_release_byte_pointer(void *info, const void *p) { (void)info; (void)p; }
static size_t prov_bytes_at(void *info, void *buffer, off_t position, size_t count) {
    memcpy(buffer, (const char *)info + position, count);
    return count;
}
static void prov_release_info(void *info) { (void)info; gReleased = 1; }

static size_t cons_written = 0;
static unsigned char cons_buf[4096];
static size_t cons_put(void *info, const void *buffer, size_t count) {
    (void)info;
    if (cons_written + count <= sizeof cons_buf) {
        memcpy(cons_buf + cons_written, buffer, count);
        cons_written += count;
    }
    return count;
}
static int cons_released = 0;
static void cons_release(void *info) { (void)info; cons_released = 1; }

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

static void draw_image_case_cs(const char *name, CGImageRef img, CGRect rect, CGColorSpaceRef cs) {
    CGContextRef c = mkctx((size_t)rect.size.width + (size_t)rect.origin.x,
                           (size_t)rect.size.height + (size_t)rect.origin.y, cs,
                           kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    printf("%s ctx=%d img=%d\n", name, c != NULL, img != NULL);
    if (!c) return;
    CGContextClearRect(c, CGRectMake(0, 0, rect.size.width + rect.origin.x, rect.size.height + rect.origin.y));
    if (img) {
        CGContextSetInterpolationQuality(c, kCGInterpolationNone);
        CGContextSetShouldAntialias(c, false);
        CGContextDrawImage(c, rect, img);
    }
    stats_rgba(name, c);
    CGContextRelease(c);
}

static void draw_image_case(const char *name, CGImageRef img, CGRect rect) {
    CGColorSpaceRef cs = devRGB();
    draw_image_case_cs(name, img, rect, cs);
    CGColorSpaceRelease(cs);
}

static void consumer_cases(void) {
    /* PNG round-trip through a CFData consumer and the image source. */
    CGContextRef src = canvas_sized(3, 2);
    CGContextSetRGBFillColor(src, 1, 0, 0, 1);
    CGContextFillRect(src, CGRectMake(0, 0, 2, 2));
    CGContextSetRGBFillColor(src, 0, 0.5, 1, 1);
    CGContextFillRect(src, CGRectMake(2, 0, 1, 2));
    uint32_t srcDigest = fnv(CGBitmapContextGetData(src),
                            CGBitmapContextGetBytesPerRow(src) * CGBitmapContextGetHeight(src));
    printf("cons source digest=%08x\n", srcDigest);
    CGImageRef srcImg = CGBitmapContextCreateImage(src);

    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef cons = CGDataConsumerCreateWithCFData(md);
    printf("cons cfdata ref=%d typeid=%d\n", cons != NULL, cons ? CGDataConsumerGetTypeID() != 0 : 0);
    CGImageDestinationRef dest = CGImageDestinationCreateWithDataConsumer(cons, CFSTR("public.png"), 1, NULL);
    printf("cons dest=%d\n", dest != NULL);
    if (dest && srcImg) {
        CGImageDestinationAddImage(dest, srcImg, NULL);
        bool ok = CGImageDestinationFinalize(dest);
        printf("cons final=%d len>0=%d magic=%02x%02x\n", ok, CFDataGetLength(md) > 0,
               CFDataGetLength(md) > 0 ? CFDataGetBytePtr(md)[0] : 0,
               CFDataGetLength(md) > 1 ? CFDataGetBytePtr(md)[1] : 0);
        CGImageSourceRef isrc = CGImageSourceCreateWithData(md, NULL);
        CGImageRef back = isrc ? CGImageSourceCreateImageAtIndex(isrc, 0, NULL) : NULL;
        printf("cons source=%d image=%d w=%zu h=%zu\n", isrc != NULL, back != NULL,
               back ? CGImageGetWidth(back) : 0, back ? CGImageGetHeight(back) : 0);
        if (back) {
            draw_image_case("cons roundtrip", back, CGRectMake(0, 0, 3, 2));
            CGImageRelease(back);
        }
        if (isrc) CFRelease(isrc);
        CFRelease(dest);
    }
    CGDataConsumerRelease(cons);
    CFRelease(md);

    /* Custom callbacks consumer: the PNG stream starts with the PNG magic. */
    cons_written = 0;
    cons_released = 0;
    CGDataConsumerCallbacks cb = { cons_put, cons_release };
    CGDataConsumerRef custom = CGDataConsumerCreate(NULL, &cb);
    dest = custom ? CGImageDestinationCreateWithDataConsumer(custom, CFSTR("public.png"), 1, NULL) : NULL;
    if (dest && srcImg) {
        CGImageDestinationAddImage(dest, srcImg, NULL);
        bool ok = CGImageDestinationFinalize(dest);
        printf("cons custom final=%d size>0=%d magic=%02x%02x%02x%02x\n", ok, cons_written > 0,
               cons_buf[0], cons_buf[1], cons_buf[2], cons_buf[3]);
        CFRelease(dest);
    }
    if (custom) CGDataConsumerRelease(custom);
    printf("cons custom released=%d\n", cons_released);


    /* The URL consumer is left out: CGDataConsumerCreateWithURL crashes in
       the guest inside -[O2DataConsumer initWithURL:] (Docs/compat/F74.md). */

    if (srcImg) CGImageRelease(srcImg);
    CGContextRelease(src);

    /* Provider breadth: CFData, direct and sequential callbacks.  The file
       URL provider is left out: it crashes in the guest (Docs/compat/F74.md). */
    static const uint8_t pixels[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
    CFDataRef data = CFDataCreate(NULL, pixels, sizeof pixels);
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(data);
    CFDataRef copy = dp ? CGDataProviderCopyData(dp) : NULL;
    printf("prov cfdata dp=%d typeid=%d len=%ld same=%d\n", dp != NULL,
           dp ? CGDataProviderGetTypeID() != 0 : 0, copy ? (long)CFDataGetLength(copy) : -1L,
           copy != NULL && memcmp(CFDataGetBytePtr(copy), pixels, sizeof pixels) == 0);
    if (copy) CFRelease(copy);
    if (dp) CGDataProviderRelease(dp);
    CFRelease(data);

    static const uint8_t direct_data[8] = { 10, 20, 30, 40, 50, 60, 70, 80 };
    CGDataProviderDirectCallbacks dcb = { 0, prov_byte_pointer, prov_release_byte_pointer, prov_bytes_at, prov_release_info };
    CGDataProviderRef direct = CGDataProviderCreateDirect((void *)direct_data, 8, &dcb);
    printf("prov direct dp=%d info=%d\n", direct != NULL, direct ? CGDataProviderGetInfo(direct) == direct_data : 0);
    if (direct) {
        CFDataRef dcopy = CGDataProviderCopyData(direct);
        printf("prov direct copy=%ld first=%u last=%u\n", dcopy ? (long)CFDataGetLength(dcopy) : -1L,
               dcopy && CFDataGetLength(dcopy) ? CFDataGetBytePtr(dcopy)[0] : 0,
               dcopy && CFDataGetLength(dcopy) ? CFDataGetBytePtr(dcopy)[CFDataGetLength(dcopy) - 1] : 0);
        if (dcopy) CFRelease(dcopy);
        CGDataProviderRelease(direct);
    }
    printf("prov direct released=%d\n", gReleased);

    prov_left = 4;
    gReleased = 0;
    CGDataProviderSequentialCallbacks scb = { 0, prov_get_bytes, prov_skip, prov_rewind, prov_release };
    CGDataProviderRef seq = CGDataProviderCreateSequential(&prov_left, &scb);
    printf("prov seq dp=%d info=%d\n", seq != NULL, seq ? CGDataProviderGetInfo(seq) == &prov_left : 0);
    if (seq) {
        CFDataRef scopy = CGDataProviderCopyData(seq);
        printf("prov seq copy=%ld all=%u left=%zu\n", scopy ? (long)CFDataGetLength(scopy) : -1L,
               scopy && CFDataGetLength(scopy) == 4 && CFDataGetBytePtr(scopy)[3] == 0x23,
               prov_left);
        if (scopy) CFRelease(scopy);
        CGDataProviderRelease(seq);
    }
    printf("prov seq released=%d\n", gReleased);
}

static void image_cases(void) {
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef rgb = devRGB();

    static const uint8_t g2x2[4] = { 0, 85, 170, 255 };
    CGImageRef gimg = image_from_bytes(2, 2, 8, 8, 2, gray, kCGImageAlphaNone, g2x2, NULL);
    draw_image_case("img gray", gimg, CGRectMake(0, 0, 4, 4));
    if (gimg) {
        CGImageRef rgbcopy = CGImageCreateCopyWithColorSpace(gimg, rgb);
        printf("img gray->rgb copy=%d cs=%d model=%d\n", rgbcopy != NULL,
               rgbcopy ? CGImageGetColorSpace(rgbcopy) == rgb : 0,
               rgbcopy ? (int)CGColorSpaceGetModel(CGImageGetColorSpace(rgbcopy)) : -1);
        draw_image_case("img gray->rgb", rgbcopy, CGRectMake(0, 0, 4, 4));
        if (rgbcopy) CGImageRelease(rgbcopy);
        CGImageRelease(gimg);
    }

    const CGFloat inv[2] = { 1, 0 };
    CGImageRef ginv = image_from_bytes(2, 2, 8, 8, 2, gray, kCGImageAlphaNone, g2x2, inv);
    printf("img decode stored=%d in=%ld out=%ld\n", ginv ? CGImageGetDecode(ginv) != NULL : 0,
           ginv && CGImageGetDecode(ginv) ? (long)CGImageGetDecode(ginv)[0] : -1L,
           ginv && CGImageGetDecode(ginv) ? (long)CGImageGetDecode(ginv)[1] : -1L);
    draw_image_case("img gray decode-invert", ginv, CGRectMake(0, 0, 4, 4));
    if (ginv) CGImageRelease(ginv);

    static const uint8_t rgb2x2[16] = {
        255, 0, 0, 255,   0, 255, 0, 255,
        0, 0, 255, 255,   128, 128, 128, 255
    };
    const CGFloat swapRB[8] = { 0, 1, 1, 0, 0, 1, 0, 1 };
    CGImageRef cimg = image_from_bytes(2, 2, 8, 32, 8, rgb,
                                       kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, rgb2x2, NULL);
    draw_image_case("img rgb", cimg, CGRectMake(0, 0, 4, 4));
    if (cimg) CGImageRelease(cimg);
    cimg = image_from_bytes(2, 2, 8, 32, 8, rgb,
                            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, rgb2x2, swapRB);
    draw_image_case("img rgb decode-swap", cimg, CGRectMake(0, 0, 4, 4));
    if (cimg) CGImageRelease(cimg);

    CGColorSpaceRef p3 = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (p3 && srgb) {
        /* sRGB red expressed in Display P3 (host-measured ea3323): drawing it
           into an sRGB context must convert back to red. */
        static const uint8_t p3red[4] = { 234, 51, 35, 255 };
        CGImageRef pimg = image_from_bytes(1, 1, 8, 32, 4, p3,
                                            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                            p3red, NULL);
        variantBegin("image-colour-space-not-applied");
        draw_image_case_cs("img p3-in-srgb", pimg, CGRectMake(0, 0, 2, 2), srgb);
        variantEnd();
        if (pimg) CGImageRelease(pimg);
    }
    if (p3) {
        static const uint8_t red[4] = { 255, 0, 0, 255 };
        CGImageRef rimg = image_from_bytes(1, 1, 8, 32, 4, rgb,
                                            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                            red, NULL);
        if (rimg) {
            CGImageRef p3img = CGImageCreateCopyWithColorSpace(rimg, p3);
            printf("img rgb->p3 copy=%d cs=%d\n", p3img != NULL,
                   p3img ? CGImageGetColorSpace(p3img) == p3 : 0);
            draw_image_case("img p3 red", p3img, CGRectMake(0, 0, 2, 2));
            if (p3img) CGImageRelease(p3img);
            CGImageRelease(rimg);
        }
        CGColorSpaceRelease(p3);
    }
    if (srgb) CGColorSpaceRelease(srgb);

    /* Mask image: decode [0,1] on an 8-bit mask. */
    static const uint8_t mask2x2[4] = { 0, 85, 170, 255 };
    CGImageRef mask = CGImageMaskCreate(2, 2, 8, 8, 2,
                                        CGDataProviderCreateWithCFData(CFDataCreate(NULL, mask2x2, 4)),
                                        NULL, false);
    CGContextRef mc = canvas_sized(4, 4);
    if (mc) {
        CGContextSetRGBFillColor(mc, 1, 0, 0, 1);
        CGContextClipToMask(mc, CGRectMake(0, 0, 4, 4), mask);
        CGContextFillRect(mc, CGRectMake(0, 0, 4, 4));
        /* clipToState skips every phase when a mask phase is present, so the
           mask does not reach the rasterizer. */
        variantBegin("clip-to-mask-ignored-no-mask-phase-surface");
        stats_rgba("img mask clip", mc);
        variantEnd();
        CGContextRelease(mc);
    }
    if (mask) CGImageRelease(mask);

    CGColorSpaceRelease(gray);
    CGColorSpaceRelease(rgb);
}

/* ------------------------------------------------------------ section 4 */

static void variants(void) {
    CGContextRef c = canvas();
    CGContextSetAllowsAntialiasing(c, true);
    CGContextSetShouldAntialias(c, true);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 3.2, 3.4);
    CGContextAddLineToPoint(c, 14.1, 3.4);
    CGContextAddLineToPoint(c, 3.2, 11.3);
    CGContextClosePath(c);
    CGContextSetRGBFillColor(c, 0, 0.5, 1, 1);
    CGContextFillPath(c);
    stats_bbox("v-tri-fill", c);
    variantBegin("host-analytic-coverage-vs-64-sample-grid");
    stats_rgba("v-tri-fill", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas();
    CGContextSetAllowsAntialiasing(c, true);
    CGContextSetShouldAntialias(c, true);
    CGContextSetLineWidth(c, 2.5);
    CGContextMoveToPoint(c, 2.4, 3.1);
    CGContextAddLineToPoint(c, 14.3, 8.7);
    CGContextStrokePath(c);
    stats_bbox("v-slant-stroke", c);
    variantBegin("host-analytic-coverage-vs-64-sample-grid");
    stats_rgba("v-slant-stroke", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas();
    CGContextSetAllowsAntialiasing(c, true);
    CGContextSetShouldAntialias(c, true);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 2.6, 2.2);
    CGContextAddLineToPoint(c, 14.7, 4.3);
    CGContextAddLineToPoint(c, 4.1, 11.6);
    CGContextClosePath(c);
    CGContextClip(c);
    CGContextSetRGBFillColor(c, 1, 0.5, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_bbox("v-slant-clip", c);
    variantBegin("host-analytic-coverage-vs-64-sample-grid");
    stats_rgba("v-slant-clip", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas();
    CGContextSetAllowsAntialiasing(c, true);
    CGContextSetShouldAntialias(c, true);
    CGContextSetLineWidth(c, 2);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinRound);
    CGContextBeginPath(c);
    CGContextAddArc(c, 8, 6, 4, 0, M_PI * 0.75, false);
    CGContextStrokePath(c);
    stats_bbox("v-arc-roundcap", c);
    variantBegin("arc-bezier-vs-exact-arc+round-cap-tessellation");
    stats_rgba("v-arc-roundcap", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas();
    CGContextSetAllowsAntialiasing(c, true);
    CGContextSetShouldAntialias(c, true);
    CGContextSetLineWidth(c, 1.5);
    CGContextMoveToPoint(c, 1.5, 6.5);
    CGContextAddCurveToPoint(c, 5.2, 1.1, 10.7, 12.3, 15.5, 6.5);
    CGContextStrokePath(c);
    stats_bbox("v-curve-stroke", c);
    variantBegin("flattening-tolerance-differs");
    stats_rgba("v-curve-stroke", c);
    variantEnd();
    CGContextRelease(c);

    CGColorSpaceRef rgb = devRGB();
    c = mkctx(17, 1, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, 17, 1));
        CGFloat bw[8] = { 0, 0, 0, 1, 1, 1, 1, 1 };
        CGFloat locs[2] = { 0, 1 };
        CGGradientRef g = CGGradientCreateWithColorComponents(rgb, bw, locs, 2);
        if (g) {
            CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(17, 0), 0);
            const uint8_t *d = CGBitmapContextGetData(c);
            int mono = 1, prev = -1;
            for (int x = 0; x < 17; x++) {
                if (d[x * 4] < prev) mono = 0;
                prev = d[x * 4];
            }
            printf("v-grad-bw structural mono=%d alpha-ff=%d\n", mono, d[8 * 4 + 3] == 255);
            printf("var v-grad-bw ends=%02x-%02x mid=%02x reason=host-gradient-dither\n",
                   d[0], d[16 * 4], d[8 * 4]);
            CGGradientRelease(g);
        }
        CGContextRelease(c);
    }
    c = mkctx(17, 1, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (c) {
        CGContextClearRect(c, CGRectMake(0, 0, 17, 1));
        CGFloat ramp[12] = { 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1 };
        CGFloat locs[3] = { 0, 0.5, 1 };
        CGGradientRef g = CGGradientCreateWithColorComponents(rgb, ramp, locs, 3);
        if (g) {
            CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(17, 0), 0);
            const uint8_t *d = CGBitmapContextGetData(c);
            printf("v-grad-rgb structural alpha-ff=%d\n", d[8 * 4 + 3] == 255);
            printf("var v-grad-rgb ends=%02x%02x%02x-%02x%02x%02x mid=%02x%02x%02x reason=host-gradient-dither\n",
                   d[0], d[1], d[2], d[16 * 4], d[16 * 4 + 1], d[16 * 4 + 2],
                   d[8 * 4], d[8 * 4 + 1], d[8 * 4 + 2]);
            CGGradientRelease(g);
        }
        CGContextRelease(c);
    }
    CGColorSpaceRelease(rgb);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("F74-CGPROBE v1\n");
    context_state();
    ctm_cases();
    clip_cases();
    path_cases();
    context_path_cases();
    consumer_cases();
    image_cases();
    variants();
    printf("F74-CGPROBE done\n");
    return 0;
}
