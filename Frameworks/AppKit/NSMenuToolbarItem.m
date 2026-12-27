/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSMenuToolbarItem implementation. */
#import "NSMenuToolbarItem.h"
#import <AppKit/NSMenu.h>
#import <objc/runtime.h>

@implementation NSMenuToolbarItem

- (instancetype)initWithItemIdentifier:(NSString *)itemIdentifier {
    self = [super initWithItemIdentifier:itemIdentifier];
    if (self != nil) {
        _menu = [[NSMenu alloc] init];
        _showsIndicator = YES;
    }
    return self;
}

- (void)dealloc {
    [_menu release];
    [super dealloc];
}

- (NSMenu *)menu {
    return _menu;
}

- (void)setMenu:(NSMenu *)menu {
    if (_menu != menu) {
        [_menu release];
        _menu = [menu retain];
    }
}

- (BOOL)showsIndicator {
    return _showsIndicator;
}

- (void)setShowsIndicator:(BOOL)showsIndicator {
    _showsIndicator = showsIndicator ? YES : NO;
}

@end

/* NSMenu property implemented here as a category while NSMenu.m is being
 * reworked on another track. macOS defaults allowsContextMenuPlugIns to YES. */
static const char kEdenNSMenuAllowsContextMenuPlugInsKey = 0;

@implementation NSMenu (EdenAllowsContextMenuPlugIns)

- (BOOL)allowsContextMenuPlugIns {
    NSNumber *value =
        objc_getAssociatedObject(self, &kEdenNSMenuAllowsContextMenuPlugInsKey);
    return value != nil ? [value boolValue] : YES;
}

- (void)setAllowsContextMenuPlugIns:(BOOL)flag {
    objc_setAssociatedObject(self, &kEdenNSMenuAllowsContextMenuPlugInsKey,
                             [NSNumber numberWithBool:flag],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

@end
