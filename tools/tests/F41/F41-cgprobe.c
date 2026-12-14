/*
 * SPDX-License-Identifier: MPL-2.0
 * F41 differential probe: CoreGraphics offscreen breadth.
 * Each line is "<check> = <value>"; values print floats as %a so the
 * output is exact and comparable between the macOS host and ravynOS.
 * Build on the host against the SDK, in the guest against ravynOS.
 */
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 600
#endif
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

int main(void);

/* A crash in the guest must name where it happened: the signal, the fault
   address, the PC and main's runtime address (for the offline slide). */
static void crash_handler(int sig, siginfo_t *info, void *ctx) {
    ucontext_t *uc = (ucontext_t *)ctx;
    char buf[256];
#if defined(__arm64__)
    unsigned long pc = (unsigned long)uc->uc_mcontext->__ss.__pc;
#elif defined(__x86_64__)
    unsigned long pc = (unsigned long)uc->uc_mcontext->__ss.__rip;
#else
    unsigned long pc = 0;
#endif
    int n = snprintf(buf, sizeof buf, "F41-CRASH sig=%d addr=%p pc=%p main=%p\n",
                     sig, (void *)info->si_addr, (void *)pc, (void *)&main);
    if (n > 0)
        write(2, buf, (size_t)n);
    signal(sig, SIG_DFL);
    raise(sig);
}

static void install_crash_handler(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);
}

static void pr(const char *name, CGFloat v) { printf("%s = %a\n", name, (double)v); }
static void pb(const char *name, bool v) { printf("%s = %d\n", name, v ? 1 : 0); }
static void prc(const char *name, CGRect r) {
    printf("%s = [%a %a %a %a]\n", name, (double)r.origin.x, (double)r.origin.y,
           (double)r.size.width, (double)r.size.height);
}
static void prct(const char *name, CGRect r) {
    printf("%s = [%.9f %.9f %.9f %.9f]\n", name, (double)r.origin.x, (double)r.origin.y,
           (double)r.size.width, (double)r.size.height);
}
static void pp(const char *name, CGPoint p) {
    printf("%s = [%a %a]\n", name, (double)p.x, (double)p.y);
}
static void ps(const char *name, CGSize s) {
    printf("%s = [%a %a]\n", name, (double)s.width, (double)s.height);
}

static const CGRect R1 = {{1.5, -2.25}, {3.75, 4.5}};
static const CGRect R2 = {{-0.5, 1.0}, {2.0, 3.0}};
static const CGRect RNeg = {{2.0, 3.0}, {-1.5, -2.5}};
static const CGRect REmptyW = {{1, 2}, {0, 5}};
static const CGRect REmptyH = {{1, 2}, {5, 0}};
static const CGRect REmptyNeg = {{1, 2}, {-4, 5}};

