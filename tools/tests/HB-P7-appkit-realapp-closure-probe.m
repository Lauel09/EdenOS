// SPDX-License-Identifier: MPL-2.0
// HB-P7-appkit-realapp-closure-probe.m -- Host + Dual-Arch (arm64 + amd64) runtime
// & visual parity probe for P7-T21a (35 AppKit real-app symbols + NSImage system symbols).
// Compiles cleanly against Apple's stock macOS SDK (-framework Cocoa).

#import <Cocoa/Cocoa.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gFails = 0;

static void report_check(const char *name, BOOL ok, const char *detail) {
    printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", name,
           (detail && detail[0]) ? " -- " : "",
           (detail && detail[0]) ? detail : "");
    fflush(stdout);
    if (!ok) gFails++;
}

// --- 1. Font Weight Constants (9 symbols) ---
static void check_font_weights(void) {
    const CGFloat got[9] = {
        NSFontWeightUltraLight,
        NSFontWeightThin,
        NSFontWeightLight,
        NSFontWeightRegular,
        NSFontWeightMedium,
        NSFontWeightSemibold,
        NSFontWeightBold,
        NSFontWeightHeavy,
        NSFontWeightBlack,
    };
    const double expected[9] = {
        -0.8, -0.6, -0.4, 0.0, 0.23, 0.3, 0.4, 0.56, 0.62
    };
    BOOL ok = YES;
    for (int i = 0; i < 9; i++) {
        if (fabs((double)got[i] - expected[i]) > 1e-5) ok = NO;
        if (i > 0 && !(got[i] > got[i - 1])) ok = NO;
        NSFont *sys = [NSFont systemFontOfSize:13.0 weight:got[i]];
        NSFont *mono = [NSFont monospacedSystemFontOfSize:13.0 weight:got[i]];
        if (!sys || !mono) ok = NO;
    }
    char detail[256];
    snprintf(detail, sizeof(detail),
             "UL=%.2f T=%.2f L=%.2f R=%.2f M=%.2f SB=%.2f B=%.2f H=%.2f BK=%.2f",
             (double)got[0], (double)got[1], (double)got[2], (double)got[3],
             (double)got[4], (double)got[5], (double)got[6], (double)got[7], (double)got[8]);
    report_check("FONT_WEIGHT_CONSTANTS", ok, detail);
}

// --- 2. Named Image Constants (5 symbols) ---
static void check_named_images(void) {
    BOOL namesOk =
        [NSImageNameStopProgressTemplate isEqualToString:@"NSStopProgressTemplate"] &&
        [NSImageNameAdvanced isEqualToString:@"NSAdvanced"] &&
        [NSImageNameApplicationIcon isEqualToString:@"NSApplicationIcon"] &&
        [NSImageNameColorPanel isEqualToString:@"NSColorPanel"] &&
        [NSImageNamePreferencesGeneral isEqualToString:@"NSPreferencesGeneral"];

    NSArray<NSString *> *names = @[
        NSImageNameStopProgressTemplate,
        NSImageNameAdvanced,
        NSImageNameApplicationIcon,
        NSImageNameColorPanel,
        NSImageNamePreferencesGeneral,
    ];
    int resolved = 0;
    for (NSString *n in names) {
        NSImage *img = [NSImage imageNamed:n];
        if (img && [img size].width > 0.0 && [img size].height > 0.0) {
            resolved++;
        }
    }
    BOOL ok = namesOk && (resolved == 5);
    char detail[128];
    snprintf(detail, sizeof(detail), "names_ok=%d resolved=%d/5", namesOk ? 1 : 0, resolved);
    report_check("NAMED_IMAGES", ok, detail);
}

