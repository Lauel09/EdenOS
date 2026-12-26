/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSColorSpace values and identity. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSColorSpace *rgb = [NSColorSpace sRGBColorSpace];
        check(rgb != nil, "srgb_non_nil");
        check(rgb.colorSpaceModel == NSColorSpaceModelRGB, "srgb_model_rgb");
        check(rgb.numberOfColorComponents == 3, "srgb_components_3");
        check(rgb.CGColorSpace != NULL, "srgb_has_cg_colorspace");
        check([NSColorSpace sRGBColorSpace] == rgb, "srgb_cached_singleton");

        NSColorSpace *gray = [NSColorSpace genericGrayColorSpace];
        check(gray.colorSpaceModel == NSColorSpaceModelGray, "gray_model");
        check(gray.numberOfColorComponents == 1, "gray_components_1");

        NSColorSpace *cmyk = [NSColorSpace genericCMYKColorSpace];
        check(cmyk.colorSpaceModel == NSColorSpaceModelCMYK, "cmyk_model");
        check(cmyk.numberOfColorComponents == 4, "cmyk_components_4");

        NSColorSpace *p3 = [NSColorSpace displayP3ColorSpace];
        check(p3.colorSpaceModel == NSColorSpaceModelRGB, "p3_model_rgb");
        check(p3.numberOfColorComponents == 3, "p3_components_3");

        NSColorSpace *gamma22 = [NSColorSpace genericGamma22GrayColorSpace];
        check(gamma22.colorSpaceModel == NSColorSpaceModelGray &&
                  gamma22.numberOfColorComponents == 1 &&
                  [gamma22.localizedName isEqualToString:@"Generic Gray Gamma 2.2 Profile"],
              "gamma22_gray_name");

        NSColorSpace *rgbFromCG = [[NSColorSpace alloc] initWithCGColorSpace:rgb.CGColorSpace];
        check(rgbFromCG != nil, "init_cg_non_nil");
        check(rgbFromCG.CGColorSpace == rgb.CGColorSpace, "init_cg_keeps_ref");
        check([rgb isEqual:rgbFromCG], "init_cg_equal_original");
        check(![rgb isEqual:gray], "rgb_gray_unequal");

        NSColorSpace *fromNull = [[NSColorSpace alloc] initWithCGColorSpace:NULL];
        check(fromNull == nil, "init_cg_null_nil");
    }
    check(appkit_type_encoding_matches([NSColorSpace class], "NSColorSpace"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nscolorspace_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
