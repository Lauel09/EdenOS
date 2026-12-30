/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <AppKit/NSSearchFieldCell.h>
#import <AppKit/NSSearchField.h>
#import <AppKit/NSButtonCell.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSControl.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSAttributedString.h>

@implementation NSSearchFieldCell

-(id)initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];
   [self setBezeled:YES];
   [self setBezelStyle:NSTextFieldRoundedBezel];
   [self setDrawsBackground:YES];
   _searchButtonCell=[[NSButtonCell alloc] initImageCell:[NSImage imageNamed:@"NSSearchGlass"]];
   [_searchButtonCell setImageScaling:NSImageScaleProportionallyUpOrDown];
   _cancelButtonCell=[[NSButtonCell alloc] initImageCell:[NSImage imageNamed:@"NSStopProgressFreestandingTemplate"]];
   [_cancelButtonCell setImageScaling:NSImageScaleProportionallyUpOrDown];
   return self;
}

-(id)initTextCell:(NSString *)string {
   [super initTextCell:string];
   [self setEditable:YES];
   [self setSelectable:YES];
   [self setScrollable:YES];
   [self setBezeled:YES];
   [self setBezelStyle:NSTextFieldRoundedBezel];
   [self setDrawsBackground:YES];
   _searchButtonCell=[[NSButtonCell alloc] initImageCell:[NSImage imageNamed:@"NSSearchGlass"]];
   [_searchButtonCell setImageScaling:NSImageScaleProportionallyUpOrDown];
   _cancelButtonCell=[[NSButtonCell alloc] initImageCell:[NSImage imageNamed:@"NSStopProgressFreestandingTemplate"]];
   [_cancelButtonCell setImageScaling:NSImageScaleProportionallyUpOrDown];
   return self;
}

-(void)dealloc {
   [_searchButtonCell release];
   [_cancelButtonCell release];
   [super dealloc];
}

-(NSArray *)recentSearches {
   return _recentSearches;
}

-(NSString *)recentsAutosaveName {
   return _autosaveName;
}

-(NSInteger)maximumRecents {
   return _maximumRecents;
}

-(BOOL)sendsWholeSearchString {
   return _sendsWholeSearchString;
}

-(BOOL)sendsSearchStringImmediately {
   return _sendsSearchStringImmediately;
}

-(NSButtonCell *)searchButtonCell {
   return _searchButtonCell;
}

-(NSButtonCell *)cancelButtonCell {
   return _cancelButtonCell;
}

-(NSMenu *)searchMenuTemplate {
   return _searchMenuTemplate;
}

-(void)setRecentSearches:(NSArray *)searches {
   searches=[searches copy];
   [_recentSearches release];
   _recentSearches=searches;
}

-(void)setRecentsAutosaveName:(NSString *)name {
   name=[name copy];
   [_autosaveName release];
   _autosaveName=name;
}

-(void)setMaximumRecents:(NSInteger)value {
   _maximumRecents=value;
}

-(void)setSendsWholeSearchString:(BOOL)flag {
   _sendsWholeSearchString=flag;
}

-(void)setSendsSearchStringImmediately:(BOOL)flag {
   _sendsSearchStringImmediately=flag;
}

-(void)setSearchButtonCell:(NSButtonCell *)cell {
   cell=[cell retain];
   [_searchButtonCell release];
   _searchButtonCell=cell;
}

-(void)setCancelButtonCell:(NSButtonCell *)cell {
   cell=[cell retain];
   [_cancelButtonCell release];
   _cancelButtonCell=cell;
}

-(void)setSearchMenuTemplate:(NSMenu *)menu {
   menu=[menu retain];
   [_searchMenuTemplate release];
   _searchMenuTemplate=menu;
}

-(NSSize)cellSize {
   NSControlSize cs = [self controlSize];
   CGFloat height;
   CGFloat padding;
   CGFloat emptyWidth;
   switch (cs) {
    case NSSmallControlSize:
     height = 20.0;
     padding = 41.0;
     emptyWidth = 84.0;
     break;
    case NSMiniControlSize:
     height = 16.0;
     padding = 36.5;
     emptyWidth = 79.0;
     break;
    case NSControlSizeLarge:
     height = 28.0;
     padding = 57.5;
     emptyWidth = 100.0;
     break;
    case NSRegularControlSize:
    default:
     height = 24.0;
     padding = 51.5;
     emptyWidth = 94.0;
     break;
   }
   NSString *value = [self stringValue];
   if ([value length] == 0)
      return NSMakeSize(emptyWidth, height);
   NSSize textSize = [[self attributedStringValue] size];
   return NSMakeSize(floor(textSize.width + padding), height);
}

-(NSRect)searchTextRectForBounds:(NSRect)rect {
   return [self titleRectForBounds:rect];
}

-(NSRect)searchButtonRectForBounds:(NSRect)rect {
   CGFloat side = MIN(16.0, MAX(12.0, rect.size.height - 8.0));
   return NSMakeRect(rect.origin.x + 8.0,
                     floor(rect.origin.y + (rect.size.height - side) * 0.5),
                     side, side);
}

