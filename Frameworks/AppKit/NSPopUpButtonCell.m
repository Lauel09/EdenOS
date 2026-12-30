/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSAppearance.h>
#import <AppKit/NSPopUpButtonCell.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsStyle.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSPopUpWindow.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSRaise.h>
#include <math.h>

@interface NSCell (EdenUpdateControlView)
- (void)_edenUpdateControlView;
@end

@implementation NSPopUpButtonCell

-(id)init {
   self = [super init];
   _pullsDown = NO;
   _autoenablesItems = YES;
   _usesItemFromMenu = YES;
   _menu = [[NSMenu alloc] init];
   _selectedIndex = -1;
   _arrowPosition = NSPopUpArrowAtCenter;
   _preferredEdge = NSMaxYEdge;
   return self;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   if(![coder allowsKeyedCoding])
    return;
   [coder encodeBool:_pullsDown forKey:@"NSPullDown"];
   [coder encodeObject:_menu forKey:@"NSMenu"];
   [coder encodeInt:(int)_selectedIndex forKey:@"NSSelectedIndex"];
   [coder encodeInt:(int)_arrowPosition forKey:@"NSArrowPosition"];
   [coder encodeInt:(int)_preferredEdge forKey:@"NSPreferredEdge"];
   [coder encodeBool:_usesItemFromMenu forKey:@"NSUsesItemFromMenu"];
}

-(id)initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];
   if([coder allowsKeyedCoding]){
    _pullsDown=[coder decodeBoolForKey:@"NSPullDown"];
    _menu=[[coder decodeObjectForKey:@"NSMenu"] retain];
    if ([coder containsValueForKey:@"NSSelectedIndex"])
     _selectedIndex=[coder decodeIntForKey:@"NSSelectedIndex"];
    else
     _selectedIndex=([_menu numberOfItems] > 0) ? 0 : -1;
    _arrowPosition = [coder decodeIntForKey:@"NSArrowPosition"];
    _preferredEdge = [coder decodeIntForKey:@"NSPreferredEdge"];
    if ([coder containsValueForKey:@"NSUsesItemFromMenu"])
     _usesItemFromMenu=[coder decodeBoolForKey:@"NSUsesItemFromMenu"];
    else
     _usesItemFromMenu=YES;
    _autoenablesItems = YES;

    [self synchronizeTitleAndSelectedItem];
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class], [coder class]];
   }
   return self;
}

-(id)copyWithZone:(NSZone *)zone {
   NSPopUpButtonCell *copy = [super copyWithZone:zone];

   copy->_menu = [_menu copy];

   return copy;
}

-(id)initTextCell:(NSString *)string pullsDown:(BOOL)pullDown {
   [super initTextCell:string];
   _menu = [[NSMenu alloc] initWithTitle:string ?: @""];
   [_menu addItemWithTitle:string ?: @"" action:[self action] keyEquivalent:@""];
   _selectedIndex = 0;
   _arrowPosition = NSPopUpArrowAtCenter;
   _preferredEdge = NSMaxYEdge;
   _pullsDown = pullDown;
   _autoenablesItems = YES;
   _usesItemFromMenu = YES;
   return self;
}

-(void)dealloc {
   [_menu release];
   [super dealloc];
}

-(BOOL)isOpaque {
   return NO;
}

-(BOOL)pullsDown {
   return _pullsDown;
}

-(NSMenu *)menu {
   return _menu;
}

-(BOOL)autoenablesItems {
   return _autoenablesItems;
}

-(BOOL)usesItemFromMenu {
   return _usesItemFromMenu;
}

-(NSPopUpArrowPosition)arrowPosition {
    return _arrowPosition;
}

-(NSRectEdge)preferredEdge {
   return _preferredEdge;
}

-(NSArray *)itemArray {
   return [_menu itemArray];
}

-(NSInteger)numberOfItems {
   return [_menu numberOfItems];
}

-(NSMenuItem *)itemAtIndex:(NSInteger)index {
   return [_menu itemAtIndex:index];
}

-(NSMenuItem *)itemWithTitle:(NSString *)title {
   return [_menu itemWithTitle:title];
}

