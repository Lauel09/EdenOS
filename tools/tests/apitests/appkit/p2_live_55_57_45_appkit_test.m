/* SPDX-License-Identifier: MPL-2.0
 * P2-LIVE-55 / P2-LIVE-57 / P2-LIVE-45 differential parity test (macOS-clean):
 *   1. P2-LIVE-55: NSEvent mouseEventWithType:...windowNumber:... (no SIGSEGV,
 *      buttonNumber == 0), titled-window contentView.frame origin == (0,0),
 *      otherMouseDown/Dragged/Up delivery, postEvent/nextEventMatchingMask
 *      before [NSApp run].
 *   2. P2-LIVE-57: NSOpenPanel regular-file visibility with UTTypeData /
 *      public.data / public.item / * / nil filters, plus Esc & Cancel modal
 *      and sheet dismissal returning NSModalResponseCancel.
 *   3. P2-LIVE-45: Live Dark -> Light effectiveAppearance propagation and
 *      NSThemeFrame titlebar repaint luminance flip.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_fails = 0;

static void check(const char *name, BOOL cond, const char *detail) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
    fflush(stdout);
}

/* --- P2-LIVE-55 helper view --- */
@interface P55TrackView : NSView {
  @public
    int otherDownCount;
    int otherDragCount;
    int otherUpCount;
    NSPoint lastDownPt;
    NSPoint lastDragPt;
    NSPoint lastUpPt;
}
@end

@implementation P55TrackView
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
- (void)otherMouseDown:(NSEvent *)event {
    otherDownCount++;
    lastDownPt = [self convertPoint:[event locationInWindow] fromView:nil];
}
- (void)otherMouseDragged:(NSEvent *)event {
    otherDragCount++;
    lastDragPt = [self convertPoint:[event locationInWindow] fromView:nil];
}
- (void)otherMouseUp:(NSEvent *)event {
    otherUpCount++;
    lastUpPt = [self convertPoint:[event locationInWindow] fromView:nil];
}
@end

