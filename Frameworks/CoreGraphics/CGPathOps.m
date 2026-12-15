/* SPDX-License-Identifier: MPL-2.0 */
/* CGPath region operations: normalizing, boolean combination (union,
   intersecting, subtracting, symmetric difference), separate components and
   the line variants.  A path's region is its filled area (unclosed subpaths
   are closed).  Curves are flattened, the region boundary is rebuilt from the
   split edges (interior on the left, so outer loops are counterclockwise and
   holes clockwise and the result fills identically under either fill rule,
   like the host), and loops are chained back into subpaths.  The result is a
   polygonal approximation of the host's curve-preserving path, bounded by
   the flattening tolerance. */

#import <CoreGraphics/CGPath.h>
#import <CoreFoundation/CFArray.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define F111_FLATTEN 0.01
#define F111_GRID 1.0e-6
#define F111_EPS 1.0e-12
#define F111_AREA_EPS 1.0e-9
#define F111_PI 3.14159265358979323846

typedef struct {
    CGPoint *p;
    size_t n, cap;
} F111Ring;

typedef struct {
    F111Ring *r;
    size_t n, cap;
} F111Rings;

static void F111RingAdd(F111Ring *r, CGPoint p) {
    if (r->n == r->cap) {
        r->cap = r->cap ? r->cap * 2 : 32;
        r->p = (CGPoint *)realloc(r->p, r->cap * sizeof(CGPoint));
    }
    r->p[r->n++] = p;
}

static void F111RingsAdd(F111Rings *rs, F111Ring ring) {
    if (ring.n == 0) {
        free(ring.p);
        return;
    }
    if (rs->n == rs->cap) {
        rs->cap = rs->cap ? rs->cap * 2 : 8;
        rs->r = (F111Ring *)realloc(rs->r, rs->cap * sizeof(F111Ring));
    }
    rs->r[rs->n++] = ring;
}

static void F111RingsFree(F111Rings *rs) {
    for (size_t i = 0; i < rs->n; i++)
        free(rs->r[i].p);
    free(rs->r);
    rs->r = NULL;
    rs->n = rs->cap = 0;
}

static bool F111Same(CGPoint a, CGPoint b) {
    return a.x == b.x && a.y == b.y;
}

static CGPoint F111Mid(CGPoint a, CGPoint b) {
    return CGPointMake((a.x + b.x) / 2, (a.y + b.y) / 2);
}

static double F111LineDist(CGPoint p, CGPoint a, CGPoint b) {
    double dx = b.x - a.x, dy = b.y - a.y;
    double len = hypot(dx, dy);
    if (len < F111_EPS)
        return hypot(p.x - a.x, p.y - a.y);
    return fabs((p.x - a.x) * dy - (p.y - a.y) * dx) / len;
}

/* Flattening: collect every subpath as a polyline.  In region mode the
   polyline becomes a closed ring (edges wrap to the first point); in line
   mode it stays open and an explicit close appends the closing segment. */
typedef struct {
    F111Rings *closed;
    F111Rings *open;
    F111Ring cur;
    CGPoint start, pt;
} F111Walk;

static void F111Flush(F111Walk *w) {
    if (w->cur.n >= 2) {
        while (w->cur.n > 1 && F111Same(w->cur.p[w->cur.n - 1], w->cur.p[0]))
            w->cur.n--;
        if (w->closed) {
            if (w->cur.n >= 3)
                F111RingsAdd(w->closed, w->cur);
            else
                free(w->cur.p);
        } else
            F111RingsAdd(w->open, w->cur);
    } else
        free(w->cur.p);
    w->cur.p = NULL;
    w->cur.n = w->cur.cap = 0;
}

static void F111Move(F111Walk *w, CGPoint p) {
    F111Flush(w);
    w->start = w->pt = p;
    F111RingAdd(&w->cur, p);
}

static void F111LineTo(F111Walk *w, CGPoint p) {
    if (w->cur.n == 0)
        F111RingAdd(&w->cur, w->pt);
    F111RingAdd(&w->cur, p);
    w->pt = p;
}