static void geometry(void) {
    pr("minx", CGRectGetMinX(R1));
    pr("midx", CGRectGetMidX(R1));
    pr("maxx", CGRectGetMaxX(R1));
    pr("miny", CGRectGetMinY(R1));
    pr("midy", CGRectGetMidY(R1));
    pr("maxy", CGRectGetMaxY(R1));
    pr("width", CGRectGetWidth(R1));
    pr("height", CGRectGetHeight(R1));

    {
        CGPoint p = {1.0, 2.0}, q = {1.0, 2.0}, r = {1.0, 2.5};
        pb("peq", CGPointEqualToPoint(p, q));
        pb("peq2", CGPointEqualToPoint(p, r));
        CGSize s = {2, 3}, t = {2, 3}, u = {2, 4};
        pb("seq", CGSizeEqualToSize(s, t));
        pb("seq2", CGSizeEqualToSize(s, u));
        pb("req", CGRectEqualToRect(R1, R1));
        pb("req2", CGRectEqualToRect(R1, R2));
    }

    prc("std-neg", CGRectStandardize(RNeg));
    prc("std-null", CGRectStandardize(CGRectNull));
    prc("std-inf", CGRectStandardize(CGRectInfinite));
    prc("std-empty", CGRectStandardize(REmptyW));

    pb("isempty-w", CGRectIsEmpty(REmptyW));
    pb("isempty-h", CGRectIsEmpty(REmptyH));
    pb("isempty-neg", CGRectIsEmpty(REmptyNeg));
    pb("isempty-null", CGRectIsEmpty(CGRectNull));
    pb("isempty-inf", CGRectIsEmpty(CGRectInfinite));
    pb("isempty-zero", CGRectIsEmpty(CGRectZero));

    pb("isnull-null", CGRectIsNull(CGRectNull));
    pb("isnull-zero", CGRectIsNull(CGRectZero));
    pb("isnull-inf", CGRectIsNull(CGRectInfinite));
    pb("isinf-inf", CGRectIsInfinite(CGRectInfinite));
    pb("isinf-null", CGRectIsInfinite(CGRectNull));
    pb("isinf-big", CGRectIsInfinite(CGRectMake(0, 0, 1e300, 1)));

    prc("inset", CGRectInset(R1, 0.5, -1.0));
    prc("inset-big", CGRectInset(R1, 100, 100));
    prc("offset", CGRectOffset(R1, -1.25, 2.5));

    prc("integral", CGRectIntegral(R1));
    prc("integral-neg", CGRectIntegral(RNeg));
    prc("integral-empty", CGRectIntegral(REmptyW));
    prc("integral-null", CGRectIntegral(CGRectNull));
    prc("integral-inf", CGRectIntegral(CGRectInfinite));

    prc("union", CGRectUnion(R1, R2));
    prc("union-null-a", CGRectUnion(CGRectNull, R1));
    prc("union-null-b", CGRectUnion(R1, CGRectNull));
    prc("union-null-null", CGRectUnion(CGRectNull, CGRectNull));
    prc("union-empty", CGRectUnion(REmptyW, R1));
    prc("union-inf", CGRectUnion(R1, CGRectInfinite));

    prc("isect", CGRectIntersection(R1, R2));
    prc("isect-disjoint", CGRectIntersection(R1, CGRectMake(100, 100, 5, 5)));
    prc("isect-touch", CGRectIntersection(CGRectMake(0, 0, 10, 10), CGRectMake(10, 0, 10, 10)));
    prc("isect-null", CGRectIntersection(R1, CGRectNull));
    prc("isect-inf", CGRectIntersection(R1, CGRectInfinite));
    prc("isect-empty", CGRectIntersection(R1, REmptyW));

    {
        CGRect slice, rem;
        memset(&slice, 0xAA, sizeof slice);
        memset(&rem, 0xAA, sizeof rem);
        CGRectDivide(R1, &slice, &rem, 2.0, CGRectMinXEdge);
        prc("divide-x-slice", slice);
        prc("divide-x-rem", rem);
        CGRectDivide(R1, &slice, &rem, 2.0, CGRectMaxXEdge);
        prc("divide-maxx-slice", slice);
        prc("divide-maxx-rem", rem);
        CGRectDivide(R1, &slice, &rem, 1.0, CGRectMinYEdge);
        prc("divide-y-slice", slice);
        prc("divide-y-rem", rem);
        CGRectDivide(R1, &slice, &rem, 1.0, CGRectMaxYEdge);
        prc("divide-maxy-slice", slice);
        prc("divide-maxy-rem", rem);
        CGRectDivide(R1, &slice, &rem, 100.0, CGRectMinXEdge);
        prc("divide-big-slice", slice);
        prc("divide-big-rem", rem);
        CGRectDivide(R1, &slice, &rem, -2.0, CGRectMinXEdge);
        prc("divide-neg-slice", slice);
        prc("divide-neg-rem", rem);
        CGRectDivide(REmptyW, &slice, &rem, 2.0, CGRectMinXEdge);
        prc("divide-empty-slice", slice);
        prc("divide-empty-rem", rem);
    }

    pb("contains-pt-in", CGRectContainsPoint(R1, CGPointMake(2, 0)));
    pb("contains-pt-min", CGRectContainsPoint(R1, CGPointMake(1.5, -2.25)));
    pb("contains-pt-max", CGRectContainsPoint(R1, CGPointMake(5.25, 2.25)));
    pb("contains-pt-maxx", CGRectContainsPoint(R1, CGPointMake(5.25, 0)));
    pb("contains-pt-maxy", CGRectContainsPoint(R1, CGPointMake(2, 2.25)));
    pb("contains-pt-neg", CGRectContainsPoint(RNeg, CGPointMake(1, 2)));
    pb("contains-pt-null", CGRectContainsPoint(CGRectNull, CGPointMake(1, 2)));
    pb("contains-pt-inf", CGRectContainsPoint(CGRectInfinite, CGPointMake(1, 2)));
    pb("contains-pt-empty", CGRectContainsPoint(REmptyW, CGPointMake(1, 3)));

    pb("contains-rect-in", CGRectContainsRect(R1, CGRectMake(2, -2, 3, 4)));
    pb("contains-rect-eq", CGRectContainsRect(R1, R1));
    pb("contains-rect-out", CGRectContainsRect(R1, R2));
    pb("contains-rect-empty", CGRectContainsRect(R1, REmptyW));
    pb("contains-rect-in-empty", CGRectContainsRect(REmptyW, R1));

    pb("intersects", CGRectIntersectsRect(R1, R2));
    pb("intersects-touch", CGRectIntersectsRect(CGRectMake(0, 0, 10, 10), CGRectMake(10, 0, 10, 10)));
    pb("intersects-empty", CGRectIntersectsRect(R1, REmptyW));
    pb("intersects-empty2", CGRectIntersectsRect(REmptyW, R1));
    pb("intersects-empty-both", CGRectIntersectsRect(REmptyW, REmptyH));
    prc("isect-empty-both", CGRectIntersection(REmptyW, REmptyH));
    pb("isempty-negh", CGRectIsEmpty(CGRectMake(1, 2, 5, -4)));
    pb("isempty-negboth", CGRectIsEmpty(CGRectMake(1, 2, -4, -5)));
    pb("isempty-nan", CGRectIsEmpty(CGRectMake(1, 2, NAN, 5)));
    pb("intersects-null", CGRectIntersectsRect(R1, CGRectNull));
    pb("intersects-touch", CGRectIntersectsRect(CGRectMake(0, 0, 10, 10), CGRectMake(10, 0, 10, 10)));
    pb("intersects-empty-both2", CGRectIntersectsRect(CGRectMake(1, 2, 0, 5), CGRectMake(3, 2, 0, 5)));
    pb("intersects-empty-same", CGRectIntersectsRect(CGRectMake(1, 2, 0, 5), CGRectMake(1, 2, 0, 10)));
    pb("intersects-zero-in", CGRectIntersectsRect(CGRectMake(0, 0, 10, 10), CGRectMake(5, 5, 0, 0)));
    pb("intersects-zero-edge", CGRectIntersectsRect(CGRectMake(0, 0, 10, 10), CGRectMake(10, 5, 0, 0)));
    pb("intersects-zero-y", CGRectIntersectsRect(CGRectMake(1, 2, 5, 0), CGRectMake(1, 1, 5, 5)));
    pb("intersects-zero-y2", CGRectIntersectsRect(CGRectMake(1, 2, 5, 0), CGRectMake(1, 2, 5, 5)));
    pb("intersects-zero-y3", CGRectIntersectsRect(CGRectMake(1, 2, 5, 0), CGRectMake(1, 6, 5, 5)));
    pb("intersects-negsize", CGRectIntersectsRect(CGRectMake(0, 0, -10, 10), CGRectMake(-5, 0, 10, 10)));
    pb("intersects-nan", CGRectIntersectsRect(CGRectMake(NAN, 0, 10, 10), CGRectMake(0, 0, 10, 10)));
    prc("isect-empty-self", CGRectIntersection(CGRectMake(1, 2, 0, 5), CGRectMake(1, 2, 0, 5)));
    prc("isect-neg", CGRectIntersection(CGRectMake(0, 0, -10, 10), CGRectMake(-5, 0, 10, 10)));
    pb("contains-rect-empty-empty", CGRectContainsRect(CGRectMake(1, 2, 0, 5), CGRectMake(1, 2, 0, 5)));
    pb("contains-rect-empty-in", CGRectContainsRect(CGRectMake(0, 0, 10, 10), CGRectMake(5, 5, 0, 0)));
    pb("contains-rect-null", CGRectContainsRect(CGRectNull, CGRectNull));
    pb("contains-rect-inf", CGRectContainsRect(CGRectInfinite, R1));
    prc("inset-neg-rect", CGRectInset(RNeg, 1, 1));
    prc("inset-w-neg", CGRectInset(R1, 2, 0));
    prc("inset-null", CGRectInset(CGRectNull, 1, 1));
    prc("integral-empty-frac", CGRectIntegral(CGRectMake(1.5, 2.5, 0, 5.5)));
    prc("union-neg", CGRectUnion(RNeg, CGRectMake(0, 0, 1, 1)));
    prc("union-empty-empty", CGRectUnion(CGRectMake(1, 2, 0, 5), CGRectMake(3, 4, 0, 5)));
}

