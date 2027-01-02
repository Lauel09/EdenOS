/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <sys/param.h>
#import <AppKit/NSGraphicsStyle.h>
#import <AppKit/NSInterfacePartAttributedString.h>
#import <AppKit/NSInterfacePartDisabledAttributedString.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <ApplicationServices/ApplicationServices.h>
#import "NSInterfaceGraphics.h"

@interface NSView (EdenGraphicsStylePrivate)
- (Margins)menuItemTextMargins;
@end

static void _edenFillLinearGradientInPath(NSBezierPath *path, NSRect r,
                                          const CGFloat top[4], const CGFloat bot[4],
                                          BOOL flipped) {
    CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
    if (!ctx) return;
    CGContextSaveGState(ctx);
    [path addClip];
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[8] = {
        top[0], top[1], top[2], top[3],
        bot[0], bot[1], bot[2], bot[3]
    };
    CGFloat locs[2] = { 0.0, 1.0 };
    CGGradientRef grad = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
    CGPoint p0 = flipped ? CGPointMake(NSMidX(r), NSMinY(r)) : CGPointMake(NSMidX(r), NSMaxY(r));
    CGPoint p1 = flipped ? CGPointMake(NSMidX(r), NSMaxY(r)) : CGPointMake(NSMidX(r), NSMinY(r));
    CGContextDrawLinearGradient(ctx, grad, p0, p1, 0);
    CGGradientRelease(grad);
    CGColorSpaceRelease(cs);
    CGContextRestoreGState(ctx);
}

static BOOL _edenStyleIsDark(void) {
    Class cls = NSClassFromString(@"NSAppearance");
    if (cls != Nil) {
        id app = nil;
        if ([cls respondsToSelector:@selector(currentDrawingAppearance)])
            app = [cls performSelector:@selector(currentDrawingAppearance)];
        if (app == nil && [cls respondsToSelector:@selector(currentAppearance)])
            app = [cls performSelector:@selector(currentAppearance)];
        if (app != nil && [app respondsToSelector:@selector(name)]) {
            NSString *name = [app performSelector:@selector(name)];
            if (name != nil && [name rangeOfString:@"Dark"].location != NSNotFound)
                return YES;
        }
    }
    return NO;
}

static void _edenDrawSoftContactShadow(NSRect rect, CGFloat radius, BOOL dark, BOOL flipped) {
    CGFloat dy = flipped ? 1.0 : -1.0;
    NSRect s1 = NSOffsetRect(rect, 0.0, dy);
    NSBezierPath *p1 = [NSBezierPath bezierPathWithRoundedRect:s1 xRadius:radius yRadius:radius];
    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:dark ? 0.34 : 0.14] setFill];
    [p1 fill];

    NSRect s2 = NSInsetRect(NSOffsetRect(rect, 0.0, dy * 1.5), -0.5, -0.5);
    NSBezierPath *p2 = [NSBezierPath bezierPathWithRoundedRect:s2 xRadius:radius + 0.5 yRadius:radius + 0.5];
    [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:dark ? 0.16 : 0.06] setFill];
    [p2 fill];
}

static void _edenDrawTopSpecularHighlight(NSRect rect, CGFloat radius, CGFloat alpha, BOOL flipped) {
    if (rect.size.width < 6.0 || rect.size.height < 4.0)
        return;
    NSRect inner = NSInsetRect(rect, 0.75, 0.75);
    CGFloat r = MAX(0.5, radius - 0.75);
    CGFloat xInset = MIN(r * 0.7, inner.size.width * 0.25);
    NSRect rim = NSMakeRect(inner.origin.x + xInset,
                            flipped ? inner.origin.y : (NSMaxY(inner) - 1.0),
                            MAX(0.0, inner.size.width - xInset * 2.0),
                            1.0);
    if (rim.size.width <= 0.0)
        return;
    [[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:alpha] setFill];
    NSRectFillUsingOperation(rim, NSCompositeSourceOver);
}

@implementation NSGraphicsStyle

static NSFont *sMenuFont = nil;

+ (void)initialize
{
	if (sMenuFont == nil)
	{
		sMenuFont = [[NSFont menuFontOfSize:14.0] retain];
	}
}

- (NSDictionary *)_menuTextAttributesEnabled:(BOOL)enabled selected:(BOOL)selected
{
	NSColor *fg;
	if (!enabled)
		fg = [NSColor disabledControlTextColor];
	else if (selected)
		fg = [NSColor selectedMenuItemTextColor];
	else
		fg = [NSColor menuItemTextColor];
	return [NSDictionary dictionaryWithObjectsAndKeys:
		sMenuFont, NSFontAttributeName,
		fg, NSForegroundColorAttributeName,
		nil];
}

-(id)initWithView:(NSView *)view {
   _view=[view retain];
   return self;
}

-(void)dealloc {
   [_view release];
   [super dealloc];
}

@end

@implementation NSGraphicsStyle (NSMenu)


