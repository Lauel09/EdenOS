/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2009 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <AppKit/NSAlert.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSRaise.h>
#import <Foundation/NSDictionary.h>
#import <AppKit/NSStringDrawer.h>
#import <AppKit/NSButton.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSPanel.h>
#import <AppKit/NSWindow-Private.h>
#import <AppKit/NSImageView.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSGradient.h>
#import <AppKit/NSGraphicsContext.h>
#import <CoreUI/HarmonyTheme.h>
#include <float.h>

@interface _EdenAlertPanel : NSPanel
@end

@implementation _EdenAlertPanel
-(BOOL)canBecomeKeyWindow { return YES; }
-(BOOL)canBecomeMainWindow { return NO; }
@end

@interface _EdenAlertContentView : NSView
@end

@implementation _EdenAlertContentView

-(BOOL)isOpaque {
   return NO;
}

-(void)drawRect:(NSRect)dirtyRect {
   (void)dirtyRect;
   NSRect bounds = [self bounds];
   if (NSIsEmptyRect(bounds))
      return;

   BOOL isClassic = ((CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily] == CUIHarmonyThemeFamilyClassic);
   NSAppearance *app = [NSAppearance currentDrawingAppearance];
   if (app == nil)
      app = [NSApp effectiveAppearance];
   BOOL isDark = (app != nil && ([app _harmonyAppearanceCode] == CUIHarmonyAppearanceDark ||
                                 [app _harmonyAppearanceCode] == CUIHarmonyAppearanceHighContrastDark));

   CGFloat radius = isClassic ? 6.0 : 12.0;
   NSRect outerRect = NSInsetRect(bounds, 0.5, 0.5);
   NSRect innerRect = NSInsetRect(bounds, 1.5, 1.5);
   NSBezierPath *outerPath = [NSBezierPath bezierPathWithRoundedRect:outerRect
                                                             xRadius:radius
                                                             yRadius:radius];
   NSBezierPath *innerPath = [NSBezierPath bezierPathWithRoundedRect:innerRect
                                                             xRadius:MAX(1.0, radius - 1.0)
                                                             yRadius:MAX(1.0, radius - 1.0)];

   if (isClassic) {
      /* Pure achromatic Mavericks brushed metallic grey (zero blue tint) */
      NSColor *topColor = isDark
          ? [NSColor colorWithCalibratedWhite:0.400 alpha:1.0]  /* #666666 */
          : [NSColor colorWithCalibratedWhite:0.918 alpha:1.0]; /* #EAEAEA */
      NSColor *botColor = isDark
          ? [NSColor colorWithCalibratedWhite:0.282 alpha:1.0]  /* #484848 */
          : [NSColor colorWithCalibratedWhite:0.776 alpha:1.0]; /* #C6C6C6 */
      NSGradient *grad = [[[NSGradient alloc] initWithStartingColor:topColor endingColor:botColor] autorelease];
      [grad drawInBezierPath:outerPath angle:270.0];

      /* Crisp metallic inner bevel highlight */
      NSColor *innerHighlight = isDark
          ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.42]
          : [NSColor colorWithCalibratedWhite:1.0 alpha:0.80];
      [innerHighlight setStroke];
      [innerPath setLineWidth:1.0];
      [innerPath stroke];

      /* Defined metallic outer border */
      NSColor *outerBorder = isDark
          ? [NSColor colorWithCalibratedWhite:0.149 alpha:1.0]  /* #262626 */
          : [NSColor colorWithCalibratedWhite:0.416 alpha:1.0]; /* #6A6A6A */
      [outerBorder setStroke];
      [outerPath setLineWidth:1.25];
      [outerPath stroke];
   } else {
      NSColor *bgColor = isDark
          ? [NSColor colorWithCalibratedRed:0.157 green:0.165 blue:0.176 alpha:1.0]  /* #282A2D */
          : [NSColor colorWithCalibratedRed:0.965 green:0.961 blue:0.945 alpha:1.0]; /* #F6F5F1 */
      [bgColor setFill];
      [outerPath fill];

      /* Subtle crisp inner highlight rim */
      NSColor *innerRim = isDark
          ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.22]
          : [NSColor colorWithCalibratedWhite:1.0 alpha:0.78];
      [innerRim setStroke];
      [innerPath setLineWidth:1.0];
      [innerPath stroke];

      /* Clear, well-defined Modern outer border */
      NSColor *outerBorder = isDark
          ? [NSColor colorWithCalibratedWhite:0.0 alpha:0.72]
          : [NSColor colorWithCalibratedWhite:0.0 alpha:0.24];
      [outerBorder setStroke];
      [outerPath setLineWidth:1.0];
      [outerPath stroke];
   }
}

