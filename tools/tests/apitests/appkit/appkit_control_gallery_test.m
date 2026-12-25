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
