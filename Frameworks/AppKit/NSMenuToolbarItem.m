/* SPDX-License-Identifier: MPL-2.0 */
/* NSMenuToolbarItem implementation. */
#import "NSMenuToolbarItem.h"
#import <AppKit/NSMenu.h>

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
