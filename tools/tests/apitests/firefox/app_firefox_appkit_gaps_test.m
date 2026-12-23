// SPDX-License-Identifier: MPL-2.0
// app_firefox_appkit_gaps_test.m -- Differential oracle for APP-FIREFOX-3.
// Verifies the 8 AppKit symbols required for Firefox 162.0.1 0/0 load parity:
//   - NSAccessibilityPopoverRole, NSAccessibilitySwitchSubrole,
//     NSAccessibilityToggleSubrole
//   - NSMenuDidChangeItemNotification, NSMenuWillSendActionNotification
//   - NSPrintJobSavingURL
//   - NSHapticFeedbackManager (+defaultPerformer, -performFeedbackPattern:performanceTime:)
//   - NSSharingServicePickerTouchBarItem (NSTouchBarItem subclass & properties)

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <stdbool.h>
#import <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *key, bool ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, ok ? "PASS" : "FAIL");
}

static void check_eq_int(const char *key, int got, int expected) {
    g_checks++;
    if (got != expected) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, got);
}

static void check_str(const char *key, NSString *got, NSString *expected) {
    g_checks++;
    bool ok = (got != nil && expected != nil && [got isEqualToString:expected]);
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, got ? [got UTF8String] : "(nil)");
}

@interface FFMenuActionTarget : NSObject {
    int _actionCalls;
}
- (int)actionCalls;
- (void)handleMenuAction:(id)sender;
@end

@implementation FFMenuActionTarget
- (int)actionCalls {
    return _actionCalls;
}
- (void)handleMenuAction:(id)sender {
    (void)sender;
    _actionCalls++;
}
@end

@interface FFShareTouchBarDelegate : NSObject <NSSharingServicePickerTouchBarItemDelegate>
@end

