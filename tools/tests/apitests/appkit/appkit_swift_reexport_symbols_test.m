/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * appkit_swift_reexport_symbols_test.m -- macOS-clean differential parity test for APPKIT-SWIFT-REEXPORT-SYMBOLS.
 * Found by ticket APP-COTEDITOR-1.
 * Verifies all 126 AppKit symbols required by CotEditor 7.2.1:
 *   - 105 Swift overlay symbols exported/re-exported by AppKit.framework
 *   - 21 Objective-C symbols (10 string constants + 9 classes + 2 metaclasses)
 *   - Runtime string values, superclasses, and default property behavior
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <dlfcn.h>
#import <objc/runtime.h>
#import <stdio.h>
#import <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long got, long want) {
    g_checks++;
    if (got == want) {
        printf("CHECK %s: %ld\n", key, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL got=%ld want=%ld\n", key, got, want);
    }
}

static void check_str(const char *key, NSString *got, const char *want) {
    g_checks++;
    const char *gs = got ? [got UTF8String] : "(null)";
    if (got && strcmp(gs, want) == 0) {
        printf("CHECK %s: %s\n", key, gs);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL got=%s want=%s\n", key, gs, want);
    }
}

static void check_super(const char *cls_name, const char *want_super) {
    g_checks++;
    Class c = NSClassFromString([NSString stringWithUTF8String:cls_name]);
    Class sc = c ? class_getSuperclass(c) : Nil;
    const char *got = sc ? class_getName(sc) : "(nil)";
    if (c && sc && strcmp(got, want_super) == 0) {
        printf("CHECK class_%s_super: %s\n", cls_name, got);
    } else {
        g_fails++;
        printf("CHECK class_%s_super: FAIL got=%s want=%s\n", cls_name, got, want_super);
    }
}

