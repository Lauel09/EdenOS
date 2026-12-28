/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSSplitViewItem.m -- Clean-room AppKit NSSplitViewItem implementation.
 */

#import <AppKit/NSSplitViewItem.h>
#import <AppKit/NSSplitViewController.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSAppKitModernAdditions.h>

const CGFloat NSSplitViewItemUnspecifiedDimension = -1.0;

@interface NSSplitViewController (NSSplitViewItemSync)
- (void)_splitViewItemDidChangeCollapsed:(NSSplitViewItem *)item;
- (void)_splitViewItemDidChangeHoldingPriority:(NSSplitViewItem *)item;
@end

@implementation NSSplitViewItem

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)_applyDefaultsForBehavior:(NSSplitViewItemBehavior)behavior {
    _behavior = behavior;
    _collapsed = NO;
    _collapseBehavior = NSSplitViewItemCollapseBehaviorDefault;
    _minimumThickness = NSSplitViewItemUnspecifiedDimension;
    _maximumThickness = NSSplitViewItemUnspecifiedDimension;
    _preferredThicknessFraction = NSSplitViewItemUnspecifiedDimension;
    _holdingPriority = NSLayoutPriorityDefaultLow;
    _automaticMaximumThickness = NSSplitViewItemUnspecifiedDimension;
    _springLoaded = NO;
    _allowsFullHeightLayout = YES;
    _titlebarSeparatorStyle = NSTitlebarSeparatorStyleAutomatic;
    _canCollapse = NO;
    _canCollapseFromWindowResize = NO;
    _automaticallyAdjustsSafeAreaInsets = NO;

    switch (behavior) {
        case NSSplitViewItemBehaviorSidebar:
            _canCollapse = YES;
            _canCollapseFromWindowResize = YES;
            _minimumThickness = 140.0;
            _preferredThicknessFraction = 0.15;
            _holdingPriority = 260.0f;
            _automaticMaximumThickness = 250.0;
            _springLoaded = YES;
            break;
        case NSSplitViewItemBehaviorContentList:
            _minimumThickness = 200.0;
            _preferredThicknessFraction = 0.33;
            _holdingPriority = 255.0f;
            _automaticMaximumThickness = 576.0;
            break;
        case NSSplitViewItemBehaviorInspector:
            _canCollapse = YES;
            _canCollapseFromWindowResize = NO;
            _minimumThickness = 270.0;
            _maximumThickness = 270.0;
            _holdingPriority = 261.0f;
            break;
        case NSSplitViewItemBehaviorDefault:
        default:
            break;
    }
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        [self _applyDefaultsForBehavior:NSSplitViewItemBehaviorDefault];
    }
    return self;
}

- (instancetype)_initWithViewController:(NSViewController *)viewController
                               behavior:(NSSplitViewItemBehavior)behavior {
    self = [super init];
    if (self != nil) {
        [self _applyDefaultsForBehavior:behavior];
        _viewController = [viewController retain];
    }
    return self;
}

+ (instancetype)splitViewItemWithViewController:(NSViewController *)viewController {
    return [[[self alloc] _initWithViewController:viewController
                                         behavior:NSSplitViewItemBehaviorDefault] autorelease];
}

+ (instancetype)sidebarWithViewController:(NSViewController *)viewController {
    return [[[self alloc] _initWithViewController:viewController
                                         behavior:NSSplitViewItemBehaviorSidebar] autorelease];
}

+ (instancetype)contentListWithViewController:(NSViewController *)viewController {
    return [[[self alloc] _initWithViewController:viewController
                                         behavior:NSSplitViewItemBehaviorContentList] autorelease];
}