-(NSRect)cancelButtonRectForBounds:(NSRect)rect {
   CGFloat side = MIN(15.0, MAX(12.0, rect.size.height - 9.0));
   return NSMakeRect(NSMaxX(rect) - side - 7.0,
                     floor(rect.origin.y + (rect.size.height - side) * 0.5),
                     side, side);
}

-(void)resetCancelButtonCell {
   NSButtonCell *cell=[[NSButtonCell alloc] initImageCell:[NSImage imageNamed:@"NSStopProgressFreestandingTemplate"]];
   [cell setImageScaling:NSImageScaleProportionallyUpOrDown];
   [self setCancelButtonCell:cell];
   [cell release];
}

-(void)resetSearchButtonCell {
   NSButtonCell *cell=[[NSButtonCell alloc] initImageCell:[NSImage imageNamed:@"NSSearchGlass"]];
   [cell setImageScaling:NSImageScaleProportionallyUpOrDown];
   [self setSearchButtonCell:cell];
   [cell release];
}

-(NSRect)titleRectForBounds:(NSRect)rect {
   CGFloat leftPad = 26.0;
   CGFloat rightPad = 24.0;
   return NSMakeRect(rect.origin.x + leftPad,
                     rect.origin.y + 3.0,
                     MAX(0.0, rect.size.width - leftPad - rightPad),
                     MAX(0.0, rect.size.height - 6.0));
}

-(BOOL)trackMouse:(NSEvent *)event inRect:(NSRect)frame ofView:(NSView *)view untilMouseUp:(BOOL)untilMouseUp {
   NSPoint pt = [view convertPoint:[event locationInWindow] fromView:nil];
   if([[self stringValue] length] > 0 && NSPointInRect(pt, [self cancelButtonRectForBounds:frame])){
    [(NSControl *)view setStringValue:@""];
    [view setNeedsDisplay:YES];
    if ([view respondsToSelector:@selector(selectText:)])
      [(NSTextField *)view selectText:nil];
    return YES;
   }

   return [super trackMouse:event inRect:frame ofView:view untilMouseUp:untilMouseUp];
}

-(void)_drawVectorSearchGlyphInRect:(NSRect)r flipped:(BOOL)flipped {
   CGFloat lensD = r.size.width * 0.58;
   CGFloat lensX = r.origin.x + r.size.width * 0.14;
   CGFloat lensY = flipped ? (r.origin.y + r.size.height * 0.14) : (r.origin.y + r.size.height * 0.28);
   NSRect lens = NSMakeRect(lensX, lensY, lensD, lensD);

   NSBezierPath *circle = [NSBezierPath bezierPathWithOvalInRect:lens];
   [circle setLineWidth:1.35];
   [[NSColor secondaryLabelColor] setStroke];
   [circle stroke];

   CGFloat cx = NSMidX(lens), cy = NSMidY(lens), rad = lensD * 0.5;
   CGFloat dx = rad * 0.7071;
   CGFloat dy = flipped ? (rad * 0.7071) : (-rad * 0.7071);
   NSBezierPath *handle = [NSBezierPath bezierPath];
   [handle setLineWidth:1.5];
   [handle setLineCapStyle:NSRoundLineCapStyle];
   [handle moveToPoint:NSMakePoint(cx + dx, cy + dy)];
   [handle lineToPoint:NSMakePoint(cx + dx + 3.2, cy + dy + (flipped ? 3.2 : -3.2))];
   [handle stroke];
}

-(void)_drawVectorCancelGlyphInRect:(NSRect)r {
   NSRect disc = NSInsetRect(r, 1.0, 1.0);
   NSBezierPath *bg = [NSBezierPath bezierPathWithOvalInRect:disc];
   [[NSColor tertiaryLabelColor] setFill];
   [bg fill];

   CGFloat cx = NSMidX(disc), cy = NSMidY(disc), d = disc.size.width * 0.22;
   NSBezierPath *cross = [NSBezierPath bezierPath];
   [cross setLineWidth:1.35];
   [cross setLineCapStyle:NSRoundLineCapStyle];
   [cross moveToPoint:NSMakePoint(cx - d, cy - d)];
   [cross lineToPoint:NSMakePoint(cx + d, cy + d)];
   [cross moveToPoint:NSMakePoint(cx + d, cy - d)];
   [cross lineToPoint:NSMakePoint(cx - d, cy + d)];
   [[NSColor textBackgroundColor] setStroke];
   [cross stroke];
}

-(void)drawWithFrame:(NSRect)frame inView:(NSView *)control {
   [super drawWithFrame:frame inView:control];

   [self _drawVectorSearchGlyphInRect:[self searchButtonRectForBounds:frame] flipped:[control isFlipped]];
   if([[self stringValue] length] > 0)
    [self _drawVectorCancelGlyphInRect:[self cancelButtonRectForBounds:frame]];
}

@end

@implementation NSSearchField (EdenModernCellClass)
+(Class)cellClass {
   return [NSSearchFieldCell class];
}
@end