static void dict_rep(const char *name, CFDictionaryRef d) {
    if (!d) { printf("%s = NULL\n", name); return; }
    CFStringRef keys[8]; CFTypeRef vals[8];
    CFIndex n = CFDictionaryGetCount(d);
    printf("%s = n%ld", name, (long)n);
    if (n <= 8) {
        CFDictionaryGetKeysAndValues(d, (const void **)keys, (const void **)vals);
        for (CFIndex i = 0; i < n; i++) {
            for (CFIndex j = i + 1; j < n; j++) {
                if (CFStringCompare(keys[i], keys[j], 0) > 0) {
                    CFStringRef tk = keys[i]; keys[i] = keys[j]; keys[j] = tk;
                    CFTypeRef tv = vals[i]; vals[i] = vals[j]; vals[j] = tv;
                }
            }
        }
        for (CFIndex i = 0; i < n; i++) {
            char kb[128] = "?";
            if (CFGetTypeID(keys[i]) == CFStringGetTypeID())
                CFStringGetCString(keys[i], kb, sizeof kb, kCFStringEncodingUTF8);
            double v = 0; char vb[64] = "?";
            if (CFGetTypeID(vals[i]) == CFNumberGetTypeID()) {
                CFNumberGetValue(vals[i], kCFNumberDoubleType, &v);
                snprintf(vb, sizeof vb, "%a", v);
            }
            printf(" %s=%s", kb, vb);
        }
    }
    printf("\n");
}

