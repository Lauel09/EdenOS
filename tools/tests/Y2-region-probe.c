/*
 * Y2 item 1 gate: region data structures.  Compiled unchanged for the macOS
 * host and the ravynOS guest.  Every line is a deterministic observation of
 * Apple's exported CGS region API, which is a pure data structure and needs
 * no WindowServer connection.  Signatures/results were discovered by calling
 * the host frameworks (Y2-region-explore*.c); no closed binary was inspected.
 */
#include <stdio.h>
/* The umbrella CoreGraphics.h pulls in Objective-C-only declarations in the
 * ravyn SDK; only the public geometry types are needed here. */
#include <CoreGraphics/CGGeometry.h>

typedef const void *CGSRegionRef;
typedef void *CGSRegionEnumeratorRef;

extern int CGSNewRegionWithRect(const CGRect *, CGSRegionRef *);
extern int CGSNewEmptyRegion(CGSRegionRef *);
extern int CGSReleaseRegion(CGSRegionRef);
extern int CGSRegionIsEmpty(CGSRegionRef);
extern int CGSRegionIsRectangular(CGSRegionRef);
extern int CGSGetRegionRectCount(CGSRegionRef);
extern int CGSGetRegionBounds(CGSRegionRef, CGRect *);
extern int CGSPointInRegion(CGSRegionRef, const CGPoint *);
extern int CGSRectInRegion(CGSRegionRef, const CGRect *);
extern int CGSRegionIntersectsRect(CGSRegionRef, CGRect);
extern int CGSRegionsEqual(CGSRegionRef, CGSRegionRef);
extern int CGSUnionRegion(CGSRegionRef, CGSRegionRef, CGSRegionRef *);
extern int CGSIntersectRegion(CGSRegionRef, CGSRegionRef, CGSRegionRef *);
extern int CGSDiffRegion(CGSRegionRef, CGSRegionRef, CGSRegionRef *);
extern int CGSXorRegion(CGSRegionRef, CGSRegionRef, CGSRegionRef *);
extern CGSRegionEnumeratorRef CGSRegionEnumerator(CGSRegionRef);
extern CGRect *CGSNextRect(CGSRegionEnumeratorRef);
extern int CGSReleaseRegionEnumerator(CGSRegionEnumeratorRef);

static void bounds(const char *name, CGSRegionRef r)
{
    CGRect b;
    int rc = CGSGetRegionBounds(r, &b);
    printf("%s_BOUNDS=%d:%.0f,%.0f,%.0f,%.0f\n", name, rc,
           b.origin.x, b.origin.y, b.size.width, b.size.height);
}

static void dump(const char *name, CGSRegionRef r)
{
    printf("%s_COUNT=%d\n", name, CGSGetRegionRectCount(r));
    bounds(name, r);
    CGSRegionEnumeratorRef e = CGSRegionEnumerator(r);
    for (int i = 0; i < 8; i++) {
        CGRect *q = CGSNextRect(e);
        if (q == NULL) break;
        printf("%s_R%d=%.0f,%.0f,%.0f,%.0f\n", name, i,
               q->origin.x, q->origin.y, q->size.width, q->size.height);
    }
    printf("%s_ENUM_RELEASE=%d\n", name, CGSReleaseRegionEnumerator(e));
}

int main(void)
{
    printf("Y2REG-BEGIN\n");
    CGSRegionRef a = NULL, b = NULL, u = NULL, i = NULL, d = NULL, x = NULL, e = NULL;
    CGRect ra = CGRectMake(10, 20, 30, 40);
    CGRect rb = CGRectMake(25, 30, 30, 40);

    printf("NEW_A_RC=%d\n", CGSNewRegionWithRect(&ra, &a));
    printf("NEW_A_PTR=%d\n", a != NULL);
    printf("NEW_B_RC=%d\n", CGSNewRegionWithRect(&rb, &b));
    printf("EMPTY_A=%d RECT_A=%d\n", CGSRegionIsEmpty(a), CGSRegionIsRectangular(a));
    dump("A", a);
    dump("B", b);

    printf("UNION_RC=%d\n", CGSUnionRegion(a, b, &u));
    dump("UNION", u);
    printf("INTER_RC=%d\n", CGSIntersectRegion(a, b, &i));
    dump("INTER", i);
    printf("DIFF_RC=%d\n", CGSDiffRegion(a, b, &d));
    dump("DIFF", d);
    printf("XOR_RC=%d\n", CGSXorRegion(a, b, &x));
    dump("XOR", x);

    printf("EMPTY_NEW_RC=%d\n", CGSNewEmptyRegion(&e));
    printf("EMPTY_IS=%d\n", CGSRegionIsEmpty(e));
    dump("EMPTY", e);

    CGPoint pc = CGPointMake(10, 20), pf = CGPointMake(40, 60);
    CGPoint po = CGPointMake(9.999, 20), pm = CGPointMake(25, 40);
    printf("POINT_CORNER=%d POINT_FAR=%d POINT_OUT=%d POINT_MID=%d\n",
           CGSPointInRegion(a, &pc), CGSPointInRegion(a, &pf),
           CGSPointInRegion(a, &po), CGSPointInRegion(a, &pm));

    CGRect q1 = CGRectMake(10, 20, 30, 40), q2 = CGRectMake(11, 21, 28, 38);
    CGRect q3 = CGRectMake(0, 0, 50, 80), q4 = CGRectMake(35, 45, 6, 6);
    printf("RECTIN_EXACT=%d RECTIN_IN=%d RECTIN_BIG=%d RECTIN_PART=%d\n",
           CGSRectInRegion(a, &q1), CGSRectInRegion(a, &q2),
           CGSRectInRegion(a, &q3), CGSRectInRegion(a, &q4));
    printf("INTRECT_TOUCH=%d INTRECT_OVER=%d INTRECT_AWAY=%d\n",
           CGSRegionIntersectsRect(a, CGRectMake(40, 60, 5, 5)),
           CGSRegionIntersectsRect(a, CGRectMake(35, 55, 5, 5)),
           CGSRegionIntersectsRect(a, CGRectMake(100, 100, 5, 5)));
    printf("EQUAL_AA=%d EQUAL_AB=%d\n", CGSRegionsEqual(a, a), CGSRegionsEqual(a, b));
    printf("REL_A=%d REL_B=%d REL_U=%d REL_I=%d REL_D=%d REL_X=%d REL_E=%d\n",
           CGSReleaseRegion(a), CGSReleaseRegion(b), CGSReleaseRegion(u),
           CGSReleaseRegion(i), CGSReleaseRegion(d), CGSReleaseRegion(x),
           CGSReleaseRegion(e));
    printf("Y2REG-END\n");
    return 0;
}
