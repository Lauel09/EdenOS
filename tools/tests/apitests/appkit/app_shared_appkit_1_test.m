// SPDX-License-Identifier: MPL-2.0
//
// app_shared_appkit_1_test.m
// Differential parity test for APP-SHARED-APPKIT-1:
//   - NSWorkspace notifications & NSWorkspaceOpenConfiguration + openApplicationAtURL:configuration:completionHandler:
//   - NSAccessibility constants, NSAccessibilityActionDescription, NSAccessibilityPostNotificationWithUserInfo
//   - NSAccessibilityCustomAction & NSAccessibilityElement (including metaclass subclassing)

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, int cond) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        printf("FAIL: %s\n", name);
        g_fails++;
    }
}

static int rect_eq(NSRect a, NSRect b) {
    return fabs(a.origin.x - b.origin.x) < 0.001 && fabs(a.origin.y - b.origin.y) < 0.001 &&
           fabs(a.size.width - b.size.width) < 0.001 && fabs(a.size.height - b.size.height) < 0.001;
}

@interface TestAXElementSubclass : NSAccessibilityElement
@end

@implementation TestAXElementSubclass
@end

int main(void) {
    @autoreleasepool {
        // 1. NSWorkspace notification constants
        check("ws_notif_ax_display",
              [NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                  isEqualToString:@"NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification"]);
        check("ws_notif_active_space",
              [NSWorkspaceActiveSpaceDidChangeNotification
                  isEqualToString:@"NSWorkspaceActiveSpaceDidChangeNotification"]);
        check("ws_notif_session_active",
              [NSWorkspaceSessionDidBecomeActiveNotification
                  isEqualToString:@"NSWorkspaceSessionDidBecomeActiveNotification"]);
        check("ws_notif_session_resign",
              [NSWorkspaceSessionDidResignActiveNotification
                  isEqualToString:@"NSWorkspaceSessionDidResignActiveNotification"]);

        // 2. NSWorkspaceOpenConfiguration defaults
        NSWorkspaceOpenConfiguration *cfg = [NSWorkspaceOpenConfiguration configuration];
        check("ws_open_cfg_alloc",
              cfg != nil && [cfg isKindOfClass:[NSWorkspaceOpenConfiguration class]]);
        check("ws_open_cfg_default_activates", cfg.activates == YES);
        check("ws_open_cfg_default_hides", cfg.hides == NO);
        check("ws_open_cfg_default_hidesOthers", cfg.hidesOthers == NO);
        check("ws_open_cfg_default_addsToRecentItems", cfg.addsToRecentItems == YES);
        check("ws_open_cfg_default_promptsUserIfNeeded", cfg.promptsUserIfNeeded == YES);
        check("ws_open_cfg_default_createsNewApp", cfg.createsNewApplicationInstance == NO);
        check("ws_open_cfg_default_allowsSubstitution",
              cfg.allowsRunningApplicationSubstitution == YES);
        check("ws_open_cfg_default_arguments", cfg.arguments != nil && cfg.arguments.count == 0);
        check("ws_open_cfg_default_environment",
              cfg.environment != nil && cfg.environment.count == 0);
        check("ws_open_cfg_default_architecture", cfg.architecture == CPU_TYPE_ANY);
        check("ws_open_cfg_default_requiresUniversalLinks", cfg.requiresUniversalLinks == NO);
        check("ws_open_cfg_default_appleEvent", cfg.appleEvent == nil);

        // 3. NSWorkspaceOpenConfiguration mutation + NSCopying
        cfg.activates = NO;
        cfg.hides = YES;
        cfg.hidesOthers = YES;
        cfg.addsToRecentItems = NO;
        cfg.promptsUserIfNeeded = NO;
        cfg.createsNewApplicationInstance = YES;
        cfg.allowsRunningApplicationSubstitution = NO;
        cfg.arguments = @[ @"--mode", @"test" ];
        cfg.environment = @{@"EDEN_TEST" : @"1"};
        cfg.architecture = CPU_TYPE_ARM64;
        cfg.requiresUniversalLinks = YES;

        NSWorkspaceOpenConfiguration *copy = [cfg copy];
        check("ws_open_cfg_copy_distinct", copy != nil && copy != cfg);
        check("ws_open_cfg_copy_bools",
              copy.activates == NO && copy.hides == YES && copy.hidesOthers == YES &&
                  copy.addsToRecentItems == NO && copy.promptsUserIfNeeded == NO &&
                  copy.createsNewApplicationInstance == YES &&
                  copy.allowsRunningApplicationSubstitution == NO &&
                  copy.requiresUniversalLinks == YES);
        check("ws_open_cfg_copy_args", copy.arguments.count == 2 &&
                                           [copy.arguments[0] isEqualToString:@"--mode"] &&
                                           [copy.arguments[1] isEqualToString:@"test"]);
        check("ws_open_cfg_copy_env",
              [[copy.environment objectForKey:@"EDEN_TEST"] isEqualToString:@"1"]);
        check("ws_open_cfg_copy_arch", copy.architecture == CPU_TYPE_ARM64);

        // 4. NSWorkspace openApplicationAtURL:configuration:completionHandler:
        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        check("ws_responds_open_app_at_url",
              [ws respondsToSelector:@selector(
                                         openApplicationAtURL:configuration:completionHandler:)]);

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block BOOL handlerCalled = NO;
        __block NSRunningApplication *launchedApp = nil;
        __block NSError *launchErr = nil;
        NSURL *badURL = [NSURL fileURLWithPath:@"/nonexistent/eden-app-shared-appkit-1.app"];
        [ws openApplicationAtURL:badURL
                   configuration:[NSWorkspaceOpenConfiguration configuration]
               completionHandler:^(NSRunningApplication *app, NSError *error) {
                   handlerCalled = YES;
                   launchedApp = app;
                   launchErr = error;
                   dispatch_semaphore_signal(sem);
               }];
        long waited =
            dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check("ws_open_bad_url_completion",
              waited == 0 && handlerCalled && launchedApp == nil && launchErr != nil);

        // 5. NSAccessibility constants
        check("ax_const_announcement_key",
              [NSAccessibilityAnnouncementKey isEqualToString:@"AXAnnouncementKey"]);
        check("ax_const_announcement_notif", [NSAccessibilityAnnouncementRequestedNotification
                                                 isEqualToString:@"AXAnnouncementRequested"]);
        check("ax_const_priority_key",
              [NSAccessibilityPriorityKey isEqualToString:@"AXPriorityKey"]);
        check("ax_const_level_indicator_role",
              [NSAccessibilityLevelIndicatorRole isEqualToString:@"AXLevelIndicator"]);
        check("ax_const_marked_misspelled",
              [NSAccessibilityMarkedMisspelledTextAttribute isEqualToString:@"AXMarkedMisspelled"]);

        // 6. NSAccessibilityActionDescription
        check("ax_action_desc_press", [NSAccessibilityActionDescription(NSAccessibilityPressAction)
                                          isEqualToString:@"press"]);
        check("ax_action_desc_increment",
              [NSAccessibilityActionDescription(NSAccessibilityIncrementAction)
                  isEqualToString:@"increment"]);
        check("ax_action_desc_decrement",
              [NSAccessibilityActionDescription(NSAccessibilityDecrementAction)
                  isEqualToString:@"decrement"]);
        check("ax_action_desc_confirm",
              [NSAccessibilityActionDescription(NSAccessibilityConfirmAction)
                  isEqualToString:@"confirm"]);
        check("ax_action_desc_cancel", [NSAccessibilityActionDescription(
                                           NSAccessibilityCancelAction) isEqualToString:@"cancel"]);
        check("ax_action_desc_show_menu",
              [NSAccessibilityActionDescription(NSAccessibilityShowMenuAction)
                  isEqualToString:@"show menu"]);
        check("ax_action_desc_pick", [NSAccessibilityActionDescription(NSAccessibilityPickAction)
                                         isEqualToString:@"pick"]);
        check("ax_action_desc_raise", [NSAccessibilityActionDescription(NSAccessibilityRaiseAction)
                                          isEqualToString:@"raise"]);
        check("ax_action_desc_delete", [NSAccessibilityActionDescription(
                                           NSAccessibilityDeleteAction) isEqualToString:@"delete"]);
        check("ax_action_desc_unknown", [NSAccessibilityActionDescription(@"AXUnknownCustomAction")
                                            isEqualToString:@"AXUnknownCustomAction"]);
        check("ax_action_desc_empty", [NSAccessibilityActionDescription(@"") isEqualToString:@""]);

        // 7. NSAccessibilityCustomAction
        __block BOOL actionInvoked = NO;
        NSAccessibilityCustomAction *caHandler =
            [[NSAccessibilityCustomAction alloc] initWithName:@"Trigger"
                                                      handler:^BOOL {
                                                          actionInvoked = YES;
                                                          return YES;
                                                      }];
        check("ax_custom_action_handler_init",
              caHandler != nil && [caHandler.name isEqualToString:@"Trigger"] &&
                  caHandler.handler != nil && caHandler.target == nil &&
                  caHandler.selector == NULL);
        BOOL handlerResult = caHandler.handler ? caHandler.handler() : NO;
        check("ax_custom_action_handler_call", handlerResult == YES && actionInvoked == YES);

        NSObject *targetObj = [[NSObject alloc] init];
        NSAccessibilityCustomAction *caTarget =
            [[NSAccessibilityCustomAction alloc] initWithName:@"Inspect"
                                                       target:targetObj
                                                     selector:@selector(description)];
        check("ax_custom_action_target_init",
              caTarget != nil && [caTarget.name isEqualToString:@"Inspect"] &&
                  caTarget.handler == nil && caTarget.target == targetObj &&
                  caTarget.selector == @selector(description));

        // 8. NSAccessibilityElement + subclass metaclass
        NSAccessibilityElement *emptyEl = [[NSAccessibilityElement alloc] init];
        check("ax_elem_defaults", emptyEl != nil && emptyEl.accessibilityRole == nil &&
                                      emptyEl.accessibilityLabel == nil &&
                                      emptyEl.accessibilityParent == nil &&
                                      emptyEl.accessibilityChildren == nil &&
                                      rect_eq(emptyEl.accessibilityFrame, NSZeroRect) &&
                                      rect_eq(emptyEl.accessibilityFrameInParentSpace, NSZeroRect));

        NSAccessibilityElement *parentEl = [[NSAccessibilityElement alloc] init];
        parentEl.accessibilityFrame = NSMakeRect(100, 200, 300, 400);
        NSAccessibilityElement *childEl =
            [NSAccessibilityElement accessibilityElementWithRole:NSAccessibilityButtonRole
                                                           frame:NSMakeRect(10, 20, 30, 40)
                                                           label:@"Click"
                                                          parent:parentEl];
        check("ax_elem_factory",
              childEl != nil &&
                  [childEl.accessibilityRole isEqualToString:NSAccessibilityButtonRole] &&
                  [childEl.accessibilityLabel isEqualToString:@"Click"] &&
                  childEl.accessibilityParent == parentEl &&
                  rect_eq(childEl.accessibilityFrame, NSMakeRect(10, 20, 30, 40)) &&
                  rect_eq(childEl.accessibilityFrameInParentSpace, NSZeroRect));

        [parentEl accessibilityAddChildElement:childEl];
        check("ax_elem_add_child", parentEl.accessibilityChildren.count == 1 &&
                                       parentEl.accessibilityChildren[0] == childEl &&
                                       childEl.accessibilityParent == parentEl);

        childEl.accessibilityFrameInParentSpace = NSMakeRect(5, 6, 7, 8);
        check("ax_elem_frame_in_parent_space",
              rect_eq(childEl.accessibilityFrameInParentSpace, NSMakeRect(5, 6, 7, 8)) &&
                  rect_eq(childEl.accessibilityFrame, NSMakeRect(105, 206, 7, 8)));

        NSAccessibilityElement *orphanEl = [[NSAccessibilityElement alloc] init];
        orphanEl.accessibilityFrameInParentSpace = NSMakeRect(1, 2, 3, 4);
        check("ax_elem_orphan_frame_in_parent_space",
              rect_eq(orphanEl.accessibilityFrame, NSZeroRect));

        NSAccessibilityElement *parent2 = [[NSAccessibilityElement alloc] init];
        parent2.accessibilityFrame = NSMakeRect(50, 60, 200, 200);
        [parent2 accessibilityAddChildElement:orphanEl];
        check("ax_elem_adopted_frame_in_parent_space",
              rect_eq(orphanEl.accessibilityFrame, NSMakeRect(51, 62, 3, 4)));

        TestAXElementSubclass *subEl = [[TestAXElementSubclass alloc] init];
        subEl.accessibilityRole = NSAccessibilityLevelIndicatorRole;
        check("ax_elem_subclass_metaclass",
              subEl != nil && [subEl isKindOfClass:[NSAccessibilityElement class]] &&
                  [subEl.accessibilityRole isEqualToString:@"AXLevelIndicator"]);

        // 9. NSAccessibilityPostNotificationWithUserInfo
        NSAccessibilityPostNotificationWithUserInfo(
            childEl, NSAccessibilityAnnouncementRequestedNotification,
            @{NSAccessibilityAnnouncementKey : @"Ready",
              NSAccessibilityPriorityKey : @(10)});
        NSAccessibilityPostNotificationWithUserInfo(childEl,
                                                    NSAccessibilityValueChangedNotification, nil);
        check("ax_post_notification_user_info", 1);
    }

    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-APPKIT-1-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
