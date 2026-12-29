/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSTextFieldCell.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSControl.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsStyle.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSStringDrawer.h>
#import <Foundation/NSKeyedArchiver.h>
#import <objc/runtime.h>
#import <AppKit/NSObject+BindingSupport.h>
#import <AppKit/NSRaise.h>


static const char kEdenCellUsesSingleLineModeKey = 0;

@implementation NSCell (EdenModernSingleLineMode)

-(BOOL)usesSingleLineMode {
   NSNumber *value = objc_getAssociatedObject(self, &kEdenCellUsesSingleLineModeKey);
   return value != nil ? [value boolValue] : NO;
}

-(void)setUsesSingleLineMode:(BOOL)flag {
   objc_setAssociatedObject(self, &kEdenCellUsesSingleLineModeKey,
      [NSNumber numberWithBool:flag], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

@end

@implementation NSControl (EdenModernControlProperties)

-(NSLineBreakMode)lineBreakMode {
   return [[self cell] lineBreakMode];
}

-(void)setLineBreakMode:(NSLineBreakMode)mode {
   [[self cell] setLineBreakMode:mode];
   [self setNeedsDisplay:YES];
}

-(BOOL)isHighlighted {
   return [[self cell] isHighlighted];
}

-(void)setHighlighted:(BOOL)flag {
   [[self cell] setHighlighted:flag];
   [self setNeedsDisplay:YES];
}

-(id)representedObject {
   return [[self cell] representedObject];
}

-(void)setRepresentedObject:(id)object {
   [[self cell] setRepresentedObject:object];
}

-(BOOL)usesSingleLineMode {
   return [[self cell] usesSingleLineMode];
}

-(void)setUsesSingleLineMode:(BOOL)flag {
   [[self cell] setUsesSingleLineMode:flag];
   [self setNeedsDisplay:YES];
}

@end

@implementation NSTextField (EdenModernTextFieldFactories)

+ (instancetype)labelWithString:(NSString *)stringValue {
   NSTextField *field = [[[self alloc] initWithFrame:NSMakeRect(0.0, 0.0, 0.0, 0.0)] autorelease];
   [field setStringValue:(stringValue != nil ? stringValue : @"")];
   [field setEditable:NO];
   [field setSelectable:NO];
   [field setBordered:NO];
   [field setBezeled:NO];
   [field setDrawsBackground:NO];
   [field sizeToFit];
   return field;
}

+ (instancetype)wrappingLabelWithString:(NSString *)stringValue {
   NSTextField *field = [self labelWithString:stringValue];
   [field setLineBreakMode:NSLineBreakByWordWrapping];
   [field setUsesSingleLineMode:NO];
   [[field cell] setWraps:YES];
   return field;
}

+ (instancetype)textFieldWithString:(NSString *)stringValue {
   NSTextField *field = [[[self alloc] initWithFrame:NSMakeRect(0.0, 0.0, 0.0, 0.0)] autorelease];
   [field setStringValue:(stringValue != nil ? stringValue : @"")];
   [field setEditable:YES];
   [field setSelectable:YES];
   [field setBezeled:YES];
   [field setDrawsBackground:YES];
   [field sizeToFit];
   return field;
}

- (void)setBezelStyle:(NSTextFieldBezelStyle)style {
   [[self cell] setBezelStyle:style];
   [self setNeedsDisplay:YES];
}

- (NSString *)placeholderString {
   return [[self cell] placeholderString];
}

- (void)setPlaceholderString:(NSString *)string {
   [[self cell] setPlaceholderString:string];
   [self setNeedsDisplay:YES];
}

- (NSAttributedString *)placeholderAttributedString {
   return [[self cell] placeholderAttributedString];
}

- (void)setPlaceholderAttributedString:(NSAttributedString *)string {
   [[self cell] setPlaceholderAttributedString:string];
   [self setNeedsDisplay:YES];
}

static char kTextFieldMaximumNumberOfLinesKey;

- (NSInteger)maximumNumberOfLines {
   NSNumber *val = objc_getAssociatedObject(self, &kTextFieldMaximumNumberOfLinesKey);
   return val != nil ? [val integerValue] : 0;
}

- (void)setMaximumNumberOfLines:(NSInteger)lines {
   objc_setAssociatedObject(self, &kTextFieldMaximumNumberOfLinesKey,
                            [NSNumber numberWithInteger:lines],
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if (lines == 1) {
      [self setUsesSingleLineMode:YES];
   } else if (lines == 0 || lines > 1) {
      [self setUsesSingleLineMode:NO];
   }
   [self setNeedsDisplay:YES];
}

@end

@implementation NSTextFieldCell

-(void)encodeWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
}

-initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];

   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;

    _drawsBackground=[keyed decodeBoolForKey:@"NSDrawsBackground"];
    _backgroundColor=[[keyed decodeObjectForKey:@"NSBackgroundColor"] retain];
    _textColor=[[keyed decodeObjectForKey:@"NSTextColor"] retain];
    _bezelStyle=[keyed decodeIntegerForKey:@"NSTextBezelStyle"];
    _placeholder=[[keyed decodeObjectForKey:@"NSPlaceholderString"] retain];
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class],[coder class]];
   }

   return self;
}