+ (instancetype)inspectorWithViewController:(NSViewController *)viewController {
    return [[[self alloc] _initWithViewController:viewController
                                         behavior:NSSplitViewItemBehaviorInspector] autorelease];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self == nil) {
        return nil;
    }

    NSSplitViewItemBehavior beh = NSSplitViewItemBehaviorDefault;
    if ([coder allowsKeyedCoding] && [coder containsValueForKey:@"NSSplitViewItemBehavior"]) {
        beh = (NSSplitViewItemBehavior)[coder decodeIntegerForKey:@"NSSplitViewItemBehavior"];
    }
    [self _applyDefaultsForBehavior:beh];

    if ([coder allowsKeyedCoding]) {
        if ([coder containsValueForKey:@"NSViewController"]) {
            _viewController = [[coder decodeObjectOfClass:[NSViewController class]
                                                   forKey:@"NSViewController"] retain];
        }
        if ([coder containsValueForKey:@"NSCollapsed"]) {
            _collapsed = [coder decodeBoolForKey:@"NSCollapsed"];
        }
        if ([coder containsValueForKey:@"NSCanCollapse"]) {
            _canCollapse = [coder decodeBoolForKey:@"NSCanCollapse"];
        }
        if ([coder containsValueForKey:@"NSCanCollapseFromWindowResize"]) {
            _canCollapseFromWindowResize = [coder decodeBoolForKey:@"NSCanCollapseFromWindowResize"];
        }
        if ([coder containsValueForKey:@"NSCollapseBehavior"]) {
            _collapseBehavior = (NSSplitViewItemCollapseBehavior)[coder decodeIntegerForKey:@"NSCollapseBehavior"];
        }
        if ([coder containsValueForKey:@"NSMinimumThickness"]) {
            _minimumThickness = (CGFloat)[coder decodeDoubleForKey:@"NSMinimumThickness"];
        }
        if ([coder containsValueForKey:@"NSMaximumThickness"]) {
            _maximumThickness = (CGFloat)[coder decodeDoubleForKey:@"NSMaximumThickness"];
        }
        if ([coder containsValueForKey:@"NSPreferredThicknessFraction"]) {
            _preferredThicknessFraction =
                (CGFloat)[coder decodeDoubleForKey:@"NSPreferredThicknessFraction"];
        }
        if ([coder containsValueForKey:@"NSHoldingPriority"]) {
            _holdingPriority = [coder decodeFloatForKey:@"NSHoldingPriority"];
        }
        if ([coder containsValueForKey:@"NSAutomaticMaximumThickness"]) {
            _automaticMaximumThickness =
                (CGFloat)[coder decodeDoubleForKey:@"NSAutomaticMaximumThickness"];
        }
        if ([coder containsValueForKey:@"NSSpringLoaded"]) {
            _springLoaded = [coder decodeBoolForKey:@"NSSpringLoaded"];
        }
        if ([coder containsValueForKey:@"NSAllowsFullHeightLayout"]) {
            _allowsFullHeightLayout = [coder decodeBoolForKey:@"NSAllowsFullHeightLayout"];
        }
        if ([coder containsValueForKey:@"NSTitlebarSeparatorStyle"]) {
            _titlebarSeparatorStyle =
                (NSTitlebarSeparatorStyle)[coder decodeIntegerForKey:@"NSTitlebarSeparatorStyle"];
        }
    }

    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeInteger:_behavior forKey:@"NSSplitViewItemBehavior"];
        if (_viewController != nil) {
            [coder encodeObject:_viewController forKey:@"NSViewController"];
        }
        [coder encodeBool:_collapsed forKey:@"NSCollapsed"];
        [coder encodeBool:_canCollapse forKey:@"NSCanCollapse"];
        [coder encodeBool:_canCollapseFromWindowResize forKey:@"NSCanCollapseFromWindowResize"];
        [coder encodeInteger:_collapseBehavior forKey:@"NSCollapseBehavior"];
        [coder encodeDouble:(double)_minimumThickness forKey:@"NSMinimumThickness"];
        [coder encodeDouble:(double)_maximumThickness forKey:@"NSMaximumThickness"];
        [coder encodeDouble:(double)_preferredThicknessFraction
                     forKey:@"NSPreferredThicknessFraction"];
        [coder encodeFloat:_holdingPriority forKey:@"NSHoldingPriority"];
        [coder encodeDouble:(double)_automaticMaximumThickness
                     forKey:@"NSAutomaticMaximumThickness"];
        [coder encodeBool:_springLoaded forKey:@"NSSpringLoaded"];
        [coder encodeBool:_allowsFullHeightLayout forKey:@"NSAllowsFullHeightLayout"];
        [coder encodeInteger:_titlebarSeparatorStyle forKey:@"NSTitlebarSeparatorStyle"];
    }
}