#define TITLE_TOP_MARGIN 2
#define TITLE_BOTTOM_MARGIN 2
#define BRANCH_ARROW_LEFT_MARGIN 2
#define BRANCH_ARROW_RIGHT_MARGIN 2

-(NSInterfacePartAttributedString *)branchArrow
{
	static NSInterfacePartAttributedString *sBranchArrow = nil;

	if (sBranchArrow == nil)
		sBranchArrow = [[NSInterfacePartAttributedString alloc] initWithFACharacter:0xF054];
	return sBranchArrow;
}

- (NSInterfacePartAttributedString *)checkMark
{
	static NSInterfacePartAttributedString *sCheckMark = nil;
	
	if (sCheckMark == nil)
		sCheckMark = [[NSInterfacePartAttributedString alloc] initWithFACharacter:0xF00C];
	return sCheckMark;
}

-(NSSize)menuItemSeparatorSize {
	return NSMakeSize(0,9);
}

-(Margins)menuItemBranchArrowMargins {
	Margins result = [self menuItemTextMargins];
	
	result.left = BRANCH_ARROW_LEFT_MARGIN;
	result.right = BRANCH_ARROW_RIGHT_MARGIN;
	
	return result;
}

-(NSSize)menuItemBranchArrowSize {
   return NSMakeSize(5,22);
}

-(NSSize)menuItemCheckMarkSize {
	NSSize result = [[self checkMark] size];
	
	return result;
}

-(Margins)menuItemGutterMargins {
	Margins result;
	
	result.left = 0;
	result.right = 0;
	result.top = TITLE_TOP_MARGIN;
	result.bottom = TITLE_BOTTOM_MARGIN;

	return result;
}

-(NSSize)menuItemGutterSize {
	NSSize result = NSZeroSize;
	Margins margins = [self menuItemGutterMargins];
	
	result = [self menuItemCheckMarkSize];
	
	result.height += (margins.top + margins.bottom);
	result.width += (margins.left + margins.right);
	
	return result;
}

-(Margins)menuItemTextMargins {
    return [_view menuItemTextMargins];
}

-(NSSize)menuItemTextSize:(NSString *)title {
	NSSize result = NSZeroSize;
	Margins margins = [self menuItemTextMargins];
	
	result = [title sizeWithAttributes:[self _menuTextAttributesEnabled:YES selected:NO]];
	
	result.height += (margins.top + margins.bottom);
	result.width += (margins.left + margins.right);
	
	return result;
}

-(NSSize)menuItemAttributedTextSize:(NSAttributedString *)title {
	NSSize result = NSZeroSize;
	Margins margins = [self menuItemTextMargins];
	
	result = [title size];
	
	result.height += (margins.top + margins.bottom);
	result.width += (margins.left + margins.right);
	
	return result;
}

-(float)menuBarHeight
{
    return (float)[NSAppearance _harmonyMenuBarHeight];
}

-(float)menuItemGutterGap
{
	return 10.0;
}

-(void)drawMenuSeparatorInRect:(NSRect)rect 
{
	CGFloat y = floor(NSMidY(rect)) + 0.5;
	[[NSColor separatorColor] setFill];
	NSRectFillUsingOperation(NSMakeRect(rect.origin.x + 10.0, y, MAX(0.0, rect.size.width - 20.0), 1.0), NSCompositeSourceOver);
}

-(void)drawMenuGutterInRect:(NSRect)rect
{
	// Nothing to do.
	if(rect.size.width<=0.0 || rect.size.height<=0.0)
		return;
	BOOL dark=_edenStyleIsDark();
	NSColor *line=dark
		?[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.10]
		:[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.08];
	[line setFill];
	NSRectFillUsingOperation(NSMakeRect(NSMaxX(rect)-1.0,NSMinY(rect),1.0,rect.size.height),NSCompositeSourceOver);
}

-(void)drawMenuItemText:(NSString *)string inRect:(NSRect)rect enabled:(BOOL)enabled selected:(BOOL)selected
{
    rect.size.width = ceilf(rect.size.width);
    
	Margins margins=[self menuItemTextMargins];
	
	rect.origin.x += margins.left;
	rect.origin.y += margins.top;
	rect.size.width -= (margins.left + margins.right);
	rect.size.height -= (margins.top + margins.bottom);
	
	[string drawInRect:rect withAttributes:[self _menuTextAttributesEnabled:enabled selected:selected]];
}

-(void)drawAttributedMenuItemText:(NSAttributedString *)string inRect:(NSRect)rect enabled:(BOOL)enabled selected:(BOOL)selected
{
    rect.size.width = ceilf(rect.size.width);

	NSMutableAttributedString* mutableString = [[string mutableCopy] autorelease];
	
	Margins margins=[self menuItemTextMargins];
	
	rect.origin.x += margins.left;
	rect.origin.y += margins.top;
	rect.size.width -= (margins.left + margins.right);
	rect.size.height -= (margins.top + margins.bottom);
	
	NSRange range = NSMakeRange(0, [string length]);
	
	if (enabled)
	{
		if (selected) {
			[mutableString addAttribute:NSForegroundColorAttributeName value:[NSColor selectedMenuItemTextColor] range:range];
		} else {
			[mutableString addAttribute:NSForegroundColorAttributeName value:[NSColor menuItemTextColor] range:range];
		}
		[mutableString drawInRect:rect];
	}
	else
	{
		[mutableString addAttribute:NSForegroundColorAttributeName value:[NSColor disabledControlTextColor] range:range];
		[mutableString drawInRect:rect];
	}
}

