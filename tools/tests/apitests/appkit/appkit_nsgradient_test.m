/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSGradient stops, interpolation and identity. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"
#include <math.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static int closeTo(CGFloat a, CGFloat b) {
    return fabs(a - b) < 1e-6;
}

int main(void) {
    @autoreleasepool {
        NSColor *black = [NSColor colorWithSRGBRed:0 green:0 blue:0 alpha:1];
        NSColor *white = [NSColor colorWithSRGBRed:1 green:1 blue:1 alpha:1];
        NSColor *red = [NSColor colorWithSRGBRed:1 green:0 blue:0 alpha:1];
        NSColor *blue = [NSColor colorWithSRGBRed:0 green:0 blue:1 alpha:1];

        NSGradient *gradient = [[NSGradient alloc] initWithStartingColor:black endingColor:white];
        check(gradient != nil, "init_non_nil");
        check(gradient.numberOfColorStops == 2, "two_stops");
        check(gradient.colorSpace != nil, "default_color_space_non_nil");

        NSColor *color = nil;
        CGFloat location = -1;
        [gradient getColor:&color location:&location atIndex:0];
        check(closeTo(location, 0.0) && color != nil, "stop0_location");
        [gradient getColor:&color location:&location atIndex:1];
        check(closeTo(location, 1.0) && color != nil, "stop1_location");

        NSColor *mid = [gradient interpolatedColorAtLocation:0.5];
        check(closeTo(mid.redComponent, 0.5) && closeTo(mid.greenComponent, 0.5) &&
                  closeTo(mid.blueComponent, 0.5),
              "midpoint_gray");
        NSColor *quarter = [gradient interpolatedColorAtLocation:0.25];
        check(closeTo(quarter.redComponent, 0.25), "quarter_point");
        check(closeTo([gradient interpolatedColorAtLocation:-1.0].redComponent, 0.0),
              "clamp_below");
        check(closeTo([gradient interpolatedColorAtLocation:2.0].redComponent, 1.0), "clamp_above");

        NSGradient *three = [[NSGradient alloc] initWithColors:@[ red, white, blue ]];
        check(three.numberOfColorStops == 3, "three_stops");
        [three getColor:&color location:&location atIndex:1];
        check(closeTo(location, 0.5) && closeTo(color.redComponent, 1.0) &&
                  closeTo(color.greenComponent, 1.0),
              "middle_stop_location");
        NSColor *rw = [three interpolatedColorAtLocation:0.25];
        check(closeTo(rw.redComponent, 1.0) && closeTo(rw.greenComponent, 0.5) &&
                  closeTo(rw.blueComponent, 0.5),
              "interpolated_quarter_red_white");

        NSColorSpace *space = [NSColorSpace sRGBColorSpace];
        CGFloat locations[2] = {0.2, 0.8};
        NSGradient *custom = [[NSGradient alloc] initWithColors:@[ black, white ]
                                                    atLocations:locations
                                                     colorSpace:space];
        check(custom.colorSpace == space, "explicit_color_space_identity");
        check(closeTo([custom interpolatedColorAtLocation:0.2].redComponent, 0.0),
              "custom_first_location");
        check(closeTo([custom interpolatedColorAtLocation:0.5].redComponent, 0.5),
              "custom_midpoint");
        check(closeTo([custom interpolatedColorAtLocation:0.1].redComponent, 0.0),
              "custom_clamp_below");

        NSGradient *same = [[NSGradient alloc] initWithStartingColor:black endingColor:white];
        NSGradient *sameColors = [[NSGradient alloc] initWithColors:@[ black, white ]];
        check([gradient isEqual:same], "separate_gradients_equal");
        check([gradient isEqual:sameColors], "starting_equals_colors");
        check(![gradient isEqual:three], "different_stops_unequal");
        NSGradient *different = [[NSGradient alloc] initWithStartingColor:black endingColor:red];
        check(![gradient isEqual:different], "different_colors_unequal");
        check([[gradient copy] isEqual:gradient], "copy_equal");
        check([gradient copy] == gradient, "copy_returns_same_identity");
    }
    check(appkit_type_encoding_matches([NSGradient class], "NSGradient"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsgradient_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