-(NSMenuItem *)lastItem {
   if([_menu numberOfItems]==0)
    return nil;
    
   return [_menu itemAtIndex:[_menu numberOfItems]-1];
}

-(NSInteger)indexOfItem:(NSMenuItem *)item {
   return [_menu indexOfItem:item];
}

-(NSInteger)indexOfItemWithTitle:(NSString *)title {
   return [_menu indexOfItemWithTitle:title];
}

-(NSInteger)indexOfItemWithTag:(NSInteger)tag {
   return [_menu indexOfItemWithTag:tag];
}

-(NSInteger)indexOfItemWithRepresentedObject:object {
   return [_menu indexOfItemWithRepresentedObject:object];
}

-(NSInteger)indexOfItemWithTarget:target andAction:(SEL)action {
   return [_menu indexOfItemWithTarget:target andAction:action];
}

-(NSMenuItem *)selectedItem {
  if(_selectedIndex<0)
   return nil;
   
	if (_selectedIndex >= [_menu numberOfItems]) {
		return nil;
	}
	
  return [_menu itemAtIndex:_selectedIndex];
}

-(NSString *)titleOfSelectedItem {
   return [[self selectedItem] title];
}

-(NSInteger)indexOfSelectedItem {
   return _selectedIndex;
}

-(void)setPullsDown:(BOOL)flag {
    _pullsDown = flag;
}

-(void)setMenu:(NSMenu *)menu {
   menu=[menu retain];
   [_menu release];
   _menu = menu;
   
   if([_menu numberOfItems]>0)
    _selectedIndex=0;
   else
    _selectedIndex=-1;

   [self synchronizeTitleAndSelectedItem];
}

-(void)setAutoenablesItems:(BOOL)value {
   _autoenablesItems=value?YES:NO;
}

-(void)setUsesItemFromMenu:(BOOL)flag {
   _usesItemFromMenu = flag ? YES : NO;
   [self synchronizeTitleAndSelectedItem];
}

-(void)setArrowPosition:(NSPopUpArrowPosition)position {
    _arrowPosition = position;
}

-(void)setPreferredEdge:(NSRectEdge)edge {
   _preferredEdge = edge;
}

-(void)_addItemWithTitle:(NSString *)title {
    
    NSMenuItem *duplicate=[_menu itemWithTitle: title];
    if (duplicate != nil) {
        // don't allow items with duplicate titles by default
        [_menu removeItem: duplicate];
    }
    
   [_menu addItemWithTitle:title action:@selector(_popUpItemAction:) keyEquivalent:nil];
    NSMenuItem *item=[[_menu itemArray] lastObject];
    [item setTarget: self];
    
   if(_selectedIndex<0)
    _selectedIndex=0;
}

-(void)addItemWithTitle:(NSString *)title {
   [self _addItemWithTitle:title];
   [self synchronizeTitleAndSelectedItem];
}

-(void)addItemsWithTitles:(NSArray *)titles {
   NSInteger i,count=[titles count];

   for(i=0;i<count;i++)
    [self _addItemWithTitle:[titles objectAtIndex:i]];
    
   [self synchronizeTitleAndSelectedItem];
}

-(void)removeAllItems {
   [_menu removeAllItems];
	_selectedIndex = -1;
	[self synchronizeTitleAndSelectedItem];
}

-(void)removeItemAtIndex:(NSInteger)index {
   [_menu removeItemAtIndex:index];
	
	if (_selectedIndex >= [_menu numberOfItems]) {
		// Don't know what to select anymore...
		_selectedIndex = -1;
	}
	[self synchronizeTitleAndSelectedItem];
}

-(void)removeItemWithTitle:(NSString *)title {
   NSInteger index=[self indexOfItemWithTitle:title];
   [self removeItemAtIndex:index];
}

-(void)insertItemWithTitle:(NSString *)title atIndex:(NSInteger)index {
   [_menu insertItemWithTitle:title action:@selector(_popUpItemAction:) keyEquivalent:nil atIndex:index];
    NSMenuItem *check=[_menu itemAtIndex:index];
    [check setTarget: self];

   [self synchronizeTitleAndSelectedItem];
}