static void dictionaries(void) {
    CGPoint p = {1.25, -2.5};
    CGSize s = {3.5, 4.75};
    CGRect r = {{1.5, 2.5}, {3.5, -4.5}};
    CFDictionaryRef dp = CGPointCreateDictionaryRepresentation(p);
    CFDictionaryRef ds = CGSizeCreateDictionaryRepresentation(s);
    CFDictionaryRef dr = CGRectCreateDictionaryRepresentation(r);
    dict_rep("dict-point", dp);
    dict_rep("dict-size", ds);
    dict_rep("dict-rect", dr);
    CGPoint p2 = {0, 0}; CGSize s2 = {0, 0}; CGRect r2 = {{0,0},{0,0}};
    pb("dict-point-read", CGPointMakeWithDictionaryRepresentation(dp, &p2));
    pp("dict-point-val", p2);
    pb("dict-size-read", CGSizeMakeWithDictionaryRepresentation(ds, &s2));
    ps("dict-size-val", s2);
    pb("dict-rect-read", CGRectMakeWithDictionaryRepresentation(dr, &r2));
    prc("dict-rect-val", r2);
    pb("dict-point-read-null", CGPointMakeWithDictionaryRepresentation(NULL, &p2));
    if (dp) CFRelease(dp);
    if (ds) CFRelease(ds);
    if (dr) CFRelease(dr);
}


static void prt(const char *name, CGAffineTransform t) {
    printf("%s = [%a %a %a %a %a %a]\n", name, (double)t.a, (double)t.b, (double)t.c,
           (double)t.d, (double)t.tx, (double)t.ty);
}

static void transforms(void) {
    CGAffineTransform t = CGAffineTransformMakeRotation(M_PI / 6);
    CGAffineTransform s = CGAffineTransformMakeScale(2, -3);
    CGAffineTransform id = CGAffineTransformIdentity;
    pb("xform-eq-id", CGAffineTransformEqualToTransform(id, CGAffineTransformMake(1, 0, 0, 1, 0, 0)));
    pb("xform-eq", CGAffineTransformEqualToTransform(t, t));
    pb("xform-ne", CGAffineTransformEqualToTransform(t, s));
    prc("crect-id", CGRectApplyAffineTransform(R1, id));
    prc("crect-scale", CGRectApplyAffineTransform(R1, s));
    prct("crect-rot", CGRectApplyAffineTransform(R1, t));
    prct("crect-rot2", CGRectApplyAffineTransform(CGRectMake(1, 2, 0, 5), t));
    prc("crect-trans", CGRectApplyAffineTransform(R1, CGAffineTransformMakeTranslation(-3, 4)));
}