-(void)drawMenuCheckmarkInRect:(NSRect)rect enabled:(BOOL)enabled selected:(BOOL)selected {
	NSColor                         *color;
	NSInterfacePartAttributedString *checkMark;
	Margins                         margins=[self menuItemTextMargins];
	
	if (enabled)
		color = selected ? [NSColor selectedMenuItemTextColor] : [NSColor menuItemTextColor];
	else
		color = [NSColor disabledControlTextColor];
	
	checkMark = [[[NSInterfacePartAttributedString alloc] initWithCharacter:0xF00C
																  fontName:@"Font Awesome 5 Free-Solid"
																 pointSize:10
																	 color:color] autorelease];
	rect.origin.x += margins.left;
	rect.origin.y += margins.top;

	[checkMark drawAtPoint:rect.origin];
}


-(void)drawMenuBranchArrowInRect:(NSRect)rect enabled:(BOOL)enabled selected:(BOOL)selected {
	CGContextRef context = [[NSGraphicsContext currentContext] graphicsPort];
	NSColor      *color;
	Margins      margins=[self menuItemBranchArrowMargins];
	NSRect       themeRect = rect;
	
	if (enabled)
		color = selected ? [NSColor selectedMenuItemTextColor] : [NSColor menuItemTextColor];
	else
		color = [NSColor disabledControlTextColor];
	
	[color set];
	
	themeRect.origin.x += margins.left;
	themeRect.origin.y += margins.top;
	themeRect.size.width -= (margins.left + margins.right);
	themeRect.size.height -= (margins.top + margins.bottom);
	
	CGContextBeginPath(context);
	CGContextMoveToPoint(context,NSMinX(themeRect),NSMaxY(themeRect));
	CGContextAddLineToPoint(context,NSMaxX(themeRect),NSMidY(themeRect));
	CGContextAddLineToPoint(context,NSMinX(themeRect),NSMinY(themeRect));
	CGContextClosePath(context);
	CGContextFillPath(context);
}

-(void)drawMenuSelectionInRect:(NSRect)rect enabled:(BOOL)enabled
{
	if (enabled)
	{
		NSRect pill = NSInsetRect(rect, 5.0, 1.0);
		NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:5.0 yRadius:5.0];
		[[NSColor selectedContentBackgroundColor] setFill];
		[path fill];
	}
}

-(void)drawMenuWindowBackgroundInRect:(NSRect)rect {
    [[NSColor menuBackgroundColor] setFill];
	NSRectFill(rect);
	[[NSColor separatorColor] setStroke];
	NSFrameRect(rect);
}

-(void)drawMenuBarItemBorderInRect:(NSRect)rect hover:(BOOL)hovering selected:(BOOL)selected
{
	if (selected || hovering)
	{
		NSRect pill = NSInsetRect(rect, 2.0, 2.0);
		NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:4.0 yRadius:4.0];
		[[NSColor selectedContentBackgroundColor] setFill];
		[path fill];
	}
}

-(void)drawMenuBarBackgroundInRect:(NSRect)rect {
	[[NSColor mainMenuBarColor] setFill];
	NSRectFill(rect);
}

@end

@implementation NSGraphicsStyle (NSButton)

-(void)drawUnborderedButtonInRect:(NSRect)rect defaulted:(BOOL)defaulted {
   if(defaulted){
    BOOL dark = _edenStyleIsDark();
    NSRect pill = NSInsetRect(rect, 1.0, 1.0);
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:6.0 yRadius:6.0];
    [[NSColor colorWithSRGBRed:dark ? 1.0 : 0.0 green:dark ? 1.0 : 0.0 blue:dark ? 1.0 : 0.0 alpha:dark ? 0.10 : 0.06] setFill];
    [path fill];
   }
}

