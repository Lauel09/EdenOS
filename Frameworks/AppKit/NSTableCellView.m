/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSTableCellView.m — Modern macOS view-based NSTableView cell container
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <objc/runtime.h>
#import <AppKit/NSTableCellView.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSImageView.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSDragging.h>
#import <AppKit/NSView+AutoLayout.h>
#import <Foundation/NSKeyedArchiver.h>

@implementation NSView (NSUserInterfaceItemIdentification)

- (void)prepareForReuse {
    /* Default no-op; subclasses override to reset transient state before reuse. */
}

@end

@implementation NSTableCellView

- (id)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _backgroundStyle = NSBackgroundStyleNormal;
        _rowSizeStyle = NSTableViewRowSizeStyleDefault;
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        _backgroundStyle = NSBackgroundStyleNormal;
        _rowSizeStyle = NSTableViewRowSizeStyleDefault;
        if ([coder allowsKeyedCoding]) {
            NSKeyedUnarchiver *keyed = (NSKeyedUnarchiver *)coder;
            NSString *ident = [keyed decodeObjectForKey:@"NSUserInterfaceItemIdentifier"];
            if (ident == nil)
                ident = [keyed decodeObjectForKey:@"NSIdentifier"];
            if (ident != nil)
                [self setIdentifier:ident];
            _objectValue = [[keyed decodeObjectForKey:@"NSObjectValue"] retain];
            _textField = [keyed decodeObjectForKey:@"NSTextField"];
            _imageView = [keyed decodeObjectForKey:@"NSImageView"];
        }
    }
    return self;
}

- (void)dealloc {
    [_objectValue release];
    [_savedTextColor release];
    [super dealloc];
}

- (BOOL)isFlipped {
    return YES;
}

- (id)objectValue {
    return _objectValue;
}

- (void)setObjectValue:(id)objectValue {
    if (_objectValue != objectValue) {
        [objectValue retain];
        [_objectValue release];
        _objectValue = objectValue;
    }
}

- (NSTextField *)textField {
    return _textField;
}

- (void)setTextField:(NSTextField *)textField {
    _textField = textField;
    [_savedTextColor release];
    _savedTextColor = [[_textField textColor] retain];
    if (_textField != nil && [_textField superview] == nil) {
        [self addSubview:_textField];
    }
    if (_backgroundStyle == NSBackgroundStyleEmphasized) {
        [self _applyBackgroundStyleToSubviews];
    }
}

- (NSImageView *)imageView {
    return _imageView;
}

- (void)setImageView:(NSImageView *)imageView {
    _imageView = imageView;
    if (_imageView != nil && [_imageView superview] == nil) {
        [self addSubview:_imageView];
    }
    [self _applyBackgroundStyleToSubviews];
}

- (NSBackgroundStyle)backgroundStyle {
    return _backgroundStyle;
}

- (void)_applyBackgroundStyleToSubviews {
    BOOL emphasized = (_backgroundStyle == NSBackgroundStyleEmphasized);
    if (_textField != nil) {
        if ([[_textField cell] respondsToSelector:@selector(setBackgroundStyle:)]) {
            [[_textField cell] setBackgroundStyle:_backgroundStyle];
        }
        if (emphasized) {
            if (_savedTextColor == nil) {
                _savedTextColor = [[_textField textColor] retain];
            }
            [_textField setTextColor:[NSColor whiteColor]];
        } else {
            NSColor *restoreColor = (_savedTextColor != nil) ? (NSColor *)_savedTextColor : [NSColor labelColor];
            [_textField setTextColor:restoreColor];
        }
        [_textField setDrawsBackground:NO];
    }
    if (_imageView != nil && [[_imageView cell] respondsToSelector:@selector(setBackgroundStyle:)]) {
        [[_imageView cell] setBackgroundStyle:_backgroundStyle];
    }
}

- (void)setBackgroundStyle:(NSBackgroundStyle)backgroundStyle {
    if (_backgroundStyle != backgroundStyle) {
        _backgroundStyle = backgroundStyle;
        [self _applyBackgroundStyleToSubviews];
        [self setNeedsDisplay:YES];
    }
}

- (NSTableViewRowSizeStyle)rowSizeStyle {
    return _rowSizeStyle;
}

- (void)setRowSizeStyle:(NSTableViewRowSizeStyle)rowSizeStyle {
    _rowSizeStyle = rowSizeStyle;
}

- (NSArray *)draggingImageComponents {
    NSRect bounds = [self bounds];
    if (bounds.size.width <= 0.0 || bounds.size.height <= 0.0)
        return [NSArray array];
    NSBitmapImageRep *rep = [self bitmapImageRepForCachingDisplayInRect:bounds];
    if (rep == nil)
        return [NSArray array];
    [self cacheDisplayInRect:bounds toBitmapImageRep:rep];
    NSImage *image = [[[NSImage alloc] initWithSize:bounds.size] autorelease];
    [image addRepresentation:rep];
    NSDraggingImageComponent *component =
        [NSDraggingImageComponent draggingImageComponentWithKey:NSDraggingImageComponentIconKey];
    [component setContents:image];
    [component setFrame:NSMakeRect(0.0, 0.0, bounds.size.width, bounds.size.height)];
    return [NSArray arrayWithObject:component];
}

- (void)prepareForReuse {
    [super prepareForReuse];
    [_objectValue release];
    _objectValue = nil;
    [self setBackgroundStyle:NSBackgroundStyleNormal];
}

- (void)_layoutStandardSubviewsIfUnconstrained {
    if ([[self constraints] count] > 0)
        return;

    NSRect bounds = [self bounds];
    if (bounds.size.width <= 0.0 || bounds.size.height <= 0.0)
        return;

    CGFloat leftX = 4.0;
    CGFloat rightPad = 4.0;

    if (_imageView != nil && [_imageView superview] == self &&
        [_imageView translatesAutoresizingMaskIntoConstraints]) {
        CGFloat iconDim = MIN(bounds.size.height - 4.0, 18.0);
        if (iconDim < 12.0) iconDim = MIN(bounds.size.height, 12.0);
        CGFloat iy = floor((bounds.size.height - iconDim) * 0.5);
        [_imageView setFrame:NSMakeRect(leftX, iy, iconDim, iconDim)];
        leftX += iconDim + 6.0;
    }

    if (_textField != nil && [_textField superview] == self &&
        [_textField translatesAutoresizingMaskIntoConstraints]) {
        CGFloat availW = MAX(0.0, bounds.size.width - leftX - rightPad);
        NSRect tfFrame = [_textField frame];
        CGFloat tfH = tfFrame.size.height;
        if (tfH <= 0.0 || tfH > bounds.size.height) {
            NSFont *font = [_textField font];
            CGFloat lineH = font ? ceil([font pointSize] * 1.35) : 17.0;
            tfH = MIN(bounds.size.height, MAX(lineH, 17.0));
        }
        CGFloat ty = floor((bounds.size.height - tfH) * 0.5);
        [_textField setFrame:NSMakeRect(leftX, ty, availW, tfH)];
    }
}

- (void)layout {
    [super layout];
    [self _layoutStandardSubviewsIfUnconstrained];
}

- (void)resizeSubviewsWithOldSize:(NSSize)oldSize {
    [super resizeSubviewsWithOldSize:oldSize];
    [self _layoutStandardSubviewsIfUnconstrained];
}

@end
