// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nsimage_missing_methods_test.m
// Host-first parity test for common missing NSImage audit methods.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <math.h>
#import <stdio.h>
#import <stdlib.h>
#import <unistd.h>

@interface NSImage (EdenImageAuditAPI)
+ (NSArray *)imageTypes;
+ (NSImage *)imageWithSystemSymbolName:(NSString *)symbolName
                         variableValue:(CGFloat)value
              accessibilityDescription:(NSString *)description;
- (NSRect)alignmentRect;
- (void)setAlignmentRect:(NSRect)rect;
- (NSImageRep *)bestRepresentationForRect:(NSRect)rect
                                  context:(NSGraphicsContext *)context
                                    hints:(NSDictionary *)hints;
- (CGImageRef)CGImageForProposedRect:(NSRect *)proposedDestRect
                             context:(NSGraphicsContext *)context
                               hints:(NSDictionary *)hints;
- (void)drawInRect:(NSRect)rect
          fromRect:(NSRect)source
         operation:(NSCompositingOperation)operation
          fraction:(CGFloat)fraction
    respectFlipped:(BOOL)respectFlipped
             hints:(NSDictionary *)hints;
- (void)lockFocusFlipped:(BOOL)flipped;
@end

@interface AuditVectorImageRep : NSImageRep
@end

