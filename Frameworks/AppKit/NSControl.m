/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSControl.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSCell.h>
#import <AppKit/NSActionCell.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSClipView.h>
#import <AppKit/NSTextView.h>
#import <AppKit/NSTextStorage.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSObject+BindingSupport.h>
#import <AppKit/NSView+AutoLayout.h>
#include <math.h>

@interface NSCell (EdenStoredStringValue)
-(NSString *)_edenStoredStringValue;
@end

NSString * const NSControlTextDidBeginEditingNotification=@"NSControlTextDidBeginEditingNotification";
NSString * const NSControlTextDidChangeNotification=@"NSControlTextDidChangeNotification";
NSString * const NSControlTextDidEndEditingNotification=@"NSControlTextDidEndEditingNotification";

@implementation NSControl

static NSMutableDictionary *cellClassDictionary = nil;

+(void)initialize {
    if (cellClassDictionary == nil)
        cellClassDictionary = [[NSMutableDictionary alloc] init];
}

+(Class)cellClass {
    /* [[self class] description] is fragile for Class receivers (our
     * -description routes through the metaclass and can yield a bad
     * key); NSStringFromClass(self) is the stable class-name key. */
    NSString *key = NSStringFromClass(self);
    if ([cellClassDictionary objectForKey:key] == nil)
        [self setCellClass:[NSActionCell class]];

    return [cellClassDictionary objectForKey:key];
}

+(void)setCellClass:(Class)aClass {
    [cellClassDictionary setObject:aClass forKey:NSStringFromClass(self)];
}

static const NSEventMask kNSControlSupportedActionMask =
    NSLeftMouseDownMask | NSLeftMouseUpMask |
    NSLeftMouseDraggedMask | (1ULL << 16);

-(void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   if ([coder allowsKeyedCoding]) {
      [coder encodeObject:_cell forKey:@"NSCell"];
   }
}

-(id)initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];
   _actionMask = NSLeftMouseUpMask;

   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    NSCell *decoded = [keyed decodeObjectForKey:@"NSCell"];
    if (decoded == nil) {
     decoded = [keyed decodeObjectForKey:@"NSControl cell"];
    }
    [self setCell:decoded];
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class],[coder class]];
   }

   return self;
}

-(id)initWithFrame:(NSRect)frame {
   [super initWithFrame:frame];
   _actionMask = NSLeftMouseUpMask;
   Class cc = [[self class] cellClass];
   NSCell *cell = [[[cc alloc] init] autorelease];
   [self setCell:cell];
   return self;
}

-(void)dealloc {

    // Don't do anything with the cell until we've cleared the bindings!
    [self _unbindAllBindings];

   [_cell setControlView:nil];
   [_cell release];
   _cell=nil;
   [super dealloc];
}

-(id)cell {
   return _cell;
}

-(id)target {
   return [_cell target];
}

-(SEL)action {
   return [_cell action];
}

-(NSInteger)tag {
   return _tag;
}

-(NSFont *)font {
   return [_cell font];
}

-(NSImage *)image {
   return [[self cell] image];
}

-(NSTextAlignment)alignment {
   return [_cell alignment];
}

-(BOOL)isEnabled {
   return [_cell isEnabled];
}

-(BOOL)isEditable {
   return [_cell isEditable];
}

-(BOOL)isSelectable {
   return [_cell isSelectable];
}

-(BOOL)isScrollable {
   return [_cell isScrollable];
}

-(BOOL)isBordered {
   return [_cell isBordered];
}

-(BOOL)isBezeled {
   return [_cell isBezeled];
}

-(BOOL)isContinuous {
   return [_cell isContinuous];
}

-(BOOL)needsPanelToBecomeKey {
    return [_cell isSelectable];
}

-(BOOL)refusesFirstResponder {
   return [_cell refusesFirstResponder];
}

-(id)formatter {
   return [_cell formatter];
}

-(id)objectValue {
   return [[self selectedCell] objectValue];
}

-(NSString *)stringValue {
   return [[self selectedCell] stringValue];
}

-(NSAttributedString *)attributedStringValue {
   return [[self selectedCell] attributedStringValue];
}

-(int)intValue {
   return [[self selectedCell] intValue];
}

-(float)floatValue {
   return [[self selectedCell] floatValue];
}

-(double)doubleValue {
   return [[self selectedCell] doubleValue];
}

-(NSInteger)integerValue {
   return [[self selectedCell] integerValue];
}