-initTextCell:(NSString *)string {
  [super initTextCell:string];
  // default for _isBezeled=NO;
  return self;
}

// Override NSCell behavior of creating an image/null type cell
-init {
   return [self initTextCell:@""];
}

-(void)dealloc {
   [_backgroundColor release];
   [_textColor release];
   [super dealloc];
}

-copyWithZone:(NSZone *)zone {
    NSTextFieldCell *cell = [super copyWithZone:zone];

    cell->_backgroundColor=[_backgroundColor copy];
    cell->_textColor=[_textColor copy];

    return cell;
}

-(NSCellType)type {
   return NSTextCellType;
}

-(NSColor *)backgroundColor {
   return _backgroundColor;
}

-(NSColor *)textColor {
   return _textColor;
}

-(BOOL)drawsBackground {
   return _drawsBackground;
}

-(NSTextFieldBezelStyle)bezelStyle {
   return _bezelStyle;
}

-(NSString *)placeholderString {
   if([_placeholder isKindOfClass:[NSString class]])
    return _placeholder;

   return nil;
}

-(NSAttributedString *)placeholderAttributedString {
   if([_placeholder isKindOfClass:[NSAttributedString class]])
    return _placeholder;

   return nil;
}

-(void)setBackgroundColor:(NSColor *)color {
   color=[color retain];
   [_backgroundColor release];
   _backgroundColor=color;
}

-(void)setTextColor:(NSColor *)color {
   color=[color retain];
   [_textColor release];
   _textColor=color;
}

-(void)setDrawsBackground:(BOOL)flag {
   _drawsBackground=flag;
}

-(void)setBezelStyle:(NSTextFieldBezelStyle)value {
   _bezelStyle=value;
}

-(void)setPlaceholderString:(NSString *)value {
   value=[value copy];
   [_placeholder release];
   _placeholder=value;
}

-(void)setPlaceholderAttributedString:(NSAttributedString *)value {
   value=[value copy];
   [_placeholder release];
   _placeholder=value;
}

// titleRectForBounds is not used for generating the value rect in a text field
-(NSRect)_valueRectForBounds:(NSRect)rect {
   if([self isBezeled]){

    switch([self bezelStyle]){
     default:
     case NSTextFieldSquareBezel:
      rect=NSInsetRect(rect,7,3);
      break;

     case NSTextFieldRoundedBezel:;
      CGFloat insetX=MAX(10.0, rect.size.height * 0.45);
      rect=NSInsetRect(rect,insetX,3);
      break;
    }
   }
   else if([self isBordered])
    rect=NSInsetRect(rect,5,2);
   else
    rect=NSInsetRect(rect,2,0);

   return rect;
}

-(NSRect)titleRectForBounds:(NSRect)rect {
   return [self _valueRectForBounds:rect];
}

-(NSRect)drawingRectForBounds:(NSRect)rect {
   return [self _valueRectForBounds:rect];
}

-(NSAttributedString *)attributedStringValue {
   if([_objectValue isKindOfClass:[NSAttributedString class]]){
    if(_textColor==nil)
     return _objectValue;
    else {
     NSMutableAttributedString *result=[[_objectValue mutableCopy] autorelease];

     [result addAttribute:NSForegroundColorAttributeName value:_textColor range:NSMakeRange(0,[result length])];

     return result;
    }
   }
   else {
    NSMutableDictionary *attributes=[NSMutableDictionary dictionary];
    NSMutableParagraphStyle *paraStyle=[[[NSParagraphStyle defaultParagraphStyle] mutableCopy] autorelease];
    NSFont              *font=[self font];

    if(font!=nil)
     [attributes setObject:font forKey:NSFontAttributeName];

    if([self isEnabled]){
     NSColor *fg = (_textColor != nil) ? _textColor : [NSColor labelColor];
     [attributes setObject:fg forKey:NSForegroundColorAttributeName];
    }
    else {
     [attributes setObject:[NSColor disabledControlTextColor]
                     forKey:NSForegroundColorAttributeName];
    }

#if 0
    if([self drawsBackground]/* && ![self isBezeled]*/){
     NSColor *color=(_backgroundColor==nil)?[NSColor controlColor]:_backgroundColor;
     [attributes setObject:color
                    forKey:NSBackgroundColorAttributeName];
    }
#endif

    [paraStyle setLineBreakMode:_lineBreakMode];
    [paraStyle setAlignment:_textAlignment];
    [attributes setObject:paraStyle forKey:NSParagraphStyleAttributeName];

    return [[[NSAttributedString alloc] initWithString:[self stringValue] attributes:attributes] autorelease];
   }
}