static const char *const kSwiftSymbols[] = {
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV015BackgroundColorB0OAA19AttributedStr"
    "ingKeyADMc",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV015BackgroundColorB0OMn",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV015BackgroundColorB0ON",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV015ForegroundColorB0OAA19AttributedStr"
    "ingKeyADMc",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV015ForegroundColorB0OMn",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV015ForegroundColorB0ON",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV15backgroundColorAF010BackgroundhB0Ov"
    "g",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV15backgroundColorAF010BackgroundhB0Ovp"
    "MV",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV15foregroundColorAF010ForegroundhB0Ov"
    "g",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesV15foregroundColorAF010ForegroundhB0Ovp"
    "MV",
    "$s10Foundation15AttributeScopesO6AppKitE0dE10AttributesVMn",
    "$s10Foundation22AttributeDynamicLookupO6AppKitE13dynamicMemberxs7KeyPathCyAA0B6ScopesOADE0eF10"
    "AttributesVxG_tcAA016AttributedStringI0Rzluig",
    "$s10Foundation22AttributeDynamicLookupO6AppKitE13dynamicMemberxs7KeyPathCyAA0B6ScopesOADE0eF10"
    "AttributesVxG_tcAA016AttributedStringI0RzluipMV",
    "$s6AppKit01_abB23NumericRawRepresentablePAAE1poiyxx_0D5ValueQztFZ",
    "$s6AppKit17NSApplicationMainys5Int32VAD_SpySpys4Int8VGSgGtF",
    "$sSo10NSMenuItemC6AppKitE13sectionHeader5titleABSS_tFZ",
    "$sSo12NSStoryboardC6AppKitE28instantiateInitialController7creatorxSgAFSo7NSCoderCcSg_"
    "tSo06NSViewF0CRbzlF",
    "$sSo16NSLayoutPrioritya6AppKit01_cdD23NumericRawRepresentableACMc",
    "$sSo16NSViewControllerC6AppKitE11ViewLoadingV18_enclosingInstance7wrapped7storagexqd___"
    "s24ReferenceWritableKeyPathCyqd__xGAJyqd__AEy_xGGtcABRbd__luigZ",
    "$sSo16NSViewControllerC6AppKitE11ViewLoadingV18_enclosingInstance7wrapped7storagexqd___"
    "s24ReferenceWritableKeyPathCyqd__xGAJyqd__AEy_xGGtcABRbd__luisZ",
    "$sSo16NSViewControllerC6AppKitE11ViewLoadingVAEy_xGycfC",
    "$sSo16NSViewControllerC6AppKitE11ViewLoadingVMa",
    "$sSo16NSViewControllerC6AppKitE11ViewLoadingVMn",
    "$sSo6CGRectV6AppKitE4fill5usingySo22NSCompositingOperationV_tF",
    "$sSo6CGRectV6AppKitE5frame9withWidth5usingy12CoreGraphics7CGFloatV_"
    "So22NSCompositingOperationVtF",
    "$sSo6NSViewC6AppKitE10edgeInsets3forSo06NSEdgeE0VAbCE12LayoutRegionV_tF",
    "$sSo6NSViewC6AppKitE12InvalidatingV12wrappedValue_AEy_xq_Gx_q_tcfC",
    "$sSo6NSViewC6AppKitE12InvalidatingV18_enclosingInstance7wrapped7storagexqd___"
    "s24ReferenceWritableKeyPathCyqd__xGAJyqd__AEy_xq_GGtcABRbd__luigZ",
    "$sSo6NSViewC6AppKitE12InvalidatingV18_enclosingInstance7wrapped7storagexqd___"
    "s24ReferenceWritableKeyPathCyqd__xGAJyqd__AEy_xq_GGtcABRbd__luisZ",
    "$sSo6NSViewC6AppKitE12InvalidatingVMa",
    "$sSo6NSViewC6AppKitE12InvalidatingVMn",
    "$sSo6NSViewC6AppKitE12LayoutRegionV14AdaptivityAxisOMa",
    "$sSo6NSViewC6AppKitE12LayoutRegionV14AdaptivityAxisOMn",
    "$sSo6NSViewC6AppKitE12LayoutRegionV7margins16cornerAdaptationA2E14AdaptivityAxisOSg_tFZ",
    "$sSo6NSViewC6AppKitE12LayoutRegionVMa",
    "$sSo6NSViewC6AppKitE13InvalidationsO7DisplayVAC0A12InvalidatingACWP",
    "$sSo6NSViewC6AppKitE13InvalidationsO7DisplayVAGycfC",
    "$sSo6NSViewC6AppKitE13InvalidationsO7DisplayVMa",
    "$sSo6NSViewC6AppKitE13InvalidationsO7DisplayVMn",
    "$sSo7NSColorC6AppKitE8resourceAB21DeveloperToolsSupport13ColorResourceV_tcfC",
    "$sSo7NSEventC6AppKitE10SpecialKeyV10rightArrowAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV12clearDisplayAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV13deleteForwardAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV13unicodeScalars7UnicodeO0G0Vvg",
    "$sSo7NSEventC6AppKitE10SpecialKeyV14carriageReturnAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f1AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f2AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f3AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f4AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f5AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f6AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f7AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f8AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV2f9AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3endAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f10AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f11AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f12AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f13AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f14AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f15AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f16AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f17AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f18AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f19AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f20AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f21AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f22AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f23AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f24AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f25AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f26AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f27AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f28AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f29AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f30AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f31AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f32AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f33AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f34AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3f35AEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV3tabAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV4helpAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV4homeAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV5enterAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV6deleteAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV6pageUpAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV7backTabAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV7newlineAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV7upArrowAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV8formFeedAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV8pageDownAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV8rawValueAESi_tcfC",
    "$sSo7NSEventC6AppKitE10SpecialKeyV8rawValueSivg",
    "$sSo7NSEventC6AppKitE10SpecialKeyV9backspaceAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV9clearLineAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV9downArrowAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyV9leftArrowAEvgZ",
    "$sSo7NSEventC6AppKitE10SpecialKeyVMa",
    "$sSo7NSEventC6AppKitE10SpecialKeyVMn",
    "$sSo7NSEventC6AppKitE10SpecialKeyVSHACMc",
    "$sSo7NSEventC6AppKitE10SpecialKeyVSQACMc",
    "$sSo7NSEventC6AppKitE10specialKeyAbCE07SpecialE0VSgvg",
    "$sSo7NSImageC6AppKitE8resourceAB21DeveloperToolsSupport13ImageResourceV_tcfC",
    "$sSo7NSSoundC6AppKitE4beepyyFZ",
};

static const char *const kObjcSymbols[] = {
    "NSAllRomanInputSourcesLocaleIdentifier",
    "NSFontDescriptorSystemDesignSerif",
    "NSTextContentTypeURL",
    "NSToolbarInspectorTrackingSeparatorItemIdentifier",
    "NSToolbarSidebarTrackingSeparatorItemIdentifier",
    "NSToolbarToggleInspectorItemIdentifier",
    "NSToolbarToggleSidebarItemIdentifier",
    "NSToolbarWritingToolsItemIdentifier",
    "NSWindowDidExitVersionBrowserNotification",
    "NSWindowWillEnterVersionBrowserNotification",
    "OBJC_CLASS_$_NSGlassEffectContainerView",
    "OBJC_CLASS_$_NSMenuItemBadge",
    "OBJC_CLASS_$_NSMenuToolbarItem",
    "OBJC_CLASS_$_NSSharingServicePickerToolbarItem",
    "OBJC_CLASS_$_NSSliderAccessory",
    "OBJC_CLASS_$_NSSplitViewItemAccessoryViewController",
    "OBJC_CLASS_$_NSTabViewController",
    "OBJC_CLASS_$_NSTextInsertionIndicator",
    "OBJC_CLASS_$_NSWritingToolsCoordinator",
    "OBJC_METACLASS_$_NSMenuToolbarItem",
    "OBJC_METACLASS_$_NSTabViewController",
};

