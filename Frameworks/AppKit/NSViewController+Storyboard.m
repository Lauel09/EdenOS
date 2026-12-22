/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSViewController+Storyboard.m -- Clean-room AppKit NSViewController
 * presentation APIs (modal, sheet, popover, custom animator) and
 * NSSeguePerforming dispatch.
 */

#import <AppKit/NSViewController+Storyboard.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSView.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSPopover.h>
#import <objc/runtime.h>

@interface NSObject (NSStoryboardSegueTemplateDispatch)
- (NSString *)identifier;
- (void)_performWithSource:(id)source sender:(id)sender;
@end

static char kVCPresentedControllersKey;
static char kVCPresentingControllerKey;
static char kVCPresentationAnimatorsKey;
static char kVCSegueTemplatesKey;

/* ========================================================================= */
/* Built-in Presentation Animators                                           */
/* ========================================================================= */

@interface _NSModalWindowPresentationAnimator : NSObject <NSViewControllerPresentationAnimator> {
    NSWindow *_modalWindow;
}
@end

@implementation _NSModalWindowPresentationAnimator

- (void)dealloc {
    [_modalWindow release];
    [super dealloc];
}

- (void)animatePresentationOfViewController:(NSViewController *)viewController
                         fromViewController:(NSViewController *)fromViewController {
    (void)fromViewController;
    if (!viewController) return;
    [viewController view];
    NSWindow *win = [NSWindow windowWithContentViewController:viewController];
    if (win) {
        [_modalWindow release];
        _modalWindow = [win retain];
        [win makeKeyAndOrderFront:fromViewController];
    }
}

- (void)animateDismissalOfViewController:(NSViewController *)viewController
                      fromViewController:(NSViewController *)fromViewController {
    (void)viewController;
    (void)fromViewController;
    if (_modalWindow) {
        [_modalWindow orderOut:nil];
        [_modalWindow setContentViewController:nil];
        [_modalWindow release];
        _modalWindow = nil;
    }
}

@end

@interface _NSSheetPresentationAnimator : NSObject <NSViewControllerPresentationAnimator> {
    NSWindow *_sheetWindow;
    NSWindow *_hostWindow;
}
@end

@implementation _NSSheetPresentationAnimator

- (void)dealloc {
    [_sheetWindow release];
    [_hostWindow release];
    [super dealloc];
}

- (void)animatePresentationOfViewController:(NSViewController *)viewController
                         fromViewController:(NSViewController *)fromViewController {
    if (!viewController) return;
    [viewController view];
    NSWindow *sheet = [NSWindow windowWithContentViewController:viewController];
    NSWindow *host = [[fromViewController view] window];
    [_sheetWindow release];
    _sheetWindow = [sheet retain];
    [_hostWindow release];
    _hostWindow = [host retain];
    if (sheet && host) {
        [NSApp beginSheet:sheet
           modalForWindow:host
            modalDelegate:nil
           didEndSelector:NULL
              contextInfo:NULL];
    } else if (sheet) {
        [sheet makeKeyAndOrderFront:fromViewController];
    }
}

- (void)animateDismissalOfViewController:(NSViewController *)viewController
                      fromViewController:(NSViewController *)fromViewController {
    (void)viewController;
    (void)fromViewController;
    if (_sheetWindow) {
        if (_hostWindow) {
            [NSApp endSheet:_sheetWindow];
        }
        [_sheetWindow orderOut:nil];
        [_sheetWindow setContentViewController:nil];
        [_sheetWindow release];
        _sheetWindow = nil;
    }
    [_hostWindow release];
    _hostWindow = nil;
}

@end

@interface _NSPopoverPresentationAnimator : NSObject <NSViewControllerPresentationAnimator> {
    NSRect _positioningRect;
    NSView *_positioningView;
    NSRectEdge _preferredEdge;
    NSPopoverBehavior _behavior;
    NSPopover *_popover;
}
- (instancetype)initWithPositioningRect:(NSRect)rect
                                 ofView:(NSView *)view
                          preferredEdge:(NSRectEdge)edge
                               behavior:(NSPopoverBehavior)behavior;
@end

@implementation _NSPopoverPresentationAnimator