static void F111Close(F111Walk *w) {
    if (!w->closed && w->cur.n >= 2) {
        CGPoint last = w->cur.p[w->cur.n - 1];
        if (!F111Same(last, w->start))
            F111RingAdd(&w->cur, w->start);
    }
    F111Flush(w);
    w->pt = w->start;
}

static void F111Quad(F111Walk *w, CGPoint p0, CGPoint p1, CGPoint p2, int depth) {
    if (depth >= 12 || F111LineDist(p1, p0, p2) <= F111_FLATTEN) {
        F111LineTo(w, p2);
        return;
    }
    CGPoint a = F111Mid(p0, p1), b = F111Mid(p1, p2), m = F111Mid(a, b);
    F111Quad(w, p0, a, m, depth + 1);
    F111Quad(w, m, b, p2, depth + 1);
}

static void F111Cubic(F111Walk *w, CGPoint p0, CGPoint p1, CGPoint p2, CGPoint p3, int depth) {
    double d = fmax(F111LineDist(p1, p0, p3), F111LineDist(p2, p0, p3));
    if (depth >= 12 || d <= F111_FLATTEN) {
        F111LineTo(w, p3);
        return;
    }
    CGPoint a = F111Mid(p0, p1), b = F111Mid(p1, p2), c = F111Mid(p2, p3);
    CGPoint ab = F111Mid(a, b), bc = F111Mid(b, c), m = F111Mid(ab, bc);
    F111Cubic(w, p0, a, ab, m, depth + 1);
    F111Cubic(w, m, bc, c, p3, depth + 1);
}

static void F111Apply(void *info, const CGPathElement *e) {
    F111Walk *w = (F111Walk *)info;
    switch (e->type) {
    case kCGPathElementMoveToPoint:
        F111Move(w, e->points[0]);
        break;
    case kCGPathElementAddLineToPoint:
        F111LineTo(w, e->points[0]);
        break;
    case kCGPathElementAddQuadCurveToPoint:
        F111Quad(w, w->pt, e->points[0], e->points[1], 0);
        break;
    case kCGPathElementAddCurveToPoint:
        F111Cubic(w, w->pt, e->points[0], e->points[1], e->points[2], 0);
        break;
    case kCGPathElementCloseSubpath:
        F111Close(w);
        break;
    }
}

static void F111Collect(CGPathRef path, bool region, F111Rings *out) {
    F111Walk w;
    memset(&w, 0, sizeof w);
    w.closed = region ? out : NULL;
    w.open = region ? NULL : out;
    CGPathApply(path, &w, F111Apply);
    F111Flush(&w);
}

