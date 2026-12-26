/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Control-gallery parity probe: draws one AppKit control scene into an offscreen bitmap. */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

@interface EdenControlGalleryBackdropView : NSView
@end

@implementation EdenControlGalleryBackdropView
- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor colorWithSRGBRed:245.0 / 255.0 green:242.0 / 255.0 blue:236.0 / 255.0
                         alpha:1.0] setFill];
    NSRectFill(dirtyRect);
}
@end

static void GalleryMetric(const char *name, double value) {
    printf("METRIC %s %.3f\n", name, value);
}

static void GalleryMetricSize(const char *name, NSSize size) {
    char key[160];
    snprintf(key, sizeof key, "%s_width", name);
    GalleryMetric(key, size.width);
    snprintf(key, sizeof key, "%s_height", name);
    GalleryMetric(key, size.height);
}

static void GalleryRegion(const char *name, NSRect rect, int canvas_height) {
    int x = (int)llround(rect.origin.x);
    int y = (int)llround((double)canvas_height - NSMaxY(rect));
    int w = (int)llround(rect.size.width);
    int h = (int)llround(rect.size.height);
    printf("REGION %s %d %d %d %d\n", name, x, y, w, h);
}

static void GalleryDumpBitmap(const unsigned char *pixels, int width, int height) {
    printf("SCENE gallery %d %d\n", width, height);
    for (int y = 0; y < height; y++) {
        printf("ROW %d", y);
        int x = 0;
        while (x < width) {
            const unsigned char *p = pixels + ((size_t)y * (size_t)width + (size_t)x) * 4u;
            unsigned int pixel = ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) |
                                 ((unsigned int)p[2] << 8) | (unsigned int)p[3];
            int count = 1;
            while (x + count < width) {
                const unsigned char *q =
                    pixels + ((size_t)y * (size_t)width + (size_t)(x + count)) * 4u;
                unsigned int next = ((unsigned int)q[0] << 24) | ((unsigned int)q[1] << 16) |
                                    ((unsigned int)q[2] << 8) | (unsigned int)q[3];
                if (next != pixel)
                    break;
                count++;
            }
            printf(" %d:%d:%08x", x, count, pixel);
            x += count;
        }
        printf("\n");
    }
}