-(void)selectItem:(NSMenuItem *)item {

    NSInteger selectedIndex = _selectedIndex;
   if(item==nil)
    selectedIndex=-1;
   else {
    NSInteger check=[[_menu itemArray] indexOfObjectIdenticalTo:item];
    
    selectedIndex=(check==NSNotFound)?-1:check;
   }

    if (selectedIndex != _selectedIndex) {
        [self willChangeValueForKey:@"selectedItem"];
        _selectedIndex = selectedIndex;
        [self didChangeValueForKey:@"selectedItem"];
    }
   [self synchronizeTitleAndSelectedItem];
}

-(void)selectItemAtIndex:(NSInteger)index {
   NSMenuItem *item = (index < 0 || index >= [_menu numberOfItems]) ? nil : [self itemAtIndex:index];

   [self selectItem:item];
}

-(void)selectItemWithTitle:(NSString *)title {
   [self selectItemAtIndex:[self indexOfItemWithTitle:title]];
}

-(BOOL)selectItemWithTag:(NSInteger)tag {   
   NSInteger index=[self indexOfItemWithTag:tag];
   
   if(index<0)
    return NO;

   [self selectItemAtIndex:index];
   return YES;
}

-(NSString *)itemTitleAtIndex:(NSInteger)index {
   return [[self itemAtIndex:index] title];
}

-(NSArray *)itemTitles {
   NSMutableArray *result=[NSMutableArray array];
   NSArray *array=[self itemArray];
   NSInteger i,count=[array count];
   
   for(i=0;i<count;i++)
    [result addObject:[[array objectAtIndex:i] title]];
   
   return result;
}

-(NSMenuItem *)_displayMenuItem {
   if (!_usesItemFromMenu || _menu == nil)
      return nil;
   NSArray *itemArray = [_menu itemArray];
   NSUInteger count = [itemArray count];
   if (count == 0)
      return nil;
   if (_pullsDown)
      return [itemArray objectAtIndex:0];
   if (_selectedIndex >= 0 && (NSUInteger)_selectedIndex < count)
      return [itemArray objectAtIndex:(NSUInteger)_selectedIndex];
   return nil;
}

-(NSString *)title {
   if (_usesItemFromMenu) {
      NSMenuItem *item = [self _displayMenuItem];
      if (item != nil)
         return [item title] ?: @"";
   }
   return [super title] ?: @"";
}

-(NSAttributedString *)attributedTitle {
   if (_usesItemFromMenu) {
      NSMenuItem *item = [self _displayMenuItem];
      if (item != nil) {
         NSAttributedString *itemAttr = [item attributedTitle];
         if (itemAttr != nil)
            return itemAttr;
         NSMutableDictionary *attributes = [NSMutableDictionary dictionary];
         NSMutableParagraphStyle *paraStyle = [[[NSParagraphStyle defaultParagraphStyle] mutableCopy] autorelease];
         NSFont *font = [self font];
         if (font != nil)
            [attributes setObject:font forKey:NSFontAttributeName];
         [paraStyle setLineBreakMode:_lineBreakMode];
         [paraStyle setAlignment:_textAlignment];
         [attributes setObject:paraStyle forKey:NSParagraphStyleAttributeName];
         if ([self isEnabled])
            [attributes setObject:[NSColor controlTextColor] forKey:NSForegroundColorAttributeName];
         else
            [attributes setObject:[NSColor disabledControlTextColor] forKey:NSForegroundColorAttributeName];
         return [[[NSAttributedString alloc] initWithString:([item title] ?: @"") attributes:attributes] autorelease];
      }
   }
   return [super attributedTitle];
}

-(id)objectValue {
   return [NSNumber numberWithInteger:_selectedIndex];
}

-(void)setObjectValue:(id <NSCopying>)value {
   if (_pullsDown) {
      /* Pull-down buttons keep item 0 as their displayed title; a nil table
       * objectValue must not clear or override the pull-down menu item title. */
      return;
   }
   if (value == nil) {
      [self selectItemAtIndex:-1];
   } else if ([(id)value respondsToSelector:@selector(integerValue)]) {
      [self selectItemAtIndex:[(NSNumber *)value integerValue]];
   } else if ([(id)value isKindOfClass:[NSString class]]) {
      [self selectItemWithTitle:(NSString *)value];
   }
}

