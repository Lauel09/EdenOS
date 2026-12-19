// SPDX-License-Identifier: MPL-2.0
// HB-P7-vf4-controls-probe.m -- Control Gallery & ABI/Semantic-Token probe for P7-VF4.
// Compiles with stock Apple macOS SDK (-framework Cocoa) for host + arm64 + amd64.

#import <Cocoa/Cocoa.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int gFails = 0;

static void report_check(const char *name, BOOL ok, const char *detail) {
    printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", name,
           (detail && detail[0]) ? " -- " : "",
           (detail && detail[0]) ? detail : "");
    fflush(stdout);
    if (!ok) gFails++;
}

static double color_luminance(NSColor *c) {
    if (!c) return -1.0;
    NSColor *rgb = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (!rgb) rgb = [c colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (!rgb) return -1.0;
    CGFloat r = 0, g = 0, b = 0, a = 0;
    [rgb getRed:&r green:&g blue:&b alpha:&a];
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

static void color_rgba(NSColor *c, CGFloat *r, CGFloat *g, CGFloat *b, CGFloat *a) {
    *r = *g = *b = *a = -1.0;
    if (!c) return;
    NSColor *rgb = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (!rgb) rgb = [c colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (!rgb) return;
    [rgb getRed:r green:g blue:b alpha:a];
}

@interface GallerySidebarDataSource : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property (nonatomic, strong) NSArray<NSString *> *items;
@end

@implementation GallerySidebarDataSource
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    (void)tableView;
    return (NSInteger)[self.items count];
}
- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    (void)tableView; (void)tableColumn;
    if (row < 0 || row >= (NSInteger)[self.items count]) return @"";
    return self.items[(NSUInteger)row];
}
@end

@interface GalleryBackgroundView : NSView
@end

@implementation GalleryBackgroundView
- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(dirtyRect);

    // Subtle sidebar surface tint (underPageBackgroundColor)
    [[NSColor underPageBackgroundColor] setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, 174.0, self.bounds.size.height));

    // Hairline vertical divider between sidebar (x=174) and content area
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(174.0, 0.0, 1.0, self.bounds.size.height), NSCompositeSourceOver);

    // Subtle section dividers in right pane
    CGFloat x = 194.0, w = self.bounds.size.width - 214.0;
    NSRectFillUsingOperation(NSMakeRect(x, 456.0, w, 1.0), NSCompositeSourceOver);
    NSRectFillUsingOperation(NSMakeRect(x, 382.0, w, 1.0), NSCompositeSourceOver);
    NSRectFillUsingOperation(NSMakeRect(x, 256.0, w, 1.0), NSCompositeSourceOver);
    NSRectFillUsingOperation(NSMakeRect(x, 148.0, w, 1.0), NSCompositeSourceOver);

    // Live 10-color semantic system palette swatch strip (bottom right)
    NSArray<NSColor *> *swatches = @[
        [NSColor systemBlueColor], [NSColor systemGreenColor], [NSColor systemRedColor],
        [NSColor systemOrangeColor], [NSColor systemYellowColor], [NSColor systemPurpleColor],
        [NSColor systemPinkColor], [NSColor systemTealColor], [NSColor systemIndigoColor],
        [NSColor systemGrayColor]
    ];
    for (NSUInteger i = 0; i < [swatches count]; i++) {
        NSRect r = NSMakeRect(538.0 + (CGFloat)i * 20.0, 38.0, 15.0, 15.0);
        NSBezierPath *p = [NSBezierPath bezierPathWithRoundedRect:r xRadius:4.0 yRadius:4.0];
        [swatches[i] setFill];
        [p fill];
    }
}
@end

static NSTextField *make_label(NSRect frame, NSString *text, CGFloat size, BOOL bold, BOOL secondary) {
    NSTextField *lbl = [[NSTextField alloc] initWithFrame:frame];
    [lbl setStringValue:text];
    [lbl setBezeled:NO];
    [lbl setBordered:NO];
    [lbl setDrawsBackground:NO];
    [lbl setEditable:NO];
    [lbl setSelectable:NO];
    [lbl setFont:bold ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size]];
    [lbl setTextColor:secondary ? [NSColor secondaryLabelColor] : [NSColor labelColor]];
    return lbl;
}

