/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTableViewRowAction state, handler and copy. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSTableViewRowAction (OraclePrivate)
@property BOOL allowsFullSwipe;
@end

typedef void (^OracleRowActionHandler)(NSTableViewRowAction *action, NSInteger row);

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        __block NSInteger firedRow = -1;
        NSTableViewRowAction *action = [NSTableViewRowAction
            rowActionWithStyle:NSTableViewRowActionStyleDestructive
                         title:@"Delete"
                       handler:^(NSTableViewRowAction *rowAction, NSInteger row) {
                           (void)rowAction;
                           firedRow = row;
                       }];
        check(action.style == NSTableViewRowActionStyleDestructive, "destructive_style");
        check([action.title isEqualToString:@"Delete"], "title_set");
        OracleRowActionHandler handler = (OracleRowActionHandler)[action valueForKey:@"handler"];
        check(handler != nil, "handler_stored");
        check(action.allowsFullSwipe, "allows_full_swipe_default");

        handler(action, 7);
        check(firedRow == 7, "handler_receives_row");

        action.allowsFullSwipe = NO;
        NSColor *color = [NSColor redColor];
        action.backgroundColor = color;
        check(!action.allowsFullSwipe, "allows_full_swipe_cleared");
        check(action.backgroundColor == color, "background_color_set");

        action.title = @"Trash";
        check([action.title isEqualToString:@"Trash"], "title_changed");
        NSImage *image = [[NSImage alloc] init];
        action.image = image;
        check(action.image == image, "image_set");

        NSTableViewRowAction *more = [NSTableViewRowAction
            rowActionWithStyle:NSTableViewRowActionStyleRegular
                         title:@"More"
                       handler:^(NSTableViewRowAction *rowAction, NSInteger row) {
                           (void)rowAction;
                           (void)row;
                       }];
        check(more.style == NSTableViewRowActionStyleRegular, "regular_style");

        NSTableViewRowAction *copied = [action copy];
        check(copied.style == NSTableViewRowActionStyleDestructive && !copied.allowsFullSwipe,
              "copy_carries_style_and_flags");
        check(copied.backgroundColor == color, "copy_carries_background_color");
        OracleRowActionHandler copiedHandler =
            (OracleRowActionHandler)[copied valueForKey:@"handler"];
        check(copiedHandler != nil, "copy_keeps_handler");
        copiedHandler(copied, 9);
        check(firedRow == 9, "copy_handler_receives_row");
    }
    printf("SUMMARY appkit_nstableviewrowaction_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
