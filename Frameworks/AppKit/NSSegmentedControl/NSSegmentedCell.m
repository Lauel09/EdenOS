/* Copyright (c) 2006-2007 Christopher J. W. Lloyd, 2008 Johannes Fortmann

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <AppKit/NSSegmentedCell.h>
#import <AppKit/NSRaise.h>
#import "NSSegmentItem.h"
#import <AppKit/NSButtonCell.h>
#import <AppKit/NSPopUpWindow.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSStringDrawer.h>

@interface NSSegmentedCell (Private)
- (void)_recomputeSegmentWidths;
@end

@implementation NSSegmentedCell

// For manually created segment cells
- (id)initImageCell:(NSImage *)image {
   if ((self = [super initImageCell:image])) {
      _segments = [[NSMutableArray arrayWithCapacity:5] retain];
      _selectedSegment = NSNotFound; // initially empty
      _trackingMode = NSSegmentSwitchTrackingSelectOne; // default
   }
   return self;
}

- (id)initTextCell:(NSString *)str {
    return [self initImageCell:nil];
}

// For nib created segment cells
- (id)initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];

   _segments = [[coder decodeObjectForKey:@"NSSegmentImages"] retain];
   if ( !_segments)
    _segments = [[NSMutableArray arrayWithCapacity:5] retain];

   if ([coder containsValueForKey:@"NSSelectedSegment"])
    _selectedSegment = [coder decodeIntForKey:@"NSSelectedSegment"];
   else
    _selectedSegment = NSNotFound;

   _trackingMode = [coder decodeIntForKey:@"NSTrackingMode"];

   [self _recomputeSegmentWidths];

   return self;
}

-(void)dealloc {
   [_segments release];
   [_segmentComputedWidths release];
   [super dealloc];
}

-(NSInteger)segmentCount {
   return [_segments count];
}

-(NSSegmentStyle)segmentStyle {
   return _style;
}

-(NSSegmentSwitchTracking)trackingMode {
   return _trackingMode;
}

-(NSInteger)tagForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] tag];
}

-(NSImage *)imageForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] image];
}

-(BOOL)isEnabledForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] isEnabled];
}

-(NSString *)labelForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] label];
}

-(NSMenu *)menuForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] menu];
}

-(NSString *)toolTipForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] toolTip];
}

-(CGFloat)widthForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] width];
}

-(NSImageScaling)imageScalingForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] imageScaling];
}

-(NSInteger)selectedSegment {

   if(_selectedSegment==NSNotFound) {
      int i,count=[_segments count];

      for(i=0;i<count;i++)
         if([[_segments objectAtIndex:i] isSelected])
            return i;
   }

   return _selectedSegment;
}

-(BOOL)isSelectedForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] isSelected];
}

-(void)setSegmentCount:(NSInteger)count {
   int currentCount = [_segments count];
   if (count == currentCount) return;
   if (count > currentCount) {
      while ([_segments count] < count) {
         NSSegmentItem* item = [[[NSSegmentItem alloc] init] autorelease];
         [_segments addObject: item];
      }
   } else {
      while ([_segments count] > count) {
         [_segments removeLastObject];
      }
   }
    [self _recomputeSegmentWidths];
}

-(void)setSegmentStyle:(NSSegmentStyle)value {
   _style=value;
}

-(void)setTrackingMode:(NSSegmentSwitchTracking)trackingMode {
   _trackingMode=trackingMode;
}

-(void)setTag:(NSInteger)tag forSegment:(NSInteger)segment {
   [[_segments objectAtIndex:segment] setTag:tag];
}

-(void)setImage:(NSImage *)image forSegment:(NSInteger)segment {
   [[_segments objectAtIndex:segment] setImage:image];
   [self _recomputeSegmentWidths];
}

-(void)setEnabled:(BOOL)enabled forSegment:(NSInteger)segment {
   [[_segments objectAtIndex:segment] setEnabled:enabled];
}

-(void)setLabel:(NSString *)label forSegment:(NSInteger)segment {
   [[_segments objectAtIndex:segment] setLabel:label];
   [self _recomputeSegmentWidths];
}

-(void)setMenu:(NSMenu *)menu forSegment:(NSInteger)segment {
   [[_segments objectAtIndex:segment] setMenu:menu];
}

-(void)setToolTip:(NSString *)string forSegment:(NSInteger)segment {
   [[_segments objectAtIndex:segment] setToolTip:string];
}

-(void)setWidth:(CGFloat)width forSegment:(NSInteger)segment {
   [[_segments objectAtIndex:segment] setWidth:width];
   [self _recomputeSegmentWidths];
}

-(void)setImageScaling:(NSImageScaling)value forSegment:(NSInteger)segment {
   [[_segments objectAtIndex:segment] setImageScaling:value];
}

-(BOOL)selectSegmentWithTag:(NSInteger)tag {
   int i,count=[_segments count];
   for(i=0;i<count;i++)
    if([[_segments objectAtIndex:i] tag]==tag){
       [self setSelectedSegment:i];
     return YES;
    }
   return NO;
}

-(void)setSelected:(BOOL)flag forSegment:(NSInteger)segment {
   [self willChangeValueForKey:@"selectedSegment"];
   _selectedSegment=NSNotFound;  // will be recomputed in -selectedSegment
   [[_segments objectAtIndex:segment] setSelected:flag];
   [self didChangeValueForKey:@"selectedSegment"];
}

-(void)setSelectedSegment:(NSInteger)segment {
   for(NSSegmentItem *item in _segments)
    [item setSelected:NO];

   _selectedSegment=segment;
   [[_segments objectAtIndex:segment] setSelected:YES];
}

-(void)makeNextSegmentKey {
   NSUnimplementedMethod();
}
-(void)makePreviousSegmentKey {
   NSUnimplementedMethod();
}

-(void)setFont:(NSFont *)font {
   [super setFont:font];
   [self _recomputeSegmentWidths];
}

-(NSButtonCell *)_cellForSegment:(NSInteger)idx
{
    NSSegmentItem *segment=[_segments objectAtIndex:idx];
    NSButtonCell *cell=[[NSButtonCell new] autorelease];
    NSString *label=[segment label];
    [cell setTitle:label];
    [cell setFont:[self font]];
    [cell setControlSize:[self controlSize]];

    [cell setHighlighted:[segment isSelected]];

   // The control is enabled/disabled as a whole
    [cell setEnabled:[self isEnabled]];

    NSImage *image=[segment image];
    if(image)
    {
        [cell setImage:image];
        // a button cell is created as a text cell - so we need to say that we want
        // image dimming
        [cell setImageDimsWhenDisabled: YES];

        if([label length])
        {
            [cell setImagePosition:NSImageLeft];
        }
        else
        {
            // center if no label
            [cell setImagePosition:NSImageOnly];
        }
        [cell setImageScaling:[segment imageScaling]];
    } else {
        [cell setImagePosition:NSNoImage];
    }

    [cell setLineBreakMode:NSLineBreakByTruncatingTail];

    return cell;
}


-(CGFloat)_automaticWidthForSegment:(NSSegmentItem *)segment {
   CGFloat padding;
   CGFloat minimum;
   switch ([self controlSize]) {
    case NSSmallControlSize:
     padding = 17.5;
     minimum = 22.0;
     break;
    case NSMiniControlSize:
     padding = 13.5;
     minimum = 18.0;
     break;
    case NSControlSizeLarge:
     padding = 23.5;
     minimum = 28.0;
     break;
    case NSRegularControlSize:
    default:
     padding = 19.5;
     minimum = 24.0;
     break;
   }
   NSString *label = [segment label];
   if ([label length] > 0) {
      NSFont *font = [self font] ?: [NSFont systemFontOfSize:13.0];
      NSSize textSize = [label sizeWithAttributes:@{ NSFontAttributeName : font }];
      return MAX(minimum, floor(textSize.width) + padding);
   }
   NSImage *image = [segment image];
   if (image != nil) {
      NSSize imageSize = [image size];
      return MAX(minimum, imageSize.width + padding);
   }
   return minimum;
}

-(void)_recomputeSegmentWidths {
   if ( !_segmentComputedWidths)
    _segmentComputedWidths = [[NSMutableArray arrayWithCapacity:5] retain];
   else
    [_segmentComputedWidths removeAllObjects];

   int i,count=[_segments count];
   for(i=0;i<count;i++) {
    NSSegmentItem *segment = [_segments objectAtIndex:i];
    double w = [segment width];
    if (w <= 0.0)
        w = [self _automaticWidthForSegment:segment];
    [_segmentComputedWidths addObject:[NSNumber numberWithDouble:w]];
   }
}

static BOOL _edenSegmentedCellIsDark(void) {
   Class cls = NSClassFromString(@"NSAppearance");
   if (cls == Nil)
    return NO;
   id app = nil;
   if ([cls respondsToSelector:@selector(currentDrawingAppearance)])
    app = [cls performSelector:@selector(currentDrawingAppearance)];
   if (app == nil && [cls respondsToSelector:@selector(currentAppearance)])
    app = [cls performSelector:@selector(currentAppearance)];
   NSString *name = [app respondsToSelector:@selector(name)] ? [app performSelector:@selector(name)] : nil;
   return (name != nil && [name rangeOfString:@"Dark"].location != NSNotFound);
}

-(CGFloat)_resolvedWidthForSegment:(NSInteger)idx inTotalWidth:(CGFloat)totalWidth {
   NSInteger count = [self segmentCount];
   if (count <= 0)
    return 0.0;
   if ([_segmentComputedWidths count] != count)
    [self _recomputeSegmentWidths];
   CGFloat explicitSum = 0.0;
   NSInteger autoCount = 0;
   for (NSInteger i = 0; i < count; i++) {
    CGFloat w = [[_segments objectAtIndex:i] width];
    if (w > 0.0)
     explicitSum += w;
    else
     autoCount++;
   }
   CGFloat segExplicit = [[_segments objectAtIndex:idx] width];
   if (segExplicit > 0.0)
    return segExplicit;
   if (autoCount > 0 && totalWidth > explicitSum)
    return (totalWidth - explicitSum) / (CGFloat)autoCount;
   return [[_segmentComputedWidths objectAtIndex:idx] doubleValue];
}

-(void)drawSegment:(NSInteger)idx inFrame:(NSRect)frame withView:(NSView *)view {
   NSSegmentItem *segment = [_segments objectAtIndex:idx];
   BOOL selected = [segment isSelected];
   BOOL enabled = [self isEnabled] && [segment isEnabled];
   BOOL dark = _edenSegmentedCellIsDark();

   if (selected) {
    NSRect pill = NSInsetRect(frame, 2.0, 2.0);
    CGFloat r = MIN(5.0, pill.size.height * 0.5);

    NSRect shadowRect = NSOffsetRect(pill, 0.0, [view isFlipped] ? 0.75 : -0.75);
    [[NSColor colorWithCalibratedWhite:0.0 alpha:(dark ? 0.36 : 0.14)] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:shadowRect xRadius:r yRadius:r] fill];

    NSBezierPath *pillPath = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:r yRadius:r];
    NSColor *pillFill = dark ? [NSColor colorWithCalibratedWhite:0.38 alpha:0.96]
                             : [NSColor colorWithCalibratedWhite:1.0 alpha:0.98];
    [pillFill setFill];
    [pillPath fill];

    NSBezierPath *innerEdge = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(pill, 0.5, 0.5) xRadius:MAX(1.0, r - 0.5) yRadius:MAX(1.0, r - 0.5)];
    [[NSColor colorWithCalibratedWhite:1.0 alpha:(dark ? 0.14 : 0.65)] setStroke];
    [innerEdge setLineWidth:0.5];
    [innerEdge stroke];

    NSColor *pillBorder = dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.14]
                               : [NSColor colorWithCalibratedWhite:0.0 alpha:0.10];
    [pillBorder setStroke];
    [pillPath setLineWidth:0.5];
    [pillPath stroke];
   }

   NSString *label = [segment label];
   if (label != nil && [label length] > 0) {
    NSMutableParagraphStyle *para = [[[NSParagraphStyle defaultParagraphStyle] mutableCopy] autorelease];
    [para setAlignment:NSCenterTextAlignment];
    [para setLineBreakMode:NSLineBreakByTruncatingTail];

    NSFont *font = [self font] ?: [NSFont systemFontOfSize:13.0];
    if (selected && font != nil) {
     NSFont *bold = [NSFont boldSystemFontOfSize:[font pointSize]];
     if (bold != nil)
      font = bold;
    }
    NSColor *fg = enabled ? (selected ? [NSColor labelColor] : [NSColor secondaryLabelColor])
                          : [NSColor disabledControlTextColor];
    NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
        font, NSFontAttributeName,
        fg, NSForegroundColorAttributeName,
        para, NSParagraphStyleAttributeName,
        nil];
    NSAttributedString *attrStr = [[[NSAttributedString alloc] initWithString:label attributes:attrs] autorelease];
    NSSize textSize = [attrStr size];
    NSRect textRect = NSMakeRect(frame.origin.x + 4.0,
                                 floor(frame.origin.y + (frame.size.height - textSize.height) * 0.5),
                                 MAX(0.0, frame.size.width - 8.0),
                                 textSize.height);
    [attrStr _clipAndDrawInRect:textRect];
   } else if ([segment image] != nil) {
    NSButtonCell *cell = [self _cellForSegment:idx];
    [cell setBordered:NO];
    [cell setControlView:view];
    [cell drawWithFrame:frame inView:view];
   }
}

- (void)drawWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
   NSInteger i = 0, count = [self segmentCount];
   if (count <= 0) {
    _lastDrawRect = cellFrame;
    return;
   }

   if ([_segmentComputedWidths count] != count)
    [self _recomputeSegmentWidths];

   BOOL dark = _edenSegmentedCellIsDark();
   NSRect trackRect = NSInsetRect(cellFrame, 0.5, 0.5);
   CGFloat radius = MIN(6.5, trackRect.size.height * 0.5);
   NSBezierPath *trackPath = [NSBezierPath bezierPathWithRoundedRect:trackRect xRadius:radius yRadius:radius];

   NSColor *trackFill = dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.09]
                             : [NSColor colorWithCalibratedWhite:0.0 alpha:0.065];
   [trackFill setFill];
   [trackPath fill];

   NSColor *trackBorder = dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.12]
                               : [NSColor colorWithCalibratedWhite:0.0 alpha:0.09];
   [trackBorder setStroke];
   [trackPath setLineWidth:0.5];
   [trackPath stroke];

   NSRect segmentFrame = cellFrame;
   for (i = 0; i < count; i++) {
      segmentFrame.size.width = [self _resolvedWidthForSegment:i inTotalWidth:cellFrame.size.width];
      [NSGraphicsContext saveGraphicsState];
      NSRectClip(segmentFrame);
      [self drawSegment:i inFrame:segmentFrame withView:controlView];
      [NSGraphicsContext restoreGraphicsState];

      if (i + 1 < count) {
       BOOL curSel = [[_segments objectAtIndex:i] isSelected];
       BOOL nextSel = [[_segments objectAtIndex:i + 1] isSelected];
       if (!curSel && !nextSel) {
        CGFloat divX = floor(NSMaxX(segmentFrame)) + 0.5;
        NSRect divRect = NSMakeRect(divX, cellFrame.origin.y + 5.0, 0.75, MAX(0.0, cellFrame.size.height - 10.0));
        [[NSColor separatorColor] setFill];
        NSRectFillUsingOperation(divRect, NSCompositeSourceOver);
       }
      }
      segmentFrame.origin.x += segmentFrame.size.width;
   }

   _lastDrawRect = cellFrame;
}

-(NSSize)cellSize
{
    int count = [self segmentCount];
    if (count <= 0)
        return NSMakeSize(0.0, 0.0);
    [self _recomputeSegmentWidths];
    CGFloat width = 0.0;
    for (int i = 0; i < count; ++i)
        width += [[_segmentComputedWidths objectAtIndex:i] doubleValue];
    width += (count - 1);
    CGFloat height;
    switch ([self controlSize]) {
     case NSSmallControlSize:
      height = 20.0;
      break;
     case NSMiniControlSize:
      height = 16.0;
      break;
     case NSControlSizeLarge:
      height = 28.0;
      break;
     case NSRegularControlSize:
     default:
      height = 24.0;
      break;
    }
    return NSMakeSize(width, height);
}

- (void)_wasDrawnWithFrame:(NSRect)cellFrame inView:(NSView *)controlView {
   _lastDrawRect=cellFrame;
}

-(NSInteger)_segmentForPoint:(NSPoint)point {
   NSInteger i = 0, count = [self segmentCount];
   NSRect segmentFrame = _lastDrawRect;
   if (segmentFrame.size.height <= 0.0)
    segmentFrame.size.height = 100;

   if ([_segmentComputedWidths count] != count)
    [self _recomputeSegmentWidths];

   for (i = 0; i < count; i++) {
      segmentFrame.size.width = [self _resolvedWidthForSegment:i inTotalWidth:_lastDrawRect.size.width];
      if (NSPointInRect(point, segmentFrame)) {
         return i;
      }
      segmentFrame.origin.x += segmentFrame.size.width;
   }
   return NSNotFound;
}

- (BOOL)startTrackingAt:(NSPoint)startPoint inView:(NSView *)controlView {
   // save the segment clicked on and its state
   _firstTrackingSegmentIndex=[self _segmentForPoint:[controlView convertPoint:startPoint fromView:nil]];
   NSSegmentItem *trackingItem=[_segments objectAtIndex:_firstTrackingSegmentIndex];
   if(![trackingItem isEnabled])
      return YES;

   _firstTrackingSegmentInitialState=[trackingItem isSelected];
   [trackingItem setSelected:!_firstTrackingSegmentInitialState];

   [self continueTracking:startPoint at:startPoint inView:controlView];
   return YES;
}

- (BOOL)continueTracking:(NSPoint)lastPoint at:(NSPoint)currentPoint inView:(NSView *)controlView {
   currentPoint=[controlView convertPoint:currentPoint fromView:nil];
   lastPoint=[controlView convertPoint:lastPoint fromView:nil];

   NSSegmentItem *trackingItem=[_segments objectAtIndex:_firstTrackingSegmentIndex];
   if(![trackingItem isEnabled])
      return YES;

   int currentSegmentIdx=[self _segmentForPoint:currentPoint];

   // change segments state depending on if inside or outside
   if(currentSegmentIdx==_firstTrackingSegmentIndex)  // we're inside, so switch state relative to initial state
   {
      [trackingItem setSelected:!_firstTrackingSegmentInitialState];
   }
   else  // we're outside, so state is initial state
   {
      [trackingItem setSelected:_firstTrackingSegmentInitialState];
   }

   [controlView setNeedsDisplayInRect:_lastDrawRect];

   return YES;
}

- (void)stopTracking:(NSPoint)lastPoint at:(NSPoint)stopPoint inView:(NSView *)controlView mouseIsUp:(BOOL)flag {
   [self continueTracking:lastPoint at:stopPoint inView:controlView];

   NSSegmentItem *trackingItem=[_segments objectAtIndex:_firstTrackingSegmentIndex];
   if(![trackingItem isEnabled])
      return;

   [self willChangeValueForKey:@"selectedSegment"];
   _selectedSegment=NSNotFound;
   // if segment is still switched, it'll be the new "selected segment"
   if([trackingItem isSelected]!=_firstTrackingSegmentInitialState)
   {
      _selectedSegment=_firstTrackingSegmentIndex;
   }

   // adapt other segments to fit tracking model
   switch(_trackingMode)
   {
      case NSSegmentSwitchTrackingMomentary:
      {
         // deactivate all segments
         for(NSSegmentItem *item in _segments)
         {
            [item setSelected:NO];
         }
         break;
      }
      case NSSegmentSwitchTrackingSelectAny:
      {
         // nothing
         break;
      }
      case NSSegmentSwitchTrackingSelectOne:
      {
         if(_selectedSegment!=NSNotFound)
         {
            for(NSSegmentItem *item in _segments)
            {
               [item setSelected:NO];
            }
            // select only the selected item
            [[_segments objectAtIndex:_selectedSegment] setSelected:YES];
         }
         break;
      }
   }
   [self didChangeValueForKey:@"selectedSegment"];

}

-(BOOL)trackMouse:(NSEvent *)event inRect:(NSRect)cellFrame ofView:(NSView *)controlView untilMouseUp:(BOOL)flag {
   NSPoint        startPoint=[event locationInWindow];
   NSInteger      segmentUnderMouse=[self _segmentForPoint:[controlView convertPoint:startPoint fromView:nil]];

   if(segmentUnderMouse==NSNotFound)
    return YES;

   NSSegmentItem *trackingItem=[_segments objectAtIndex:segmentUnderMouse];

   if(![trackingItem isEnabled])
      return YES;

   NSMenu *menu=[trackingItem menu];

   if(menu==nil)
    return [super trackMouse:event inRect:cellFrame ofView:controlView untilMouseUp:flag];

   [self setSelectedSegment:segmentUnderMouse];

   [NSMenu popUpContextMenu:menu withEvent:event forView:controlView];

   return YES;
}

@end

@implementation NSSegmentedCell (Bindings)

-(id)_replacementKeyPathForBinding:(id)binding {
    if([binding isEqual:@"selectedIndex"])
      return @"selectedSegment";
    return [super _replacementKeyPathForBinding:binding];
}

@end
