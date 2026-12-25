/* SPDX-License-Identifier: MPL-2.0 */
/* NSWindowTabGroup implementation. */
#import "NSWindowTabGroup.h"

@implementation NSWindowTabGroup {
    NSString *_identifier;
    NSMutableArray *_windows;
    NSWindow *_selectedWindow;
    BOOL _tabBarEnabled;
    BOOL _shouldShowTabBarWithOneItem;
    BOOL _overviewVisible;
    BOOL _allowsDraggingTabs;
    BOOL _allowsDetachingTabs;
}

- (instancetype)init {
    [NSException raise:@"NSObjectNotAvailableException"
                format:@"NSWindowTabGroup may only be created by NSWindow's -tabGroup property"];
    return nil;
}

- (instancetype)initWithTabbingIdentifier:(NSString *)identifier {
    self = [super init];
    if (self != nil) {
        _identifier = [identifier copy] ?: [@"" retain];
        _windows = [[NSMutableArray alloc] init];
        _tabBarEnabled = YES;
        _allowsDraggingTabs = YES;
        _allowsDetachingTabs = YES;
    }
    return self;
}

- (void)dealloc {
    [_identifier release];
    [_windows release];
    [super dealloc];
}

- (NSString *)identifier {
    return _identifier;
}

- (void)setIdentifier:(NSString *)identifier {
    NSString *copy = [identifier copy] ?: [@"" retain];
    [_identifier release];
    _identifier = copy;
}

- (NSArray *)windows {
    return [[_windows copy] autorelease];
}

- (NSWindow *)selectedWindow {
    return _selectedWindow;
}

- (void)setSelectedWindow:(NSWindow *)window {
    if (window == nil || [_windows containsObject:window])
        _selectedWindow = window;
}

- (BOOL)isTabBarEnabled {
    return _tabBarEnabled;
}

- (void)setTabBarEnabled:(BOOL)enabled {
    _tabBarEnabled = enabled;
}

- (BOOL)shouldShowTabBarWithOneItem {
    return _shouldShowTabBarWithOneItem;
}

- (void)setShouldShowTabBarWithOneItem:(BOOL)flag {
    _shouldShowTabBarWithOneItem = flag;
}

- (BOOL)isOverviewVisible {
    return _overviewVisible;
}

- (void)setOverviewVisible:(BOOL)visible {
    _overviewVisible = visible;
}

- (BOOL)allowsDraggingTabs {
    return _allowsDraggingTabs;
}

- (void)setAllowsDraggingTabs:(BOOL)flag {
    _allowsDraggingTabs = flag;
}

- (BOOL)allowsDetachingTabs {
    return _allowsDetachingTabs;
}

- (void)setAllowsDetachingTabs:(BOOL)flag {
    _allowsDetachingTabs = flag;
}

- (BOOL)isTabBarVisible {
    return _tabBarEnabled &&
           (_windows.count > 1 ||
            (_windows.count == 1 && _shouldShowTabBarWithOneItem));
}

- (void)addWindow:(NSWindow *)window {
    [self insertWindow:window atIndex:(NSInteger)_windows.count];
}

- (void)insertWindow:(NSWindow *)window atIndex:(NSInteger)index {
    if (window == nil || [_windows containsObject:window])
        return;
    if (index < 0)
        index = 0;
    if (index > (NSInteger)_windows.count)
        index = (NSInteger)_windows.count;
    [_windows insertObject:window atIndex:(NSUInteger)index];
    if (_selectedWindow == nil)
        _selectedWindow = window;
}

- (void)removeWindow:(NSWindow *)window {
    NSUInteger index = [_windows indexOfObject:window];
    if (index == NSNotFound)
        return;
    [_windows removeObjectAtIndex:index];
    if (_selectedWindow == window) {
        if (_windows.count == 0)
            _selectedWindow = nil;
        else {
            NSUInteger next = MIN(index, _windows.count - 1);
            _selectedWindow = [_windows objectAtIndex:next];
        }
    }
}

@end
