/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* nswindow_content_layout_rect_test.m -- Differential parity probe for APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT (found by ticket APP-FIREFOX-10):
 *   - -[NSWindow contentLayoutRect] selector presence, method signature & NSRect return
 *   - Borderless, standard titled, full-size-content-view, transparent/hidden titlebar
 *   - Class-level frameRectForContentRect:styleMask: / contentRectForFrameRect:styleMask:
 *   - Fullscreen styleMask geometry
 *   - Toolbar overlap math (visible & hidden toolbar on titled and full-size windows)
 *   - Resize via setContentSize:, KVC readback, and NSWindow subclass (ToolbarWindow)
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <math.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

static int gFails = 0;

static void checkInt(const char *name, long got, long expected) {
    printf("CHECK %s: %ld\n", name, got);
    if (got != expected) {
        printf("FAIL: %s got=%ld expected=%ld\n", name, got, expected);
        gFails++;
    }
}

static void checkRectNear(const char *name, NSRect got, NSRect expected) {
    int ok = (fabs(got.origin.x - expected.origin.x) < 0.5 &&
              fabs(got.origin.y - expected.origin.y) < 0.5 &&
              fabs(got.size.width - expected.size.width) < 0.5 &&
              fabs(got.size.height - expected.size.height) < 0.5)
                 ? 1
                 : 0;
    printf("CHECK %s: %d\n", name, ok);
    if (!ok) {
        printf("FAIL: %s got=(%.1f,%.1f,%.1f,%.1f) expected=(%.1f,%.1f,%.1f,%.1f)\n", name,
               (double)got.origin.x, (double)got.origin.y, (double)got.size.width,
               (double)got.size.height, (double)expected.origin.x, (double)expected.origin.y,
               (double)expected.size.width, (double)expected.size.height);
        gFails++;
    }
}

static CGFloat toolbarBandHeightForWindow(NSWindow *window) {
    NSView *theme = [[window contentView] superview];
    if (theme == nil) {
        return 0.0;
    }
    CGFloat best = 0.0;
    for (NSView *view in [theme subviews]) {
        if (view == [window contentView]) {
            continue;
        }
        NSString *className = NSStringFromClass([view class]);
        if ([className rangeOfString:@"Toolbar"].location == NSNotFound &&
            [className rangeOfString:@"Titlebar"].location == NSNotFound) {
            continue;
        }
        CGFloat height = [view frame].size.height;
        if (height > best && height < [window frame].size.height) {
            best = height;
        }
    }
    return best;
}

@interface MockToolbarWindow : NSWindow
@end

@implementation MockToolbarWindow
@end

@interface JoinedBtnTarget : NSObject
@property (nonatomic, assign) long clicks;
- (void)onClick:(id)sender;
@end

@implementation JoinedBtnTarget
- (void)onClick:(id)sender { (void)sender; self.clicks++; }
@end

@interface JoinedCustomView : NSView
@property (nonatomic, assign) int clicks;
@end
@implementation JoinedCustomView
- (BOOL)acceptsFirstMouse:(NSEvent *)event { (void)event; return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (void)mouseDown:(NSEvent *)event { (void)event; self.clicks++; }
@end

static void dispatchSyntheticClick(NSWindow *win, NSPoint pt, NSTimeInterval ts, NSInteger num) {
    NSEvent *down = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown location:pt modifierFlags:0
                                      timestamp:ts windowNumber:[win windowNumber] context:nil
                                    eventNumber:num clickCount:1 pressure:1.0];
    NSEvent *up = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp location:pt modifierFlags:0
                                    timestamp:ts + 0.05 windowNumber:[win windowNumber] context:nil
                                  eventNumber:num + 1 clickCount:1 pressure:0.0];
    [NSApp postEvent:up atStart:YES];
    [win sendEvent:down];
    NSEvent *rem = [NSApp nextEventMatchingMask:NSEventMaskLeftMouseUp
                                      untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
                                         inMode:NSDefaultRunLoopMode dequeue:YES];
    if (rem != nil) [win sendEvent:rem];
}

@interface DemoLayoutToolbarDelegate : NSObject <NSToolbarDelegate> {
    NSView *_itemView;
}
- (NSView *)itemView;
@end

