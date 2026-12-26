/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Draw centred and right-aligned labels and verify the measured ink position. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

@interface AppKitTextAlignmentHostView : NSView
@end

@implementation AppKitTextAlignmentHostView
- (BOOL)isFlipped {
    return YES;
}
@end

typedef struct {
    int inkPixels;
    int minX;
    int maxX;
} InkBounds;

static InkBounds drawLabelAndMeasure(NSTextAlignment alignment, int width, int height) {
    InkBounds bounds = {0, width, -1};
    uint8_t *pixels = (uint8_t *)calloc((size_t)(width * height * 4), 1);
    if (pixels == NULL)
        return bounds;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context =
        CGBitmapContextCreate(pixels, (size_t)width, (size_t)height, 8, (size_t)(width * 4), space,
                              kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (context == NULL) {
        free(pixels);
        return bounds;
    }
    CGContextSetRGBFillColor(context, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(context, CGRectMake(0, 0, width, height));
    CGContextTranslateCTM(context, 0.0, height);
    CGContextScaleCTM(context, 1.0, -1.0);

    NSGraphicsContext *previous = [NSGraphicsContext currentContext];
    NSGraphicsContext *graphics = [NSGraphicsContext graphicsContextWithCGContext:context
                                                                          flipped:YES];
    [NSGraphicsContext setCurrentContext:graphics];

    AppKitTextAlignmentHostView *host =
        [[AppKitTextAlignmentHostView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
    NSTextFieldCell *cell = [[NSTextFieldCell alloc] initTextCell:@"Center"];
    NSFont *font = [NSFont fontWithName:@"Helvetica" size:14.0];
    if (font == nil)
        font = [NSFont systemFontOfSize:14.0];
    cell.font = font;
    cell.alignment = alignment;
    cell.bordered = NO;
    cell.bezeled = NO;
    cell.drawsBackground = NO;
    cell.textColor = [NSColor blackColor];
    [cell drawWithFrame:NSMakeRect(0, 0, width, height) inView:host];
    [graphics flushGraphics];
    [NSGraphicsContext setCurrentContext:previous];
    CGContextRelease(context);

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const uint8_t *pixel = pixels + ((y * width + x) * 4);
            int luminance = (pixel[0] * 30 + pixel[1] * 59 + pixel[2] * 11) / 100;
            if (luminance < 200) {
                bounds.inkPixels++;
                if (x < bounds.minX)
                    bounds.minX = x;
                if (x > bounds.maxX)
                    bounds.maxX = x;
            }
        }
    }
    free(pixels);
    return bounds;
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        const int width = 240;
        const int height = 28;
        InkBounds centered = drawLabelAndMeasure(NSTextAlignmentCenter, width, height);
        InkBounds right = drawLabelAndMeasure(NSTextAlignmentRight, width, height);

        check(centered.inkPixels > 100, "centered_ink_present");
        int centerX2 = centered.minX + centered.maxX;
        check(abs(centerX2 - width) <= 8, "centered_text_position");
        check(right.inkPixels > 100, "right_ink_present");
        check(right.maxX >= width - 10 && right.maxX > centered.maxX + 30, "right_text_position");
    }
    printf("SUMMARY appkit_nstextalignment_draw_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
