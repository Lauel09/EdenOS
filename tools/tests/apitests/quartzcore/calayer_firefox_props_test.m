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
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/QuartzCore.h>
#include <stdint.h>
#include <stdio.h>

static CGImageRef make_rb_cgimage(int w, int h) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(NULL, (size_t)w, (size_t)h, 8, (size_t)(w * 4), cs,
                                             kCGBitmapByteOrder32Little |
                                                 kCGImageAlphaPremultipliedFirst);
    uint32_t *px = (uint32_t *)CGBitmapContextGetData(ctx);
    for (int y = 0; y < h; y++) {
        uint32_t c = (y < h / 2) ? 0xFFFF0000u : 0xFF0000FFu;
        for (int x = 0; x < w; x++)
            px[y * w + x] = c;
    }
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    return img;
}

static int is_red(uint32_t p) {
    return ((p >> 24) & 0xff) > 200 && ((p >> 16) & 0xff) > 200 && (p & 0xff) < 50;
}

static int is_blue(uint32_t p) {
    return ((p >> 24) & 0xff) > 200 && (p & 0xff) > 200 && ((p >> 16) & 0xff) < 50;
}

static int is_transp(uint32_t p) {
    return ((p >> 24) & 0xff) == 0;
}

static void render_quadrants(CALayer *root, int w, int h, int flip_ctx, uint32_t out[4]) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(NULL, (size_t)w, (size_t)h, 8, (size_t)(w * 4), cs,
                                             kCGBitmapByteOrder32Little |
                                                 kCGImageAlphaPremultipliedFirst);
    CGContextClearRect(ctx, CGRectMake(0, 0, w, h));
    if (flip_ctx) {
        CGContextTranslateCTM(ctx, 0, h);
        CGContextScaleCTM(ctx, 1, -1);
    }
    [root renderInContext:ctx];
    uint32_t *px = (uint32_t *)CGBitmapContextGetData(ctx);
    out[0] = px[(h / 8) * w + w / 2];
    out[1] = px[(3 * h / 8) * w + w / 2];
    out[2] = px[(5 * h / 8) * w + w / 2];
    out[3] = px[(7 * h / 8) * w + w / 2];
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
}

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

    /* geometryFlipped / contentsAreFlipped rendering parity */
    {
        int W = 16, H = 16;
        CGImageRef img = make_rb_cgimage(W, H);
        uint32_t q[4];

        CALayer *r0 = [CALayer layer];
        r0.bounds = CGRectMake(0, 0, W, H);
        r0.contents = (id)img;
        check("contentsAreFlipped_root_unflipped", [r0 contentsAreFlipped] == NO);
        render_quadrants(r0, W, H, 0, q);
        check("render_root_gf0_std_ctx", is_red(q[0]) && is_blue(q[3]));

        CALayer *r1 = [CALayer layer];
        r1.bounds = CGRectMake(0, 0, W, H);
        r1.geometryFlipped = YES;
        r1.contents = (id)img;
        check("contentsAreFlipped_root_flipped", [r1 contentsAreFlipped] == YES);
        render_quadrants(r1, W, H, 0, q);
        check("render_root_gf1_std_ctx", is_blue(q[0]) && is_red(q[3]));

        CALayer *gp = [CALayer layer];
        gp.bounds = CGRectMake(0, 0, W, H);
        CALayer *p = [CALayer layer];
        p.frame = CGRectMake(0, 0, W, H);
        p.geometryFlipped = YES;
        CALayer *c = [CALayer layer];
        c.frame = CGRectMake(0, 0, W, H / 2);
        c.contents = (id)img;
        [p addSublayer:c];
        [gp addSublayer:p];
        check("contentsAreFlipped_nested_gf1_gf0",
              [p contentsAreFlipped] == YES && [c contentsAreFlipped] == YES);
        render_quadrants(gp, W, H, 0, q);
        check("render_nested_gf0_gf1_gf0",
              is_red(q[0]) && is_blue(q[1]) && is_transp(q[2]) && is_transp(q[3]));
        render_quadrants(p, W, H, 1, q);
        check("render_flipped_root_in_flipped_ctx",
              is_red(q[0]) && is_blue(q[1]) && is_transp(q[2]) && is_transp(q[3]));

        c.geometryFlipped = YES;
        check("contentsAreFlipped_nested_gf1_gf1", [c contentsAreFlipped] == NO);
        render_quadrants(gp, W, H, 0, q);
        check("render_nested_gf0_gf1_gf1",
              is_red(q[0]) && is_blue(q[1]) && is_transp(q[2]) && is_transp(q[3]));

        CGImageRelease(img);
    }

    /* NSThread / NSException callStackReturnAddresses return NSNumber elements */
    {
        NSArray *addrs = [NSThread callStackReturnAddresses];
        check("callStackReturnAddresses_nonempty", [addrs count] > 0);
        id first = [addrs count] > 0 ? [addrs objectAtIndex:0] : nil;
        check("callStackReturnAddresses_is_nsnumber",
              [first isKindOfClass:[NSNumber class]] &&
                  [first respondsToSelector:@selector(unsignedIntegerValue)] &&
                  [first unsignedIntegerValue] != 0);
        NSArray *exAddrs = nil;
        @try {
            [NSException raise:NSGenericException format:@"probe"];
        } @catch (NSException *ex) {
            exAddrs = [ex callStackReturnAddresses];
        }
        id exFirst = [exAddrs count] > 0 ? [exAddrs objectAtIndex:0] : nil;
        check("exception_callStackReturnAddresses_is_nsnumber",
              [exFirst isKindOfClass:[NSNumber class]] &&
                  [exFirst respondsToSelector:@selector(unsignedIntegerValue)] &&
                  [exFirst unsignedIntegerValue] != 0);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("QUARTZCORE-CALAYER-FIREFOX-PROPS-PROBE-DONE\n");
    [pool release];
    return g_fails == 0 ? 0 : 1;
}
