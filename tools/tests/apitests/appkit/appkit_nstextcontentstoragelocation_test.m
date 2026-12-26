/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Location semantics oracle exercised through NSTextContentStorage. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSTextContentStorage *storage = [[NSTextContentStorage alloc] init];
        storage.attributedString = [[NSAttributedString alloc] initWithString:@"abcdef"];
        NSTextRange *range = storage.documentRange;
        id<NSTextLocation> start = range.location;
        id<NSTextLocation> end = range.endLocation;
        check(start != nil && end != nil, "range_endpoints_non_nil");
        check([storage offsetFromLocation:start toLocation:end] == 6, "endpoint_offset_six");
        id<NSTextLocation> mid = [storage locationFromLocation:start withOffset:3];
        check(mid != nil, "middle_location_non_nil");
        check([storage offsetFromLocation:start toLocation:mid] == 3, "start_to_mid_three");
        check([storage offsetFromLocation:mid toLocation:end] == 3, "mid_to_end_three");
        id<NSTextLocation> midAgain = [storage locationFromLocation:start withOffset:3];
        check(midAgain != nil, "second_mid_non_nil");
        check([mid isEqual:midAgain], "same_offset_equal");
        check([mid compare:midAgain] == NSOrderedSame, "same_offset_compare_same");
        check([start compare:end] == NSOrderedAscending, "start_before_end");
        check([end compare:start] == NSOrderedDescending, "end_after_start");
        id<NSTextLocation> back = [storage locationFromLocation:end withOffset:-3];
        check(back != nil, "backward_location_non_nil");
        check([storage offsetFromLocation:start toLocation:back] == 3,
              "backward_location_offset_three");
        check([storage locationFromLocation:start withOffset:7] == nil, "past_end_nil");
        check([storage locationFromLocation:start withOffset:-1] == nil, "before_start_nil");
        check(![mid isEqual:start], "different_offsets_unequal");
    }
    printf("SUMMARY appkit_nstextcontentstoragelocation_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