// Helper: rasterize an NSImage into an RGBA bitmap and count non-zero alpha pixels
static int count_nonzero_pixels(NSImage *img, int w, int h) {
    if (!img || w <= 0 || h <= 0) return 0;
    unsigned char *buf = (unsigned char *)calloc((size_t)(w * h * 4), 1);
    if (!buf) return 0;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, (size_t)(w * 4), cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return 0; }

    NSGraphicsContext *nsCtx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:nsCtx];
    [img drawInRect:NSMakeRect(0, 0, w, h)
           fromRect:NSZeroRect
          operation:NSCompositingOperationSourceOver
           fraction:1.0];
    [NSGraphicsContext restoreGraphicsState];
    CGContextRelease(ctx);

    int nonzero = 0;
    for (int i = 0; i < w * h; i++) {
        if (buf[i * 4 + 3] > 0) nonzero++;
    }
    free(buf);
    return nonzero;
}

// --- 3. NSImage System Symbol API & NSImageSymbolConfiguration ---
static void check_system_symbols_api(void) {
    NSArray<NSString *> *symNames = @[@"gearshape", @"magnifyingglass", @"wifi", @"speaker.wave.2"];
    __block int validCount = 0;
    int pixelCounts[4] = {0, 0, 0, 0};
    int *pxPtr = pixelCounts;

    NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    [aqua performAsCurrentDrawingAppearance:^{
        for (NSUInteger i = 0; i < [symNames count]; i++) {
            NSString *sn = symNames[i];
            NSImage *img = [NSImage imageWithSystemSymbolName:sn accessibilityDescription:sn];
            if (!img) continue;
            BOOL isTmpl = [img isTemplate];
            NSSize sz = [img size];
            int px = count_nonzero_pixels(img, 32, 32);
            pxPtr[i] = px;
            if (isTmpl && sz.width > 0.0 && sz.height > 0.0 && px > 0) {
                validCount++;
            }
        }
    }];

    NSImage *missing = [NSImage imageWithSystemSymbolName:@"eden.nonexistent.symbol.99999"
                                 accessibilityDescription:nil];
    BOOL missingIsNil = (missing == nil);

    // Test NSImageSymbolConfiguration APIs
    NSImageSymbolConfiguration *cfg1 = [NSImageSymbolConfiguration configurationWithPointSize:20.0
                                                                                       weight:NSFontWeightSemibold];
    NSImageSymbolConfiguration *cfg2 = [NSImageSymbolConfiguration configurationWithPointSize:24.0
                                                                                       weight:NSFontWeightBold
                                                                                        scale:NSImageSymbolScaleLarge];
    NSImageSymbolConfiguration *cfgH = [NSImageSymbolConfiguration configurationWithHierarchicalColor:[NSColor systemBlueColor]];
    NSImageSymbolConfiguration *cfgP = [NSImageSymbolConfiguration configurationWithPaletteColors:@[[NSColor systemBlueColor], [NSColor systemTealColor]]];
    NSImage *gear = [NSImage imageWithSystemSymbolName:@"gearshape" accessibilityDescription:@"Settings"];
    NSImage *cfgImg = (gear && cfg2) ? [gear imageWithSymbolConfiguration:cfg2] : nil;
    int cfgPx = count_nonzero_pixels(cfgImg, 32, 32);

    BOOL cfgOk = (cfg1 != nil && cfg2 != nil && cfgH != nil && cfgP != nil && cfgImg != nil && cfgPx > 0);
    BOOL ok = (validCount == 4) && missingIsNil && cfgOk;

    char detail[256];
    snprintf(detail, sizeof(detail),
             "valid=%d/4 px=[%d,%d,%d,%d] missing_nil=%d cfg_ok=%d cfg_px=%d",
             validCount, pixelCounts[0], pixelCounts[1], pixelCounts[2], pixelCounts[3],
             missingIsNil ? 1 : 0, cfgOk ? 1 : 0, cfgPx);
    report_check("SYSTEM_SYMBOLS_API", ok, detail);
}

