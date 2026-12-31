/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSWindowTabGroup implementation. */
#import "NSWindowTabGroup.h"
#import "NSWindow.h"
#import <objc/runtime.h>

static char kEdenWindowTabGroupAssociationKey;

NSWindowTabGroup *_edenWindowGetTabGroup(NSWindow *window);
NSWindowTabGroup *_edenWindowGetTabGroup(NSWindow *window) {
    return objc_getAssociatedObject(window, &kEdenWindowTabGroupAssociationKey);
}

void _edenWindowSetTabGroup(NSWindow *window, NSWindowTabGroup *group);
void _edenWindowSetTabGroup(NSWindow *window, NSWindowTabGroup *group) {
    objc_setAssociatedObject(window, &kEdenWindowTabGroupAssociationKey, group,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

static void _edenRefreshTabWindow(NSWindow *window) {
    NSView *frameView = [[window contentView] superview];
    if ([frameView respondsToSelector:@selector(_edenApplyTabInset)])
        [frameView performSelector:@selector(_edenApplyTabInset)];
    [frameView setNeedsDisplay:YES];
}

@interface NSWindowTabGroup (EdenPrivate)
- (void)_edenWindowWillClose:(NSNotification *)note;
- (void)_edenRefreshAll;
@end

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
    for (NSWindow *window in _windows) {
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:NSWindowWillCloseNotification
                                                      object:window];
    }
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
    if (window != nil && ![_windows containsObject:window])
        return;
    if (window == _selectedWindow)
        return;
    NSWindow *old = _selectedWindow;
    _selectedWindow = window;
    if (old != nil && window != nil) {
        [window setFrame:[old frame] display:NO];
        [old orderOut:nil];
        [window makeKeyAndOrderFront:nil];
    } else if (window != nil) {
        [window makeKeyAndOrderFront:nil];
    }
    [self _edenRefreshAll];
}

- (BOOL)isTabBarEnabled {
    return _tabBarEnabled;
}

- (void)setTabBarEnabled:(BOOL)enabled {
    _tabBarEnabled = enabled;
    [self _edenRefreshAll];
}

- (BOOL)shouldShowTabBarWithOneItem {
    return _shouldShowTabBarWithOneItem;
}

- (void)setShouldShowTabBarWithOneItem:(BOOL)flag {
    _shouldShowTabBarWithOneItem = flag;
    [self _edenRefreshAll];
}

- (BOOL)isOverviewVisible {
    return _overviewVisible;
}

- (void)setOverviewVisible:(BOOL)visible {
    _overviewVisible = visible;
    [self _edenRefreshAll];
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
           ([_windows count] > 1 ||
            ([_windows count] == 1 && _shouldShowTabBarWithOneItem));
}

- (void)_edenRefreshAll {
    NSArray *snapshot = [_windows copy];
    for (NSWindow *window in snapshot)
        _edenRefreshTabWindow(window);
    [snapshot release];
}

- (void)addWindow:(NSWindow *)window {
    [self insertWindow:window atIndex:(NSInteger)_windows.count];
}

- (void)insertWindow:(NSWindow *)window atIndex:(NSInteger)index {
    if (window == nil || [_windows containsObject:window])
        return;
    NSWindowTabGroup *other = _edenWindowGetTabGroup(window);
    if (other != nil && other != self)
        [other removeWindow:window];
    if (index < 0)
        index = 0;
    if (index > (NSInteger)_windows.count)
        index = (NSInteger)_windows.count;
    [_windows insertObject:window atIndex:(NSUInteger)index];
    _edenWindowSetTabGroup(window, self);
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(_edenWindowWillClose:)
                                                 name:NSWindowWillCloseNotification
                                               object:window];
    if (_selectedWindow == nil) {
        _selectedWindow = window;
    } else if (window != _selectedWindow) {
        [window setFrame:[_selectedWindow frame] display:NO];
        [window orderOut:nil];
    }
    [self _edenRefreshAll];
}

- (void)removeWindow:(NSWindow *)window {
    NSUInteger index = [_windows indexOfObject:window];
    if (index == NSNotFound)
        return;
    [self retain];
    [window retain];
    [[NSNotificationCenter defaultCenter] removeObserver:self
                                                    name:NSWindowWillCloseNotification
                                                  object:window];
    [_windows removeObjectAtIndex:index];
    if (_edenWindowGetTabGroup(window) == self)
        _edenWindowSetTabGroup(window, nil);
    if (_selectedWindow == window) {
        if ([_windows count] == 0) {
            _selectedWindow = nil;
        } else {
            NSUInteger next = MIN(index, [_windows count] - 1);
            _selectedWindow = [_windows objectAtIndex:next];
            [_selectedWindow setFrame:[window frame] display:NO];
            [_selectedWindow makeKeyAndOrderFront:nil];
        }
    }
    _edenRefreshTabWindow(window);
    [self _edenRefreshAll];
    [window release];
    [self release];
}

- (void)_edenWindowWillClose:(NSNotification *)note {
    NSWindow *window = [note object];
    [self removeWindow:window];
}

@end