-(void)synchronizeTitleAndSelectedItem {
   if (!_usesItemFromMenu)
      return;
   NSMenuItem *item = [self _displayMenuItem];
   [super setTitle:[item title] ?: @""];
   // For a redraw of the control
   [self _edenUpdateControlView];
}

-(NSImage *)arrowImage {
   if(_pullsDown)
    return [NSImage imageNamed:@"NSPopUpButtonCellPullDown"];
   else
    return [NSImage imageNamed:@"NSPopUpButtonCellPopUp"];
}

-(NSRect)_arrowRectForRect:(NSRect)frame {
   if (_arrowPosition == NSPopUpNoArrow)
      return NSZeroRect;

   NSImage *arrowImage = [self arrowImage];
   CGFloat sizeFactor = 0.0;
   switch ([self controlSize]) {
      case NSRegularControlSize: sizeFactor = 0.0; break;
      case NSSmallControlSize:   sizeFactor = 1.0; break;
      case NSMiniControlSize:    sizeFactor = 2.0; break;
      default: break;
   }

   if (arrowImage != nil) {
      NSRect otherFrame = frame;
      NSSize arrowSize = [arrowImage size];
      otherFrame.origin.x += otherFrame.size.width - (arrowSize.width + (4.0 - sizeFactor));
      otherFrame.origin.y += floor((otherFrame.size.height - arrowSize.height) * 0.5);
      otherFrame.size = arrowSize;
      return NSInsetRect(otherFrame, sizeFactor, sizeFactor);
   }

   /* Vector fallback when legacy .tiff arrow assets are not present in Resources. */
   CGFloat dim = (sizeFactor == 0.0) ? 12.0 : ((sizeFactor == 1.0) ? 10.0 : 8.0);
   CGFloat rightInset = (sizeFactor == 0.0) ? 5.0 : ((sizeFactor == 1.0) ? 4.0 : 3.0);
   if (frame.size.width < dim + rightInset)
      return NSZeroRect;
   CGFloat ax = NSMaxX(frame) - dim - rightInset;
   CGFloat ay = frame.origin.y + floor((frame.size.height - dim) * 0.5);
   return NSMakeRect(ax, ay, dim, dim);
}

-(NSRect)titleRectForBounds:(NSRect)rect {
   NSRect orig = rect;
   rect = [super titleRectForBounds:rect];
   if ([self isBordered] && rect.size.width > 8.0) {
      CGFloat leftPad = 4.0;
      rect.origin.x += leftPad;
      rect.size.width = MAX(0.0, rect.size.width - leftPad);
   }
   if (_arrowPosition != NSPopUpNoArrow) {
      NSRect arrowRect = [self _arrowRectForRect:orig];
      if (!NSIsEmptyRect(arrowRect) && NSMinX(arrowRect) > NSMinX(rect)) {
         rect.size.width = MAX(0.0, NSMinX(arrowRect) - NSMinX(rect) - 3.0);
      }
   } else if ([self isBordered] && rect.size.width > 4.0) {
      rect.size.width = MAX(0.0, rect.size.width - 4.0);
   }
   return rect;
}

-(void)_drawVectorArrowInRect:(NSRect)arrowFrame flipped:(BOOL)flipped {
   CGFloat cx = NSMidX(arrowFrame);
   CGFloat cy = NSMidY(arrowFrame);
   CGFloat dx = MIN(2.6, arrowFrame.size.width * 0.28);
   CGFloat dy = MIN(1.9, arrowFrame.size.height * 0.19);
   NSBezierPath *path = [NSBezierPath bezierPath];
   [path setLineWidth:1.25];
   [path setLineCapStyle:NSRoundLineCapStyle];
   [path setLineJoinStyle:NSRoundLineJoinStyle];

   if (_pullsDown) {
      CGFloat tipY = flipped ? (cy + dy * 0.7) : (cy - dy * 0.7);
      CGFloat wingY = flipped ? (cy - dy * 0.7) : (cy + dy * 0.7);
      [path moveToPoint:NSMakePoint(cx - dx, wingY)];
      [path lineToPoint:NSMakePoint(cx, tipY)];
      [path lineToPoint:NSMakePoint(cx + dx, wingY)];
   } else {
      CGFloat gap = MAX(1.2, arrowFrame.size.height * 0.12);
      /* Upper chevron */
      [path moveToPoint:NSMakePoint(cx - dx, cy - gap)];
      [path lineToPoint:NSMakePoint(cx, cy - gap - dy)];
      [path lineToPoint:NSMakePoint(cx + dx, cy - gap)];
      /* Lower chevron */
      [path moveToPoint:NSMakePoint(cx - dx, cy + gap)];
      [path lineToPoint:NSMakePoint(cx, cy + gap + dy)];
      [path lineToPoint:NSMakePoint(cx + dx, cy + gap)];
   }
   NSColor *stroke = [self isEnabled]
       ? [[NSColor labelColor] colorWithAlphaComponent:0.75]
       : [NSColor disabledControlTextColor];
   [stroke setStroke];
   [path stroke];
}

