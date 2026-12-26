/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSSharingServicePickerToolbarItem implementation. */
#import "NSSharingServicePickerToolbarItem.h"

@implementation NSSharingServicePickerToolbarItem {
    id<NSSharingServicePickerToolbarItemDelegate> _delegate;
    BOOL _isShowing;
    NSArray *_lastSharedItems;
}

- (instancetype)initWithItemIdentifier:(NSString *)itemIdentifier {
    self = [super initWithItemIdentifier:itemIdentifier];
    if (self != nil) {
        _delegate = nil;
        _isShowing = NO;
    }
    return self;
}

- (void)dealloc {
    [_lastSharedItems release];
    [super dealloc];
}

- (id<NSSharingServicePickerToolbarItemDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSSharingServicePickerToolbarItemDelegate>)delegate {
    _delegate = delegate;
    /* The host validates by asking the delegate for its items on assignment. */
    if ([delegate respondsToSelector:
                      @selector(itemsForSharingServicePickerToolbarItem:)]) {
        (void)[delegate itemsForSharingServicePickerToolbarItem:self];
    }
}

- (BOOL)isShowing {
    return _isShowing;
}

- (void)share:(id)sender {
    (void)sender;
    if (_isShowing)
        return;
    NSArray *items = nil;
    if ([_delegate respondsToSelector:
                        @selector(itemsForSharingServicePickerToolbarItem:)]) {
        items = [_delegate itemsForSharingServicePickerToolbarItem:self];
    }
    [_lastSharedItems release];
    _lastSharedItems = [items copy];
    if (_lastSharedItems.count == 0)
        return;
    _isShowing = YES;
}

- (void)_pickerDidClose {
    _isShowing = NO;
}

@end
