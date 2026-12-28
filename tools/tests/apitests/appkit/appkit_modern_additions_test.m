/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * appkit_modern_additions_test.m -- macOS-clean differential parity test for APPKIT-MODERN-ADDITIONS.
 * Found by ticket APP-VSCODIUM-3.
 * Verifies all 10 AppKit symbols required by VSCodium 1.143.17232 (Electron Framework):
 *   1. _OBJC_CLASS_$_NSAccessibilityRemoteUIElement
 *   2. _NSMenuDidBeginTrackingNotification
 *   3. _NSWindowDidChangeBackingPropertiesNotification
 *   4. _NSWorkspaceScreensDidWakeNotification
 *   5. _NSWorkspaceScreensDidSleepNotification
 *   6. _NSImageHintCTM
 *   7. _NSAccessibilityRequiredAttribute
 *   8. _NSAccessibilityUnignoredChildren
 *   9. _NSAccessibilityLayoutChangedNotification
 *  10. _OBJC_CLASS_$_NSColorSampler
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <dlfcn.h>
#import <objc/runtime.h>
#import <stdio.h>
#import <string.h>
#import <unistd.h>

@interface NSAccessibilityRemoteUIElement : NSObject
+ (void)registerRemoteUIProcessIdentifier:(int)pid;
+ (void)unregisterRemoteUIProcessIdentifier:(int)pid;
+ (NSData *)remoteTokenForLocalUIElement:(id)element;
+ (BOOL)isRemoteUIApp;
+ (void)setRemoteUIApp:(BOOL)flag;
- (id)initWithRemoteToken:(NSData *)token;
- (int)processIdentifier;
- (id)topLevelUIElement;
- (void)setTopLevelUIElement:(id)element;
- (id)windowUIElement;
- (void)setWindowUIElement:(id)element;
- (NSView *)presenterView;
- (void)setPresenterView:(NSView *)view;
- (BOOL)accessibilityIsIgnored;
- (NSArray *)accessibilityAttributeNames;
- (id)accessibilityAttributeValue:(NSString *)attribute;
- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute;
- (id)accessibilityFocusedUIElement;
@end

@interface ProbeAXNode : NSObject {
    BOOL _ignored;
    NSArray *_children;
    NSString *_tag;
}
- (instancetype)initWithTag:(NSString *)tag ignored:(BOOL)ignored children:(NSArray *)children;
- (NSString *)tag;
@end

@implementation ProbeAXNode

- (instancetype)initWithTag:(NSString *)tag ignored:(BOOL)ignored children:(NSArray *)children {
    self = [super init];
    if (self) {
        _tag = [tag copy];
        _ignored = ignored;
        _children = [children copy];
    }
    return self;
}

- (NSString *)tag {
    return _tag;
}

- (BOOL)accessibilityIsIgnored {
    return _ignored;
}

- (NSArray *)accessibilityAttributeNames {
    return @[ NSAccessibilityChildrenAttribute ];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityChildrenAttribute]) {
        return _children;
    }
    return nil;
}

- (NSArray *)accessibilityChildren {
    return _children;
}

@end

@interface ProbeAXChildrenOnly : NSObject {
    NSArray *_children;
}
- (instancetype)initWithChildren:(NSArray *)children;
@end

@implementation ProbeAXChildrenOnly
- (instancetype)initWithChildren:(NSArray *)children {
    self = [super init];
    if (self) {
        _children = [children copy];
    }
    return self;
}
- (BOOL)accessibilityIsIgnored {
    return YES;
}
- (NSArray *)accessibilityChildren {
    return _children;
}
@end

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
    Class c = objc_getClass(cls_name);
    Class sc = c ? class_getSuperclass(c) : Nil;
    const char *got = sc ? class_getName(sc) : "(nil)";
    if (c && sc && strcmp(got, want_super) == 0) {
        printf("CHECK class_%s_super: %s\n", cls_name, got);
    } else {
        g_fails++;
        printf("CHECK class_%s_super: FAIL got=%s want=%s\n", cls_name, got, want_super);
    }
}

