/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p8_appkit_4b_toolbar_test.m -- Host-first macOS & EdenOS dual-arch
 * parity test for P8-APPKIT-4b:
 *   - NSWindow toolbarStyle, titleVisibility, titlebarAppearsTransparent,
 *     titlebarSeparatorStyle, and NSWindowStyleMaskFullSizeContentView
 *   - NSToolbar centeredItemIdentifiers / centeredItemIdentifier
 *   - NSToolbarItem navigational, bordered, title, possibleLabels,
 *     and visibilityPriority
 *   - NSTrackingSeparatorToolbarItem tracking NSSplitView dividerIndex
 *   - NSSearchToolbarItem searchField, resignsFirstResponderWithCancel,
 *     preferredWidthForSearchField, beginSearchInteraction / endSearchInteraction
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int gFails = 0;

static void check_int(const char *key, long long val) {
    printf("CHECK %s: %lld\n", key, val);
}

static void check_dbl(const char *key, double val) {
    printf("CHECK %s: %.2f\n", key, val);
}

static void check_str(const char *key, NSString *val) {
    printf("CHECK %s: %s\n", key, val ? [val UTF8String] : "(null)");
}

static void check_cond(const char *key, BOOL cond) {
    printf("CHECK %s: %d\n", key, cond ? 1 : 0);
    if (!cond) {
        gFails++;
    }
}

@interface P8ToolbarDelegate : NSObject <NSToolbarDelegate> {
  @public
    NSSplitView *splitView;
    NSTrackingSeparatorToolbarItem *trackingItem;
    NSSearchToolbarItem *searchItem;
    NSToolbarItem *navItem;
    NSToolbarItem *centerItem;
}
@end

@implementation P8ToolbarDelegate

- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return @[
        @"navItem", @"trackSep", @"centerItem", NSToolbarFlexibleSpaceItemIdentifier, @"searchItem"
    ];
}

- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    return [self toolbarDefaultItemIdentifiers:toolbar];
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier
    willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;
    if ([itemIdentifier isEqualToString:@"navItem"]) {
        if (!navItem) {
            navItem = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
            [navItem setLabel:@"Back"];
            [navItem setTitle:@"Back"];
            [navItem setNavigational:YES];
            [navItem setBordered:YES];
            [navItem setVisibilityPriority:NSToolbarItemVisibilityPriorityHigh];
        }
        return navItem;
    }
    if ([itemIdentifier isEqualToString:@"trackSep"]) {
        if (!trackingItem) {
            trackingItem = [[NSTrackingSeparatorToolbarItem
                trackingSeparatorToolbarItemWithIdentifier:itemIdentifier
                                                 splitView:splitView
                                              dividerIndex:0] retain];
        }
        return trackingItem;
    }
    if ([itemIdentifier isEqualToString:@"centerItem"]) {
        if (!centerItem) {
            centerItem = [[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
            [centerItem setLabel:@"Document"];
            [centerItem setTitle:@"Document"];
            [centerItem setPossibleLabels:[NSSet setWithObjects:@"Doc", @"Document", nil]];
        }
        return centerItem;
    }
    if ([itemIdentifier isEqualToString:@"searchItem"]) {
        if (!searchItem) {
            searchItem = [[NSSearchToolbarItem alloc] initWithItemIdentifier:itemIdentifier];
            [searchItem setLabel:@"Search"];
        }
        return searchItem;
    }
    return nil;
}

- (void)dealloc {
    [trackingItem release];
    [searchItem release];
    [navItem release];
    [centerItem release];
    [super dealloc];
}

@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Exact ABI constants & enums */
        check_int("mask_fullsize_content", (long long)NSWindowStyleMaskFullSizeContentView);
        check_int("enum_title_vis_visible", (long long)NSWindowTitleVisible);
        check_int("enum_title_vis_hidden", (long long)NSWindowTitleHidden);
        check_int("enum_tb_style_auto", (long long)NSWindowToolbarStyleAutomatic);
        check_int("enum_tb_style_expanded", (long long)NSWindowToolbarStyleExpanded);
        check_int("enum_tb_style_pref", (long long)NSWindowToolbarStylePreference);
        check_int("enum_tb_style_unified", (long long)NSWindowToolbarStyleUnified);
        check_int("enum_tb_style_unified_compact", (long long)NSWindowToolbarStyleUnifiedCompact);
        check_int("enum_sep_auto", (long long)NSTitlebarSeparatorStyleAutomatic);
        check_int("enum_sep_none", (long long)NSTitlebarSeparatorStyleNone);
        check_int("enum_sep_line", (long long)NSTitlebarSeparatorStyleLine);
        check_int("enum_sep_shadow", (long long)NSTitlebarSeparatorStyleShadow);
        check_int("enum_vis_std", (long long)NSToolbarItemVisibilityPriorityStandard);
        check_int("enum_vis_low", (long long)NSToolbarItemVisibilityPriorityLow);
        check_int("enum_vis_high", (long long)NSToolbarItemVisibilityPriorityHigh);
        check_int("enum_vis_user", (long long)NSToolbarItemVisibilityPriorityUser);

        /* 2. NSWindow toolbar style & titlebar properties */
        NSWindowStyleMask mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                 NSWindowStyleMaskResizable | NSWindowStyleMaskFullSizeContentView;
        NSWindow *win = [[[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 720, 480)
                                                     styleMask:mask
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO] autorelease];
        check_cond("win_has_fullsize_mask",
                   ([win styleMask] & NSWindowStyleMaskFullSizeContentView) != 0);
        check_int("win_default_tb_style", (long long)[win toolbarStyle]);
        check_int("win_default_title_vis", (long long)[win titleVisibility]);
        check_int("win_default_transparent", [win titlebarAppearsTransparent] ? 1 : 0);
        check_int("win_default_sep_style", (long long)[win titlebarSeparatorStyle]);

        /* Set up vertical NSSplitView inside window */
        NSSplitView *sv =
            [[[NSSplitView alloc] initWithFrame:NSMakeRect(0, 0, 720, 480)] autorelease];
        [sv setVertical:YES];
        [sv setDividerStyle:NSSplitViewDividerStyleThin];
        NSView *sidebarPane =
            [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 480)] autorelease];
        NSView *contentPane =
            [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 519, 480)] autorelease];
        [sv addArrangedSubview:sidebarPane];
        [sv addArrangedSubview:contentPane];
        [sv adjustSubviews];
        [[win contentView] addSubview:sv];

        /* 3. NSToolbar centered items & delegate population */
        P8ToolbarDelegate *del = [[[P8ToolbarDelegate alloc] init] autorelease];
        del->splitView = sv;
        NSToolbar *tb = [[[NSToolbar alloc] initWithIdentifier:@"org.edenos.p8.4b.tb"] autorelease];
        check_cond("tb_default_centered_nonnil", [tb centeredItemIdentifiers] != nil);
        check_int("tb_default_centered_count", (long long)[[tb centeredItemIdentifiers] count]);
        check_cond("tb_default_centered_single_nil", [tb centeredItemIdentifier] == nil);

        [tb setCenteredItemIdentifier:@"centerItem"];
        check_int("tb_centered_single_count", (long long)[[tb centeredItemIdentifiers] count]);
        check_cond("tb_centered_single_contains",
                   [[tb centeredItemIdentifiers] containsObject:@"centerItem"]);
        check_str("tb_centered_single_get", [tb centeredItemIdentifier]);

        [tb setCenteredItemIdentifiers:[NSSet setWithObjects:@"navItem", @"centerItem", nil]];
        check_int("tb_centered_multi_count", (long long)[[tb centeredItemIdentifiers] count]);
        check_cond("tb_centered_multi_has_nav",
                   [[tb centeredItemIdentifiers] containsObject:@"navItem"]);
        check_cond("tb_centered_multi_has_center",
                   [[tb centeredItemIdentifiers] containsObject:@"centerItem"]);
        check_cond("tb_centered_multi_single_nonnil", [tb centeredItemIdentifier] != nil);

        [tb setCenteredItemIdentifier:nil];
        check_int("tb_centered_cleared_count", (long long)[[tb centeredItemIdentifiers] count]);
        check_cond("tb_centered_cleared_single_nil", [tb centeredItemIdentifier] == nil);

        [tb setCenteredItemIdentifier:@"centerItem"];
        [tb setDelegate:del];
        [win setToolbar:tb];
        check_cond("win_toolbar_attached", [win toolbar] == tb);
        check_int("tb_items_count", (long long)[[tb items] count]);

        /* Cycle all toolbarStyle / titleVisibility / transparency / separatorStyle modes */
        [win setToolbarStyle:NSWindowToolbarStyleUnified];
        check_int("win_tb_style_unified", (long long)[win toolbarStyle]);
        [win setToolbarStyle:NSWindowToolbarStyleUnifiedCompact];
        check_int("win_tb_style_compact", (long long)[win toolbarStyle]);
        [win setToolbarStyle:NSWindowToolbarStyleExpanded];
        check_int("win_tb_style_expanded", (long long)[win toolbarStyle]);
        [win setToolbarStyle:NSWindowToolbarStylePreference];
        check_int("win_tb_style_pref", (long long)[win toolbarStyle]);
        [win setToolbarStyle:NSWindowToolbarStyleUnified];

        [win setTitleVisibility:NSWindowTitleHidden];
        check_int("win_title_hidden", (long long)[win titleVisibility]);
        [win setTitlebarAppearsTransparent:YES];
        check_int("win_transparent_yes", [win titlebarAppearsTransparent] ? 1 : 0);
        [win setTitlebarSeparatorStyle:NSTitlebarSeparatorStyleNone];
        check_int("win_sep_none", (long long)[win titlebarSeparatorStyle]);
        [win setTitlebarSeparatorStyle:NSTitlebarSeparatorStyleLine];
        check_int("win_sep_line", (long long)[win titlebarSeparatorStyle]);
        [win setTitlebarSeparatorStyle:NSTitlebarSeparatorStyleShadow];
        check_int("win_sep_shadow", (long long)[win titlebarSeparatorStyle]);

        /* 4. NSToolbarItem modern properties & copy */
        NSToolbarItem *freshItem =
            [[[NSToolbarItem alloc] initWithItemIdentifier:@"fresh"] autorelease];
        check_int("item_default_nav", [freshItem isNavigational] ? 1 : 0);
        check_int("item_default_bordered", [freshItem isBordered] ? 1 : 0);
        check_str("item_default_title", [freshItem title]);
        check_int("item_default_possible_count", (long long)[[freshItem possibleLabels] count]);
        check_int("item_default_vis_prio", (long long)[freshItem visibilityPriority]);
        [freshItem setBordered:YES];
        check_int("item_bordered_yes", [freshItem isBordered] ? 1 : 0);

        check_int("nav_item_nav", [del->navItem isNavigational] ? 1 : 0);
        check_int("nav_item_bordered", [del->navItem isBordered] ? 1 : 0);
        check_str("nav_item_title", [del->navItem title]);
        check_int("nav_item_vis_prio", (long long)[del->navItem visibilityPriority]);
        check_int("center_item_possible_count",
                  (long long)[[del->centerItem possibleLabels] count]);
        check_cond("center_item_possible_has_doc",
                   [[del->centerItem possibleLabels] containsObject:@"Doc"]);

        NSToolbarItem *copiedItem = [[del->navItem copy] autorelease];
        check_int("copy_item_nav", [copiedItem isNavigational] ? 1 : 0);
        check_int("copy_item_bordered", [copiedItem isBordered] ? 1 : 0);
        check_str("copy_item_title", [copiedItem title]);
        check_int("copy_item_vis_prio", (long long)[copiedItem visibilityPriority]);

        /* 5. NSTrackingSeparatorToolbarItem */
        NSTrackingSeparatorToolbarItem *ts = del->trackingItem;
        check_cond("ts_is_toolbar_item", [ts isKindOfClass:[NSToolbarItem class]]);
        check_str("ts_identifier", [ts itemIdentifier]);
        check_cond("ts_splitview_match", [ts splitView] == sv);
        check_int("ts_divider_index_0", (long long)[ts dividerIndex]);
        [ts setDividerIndex:1];
        check_int("ts_divider_index_1", (long long)[ts dividerIndex]);
        [ts setDividerIndex:0];
        [sv setPosition:240.0 ofDividerAtIndex:0];
        check_int("ts_after_resize_idx", (long long)[ts dividerIndex]);

        /* 6. NSSearchToolbarItem */
        NSSearchToolbarItem *si = del->searchItem;
        check_cond("si_is_toolbar_item", [si isKindOfClass:[NSToolbarItem class]]);
        check_cond("si_search_field_nonnil", [si searchField] != nil);
        check_cond("si_search_field_class", [[si searchField] isKindOfClass:[NSSearchField class]]);
        check_int("si_default_resigns", [si resignsFirstResponderWithCancel] ? 1 : 0);
        check_dbl("si_default_pref_width", (double)[si preferredWidthForSearchField]);

        [si setResignsFirstResponderWithCancel:NO];
        [si setPreferredWidthForSearchField:280.0];
        check_int("si_custom_resigns", [si resignsFirstResponderWithCancel] ? 1 : 0);
        check_dbl("si_custom_pref_width", (double)[si preferredWidthForSearchField]);

        [si beginSearchInteraction];
        [si endSearchInteraction];
        check_cond("si_after_interaction_field_nonnil", [si searchField] != nil);

        NSSearchField *customSF =
            [[[NSSearchField alloc] initWithFrame:NSMakeRect(0, 0, 160, 24)] autorelease];
        [si setSearchField:customSF];
        check_cond("si_custom_field_match", [si searchField] == customSF);

        [win setToolbar:nil];
    }
    printf("PROBE_DONE FAILS=%d\n", gFails);
    return gFails == 0 ? 0 : 1;
}
