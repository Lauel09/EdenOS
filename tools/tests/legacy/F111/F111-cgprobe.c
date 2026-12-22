/* SPDX-License-Identifier: MPL-2.0 */
/* F111 CoreGraphics/Onyx2D offscreen breadth 8 differential probe: the CGPath
   geometric operations (normalizing, union, intersect, subtract, symmetric
   difference, separate components and the line variants).  Each case prints
   gated semantic lines - null/exists, subpath count, bounding box, and region
   membership on a sample grid derived from the input geometry - plus ungated
   "var " element summaries (the host preserves subdivided curves, Onyx2D
   emits the flattened polygon).  Compiled with F111_SELFCHECK it calls the
   worktree implementation instead of the platform CGPath functions. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#ifdef F111_SELFCHECK
CGPathRef F111PathNormalize(CGPathRef, bool);
CGPathRef F111PathUnion(CGPathRef, CGPathRef, bool);
CGPathRef F111PathIntersect(CGPathRef, CGPathRef, bool);
CGPathRef F111PathSubtract(CGPathRef, CGPathRef, bool);
CGPathRef F111PathSymmetricDifference(CGPathRef, CGPathRef, bool);
CGPathRef F111LineIntersect(CGPathRef, CGPathRef, bool);
CGPathRef F111LineSubtract(CGPathRef, CGPathRef, bool);
CFArrayRef F111PathSeparateComponents(CGPathRef, bool);
#define OP_NORM F111PathNormalize
#define OP_UNION F111PathUnion
#define OP_INTER F111PathIntersect
#define OP_SUB F111PathSubtract
#define OP_SYM F111PathSymmetricDifference
#define OP_LINE_INTER F111LineIntersect
#define OP_LINE_SUB F111LineSubtract
#define OP_COMPS F111PathSeparateComponents
#else
#define OP_NORM CGPathCreateCopyByNormalizing
#define OP_UNION CGPathCreateCopyByUnioningPath
#define OP_INTER CGPathCreateCopyByIntersectingPath
#define OP_SUB CGPathCreateCopyBySubtractingPath
#define OP_SYM CGPathCreateCopyBySymmetricDifferenceOfPath
#define OP_LINE_INTER CGPathCreateCopyOfLineByIntersectingPath
#define OP_LINE_SUB CGPathCreateCopyOfLineBySubtractingPath
#define OP_COMPS CGPathCreateSeparateComponents
#endif

#define GRID_STEP 5.0
#define GRID_X0 2.0
#define GRID_Y0 2.0
#define GRID_NX 15
#define GRID_NY 9
#define GRID_MARGIN 0.3

typedef struct {
    CGPoint a, b;
} F111ProbeSeg;

typedef struct {
    F111ProbeSeg *s;
    size_t n, cap;
} F111ProbeSegs;

static void segsAdd(F111ProbeSegs *ss, CGPoint a, CGPoint b) {
    if (a.x == b.x && a.y == b.y)
        return;
    if (ss->n == ss->cap) {
        ss->cap = ss->cap ? ss->cap * 2 : 64;
        ss->s = (F111ProbeSeg *)realloc(ss->s, ss->cap * sizeof(F111ProbeSeg));
    }
    ss->s[ss->n].a = a;
    ss->s[ss->n].b = b;
    ss->n++;
}

static void segsSampleQuad(F111ProbeSegs *ss, CGPoint p0, CGPoint p1, CGPoint p2) {
    CGPoint prev = p0;
    for (int i = 1; i <= 64; i++) {
        double t = i / 64.0, u = 1 - t;
        CGPoint p = CGPointMake(u * u * p0.x + 2 * u * t * p1.x + t * t * p2.x,
                               u * u * p0.y + 2 * u * t * p1.y + t * t * p2.y);
        segsAdd(ss, prev, p);
        prev = p;
    }
}

static void segsSampleCubic(F111ProbeSegs *ss, CGPoint p0, CGPoint p1, CGPoint p2, CGPoint p3) {
    CGPoint prev = p0;
    for (int i = 1; i <= 64; i++) {
        double t = i / 64.0, u = 1 - t;
        CGPoint p = CGPointMake(u * u * u * p0.x + 3 * u * u * t * p1.x + 3 * u * t * t * p2.x + t * t * t * p3.x,
                               u * u * u * p0.y + 3 * u * u * t * p1.y + 3 * u * t * t * p2.y + t * t * t * p3.y);
        segsAdd(ss, prev, p);
        prev = p;
    }
}

typedef struct {
    F111ProbeSegs *ss;
    CGPoint cur, start;
} F111ProbeWalk;

static void probeWalk(void *info, const CGPathElement *e) {
    F111ProbeWalk *w = (F111ProbeWalk *)info;
    switch (e->type) {
    case kCGPathElementMoveToPoint:
        w->cur = w->start = e->points[0];
        break;
    case kCGPathElementAddLineToPoint:
        segsAdd(w->ss, w->cur, e->points[0]);
        w->cur = e->points[0];
        break;
    case kCGPathElementAddQuadCurveToPoint:
        segsSampleQuad(w->ss, w->cur, e->points[0], e->points[1]);
        w->cur = e->points[1];
        break;
    case kCGPathElementAddCurveToPoint:
        segsSampleCubic(w->ss, w->cur, e->points[0], e->points[1], e->points[2]);
        w->cur = e->points[2];
        break;
    case kCGPathElementCloseSubpath:
        segsAdd(w->ss, w->cur, w->start);
        w->cur = w->start;
        break;
    }
}

static void collectBoundary(CGPathRef path, F111ProbeSegs *ss) {
    F111ProbeWalk w = {ss, CGPointZero, CGPointZero};
    if (path)
        CGPathApply(path, &w, probeWalk);
}

static double segDist(CGPoint p, CGPoint a, CGPoint b) {
    double dx = b.x - a.x, dy = b.y - a.y;
    double len2 = dx * dx + dy * dy;
    double t = 0;
    if (len2 > 0)
        t = ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2;
    if (t < 0)
        t = 0;
    if (t > 1)
        t = 1;
    return hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

static double boundaryDistance(const F111ProbeSegs *ss, CGPoint p) {
    double best = 1e300;
    for (size_t i = 0; i < ss->n; i++) {
        double d = segDist(p, ss->s[i].a, ss->s[i].b);
        if (d < best)
            best = d;
    }
    return best;
}

static int subpathCount(CGPathRef path) {
    __block int n = 0;
    if (path)
        CGPathApplyWithBlock(path, ^(const CGPathElement *e) {
            if (e->type == kCGPathElementMoveToPoint)
                n++;
        });
    return n;
}

static void elementSummary(const char *name, CGPathRef path) {
    __block int n = 0, curves = 0;
    if (path)
        CGPathApplyWithBlock(path, ^(const CGPathElement *e) {
            n++;
            if (e->type == kCGPathElementAddCurveToPoint || e->type == kCGPathElementAddQuadCurveToPoint)
                curves++;
        });
    printf("var case %s: elems=%d curves=%d\n", name, n, curves);
}

/* Sample grid, filtered to points at least GRID_MARGIN from the inputs. */
static int samplePoints(const F111ProbeSegs *boundary, CGPoint *pts) {
    int n = 0;
    for (int iy = 0; iy < GRID_NY; iy++)
        for (int ix = 0; ix < GRID_NX; ix++) {
            CGPoint p = CGPointMake(GRID_X0 + ix * GRID_STEP, GRID_Y0 + iy * GRID_STEP);
            if (boundaryDistance(boundary, p) >= GRID_MARGIN)
                pts[n++] = p;
        }
    return n;
}

