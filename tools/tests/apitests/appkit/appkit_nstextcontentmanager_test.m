/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextContentManager wiring and transaction. */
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
        NSTextContentManager *manager = [[NSTextContentManager alloc] init];
        check(manager != nil, "init_non_nil");
        check([manager isKindOfClass:[NSTextContentManager class]], "init_class");
        check(manager.delegate == nil, "delegate_default_nil");
        check(manager.textLayoutManagers.count == 0, "managers_default_empty");
        check(manager.primaryTextLayoutManager == nil, "primary_default_nil");
        check(!manager.hasEditingTransaction, "transaction_default_no");
        check(manager.automaticallySynchronizesTextLayoutManagers,
              "auto_layout_managers_default_yes");
        check(!manager.automaticallySynchronizesToBackingStore, "auto_backing_store_default_no");
        check(manager.documentRange != nil && manager.documentRange.location != nil &&
                  manager.documentRange.endLocation != nil,
              "base_document_range_non_nil");

        NSTextLayoutManager *layout = [[NSTextLayoutManager alloc] init];
        [manager addTextLayoutManager:layout];
        check(manager.textLayoutManagers.count == 1, "add_manager_count");
        check(layout.textContentManager == manager, "add_manager_sets_content_manager");
        check(manager.primaryTextLayoutManager == nil, "add_manager_does_not_set_primary");

        [manager addTextLayoutManager:layout];
        check(manager.textLayoutManagers.count == 2, "duplicate_add_appends_host_behavior");
        manager.primaryTextLayoutManager = layout;
        check(manager.primaryTextLayoutManager == layout, "primary_set_for_member");
        check(manager.textLayoutManagers.count == 2, "primary_set_does_not_change_list");

        NSTextLayoutManager *outsider = [[NSTextLayoutManager alloc] init];
        manager.primaryTextLayoutManager = outsider;
        check(manager.primaryTextLayoutManager == nil, "primary_outside_list_resets_nil");
        check(manager.textLayoutManagers.count == 2, "primary_outside_not_added");

        manager.primaryTextLayoutManager = layout;
        [manager removeTextLayoutManager:layout];
        check(manager.textLayoutManagers.count == 0, "remove_removes_all_duplicates");
        check(manager.primaryTextLayoutManager == nil, "remove_primary_clears_primary");
        check(layout.textContentManager == nil, "remove_clears_manager_backref");

        [manager addTextLayoutManager:outsider];
        manager.primaryTextLayoutManager = outsider;
        [manager removeTextLayoutManager:outsider];
        check(manager.textLayoutManagers.count == 0 && manager.primaryTextLayoutManager == nil,
              "remove_single_clears_list_and_primary");

        __block BOOL inside = NO;
        __block BOOL innerInside = NO;
        __block BOOL stillInsideAfterNested = NO;
        [manager performEditingTransactionUsingBlock:^{
            inside = manager.hasEditingTransaction;
            [manager performEditingTransactionUsingBlock:^{
                innerInside = manager.hasEditingTransaction;
            }];
            stillInsideAfterNested = manager.hasEditingTransaction;
        }];
        check(inside && innerInside && stillInsideAfterNested, "transaction_nested_active");
        check(!manager.hasEditingTransaction, "transaction_restored_after_outer");

        manager.automaticallySynchronizesTextLayoutManagers = NO;
        manager.automaticallySynchronizesToBackingStore = YES;
        check(!manager.automaticallySynchronizesTextLayoutManagers &&
                  manager.automaticallySynchronizesToBackingStore,
              "auto_flags_settable");
        check([manager textElementsForRange:nil].count == 0, "base_elements_for_range_empty");
    }
    printf("SUMMARY appkit_nstextcontentmanager_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
