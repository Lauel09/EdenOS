/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSSegmentedControl.h>
#import <AppKit/NSSegmentedCell.h>
#import <AppKit/NSApplication.h>

@interface NSSegmentedCell (PrivateToControlView)
- (void)_wasDrawnWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;
- (double)doubleValueForSelectedSegment;
@end

@implementation NSSegmentedControl
+(Class)cellClass {
	return [NSSegmentedCell class];
}

+(instancetype)segmentedControlWithLabels:(NSArray *)labels
                             trackingMode:(NSSegmentSwitchTracking)trackingMode
                                   target:(id)target
                                   action:(SEL)action {
   NSSegmentedControl *ctrl = [[[self alloc] initWithFrame:NSZeroRect] autorelease];
   NSInteger count = (NSInteger)[labels count];
   [ctrl setSegmentCount:count];
   for (NSInteger i = 0; i < count; i++) {
      [ctrl setLabel:[labels objectAtIndex:i] forSegment:i];
   }
   [ctrl setTrackingMode:trackingMode];
   [ctrl setTarget:target];
   [ctrl setAction:action];
   [ctrl sizeToFit];
   return ctrl;
}

+(instancetype)segmentedControlWithImages:(NSArray *)images
                             trackingMode:(NSSegmentSwitchTracking)trackingMode
                                   target:(id)target
                                   action:(SEL)action {
   NSSegmentedControl *ctrl = [[[self alloc] initWithFrame:NSZeroRect] autorelease];
   NSInteger count = (NSInteger)[images count];
   [ctrl setSegmentCount:count];
   for (NSInteger i = 0; i < count; i++) {
      [ctrl setImage:[images objectAtIndex:i] forSegment:i];
   }
   [ctrl setTrackingMode:trackingMode];
   [ctrl setTarget:target];
   [ctrl setAction:action];
   [ctrl sizeToFit];
   return ctrl;
}

-(NSInteger)segmentCount {
   return [_cell segmentCount];
}

-(NSSegmentStyle)segmentStyle {
   return [_cell segmentStyle];
}

-(NSSegmentSwitchTracking)trackingMode {
   return [_cell trackingMode];
}

-(NSInteger)tagForSegment:(NSInteger)segment {
   return [_cell tagForSegment:segment];
}

-(NSImage *)imageForSegment:(NSInteger)segment {
   return [_cell imageForSegment:segment];
}

-(BOOL)isEnabledForSegment:(NSInteger)segment {
   return [_cell isEnabledForSegment:segment];
}

-(NSString *)labelForSegment:(NSInteger)segment {
   return [_cell labelForSegment:segment];
}

-(NSMenu *)menuForSegment:(NSInteger)segment {
   return [_cell menuForSegment:segment];
}

-(NSString *)toolTipForSegment:(NSInteger)segment {
   return [_cell toolTipForSegment:segment];
}

-(CGFloat)widthForSegment:(NSInteger)segment {
   return [_cell widthForSegment:segment];
}

-(NSImageScaling)imageScalingForSegment:(NSInteger)segment {
   return [_cell imageScalingForSegment:segment];
}

-(NSInteger)selectedSegment {
   return [_cell selectedSegment];
}

-(NSInteger)indexOfSelectedItem {
   return [_cell selectedSegment];
}

-(double)doubleValueForSelectedSegment {
   if ([self trackingMode] != NSSegmentSwitchTrackingMomentaryAccelerator) {
      [NSException raise:NSGenericException
                  format:@"-doubleValueForSelectedSegment is only valid for trackingMode=NSSegmentSwitchTrackingMomentaryAccelerator"];
   }
   return [_cell doubleValueForSelectedSegment];
}

-(BOOL)isSelectedForSegment:(NSInteger)segment {
   return [_cell isSelectedForSegment:segment];
}

-(void)setSegmentCount:(NSInteger)count {
   [_cell setSegmentCount:count];
}

-(void)setSegmentStyle:(NSSegmentStyle)value {
   [_cell setSegmentStyle:value];
   [self setNeedsDisplay:YES];
}

-(void)setTrackingMode:(NSSegmentSwitchTracking)trackingMode {
   [_cell setTrackingMode:trackingMode];
   [self setNeedsDisplay:YES];
}

-(void)setTag:(NSInteger)tag forSegment:(NSInteger)segment {
   [_cell setTag:tag forSegment:segment];
}

-(void)setImage:(NSImage *)image forSegment:(NSInteger)segment {
   [_cell setImage:image forSegment:segment];
   [self setNeedsDisplay:YES];
}

-(void)setEnabled:(BOOL)enabled forSegment:(NSInteger)segment {
   [_cell setEnabled:enabled forSegment:segment];
   [self setNeedsDisplay:YES];
}

