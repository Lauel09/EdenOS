/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSPageController navigation model. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_PAGE_CONTROLLER_H
@interface NSPageController (OraclePrivate)
@property (copy) NSString *currentIdentifier;
- (void)navigateForwardToObject:(id)object;
- (void)removeForwardNavigableObjects;
@end
#endif

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSPageController *controller = [[NSPageController alloc] init];
        check(controller != nil, "init_non_nil");
        check(controller.transitionStyle == NSPageControllerTransitionStyleStackHistory,
              "style_default_stack_history");
        check(controller.selectedIndex == 0, "selected_index_default_zero");
        check(controller.arrangedObjects.count == 0, "arranged_objects_default_empty");
        check(controller.selectedViewController == nil, "selected_view_controller_default_nil");
        check(controller.currentIdentifier == nil, "current_identifier_default_nil");

        id delegate = [[NSObject alloc] init];
        controller.delegate = (id)delegate;
        check(controller.delegate == delegate, "delegate_stored");

        controller.arrangedObjects = @[ @"a", @"b", @"c" ];
        check(controller.arrangedObjects.count == 3, "arranged_objects_stored");
        controller.selectedIndex = 2;
        check(controller.selectedIndex == 2, "selected_index_set_two");
        [controller navigateForward:nil];
        check(controller.selectedIndex == 2, "forward_clamps_at_end");
        [controller navigateBack:nil];
        check(controller.selectedIndex == 1, "back_steps_to_one");

        [controller navigateForwardToObject:@"d"];
        check(controller.selectedIndex == 2, "forward_object_selects_new");
        check(controller.arrangedObjects.count == 3, "forward_object_replaces_forward");
        check([controller.arrangedObjects.lastObject isEqual:@"d"], "forward_object_appends_new");
        controller.selectedIndex = 1;
        [controller removeForwardNavigableObjects];
        check(controller.selectedIndex == 1, "remove_forward_keeps_selection");
        check(controller.arrangedObjects.count == 2, "remove_forward_truncates");
        check([controller.arrangedObjects.lastObject isEqual:@"b"], "remove_forward_keeps_current");

        controller.currentIdentifier = @"page-id";
        check([controller.currentIdentifier isEqualToString:@"page-id"],
              "current_identifier_stored");
        controller.transitionStyle = NSPageControllerTransitionStyleHorizontalStrip;
        check(controller.transitionStyle == NSPageControllerTransitionStyleHorizontalStrip,
              "style_set_horizontal");

        NSException *forwardException = nil;
        @try {
            controller.selectedIndex = 5;
        } @catch (NSException *exception) {
            forwardException = exception;
        }
        check([forwardException.name isEqualToString:NSInternalInconsistencyException],
              "out_of_range_raises");
        check([forwardException.reason isEqualToString:@"index out of range"],
              "out_of_range_reason");
        check(controller.selectedIndex == 1, "out_of_range_keeps_selection");

        NSPageController *empty = [[NSPageController alloc] init];
        check(empty.selectedIndex == 0, "empty_selected_zero");
        empty.selectedIndex = 0;
        check(empty.selectedIndex == 0, "empty_accepts_zero");
        NSException *emptyException = nil;
        @try {
            empty.selectedIndex = 1;
        } @catch (NSException *exception) {
            emptyException = exception;
        }
        check([emptyException.name isEqualToString:NSInternalInconsistencyException],
              "empty_one_raises");
        [controller completeTransition];
        check(1, "complete_transition_no_throw");
    }
    printf("SUMMARY appkit_nspagecontroller_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
