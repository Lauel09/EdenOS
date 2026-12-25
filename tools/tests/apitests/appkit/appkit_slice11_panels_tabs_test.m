/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Host-parity probe for NSWindow panels, popover placement, sheets and tabbing. */
#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static void check_near(const char *name, double got, double want) {
    int ok = fabs(got - want) <= 1.0;
    printf("CHECK %s: %s (got=%.2f want=%.2f)\n", name, ok ? "PASS" : "FAIL", got, want);
    if (!ok)
        g_fails++;
}

@interface Slice11PopoverDelegate : NSObject <NSPopoverDelegate>
@property (nonatomic) int willShow;
@property (nonatomic) int didShow;
@property (nonatomic) int willClose;
@property (nonatomic) int didClose;
@property (nonatomic) int shouldCloseCalls;
@property (nonatomic, copy) NSString *closeReason;
@end

@implementation Slice11PopoverDelegate
- (void)popoverWillShow:(NSNotification *)note {
    (void)note;
    self.willShow++;
}
- (void)popoverDidShow:(NSNotification *)note {
    (void)note;
    self.didShow++;
}
- (void)popoverWillClose:(NSNotification *)note {
    self.willClose++;
    self.closeReason = [[note userInfo] objectForKey:NSPopoverCloseReasonKey];
}
- (void)popoverDidClose:(NSNotification *)note {
    (void)note;
    self.didClose++;
}
- (BOOL)popoverShouldClose:(NSPopover *)popover {
    (void)popover;
    self.shouldCloseCalls++;
    return YES;
}
@end

static NSWindow *visibleWindowOtherThan(NSWindow *parent) {
    for (NSWindow *window in [NSApp windows]) {
        if (window != parent && [window isVisible])
            return window;
    }
    return nil;
}

