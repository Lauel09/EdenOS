/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/message.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        Class cursorCls = [NSCursor class];
        id (*msgId)(id, SEL) = (id (*)(id, SEL))objc_msgSend;
        id (*msgFrameResize)(id, SEL, NSUInteger, NSUInteger) =
            (id (*)(id, SEL, NSUInteger, NSUInteger))objc_msgSend;

        SEL sIBeamVert = @selector(IBeamCursorForVerticalLayout);
        SEL sColResize = @selector(columnResizeCursor);
        SEL sRowResize = @selector(rowResizeCursor);
        SEL sBusy = NSSelectorFromString(@"busyButClickableCursor");
        SEL sFrameResize = NSSelectorFromString(@"frameResizeCursorFromPosition:inDirections:");

        id cIBeamVert =
            [cursorCls respondsToSelector:sIBeamVert] ? msgId(cursorCls, sIBeamVert) : nil;
        id cCol = [cursorCls respondsToSelector:sColResize] ? msgId(cursorCls, sColResize) : nil;
        id cRow = [cursorCls respondsToSelector:sRowResize] ? msgId(cursorCls, sRowResize) : nil;
        id cBusy = [cursorCls respondsToSelector:sBusy] ? msgId(cursorCls, sBusy) : nil;
        id cFrame = [cursorCls respondsToSelector:sFrameResize]
                        ? msgFrameResize(cursorCls, sFrameResize, 1, 3)
                        : nil;

        check("cursor_ibeam_vertical", cIBeamVert != nil);
        check("cursor_column_resize", cCol != nil);
        check("cursor_row_resize", cRow != nil);
        check("cursor_busy_but_clickable", cBusy != nil);
        check("cursor_frame_resize", cFrame != nil);

        NSPopover *pop = [[NSPopover alloc] init];
        SEL sGetHide = NSSelectorFromString(@"shouldHideAnchor");
        SEL sSetHide = NSSelectorFromString(@"setShouldHideAnchor:");
        BOOL (*msgBool)(id, SEL) = (BOOL (*)(id, SEL))objc_msgSend;
        void (*msgSetBool)(id, SEL, BOOL) = (void (*)(id, SEL, BOOL))objc_msgSend;

        BOOL hasHide = [pop respondsToSelector:sGetHide] && [pop respondsToSelector:sSetHide];
        check("popover_should_hide_anchor_default_no", hasHide && msgBool(pop, sGetHide) == NO);
        if (hasHide) {
            msgSetBool(pop, sSetHide, YES);
            check("popover_should_hide_anchor_set_yes", msgBool(pop, sGetHide) == YES);
            msgSetBool(pop, sSetHide, NO);
            check("popover_should_hide_anchor_set_no", msgBool(pop, sGetHide) == NO);
        } else {
            check("popover_should_hide_anchor_set_yes", 0);
            check("popover_should_hide_anchor_set_no", 0);
        }
        [pop release];
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-GROUP-C-FIREFOX-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
