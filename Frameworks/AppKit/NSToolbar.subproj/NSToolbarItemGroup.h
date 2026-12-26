/* Copyright (c) 2009 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSToolbarItem.h>

@class NSArray;

enum {
    NSToolbarItemGroupSelectionModeSelectOne = 0,
    NSToolbarItemGroupSelectionModeSelectAny = 1,
    NSToolbarItemGroupSelectionModeMomentary = 2,
};
typedef NSInteger NSToolbarItemGroupSelectionMode;

enum {
    NSToolbarItemGroupControlRepresentationAutomatic = 0,
    NSToolbarItemGroupControlRepresentationExpanded = 1,
    NSToolbarItemGroupControlRepresentationCollapsed = 2,
};
typedef NSInteger NSToolbarItemGroupControlRepresentation;

@interface NSToolbarItemGroup : NSToolbarItem {
    NSArray *_subitems;
    NSToolbarItemGroupSelectionMode _selectionMode;
    NSToolbarItemGroupControlRepresentation _controlRepresentation;
    id _groupTarget;
    SEL _groupAction;
}

+ (instancetype)groupWithItemIdentifier:(NSString *)itemIdentifier
                                 titles:(NSArray *)titles
                          selectionMode:(NSToolbarItemGroupSelectionMode)selectionMode
                                 labels:(NSArray *)labels
                                 target:(id)target
                                 action:(SEL)action;

+ (instancetype)groupWithItemIdentifier:(NSString *)itemIdentifier
                                 images:(NSArray *)images
                          selectionMode:(NSToolbarItemGroupSelectionMode)selectionMode
                                 labels:(NSArray *)labels
                                 target:(id)target
                                 action:(SEL)action;

- (NSArray *)subitems;
- (void)setSubitems:(NSArray *)subitems;

- (NSToolbarItemGroupSelectionMode)selectionMode;
- (void)setSelectionMode:(NSToolbarItemGroupSelectionMode)selectionMode;

- (NSToolbarItemGroupControlRepresentation)controlRepresentation;
- (void)setControlRepresentation:(NSToolbarItemGroupControlRepresentation)controlRepresentation;

- (NSInteger)selectedIndex;
- (void)setSelectedIndex:(NSInteger)selectedIndex;
- (void)setSelected:(BOOL)selected atIndex:(NSInteger)index;
- (BOOL)isSelectedAtIndex:(NSInteger)index;

@end