static NSArray *textFieldsInView(NSView *view) {
    NSMutableArray *result = [NSMutableArray array];
    for (NSView *sub in [view subviews]) {
        if ([sub isKindOfClass:[NSTextField class]])
            [result addObject:sub];
    }
    [result sortUsingComparator:^NSComparisonResult(id a, id b) {
        CGFloat ya = [[a superview] convertRect:[a frame] toView:nil].origin.y;
        CGFloat yb = [[b superview] convertRect:[b frame] toView:nil].origin.y;
        if (ya > yb)
            return NSOrderedAscending;
        if (ya < yb)
            return NSOrderedDescending;
        return NSOrderedSame;
    }];
    return result;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];

        /* NSPanel properties */
        NSPanel *panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, 200, 120)
                                                    styleMask:NSTitledWindowMask
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        check("panel_default_float", ![panel isFloatingPanel]);
        check("panel_default_key_only", ![panel becomesKeyOnlyIfNeeded]);
        check("panel_default_works_modal", ![panel worksWhenModal]);
        check("panel_cannot_become_main", ![panel canBecomeMainWindow]);
        [panel setFloatingPanel:YES];
        [panel setBecomesKeyOnlyIfNeeded:YES];
        [panel setWorksWhenModal:YES];
        check("panel_float_set", [panel isFloatingPanel]);
        check("panel_key_only_set", [panel becomesKeyOnlyIfNeeded]);
        check("panel_works_modal_set", [panel worksWhenModal]);

        /* NSPopover placement: 13 pt inset on all four sides, anchor-edge origin */
        NSWindow *host =
            [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 400, 300)
                                        styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
        [host setReleasedWhenClosed:NO];
        [host orderFront:nil];
        NSView *anchor = [[NSView alloc] initWithFrame:NSMakeRect(150, 120, 60, 30)];
        [[host contentView] addSubview:anchor];
        NSViewController *vc = [[NSViewController alloc] init];
        NSView *content = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
        [vc setView:content];
        NSRect anchorScreen = [host convertRectToScreen:[anchor convertRect:[anchor bounds]
                                                                     toView:nil]];

        for (int edge = 0; edge < 4; edge++) {
            NSPopover *pop = [[NSPopover alloc] init];
            Slice11PopoverDelegate *delegate = [[Slice11PopoverDelegate alloc] init];
            [pop setContentViewController:vc];
            [pop setContentSize:NSMakeSize(240, 160)];
            [pop setBehavior:NSPopoverBehaviorApplicationDefined];
            [pop setAnimates:NO];
            [pop setDelegate:delegate];
            [pop showRelativeToRect:[anchor bounds] ofView:anchor preferredEdge:(NSRectEdge)edge];
            NSWindow *popup = visibleWindowOtherThan(host);
            check("popup_window_exists", popup != nil);
            char name[96];
            snprintf(name, sizeof name, "popup_edge%d_size", edge);
            check_near(name, popup ? [popup frame].size.width : -1.0, 266.0);
            snprintf(name, sizeof name, "popup_edge%d_height", edge);
            check_near(name, popup ? [popup frame].size.height : -1.0, 186.0);
            snprintf(name, sizeof name, "popup_edge%d_content_x", edge);
            check_near(name, [content frame].origin.x, 13.0);
            snprintf(name, sizeof name, "popup_edge%d_content_y", edge);
            check_near(name, [content frame].origin.y, 13.0);
            snprintf(name, sizeof name, "popup_edge%d_content_w", edge);
            check_near(name, [content frame].size.width, 240.0);
            snprintf(name, sizeof name, "popup_edge%d_content_h", edge);
            check_near(name, [content frame].size.height, 160.0);
            if (popup != nil) {
                NSRect f = [popup frame];
                if (edge == NSMaxYEdge || edge == NSMinYEdge)
                    check_near(edge == NSMaxYEdge ? "popup_above_x" : "popup_below_x", NSMidX(f),
                               NSMidX(anchorScreen));
                if (edge == NSMaxYEdge)
                    check_near("popup_above_y", NSMinY(f), NSMaxY(anchorScreen));
                if (edge == NSMinYEdge)
                    check_near("popup_below_y", NSMaxY(f), NSMinY(anchorScreen));
                if (edge == NSMinXEdge)
                    check_near("popup_left_flip_right_x", NSMinX(f), NSMaxX(anchorScreen));
            }
            check("popup_show_lifecycle",
                  [pop isShown] && delegate.willShow == 1 && delegate.didShow == 1);
            [pop performClose:nil];
            check("popup_close_lifecycle",
                  ![pop isShown] && delegate.willClose == 1 && delegate.didClose == 1 &&
                      delegate.shouldCloseCalls == 1 &&
                      [delegate.closeReason isEqualToString:NSPopoverCloseReasonStandard]);
            [pop close];
        }
        [host close];

        /* NSAlert measured layout: 260 wide, 64 icon, 28 pt buttons */
        NSAlert *alert = [[NSAlert alloc] init];
        [alert setMessageText:@"Short"];
        [alert setInformativeText:@"Info"];
        [alert addButtonWithTitle:@"OK"];
        [alert addButtonWithTitle:@"Cancel"];
        [alert layout];
        NSWindow *alertWindow = [alert window];
        NSView *alertContent = [alertWindow contentView];
        check_near("alert_modal_width", [alertWindow frame].size.width, 260.0);
        check_near("alert_modal_height", [alertWindow frame].size.height, 202.0);
        check_near("alert_content_height", [alertContent frame].size.height, 202.0);
        NSArray *fields = textFieldsInView(alertContent);
        check("alert_modal_field_count", [fields count] == 2);
        if ([fields count] == 2) {
            NSRect titleFrame = [[fields objectAtIndex:0] frame];
            NSRect infoFrame = [[fields objectAtIndex:1] frame];
            check_near("alert_title_x", titleFrame.origin.x, 20.0);
            check_near("alert_title_y", titleFrame.origin.y, 86.0);
            check_near("alert_title_w", titleFrame.size.width, 220.0);
            check_near("alert_title_h", titleFrame.size.height, 16.0);
            check_near("alert_info_x", infoFrame.origin.x, 20.0);
            check_near("alert_info_y", infoFrame.origin.y, 60.0);
            check_near("alert_info_w", infoFrame.size.width, 220.0);
            check_near("alert_info_h", infoFrame.size.height, 16.0);
        }
        NSImageView *iconView = nil;
        for (NSView *sub in [alertContent subviews]) {
            if ([sub isKindOfClass:[NSImageView class]]) {
                iconView = (NSImageView *)sub;
                break;
            }
        }
        check("alert_modal_icon_exists", iconView != nil);
        if (iconView != nil) {
            NSRect iconFrame = [iconView frame];
            check_near("alert_icon_x", iconFrame.origin.x, 20.0);
            check_near("alert_icon_y", iconFrame.origin.y, 118.0);
            check_near("alert_icon_w", iconFrame.size.width, 64.0);
            check_near("alert_icon_h", iconFrame.size.height, 64.0);
        }
        NSArray *buttons = [alert buttons];
        check("alert_button_count", [buttons count] == 2);
        if ([buttons count] == 2) {
            NSButton *ok = [buttons objectAtIndex:0];
            NSButton *cancel = [buttons objectAtIndex:1];
            NSRect okFrame = [ok convertRect:[ok bounds] toView:alertContent];
            NSRect cancelFrame = [cancel convertRect:[cancel bounds] toView:alertContent];
            check_near("alert_ok_w", okFrame.size.width, 110.0);
            check_near("alert_ok_h", okFrame.size.height, 28.0);
            check_near("alert_ok_center_x", NSMidX(okFrame), 189.0);
            check_near("alert_ok_center_y", NSMidY(okFrame), 30.0);
            check_near("alert_cancel_center_x", NSMidX(cancelFrame), 71.0);
            check_near("alert_cancel_center_y", NSMidY(cancelFrame), 30.0);
        }

        /* NSAlert accessory layout: percent width grows by accessory + 32 */
        NSAlert *accAlert = [[NSAlert alloc] init];
        [accAlert setMessageText:@"Short"];
        [accAlert setInformativeText:@"Info"];
        NSView *accessory = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 40)];
        [accAlert setAccessoryView:accessory];
        [accAlert addButtonWithTitle:@"OK"];
        [accAlert layout];
        NSWindow *accWindow = [accAlert window];
        check_near("alert_accessory_width", [accWindow frame].size.width, 332.0);
        check_near("alert_accessory_height", [accWindow frame].size.height, 258.0);
        NSView *accessoryView = nil;
        for (NSView *sub in [[accWindow contentView] subviews]) {
            if ([sub isKindOfClass:[NSView class]] && ![sub isKindOfClass:[NSControl class]] &&
                ![sub isKindOfClass:[NSImageView class]] &&
                ![sub isKindOfClass:[NSTextField class]]) {
                accessoryView = sub;
                break;
            }
        }
        check("alert_accessory_view_exists", accessoryView != nil);
        if (accessoryView != nil) {
            NSRect accessoryFrame = [accessoryView frame];
            check_near("alert_accessory_x", accessoryFrame.origin.x, 16.0);
            check_near("alert_accessory_y", accessoryFrame.origin.y, 60.0);
        }

        /* NSAlert as a sheet: no icon, 122 pt high, centered on parent */
        NSWindow *sheetParent = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 400, 300)
                                                            styleMask:NSTitledWindowMask
                                                              backing:NSBackingStoreBuffered
                                                                defer:NO];
        [sheetParent setReleasedWhenClosed:NO];
        [sheetParent orderFront:nil];
        NSAlert *sheetAlert = [[NSAlert alloc] init];
        [sheetAlert setMessageText:@"Short"];
        [sheetAlert setInformativeText:@"Info"];
        [sheetAlert addButtonWithTitle:@"OK"];
        [sheetAlert addButtonWithTitle:@"Cancel"];
        __block int sheetAlertCode = 0;
        __block int sheetAlertDone = 0;
        [sheetAlert beginSheetModalForWindow:sheetParent
                           completionHandler:^(NSModalResponse rc) {
                               sheetAlertDone = 1;
                               sheetAlertCode = (int)rc;
                           }];
        NSWindow *sheetAlertWindow = [sheetAlert window];
        check("alert_sheet_attached", [sheetParent attachedSheet] == sheetAlertWindow);
        check("alert_sheet_parent", [sheetAlertWindow sheetParent] == sheetParent);
        check("alert_sheet_is_sheet", [sheetAlertWindow isSheet]);
        check_near("alert_sheet_width", [sheetAlertWindow frame].size.width, 260.0);
        check_near("alert_sheet_height", [sheetAlertWindow frame].size.height, 122.0);
        [sheetParent endSheet:sheetAlertWindow returnCode:NSAlertFirstButtonReturn];
        check("alert_sheet_completion",
              sheetAlertDone && sheetAlertCode == NSAlertFirstButtonReturn);
        check("alert_sheet_detached",
              [sheetParent attachedSheet] == nil && [sheetAlertWindow sheetParent] == nil);

        /* Generic sheet lifecycle: non-blocking, centered on parent frame */
        NSWindow *sheet =
            [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 260, 120)
                                        styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
        [sheet setReleasedWhenClosed:NO];
        __block int willBegin = 0;
        __block int didEnd = 0;
        __block int handlerCode = 0;
        __block int handlerCalled = 0;
        id obs1 = [[NSNotificationCenter defaultCenter]
            addObserverForName:NSWindowWillBeginSheetNotification
                        object:sheetParent
                         queue:nil
                    usingBlock:^(NSNotification *note) {
                        (void)note;
                        willBegin++;
                    }];
        id obs2 =
            [[NSNotificationCenter defaultCenter] addObserverForName:NSWindowDidEndSheetNotification
                                                              object:sheetParent
                                                               queue:nil
                                                          usingBlock:^(NSNotification *note) {
                                                              (void)note;
                                                              didEnd++;
                                                          }];
        [sheetParent beginSheet:sheet
              completionHandler:^(NSInteger rc) {
                  handlerCalled = 1;
                  handlerCode = (int)rc;
              }];
        check("sheet_begin_immediate", [sheetParent attachedSheet] == sheet &&
                                           [sheet sheetParent] == sheetParent && [sheet isSheet]);
        check("sheet_nonblocking", handlerCalled == 0);
        check("sheet_will_begin_notification", willBegin == 1);
        NSRect parentFrame = [sheetParent frame];
        NSRect sheetFrame = [sheet frame];
        check_near(
            "sheet_center_x", sheetFrame.origin.x,
            floor(parentFrame.origin.x + (parentFrame.size.width - sheetFrame.size.width) * 0.5));
        check_near(
            "sheet_center_y", sheetFrame.origin.y,
            floor(parentFrame.origin.y + (parentFrame.size.height - sheetFrame.size.height) * 0.5));
        [sheetParent endSheet:sheet returnCode:42];
        check("sheet_end_handler", handlerCalled && handlerCode == 42);
        check("sheet_did_end_notification", didEnd == 1);
        check("sheet_detached", [sheetParent attachedSheet] == nil && [sheet sheetParent] == nil);
        [[NSNotificationCenter defaultCenter] removeObserver:obs1];
        [[NSNotificationCenter defaultCenter] removeObserver:obs2];
        [sheetParent close];

        /* Window tabbing */
        check("tabbing_allows_default", [NSWindow allowsAutomaticWindowTabbing]);
        [NSWindow setAllowsAutomaticWindowTabbing:NO];
        check("tabbing_allows_set_no", ![NSWindow allowsAutomaticWindowTabbing]);
        [NSWindow setAllowsAutomaticWindowTabbing:YES];
        check("tabbing_allows_set_yes", [NSWindow allowsAutomaticWindowTabbing]);
        NSInteger pref = (NSInteger)[NSWindow userTabbingPreference];
        check("tabbing_preference_range", pref >= NSWindowUserTabbingPreferenceManual &&
                                              pref <= NSWindowUserTabbingPreferenceInFullScreen);

        __unsafe_unretained NSWindow *tabA = (__bridge NSWindow *)CFBridgingRetain([[NSWindow alloc]
            initWithContentRect:NSMakeRect(100, 100, 400, 300)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO]);
        __unsafe_unretained NSWindow *tabB = (__bridge NSWindow *)CFBridgingRetain([[NSWindow alloc]
            initWithContentRect:NSMakeRect(130, 130, 400, 300)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO]);
        [tabA setReleasedWhenClosed:NO];
        [tabB setReleasedWhenClosed:NO];
        [tabA setTitle:@"A"];
        [tabB setTitle:@"B"];
        [tabA setTabbingIdentifier:@"doc"];
        [tabB setTabbingIdentifier:@"doc"];
        [tabA setTabbingMode:NSWindowTabbingModePreferred];
        check("tabbing_identifier_get", [[tabA tabbingIdentifier] isEqualToString:@"doc"]);
        check("tabbing_mode_get", [tabA tabbingMode] == NSWindowTabbingModePreferred);
        [tabA addTabbedWindow:tabB ordered:NSWindowAbove];
        NSWindowTabGroup *group = [tabA tabGroup];
        check("tab_group_created", group != nil);
        check("tab_group_windows", [[group windows] count] == 2);
        check("tab_group_members",
              [[group windows] containsObject:tabA] && [[group windows] containsObject:tabB]);
        check("tab_group_selected_member", [[group windows] containsObject:[group selectedWindow]]);
        check("tab_group_same_frame", NSEqualRects([tabA frame], [tabB frame]));
        check("tabbed_windows_count", [[tabA tabbedWindows] count] == 2);
        check("tab_bar_visible", [group isTabBarVisible]);
        [group setSelectedWindow:tabA];
        check("tab_group_select", [group selectedWindow] == tabA);
        [tabA toggleTabOverview:nil];
        check("tab_overview_on", [group isOverviewVisible]);
        [group removeWindow:tabB];
        check("tab_group_one_window",
              [[group windows] count] == 1 && [group selectedWindow] == tabA);
        check("tabbed_windows_nil_single", [tabA tabbedWindows] == nil);
        check("tab_bar_hidden_single", ![group isTabBarVisible]);
        [tabA orderOut:nil];
        [tabB orderOut:nil];
    }
    printf("SUMMARY appkit_slice11_panels_tabs_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