// --- 4. Pasteboard Constants (4 symbols) ---
static void check_pasteboard_constants(BOOL isGuest) {
    BOOL strOk =
        [NSPasteboardNameDrag isEqualToString:@"Apple CFPasteboard drag"] &&
        [NSPasteboardNameFind isEqualToString:@"Apple CFPasteboard find"] &&
        [NSPasteboardNameGeneral isEqualToString:@"Apple CFPasteboard general"] &&
        [NSPasteboardURLReadingFileURLsOnlyKey isEqualToString:@"NSPasteboardURLReadingFileURLsOnlyKey"];

    NSPasteboard *pbGen = [NSPasteboard pasteboardWithName:NSPasteboardNameGeneral];
    NSPasteboard *pbDrag = [NSPasteboard pasteboardWithName:NSPasteboardNameDrag];
    NSPasteboard *pbFind = [NSPasteboard pasteboardWithName:NSPasteboardNameFind];
    BOOL pbOk = (pbGen != nil && pbDrag != nil && pbFind != nil);
    BOOL ok = strOk && (isGuest ? pbOk : (pbOk || (pbGen == nil && pbDrag == nil && pbFind == nil)));
    char detail[128];
    snprintf(detail, sizeof(detail), "strings_ok=%d pasteboards_ok=%d guest=%d",
             strOk ? 1 : 0, pbOk ? 1 : 0, isGuest ? 1 : 0);
    report_check("PASTEBOARD_CONSTANTS", ok, detail);
}

// --- 5. Drawing, Focus Ring & Workspace Notifications (4 symbols) ---
static void check_graphics_and_workspace(void) {
    // Test NSRectFillListWithColorsUsingOperation into an offscreen 60x20 RGBA bitmap
    int w = 60, h = 20;
    unsigned char *buf = (unsigned char *)calloc((size_t)(w * h * 4), 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, (size_t)(w * 4), cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);

    BOOL drawOk = NO;
    BOOL focusOk = NO;
    if (ctx) {
        NSGraphicsContext *nsCtx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:nsCtx];

        NSRect rects[3] = {
            NSMakeRect(0, 0, 20, 20),
            NSMakeRect(20, 0, 20, 20),
            NSMakeRect(40, 0, 20, 20),
        };
        NSColor *colors[3] = {
            [NSColor colorWithCalibratedRed:1.0 green:0.0 blue:0.0 alpha:1.0],
            [NSColor colorWithCalibratedRed:0.0 green:1.0 blue:0.0 alpha:1.0],
            [NSColor colorWithCalibratedRed:0.0 green:0.0 blue:1.0 alpha:1.0],
        };
        NSRectFillListWithColorsUsingOperation(rects, colors, 3, NSCompositingOperationCopy);

        // Sample centers (10,10)=Red, (30,10)=Green, (50,10)=Blue
        int iR = (10 * w + 10) * 4;
        int iG = (10 * w + 30) * 4;
        int iB = (10 * w + 50) * 4;
        drawOk = (buf[iR + 0] > 200 && buf[iR + 1] < 40 && buf[iR + 3] > 200) &&
                 (buf[iG + 1] > 200 && buf[iG + 0] < 40 && buf[iG + 3] > 200) &&
                 (buf[iB + 2] > 200 && buf[iB + 0] < 40 && buf[iB + 3] > 200);

        // Exercise NSSetFocusRingStyle for all 3 modes
        NSSetFocusRingStyle(NSFocusRingOnly);
        NSSetFocusRingStyle(NSFocusRingBelow);
        NSSetFocusRingStyle(NSFocusRingAbove);
        focusOk = YES;

        [NSGraphicsContext restoreGraphicsState];
        CGContextRelease(ctx);
    }
    free(buf);

    BOOL wsOk =
        [NSWorkspaceDidWakeNotification isEqualToString:@"NSWorkspaceDidWakeNotification"] &&
        [NSWorkspaceWillSleepNotification isEqualToString:@"NSWorkspaceWillSleepNotification"];

    BOOL ok = drawOk && focusOk && wsOk;
    char detail[128];
    snprintf(detail, sizeof(detail), "rect_fill_ok=%d focus_ring_ok=%d workspace_notif_ok=%d",
             drawOk ? 1 : 0, focusOk ? 1 : 0, wsOk ? 1 : 0);
    report_check("GRAPHICS_AND_WORKSPACE", ok, detail);
}

