/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSAffineTransform additions. */
#import <AppKit/AppKit.h>
#import "../../../../Frameworks/AppKit/NSAffineTransform.h"
#include <math.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static int near(double a, double b) {
    return fabs(a - b) < 1e-9;
}

int main(void) {
    @autoreleasepool {
        CGAffineTransform cg = CGAffineTransformMake(2, 0, 0, 3, 10, 20);
        NSAffineTransform *t = [NSAffineTransform transformWithCGAffineTransform:cg];
        CGAffineTransform back = t.CGAffineTransform;
        check(near(back.a, 2) && near(back.d, 3) && near(back.tx, 10) && near(back.ty, 20),
              "cg_roundtrip");
        NSAffineTransformStruct s = t.transformStruct;
        check(near(s.m11, 2) && near(s.m22, 3) && near(s.tX, 10) && near(s.tY, 20),
              "transform_struct");

        NSAffineTransform *identity = [NSAffineTransform transform];
        check([identity isIdentity], "fresh_is_identity");
        check(![t isIdentity], "scaled_not_identity");
        [t reset];
        check([t isIdentity], "reset_identity");

        NSAffineTransform *diag = [NSAffineTransform
            transformWithCGAffineTransform:CGAffineTransformMake(2, 0, 0, 5, 0, 0)];
        NSAffineTransform *anti = [NSAffineTransform
            transformWithCGAffineTransform:CGAffineTransformMake(0, 2, 3, 0, 0, 0)];
        NSAffineTransform *shear = [NSAffineTransform
            transformWithCGAffineTransform:CGAffineTransformMake(1, 0.5, 0, 1, 0, 0)];
        check([diag isRectilinear], "diagonal_rectilinear");
        check([anti isRectilinear], "anti_diagonal_rectilinear");
        check(![shear isRectilinear], "shear_not_rectilinear");

        NSAffineTransform *singular = [NSAffineTransform
            transformWithCGAffineTransform:CGAffineTransformMake(2, 0, 4, 0, 0, 0)];
        check([singular isSingular], "singular_detected");
        check(![diag isSingular], "nonsingular_detected");

        NSAffineTransform *m = [NSAffineTransform transform];
        [m scaleXBy:2 yBy:4];
        [m translateXBy:3 yBy:5];
        NSPoint fwd = [m transformPoint:NSMakePoint(7, 9)];
        NSPoint inv = [m inverseTransformPoint:fwd];
        check(near(inv.x, 7) && near(inv.y, 9), "point_inverse_roundtrip");
        NSSize fsz = [m transformSize:NSMakeSize(6, 8)];
        NSSize rsz = [m inverseTransformSize:fsz];
        check(near(rsz.width, 6) && near(rsz.height, 8), "size_inverse_roundtrip");

        NSAffineTransform *r = [NSAffineTransform
            transformWithCGAffineTransform:CGAffineTransformMake(2, 0, 0, 2, 10, 20)];
        NSRect out = [r transformRect:NSMakeRect(1, 1, 3, 4)];
        check(near(out.origin.x, 12) && near(out.origin.y, 22) && near(out.size.width, 6) &&
                  near(out.size.height, 8),
              "rect_transform");
        NSRect rinv = [r inverseTransformRect:out];
        check(near(rinv.origin.x, 1) && near(rinv.origin.y, 1) && near(rinv.size.width, 3) &&
                  near(rinv.size.height, 4),
              "rect_inverse_roundtrip");

        NSBezierPath *path = [NSBezierPath bezierPath];
        [path moveToPoint:NSMakePoint(0, 0)];
        [path lineToPoint:NSMakePoint(1, 1)];
        NSAffineTransform *scale2 = [NSAffineTransform
            transformWithCGAffineTransform:CGAffineTransformMake(2, 0, 0, 2, 0, 0)];
        NSBezierPath *moved = [scale2 transformBezierPath:path];
        check(moved != nil && moved != path, "bezier_copy");
        CGPoint pts[3];
        NSPoint orig[3];
        memset(pts, 0, sizeof(pts));
        memset(orig, 0, sizeof(orig));
        [moved elementAtIndex:1 associatedPoints:(NSPoint *)pts];
        [path elementAtIndex:1 associatedPoints:orig];
        check(near(pts[0].x, 2) && near(pts[0].y, 2), "bezier_transformed");
        check(near(orig[0].x, 1) && near(orig[0].y, 1), "bezier_original_untouched");

        [identity concat];
        [identity set];
        check(1, "set_concat_safe");
    }
    check(appkit_type_encoding_matches([NSAffineTransform class], "NSAffineTransform"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsaffinetransform_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