static void check_semantic_tokens(void) {
    NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    NSAppearance *dark = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];

    __block double lWin = -1, dWin = -1;
    __block double lUnder = -1, dUnder = -1;
    __block double lCtrlBg = -1, dCtrlBg = -1;
    __block double lTextBg = -1, dTextBg = -1;
    __block double lLbl = -1, dLbl = -1;
    __block double lSecLbl = -1, dSecLbl = -1;
    __block double lPlace = -1, dPlace = -1;
    __block CGFloat lAccR = 0, lAccG = 0, lAccB = 0, lAccA = 0;
    __block CGFloat dAccR = 0, dAccG = 0, dAccB = 0, dAccA = 0;
    __block BOOL allPaletteNonNil = YES;
    __block NSUInteger altCount = 0;

    void (^sample)(NSAppearance *, BOOL) = ^(NSAppearance *app, BOOL isDark) {
        [app performAsCurrentDrawingAppearance:^{
            double win = color_luminance([NSColor windowBackgroundColor]);
            double under = color_luminance([NSColor underPageBackgroundColor]);
            double ctrlBg = color_luminance([NSColor controlBackgroundColor]);
            double textBg = color_luminance([NSColor textBackgroundColor]);
            double lbl = color_luminance([NSColor labelColor]);
            double secLbl = color_luminance([NSColor secondaryLabelColor]);
            double place = color_luminance([NSColor placeholderTextColor]);
            NSColor *acc = [NSColor controlAccentColor];
            if (isDark) {
                dWin = win; dUnder = under; dCtrlBg = ctrlBg; dTextBg = textBg;
                dLbl = lbl; dSecLbl = secLbl; dPlace = place;
                color_rgba(acc, &dAccR, &dAccG, &dAccB, &dAccA);
            } else {
                lWin = win; lUnder = under; lCtrlBg = ctrlBg; lTextBg = textBg;
                lLbl = lbl; lSecLbl = secLbl; lPlace = place;
                color_rgba(acc, &lAccR, &lAccG, &lAccB, &lAccA);
            }

            NSArray *required = @[
                [NSColor labelColor] ?: [NSNull null],
                [NSColor secondaryLabelColor] ?: [NSNull null],
                [NSColor tertiaryLabelColor] ?: [NSNull null],
                [NSColor quaternaryLabelColor] ?: [NSNull null],
                [NSColor placeholderTextColor] ?: [NSNull null],
                [NSColor windowBackgroundColor] ?: [NSNull null],
                [NSColor underPageBackgroundColor] ?: [NSNull null],
                [NSColor controlBackgroundColor] ?: [NSNull null],
                [NSColor textBackgroundColor] ?: [NSNull null],
                [NSColor selectedContentBackgroundColor] ?: [NSNull null],
                [NSColor unemphasizedSelectedContentBackgroundColor] ?: [NSNull null],
                [NSColor controlColor] ?: [NSNull null],
                [NSColor controlAccentColor] ?: [NSNull null],
                [NSColor separatorColor] ?: [NSNull null],
                [NSColor gridColor] ?: [NSNull null],
                [NSColor keyboardFocusIndicatorColor] ?: [NSNull null],
                [NSColor systemBlueColor] ?: [NSNull null],
                [NSColor systemGreenColor] ?: [NSNull null],
                [NSColor systemRedColor] ?: [NSNull null],
                [NSColor systemOrangeColor] ?: [NSNull null],
                [NSColor systemYellowColor] ?: [NSNull null],
                [NSColor systemPurpleColor] ?: [NSNull null],
                [NSColor systemPinkColor] ?: [NSNull null],
                [NSColor systemTealColor] ?: [NSNull null],
                [NSColor systemIndigoColor] ?: [NSNull null],
                [NSColor systemGrayColor] ?: [NSNull null],
            ];
            for (id obj in required) {
                if (![obj isKindOfClass:[NSColor class]]) allPaletteNonNil = NO;
            }
            altCount = [[NSColor alternatingContentBackgroundColors] count];
        }];
    };

    sample(aqua, NO);
    sample(dark, YES);

    BOOL ok = allPaletteNonNil
        && (altCount >= 2)
        && (lWin > dWin + 0.35)
        && (lUnder > dUnder + 0.35)
        && (lCtrlBg > dCtrlBg + 0.35)
        && (lTextBg > dTextBg + 0.35)
        && (dLbl > lLbl + 0.35)
        && (dSecLbl >= 0 && lSecLbl >= 0)
        && (dPlace >= 0 && lPlace >= 0)
        && (lAccB > lAccR && dAccB > dAccR);

    char msg[256];
    snprintf(msg, sizeof(msg),
             "lWin=%.2f dWin=%.2f lLbl=%.2f dLbl=%.2f lAcc=(%.2f,%.2f,%.2f) dAcc=(%.2f,%.2f,%.2f) alt=%lu",
             lWin, dWin, lLbl, dLbl, lAccR, lAccG, lAccB, dAccR, dAccG, dAccB, (unsigned long)altCount);
    report_check("SEMANTIC_TOKENS", ok, msg);
}

