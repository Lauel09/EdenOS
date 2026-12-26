/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * nsimage_capinsets_test.m -- Differential parity probe for APPKIT-NSIMAGE-CAPINSETS:
 * Found by ticket APP-VLC-13.
 *   - NSImageResizingMode constants (Tile=0, Stretch=1)
 *   - -[NSImage capInsets] / -[NSImage setCapInsets:]
 *   - -[NSImage resizingMode] / -[NSImage setResizingMode:]
 *   - Defaults, readback, copyWithZone:, and drawInRect: nine-slice behavior
 *     (symmetric and asymmetric top/bottom insets)
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gFails = 0;

static void checkInt(const char *name, long got, long expected) {
    printf("CHECK %s: %ld\n", name, got);
    if (got != expected) {
        printf("FAIL: %s got=%ld expected=%ld\n", name, got, expected);
        gFails++;
    }
}

static void checkInsets(const char *name, NSEdgeInsets got, double t, double l, double b,
                        double r) {
    printf("CHECK %s: %.1f,%.1f,%.1f,%.1f\n", name, (double)got.top, (double)got.left,
           (double)got.bottom, (double)got.right);
    if (fabs((double)got.top - t) > 0.01 || fabs((double)got.left - l) > 0.01 ||
        fabs((double)got.bottom - b) > 0.01 || fabs((double)got.right - r) > 0.01) {
        printf("FAIL: %s got=(%.2f,%.2f,%.2f,%.2f) "
               "expected=(%.2f,%.2f,%.2f,%.2f)\n",
               name, (double)got.top, (double)got.left, (double)got.bottom, (double)got.right, t, l,
               b, r);
        gFails++;
    }
}

static const char *classifyColor(uint8_t r, uint8_t g, uint8_t b) {
    if (r > 200 && g < 55 && b < 55)
        return "RED";
    if (r < 55 && g > 200 && b < 55)
        return "GREEN";
    if (r < 55 && g < 55 && b > 200)
        return "BLUE";
    if (r > 200 && g > 200 && b < 55)
        return "YELLOW";
    return "OTHER";
}

static void checkPixelColor(const char *name, const uint8_t *buf, NSInteger w, NSInteger x,
                            NSInteger y, const char *expected) {
    const uint8_t *px = buf + (y * w + x) * 4;
    const char *got = classifyColor(px[0], px[1], px[2]);
    printf("CHECK %s: %s\n", name, got);
    if (strcmp(got, expected) != 0) {
        printf("FAIL: %s at (%ld,%ld) got=%s rgba=(%u,%u,%u,%u) expected=%s\n", name, (long)x,
               (long)y, got, (unsigned)px[0], (unsigned)px[1], (unsigned)px[2], (unsigned)px[3],
               expected);
        gFails++;
    }
}

static NSImage *makeImageFromPixels(const uint8_t *pixels, NSInteger w, NSInteger h) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        CGBitmapContextCreate((void *)pixels, (size_t)w, (size_t)h, 8, (size_t)(w * 4), cs,
                              kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGImageRef cgImg = CGBitmapContextCreateImage(ctx);
    NSImage *img = [[NSImage alloc] initWithCGImage:cgImg size:NSMakeSize((CGFloat)w, (CGFloat)h)];
    CGImageRelease(cgImg);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    return img;
}

static NSImage *makeSymmetricImage(void) {
    uint8_t pixels[12 * 12 * 4];
    for (NSInteger y = 0; y < 12; y++) {
        for (NSInteger x = 0; x < 12; x++) {
            BOOL xEdge = (x < 4 || x >= 8);
            BOOL yEdge = (y < 4 || y >= 8);
            uint8_t r = 0, g = 0, b = 255, a = 255;
            if (xEdge && yEdge) {
                r = 255;
                g = 0;
                b = 0;
            } else if (yEdge) {
                r = 0;
                g = 255;
                b = 0;
            } else if (xEdge) {
                r = 255;
                g = 255;
                b = 0;
            }
            uint8_t *p = pixels + (y * 12 + x) * 4;
            p[0] = r;
            p[1] = g;
            p[2] = b;
            p[3] = a;
        }
    }
    return makeImageFromPixels(pixels, 12, 12);
}