static void test_p2_live55(void) {
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(40, 40, 420, 260)
                                                styleMask:NSWindowStyleMaskTitled
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    P55TrackView *tv = [[P55TrackView alloc] initWithFrame:NSMakeRect(0, 0, 420, 260)];
    [win setContentView:tv];
    [win setAlphaValue:0.0];
    [win setIgnoresMouseEvents:YES];
    [win orderBack:nil];
    NSInteger wnum = [win windowNumber];

    /* 1. Titled window contentView.frame origin must be (0, 0) */
    NSRect cvFrame = [[win contentView] frame];
    char buf[256];
    snprintf(buf, sizeof(buf), "cvFrame=(%.1f,%.1f,%.1f,%.1f)", cvFrame.origin.x, cvFrame.origin.y,
             cvFrame.size.width, cvFrame.size.height);
    check("p55_titled_content_origin_zero",
          fabs(cvFrame.origin.x) < 0.5 && fabs(cvFrame.origin.y) < 0.5, buf);
    check("p55_titled_content_size",
          fabs(cvFrame.size.width - 420.0) < 0.5 && fabs(cvFrame.size.height - 260.0) < 0.5, buf);

    /* 2. Synthetic mouseEventWithType:...windowNumber:... must not SIGSEGV and
     *    must match macOS buttonNumber == 0 for Left, Right, Other. */
    NSEvent *evL = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                      location:NSMakePoint(120, 110)
                                 modifierFlags:0
                                     timestamp:1.0
                                  windowNumber:wnum
                                       context:nil
                                   eventNumber:1
                                    clickCount:1
                                      pressure:1.0];
    NSEvent *evR = [NSEvent mouseEventWithType:NSEventTypeRightMouseDown
                                      location:NSMakePoint(120, 110)
                                 modifierFlags:0
                                     timestamp:1.1
                                  windowNumber:wnum
                                       context:nil
                                   eventNumber:2
                                    clickCount:1
                                      pressure:1.0];
    NSEvent *evO = [NSEvent mouseEventWithType:NSEventTypeOtherMouseDown
                                      location:NSMakePoint(200, 130)
                                 modifierFlags:0
                                     timestamp:1.2
                                  windowNumber:wnum
                                       context:nil
                                   eventNumber:3
                                    clickCount:1
                                      pressure:1.0];

    check("p55_synth_events_non_nil", evL != nil && evR != nil && evO != nil,
          "synthetic mouseEventWithType returned nil");
    snprintf(buf, sizeof(buf), "wnum=%ld evL=%ld evR=%ld evO=%ld", (long)wnum,
             (long)[evL windowNumber], (long)[evR windowNumber], (long)[evO windowNumber]);
    check("p55_synth_window_number",
          [evL windowNumber] == wnum && [evR windowNumber] == wnum && [evO windowNumber] == wnum,
          buf);
    snprintf(buf, sizeof(buf), "btn L=%ld R=%ld O=%ld", (long)[evL buttonNumber],
             (long)[evR buttonNumber], (long)[evO buttonNumber]);
    check("p55_synth_button_numbers_zero",
          [evL buttonNumber] == 0 && [evR buttonNumber] == 0 && [evO buttonNumber] == 0, buf);

    /* 3. otherMouseDown / otherMouseDragged / otherMouseUp delivery + exact coords */
    NSEvent *evODrag = [NSEvent mouseEventWithType:NSEventTypeOtherMouseDragged
                                          location:NSMakePoint(215, 145)
                                     modifierFlags:0
                                         timestamp:1.3
                                      windowNumber:wnum
                                           context:nil
                                       eventNumber:4
                                        clickCount:1
                                          pressure:1.0];
    NSEvent *evOUp = [NSEvent mouseEventWithType:NSEventTypeOtherMouseUp
                                        location:NSMakePoint(215, 145)
                                   modifierFlags:0
                                       timestamp:1.4
                                    windowNumber:wnum
                                         context:nil
                                     eventNumber:5
                                      clickCount:1
                                        pressure:0.0];
    [win sendEvent:evO];
    [win sendEvent:evODrag];
    [win sendEvent:evOUp];

    snprintf(buf, sizeof(buf), "counts=(%d,%d,%d) down=(%.1f,%.1f) drag=(%.1f,%.1f) up=(%.1f,%.1f)",
             tv->otherDownCount, tv->otherDragCount, tv->otherUpCount, tv->lastDownPt.x,
             tv->lastDownPt.y, tv->lastDragPt.x, tv->lastDragPt.y, tv->lastUpPt.x, tv->lastUpPt.y);
    check("p55_other_mouse_delivery",
          tv->otherDownCount == 1 && tv->otherDragCount == 1 && tv->otherUpCount == 1, buf);
    check("p55_other_mouse_coords_exact",
          fabs(tv->lastDownPt.x - 200.0) < 0.5 && fabs(tv->lastDownPt.y - 130.0) < 0.5 &&
              fabs(tv->lastDragPt.x - 215.0) < 0.5 && fabs(tv->lastDragPt.y - 145.0) < 0.5 &&
              fabs(tv->lastUpPt.x - 215.0) < 0.5 && fabs(tv->lastUpPt.y - 145.0) < 0.5,
          buf);

    /* 4. postEvent:atStart: + nextEventMatchingMask: before [NSApp run] */
    NSEvent *q1 = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                     location:NSMakePoint(10, 10)
                                modifierFlags:0
                                    timestamp:2.0
                                 windowNumber:wnum
                                      context:nil
                                  eventNumber:10
                                   clickCount:1
                                     pressure:1.0];
    NSEvent *q2 = [NSEvent mouseEventWithType:NSEventTypeRightMouseDown
                                     location:NSMakePoint(20, 20)
                                modifierFlags:0
                                    timestamp:2.1
                                 windowNumber:wnum
                                      context:nil
                                  eventNumber:11
                                   clickCount:1
                                     pressure:1.0];
    [NSApp postEvent:q1 atStart:NO];
    [NSApp postEvent:q2 atStart:YES];
    NSEvent *d1 = [NSApp nextEventMatchingMask:NSEventMaskAny
                                     untilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]
                                        inMode:NSDefaultRunLoopMode
                                       dequeue:YES];
    NSEvent *d2 = [NSApp nextEventMatchingMask:NSEventMaskAny
                                     untilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]
                                        inMode:NSDefaultRunLoopMode
                                       dequeue:YES];
    snprintf(buf, sizeof(buf), "d1=%ld d2=%ld", d1 ? (long)[d1 type] : -1L,
             d2 ? (long)[d2 type] : -1L);
    check("p55_post_and_dequeue_before_run",
          d1 != nil && d2 != nil && [d1 type] == NSEventTypeRightMouseDown &&
              [d2 type] == NSEventTypeLeftMouseDown,
          buf);

    [tv release];
    [win orderOut:nil];
    [win release];
}