-(void)drawPushButtonNormalInRect:(NSRect)rect defaulted:(BOOL)defaulted {
   BOOL dark = _edenStyleIsDark();
   BOOL flipped = (_view != nil) ? [_view isFlipped] : NO;
   NSRect r = NSInsetRect(rect, 1.0, 1.5);
   r.origin.x = floor(r.origin.x) + 0.5;
   r.origin.y = floor(r.origin.y) + 0.5;
   r.size.width = floor(r.size.width);
   r.size.height = floor(r.size.height);
   if (r.size.width <= 2.0 || r.size.height <= 2.0)
      return;

   NSHarmonyControlTheme ct;
   [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];
   if (ct.buttonClassic) {
      CGFloat radius = MIN(ct.controlCornerRadius, r.size.height * 0.28);
      NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
      if (defaulted) {
         _edenFillLinearGradientInPath(path, r, ct.buttonAccentTop, ct.buttonAccentBottom, flipped);
         _edenDrawTopSpecularHighlight(r, radius, 0.35, flipped);
         [[NSColor colorWithSRGBRed:ct.buttonAccentBorder[0] green:ct.buttonAccentBorder[1]
                               blue:ct.buttonAccentBorder[2] alpha:ct.buttonAccentBorder[3]] setStroke];
      } else {
         _edenFillLinearGradientInPath(path, r, ct.buttonTop, ct.buttonBottom, flipped);
         _edenDrawTopSpecularHighlight(r, radius, dark ? 0.14 : 0.65, flipped);
         [[NSColor colorWithSRGBRed:ct.buttonBorder[0] green:ct.buttonBorder[1]
                               blue:ct.buttonBorder[2] alpha:ct.buttonBorder[3]] setStroke];
      }
      [path setLineWidth:1.0];
      [path stroke];
      return;
   }

   CGFloat radius = MIN(6.0, r.size.height * 0.28);
   _edenDrawSoftContactShadow(r, radius, dark, flipped);

   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
   if (defaulted) {
      [[NSColor controlAccentColor] setFill];
      [path fill];
      _edenDrawTopSpecularHighlight(r, radius, dark ? 0.15 : 0.18, flipped);
      [[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:dark ? 0.25 : 0.14] setStroke];
      [path setLineWidth:0.75];
      [path stroke];
   } else {
      [[NSColor controlColor] setFill];
      [path fill];
      _edenDrawTopSpecularHighlight(r, radius, dark ? 0.08 : 0.50, flipped);
      NSColor *border = dark
          ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.15]
          : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.16];
      [border setStroke];
      [path setLineWidth:0.75];
      [path stroke];
   }
}

-(void)drawPushButtonPressedInRect:(NSRect)rect {
   BOOL dark = _edenStyleIsDark();
   BOOL flipped = (_view != nil) ? [_view isFlipped] : NO;
   NSRect r = NSInsetRect(rect, 1.0, 1.5);
   r.origin.x = floor(r.origin.x) + 0.5;
   r.origin.y = floor(r.origin.y) + 0.5;
   r.size.width = floor(r.size.width);
   r.size.height = floor(r.size.height);
   if (r.size.width <= 2.0 || r.size.height <= 2.0)
      return;

   NSHarmonyControlTheme ct;
   [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];
   if (ct.buttonClassic) {
      CGFloat radius = MIN(ct.controlCornerRadius, r.size.height * 0.28);
      NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
      _edenFillLinearGradientInPath(path, r, ct.buttonPressedTop, ct.buttonPressedBottom, flipped);
      [[NSColor colorWithSRGBRed:ct.buttonBorder[0] green:ct.buttonBorder[1]
                            blue:ct.buttonBorder[2] alpha:ct.buttonBorder[3]] setStroke];
      [path setLineWidth:1.0];
      [path stroke];
      return;
   }

   CGFloat radius = MIN(6.0, r.size.height * 0.28);
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
   [[NSColor controlColor] setFill];
   [path fill];

   NSColor *tint = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.10]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.08];
   [tint setFill];
   [path fill];

   NSColor *border = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.20]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.22];
   [border setStroke];
   [path setLineWidth:0.75];
   [path stroke];
}

-(void)drawPushButtonHighlightedInRect:(NSRect)rect {
   BOOL dark = _edenStyleIsDark();
   BOOL flipped = (_view != nil) ? [_view isFlipped] : NO;
   NSRect r = NSInsetRect(rect, 1.0, 1.5);
   r.origin.x = floor(r.origin.x) + 0.5;
   r.origin.y = floor(r.origin.y) + 0.5;
   r.size.width = floor(r.size.width);
   r.size.height = floor(r.size.height);
   if (r.size.width <= 2.0 || r.size.height <= 2.0)
      return;

   NSHarmonyControlTheme ct;
   [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];
   if (ct.buttonClassic) {
      CGFloat radius = MIN(ct.controlCornerRadius, r.size.height * 0.28);
      NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
      _edenFillLinearGradientInPath(path, r, ct.buttonPressedTop, ct.buttonPressedBottom, flipped);
      [[NSColor colorWithSRGBRed:ct.buttonBorder[0] green:ct.buttonBorder[1]
                            blue:ct.buttonBorder[2] alpha:ct.buttonBorder[3]] setStroke];
      [path setLineWidth:1.0];
      [path stroke];
      return;
   }

   CGFloat radius = MIN(6.0, r.size.height * 0.28);
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
   [[NSColor controlColor] setFill];
   [path fill];

   NSColor *tint = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.07]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.05];
   [tint setFill];
   [path fill];

   NSColor *border = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.18]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.18];
   [border setStroke];
   [path setLineWidth:0.75];
   [path stroke];
}

