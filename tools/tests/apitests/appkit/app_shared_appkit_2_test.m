// SPDX-License-Identifier: MPL-2.0
//
// app_shared_appkit_2_test.m
// Differential parity test for APP-SHARED-APPKIT-2 (22 shared AppKit constants
// across coteditor, firefox, iterm2, vscodium).

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

// Exported by AppKit.framework on macOS, not always declared in public SDK headers.
extern NSString *const NSTextInputReplacementRangeAttributeName;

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

static void check_const(const char *tag, NSString *val, NSString *expected) {
    int ok = (val != nil) && [val isKindOfClass:[NSString class]] &&
             [val isEqualToString:expected] && (val.length == expected.length) &&
             (strcmp(val.UTF8String, expected.UTF8String) == 0);
    check(tag, ok);
}

int main(void) {
    @autoreleasepool {
        // 1. Scroller
        check_const("scroller_preferred_style_did_change",
                    NSPreferredScrollerStyleDidChangeNotification,
                    @"NSPreferredScrollerStyleDidChangeNotification");

        // 2. Font Descriptor
        check_const("font_feature_selector_id_key", NSFontFeatureSelectorIdentifierKey,
                    @"CTFeatureSelectorIdentifier");
        check_const("font_feature_settings_attr", NSFontFeatureSettingsAttribute,
                    @"NSCTFontFeatureSettingsAttribute");
        check_const("font_feature_type_id_key", NSFontFeatureTypeIdentifierKey,
                    @"CTFeatureTypeIdentifier");

        // 3. Key-Value Binding
        check_const("binding_hidden", NSHiddenBinding, @"hidden");
        check_const("binding_max_value", NSMaxValueBinding, @"maxValue");
        check_const("binding_title", NSTitleBinding, @"title");
        check_const("binding_value", NSValueBinding, @"value");

        // 4. AttributedString / TextInput
        check_const("attr_html_doc_type", NSHTMLTextDocumentType, @"NSHTML");
        check_const("attr_marked_clause_segment", NSMarkedClauseSegmentAttributeName,
                    @"NSMarkedClauseSegment");
        check_const("attr_text_input_replacement_range", NSTextInputReplacementRangeAttributeName,
                    @"NSTextInputReplacementRangeAttributeName");
        check_const("attr_writing_direction", NSWritingDirectionAttributeName,
                    @"NSWritingDirection");
        check_const("text_input_context_kbd_selection",
                    NSTextInputContextKeyboardSelectionDidChangeNotification,
                    @"NSTextInputContextKeyboardSelectionDidChangeNotification");

        // 5. Menu / Pasteboard / Color
        check_const("menu_did_end_tracking", NSMenuDidEndTrackingNotification,
                    @"NSMenuDidEndTrackingNotification");
        check_const("pasteboard_multiple_text_selection", NSPasteboardTypeMultipleTextSelection,
                    @"com.apple.cocoa.pasteboard.multiple-text-selection");
        check_const("color_system_colors_did_change", NSSystemColorsDidChangeNotification,
                    @"NSSystemColorsDidChangeNotification");

        // 6. Window notifications
        check_const("window_did_change_occlusion_state",
                    NSWindowDidChangeOcclusionStateNotification,
                    @"NSWindowDidChangeOcclusionStateNotification");
        check_const("window_did_change_screen", NSWindowDidChangeScreenNotification,
                    @"NSWindowDidChangeScreenNotification");
        check_const("window_did_enter_full_screen", NSWindowDidEnterFullScreenNotification,
                    @"NSWindowDidEnterFullScreenNotification");
        check_const("window_did_exit_full_screen", NSWindowDidExitFullScreenNotification,
                    @"NSWindowDidExitFullScreenNotification");
        check_const("window_will_enter_full_screen", NSWindowWillEnterFullScreenNotification,
                    @"NSWindowWillEnterFullScreenNotification");
        check_const("window_will_exit_full_screen", NSWindowWillExitFullScreenNotification,
                    @"NSWindowWillExitFullScreenNotification");

        // 7. Distinct non-nil identity & dictionary/notification usability
        NSDictionary *featureSpec =
            @{NSFontFeatureTypeIdentifierKey : @(35),
              NSFontFeatureSelectorIdentifierKey : @(2)};
        NSDictionary *fontAttrs = @{NSFontFeatureSettingsAttribute : @[ featureSpec ]};
        NSArray *settings = [fontAttrs objectForKey:NSFontFeatureSettingsAttribute];
        check("dict_font_feature_roundtrip",
              settings.count == 1 &&
                  [[settings[0] objectForKey:NSFontFeatureTypeIdentifierKey] integerValue] == 35 &&
                  [[settings[0] objectForKey:NSFontFeatureSelectorIdentifierKey] integerValue] ==
                      2);

        __block int notifCount = 0;
        NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
        id obs = [nc
            addObserverForName:NSWindowDidEnterFullScreenNotification
                        object:nil
                         queue:nil
                    usingBlock:^(NSNotification *note) {
                        if ([note.name isEqualToString:NSWindowDidEnterFullScreenNotification]) {
                            notifCount++;
                        }
                    }];
        [nc postNotificationName:NSWindowDidEnterFullScreenNotification object:nil];
        [nc removeObserver:obs];
        check("notif_center_roundtrip", notifCount == 1);
    }

    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-APPKIT-2-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