-(NSSize)cellSize
{
    NSAttributedString *attributed = [self attributedStringValue];
    NSSize size = [attributed size];

    if([self isBezeled])
    {
        CGFloat height;
        if([attributed length] == 0) {
            switch([self controlSize]) {
             case NSSmallControlSize:
              height = 22.0;
              break;
             case NSMiniControlSize:
              height = 20.0;
              break;
             default:
              height = 24.0;
              break;
            }
        } else {
            height = ceil(size.height) + 8.0;
        }
        CGFloat width = floor(size.width);
        if ([attributed length] == 0)
            width = 0.0;
        else if ([[self font] pointSize] < 9.5)
            width = ceil(size.width);
        return NSMakeSize(width + 12.0, height);
    }
    else if([self isBordered])
    {
        size.width += 4;
        size.height += 4;
    }
    else
    {
        size.width += 4;
    }
    return size;
}

-(NSText *)setUpFieldEditorAttributes:(NSText *)editor {
   editor = [super setUpFieldEditorAttributes:editor];
   NSColor *bg = (_backgroundColor != nil) ? _backgroundColor : [NSColor textBackgroundColor];
   NSColor *fg = (_textColor != nil) ? _textColor : [NSColor labelColor];
   [editor setDrawsBackground:([self drawsBackground] || [self isBezeled])];
   [editor setBackgroundColor:bg];
   [editor setTextColor:fg];
   if ([editor respondsToSelector:@selector(setInsertionPointColor:)])
      [(id)editor setInsertionPointColor:[NSColor controlAccentColor]];
   return editor;
}

-(NSRect)_editorRectForBounds:(NSRect)frame {
   NSRect r = [self titleRectForBounds:frame];
   if ([self isBezeled] || [self isBordered]) {
      CGFloat lineH = ceil([[self font] pointSize] * 1.28);
      if (lineH > 0.0 && lineH < r.size.height) {
         CGFloat pad = floor((r.size.height - lineH) * 0.5);
         r.origin.y += pad;
         r.size.height -= pad;
      }
   }
   return r;
}

-(void)editWithFrame:(NSRect)frame inView:(NSView *)view editor:(NSText *)editor delegate:(id)delegate event:(NSEvent *)event {
   frame=[self _editorRectForBounds:frame];
   [super editWithFrame:frame inView:view editor:editor delegate:delegate event:event];
}

-(void)selectWithFrame:(NSRect)frame inView:(NSView *)view editor:(NSText *)editor delegate:(id)delegate start:(NSInteger)location length:(NSInteger)length {
   frame=[self _editorRectForBounds:frame];
   [super selectWithFrame:frame inView:view editor:editor delegate:delegate start:location length:length];
}

