// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nstextfield_nscontrol_missing_methods_test.m
// Host-first parity test for common missing NSTextField/NSControl methods.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <stdio.h>
#import <string.h>
#import <unistd.h>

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

static NSBitmapImageRep *render_label(NSTextField *label, NSLineBreakMode mode) {
    [label setLineBreakMode:mode];
    [[label cell] setTextColor:[NSColor blackColor]];
    NSBitmapImageRep *rep =
        [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                 pixelsWide:120
                                                 pixelsHigh:24
                                              bitsPerSample:8
                                            samplesPerPixel:4
                                                   hasAlpha:YES
                                                   isPlanar:NO
                                             colorSpaceName:NSDeviceRGBColorSpace
                                                bytesPerRow:0
                                               bitsPerPixel:0] autorelease];
    NSGraphicsContext *context = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:context];
    [[NSColor whiteColor] setFill];
    NSRectFill(NSMakeRect(0, 0, 120, 24));
    [[label cell] drawWithFrame:NSMakeRect(0, 0, 120, 24) inView:label];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}

static int dark_pixels(NSBitmapImageRep *rep) {
    unsigned char *data = [rep bitmapData];
    NSInteger bpr = [rep bytesPerRow];
    NSInteger w = [rep pixelsWide];
    NSInteger h = [rep pixelsHigh];
    int count = 0;
    for (NSInteger y = 0; y < h; y++) {
        for (NSInteger x = 0; x < w; x++) {
            unsigned char *p = data + y * bpr + x * 4;
            if (p[0] + p[1] + p[2] < 3 * 160)
                count++;
        }
    }
    return count;
}

static BOOL same_bitmap(NSBitmapImageRep *a, NSBitmapImageRep *b) {
    NSData *da = [a representationUsingType:(NSBitmapImageFileType)1
                                 properties:@{}] /* BMP on both SDKs */;
    NSData *db = [b representationUsingType:(NSBitmapImageFileType)1
                                 properties:@{}] /* BMP on both SDKs */;
    return da != nil && db != nil && [da isEqualToData:db];
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        (void)[NSApplication sharedApplication];
        NSTextField *control = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 100, 24)];
        NSCell *cell = [control cell];
        check("control_cell_non_nil", cell != nil);
        check("control_cell_responds_line_break",
              [cell respondsToSelector:@selector(lineBreakMode)]);
        check("cell_uses_single_line_methods",
              [cell respondsToSelector:@selector(usesSingleLineMode)] &&
                  [cell respondsToSelector:@selector(setUsesSingleLineMode:)]);

        check("default_line_break_mode", [control lineBreakMode] == NSLineBreakByWordWrapping &&
                                             [cell lineBreakMode] == NSLineBreakByWordWrapping);
        [control setLineBreakMode:NSLineBreakByTruncatingTail];
        check("control_set_line_break_through_cell",
              [control lineBreakMode] == NSLineBreakByTruncatingTail &&
                  [cell lineBreakMode] == NSLineBreakByTruncatingTail);
        [cell setLineBreakMode:NSLineBreakByTruncatingMiddle];
        check("cell_set_line_break_reflected_on_control",
              [control lineBreakMode] == NSLineBreakByTruncatingMiddle &&
                  [cell lineBreakMode] == NSLineBreakByTruncatingMiddle);

        check("default_not_highlighted", ![control isHighlighted] && ![cell isHighlighted]);
        [control setHighlighted:YES];
        check("control_set_highlighted_through_cell",
              [control isHighlighted] && [cell isHighlighted]);
        [cell setHighlighted:NO];
        check("cell_set_highlighted_reflected_on_control",
              ![control isHighlighted] && ![cell isHighlighted]);
        [control setHighlighted:NO];

        check("default_represented_object_nil",
              [control representedObject] == nil && [cell representedObject] == nil);
        NSObject *represented = [[NSObject alloc] init];
        [control setRepresentedObject:represented];
        check("control_set_represented_object_through_cell",
              [control representedObject] == represented &&
                  [cell representedObject] == represented);
        NSObject *other = [[NSObject alloc] init];
        [cell setRepresentedObject:other];
        check("cell_set_represented_object_reflected_on_control",
              [control representedObject] == other && [cell representedObject] == other);
        [control setRepresentedObject:nil];
        check("clear_represented_object",
              [control representedObject] == nil && [cell representedObject] == nil);
        [represented release];
        [other release];

        check("default_not_single_line",
              ![control usesSingleLineMode] && ![cell usesSingleLineMode]);
        [control setUsesSingleLineMode:YES];
        check("control_set_single_line_through_cell",
              [control usesSingleLineMode] && [cell usesSingleLineMode]);
        [cell setUsesSingleLineMode:NO];
        check("cell_set_single_line_reflected_on_control",
              ![control usesSingleLineMode] && ![cell usesSingleLineMode]);
        [control setUsesSingleLineMode:NO];
        [control release];

        NSTextField *label = [NSTextField labelWithString:@"A very long truncated label"];
        check("label_non_nil", label != nil);
        check("label_class", [label isKindOfClass:[NSTextField class]]);
        check("label_string", [[label stringValue] isEqualToString:@"A very long truncated label"]);
        check("label_not_editable", ![label isEditable]);
        check("label_not_selectable", ![label isSelectable]);
        check("label_not_bezeled", ![label isBezeled]);
        check("label_no_background", ![label drawsBackground]);
        check("label_nonzero_frame", [label frame].size.height > 0 && [label frame].size.width > 0);

        NSBitmapImageRep *truncated = render_label(label, NSLineBreakByTruncatingTail);
        NSBitmapImageRep *clipped = render_label(label, NSLineBreakByClipping);
        NSBitmapImageRep *wrapped = render_label(label, NSLineBreakByWordWrapping);
        check("drawn_truncated_label_has_ink", dark_pixels(truncated) > 0);
        check("drawn_truncated_label_differs_from_clipping", !same_bitmap(truncated, clipped));
        check("drawn_truncated_label_differs_from_wrapping", !same_bitmap(truncated, wrapped));
        check("label_line_break_forwarded_to_cell",
              [label lineBreakMode] == NSLineBreakByWordWrapping &&
                  [[label cell] lineBreakMode] == NSLineBreakByWordWrapping);
        [label release];

        NSTextField *field = [NSTextField textFieldWithString:@"World"];
        check("textfield_non_nil", field != nil);
        check("textfield_class", [field isKindOfClass:[NSTextField class]]);
        check("textfield_string", [[field stringValue] isEqualToString:@"World"]);
        check("textfield_editable", [field isEditable]);
        check("textfield_selectable", [field isSelectable]);
        check("textfield_bezeled", [field isBezeled]);
        check("textfield_background", [field drawsBackground]);

        [field setBezelStyle:NSTextFieldRoundedBezel];
        check("textfield_set_bezel_style",
              [(NSTextFieldCell *)[field cell] bezelStyle] == NSTextFieldRoundedBezel);
        [field release];

        printf("CHECKS=%d\nFAILS=%d\nNSTEXTFIELD-NSCONTROL-MISSING-METHODS-DONE\n", g_checks,
               g_fails);
        fflush(stdout);
        _exit(g_fails ? 1 : 0);
    }
    return 0;
}
