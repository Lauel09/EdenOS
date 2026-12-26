/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* appkit_b1_bitmap_svg_test.m -- Differential test for NSBitmapImageRep
 * canInitWithData:, imageRepsWithData:, and initWithData: with non-bitmap
 * payloads (SVG XML, empty data, garbage bytes, nil) and a valid 1x1 PNG.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(const char *name, int cond) {
    g_checks++;
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

/* Minimal valid 1x1 RGBA PNG (67 bytes). */
static const uint8_t kValidPng1x1[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48,
    0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00,
    0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00, 0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78,
    0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01, 0x0D, 0x0A, 0x2D, 0xB4, 0x00,
    0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    const char *svgText = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                          "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\">"
                          "<rect width=\"16\" height=\"16\" fill=\"#336699\"/></svg>\n";
    NSData *svgData = [NSData dataWithBytes:svgText length:strlen(svgText)];
    NSData *emptyData = [NSData data];
    const char *garbageText = "definitely-not-an-image-payload-0123456789";
    NSData *garbageData = [NSData dataWithBytes:garbageText length:strlen(garbageText)];
    NSData *pngData = [NSData dataWithBytes:kValidPng1x1 length:sizeof(kValidPng1x1)];

    /* canInitWithData: must return NO (without crashing) for SVG, empty, garbage, nil */
    NSData *nilData = nil;
    BOOL canSvg = [NSBitmapImageRep canInitWithData:svgData];
    BOOL canEmpty = [NSBitmapImageRep canInitWithData:emptyData];
    BOOL canGarbage = [NSBitmapImageRep canInitWithData:garbageData];
    BOOL canNil = [NSBitmapImageRep canInitWithData:nilData];
    BOOL canPng = [NSBitmapImageRep canInitWithData:pngData];

    printf("INFO canInitWithData: svg=%d empty=%d garbage=%d nil=%d png=%d\n", canSvg, canEmpty,
           canGarbage, canNil, canPng);
    check_cond("canInitWithData_svg_is_NO", canSvg == NO);
    check_cond("canInitWithData_empty_is_NO", canEmpty == NO);
    check_cond("canInitWithData_garbage_is_NO", canGarbage == NO);
    check_cond("canInitWithData_nil_is_NO", canNil == NO);
    check_cond("canInitWithData_png_is_YES", canPng == YES);

    /* imageRepsWithData: and initWithData: on invalid payloads must not crash */
    NSArray *svgReps = [NSBitmapImageRep imageRepsWithData:svgData];
    NSArray *emptyReps = [NSBitmapImageRep imageRepsWithData:emptyData];
    NSArray *garbageReps = [NSBitmapImageRep imageRepsWithData:garbageData];
    NSArray *nilReps = [NSBitmapImageRep imageRepsWithData:nilData];
    check_cond("imageRepsWithData_svg_empty", [svgReps count] == 0);
    check_cond("imageRepsWithData_empty_empty", [emptyReps count] == 0);
    check_cond("imageRepsWithData_garbage_empty", [garbageReps count] == 0);
    check_cond("imageRepsWithData_nil_empty", [nilReps count] == 0);

    NSBitmapImageRep *svgInit = [[NSBitmapImageRep alloc] initWithData:svgData];
    NSBitmapImageRep *nilInit = [[NSBitmapImageRep alloc] initWithData:nilData];
    check_cond("initWithData_svg_nil", svgInit == nil);
    check_cond("initWithData_nil_nil", nilInit == nil);
    [svgInit release];
    [nilInit release];

    /* Real-world NSImageRep / NSImage path for SVG data must not crash */
    Class clsSvg = [NSImageRep imageRepClassForData:svgData];
    NSImage *imgSvg = [[NSImage alloc] initWithData:svgData];
    printf("INFO svg_rep_class: %s\n", clsSvg ? class_getName(clsSvg) : "(nil)");
    check_cond("nsimage_initWithData_svg_no_crash", 1);
    [imgSvg release];

    /* Valid PNG decodes cleanly */
    NSBitmapImageRep *pngRep = [[NSBitmapImageRep alloc] initWithData:pngData];
    check_cond("initWithData_png_nonnil", pngRep != nil);
    check_cond("initWithData_png_size_1x1",
               pngRep != nil && [pngRep pixelsWide] == 1 && [pngRep pixelsHigh] == 1);
    [pngRep release];

    printf("CHECKS=%d\nFAILS=%d\nAPPKIT-B1-BITMAP-SVG-PROBE-DONE\n", g_checks, g_fails);
    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