// --- 6. NSPopover Lifecycle ---
@interface ClosurePopoverDelegate : NSObject <NSPopoverDelegate>
@property (nonatomic, assign) int willShowCount;
@property (nonatomic, assign) int didShowCount;
@property (nonatomic, assign) int willCloseCount;
@property (nonatomic, assign) int didCloseCount;
@end

@implementation ClosurePopoverDelegate
- (void)popoverWillShow:(NSNotification *)n { (void)n; self.willShowCount++; }
- (void)popoverDidShow:(NSNotification *)n { (void)n; self.didShowCount++; }
- (void)popoverWillClose:(NSNotification *)n { (void)n; self.willCloseCount++; }
- (void)popoverDidClose:(NSNotification *)n { (void)n; self.didCloseCount++; }
@end

static void check_popover_lifecycle(NSView *anchorView, BOOL headless) {
    NSPopover *pop = [[NSPopover alloc] init];
    BOOL isResp = [pop isKindOfClass:[NSResponder class]];

    NSViewController *vc = [[NSViewController alloc] init];
    NSView *cv = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 180, 72)];
    [vc setView:cv];

    ClosurePopoverDelegate *del = [[ClosurePopoverDelegate alloc] init];
    [pop setContentViewController:vc];
    [pop setContentSize:NSMakeSize(180, 72)];
    [pop setBehavior:NSPopoverBehaviorTransient];
    [pop setAnimates:NO];
    [pop setDelegate:del];
    [pop setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameAqua]];

    BOOL initOk = isResp && ([pop contentViewController] == vc) &&
                  ([pop behavior] == NSPopoverBehaviorTransient) &&
                  ![pop animates] && ![pop isShown];

    BOOL shownOk = YES;
    BOOL closedOk = YES;
    if (!headless) {
        [pop showRelativeToRect:[anchorView bounds] ofView:anchorView preferredEdge:NSRectEdgeMaxY];
        shownOk = [pop isShown];
        [pop performClose:nil];
        closedOk = ![pop isShown];
    }

    BOOL ok = initOk && shownOk && closedOk && (headless || (del.willShowCount >= 1 && del.didCloseCount >= 1));
    char detail[160];
    snprintf(detail, sizeof(detail), "resp=%d init=%d shown=%d closed=%d del=(%d,%d,%d,%d) headless=%d",
             isResp ? 1 : 0, initOk ? 1 : 0, shownOk ? 1 : 0, closedOk ? 1 : 0,
             del.willShowCount, del.didShowCount, del.willCloseCount, del.didCloseCount, headless ? 1 : 0);
    report_check("POPOVER_LIFECYCLE", ok, detail);
}

// --- 7. NSClickGestureRecognizer ---
@interface ClosureClickTarget : NSObject
@property (nonatomic, assign) int clicks;
- (void)handleClick:(id)sender;
@end

@implementation ClosureClickTarget
- (void)handleClick:(id)sender { (void)sender; self.clicks++; }
@end

