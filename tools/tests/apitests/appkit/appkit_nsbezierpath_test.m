/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSBezierPath element and geometry APIs. */
#import <Foundation/Foundation.h>
#import "../../../../Frameworks/AppKit/NSBezierPath.h"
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
    return fabs(a - b) < 1e-6;
}

int main(void) {
    @autoreleasepool {
        NSBezierPath *p = [NSBezierPath bezierPath];
        check(p.isEmpty, "fresh_empty");
        check(p.elementCount == 0, "fresh_no_elements");
        check(near([[p valueForKey:@"lineWidth"] doubleValue], 1.0), "default_line_width");
        check(near([[p valueForKey:@"miterLimit"] doubleValue], 10.0), "default_miter_limit");
        check(p.windingRule == NSNonZeroWindingRule, "default_winding");

        [p moveToPoint:NSMakePoint(10, 20)];
        [p lineToPoint:NSMakePoint(110, 20)];
        [p lineToPoint:NSMakePoint(110, 70)];
        [p closePath];
        check(!p.isEmpty, "elements_non_empty");
        check(p.elementCount >= 4, "element_count_at_least_four");

        NSPoint pts[3] = {{0, 0}, {0, 0}, {0, 0}};
        check([p elementAtIndex:0 associatedPoints:pts] == NSMoveToBezierPathElement,
              "element0_move");
        check(near(pts[0].x, 10) && near(pts[0].y, 20), "move_point");
        check([p elementAtIndex:1 associatedPoints:pts] == NSLineToBezierPathElement,
              "element1_line");
        check(near(pts[0].x, 110) && near(pts[0].y, 20), "line_point");
        check([p elementAtIndex:3] == NSClosePathBezierPathElement, "element3_close");

        NSRect bounds = p.bounds;
        check(near(bounds.origin.x, 10) && near(bounds.origin.y, 20), "bounds_origin");
        check(near(bounds.size.width, 100) && near(bounds.size.height, 50), "bounds_size");
        NSPoint current = p.currentPoint;
        check(near(current.x, 10), "current_point_after_close");

        NSBezierPath *curve = [NSBezierPath bezierPath];
        [curve moveToPoint:NSZeroPoint];
        [curve curveToPoint:NSMakePoint(100, 0)
              controlPoint1:NSMakePoint(30, 50)
              controlPoint2:NSMakePoint(70, 50)];
        NSPoint cp[3] = {{0, 0}, {0, 0}, {0, 0}};
        check([curve elementAtIndex:1 associatedPoints:cp] == NSCurveToBezierPathElement,
              "curve_element_type");
        check(near(cp[0].x, 30) && near(cp[1].x, 70) && near(cp[2].x, 100), "curve_points");

        NSBezierPath *rect = [NSBezierPath bezierPathWithRect:NSMakeRect(0, 0, 40, 30)];
        check(near(rect.bounds.size.width, 40), "rect_bounds_width");
        NSBezierPath *copy = [rect copy];
        [copy lineToPoint:NSMakePoint(200, 200)];
        check(rect.elementCount != copy.elementCount, "copy_independent");

        NSBezierPath *oval = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(5, 5, 20, 10)];
        check(near(oval.bounds.size.width, 20) || fabs(oval.bounds.size.width - 20) < 0.5,
              "oval_bounds_width");
        check(fabs(oval.bounds.size.width - 20) < 0.5, "oval_bounds_tolerance");

        NSBezierPath *empty = [NSBezierPath bezierPath];
        NSString *raisedName = nil;
        @try {
            (void)empty.currentPoint;
        } @catch (NSException *ex) {
            raisedName = ex.name;
        }
        check([raisedName isEqualToString:NSGenericException], "empty_current_point_raises");

        [p removeAllPoints];
        check(p.isEmpty && p.elementCount == 0, "remove_all_points");
    }
    check(appkit_type_encoding_matches([NSBezierPath class], "NSBezierPath"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsbezierpath_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
