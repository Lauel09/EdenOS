/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTabViewController implementation. */
#import "NSTabViewController.h"
#import "NSTabViewItem.h"
#import "NSTabView.h"
#import <AppKit/NSToolbarItem.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSViewController+Hosting.h>

@implementation NSTabViewController {
    NSMutableArray *_items;
    NSInteger _selectedIndex;
    NSTabViewControllerTabStyle _tabStyle;
    NSTabView *_tabView;
    NSUInteger _transitionOptions;
    BOOL _canPropagateSelectedChildViewControllerTitle;
}

- (instancetype)initWithNibName:(NSString *)nibName bundle:(NSBundle *)bundle {
    self = [super initWithNibName:nibName bundle:bundle];
    if (self != nil) {
        _items = [[NSMutableArray alloc] init];
        _selectedIndex = -1;
        _tabStyle = NSTabViewControllerTabStyleSegmentedControlOnTop;
        _transitionOptions = 4096; /* NSViewControllerTransitionAllowUserInteraction */
        _canPropagateSelectedChildViewControllerTitle = YES;
        _tabView = nil;
    }
    return self;
}

- (instancetype)init {
    return [self initWithNibName:nil bundle:nil];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        _items = [[NSMutableArray alloc] init];
        _selectedIndex = -1;
        _tabStyle = NSTabViewControllerTabStyleSegmentedControlOnTop;
        _transitionOptions = 4096;
        _canPropagateSelectedChildViewControllerTitle = YES;
        _tabView = nil;
        if ([coder allowsKeyedCoding]) {
            NSArray *decodedItems = [coder decodeObjectForKey:@"NSTabViewItems"];
            if ([decodedItems isKindOfClass:[NSArray class]]) {
                for (id item in decodedItems) {
                    if (![item isKindOfClass:[NSTabViewItem class]])
                        continue;
                    if ([item viewController] != nil)
                        [self addTabViewItem:(NSTabViewItem *)item];
                    else
                        [_items addObject:(NSTabViewItem *)item];
                }
            }
            if ([coder containsValueForKey:@"NSSelectedTabViewItemIndex"])
                _selectedIndex = [coder decodeIntegerForKey:@"NSSelectedTabViewItemIndex"];
            if ([coder containsValueForKey:@"NSTabStyle"])
                _tabStyle = (NSTabViewControllerTabStyle)[coder decodeIntegerForKey:@"NSTabStyle"];
            if ([coder containsValueForKey:@"NSTransitionOptions"])
                _transitionOptions = (NSUInteger)[coder decodeIntegerForKey:@"NSTransitionOptions"];
            if ([coder containsValueForKey:@"NSCanPropagateSelectedChildViewControllerTitle"])
                _canPropagateSelectedChildViewControllerTitle =
                    [coder decodeBoolForKey:@"NSCanPropagateSelectedChildViewControllerTitle"];
            if (_selectedIndex >= (NSInteger)_items.count)
                _selectedIndex = (NSInteger)_items.count - 1;
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if (![coder allowsKeyedCoding])
        return;
    [coder encodeObject:_items forKey:@"NSTabViewItems"];
    [coder encodeInteger:_selectedIndex forKey:@"NSSelectedTabViewItemIndex"];
    [coder encodeInteger:(NSInteger)_tabStyle forKey:@"NSTabStyle"];
    [coder encodeInteger:(NSInteger)_transitionOptions forKey:@"NSTransitionOptions"];
    [coder encodeBool:_canPropagateSelectedChildViewControllerTitle
               forKey:@"NSCanPropagateSelectedChildViewControllerTitle"];
}

- (void)dealloc {
    [_tabView setDelegate:nil];
    [_tabView release];
    [_items release];
    [super dealloc];
}

/* Rebuild the backing NSTabView from the accumulated items while preserving
 * the selected index.  Called when the tab view is created lazily on view
 * load or supplied with -setTabView:, and whenever items change. */
- (void)_edenReloadTabView {
    if (_tabView == nil)
        return;
    NSInteger target = _selectedIndex;
    while ([_tabView numberOfTabViewItems] > 0)
        [_tabView removeTabViewItem:[_tabView tabViewItemAtIndex:0]];
    for (NSTabViewItem *item in _items)
        [_tabView addTabViewItem:item];
    if (target >= 0 && target < (NSInteger)_items.count)
        [_tabView selectTabViewItemAtIndex:(int)target];
    _selectedIndex = (target >= 0 && target < (NSInteger)_items.count) ? target : -1;
}

- (NSTabViewControllerTabStyle)tabStyle {
    return _tabStyle;
}

- (void)setTabStyle:(NSTabViewControllerTabStyle)style {
    _tabStyle = style;
}

- (NSTabView *)tabView {
    if (_tabView == nil) {
        _tabView = [[NSTabView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 480.0, 320.0)];
        [_tabView setDelegate:self];
        [self _edenReloadTabView];
    }
    return _tabView;
}

- (void)setTabView:(NSTabView *)tabView {
    if (_tabView == tabView)
        return;
    [_tabView setDelegate:nil];
    [_tabView release];
    _tabView = [tabView retain];
    [_tabView setDelegate:self];
    [self _edenReloadTabView];
}

- (NSUInteger)transitionOptions {
    return _transitionOptions;
}

- (void)setTransitionOptions:(NSUInteger)options {
    _transitionOptions = options;
}

- (BOOL)canPropagateSelectedChildViewControllerTitle {
    return _canPropagateSelectedChildViewControllerTitle;
}

- (void)setCanPropagateSelectedChildViewControllerTitle:(BOOL)flag {
    _canPropagateSelectedChildViewControllerTitle = flag;
}

- (void)loadView {
    [self setView:[self tabView]];
}

- (NSArray<NSTabViewItem *> *)tabViewItems {
    return [[_items copy] autorelease];
}

- (void)setTabViewItems:(NSArray<NSTabViewItem *> *)items {
    while (_items.count > 0)
        [self removeTabViewItem:[_items lastObject]];
    for (NSTabViewItem *item in items)
        [self addTabViewItem:item];
}

- (NSInteger)selectedTabViewItemIndex {
    return _selectedIndex;
}

- (void)setSelectedTabViewItemIndex:(NSInteger)index {
    NSUInteger count = _items.count;
    if (index < -1 || (index >= 0 && (NSUInteger)index >= count)) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Selected index (%ld) is outside of the valid bounds (0 - %lu)",
                           (long)index, (unsigned long)count];
    }
    _selectedIndex = index;
    if (_tabView != nil && index >= 0 && index < [_tabView numberOfTabViewItems])
        [_tabView selectTabViewItemAtIndex:(int)index];
}

