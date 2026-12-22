/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSSplitViewController.m -- Clean-room AppKit NSSplitViewController.
 */

#import <AppKit/NSSplitViewController.h>
#import <AppKit/NSView.h>
#import <AppKit/NSViewController+Hosting.h>
#import <float.h>

const CGFloat NSSplitViewControllerAutomaticDimension = (CGFloat)-FLT_MAX;

@interface NSSplitViewItem (NSSplitViewControllerInternal)
- (void)_setSplitViewController:(NSSplitViewController *)controller;
- (NSSplitViewController *)_splitViewController;
- (void)_setCollapsedFromSplitView:(BOOL)collapsed;
@end

@implementation NSSplitViewController

- (void)_commonSplitViewControllerInit {
    if (_splitViewItems == nil) {
        _splitViewItems = [[NSMutableArray alloc] init];
        _minimumThicknessForInlineSidebars = NSSplitViewControllerAutomaticDimension;
        _syncingFromSplitView = NO;
    }
}

- (instancetype)init {
    return [self initWithNibName:nil bundle:nil];
}

- (instancetype)initWithNibName:(NSString *)nibName bundle:(NSBundle *)nibBundle {
    self = [super initWithNibName:nibName bundle:nibBundle];
    if (self != nil) {
        [self _commonSplitViewControllerInit];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        [self _commonSplitViewControllerInit];
        if ([coder allowsKeyedCoding]) {
            if ([coder containsValueForKey:@"NSSplitView"]) {
                NSSplitView *sv = [coder decodeObjectForKey:@"NSSplitView"];
                if ([sv isKindOfClass:[NSSplitView class]]) {
                    [self setSplitView:sv];
                }
            }
            if ([coder containsValueForKey:@"NSMinimumThicknessForInlineSidebars"]) {
                _minimumThicknessForInlineSidebars =
                    (CGFloat)[coder decodeDoubleForKey:@"NSMinimumThicknessForInlineSidebars"];
            }
            NSArray *decodedItems = [coder decodeObjectForKey:@"NSSplitViewItems"];
            if ([decodedItems isKindOfClass:[NSArray class]]) {
                for (id item in decodedItems) {
                    if ([item isKindOfClass:[NSSplitViewItem class]] &&
                        [(NSSplitViewItem *)item viewController] != nil) {
                        [self addSplitViewItem:(NSSplitViewItem *)item];
                    }
                }
            }
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        if (_splitView != nil) {
            [coder encodeObject:_splitView forKey:@"NSSplitView"];
        }
        [coder encodeObject:_splitViewItems forKey:@"NSSplitViewItems"];
        [coder encodeDouble:(double)_minimumThicknessForInlineSidebars
                     forKey:@"NSMinimumThicknessForInlineSidebars"];
    }
}

- (void)dealloc {
    for (NSSplitViewItem *item in _splitViewItems) {
        [item _setSplitViewController:nil];
    }
    if ([_splitView delegate] == self) {
        [_splitView setDelegate:nil];
    }
    [_splitView release];
    [_splitViewItems release];
    [super dealloc];
}

- (NSSplitView *)splitView {
    if (_splitView == nil) {
        _splitView = [[NSSplitView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 600.0, 400.0)];
        [_splitView setVertical:YES];
        [_splitView setDividerStyle:NSSplitViewDividerStyleThin];
        [_splitView setDelegate:self];
    }
    return _splitView;
}

- (void)setSplitView:(NSSplitView *)splitView {
    if (_splitView == splitView) {
        return;
    }
    if ([_splitView delegate] == self) {
        [_splitView setDelegate:nil];
    }
    [_splitView release];
    _splitView = [splitView retain];
    if (_splitView != nil) {
        [_splitView setDelegate:self];
    }
}

- (void)loadView {
    NSSplitView *sv = [self splitView];
    [self setView:sv];
}

- (void)_syncItemViewIntoSplitView:(NSSplitViewItem *)item atIndex:(NSUInteger)index {
    if (![self isViewLoaded]) {
        return;
    }
    NSViewController *vc = [item viewController];
    if (vc == nil) {
        return;
    }
    NSView *childView = [vc view];
    if (childView == nil) {
        return;
    }

    NSSplitView *sv = [self splitView];
    NSUInteger arrangedCount = [[sv arrangedSubviews] count];
    NSInteger insertIdx = (index > arrangedCount) ? (NSInteger)arrangedCount : (NSInteger)index;
    [sv insertArrangedSubview:childView atIndex:insertIdx];

    NSUInteger actualIdx = [[sv arrangedSubviews] indexOfObjectIdenticalTo:childView];
    if (actualIdx != NSNotFound) {
        [sv setHoldingPriority:[item holdingPriority] forSubviewAtIndex:(NSInteger)actualIdx];
    }
    [childView setHidden:[item isCollapsed]];
    [sv adjustSubviews];
}

- (void)viewDidLoad {
    [super viewDidLoad];
    NSSplitView *sv = [self splitView];
    if ([self view] != sv && [sv superview] == nil) {
        [sv setFrame:[[self view] bounds]];
        [[self view] addSubview:sv];
    }
    for (NSUInteger i = 0; i < [_splitViewItems count]; i++) {
        NSSplitViewItem *item = [_splitViewItems objectAtIndex:i];
        [self _syncItemViewIntoSplitView:item atIndex:i];
    }
}

- (NSArray *)splitViewItems {
    return [[_splitViewItems copy] autorelease];
}

- (void)setSplitViewItems:(NSArray *)items {
    NSArray *existing = [[_splitViewItems copy] autorelease];
    for (NSSplitViewItem *oldItem in existing) {
        if (items == nil || [items indexOfObjectIdenticalTo:oldItem] == NSNotFound) {
            [self removeSplitViewItem:oldItem];
        }
    }
    NSUInteger count = [items count];
    for (NSUInteger i = 0; i < count; i++) {
        NSSplitViewItem *item = [items objectAtIndex:i];
        NSUInteger curIdx = [_splitViewItems indexOfObjectIdenticalTo:item];
        if (curIdx == NSNotFound) {
            [self insertSplitViewItem:item atIndex:(NSInteger)i];
        }
    }
}

- (CGFloat)minimumThicknessForInlineSidebars {
    return _minimumThicknessForInlineSidebars;
}

- (void)setMinimumThicknessForInlineSidebars:(CGFloat)thickness {
    _minimumThicknessForInlineSidebars = thickness;
}

- (void)addSplitViewItem:(NSSplitViewItem *)splitViewItem {
    [self insertSplitViewItem:splitViewItem atIndex:(NSInteger)[_splitViewItems count]];
}

- (void)insertSplitViewItem:(NSSplitViewItem *)splitViewItem atIndex:(NSInteger)index {
    if (splitViewItem == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[NSSplitViewController insertSplitViewItem:atIndex:]: splitViewItem "
                           @"cannot be nil"];
    }
    NSViewController *vc = [splitViewItem viewController];
    if (vc == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[NSSplitViewController insertSplitViewItem:atIndex:]: splitViewItem "
                           @"must have a non-nil viewController"];
    }
    if (index < 0 || (NSUInteger)index > [_splitViewItems count]) {
        [NSException raise:NSRangeException
                    format:@"-[NSSplitViewController insertSplitViewItem:atIndex:]: index %ld out "
                           @"of bounds (count %lu)",
                           (long)index, (unsigned long)[_splitViewItems count]];
    }

    [_splitViewItems insertObject:splitViewItem atIndex:(NSUInteger)index];
    [splitViewItem _setSplitViewController:self];

    if ([vc parentViewController] != self) {
        NSArray *children = [self childViewControllers];
        NSInteger childIdx = (index > (NSInteger)[children count]) ? (NSInteger)[children count]
                                                                   : index;
        [self insertChildViewController:vc atIndex:childIdx];
    }

    if ([self isViewLoaded]) {
        [self _syncItemViewIntoSplitView:splitViewItem atIndex:(NSUInteger)index];
    }
}

