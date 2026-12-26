/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTreeNode children, parent links and index paths. */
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
        NSTreeNode *root = [NSTreeNode treeNodeWithRepresentedObject:@"root"];
        check([root.representedObject isEqualToString:@"root"], "represented_object_stored");
        check(root.isLeaf && root.parentNode == nil && root.childNodes.count == 0,
              "root_default_state");
        check(root.indexPath.length == 0, "root_index_path_empty");

        NSTreeNode *a = [NSTreeNode treeNodeWithRepresentedObject:@"a"];
        NSTreeNode *b = [NSTreeNode treeNodeWithRepresentedObject:@"b"];
        [root.mutableChildNodes addObject:a];
        [root.mutableChildNodes addObject:b];
        check(root.childNodes.count == 2 && !root.isLeaf, "children_added");
        check(a.parentNode == root && b.parentNode == root, "children_parent_links_set");
        check(root.mutableChildNodes == root.mutableChildNodes, "mutable_proxy_reused");

        NSTreeNode *a0 = [NSTreeNode treeNodeWithRepresentedObject:@"a0"];
        [a.mutableChildNodes addObject:a0];
        check(a0.parentNode == a, "grandchild_parent_link_set");

        NSIndexPath *path = a0.indexPath;
        check(path.length == 2 && [path indexAtPosition:0] == 0 && [path indexAtPosition:1] == 0,
              "grandchild_index_path");
        NSIndexPath *pathB = b.indexPath;
        check(pathB.length == 1 && [pathB indexAtPosition:0] == 1, "child_index_path");
        check([root descendantNodeAtIndexPath:path] == a0, "descendant_round_trip_grandchild");
        check([root descendantNodeAtIndexPath:pathB] == b, "descendant_round_trip_child");
        NSIndexPath *bad = [[NSIndexPath indexPathWithIndex:9] indexPathByAddingIndex:9];
        check([root descendantNodeAtIndexPath:bad] == nil, "out_of_range_descendant_nil");
        check([root descendantNodeAtIndexPath:[[NSIndexPath alloc] init]] == nil,
              "empty_index_path_nil");

        NSTreeNode *inserted = [NSTreeNode treeNodeWithRepresentedObject:@"inserted"];
        [root.mutableChildNodes insertObject:inserted atIndex:1];
        check(root.childNodes.count == 3 && inserted.parentNode == root,
              "insert_grows_and_sets_parent");
        check([inserted.indexPath indexAtPosition:0] == 1 && [b.indexPath indexAtPosition:0] == 2,
              "insert_shifts_following_children");

        NSTreeNode *replacement = [NSTreeNode treeNodeWithRepresentedObject:@"replacement"];
        [root.mutableChildNodes replaceObjectAtIndex:2 withObject:replacement];
        check(b.parentNode == nil && replacement.parentNode == root,
              "replace_updates_parent_links");
        check([replacement.representedObject isEqualToString:@"replacement"],
              "replace_stores_new_child");

        [root.mutableChildNodes removeObjectAtIndex:0];
        check(a.parentNode == nil && root.childNodes.count == 2, "remove_clears_parent");

        NSTreeNode *sortRoot = [NSTreeNode treeNodeWithRepresentedObject:@"sort-root"];
        NSTreeNode *sortC = [NSTreeNode treeNodeWithRepresentedObject:@"c"];
        NSTreeNode *sortA = [NSTreeNode treeNodeWithRepresentedObject:@"a"];
        [sortC.mutableChildNodes addObject:[NSTreeNode treeNodeWithRepresentedObject:@"z"]];
        [sortC.mutableChildNodes addObject:[NSTreeNode treeNodeWithRepresentedObject:@"b"]];
        [sortRoot.mutableChildNodes addObject:sortC];
        [sortRoot.mutableChildNodes addObject:sortA];
        NSSortDescriptor *descriptor = [NSSortDescriptor sortDescriptorWithKey:@"description"
                                                                     ascending:YES];
        [sortRoot sortWithSortDescriptors:@[ descriptor ] recursively:YES];
        NSTreeNode *sortedFirst = sortRoot.childNodes[0];
        NSTreeNode *sortedSecond = sortRoot.childNodes[1];
        check([sortedFirst.representedObject isEqualToString:@"a"] &&
                  [sortedSecond.representedObject isEqualToString:@"c"],
              "sort_reorders_children");
        NSTreeNode *sortedChildFirst = sortC.childNodes[0];
        NSTreeNode *sortedChildSecond = sortC.childNodes[1];
        check([sortedChildFirst.representedObject isEqualToString:@"b"] &&
                  [sortedChildSecond.representedObject isEqualToString:@"z"],
              "sort_recursively_reorders_descendants");
    }
    printf("SUMMARY appkit_nstreenode_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
