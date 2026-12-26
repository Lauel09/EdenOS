/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSSharingServicePickerToolbarItem delegate wiring. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_SHARING_SERVICE_PICKER_TOOLBAR_ITEM_H
@interface NSSharingServicePickerToolbarItem (OracleHostAdditions)
@property (readonly, getter=isShowing) BOOL showing;
- (void)share:(nullable id)sender;
@end
#endif

@interface OracleShareDelegate : NSObject <NSSharingServicePickerToolbarItemDelegate>
@property int itemsCalls;
@property int validateCalls;
@property (strong) NSArray *items;
@end

@implementation OracleShareDelegate
- (NSArray *)itemsForSharingServicePickerToolbarItem:
    (NSSharingServicePickerToolbarItem *)pickerToolbarItem {
    (void)pickerToolbarItem;
    _itemsCalls++;
    return _items ?: @[];
}
- (BOOL)validateToolbarItem:(NSToolbarItem *)item {
    (void)item;
    _validateCalls++;
    return YES;
}
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSSharingServicePickerToolbarItem *item =
            [[NSSharingServicePickerToolbarItem alloc] initWithItemIdentifier:@"com.edenos.share"];
        check(item != nil, "init_non_nil");
        check([item isKindOfClass:[NSSharingServicePickerToolbarItem class]], "init_class");
        check(item.delegate == nil, "delegate_default_nil");
        check(!item.isShowing, "showing_default_no");
        check([item respondsToSelector:@selector(share:)], "responds_share");

        OracleShareDelegate *delegate = [[OracleShareDelegate alloc] init];
        item.delegate = delegate;
        check(item.delegate == delegate, "delegate_stored");
        check(delegate.itemsCalls == 1, "delegate_pulled_on_assignment");
        check(delegate.validateCalls == 0, "validate_not_called_on_assignment");
        check(!item.isShowing, "assignment_keeps_not_showing");

        item.delegate = nil;
        check(item.delegate == nil, "delegate_nil_clears");
        check(delegate.itemsCalls == 1, "nil_assignment_no_pull");
    }
    printf("SUMMARY appkit_nssharingservicepickertoolbaritem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
