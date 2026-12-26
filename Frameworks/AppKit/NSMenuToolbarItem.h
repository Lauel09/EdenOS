/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSMenuToolbarItem — toolbar item presenting a pull-down menu. */
#ifndef EDEN_NS_MENU_TOOLBAR_ITEM_H
#define EDEN_NS_MENU_TOOLBAR_ITEM_H

#import <Foundation/Foundation.h>
#import <AppKit/NSToolbarItem.h>

@class NSMenu;

NS_ASSUME_NONNULL_BEGIN

@interface NSMenuToolbarItem : NSToolbarItem {
    NSMenu *_menu;
    BOOL _showsIndicator;
}

- (instancetype)initWithItemIdentifier:(NSString *)itemIdentifier;
@property (nullable, strong) NSMenu *menu;
@property BOOL showsIndicator;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_MENU_TOOLBAR_ITEM_H */