-(NSSize)sizeOfButtonImage:(NSImage *)image enabled:(BOOL)enabled mixed:(BOOL)mixed {
   return [image size];
}

-(void)drawButtonImage:(NSImage *)image inRect:(NSRect)rect enabled:(BOOL)enabled mixed:(BOOL)mixed {
   float fraction=enabled?1.0:0.5;
   
   [image drawInRect:rect fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:fraction];
}

@end

@implementation NSGraphicsStyle (NSBrowser)

-(void)drawBrowserTitleBackgroundInRect:(NSRect)rect {
   [[NSColor windowBackgroundColor] setFill];
   NSRectFill(rect);
   [[NSColor separatorColor] setFill];
   NSRectFillUsingOperation(NSMakeRect(rect.origin.x, rect.origin.y, rect.size.width, 1.0), NSCompositeSourceOver);
}

-(void)drawBrowserHorizontalScrollerWellInRect:(NSRect)rect clipRect:(NSRect)clipRect {
   [[NSColor controlBackgroundColor] setFill];
   NSRectFill(rect);
}

@end

@implementation NSGraphicsStyle (NSColorWell)

-(NSRect)drawColorWellBorderInRect:(NSRect)rect enabled:(BOOL)enabled bordered:(BOOL)bordered active:(BOOL)active {
   if(bordered){
    if(active)
     [self drawPushButtonHighlightedInRect:rect];
    else
     [self drawPushButtonNormalInRect:rect defaulted:NO];
    
    rect=NSInsetRect(rect,4,4);
   }
   
   return NSInsetRect(rect,1,1);
}

@end

@implementation NSGraphicsStyle (NSPopUpButton)

-(void)drawPopUpButtonWindowBackgroundInRect:(NSRect)rect {
	[[NSColor menuBackgroundColor] setFill];
	NSRectFill(rect);
	[[NSColor separatorColor] setStroke];
	NSFrameRect(rect);
}

@end

@implementation NSGraphicsStyle (NSOutlineView)

-(void)drawOutlineViewGridInRect:(NSRect)rect {
   [[NSColor separatorColor] setFill];
   NSRectFillUsingOperation(rect, NSCompositeSourceOver);
}

@end

@implementation NSGraphicsStyle (NSProgressIndicator)

static NSRect _edenProgressTrackRect(NSRect rect) {
   CGFloat trackH = MIN(6.0, MAX(4.0, rect.size.height - 2.0));
   NSRect track = NSMakeRect(
      floor(rect.origin.x) + 0.5,
      floor(rect.origin.y + (rect.size.height - trackH) * 0.5) + 0.5,
      MAX(0.0, floor(rect.size.width) - 1.0),
      floor(trackH)
   );
   return track;
}

-(NSRect)drawProgressIndicatorBackground:(NSRect)rect clipRect:(NSRect)clipRect bezeled:(BOOL)bezeled {
   BOOL dark = _edenStyleIsDark();
   NSRect track = _edenProgressTrackRect(rect);
   if (track.size.width <= 0.0 || track.size.height <= 0.0)
      return track;
   CGFloat r = track.size.height * 0.5;
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:track xRadius:r yRadius:r];
   NSColor *bg = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.14]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.10];
   [bg setFill];
   [path fill];

   NSColor *border = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.10]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.10];
   [border setStroke];
   [path setLineWidth:0.5];
   [path stroke];
   return track;
}

-(void)drawProgressIndicatorChunk:(NSRect)rect {
   CGFloat r = rect.size.height * 0.5;
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:rect xRadius:r yRadius:r];
   [[NSColor controlAccentColor] setFill];
   [path fill];
}

-(void)drawProgressIndicatorIndeterminate:(NSRect)rect clipRect:(NSRect)clipRect bezeled:(BOOL)bezeled animation:(double)animation {
   NSRect track = [self drawProgressIndicatorBackground:rect clipRect:clipRect bezeled:bezeled];
   if (track.size.width <= 4.0)
      return;
   CGFloat barW = MAX(track.size.height * 2.0, track.size.width * 0.30);
   CGFloat travel = MAX(0.0, track.size.width - barW);
   double t = animation - floor(animation);
   NSRect bar = NSMakeRect(track.origin.x + t * travel, track.origin.y, barW, track.size.height);
   [self drawProgressIndicatorChunk:bar];
}

-(void)drawProgressIndicatorDeterminate:(NSRect)rect clipRect:(NSRect)clipRect bezeled:(BOOL)bezeled value:(double)value {
   NSRect track = [self drawProgressIndicatorBackground:rect clipRect:clipRect bezeled:bezeled];
   if (track.size.width <= 2.0)
      return;
   double clamped = value;
   if (clamped < 0.0) clamped = 0.0;
   if (clamped > 1.0) clamped = 1.0;
   if (clamped <= 0.001)
      return;
   CGFloat fillW = MAX(track.size.height, track.size.width * clamped);
   if (fillW > track.size.width) fillW = track.size.width;
   NSRect fillRect = NSMakeRect(track.origin.x, track.origin.y, fillW, track.size.height);
   [self drawProgressIndicatorChunk:fillRect];
   _edenDrawTopSpecularHighlight(fillRect, fillRect.size.height * 0.5, 0.16, (_view != nil) ? [_view isFlipped] : YES);
}

