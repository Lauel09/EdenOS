/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPickerTouchBarItem implementation. */
#import "NSPickerTouchBarItem.h"
#import <AppKit/NSImage.h>
#import <AppKit/NSColor.h>

@implementation NSPickerTouchBarItem {
    NSMutableArray *_labels;
    NSMutableArray *_images;
    NSMutableArray *_enabled;
    NSInteger _selectedIndex;
    NSPickerTouchBarItemSelectionMode _selectionMode;
    NSPickerTouchBarItemControlRepresentation _controlRepresentation;
    NSString *_collapsedRepresentationLabel;
    NSImage *_collapsedRepresentationImage;
    NSColor *_selectionColor;
    id _target;
    SEL _action;
    BOOL _itemEnabled;
    NSString *_customizationLabel;
}

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self != nil) {
        _labels = [[NSMutableArray alloc] init];
        _images = [[NSMutableArray alloc] init];
        _enabled = [[NSMutableArray alloc] init];
        _selectedIndex = -1;
        _selectionMode = NSPickerTouchBarItemSelectionModeSelectOne;
        _controlRepresentation = NSPickerTouchBarItemControlRepresentationAutomatic;
        _itemEnabled = YES;
        _customizationLabel = [@"" copy];
    }
    return self;
}

- (void)dealloc {
    [_labels release];
    [_images release];
    [_enabled release];
    [_collapsedRepresentationLabel release];
    [_collapsedRepresentationImage release];
    [_selectionColor release];
    [_customizationLabel release];
    [super dealloc];
}

+ (instancetype)pickerTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                          labels:(NSArray<NSString *> *)labels
                                   selectionMode:(NSPickerTouchBarItemSelectionMode)selectionMode
                                          target:(id)target
                                          action:(SEL)action {
    NSPickerTouchBarItem *item = [[self alloc] initWithIdentifier:identifier];
    item.selectionMode = selectionMode;
    item.target = target;
    item.action = action;
    [item setNumberOfOptions:(NSInteger)[labels count]];
    for (NSInteger index = 0; index < (NSInteger)[labels count]; index++)
        [item setLabel:labels[(NSUInteger)index] atIndex:index];
    return [item autorelease];
}

+ (instancetype)pickerTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                          images:(NSArray<NSImage *> *)images
                                   selectionMode:(NSPickerTouchBarItemSelectionMode)selectionMode
                                          target:(id)target
                                          action:(SEL)action {
    NSPickerTouchBarItem *item = [[self alloc] initWithIdentifier:identifier];
    item.selectionMode = selectionMode;
    item.target = target;
    item.action = action;
    [item setNumberOfOptions:(NSInteger)[images count]];
    for (NSInteger index = 0; index < (NSInteger)[images count]; index++)
        [item setImage:images[(NSUInteger)index] atIndex:index];
    return [item autorelease];
}

- (NSInteger)numberOfOptions {
    return (NSInteger)[_labels count];
}

- (void)setNumberOfOptions:(NSInteger)numberOfOptions {
    if (numberOfOptions < 0)
        numberOfOptions = 0;
    while ((NSInteger)[_labels count] < numberOfOptions) {
        [_labels addObject:@""];
        [_images addObject:[NSNull null]];
        [_enabled addObject:[NSNumber numberWithBool:YES]];
    }
    while ((NSInteger)[_labels count] > numberOfOptions) {
        [_labels removeLastObject];
        [_images removeLastObject];
        [_enabled removeLastObject];
    }
    if (_selectedIndex >= numberOfOptions)
        _selectedIndex = -1;
}

- (NSInteger)selectedIndex {
    return _selectedIndex;
}

- (void)setSelectedIndex:(NSInteger)selectedIndex {
    _selectedIndex = (selectedIndex >= -1 && selectedIndex < (NSInteger)[_labels count])
        ? selectedIndex
        : -1;
}

- (NSPickerTouchBarItemSelectionMode)selectionMode {
    return _selectionMode;
}

- (void)setSelectionMode:(NSPickerTouchBarItemSelectionMode)selectionMode {
    _selectionMode = selectionMode;
}