static void containsBits(const char *name, CGPathRef path, const CGPoint *pts, int n) {
    char bits[GRID_NX * GRID_NY + 1];
    for (int i = 0; i < n; i++)
        bits[i] = path && CGPathContainsPoint(path, NULL, pts[i], false) ? '1' : '0';
    bits[n] = 0;
    printf("case %s: contains=%s\n", name, bits);
}

static void bboxLine(const char *name, CGPathRef path) {
    printf("case %s: null=%d subs=%d", name, path ? 0 : 1, subpathCount(path));
    if (path) {
        CGRect b = CGPathGetPathBoundingBox(path);
        if (CGRectIsNull(b))
            printf(" bbox=null");
        else
            printf(" bbox=%.1f,%.1f,%.1f,%.1f", b.origin.x, b.origin.y, b.size.width, b.size.height);
    }
    printf("\n");
}

static void reportPath(const char *name, CGPathRef path, const CGPoint *pts, int n) {
    bboxLine(name, path);
    if (path)
        containsBits(name, path, pts, n);
    elementSummary(name, path);
    if (path)
        CGPathRelease(path);
}

static void reportComps(const char *name, CFArrayRef comps, const CGPoint *pts, int n) {
    printf("case %s: null=%d comps=%ld\n", name, comps ? 0 : 1,
           comps ? (long)CFArrayGetCount(comps) : -1L);
    if (!comps)
        return;
    long count = (long)CFArrayGetCount(comps);
    char **lines = (char **)calloc(count ? count : 1, sizeof(char *));
    for (long i = 0; i < count; i++) {
        CGPathRef p = (CGPathRef)CFArrayGetValueAtIndex(comps, i);
        char bits[GRID_NX * GRID_NY + 1];
        for (int k = 0; k < n; k++)
            bits[k] = CGPathContainsPoint(p, NULL, pts[k], false) ? '1' : '0';
        bits[n] = 0;
        lines[i] = strdup(bits);
    }
    for (long i = 1; i < count; i++) {
        char *v = lines[i];
        long j = i;
        while (j > 0 && strcmp(lines[j - 1], v) > 0) {
            lines[j] = lines[j - 1];
            j--;
        }
        lines[j] = v;
    }
    for (long i = 0; i < count; i++) {
        printf("case %s: comp contains=%s\n", name, lines[i]);
        free(lines[i]);
    }
    free(lines);
    CFRelease(comps);
}

