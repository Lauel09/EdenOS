/* Copyright (c) 2009 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSToolbarItemGroup.h>
#import <AppKit/NSSegmentedControl.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSStringDrawing.h>
#import <Foundation/NSArray.h>

static NSSegmentSwitchTracking EdenTrackingForSelectionMode(NSToolbarItemGroupSelectionMode mode) {
   switch (mode) {
    case NSToolbarItemGroupSelectionModeSelectAny:
     return NSSegmentSwitchTrackingSelectAny;
    case NSToolbarItemGroupSelectionModeMomentary:
     return NSSegmentSwitchTrackingMomentary;
    case NSToolbarItemGroupSelectionModeSelectOne:
    default:
     return NSSegmentSwitchTrackingSelectOne;
   }
}

@implementation NSToolbarItemGroup

-(id)initWithItemIdentifier:(NSString *)identifier {
   self = [super initWithItemIdentifier:identifier];
   if (self != nil) {
    _subitems = [[NSArray alloc] init];
    _selectionMode = NSToolbarItemGroupSelectionModeSelectOne;
    _controlRepresentation = NSToolbarItemGroupControlRepresentationAutomatic;
    _groupTarget = nil;
    _groupAction = NULL;
   }
   return self;
}

-(void)dealloc {
   [_subitems release];
   [super dealloc];
}

+(instancetype)groupWithItemIdentifier:(NSString *)itemIdentifier
                                titles:(NSArray *)titles
                         selectionMode:(NSToolbarItemGroupSelectionMode)selectionMode
                                labels:(NSArray *)labels
                                target:(id)target
                                action:(SEL)action {
   NSToolbarItemGroup *group = [[[self alloc] initWithItemIdentifier:itemIdentifier] autorelease];
   [group _configureWithTitles:titles
                        images:nil
                 selectionMode:selectionMode
                        labels:labels
                        target:target
                        action:action];
   return group;
}

+(instancetype)groupWithItemIdentifier:(NSString *)itemIdentifier
                                images:(NSArray *)images
                         selectionMode:(NSToolbarItemGroupSelectionMode)selectionMode
                                labels:(NSArray *)labels
                                target:(id)target
                                action:(SEL)action {
   NSToolbarItemGroup *group = [[[self alloc] initWithItemIdentifier:itemIdentifier] autorelease];
   [group _configureWithTitles:nil
                        images:images
                 selectionMode:selectionMode
                        labels:labels
                        target:target
                        action:action];
   return group;
}

-(void)_configureWithTitles:(NSArray *)titles
                     images:(NSArray *)images
              selectionMode:(NSToolbarItemGroupSelectionMode)selectionMode
                     labels:(NSArray *)labels
                     target:(id)target
                     action:(SEL)action {
   NSUInteger count = titles ? [titles count] : [images count];
   _selectionMode = selectionMode;
   _groupTarget = target;
   _groupAction = action;

   NSSegmentedControl *seg = [[[NSSegmentedControl alloc] initWithFrame:NSMakeRect(0.0, 0.0, 0.0, 28.0)] autorelease];
   [seg setSegmentCount:(NSInteger)count];
   [seg setSegmentStyle:NSSegmentStyleTexturedRounded];
   [seg setTrackingMode:EdenTrackingForSelectionMode(selectionMode)];
   [seg setTarget:self];
   [seg setAction:@selector(_segmentedControlAction:)];

   NSMutableArray *subs = [NSMutableArray arrayWithCapacity:count];
   NSDictionary *fontAttrs = [NSDictionary dictionaryWithObject:[NSFont systemFontOfSize:13.0]
                                                         forKey:NSFontAttributeName];
   CGFloat totalWidth = 0.0;

   for (NSUInteger i = 0; i < count; i++) {
    NSString *subId = [NSString stringWithFormat:@"%@.%lu", [self itemIdentifier], (unsigned long)i];
    NSToolbarItem *sub = [[[NSToolbarItem alloc] initWithItemIdentifier:subId] autorelease];
    CGFloat segW = 32.0;

    if (titles != nil && i < [titles count]) {
     NSString *t = [titles objectAtIndex:i];
     [seg setLabel:t forSegment:(NSInteger)i];
     [sub setTitle:t];
     CGFloat tw = ceil([t sizeWithAttributes:fontAttrs].width) + 16.0;
     if (tw > segW)
      segW = tw;
    }
    if (images != nil && i < [images count]) {
     NSImage *img = [images objectAtIndex:i];
     [seg setImage:img forSegment:(NSInteger)i];
     [sub setImage:img];
    }
    if (labels != nil && i < [labels count]) {
     NSString *lbl = [labels objectAtIndex:i];
     [sub setLabel:lbl];
     [seg setToolTip:lbl forSegment:(NSInteger)i];
    }
    [seg setWidth:segW forSegment:(NSInteger)i];
    totalWidth += segW;
    [subs addObject:sub];
   }

   if (totalWidth < 32.0)
    totalWidth = 32.0;
   [seg setFrame:NSMakeRect(0.0, 0.0, totalWidth, 28.0)];
   [self setSubitems:subs];
   [self setView:seg];
}

-(void)_segmentedControlAction:(id)sender {
   (void)sender;
   if (_groupAction != NULL) {
    [NSApp sendAction:_groupAction to:_groupTarget from:self];
   }
}

-(NSSegmentedControl *)_segmentedControl {
   NSView *v = [self view];
   if ([v isKindOfClass:[NSSegmentedControl class]])
    return (NSSegmentedControl *)v;
   return nil;
}

-(NSArray *)subitems {
   return _subitems;
}

-(void)setSubitems:(NSArray *)subitems {
   subitems = [subitems copy];
   [_subitems release];
   _subitems = subitems;
}

-(NSToolbarItemGroupSelectionMode)selectionMode {
   return _selectionMode;
}

-(void)setSelectionMode:(NSToolbarItemGroupSelectionMode)selectionMode {
   _selectionMode = selectionMode;
   NSSegmentedControl *seg = [self _segmentedControl];
   if (seg != nil)
    [seg setTrackingMode:EdenTrackingForSelectionMode(selectionMode)];
}

-(NSToolbarItemGroupControlRepresentation)controlRepresentation {
   return _controlRepresentation;
}

-(void)setControlRepresentation:(NSToolbarItemGroupControlRepresentation)controlRepresentation {
   _controlRepresentation = controlRepresentation;
}

-(NSInteger)selectedIndex {
   NSSegmentedControl *seg = [self _segmentedControl];
   if (seg != nil)
    return [seg selectedSegment];
   return -1;
}

-(void)setSelectedIndex:(NSInteger)selectedIndex {
   NSSegmentedControl *seg = [self _segmentedControl];
   if (seg != nil && selectedIndex >= 0 && selectedIndex < [seg segmentCount])
    [seg setSelectedSegment:selectedIndex];
}

-(void)setSelected:(BOOL)selected atIndex:(NSInteger)index {
   NSSegmentedControl *seg = [self _segmentedControl];
   if (seg != nil && index >= 0 && index < [seg segmentCount])
    [seg setSelected:selected forSegment:index];
}

-(BOOL)isSelectedAtIndex:(NSInteger)index {
   NSSegmentedControl *seg = [self _segmentedControl];
   if (seg != nil && index >= 0 && index < [seg segmentCount])
    return [seg isSelectedForSegment:index];
   return NO;
}

@end