int main(void) {
    @autoreleasepool {
        void *ak =
            dlopen("/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit", RTLD_LAZY);
        check_int("appkit_dlopen", ak != NULL ? 1 : 0, 1);

        if (ak) {
            long swift_found = 0;
            size_t swift_total = sizeof(kSwiftSymbols) / sizeof(kSwiftSymbols[0]);
            for (size_t i = 0; i < swift_total; i++) {
                if (dlsym(ak, kSwiftSymbols[i]) != NULL) {
                    swift_found++;
                } else {
                    fprintf(stderr, "MISSING_SWIFT: %s\n", kSwiftSymbols[i]);
                }
            }
            check_int("swift_symbols_resolved", swift_found, (long)swift_total);

            long objc_found = 0;
            size_t objc_total = sizeof(kObjcSymbols) / sizeof(kObjcSymbols[0]);
            for (size_t i = 0; i < objc_total; i++) {
                if (dlsym(ak, kObjcSymbols[i]) != NULL) {
                    objc_found++;
                } else {
                    fprintf(stderr, "MISSING_OBJC: %s\n", kObjcSymbols[i]);
                }
            }
            check_int("objc_symbols_resolved", objc_found, (long)objc_total);
            /* Negative lookup verifies AppKit <-> libswiftAppKit has no LC_REEXPORT_DYLIB cycle */
            check_int("nonexistent_symbol_null",
                      dlsym(ak, "eden_nonexistent_reexport_cycle_probe") == NULL ? 1 : 0, 1);
        }

        /* Verify exact string constant values */
        check_str("const_NSAllRomanInputSourcesLocaleIdentifier",
                  NSAllRomanInputSourcesLocaleIdentifier, "NSAllRomanInputSourcesLocaleIdentifier");
        check_str("const_NSFontDescriptorSystemDesignSerif", NSFontDescriptorSystemDesignSerif,
                  "NSCTFontUIFontDesignSerif");
        check_str("const_NSTextContentTypeURL", NSTextContentTypeURL, "url");
        check_str("const_NSToolbarInspectorTrackingSeparatorItemIdentifier",
                  NSToolbarInspectorTrackingSeparatorItemIdentifier,
                  "NSToolbarInspectorTrackingSeparatorItemIdentifier");
        check_str("const_NSToolbarSidebarTrackingSeparatorItemIdentifier",
                  NSToolbarSidebarTrackingSeparatorItemIdentifier,
                  "NSToolbarSidebarTrackingSeparatorItemIdentifier");
        check_str("const_NSToolbarToggleInspectorItemIdentifier",
                  NSToolbarToggleInspectorItemIdentifier, "NSToolbarToggleInspectorItem");
        check_str("const_NSToolbarToggleSidebarItemIdentifier",
                  NSToolbarToggleSidebarItemIdentifier, "NSToolbarToggleSidebarItem");
        check_str("const_NSToolbarWritingToolsItemIdentifier", NSToolbarWritingToolsItemIdentifier,
                  "NSToolbarWritingToolsItem");
        check_str("const_NSWindowDidExitVersionBrowserNotification",
                  NSWindowDidExitVersionBrowserNotification,
                  "NSWindowDidExitVersionBrowserNotification");
        check_str("const_NSWindowWillEnterVersionBrowserNotification",
                  NSWindowWillEnterVersionBrowserNotification,
                  "NSWindowWillEnterVersionBrowserNotification");

        /* Verify class hierarchy */
        check_super("NSGlassEffectContainerView", "NSView");
        check_super("NSMenuItemBadge", "NSObject");
        check_super("NSMenuToolbarItem", "NSToolbarItem");
        check_super("NSSharingServicePickerToolbarItem", "NSToolbarItem");
        check_super("NSSliderAccessory", "NSObject");
        check_super("NSSplitViewItemAccessoryViewController", "NSViewController");
        check_super("NSTabViewController", "NSViewController");
        check_super("NSTextInsertionIndicator", "NSView");
        check_super("NSWritingToolsCoordinator", "NSObject");

        /* Behavioral checks */
        NSMenuItemBadge *badgeUpd = [NSMenuItemBadge updatesWithCount:5];
        check_int("badge_updates_count", (long)badgeUpd.itemCount, 5);
        check_int("badge_updates_type", (long)badgeUpd.type, (long)NSMenuItemBadgeTypeUpdates);
        check_str("badge_updates_str", badgeUpd.stringValue, "5 updates");

        NSMenuItemBadge *badgeCnt = [[NSMenuItemBadge alloc] initWithCount:3];
        check_int("badge_count_val", (long)badgeCnt.itemCount, 3);
        check_int("badge_count_type", (long)badgeCnt.type, (long)NSMenuItemBadgeTypeNone);
        check_str("badge_count_str", badgeCnt.stringValue, "3");

        NSMenuItemBadge *badgeStr = [[NSMenuItemBadge alloc] initWithString:@"New"];
        check_int("badge_str_count", (long)badgeStr.itemCount, 0);
        check_str("badge_str_val", badgeStr.stringValue, "New");

        NSMenuToolbarItem *mti = [[NSMenuToolbarItem alloc] initWithItemIdentifier:@"test.menu"];
        check_int("menu_toolbar_item_has_menu", mti.menu != nil ? 1 : 0, 1);
        check_int("menu_toolbar_item_shows_indicator", mti.showsIndicator ? 1 : 0, 1);

        NSSharingServicePickerToolbarItem *ssti =
            [[NSSharingServicePickerToolbarItem alloc] initWithItemIdentifier:@"test.share"];
        check_int("sharing_toolbar_item_delegate_nil", ssti.delegate == nil ? 1 : 0, 1);

        NSImage *img = [[NSImage alloc] initWithSize:NSMakeSize(16, 16)];
        NSSliderAccessory *sa = [NSSliderAccessory accessoryWithImage:img];
        check_int("slider_accessory_enabled", sa.enabled ? 1 : 0, 1);
        check_int("slider_accessory_has_behavior", sa.behavior != nil ? 1 : 0, 1);

        NSSplitViewItemAccessoryViewController *sva =
            [[NSSplitViewItemAccessoryViewController alloc] init];
        check_int("split_accessory_hidden", sva.hidden ? 1 : 0, 0);
        check_int("split_accessory_auto_insets", sva.automaticallyAppliesContentInsets ? 1 : 0, 1);

        NSTabViewController *tvc = [[NSTabViewController alloc] init];
        check_int("tab_vc_style", (long)tvc.tabStyle, 0);
        check_int("tab_vc_selected_empty", (long)tvc.selectedTabViewItemIndex, -1);
        check_int("tab_vc_propagate_title",
                  tvc.canPropagateSelectedChildViewControllerTitle ? 1 : 0, 1);
        check_int("tab_vc_items_empty", (long)tvc.tabViewItems.count, 0);
        NSViewController *childVC = [[NSViewController alloc] init];
        NSTabViewItem *tabItem = [NSTabViewItem tabViewItemWithViewController:childVC];
        [tvc addTabViewItem:tabItem];
        check_int("tab_vc_items_after_add", (long)tvc.tabViewItems.count, 1);
        check_int("tab_vc_lookup_child",
                  [tvc tabViewItemForViewController:childVC] == tabItem ? 1 : 0, 1);
        [tvc removeTabViewItem:tabItem];
        check_int("tab_vc_items_after_remove", (long)tvc.tabViewItems.count, 0);

        NSTextInsertionIndicator *tii =
            [[NSTextInsertionIndicator alloc] initWithFrame:NSMakeRect(0, 0, 2, 16)];
        check_int("text_indicator_display_mode", (long)tii.displayMode, 100);
        check_int("text_indicator_auto_opts", (long)tii.automaticModeOptions, 1);
        check_int("text_indicator_has_color", tii.color != nil ? 1 : 0, 1);

        NSWritingToolsCoordinator *wtc = [[NSWritingToolsCoordinator alloc] initWithDelegate:nil];
        check_int("writing_tools_state", (long)wtc.state, 0);
        check_int("writing_tools_pref_behavior", (long)wtc.preferredBehavior, 0);
        check_int("writing_tools_pref_result", (long)wtc.preferredResultOptions, 0);

        NSGlassEffectContainerView *gecv =
            [[NSGlassEffectContainerView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
        check_int("glass_container_content_nil", gecv.contentView == nil ? 1 : 0, 1);
        check_int("glass_container_spacing_zero", gecv.spacing == 0.0 ? 1 : 0, 1);
        NSView *inner = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)];
        gecv.contentView = inner;
        gecv.spacing = 12.0;
        check_int("glass_container_content_set", gecv.contentView == inner ? 1 : 0, 1);
        check_int("glass_container_spacing_set", gecv.spacing == 12.0 ? 1 : 0, 1);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-SWIFT-REEXPORT-SYMBOLS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