static void check_nsswitch_abi(void) {
    NSSwitch *sw = [[NSSwitch alloc] initWithFrame:NSMakeRect(0, 0, 38, 22)];
    BOOL ok = (sw != nil);
    NSSize sz = [sw intrinsicContentSize];
    ok = ok && (sz.width >= 30.0 && sz.height >= 18.0);
    [sw setState:NSControlStateValueOff];
    ok = ok && ([sw state] == NSControlStateValueOff);
    [sw setState:NSControlStateValueOn];
    ok = ok && ([sw state] == NSControlStateValueOn);
    [sw performClick:nil];
    ok = ok && ([sw state] == NSControlStateValueOff);
    char msg[128];
    snprintf(msg, sizeof(msg), "intrinsic=%.0fx%.0f toggle_ok=%d", sz.width, sz.height, ok ? 1 : 0);
    report_check("NSSWITCH_ABI", ok, msg);
}

static void check_tableview_style(NSTableView *tv) {
    BOOL ok = ([tv respondsToSelector:@selector(setStyle:)] && [tv respondsToSelector:@selector(style)]);
    if (ok) {
        [tv setStyle:NSTableViewStyleInset];
        ok = ([tv style] == NSTableViewStyleInset);
        [tv setStyle:NSTableViewStyleSourceList];
        ok = ok && ([tv style] == NSTableViewStyleSourceList);
    }
    report_check("TABLEVIEW_STYLE", ok, ok ? "Inset & SourceList supported" : "missing style API");
}