static NSImage *makeAsymmetricImage(void) {
    uint8_t pixels[12 * 12 * 4];
    for (NSInteger y = 0; y < 12; y++) {
        for (NSInteger x = 0; x < 12; x++) {
            uint8_t r = 0, g = 255, b = 0, a = 255;
            if (y < 2) {
                r = 255;
                g = 0;
                b = 0;
            } else if (y >= 6) {
                r = 0;
                g = 0;
                b = 255;
            }
            uint8_t *p = pixels + (y * 12 + x) * 4;
            p[0] = r;
            p[1] = g;
            p[2] = b;
            p[3] = a;
        }
    }
    return makeImageFromPixels(pixels, 12, 12);
}

static NSImage *makeStripedImage(void) {
    uint8_t pixels[24 * 24 * 4];
    for (NSInteger y = 0; y < 24; y++) {
        for (NSInteger x = 0; x < 24; x++) {
            BOOL xEdge = (x < 8 || x >= 16);
            BOOL yEdge = (y < 8 || y >= 16);
            uint8_t r = 0, g = 0, b = 0, a = 255;
            if (xEdge && yEdge) {
                r = 255;
            } else if (yEdge) {
                g = 255;
            } else if (xEdge) {
                r = 255;
                g = 255;
            } else if (x < 12) {
                r = 255;
            } else {
                b = 255;
            }
            uint8_t *p = pixels + (y * 24 + x) * 4;
            p[0] = r;
            p[1] = g;
            p[2] = b;
            p[3] = a;
        }
    }
    return makeImageFromPixels(pixels, 24, 24);
}

static NSImage *makeVerticalBandsImage(void) {
    uint8_t pixels[12 * 12 * 4];
    for (NSInteger y = 0; y < 12; y++) {
        for (NSInteger x = 0; x < 12; x++) {
            uint8_t r = 0, g = 0, b = 0, a = 255;
            if (y < 4) {
                r = 255;
            } else if (y >= 8) {
                b = 255;
            } else {
                g = 255;
            }
            uint8_t *p = pixels + (y * 12 + x) * 4;
            p[0] = r;
            p[1] = g;
            p[2] = b;
            p[3] = a;
        }
    }
    return makeImageFromPixels(pixels, 12, 12);
}