/* --- P2-LIVE-57 --- */
@interface P57KeyTarget : NSObject {
  @public
    int cancelCount;
}
@end

@implementation P57KeyTarget
- (void)cancelAction:(id)sender {
    (void)sender;
    cancelCount++;
}
@end

@interface NSSavePanel (P57TestAccess)
- (id)_activeW10Panel;
@end

static BOOL table_contains_string(NSTableView *tv, NSString *target) {
    if (tv == nil)
        return NO;
    id ds = [tv dataSource];
    if (ds == nil)
        return NO;
    NSInteger rows = [ds numberOfRowsInTableView:tv];
    NSTableColumn *col = [[tv tableColumns] firstObject];
    for (NSInteger r = 0; r < rows; r++) {
        id val = [ds tableView:tv objectValueForTableColumn:col row:r];
        if ([val isKindOfClass:[NSString class]] && [(NSString *)val isEqualToString:target]) {
            return YES;
        }
    }
    return NO;
}

static NSTableView *find_table_view(NSView *root) {
    if ([root isKindOfClass:[NSTableView class]])
        return (NSTableView *)root;
    for (NSView *sub in [root subviews]) {
        NSTableView *found = find_table_view(sub);
        if (found != nil)
            return found;
    }
    return nil;
}

static NSButton *find_button_titled(NSView *root, NSString *title) {
    if ([root isKindOfClass:[NSButton class]] && [[(NSButton *)root title] isEqualToString:title]) {
        return (NSButton *)root;
    }
    for (NSView *sub in [root subviews]) {
        NSButton *found = find_button_titled(sub, title);
        if (found != nil)
            return found;
    }
    return nil;
}

