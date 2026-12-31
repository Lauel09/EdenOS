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
#import <AppKit/NSControl.h>
#import <AppKit/NSWindow.h>
#import <objc/runtime.h>

@interface NSSegmentedCell (Private)
- (void)_recomputeSegmentWidths;
@end

static char kEdenMomentaryActiveSegmentKey;
static char kEdenAcceleratorDoubleValueKey;

static BOOL _isMomentaryTrackingMode(NSSegmentSwitchTracking mode) {
   return mode == NSSegmentSwitchTrackingMomentary ||
          mode == NSSegmentSwitchTrackingMomentaryAccelerator;
}

static NSInteger _momentaryActiveSegment(NSSegmentedCell *cell) {
   NSNumber *num = objc_getAssociatedObject(cell, &kEdenMomentaryActiveSegmentKey);
   return (num != nil) ? [num integerValue] : -1;
}

static void _setMomentaryActiveSegment(NSSegmentedCell *cell, NSInteger seg) {
   objc_setAssociatedObject(cell, &kEdenMomentaryActiveSegmentKey,
                            (seg >= 0) ? [NSNumber numberWithInteger:seg] : nil,
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

static double _acceleratorDoubleValue(NSSegmentedCell *cell) {
   NSNumber *num = objc_getAssociatedObject(cell, &kEdenAcceleratorDoubleValueKey);
   return (num != nil) ? [num doubleValue] : 0.0;
}

static void _setAcceleratorDoubleValue(NSSegmentedCell *cell, double val) {
   objc_setAssociatedObject(cell, &kEdenAcceleratorDoubleValueKey,
                            (val != 0.0) ? [NSNumber numberWithDouble:val] : nil,
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

static double _acceleratorValueForEvent(NSEvent *event) {
   double val = 1.0;
   if (event != nil) {
      if ([event respondsToSelector:@selector(stage)]) {
         NSInteger st = [event stage];
         if (st > 1)
            val = (double)st;
      }
      if ([event respondsToSelector:@selector(stageTransition)]) {
         double tr = [event stageTransition];
         if (tr > 0.0)
            val += tr;
      }
   }
   return val;
}

@implementation NSSegmentItem (EdenKeyedCoding)

- (void)encodeWithCoder:(NSCoder *)coder {
   if (_label != nil)
    [coder encodeObject:_label forKey:@"NSSegmentItemLabel"];
   if (_image != nil)
    [coder encodeObject:_image forKey:@"NSSegmentItemImage"];
   if (!_isEnabled)
    [coder encodeBool:YES forKey:@"NSSegmentItemDisabled"];
   [coder encodeInteger:_imageScaling forKey:@"NSSegmentItemImageScaling"];
   if (_isSelected)
    [coder encodeBool:YES forKey:@"NSSegmentItemSelected"];
   [coder encodeInteger:_tag forKey:@"NSSegmentItemTag"];
   if (_width > 0.0)
    [coder encodeFloat:(float)_width forKey:@"NSSegmentItemWidth"];
}

@end

@implementation NSSegmentedCell

+(BOOL)prefersTrackingUntilMouseUp {
   return YES;
}

// For manually created segment cells
- (id)initImageCell:(NSImage *)image {
   if ((self = [super initImageCell:image])) {
      _segments = [[NSMutableArray arrayWithCapacity:5] retain];
      _selectedSegment = -1; // initially unselected
      _trackingMode = NSSegmentSwitchTrackingSelectOne; // default
   }
   return self;
}

- (id)initTextCell:(NSString *)str {
    return [self initImageCell:nil];
}

// For nib created segment cells
- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil)
    return nil;

   NSArray *decodedSegments = [coder decodeObjectForKey:@"NSSegmentImages"];
   if (decodedSegments != nil)
    _segments = [decodedSegments mutableCopy];
   else
    _segments = [[NSMutableArray arrayWithCapacity:5] retain];

   if ([coder containsValueForKey:@"NSSelectedSegment"])
    _selectedSegment = [coder decodeIntegerForKey:@"NSSelectedSegment"];
   else
    _selectedSegment = -1;

   if ([coder containsValueForKey:@"NSTrackingMode"])
    _trackingMode = (NSSegmentSwitchTracking)[coder decodeIntegerForKey:@"NSTrackingMode"];
   else
    _trackingMode = NSSegmentSwitchTrackingSelectOne;

   if ([coder containsValueForKey:@"NSSegmentStyle"])
    _style = [coder decodeIntegerForKey:@"NSSegmentStyle"];
   if ([coder containsValueForKey:@"NSSegmentStyleSeparated"] &&
       [coder decodeBoolForKey:@"NSSegmentStyleSeparated"])
    _style = NSSegmentStyleSeparated;

   [self _recomputeSegmentWidths];

   return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   [coder encodeObject:_segments forKey:@"NSSegmentImages"];
   [coder encodeInteger:_selectedSegment forKey:@"NSSelectedSegment"];
   [coder encodeInteger:(NSInteger)_trackingMode forKey:@"NSTrackingMode"];
   [coder encodeInteger:_style forKey:@"NSSegmentStyle"];
   if (_style == NSSegmentStyleSeparated)
    [coder encodeBool:YES forKey:@"NSSegmentStyleSeparated"];
}

-(void)dealloc {
   [_segments release];
   [_segmentComputedWidths release];
   [super dealloc];
}

-(NSInteger)segmentCount {
   return (NSInteger)[_segments count];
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
   if (_isMomentaryTrackingMode(_trackingMode)) {
      NSInteger active = _momentaryActiveSegment(self);
      if (active >= 0 && active < (NSInteger)[_segments count])
       return active;
      return -1;
   }
   if (_selectedSegment < 0 || _selectedSegment >= (NSInteger)[_segments count])
    return -1;
   return _selectedSegment;
}

-(double)doubleValueForSelectedSegment {
   if (_trackingMode != NSSegmentSwitchTrackingMomentaryAccelerator)
    return 0.0;
   return _acceleratorDoubleValue(self);
}

-(BOOL)isSelectedForSegment:(NSInteger)segment {
   return [[_segments objectAtIndex:segment] isSelected];
}

-(void)setSegmentCount:(NSInteger)count {
   if (count < 0)
    count = 0;
   NSInteger currentCount = (NSInteger)[_segments count];
   if (count == currentCount)
    return;
   if (count > currentCount) {
      while ((NSInteger)[_segments count] < count) {
         NSSegmentItem *item = [[[NSSegmentItem alloc] init] autorelease];
         [_segments addObject:item];
      }
   } else {
      while ((NSInteger)[_segments count] > count) {
         [_segments removeLastObject];
      }
      if (_selectedSegment >= count)
       _selectedSegment = -1;
   }
   [self _recomputeSegmentWidths];
}

-(void)setSegmentStyle:(NSSegmentStyle)value {
   _style = value;
}

-(void)setTrackingMode:(NSSegmentSwitchTracking)trackingMode {
   if (_trackingMode == trackingMode)
    return;

   _trackingMode = trackingMode;
   _setMomentaryActiveSegment(self, -1);
   _setAcceleratorDoubleValue(self, 0.0);
   NSInteger count = (NSInteger)[_segments count];
   if (_isMomentaryTrackingMode(trackingMode)) {
      for (NSInteger i = 0; i < count; i++) {
         [[_segments objectAtIndex:i] setSelected:NO];
      }
   } else if (trackingMode == NSSegmentSwitchTrackingSelectOne) {
      for (NSInteger i = 1; i < count; i++) {
         [[_segments objectAtIndex:i] setSelected:NO];
      }
   }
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
   NSInteger i, count = (NSInteger)[_segments count];
   for (i = 0; i < count; i++) {
      if ([[_segments objectAtIndex:i] tag] == tag) {
         [self setSelectedSegment:i];
         return YES;
      }
   }
   return NO;
}

-(void)setSelected:(BOOL)flag forSegment:(NSInteger)segment {
   if (segment < 0 || segment >= (NSInteger)[_segments count])
    return;
   if (_isMomentaryTrackingMode(_trackingMode))
    return;

   [self willChangeValueForKey:@"selectedSegment"];
   if (_trackingMode == NSSegmentSwitchTrackingSelectOne) {
      if (flag) {
         for (NSSegmentItem *item in _segments)
          [item setSelected:NO];
         [[_segments objectAtIndex:segment] setSelected:YES];
         _selectedSegment = segment;
      } else {
         [[_segments objectAtIndex:segment] setSelected:NO];
      }
   } else {
      [[_segments objectAtIndex:segment] setSelected:flag];
      if (flag)
       _selectedSegment = segment;
   }
   [self didChangeValueForKey:@"selectedSegment"];
}

-(void)setSelectedSegment:(NSInteger)segment {
   if (_isMomentaryTrackingMode(_trackingMode))
    return;

   [self willChangeValueForKey:@"selectedSegment"];
   if (segment < 0) {
      for (NSSegmentItem *item in _segments)
       [item setSelected:NO];
      _selectedSegment = -1;
   } else if (segment < (NSInteger)[_segments count]) {
      if (_trackingMode == NSSegmentSwitchTrackingSelectOne) {
         for (NSSegmentItem *item in _segments)
          [item setSelected:NO];
      }
      [[_segments objectAtIndex:segment] setSelected:YES];
      _selectedSegment = segment;
   }
   [self didChangeValueForKey:@"selectedSegment"];
}

-(void)makeNextSegmentKey {
   NSInteger count=(NSInteger)[_segments count];
   if(count<=0)
      return;
   NSInteger start=[self selectedSegment];
   if(start<0)
      start=-1;
   for(NSInteger offset=1;offset<=count;offset++){
      NSInteger candidate=(start+offset)%count;
      if([self isEnabledForSegment:candidate]){
         [self setSelectedSegment:candidate];
         break;
      }
   }
}
-(void)makePreviousSegmentKey {
   NSInteger count=(NSInteger)[_segments count];
   if(count<=0)
      return;
   NSInteger start=[self selectedSegment];
   if(start<0)
      start=0;
   for(NSInteger offset=1;offset<=count;offset++){
      NSInteger candidate=((start-offset)%count+count)%count;
      if([self isEnabledForSegment:candidate]){
         [self setSelectedSegment:candidate];
         break;
      }
   }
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
   if ([_segmentComputedWidths count] != (NSUInteger)count)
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

   if ([_segmentComputedWidths count] != (NSUInteger)count)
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

   if ([_segmentComputedWidths count] != (NSUInteger)count)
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
   _firstTrackingSegmentIndex = [self _segmentForPoint:[controlView convertPoint:startPoint fromView:nil]];
   if (_firstTrackingSegmentIndex == NSNotFound ||
       _firstTrackingSegmentIndex < 0 ||
       _firstTrackingSegmentIndex >= (NSInteger)[_segments count])
      return NO;

   NSSegmentItem *trackingItem = [_segments objectAtIndex:_firstTrackingSegmentIndex];
   if (![trackingItem isEnabled])
      return YES;

   _firstTrackingSegmentInitialState = [trackingItem isSelected];
   [trackingItem setSelected:!_firstTrackingSegmentInitialState];

   [self continueTracking:startPoint at:startPoint inView:controlView];
   return YES;
}

- (BOOL)continueTracking:(NSPoint)lastPoint at:(NSPoint)currentPoint inView:(NSView *)controlView {
   if (_firstTrackingSegmentIndex == NSNotFound ||
       _firstTrackingSegmentIndex < 0 ||
       _firstTrackingSegmentIndex >= (NSInteger)[_segments count])
      return NO;

   currentPoint = [controlView convertPoint:currentPoint fromView:nil];
   (void)lastPoint;

   NSSegmentItem *trackingItem = [_segments objectAtIndex:_firstTrackingSegmentIndex];
   if (![trackingItem isEnabled])
      return YES;

   NSInteger currentSegmentIdx = [self _segmentForPoint:currentPoint];

   // change segments state depending on if inside or outside
   if (currentSegmentIdx == _firstTrackingSegmentIndex)
   {
      [trackingItem setSelected:!_firstTrackingSegmentInitialState];
   }
   else
   {
      [trackingItem setSelected:_firstTrackingSegmentInitialState];
   }

   [controlView setNeedsDisplayInRect:_lastDrawRect];

   return YES;
}

-(void)_sendActionForControlView:(NSView *)controlView {
   if ([controlView isKindOfClass:[NSControl class]]) {
      NSControl *ctrl = (NSControl *)controlView;
      SEL action = [self action];
      id target = [self target];
      if (action == NULL)
       action = [ctrl action];
      if (target == nil)
       target = [ctrl target];
      if (action != NULL)
       [ctrl sendAction:action to:target];
   }
}

- (void)stopTracking:(NSPoint)lastPoint at:(NSPoint)stopPoint inView:(NSView *)controlView mouseIsUp:(BOOL)flag {
   (void)flag;
   if (_firstTrackingSegmentIndex == NSNotFound ||
       _firstTrackingSegmentIndex < 0 ||
       _firstTrackingSegmentIndex >= (NSInteger)[_segments count])
      return;

   [self continueTracking:lastPoint at:stopPoint inView:controlView];

   NSSegmentItem *trackingItem = [_segments objectAtIndex:_firstTrackingSegmentIndex];
   if (![trackingItem isEnabled])
      return;

   [self willChangeValueForKey:@"selectedSegment"];
   NSInteger clickedSegment = -1;
   if ([trackingItem isSelected] != _firstTrackingSegmentInitialState)
   {
      clickedSegment = _firstTrackingSegmentIndex;
      _selectedSegment = clickedSegment;
   }

   // adapt other segments to fit tracking model
   switch (_trackingMode)
   {
      case NSSegmentSwitchTrackingMomentary:
      case NSSegmentSwitchTrackingMomentaryAccelerator:
      {
         for (NSSegmentItem *item in _segments)
         {
            [item setSelected:NO];
         }
         if (clickedSegment >= 0) {
            [[_segments objectAtIndex:clickedSegment] setSelected:YES];
            _selectedSegment = clickedSegment;
            _setMomentaryActiveSegment(self, clickedSegment);
         } else {
            _selectedSegment = -1;
            _setMomentaryActiveSegment(self, -1);
         }
         break;
      }
      case NSSegmentSwitchTrackingSelectAny:
      {
         break;
      }
      case NSSegmentSwitchTrackingSelectOne:
      {
         if (clickedSegment >= 0)
         {
            for (NSSegmentItem *item in _segments)
            {
               [item setSelected:NO];
            }
            [[_segments objectAtIndex:clickedSegment] setSelected:YES];
         }
         break;
      }
   }
   [self didChangeValueForKey:@"selectedSegment"];
}

-(BOOL)trackMouse:(NSEvent *)event inRect:(NSRect)cellFrame ofView:(NSView *)controlView untilMouseUp:(BOOL)flag {
   (void)flag;
   _lastDrawRect = cellFrame;
   NSPoint   startPoint = [event locationInWindow];
   NSInteger segmentUnderMouse = [self _segmentForPoint:[controlView convertPoint:startPoint fromView:nil]];

   if (segmentUnderMouse == NSNotFound ||
       segmentUnderMouse < 0 ||
       segmentUnderMouse >= (NSInteger)[_segments count])
    return NO;

   NSSegmentItem *trackingItem = [_segments objectAtIndex:segmentUnderMouse];
   if (![self isEnabled] || ![trackingItem isEnabled])
    return NO;

   NSMenu *menu = [trackingItem menu];
   if (menu != nil) {
      [self setSelectedSegment:segmentUnderMouse];
      [NSMenu popUpContextMenu:menu withEvent:event forView:controlView];
      return YES;
   }

   if (_trackingMode == NSSegmentSwitchTrackingMomentaryAccelerator) {
      for (NSSegmentItem *item in _segments)
       [item setSelected:NO];
      [trackingItem setSelected:YES];
      _selectedSegment = segmentUnderMouse;
      _setMomentaryActiveSegment(self, segmentUnderMouse);
      _setAcceleratorDoubleValue(self, _acceleratorValueForEvent(event));
      [controlView setNeedsDisplayInRect:_lastDrawRect];
      [self _sendActionForControlView:controlView];

      for (;;) {
         [[controlView window] flushWindow];
         event = [[controlView window] nextEventMatchingMask:NSLeftMouseUpMask|NSLeftMouseDraggedMask];
         if ([event type] == NSLeftMouseUp) {
            for (NSSegmentItem *item in _segments)
             [item setSelected:NO];
            _selectedSegment = -1;
            _setMomentaryActiveSegment(self, -1);
            _setAcceleratorDoubleValue(self, 0.0);
            [controlView setNeedsDisplayInRect:_lastDrawRect];
            [self _sendActionForControlView:controlView];
            break;
         }
         NSPoint curLocal = [controlView convertPoint:[event locationInWindow] fromView:nil];
         BOOL inside = ([self _segmentForPoint:curLocal] == segmentUnderMouse);
         [trackingItem setSelected:inside];
         _setMomentaryActiveSegment(self, inside ? segmentUnderMouse : -1);
         _setAcceleratorDoubleValue(self, inside ? _acceleratorValueForEvent(event) : 0.0);
         [controlView setNeedsDisplayInRect:_lastDrawRect];
      }
      return YES;
   }

   if (![self startTrackingAt:startPoint inView:controlView])
    return NO;

   NSPoint lastPoint = startPoint;
   for (;;) {
      [[controlView window] flushWindow];
      event = [[controlView window] nextEventMatchingMask:NSLeftMouseUpMask|NSLeftMouseDraggedMask];
      if ([event type] == NSLeftMouseUp)
       break;
      [self continueTracking:lastPoint at:[event locationInWindow] inView:controlView];
      lastPoint = [event locationInWindow];
   }

   [self stopTracking:lastPoint at:[event locationInWindow] inView:controlView mouseIsUp:YES];

   NSPoint endLocal = [controlView convertPoint:[event locationInWindow] fromView:nil];
   BOOL shouldSendAction = ([self _segmentForPoint:endLocal] == _firstTrackingSegmentIndex);
   if (shouldSendAction)
    [self _sendActionForControlView:controlView];

   if (_isMomentaryTrackingMode(_trackingMode)) {
      for (NSSegmentItem *item in _segments)
       [item setSelected:NO];
      _selectedSegment = -1;
      _setMomentaryActiveSegment(self, -1);
      _setAcceleratorDoubleValue(self, 0.0);
      [controlView setNeedsDisplayInRect:_lastDrawRect];
   }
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
