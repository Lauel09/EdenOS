/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSAccessibilityElement stored attributes. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSAccessibilityElement *element = [[NSAccessibilityElement alloc] init];
        check(element.isAccessibilityElement, "default_is_accessibility_element");
        check(element.accessibilityRole == nil, "default_role_nil");
        check(element.accessibilityLabel == nil, "default_label_nil");
        check(CGRectEqualToRect(element.accessibilityFrame, CGRectZero), "default_frame_zero");
        check(CGRectEqualToRect(element.accessibilityFrameInParentSpace, CGRectZero),
              "default_parent_space_frame_zero");
        check(element.accessibilityChildren == nil, "default_children_nil");
        check(element.accessibilityValue == nil, "default_value_nil");
        check(element.accessibilityIdentifier == nil, "default_id_nil");
        check(!element.isAccessibilityEnabled, "default_enabled_no");
        check(!element.isAccessibilityFocused, "default_focused_no");

        NSAccessibilityElement *parent =
            [NSAccessibilityElement accessibilityElementWithRole:@"AXGroup"
                                                           frame:CGRectMake(100, 100, 50, 50)
                                                           label:@"p"
                                                          parent:nil];
        NSAccessibilityElement *child =
            [NSAccessibilityElement accessibilityElementWithRole:@"AXButton"
                                                           frame:CGRectMake(1, 2, 3, 4)
                                                           label:@"OK"
                                                          parent:parent];
        check([child.accessibilityRole isEqualToString:@"AXButton"], "factory_role");
        check([child.accessibilityLabel isEqualToString:@"OK"], "factory_label");
        check(CGRectEqualToRect(child.accessibilityFrame, CGRectMake(1, 2, 3, 4)), "factory_frame");
        check(child.isAccessibilityElement, "factory_is_element");
        check(child.accessibilityParent == parent, "factory_parent_link");
        check(parent.accessibilityChildren == nil, "factory_no_auto_child");

        NSMutableString *role = [NSMutableString stringWithString:@"AXRow"];
        parent.accessibilityRole = role;
        [role appendString:@"X"];
        check([parent.accessibilityRole isEqualToString:@"AXRow"], "role_copied");

        [parent accessibilityAddChildElement:child];
        check(parent.accessibilityChildren.count == 1 && parent.accessibilityChildren[0] == child,
              "child_appended");
        [parent accessibilityAddChildElement:child];
        check(parent.accessibilityChildren.count == 1, "duplicate_child_deduped");
        NSAccessibilityElement *child2 = [[NSAccessibilityElement alloc] init];
        [parent accessibilityAddChildElement:child2];
        check(parent.accessibilityChildren.count == 2 && child2.accessibilityParent == parent,
              "second_child_appended_reparented");

        NSMutableArray *external = [NSMutableArray arrayWithObject:child];
        parent.accessibilityChildren = external;
        check(parent.accessibilityChildren == external, "children_setter_same_pointer");
        [external addObject:child2];
        check(parent.accessibilityChildren.count == 2, "children_external_mutation_visible");
        parent.accessibilityChildren = @[];
        check(parent.accessibilityChildren != nil && parent.accessibilityChildren.count == 0,
              "empty_children_set_not_nil");
        parent.accessibilityChildren = nil;
        check(parent.accessibilityChildren == nil, "nil_children_set");

        child.accessibilityValue = @(42);
        check([child.accessibilityValue isEqual:@(42)], "value_set");
        child.accessibilityIdentifier = @"btn.ok";
        check([child.accessibilityIdentifier isEqualToString:@"btn.ok"], "identifier_set");
        child.accessibilityFrameInParentSpace = CGRectMake(5, 6, 7, 8);
        check(CGRectEqualToRect(child.accessibilityFrameInParentSpace, CGRectMake(5, 6, 7, 8)),
              "parent_space_set");
        check(CGRectEqualToRect(child.accessibilityFrame, CGRectMake(105, 106, 7, 8)),
              "frame_computed_from_parent");
        child.accessibilityFrame = CGRectMake(10, 20, 30, 40);
        check(CGRectEqualToRect(child.accessibilityFrame, CGRectMake(105, 106, 7, 8)),
              "direct_frame_kept_parent_space_priority");
        child.accessibilityElement = NO;
        child.accessibilityEnabled = YES;
        child.accessibilityFocused = YES;
        check(!child.isAccessibilityElement && child.isAccessibilityEnabled &&
                  child.isAccessibilityFocused,
              "element_enabled_focused_set");

        NSAccessibilityElement *other = [[NSAccessibilityElement alloc] init];
        check(![element isEqual:other], "identity_equality_default");
        check(other.accessibilityIdentifier == nil, "other_independent");
    }
    check(appkit_type_encoding_matches([NSAccessibilityElement class], "NSAccessibilityElement"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsaccessibilityelement_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