- (void)removeSplitViewItem:(NSSplitViewItem *)splitViewItem {
    if (splitViewItem == nil) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[NSSplitViewController removeSplitViewItem:]: splitViewItem cannot "
                           @"be nil"];
    }
    NSUInteger idx = [_splitViewItems indexOfObjectIdenticalTo:splitViewItem];
    if (idx == NSNotFound) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[NSSplitViewController removeSplitViewItem:]: splitViewItem is not "
                           @"managed by this NSSplitViewController"];
    }

    [splitViewItem retain];
    NSViewController *vc = [splitViewItem viewController];
    [splitViewItem _setSplitViewController:nil];
    [_splitViewItems removeObjectAtIndex:idx];

    if (_splitView != nil && vc != nil && [vc isViewLoaded]) {
        NSView *childView = [vc view];
        if (childView != nil) {
            [_splitView removeArrangedSubview:childView];
            if ([childView superview] == _splitView) {
                [childView removeFromSuperview];
            }
        }
    }

    if (vc != nil && [vc parentViewController] == self) {
        [vc removeFromParentViewController];
    }

    [splitViewItem release];
}

- (NSSplitViewItem *)splitViewItemForViewController:(NSViewController *)viewController {
    if (viewController == nil) {
        return nil;
    }
    for (NSSplitViewItem *item in _splitViewItems) {
        if ([item viewController] == viewController) {
            return item;
        }
    }
    return nil;
}