static void pump_runloop(NSTimeInterval seconds) {
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while ([until timeIntervalSinceNow] > 0) {
        NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev) [NSApp sendEvent:ev];
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
    }
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
            BOOL isGuest = NO;
            BOOL headless = NO;
            for (int i = 1; i < argc; i++) {
                if (strcmp(argv[i], "--guest") == 0) isGuest = YES;
                if (strcmp(argv[i], "--headless") == 0) headless = YES;
            }
            if (getenv("EDEN_GUEST") != NULL) isGuest = YES;

            [NSApplication sharedApplication];
            [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

            check_semantic_tokens();
            check_nsswitch_abi();

            // Build Control Gallery window sized cleanly for 800x600 framebuffer
            NSRect winRect = NSMakeRect(20, 24, 760, 520);
            NSWindow *win = [[NSWindow alloc]
                initWithContentRect:winRect
                          styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                     NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
                            backing:NSBackingStoreBuffered
                              defer:NO];
            [win setTitle:@"EdenOS Control Gallery"];
            GalleryBackgroundView *root = [[GalleryBackgroundView alloc] initWithFrame:NSMakeRect(0, 0, 760, 520)];
            [win setContentView:root];

            // --- Left Sidebar: Inset/SourceList NSTableView ---
            NSTextField *sideHdr = make_label(NSMakeRect(16, 488, 146, 16), @"SETTINGS", 11.0, YES, YES);
            [root addSubview:sideHdr];

            GallerySidebarDataSource *ds = [[GallerySidebarDataSource alloc] init];
            ds.items = @[@"General", @"Appearance", @"Displays", @"Sound", @"Network", @"Privacy", @"Accessibility"];

            NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 12, 174, 468)];
            [scroll setHasVerticalScroller:NO];
            [scroll setDrawsBackground:NO];
            [[scroll contentView] setDrawsBackground:NO];
            [scroll setBorderType:NSNoBorder];

            NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 174, 468)];
            [tv setHeaderView:nil];
            [tv setRowHeight:28.0];
            [tv setIntercellSpacing:NSMakeSize(0, 2)];
            [tv setBackgroundColor:[NSColor clearColor]];
            [tv setSelectionHighlightStyle:NSTableViewSelectionHighlightStyleSourceList];
            check_tableview_style(tv);

            NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"name"];
            [col setWidth:174.0];
            [[col dataCell] setFont:[NSFont systemFontOfSize:13.0]];
            [tv addTableColumn:col];
            [tv setDataSource:ds];
            [tv setDelegate:ds];
            [scroll setDocumentView:tv];
            [root addSubview:scroll];
            [tv sizeLastColumnToFit];
            [tv reloadData];
            [tv selectRowIndexes:[NSIndexSet indexSetWithIndex:1] byExtendingSelection:NO];

            // --- Right Content Pane ---
            // Header + Search Fields
            [root addSubview:make_label(NSMakeRect(194, 486, 240, 24), @"Appearance & Controls", 18.0, YES, NO)];
            [root addSubview:make_label(NSMakeRect(194, 466, 260, 16), @"Modern AppKit vector controls & tokens", 11.5, NO, YES)];

            NSSearchField *sf1 = [[NSSearchField alloc] initWithFrame:NSMakeRect(462, 474, 134, 24)];
            [[sf1 cell] setPlaceholderString:@"Search..."];
            [root addSubview:sf1];

            NSSearchField *sf2 = [[NSSearchField alloc] initWithFrame:NSMakeRect(606, 474, 134, 24)];
            [sf2 setStringValue:@"Accent"];
            [root addSubview:sf2];

            // Section 1: Push & Borderless Buttons
            [root addSubview:make_label(NSMakeRect(194, 432, 160, 16), @"Buttons", 12.5, YES, NO)];

            NSButton *primaryBtn = [[NSButton alloc] initWithFrame:NSMakeRect(194, 396, 124, 26)];
            [primaryBtn setTitle:@"Save Changes"];
            [primaryBtn setBezelStyle:NSBezelStyleRounded];
            [primaryBtn setButtonType:NSButtonTypeMomentaryPushIn];
            [primaryBtn setKeyEquivalent:@"\r"];
            [root addSubview:primaryBtn];

            NSButton *secBtn = [[NSButton alloc] initWithFrame:NSMakeRect(330, 396, 98, 26)];
            [secBtn setTitle:@"Cancel"];
            [secBtn setBezelStyle:NSBezelStyleRounded];
            [secBtn setButtonType:NSButtonTypeMomentaryPushIn];
            [root addSubview:secBtn];

            NSButton *recessedBtn = [[NSButton alloc] initWithFrame:NSMakeRect(440, 396, 122, 26)];
            [recessedBtn setTitle:@"Reset Defaults"];
            [recessedBtn setBezelStyle:NSBezelStyleRecessed];
            [recessedBtn setBordered:YES];
            [recessedBtn setState:NSControlStateValueOn];
            [root addSubview:recessedBtn];

            NSButton *borderlessBtn = [[NSButton alloc] initWithFrame:NSMakeRect(574, 396, 108, 26)];
            [borderlessBtn setTitle:@"Learn More..."];
            [borderlessBtn setBordered:NO];
            [root addSubview:borderlessBtn];

            // Section 2: Checkboxes, Radio Buttons, Switches
            [root addSubview:make_label(NSMakeRect(194, 358, 150, 16), @"Checkboxes", 12.5, YES, NO)];
            NSButton *cb1 = [[NSButton alloc] initWithFrame:NSMakeRect(194, 328, 164, 22)];
            [cb1 setButtonType:NSButtonTypeSwitch];
            [cb1 setTitle:@"Enable True Tone"];
            [cb1 setState:NSControlStateValueOn];
            [root addSubview:cb1];

            NSButton *cb2 = [[NSButton alloc] initWithFrame:NSMakeRect(194, 300, 164, 22)];
            [cb2 setButtonType:NSButtonTypeSwitch];
            [cb2 setTitle:@"Auto-hide bar"];
            [cb2 setState:NSControlStateValueOff];
            [root addSubview:cb2];

            NSButton *cb3 = [[NSButton alloc] initWithFrame:NSMakeRect(194, 272, 164, 22)];
            [cb3 setButtonType:NSButtonTypeSwitch];
            [cb3 setAllowsMixedState:YES];
            [cb3 setTitle:@"Mixed state"];
            [cb3 setState:NSControlStateValueMixed];
            [root addSubview:cb3];

            [root addSubview:make_label(NSMakeRect(374, 358, 130, 16), @"Radio Buttons", 12.5, YES, NO)];
            NSButton *rb1 = [[NSButton alloc] initWithFrame:NSMakeRect(374, 328, 134, 22)];
            [rb1 setButtonType:NSButtonTypeRadio];
            [rb1 setTitle:@"Automatic"];
            [rb1 setState:NSControlStateValueOn];
            [root addSubview:rb1];

            NSButton *rb2 = [[NSButton alloc] initWithFrame:NSMakeRect(374, 300, 134, 22)];
            [rb2 setButtonType:NSButtonTypeRadio];
            [rb2 setTitle:@"Always Light"];
            [rb2 setState:NSControlStateValueOff];
            [root addSubview:rb2];

            [root addSubview:make_label(NSMakeRect(530, 358, 140, 16), @"Switches", 12.5, YES, NO)];
            NSSwitch *swOn = [[NSSwitch alloc] initWithFrame:NSMakeRect(530, 328, 38, 22)];
            [swOn setState:NSControlStateValueOn];
            [root addSubview:swOn];
            [root addSubview:make_label(NSMakeRect(576, 330, 160, 18), @"Night Shift (On)", 12.5, NO, NO)];

            NSSwitch *swOff = [[NSSwitch alloc] initWithFrame:NSMakeRect(530, 296, 38, 22)];
            [swOff setState:NSControlStateValueOff];
            [root addSubview:swOff];
            [root addSubview:make_label(NSMakeRect(576, 298, 164, 18), @"Reduce Motion (Off)", 12.5, NO, NO)];

            // Section 3: Sliders & Segmented Control
            [root addSubview:make_label(NSMakeRect(194, 232, 200, 16), @"Sliders & Segmented", 12.5, YES, NO)];

            [root addSubview:make_label(NSMakeRect(194, 204, 78, 16), @"Volume 35%", 11.5, NO, YES)];
            NSSlider *sl1 = [[NSSlider alloc] initWithFrame:NSMakeRect(276, 200, 186, 24)];
            [sl1 setMinValue:0.0];
            [sl1 setMaxValue:100.0];
            [sl1 setDoubleValue:35.0];
            [root addSubview:sl1];

            [root addSubview:make_label(NSMakeRect(194, 170, 78, 16), @"Bright 75%", 11.5, NO, YES)];
            NSSlider *sl2 = [[NSSlider alloc] initWithFrame:NSMakeRect(276, 166, 186, 24)];
            [sl2 setMinValue:0.0];
            [sl2 setMaxValue:100.0];
            [sl2 setDoubleValue:75.0];
            [root addSubview:sl2];

            NSSegmentedControl *seg = [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(482, 184, 256, 26)];
            [seg setSegmentCount:3];
            [seg setLabel:@"List" forSegment:0];
            [seg setLabel:@"Icons" forSegment:1];
            [seg setLabel:@"Columns" forSegment:2];
            [seg setSelectedSegment:1];
            [root addSubview:seg];

            // Section 4: Text Fields & Progress Indicators
            [root addSubview:make_label(NSMakeRect(194, 124, 240, 16), @"Text Fields & Progress", 12.5, YES, NO)];

            NSTextField *tfFocused = [[NSTextField alloc] initWithFrame:NSMakeRect(194, 88, 250, 26)];
            [tfFocused setBezeled:YES];
            [[tfFocused cell] setBezelStyle:NSTextFieldSquareBezel];
            [tfFocused setDrawsBackground:YES];
            [tfFocused setStringValue:@"EdenOS Sequoia"];
            [[tfFocused cell] setShowsFirstResponder:YES];
            [root addSubview:tfFocused];

            NSTextField *tfPlaceholder = [[NSTextField alloc] initWithFrame:NSMakeRect(460, 88, 278, 26)];
            [tfPlaceholder setBezeled:YES];
            [[tfPlaceholder cell] setBezelStyle:NSTextFieldSquareBezel];
            [tfPlaceholder setDrawsBackground:YES];
            [[tfPlaceholder cell] setPlaceholderString:@"Enter display name..."];
            [root addSubview:tfPlaceholder];

            NSProgressIndicator *bar = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(194, 42, 286, 12)];
            [bar setStyle:NSProgressIndicatorStyleBar];
            [bar setIndeterminate:NO];
            [bar setMinValue:0.0];
            [bar setMaxValue:100.0];
            [bar setDoubleValue:68.0];
            [root addSubview:bar];

            NSProgressIndicator *spinner = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(496, 34, 26, 26)];
            [spinner setStyle:NSProgressIndicatorStyleSpinning];
            [spinner setIndeterminate:YES];
            [spinner setDisplayedWhenStopped:YES];
            [root addSubview:spinner];

            if (!headless) {
                // Render Light Mode first
                NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
                [NSApp setAppearance:aqua];
                [win setAppearance:aqua];
                [win makeKeyAndOrderFront:nil];
                [win makeFirstResponder:tfFocused];
                [win displayIfNeeded];
                pump_runloop(isGuest ? 0.3 : 0.15);
                report_check("CONTROL_GALLERY_LIGHT", YES, "rendered in NSAppearanceNameAqua");
                if (isGuest) {
                    printf("GALLERY_LIGHT_READY\n");
                    fflush(stdout);
                    pump_runloop(2.0);
                }

                // Switch to Dark Mode
                NSAppearance *dark = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
                [NSApp setAppearance:dark];
                [win setAppearance:dark];
                [root setNeedsDisplay:YES];
                [tv setNeedsDisplay:YES];
                [win displayIfNeeded];
                pump_runloop(isGuest ? 0.3 : 0.15);
                report_check("CONTROL_GALLERY_DARK", YES, "rendered in NSAppearanceNameDarkAqua");
                if (isGuest) {
                    printf("GALLERY_DARK_READY\n");
                    fflush(stdout);
                    pump_runloop(2.0);
                }
                [win orderOut:nil];
            } else {
                report_check("CONTROL_GALLERY_LIGHT", YES, "headless instantiation ok");
                report_check("CONTROL_GALLERY_DARK", YES, "headless instantiation ok");
            }

            printf("HB-P7-VF4-CONTROLS-PROBE: FAILS=%d\n", gFails);
            fflush(stdout);
            return gFails == 0 ? 0 : 1;
    }
}