-(void)setLabel:(NSString *)label forSegment:(NSInteger)segment {
   [_cell setLabel:label forSegment:segment];
   [self setNeedsDisplay:YES];
}

-(void)setMenu:(NSMenu *)menu forSegment:(NSInteger)segment {
   [_cell setMenu:menu forSegment:segment];
}

-(void)setToolTip:(NSString *)string forSegment:(NSInteger)segment {
   [_cell setToolTip:string forSegment:segment];
}

-(void)setWidth:(CGFloat)width forSegment:(NSInteger)segment {
   [_cell setWidth:width forSegment:segment];
   [self setNeedsDisplay:YES];
}

-(void)setImageScaling:(NSImageScaling)value forSegment:(NSInteger)segment {
   [_cell setImageScaling:value forSegment:segment];
   [self setNeedsDisplay:YES];
}

-(BOOL)selectSegmentWithTag:(NSInteger)tag {
   BOOL result=[_cell selectSegmentWithTag:tag];

   [self setNeedsDisplay:YES];

   return result;
}

-(void)setSelected:(BOOL)flag forSegment:(NSInteger)segment {
   [_cell setSelected:flag forSegment:segment];
   [self setNeedsDisplay:YES];
}

-(void)setSelectedSegment:(NSInteger)segment {
   [_cell setSelectedSegment:segment];
   [self setNeedsDisplay:YES];
}

-(void)performClick:(id)sender {
   (void)sender;
   if ([self window] == nil) {
      [super performClick:nil];
      return;
   }
   NSInteger count = [_cell segmentCount];
   if (count <= 0)
      return;
   [[self retain] autorelease];
   [[_cell retain] autorelease];
   NSInteger seg = [self selectedSegment];
   if (seg < 0 || seg >= count)
      seg = 0;
   NSRect b = [self bounds];
   CGFloat segW = b.size.width / (CGFloat)count;
   NSPoint local = NSMakePoint(((CGFloat)seg + 0.5) * segW, b.size.height * 0.5);
   NSPoint winPt = [self convertPoint:local toView:nil];
   NSInteger winNum = [[self window] windowNumber];
   NSEvent *down = [NSEvent mouseEventWithType:NSLeftMouseDown
                                      location:winPt
                                 modifierFlags:0
                                     timestamp:0
                                  windowNumber:winNum
                                       context:nil
                                   eventNumber:0
                                    clickCount:1
                                      pressure:1.0f];
   NSEvent *up = [NSEvent mouseEventWithType:NSLeftMouseUp
                                    location:winPt
                               modifierFlags:0
                                   timestamp:0
                                windowNumber:winNum
                                     context:nil
                                 eventNumber:1
                                  clickCount:1
                                    pressure:0.0f];
   [NSApp postEvent:up atStart:YES];
   [self mouseDown:down];
}

-(void)mouseDown:(NSEvent *)event {
   if (![self isEnabled])
      return;
   [[self retain] autorelease];
   [[_cell retain] autorelease];
   [_cell trackMouse:event inRect:[self bounds] ofView:self untilMouseUp:[[_cell class] prefersTrackingUntilMouseUp]];
}

-(void)drawRect:(NSRect)rect {
   [super drawRect:rect];
   [_cell _wasDrawnWithFrame:rect inView:self];
}

@end

@implementation NSSegmentedControl (Bindings)
-(id)_cell
{
   return _cell;
}

-(id)_selectedLabel
{
   return [_cell labelForSegment:[_cell selectedSegment]];
}

-(void)_setSelectedLabel:(id)label
{
   int idx=[[_cell valueForKeyPath:@"segments.label"] indexOfObject:label];
   [_cell setSelectedSegment:idx];
	[self setNeedsDisplay:YES];
}

+(NSSet*)keyPathsForValuesAffectingSelectedLabel
{
   return [NSSet setWithObject:@"cell.selectedSegment"];
}

// selectedTag is implemented by NSControl - so no need for a fancy bindings version
-(NSInteger)selectedTag
{
	NSInteger selectedSegment = [_cell selectedSegment];
	NSInteger tag = 0;
	if (selectedSegment != -1) {
		tag = [_cell tagForSegment: selectedSegment];
	}
   return tag;
}

-(void)_setSelectedTag:(NSInteger)tag
{
   [_cell selectSegmentWithTag:tag];
	[self setNeedsDisplay:YES];
}

+(NSSet*)keyPathsForValuesAffectingSelectedTag {
   return [NSSet setWithObject:@"cell.selectedSegment"];
}

-(NSInteger)_selectedIndex
{
   return [_cell selectedSegment];
}

-(void)_setSelectedIndex:(NSInteger)idx
{
   [_cell setSelectedSegment:idx];
	[self setNeedsDisplay:YES];
}

+(NSSet*)keyPathsForValuesAffectingSelectedIndex {
   return [NSSet setWithObject:@"cell.selectedSegment"];
}
@end