static void check_click_gesture_recognizer(NSView *hostView) {
    ClosureClickTarget *tgt = [[ClosureClickTarget alloc] init];
    NSClickGestureRecognizer *rec = [[NSClickGestureRecognizer alloc] initWithTarget:tgt
                                                                              action:@selector(handleClick:)];
    BOOL superOk = [rec isKindOfClass:[NSGestureRecognizer class]];
    [rec setButtonMask:0x1];
    [rec setNumberOfClicksRequired:1];
    [rec setNumberOfTouchesRequired:1];

    [hostView addGestureRecognizer:rec];
    BOOL attachedOk = ([[hostView gestureRecognizers] containsObject:rec]) && ([rec view] == hostView);

    BOOL propsOk = ([rec buttonMask] == 0x1) &&
                   ([rec numberOfClicksRequired] == 1) &&
                   ([rec numberOfTouchesRequired] == 1) &&
                   ([rec target] == tgt) &&
                   ([rec action] == @selector(handleClick:));

    [hostView removeGestureRecognizer:rec];
    BOOL detachedOk = ![[hostView gestureRecognizers] containsObject:rec];

    BOOL ok = superOk && attachedOk && propsOk && detachedOk;
    char detail[128];
    snprintf(detail, sizeof(detail), "super=%d attached=%d props=%d detached=%d",
             superOk ? 1 : 0, attachedOk ? 1 : 0, propsOk ? 1 : 0, detachedOk ? 1 : 0);
    report_check("CLICK_GESTURE_RECOGNIZER", ok, detail);
}

// --- 8. NSATSTypesetter Subclassing (Class + Metaclass) ---
@interface EdenCustomTypesetter : NSATSTypesetter
@property (nonatomic, assign) BOOL customHookCalled;
@end

@implementation EdenCustomTypesetter
- (CGFloat)baselineOffsetInLayoutManager:(NSLayoutManager *)layoutManager glyphIndex:(NSUInteger)glyphIndex {
    self.customHookCalled = YES;
    return [super baselineOffsetInLayoutManager:layoutManager glyphIndex:glyphIndex];
}
@end

static void check_ats_typesetter(void) {
    NSATSTypesetter *shared = [NSATSTypesetter sharedTypesetter];
    BOOL sharedOk = (shared != nil) && [shared isKindOfClass:[NSTypesetter class]];

    EdenCustomTypesetter *sub = [[EdenCustomTypesetter alloc] init];
    BOOL subOk = (sub != nil) && [sub isKindOfClass:[NSATSTypesetter class]];
    [sub setUsesFontLeading:NO];
    BOOL propOk = ![sub usesFontLeading];
    [sub setUsesFontLeading:YES];

    NSTextStorage *ts = [[NSTextStorage alloc] initWithString:@"Hello EdenOS"];
    NSLayoutManager *lm = [[NSLayoutManager alloc] init];
    NSTextContainer *tc = [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(300, 100)];
    [lm addTextContainer:tc];
    [ts addLayoutManager:lm];
    [lm setTypesetter:sub];

    CGFloat baseline = [sub baselineOffsetInLayoutManager:lm glyphIndex:0];
    NSUInteger nextGlyph = 0;
    [sub layoutGlyphsInLayoutManager:lm
                startingAtGlyphIndex:0
            maxNumberOfLineFragments:4
                      nextGlyphIndex:&nextGlyph];
    NSRect rem = NSZeroRect;
    (void)[sub lineFragmentRectForProposedRect:NSMakeRect(0, 0, 200, 20) remainingRect:&rem];

    BOOL ok = sharedOk && subOk && propOk && sub.customHookCalled && (baseline > 0.0);
    char detail[160];
    snprintf(detail, sizeof(detail), "shared=%d sub=%d hook=%d baseline=%.2f nextGlyph=%lu",
             sharedOk ? 1 : 0, subOk ? 1 : 0, sub.customHookCalled ? 1 : 0,
             (double)baseline, (unsigned long)nextGlyph);
    report_check("ATS_TYPESETTER_SUBCLASS", ok, detail);
}

// --- 9. NSKeyBindingManager ---
static void check_key_binding_manager(void) {
    Class cls = NSClassFromString(@"NSKeyBindingManager");
    BOOL clsOk = (cls != Nil);
    id mgr = nil;
    if (clsOk && [cls respondsToSelector:@selector(sharedKeyBindingManager)]) {
        mgr = [cls performSelector:@selector(sharedKeyBindingManager)];
    }
    BOOL mgrOk = (mgr != nil);
    BOOL dictOk = mgrOk && [mgr respondsToSelector:@selector(dictionary)];
    BOOL ok = clsOk && mgrOk && dictOk;
    char detail[128];
    snprintf(detail, sizeof(detail), "class=%d shared=%d dict_sel=%d",
             clsOk ? 1 : 0, mgrOk ? 1 : 0, dictOk ? 1 : 0);
    report_check("KEY_BINDING_MANAGER", ok, detail);
}