-(void)drawBezelWithFrame:(NSRect)frame inView:(NSView *)controlView {
   [super drawBezelWithFrame:frame inView:controlView];

   if (_arrowPosition != NSPopUpNoArrow) {
      NSRect arrowFrame = [self _arrowRectForRect:frame];
      if (NSIsEmptyRect(arrowFrame))
         return;
      NSHarmonyControlTheme ct;
      [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];
      if (ct.buttonClassic && [self isBordered]) {
         CGFloat divX = floor(NSMinX(arrowFrame) - 2.0) + 0.5;
         NSBezierPath *div = [NSBezierPath bezierPath];
         [div moveToPoint:NSMakePoint(divX, NSMinY(frame) + 2.5)];
         [div lineToPoint:NSMakePoint(divX, NSMaxY(frame) - 2.5)];
         [div setLineWidth:1.0];
         [[NSColor colorWithSRGBRed:ct.buttonBorder[0] green:ct.buttonBorder[1]
                               blue:ct.buttonBorder[2] alpha:ct.buttonBorder[3] * 0.55] setStroke];
         [div stroke];
      }
      NSImage *arrowImage = [self arrowImage];
      if (arrowImage != nil) {
         [[controlView graphicsStyle] drawButtonImage:arrowImage inRect:arrowFrame enabled:[self isEnabled] mixed:NO];
      } else {
         [self _drawVectorArrowInRect:arrowFrame flipped:[controlView isFlipped]];
      }
   }
}

-(NSSize)cellSize  {
   NSFont *font = [self font] ?: [NSFont systemFontOfSize:13.0];
   CGFloat titleWidth = 0.0;
   NSArray *items = [_menu itemArray];
   if ([items count] > 0) {
      if (_pullsDown) {
         NSMenuItem *item = [items objectAtIndex:0];
         titleWidth = [[item title] sizeWithAttributes:@{ NSFontAttributeName : font }].width;
      } else {
         for (NSMenuItem *item in items) {
            NSString *itemTitle = [item title];
            if ([itemTitle length] == 0)
               continue;
            CGFloat width = [itemTitle sizeWithAttributes:@{ NSFontAttributeName : font }].width;
            if (width > titleWidth)
               titleWidth = width;
         }
      }
   } else {
      titleWidth = [[self attributedTitle] size].width;
   }
   CGFloat padding;
   CGFloat height;
   switch([self controlSize]){
    case NSSmallControlSize:
     padding = 38.0;
     height = 20.0;
     break;
    case NSMiniControlSize:
     padding = 31.0;
     height = 16.0;
     break;
    case NSControlSizeLarge:
     padding = 56.0;
     height = 28.0;
     break;
    case NSRegularControlSize:
    default:
     padding = 45.0;
     height = 24.0;
     break;
   }
   if (_pullsDown) {
      if ([self controlSize] == NSRegularControlSize || [self controlSize] == NSControlSizeLarge)
         padding += 2.0;
      else
         padding += 1.0;
   }
   return NSMakeSize(floor(titleWidth + padding), height);
}
-(void)setTitle:(NSString *)title {
   
   if(_pullsDown){
    // Doc.s for pulls down behavior are not correct, it just sets the title to the argument and doesn't affect the selection
    [super setTitle:title];
   }
   else {
    NSMenuItem *item=[_menu itemWithTitle:title];
   
    if(item==nil)
        [self addItemWithTitle:title];

    [self selectItemWithTitle:title];
   }
}

