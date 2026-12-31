/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Differential test for CALayer properties referenced by Firefox:
 * maskedCorners, edgeAntialiasingMask, contentsOpaque, isGeometryFlipped /
 * setGeometryFlipped:, and preferredDynamicRange. */

#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    CALayer *layer = [CALayer layer];

    NSUInteger mc = [[layer valueForKey:@"maskedCorners"] unsignedIntegerValue];
    unsigned int ea = [[layer valueForKey:@"edgeAntialiasingMask"] unsignedIntValue];
    BOOL co = [[layer valueForKey:@"contentsOpaque"] boolValue];
    BOOL gf = [layer isGeometryFlipped];
    NSString *pdr = [layer valueForKey:@"preferredDynamicRange"];

    check("default_masked_corners", mc == 0xFu);
    check("default_edge_antialiasing_mask", ea == 0xFu);
    check("default_contents_opaque", co == NO);
    check("default_geometry_flipped", gf == NO);
    check("default_preferred_dynamic_range", [pdr isEqualToString:@"standard"]);

    [layer setValue:[NSNumber numberWithUnsignedInteger:0x5u] forKey:@"maskedCorners"];
    [layer setValue:[NSNumber numberWithUnsignedInt:0x3u] forKey:@"edgeAntialiasingMask"];
    [layer setValue:[NSNumber numberWithBool:YES] forKey:@"contentsOpaque"];
    [layer setGeometryFlipped:YES];
    [layer setValue:@"high" forKey:@"preferredDynamicRange"];

    check("roundtrip_masked_corners",
          [[layer valueForKey:@"maskedCorners"] unsignedIntegerValue] == 0x5u);
    check("roundtrip_edge_antialiasing_mask",
          [[layer valueForKey:@"edgeAntialiasingMask"] unsignedIntValue] == 0x3u);
    check("roundtrip_contents_opaque", [[layer valueForKey:@"contentsOpaque"] boolValue] == YES);
    check("roundtrip_geometry_flipped", [layer isGeometryFlipped] == YES);
    check("roundtrip_preferred_dynamic_range",
          [[layer valueForKey:@"preferredDynamicRange"] isEqualToString:@"high"]);

    /* CALayer superlayer lifetime and sublayer mutation parity */
    CALayer *child = [[CALayer alloc] init];
    {
        NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
        CALayer *parent = [[CALayer alloc] init];
        [parent addSublayer:child];
        check("superlayer_linked_while_parent_alive", [child superlayer] == parent);
        [parent release];
        [CATransaction flush];
        [inner release];
    }
    check("superlayer_cleared_on_parent_dealloc", [child superlayer] == nil);

    CALayer *p1 = [[CALayer alloc] init];
    CALayer *p2 = [[CALayer alloc] init];
    [p1 setSublayers:nil];
    [p1 addSublayer:child];
    check("add_sublayer_after_nil_sublayers",
          [[p1 sublayers] count] == 1 && [child superlayer] == p1);
    [p2 addSublayer:child];
    check("add_sublayer_reparents",
          [child superlayer] == p2 && [[p1 sublayers] count] == 0 && [[p2 sublayers] count] == 1);
    [child removeFromSuperlayer];
    check("remove_from_superlayer_clears_link",
          [child superlayer] == nil && [[p2 sublayers] count] == 0);
    [p1 setSublayers:nil];
    [p1 insertSublayer:child atIndex:0];
    check("insert_sublayer_after_nil_sublayers",
          [[p1 sublayers] count] == 1 && [child superlayer] == p1);
    [p1 release];
    [p2 release];
    [child release];

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("QUARTZCORE-CALAYER-FIREFOX-PROPS-PROBE-DONE\n");
    [pool release];
    return g_fails == 0 ? 0 : 1;
}