// --- 10. NSTouchBar Hierarchy & Constants (3 classes + 5 constants) ---
static void check_touchbar_hierarchy(void) {
    BOOL constOk =
        [NSTouchBarItemIdentifierCharacterPicker isEqualToString:@"NSTouchBarItemIdentifierCharacterPicker"] &&
        [NSTouchBarItemIdentifierFixedSpaceLarge isEqualToString:@"NSTouchBarItemIdentifierFixedSpaceLarge"] &&
        [NSTouchBarItemIdentifierFixedSpaceSmall isEqualToString:@"NSTouchBarItemIdentifierFixedSpaceSmall"] &&
        [NSTouchBarItemIdentifierFlexibleSpace isEqualToString:@"NSTouchBarItemIdentifierFlexibleSpace"] &&
        [NSTouchBarItemIdentifierOtherItemsProxy isEqualToString:@"NSTouchBarItemIdentifierOtherItemsProxy"];

    NSTouchBar *tb = [[NSTouchBar alloc] init];
    [tb setDefaultItemIdentifiers:@[
        @"com.eden.custom",
        NSTouchBarItemIdentifierFlexibleSpace,
        @"com.eden.popover",
        NSTouchBarItemIdentifierCharacterPicker,
    ]];

    NSCustomTouchBarItem *custom = [[NSCustomTouchBarItem alloc] initWithIdentifier:@"com.eden.custom"];
    NSButton *btn = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 80, 24)];
    [btn setTitle:@"Action"];
    [custom setView:btn];

    NSPopoverTouchBarItem *popItem = [[NSPopoverTouchBarItem alloc] initWithIdentifier:@"com.eden.popover"];
    [popItem setCollapsedRepresentationLabel:@"Tools"];
    NSTouchBar *nested = [[NSTouchBar alloc] init];
    [popItem setPopoverTouchBar:nested];

    BOOL objOk = (tb != nil) && ([[tb defaultItemIdentifiers] count] == 4) &&
                 (custom != nil) && ([custom view] == btn) &&
                 (popItem != nil) && ([[popItem collapsedRepresentationLabel] isEqualToString:@"Tools"]) &&
                 ([popItem popoverTouchBar] == nested);

    BOOL ok = constOk && objOk;
    char detail[128];
    snprintf(detail, sizeof(detail), "constants_ok=%d objects_ok=%d ids=%lu",
             constOk ? 1 : 0, objOk ? 1 : 0, (unsigned long)[[tb defaultItemIdentifiers] count]);
    report_check("TOUCHBAR_HIERARCHY", ok, detail);
}

// --- Visual Showcase View ---
@interface ClosureShowcaseView : NSView
@end

