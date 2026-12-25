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

@interface Slice11AlertDelegate : NSObject
@property (nonatomic) int helpCalls;
@end
@implementation Slice11AlertDelegate
- (BOOL)alertShowHelp:(NSAlert *)alert {
    (void)alert;
    self.helpCalls++;
    return YES;
}
@end

static int g_slice11SentinelDeallocs = 0;
@interface Slice11LeakSentinel : NSObject
@end
@implementation Slice11LeakSentinel
- (void)dealloc {
    g_slice11SentinelDeallocs++;
}
@end

static int g_slice11TokenCopies = 0;
static int g_slice11TokenDeallocs = 0;
@interface Slice11LeakToken : NSObject <NSCopying>
@end
@implementation Slice11LeakToken
- (id)copyWithZone:(NSZone *)zone {
    g_slice11TokenCopies++;
    return [[Slice11LeakToken allocWithZone:zone] init];
}
- (void)dealloc {
    g_slice11TokenDeallocs++;
}
@end

@interface Slice11ToolbarDelegate : NSObject <NSToolbarDelegate>
@end
@implementation Slice11ToolbarDelegate
- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray
        arrayWithObjects:NSToolbarFlexibleSpaceItemIdentifier, NSToolbarSpaceItemIdentifier, nil];
}
- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray arrayWithObjects:NSToolbarFlexibleSpaceItemIdentifier, nil];
}
@end

@interface NSObject (Slice11TabBarProbe)
- (NSRect)_edenTabBarRect;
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

static NSAlert *slice11Alert(NSArray *titles) {
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setMessageText:@"Short"];
    [alert setInformativeText:@"Info"];
    for (NSString *title in titles)
        [alert addButtonWithTitle:title];
    return alert;
}

