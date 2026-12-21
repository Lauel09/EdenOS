/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSViewController+Hosting.m — NSViewController hosting and containment
 * contract (preferredContentSize, viewWillLayout/viewDidLayout, child VC
 * containment, and view controller transitions).
 */

#import <AppKit/NSViewController+Hosting.h>
#import <AppKit/NSView+LayoutHosting.h>
#import <objc/runtime.h>

static char kEdenPreferredContentSizeKey;
static char kEdenParentViewControllerKey;
static char kEdenChildViewControllersKey;

@implementation NSViewController (Hosting)

+ (void)load
{
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        Method origSetView = class_getInstanceMethod(self, @selector(setView:));
        Method swizSetView = class_getInstanceMethod(self, @selector(_eden_hosting_setView:));
        if (origSetView != NULL && swizSetView != NULL) {
            method_exchangeImplementations(origSetView, swizSetView);
        }
    });
}

- (void)_eden_hosting_setView:(NSView *)newView
{
    NSView *oldView = _view;
    if (oldView != nil && [oldView _eden_owningViewController] == self) {
        [oldView _eden_setOwningViewController:nil];
    }
    // Calls original -[NSViewController setView:]
    [self _eden_hosting_setView:newView];
    if (newView != nil) {
        [newView _eden_setOwningViewController:self];
    }
}

- (NSSize)preferredContentSize
{
    NSValue *val = objc_getAssociatedObject(self, &kEdenPreferredContentSizeKey);
    if (val != nil) {
        return [val sizeValue];
    }
    return NSZeroSize;
}

- (void)setPreferredContentSize:(NSSize)preferredContentSize
{
    NSSize oldSize = [self preferredContentSize];
    if (NSEqualSizes(oldSize, preferredContentSize)) {
        return;
    }
    NSValue *val = [NSValue valueWithSize:preferredContentSize];
    objc_setAssociatedObject(self,
                             &kEdenPreferredContentSizeKey,
                             val,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    NSViewController *parent = [self parentViewController];
    if (parent != nil) {
        [parent preferredContentSizeDidChangeForViewController:self];
    }
}

- (void)preferredContentSizeDidChangeForViewController:(NSViewController *)viewController
{
    (void)viewController;
}

- (void)viewWillLayout
{
    // Subclasses (e.g., NSHostingController) override to update hosted layout before view layout.
}

- (void)viewDidLayout
{
    // Subclasses (e.g., NSHostingController) override to react after view layout completes.
}

- (NSMutableArray *)_eden_mutableChildrenCreateIfNeeded:(BOOL)create
{
    NSMutableArray *children = objc_getAssociatedObject(self, &kEdenChildViewControllersKey);
    if (children == nil && create) {
        children = [NSMutableArray array];
        objc_setAssociatedObject(self,
                                 &kEdenChildViewControllersKey,
                                 children,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return children;
}

- (void)_eden_setParentViewController:(NSViewController *)parent
{
    objc_setAssociatedObject(self,
                             &kEdenParentViewControllerKey,
                             parent,
                             OBJC_ASSOCIATION_ASSIGN);
}

- (NSViewController *)parentViewController
{
    return objc_getAssociatedObject(self, &kEdenParentViewControllerKey);
}

- (NSArray *)childViewControllers
{
    NSMutableArray *children = [self _eden_mutableChildrenCreateIfNeeded:NO];
    if (children == nil) {
        return [NSArray array];
    }
    return [[children copy] autorelease];
}

- (void)setChildViewControllers:(NSArray *)childViewControllers
{
    NSMutableArray *existing = [self _eden_mutableChildrenCreateIfNeeded:YES];
    while ([existing count] > 0) {
        [self removeChildViewControllerAtIndex:(NSInteger)([existing count] - 1)];
    }
    for (NSViewController *child in childViewControllers) {
        [self addChildViewController:child];
    }
}

- (void)addChildViewController:(NSViewController *)childViewController
{
    if (childViewController == nil) {
        return;
    }
    NSMutableArray *children = [self _eden_mutableChildrenCreateIfNeeded:YES];
    [self insertChildViewController:childViewController atIndex:(NSInteger)[children count]];
}

- (void)insertChildViewController:(NSViewController *)childViewController atIndex:(NSInteger)index
{
    if (childViewController == nil || childViewController == self) {
        return;
    }
    NSViewController *oldParent = [childViewController parentViewController];
    if (oldParent != nil) {
        [childViewController removeFromParentViewController];
    }
    NSMutableArray *children = [self _eden_mutableChildrenCreateIfNeeded:YES];
    NSUInteger count = [children count];
    NSUInteger clamped = (index < 0) ? 0 : ((NSUInteger)index > count ? count : (NSUInteger)index);
    [children insertObject:childViewController atIndex:clamped];
    [childViewController _eden_setParentViewController:self];
}

- (void)removeChildViewControllerAtIndex:(NSInteger)index
{
    NSMutableArray *children = [self _eden_mutableChildrenCreateIfNeeded:NO];
    if (children == nil || index < 0 || (NSUInteger)index >= [children count]) {
        return;
    }
    NSViewController *child = [[children objectAtIndex:(NSUInteger)index] retain];
    [child _eden_setParentViewController:nil];
    [children removeObjectAtIndex:(NSUInteger)index];
    [child release];
}

- (void)removeFromParentViewController
{
    NSViewController *parent = [self parentViewController];
    if (parent == nil) {
        return;
    }
    NSMutableArray *children = [parent _eden_mutableChildrenCreateIfNeeded:NO];
    if (children != nil) {
        NSUInteger idx = [children indexOfObjectIdenticalTo:self];
        if (idx != NSNotFound) {
            [parent removeChildViewControllerAtIndex:(NSInteger)idx];
            return;
        }
    }
    [self _eden_setParentViewController:nil];
}

- (void)transitionFromViewController:(NSViewController *)fromViewController
                    toViewController:(NSViewController *)toViewController
                             options:(NSViewControllerTransitionOptions)options
                   completionHandler:(void (^)(void))completion
{
    (void)options;
    if (fromViewController == nil || toViewController == nil || fromViewController == toViewController) {
        if (completion != NULL) {
            completion();
        }
        return;
    }

    NSView *fromView = [fromViewController view];
    NSView *toView = [toViewController view];
    NSView *superview = [fromView superview];

    if ([fromViewController respondsToSelector:@selector(viewWillDisappear)]) {
        [fromViewController viewWillDisappear];
    }
    if ([toViewController respondsToSelector:@selector(viewWillAppear)]) {
        [toViewController viewWillAppear];
    }

    if (superview != nil && toView != nil) {
        [toView setFrame:[fromView frame]];
        [superview addSubview:toView];
    }
    [fromView removeFromSuperview];

    if ([fromViewController respondsToSelector:@selector(viewDidDisappear)]) {
        [fromViewController viewDidDisappear];
    }
    if ([toViewController respondsToSelector:@selector(viewDidAppear)]) {
        [toViewController viewDidAppear];
    }

    if (completion != NULL) {
        completion();
    }
}

@end