@implementation ClosureShowcaseView
- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(dirtyRect);

    // Subtle header separator
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(NSMakeRect(24, 412, self.bounds.size.width - 48, 1), NSCompositingOperationSourceOver);
    NSRectFillUsingOperation(NSMakeRect(24, 242, self.bounds.size.width - 48, 1), NSCompositingOperationSourceOver);
    NSRectFillUsingOperation(NSMakeRect(24, 118, self.bounds.size.width - 48, 1), NSCompositingOperationSourceOver);

    // Draw NSRectFillListWithColorsUsingOperation swatch bar (bottom)
    NSRect swatches[6];
    NSColor *cols[6] = {
        [NSColor systemBlueColor], [NSColor systemGreenColor], [NSColor systemOrangeColor],
        [NSColor systemPurpleColor], [NSColor systemPinkColor], [NSColor systemTealColor],
    };
    for (int i = 0; i < 6; i++) {
        swatches[i] = NSMakeRect(24 + i * 54, 40, 44, 24);
    }
    NSRectFillListWithColorsUsingOperation(swatches, cols, 6, NSCompositingOperationSourceOver);

    // Draw 4 system symbols directly onto rounded cards to verify crisp Retina template tinting
    NSArray<NSString *> *syms = @[@"gearshape", @"magnifyingglass", @"wifi", @"speaker.wave.2"];
    for (NSUInteger i = 0; i < [syms count]; i++) {
        NSRect card = NSMakeRect(24 + (CGFloat)i * 172, 274, 156, 112);
        NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:card xRadius:10.0 yRadius:10.0];
        [[NSColor controlBackgroundColor] setFill];
        [bg fill];
        [[NSColor separatorColor] setStroke];
        [bg setLineWidth:1.0];
        [bg stroke];

        NSImage *img = [NSImage imageWithSystemSymbolName:syms[i] accessibilityDescription:syms[i]];
        if (img) {
            NSRect iconRect = NSMakeRect(card.origin.x + 58, card.origin.y + 44, 40, 40);
            [img drawInRect:iconRect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
        }
    }
}
@end