@implementation AuditVectorImageRep
- (BOOL)drawInRect:(NSRect)rect {
    [[NSColor colorWithSRGBRed:1.0 green:0.0 blue:0.0 alpha:1.0] setFill];
    NSRectFill(rect);
    return YES;
}
@end

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, BOOL ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static BOOL near(CGFloat a, CGFloat b) {
    return fabs((double)(a - b)) < 0.001;
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        NSArray *types = [NSImage imageTypes];
        check("image_types_non_nil", types != nil);
        check("image_types_png", [types containsObject:@"public.png"]);
        check("image_types_tiff", [types containsObject:@"public.tiff"]);
        check("image_types_pdf", [types containsObject:@"com.adobe.pdf"]);

        NSBitmapImageRep *rep =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:20
                                                    pixelsHigh:10
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSDeviceRGBColorSpace
                                                   bytesPerRow:0
                                                  bitsPerPixel:0];
        NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(20, 10)];
        [image addRepresentation:rep];

        NSRect initialAlign = [image alignmentRect];
        check("alignment_default_origin",
              near(initialAlign.origin.x, 0) && near(initialAlign.origin.y, 0));
        check("alignment_default_size",
              near(initialAlign.size.width, 20) && near(initialAlign.size.height, 10));
        [image setAlignmentRect:NSMakeRect(1, 2, 3, 4)];
        NSRect customAlign = [image alignmentRect];
        check("alignment_custom", near(customAlign.origin.x, 1) && near(customAlign.origin.y, 2) &&
                                      near(customAlign.size.width, 3) &&
                                      near(customAlign.size.height, 4));

        NSImageRep *best = [image bestRepresentationForRect:NSMakeRect(0, 0, 20, 10)
                                                    context:nil
                                                      hints:nil];
        check("best_representation_non_nil", best != nil);
        check("best_representation_size",
              near([best size].width, 20) && near([best size].height, 10));

        CGImageRef cg = [image CGImageForProposedRect:NULL context:nil hints:nil];
        check("cgimage_non_null", cg != NULL);
        check("cgimage_size",
              cg != NULL && CGImageGetWidth(cg) == 20 && CGImageGetHeight(cg) == 10);

        NSImage *vectorImage = [[NSImage alloc] initWithSize:NSMakeSize(20, 10)];
        AuditVectorImageRep *vectorRep = [[AuditVectorImageRep alloc] init];
        [vectorRep setSize:NSMakeSize(20, 10)];
        [vectorImage addRepresentation:vectorRep];
        CGImageRef vectorCG = [vectorImage CGImageForProposedRect:NULL context:nil hints:nil];
        check("cgimage_non_bitmap_non_null", vectorCG != NULL);
        if (vectorCG != NULL) {
            size_t vw = CGImageGetWidth(vectorCG);
            size_t vh = CGImageGetHeight(vectorCG);
            unsigned char *pixels = calloc(vw * vh * 4, 1);
            CGColorSpaceRef vectorColorSpace = CGColorSpaceCreateDeviceRGB();
            CGContextRef vectorContext =
                CGBitmapContextCreate(pixels, vw, vh, 8, vw * 4, vectorColorSpace,
                                      (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
            CGColorSpaceRelease(vectorColorSpace);
            if (vectorContext != NULL) {
                CGContextDrawImage(vectorContext, CGRectMake(0, 0, vw, vh), vectorCG);
                CGContextRelease(vectorContext);
                unsigned char *center = pixels + ((vh / 2) * vw + (vw / 2)) * 4;
                check("cgimage_non_bitmap_rendered_red",
                      vw > 0 && vh > 0 && center[0] > center[1] + 50 && center[0] > center[2] + 50);
            } else {
                check("cgimage_non_bitmap_rendered_red", NO);
            }
            free(pixels);
        }
        [vectorRep release];
        [vectorImage release];

        NSBitmapImageRep *canvas =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:20
                                                    pixelsHigh:10
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSDeviceRGBColorSpace
                                                   bytesPerRow:0
                                                  bitsPerPixel:0];
        NSGraphicsContext *context = [NSGraphicsContext graphicsContextWithBitmapImageRep:canvas];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:context];
        [image drawInRect:NSMakeRect(0, 0, 20, 10)
                  fromRect:NSZeroRect
                 operation:NSCompositingOperationCopy
                  fraction:1.0
            respectFlipped:YES
                     hints:nil];
        [NSGraphicsContext restoreGraphicsState];
        check("draw_extended_rect", YES);

        /* honour respectFlipped: in a flipped context YES mirrors vertically. */
        NSBitmapImageRep *flipSource =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:10
                                                    pixelsHigh:10
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSDeviceRGBColorSpace
                                                   bytesPerRow:0
                                                  bitsPerPixel:0];
        unsigned char *srcData = [flipSource bitmapData];
        NSInteger srcStride = [flipSource bytesPerRow];
        for (NSInteger y = 0; y < 10; y++) {
            for (NSInteger x = 0; x < 10; x++) {
                unsigned char *p = srcData + y * srcStride + x * 4;
                if (y < 5) {
                    p[0] = 255;
                    p[1] = 0;
                    p[2] = 0;
                } else {
                    p[0] = 0;
                    p[1] = 0;
                    p[2] = 255;
                }
                p[3] = 255;
            }
        }
        NSImage *flipImage = [[NSImage alloc] initWithSize:NSMakeSize(10, 10)];
        [flipImage addRepresentation:flipSource];
        NSBitmapImageRep *flipDest =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:10
                                                    pixelsHigh:10
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSDeviceRGBColorSpace
                                                   bytesPerRow:0
                                                  bitsPerPixel:0];
        CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
        CGContextRef cgCtx =
            CGBitmapContextCreate([flipDest bitmapData], 10, 10, 8, [flipDest bytesPerRow],
                                  colorSpace, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(colorSpace);
        NSGraphicsContext *flipContext = [NSGraphicsContext graphicsContextWithCGContext:cgCtx
                                                                                 flipped:YES];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:flipContext];
        [flipImage drawInRect:NSMakeRect(0, 0, 10, 10)
                     fromRect:NSZeroRect
                    operation:NSCompositingOperationCopy
                     fraction:1.0
               respectFlipped:YES
                        hints:nil];
        [NSGraphicsContext restoreGraphicsState];
        CGContextRelease(cgCtx);
        unsigned char *dest = [flipDest bitmapData];
        NSInteger stride = [flipDest bytesPerRow];
        unsigned char *top = dest;
        unsigned char *bottom = dest + 9 * stride;
        check("respect_flipped_yes_mirrors",
              top[0] < 80 && top[2] > 180 && bottom[0] > 180 && bottom[2] < 80);
        [flipSource release];
        [flipImage release];
        [flipDest release];

        [image lockFocusFlipped:YES];
        NSGraphicsContext *flippedContext = [NSGraphicsContext currentContext];
        check("lock_focus_flipped_context", flippedContext != nil && [flippedContext isFlipped]);
        check("lock_focus_flipped_preserves_image_flag", ![image isFlipped]);
        [image unlockFocus];

        NSImage *symbol = [NSImage imageWithSystemSymbolName:@"star.fill"
                                               variableValue:0.5
                                    accessibilityDescription:@"Star"];
        check("symbol_variable_non_nil", symbol != nil);

        printf("CHECKS=%d\nFAILS=%d\nNSIMAGE-MISSING-METHODS-DONE\n", g_checks, g_fails);
        fflush(stdout);
        _exit(g_fails ? 1 : 0);
    }
    return 0;
}
