/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextRange location intervals. */
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

@interface OracleTextLocation : NSObject <NSTextLocation>
@property (nonatomic) NSInteger value;
@end

@implementation OracleTextLocation
- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    NSInteger other = [(OracleTextLocation *)location value];
    if (_value < other)
        return NSOrderedAscending;
    if (_value > other)
        return NSOrderedDescending;
    return NSOrderedSame;
}
- (BOOL)isEqual:(id)object {
    return [object isKindOfClass:[OracleTextLocation class]] &&
           [(OracleTextLocation *)object value] == _value;
}
- (NSUInteger)hash {
    return (NSUInteger)_value;
}
@end

static OracleTextLocation *loc(NSInteger value) {
    OracleTextLocation *l = [OracleTextLocation new];
    l.value = value;
    return l;
}

static NSInteger locValue(id<NSTextLocation> location) {
    return [(OracleTextLocation *)location value];
}

int main(void) {
    @autoreleasepool {
        NSTextRange *range = [[NSTextRange alloc] initWithLocation:loc(2) endLocation:loc(5)];
        check(locValue(range.location) == 2 && locValue(range.endLocation) == 5,
              "endpoints_stored");
        check(!range.isEmpty, "non_empty_range");

        NSTextRange *single = [[NSTextRange alloc] initWithLocation:loc(3)];
        check(single.isEmpty && locValue(single.location) == 3 && locValue(single.endLocation) == 3,
              "single_location_is_empty");

        NSTextRange *nilEnd = [[NSTextRange alloc] initWithLocation:loc(7) endLocation:nil];
        check(nilEnd.isEmpty && locValue(nilEnd.location) == 7, "nil_end_location_is_empty");

        check([[NSTextRange alloc] initWithLocation:loc(5) endLocation:loc(2)] == nil,
              "reversed_endpoints_rejected");

        check([range containsLocation:loc(2)], "contains_start");
        check([range containsLocation:loc(4)], "contains_interior");
        check(![range containsLocation:loc(5)], "excludes_end");
        check(![range containsLocation:loc(1)], "excludes_before_start");
        check(![range containsLocation:nil], "nil_location_not_contained");

        NSTextRange *overlap = [[NSTextRange alloc] initWithLocation:loc(4) endLocation:loc(8)];
        check([range intersectsWithTextRange:overlap], "overlapping_ranges_intersect");
        NSTextRange *far = [[NSTextRange alloc] initWithLocation:loc(20) endLocation:loc(22)];
        check(![range intersectsWithTextRange:far], "disjoint_ranges_do_not_intersect");
        NSTextRange *touching = [[NSTextRange alloc] initWithLocation:loc(5) endLocation:loc(9)];
        check(![range intersectsWithTextRange:touching], "touching_ranges_do_not_intersect");
        check(![range intersectsWithTextRange:nil], "nil_range_does_not_intersect");

        NSTextRange *unionRange = [range textRangeByFormingUnionWithTextRange:overlap];
        check(locValue(unionRange.location) == 2 && locValue(unionRange.endLocation) == 8,
              "union_min_start_max_end");
        NSTextRange *intersection = [range textRangeByIntersectingWithTextRange:overlap];
        check(locValue(intersection.location) == 4 && locValue(intersection.endLocation) == 5,
              "intersection_max_start_min_end");
        check([range textRangeByIntersectingWithTextRange:far] == nil, "disjoint_intersection_nil");

        NSTextRange *big = [[NSTextRange alloc] initWithLocation:loc(0) endLocation:loc(10)];
        check([big containsRange:range], "superset_contains_range");
        check(![range containsRange:big], "subset_does_not_contain_superset");
        check(![big containsRange:nil], "nil_range_not_contained");

        NSTextRange *same = [[NSTextRange alloc] initWithLocation:loc(2) endLocation:loc(5)];
        check([range isEqualToTextRange:same] && [range isEqual:same], "equality");
        check(![range isEqualToTextRange:overlap], "unequal_ranges");
        check(![range isEqualToTextRange:nil], "nil_range_not_equal");
    }
    printf("SUMMARY appkit_nstextrange_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