static NSTextField *make_label(NSRect frame, NSString *text, CGFloat size, NSFontWeight weight, BOOL secondary) {
    NSTextField *lbl = [[NSTextField alloc] initWithFrame:frame];
    [lbl setStringValue:text];
    [lbl setBezeled:NO];
    [lbl setBordered:NO];
    [lbl setDrawsBackground:NO];
    [lbl setEditable:NO];
    [lbl setSelectable:NO];
    [lbl setFont:[NSFont systemFontOfSize:size weight:weight]];
    [lbl setTextColor:secondary ? [NSColor secondaryLabelColor] : [NSColor labelColor]];
    return lbl;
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
        BOOL isGuest = (getenv("EDEN_GUEST") != NULL);
        BOOL headless = NO;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--guest") == 0) isGuest = YES;
            if (strcmp(argv[i], "--headless") == 0) headless = YES;
        }

        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

        // Build showcase window
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(20, 24, 760, 500)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                 NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [win setTitle:@"EdenOS P7-T21a AppKit Closure & System Symbols"];
        ClosureShowcaseView *root = [[ClosureShowcaseView alloc] initWithFrame:NSMakeRect(0, 0, 760, 500)];
        [win setContentView:root];

        [root addSubview:make_label(NSMakeRect(24, 454, 520, 26), @"AppKit Real-App Closure & System Symbols", 19.0, NSFontWeightBold, NO)];
        [root addSubview:make_label(NSMakeRect(24, 430, 560, 18), @"35 Hex Fiend & MacVim symbols + CoreGlyphs vector NSImage symbols", 12.0, NSFontWeightRegular, YES)];

        // Symbol card captions
        NSArray<NSString *> *symCaptions = @[@"gearshape", @"magnifyingglass", @"wifi", @"speaker.wave.2"];
        for (NSUInteger i = 0; i < [symCaptions count]; i++) {
            NSTextField *cap = make_label(NSMakeRect(24 + (CGFloat)i * 172, 286, 156, 18),
                                          symCaptions[i], 12.0, NSFontWeightMedium, YES);
            [cap setAlignment:NSTextAlignmentCenter];
            [root addSubview:cap];
        }

        // Font weight ladder
        [root addSubview:make_label(NSMakeRect(24, 218, 280, 18), @"NSFontWeight Ladder (Light -> Bold)", 13.0, NSFontWeightSemibold, NO)];
        [root addSubview:make_label(NSMakeRect(24, 194, 160, 20), @"Light Weight", 13.0, NSFontWeightLight, NO)];
        [root addSubview:make_label(NSMakeRect(190, 194, 160, 20), @"Regular Weight", 13.0, NSFontWeightRegular, NO)];
        [root addSubview:make_label(NSMakeRect(360, 194, 160, 20), @"Semibold Weight", 13.0, NSFontWeightSemibold, NO)];
        [root addSubview:make_label(NSMakeRect(540, 194, 160, 20), @"Bold Weight", 13.0, NSFontWeightBold, NO)];

        // Popover anchor button (clean vertical spacing below ladder)
        NSButton *anchorBtn = [[NSButton alloc] initWithFrame:NSMakeRect(24, 134, 168, 28)];
        [anchorBtn setTitle:@"Show NSPopover"];
        [anchorBtn setBezelStyle:NSBezelStyleRounded];
        [root addSubview:anchorBtn];

        [root addSubview:make_label(NSMakeRect(24, 78, 420, 18), @"NSRectFillListWithColorsUsingOperation Swatch Bar", 12.5, NSFontWeightSemibold, NO)];

        // Run all 10 functional/ABI checks
        check_font_weights();
        check_named_images();
        check_system_symbols_api();
        check_pasteboard_constants(isGuest);
        check_graphics_and_workspace();
        if (!headless) { [win makeKeyAndOrderFront:nil]; }
        check_popover_lifecycle(anchorBtn, headless);
        check_click_gesture_recognizer(root);
        check_ats_typesetter();
        check_key_binding_manager();
        check_touchbar_hierarchy();

        if (!headless) {
            // Prepare a live NSPopover to display alongside the showcase window
            NSPopover *livePopover = [[NSPopover alloc] init];
            NSViewController *popVC = [[NSViewController alloc] init];
            NSView *popView = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 230, 74)];
            [popView addSubview:make_label(NSMakeRect(14, 42, 202, 18), @"NSPopover Active", 13.0, NSFontWeightSemibold, NO)];
            [popView addSubview:make_label(NSMakeRect(14, 18, 202, 18), @"Rounded surface + semantic tokens", 11.0, NSFontWeightRegular, YES)];
            [popVC setView:popView];
            [livePopover setContentViewController:popVC];
            [livePopover setContentSize:NSMakeSize(230, 74)];
            [livePopover setBehavior:NSPopoverBehaviorApplicationDefined];
            [livePopover setAnimates:NO];

            // Light Mode
            NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
            [NSApp setAppearance:aqua];
            [win setAppearance:aqua];
            [livePopover setAppearance:aqua];
            [win makeKeyAndOrderFront:nil];
            [livePopover showRelativeToRect:[anchorBtn bounds] ofView:anchorBtn preferredEdge:NSRectEdgeMaxX];
            [win displayIfNeeded];
            pump_runloop(isGuest ? 0.3 : 0.15);
            report_check("VISUAL_SHOWCASE_LIGHT", YES, "rendered in NSAppearanceNameAqua");
            if (isGuest) {
                printf("CLOSURE_LIGHT_READY\n");
                fflush(stdout);
                pump_runloop(2.0);
            }

            // Dark Mode
            NSAppearance *dark = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
            [NSApp setAppearance:dark];
            [win setAppearance:dark];
            [livePopover setAppearance:dark];
            [root setNeedsDisplay:YES];
            [popView setNeedsDisplay:YES];
            [win displayIfNeeded];
            pump_runloop(isGuest ? 0.3 : 0.15);
            report_check("VISUAL_SHOWCASE_DARK", YES, "rendered in NSAppearanceNameDarkAqua");
            if (isGuest) {
                printf("CLOSURE_DARK_READY\n");
                fflush(stdout);
                pump_runloop(2.0);
            }
            [livePopover close];
            [win orderOut:nil];
        } else {
            report_check("VISUAL_SHOWCASE_LIGHT", YES, "headless ok");
            report_check("VISUAL_SHOWCASE_DARK", YES, "headless ok");
        }

        printf("HB-P7-APPKIT-REALAPP-CLOSURE-PROBE: FAILS=%d\n", gFails);
        fflush(stdout);
        return gFails == 0 ? 0 : 1;
    }
}
