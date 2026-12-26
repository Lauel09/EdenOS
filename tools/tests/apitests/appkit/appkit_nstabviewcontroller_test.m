/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTabViewController tab item management. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSTabViewController *controller = [[NSTabViewController alloc] init];
        check(controller != nil, "init_non_nil");
        check(controller.tabStyle == NSTabViewControllerTabStyleSegmentedControlOnTop,
              "style_default_segmented_top");
        check(controller.selectedTabViewItemIndex == -1, "selected_index_default_minus_one");
        check(controller.tabViewItems.count == 0, "items_default_empty");
        check(controller.childViewControllers.count == 0, "children_default_empty");

        NSViewController *vc1 = [[NSViewController alloc] init];
        NSViewController *vc2 = [[NSViewController alloc] init];
        NSTabViewItem *item1 = [NSTabViewItem tabViewItemWithViewController:vc1];
        NSTabViewItem *item2 = [NSTabViewItem tabViewItemWithViewController:vc2];
        check(item1.viewController == vc1, "factory_sets_view_controller_1");
        check(item2.viewController == vc2, "factory_sets_view_controller_2");

        [controller addTabViewItem:item1];
        check(controller.selectedTabViewItemIndex == 0, "first_add_selects_zero");
        check(controller.tabViewItems.count == 1, "first_add_item_count");
        check(controller.childViewControllers.count == 1, "first_add_child_count");
        [controller addTabViewItem:item2];
        check(controller.selectedTabViewItemIndex == 0, "second_add_keeps_selection");
        check(controller.tabViewItems.count == 2, "second_add_item_count");
        check(controller.childViewControllers.count == 2, "second_add_child_count");
        check([controller tabViewItemForViewController:vc1] == item1, "item_for_view_controller_1");
        check([controller tabViewItemForViewController:vc2] == item2, "item_for_view_controller_2");
        check([controller tabViewItemForViewController:[[NSViewController alloc] init]] == nil,
              "item_for_unknown_view_controller_nil");

        controller.selectedTabViewItemIndex = 1;
        check(controller.selectedTabViewItemIndex == 1, "select_one");
        controller.selectedTabViewItemIndex = -1;
        check(controller.selectedTabViewItemIndex == -1, "select_minus_one");
        controller.selectedTabViewItemIndex = 0;
        check(controller.selectedTabViewItemIndex == 0, "select_zero");
        controller.selectedTabViewItemIndex = 1;
        NSException *rangeException = nil;
        @try {
            controller.selectedTabViewItemIndex = 2;
        } @catch (NSException *exception) {
            rangeException = exception;
        }
        check([rangeException.name isEqualToString:NSInternalInconsistencyException],
              "select_two_raises");
        check([rangeException.reason rangeOfString:@"outside of the valid bounds"].location !=
                  NSNotFound,
              "select_two_reason");
        check(controller.selectedTabViewItemIndex == 1, "failed_select_keeps_index");
        NSException *negativeException = nil;
        @try {
            controller.selectedTabViewItemIndex = -2;
        } @catch (NSException *exception) {
            negativeException = exception;
        }
        check([negativeException.name isEqualToString:NSInternalInconsistencyException],
              "select_minus_two_raises");

        controller.tabStyle = NSTabViewControllerTabStyleToolbar;
        check(controller.tabStyle == NSTabViewControllerTabStyleToolbar, "style_set_toolbar");

        [controller removeTabViewItem:item1];
        check(controller.selectedTabViewItemIndex == 0, "remove_first_keeps_remaining_selected");
        check(controller.tabViewItems.count == 1, "remove_first_item_count");
        check(controller.childViewControllers.count == 1, "remove_first_child_count");
        [controller removeTabViewItem:item2];
        check(controller.selectedTabViewItemIndex == -1, "remove_last_selection_minus_one");
        check(controller.tabViewItems.count == 0, "remove_last_item_count");
        check(controller.childViewControllers.count == 0, "remove_last_child_count");

        controller.tabViewItems = @[ item1, item2 ];
        check(controller.selectedTabViewItemIndex == 0, "set_items_selects_zero");
        check(controller.tabViewItems.count == 2, "set_items_count");
        check(controller.childViewControllers.count == 2, "set_items_child_count");
        [controller insertTabViewItem:item1 atIndex:0];
        check(controller.tabViewItems.count == 2, "duplicate_insert_does_not_grow");

        NSException *badIndex = nil;
        @try {
            [controller insertTabViewItem:item1 atIndex:99];
        } @catch (NSException *exception) {
            badIndex = exception;
        }
        check([badIndex.name isEqualToString:NSInternalInconsistencyException],
              "insert_out_of_range_raises");
        check([badIndex.reason rangeOfString:@"Invalid parameter not satisfying"].location !=
                  NSNotFound,
              "insert_out_of_range_reason");
        NSException *nilItem = nil;
        @try {
            [controller addTabViewItem:nil];
        } @catch (NSException *exception) {
            nilItem = exception;
        }
        check([nilItem.name isEqualToString:NSInternalInconsistencyException], "add_nil_raises");
        check([nilItem.reason rangeOfString:@"tabViewItem != nil"].location != NSNotFound,
              "add_nil_reason");
        NSTabViewItem *noVC = [[NSTabViewItem alloc] initWithIdentifier:@"none"];
        NSException *missingVC = nil;
        @try {
            [controller addTabViewItem:noVC];
        } @catch (NSException *exception) {
            missingVC = exception;
        }
        check([missingVC.name isEqualToString:NSInternalInconsistencyException],
              "add_missing_view_controller_raises");
        check([missingVC.reason rangeOfString:@"viewController"].location != NSNotFound,
              "add_missing_view_controller_reason");

        NSTabViewItem *other =
            [NSTabViewItem tabViewItemWithViewController:[[NSViewController alloc] init]];
        NSException *notMember = nil;
        @try {
            [controller removeTabViewItem:other];
        } @catch (NSException *exception) {
            notMember = exception;
        }
        check([notMember.name isEqualToString:NSInternalInconsistencyException],
              "remove_nonmember_raises");
        NSException *removeNil = nil;
        @try {
            [controller removeTabViewItem:nil];
        } @catch (NSException *exception) {
            removeNil = exception;
        }
        check([removeNil.name isEqualToString:NSInternalInconsistencyException],
              "remove_nil_raises");
        check([removeNil.reason rangeOfString:@"tabViewItem != nil"].location != NSNotFound,
              "remove_nil_reason");

        NSTabViewController *empty = [[NSTabViewController alloc] init];
        NSException *emptySelect = nil;
        @try {
            empty.selectedTabViewItemIndex = 0;
        } @catch (NSException *exception) {
            emptySelect = exception;
        }
        check([emptySelect.name isEqualToString:NSInternalInconsistencyException],
              "empty_select_zero_raises");
        empty.selectedTabViewItemIndex = -1;
        check(empty.selectedTabViewItemIndex == -1, "empty_select_minus_one_ok");
    }
    printf("SUMMARY appkit_nstabviewcontroller_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
