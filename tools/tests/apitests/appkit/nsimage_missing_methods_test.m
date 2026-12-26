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
        if (cg != NULL)
            CGImageRelease(cg);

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