@end

@implementation NSGraphicsStyle (NSScroller)

-(void)drawScrollerButtonInRect:(NSRect)rect enabled:(BOOL)enabled pressed:(BOOL)pressed vertical:(BOOL)vertical upOrLeft:(BOOL)upOrLeft {
   /* Modern overlay-style scrollers have no arrow buttons */
   if(rect.size.width<=0.0 || rect.size.height<=0.0)
      return;
   BOOL dark=_edenStyleIsDark();
   NSBezierPath *background=[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(rect,0.5,0.5) xRadius:3.0 yRadius:3.0];
   NSColor *fill;
   if(pressed)
      fill=dark
       ?[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.20]
       :[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.16];
   else
      fill=dark
       ?[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.07]
       :[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.05];
   [fill setFill];
   [background fill];
   if(!enabled)
      return;
   CGFloat alpha=pressed?0.9:0.6;
   NSColor *arrowColor=dark
    ?[NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:alpha]
    :[NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:alpha];
   [arrowColor setFill];
   NSRect bounds=NSInsetRect(rect,MAX(3.0,rect.size.width*0.30),MAX(3.0,rect.size.height*0.30));
   NSBezierPath *arrow=[NSBezierPath bezierPath];
   if(vertical){
      if(upOrLeft){
         [arrow moveToPoint:NSMakePoint(NSMidX(bounds),NSMaxY(bounds))];
         [arrow lineToPoint:NSMakePoint(NSMinX(bounds),NSMinY(bounds))];
         [arrow lineToPoint:NSMakePoint(NSMaxX(bounds),NSMinY(bounds))];
      } else {
         [arrow moveToPoint:NSMakePoint(NSMidX(bounds),NSMinY(bounds))];
         [arrow lineToPoint:NSMakePoint(NSMinX(bounds),NSMaxY(bounds))];
         [arrow lineToPoint:NSMakePoint(NSMaxX(bounds),NSMaxY(bounds))];
      }
   } else {
      if(upOrLeft){
         [arrow moveToPoint:NSMakePoint(NSMinX(bounds),NSMidY(bounds))];
         [arrow lineToPoint:NSMakePoint(NSMaxX(bounds),NSMaxY(bounds))];
         [arrow lineToPoint:NSMakePoint(NSMaxX(bounds),NSMinY(bounds))];
      } else {
         [arrow moveToPoint:NSMakePoint(NSMaxX(bounds),NSMidY(bounds))];
         [arrow lineToPoint:NSMakePoint(NSMinX(bounds),NSMaxY(bounds))];
         [arrow lineToPoint:NSMakePoint(NSMinX(bounds),NSMinY(bounds))];
      }
   }
   [arrow closePath];
   [arrow fill];
}

-(void)drawScrollerKnobInRect:(NSRect)rect vertical:(BOOL)vertical highlight:(BOOL)highlight {
   BOOL dark = _edenStyleIsDark();
   NSRect knob = vertical ? NSInsetRect(rect, 2.5, 2.0) : NSInsetRect(rect, 2.0, 2.5);
   if (knob.size.width <= 1.0 || knob.size.height <= 1.0)
      return;
   CGFloat r = MIN(knob.size.width, knob.size.height) * 0.5;
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:knob xRadius:r yRadius:r];
   CGFloat a = highlight ? 0.62 : 0.42;
   NSColor *c = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:a]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:a];
   [c setFill];
   [path fill];
}

-(void)drawScrollerTrackInRect:(NSRect)rect vertical:(BOOL)vertical upOrLeft:(BOOL)upOrLeft {
   BOOL dark = _edenStyleIsDark();
   NSColor *c = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.04]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.03];
   [c setFill];
   NSRectFillUsingOperation(rect, NSCompositeSourceOver);
}

-(void)drawScrollerTrackInRect:(NSRect)rect vertical:(BOOL)vertical {
   [self drawScrollerTrackInRect:rect vertical:vertical upOrLeft:NO];
}

@end

@implementation NSGraphicsStyle (NSSlider)

-(NSSize)sliderKnobSizeForControlSize:(NSControlSize)controlSize {
   switch(controlSize){
    default:
    case NSRegularControlSize:
      return NSMakeSize(20, 20);
    case NSSmallControlSize:
      return NSMakeSize(16, 16);
    case NSMiniControlSize:
      return NSMakeSize(12, 12);
   }
}