- (NSMutableArray *)_edenAccessoryArrayForTop:(BOOL)isTop create:(BOOL)create {
    NSMutableArray **slot = isTop ? &_topAlignedAccessoryViewControllers
                                  : &_bottomAlignedAccessoryViewControllers;
    if (*slot == nil && create) {
        *slot = [[NSMutableArray alloc] init];
    }
    return *slot;
}

- (void)_edenInsertAccessoryViewController:(NSViewController *)controller
                                   atIndex:(NSInteger)index
                                     top:(BOOL)isTop {
    if (controller == nil) {
        return;
    }
    NSMutableArray *array = [self _edenAccessoryArrayForTop:isTop create:YES];
    if (index < 0 || (NSUInteger)index > [array count]) {
        index = (NSInteger)[array count];
    }
    [array insertObject:controller atIndex:(NSUInteger)index];
    NSSplitViewController *split = _splitViewController;
    if (split != nil && [split respondsToSelector:@selector(addChildViewController:)]) {
        [split performSelector:@selector(addChildViewController:) withObject:controller];
    }
}

- (void)_edenRemoveAccessoryViewControllerAtIndex:(NSInteger)index top:(BOOL)isTop {
    NSMutableArray *array = [self _edenAccessoryArrayForTop:isTop create:NO];
    if (array == nil || index < 0 || (NSUInteger)index >= [array count]) {
        return;
    }
    NSViewController *controller = [[array objectAtIndex:(NSUInteger)index] retain];
    [array removeObjectAtIndex:(NSUInteger)index];
    if ([controller parentViewController] != nil) {
        [controller removeFromParentViewController];
    }
    [controller release];
}

- (BOOL)automaticallyAdjustsSafeAreaInsets {
    return _automaticallyAdjustsSafeAreaInsets;
}

- (void)setAutomaticallyAdjustsSafeAreaInsets:(BOOL)flag {
    _automaticallyAdjustsSafeAreaInsets = flag;
}

- (NSArray *)topAlignedAccessoryViewControllers {
    NSArray *array = [self _edenAccessoryArrayForTop:YES create:NO];
    return array != nil ? [[array copy] autorelease] : @[];
}

- (void)setTopAlignedAccessoryViewControllers:(NSArray *)controllers {
    [_topAlignedAccessoryViewControllers removeAllObjects];
    for (NSViewController *controller in controllers) {
        [self addTopAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)controller];
    }
}

- (NSArray *)bottomAlignedAccessoryViewControllers {
    NSArray *array = [self _edenAccessoryArrayForTop:NO create:NO];
    return array != nil ? [[array copy] autorelease] : @[];
}

- (void)setBottomAlignedAccessoryViewControllers:(NSArray *)controllers {
    [_bottomAlignedAccessoryViewControllers removeAllObjects];
    for (NSViewController *controller in controllers) {
        [self addBottomAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)controller];
    }
}

- (void)addTopAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController {
    NSInteger index = (NSInteger)[[self _edenAccessoryArrayForTop:YES create:YES] count];
    [self insertTopAlignedAccessoryViewController:childViewController atIndex:index];
}

- (void)insertTopAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController atIndex:(NSInteger)index {
    [self _edenInsertAccessoryViewController:childViewController atIndex:index top:YES];
}

- (void)removeTopAlignedAccessoryViewControllerAtIndex:(NSInteger)index {
    [self _edenRemoveAccessoryViewControllerAtIndex:index top:YES];
}

- (void)addBottomAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController {
    NSInteger index = (NSInteger)[[self _edenAccessoryArrayForTop:NO create:YES] count];
    [self insertBottomAlignedAccessoryViewController:childViewController atIndex:index];
}

- (void)insertBottomAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController atIndex:(NSInteger)index {
    [self _edenInsertAccessoryViewController:childViewController atIndex:index top:NO];
}