static CGMutablePathRef newRect(CGRect r) {
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathAddRect(p, NULL, r);
    return p;
}

static CGMutablePathRef newCircle(CGRect r) {
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathAddEllipseInRect(p, NULL, r);
    return p;
}

int main(void) {
    printf("F111-CGPROBE v1\n");

    CGMutablePathRef rectA = newRect(CGRectMake(0, 0, 40, 30));
    CGMutablePathRef rectB = newRect(CGRectMake(15, 5, 40, 30));
    CGMutablePathRef circA = newCircle(CGRectMake(0, 0, 30, 30));
    CGMutablePathRef circB = newCircle(CGRectMake(20, 10, 25, 25));
    CGMutablePathRef compound = CGPathCreateMutable();
    CGPathAddRect(compound, NULL, CGRectMake(0, 0, 40, 30));
    CGPathAddEllipseInRect(compound, NULL, CGRectMake(20, 10, 30, 30));
    CGMutablePathRef donut = CGPathCreateMutable();
    CGPathAddRect(donut, NULL, CGRectMake(0, 0, 40, 30));
    CGPathAddEllipseInRect(donut, NULL, CGRectMake(10, 10, 10, 10));
    CGMutablePathRef bow = CGPathCreateMutable();
    CGPathMoveToPoint(bow, NULL, 0, 0);
    CGPathAddLineToPoint(bow, NULL, 10, 10);
    CGPathAddLineToPoint(bow, NULL, 10, 0);
    CGPathAddLineToPoint(bow, NULL, 0, 10);
    CGPathCloseSubpath(bow);
    CGMutablePathRef twoRects = CGPathCreateMutable();
    CGPathAddRect(twoRects, NULL, CGRectMake(0, 0, 10, 10));
    CGPathAddRect(twoRects, NULL, CGRectMake(20, 0, 10, 10));
    CGMutablePathRef disjoint = CGPathCreateMutable();
    CGPathAddRect(disjoint, NULL, CGRectMake(0, 0, 10, 10));
    CGPathAddRect(disjoint, NULL, CGRectMake(30, 10, 10, 10));
    CGMutablePathRef overlap = CGPathCreateMutable();
    CGPathAddRect(overlap, NULL, CGRectMake(0, 0, 20, 20));
    CGPathAddRect(overlap, NULL, CGRectMake(10, 0, 20, 20));
    CGMutablePathRef openLine = CGPathCreateMutable();
    CGPathMoveToPoint(openLine, NULL, -5, 5);
    CGPathAddLineToPoint(openLine, NULL, 45, 5);
    CGMutablePathRef hole2 = CGPathCreateMutable();
    CGPathAddRect(hole2, NULL, CGRectMake(0, 0, 40, 40));
    CGPathAddEllipseInRect(hole2, NULL, CGRectMake(5, 5, 10, 10));
    CGPathAddEllipseInRect(hole2, NULL, CGRectMake(20, 20, 10, 10));
    CGPathAddRect(hole2, NULL, CGRectMake(60, 0, 10, 10));
    CGMutablePathRef empty = CGPathCreateMutable();

    F111ProbeSegs boundary = {0};
    collectBoundary(rectA, &boundary);
    collectBoundary(rectB, &boundary);
    collectBoundary(circA, &boundary);
    collectBoundary(circB, &boundary);
    collectBoundary(compound, &boundary);
    collectBoundary(donut, &boundary);
    collectBoundary(bow, &boundary);
    collectBoundary(twoRects, &boundary);
    collectBoundary(disjoint, &boundary);
    collectBoundary(overlap, &boundary);
    collectBoundary(openLine, &boundary);
    collectBoundary(hole2, &boundary);
    CGPoint pts[GRID_NX * GRID_NY];
    int npts = samplePoints(&boundary, pts);
    printf("grid points=%d\n", npts);

    reportPath("union-rects", OP_UNION(rectA, rectB, false), pts, npts);
    reportPath("inter-rects", OP_INTER(rectA, rectB, false), pts, npts);
    reportPath("sub-rects", OP_SUB(rectA, rectB, false), pts, npts);
    reportPath("sym-rects", OP_SYM(rectA, rectB, false), pts, npts);
    reportPath("union-circles", OP_UNION(circA, circB, false), pts, npts);
    reportPath("inter-circles", OP_INTER(circA, circB, false), pts, npts);
    reportPath("union-mixed", OP_UNION(compound, rectB, false), pts, npts);
    reportPath("norm-donut-nz", OP_NORM(donut, false), pts, npts);
    reportPath("norm-donut-eo", OP_NORM(donut, true), pts, npts);
    reportPath("norm-bow-nz", OP_NORM(bow, false), pts, npts);
    reportPath("norm-bow-eo", OP_NORM(bow, true), pts, npts);
    reportPath("union-disjoint", OP_UNION(disjoint, twoRects, false), pts, npts);
    reportPath("union-identical", OP_UNION(rectA, rectA, false), pts, npts);
    reportPath("sub-contained", OP_SUB(newRect(CGRectMake(0, 0, 30, 30)), newRect(CGRectMake(5, 5, 10, 10)), false), pts, npts);
    reportPath("sub-self", OP_SUB(rectA, rectA, false), pts, npts);
    reportPath("union-open", OP_UNION(openLine, twoRects, false), pts, npts);
    reportPath("norm-open", OP_NORM(openLine, false), pts, npts);
    reportPath("norm-ov-eo", OP_NORM(overlap, true), pts, npts);
    reportPath("union-eo", OP_UNION(overlap, rectA, true), pts, npts);
    reportPath("union-empty", OP_UNION(empty, rectA, false), pts, npts);
    reportPath("union-null", OP_UNION(NULL, rectA, false), pts, npts);
    reportPath("norm-null", OP_NORM(NULL, false), pts, npts);
    reportPath("line-inter", OP_LINE_INTER(openLine, twoRects, false), pts, npts);
    reportPath("line-sub", OP_LINE_SUB(openLine, twoRects, false), pts, npts);
    reportPath("line-inter-eo", OP_LINE_INTER(openLine, donut, true), pts, npts);
    reportComps("comps-donut-eo", OP_COMPS(donut, true), pts, npts);
    reportComps("comps-hole2-eo", OP_COMPS(hole2, true), pts, npts);
    reportComps("comps-two", OP_COMPS(twoRects, false), pts, npts);
    reportComps("comps-empty", OP_COMPS(empty, false), pts, npts);
    reportComps("comps-null", OP_COMPS(NULL, false), pts, npts);

    printf("F111-CGPROBE done\n");
    return 0;
}