/* Region membership. */
static double F111Cross(CGPoint a, CGPoint b, CGPoint p) {
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

static int F111Winding(const F111Rings *rs, CGPoint p) {
    int wn = 0;
    for (size_t k = 0; k < rs->n; k++) {
        const F111Ring *r = &rs->r[k];
        for (size_t i = 0; i < r->n; i++) {
            CGPoint a = r->p[i], b = r->p[(i + 1) % r->n];
            if (a.y <= p.y) {
                if (b.y > p.y && F111Cross(a, b, p) > 0)
                    wn++;
            } else if (b.y <= p.y && F111Cross(a, b, p) < 0)
                wn--;
        }
    }
    return wn;
}

static int F111Parity(const F111Rings *rs, CGPoint p) {
    int c = 0;
    for (size_t k = 0; k < rs->n; k++) {
        const F111Ring *r = &rs->r[k];
        for (size_t i = 0; i < r->n; i++) {
            CGPoint a = r->p[i], b = r->p[(i + 1) % r->n];
            if ((a.y > p.y) != (b.y > p.y)) {
                double x = a.x + (p.y - a.y) / (b.y - a.y) * (b.x - a.x);
                if (x > p.x)
                    c++;
            }
        }
    }
    return c & 1;
}

static bool F111Inside(const F111Rings *rs, CGPoint p, bool evenOdd) {
    if (evenOdd)
        return F111Parity(rs, p) != 0;
    return F111Winding(rs, p) != 0;
}

/* Edge splitting. */
typedef struct {
    CGPoint a, b;
} F111Seg;

typedef struct {
    F111Seg *s;
    size_t n, cap;
} F111Segs;

typedef struct {
    double *v;
    size_t n, cap;
} F111Ts;

static void F111SegsAdd(F111Segs *ss, CGPoint a, CGPoint b) {
    if (F111Same(a, b))
        return;
    if (ss->n == ss->cap) {
        ss->cap = ss->cap ? ss->cap * 2 : 64;
        ss->s = (F111Seg *)realloc(ss->s, ss->cap * sizeof(F111Seg));
    }
    ss->s[ss->n].a = a;
    ss->s[ss->n].b = b;
    ss->n++;
}

static void F111GatherRing(F111Segs *ss, const F111Rings *rs) {
    for (size_t k = 0; k < rs->n; k++) {
        const F111Ring *r = &rs->r[k];
        for (size_t i = 0; i < r->n; i++)
            F111SegsAdd(ss, r->p[i], r->p[(i + 1) % r->n]);
    }
}

static void F111GatherOpen(F111Segs *ss, const F111Rings *rs) {
    for (size_t k = 0; k < rs->n; k++) {
        const F111Ring *r = &rs->r[k];
        for (size_t i = 0; i + 1 < r->n; i++)
            F111SegsAdd(ss, r->p[i], r->p[i + 1]);
    }
}

static void F111TsAdd(F111Ts *ts, double v) {
    if (!(v > 0))
        v = 0;
    if (v > 1)
        v = 1;
    for (size_t i = 0; i < ts->n; i++)
        if (fabs(ts->v[i] - v) < F111_EPS)
            return;
    if (ts->n == ts->cap) {
        ts->cap = ts->cap ? ts->cap * 2 : 8;
        ts->v = (double *)realloc(ts->v, ts->cap * sizeof(double));
    }
    ts->v[ts->n++] = v;
}

static void F111TsSort(F111Ts *ts) {
    for (size_t i = 1; i < ts->n; i++) {
        double v = ts->v[i];
        size_t j = i;
        while (j > 0 && ts->v[j - 1] > v) {
            ts->v[j] = ts->v[j - 1];
            j--;
        }
        ts->v[j] = v;
    }
}

static double F111CoordScale(const F111Rings *A, const F111Rings *B) {
    double s = 1;
    const F111Rings *all[2] = {A, B};
    for (int k = 0; k < 2; k++) {
        if (!all[k])
            continue;
        for (size_t i = 0; i < all[k]->n; i++)
            for (size_t j = 0; j < all[k]->r[i].n; j++) {
                s = fmax(s, fabs(all[k]->r[i].p[j].x));
                s = fmax(s, fabs(all[k]->r[i].p[j].y));
            }
    }
    return s;
}

static void F111SplitAt(F111Seg s, F111Seg t, F111Ts *ts, F111Ts *tt, double scale) {
    double rx = s.b.x - s.a.x, ry = s.b.y - s.a.y;
    double qx = t.b.x - t.a.x, qy = t.b.y - t.a.y;
    double dx = t.a.x - s.a.x, dy = t.a.y - s.a.y;
    double den = rx * qy - ry * qx;
    double lr = hypot(rx, ry), lq = hypot(qx, qy);
    if (fabs(den) > 1e-12 * lr * lq) {
        double u = (dx * qy - dy * qx) / den;
        double v = (dx * ry - dy * rx) / den;
        if (u >= -1e-9 && u <= 1 + 1e-9 && v >= -1e-9 && v <= 1 + 1e-9) {
            F111TsAdd(ts, u);
            F111TsAdd(tt, v);
        }
        return;
    }
    if (fabs(dx * ry - dy * rx) > 1e-9 * scale * lr)
        return;
    double rr = rx * rx + ry * ry;
    if (rr > 0) {
        F111TsAdd(ts, ((t.a.x - s.a.x) * rx + (t.a.y - s.a.y) * ry) / rr);
        F111TsAdd(ts, ((t.b.x - s.a.x) * rx + (t.b.y - s.a.y) * ry) / rr);
    }
    double qq = qx * qx + qy * qy;
    if (qq > 0) {
        F111TsAdd(tt, ((s.a.x - t.a.x) * qx + (s.a.y - t.a.y) * qy) / qq);
        F111TsAdd(tt, ((s.b.x - t.a.x) * qx + (s.b.y - t.a.y) * qy) / qq);
    }
}

typedef struct {
    CGPoint a, b;
} F111Piece;

typedef struct {
    F111Piece *p;
    size_t n, cap;
} F111Pieces;

static void F111PiecesAdd(F111Pieces *ps, CGPoint a, CGPoint b) {
    if (ps->n == ps->cap) {
        ps->cap = ps->cap ? ps->cap * 2 : 16;
        ps->p = (F111Piece *)realloc(ps->p, ps->cap * sizeof(F111Piece));
    }
    ps->p[ps->n].a = a;
    ps->p[ps->n].b = b;
    ps->n++;
}

static void F111SplitPiece(F111Seg s, F111Ts *ts, F111Pieces *out) {
    F111TsAdd(ts, 0);
    F111TsAdd(ts, 1);
    F111TsSort(ts);
    for (size_t i = 0; i + 1 < ts->n; i++) {
        if (ts->v[i + 1] - ts->v[i] < F111_EPS)
            continue;
        CGPoint a = CGPointMake(s.a.x + (s.b.x - s.a.x) * ts->v[i],
                                s.a.y + (s.b.y - s.a.y) * ts->v[i]);
        CGPoint b = CGPointMake(s.a.x + (s.b.x - s.a.x) * ts->v[i + 1],
                                s.a.y + (s.b.y - s.a.y) * ts->v[i + 1]);
        F111PiecesAdd(out, a, b);
    }
}

/* Boundary edges: interior on the left. */
typedef struct {
    CGPoint a, b;
    bool dead;
} F111Edge;

typedef struct {
    F111Edge *e;
    size_t n, cap;
} F111Edges;

static CGPoint F111Quantize(CGPoint p) {
    p.x = round(p.x / F111_GRID) * F111_GRID;
    p.y = round(p.y / F111_GRID) * F111_GRID;
    if (p.x == 0)
        p.x = 0;
    if (p.y == 0)
        p.y = 0;
    return p;
}

static void F111EdgeAdd(F111Edges *es, CGPoint a, CGPoint b) {
    a = F111Quantize(a);
    b = F111Quantize(b);
    if (F111Same(a, b))
        return;
    for (size_t i = 0; i < es->n; i++) {
        if (es->e[i].dead)
            continue;
        if (F111Same(es->e[i].a, a) && F111Same(es->e[i].b, b))
            return;
        if (F111Same(es->e[i].a, b) && F111Same(es->e[i].b, a)) {
            es->e[i].dead = true;
            return;
        }
    }
    if (es->n == es->cap) {
        es->cap = es->cap ? es->cap * 2 : 64;
        es->e = (F111Edge *)realloc(es->e, es->cap * sizeof(F111Edge));
    }
    es->e[es->n].a = a;
    es->e[es->n].b = b;
    es->e[es->n].dead = false;
    es->n++;
}

static double F111RingArea(const F111Ring *r) {
    double area = 0;
    for (size_t i = 0; i < r->n; i++) {
        CGPoint a = r->p[i], b = r->p[(i + 1) % r->n];
        area += a.x * b.y - b.x * a.y;
    }
    return area / 2;
}

static void F111Chain(F111Edges *es, F111Rings *out) {
    size_t n = es->n;
    if (n == 0)
        return;
    bool *used = (bool *)calloc(n, sizeof(bool));
    for (size_t start = 0; start < n; start++) {
        if (used[start] || es->e[start].dead)
            continue;
        F111Ring loop = {0};
        size_t cur = start;
        bool ok = false;
        for (size_t guard = 0; guard <= n; guard++) {
            used[cur] = true;
            F111RingAdd(&loop, es->e[cur].a);
            CGPoint v = es->e[cur].b, u = es->e[cur].a;
            double rev = atan2(u.y - v.y, u.x - v.x);
            size_t next = n;
            double best = 1e300;
            for (size_t k = 0; k < n; k++) {
                if (es->e[k].dead || !F111Same(es->e[k].a, v))
                    continue;
                if (k != start && used[k])
                    continue;
                double ang = atan2(es->e[k].b.y - v.y, es->e[k].b.x - v.x);
                double d = rev - ang;
                while (d <= 0)
                    d += 2 * F111_PI;
                while (d > 2 * F111_PI)
                    d -= 2 * F111_PI;
                if (d < best) {
                    best = d;
                    next = k;
                }
            }
            if (next == start) {
                ok = true;
                break;
            }
            if (next == n)
                break;
            cur = next;
        }
        if (ok && loop.n >= 3 && fabs(F111RingArea(&loop)) > F111_AREA_EPS)
            F111RingsAdd(out, loop);
        else
            free(loop.p);
    }
    free(used);
}

static bool F111BoolOp(int op, bool a, bool b) {
    switch (op) {
    case 0:
        return a || b;
    case 1:
        return a && b;
    case 2:
        return a && !b;
    case 3:
        return a != b;
    default:
        return a;
    }
}

static void F111Boundary(const F111Rings *A, const F111Rings *B, bool hasB, int op,
                         bool evenOdd, F111Rings *out) {
    F111Segs segs = {0};
    F111GatherRing(&segs, A);
    if (hasB)
        F111GatherRing(&segs, B);
    if (segs.n == 0)
        return;
    F111Ts *ts = (F111Ts *)calloc(segs.n, sizeof(F111Ts));
    double scale = F111CoordScale(A, B);
    for (size_t i = 0; i < segs.n; i++)
        for (size_t j = i + 1; j < segs.n; j++)
            F111SplitAt(segs.s[i], segs.s[j], &ts[i], &ts[j], scale);
    double delta = 1e-5 * scale;
    F111Edges edges = {0};
    for (size_t i = 0; i < segs.n; i++) {
        F111Pieces pieces = {0};
        F111SplitPiece(segs.s[i], &ts[i], &pieces);
        for (size_t k = 0; k < pieces.n; k++) {
            CGPoint a = pieces.p[k].a, b = pieces.p[k].b;
            double dx = b.x - a.x, dy = b.y - a.y;
            double len = hypot(dx, dy);
            if (len < 1e-9)
                continue;
            CGPoint m = F111Mid(a, b);
            CGPoint normal = CGPointMake(-dy / len * delta, dx / len * delta);
            CGPoint lp = CGPointMake(m.x + normal.x, m.y + normal.y);
            CGPoint rp = CGPointMake(m.x - normal.x, m.y - normal.y);
            bool al = F111Inside(A, lp, evenOdd), ar = F111Inside(A, rp, evenOdd);
            bool bl = hasB ? F111Inside(B, lp, evenOdd) : false;
            bool br = hasB ? F111Inside(B, rp, evenOdd) : false;
            bool rl = F111BoolOp(op, al, bl), rr = F111BoolOp(op, ar, br);
            if (rl == rr)
                continue;
            if (rl)
                F111EdgeAdd(&edges, a, b);
            else
                F111EdgeAdd(&edges, b, a);
        }
        free(pieces.p);
        free(ts[i].v);
    }
    F111Chain(&edges, out);
    free(edges.e);
    free(ts);
    free(segs.s);
}

static void F111EmitRing(CGMutablePathRef path, const F111Ring *r) {
    if (r->n < 3)
        return;
    CGPathMoveToPoint(path, NULL, r->p[0].x, r->p[0].y);
    for (size_t i = 1; i < r->n; i++)
        CGPathAddLineToPoint(path, NULL, r->p[i].x, r->p[i].y);
    CGPathCloseSubpath(path);
}

static CGPathRef F111PathFromRings(const F111Rings *rs) {
    CGMutablePathRef path = CGPathCreateMutable();
    for (size_t k = 0; k < rs->n; k++)
        F111EmitRing(path, &rs->r[k]);
    return (CGPathRef)path;
}

CGPathRef F111PathNormalize(CGPathRef path, bool evenOdd) {
    if (path == NULL)
        return NULL;
    F111Rings A = {0}, loops = {0};
    F111Collect(path, true, &A);
    F111Boundary(&A, NULL, false, 4, evenOdd, &loops);
    CGPathRef result = F111PathFromRings(&loops);
    F111RingsFree(&A);
    F111RingsFree(&loops);
    return result;
}

static CGPathRef F111RegionOp(CGPathRef path, CGPathRef mask, int op, bool evenOdd) {
    if (path == NULL || mask == NULL)
        return NULL;
    F111Rings A = {0}, B = {0}, loops = {0};
    F111Collect(path, true, &A);
    F111Collect(mask, true, &B);
    F111Boundary(&A, &B, true, op, evenOdd, &loops);
    CGPathRef result = F111PathFromRings(&loops);
    F111RingsFree(&A);
    F111RingsFree(&B);
    F111RingsFree(&loops);
    return result;
}

CGPathRef F111PathUnion(CGPathRef path, CGPathRef mask, bool evenOdd) {
    return F111RegionOp(path, mask, 0, evenOdd);
}

CGPathRef F111PathIntersect(CGPathRef path, CGPathRef mask, bool evenOdd) {
    return F111RegionOp(path, mask, 1, evenOdd);
}

CGPathRef F111PathSubtract(CGPathRef path, CGPathRef mask, bool evenOdd) {
    return F111RegionOp(path, mask, 2, evenOdd);
}

CGPathRef F111PathSymmetricDifference(CGPathRef path, CGPathRef mask, bool evenOdd) {
    return F111RegionOp(path, mask, 3, evenOdd);
}

/* Line variants: the first path is a set of lines, the mask is a region. */
CGPathRef F111LineOp(CGPathRef path, CGPathRef mask, bool keepInside, bool evenOdd) {
    if (path == NULL || mask == NULL)
        return NULL;
    F111Rings A = {0}, B = {0};
    F111Collect(path, false, &A);
    F111Collect(mask, true, &B);
    F111Segs segs = {0};
    size_t maskStart = 0;
    F111GatherOpen(&segs, &A);
    maskStart = segs.n;
    F111GatherRing(&segs, &B);
    F111Ts *ts = (F111Ts *)calloc(segs.n ? segs.n : 1, sizeof(F111Ts));
    double scale = F111CoordScale(&A, &B);
    for (size_t i = 0; i < segs.n; i++)
        for (size_t j = i + 1; j < segs.n; j++)
            F111SplitAt(segs.s[i], segs.s[j], &ts[i], &ts[j], scale);
    CGMutablePathRef out = CGPathCreateMutable();
    CGPoint cur = CGPointZero;
    bool inRun = false;
    size_t lineEnd = maskStart;
    for (size_t i = 0; i < lineEnd; i++) {
        F111Pieces pieces = {0};
        F111SplitPiece(segs.s[i], &ts[i], &pieces);
        for (size_t k = 0; k < pieces.n; k++) {
            CGPoint a = pieces.p[k].a, b = pieces.p[k].b;
            CGPoint m = F111Mid(a, b);
            bool inside = F111Inside(&B, m, evenOdd);
            if (inside == keepInside) {
                if (inRun && F111Same(cur, a))
                    CGPathAddLineToPoint(out, NULL, b.x, b.y);
                else {
                    CGPathMoveToPoint(out, NULL, a.x, a.y);
                    CGPathAddLineToPoint(out, NULL, b.x, b.y);
                }
                cur = b;
                inRun = true;
            } else
                inRun = false;
        }
        free(pieces.p);
    }
    for (size_t i = 0; i < segs.n; i++)
        free(ts[i].v);
    free(ts);
    free(segs.s);
    F111RingsFree(&A);
    F111RingsFree(&B);
    return (CGPathRef)out;
}

CGPathRef F111LineIntersect(CGPathRef path, CGPathRef mask, bool evenOdd) {
    return F111LineOp(path, mask, true, evenOdd);
}

CGPathRef F111LineSubtract(CGPathRef path, CGPathRef mask, bool evenOdd) {
    return F111LineOp(path, mask, false, evenOdd);
}

/* Separate components: group each outer boundary with the holes it directly
   contains (an island inside a hole is its own component). */
CFArrayRef F111PathSeparateComponents(CGPathRef path, bool evenOdd) {
    if (path == NULL)
        return NULL;
    F111Rings A = {0}, loops = {0};
    F111Collect(path, true, &A);
    F111Boundary(&A, NULL, false, 4, evenOdd, &loops);
    CFMutableArrayRef result = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    size_t n = loops.n;
    double *area = (double *)calloc(n ? n : 1, sizeof(double));
    long *parent = (long *)calloc(n ? n : 1, sizeof(long));
    long *depth = (long *)calloc(n ? n : 1, sizeof(long));
    for (size_t i = 0; i < n; i++) {
        area[i] = F111RingArea(&loops.r[i]);
        parent[i] = -1;
    }
    for (size_t i = 0; i < n; i++) {
        double aa = fabs(area[i]);
        for (size_t j = 0; j < n; j++) {
            F111Rings one;
            if (i == j || fabs(area[j]) <= aa + 1e-9)
                continue;
            one.r = &loops.r[j];
            one.n = one.cap = 1;
            if (F111Winding(&one, loops.r[i].p[0]) == 0)
                continue;
            if (parent[i] < 0 || fabs(area[parent[i]]) > fabs(area[j]))
                parent[i] = (long)j;
        }
    }
    for (size_t i = 0; i < n; i++) {
        long d = 0;
        for (long p = parent[i]; p >= 0; p = parent[p])
            d++;
        depth[i] = d;
    }
    bool *taken = (bool *)calloc(n ? n : 1, sizeof(bool));
    for (size_t i = 0; i < n; i++) {
        if (depth[i] % 2 != 0 || taken[i])
            continue;
        CGMutablePathRef comp = CGPathCreateMutable();
        F111EmitRing(comp, &loops.r[i]);
        taken[i] = true;
        for (size_t j = 0; j < n; j++) {
            if (j == i || taken[j])
                continue;
            long root = (long)j;
            while (root >= 0 && depth[root] % 2 != 0)
                root = parent[root];
            if (root != (long)i)
                continue;
            F111EmitRing(comp, &loops.r[j]);
            taken[j] = true;
        }
        CFArrayAppendValue(result, comp);
        CGPathRelease(comp);
    }
    free(taken);
    free(depth);
    free(parent);
    free(area);
    F111RingsFree(&A);
    F111RingsFree(&loops);
    return result;
}

#ifndef F111_NO_CG_WRAPPERS
CGPathRef CGPathCreateCopyByNormalizing(CGPathRef path, bool evenOddFillRule) {
    return F111PathNormalize(path, evenOddFillRule);
}

CGPathRef CGPathCreateCopyByUnioningPath(CGPathRef path, CGPathRef maskPath, bool evenOddFillRule) {
    return F111PathUnion(path, maskPath, evenOddFillRule);
}

CGPathRef CGPathCreateCopyByIntersectingPath(CGPathRef path, CGPathRef maskPath, bool evenOddFillRule) {
    return F111PathIntersect(path, maskPath, evenOddFillRule);
}

CGPathRef CGPathCreateCopyBySubtractingPath(CGPathRef path, CGPathRef maskPath, bool evenOddFillRule) {
    return F111PathSubtract(path, maskPath, evenOddFillRule);
}

CGPathRef CGPathCreateCopyBySymmetricDifferenceOfPath(CGPathRef path, CGPathRef maskPath, bool evenOddFillRule) {
    return F111PathSymmetricDifference(path, maskPath, evenOddFillRule);
}

CGPathRef CGPathCreateCopyOfLineByIntersectingPath(CGPathRef path, CGPathRef maskPath, bool evenOddFillRule) {
    return F111LineIntersect(path, maskPath, evenOddFillRule);
}

CGPathRef CGPathCreateCopyOfLineBySubtractingPath(CGPathRef path, CGPathRef maskPath, bool evenOddFillRule) {
    return F111LineSubtract(path, maskPath, evenOddFillRule);
}

CFArrayRef CGPathCreateSeparateComponents(CGPathRef path, bool evenOddFillRule) {
    return F111PathSeparateComponents(path, evenOddFillRule);
}
#endif
