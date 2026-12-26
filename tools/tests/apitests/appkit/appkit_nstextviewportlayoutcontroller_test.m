/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextViewportLayoutController delegation. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface AppKitViewportOracleDelegate : NSObject <NSTextViewportLayoutControllerDelegate>
@property int boundsCalls;
@property int configureCalls;
@property int willCalls;
@property int didCalls;
@property CGRect bounds;
@end

@implementation AppKitViewportOracleDelegate
- (CGRect)viewportBoundsForTextViewportLayoutController:
    (NSTextViewportLayoutController *)controller {
    (void)controller;
    _boundsCalls++;
    return _bounds;
}
- (void)textViewportLayoutController:(NSTextViewportLayoutController *)controller
    configureRenderingSurfaceForTextLayoutFragment:(NSTextLayoutFragment *)fragment {
    (void)controller;
    (void)fragment;
    _configureCalls++;
}
- (void)textViewportLayoutControllerWillLayout:(NSTextViewportLayoutController *)controller {
    (void)controller;
    _willCalls++;
}
- (void)textViewportLayoutControllerDidLayout:(NSTextViewportLayoutController *)controller {
    (void)controller;
    _didCalls++;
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
        NSTextLayoutManager *layoutManager = [[NSTextLayoutManager alloc] init];
        NSTextViewportLayoutController *controller =
            [[NSTextViewportLayoutController alloc] initWithTextLayoutManager:layoutManager];
        check(controller != nil, "init_non_nil");
        check([controller isKindOfClass:[NSTextViewportLayoutController class]], "init_class");
        check(controller.textLayoutManager == layoutManager, "layout_manager_identity");
        check(controller.delegate == nil, "delegate_default_nil");
        check(CGRectEqualToRect(controller.viewportBounds, CGRectZero), "bounds_zero_default");
        check(controller.viewportRange == nil, "range_nil_default");

        AppKitViewportOracleDelegate *delegate = [[AppKitViewportOracleDelegate alloc] init];
        delegate.bounds = CGRectMake(0, 0, 120, 80);
        controller.delegate = delegate;
        check(controller.delegate == delegate, "delegate_settable");

        NSTextContentStorage *storage = [[NSTextContentStorage alloc] init];
        storage.attributedString = [[NSAttributedString alloc] initWithString:@"Hello"];
        NSTextContainer *container =
            [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200, 200)];
        layoutManager.textContainer = container;
        [storage addTextLayoutManager:layoutManager];
        NSTextViewportLayoutController *managerViewport =
            layoutManager.textViewportLayoutController;
        check(managerViewport != nil, "manager_viewport_available");
        managerViewport.delegate = delegate;
        [managerViewport layoutViewport];
        check(CGRectEqualToRect(managerViewport.viewportBounds, CGRectMake(0, 0, 120, 80)),
              "layout_bounds_from_delegate");
        check(delegate.boundsCalls == 1, "delegate_bounds_called");
        check(delegate.configureCalls == 1, "delegate_configure_called");
        check(delegate.willCalls == 1, "delegate_will_called");
        check(delegate.didCalls == 1, "delegate_did_called");
        NSTextRange *launchedRange = managerViewport.viewportRange;
        check(launchedRange != nil && !launchedRange.isEmpty, "viewport_range_non_empty");

        [managerViewport adjustViewportByVerticalOffset:40];
        check(managerViewport.viewportBounds.origin.y == 40 &&
                  managerViewport.viewportBounds.size.width == 120 &&
                  managerViewport.viewportBounds.size.height == 80,
              "adjust_shifts_origin_down");
        check(managerViewport.viewportRange == launchedRange, "adjust_keeps_range");
        [managerViewport adjustViewportByVerticalOffset:-20];
        check(managerViewport.viewportBounds.origin.y == 20, "adjust_negative_shift");

        CGFloat anchor =
            [managerViewport relocateViewportToTextLocation:storage.documentRange.location];
        check(anchor == 0.0, "relocate_start_returns_zero");
        check(managerViewport.viewportBounds.origin.y == 0 &&
                  managerViewport.viewportBounds.size.width == 120 &&
                  managerViewport.viewportBounds.size.height == 80,
              "relocate_start_resets_origin");
        check(managerViewport.viewportRange != nil, "relocate_start_keeps_range");

        managerViewport.delegate = nil;
        [managerViewport layoutViewport];
        check(CGRectEqualToRect(managerViewport.viewportBounds, CGRectZero) &&
                  managerViewport.viewportRange == nil,
              "nil_delegate_resets_viewport");
    }
    printf("SUMMARY appkit_nstextviewportlayoutcontroller_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