-(id)selectedCell {
   return _cell;
}

-(NSInteger)selectedTag {
   return [[self selectedCell] tag];
}

-(void)setCell:(NSCell *)cell {
   cell=[cell retain];
   [_cell release];
   _cell=cell;
}

-(void)setTarget:target {
   [_cell setTarget:target];
}

-(void)setAction:(SEL)action {
   [_cell setAction:action];
}

-(void)setTag:(NSInteger)tag {
   _tag=tag;
}

-(void)setFont:(NSFont *)font {
   [_cell setFont:font];
   [self invalidateIntrinsicContentSize];
   [self setNeedsDisplay:YES];
}

-(NSControlSize)controlSize {
   return [_cell controlSize];
}

-(void)setControlSize:(NSControlSize)size {
   [_cell setControlSize:size];
   [self invalidateIntrinsicContentSize];
   [self setNeedsDisplay:YES];
}

-(void)setImage:(NSImage *)image {
   [[self cell] setImage:image];
   [self setNeedsDisplay:YES];
}

-(void)setAlignment:(NSTextAlignment)alignment {
   [_cell setAlignment:alignment];
   [self setNeedsDisplay:YES];
}

-(void)setFloatingPointFormat:(BOOL)fpp left:(NSUInteger)left right:(NSUInteger)right {
   [_cell setFloatingPointFormat:fpp left:left right:right];
}

-(void)setEnabled:(BOOL)flag {
   [_cell setEnabled:flag];
   [self setNeedsDisplay:YES];
}

-(void)setEditable:(BOOL)flag {
   [_cell setEditable:flag];
}

-(void)setSelectable:(BOOL)flag {
   [_cell setSelectable:flag];
}

-(void)setScrollable:(BOOL)flag {
   [_cell setScrollable:flag];
}

-(void)setBordered:(BOOL)flag {
   [_cell setBordered:flag];
   [self setNeedsDisplay:YES];
}

-(void)setBezeled:(BOOL)flag {
   [_cell setBezeled:flag];
   [self setNeedsDisplay:YES];
}

-(void)setContinuous:(BOOL)flag {
   [_cell setContinuous:flag];
}

-(void)setRefusesFirstResponder:(BOOL)flag {
   [_cell setRefusesFirstResponder:flag];
}

-(void)setFormatter:(NSFormatter *)formatter {
   [_cell setFormatter:formatter];
   [self setNeedsDisplay:YES];
}

-(void)_syncEditorAfterValueChangeFromLength:(NSUInteger)oldLength
                                    selection:(NSRange)oldSelection {
    if (_currentEditor == nil)
        return;
    NSString *string = [[self selectedCell] _edenStoredStringValue];
    if (string == nil)
        string = @"";
    [_currentEditor setString:string];
    NSUInteger newLength = [string length];
    NSRange newSelection;
    if (NSEqualRanges(oldSelection, NSMakeRange(0, oldLength))) {
        newSelection = NSMakeRange(0, newLength);
    } else {
        NSUInteger location = oldSelection.location;
        if (location == NSNotFound || location > newLength)
            location = newLength;
        NSUInteger length = oldSelection.length;
        NSUInteger available = newLength - location;
        if (length > available)
            length = available;
        newSelection = NSMakeRange(location, length);
    }
    [_currentEditor setSelectedRange:newSelection];
}

-(void)setObjectValue:(id <NSCopying>)object {
    NSUInteger oldLength = _currentEditor ? [[_currentEditor string] length] : 0;
    NSRange oldSelection = _currentEditor ? [_currentEditor selectedRange] : NSMakeRange(0, 0);
    [(NSCell *)[self selectedCell] setObjectValue:object];
    [self _syncEditorAfterValueChangeFromLength:oldLength selection:oldSelection];
    [self invalidateIntrinsicContentSize];
    [self setNeedsDisplay:YES];
}

-(void)setStringValue:(NSString *)value {
    NSUInteger oldLength = _currentEditor ? [[_currentEditor string] length] : 0;
    NSRange oldSelection = _currentEditor ? [_currentEditor selectedRange] : NSMakeRange(0, 0);
    [[self selectedCell] setStringValue:value];
    [self _syncEditorAfterValueChangeFromLength:oldLength selection:oldSelection];
    [self invalidateIntrinsicContentSize];
    [self setNeedsDisplay:YES];
}

