/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextLayoutManager wiring and viewport. */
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
        NSTextLayoutManager *manager = [[NSTextLayoutManager alloc] init];
        check(manager != nil, "init_non_nil");
        check([manager isKindOfClass:[NSTextLayoutManager class]], "init_class");
        check(manager.usesFontLeading, "font_leading_default_yes");
        check(!manager.usesHyphenation, "hyphenation_default_no");
        check(!manager.limitsLayoutForSuspiciousContents, "limits_default_no");
        check(manager.textSelections == nil, "selections_default_nil");
        check(manager.textContentManager == nil, "content_manager_default_nil");
        check(manager.textContainer == nil, "text_container_default_nil");
        check(CGRectEqualToRect(manager.usageBoundsForTextContainer, CGRectZero),
              "usage_bounds_zero_default");
        check(manager.delegate == nil, "delegate_default_nil");
        check(manager.layoutQueue == nil, "layout_queue_default_nil");
        check(manager.documentRange != nil, "document_range_fallback_non_nil");
        check(manager.documentRange.isEmpty, "document_range_fallback_empty");
        NSTextSelectionNavigation *defaultNavigation = manager.textSelectionNavigation;
        check(defaultNavigation != nil, "selection_navigation_non_nil");
        check(manager.textSelectionNavigation == defaultNavigation, "selection_navigation_cached");
        check(defaultNavigation.textSelectionDataSource == manager,
              "selection_navigation_data_source");
        check([manager conformsToProtocol:@protocol(NSTextSelectionDataSource)],
              "conforms_selection_data_source");

        manager.usesHyphenation = YES;
        manager.limitsLayoutForSuspiciousContents = YES;
        check(manager.usesHyphenation && manager.limitsLayoutForSuspiciousContents,
              "flags_settable");

        NSTextContainer *container =
            [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(100, 100)];
        manager.textContainer = container;
        check(manager.textContainer == container, "text_container_set");
        check(container.textLayoutManager == manager, "container_text_layout_manager_set");

        manager.textSelections = @[ [NSObject new] ];
        check(manager.textSelections.count == 1, "text_selections_set");

        NSTextViewportLayoutController *viewport = manager.textViewportLayoutController;
        check(viewport != nil, "viewport_created_with_container");
        check(manager.textViewportLayoutController == viewport, "viewport_cached");
        check(viewport.textLayoutManager == manager, "viewport_points_to_manager");
        NSTextContainer *otherContainer =
            [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200, 200)];
        manager.textContainer = otherContainer;
        check(container.textLayoutManager == nil, "old_container_text_layout_manager_cleared");
        check(otherContainer.textLayoutManager == manager, "new_container_text_layout_manager_set");
        NSTextViewportLayoutController *changedViewport = manager.textViewportLayoutController;
        check(changedViewport != nil && changedViewport != viewport &&
                  changedViewport.textLayoutManager == manager,
              "viewport_recreated_on_container_change");

        NSTextContentStorage *storage = [[NSTextContentStorage alloc] init];
        storage.attributedString = [[NSAttributedString alloc] initWithString:@"hello"];
        [storage addTextLayoutManager:manager];
        check(manager.textContentManager == storage, "content_manager_wired");
        check([storage offsetFromLocation:storage.documentRange.location
                               toLocation:manager.documentRange.endLocation] == 5,
              "document_range_from_storage");
        check(storage.textLayoutManagers.count == 1 &&
                  storage.textLayoutManagers.firstObject == manager,
              "storage_lists_manager");

        NSTextContentStorage *replacement = [[NSTextContentStorage alloc] init];
        replacement.attributedString = [[NSAttributedString alloc] initWithString:@"world!"];
        [manager replaceTextContentManager:replacement];
        check(manager.textContentManager == replacement, "replace_content_manager_wired");
        check(storage.textLayoutManagers.count == 0, "replace_removes_from_old");
        check(replacement.textLayoutManagers.count == 1, "replace_adds_to_new");
        check([replacement offsetFromLocation:replacement.documentRange.location
                                   toLocation:manager.documentRange.endLocation] == 6,
              "replace_document_range_updated");
        [manager replaceTextContentManager:replacement];
        check(replacement.textLayoutManagers.count == 1, "replace_same_no_duplicate");

        NSTextStorage *ts = [[NSTextStorage alloc] initWithString:@"world!"];
        replacement.textStorage = ts;
        NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 200, 100)
                                             textContainer:otherContainer];
        check(tv.textLayoutManager == manager, "textview_text_layout_manager_wired");
        check(tv.textContentStorage == replacement, "textview_text_content_storage_wired");
        check(tv.textStorage == ts, "textview_text_storage_wired");
        check([tv.string isEqualToString:@"world!"], "textview_string_from_tk2_storage");

        NSTextSelectionNavigation *custom =
            [[NSTextSelectionNavigation alloc] initWithDataSource:nil];
        manager.textSelectionNavigation = custom;
        check(manager.textSelectionNavigation == custom, "selection_navigation_settable");

        NSOperationQueue *queue = [[NSOperationQueue alloc] init];
        manager.layoutQueue = queue;
        check(manager.layoutQueue == queue, "layout_queue_settable");
    }
    printf("SUMMARY appkit_nstextlayoutmanager_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