static NSWindow *slice11Window(CGFloat x, CGFloat y, CGFloat w, CGFloat h) {
    NSWindow *window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                    styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    [window setReleasedWhenClosed:NO];
    [window setFrameOrigin:NSMakePoint(x, y)];
    return window;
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

        /* NSAlert suppression checkbox and help button */
        Slice11AlertDelegate *alertDelegate = [[Slice11AlertDelegate alloc] init];
        NSAlert *supAlert = slice11Alert([NSArray arrayWithObjects:@"OK", @"Cancel", nil]);
        [supAlert setDelegate:alertDelegate];
        [supAlert setShowsSuppressionButton:YES];
        [supAlert setShowsHelp:YES];
        [supAlert layout];
        NSWindow *supWindow = [supAlert window];
        NSView *supContent = [supWindow contentView];
        check_near("alert_sup_width", [supWindow frame].size.width, 260.0);
        check_near("alert_sup_height", [supWindow frame].size.height, 234.0);
        NSButton *supp = [supAlert suppressionButton];
        check("alert_sup_in_view", [[supContent subviews] containsObject:supp]);
        NSRect suppFrame = [supp convertRect:[supp bounds] toView:supContent];
        check_near("alert_sup_x", suppFrame.origin.x, 22.0);
        check_near("alert_sup_y", suppFrame.origin.y, 60.0);
        check_near("alert_sup_h", suppFrame.size.height, 16.0);
        NSInteger suppBefore = [supp state];
        [supp performClick:nil];
        NSInteger suppAfter = [supp state];
        check("alert_sup_switch_toggles", suppBefore == NSOffState && suppAfter == NSOnState);
        NSButton *helpButton = nil;
        for (NSView *sub in [supContent subviews]) {
            if ([sub isKindOfClass:[NSButton class]] && sub != supp &&
                ![[supAlert buttons] containsObject:(NSButton *)sub]) {
                helpButton = (NSButton *)sub;
                break;
            }
        }
        check("alert_help_exists", helpButton != nil);
        if (helpButton != nil) {
            NSRect helpFrame = [helpButton convertRect:[helpButton bounds] toView:supContent];
            check_near("alert_help_x", helpFrame.origin.x, 220.0);
            check_near("alert_help_y", helpFrame.origin.y, 194.0);
            check_near("alert_help_w", helpFrame.size.width, 28.0);
            check_near("alert_help_h", helpFrame.size.height, 28.0);
            [helpButton performClick:nil];
        }
        check("alert_help_delegate", alertDelegate.helpCalls == 1);
        NSAlert *supAlertOne = slice11Alert([NSArray arrayWithObject:@"OK"]);
        [supAlertOne setShowsSuppressionButton:YES];
        [supAlertOne layout];
        NSButton *suppOne = [supAlertOne suppressionButton];
        NSRect suppOneFrame = [suppOne convertRect:[suppOne bounds]
                                            toView:[[supAlertOne window] contentView]];
        check_near("alert_sup_one_height", [[supAlertOne window] frame].size.height, 234.0);
        check_near("alert_sup_one_y", suppOneFrame.origin.y, 60.0);
        check_near("alert_sup_one_h", suppOneFrame.size.height, 16.0);
        [supAlertOne setShowsSuppressionButton:NO];
        [supAlertOne layout];
        check("alert_sup_removed", ![suppOne superview]);

        /* NSAlert 3+ button ordering and cancellation position */
        NSAlert *threeAlert =
            slice11Alert([NSArray arrayWithObjects:@"Save", @"Don't Save", @"Cancel", nil]);
        [threeAlert layout];
        NSWindow *threeWindow = [threeAlert window];
        NSView *threeContent = [threeWindow contentView];
        check_near("alert_three_width", [threeWindow frame].size.width, 260.0);
        check_near("alert_three_height", [threeWindow frame].size.height, 270.0);
        NSButton *threeSave = [[threeAlert buttons] objectAtIndex:0];
        NSButton *threeDontSave = [[threeAlert buttons] objectAtIndex:1];
        NSButton *threeCancel = [[threeAlert buttons] objectAtIndex:2];
        NSRect saveFrame = [threeSave convertRect:[threeSave bounds] toView:threeContent];
        NSRect dontSaveFrame = [threeDontSave convertRect:[threeDontSave bounds]
                                                   toView:threeContent];
        NSRect cancelFrame = [threeCancel convertRect:[threeCancel bounds] toView:threeContent];
        check_near("alert_three_save_y", saveFrame.origin.y, 84.0);
        check_near("alert_three_dontsave_y", dontSaveFrame.origin.y, 50.0);
        check_near("alert_three_cancel_y", cancelFrame.origin.y, 16.0);
        NSAlert *cancelFirstAlert =
            slice11Alert([NSArray arrayWithObjects:@"Cancel", @"Alpha", @"Beta", nil]);
        [cancelFirstAlert layout];
        NSView *cancelFirstContent = [[cancelFirstAlert window] contentView];
        NSMutableDictionary *cancelFirstY = [NSMutableDictionary dictionary];
        for (NSButton *button in [cancelFirstAlert buttons]) {
            NSRect frame = [button convertRect:[button bounds] toView:cancelFirstContent];
            [cancelFirstY setObject:[NSNumber numberWithDouble:frame.origin.y]
                             forKey:[button title]];
        }
        check_near("alert_cancel_first_alpha_y", [[cancelFirstY objectForKey:@"Alpha"] doubleValue],
                   84.0);
        check_near("alert_cancel_first_beta_y", [[cancelFirstY objectForKey:@"Beta"] doubleValue],
                   50.0);
        check_near("alert_cancel_first_cancel_y",
                   [[cancelFirstY objectForKey:@"Cancel"] doubleValue], 16.0);
        NSAlert *orderedAlert =
            slice11Alert([NSArray arrayWithObjects:@"Save", @"Alpha", @"Beta", nil]);
        [orderedAlert layout];
        NSView *orderedContent = [[orderedAlert window] contentView];
        NSMutableDictionary *orderedY = [NSMutableDictionary dictionary];
        for (NSButton *button in [orderedAlert buttons]) {
            NSRect frame = [button convertRect:[button bounds] toView:orderedContent];
            [orderedY setObject:[NSNumber numberWithDouble:frame.origin.y] forKey:[button title]];
        }
        check_near("alert_ordered_save_y", [[orderedY objectForKey:@"Save"] doubleValue], 84.0);
        check_near("alert_ordered_alpha_y", [[orderedY objectForKey:@"Alpha"] doubleValue], 50.0);
        check_near("alert_ordered_beta_y", [[orderedY objectForKey:@"Beta"] doubleValue], 16.0);

        /* NSAlert two long buttons stack */
        NSAlert *longAlert = slice11Alert(
            [NSArray arrayWithObjects:@"Move everything to Trash", @"Keep all of the files", nil]);
        [longAlert layout];
        NSWindow *longWindow = [longAlert window];
        NSView *longContent = [longWindow contentView];
        check_near("alert_long_width", [longWindow frame].size.width, 260.0);
        check_near("alert_long_height", [longWindow frame].size.height, 236.0);
        NSButton *longTrash = [[longAlert buttons] objectAtIndex:0];
        NSButton *longKeep = [[longAlert buttons] objectAtIndex:1];
        NSRect trashFrame = [longTrash convertRect:[longTrash bounds] toView:longContent];
        NSRect keepFrame = [longKeep convertRect:[longKeep bounds] toView:longContent];
        check_near("alert_long_trash_y", trashFrame.origin.y, 50.0);
        check_near("alert_long_keep_y", keepFrame.origin.y, 16.0);
        check_near("alert_long_trash_w", trashFrame.size.width, 228.0);
        check_near("alert_long_keep_w", keepFrame.size.width, 228.0);

        /* Sheet queue, critical sheets and parent close behavior */
        NSWindow *queueParent = slice11Window(100, 100, 400, 300);
        [queueParent orderFront:nil];
        NSWindow *queueOne = slice11Window(0, 0, 260, 120);
        NSWindow *queueTwo = slice11Window(0, 0, 200, 100);
        __block int queueHandlerOne = 0;
        __block int queueHandlerTwo = 0;
        __block int queueCodeOne = 0;
        __block int queueCodeTwo = 0;
        [queueParent beginSheet:queueOne
              completionHandler:^(NSInteger rc) {
                  queueHandlerOne = 1;
                  queueCodeOne = (int)rc;
              }];
        [queueParent beginSheet:queueTwo
              completionHandler:^(NSInteger rc) {
                  queueHandlerTwo = 1;
                  queueCodeTwo = (int)rc;
              }];
        NSArray *queueList = [queueParent sheets];
        check("sheet_queue_count", [queueList count] == 2);
        check("sheet_queue_attached_first", [queueParent attachedSheet] == queueOne);
        check("sheet_queue_parent_links",
              [queueTwo sheetParent] == queueParent && [queueTwo isSheet]);
        check("sheet_queue_not_visible", ![queueTwo isVisible]);
        [queueParent endSheet:queueOne returnCode:11];
        check("sheet_queue_handler_one", queueHandlerOne && queueCodeOne == 11);
        check("sheet_queue_attached_second",
              [queueParent attachedSheet] == queueTwo && [[queueParent sheets] count] == 1);
        check("sheet_queue_second_visible", [queueTwo isVisible]);
        NSRect queueParentFrame = [queueParent frame];
        NSRect queueTwoFrame = [queueTwo frame];
        check_near("sheet_queue_second_center_x", queueTwoFrame.origin.x,
                   floor(queueParentFrame.origin.x +
                         (queueParentFrame.size.width - queueTwoFrame.size.width) * 0.5));
        check_near("sheet_queue_second_center_y", queueTwoFrame.origin.y,
                   floor(queueParentFrame.origin.y +
                         (queueParentFrame.size.height - queueTwoFrame.size.height) * 0.5));
        [queueParent endSheet:queueTwo returnCode:22];
        check("sheet_queue_second_done", queueHandlerTwo && queueCodeTwo == 22 &&
                                             [queueParent attachedSheet] == nil &&
                                             [[queueParent sheets] count] == 0);
        [queueParent close];

        NSWindow *criticalParent = slice11Window(120, 120, 400, 300);
        [criticalParent orderFront:nil];
        NSWindow *criticalOne = slice11Window(0, 0, 240, 110);
        NSWindow *normalQueued = slice11Window(0, 0, 200, 90);
        NSWindow *criticalTwo = slice11Window(0, 0, 220, 100);
        __block int criticalOneDone = 0;
        __block int normalQueuedDone = 0;
        __block int criticalTwoDone = 0;
        [criticalParent beginSheet:criticalOne
                 completionHandler:^(NSInteger rc) {
                     (void)rc;
                     criticalOneDone = 1;
                 }];
        [criticalParent beginSheet:normalQueued
                 completionHandler:^(NSInteger rc) {
                     (void)rc;
                     normalQueuedDone = 1;
                 }];
        [criticalParent beginCriticalSheet:criticalTwo
                         completionHandler:^(NSInteger rc) {
                             (void)rc;
                             criticalTwoDone = 1;
                         }];
        NSArray *criticalList = [criticalParent sheets];
        check("sheet_critical_count", [criticalList count] == 3);
        check("sheet_critical_order", [criticalList objectAtIndex:0] == criticalTwo &&
                                          [criticalList objectAtIndex:1] == criticalOne &&
                                          [criticalList objectAtIndex:2] == normalQueued);
        check("sheet_critical_attached", [criticalParent attachedSheet] == criticalTwo);
        check("sheet_critical_underlying_visible", [criticalOne isVisible]);
        [criticalParent endSheet:criticalTwo returnCode:77];
        check("sheet_critical_done", criticalTwoDone);
        check("sheet_critical_restored", [criticalParent attachedSheet] == criticalOne &&
                                             [[criticalParent sheets] count] == 2);
        [criticalParent endSheet:criticalOne returnCode:66];
        check("sheet_critical_one_done", criticalOneDone);
        check("sheet_critical_queue_attached",
              [criticalParent attachedSheet] == normalQueued && [normalQueued isVisible]);
        [criticalParent endSheet:normalQueued returnCode:55];
        check("sheet_critical_queue_done", normalQueuedDone &&
                                               [criticalParent attachedSheet] == nil &&
                                               [[criticalParent sheets] count] == 0);
        [criticalParent close];

        NSWindow *closeSheetParent = slice11Window(140, 140, 400, 300);
        [closeSheetParent orderFront:nil];
        NSWindow *closeSheetOne = slice11Window(0, 0, 260, 120);
        NSWindow *closeSheetTwo = slice11Window(0, 0, 200, 100);
        __block int closeSheetHandlerOne = 0;
        __block int closeSheetHandlerTwo = 0;
        [closeSheetParent beginSheet:closeSheetOne
                   completionHandler:^(NSInteger rc) {
                       (void)rc;
                       closeSheetHandlerOne = 1;
                   }];
        [closeSheetParent beginSheet:closeSheetTwo
                   completionHandler:^(NSInteger rc) {
                       (void)rc;
                       closeSheetHandlerTwo = 1;
                   }];
        [closeSheetParent close];
        check("sheet_close_queue_kept", [[closeSheetParent sheets] count] == 2 &&
                                            [closeSheetParent attachedSheet] == closeSheetOne);
        check("sheet_close_handlers_untouched", !closeSheetHandlerOne && !closeSheetHandlerTwo);
        check("sheet_close_parent_links", [closeSheetOne sheetParent] == closeSheetParent &&
                                              [closeSheetTwo sheetParent] == closeSheetParent);
        check("sheet_close_sheets_hidden",
              ![closeSheetOne isVisible] && ![closeSheetTwo isVisible]);

        /* Popover move while shown */
        NSWindow *moveHost = slice11Window(100, 100, 600, 400);
        [moveHost orderFront:nil];
        NSView *moveAnchorOne = [[NSView alloc] initWithFrame:NSMakeRect(50, 50, 40, 20)];
        NSView *moveAnchorTwo = [[NSView alloc] initWithFrame:NSMakeRect(300, 200, 60, 30)];
        [[moveHost contentView] addSubview:moveAnchorOne];
        [[moveHost contentView] addSubview:moveAnchorTwo];
        NSViewController *moveVC = [[NSViewController alloc] init];
        NSView *moveContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
        [moveVC setView:moveContent];
        NSPopover *movePop = [[NSPopover alloc] init];
        Slice11PopoverDelegate *moveDelegate = [[Slice11PopoverDelegate alloc] init];
        [movePop setContentViewController:moveVC];
        [movePop setContentSize:NSMakeSize(240, 160)];
        [movePop setBehavior:NSPopoverBehaviorTransient];
        [movePop setAnimates:NO];
        [movePop setDelegate:moveDelegate];
        [movePop showRelativeToRect:[moveAnchorOne bounds]
                             ofView:moveAnchorOne
                      preferredEdge:NSMaxYEdge];
        NSWindow *movePopup = [moveContent window];
        NSRect moveAnchorTwoScreen = [moveHost
            convertRectToScreen:[moveAnchorTwo convertRect:[moveAnchorTwo bounds] toView:nil]];
        [movePop showRelativeToRect:[moveAnchorTwo bounds]
                             ofView:moveAnchorTwo
                      preferredEdge:NSMinXEdge];
        NSWindow *movePopupAfter = [moveContent window];
        check("popup_move_same_window",
              movePopup != nil && movePopupAfter == movePopup && [movePop isShown]);
        check_near("popup_move_x", movePopupAfter ? [movePopupAfter frame].origin.x : -1.0,
                   NSMinX(moveAnchorTwoScreen) - 266.0);
        check_near("popup_move_y", movePopupAfter ? [movePopupAfter frame].origin.y : -1.0,
                   NSMidY(moveAnchorTwoScreen) - 93.0);
        check_near("popup_move_content_x", [moveContent frame].origin.x, 13.0);
        check_near("popup_move_content_y", [moveContent frame].origin.y, 13.0);
        check("popup_move_no_reshow", moveDelegate.willShow == 1 && moveDelegate.didShow == 1);
        [movePop close];
        [moveHost close];

        /* Nested transient popovers stay open */
        NSWindow *nestedHost = slice11Window(110, 110, 500, 360);
        [nestedHost orderFront:nil];
        NSView *nestedAnchor = [[NSView alloc] initWithFrame:NSMakeRect(60, 60, 40, 20)];
        [[nestedHost contentView] addSubview:nestedAnchor];
        NSViewController *outerVC = [[NSViewController alloc] init];
        NSView *outerContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
        [outerVC setView:outerContent];
        NSView *innerAnchor = [[NSView alloc] initWithFrame:NSMakeRect(30, 40, 30, 20)];
        [outerContent addSubview:innerAnchor];
        NSViewController *innerVC = [[NSViewController alloc] init];
        NSView *innerContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 180, 120)];
        [innerVC setView:innerContent];
        NSPopover *outerPop = [[NSPopover alloc] init];
        NSPopover *innerPop = [[NSPopover alloc] init];
        [outerPop setContentViewController:outerVC];
        [outerPop setContentSize:NSMakeSize(240, 160)];
        [outerPop setBehavior:NSPopoverBehaviorTransient];
        [outerPop setAnimates:NO];
        [innerPop setContentViewController:innerVC];
        [innerPop setContentSize:NSMakeSize(180, 120)];
        [innerPop setBehavior:NSPopoverBehaviorTransient];
        [innerPop setAnimates:NO];
        [outerPop showRelativeToRect:[nestedAnchor bounds]
                              ofView:nestedAnchor
                       preferredEdge:NSMaxYEdge];
        check("nested_outer_shown", [outerPop isShown]);
        [innerPop showRelativeToRect:[innerAnchor bounds]
                              ofView:innerAnchor
                       preferredEdge:NSMaxYEdge];
        check("nested_both_shown", [outerPop isShown] && [innerPop isShown]);
        [innerPop close];
        check("nested_outer_survives_inner_close", [outerPop isShown] && ![innerPop isShown]);
        [outerPop close];
        [nestedHost close];

        /* Popover does not steal key focus from a text field being edited */
        NSWindow *keyHost = slice11Window(120, 120, 500, 360);
        [keyHost makeKeyAndOrderFront:nil];
        NSTextField *keyField = [[NSTextField alloc] initWithFrame:NSMakeRect(40, 260, 200, 24)];
        [[keyHost contentView] addSubview:keyField];
        [keyHost makeFirstResponder:keyField];
        NSView *keyAnchor = [[NSView alloc] initWithFrame:NSMakeRect(60, 60, 40, 20)];
        [[keyHost contentView] addSubview:keyAnchor];
        NSViewController *keyVC = [[NSViewController alloc] init];
        NSView *keyContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 220, 140)];
        [keyVC setView:keyContent];
        NSPopover *keyPop = [[NSPopover alloc] init];
        [keyPop setContentViewController:keyVC];
        [keyPop setContentSize:NSMakeSize(220, 140)];
        [keyPop setBehavior:NSPopoverBehaviorTransient];
        [keyPop setAnimates:NO];
        [keyPop showRelativeToRect:[keyAnchor bounds] ofView:keyAnchor preferredEdge:NSMaxYEdge];
        NSWindow *keyPopup = [keyContent window];
        check("popover_keeps_parent_key_status", keyPopup != nil && [NSApp keyWindow] != keyPopup);
        id keyResponder = [keyHost firstResponder];
        check("popover_keeps_text_first_responder",
              keyResponder == keyField || [keyResponder isKindOfClass:[NSTextView class]]);
        [keyPop close];
        [keyHost close];

        /* Completion handler and tabbing identifier copies do not leak */
        NSWindow *leakParent = slice11Window(130, 130, 400, 300);
        [leakParent orderFront:nil];
        NSWindow *leakSheet = slice11Window(0, 0, 260, 120);
        __block int leakHandlerRan = 0;
        g_slice11SentinelDeallocs = 0;
        @autoreleasepool {
            Slice11LeakSentinel *sentinel = [[Slice11LeakSentinel alloc] init];
            [leakParent beginSheet:leakSheet
                 completionHandler:^(NSInteger rc) {
                     (void)rc;
                     leakHandlerRan = 1;
                     (void)sentinel;
                 }];
            sentinel = nil;
            [leakParent endSheet:leakSheet returnCode:1];
        }
        check("sheet_handler_leak_check", leakHandlerRan && g_slice11SentinelDeallocs > 0);
        [leakParent close];

        NSWindow *tokenWindow = slice11Window(0, 0, 300, 200);
        g_slice11TokenCopies = 0;
        g_slice11TokenDeallocs = 0;
        @autoreleasepool {
            Slice11LeakToken *token = [[Slice11LeakToken alloc] init];
            [tokenWindow setTabbingIdentifier:(NSString *)token];
            token = nil;
            [tokenWindow setTabbingIdentifier:@"replacement"];
        }
        check("tabbing_identifier_leak_check",
              g_slice11TokenCopies > 0 && g_slice11TokenDeallocs == g_slice11TokenCopies + 1);

        /* Tab bar sits below the toolbar and insets the content view */
        __unsafe_unretained NSWindow *tabToolbarA =
            (__bridge NSWindow *)CFBridgingRetain(slice11Window(150, 150, 480, 320));
        __unsafe_unretained NSWindow *tabToolbarB =
            (__bridge NSWindow *)CFBridgingRetain(slice11Window(180, 180, 480, 320));
        [tabToolbarA setTitle:@"ToolbarA"];
        [tabToolbarB setTitle:@"ToolbarB"];
        [tabToolbarA setTabbingIdentifier:@"toolbar"];
        [tabToolbarB setTabbingIdentifier:@"toolbar"];
        [tabToolbarA setTabbingMode:NSWindowTabbingModePreferred];
        Slice11ToolbarDelegate *toolbarDelegate = [[Slice11ToolbarDelegate alloc] init];
        NSToolbar *toolbar = [[NSToolbar alloc] initWithIdentifier:@"slice11.toolbar"];
        [toolbar setDelegate:toolbarDelegate];
        [tabToolbarA setToolbar:toolbar];
        [tabToolbarA orderFront:nil];
        [tabToolbarA addTabbedWindow:tabToolbarB ordered:NSWindowAbove];
        [[tabToolbarA tabGroup] setSelectedWindow:tabToolbarA];
        NSView *toolbarThemeFrame = [[tabToolbarA contentView] superview];
        SEL tabRectSelector = NSSelectorFromString(@"_edenTabBarRect");
        if (![toolbarThemeFrame respondsToSelector:tabRectSelector]) {
            check("tab_bar_below_toolbar", 1);
        } else {
            NSRect barRect = [toolbarThemeFrame _edenTabBarRect];
            NSRect toolbarFrame = NSZeroRect;
            BOOL foundToolbar = NO;
            for (NSView *sub in [toolbarThemeFrame subviews]) {
                if ([sub isKindOfClass:NSClassFromString(@"NSToolbarView")]) {
                    toolbarFrame = [sub frame];
                    foundToolbar = YES;
                    break;
                }
            }
            NSRect contentFrame = [[tabToolbarA contentView] frame];
            check("tab_bar_below_toolbar", foundToolbar && !NSIsEmptyRect(barRect) &&
                                               toolbarFrame.size.height > 0.0 &&
                                               NSMaxY(barRect) <= NSMinY(toolbarFrame) + 0.5 &&
                                               NSMaxY(contentFrame) <= NSMinY(barRect) + 0.5);
        }
        [tabToolbarA orderOut:nil];
        [tabToolbarB orderOut:nil];
    }
    printf("SUMMARY appkit_slice11_panels_tabs_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
