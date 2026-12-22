/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSSearchToolbarItem.m -- Modern macOS toolbar item managing an expandable
 * NSSearchField with beginSearchInteraction / endSearchInteraction.
 */

#import <AppKit/NSSearchToolbarItem.h>
#import <AppKit/NSSearchField.h>
#import <AppKit/NSToolbar.h>
#import <AppKit/NSToolbarView.h>
#import <AppKit/NSWindow.h>

@interface NSToolbar (NSSearchToolbarItemPrivate)
- (NSToolbarView *)_view;
@end

static const CGFloat kEdenSearchDefaultPreferredWidth = 240.0;
static const CGFloat kEdenSearchDefaultCollapsedWidth = 120.0;
static const CGFloat kEdenSearchDefaultHeight = 24.0;

@implementation NSSearchToolbarItem

- (instancetype)initWithItemIdentifier:(NSString *)identifier {
    self = [super initWithItemIdentifier:identifier];
    if (self != nil) {
        _resignsFirstResponderWithCancel = YES;
        _preferredWidthForSearchField = kEdenSearchDefaultPreferredWidth;
        _collapsedWidth = kEdenSearchDefaultCollapsedWidth;
        _isSearchInteractionActive = NO;
        NSSearchField *defaultField = [[[NSSearchField alloc]
            initWithFrame:NSMakeRect(0.0, 0.0, _collapsedWidth, kEdenSearchDefaultHeight)]
            autorelease];
        [self setSearchField:defaultField];
    }
    return self;
}

- (void)dealloc {
    [_searchField release];
    _searchField = nil;
    [super dealloc];
}

- (NSSearchField *)searchField {
    return _searchField;
}

- (void)setSearchField:(NSSearchField *)searchField {
    if (_searchField == searchField) {
        return;
    }
    [searchField retain];
    [_searchField release];
    _searchField = searchField;
    [super setView:_searchField];
    if (_searchField != nil) {
        NSRect f = [_searchField frame];
        if (f.size.width > 0.0) {
            _collapsedWidth = f.size.width;
        }
        [self _edenApplySearchFieldWidth];
    }
}

- (BOOL)resignsFirstResponderWithCancel {
    return _resignsFirstResponderWithCancel;
}

- (void)setResignsFirstResponderWithCancel:(BOOL)resigns {
    _resignsFirstResponderWithCancel = resigns;
}

- (CGFloat)preferredWidthForSearchField {
    return _preferredWidthForSearchField;
}

- (void)setPreferredWidthForSearchField:(CGFloat)width {
    _preferredWidthForSearchField = width;
    if (_isSearchInteractionActive) {
        [self _edenApplySearchFieldWidth];
        [[[self toolbar] _view] layoutViews];
    }
}

- (void)_edenApplySearchFieldWidth {
    if (_searchField == nil) {
        return;
    }
    CGFloat targetW = _isSearchInteractionActive ? _preferredWidthForSearchField : _collapsedWidth;
    if (targetW < 40.0) {
        targetW = kEdenSearchDefaultCollapsedWidth;
    }
    NSRect f = [_searchField frame];
    CGFloat h = f.size.height > 0.0 ? f.size.height : kEdenSearchDefaultHeight;
    [_searchField setFrameSize:NSMakeSize(targetW, h)];
    [self setMinSize:NSMakeSize(targetW, h)];
    [self setMaxSize:NSMakeSize(targetW, h)];
}

- (void)beginSearchInteraction {
    _isSearchInteractionActive = YES;
    [self _edenApplySearchFieldWidth];
    if (_searchField != nil) {
        NSWindow *win = [_searchField window];
        if (win != nil) {
            [win makeFirstResponder:_searchField];
        }
    }
    [[[self toolbar] _view] layoutViews];
}

- (void)endSearchInteraction {
    _isSearchInteractionActive = NO;
    if (_searchField != nil) {
        NSWindow *win = [_searchField window];
        if (win != nil) {
            [win endEditingFor:_searchField];
            if ([win firstResponder] == _searchField) {
                [win makeFirstResponder:nil];
            }
        }
    }
    [self _edenApplySearchFieldWidth];
    [[[self toolbar] _view] layoutViews];
}

- (NSSize)constrainedSize {
    CGFloat targetW = _isSearchInteractionActive ? _preferredWidthForSearchField : _collapsedWidth;
    CGFloat h = _searchField ? NSHeight([_searchField frame]) : kEdenSearchDefaultHeight;
    if (h <= 0.0) {
        h = kEdenSearchDefaultHeight;
    }
    return NSMakeSize(targetW, h);
}

@end