@end

@implementation NSAlert

/*
 NSWarningAlertStyle - app icon
 NSInformationalAlertStyle - app icon
 NSCriticalAlertStyle - large yellow /!\ triangle w/ small app icon
 */

-(id)init {
   _style=NSWarningAlertStyle;
   _icon=[[NSImage imageNamed:@"NSAlertPanelExclamation"] retain];
   _messageText=[NSLocalizedStringFromTableInBundle(@"Alert", nil, [NSBundle bundleForClass: [NSAlert class]], @"Default message text for NSAlert") copy];
   _informativeText=@"";
   _accessoryView=nil;
   _showsHelp=NO;
   _showsSuppressionButton=NO;
   _helpAnchor=nil;
   _buttons=[NSMutableArray new];
   _window=[[_EdenAlertPanel alloc] initWithContentRect:NSMakeRect(0,0,10,10) styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:NO];
   [_window setReleasedWhenClosed:NO];
   [_window setOpaque:NO];
   [_window setBackgroundColor:[NSColor clearColor]];
   [_window setHasShadow:YES];
   _EdenAlertContentView *alertContent = [[[_EdenAlertContentView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)] autorelease];
   [alertContent setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
   [_window setContentView:alertContent];
   _suppressionButton=[[NSButton alloc] init];
   [_suppressionButton setButtonType:NSSwitchButton];
   [_suppressionButton setTitle:NSLocalizedStringFromTableInBundle(@"Do not show this message again", nil, [NSBundle bundleForClass: [NSAlert class]], @"Default NSAlert supression button title")];
   _needsLayout=YES;
   return self;
}

-(void)dealloc {
   [_icon release];
   [_messageText release];
   [_informativeText release];
   [_accessoryView release];
   [_helpAnchor release];
   [_buttons release];
   [_suppressionButton release];
   [_window release];
   [super dealloc];
}

+(NSAlert *)alertWithError:(NSError *)error {
   NSArray  *titles=[error localizedRecoveryOptions];

   NSAlert *result=[[[self alloc] init] autorelease];

   [result setMessageText:[error localizedDescription]];
   [result setInformativeText:[error localizedRecoverySuggestion]];
   int i,count=[titles count];
   for(i=0;i<count;i++)
    [result addButtonWithTitle:[titles objectAtIndex:i]];

   return result;
}

+(NSAlert *)alertWithMessageText:(NSString *)messageText defaultButton:(NSString *)defaultTitle alternateButton:(NSString *)alternateTitle otherButton:(NSString *)otherTitle informativeTextWithFormat:(NSString *)format,... {
   va_list          arguments;
   NSString        *informativeText;

   va_start(arguments,format);

   informativeText=[[[NSString alloc] initWithFormat:format arguments:arguments] autorelease];

   NSAlert *result=[[[self alloc] init] autorelease];

   [result setMessageText:messageText];
   [result setInformativeText:informativeText];
   if(defaultTitle==nil)
    defaultTitle=NSLocalizedStringFromTableInBundle(@"OK", nil, [NSBundle bundleForClass: [NSAlert class]], @"Default button title for NSAlert");
   [result addButtonWithTitle:defaultTitle];
   if(alternateTitle!=nil)
    [result addButtonWithTitle:alternateTitle];
   if(otherTitle!=nil)
    [result addButtonWithTitle:otherTitle];

   return result;
}


-(id)delegate {
   return _delegate;
}

-(NSAlertStyle)alertStyle {
   return _style;
}

-(NSImage *)icon {
   return _icon;
}

-(NSString *)messageText {
   return _messageText;
}

-(NSString *)informativeText {
   return _informativeText;
}

-(NSView *)accessoryView {
   return _accessoryView;
}

-(BOOL)showsHelp {
   return _showsHelp;
}

-(BOOL)showsSuppressionButton {
   return _showsSuppressionButton;
}

-(NSString *)helpAnchor {
   return _helpAnchor;
}

-(NSArray *)buttons {
   return _buttons;
}

-(NSButton *)suppressionButton {
   return _suppressionButton;
}

-(id)window {
   return _window;
}

-(void)setDelegate:delegate {
   _delegate=delegate;
}

-(void)setAlertStyle:(NSAlertStyle)style {
   _style=style;
   if (_icon == nil ||
       [[_icon name] isEqualToString:@"NSAlertPanelExclamation"] ||
       [[_icon name] isEqualToString:@"NSAlertPanelCritical"]) {
      NSString *iconName = (style == NSCriticalAlertStyle)
          ? @"NSAlertPanelCritical" : @"NSAlertPanelExclamation";
      NSImage *defaultIcon = [[NSImage imageNamed:iconName] retain];
      [_icon release];
      _icon = defaultIcon;
   }
   _needsLayout=YES;
}

-(void)setIcon:(NSImage *)icon {
   icon=[icon copy];
   [_icon release];
   _icon=icon;
   _needsLayout=YES;
}

-(void)setMessageText:(NSString *)string {
   string=[string copy];
   [_messageText release];
   _messageText=string;
   _needsLayout=YES;
}

-(void)setInformativeText:(NSString *)string {
   string=[string copy];
   [_informativeText release];
   _informativeText=string;
   _needsLayout=YES;
}

-(void)setAccessoryView:(NSView *)value {
   value=[value retain];

   [_accessoryView removeFromSuperview];
   [_accessoryView release];
   _accessoryView=value;

   // We must add it as a subview here such that a makeFirstResponder: immediately after
   // works properly by setting up the field editor
   [[_window contentView] addSubview:_accessoryView];

   _needsLayout=YES;
}

-(void)setShowsHelp:(BOOL)flag {
   _showsHelp=flag;
   _needsLayout=YES;
}

-(void)setShowsSuppressionButton:(BOOL)value {
   _showsSuppressionButton=value;
   _needsLayout=YES;
}

-(void)setHelpAnchor:(NSString *)anchor {
   anchor=[anchor copy];
   [_helpAnchor release];
   _helpAnchor=anchor;
   _needsLayout=YES;
}

-(NSButton *)addButtonWithTitle:(NSString *)title {
   NSButton *result=[[NSButton alloc] init];
   [result setTitle:title];
   [result setTarget:self];
   [result setAction:@selector(_alertButton:)];
   [result setTag:NSAlertFirstButtonReturn+[_buttons count]];
   [_buttons addObject:result];
   _needsLayout=YES;
   return result;
}

static CGFloat _edenAlertTextHeight(NSString *text, NSDictionary *attrs, CGFloat width) {
   if (text == nil || [text length] == 0)
      return 0.0;
   NSStringDrawer *drawer = [NSStringDrawer sharedStringDrawer];
   NSSize size = [drawer sizeOfString:text withAttributes:attrs
                                inSize:NSMakeSize(width, 10000.0)];
   return MAX(16.0, ceil(size.height));
}

-(void)layout {
#define BOTTOM_MARGIN 16.0
#define TOP_MARGIN 20.0
#define LEFT_MARGIN 20.0
#define RIGHT_MARGIN 20.0
#define CONTENT_GAP 16.0
#define TEXT_GAP 10.0
#define BUTTON_HEIGHT 28.0
#define BUTTON_GAP 8.0
#define BUTTON_STACK_GAP 6.0
#define ICON_SIZE 64.0

   BOOL sheet = [self _isRunningAsSheet];
   NSSize accessorySize = (_accessoryView != nil) ? [_accessoryView frame].size : NSZeroSize;
   NSUInteger count = [_buttons count];
   NSMutableArray *buttonWidths = [NSMutableArray arrayWithCapacity:count];
   CGFloat maxButtonWidth = 0.0;
   for (NSUInteger i = 0; i < count; i++) {
      NSButton *button = [_buttons objectAtIndex:i];
      [button setBezelStyle:NSRoundedBezelStyle];
      [button setControlSize:NSControlSizeLarge];
      [button sizeToFit];
      CGFloat buttonWidth = [button frame].size.width;
      if (buttonWidth < 1.0)
         buttonWidth = 37.0;
      [buttonWidths addObject:[NSNumber numberWithDouble:buttonWidth]];
      if (buttonWidth > maxButtonWidth)
         maxButtonWidth = buttonWidth;
   }
   CGFloat width = MAX(260.0, accessorySize.width + 32.0);
   width = MAX(width, maxButtonWidth + 32.0);
   CGFloat textWidth = width - LEFT_MARGIN - RIGHT_MARGIN;
   CGFloat stackWidth = width - 32.0;

   NSMutableParagraphStyle *center = [[NSMutableParagraphStyle alloc] init];
   [center setAlignment:NSCenterTextAlignment];
   [center setLineBreakMode:NSLineBreakByWordWrapping];
   NSDictionary *titleAttrs = [NSDictionary dictionaryWithObjectsAndKeys:
       [NSFont boldSystemFontOfSize:13.0], NSFontAttributeName,
       [NSColor controlTextColor], NSForegroundColorAttributeName,
       center, NSParagraphStyleAttributeName, nil];
   NSDictionary *infoAttrs = [NSDictionary dictionaryWithObjectsAndKeys:
       [NSFont systemFontOfSize:13.0], NSFontAttributeName,
       [NSColor controlTextColor], NSForegroundColorAttributeName,
       center, NSParagraphStyleAttributeName, nil];

   NSString *titleText = _messageText ?: @"";
   NSString *infoText = (_informativeText != nil && [_informativeText length] > 0)
       ? _informativeText : nil;
   CGFloat titleHeight = _edenAlertTextHeight(titleText, titleAttrs, textWidth);
   CGFloat infoHeight = _edenAlertTextHeight(infoText, infoAttrs, textWidth);

   BOOL stackTwo = NO;
   CGFloat buttonsHeight = BUTTON_HEIGHT;
   if (count > 1) {
      if (count == 2) {
         CGFloat halfWidth = (stackWidth - BUTTON_GAP) * 0.5;
         CGFloat w0 = [[buttonWidths objectAtIndex:0] doubleValue];
         CGFloat w1 = [[buttonWidths objectAtIndex:1] doubleValue];
         stackTwo = (w0 > halfWidth || w1 > halfWidth);
         buttonsHeight = stackTwo ? (2.0 * BUTTON_HEIGHT + BUTTON_STACK_GAP) : BUTTON_HEIGHT;
      } else {
         buttonsHeight = (CGFloat)count * BUTTON_HEIGHT +
                         (CGFloat)(count - 1) * BUTTON_STACK_GAP;
      }
   }

   CGFloat y = BOTTOM_MARGIN + buttonsHeight;
   BOOL hasSuppression = (_showsSuppressionButton && _suppressionButton != nil);
   CGFloat suppressionY = 0.0;
   if (hasSuppression) {
      y += CONTENT_GAP;
      suppressionY = y;
      y += 16.0;
   }
   CGFloat accessoryY = 0.0;
   BOOL hasAccessory = (_accessoryView != nil);
   if (hasAccessory) {
      y += CONTENT_GAP;
      accessoryY = y;
      y += accessorySize.height;
   }
   CGFloat infoY = 0.0;
   if (infoHeight > 0.0) {
      y += CONTENT_GAP;
      infoY = y;
      y += infoHeight;
   }
   CGFloat titleY = 0.0;
   if (titleHeight > 0.0) {
      if (infoHeight > 0.0)
         y += TEXT_GAP;
      titleY = y;
      y += titleHeight;
   }
   BOOL hasIcon = (!sheet && _icon != nil);
   CGFloat iconY = 0.0;
   if (hasIcon) {
      y += CONTENT_GAP;
      iconY = y;
      y += ICON_SIZE;
   }
   CGFloat height = y + TOP_MARGIN;

   NSView *content = [_window contentView];
   NSArray *oldSubviews = [NSArray arrayWithArray:[content subviews]];
   for (NSView *sub in oldSubviews) {
      if ([sub tag] == 0xE0A1)
         [sub removeFromSuperview];
   }

   if (hasIcon) {
      CGFloat iconX = floor((width - ICON_SIZE) * 0.5);
      NSImageView *imageView = [[[NSImageView alloc] initWithFrame:
          NSMakeRect(iconX, iconY, ICON_SIZE, ICON_SIZE)] autorelease];
      [imageView setImage:_icon];
      [imageView setImageScaling:NSImageScaleProportionallyUpOrDown];
      [imageView setTag:0xE0A1];
      [content addSubview:imageView];
   }

   if (titleHeight > 0.0) {
      NSTextField *label = [[[NSTextField alloc] initWithFrame:
          NSMakeRect(LEFT_MARGIN, titleY, textWidth, titleHeight)] autorelease];
      [label setBezeled:NO];
      [label setDrawsBackground:NO];
      [label setEditable:NO];
      [label setSelectable:NO];
      [label setAttributedStringValue:
          [[[NSAttributedString alloc] initWithString:titleText attributes:titleAttrs] autorelease]];
      [label setTag:0xE0A1];
      [content addSubview:label];
   }

   if (infoHeight > 0.0) {
      NSTextField *label = [[[NSTextField alloc] initWithFrame:
          NSMakeRect(LEFT_MARGIN, infoY, textWidth, infoHeight)] autorelease];
      [label setBezeled:NO];
      [label setDrawsBackground:NO];
      [label setEditable:NO];
      [label setSelectable:NO];
      [label setAttributedStringValue:
          [[[NSAttributedString alloc] initWithString:infoText attributes:infoAttrs] autorelease]];
      [label setTag:0xE0A1];
      [content addSubview:label];
   }

   if (hasAccessory) {
      [_accessoryView setFrame:NSMakeRect(floor((width - accessorySize.width) * 0.5),
                                          accessoryY, accessorySize.width,
                                          accessorySize.height)];
   }

   if (hasSuppression) {
      [_suppressionButton setButtonType:NSSwitchButton];
      [_suppressionButton sizeToFit];
      CGFloat suppressionWidth = ceil([_suppressionButton frame].size.width);
      CGFloat maxSuppressionWidth = width - 43.0;
      if (suppressionWidth > maxSuppressionWidth)
         suppressionWidth = maxSuppressionWidth;
      if (suppressionWidth < 1.0)
         suppressionWidth = maxSuppressionWidth;
      [_suppressionButton setFrame:NSMakeRect(22.0, suppressionY, suppressionWidth, 16.0)];
      [_suppressionButton setTag:0xE0A1];
      if (![[_suppressionButton superview] isEqual:content])
         [content addSubview:_suppressionButton];
   }

   if (count == 1) {
      NSButton *button = [_buttons objectAtIndex:0];
      [button setFrame:NSMakeRect(16.0, BOTTOM_MARGIN, stackWidth, BUTTON_HEIGHT)];
      if (![[button superview] isEqual:content])
         [content addSubview:button];
   } else if (count == 2) {
      NSButton *first = [_buttons objectAtIndex:0];
      NSButton *second = [_buttons objectAtIndex:1];
      BOOL firstCancel = [[[first title] lowercaseString] isEqualToString:@"cancel"];
      BOOL secondCancel = [[[second title] lowercaseString] isEqualToString:@"cancel"];
      NSButton *cancelButton = firstCancel ? first : (secondCancel ? second : nil);
      NSButton *otherButton = (cancelButton == first) ? second : first;
      if (stackTwo) {
         NSButton *topButton = cancelButton ? otherButton : first;
         NSButton *bottomButton = cancelButton ? cancelButton : second;
         [topButton setFrame:NSMakeRect(16.0, BOTTOM_MARGIN + BUTTON_HEIGHT + BUTTON_STACK_GAP,
                                        stackWidth, BUTTON_HEIGHT)];
         [bottomButton setFrame:NSMakeRect(16.0, BOTTOM_MARGIN, stackWidth, BUTTON_HEIGHT)];
         if (![[topButton superview] isEqual:content])
            [content addSubview:topButton];
         if (![[bottomButton superview] isEqual:content])
            [content addSubview:bottomButton];
      } else {
         CGFloat buttonWidth = (stackWidth - BUTTON_GAP) * 0.5;
         NSButton *leftButton = cancelButton ? cancelButton : second;
         NSButton *rightButton = cancelButton ? otherButton : first;
         [leftButton setFrame:NSMakeRect(16.0, BOTTOM_MARGIN, buttonWidth, BUTTON_HEIGHT)];
         [rightButton setFrame:NSMakeRect(16.0 + buttonWidth + BUTTON_GAP, BOTTOM_MARGIN,
                                          buttonWidth, BUTTON_HEIGHT)];
         if (![[leftButton superview] isEqual:content])
            [content addSubview:leftButton];
         if (![[rightButton superview] isEqual:content])
            [content addSubview:rightButton];
      }
   } else if (count > 2) {
      NSMutableArray *ordered = [NSMutableArray arrayWithCapacity:count];
      NSMutableArray *cancelButtons = [NSMutableArray array];
      for (NSUInteger i = 0; i < count; i++) {
         NSButton *button = [_buttons objectAtIndex:i];
         if ([[[button title] lowercaseString] isEqualToString:@"cancel"])
            [cancelButtons addObject:button];
         else
            [ordered addObject:button];
      }
      [ordered addObjectsFromArray:cancelButtons];
      for (NSUInteger i = 0; i < [ordered count]; i++) {
         NSButton *button = [ordered objectAtIndex:i];
         CGFloat buttonY = BOTTOM_MARGIN + buttonsHeight - BUTTON_HEIGHT -
                           (CGFloat)i * (BUTTON_HEIGHT + BUTTON_STACK_GAP);
         [button setFrame:NSMakeRect(16.0, buttonY, stackWidth, BUTTON_HEIGHT)];
         if (![[button superview] isEqual:content])
            [content addSubview:button];
      }
   }

   if (_showsHelp) {
      NSButton *helpButton = [[NSButton alloc] initWithFrame:
          NSMakeRect(width - 40.0, height - 40.0, 28.0, 28.0)];
      [helpButton setBezelStyle:NSHelpButtonBezelStyle];
      [helpButton setTitle:@""];
      [helpButton setTarget:self];
      [helpButton setAction:@selector(_alertHelp:)];
      [helpButton setTag:0xE0A1];
      [content addSubview:helpButton];
      [helpButton release];
   }

   for (NSUInteger i = 0; i < count; i++) {
      NSButton *button = [_buttons objectAtIndex:i];
      NSString *title = [[button title] lowercaseString];
      if (i == 0 && [[button keyEquivalent] length] == 0)
         [button setKeyEquivalent:@"\r"];
      else if (i > 0 && [[button keyEquivalent] length] == 0 &&
               [title isEqualToString:@"cancel"])
         [button setKeyEquivalent:@"\x1b"];
   }

   [_window setStyleMask:NSBorderlessWindowMask];
   [_window setMinSize:NSZeroSize];
   [_window setMaxSize:NSMakeSize(FLT_MAX, FLT_MAX)];
   [_window setFrame:NSMakeRect(0.0, 0.0, width, height) display:NO];
   [content setFrame:NSMakeRect(0.0, 0.0, width, height)];
   [_window setMinSize:NSMakeSize(width, height)];
   [_window setMaxSize:NSMakeSize(width, height)];
   [center release];
   _needsLayout = NO;
}

-(void)layoutIfNeeded {
// This isn't an optimization per se, it is to prevent relayout after a manual layout
   if(_needsLayout){
    if([_buttons count]==0){
     [self addButtonWithTitle:NSLocalizedStringFromTableInBundle(@"OK", nil, [NSBundle bundleForClass: [NSAlert class]], @"Default button title for NSAlert")];
    }

    [self layout];
   }
}

/* Gate driver (W10-panel-qmp.py) clicks this; logged once the window is
 * where it will stay (after -center / sheet attach), never from -layout,
 * which runs before the modal loop repositions the window. */
-(void)_logGeometry {
  if([_buttons count]==0)
   return;
  NSRect ok=[[_buttons objectAtIndex:0] frame];
  NSPoint p=[[_window contentView] convertPoint:NSMakePoint(NSMidX(ok),NSMidY(ok)) toView:nil];
  NSSize disp=[[NSScreen mainScreen] frame].size;

  p=[_window convertBaseToScreen:p];
  NSLog(@"W10PANEL kind=alert ok=%d,%d",(int)p.x,(int)(disp.height-p.y));
}

-(void)sheetDidEnd:(NSWindow *)sheet returnCode:(int)returnCode contextInfo:(void *)contextInfo {
   typedef void (*alertDidEnd)(id,SEL,NSAlert *,int,void *);
   if (_sheetDidEnd) {
    alertDidEnd endFunction=(alertDidEnd)[_sheetDelegate methodForSelector:_sheetDidEnd];

    endFunction(_sheetDelegate,_sheetDidEnd,self,returnCode,contextInfo);
   }
   [self release];
}

-(BOOL)_isRunningAsSheet {
   if ([_window isSheet])
      return YES;
   NSArray *wins = [NSApp windows];
   NSUInteger count = [wins count];
   for (NSUInteger i = 0; i < count; i++) {
      NSWindow *w = [wins objectAtIndex:i];
      if ([w attachedSheet] == _window)
         return YES;
   }
   return NO;
}

-(void)_completionSheetDidEnd:(NSWindow *)sheet returnCode:(NSInteger)returnCode contextInfo:(void *)contextInfo {
   (void)sheet;
   void (^handler)(NSModalResponse) = (void (^)(NSModalResponse))contextInfo;
   @try {
      if (handler != nil) {
         handler(returnCode);
      }
   } @finally {
      if (handler != nil) {
         [handler release];
      }
      [self release];
   }
}

-(void)beginSheetModalForWindow:(NSWindow *)window modalDelegate:delegate didEndSelector:(SEL)selector contextInfo:(void *)info {
   [_window setStyleMask:NSDocModalWindowMask];
   [self layoutIfNeeded];
   [_window setDefaultButtonCell:[[_buttons objectAtIndex:0] cell]];
   _sheetDelegate=delegate;
   _sheetDidEnd=selector;

   [self retain];
   [NSApp beginSheet:_window modalForWindow:window modalDelegate:self didEndSelector:@selector(sheetDidEnd:returnCode:contextInfo:) contextInfo:info];
   [self _logGeometry];
}

-(void)beginSheetModalForWindow:(NSWindow *)sheetWindow completionHandler:(void (^)(NSModalResponse returnCode))handler {
   void (^copiedHandler)(NSModalResponse) = (handler != nil) ? [handler copy] : nil;
   if (sheetWindow == nil) {
      NSModalResponse rc = [self runModal];
      @try {
         if (copiedHandler != nil) {
            copiedHandler(rc);
         }
      } @finally {
         [copiedHandler release];
      }
      return;
   }
   [_window setStyleMask:NSDocModalWindowMask];
   [self layoutIfNeeded];
   if ([_buttons count] > 0) {
      [_window setDefaultButtonCell:[[_buttons objectAtIndex:0] cell]];
   }
   _sheetDelegate = nil;
   _sheetDidEnd = NULL;

   [self retain];
   [NSApp beginSheet:_window modalForWindow:sheetWindow modalDelegate:self didEndSelector:@selector(_completionSheetDidEnd:returnCode:contextInfo:) contextInfo:(void *)copiedHandler];
   [self _logGeometry];
}

-(NSInteger)runModal {
   [_window setLevel: NSModalPanelWindowLevel];
   [_window setStyleMask:NSTitledWindowMask];
   [self layoutIfNeeded];
   [_window setDefaultButtonCell:[[_buttons objectAtIndex:0] cell]];
   [_window center];
   [self _logGeometry];
   return [NSApp runModalForWindow:_window];
}

-(void)_alertHelp:(id)sender {
   (void)sender;
   if ([_delegate respondsToSelector:@selector(alertShowHelp:)])
      [_delegate alertShowHelp:self];
}

-(void)_alertButton:sender {
   NSInteger tag = [sender tag];
   [[self retain] autorelease];
   if ([self _isRunningAsSheet]) {
      [NSApp endSheet:_window returnCode:(int)tag];
   } else {
      [NSApp stopModalWithCode:(int)tag];
      [_window close];
   }
}

@end
