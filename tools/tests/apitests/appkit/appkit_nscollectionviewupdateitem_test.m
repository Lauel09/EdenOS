/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSCollectionViewUpdateItem path storage and copy. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_COLLECTION_VIEW_UPDATE_ITEM_H
@interface NSCollectionViewUpdateItem (OracleInitializer)
- (instancetype)initWithOldIndexPath:(nullable NSIndexPath *)oldIndexPath
                        newIndexPath:(nullable NSIndexPath *)newIndexPath;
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
        NSIndexPath *a = [NSIndexPath indexPathForItem:0 inSection:0];
        NSIndexPath *a2 = [NSIndexPath indexPathForItem:0 inSection:0];
        NSIndexPath *b = [NSIndexPath indexPathForItem:1 inSection:0];
        NSCollectionViewUpdateItem *oldOnly =
            [[NSCollectionViewUpdateItem alloc] initWithOldIndexPath:a newIndexPath:nil];
        NSCollectionViewUpdateItem *newOnly =
            [[NSCollectionViewUpdateItem alloc] initWithOldIndexPath:nil newIndexPath:b];
        NSCollectionViewUpdateItem *diff =
            [[NSCollectionViewUpdateItem alloc] initWithOldIndexPath:a newIndexPath:b];
        NSCollectionViewUpdateItem *equal =
            [[NSCollectionViewUpdateItem alloc] initWithOldIndexPath:a newIndexPath:a2];
        NSCollectionViewUpdateItem *none =
            [[NSCollectionViewUpdateItem alloc] initWithOldIndexPath:nil newIndexPath:nil];

        check(oldOnly.indexPathBeforeUpdate == a, "old_before_identity");
        check(oldOnly.indexPathAfterUpdate == nil, "old_after_nil");
        check(oldOnly.updateAction == NSCollectionUpdateActionMove, "old_action_move");
        check(newOnly.indexPathBeforeUpdate == nil, "new_before_nil");
        check(newOnly.indexPathAfterUpdate == b, "new_after_identity");
        check(newOnly.updateAction == NSCollectionUpdateActionMove, "new_action_move");
        check(diff.indexPathBeforeUpdate == a, "diff_before_identity");
        check(diff.indexPathAfterUpdate == b, "diff_after_identity");
        check(diff.updateAction == NSCollectionUpdateActionMove, "diff_action_move");
        check(equal.indexPathBeforeUpdate == a, "equal_before_identity");
        check(equal.indexPathAfterUpdate == a2, "equal_after_identity");
        check(equal.updateAction == NSCollectionUpdateActionMove, "equal_action_move");
        check(none.indexPathBeforeUpdate == nil, "none_before_nil");
        check(none.indexPathAfterUpdate == nil, "none_after_nil");
        check(none.updateAction == NSCollectionUpdateActionMove, "none_action_move");

        NSCollectionViewUpdateItem *copyOld = [oldOnly copy];
        check(copyOld != oldOnly, "copy_old_new_instance");
        check(copyOld.indexPathBeforeUpdate == a && copyOld.indexPathAfterUpdate == nil,
              "copy_old_paths_shared");
        check(copyOld.updateAction == NSCollectionUpdateActionMove, "copy_old_action");

        NSCollectionViewUpdateItem *copyDiff = [diff copy];
        check(copyDiff != diff, "copy_diff_new_instance");
        check(copyDiff.indexPathBeforeUpdate == a && copyDiff.indexPathAfterUpdate == b,
              "copy_diff_paths_shared");
        check(copyDiff.updateAction == NSCollectionUpdateActionMove, "copy_diff_action");

        check(NSCollectionUpdateActionInsert == 0, "enum_insert");
        check(NSCollectionUpdateActionDelete == 1, "enum_delete");
        check(NSCollectionUpdateActionReload == 2, "enum_reload");
        check(NSCollectionUpdateActionMove == 3, "enum_move");
        check(NSCollectionUpdateActionNone == 4, "enum_none");
    }
    printf("SUMMARY appkit_nscollectionviewupdateitem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