-(void)setIntValue:(int)value {
    NSUInteger oldLength = _currentEditor ? [[_currentEditor string] length] : 0;
    NSRange oldSelection = _currentEditor ? [_currentEditor selectedRange] : NSMakeRange(0, 0);
    [[self selectedCell] setIntValue:value];
    [self _syncEditorAfterValueChangeFromLength:oldLength selection:oldSelection];
    [self setNeedsDisplay:YES];
}

-(void)setFloatValue:(float)value {
    NSUInteger oldLength = _currentEditor ? [[_currentEditor string] length] : 0;
    NSRange oldSelection = _currentEditor ? [_currentEditor selectedRange] : NSMakeRange(0, 0);
    [[self selectedCell] setFloatValue:value];
    [self _syncEditorAfterValueChangeFromLength:oldLength selection:oldSelection];
    [self setNeedsDisplay:YES];
}

-(void)setDoubleValue:(double)value {
    NSUInteger oldLength = _currentEditor ? [[_currentEditor string] length] : 0;
    NSRange oldSelection = _currentEditor ? [_currentEditor selectedRange] : NSMakeRange(0, 0);
    [[self selectedCell] setDoubleValue:value];
    [self _syncEditorAfterValueChangeFromLength:oldLength selection:oldSelection];
    [self setNeedsDisplay:YES];
}

-(void)setIntegerValue:(NSInteger)value {
    NSUInteger oldLength = _currentEditor ? [[_currentEditor string] length] : 0;
    NSRange oldSelection = _currentEditor ? [_currentEditor selectedRange] : NSMakeRange(0, 0);
    [[self selectedCell] setIntegerValue:value];
    [self _syncEditorAfterValueChangeFromLength:oldLength selection:oldSelection];
    [self setNeedsDisplay:YES];
}

-(void)setAttributedStringValue:(NSAttributedString *)value {
    NSUInteger oldLength = _currentEditor ? [[_currentEditor string] length] : 0;
    NSRange oldSelection = _currentEditor ? [_currentEditor selectedRange] : NSMakeRange(0, 0);
    [[self selectedCell] setAttributedStringValue:value];
    [self _syncEditorAfterValueChangeFromLength:oldLength selection:oldSelection];
    [self invalidateIntrinsicContentSize];
    [self setNeedsDisplay:YES];
}

-(void)takeObjectValueFrom:sender {
    [self abortEditing];
    [[self selectedCell] takeObjectValueFrom:sender];
    [self setNeedsDisplay:YES];
}

-(void)takeStringValueFrom:sender {
    [self abortEditing];
    [[self selectedCell] takeStringValueFrom:sender];
    [self setNeedsDisplay:YES];
}

-(void)takeIntValueFrom:sender {
    [self abortEditing];
    [[self selectedCell] takeIntValueFrom:sender];
    [self setNeedsDisplay:YES];
}

-(void)takeFloatValueFrom:sender {
    [self abortEditing];
    [[self selectedCell] takeFloatValueFrom:sender];
    [self setNeedsDisplay:YES];
}

-(void)takeDoubleValueFrom:sender {
    [self abortEditing];
    [[self selectedCell] takeDoubleValueFrom:sender];
    [self setNeedsDisplay:YES];
}

-(void)takeIntegerValueFrom:sender {
    [self abortEditing];
    [[self selectedCell] takeIntegerValueFrom:sender];
    [self setNeedsDisplay:YES];
}

-(void)selectCell:(NSCell *)cell {
    if (_cell == cell) {
        [_cell setState:YES];
        [self setNeedsDisplay:YES];
    }
}

-(void)drawCell:(NSCell *)cell {
    if (_cell == cell){
        [_cell setControlView:self];
        [_cell drawWithFrame:_bounds inView:self];
    }
}

-(void)drawCellInside:(NSCell *)cell {
    if (_cell == cell)
        [_cell drawInteriorWithFrame:_bounds inView:self];
}

-(void)updateCell:(NSCell *)cell {
    if (_cell == cell)
    {
            [self setNeedsDisplay:YES];
    }
}


-(void)updateCellInside:(NSCell *)cell {
    if (_cell == cell)
        [self setNeedsDisplay:YES];
}

// Hmm, shouldn't this just noop?
-(void)performClick:sender {
   (void)sender;
   NSCell *cell=[self cell];
   if(cell==nil || ![self isEnabled] || ![cell isEnabled])
      return;
   NSRect frame=[self bounds];
   [cell highlight:YES withFrame:frame inView:self];
   [self setNeedsDisplay:YES];
   [self sendAction:[self action] to:[self target]];
   [cell highlight:NO withFrame:frame inView:self];
   [self setNeedsDisplay:YES];
}