static BOOL _edenTextFieldAppearanceIsDark(void) {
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

-(void)drawInteriorWithFrame:(NSRect)frame inView:(NSView *)control {
   NSRect titleRect=[self titleRectForBounds:frame];

   NSAttributedString *drawValue=[self attributedStringValue];

   if([drawValue length]==0 && [_placeholder length]>0){
    if([_placeholder isKindOfClass:[NSAttributedString class]])
      drawValue=_placeholder;
    else if([_placeholder isKindOfClass:[NSString class]]){
     NSMutableAttributedString *placeString=[[drawValue mutableCopy] autorelease];
     [[placeString mutableString] setString:_placeholder];
     [placeString addAttribute:NSForegroundColorAttributeName value:[NSColor placeholderTextColor] range:NSMakeRange(0,[placeString length])];
     drawValue=placeString;
    }
   }
   if (([self isBezeled] || [self isBordered]) && [drawValue length] > 0) {
    NSSize textSize = [drawValue size];
    if (textSize.height > 0 && textSize.height < titleRect.size.height) {
     titleRect.origin.y += floor((titleRect.size.height - textSize.height) * 0.5);
     titleRect.size.height = textSize.height;
    }
   }
   [drawValue _clipAndDrawInRect:titleRect truncatingTail: _lineBreakMode > NSLineBreakByClipping];
}

-(BOOL)_isFocusedInView:(NSView *)control {
   if ([self showsFirstResponder])
    return YES;
   if (control == nil)
    return NO;
   NSWindow *win = [control window];
   if (win == nil)
    return NO;
   id fr = [win firstResponder];
   if (fr == control)
    return YES;
   if ([fr isKindOfClass:[NSView class]] && [(NSView *)fr isDescendantOf:control])
    return YES;
   return NO;
}

-(void)drawWithFrame:(NSRect)frame inView:(NSView *)control {
   _controlView=control;

   BOOL bezeled = [self isBezeled];
   BOOL bordered = [self isBordered];
   BOOL dark = _edenTextFieldAppearanceIsDark();

   if (bezeled || bordered) {
    NSHarmonyControlTheme ct;
    [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];
    BOOL roundedPill = (bezeled && [self bezelStyle] == NSTextFieldRoundedBezel);
    NSRect fieldRect = NSInsetRect(frame, 1.5, 1.5);
    CGFloat radius = roundedPill ? (fieldRect.size.height * 0.5)
                                 : (ct.buttonClassic ? ct.controlCornerRadius : 5.0);
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:fieldRect xRadius:radius yRadius:radius];

    NSColor *bg = nil;
    if ([self drawsBackground] || bezeled) {
     bg = (_backgroundColor != nil) ? _backgroundColor : [NSColor textBackgroundColor];
    }
    if (bg != nil) {
     [bg setFill];
     [path fill];
    }

    if (ct.buttonClassic) {
     [[NSColor colorWithSRGBRed:ct.buttonBorder[0] green:ct.buttonBorder[1]
                           blue:ct.buttonBorder[2] alpha:ct.buttonBorder[3]] setStroke];
     [path setLineWidth:1.0];
     [path stroke];
    } else {
     NSColor *border = dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.18]
                            : [NSColor colorWithCalibratedWhite:0.0 alpha:0.18];
     [border setStroke];
     [path setLineWidth:0.75];
     [path stroke];
    }

    if ([self _isFocusedInView:control] && [self isEnabled]) {
     if (ct.buttonClassic) {
      NSBezierPath *outerHalo = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(fieldRect, -1.5, -1.5)
                                                                xRadius:radius + 1.5 yRadius:radius + 1.5];
      [outerHalo setLineWidth:3.5];
      [[NSColor colorWithSRGBRed:ct.focusGlowOuter[0] green:ct.focusGlowOuter[1]
                            blue:ct.focusGlowOuter[2] alpha:ct.focusGlowOuter[3]] setStroke];
      [outerHalo stroke];

      [path setLineWidth:1.25];
      [[NSColor colorWithSRGBRed:ct.focusGlowInner[0] green:ct.focusGlowInner[1]
                            blue:ct.focusGlowInner[2] alpha:ct.focusGlowInner[3]] setStroke];
      [path stroke];
     } else {
      NSBezierPath *outerRing = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(fieldRect, -0.75, -0.75) xRadius:radius + 0.75 yRadius:radius + 0.75];
      [outerRing setLineWidth:3.0];
      [[[NSColor controlAccentColor] colorWithAlphaComponent:0.32] setStroke];
      [outerRing stroke];

      [path setLineWidth:1.0];
      [[[NSColor controlAccentColor] colorWithAlphaComponent:0.85] setStroke];
      [path stroke];
     }
    }
   } else if ([self drawsBackground]) {
    NSColor *color = (_backgroundColor == nil) ? [NSColor controlBackgroundColor] : _backgroundColor;
    [color setFill];
    NSRectFill(frame);
   }

   [self drawInteriorWithFrame:frame inView:control];
}

@end

@implementation NSTextFieldCell (Bindings)

- (CGFloat) _fontSize {
    return [_font pointSize];
}
- (void) _setFontSize:(CGFloat)fontSize {
    NSString *fontName = [_font fontName];
    [self setFont:[NSFont fontWithName:fontName
                                  size:fontSize]];
}
- (NSString*) _fontFamilyName {
    return [_font familyName];
}
- (void) _setFontFamilyName:(NSString*)familyName {
    if (!familyName) {
        return;
    }

    NSLog(@"_setFontFamilyName: %@", familyName);

    CGFloat currentSize = [_font pointSize];
    [self setFont:[NSFont fontWithName:familyName
                                   size:currentSize]];
}

-(id)_replacementKeyPathForBinding:(id)binding {
    if([binding isEqual:@"value"])
        return @"stringValue";
    return [super _replacementKeyPathForBinding:binding];
}

@end