- (instancetype)initWithPositioningRect:(NSRect)rect
                                 ofView:(NSView *)view
                          preferredEdge:(NSRectEdge)edge
                               behavior:(NSPopoverBehavior)behavior {
    self = [super init];
    if (self) {
        _positioningRect = rect;
        _positioningView = [view retain];
        _preferredEdge = edge;
        _behavior = behavior;
    }
    return self;
}

- (void)dealloc {
    [_positioningView release];
    [_popover release];
    [super dealloc];
}

- (void)animatePresentationOfViewController:(NSViewController *)viewController
                         fromViewController:(NSViewController *)fromViewController {
    (void)fromViewController;
    if (!viewController) return;
    [viewController view];
    NSPopover *pop = [[NSPopover alloc] init];
    [pop setContentViewController:viewController];
    [pop setBehavior:_behavior];
    [_popover release];
    _popover = pop;
    if (_positioningView && [_positioningView window]) {
        [pop showRelativeToRect:_positioningRect
                         ofView:_positioningView
                  preferredEdge:_preferredEdge];
    }
}

- (void)animateDismissalOfViewController:(NSViewController *)viewController
                      fromViewController:(NSViewController *)fromViewController {
    (void)viewController;
    (void)fromViewController;
    if (_popover) {
        [_popover close];
        [_popover setContentViewController:nil];
        [_popover release];
        _popover = nil;
    }
}

@end

/* ========================================================================= */
/* NSViewController (NSViewControllerPresentationAndSegues)                  */
/* ========================================================================= */

@implementation NSViewController (NSViewControllerPresentationAndSegues)