-(NSInteger)sendActionOn:(NSEventMask)mask {
   if (_cell != nil) {
      return [_cell sendActionOn:mask];
   }
   NSEventMask previous = _actionMask;
   _actionMask = mask & kNSControlSupportedActionMask;
   return (NSInteger)previous;
}

-(BOOL)sendAction:(SEL)action to:target {
   return [NSApp sendAction:action to:target from:self];
}

-(NSText *)currentEditor {
   return _currentEditor;
}

-(void)validateEditing
{
    if (_currentEditor) {
        NSString *string = [_currentEditor string];
        BOOL acceptsString = YES;
        NSFormatter *formatter = [self formatter];
        if (formatter) {
            acceptsString = NO;

            id objectValue = nil;
            NSString *error = nil;
            if ([formatter getObjectValue: &objectValue
                                forString: string
                         errorDescription: &error] == YES) {
                [[self selectedCell] setObjectValue:objectValue];
            }
        }
        if (acceptsString) {
            if ([_currentEditor isRichText]) {
                if ([_currentEditor isKindOfClass:[NSTextView class]]) {
                    NSTextView *textview = (NSTextView *)_currentEditor;
                    NSAttributedString *text = [textview textStorage];
                    NSAttributedString *attributedString = [[[NSAttributedString alloc] initWithAttributedString:text] autorelease];
                    [[self selectedCell] setAttributedStringValue:attributedString];
                } else {
                    [[self selectedCell] setStringValue:string];
                }
            } else {
                [[self selectedCell] setStringValue:string];
            }
        }
    }
}

-(BOOL)abortEditing {
   BOOL wasEditing=(_currentEditor!=nil);
   if(_currentEditor!=nil){
// this may be invalid after endEditingFor: if we dont retain it
    NSView *superview=[[[_currentEditor superview] retain] autorelease];

// we don't want delegate messages when aborting
    [_currentEditor setDelegate:nil];

    [[self window] endEditingFor:self];

    if([superview isKindOfClass:[NSClipView class]])
     [superview removeFromSuperview];

    [_currentEditor release];
    _currentEditor=nil;
   }
   return wasEditing;
}

-(void)calcSize {
   NSCell *cell=[self cell];
   if(cell==nil)
      return;
   if([cell respondsToSelector:@selector(cellSize)]){
      NSSize cellSize=[cell cellSize];
      NSSize currentSize=[self bounds].size;
      if(cellSize.width>0.0 && cellSize.height>0.0 &&
         cellSize.width<10000.0 && cellSize.height<10000.0 &&
         !NSEqualSizes(cellSize,currentSize))
         [self setNeedsDisplay:YES];
   }
}

-(NSSize)intrinsicContentSize {
   NSCell *cell = [self cell];
   if (cell == nil) {
      return NSMakeSize(NSViewNoIntrinsicMetric, NSViewNoIntrinsicMetric);
   }
   NSSize sz = [cell cellSize];
   CGFloat w = (sz.width > 0.0 && sz.width < 10000.0) ? ceil(sz.width) : NSViewNoIntrinsicMetric;
   CGFloat h = (sz.height > 0.0 && sz.height < 10000.0) ? ceil(sz.height) : NSViewNoIntrinsicMetric;
   return NSMakeSize(w, h);
}

-(void)sizeToFit {
   NSSize cellSize=[[self cell] cellSize];

   [self setFrameSize:cellSize];
}

-(void)setNeedsDisplay {
   [self setNeedsDisplay:YES];
}

-(BOOL)acceptsFirstResponder {
   return ![self refusesFirstResponder];
}

-(BOOL)resignFirstResponder {
    if (_currentEditor) {
        return [[self selectedCell] hasValidObjectValue];
    }
    return YES;
}

-(void)lockFocus {
   [self calcSize];
   [super lockFocus];
}

-(void)textDidBeginEditing:(NSNotification *)note {
   if([note object]!=_currentEditor)
    return;

   [[NSNotificationCenter defaultCenter] postNotificationName:NSControlTextDidBeginEditingNotification
     object:self userInfo:[NSDictionary dictionaryWithObject:[note object] forKey:@"NSFieldEditor"]];

   // If this control's value is bound to an object that conforms to NSEditorRegistration, register as an editor.
   NSDictionary * bindingInfo = nil; // [self infoForBinding:@"value"];
   if (bindingInfo)
     {
       id observedObject = [bindingInfo objectForKey:NSObservedObjectKey];
       if ([observedObject respondsToSelector:@selector(objectDidBeginEditing:)])
         [observedObject objectDidBeginEditing:self];
     }
}