- (NSPickerTouchBarItemControlRepresentation)controlRepresentation {
    return _controlRepresentation;
}

- (void)setControlRepresentation:(NSPickerTouchBarItemControlRepresentation)controlRepresentation {
    _controlRepresentation = controlRepresentation;
}

- (NSString *)collapsedRepresentationLabel {
    return _collapsedRepresentationLabel;
}

- (void)setCollapsedRepresentationLabel:(NSString *)label {
    NSString *copy = [label copy];
    [_collapsedRepresentationLabel release];
    _collapsedRepresentationLabel = copy;
}

- (NSImage *)collapsedRepresentationImage {
    return _collapsedRepresentationImage;
}

- (void)setCollapsedRepresentationImage:(NSImage *)image {
    if (_collapsedRepresentationImage != image) {
        [_collapsedRepresentationImage release];
        _collapsedRepresentationImage = [image retain];
    }
}

- (NSColor *)selectionColor {
    return _selectionColor;
}

- (void)setSelectionColor:(NSColor *)selectionColor {
    NSColor *copy = [selectionColor copy];
    [_selectionColor release];
    _selectionColor = copy;
}

- (id)target {
    return _target;
}

- (void)setTarget:(id)target {
    _target = target;
}

- (SEL)action {
    return _action;
}

- (void)setAction:(SEL)action {
    _action = action;
}

- (BOOL)isEnabled {
    return _itemEnabled;
}

- (void)setEnabled:(BOOL)enabled {
    _itemEnabled = enabled ? YES : NO;
}

- (NSString *)customizationLabel {
    return _customizationLabel;
}

- (void)setCustomizationLabel:(NSString *)customizationLabel {
    NSString *copy = [customizationLabel copy] ?: [@"" copy];
    [_customizationLabel release];
    _customizationLabel = copy;
}

- (NSString *)labelAtIndex:(NSInteger)index {
    if (index < 0 || index >= (NSInteger)[_labels count])
        return @"";
    return _labels[(NSUInteger)index];
}

- (void)setLabel:(NSString *)label atIndex:(NSInteger)index {
    if (index < 0 || index >= (NSInteger)[_labels count])
        [NSException raise:NSRangeException
                    format:@"NSPickerTouchBarItem label index %ld out of range",
                           (long)index];
    if (label == nil)
        [NSException raise:NSInvalidArgumentException
                    format:@"NSPickerTouchBarItem label cannot be nil"];
    NSString *copy = [label copy];
    [_labels replaceObjectAtIndex:(NSUInteger)index withObject:copy];
    [copy release];
}

- (NSImage *)imageAtIndex:(NSInteger)index {
    if (index < 0 || index >= (NSInteger)[_images count])
        [NSException raise:NSRangeException
                    format:@"NSPickerTouchBarItem image index %ld out of range",
                           (long)index];
    id value = _images[(NSUInteger)index];
    if (value == [NSNull null])
        return [[[NSImage alloc] init] autorelease];
    return value;
}

- (void)setImage:(NSImage *)image atIndex:(NSInteger)index {
    if (index < 0 || index >= (NSInteger)[_images count])
        [NSException raise:NSRangeException
                    format:@"NSPickerTouchBarItem image index %ld out of range",
                           (long)index];
    if (image == nil)
        [NSException raise:NSInvalidArgumentException
                    format:@"NSPickerTouchBarItem image cannot be nil"];
    [_images replaceObjectAtIndex:(NSUInteger)index withObject:image];
}

- (BOOL)isEnabledAtIndex:(NSInteger)index {
    if (index < 0 || index >= (NSInteger)[_enabled count])
        return YES;
    return [_enabled[(NSUInteger)index] boolValue];
}

- (void)setEnabled:(BOOL)enabled atIndex:(NSInteger)index {
    if (index < 0 || index >= (NSInteger)[_enabled count])
        [NSException raise:NSRangeException
                    format:@"NSPickerTouchBarItem enabled index %ld out of range",
                           (long)index];
    [_enabled replaceObjectAtIndex:(NSUInteger)index
                        withObject:[NSNumber numberWithBool:enabled]];
}

@end