-(void)drawSliderKnobInRect:(NSRect)rect vertical:(BOOL)vertical highlighted:(BOOL)highlighted hasTickMarks:(BOOL)hasTickMarks tickMarkPosition:(NSTickMarkPosition)tickMarkPosition {
   BOOL dark = _edenStyleIsDark();
   BOOL flipped = (_view != nil) ? [_view isFlipped] : NO;
   CGFloat d = floor(MIN(rect.size.width, rect.size.height) - 2.0);
   if (d < 8.0) d = MIN(rect.size.width, rect.size.height);
   NSRect circle = NSMakeRect(
      floor(rect.origin.x + (rect.size.width - d) * 0.5) + 0.5,
      floor(rect.origin.y + (rect.size.height - d) * 0.5) + 0.5,
      d, d
   );
   CGFloat r = d * 0.5;

   /* Soft 2-layer contact shadow */
   _edenDrawSoftContactShadow(circle, r, dark, flipped);

   NSBezierPath *path = [NSBezierPath bezierPathWithOvalInRect:circle];
   NSColor *fill = highlighted
       ? [NSColor colorWithSRGBRed:0.93 green:0.93 blue:0.95 alpha:1.0]
       : [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:1.0];
   [fill setFill];
   [path fill];

   NSColor *rim = dark
       ? [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.30]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.16];
   [rim setStroke];
   [path setLineWidth:0.6];
   [path stroke];
}

-(void)drawSliderTrackInRect:(NSRect)rect vertical:(BOOL)vertical hasTickMarks:(BOOL)hasTickMarks {
   [self drawSliderTrackInRect:rect vertical:vertical hasTickMarks:hasTickMarks fraction:0.0];
}

-(void)drawSliderTrackInRect:(NSRect)rect vertical:(BOOL)vertical hasTickMarks:(BOOL)hasTickMarks fraction:(double)fraction {
   BOOL dark = _edenStyleIsDark();
   NSRect groove = rect;
   CGFloat inset = 9.0;

   if (vertical) {
      groove.size.width = 4.0;
      groove.origin.x = floor(rect.origin.x + (rect.size.width - 4.0) * 0.5) + 0.5;
      groove.origin.y = floor(rect.origin.y + inset) + 0.5;
      groove.size.height = MAX(4.0, floor(rect.size.height - inset * 2.0));
   } else {
      groove.size.height = 4.0;
      groove.origin.y = floor(rect.origin.y + (rect.size.height - 4.0) * 0.5) + 0.5;
      groove.origin.x = floor(rect.origin.x + inset) + 0.5;
      groove.size.width = MAX(4.0, floor(rect.size.width - inset * 2.0));
   }

   CGFloat r = 2.0;
   NSBezierPath *trackPath = [NSBezierPath bezierPathWithRoundedRect:groove xRadius:r yRadius:r];
   NSColor *inactiveFill = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.18]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.12];
   [inactiveFill setFill];
   [trackPath fill];

   NSColor *trackBorder = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.10]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.10];
   [trackBorder setStroke];
   [trackPath setLineWidth:0.5];
   [trackPath stroke];

   if (fraction > 0.001) {
      double f = (fraction > 1.0) ? 1.0 : fraction;
      NSRect active = groove;
      if (vertical) {
         active.size.height = MAX(4.0, groove.size.height * f);
      } else {
         active.size.width = MAX(4.0, groove.size.width * f);
      }
      NSBezierPath *activePath = [NSBezierPath bezierPathWithRoundedRect:active xRadius:r yRadius:r];
      [[NSColor controlAccentColor] setFill];
      [activePath fill];
   }
}

-(void)drawSliderTickInRect:(NSRect)rect {
   [[NSColor tertiaryLabelColor] setFill];
   NSRectFillUsingOperation(rect, NSCompositeSourceOver);
}

@end

@implementation NSGraphicsStyle (NSStepper)

-(void)drawStepperButtonInRect:(NSRect)rect clipRect:(NSRect)clipRect enabled:(BOOL)enabled highlighted:(BOOL)highlighted upNotDown:(BOOL)upNotDown {
   unichar         code=upNotDown?0xF0D8:0xF0D7;
   NSInterfacePart *arrow;
     
   if(enabled)
    arrow=[[[NSInterfacePartAttributedString alloc] initWithFACharacter:code] autorelease];
   else
    arrow=[[[NSInterfacePartDisabledAttributedString alloc] initWithFACharacter:code] autorelease];
      
   if(highlighted)
    [self drawPushButtonPressedInRect:rect];
   else
    [self drawPushButtonNormalInRect:rect defaulted:NO];
      
   rect.origin.x += rect.size.width/2;
   rect.origin.x -= [arrow size].width/2;
   rect.origin.y += rect.size.height/2;
   rect.origin.y -= [arrow size].height/2;
   [arrow drawAtPoint:rect.origin];
}

@end

@implementation NSGraphicsStyle (NSTableView)