- (NSSplitViewItem *)_splitViewItemForSubview:(NSView *)subview {
    if (subview == nil) {
        return nil;
    }
    for (NSSplitViewItem *item in _splitViewItems) {
        NSViewController *vc = [item viewController];
        if (vc != nil && [vc isViewLoaded] && [vc view] == subview) {
            return item;
        }
    }
    return nil;
}

- (void)_splitViewItemDidChangeCollapsed:(NSSplitViewItem *)item {
    if (_syncingFromSplitView || ![self isViewLoaded]) {
        return;
    }
    NSViewController *vc = [item viewController];
    if (vc == nil) {
        return;
    }
    NSView *childView = [vc view];
    if (childView == nil) {
        return;
    }
    [childView setHidden:[item isCollapsed]];
    [[self splitView] adjustSubviews];
}

- (void)_splitViewItemDidChangeHoldingPriority:(NSSplitViewItem *)item {
    if (_splitView == nil) {
        return;
    }
    NSViewController *vc = [item viewController];
    if (vc == nil || ![vc isViewLoaded]) {
        return;
    }
    NSUInteger idx = [[_splitView arrangedSubviews] indexOfObjectIdenticalTo:[vc view]];
    if (idx != NSNotFound) {
        [_splitView setHoldingPriority:[item holdingPriority] forSubviewAtIndex:(NSInteger)idx];
    }
}

- (IBAction)toggleSidebar:(id)sender {
    (void)sender;
    for (NSSplitViewItem *item in _splitViewItems) {
        if ([item behavior] == NSSplitViewItemBehaviorSidebar) {
            [item setCollapsed:![item isCollapsed]];
            return;
        }
    }
}

- (IBAction)toggleInspector:(id)sender {
    (void)sender;
    for (NSSplitViewItem *item in _splitViewItems) {
        if ([item behavior] == NSSplitViewItemBehaviorInspector) {
            [item setCollapsed:![item isCollapsed]];
            return;
        }
    }
}

- (BOOL)validateUserInterfaceItem:(id<NSValidatedUserInterfaceItem>)item {
    SEL action = [item action];
    if (action == @selector(toggleSidebar:)) {
        for (NSSplitViewItem *svItem in _splitViewItems) {
            if ([svItem behavior] == NSSplitViewItemBehaviorSidebar) {
                return YES;
            }
        }
        return NO;
    }
    if (action == @selector(toggleInspector:)) {
        for (NSSplitViewItem *svItem in _splitViewItems) {
            if ([svItem behavior] == NSSplitViewItemBehaviorInspector) {
                return YES;
            }
        }
        return NO;
    }
    return YES;
}

/* ========================================================================= */
/* NSSplitViewDelegate                                                       */
/* ========================================================================= */

- (BOOL)splitView:(NSSplitView *)splitView canCollapseSubview:(NSView *)subview {
    (void)splitView;
    NSSplitViewItem *item = [self _splitViewItemForSubview:subview];
    return item != nil ? [item canCollapse] : NO;
}

