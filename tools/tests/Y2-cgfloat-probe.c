/*
 * Y2 item 0 gate: compile unchanged for the macOS host and the ravynOS guest.
 *
 * CGFloat is an ABI type: on 64-bit Apple it is double, so CGPoint/CGSize are
 * 16 bytes and CGRect/CGAffineTransform are 32/48 bytes.  The old ravyn header
 * made them float (8/16/24 bytes), garbling every geometry argument passed
 * between a real Mac binary and the frameworks.  These lines are observations
 * of the public CoreGraphics headers only; no closed binary was inspected.
 */
#include <stdio.h>
#include <stddef.h>
#include <float.h>
#include <CoreGraphics/CGGeometry.h>
#include <CoreGraphics/CGAffineTransform.h>

/* Force a real by-value call boundary, the way a Mac app calls CoreGraphics. */
static CGRect roundtrip(CGRect r) { return r; }

int main(void)
{
    printf("Y2CGF-BEGIN\n");

    printf("CGFLOAT_SIZEOF=%zu\n", sizeof(CGFloat));
    printf("CGPOINT_SIZEOF=%zu\n", sizeof(CGPoint));
    printf("CGSIZE_SIZEOF=%zu\n", sizeof(CGSize));
    printf("CGRECT_SIZEOF=%zu\n", sizeof(CGRect));
    printf("CGAFFINE_SIZEOF=%zu\n", sizeof(CGAffineTransform));
    printf("CGFLOAT_IS_DOUBLE=%d\n", (int)CGFLOAT_IS_DOUBLE);
    printf("CGFLOAT_DEFINED=%d\n", (int)CGFLOAT_DEFINED);
    printf("CGFLOAT_MIN_IS_DBL=%d\n", CGFLOAT_MIN == DBL_MIN);

    CGRect r = CGRectMake(1.5, 2.25, 3.75, 4.5);
    printf("MAKE_X=%.2f\n", (double)CGRectGetMinX(r));
    printf("MAKE_Y=%.2f\n", (double)CGRectGetMinY(r));
    printf("MAKE_W=%.2f\n", (double)CGRectGetWidth(r));
    printf("MAKE_H=%.2f\n", (double)CGRectGetHeight(r));

    CGRect q = roundtrip(r);
    printf("ROUNDTRIP=%d\n",
           q.origin.x == 1.5 && q.origin.y == 2.25 &&
           q.size.width == 3.75 && q.size.height == 4.5);

    /* A value that cannot be represented exactly as float must survive. */
    CGRect p = CGRectMake(1.000000001, 0.0, 2.000000002, 0.0);
    printf("PRECISION=%d\n", p.origin.x == 1.000000001 && p.size.width == 2.000000002);

    printf("Y2CGF-END\n");
    return 0;
}