- (void)addTabViewItem:(NSTabViewItem *)item {
    [self insertTabViewItem:item atIndex:(NSInteger)_items.count];
}

- (void)insertTabViewItem:(NSTabViewItem *)item atIndex:(NSInteger)index {
    if (item == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: tabViewItem != nil"];
    }
    if (item.viewController == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: [tabViewItem viewController] != nil"];
    }
    if (index < 0 || index > (NSInteger)_items.count) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: index <= [[_privateData tabViewItems] count] && index >= 0"];
    }
    NSUInteger existing = [_items indexOfObjectIdenticalTo:item];
    if (existing != NSNotFound) {
        [_items removeObjectAtIndex:existing];
        if (index > (NSInteger)existing)
            index--;
        if (index > (NSInteger)_items.count)
            index = (NSInteger)_items.count;
        [_items insertObject:item atIndex:(NSUInteger)index];
        [self _edenReloadTabView];
        return;
    }
    [_items insertObject:item atIndex:(NSUInteger)index];
    if (_selectedIndex >= index)
        _selectedIndex++;
    if (item.viewController != nil)
        [self addChildViewController:item.viewController];
    if (_selectedIndex < 0)
        _selectedIndex = 0;
    [self _edenReloadTabView];
}

- (void)removeTabViewItem:(NSTabViewItem *)item {
    if (item == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: tabViewItem != nil"];
    }
    NSUInteger index = [_items indexOfObjectIdenticalTo:item];
    if (index == NSNotFound) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: [[tabViewItem viewController] parentViewController] == self"];
    }
    if (item.viewController != nil)
        [item.viewController removeFromParentViewController];
    [_items removeObjectAtIndex:index];
    if (_items.count == 0) {
        _selectedIndex = -1;
    } else if (_selectedIndex > (NSInteger)index) {
        _selectedIndex--;
    } else if (_selectedIndex == (NSInteger)index) {
        if (_selectedIndex >= (NSInteger)_items.count)
            _selectedIndex = (NSInteger)_items.count - 1;
    }
    [self _edenReloadTabView];
}

- (NSTabViewItem *)tabViewItemForViewController:(NSViewController *)viewController {
    for (NSTabViewItem *item in _items) {
        if (item.viewController == viewController)
            return item;
    }
    return nil;
}

- (BOOL)tabView:(NSTabView *)tabView shouldSelectTabViewItem:(NSTabViewItem *)tabViewItem {
    (void)tabView;
    (void)tabViewItem;
    return YES;
}

- (void)_edenPropagateTitleForItem:(NSTabViewItem *)tabViewItem {
    if (!_canPropagateSelectedChildViewControllerTitle || tabViewItem == nil)
        return;
    NSViewController *controller = [tabViewItem viewController];
    if (controller == nil)
        return;
    NSString *title = [controller title];
    if (title != nil) {
        [self setTitle:title];
        NSWindow *window = [[self viewIfLoaded] window];
        if (window != nil && [window contentViewController] == self)
            [window setTitle:title];
    }
}

- (void)tabView:(NSTabView *)tabView willSelectTabViewItem:(NSTabViewItem *)tabViewItem {
    (void)tabView;
    NSUInteger idx = tabViewItem ? [_items indexOfObjectIdenticalTo:tabViewItem] : NSNotFound;
    _selectedIndex = (idx == NSNotFound) ? -1 : (NSInteger)idx;
    [self _edenPropagateTitleForItem:tabViewItem];
}

- (void)tabView:(NSTabView *)tabView didSelectTabViewItem:(NSTabViewItem *)tabViewItem {
    (void)tabView;
    NSUInteger idx = tabViewItem ? [_items indexOfObjectIdenticalTo:tabViewItem] : NSNotFound;
    _selectedIndex = (idx == NSNotFound) ? -1 : (NSInteger)idx;
    [self _edenPropagateTitleForItem:tabViewItem];
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
     itemForItemIdentifier:(NSString *)itemIdentifier
 willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;
    return [[[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier] autorelease];
}

- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray array];
}

- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray array];
}

- (NSArray *)toolbarSelectableItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray array];
}

@end
