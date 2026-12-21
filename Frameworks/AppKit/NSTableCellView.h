/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSTableCellView.h — Modern macOS view-based NSTableView cell container
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSView.h>
#import <AppKit/NSCell.h>
#import <AppKit/AppKitExport.h>

@class NSTextField, NSImageView;

#ifndef EDEN_NSUSERINTERFACEITEMIDENTIFIER_DEFINED
#define EDEN_NSUSERINTERFACEITEMIDENTIFIER_DEFINED
typedef NSString *NSUserInterfaceItemIdentifier;
#endif

#ifndef EDEN_NSBACKGROUNDSTYLE_MODERN_DEFINED
#define EDEN_NSBACKGROUNDSTYLE_MODERN_DEFINED
enum {
    NSBackgroundStyleNormal = NSBackgroundStyleLight,
    NSBackgroundStyleEmphasized = NSBackgroundStyleDark
};
#endif

#ifndef EDEN_NSTABLEVIEWROWSIZESTYLE_DEFINED
#define EDEN_NSTABLEVIEWROWSIZESTYLE_DEFINED
typedef NS_ENUM(NSInteger, NSTableViewRowSizeStyle) {
    NSTableViewRowSizeStyleDefault = -1,
    NSTableViewRowSizeStyleCustom = 0,
    NSTableViewRowSizeStyleSmall = 1,
    NSTableViewRowSizeStyleMedium = 2,
    NSTableViewRowSizeStyleLarge = 3
};
#endif

@protocol NSUserInterfaceItemIdentification
@property (copy) NSUserInterfaceItemIdentifier identifier;
@end

@interface NSView (NSUserInterfaceItemIdentification) <NSUserInterfaceItemIdentification>
- (NSUserInterfaceItemIdentifier)identifier;
- (void)setIdentifier:(NSUserInterfaceItemIdentifier)identifier;
- (void)prepareForReuse;
@end

@interface NSTableCellView : NSView {
    id _objectValue;
    NSTextField *_textField;
    NSImageView *_imageView;
    NSBackgroundStyle _backgroundStyle;
    NSTableViewRowSizeStyle _rowSizeStyle;
    id _savedTextColor;
}

@property (retain) id objectValue;
@property (assign) NSTextField *textField;
@property (assign) NSImageView *imageView;
@property NSBackgroundStyle backgroundStyle;
@property NSTableViewRowSizeStyle rowSizeStyle;
@property (readonly, retain) NSArray *draggingImageComponents;

- (id)objectValue;
- (void)setObjectValue:(id)objectValue;

- (NSTextField *)textField;
- (void)setTextField:(NSTextField *)textField;

- (NSImageView *)imageView;
- (void)setImageView:(NSImageView *)imageView;

- (NSBackgroundStyle)backgroundStyle;
- (void)setBackgroundStyle:(NSBackgroundStyle)backgroundStyle;

- (NSTableViewRowSizeStyle)rowSizeStyle;
- (void)setRowSizeStyle:(NSTableViewRowSizeStyle)rowSizeStyle;

- (NSArray *)draggingImageComponents;
- (void)prepareForReuse;

@end
