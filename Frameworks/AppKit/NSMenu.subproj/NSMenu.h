/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>

APPKIT_EXPORT NSString *const NSMenuDidEndTrackingNotification;
APPKIT_EXPORT NSString *const NSMenuDidChangeItemNotification;
APPKIT_EXPORT NSString *const NSMenuWillSendActionNotification;

@class NSScreen, NSMenu, NSMenuItem, NSWindow, NSEvent, NSView, NSFont;
@class NSMenuWindow;

@protocol NSMenuDelegate;

@interface NSMenu : NSObject <NSCopying> {
    NSMenu *_supermenu;
    NSString *_title;
    NSString *_name;
    NSMutableArray *_itemArray;
    BOOL _autoenablesItems;
    id<NSMenuDelegate> _delegate;
    NSMenuItem *_highlightedItem;
    NSMenuWindow *_menuWindow;
    CGFloat _minimumWidth;
    BOOL _isTracking;
    int _DBusItemID;
}

+ (void)popUpContextMenu:(NSMenu *)menu withEvent:(NSEvent *)event forView:(NSView *)view;
+ (void)popUpContextMenu:(NSMenu *)menu withEvent:(NSEvent *)event forView:(NSView *)view withFont:(NSFont *)font;
+ (void)setMenuBarVisible:(BOOL)visible;
+ (BOOL)menuBarVisible;

- (id)initWithTitle:(NSString *)title;
- (id)initWithCoder:(NSCoder *)coder;

- (NSMenu *)supermenu;
- (NSString *)title;
- (NSString *)identifier;
- (void)setIdentifier:(NSString *)identifier;
- (NSInteger)numberOfItems;
- (NSArray *)itemArray;
- (BOOL)autoenablesItems;
- (CGFloat)minimumWidth;
- (CGFloat)menuBarHeight;
- (NSMenuItem *)highlightedItem;

- (NSMenuItem *)itemAtIndex:(NSInteger)index;
- (NSMenuItem *)itemWithTag:(NSInteger)tag;
- (NSMenuItem *)itemWithTitle:(NSString *)title;

- (NSInteger)indexOfItem:(NSMenuItem *)item;
- (NSInteger)indexOfItemWithTag:(NSInteger)tag;
- (NSInteger)indexOfItemWithTitle:(NSString *)title;
- (NSInteger)indexOfItemWithRepresentedObject:object;
- (NSInteger)indexOfItemWithTarget:(id)target andAction:(SEL)action;
- (NSInteger)indexOfItemWithSubmenu:(NSMenu *)menu;

- (void)setSupermenu:(NSMenu *)value;
- (void)setTitle:(NSString *)title;
- (void)setItemArray:(NSArray *)array;
- (void)setAutoenablesItems:(BOOL)flag;
- (void)setMinimumWidth:(CGFloat)value;

- (void)addItem:(NSMenuItem *)item;
- (NSMenuItem *)addItemWithTitle:(NSString *)title action:(SEL)action keyEquivalent:(NSString *)keyEquivalent;

- (void)removeAllItems; // private, don't use outside framework
- (void)removeItem:(NSMenuItem *)item;
- (void)removeItemAtIndex:(NSInteger)index;

- (void)insertItem:(NSMenuItem *)item atIndex:(NSInteger)index;
- (NSMenuItem *)insertItemWithTitle:(NSString *)title action:(SEL)action keyEquivalent:(NSString *)keyEquivalent atIndex:(NSInteger)index;

- (void)setSubmenu:(NSMenu *)submenu forItem:(NSMenuItem *)item;

- (void)update;
- (void)sizeToFit;

- (void)itemChanged:(NSMenuItem *)item;

- (BOOL)performKeyEquivalent:(NSEvent *)event;
- (void)performActionForItemAtIndex:(NSInteger)index;

- (BOOL)popUpMenuPositioningItem:(NSMenuItem *)item atLocation:(NSPoint)location inView:(NSView *)view;
- (void)cancelTracking;
- (void)cancelTrackingWithoutAnimation;

- (void)setDelegate:(id<NSMenuDelegate>)object;
- (id<NSMenuDelegate>)delegate;

- (BOOL)_trackMenuBarItemAtIndex:(NSInteger)index withEvent:(NSEvent *)event;
- (void)_closeTrackingWindow;

@end

@interface NSObject (NSMenu_validateItem)
- (BOOL)validateMenuItem:(NSMenuItem *)item;
@end

@protocol NSMenuDelegate <NSObject>

@optional

- (NSRect)confinementRectForMenu:(NSMenu *)menu onScreen:(NSScreen *)screen;
- (BOOL)menuHasKeyEquivalent:(NSMenu *)menu forEvent:(NSEvent *)event target:(id *)target action:(SEL *)action;
- (void)menuNeedsUpdate:(NSMenu *)menu;
- (void)menuWillOpen:(NSMenu *)menu;
- (void)menuDidClose:(NSMenu *)menu;
- (NSInteger)numberOfItemsInMenu:(NSMenu *)menu;
- (void)menu:(NSMenu *)menu willHighlightItem:(NSMenuItem *)item;
- (BOOL)menu:(NSMenu *)menu updateItem:(NSMenuItem *)item atIndex:(NSInteger)index shouldCancel:(BOOL)shouldCancel;

@end