-(void)drawTableViewHeaderInRect:(NSRect)rect highlighted:(BOOL)highlighted {
   [[NSColor controlBackgroundColor] setFill];
   NSRectFill(rect);
   if (highlighted) {
      BOOL dark = _edenStyleIsDark();
      [[NSColor colorWithSRGBRed:dark ? 1.0 : 0.0 green:dark ? 1.0 : 0.0 blue:dark ? 1.0 : 0.0 alpha:0.06] setFill];
      NSRectFillUsingOperation(rect, NSCompositeSourceOver);
   }
   [[NSColor separatorColor] setFill];
   NSRectFillUsingOperation(NSMakeRect(rect.origin.x, NSMaxY(rect) - 1.0, rect.size.width, 1.0), NSCompositeSourceOver);
   NSRectFillUsingOperation(NSMakeRect(NSMaxX(rect) - 1.0, rect.origin.y + 4.0, 1.0, MAX(0.0, rect.size.height - 8.0)), NSCompositeSourceOver);
}

-(void)drawTableViewCornerInRect:(NSRect)rect {
   [[NSColor controlBackgroundColor] setFill];
   NSRectFill(rect);
   [[NSColor separatorColor] setFill];
   NSRectFillUsingOperation(NSMakeRect(rect.origin.x, NSMaxY(rect) - 1.0, rect.size.width, 1.0), NSCompositeSourceOver);
}

@end

@implementation NSGraphicsStyle (NSBox)

-(void)drawBoxWithLineInRect:(NSRect)rect {
   NSRect r = NSInsetRect(rect, 0.5, 0.5);
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:8.0 yRadius:8.0];
   [[NSColor separatorColor] setStroke];
   [path setLineWidth:1.0];
   [path stroke];
}

-(void)drawBoxWithBezelInRect:(NSRect)rect clipRect:(NSRect)clipRect {
   [self drawBoxWithLineInRect:rect];
}

-(void)drawBoxWithGrooveInRect:(NSRect)rect clipRect:(NSRect)clipRect {
   [self drawBoxWithLineInRect:rect];
}

@end

@implementation NSGraphicsStyle (NSComboBox)

-(void)drawComboBoxButtonInRect:(NSRect)rect enabled:(BOOL)enabled bordered:(BOOL)bordered pressed:(BOOL)pressed {
   NSImage *image=[NSImage imageNamed:@"NSComboBoxCellDown"];
   NSSize   imageSize=[image size];
   NSRect   imageRect;
   
   if(pressed)
    [self drawPushButtonPressedInRect:rect];
   else
    [self drawPushButtonNormalInRect:rect defaulted:NO];
    
   imageRect.origin.x=rect.origin.x+(rect.size.width-imageSize.width)/2;
   imageRect.origin.y=rect.origin.y+(rect.size.height-imageSize.height)/2;
   imageRect.size=imageSize;
   
   [self drawButtonImage:image inRect:imageRect enabled:enabled mixed:NO];
}

@end

@implementation NSGraphicsStyle (NSTabView)

-(void)drawTabInRect:(NSRect)rect clipRect:(NSRect)clipRect color:(NSColor *)color selected:(BOOL)selected {
    NSRect pill = NSInsetRect(rect, 1.5, 1.5);
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:5.0 yRadius:5.0];
    if (selected) {
        [[NSColor controlColor] setFill];
        [path fill];
        [[NSColor separatorColor] setStroke];
        [path setLineWidth:0.75];
        [path stroke];
    }
}

-(void)drawTabPaneInRect:(NSRect)rect {
   NSRect r = NSInsetRect(rect, 0.5, 0.5);
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:8.0 yRadius:8.0];
   [[NSColor controlBackgroundColor] setFill];
   [path fill];
   [[NSColor separatorColor] setStroke];
   [path setLineWidth:0.75];
   [path stroke];
}

-(void)drawTabViewBackgroundInRect:(NSRect)rect {
   // do nothing
   if(rect.size.width<=0.0 || rect.size.height<=0.0)
      return;
   [[NSColor controlBackgroundColor] setFill];
   NSRectFillUsingOperation(rect,NSCompositeSourceOver);
}

@end

@implementation NSGraphicsStyle (NSTextField)

-(void)drawTextFieldBorderInRect:(NSRect)rect bezeledNotLine:(BOOL)bezeledNotLine {
   BOOL dark = _edenStyleIsDark();
   NSRect r = NSInsetRect(rect, 0.5, 0.5);
   r.origin.x = floor(r.origin.x) + 0.5;
   r.origin.y = floor(r.origin.y) + 0.5;
   r.size.width = floor(r.size.width);
   r.size.height = floor(r.size.height);
   if (r.size.width <= 2.0 || r.size.height <= 2.0)
      return;

   CGFloat radius = bezeledNotLine ? 5.0 : 3.0;
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
   [[NSColor textBackgroundColor] setFill];
   [path fill];

   NSColor *border = dark
       ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.18]
       : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.20];
   [border setStroke];
   [path setLineWidth:0.75];
   [path stroke];
}

-(void)drawTextViewInsertionPointInRect:(NSRect)rect color:(NSColor *)color {
   [color setFill];
   NSRectFill(rect);
}

@end

@implementation NSView(NSGraphicsStyle)

-(NSGraphicsStyle *)graphicsStyle {
   return [[[NSGraphicsStyle alloc] initWithView:self] autorelease];
}

@end
