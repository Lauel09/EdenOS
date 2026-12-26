/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTabViewController implementation. */
#import "NSTabViewController.h"
#import "NSTabViewItem.h"
#import <AppKit/NSViewController+Hosting.h>

@implementation NSTabViewController {
    NSMutableArray *_items;
    NSInteger _selectedIndex;
    NSTabViewControllerTabStyle _tabStyle;
}

- (instancetype)initWithNibName:(NSString *)nibName bundle:(NSBundle *)bundle {
    self = [super initWithNibName:nibName bundle:bundle];
    if (self != nil) {
        _items = [[NSMutableArray alloc] init];
        _selectedIndex = -1;
        _tabStyle = NSTabViewControllerTabStyleSegmentedControlOnTop;
    }
    return self;
}

- (instancetype)init {
    return [self initWithNibName:nil bundle:nil];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self initWithNibName:nil bundle:nil];
}

- (void)dealloc {
    [_items release];
    [super dealloc];
}

- (NSTabViewControllerTabStyle)tabStyle {
    return _tabStyle;
}

- (void)setTabStyle:(NSTabViewControllerTabStyle)style {
    _tabStyle = style;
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
        return;
    }
    [_items insertObject:item atIndex:(NSUInteger)index];
    if (_selectedIndex >= index)
        _selectedIndex++;
    if (item.viewController != nil)
        [self addChildViewController:item.viewController];
    if (_selectedIndex < 0)
        _selectedIndex = 0;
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
}

- (NSTabViewItem *)tabViewItemForViewController:(NSViewController *)viewController {
    for (NSTabViewItem *item in _items) {
        if (item.viewController == viewController)
            return item;
    }
    return nil;
}

@end