- (NSMutableArray *)_presentedViewControllersStorageCreating:(BOOL)create {
    NSMutableArray *arr = objc_getAssociatedObject(self, &kVCPresentedControllersKey);
    if (!arr && create) {
        arr = [NSMutableArray array];
        objc_setAssociatedObject(self, &kVCPresentedControllersKey, arr, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return arr;
}

- (NSMapTable *)_presentationAnimatorsStorageCreating:(BOOL)create {
    NSMapTable *map = objc_getAssociatedObject(self, &kVCPresentationAnimatorsKey);
    if (!map && create) {
        map = [NSMapTable mapTableWithKeyOptions:NSPointerFunctionsObjectPointerPersonality
                                    valueOptions:NSPointerFunctionsStrongMemory];
        objc_setAssociatedObject(self, &kVCPresentationAnimatorsKey, map, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return map;
}

- (NSArray *)presentedViewControllers {
    NSMutableArray *arr = [self _presentedViewControllersStorageCreating:NO];
    return arr ? [NSArray arrayWithArray:arr] : [NSArray array];
}

- (NSViewController *)presentingViewController {
    return objc_getAssociatedObject(self, &kVCPresentingControllerKey);
}

- (void)_setPresentingViewController:(NSViewController *)presenter {
    objc_setAssociatedObject(self, &kVCPresentingControllerKey, presenter, OBJC_ASSOCIATION_ASSIGN);
}

- (void)presentViewController:(NSViewController *)viewController
                     animator:(id<NSViewControllerPresentationAnimator>)animator {
    if (!viewController) {
        [NSException raise:NSInvalidArgumentException
                    format:@"presentViewController:animator: viewController must not be nil"];
    }
    if (!animator) {
        [NSException raise:NSInvalidArgumentException
                    format:@"presentViewController:animator: animator must not be nil"];
    }
    NSMutableArray *presented = [self _presentedViewControllersStorageCreating:YES];
    NSMapTable *animators = [self _presentationAnimatorsStorageCreating:YES];
    if ([presented indexOfObjectIdenticalTo:viewController] == NSNotFound) {
        [presented addObject:viewController];
    }
    [animators setObject:animator forKey:viewController];
    [viewController _setPresentingViewController:self];
    [animator animatePresentationOfViewController:viewController fromViewController:self];
}

- (void)dismissViewController:(NSViewController *)viewController {
    if (!viewController) return;
    NSMutableArray *presented = [self _presentedViewControllersStorageCreating:NO];
    if (!presented || [presented indexOfObjectIdenticalTo:viewController] == NSNotFound) {
        return;
    }
    NSMapTable *animators = [self _presentationAnimatorsStorageCreating:NO];
    id<NSViewControllerPresentationAnimator> animator = [[animators objectForKey:viewController] retain];
    [viewController retain];
    if (animator) {
        [animator animateDismissalOfViewController:viewController fromViewController:self];
    }
    [viewController _setPresentingViewController:nil];
    [animators removeObjectForKey:viewController];
    [presented removeObjectIdenticalTo:viewController];
    [animator release];
    [viewController release];
}

- (IBAction)dismissController:(id)sender {
    (void)sender;
    NSViewController *presenter = [self presentingViewController];
    if (presenter) {
        [presenter dismissViewController:self];
    }
}

- (void)presentViewControllerAsModalWindow:(NSViewController *)viewController {
    _NSModalWindowPresentationAnimator *animator = [[[_NSModalWindowPresentationAnimator alloc] init] autorelease];
    [self presentViewController:viewController animator:animator];
}

- (void)presentViewControllerAsSheet:(NSViewController *)viewController {
    _NSSheetPresentationAnimator *animator = [[[_NSSheetPresentationAnimator alloc] init] autorelease];
    [self presentViewController:viewController animator:animator];
}

- (void)presentViewController:(NSViewController *)viewController
      asPopoverRelativeToRect:(NSRect)positioningRect
                       ofView:(NSView *)positioningView
                preferredEdge:(NSRectEdge)preferredEdge
                     behavior:(NSPopoverBehavior)behavior {
    _NSPopoverPresentationAnimator *animator = [[[_NSPopoverPresentationAnimator alloc]
        initWithPositioningRect:positioningRect
                         ofView:positioningView
                  preferredEdge:preferredEdge
                       behavior:behavior] autorelease];
    [self presentViewController:viewController animator:animator];
}

- (void)presentViewController:(NSViewController *)viewController
      asPopoverRelativeToRect:(NSRect)positioningRect
                       ofView:(NSView *)positioningView
                preferredEdge:(NSRectEdge)preferredEdge
                     behavior:(NSPopoverBehavior)behavior
           hasFullSizeContent:(BOOL)hasFullSizeContent {
    (void)hasFullSizeContent;
    [self presentViewController:viewController
        asPopoverRelativeToRect:positioningRect
                         ofView:positioningView
                  preferredEdge:preferredEdge
                       behavior:behavior];
}

/* ========================================================================= */
/* NSSeguePerforming                                                         */
/* ========================================================================= */

- (NSArray *)_storyboardSegueTemplates {
    NSMutableArray *arr = objc_getAssociatedObject(self, &kVCSegueTemplatesKey);
    return arr ? [NSArray arrayWithArray:arr] : [NSArray array];
}

- (void)_setStoryboardSegueTemplates:(NSArray *)templates {
    NSMutableArray *arr = templates ? [NSMutableArray arrayWithArray:templates] : [NSMutableArray array];
    objc_setAssociatedObject(self, &kVCSegueTemplatesKey, arr, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (void)_addStoryboardSegueTemplate:(id)segueTemplate {
    if (!segueTemplate) return;
    NSMutableArray *arr = objc_getAssociatedObject(self, &kVCSegueTemplatesKey);
    if (!arr) {
        arr = [NSMutableArray array];
        objc_setAssociatedObject(self, &kVCSegueTemplatesKey, arr, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    if ([arr indexOfObjectIdenticalTo:segueTemplate] == NSNotFound) {
        [arr addObject:segueTemplate];
    }
}

- (BOOL)shouldPerformSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender {
    (void)identifier;
    (void)sender;
    return YES;
}

- (void)prepareForSegue:(NSStoryboardSegue *)segue sender:(id)sender {
    (void)segue;
    (void)sender;
}

- (void)performSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender {
    if (!identifier || [identifier length] == 0) {
        return;
    }
    NSArray *templates = [self _storyboardSegueTemplates];
    id matched = nil;
    for (id tmpl in templates) {
        if ([tmpl respondsToSelector:@selector(identifier)] &&
            [[tmpl identifier] isEqualToString:identifier]) {
            matched = tmpl;
            break;
        }
    }
    if (!matched) {
        return;
    }
    if (![self shouldPerformSegueWithIdentifier:identifier sender:sender]) {
        return;
    }
    [matched _performWithSource:self sender:sender];
}

@end
