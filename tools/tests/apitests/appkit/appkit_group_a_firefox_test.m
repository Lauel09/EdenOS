/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/message.h>
#include <stdio.h>

@interface EdenGroupATargetResponder : NSResponder
@property (nonatomic, assign) BOOL gotTabletProximity;
@property (nonatomic, assign) BOOL gotQuickLook;
@property (nonatomic, assign) BOOL gotShowContextMenu;
@end

@implementation EdenGroupATargetResponder
- (void)tabletProximity:(NSEvent *)event {
    (void)event;
    self.gotTabletProximity = YES;
}
- (void)quickLookWithEvent:(NSEvent *)event {
    (void)event;
    self.gotQuickLook = YES;
}
- (void)showContextMenuForSelection:(id)sender {
    (void)sender;
    self.gotShowContextMenu = YES;
}
@end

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

        NSResponder *resp = [[NSResponder alloc] init];
        NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 200)
                                                    styleMask:NSWindowStyleMaskTitled
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];

        id (*msgId)(id, SEL) = (id (*)(id, SEL))objc_msgSend;
        void (*msgSetId)(id, SEL, id) = (void (*)(id, SEL, id))objc_msgSend;

        SEL selUA = @selector(userActivity);
        SEL selSetUA = @selector(setUserActivity:);
        SEL selCustomActions = @selector(accessibilityCustomActions);
        SEL selCustomContent = NSSelectorFromString(@"accessibilityCustomContent");
        SEL selWillOpen = @selector(willOpenMenu:withEvent:);
        SEL selDidClose = @selector(didCloseMenu:withEvent:);
        SEL selShowCtx = @selector(showContextMenuForSelection:);
        SEL selTablet = @selector(tabletProximity:);
        SEL selQuickLook = @selector(quickLookWithEvent:);

        /* userActivity default nil on NSResponder and NSWindow */
        check("responder_user_activity_default_nil", msgId(resp, selUA) == nil);
        check("window_user_activity_default_nil", msgId(win, selUA) == nil);

        /* userActivity roundtrip with a real NSUserActivity instance */
        NSUserActivity *ua =
            [[NSUserActivity alloc] initWithActivityType:@"org.mozilla.firefox.test"];
        msgSetId(win, selSetUA, ua);
        check("window_user_activity_roundtrip", msgId(win, selUA) == ua);
        msgSetId(win, selSetUA, nil);
        check("window_user_activity_clear", msgId(win, selUA) == nil);
        [ua invalidate];
        [ua release];

        /* accessibilityCustomActions / accessibilityCustomContent default nil on NSResponder & NSView */
        check("responder_custom_actions_nil", msgId(resp, selCustomActions) == nil);
        check("view_custom_actions_nil", msgId(view, selCustomActions) == nil);
        check("responder_custom_content_nil",
              [resp respondsToSelector:selCustomContent] && msgId(resp, selCustomContent) == nil);
        check("view_custom_content_nil",
              [view respondsToSelector:selCustomContent] && msgId(view, selCustomContent) == nil);

        /* Menu hooks exist and do not throw */
        void (*msgMenu)(id, SEL, NSMenu *, NSEvent *) =
            (void (*)(id, SEL, NSMenu *, NSEvent *))objc_msgSend;
        BOOL menuOk =
            ([view respondsToSelector:selWillOpen] && [view respondsToSelector:selDidClose]);
        if (menuOk) {
            msgMenu(view, selWillOpen, nil, nil);
            msgMenu(view, selDidClose, nil, nil);
        }
        check("view_menu_hooks", menuOk);

        /* Forwarding checks */
        EdenGroupATargetResponder *target = [[EdenGroupATargetResponder alloc] init];
        [resp setNextResponder:target];
        [view setNextResponder:target];

        msgSetId(resp, selTablet, nil);
        msgSetId(resp, selQuickLook, nil);
        msgSetId(view, selShowCtx, nil);

        check("responder_forwards_tablet_proximity", target.gotTabletProximity == YES);
        check("responder_forwards_quick_look", target.gotQuickLook == YES);
        check("view_forwards_show_context_menu", target.gotShowContextMenu == YES);

        [target release];
        [win release];
        [view release];
        [resp release];
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-GROUP-A-FIREFOX-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