static unsigned char *GalleryRenderView(NSView *view, int *out_width, int *out_height) {
    NSRect bounds = [view bounds];
    int width = (int)llround(bounds.size.width);
    int height = (int)llround(bounds.size.height);
    if (width <= 0 || height <= 0)
        return NULL;
    unsigned char *pixels = (unsigned char *)calloc((size_t)width * (size_t)height * 4u, 1u);
    if (pixels == NULL)
        return NULL;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context =
        CGBitmapContextCreate(pixels, (size_t)width, (size_t)height, 8, (size_t)width * 4u, space,
                              kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (context == NULL) {
        free(pixels);
        return NULL;
    }
    CGContextClearRect(context, CGRectMake(0, 0, width, height));
    NSGraphicsContext *graphics = [NSGraphicsContext graphicsContextWithCGContext:context
                                                                          flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:graphics];
    @try {
        [view displayRectIgnoringOpacity:bounds inContext:graphics];
    } @catch (NSException *exception) {
        printf("EXCEPTION %s %s\n", [[exception name] UTF8String], [[exception reason] UTF8String]);
    }
    [NSGraphicsContext restoreGraphicsState];
    CGContextRelease(context);
    *out_width = width;
    *out_height = height;
    return pixels;
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        if (aqua != nil)
            [NSApp setAppearance:aqua];

        printf("GALLERY_BEGIN\n");

        NSRect content_rect = NSMakeRect(0, 0, 320, 220);
        NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                           NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        NSWindow *window = [[NSWindow alloc] initWithContentRect:content_rect
                                                       styleMask:style
                                                         backing:NSBackingStoreBuffered
                                                           defer:NO];
        [window setReleasedWhenClosed:NO];
        [window setTitle:@"Gallery"];
        if (aqua != nil)
            [window setAppearance:aqua];
        EdenControlGalleryBackdropView *root =
            [[EdenControlGalleryBackdropView alloc] initWithFrame:content_rect];
        [window setContentView:root];

        NSFont *font = [NSFont systemFontOfSize:13.0];
        NSButton *push = [[NSButton alloc] initWithFrame:NSMakeRect(16, 186, 86, 24)];
        [push setTitle:@"Cancel"];
        [push setBezelStyle:NSRoundedBezelStyle];
        [push setFont:font];
        [root addSubview:push];

        NSButton *push_default = [[NSButton alloc] initWithFrame:NSMakeRect(110, 186, 86, 24)];
        [push_default setTitle:@"OK"];
        [push_default setBezelStyle:NSRoundedBezelStyle];
        [push_default setKeyEquivalent:@"\r"];
        [push_default setFont:font];
        [root addSubview:push_default];

        NSButton *checkbox_on = [[NSButton alloc] initWithFrame:NSMakeRect(16, 159, 130, 18)];
        [checkbox_on setButtonType:NSSwitchButton];
        [checkbox_on setTitle:@"Check"];
        [checkbox_on setState:NSControlStateValueOn];
        [checkbox_on setFont:font];
        [root addSubview:checkbox_on];

        NSButton *checkbox_off = [[NSButton alloc] initWithFrame:NSMakeRect(154, 159, 130, 18)];
        [checkbox_off setButtonType:NSSwitchButton];
        [checkbox_off setTitle:@"Unchecked"];
        [checkbox_off setState:NSControlStateValueOff];
        [checkbox_off setFont:font];
        [root addSubview:checkbox_off];

        NSSwitch *switch_on = [[NSSwitch alloc] initWithFrame:NSMakeRect(250, 185, 54, 24)];
        [switch_on setState:NSControlStateValueOn];
        [root addSubview:switch_on];
        NSSwitch *switch_off = [[NSSwitch alloc] initWithFrame:NSMakeRect(250, 157, 54, 24)];
        [switch_off setState:NSControlStateValueOff];
        [root addSubview:switch_off];

        NSSegmentedControl *segmented =
            [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(16, 124, 180, 24)];
        [segmented setSegmentCount:3];
        [segmented setLabel:@"One" forSegment:0];
        [segmented setLabel:@"Two" forSegment:1];
        [segmented setLabel:@"Three" forSegment:2];
        [segmented setSelectedSegment:1];
        [segmented setFont:font];
        [root addSubview:segmented];

        NSPopUpButton *popup = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(210, 124, 94, 24)
                                                          pullsDown:NO];
        [popup addItemWithTitle:@"Alpha"];
        [popup addItemWithTitle:@"Beta"];
        [popup selectItemWithTitle:@"Alpha"];
        [popup setFont:font];
        [root addSubview:popup];

        NSButton *radio_on = [[NSButton alloc] initWithFrame:NSMakeRect(16, 97, 72, 18)];
        [radio_on setButtonType:NSRadioButton];
        [radio_on setTitle:@"Radio"];
        [radio_on setState:NSControlStateValueOn];
        [radio_on setFont:font];
        [root addSubview:radio_on];
        NSButton *radio_off = [[NSButton alloc] initWithFrame:NSMakeRect(96, 97, 72, 18)];
        [radio_off setButtonType:NSRadioButton];
        [radio_off setTitle:@"Off"];
        [radio_off setState:NSControlStateValueOff];
        [radio_off setFont:font];
        [root addSubview:radio_off];

        NSTextField *text_field = [[NSTextField alloc] initWithFrame:NSMakeRect(176, 94, 128, 24)];
        [text_field setStringValue:@"Hello"];
        [text_field setBezeled:YES];
        [text_field setDrawsBackground:YES];
        [text_field setFont:font];
        [root addSubview:text_field];

        NSSlider *slider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 66, 180, 24)];
        [slider setMinValue:0.0];
        [slider setMaxValue:100.0];
        [slider setDoubleValue:60.0];
        [root addSubview:slider];

        NSSearchField *search = [[NSSearchField alloc] initWithFrame:NSMakeRect(210, 66, 94, 24)];
        [search setStringValue:@"Find"];
        [search setFont:font];
        [root addSubview:search];

        NSButton *disabled = [[NSButton alloc] initWithFrame:NSMakeRect(16, 32, 86, 24)];
        [disabled setTitle:@"Disabled"];
        [disabled setBezelStyle:NSRoundedBezelStyle];
        [disabled setEnabled:NO];
        [disabled setFont:font];
        [root addSubview:disabled];

        NSProgressIndicator *progress =
            [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(110, 40, 194, 8)];
        [progress setStyle:NSProgressIndicatorBarStyle];
        [progress setIndeterminate:NO];
        [progress setMinValue:0.0];
        [progress setMaxValue:100.0];
        [progress setDoubleValue:55.0];
        [root addSubview:progress];

        NSTableView *table = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 200, 100)];
        NSTableColumn *column = [[NSTableColumn alloc] initWithIdentifier:@"name"];
        [column setWidth:80.0];
        [table addTableColumn:column];

        NSView *frame_view = root.superview;
        NSRect frame_bounds = [frame_view bounds];
        double titlebar_height = NSHeight(frame_bounds) - NSHeight([root frame]);
        GalleryMetric("titlebar_height", titlebar_height);
        GalleryMetric("frame_width", NSWidth(frame_bounds));
        GalleryMetric("frame_height", NSHeight(frame_bounds));
        NSSize push_cell = [[push cell] cellSize];
        NSSize checkbox_cell = [[checkbox_on cell] cellSize];
        NSSize radio_cell = [[radio_on cell] cellSize];
        NSSize switch_intrinsic = [switch_on intrinsicContentSize];
        NSSize slider_cell = [[slider cell] cellSize];
        NSSize segmented_cell = [[segmented cell] cellSize];
        NSSize textfield_cell = [[text_field cell] cellSize];
        NSSize search_cell = [[search cell] cellSize];
        NSSize popup_cell = [[popup cell] cellSize];
        NSSize progress_fitting = [progress fittingSize];
        GalleryMetric("push_cell_width", push_cell.width);
        GalleryMetric("push_cell_height", push_cell.height);
        GalleryMetric("checkbox_cell_width", checkbox_cell.width);
        GalleryMetric("checkbox_cell_height", checkbox_cell.height);
        GalleryMetric("radio_cell_width", radio_cell.width);
        GalleryMetric("radio_cell_height", radio_cell.height);
        GalleryMetric("switch_intrinsic_width", switch_intrinsic.width);
        GalleryMetric("switch_intrinsic_height", switch_intrinsic.height);
        GalleryMetric("slider_cell_width", slider_cell.width);
        GalleryMetric("slider_cell_height", slider_cell.height);
        GalleryMetric("segmented_cell_width", segmented_cell.width);
        GalleryMetric("segmented_cell_height", segmented_cell.height);
        GalleryMetric("textfield_cell_width", textfield_cell.width);
        GalleryMetric("textfield_cell_height", textfield_cell.height);
        GalleryMetric("search_cell_width", search_cell.width);
        GalleryMetric("search_cell_height", search_cell.height);
        GalleryMetric("popup_cell_width", popup_cell.width);
        GalleryMetric("popup_cell_height", popup_cell.height);
        GalleryMetric("progress_fitting_width", progress_fitting.width);
        GalleryMetric("progress_fitting_height", progress_fitting.height);
        GalleryMetric("table_row_height", [table rowHeight]);
        GalleryMetric("table_header_height", [[table headerView] frame].size.height);

        NSFont *font13 = [NSFont systemFontOfSize:13.0];
        NSArray *control_sizes = @[
            @(NSRegularControlSize), @(NSSmallControlSize), @(NSMiniControlSize),
            @(NSControlSizeLarge)
        ];
        for (NSNumber *number in control_sizes) {
            NSControlSize cs = (NSControlSize)[number integerValue];
            char name[160];
            CGFloat tf_size =
                (cs == NSSmallControlSize) ? 11.0 : ((cs == NSMiniControlSize) ? 9.0 : 13.0);
            NSFont *size_font = [NSFont systemFontOfSize:tf_size];

            NSTextField *cs_text = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 128, 24)];
            [cs_text setStringValue:@"Hello"];
            [cs_text setBezeled:YES];
            [cs_text setDrawsBackground:YES];
            [cs_text setFont:size_font];
            [cs_text setControlSize:cs];
            snprintf(name, sizeof name, "textfield_cs%ld_hello", (long)cs);
            GalleryMetricSize(name, [[cs_text cell] cellSize]);

            NSTextField *cs_text_empty =
                [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 128, 24)];
            [cs_text_empty setStringValue:@""];
            [cs_text_empty setBezeled:YES];
            [cs_text_empty setDrawsBackground:YES];
            [cs_text_empty setFont:size_font];
            [cs_text_empty setControlSize:cs];
            snprintf(name, sizeof name, "textfield_cs%ld_empty", (long)cs);
            GalleryMetricSize(name, [[cs_text_empty cell] cellSize]);

            NSTextField *cs_text_long =
                [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 128, 24)];
            [cs_text_long setStringValue:@"Longer text"];
            [cs_text_long setBezeled:YES];
            [cs_text_long setDrawsBackground:YES];
            [cs_text_long setFont:font13];
            [cs_text_long setControlSize:cs];
            snprintf(name, sizeof name, "textfield_cs%ld_long", (long)cs);
            GalleryMetricSize(name, [[cs_text_long cell] cellSize]);

            NSPopUpButton *cs_popup = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 200, 24)
                                                                 pullsDown:NO];
            [cs_popup addItemWithTitle:@"Alpha"];
            [cs_popup setFont:font13];
            [cs_popup setControlSize:cs];
            snprintf(name, sizeof name, "popup_cs%ld_alpha", (long)cs);
            GalleryMetricSize(name, [[cs_popup cell] cellSize]);

            NSSearchField *cs_search =
                [[NSSearchField alloc] initWithFrame:NSMakeRect(0, 0, 120, 24)];
            [cs_search setFont:font13];
            [cs_search setControlSize:cs];
            [cs_search setStringValue:@""];
            snprintf(name, sizeof name, "search_cs%ld_empty", (long)cs);
            GalleryMetricSize(name, [[cs_search cell] cellSize]);
            [cs_search setStringValue:@"Find"];
            snprintf(name, sizeof name, "search_cs%ld_find", (long)cs);
            GalleryMetricSize(name, [[cs_search cell] cellSize]);

            NSProgressIndicator *cs_spinner =
                [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
            [cs_spinner setStyle:NSProgressIndicatorSpinningStyle];
            [cs_spinner setControlSize:cs];
            snprintf(name, sizeof name, "spinner_cs%ld_intrinsic", (long)cs);
            GalleryMetricSize(name, [cs_spinner intrinsicContentSize]);
            snprintf(name, sizeof name, "spinner_cs%ld_fitting", (long)cs);
            GalleryMetricSize(name, [cs_spinner fittingSize]);

            NSProgressIndicator *cs_bar =
                [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(0, 0, 194, 8)];
            [cs_bar setStyle:NSProgressIndicatorBarStyle];
            [cs_bar setIndeterminate:NO];
            [cs_bar setControlSize:cs];
            snprintf(name, sizeof name, "bar_cs%ld_intrinsic", (long)cs);
            GalleryMetricSize(name, [cs_bar intrinsicContentSize]);
            snprintf(name, sizeof name, "bar_cs%ld_fitting", (long)cs);
            GalleryMetricSize(name, [cs_bar fittingSize]);

            NSButton *cs_push = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 120, 30)];
            [cs_push setTitle:@"OK"];
            [cs_push setBezelStyle:NSRoundedBezelStyle];
            [cs_push setFont:font13];
            [cs_push setControlSize:cs];
            snprintf(name, sizeof name, "push_cs%ld_ok", (long)cs);
            GalleryMetricSize(name, [[cs_push cell] cellSize]);

            NSButton *cs_checkbox = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 120, 30)];
            [cs_checkbox setButtonType:NSSwitchButton];
            [cs_checkbox setTitle:@""];
            [cs_checkbox setFont:font13];
            [cs_checkbox setControlSize:cs];
            snprintf(name, sizeof name, "checkbox_cs%ld_empty", (long)cs);
            GalleryMetricSize(name, [[cs_checkbox cell] cellSize]);
            [cs_checkbox setTitle:@"OK"];
            snprintf(name, sizeof name, "checkbox_cs%ld_ok", (long)cs);
            GalleryMetricSize(name, [[cs_checkbox cell] cellSize]);

            NSButton *cs_radio = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 120, 30)];
            [cs_radio setButtonType:NSRadioButton];
            [cs_radio setTitle:@""];
            [cs_radio setFont:font13];
            [cs_radio setControlSize:cs];
            snprintf(name, sizeof name, "radio_cs%ld_empty", (long)cs);
            GalleryMetricSize(name, [[cs_radio cell] cellSize]);

            NSSegmentedControl *cs_segmented =
                [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(0, 0, 200, 28)];
            [cs_segmented setSegmentCount:3];
            [cs_segmented setLabel:@"One" forSegment:0];
            [cs_segmented setLabel:@"Two" forSegment:1];
            [cs_segmented setLabel:@"Three" forSegment:2];
            [cs_segmented setSelectedSegment:1];
            [cs_segmented setFont:font13];
            [cs_segmented setControlSize:cs];
            snprintf(name, sizeof name, "segmented_cs%ld", (long)cs);
            GalleryMetricSize(name, [[cs_segmented cell] cellSize]);

            NSSlider *cs_slider = [[NSSlider alloc] initWithFrame:NSMakeRect(0, 0, 180, 24)];
            [cs_slider setControlSize:cs];
            snprintf(name, sizeof name, "slider_cs%ld", (long)cs);
            GalleryMetricSize(name, [[cs_slider cell] cellSize]);

            NSSwitch *cs_switch = [[NSSwitch alloc] initWithFrame:NSMakeRect(0, 0, 54, 24)];
            [cs_switch setControlSize:cs];
            snprintf(name, sizeof name, "switch_cs%ld", (long)cs);
            GalleryMetricSize(name, [cs_switch intrinsicContentSize]);
        }

        NSTextField *font36_field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 200, 60)];
        [font36_field setStringValue:@"Hello"];
        [font36_field setBezeled:YES];
        [font36_field setDrawsBackground:YES];
        [font36_field setFont:[NSFont systemFontOfSize:36.0]];
        GalleryMetricSize("textfield_font36_hello", [[font36_field cell] cellSize]);

        NSTextField *short_field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 120, 24)];
        [short_field setStringValue:@"A"];
        [short_field setBezeled:YES];
        [short_field setDrawsBackground:YES];
        [short_field setFont:font13];
        GalleryMetricSize("textfield_short_a", [[short_field cell] cellSize]);

        NSTextField *multiline_field =
            [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 200, 80)];
        [multiline_field setStringValue:@"One\nTwo\nThree"];
        [multiline_field setBezeled:YES];
        [multiline_field setDrawsBackground:YES];
        [multiline_field setFont:font13];
        GalleryMetricSize("textfield_multiline_three", [[multiline_field cell] cellSize]);

        NSPopUpButton *widest_popup = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 220, 24)
                                                                 pullsDown:NO];
        [widest_popup addItemWithTitle:@"A"];
        [widest_popup addItemWithTitle:@"Long option"];
        [widest_popup addItemWithTitle:@"B"];
        [widest_popup selectItemWithTitle:@"A"];
        [widest_popup setFont:font13];
        GalleryMetricSize("popup_widest_unselected", [[widest_popup cell] cellSize]);

        NSSearchField *long_search =
            [[NSSearchField alloc] initWithFrame:NSMakeRect(0, 0, 200, 24)];
        [long_search setStringValue:@"Longer query"];
        [long_search setFont:font13];
        GalleryMetricSize("search_long_query", [[long_search cell] cellSize]);

        for (int style = 0; style <= 15; style++) {
            NSButton *bezel = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 150, 40)];
            [bezel setTitle:@"OK"];
            [bezel setBezelStyle:(NSBezelStyle)style];
            [bezel setFont:font13];
            char name[64];
            snprintf(name, sizeof name, "bezel%02d_ok", style);
            GalleryMetricSize(name, [[bezel cell] cellSize]);
            [bezel setTitle:@""];
            snprintf(name, sizeof name, "bezel%02d_empty", style);
            GalleryMetricSize(name, [[bezel cell] cellSize]);
        }

        NSButton *push_font36 = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 200, 60)];
        [push_font36 setTitle:@"OK"];
        [push_font36 setBezelStyle:NSRoundedBezelStyle];
        [push_font36 setFont:[NSFont systemFontOfSize:36.0]];
        GalleryMetricSize("push_font36_ok", [[push_font36 cell] cellSize]);

        int canvas_height = (int)llround(NSHeight(frame_bounds));
        GalleryRegion("titlebar",
                      NSMakeRect(0, NSHeight([root frame]), NSWidth(frame_bounds), titlebar_height),
                      canvas_height);
        GalleryRegion("push_normal", [push frame], canvas_height);
        GalleryRegion("push_default", [push_default frame], canvas_height);
        GalleryRegion("checkbox_on", [checkbox_on frame], canvas_height);
        GalleryRegion("checkbox_off", [checkbox_off frame], canvas_height);
        GalleryRegion("switch_on", [switch_on frame], canvas_height);
        GalleryRegion("switch_off", [switch_off frame], canvas_height);
        GalleryRegion("segmented", [segmented frame], canvas_height);
        GalleryRegion("popup", [popup frame], canvas_height);
        GalleryRegion("radio_on", [radio_on frame], canvas_height);
        GalleryRegion("radio_off", [radio_off frame], canvas_height);
        GalleryRegion("text_field", [text_field frame], canvas_height);
        GalleryRegion("slider", [slider frame], canvas_height);
        GalleryRegion("search", [search frame], canvas_height);
        GalleryRegion("disabled_push", [disabled frame], canvas_height);
        GalleryRegion("progress", [progress frame], canvas_height);

        int width = 0, height = 0;
        unsigned char *pixels = GalleryRenderView(frame_view, &width, &height);
        if (pixels == NULL) {
            printf("GALLERY_RENDER_FAILED\n");
            printf("GALLERY_END\n");
            return 1;
        }
        GalleryDumpBitmap(pixels, width, height);
        printf("GALLERY_END\n");
        free(pixels);
    }
    return 0;
}