-(void)textDidChange:(NSNotification *)note {
   if([note object]!=_currentEditor)
    return;
// FIX, Add formatter logic here
   [[self selectedCell] setStringValue:[[note object] string]];

   [[NSNotificationCenter defaultCenter] postNotificationName:NSControlTextDidChangeNotification
     object:self userInfo:[NSDictionary dictionaryWithObject:[note object] forKey:@"NSFieldEditor"]];
}

-(void)textDidEndEditing:(NSNotification *)note {
// It is possible for an NSControl subclass to be the delegate of another text view
    if([note object]!=_currentEditor)
    return;

    [self validateEditing];
    [self abortEditing];

   [[NSNotificationCenter defaultCenter] postNotificationName:NSControlTextDidEndEditingNotification
     object:self userInfo:[NSDictionary dictionaryWithObject:[note object] forKey:@"NSFieldEditor"]];

   // If this control's value is bound to an object that conforms to NSEditorRegistration, unregister as an editor.
   NSDictionary * bindingInfo = nil; // [self infoForBinding:@"value"];
   if (bindingInfo)
     {
       id observedObject = [bindingInfo objectForKey:NSObservedObjectKey];
       if ([observedObject respondsToSelector:@selector(objectDidEndEditing:)])
         [observedObject objectDidEndEditing:self];
     }

   [self setNeedsDisplay:YES];
}

-(void)drawRect:(NSRect)rect {
   [_cell setControlView:self];
   [_cell drawWithFrame:_bounds inView:self];
}

-(void)mouseDown:(NSEvent *)event {
   BOOL sendAction=NO;

   if(![self isEnabled])
    return;

   [[self retain] autorelease];
   [[_cell retain] autorelease];

   [_cell setControlView:self];
   [self lockFocus];

   do {
    NSPoint point=[self convertPoint:[event locationInWindow] fromView:nil];

    if(getenv("W10_TRACE")!=NULL)
     NSLog(@"W10TRACE ctl-down %@ type=%d loc=%d,%d pt=%d,%d bounds=%d,%d,%d,%d in=%d",
      [self class],(int)[event type],
      (int)[event locationInWindow].x,(int)[event locationInWindow].y,
      (int)point.x,(int)point.y,(int)_bounds.origin.x,(int)_bounds.origin.y,
      (int)_bounds.size.width,(int)_bounds.size.height,
      NSMouseInRect(point,[self bounds],[self isFlipped]));

    if(NSMouseInRect(point,[self bounds],[self isFlipped])){
     [_cell highlight:YES withFrame:[self bounds] inView:self];
     [self setNeedsDisplay:YES];

     if([_cell trackMouse:event inRect:[self bounds] ofView:self untilMouseUp: [[_cell class] prefersTrackingUntilMouseUp]]){
      if(getenv("W10_TRACE")!=NULL)
       NSLog(@"W10TRACE ctl-track YES %@",[self class]);
      [_cell setState:![_cell state]];
      [self setNeedsDisplay:YES];
      sendAction=YES;
      break;
     }
     if(getenv("W10_TRACE")!=NULL)
      NSLog(@"W10TRACE ctl-track NO %@",[self class]);

     [_cell highlight:NO withFrame:[self bounds] inView:self];
     [self setNeedsDisplay:YES];
    }

    [[self window] flushWindow];
    event=[[self window] nextEventMatchingMask:NSLeftMouseUpMask|NSLeftMouseDraggedMask];
   }while([event type]!=NSLeftMouseUp);

   [self unlockFocus];

   if(sendAction){
    [self sendAction:[self action] to:[self target]];
    if([self window]!=nil && [self superview]!=nil){
     [self lockFocus];
     [_cell highlight:NO withFrame:[self bounds] inView:self];
     [self unlockFocus];
     [self setNeedsDisplay:YES];
    } else {
     [_cell setHighlighted:NO];
    }
   }
}

// NSEditor methods

-(BOOL)commitEditing {
  [self validateEditing];
  return YES;
}

- (void)discardEditing {
  [self abortEditing];
}

@end