- (BOOL)splitView:(NSSplitView *)splitView
    shouldCollapseSubview:(NSView *)subview
    forDoubleClickOnDividerAtIndex:(NSInteger)dividerIndex {
    (void)splitView;
    (void)subview;
    (void)dividerIndex;
    return NO;
}

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMinCoordinate:(CGFloat)proposedMinimumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    NSArray *arranged = [splitView arrangedSubviews];
    if (dividerIndex < 0 || (NSUInteger)(dividerIndex + 1) >= [arranged count]) {
        return proposedMinimumPosition;
    }

    NSView *v0 = [arranged objectAtIndex:(NSUInteger)dividerIndex];
    NSView *v1 = [arranged objectAtIndex:(NSUInteger)(dividerIndex + 1)];
    NSSplitViewItem *item0 = [self _splitViewItemForSubview:v0];
    NSSplitViewItem *item1 = [self _splitViewItemForSubview:v1];

    CGFloat minCoord = proposedMinimumPosition;
    CGFloat origin0 = [splitView isVertical] ? NSMinX([v0 frame]) : NSMinY([v0 frame]);

    if (item0 != nil && [item0 minimumThickness] != NSSplitViewItemUnspecifiedDimension &&
        [item0 minimumThickness] >= 0.0) {
        CGFloat itemMin = origin0 + [item0 minimumThickness];
        if (itemMin > minCoord) {
            minCoord = itemMin;
        }
    }

    if (item1 != nil && [item1 maximumThickness] != NSSplitViewItemUnspecifiedDimension &&
        [item1 maximumThickness] >= 0.0) {
        CGFloat end1 = [splitView isVertical] ? NSMaxX([v1 frame]) : NSMaxY([v1 frame]);
        CGFloat item1MinCoord = end1 - [splitView dividerThickness] - [item1 maximumThickness];
        if (item1MinCoord > minCoord) {
            minCoord = item1MinCoord;
        }
    }

    return minCoord;
}

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMaxCoordinate:(CGFloat)proposedMaximumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    NSArray *arranged = [splitView arrangedSubviews];
    if (dividerIndex < 0 || (NSUInteger)(dividerIndex + 1) >= [arranged count]) {
        return proposedMaximumPosition;
    }

    NSView *v0 = [arranged objectAtIndex:(NSUInteger)dividerIndex];
    NSView *v1 = [arranged objectAtIndex:(NSUInteger)(dividerIndex + 1)];
    NSSplitViewItem *item0 = [self _splitViewItemForSubview:v0];
    NSSplitViewItem *item1 = [self _splitViewItemForSubview:v1];

    CGFloat maxCoord = proposedMaximumPosition;
    CGFloat origin0 = [splitView isVertical] ? NSMinX([v0 frame]) : NSMinY([v0 frame]);

    if (item0 != nil && [item0 maximumThickness] != NSSplitViewItemUnspecifiedDimension &&
        [item0 maximumThickness] >= 0.0) {
        CGFloat itemMax = origin0 + [item0 maximumThickness];
        if (itemMax < maxCoord) {
            maxCoord = itemMax;
        }
    }

    if (item1 != nil && [item1 minimumThickness] != NSSplitViewItemUnspecifiedDimension &&
        [item1 minimumThickness] >= 0.0) {
        CGFloat end1 = [splitView isVertical] ? NSMaxX([v1 frame]) : NSMaxY([v1 frame]);
        CGFloat item1MaxCoord = end1 - [splitView dividerThickness] - [item1 minimumThickness];
        if (item1MaxCoord < maxCoord) {
            maxCoord = item1MaxCoord;
        }
    }

    return maxCoord;
}

- (BOOL)splitView:(NSSplitView *)splitView shouldHideDividerAtIndex:(NSInteger)dividerIndex {
    NSArray *arranged = [splitView arrangedSubviews];
    NSUInteger count = [arranged count];
    if (count < 2 || dividerIndex < 0 || (NSUInteger)(dividerIndex + 1) >= count) {
        return NO;
    }
    return (dividerIndex == 0 || (NSUInteger)dividerIndex == count - 2);
}

- (NSRect)splitView:(NSSplitView *)splitView
        effectiveRect:(NSRect)proposedEffectiveRect
         forDrawnRect:(NSRect)drawnRect
     ofDividerAtIndex:(NSInteger)dividerIndex {
    (void)drawnRect;
    if ([self splitView:splitView shouldHideDividerAtIndex:dividerIndex]) {
        return NSZeroRect;
    }
    return proposedEffectiveRect;
}

- (NSRect)splitView:(NSSplitView *)splitView
    additionalEffectiveRectOfDividerAtIndex:(NSInteger)dividerIndex {
    (void)splitView;
    (void)dividerIndex;
    return NSZeroRect;
}

- (void)splitViewDidResizeSubviews:(NSNotification *)notification {
    NSSplitView *sv = (NSSplitView *)[notification object];
    if (sv != _splitView) {
        return;
    }
    _syncingFromSplitView = YES;
    for (NSSplitViewItem *item in _splitViewItems) {
        NSViewController *vc = [item viewController];
        if (vc != nil && [vc isViewLoaded]) {
            BOOL collapsed = [sv isSubviewCollapsed:[vc view]];
            if ([item isCollapsed] != collapsed) {
                [item _setCollapsedFromSplitView:collapsed];
            }
        }
    }
    _syncingFromSplitView = NO;
}

@end