static void csname(const char *label, CGColorSpaceRef cs) {
    if (!cs) { printf("%s = NULL\n", label); return; }
    char nb[128] = "(null)";
    CFStringRef n = CGColorSpaceCopyName(cs);
    if (n) { CFStringGetCString(n, nb, sizeof nb, kCFStringEncodingUTF8); CFRelease(n); }
    printf("%s = model %d comps %d name %s er %d\n", label, (int)CGColorSpaceGetModel(cs),
           (int)CGColorSpaceGetNumberOfComponents(cs), nb, (int)CGColorSpaceUsesExtendedRange(cs));
}

static void color_spaces(void) {
    const struct { const char *label; CFStringRef name; } names[] = {
        {"gray", kCGColorSpaceGenericGray}, {"rgb", kCGColorSpaceGenericRGB},
        {"cmyk", kCGColorSpaceGenericCMYK}, {"lab", kCGColorSpaceGenericLab},
        {"xyz", kCGColorSpaceGenericXYZ}, {"gray22", kCGColorSpaceGenericGrayGamma2_2},
        {"rgblin", kCGColorSpaceGenericRGBLinear}, {"srgb", kCGColorSpaceSRGB},
        {"p3", kCGColorSpaceDisplayP3}, {"linsrgb", kCGColorSpaceLinearSRGB},
        {"extsrgb", kCGColorSpaceExtendedSRGB}, {"extgray", kCGColorSpaceExtendedGray},
        {"lingray", kCGColorSpaceLinearGray}, {"p3pq", kCGColorSpaceDisplayP3_PQ},
        {"p3hlg", kCGColorSpaceDisplayP3_HLG}, {"itu709", kCGColorSpaceITUR_709},
        {"itu2020", kCGColorSpaceITUR_2020}, {"itu2020hlg", kCGColorSpaceITUR_2020_HLG},
        {"itu2020pq", kCGColorSpaceITUR_2020_PQ}, {"adobe", kCGColorSpaceAdobeRGB1998},
        {"dcip3", kCGColorSpaceDCIP3},
    };
    char label[64];
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        snprintf(label, sizeof label, "cs-%s", names[i].label);
        csname(label, CGColorSpaceCreateWithName(names[i].name));
    }
    csname("cs-dev-rgb", CGColorSpaceCreateDeviceRGB());
    csname("cs-dev-gray", CGColorSpaceCreateDeviceGray());
    csname("cs-dev-cmyk", CGColorSpaceCreateDeviceCMYK());
    pb("cs-same-srgb", CGColorSpaceCreateWithName(kCGColorSpaceSRGB) == CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
    pb("cs-unknown", CGColorSpaceCreateWithName(CFSTR("NotAColorSpace")) == NULL);
    pb("cs-null", CGColorSpaceCreateWithName(NULL) == NULL);
    pb("cs-typeid-nonzero", CGColorSpaceGetTypeID() != 0);
    pb("cs-typeid-eq", CGColorSpaceGetTypeID() == CGColorSpaceGetTypeID());
    pb("cs-supports-out-srgb", CGColorSpaceSupportsOutput(CGColorSpaceCreateWithName(kCGColorSpaceSRGB)));
    pb("cs-supports-out-pattern", CGColorSpaceSupportsOutput(CGColorSpaceCreatePattern(NULL)));
}

static void color_comp(const char *label, CGColorRef c) {
    if (!c) { printf("%s = NULL\n", label); return; }
    size_t n = CGColorGetNumberOfComponents(c);
    printf("%s = n%zu", label, n);
    const CGFloat *comp = CGColorGetComponents(c);
    for (size_t i = 0; i < n; i++) printf(" %a", (double)comp[i]);
    printf(" alpha %a model %d\n", (double)CGColorGetAlpha(c),
           CGColorGetColorSpace(c) ? (int)CGColorSpaceGetModel(CGColorGetColorSpace(c)) : -99);
}