// From Cocoa doc :
// This method has no effect.
// The image displayed in a pop up button is taken from the selected menu item (in the case of a pop up menu) or
// from the first menu item (in the case of a pull-down menu).
-(void)setImage:(NSImage *)image
{
    
}

-(NSImage *)image
{
    return [[self _displayMenuItem] image];
}


-(NSCellImagePosition)imagePosition
{
    // It seems Cocoa popup buttons never ignore the image - they are drawn at Left position if set to None
    NSCellImagePosition imagePosition = [super imagePosition];
    return imagePosition==NSNoImage?NSImageLeft:imagePosition;
}

-(NSInteger)tag {
   return [[self selectedItem] tag];
}

-(BOOL)trackMouse:(NSEvent *)event inRect:(NSRect)cellFrame ofView:(NSView *)controlView untilMouseUp:(BOOL)flag {
   NSRect bounds = [controlView bounds];
   NSPoint        origin=bounds.origin;
   
#if 0
   // Note: the min options don't mean much unless we don't have room for the menu, so either way we just pop
   // up over the button itself. However, maxX and maxY *do* have special meanings
   switch( _preferredEdge )
   {
      case NSMinXEdge:
      case NSMinYEdge:
	     break;
	  case NSMaxXEdge:
		 origin.x += [controlView bounds].size.width;
	     break;
	  case NSMaxYEdge: 
         // Remember, our Y axis is flipped in Cocoa. Also, not sure why we need the -4 offset here, 
		 // can't figure out where the offset comes from, but it works			
		 origin.y -= [controlView bounds].size.height - 4;
	     break;
   }
#endif
    origin=[controlView convertPoint:origin toView:nil];
    origin=[[controlView window] convertBaseToScreen:origin];

    [[_menu delegate] menuNeedsUpdate: _menu];
//	[[_menu delegate] menuWillOpen: _menu];
    NSMenu *menu = _menu;
    if (_pullsDown && [_menu numberOfItems]) {
        // Don't display the first item for pullDowns controls
        menu = [[_menu copy] autorelease];
        [menu removeItemAtIndex:0];
    }
    [menu update];

    NSPopUpWindow *window=[[NSPopUpWindow alloc] initWithFrame:NSMakeRect(origin.x,origin.y,
        cellFrame.size.width,cellFrame.size.height)];
    [window setPullsDown:_pullsDown];
    [window setMenu:menu];
   if([self font]!=nil)
    [window setFont:[self font]];

   if(_pullsDown) {
    [window selectItemAtIndex:-1]; // No initial selection for pullsDown
   } else {
    [window selectItemAtIndex:_selectedIndex];
   }

    [window orderFront:nil];
    NSInteger itemIndex=[window runTrackingWithEvent:event];
    if(itemIndex!=NSNotFound) {
        if (_pullsDown) {
            // remember that thing we did with the first menu item?
            itemIndex++;
        }
        // We can be embedded in controls other than a PopUpButton - so don't
        // assume selectItemAtIndex: is available
        if ([controlView respondsToSelector: @selector(selectItemAtIndex:)]) {
            [(NSPopUpButton *)controlView selectItemAtIndex:itemIndex];
        }
    }
    _selectedIndex = (itemIndex == NSNotFound) ? -1 : itemIndex;
    [window close]; // release when closed=YES
//	[[_menu delegate] menuDidClose: _menu];

   return itemIndex!=NSNotFound;
}

-(void)moveUp:sender {
   NSInteger index = [self indexOfSelectedItem];
    
   if (index > 0)
    [self selectItemAtIndex:index-1];
}

-(void)moveDown:sender {
   NSInteger index = [self indexOfSelectedItem];
    
   if (index < [self numberOfItems]-1)
    [self selectItemAtIndex:index+1];
}


/* That's the action the menu items are connected to in nibs */
- (void)_popUpItemAction:(id)sender
{
    NSUInteger itemIndex = [_menu indexOfItem: sender];
    if (itemIndex != NSNotFound) {
        [self selectItemAtIndex: itemIndex];
    }
    [NSApp sendAction: [self action] to: [self target] from: _controlView];
}
@end