- (void)removeBottomAlignedAccessoryViewControllerAtIndex:(NSInteger)index {
    [self _edenRemoveAccessoryViewControllerAtIndex:index top:NO];
}

- (void)dealloc {
    _splitViewController = nil;
    [_topAlignedAccessoryViewControllers release];
    [_bottomAlignedAccessoryViewControllers release];
    [_viewController release];
    [super dealloc];
}

- (void)_setSplitViewController:(NSSplitViewController *)controller {
    _splitViewController = controller;
}

- (NSSplitViewController *)_splitViewController {
    return _splitViewController;
}

- (NSSplitViewItemBehavior)behavior {
    return _behavior;
}

- (NSViewController *)viewController {
    return _viewController;
}

- (void)setViewController:(NSViewController *)viewController {
    if (_splitViewController != nil && _viewController != viewController) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Cannot change viewController of an NSSplitViewItem while it is added "
                           @"to an NSSplitViewController"];
    }
    if (_viewController != viewController) {
        [_viewController release];
        _viewController = [viewController retain];
    }
}

- (BOOL)isCollapsed {
    return _collapsed;
}

- (void)setCollapsed:(BOOL)collapsed {
    if (_collapsed == collapsed) {
        return;
    }
    _collapsed = collapsed;
    if (_splitViewController != nil) {
        [_splitViewController _splitViewItemDidChangeCollapsed:self];
    }
}

- (void)_setCollapsedFromSplitView:(BOOL)collapsed {
    _collapsed = collapsed;
}

- (BOOL)canCollapse {
    return _canCollapse;
}

- (void)setCanCollapse:(BOOL)canCollapse {
    _canCollapse = canCollapse;
    if (_behavior == NSSplitViewItemBehaviorSidebar) {
        _canCollapseFromWindowResize = canCollapse;
    }
}

- (BOOL)canCollapseFromWindowResize {
    return _canCollapseFromWindowResize;
}

- (void)setCanCollapseFromWindowResize:(BOOL)flag {
    _canCollapseFromWindowResize = flag;
}

- (NSSplitViewItemCollapseBehavior)collapseBehavior {
    return _collapseBehavior;
}

- (void)setCollapseBehavior:(NSSplitViewItemCollapseBehavior)behavior {
    _collapseBehavior = behavior;
}

- (CGFloat)minimumThickness {
    return _minimumThickness;
}

- (void)setMinimumThickness:(CGFloat)thickness {
    _minimumThickness = thickness;
}

- (CGFloat)maximumThickness {
    return _maximumThickness;
}

- (void)setMaximumThickness:(CGFloat)thickness {
    _maximumThickness = thickness;
}

- (CGFloat)preferredThicknessFraction {
    return _preferredThicknessFraction;
}

- (void)setPreferredThicknessFraction:(CGFloat)fraction {
    _preferredThicknessFraction = fraction;
}

- (NSLayoutPriority)holdingPriority {
    return _holdingPriority;
}

- (void)setHoldingPriority:(NSLayoutPriority)priority {
    _holdingPriority = priority;
    if (_splitViewController != nil) {
        [_splitViewController _splitViewItemDidChangeHoldingPriority:self];
    }
}

- (CGFloat)automaticMaximumThickness {
    return _automaticMaximumThickness;
}

- (void)setAutomaticMaximumThickness:(CGFloat)thickness {
    _automaticMaximumThickness = thickness;
}

- (BOOL)isSpringLoaded {
    return _springLoaded;
}

- (void)setSpringLoaded:(BOOL)springLoaded {
    _springLoaded = springLoaded;
}

- (BOOL)allowsFullHeightLayout {
    return _allowsFullHeightLayout;
}

- (void)setAllowsFullHeightLayout:(BOOL)allows {
    _allowsFullHeightLayout = allows;
}

- (NSTitlebarSeparatorStyle)titlebarSeparatorStyle {
    return _titlebarSeparatorStyle;
}

- (void)setTitlebarSeparatorStyle:(NSTitlebarSeparatorStyle)style {
    _titlebarSeparatorStyle = style;
}

- (id)animator {
    return self;
}

@end
