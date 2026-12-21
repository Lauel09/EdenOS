/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSView+LayoutHosting.m — NSView hosting hooks for SwiftUI NSHostingView:
 * displayLinkWithTarget:selector: and NSViewController viewWillLayout/viewDidLayout
 * dispatch around -[NSView layoutSubtreeIfNeeded].
 *
 * Note: needsLayout, setNeedsLayout:, layout, layoutSubtreeIfNeeded,
 * intrinsicContentSize, invalidateIntrinsicContentSize, and fittingSize are
 * implemented in NSView+AutoLayout.m; viewDidChangeEffectiveAppearance is
 * implemented in NSApplication.m. This category augments them without
 * duplicating any selector definitions.
 */

#import <AppKit/NSView+LayoutHosting.h>
#import <AppKit/NSView+AutoLayout.h>
#import <AppKit/NSViewController+Hosting.h>
#import <objc/runtime.h>

static char kEdenOwningViewControllerKey;

@implementation NSView (LayoutHosting)

+ (void)load
{
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        Method orig = class_getInstanceMethod(self, @selector(layoutSubtreeIfNeeded));
        Method swiz = class_getInstanceMethod(self, @selector(_eden_hosting_layoutSubtreeIfNeeded));
        if (orig != NULL && swiz != NULL) {
            method_exchangeImplementations(orig, swiz);
        }
    });
}

- (void)_eden_hosting_layoutSubtreeIfNeeded
{
    NSViewController *vc = [self _eden_owningViewController];
    BOOL willLayout = (vc != nil && [self needsLayout]);
    if (willLayout) {
        [vc viewWillLayout];
    }
    // Calls original -[NSView layoutSubtreeIfNeeded] (which invokes subclass -[NSView layout]).
    [self _eden_hosting_layoutSubtreeIfNeeded];
    if (willLayout) {
        [vc viewDidLayout];
    }
}

- (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)selector
{
    return [CADisplayLink displayLinkWithTarget:target selector:selector];
}

- (NSViewController *)_eden_owningViewController
{
    return objc_getAssociatedObject(self, &kEdenOwningViewControllerKey);
}

- (void)_eden_setOwningViewController:(NSViewController *)viewController
{
    objc_setAssociatedObject(self,
                             &kEdenOwningViewControllerKey,
                             viewController,
                             OBJC_ASSOCIATION_ASSIGN);
}

@end
