/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSPickerTouchBarItem options and factories. */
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
        id target = [NSObject new];
        NSPickerTouchBarItem *picker = [NSPickerTouchBarItem
            pickerTouchBarItemWithIdentifier:@"id"
                                      labels:@[ @"A", @"B", @"C" ]
                               selectionMode:NSPickerTouchBarItemSelectionModeSelectOne
                                      target:target
                                      action:@selector(copy)];
        check([picker isKindOfClass:[NSTouchBarItem class]], "is_touch_bar_item");
        check([picker.identifier isEqualToString:@"id"], "identifier_stored");
        check(picker.numberOfOptions == 3, "three_options_from_labels");
        check(picker.selectedIndex == -1, "selected_index_default_minus_one");
        check(picker.selectionMode == NSPickerTouchBarItemSelectionModeSelectOne,
              "selection_mode_select_one");
        check(picker.controlRepresentation == NSPickerTouchBarItemControlRepresentationAutomatic,
              "control_representation_automatic");
        check(picker.isEnabled, "item_enabled_default_yes");
        check(picker.target == target && picker.action == @selector(copy), "factory_target_action");
        check([[picker labelAtIndex:1] isEqualToString:@"B"], "label_at_index_one");
        check([picker isEnabledAtIndex:0], "option_enabled_default_yes");
        check(NSPickerTouchBarItemSelectionModeSelectAny == 1 &&
                  NSPickerTouchBarItemSelectionModeMomentary == 2,
              "selection_mode_enum");
        check(NSPickerTouchBarItemControlRepresentationCollapsed == 2,
              "control_representation_enum");

        picker.selectedIndex = 2;
        check(picker.selectedIndex == 2, "selected_index_valid");
        [picker setLabel:@"BB" atIndex:1];
        check([[picker labelAtIndex:1] isEqualToString:@"BB"], "set_label_at_index");
        [picker setEnabled:NO atIndex:0];
        check(![picker isEnabledAtIndex:0] && [picker isEnabledAtIndex:1], "set_enabled_at_index");

        NSImage *image = [[NSImage alloc] init];
        [picker setImage:image atIndex:2];
        check([picker imageAtIndex:2] == image, "set_image_at_index");

        [picker setNumberOfOptions:5];
        check(picker.numberOfOptions == 5, "grow_options");
        check([[picker labelAtIndex:4] isEqualToString:@""], "grown_label_is_empty");
        check([[picker imageAtIndex:4] isKindOfClass:[NSImage class]], "grown_image_is_image");
        check([picker isEnabledAtIndex:4], "grown_option_enabled");
        [picker setNumberOfOptions:1];
        check(picker.numberOfOptions == 1 && picker.selectedIndex == -1,
              "shrink_options_resets_selection");

        NSPickerTouchBarItem *bare = [[NSPickerTouchBarItem alloc] initWithIdentifier:@"bare"];
        check(bare.numberOfOptions == 0 && bare.selectedIndex == -1, "bare_init_empty");
        check(bare.selectionMode == NSPickerTouchBarItemSelectionModeSelectOne &&
                  bare.controlRepresentation == NSPickerTouchBarItemControlRepresentationAutomatic,
              "bare_init_defaults");
        check(bare.isEnabled && [bare.customizationLabel isEqualToString:@""],
              "bare_init_enabled_label");

        NSImage *image0 = [[NSImage alloc] init];
        NSImage *image1 = [[NSImage alloc] init];
        NSPickerTouchBarItem *pickerImages = [NSPickerTouchBarItem
            pickerTouchBarItemWithIdentifier:@"images"
                                      images:@[ image0, image1 ]
                               selectionMode:NSPickerTouchBarItemSelectionModeMomentary
                                      target:nil
                                      action:NULL];
        check(pickerImages.numberOfOptions == 2 && [pickerImages imageAtIndex:0] == image0 &&
                  [pickerImages imageAtIndex:1] == image1,
              "image_factory_options");
        check(pickerImages.selectionMode == NSPickerTouchBarItemSelectionModeMomentary &&
                  [[pickerImages labelAtIndex:0] isEqualToString:@""],
              "image_factory_mode_and_empty_label");

        pickerImages.selectionMode = NSPickerTouchBarItemSelectionModeSelectAny;
        pickerImages.controlRepresentation = NSPickerTouchBarItemControlRepresentationCollapsed;
        pickerImages.collapsedRepresentationLabel = @"C";
        check(pickerImages.selectionMode == NSPickerTouchBarItemSelectionModeSelectAny &&
                  pickerImages.controlRepresentation ==
                      NSPickerTouchBarItemControlRepresentationCollapsed &&
                  [pickerImages.collapsedRepresentationLabel isEqualToString:@"C"],
              "mode_representation_collapsed_label_set");
        pickerImages.collapsedRepresentationLabel = nil;
        check(pickerImages.collapsedRepresentationLabel == nil, "collapsed_label_cleared");

        pickerImages.selectionColor = [NSColor redColor];
        check(pickerImages.selectionColor != nil &&
                  [pickerImages.selectionColor isKindOfClass:[NSColor class]],
              "selection_color_set");
        pickerImages.selectionColor = nil;
        check(pickerImages.selectionColor == nil, "selection_color_cleared");

        pickerImages.enabled = NO;
        pickerImages.customizationLabel = @"L";
        check(!pickerImages.isEnabled && [pickerImages.customizationLabel isEqualToString:@"L"],
              "item_enabled_and_label_set");
    }
    printf("SUMMARY appkit_nspickertouchbaritem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