static void colors(void) {
    color_comp("col-white", CGColorGetConstantColor(kCGColorWhite));
    color_comp("col-black", CGColorGetConstantColor(kCGColorBlack));
    color_comp("col-clear", CGColorGetConstantColor(kCGColorClear));
    pb("col-white-same", CGColorGetConstantColor(kCGColorWhite) == CGColorGetConstantColor(kCGColorWhite));
    pb("col-bogus", CGColorGetConstantColor(CFSTR("Bogus")) == NULL);
    pb("col-typeid", CGColorGetTypeID() != 0);
    {
        CGColorRef w = CGColorGetConstantColor(kCGColorWhite);
        CGColorRef b = CGColorGetConstantColor(kCGColorBlack);
        pb("col-white-eq-black", CGColorEqualToColor(w, b));
        pb("col-white-eq-white", CGColorEqualToColor(w, CGColorGetConstantColor(kCGColorWhite)));
    }
}

static void path_elem(void *info, const CGPathElement *e) {
    (void)info;
    static const char *names[] = {"M", "L", "Q", "C", "Z"};
    printf(" %s", names[e->type]);
    int n = e->type == kCGPathElementAddQuadCurveToPoint ? 2 :
            e->type == kCGPathElementAddCurveToPoint ? 3 :
            (e->type == kCGPathElementMoveToPoint || e->type == kCGPathElementAddLineToPoint) ? 1 : 0;
    for (int i = 0; i < n; i++) printf("(%.6g %.6g)", (double)e->points[i].x, (double)e->points[i].y);
}

static void path_dump(const char *label, CGPathRef p) {
    if (!p) { printf("%s = NULL\n", label); return; }
    printf("%s =", label);
    CGPathApply(p, NULL, path_elem);
    printf(" bbox [%.6g %.6g %.6g %.6g] pbbox [%.6g %.6g %.6g %.6g] empty %d\n", (double)CGPathGetBoundingBox(p).origin.x,
           (double)CGPathGetBoundingBox(p).origin.y, (double)CGPathGetBoundingBox(p).size.width,
           (double)CGPathGetBoundingBox(p).size.height, (double)CGPathGetPathBoundingBox(p).origin.x,
           (double)CGPathGetPathBoundingBox(p).origin.y, (double)CGPathGetPathBoundingBox(p).size.width,
           (double)CGPathGetPathBoundingBox(p).size.height, CGPathIsEmpty(p) ? 1 : 0);
}

static void paths(void) {
    path_dump("path-rect", CGPathCreateWithRect(CGRectMake(1, 2, 3, 4), NULL));
    CGAffineTransform t = CGAffineTransformMakeRotation(M_PI / 4);
    path_dump("path-rect-x", CGPathCreateWithRect(CGRectMake(1, 2, 3, 4), &t));
    path_dump("path-ellipse", CGPathCreateWithEllipseInRect(CGRectMake(0, 0, 10, 6), NULL));
    path_dump("path-round", CGPathCreateWithRoundedRect(CGRectMake(0, 0, 10, 6), 2, 2, NULL));
    path_dump("path-round-big", CGPathCreateWithRoundedRect(CGRectMake(0, 0, 10, 6), 100, 100, NULL));
    CGMutablePathRef m = CGPathCreateMutable();
    CGPathMoveToPoint(m, NULL, 0, 0);
    CGPathAddCurveToPoint(m, NULL, 10, 20, 30, -20, 40, 0);
    path_dump("path-curve", m);
    pb("path-typeid", CGPathGetTypeID() != 0);
    path_dump("path-empty", CGPathCreateMutable());
    CGAffineTransform sc = CGAffineTransformMakeScale(2, 3);
    CGPathRef rect = CGPathCreateWithRect(CGRectMake(1, 2, 3, 4), NULL);
    path_dump("path-xform", CGPathCreateCopyByTransformingPath(rect, &sc));
    path_dump("path-xform-mut", CGPathCreateMutableCopyByTransformingPath(rect, &sc));
    path_dump("path-xform-null", CGPathCreateCopyByTransformingPath(rect, NULL));
    CGMutablePathRef rel = CGPathCreateMutable();
    CGPathMoveToPoint(rel, NULL, 15, 10);
    CGPathAddRelativeArc(rel, NULL, 10, 10, 5, 0.0, 1.5707963);
    path_dump("path-rel-pos", rel);
    CGMutablePathRef reln = CGPathCreateMutable();
    CGPathMoveToPoint(reln, NULL, 15, 10);
    CGPathAddRelativeArc(reln, NULL, 10, 10, 5, 0.0, -1.5707963);
    path_dump("path-rel-neg", reln);
    __block int nb = 0;
    CGPathApplyWithBlock(CGPathCreateWithRect(CGRectMake(0, 0, 2, 3), NULL), ^(const CGPathElement *e) { (void)e; nb++; });
    printf("path-block-count = %d\n", nb);
}

