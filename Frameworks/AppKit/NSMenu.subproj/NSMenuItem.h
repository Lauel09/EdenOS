/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSObject.h>
#import <AppKit/NSUserInterfaceValidation.h>
#import <AppKit/NSEvent.h>

@class NSMenu, NSImage, NSAttributedString, NSView;

@interface NSMenuItem : NSObject <NSCopying, NSValidatedUserInterfaceItem> {
    NSMenu *_menu;
    NSString *_title;
    NSAttributedString *_atitle;
    id _target;
    SEL _action;
    NSString *_keyEquivalent;
    NSEventModifierFlags _keyEquivalentModifierMask;
    NSString *_mnemonic;
    NSUInteger _mnemonicLocation;
    NSMenu *_submenu;
    NSInteger _tag;
    NSInteger _indentationLevel;
    BOOL _enabled;
    BOOL _hidden;
    BOOL _highlighted;
    BOOL _isAlternate;
    BOOL _allowsKeyEquivalentWhenHidden;
    NSInteger _state;
    id _representedObject;
    NSImage *_image;
    NSImage *_onStateImage;
    NSImage *_offStateImage;
    NSImage *_mixedStateImage;
    NSView *_view;
    NSString *_toolTip;
    int _DBusItemID;
}

+ (NSMenuItem *)separatorItem;
+ (BOOL)usesUserKeyEquivalents;
+ (void)setUsesUserKeyEquivalents:(BOOL)value;

- (id)initWithTitle:(NSString *)title action:(SEL)action keyEquivalent:(NSString *)keyEquivalent;
- (id)initWithCoder:(NSCoder *)coder;

- (NSMenu *)menu;
- (NSMenuItem *)parentItem;
- (NSString *)identifier;
- (void)setIdentifier:(NSString *)identifier;
- (NSString *)accessibilityTitle;
- (void)setAccessibilityTitle:(NSString *)title;
- (NSString *)accessibilityLabel;
- (void)setAccessibilityLabel:(NSString *)label;
- (NSString *)accessibilityHelp;
- (void)setAccessibilityHelp:(NSString *)help;
- (NSString *)accessibilityIdentifier;
- (void)setAccessibilityIdentifier:(NSString *)identifier;
- (NSString *)accessibilityRole;
- (void)setAccessibilityRole:(NSString *)role;
- (NSString *)accessibilityRoleDescription;
- (void)setAccessibilityRoleDescription:(NSString *)description;
- (id)accessibilityValue;
- (void)setAccessibilityValue:(id)value;
- (NSString *)title;
- (NSAttributedString *)attributedTitle;
- (NSString *)mnemonic;
- (NSUInteger)mnemonicLocation;
- (id)target;
- (SEL)action;
- (NSInteger)indentationLevel;
- (NSInteger)tag;
- (NSInteger)state;
- (NSString *)keyEquivalent;
- (NSEventModifierFlags)keyEquivalentModifierMask;
- (NSImage *)image;
- (NSImage *)onStateImage;
- (NSImage *)offStateImage;
- (NSImage *)mixedStateImage;
- (NSView *)view;
- (NSString *)toolTip;
- (int)DBusItemID;

- (id)representedObject;

- (BOOL)hasSubmenu;
- (NSMenu *)submenu;

- (BOOL)isSeparatorItem;
- (BOOL)isEnabled;
- (BOOL)isHidden;
- (BOOL)isHiddenOrHasHiddenAncestor;
- (BOOL)isHighlighted;
- (BOOL)isAlternate;
- (BOOL)allowsKeyEquivalentWhenHidden;

- (void)setTitle:(NSString *)title;
- (void)setAttributedTitle:(NSAttributedString *)title;
- (void)setTitleWithMnemonic:(NSString *)mnemonic;
- (void)setMnemonicLocation:(NSUInteger)location;
- (void)setTarget:target;
- (void)setAction:(SEL)action;
- (void)setIndentationLevel:(NSInteger)indentationLevel;
- (void)setTag:(NSInteger)tag;
- (void)setState:(NSInteger)state;
- (void)setKeyEquivalent:(NSString *)keyEquivalent;
- (void)setKeyEquivalentModifierMask:(NSEventModifierFlags)mask;
- (void)setImage:(NSImage *)image;
- (void)setOnStateImage:(NSImage *)image;
- (void)setOffStateImage:(NSImage *)image;
- (void)setMixedStateImage:(NSImage *)image;
- (void)setRepresentedObject:object;
- (void)setSubmenu:(NSMenu *)submenu;
- (void)setEnabled:(BOOL)flag;
- (void)setHidden:(BOOL)flag;
- (void)setAlternate:(BOOL)flag;
- (void)setAllowsKeyEquivalentWhenHidden:(BOOL)flag;
- (void)setView:(NSView *)view;
- (void)setToolTip:(NSString *)toolTip;
- (void)setDBusItemID:(int)tag;

- (void)_setMenu:(NSMenu *)menu;
- (void)_setHighlighted:(BOOL)flag;

- (NSString *)_keyEquivalentDescription;

@end