static uint8_t *renderImage(NSImage *img, NSInteger w, NSInteger h) {
    uint8_t *buf = (uint8_t *)calloc((size_t)(w * h * 4), 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cgCtx =
        CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, (size_t)(w * 4), cs,
                              kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithCGContext:cgCtx flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [img drawInRect:NSMakeRect(0, 0, (CGFloat)w, (CGFloat)h)
           fromRect:NSZeroRect
          operation:NSCompositingOperationCopy
           fraction:1.0];
    [NSGraphicsContext restoreGraphicsState];
    CGContextRelease(cgCtx);
    CGColorSpaceRelease(cs);
    return buf;
}

int main(void) {
    @autoreleasepool {
        checkInt("enum_tile", (long)NSImageResizingModeTile, 0);
        checkInt("enum_stretch", (long)NSImageResizingModeStretch, 1);

        NSImage *img = makeSymmetricImage();
        checkInt("img_nonnull", img != nil ? 1 : 0, 1);

        BOOL hasCap = [img respondsToSelector:@selector(capInsets)];
        BOOL hasSetCap = [img respondsToSelector:@selector(setCapInsets:)];
        BOOL hasMode = [img respondsToSelector:@selector(resizingMode)];
        BOOL hasSetMode = [img respondsToSelector:@selector(setResizingMode:)];
        checkInt("responds_capInsets", hasCap ? 1 : 0, 1);
        checkInt("responds_setCapInsets", hasSetCap ? 1 : 0, 1);
        checkInt("responds_resizingMode", hasMode ? 1 : 0, 1);
        checkInt("responds_setResizingMode", hasSetMode ? 1 : 0, 1);

        if (hasCap && hasSetCap && hasMode && hasSetMode) {
            checkInsets("default_png_capInsets", [img capInsets], 0.0, 0.0, 0.0, 0.0);
            checkInt("default_png_resizingMode", (long)[img resizingMode],
                     (long)NSImageResizingModeStretch);

            NSImage *sized = [[NSImage alloc] initWithSize:NSMakeSize(20.0, 20.0)];
            checkInsets("default_sized_capInsets", [sized capInsets], 0.0, 0.0, 0.0, 0.0);
            checkInt("default_sized_resizingMode", (long)[sized resizingMode],
                     (long)NSImageResizingModeStretch);

            // Control: no cap insets -> uniform 3x scale
            uint8_t *noCaps = renderImage(img, 36, 36);
            checkPixelColor("nocaps_1_1", noCaps, 36, 1, 1, "RED");
            checkPixelColor("nocaps_5_1", noCaps, 36, 5, 1, "RED");
            checkPixelColor("nocaps_5_5", noCaps, 36, 5, 5, "RED");
            checkPixelColor("nocaps_18_18", noCaps, 36, 18, 18, "BLUE");
            free(noCaps);

            // Set symmetric cap insets (4,4,4,4)
            [img setCapInsets:NSEdgeInsetsMake(4.0, 4.0, 4.0, 4.0)];
            checkInsets("after_set_capInsets", [img capInsets], 4.0, 4.0, 4.0, 4.0);
            checkInt("after_set_capInsets_mode", (long)[img resizingMode],
                     (long)NSImageResizingModeStretch);

            uint8_t *capsStretch = renderImage(img, 36, 36);
            checkPixelColor("caps_stretch_1_1", capsStretch, 36, 1, 1, "RED");
            checkPixelColor("caps_stretch_5_1", capsStretch, 36, 5, 1, "GREEN");
            checkPixelColor("caps_stretch_5_5", capsStretch, 36, 5, 5, "BLUE");
            checkPixelColor("caps_stretch_18_1", capsStretch, 36, 18, 1, "GREEN");
            checkPixelColor("caps_stretch_1_18", capsStretch, 36, 1, 18, "YELLOW");
            checkPixelColor("caps_stretch_18_18", capsStretch, 36, 18, 18, "BLUE");
            checkPixelColor("caps_stretch_30_30", capsStretch, 36, 30, 30, "BLUE");
            checkPixelColor("caps_stretch_34_34", capsStretch, 36, 34, 34, "RED");
            free(capsStretch);

            // Switch to Tile mode
            [img setResizingMode:NSImageResizingModeTile];
            checkInt("after_set_tile", (long)[img resizingMode], (long)NSImageResizingModeTile);
            checkInsets("after_set_tile_caps", [img capInsets], 4.0, 4.0, 4.0, 4.0);

            uint8_t *capsTile = renderImage(img, 36, 36);
            checkPixelColor("caps_tile_1_1", capsTile, 36, 1, 1, "RED");
            checkPixelColor("caps_tile_5_1", capsTile, 36, 5, 1, "GREEN");
            checkPixelColor("caps_tile_5_5", capsTile, 36, 5, 5, "BLUE");
            checkPixelColor("caps_tile_34_34", capsTile, 36, 34, 34, "RED");
            free(capsTile);

            // Patterned middle band: Tile must repeat the 4px red/4px blue
            // source stripes while Stretch expands the two halves.
            NSImage *striped = makeStripedImage();
            [striped setCapInsets:NSEdgeInsetsMake(8.0, 8.0, 8.0, 8.0)];
            uint8_t *stripedStretch = renderImage(striped, 72, 72);
            checkPixelColor("striped_stretch_x20", stripedStretch, 72, 20, 36, "RED");
            checkPixelColor("striped_stretch_x41", stripedStretch, 72, 41, 36, "BLUE");
            free(stripedStretch);
            [striped setResizingMode:NSImageResizingModeTile];
            uint8_t *stripedTile = renderImage(striped, 72, 72);
            checkPixelColor("striped_tile_x20", stripedTile, 72, 20, 36, "BLUE");
            checkPixelColor("striped_tile_x41", stripedTile, 72, 41, 36, "RED");
            free(stripedTile);

            // Copy preserves capInsets and resizingMode
            // Copy preserves capInsets and resizingMode
            NSImage *copied = [img copy];
            checkInsets("copy_capInsets", [copied capInsets], 4.0, 4.0, 4.0, 4.0);
            checkInt("copy_resizingMode", (long)[copied resizingMode],
                     (long)NSImageResizingModeTile);

            // Asymmetric top=2, bottom=6 orientation check
            NSImage *asym = makeAsymmetricImage();
            [asym setCapInsets:NSEdgeInsetsMake(2.0, 0.0, 6.0, 0.0)];
            uint8_t *asymOut = renderImage(asym, 12, 30);
            checkPixelColor("asym_y0", asymOut, 12, 6, 0, "RED");
            checkPixelColor("asym_y1", asymOut, 12, 6, 1, "RED");
            checkPixelColor("asym_y2", asymOut, 12, 6, 2, "GREEN");
            checkPixelColor("asym_y15", asymOut, 12, 6, 15, "GREEN");
            checkPixelColor("asym_y23", asymOut, 12, 6, 23, "GREEN");
            checkPixelColor("asym_y24", asymOut, 12, 6, 24, "BLUE");
            checkPixelColor("asym_y29", asymOut, 12, 6, 29, "BLUE");
            free(asymOut);

            // Flipped image mirrors the nine-slice rows vertically inside rect.
            NSImage *vert = makeVerticalBandsImage();
            [vert setCapInsets:NSEdgeInsetsMake(4.0, 4.0, 4.0, 4.0)];
            uint8_t *vertNormal = renderImage(vert, 12, 36);
            checkPixelColor("vert_normal_y0", vertNormal, 12, 6, 0, "RED");
            checkPixelColor("vert_normal_y3", vertNormal, 12, 6, 3, "RED");
            checkPixelColor("vert_normal_y4", vertNormal, 12, 6, 4, "GREEN");
            checkPixelColor("vert_normal_y31", vertNormal, 12, 6, 31, "GREEN");
            checkPixelColor("vert_normal_y32", vertNormal, 12, 6, 32, "BLUE");
            checkPixelColor("vert_normal_y35", vertNormal, 12, 6, 35, "BLUE");
            free(vertNormal);
            NSImage *vertFlip = makeVerticalBandsImage();
            [vertFlip setCapInsets:NSEdgeInsetsMake(4.0, 4.0, 4.0, 4.0)];
            [vertFlip setFlipped:YES];
            uint8_t *flipOut = renderImage(vertFlip, 12, 36);
            checkPixelColor("flip_y0", flipOut, 12, 6, 0, "BLUE");
            checkPixelColor("flip_y3", flipOut, 12, 6, 3, "BLUE");
            checkPixelColor("flip_y4", flipOut, 12, 6, 4, "GREEN");
            checkPixelColor("flip_y31", flipOut, 12, 6, 31, "GREEN");
            checkPixelColor("flip_y32", flipOut, 12, 6, 32, "RED");
            checkPixelColor("flip_y35", flipOut, 12, 6, 35, "RED");
            free(flipOut);
        }

        printf("FAILS=%d\n", gFails);
        printf("APPKIT-NSIMAGE-CAPINSETS-PROBE-DONE\n");
    }
    return gFails == 0 ? 0 : 1;
}
