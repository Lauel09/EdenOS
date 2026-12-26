/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCIImageRep geometry and storage. */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        uint8_t *pixels = (uint8_t *)calloc(10 * 20 * 4, 1);
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGContextRef context = CGBitmapContextCreate(pixels, 10, 20, 8, 10 * 4, space,
                                                     (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        CGImageRef cgImage = CGBitmapContextCreateImage(context);
        CGContextRelease(context);
        CGColorSpaceRelease(space);
        CIImage *image = [CIImage imageWithCGImage:cgImage];
        CGImageRelease(cgImage);
        free(pixels);
        NSCIImageRep *rep = [NSCIImageRep imageRepWithCIImage:image];
        check(rep != nil, "factory_non_nil");
        check([rep isKindOfClass:[NSCIImageRep class]], "factory_class");
        check(rep.CIImage == image, "factory_image_identity");
        check(rep.size.width == 10 && rep.size.height == 20, "factory_size_extent");
        check(rep.bitsPerSample == 0, "factory_bits_zero");
        check(!rep.isOpaque, "factory_not_opaque");
        check([rep draw], "factory_draw_yes");

        NSCIImageRep *rep2 = [[NSCIImageRep alloc] initWithCIImage:image];
        check(rep2.CIImage == image, "init_image_identity");
        check(rep2.size.width == 10 && rep2.size.height == 20, "init_size_extent");

        NSCIImageRep *nilRep = [[NSCIImageRep alloc] initWithCIImage:nil];
        check(nilRep != nil, "nil_image_rep_non_nil");
        check(nilRep.CIImage == nil, "nil_image_identity_nil");
        check(nilRep.size.width == 0 && nilRep.size.height == 0, "nil_image_size_zero");
        check(![nilRep draw], "nil_image_draw_no");
    }
    printf("SUMMARY appkit_nsciimagerep_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