@implementation DemoLayoutToolbarDelegate
- (NSView *)itemView {
    return _itemView;
}
- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray arrayWithObject:@"demo.item"];
}
- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    return [self toolbarDefaultItemIdentifiers:toolbar];
}
- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier
    willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;
    NSToolbarItem *item =
        [[[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier] autorelease];
    [item setLabel:@"Demo"];
    NSView *view = [[[NSView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 96.0, 24.0)] autorelease];
    [item setView:view];
    _itemView = view;
    return item;
}
@end

int main(void) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);

        [NSApplication sharedApplication];

        NSRect initRect = NSMakeRect(100.0, 100.0, 400.0, 300.0);
        NSWindowStyleMask titledMask =
            NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable;
        NSWindowStyleMask fullSizeMask = titledMask | NSWindowStyleMaskFullSizeContentView;
        NSWindowStyleMask fullScreenMask = NSWindowStyleMaskTitled | NSWindowStyleMaskFullScreen;

        NSWindow *wTitled = [[NSWindow alloc] initWithContentRect:initRect
                                                        styleMask:titledMask
                                                          backing:NSBackingStoreBuffered
                                                            defer:NO];
        SEL sel = @selector(contentLayoutRect);
        BOOL resp = [wTitled respondsToSelector:sel];
        Method m = class_getInstanceMethod([NSWindow class], sel);
        NSMethodSignature *sig = [wTitled methodSignatureForSelector:sel];

        checkInt("responds_selector", resp ? 1 : 0, 1);
        checkInt("method_exists", m != NULL ? 1 : 0, 1);
        checkInt("sig_nonnull", sig != nil ? 1 : 0, 1);

        if (resp && m != NULL && sig != nil) {
            const char *retType = [sig methodReturnType];
            BOOL isRectRet =
                (retType != NULL && retType[0] == '{' &&
                 (strstr(retType, "CGRect") != NULL || strstr(retType, "_NSRect") != NULL));
            checkInt("sig_arg_count", (long)[sig numberOfArguments], 2);
            checkInt("sig_return_len", (long)[sig methodReturnLength], (long)sizeof(NSRect));
            checkInt("sig_return_is_rect", isRectRet ? 1 : 0, 1);

            // 1. Standard titled window: contentLayoutRect matches local content area (0, 0, 400, 300)
            NSRect titledCLR = [wTitled contentLayoutRect];
            NSRect titledContent = [wTitled contentRectForFrameRect:[wTitled frame]];
            checkRectNear("titled_clr", titledCLR, NSMakeRect(0.0, 0.0, 400.0, 300.0));
            checkInt("titled_frame_gt_content",
                     ([wTitled frame].size.height > titledContent.size.height) ? 1 : 0, 1);
            CGFloat titlebarH = [wTitled frame].size.height - titledCLR.size.height;
            checkInt("titled_titlebar_h_positive", (titlebarH > 0.0) ? 1 : 0, 1);

            // 2. Borderless window: contentLayoutRect equals full window bounds (0, 0, 400, 300)
            NSWindow *wBorderless =
                [[NSWindow alloc] initWithContentRect:initRect
                                            styleMask:NSWindowStyleMaskBorderless
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
            NSRect borderlessCLR = [wBorderless contentLayoutRect];
            checkRectNear("borderless_clr", borderlessCLR, NSMakeRect(0.0, 0.0, 400.0, 300.0));
            checkRectNear("borderless_frame_size",
                          NSMakeRect(0.0, 0.0, [wBorderless frame].size.width,
                                     [wBorderless frame].size.height),
                          NSMakeRect(0.0, 0.0, 400.0, 300.0));

            // 3. Class-level FullSizeContentView & FullScreen frame/content conversions
            NSRect fsClassContent = [NSWindow contentRectForFrameRect:initRect
                                                            styleMask:fullSizeMask];
            NSRect fsClassFrame = [NSWindow frameRectForContentRect:initRect
                                                          styleMask:fullSizeMask];
            checkRectNear("class_fullsize_content_for_frame", fsClassContent, initRect);
            checkRectNear("class_fullsize_frame_for_content", fsClassFrame, initRect);

            NSRect fscrClassContent = [NSWindow contentRectForFrameRect:initRect
                                                              styleMask:fullScreenMask];
            NSRect fscrClassFrame = [NSWindow frameRectForContentRect:initRect
                                                            styleMask:fullScreenMask];
            checkRectNear("class_fullscreen_content_for_frame", fscrClassContent, initRect);
            checkRectNear("class_fullscreen_frame_for_content", fscrClassFrame, initRect);

            // 4. FullSizeContentView window: frame is 400x300, contentLayoutRect excludes titlebar
            NSWindow *wFullSize = [[NSWindow alloc] initWithContentRect:initRect
                                                              styleMask:fullSizeMask
                                                                backing:NSBackingStoreBuffered
                                                                  defer:NO];
            NSRect fsCLR = [wFullSize contentLayoutRect];
            NSRect fsExpected = NSMakeRect(0.0, 0.0, 400.0, 300.0 - titlebarH);
            checkRectNear(
                "fullsize_frame_size",
                NSMakeRect(0.0, 0.0, [wFullSize frame].size.width, [wFullSize frame].size.height),
                NSMakeRect(0.0, 0.0, 400.0, 300.0));
            checkRectNear("fullsize_clr", fsCLR, fsExpected);
            checkInt("fullsize_clr_inset_matches_titlebar",
                     (fabs(([wFullSize frame].size.height - fsCLR.size.height) - titlebarH) < 0.5)
                         ? 1
                         : 0,
                     1);

            // 5. FullSizeContentView with transparent + hidden titlebar (Firefox ToolbarWindow config)
            [wFullSize setTitlebarAppearsTransparent:YES];
            [wFullSize setTitleVisibility:NSWindowTitleHidden];
            NSRect fsHiddenTitleCLR = [wFullSize contentLayoutRect];
            checkRectNear("fullsize_transparent_hidden_clr", fsHiddenTitleCLR, fsExpected);

            // 6. FullScreen styleMask window: frame is 400x300, contentLayoutRect excludes titlebar
            NSWindow *wFullScreen = [[NSWindow alloc] initWithContentRect:initRect
                                                                styleMask:fullScreenMask
                                                                  backing:NSBackingStoreBuffered
                                                                    defer:NO];
            NSRect fscrCLR = [wFullScreen contentLayoutRect];
            checkRectNear("fullscreen_frame_size",
                          NSMakeRect(0.0, 0.0, [wFullScreen frame].size.width,
                                     [wFullScreen frame].size.height),
                          NSMakeRect(0.0, 0.0, 400.0, 300.0));
            checkRectNear("fullscreen_clr", fscrCLR, fsExpected);

            // 7. Toolbar overlap on titled window
            NSToolbar *tbTitled = [[NSToolbar alloc] initWithIdentifier:@"TitledTB"];
            [wTitled setToolbar:tbTitled];
            NSRect titledTBCLR = [wTitled contentLayoutRect];
            NSRect titledTBContent = [wTitled contentRectForFrameRect:[wTitled frame]];
            checkInt("titled_tb_origin_zero",
                     (fabs(titledTBCLR.origin.x) < 0.5 && fabs(titledTBCLR.origin.y) < 0.5) ? 1 : 0,
                     1);
            checkInt("titled_tb_width_matches_frame",
                     (fabs(titledTBCLR.size.width - [wTitled frame].size.width) < 0.5) ? 1 : 0, 1);
            checkInt("titled_tb_clr_matches_content_height",
                     (fabs(titledTBCLR.size.height - titledTBContent.size.height) < 0.5) ? 1 : 0,
                     1);

            // 8. Toolbar overlap on FullSizeContentView window (visible vs hidden)
            NSToolbar *tbFull = [[NSToolbar alloc] initWithIdentifier:@"FullSizeTB"];
            [wFullSize setToolbar:tbFull];
            NSRect fsTBCLR = [wFullSize contentLayoutRect];
            checkRectNear(
                "fullsize_tb_frame_unchanged",
                NSMakeRect(0.0, 0.0, [wFullSize frame].size.width, [wFullSize frame].size.height),
                NSMakeRect(0.0, 0.0, 400.0, 300.0));
            CGFloat fsTBBand = toolbarBandHeightForWindow(wFullSize);
            checkInt("fullsize_tb_band_visible", (fsTBBand > 0.0) ? 1 : 0, 1);
            checkInt("fullsize_tb_clr_excludes_toolbar_only",
                     (fabs(fsTBCLR.size.height - ([wFullSize frame].size.height - fsTBBand)) < 0.5)
                         ? 1
                         : 0,
                     1);

            [tbFull setVisible:NO];
            NSRect fsTBHiddenCLR = [wFullSize contentLayoutRect];
            checkRectNear("fullsize_tb_hidden_clr", fsTBHiddenCLR, fsExpected);

            // 8b. Toolbar items in a FullSizeContentView window start after the window buttons
            DemoLayoutToolbarDelegate *layoutDelegate = [[DemoLayoutToolbarDelegate alloc] init];
            NSToolbar *tbLayout = [[NSToolbar alloc] initWithIdentifier:@"FullSizeLayoutTB"];
            [tbLayout setDelegate:layoutDelegate];
            NSWindow *wLayout = [[NSWindow alloc] initWithContentRect:initRect
                                                            styleMask:fullSizeMask
                                                              backing:NSBackingStoreBuffered
                                                                defer:NO];
            NSView *layoutContent =
                [[NSView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 400.0, 300.0)];
            [wLayout setContentView:layoutContent];
            [layoutContent release];
            [wLayout setTitlebarAppearsTransparent:YES];
            [wLayout setTitleVisibility:NSWindowTitleHidden];
            [wLayout setToolbar:tbLayout];
            [wLayout displayIfNeeded];
            NSView *layoutToolbarView = nil;
            NSView *layoutTheme = [[wLayout contentView] superview];
            for (NSView *view in [layoutTheme subviews]) {
                if ([NSStringFromClass([view class]) rangeOfString:@"Toolbar"].location !=
                    NSNotFound) {
                    layoutToolbarView = view;
                    break;
                }
            }
            if ([layoutToolbarView respondsToSelector:@selector(layoutViews)])
                [layoutToolbarView performSelector:@selector(layoutViews)];
            NSView *layoutItemView = [layoutDelegate itemView];
            NSRect layoutItemRect = (layoutItemView != nil)
                                        ? [layoutItemView convertRect:[layoutItemView bounds]
                                                               toView:nil]
                                        : NSZeroRect;
            // EdenOS window controls: inset 10, three 16pt buttons, two 8pt gaps.
            CGFloat windowButtonsMaxX = 10.0 + 3.0 * 16.0 + 2.0 * 8.0;
            checkInt("fullsize_tb_item_has_frame",
                     (layoutItemRect.size.width > 0.5 && layoutItemRect.size.height > 0.5) ? 1 : 0,
                     1);
            checkInt("fullsize_tb_item_after_buttons",
                     (layoutItemRect.origin.x >= windowButtonsMaxX - 0.5) ? 1 : 0, 1);
            checkInt("fullsize_tb_item_inside_window",
                     (layoutItemRect.origin.x + layoutItemRect.size.width <=
                      [wLayout frame].size.width + 0.5)
                         ? 1
                         : 0,
                     1);
            [tbLayout release];
            [layoutDelegate release];
            [wLayout setReleasedWhenClosed:NO];
            [wLayout close];

            // 9. Resize via setContentSize: updates contentLayoutRect
            [wFullSize setContentSize:NSMakeSize(500.0, 400.0)];
            NSRect fsResizedCLR = [wFullSize contentLayoutRect];
            checkRectNear("fullsize_resized_clr", fsResizedCLR,
                          NSMakeRect(0.0, 0.0, 500.0, 400.0 - titlebarH));

            // 10. KVC readback matches direct call
            id kvcVal = [wFullSize valueForKey:@"contentLayoutRect"];
            checkInt("kvc_is_nsvalue", [kvcVal isKindOfClass:[NSValue class]] ? 1 : 0, 1);
            if ([kvcVal isKindOfClass:[NSValue class]]) {
                NSRect kvcRect = [(NSValue *)kvcVal rectValue];
                checkRectNear("kvc_matches_direct", kvcRect, fsResizedCLR);
            }

            // 11. Subclass (mirrors Firefox's ToolbarWindow : BaseWindow : NSWindow)
            MockToolbarWindow *sub =
                [[MockToolbarWindow alloc] initWithContentRect:initRect
                                                     styleMask:fullSizeMask
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
            checkInt("subclass_responds", [sub respondsToSelector:sel] ? 1 : 0, 1);
            checkRectNear("subclass_clr", [sub contentLayoutRect], fsExpected);

            [sub setReleasedWhenClosed:NO];
            [sub close];

            // 12. Joined titlebar: button receives click, empty area drags, close button closes.
            NSWindow *wJoined =
                [[NSWindow alloc] initWithContentRect:initRect
                                            styleMask:fullSizeMask
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
            [wJoined setReleasedWhenClosed:NO];
            [wJoined setTitlebarAppearsTransparent:YES];
            if ([wJoined respondsToSelector:@selector(setTitlebarSeparatorStyle:)]) {
                [wJoined setTitlebarSeparatorStyle:NSTitlebarSeparatorStyleNone];
            }
            [wJoined orderFront:nil];

            NSView *jContent = [wJoined contentView];
            NSView *jTheme = [jContent superview];
            CGFloat jH = [jTheme frame].size.height;
            CGFloat tbMidY = jH - (titlebarH * 0.5);

            JoinedBtnTarget *jTarget = [[JoinedBtnTarget alloc] init];
            NSButton *jBtn =
                [[NSButton alloc] initWithFrame:NSMakeRect(90.0, tbMidY - 10.0, 70.0, 20.0)];
            [jBtn setTitle:@"Action"];
            [jBtn setTarget:jTarget];
            [jBtn setAction:@selector(onClick:)];
            [jContent addSubview:jBtn];

            JoinedCustomView *jCustom =
                [[JoinedCustomView alloc] initWithFrame:NSMakeRect(170.0, tbMidY - 10.0, 60.0, 20.0)];
            [jContent addSubview:jCustom];

            NSTextView *jText =
                [[NSTextView alloc] initWithFrame:NSMakeRect(240.0, tbMidY - 10.0, 60.0, 20.0)];
            [jContent addSubview:jText];

            NSPoint btnPt = NSMakePoint(125.0, tbMidY);
            NSView *hitBtn = [jTheme hitTest:btnPt];
            checkInt("joined_titlebar_button_hit", (hitBtn == jBtn) ? 1 : 0, 1);
            dispatchSyntheticClick(wJoined, btnPt, 1.0, 1);
            checkInt("joined_titlebar_button_clicked", jTarget.clicks, 1);

            NSPoint customPt = NSMakePoint(200.0, tbMidY);
            NSView *hitCustom = [jTheme hitTest:customPt];
            checkInt("joined_titlebar_custom_hit", (hitCustom == jCustom) ? 1 : 0, 1);
            dispatchSyntheticClick(wJoined, customPt, 1.5, 2);
            checkInt("joined_titlebar_custom_clicked", jCustom.clicks, 1);

            NSPoint textPt = NSMakePoint(270.0, tbMidY);
            NSView *hitText = [jTheme hitTest:textPt];
            checkInt("joined_titlebar_textview_hit", (hitText == jText) ? 1 : 0, 1);

            NSPoint emptyPt = NSMakePoint(350.0, tbMidY);
            NSView *hitEmpty = [jTheme hitTest:emptyPt];
            checkInt("joined_titlebar_empty_not_app_view",
                     (hitEmpty != nil && hitEmpty != jBtn && hitEmpty != jCustom && hitEmpty != jText) ? 1 : 0, 1);
            checkInt("joined_titlebar_empty_draggable",
                     (hitEmpty == jTheme || [hitEmpty mouseDownCanMoveWindow]) ? 1 : 0, 1);

            NSPoint closePt = NSMakePoint(16.0, tbMidY);
            NSButton *stdClose = [wJoined standardWindowButton:NSWindowCloseButton];
            if (stdClose != nil && [stdClose superview] != nil) {
                NSRect cr = [stdClose convertRect:[stdClose bounds] toView:nil];
                closePt = NSMakePoint(NSMidX(cr), NSMidY(cr));
            }
            dispatchSyntheticClick(wJoined, closePt, 2.0, 4);
            checkInt("joined_titlebar_close_hides_window", [wJoined isVisible] ? 0 : 1, 1);

            [jText release];
            [jCustom release];
            [jBtn release];
            [jTarget release];
            [wJoined close];
            [wJoined release];

            [wFullScreen setReleasedWhenClosed:NO];
            [wFullScreen close];
            [wFullSize setReleasedWhenClosed:NO];
            [wFullSize close];
            [wBorderless setReleasedWhenClosed:NO];
            [wBorderless close];
        }

        [wTitled setReleasedWhenClosed:NO];
        [wTitled close];

        printf("FAILS=%d\n", gFails);
        printf("APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-PROBE-DONE\n");
    }
    return gFails == 0 ? 0 : 1;
}