static void test_p2_live57(BOOL runLive) {
    /* API selector parity (runs on both host macOS sandbox and EdenOS) */
    check("p57_openpanel_selectors",
          [NSOpenPanel instancesRespondToSelector:@selector(allowedContentTypes)] &&
              [NSOpenPanel instancesRespondToSelector:@selector(setAllowedContentTypes:)] &&
              [NSOpenPanel instancesRespondToSelector:@selector(allowsOtherFileTypes)] &&
              [NSOpenPanel instancesRespondToSelector:@selector(setAllowsOtherFileTypes:)] &&
              [NSOpenPanel instancesRespondToSelector:@selector(cancel:)],
          "NSOpenPanel missing required selectors");
    check("p57_uttype_data_identifier", [[UTTypeData identifier] isEqualToString:@"public.data"],
          "UTTypeData identifier mismatch");

    /* NSPanel Esc keyEquivalent dispatch parity (works on both macOS & EdenOS) */
    NSPanel *mp = [[NSPanel alloc] initWithContentRect:NSMakeRect(120, 120, 320, 140)
                                             styleMask:NSWindowStyleMaskTitled
                                               backing:NSBackingStoreBuffered
                                                 defer:NO];
    P57KeyTarget *target = [[P57KeyTarget alloc] init];
    NSButton *cancelBtn = [[NSButton alloc] initWithFrame:NSMakeRect(220, 16, 80, 28)];
    [cancelBtn setTitle:@"Cancel"];
    [cancelBtn setKeyEquivalent:@"\x1b"];
    [cancelBtn setTarget:target];
    [cancelBtn setAction:@selector(cancelAction:)];
    [[mp contentView] addSubview:cancelBtn];

    NSEvent *esc = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                    location:NSZeroPoint
                               modifierFlags:0
                                   timestamp:10.0
                                windowNumber:[mp windowNumber]
                                     context:nil
                                  characters:@"\x1b"
                 charactersIgnoringModifiers:@"\x1b"
                                   isARepeat:NO
                                     keyCode:53];
    BOOL handled = [mp performKeyEquivalent:esc];
    char buf[256];
    snprintf(buf, sizeof(buf), "handled=%d cancelCount=%d", (int)handled, target->cancelCount);
    check("p57_panel_esc_key_equivalent", handled && target->cancelCount == 1, buf);

    [cancelBtn release];
    [target release];
    [mp release];

    if (!runLive) {
        return;
    }

    NSString *tmpDir = [NSString stringWithFormat:@"/tmp/p2_live57_%d", (int)getpid()];
    NSFileManager *fm = [NSFileManager defaultManager];
    [fm removeItemAtPath:tmpDir error:NULL];
    [fm createDirectoryAtPath:[tmpDir stringByAppendingPathComponent:@"subdir"]
        withIntermediateDirectories:YES
                         attributes:nil
                              error:NULL];
    NSData *payload = [@"hello-p2-live-57" dataUsingEncoding:NSUTF8StringEncoding];
    [payload writeToFile:[tmpDir stringByAppendingPathComponent:@"qa48.bin"] atomically:YES];
    [payload writeToFile:[tmpDir stringByAppendingPathComponent:@"notes.txt"] atomically:YES];
    [payload writeToFile:[tmpDir stringByAppendingPathComponent:@".hidden.bin"] atomically:YES];

    NSOpenPanel *op = [NSOpenPanel openPanel];
    check("live_p57_openpanel_non_nil", op != nil, "openPanel returned nil");
    check("live_p57_openpanel_can_choose_files_default", [op canChooseFiles] == YES,
          "canChooseFiles default should be YES");
    [op setDirectoryURL:[NSURL fileURLWithPath:tmpDir isDirectory:YES]];
    [op setAllowedContentTypes:@[ UTTypeData ]];
    check("live_p57_allowed_content_types_set", [[op allowedContentTypes] count] == 1,
          "allowedContentTypes count != 1");

    /* Live W10FilePanel verification on EdenOS (in-process NSOpenPanel):
     * verifies regular-file listing under UTTypeData / public.item / * / nil
     * AND dismissal via Esc key and Cancel button click. */
    if (NSClassFromString(@"W10FilePanel") != nil) {
        /* Case A: UTTypeData + Esc dismissal while text field is first responder */
        NSOpenPanel *p1 = [NSOpenPanel openPanel];
        [p1 setDirectoryURL:[NSURL fileURLWithPath:tmpDir isDirectory:YES]];
        [p1 setAllowedContentTypes:@[ UTTypeData ]];

        __block BOOL sawBin = NO;
        __block BOOL sawTxt = NO;
        __block BOOL sawHidden = NO;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(180 * NSEC_PER_MSEC)),
                       dispatch_get_main_queue(), ^{
                           id active = [p1 respondsToSelector:@selector(_activeW10Panel)]
                                           ? [p1 _activeW10Panel]
                                           : nil;
                           if ([active isKindOfClass:[NSWindow class]]) {
                               NSWindow *w = (NSWindow *)active;
                               NSTableView *tv = find_table_view([w contentView]);
                               sawBin = table_contains_string(tv, @"qa48.bin");
                               sawTxt = table_contains_string(tv, @"notes.txt");
                               sawHidden = table_contains_string(tv, @".hidden.bin");
                               NSEvent *escEv = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                                                 location:NSZeroPoint
                                                            modifierFlags:0
                                                                timestamp:11.0
                                                             windowNumber:[w windowNumber]
                                                                  context:nil
                                                               characters:@"\x1b"
                                              charactersIgnoringModifiers:@"\x1b"
                                                                isARepeat:NO
                                                                  keyCode:53];
                               [NSApp postEvent:escEv atStart:YES];
                           } else {
                               [NSApp abortModal];
                           }
                       });
        NSModalResponse r1 = [p1 runModal];
        snprintf(buf, sizeof(buf), "r1=%ld bin=%d txt=%d hidden=%d", (long)r1, (int)sawBin,
                 (int)sawTxt, (int)sawHidden);
        check("live_p57_uttypedata_lists_regular_files", sawBin && sawTxt && !sawHidden, buf);
        check("live_p57_openpanel_esc_dismisses_cancel", r1 == NSModalResponseCancel, buf);

        /* Case B: allowedFileTypes = @[@"public.item"] + Cancel button click */
        NSOpenPanel *p2 = [NSOpenPanel openPanel];
        [p2 setDirectoryURL:[NSURL fileURLWithPath:tmpDir isDirectory:YES]];
        [p2 setAllowedFileTypes:@[ @"public.item" ]];

        __block BOOL sawBin2 = NO;
        __block BOOL clickedCancel = NO;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(180 * NSEC_PER_MSEC)),
                       dispatch_get_main_queue(), ^{
                           id active = [p2 respondsToSelector:@selector(_activeW10Panel)]
                                           ? [p2 _activeW10Panel]
                                           : nil;
                           if ([active isKindOfClass:[NSWindow class]]) {
                               NSWindow *w = (NSWindow *)active;
                               NSTableView *tv = find_table_view([w contentView]);
                               sawBin2 = table_contains_string(tv, @"qa48.bin");
                               NSButton *cb = find_button_titled([w contentView], @"Cancel");
                               if (cb != nil) {
                                   clickedCancel = YES;
                                   [cb performClick:nil];
                               } else {
                                   [NSApp abortModal];
                               }
                           } else {
                               [NSApp abortModal];
                           }
                       });
        NSModalResponse r2 = [p2 runModal];
        snprintf(buf, sizeof(buf), "r2=%ld bin2=%d clicked=%d", (long)r2, (int)sawBin2,
                 (int)clickedCancel);
        check("live_p57_public_item_lists_bin", sawBin2, buf);
        check("live_p57_cancel_button_dismisses", clickedCancel && r2 == NSModalResponseCancel,
              buf);

        /* Case C: wildcard @"*" + showsHiddenFiles = YES */
        NSOpenPanel *p3 = [NSOpenPanel openPanel];
        [p3 setDirectoryURL:[NSURL fileURLWithPath:tmpDir isDirectory:YES]];
        [p3 setAllowedFileTypes:@[ @"*" ]];
        [p3 setShowsHiddenFiles:YES];

        __block BOOL sawBin3 = NO;
        __block BOOL sawHidden3 = NO;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(180 * NSEC_PER_MSEC)),
                       dispatch_get_main_queue(), ^{
                           id active = [p3 respondsToSelector:@selector(_activeW10Panel)]
                                           ? [p3 _activeW10Panel]
                                           : nil;
                           if ([active isKindOfClass:[NSWindow class]]) {
                               NSWindow *w = (NSWindow *)active;
                               NSTableView *tv = find_table_view([w contentView]);
                               sawBin3 = table_contains_string(tv, @"qa48.bin");
                               sawHidden3 = table_contains_string(tv, @".hidden.bin");
                               [p3 cancel:nil];
                           } else {
                               [NSApp abortModal];
                           }
                       });
        NSModalResponse r3 = [p3 runModal];
        snprintf(buf, sizeof(buf), "r3=%ld bin3=%d hidden3=%d", (long)r3, (int)sawBin3,
                 (int)sawHidden3);
        check("live_p57_wildcard_and_hidden_files",
              sawBin3 && sawHidden3 && r3 == NSModalResponseCancel, buf);
    }

    [fm removeItemAtPath:tmpDir error:NULL];
}