static const char *const kRequiredSymbols[] = {
    "OBJC_CLASS_$_NSAccessibilityRemoteUIElement",
    "NSMenuDidBeginTrackingNotification",
    "NSWindowDidChangeBackingPropertiesNotification",
    "NSWorkspaceScreensDidWakeNotification",
    "NSWorkspaceScreensDidSleepNotification",
    "NSImageHintCTM",
    "NSAccessibilityRequiredAttribute",
    "NSAccessibilityUnignoredChildren",
    "NSAccessibilityLayoutChangedNotification",
    "OBJC_CLASS_$_NSColorSampler",
};

typedef NSArray *(*UnignoredChildrenFn)(NSArray *);

static NSString *resolve_nsstring_sym(void *handle, const char *sym) {
    NSString *const *ptr = (NSString *const *)dlsym(handle, sym);
    return ptr ? *ptr : nil;
}

int main(void) {
    @autoreleasepool {
        void *ak =
            dlopen("/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit", RTLD_LAZY);
        check_int("appkit_dlopen", ak != NULL ? 1 : 0, 1);

        if (ak) {
            size_t total = sizeof(kRequiredSymbols) / sizeof(kRequiredSymbols[0]);
            long found = 0;
            for (size_t i = 0; i < total; i++) {
                void *p = dlsym(ak, kRequiredSymbols[i]);
                if (p != NULL) {
                    found++;
                } else {
                    fprintf(stderr, "MISSING_SYMBOL: %s\n", kRequiredSymbols[i]);
                }
                char key[128];
                snprintf(key, sizeof(key), "sym_%zu", i + 1);
                check_int(key, p != NULL ? 1 : 0, 1);
            }
            check_int("all_10_symbols_resolved", found, (long)total);

            /* 7 string constant values verified against host macOS AppKit */
            check_str("const_NSMenuDidBeginTrackingNotification",
                      resolve_nsstring_sym(ak, "NSMenuDidBeginTrackingNotification"),
                      "NSMenuDidBeginTrackingNotification");
            check_str("const_NSWindowDidChangeBackingPropertiesNotification",
                      resolve_nsstring_sym(ak, "NSWindowDidChangeBackingPropertiesNotification"),
                      "NSWindowDidChangeBackingPropertiesNotification");
            check_str("const_NSWorkspaceScreensDidWakeNotification",
                      resolve_nsstring_sym(ak, "NSWorkspaceScreensDidWakeNotification"),
                      "NSWorkspaceScreensDidWakeNotification");
            check_str("const_NSWorkspaceScreensDidSleepNotification",
                      resolve_nsstring_sym(ak, "NSWorkspaceScreensDidSleepNotification"),
                      "NSWorkspaceScreensDidSleepNotification");
            check_str("const_NSImageHintCTM", resolve_nsstring_sym(ak, "NSImageHintCTM"),
                      "NSImageHintCTM");
            check_str("const_NSAccessibilityRequiredAttribute",
                      resolve_nsstring_sym(ak, "NSAccessibilityRequiredAttribute"), "AXRequired");
            check_str("const_NSAccessibilityLayoutChangedNotification",
                      resolve_nsstring_sym(ak, "NSAccessibilityLayoutChangedNotification"),
                      "AXLayoutChanged");

            /* NSAccessibilityUnignoredChildren behavior */
            UnignoredChildrenFn unignored_fn =
                (UnignoredChildrenFn)dlsym(ak, "NSAccessibilityUnignoredChildren");
            check_int("unignored_fn_resolved", unignored_fn != NULL ? 1 : 0, 1);
            if (unignored_fn) {
                NSArray *rNil = unignored_fn(nil);
                check_int("unignored_nil_nonnil", rNil != nil ? 1 : 0, 1);
                check_int("unignored_nil_count", (long)[rNil count], 0);

                NSArray *rEmpty = unignored_fn(@[]);
                check_int("unignored_empty_count", (long)[rEmpty count], 0);

                ProbeAXNode *leafA = [[ProbeAXNode alloc] initWithTag:@"A" ignored:NO children:nil];
                ProbeAXNode *leafB = [[ProbeAXNode alloc] initWithTag:@"B" ignored:NO children:nil];
                ProbeAXNode *leafC = [[ProbeAXNode alloc] initWithTag:@"C"
                                                              ignored:YES
                                                             children:nil];
                ProbeAXNode *wrapB = [[ProbeAXNode alloc] initWithTag:@"W"
                                                              ignored:YES
                                                             children:@[ leafB ]];

                NSArray *rMix = unignored_fn(@[ leafA, wrapB, leafC ]);
                check_int("unignored_mix_count", (long)[rMix count], 2);
                check_str("unignored_mix_0", [rMix count] > 0 ? [(ProbeAXNode *)rMix[0] tag] : nil,
                          "A");
                check_str("unignored_mix_1", [rMix count] > 1 ? [(ProbeAXNode *)rMix[1] tag] : nil,
                          "B");

                /* Plain non-AX NSObject children default to ignored and are dropped. */
                NSObject *plain = [[NSObject alloc] init];
                NSArray *rPlain = unignored_fn(@[ plain ]);
                check_int("unignored_plain_nsobject_count", (long)[rPlain count], 0);
                NSArray *rPlainMix = unignored_fn(@[ plain, leafA ]);
                check_int("unignored_plain_nsobject_mix_count", (long)[rPlainMix count], 1);
                check_str("unignored_plain_nsobject_mix_0",
                          [rPlainMix count] > 0 ? [(ProbeAXNode *)rPlainMix[0] tag] : nil, "A");

                /* Ignored wrapper exposing only -accessibilityChildren is flattened. */
                ProbeAXNode *leafD = [[ProbeAXNode alloc] initWithTag:@"D" ignored:NO children:nil];
                ProbeAXChildrenOnly *childOnlyWrapper =
                    [[ProbeAXChildrenOnly alloc] initWithChildren:@[ leafD ]];
                NSArray *rChildOnly = unignored_fn(@[ childOnlyWrapper ]);
                check_int("unignored_children_only_count", (long)[rChildOnly count], 1);
                check_str("unignored_children_only_0",
                          [rChildOnly count] > 0 ? [(ProbeAXNode *)rChildOnly[0] tag] : nil, "D");
            }
        }

        /* Class hierarchy checks */
        check_super("NSAccessibilityRemoteUIElement", "NSObject");
        check_super("NSColorSampler", "NSObject");

        /* NSAccessibilityRemoteUIElement host-verified behavior */
        Class remCls = objc_getClass("NSAccessibilityRemoteUIElement");
        check_int("rem_cls_exists", remCls != Nil ? 1 : 0, 1);
        if (remCls) {
            check_int("rem_responds_remoteToken",
                      [remCls respondsToSelector:@selector(remoteTokenForLocalUIElement:)] ? 1 : 0,
                      1);
            check_int("rem_responds_isRemoteUIApp",
                      [remCls respondsToSelector:@selector(isRemoteUIApp)] ? 1 : 0, 1);
            check_int("rem_responds_setRemoteUIApp",
                      [remCls respondsToSelector:@selector(setRemoteUIApp:)] ? 1 : 0, 1);
            check_int("rem_responds_registerPID",
                      [remCls respondsToSelector:@selector(registerRemoteUIProcessIdentifier:)] ? 1
                                                                                                : 0,
                      1);
            check_int(
                "rem_responds_unregisterPID",
                [remCls respondsToSelector:@selector(unregisterRemoteUIProcessIdentifier:)] ? 1 : 0,
                1);

            check_int("rem_isRemoteUIApp_default", [remCls isRemoteUIApp] ? 1 : 0, 0);
            [remCls setRemoteUIApp:YES];
            check_int("rem_isRemoteUIApp_yes", [remCls isRemoteUIApp] ? 1 : 0, 1);
            [remCls setRemoteUIApp:NO];
            check_int("rem_isRemoteUIApp_no", [remCls isRemoteUIApp] ? 1 : 0, 0);

            [remCls registerRemoteUIProcessIdentifier:(int)getpid()];
            [remCls unregisterRemoteUIProcessIdentifier:(int)getpid()];

            NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 20, 20)];
            NSData *tok = [remCls remoteTokenForLocalUIElement:v];
            check_int("rem_token_view_nonnil", tok != nil ? 1 : 0, 1);
            check_int("rem_token_view_nonempty", [tok length] > 0 ? 1 : 0, 1);

            id rem = [[remCls alloc] initWithRemoteToken:tok];
            check_int("rem_init_tok_nonnil", rem != nil ? 1 : 0, 1);
            check_int("rem_init_tok_pid_matches", [rem processIdentifier] == (int)getpid() ? 1 : 0,
                      1);
            check_int("rem_ignored_no", [rem accessibilityIsIgnored] ? 1 : 0, 0);
            check_int("rem_focused_self", [rem accessibilityFocusedUIElement] == rem ? 1 : 0, 1);

            NSArray *attrs = [rem accessibilityAttributeNames];
            check_int("rem_attr_has_window",
                      [attrs containsObject:NSAccessibilityWindowAttribute] ? 1 : 0, 1);
            check_int("rem_attr_has_toplevel",
                      [attrs containsObject:NSAccessibilityTopLevelUIElementAttribute] ? 1 : 0, 1);
            check_int("rem_attr_window_settable",
                      [rem accessibilityIsAttributeSettable:NSAccessibilityWindowAttribute] ? 1 : 0,
                      0);

            ProbeAXNode *topNode = [[ProbeAXNode alloc] initWithTag:@"TOP" ignored:NO children:nil];
            ProbeAXNode *winNode = [[ProbeAXNode alloc] initWithTag:@"WIN" ignored:NO children:nil];
            [rem setTopLevelUIElement:topNode];
            [rem setWindowUIElement:winNode];
            [rem setPresenterView:v];
            check_int("rem_toplevel_getter", [rem topLevelUIElement] == topNode ? 1 : 0, 1);
            check_int("rem_window_getter", [rem windowUIElement] == winNode ? 1 : 0, 1);
            check_int("rem_presenter_getter", [rem presenterView] == v ? 1 : 0, 1);
            check_int("rem_attr_toplevel_val",
                      [rem accessibilityAttributeValue:NSAccessibilityTopLevelUIElementAttribute] ==
                              topNode
                          ? 1
                          : 0,
                      1);
            check_int(
                "rem_attr_window_val",
                [rem accessibilityAttributeValue:NSAccessibilityWindowAttribute] == winNode ? 1 : 0,
                1);

            id remNil = [[remCls alloc] initWithRemoteToken:nil];
            check_int("rem_init_nil_nonnil", remNil != nil ? 1 : 0, 1);
            check_int("rem_init_nil_pid_zero", [remNil processIdentifier], 0);
            id remEmpty = [[remCls alloc] initWithRemoteToken:[NSData data]];
            check_int("rem_init_empty_nonnil", remEmpty != nil ? 1 : 0, 1);
            check_int("rem_init_empty_pid_zero", [remEmpty processIdentifier], 0);
        }

        /* NSColorSampler host-verified behavior */
        Class samplerCls = objc_getClass("NSColorSampler");
        check_int("sampler_cls_exists", samplerCls != Nil ? 1 : 0, 1);
        if (samplerCls) {
            id sampler = [[samplerCls alloc] init];
            check_int("sampler_init_nonnil", sampler != nil ? 1 : 0, 1);
            check_int("sampler_responds_show",
                      [sampler respondsToSelector:@selector(showSamplerWithSelectionHandler:)] ? 1
                                                                                               : 0,
                      1);
            __block int samplerCalls = 0;
            [sampler showSamplerWithSelectionHandler:^(NSColor *selectedColor) {
                (void)selectedColor;
                samplerCalls++;
            }];
            check_int("sampler_no_sync_completion", samplerCalls, 0);
            for (int i = 0; i < 20 && samplerCalls == 0; i++) {
                [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.005]];
            }
            check_int("sampler_no_headless_completion", samplerCalls, 0);
            void (^nilHandler)(NSColor *) = nil;
            [sampler showSamplerWithSelectionHandler:nilHandler];
            check_int("sampler_show_nil_handler_no_completion", samplerCalls, 0);
        }

        /* NSTabViewController/NSTabViewItem reconciliation on view load */
        NSTabViewController *tvc = [[NSTabViewController alloc] init];
        check_int("tab_transition_default", (long)tvc.transitionOptions, 4096);
        NSViewController *tabVC1 = [[NSViewController alloc] init];
        NSViewController *tabVC2 = [[NSViewController alloc] init];
        NSTabViewItem *tabItem1 = [NSTabViewItem tabViewItemWithViewController:tabVC1];
        NSTabViewItem *tabItem2 = [NSTabViewItem tabViewItemWithViewController:tabVC2];
        check_int("tab_item_lazy_view", tabVC1.isViewLoaded ? 1 : 0, 0);
        check_int("tab_item_identifier_is_string",
                  [tabItem1.identifier isKindOfClass:[NSString class]] ? 1 : 0, 1);
        [tvc addTabViewItem:tabItem1];
        [tvc addTabViewItem:tabItem2];
        [tvc setSelectedTabViewItemIndex:1];
        NSView *tabHostView = tvc.view;
        check_int("tab_host_view_non_nil", tabHostView != nil ? 1 : 0, 1);
        check_int("tab_view_item_count", (long)[tvc.tabView numberOfTabViewItems], 2);
        check_int("tab_selected_index_preserved", (long)tvc.selectedTabViewItemIndex, 1);
        check_int("tab_selected_item_preserved",
                  [tvc.tabView selectedTabViewItem] == tabItem2 ? 1 : 0, 1);

        /* Modern AppKit/CotEditor startup compatibility checks */
        NSMenuItem *defaultItem = [[NSMenuItem alloc] initWithTitle:@"x"
                                                             action:nil
                                                      keyEquivalent:@""];
        check_int("menuitem_default_tag", (long)[defaultItem tag], 0);

        NSMenu *mutableMenu = [[NSMenu alloc] initWithTitle:@"m"];
        NSMenuItem *itemA = [[NSMenuItem alloc] initWithTitle:@"a" action:nil keyEquivalent:@""];
        NSMenuItem *itemB = [[NSMenuItem alloc] initWithTitle:@"b" action:nil keyEquivalent:@""];
        [mutableMenu setItemArray:@[ itemA, itemB ]];
        check_int("menu_setitemarray_count", (long)[mutableMenu numberOfItems], 2);
        NSMenuItem *itemC = [[NSMenuItem alloc] initWithTitle:@"c" action:nil keyEquivalent:@""];
        [mutableMenu insertItem:itemC atIndex:1];
        check_int("menu_insert_after_setitemarray", (long)[mutableMenu numberOfItems], 3);
        check_int("menu_insert_preserves_item", [mutableMenu itemAtIndex:1] == itemC ? 1 : 0, 1);
        check_int("menu_insert_sets_menu", [itemC menu] == mutableMenu ? 1 : 0, 1);

        NSSplitViewItem *splitItem = [NSSplitViewItem splitViewItemWithViewController:tabVC1];
        NSSplitViewItemAccessoryViewController *accessory =
            [[NSSplitViewItemAccessoryViewController alloc] init];
        [splitItem addBottomAlignedAccessoryViewController:accessory];
        check_int("split_bottom_accessory_add",
                  (long)[[splitItem bottomAlignedAccessoryViewControllers] count], 1);
        [splitItem insertBottomAlignedAccessoryViewController:accessory atIndex:0];
        check_int("split_bottom_accessory_insert",
                  (long)[[splitItem bottomAlignedAccessoryViewControllers] count], 2);
        [splitItem removeBottomAlignedAccessoryViewControllerAtIndex:0];
        check_int("split_bottom_accessory_remove",
                  (long)[[splitItem bottomAlignedAccessoryViewControllers] count], 1);

        NSLayoutManager *modernLM = [[NSLayoutManager alloc] init];
        check_int(
            "lm_responds_invalidate_new",
            [modernLM
                respondsToSelector:@selector(
                                       invalidateLayoutForCharacterRange:actualCharacterRange:)]
                ? 1
                : 0,
            1);
        check_int("lm_responds_ensure_layout_range",
                  [modernLM respondsToSelector:@selector(ensureLayoutForCharacterRange:)] ? 1 : 0,
                  1);
        check_int("lm_responds_ensure_glyphs_range",
                  [modernLM respondsToSelector:@selector(ensureGlyphsForGlyphRange:)] ? 1 : 0, 1);
        check_int(
            "lm_responds_ensure_bounding_rect",
            [modernLM respondsToSelector:@selector(ensureLayoutForBoundingRect:inTextContainer:)]
                ? 1
                : 0,
            1);
        NSRange actualInvalidated = NSMakeRange(0, 0);
        [modernLM invalidateLayoutForCharacterRange:NSMakeRange(0, 0)
                               actualCharacterRange:&actualInvalidated];
        check_int("lm_invalidate_new_callable", 1, 1);

        NSClipView *clipView = [[NSClipView alloc] init];
        clipView.contentInsets = NSEdgeInsetsMake(2, 3, 4, 5);
        NSEdgeInsets clipInsets = clipView.contentInsets;
        check_int("clipview_content_insets",
                  (clipInsets.top == 2 && clipInsets.left == 3 && clipInsets.bottom == 4 &&
                   clipInsets.right == 5)
                      ? 1
                      : 0,
                  1);
        check_int("clipview_auto_insets_default",
                  clipView.automaticallyAdjustsContentInsets ? 1 : 0, 1);

        NSView *axView = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
        [axView setAccessibilityElement:YES];
        check_int("axview_element_yes", [axView isAccessibilityElement] ? 1 : 0, 1);
        [axView setAccessibilityElement:NO];
        check_int("axview_element_no", [axView isAccessibilityElement] ? 1 : 0, 0);
        [axView setAccessibilityLabel:@"ProbeLabel"];
        check_str("axview_label_roundtrip", [axView accessibilityLabel], "ProbeLabel");

        check_int(
            "touchbar_class_set_selector",
            [NSTouchBar respondsToSelector:@selector(setAutomaticCustomizeTouchBarMenuItemEnabled:)]
                ? 1
                : 0,
            1);
        check_int(
            "touchbar_class_get_selector",
            [NSTouchBar respondsToSelector:@selector(isAutomaticCustomizeTouchBarMenuItemEnabled)]
                ? 1
                : 0,
            1);

        NSFileManager *fm = [NSFileManager defaultManager];
        check_int("fm_ubiquity_url_selector",
                  [fm respondsToSelector:@selector(URLForUbiquityContainerIdentifier:)] ? 1 : 0, 1);
        check_int("fm_ubiquity_url_nil", [fm URLForUbiquityContainerIdentifier:nil] == nil ? 1 : 0,
                  1);
        check_int("fm_ubiquity_token_nil", [fm ubiquityIdentityToken] == nil ? 1 : 0, 1);

        NSDocument *doc = [[NSDocument alloc] init];
        check_int("nsdocument_objectSpecifier_selector",
                  [doc respondsToSelector:@selector(objectSpecifier)] ? 1 : 0, 1);
        check_int("nsdocument_restorable_selector",
                  [doc respondsToSelector:@selector(invalidateRestorableState)] ? 1 : 0, 1);

        /* Text layout, accessibility and immutable attribute behavior */
        NSTextStorage *layoutStorage = [[NSTextStorage alloc] initWithString:@"abc\ndef"];
        NSLayoutManager *layoutMgr = [[NSLayoutManager alloc] init];
        NSTextContainer *layoutContainer =
            [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(100, 100)];
        [layoutMgr addTextContainer:layoutContainer];
        [layoutStorage addLayoutManager:layoutMgr];
        check_int("lm_layout_options_zero", (long)[layoutMgr layoutOptions], 0);
        [layoutMgr ensureLayoutForCharacterRange:NSMakeRange(0, [layoutStorage length])];
        check_int("lm_ensure_glyphs_count", [layoutMgr numberOfGlyphs] > 0 ? 1 : 0, 1);

        NSTextView *layoutTextView = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
        [layoutTextView setString:@"abc\ndef"];
        check_int("textview_baseline_delta_zero",
                  [layoutTextView baselineDeltaForCharacterAtIndex:0] == 0.0 ? 1 : 0, 1);
        [layoutTextView setBaseWritingDirection:NSWritingDirectionRightToLeft];
        check_int("textview_base_direction_rtl", (long)[layoutTextView baseWritingDirection],
                  NSWritingDirectionRightToLeft);
        [layoutTextView setContinuousSpellCheckingEnabled:YES];
        [layoutTextView setGrammarCheckingEnabled:YES];
        [layoutTextView setAutomaticSpellingCorrectionEnabled:YES];
        check_int("textview_text_flags_yes",
                  ([layoutTextView isContinuousSpellCheckingEnabled] &&
                   [layoutTextView isGrammarCheckingEnabled] &&
                   [layoutTextView isAutomaticSpellingCorrectionEnabled])
                      ? 1
                      : 0,
                  1);
        [layoutTextView setContinuousSpellCheckingEnabled:NO];
        [layoutTextView setGrammarCheckingEnabled:NO];
        [layoutTextView setAutomaticSpellingCorrectionEnabled:NO];
        check_int("textview_text_flags_no",
                  (![layoutTextView isContinuousSpellCheckingEnabled] &&
                   ![layoutTextView isGrammarCheckingEnabled] &&
                   ![layoutTextView isAutomaticSpellingCorrectionEnabled])
                      ? 1
                      : 0,
                  1);
        check_int("ax_selector_allowed",
                  [layoutTextView isAccessibilitySelectorAllowed:@selector(accessibilityLabel)] ? 1
                                                                                                : 0,
                  1);
        check_str("ax_string_for_range",
                  [layoutTextView accessibilityStringForRange:NSMakeRange(0, 3)], "abc");
        check_int("ax_line_for_index", (long)[layoutTextView accessibilityLineForIndex:5], 1);
        NSRange axLineRange = [layoutTextView accessibilityRangeForLine:1];
        check_int("ax_range_for_line",
                  (axLineRange.location == 4 && axLineRange.length == 3) ? 1 : 0, 1);
        NSAttributedString *axAttr =
            [layoutTextView accessibilityAttributedStringForRange:NSMakeRange(0, 3)];
        check_str("ax_attributed_range", [axAttr string], "abc");
        check_int("ax_rtf_nonempty",
                  [[layoutTextView accessibilityRTFForRange:NSMakeRange(0, 3)] length] > 0 ? 1 : 0,
                  1);
        NSTableView *axTable = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
        NSTableColumn *axColumn = [[NSTableColumn alloc] initWithIdentifier:@"c"];
        [axTable addTableColumn:axColumn];
        check_int("ax_cell_out_of_range_nil",
                  [axTable accessibilityCellForColumn:0 row:0] == nil ? 1 : 0, 1);

        NSSpellChecker *spell = [NSSpellChecker sharedSpellChecker];
        [spell unlearnWord:@"Zqxjword"];
        check_int("spell_initial_unlearned", [spell hasLearnedWord:@"Zqxjword"] ? 1 : 0, 0);
        [spell learnWord:@"Zqxjword"];
        check_int("spell_learned", [spell hasLearnedWord:@"Zqxjword"] ? 1 : 0, 1);
        check_int("spell_learned_case_insensitive", [spell hasLearnedWord:@"zqxjword"] ? 1 : 0, 1);
        [spell unlearnWord:@"Zqxjword"];
        check_int("spell_unlearned", [spell hasLearnedWord:@"Zqxjword"] ? 1 : 0, 0);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-MODERN-ADDITIONS-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
