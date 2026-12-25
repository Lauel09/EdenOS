/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSToolbarItem defaults, setters, copy and identifiers. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        check(NSToolbarItemVisibilityPriorityStandard == 0 &&
                  NSToolbarItemVisibilityPriorityLow == -1000 &&
                  NSToolbarItemVisibilityPriorityHigh == 1000 &&
                  NSToolbarItemVisibilityPriorityUser == 2000,
              "visibility_priority_constants");
        check([NSToolbarSeparatorItemIdentifier isEqualToString:@"NSToolbarSeparatorItem"] &&
                  [NSToolbarSpaceItemIdentifier isEqualToString:@"NSToolbarSpaceItem"] &&
                  [NSToolbarFlexibleSpaceItemIdentifier
                      isEqualToString:@"NSToolbarFlexibleSpaceItem"] &&
                  [NSToolbarShowColorsItemIdentifier isEqualToString:@"NSToolbarShowColorsItem"] &&
                  [NSToolbarShowFontsItemIdentifier isEqualToString:@"NSToolbarShowFontsItem"] &&
                  [NSToolbarCustomizeToolbarItemIdentifier
                      isEqualToString:@"NSToolbarCustomizeToolbarItem"] &&
                  [NSToolbarPrintItemIdentifier isEqualToString:@"NSToolbarPrintItem"],
              "standard_identifier_constants");

        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:@"save"];
        check(item != nil, "init_non_nil");
        check([item class] == [NSToolbarItem class], "init_class");
        check([item.itemIdentifier isEqualToString:@"save"], "default_item_identifier");
        check(item.toolbar == nil, "default_toolbar_nil");
        check(item.view == nil, "default_view_nil");
        check([item.label isEqualToString:@""], "default_label_empty");
        check([item.paletteLabel isEqualToString:@""], "default_palette_label_empty");
        check(item.toolTip == nil, "default_tooltip_nil");
        check(item.tag == -1, "default_tag_minus_one");
        check(item.isEnabled == YES, "default_enabled_yes");
        check(item.autovalidates == YES, "default_autovalidates_yes");
        check(item.allowsDuplicatesInToolbar == NO, "default_allows_duplicates_no");
        check(item.isNavigational == NO, "default_navigational_no");
        check(item.isBordered == NO, "default_bordered_no");
        check(item.visibilityPriority == NSToolbarItemVisibilityPriorityStandard,
              "default_visibility_priority");
        check(item.minSize.width == 32.0 && item.minSize.height == 32.0, "default_min_size");
        check(item.maxSize.width == 32.0 && item.maxSize.height == 32.0, "default_max_size");
        check(item.image != nil, "default_image_non_nil");
        check(item.image.size.width == 1.0 && item.image.size.height == 1.0, "default_image_size");
        check(item.target == nil, "default_target_nil");
        check(item.action == NULL, "default_action_null");
        check([item.title isEqualToString:@""], "default_title_empty");
        check(item.possibleLabels != nil && item.possibleLabels.count == 0,
              "default_possible_labels_empty");

        NSToolbarItem *second = [[NSToolbarItem alloc] initWithItemIdentifier:@"other"];
        check(second.image == item.image, "default_image_shared");
        NSToolbarItem *nilIdentifier = [[NSToolbarItem alloc] initWithItemIdentifier:nil];
        check(nilIdentifier != nil && nilIdentifier.itemIdentifier == nil, "nil_identifier_stored");
        NSToolbarItem *emptyIdentifier = [[NSToolbarItem alloc] initWithItemIdentifier:@""];
        check(emptyIdentifier != nil && [emptyIdentifier.itemIdentifier isEqualToString:@""],
              "empty_identifier_stored");

        NSArray *standardIdentifiers = @[
            NSToolbarSeparatorItemIdentifier,
            NSToolbarSpaceItemIdentifier,
            NSToolbarFlexibleSpaceItemIdentifier,
            NSToolbarShowColorsItemIdentifier,
            NSToolbarShowFontsItemIdentifier,
            NSToolbarCustomizeToolbarItemIdentifier,
            NSToolbarPrintItemIdentifier,
        ];
        for (NSString *identifier in standardIdentifiers) {
            NSToolbarItem *standard = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
            check(
                standard != nil && [standard.itemIdentifier isEqualToString:identifier] &&
                    [standard.label isEqualToString:@""] &&
                    [standard.paletteLabel isEqualToString:@""] && standard.isEnabled == YES &&
                    standard.minSize.width == 32.0 && standard.minSize.height == 32.0 &&
                    standard.maxSize.width == 32.0 && standard.maxSize.height == 32.0 &&
                    standard.action == NULL && standard.target == nil && standard.image != nil,
                [identifier isEqualToString:NSToolbarSeparatorItemIdentifier]
                    ? "standard_separator_defaults"
                    : ([identifier isEqualToString:NSToolbarSpaceItemIdentifier]
                           ? "standard_space_defaults"
                           : ([identifier isEqualToString:NSToolbarFlexibleSpaceItemIdentifier]
                                  ? "standard_flexible_space_defaults"
                                  : ([identifier isEqualToString:NSToolbarShowColorsItemIdentifier]
                                         ? "standard_colors_defaults"
                                         : ([identifier
                                                isEqualToString:NSToolbarShowFontsItemIdentifier]
                                                ? "standard_fonts_defaults"
                                                : ([identifier
                                                       isEqualToString:
                                                           NSToolbarCustomizeToolbarItemIdentifier]
                                                       ? "standard_customize_defaults"
                                                       : "standard_print_defaults"))))));
        }

        item.label = @"Save";
        check([item.label isEqualToString:@"Save"], "label_set");
        check([item.paletteLabel isEqualToString:@"Save"], "palette_falls_back_to_label");
        item.paletteLabel = @"Save Document";
        check([item.paletteLabel isEqualToString:@"Save Document"], "palette_label_set");
        item.paletteLabel = nil;
        check([item.paletteLabel isEqualToString:@"Save"], "palette_nil_falls_back_to_label");
        item.paletteLabel = @"";
        item.label = @"Other";
        check([item.paletteLabel isEqualToString:@""], "explicit_empty_palette_kept");
        item.paletteLabel = nil;
        item.label = nil;
        check([item.label isEqualToString:@""], "label_nil_becomes_empty");
        check([item.paletteLabel isEqualToString:@""], "palette_fallback_after_label_nil");

        item.toolTip = @"Save the file";
        check([item.toolTip isEqualToString:@"Save the file"], "tooltip_set");
        item.toolTip = nil;
        check(item.toolTip == nil, "tooltip_nil_clears");

        item.tag = 42;
        check(item.tag == 42, "tag_set");
        item.enabled = NO;
        check(!item.isEnabled, "enabled_no_set");
        item.enabled = YES;
        check(item.isEnabled, "enabled_yes_set");
        item.autovalidates = NO;
        check(!item.autovalidates, "autovalidates_no_set");
        item.autovalidates = YES;
        check(item.autovalidates, "autovalidates_yes_set");
        item.navigational = YES;
        check(item.isNavigational, "navigational_set");
        item.navigational = NO;
        check(!item.isNavigational, "navigational_clear");

        item.title = @"Title";
        check([item.title isEqualToString:@"Title"], "title_set");
        check(!item.isBordered, "bordered_title_nonempty_not_bordered");
        item.bordered = YES;
        check(!item.isBordered, "bordered_flag_with_title_not_bordered");
        item.title = @"";
        check([item.title isEqualToString:@""], "title_empty_set");
        check(item.isBordered, "bordered_flag_with_empty_title_is_bordered");
        item.bordered = NO;
        check(!item.isBordered, "bordered_clear");
        BOOL titleRaised = NO;
        NSString *titleReason = nil;
        @try {
            item.title = nil;
        } @catch (NSException *exception) {
            titleRaised = [exception.name isEqualToString:NSInternalInconsistencyException];
            titleReason = exception.reason;
        }
        check(titleRaised, "title_nil_raises");
        check([titleReason isEqualToString:@"Invalid parameter not satisfying: aString != nil"],
              "title_nil_reason");
        check([item.title isEqualToString:@""], "title_unchanged_after_nil_raise");

        item.visibilityPriority = NSToolbarItemVisibilityPriorityHigh;
        check(item.visibilityPriority == NSToolbarItemVisibilityPriorityHigh,
              "visibility_priority_high");
        item.visibilityPriority = NSToolbarItemVisibilityPriorityLow;
        check(item.visibilityPriority == NSToolbarItemVisibilityPriorityLow,
              "visibility_priority_low");
        item.visibilityPriority = 55;
        check(item.visibilityPriority == 55, "visibility_priority_custom");

        item.minSize = NSMakeSize(10.0, 20.0);
        item.maxSize = NSMakeSize(30.0, 40.0);
        check(item.minSize.width == 10.0 && item.minSize.height == 20.0, "min_size_set");
        check(item.maxSize.width == 30.0 && item.maxSize.height == 40.0, "max_size_set");

        NSMutableSet *labels = [NSMutableSet setWithObject:@"A"];
        item.possibleLabels = labels;
        [labels addObject:@"B"];
        check(item.possibleLabels.count == 1 && [item.possibleLabels containsObject:@"A"] &&
                  ![item.possibleLabels containsObject:@"B"],
              "possible_labels_snapshot_copy");
        item.possibleLabels = nil;
        check(item.possibleLabels != nil && item.possibleLabels.count == 0,
              "possible_labels_nil_empty");

        NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(5.0, 6.0)];
        item.image = image;
        check(item.image == image, "image_identity_stored");
        item.image = nil;
        check(item.image == nil, "image_nil_clears");
        id target = [[NSObject alloc] init];
        item.target = target;
        item.action = @selector(description);
        check(item.target == target, "target_identity_stored");
        check(item.action == @selector(description), "action_stored");
        NSToolbarItem *actionItem = [[NSToolbarItem alloc] initWithItemIdentifier:@"action"];
        actionItem.target = target;
        actionItem.action = @selector(description);
        check(actionItem.target == target && actionItem.action == @selector(description),
              "action_item_set");
        actionItem.target = nil;
        actionItem.action = NULL;
        check(actionItem.target == nil && actionItem.action == NULL, "target_action_cleared");

        NSToolbarItem *source = [[NSToolbarItem alloc] initWithItemIdentifier:@"source"];
        source.enabled = NO;
        source.autovalidates = NO;
        source.navigational = YES;
        source.label = @"Source";
        source.paletteLabel = @"Source Palette";
        source.toolTip = @"Source Tip";
        source.tag = 7;
        source.minSize = NSMakeSize(1.0, 2.0);
        source.maxSize = NSMakeSize(3.0, 4.0);
        source.visibilityPriority = 55;
        source.title = @"";
        source.bordered = YES;
        source.image = image;
        source.target = target;
        source.action = @selector(description);
        source.possibleLabels = [NSSet setWithObject:@"A"];

        NSToolbarItem *copy = [source copy];
        check(copy != nil && copy != source, "copy_distinct");
        check([copy class] == [NSToolbarItem class], "copy_class");
        check([copy.itemIdentifier isEqualToString:@"source"], "copy_identifier");
        check(copy.isEnabled == YES, "copy_enabled_resets_yes");
        check(copy.autovalidates == NO, "copy_autovalidates");
        check(copy.isNavigational == YES, "copy_navigational");
        check(copy.isBordered == YES, "copy_bordered_with_empty_title");
        check([copy.title isEqualToString:@""], "copy_title");
        check([copy.label isEqualToString:@"Source"], "copy_label");
        check([copy.paletteLabel isEqualToString:@"Source Palette"], "copy_palette_label");
        check([copy.toolTip isEqualToString:@"Source Tip"], "copy_tooltip");
        check(copy.tag == 7, "copy_tag");
        check(copy.minSize.width == 1.0 && copy.minSize.height == 2.0, "copy_min_size");
        check(copy.maxSize.width == 3.0 && copy.maxSize.height == 4.0, "copy_max_size");
        check(copy.visibilityPriority == 55, "copy_visibility_priority");
        check(copy.image == image, "copy_image_identity");
        check(copy.target == target, "copy_target_identity");
        check(copy.action == @selector(description), "copy_action");
        check([copy.possibleLabels containsObject:@"A"] && copy.possibleLabels.count == 1,
              "copy_possible_labels");
        check(copy.toolbar == nil && copy.view == nil, "copy_toolbar_view_nil");
        check(source.isEnabled == NO, "copy_leaves_source_enabled_no");
        copy.label = @"Copy";
        copy.possibleLabels = [NSSet setWithObject:@"B"];
        check([source.label isEqualToString:@"Source"] &&
                  [source.possibleLabels containsObject:@"A"] &&
                  ![source.possibleLabels containsObject:@"B"],
              "copy_mutations_leave_source");
    }
    printf("SUMMARY appkit_nstoolbaritem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