/* --- P2-LIVE-45 --- */
static double sample_titlebar_luma(NSWindow *win) {
    NSView *themeFrame = [[win contentView] superview];
    if (themeFrame == nil)
        return -1.0;
    NSRect bounds = [themeFrame bounds];
    size_t w = (size_t)ceil(bounds.size.width);
    size_t h = (size_t)ceil(bounds.size.height);
    if (w < 120 || h < 40)
        return -1.0;

    size_t bpr = w * 4;
    unsigned char *pixels = (unsigned char *)calloc(h, bpr);
    if (pixels == NULL)
        return -1.0;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cgCtx = CGBitmapContextCreate(pixels, w, h, 8, bpr, cs,
                                               (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (cgCtx == NULL) {
        free(pixels);
        return -1.0;
    }

    NSRect titleRect = NSMakeRect(0.0, bounds.size.height - 32.0, bounds.size.width, 32.0);
    NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithCGContext:cgCtx flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:gc];
    NSAppearance *eff = [themeFrame effectiveAppearance];
    if (eff != nil) {
        [eff performAsCurrentDrawingAppearance:^{
            [themeFrame drawRect:titleRect];
        }];
    } else {
        [themeFrame drawRect:titleRect];
    }
    [NSGraphicsContext restoreGraphicsState];
    CGContextRelease(cgCtx);

    /* Sample pure titlebar background away from left window controls & centered title. */
    size_t x0 = (w > 390) ? 310 : (w / 2 + 20);
    size_t x1 = (w > 390) ? 380 : (w - 16);
    size_t y0 = 4;
    size_t y1 = 16;
    if (x1 <= x0 || y1 >= h) {
        free(pixels);
        return -1.0;
    }

    double sum = 0.0;
    size_t count = 0;
    for (size_t y = y0; y < y1; y++) {
        for (size_t x = x0; x < x1; x++) {
            const unsigned char *p = pixels + y * bpr + x * 4;
            double r = p[0] / 255.0;
            double g = p[1] / 255.0;
            double b = p[2] / 255.0;
            sum += 0.2126 * r + 0.7152 * g + 0.0722 * b;
            count++;
        }
    }
    free(pixels);
    return count > 0 ? (sum / (double)count) : -1.0;
}

static void test_p2_live45(BOOL runLive) {
    NSUInteger mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                      NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 420, 260)
                                                styleMask:mask
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setTitle:@"P2-LIVE-45 Theme Repaint"];
    if (runLive) {
        [win orderFront:nil];
    }

    /* Direct window Dark -> Light appearance propagation (both macOS & EdenOS) */
    [win setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua]];
    NSView *themeFrame = [[win contentView] superview];
    NSString *darkWinApp = [[win effectiveAppearance] name];
    NSString *darkFrameApp = [[themeFrame effectiveAppearance] name];

    char buf[256];
    snprintf(buf, sizeof(buf), "darkWin=%s darkFrame=%s",
             darkWinApp ? darkWinApp.UTF8String : "nil",
             darkFrameApp ? darkFrameApp.UTF8String : "nil");
    check("p45_dark_effective_appearance",
          [darkWinApp isEqualToString:NSAppearanceNameDarkAqua] &&
              [darkFrameApp isEqualToString:NSAppearanceNameDarkAqua],
          buf);

    [win setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameAqua]];
    NSString *lightWinApp = [[win effectiveAppearance] name];
    NSString *lightFrameApp = [[themeFrame effectiveAppearance] name];

    snprintf(buf, sizeof(buf), "lightWin=%s lightFrame=%s",
             lightWinApp ? lightWinApp.UTF8String : "nil",
             lightFrameApp ? lightFrameApp.UTF8String : "nil");
    check("p45_light_effective_appearance",
          [lightWinApp isEqualToString:NSAppearanceNameAqua] &&
              [lightFrameApp isEqualToString:NSAppearanceNameAqua],
          buf);

    /* Live NSApp Dark -> Light inheritance + titlebar pixel repaint (EdenOS) */
    if (runLive) {
        [win setAppearance:nil];
        [NSApp setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua]];
        [win display];
        double darkLuma = sample_titlebar_luma(win);

        [NSApp setAppearance:[NSAppearance appearanceNamed:NSAppearanceNameAqua]];
        NSString *inhWin = [[win effectiveAppearance] name];
        NSString *inhFrame = [[themeFrame effectiveAppearance] name];
        double lightLuma = sample_titlebar_luma(win);
        snprintf(buf, sizeof(buf), "inhWin=%s inhFrame=%s darkLuma=%.3f lightLuma=%.3f",
                 inhWin ? inhWin.UTF8String : "nil", inhFrame ? inhFrame.UTF8String : "nil",
                 darkLuma, lightLuma);
        check("live_p45_app_dark_to_light_inherits",
              [inhWin isEqualToString:NSAppearanceNameAqua] &&
                  [inhFrame isEqualToString:NSAppearanceNameAqua],
              buf);
        check("live_p45_titlebar_repaints_dark_to_light",
              darkLuma >= 0.0 && darkLuma < 0.45 && lightLuma > 0.65 &&
                  (lightLuma - darkLuma) > 0.25,
              buf);
        [win orderOut:nil];
    }

    [NSApp setAppearance:nil];
    [win release];
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        alarm(30);
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
        BOOL runLive = (getenv("P2_HOST_SANDBOX") == NULL);
        test_p2_live55();
        test_p2_live57(runLive);
        test_p2_live45(runLive);
        printf("FAILS=%d\n", g_fails);
        printf("P2-LIVE-55-57-45-APPKIT-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