static size_t pdf_put(char *buf, size_t off, const char *s) {
    size_t n = strlen(s);
    memcpy(buf + off, s, n);
    return off + n;
}

/* One-page PDF built with computed xref offsets so every parser accepts it. */
static CFDataRef pdf_test_data(void) {
    static char buf[4096];
    size_t off = 0;
    long obj[5];
    char line[64];
    off = pdf_put(buf, off, "%PDF-1.4\n");
    obj[1] = (long)off;
    off = pdf_put(buf, off, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    obj[2] = (long)off;
    off = pdf_put(buf, off, "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    obj[3] = (long)off;
    off = pdf_put(buf, off, "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] "
                           "/Flag 7 /Note (hello) /Contents 4 0 R /Resources << >> >>\nendobj\n");
    obj[4] = (long)off;
    off = pdf_put(buf, off, "4 0 obj\n<< /Length 0 >>\nstream\n\nendstream\nendobj\n");
    long xref = (long)off;
    off = pdf_put(buf, off, "xref\n0 5\n0000000000 65535 f \n");
    for (int i = 1; i < 5; i++) {
        snprintf(line, sizeof line, "%010ld 00000 n \n", obj[i]);
        off = pdf_put(buf, off, line);
    }
    off = pdf_put(buf, off, "trailer\n<< /Size 5 /Root 1 0 R >>\nstartxref\n");
    snprintf(line, sizeof line, "%ld\n", xref);
    off = pdf_put(buf, off, line);
    off = pdf_put(buf, off, "%%EOF\n");
    return CFDataCreate(NULL, (const UInt8 *)buf, (CFIndex)off);
}

static void pdf(void) {
    CFDataRef data = pdf_test_data();
    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(prov);
    pb("pdf-doc", doc != NULL);
    if (!doc)
        return;
    int maj = -1, min = -1;
    CGPDFDocumentGetVersion(doc, &maj, &min);
    printf("pdf-version = %d.%d\n", maj, min);
    printf("pdf-pages = %zu\n", CGPDFDocumentGetNumberOfPages(doc));
    pb("pdf-encrypted", CGPDFDocumentIsEncrypted(doc));
    CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
    pb("pdf-page", page != NULL);
    CGPDFDictionaryRef dict = CGPDFPageGetDictionary(page);
    pb("pdf-dict", dict != NULL);
    printf("pdf-dict-count = %zu\n", CGPDFDictionaryGetCount(dict));
    const char *type = NULL;
    pb("pdf-type", CGPDFDictionaryGetName(dict, "Type", &type));
    printf("pdf-type-name = %s\n", type ? type : "(null)");
    CGPDFArrayRef media = NULL;
    pb("pdf-media", CGPDFDictionaryGetArray(dict, "MediaBox", &media));
    size_t mc = CGPDFArrayGetCount(media);
    printf("pdf-media-count = %zu\n", mc);
    for (size_t i = 0; i < mc; i++) {
        CGPDFReal v = -1;
        bool ok = CGPDFArrayGetNumber(media, i, &v);
        printf("pdf-media-%zu = %d %a\n", i, ok, (double)v);
    }
    CGPDFReal flag = -1;
    pb("pdf-flag-num", CGPDFDictionaryGetNumber(dict, "Flag", &flag));
    pr("pdf-flag-real", flag);
    CGPDFInteger flagi = -1;
    pb("pdf-flag-int", CGPDFDictionaryGetInteger(dict, "Flag", &flagi));
    printf("pdf-flag-int-val = %ld\n", (long)flagi);
    CGPDFStringRef note = NULL;
    pb("pdf-note", CGPDFDictionaryGetString(dict, "Note", &note));
    printf("pdf-note-len = %zu\n", CGPDFStringGetLength(note));
    CFStringRef txt = CGPDFStringCopyTextString(note);
    char tb[64] = "";
    if (txt)
        CFStringGetCString(txt, tb, sizeof tb, kCFStringEncodingUTF8);
    printf("pdf-note-text = %s\n", tb);
    if (txt)
        CFRelease(txt);
    CGPDFObjectRef obj = NULL;
    pb("pdf-obj", CGPDFDictionaryGetObject(dict, "Flag", &obj));
    printf("pdf-obj-type = %d\n", (int)CGPDFObjectGetType(obj));
    CGPDFReal rv = -1;
    pb("pdf-obj-real", CGPDFObjectGetValue(obj, kCGPDFObjectTypeReal, &rv));
    pr("pdf-obj-real-val", rv);
    CGPDFStreamRef stream = NULL;
    pb("pdf-stream", CGPDFDictionaryGetStream(dict, "Contents", &stream));
    CGPDFDataFormat fmt = (CGPDFDataFormat)99;
    CFDataRef sd = CGPDFStreamCopyData(stream, &fmt);
    printf("pdf-stream-len = %ld fmt = %d\n", sd ? (long)CFDataGetLength(sd) : -1L, (int)fmt);
    if (sd)
        CFRelease(sd);
    pb("pdf-page2", CGPDFDocumentGetPage(doc, 2) != NULL);
    CGPDFDocumentRelease(doc);
    CGDataProviderRelease(prov);
    CFRelease(data);
}

/* Offscreen bitmap: creation/getters, solid fills, image round trip. */
static void bitmap(void) {
    enum { W = 4, H = 3, BPR = W * 4 };
    unsigned char buf1[H * BPR], buf2[H * BPR];
    memset(buf1, 0, sizeof buf1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf1, W, H, 8, BPR, cs, kCGImageAlphaPremultipliedLast);
    pb("bmp-ctx", ctx != NULL);
    if (!ctx)
        return;
    printf("bmp-w = %zu\n", CGBitmapContextGetWidth(ctx));
    printf("bmp-h = %zu\n", CGBitmapContextGetHeight(ctx));
    printf("bmp-bpc = %zu\n", CGBitmapContextGetBitsPerComponent(ctx));
    printf("bmp-bpp = %zu\n", CGBitmapContextGetBitsPerPixel(ctx));
    printf("bmp-bpr = %zu\n", CGBitmapContextGetBytesPerRow(ctx));
    printf("bmp-alpha = %d\n", (int)CGBitmapContextGetAlphaInfo(ctx));
    pb("bmp-data", CGBitmapContextGetData(ctx) != NULL);
    CGContextSetRGBFillColor(ctx, 1, 0, 0, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, 2, 2));
    CGContextSetRGBFillColor(ctx, 0, 1, 0, 1);
    CGContextFillRect(ctx, CGRectMake(2, 1, 1, 1));
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    pb("bmp-img", img != NULL);
    if (img) {
        printf("bmp-img-wh = %zu %zu\n", CGImageGetWidth(img), CGImageGetHeight(img));
        printf("bmp-img-fmt = %zu %zu %zu %d\n", CGImageGetBitsPerComponent(img),
               CGImageGetBitsPerPixel(img), CGImageGetBytesPerRow(img), (int)CGImageGetAlphaInfo(img));
        unsigned char buf3[(H + 2) * (W + 2) * 4];
        memset(buf3, 0, sizeof buf3);
        CGContextRef ctx2 = CGBitmapContextCreate(buf3, W + 2, H + 2, 8, (W + 2) * 4, cs, kCGImageAlphaPremultipliedLast);
        CGContextDrawImage(ctx2, CGRectMake(1, 1, W, H), img);
        CGContextRelease(ctx2);
        CGImageRelease(img);
    }
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
}

int main(void) {
    install_crash_handler();
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("F41-CGPROBE v1\n");
    geometry();
    dictionaries();
    transforms();
    color_spaces();
    colors();
    paths();
    pdf();
    bitmap();
    printf("F41-CGPROBE END\n");
    return 0;
}