@implementation FFShareTouchBarDelegate
- (NSArray *)itemsForSharingServicePickerTouchBarItem:
    (NSSharingServicePickerTouchBarItem *)pickerTouchBarItem {
    (void)pickerTouchBarItem;
    return [NSArray arrayWithObject:@"https://example.com"];
}
@end

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    (void)[NSApplication sharedApplication];

    // 1. Exact constant string values (verified against host macOS).
    check_str("ax_popover_role", NSAccessibilityPopoverRole, @"AXPopover");
    check_str("ax_switch_subrole", NSAccessibilitySwitchSubrole, @"AXSwitch");
    check_str("ax_toggle_subrole", NSAccessibilityToggleSubrole, @"AXToggle");
    check_str("menu_did_change_item_notif", NSMenuDidChangeItemNotification,
              @"NSMenuDidChangeItemNotification");
    check_str("menu_will_send_action_notif", NSMenuWillSendActionNotification,
              @"NSMenuWillSendActionNotification");
    check_str("print_job_saving_url", NSPrintJobSavingURL, @"NSJobSavingURL");

    // 2. NSMenuDidChangeItemNotification & NSMenuWillSendActionNotification delivery.
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"FirefoxTestMenu"];
    FFMenuActionTarget *target = [[FFMenuActionTarget alloc] init];
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:@"Reload"
                                                  action:@selector(handleMenuAction:)
                                           keyEquivalent:@""];
    [item setTarget:target];
    [menu addItem:item];

    __block int didChangeCount = 0;
    __block NSInteger changedIndex = -1;
    __block int willSendCount = 0;
    __block BOOL willSendItemMatch = NO;
    __block int actionCallsDuringWillSend = -1;

    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    id obsChange = [nc addObserverForName:NSMenuDidChangeItemNotification
                                   object:menu
                                    queue:nil
                               usingBlock:^(NSNotification *note) {
                                   didChangeCount++;
                                   NSNumber *idxNum =
                                       [[note userInfo] objectForKey:@"NSMenuItemIndex"];
                                   if (idxNum != nil) {
                                       changedIndex = [idxNum integerValue];
                                   }
                               }];
    id obsWillSend = [nc addObserverForName:NSMenuWillSendActionNotification
                                     object:menu
                                      queue:nil
                                 usingBlock:^(NSNotification *note) {
                                     willSendCount++;
                                     NSMenuItem *mi = [[note userInfo] objectForKey:@"MenuItem"];
                                     willSendItemMatch = (mi == item);
                                     actionCallsDuringWillSend = [target actionCalls];
                                 }];

    [menu itemChanged:item];
    check_bool("menu_did_change_fired", didChangeCount >= 1);
    check_eq_int("menu_did_change_index", (int)changedIndex, 0);

    [menu performActionForItemAtIndex:0];
    check_eq_int("menu_will_send_fired", willSendCount, 1);
    check_bool("menu_will_send_menuitem_match", willSendItemMatch == YES);
    check_eq_int("menu_will_send_before_action", actionCallsDuringWillSend, 0);
    check_eq_int("menu_action_invoked", [target actionCalls], 1);

    [nc removeObserver:obsChange];
    [nc removeObserver:obsWillSend];
    [item release];
    [target release];
    [menu release];

    // 3. NSHapticFeedbackManager & enum ABI.
    check_eq_int("haptic_pattern_generic", (int)NSHapticFeedbackPatternGeneric, 0);
    check_eq_int("haptic_pattern_alignment", (int)NSHapticFeedbackPatternAlignment, 1);
    check_eq_int("haptic_pattern_level_change", (int)NSHapticFeedbackPatternLevelChange, 2);
    check_eq_int("haptic_time_default", (int)NSHapticFeedbackPerformanceTimeDefault, 0);
    check_eq_int("haptic_time_now", (int)NSHapticFeedbackPerformanceTimeNow, 1);
    check_eq_int("haptic_time_draw_completed", (int)NSHapticFeedbackPerformanceTimeDrawCompleted,
                 2);

    id<NSHapticFeedbackPerformer> performer = [NSHapticFeedbackManager defaultPerformer];
    check_bool("haptic_default_performer_nonnull", performer != nil);
    check_bool("haptic_performer_responds",
               [performer respondsToSelector:@selector(performFeedbackPattern:performanceTime:)]);
    [performer performFeedbackPattern:NSHapticFeedbackPatternGeneric
                      performanceTime:NSHapticFeedbackPerformanceTimeDefault];
    [performer performFeedbackPattern:NSHapticFeedbackPatternAlignment
                      performanceTime:NSHapticFeedbackPerformanceTimeNow];
    [performer performFeedbackPattern:NSHapticFeedbackPatternLevelChange
                      performanceTime:NSHapticFeedbackPerformanceTimeDrawCompleted];
    check_bool("haptic_perform_no_crash", true);

    // 4. NSSharingServicePickerTouchBarItem.
    NSSharingServicePickerTouchBarItem *tbItem =
        [[NSSharingServicePickerTouchBarItem alloc] initWithIdentifier:@"org.eden.firefox.share"];
    check_bool("share_tb_alloc_nonnull", tbItem != nil);
    check_bool("share_tb_is_touchbar_item", [tbItem isKindOfClass:[NSTouchBarItem class]]);
    check_bool("share_tb_superclass_touchbar_item", [tbItem superclass] == [NSTouchBarItem class]);
    check_str("share_tb_identifier", [tbItem identifier], @"org.eden.firefox.share");
    check_bool("share_tb_default_enabled", [tbItem isEnabled] == YES);

    [tbItem setEnabled:NO];
    check_bool("share_tb_set_enabled_no", [tbItem isEnabled] == NO);
    [tbItem setEnabled:YES];
    check_bool("share_tb_set_enabled_yes", [tbItem isEnabled] == YES);

    check_str("share_tb_default_title", [tbItem buttonTitle], @"");
    [tbItem setButtonTitle:@"Share Page"];
    check_str("share_tb_custom_title", [tbItem buttonTitle], @"Share Page");
    check_bool("share_tb_default_image_nonnull", [tbItem buttonImage] != nil);

    FFShareTouchBarDelegate *del = [[FFShareTouchBarDelegate alloc] init];
    [tbItem setDelegate:del];
    check_bool("share_tb_delegate_roundtrip", [tbItem delegate] == del);
    [tbItem setDelegate:nil];
    check_bool("share_tb_delegate_cleared", [tbItem delegate] == nil);

    [del release];
    [tbItem release];

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-FIREFOX-3-PROBE-DONE\n");
    fflush(stdout);

    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
