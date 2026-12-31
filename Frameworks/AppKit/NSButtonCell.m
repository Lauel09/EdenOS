/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <objc/runtime.h>
#import <AppKit/NSButtonCell.h>
#import <AppKit/NSAppearance.h>
#import <CoreUI/HarmonyTheme.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSGraphicsStyle.h>
#import <AppKit/NSStringDrawer.h>
#import <AppKit/NSControl.h>
#import <AppKit/NSMatrix.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSButtonImageSource.h>
#import <AppKit/NSComboBoxCell.h>
#import <AppKit/NSPopUpButtonCell.h>
#import <AppKit/NSSound.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSButton.h>

@interface NSCell (EdenUpdateControlView)
- (void)_edenUpdateControlView;
@end

static CGFloat _edenButtonControlDimension(NSControlSize size) {
   switch (size) {
    case NSMiniControlSize:
     return 12.0;
    case NSSmallControlSize:
     return 14.0;
    case NSControlSizeLarge:
     return 18.0;
    case NSRegularControlSize:
    default:
     return 16.0;
   }
}

static CGFloat _edenButtonControlHeight(NSControlSize size) {
   switch (size) {
    case NSMiniControlSize:
     return 16.0;
    case NSSmallControlSize:
     return 20.0;
    case NSControlSizeLarge:
     return 28.0;
    case NSRegularControlSize:
    default:
     return 24.0;
   }
}

static NSSize _edenButtonStyledCellSize(NSBezelStyle style, NSControlSize cs, NSSize titleSize, BOOL hasTitle) {
   CGFloat box = _edenButtonControlHeight(cs);
   CGFloat tw = ceil(titleSize.width);
   switch (style) {
    case NSDisclosureBezelStyle:
     return NSMakeSize(13.0, 13.0);
    case NSShadowlessSquareBezelStyle:
     if (!hasTitle)
        return NSMakeSize(6.0, 6.0);
     return NSMakeSize(tw + 10.0, titleSize.height + 6.0);
    case NSCircularBezelStyle: {
     CGFloat pad = (cs == NSSmallControlSize) ? 6.0 : ((cs == NSMiniControlSize) ? 2.0 : ((cs == NSControlSizeLarge) ? 12.0 : 8.0));
     if (!hasTitle)
        return NSMakeSize(pad, (cs == NSRegularControlSize) ? 22.0 : ((cs == NSControlSizeLarge) ? 26.0 : box));
     return NSMakeSize(tw + pad, titleSize.height + pad);
    }
    case NSTexturedSquareBezelStyle: {
     CGFloat pad = (cs == NSSmallControlSize || cs == NSMiniControlSize) ? 10.0 : 12.0;
     CGFloat height = (cs == NSSmallControlSize) ? 19.0 : ((cs == NSMiniControlSize) ? 16.0 : 25.0);
     if (!hasTitle)
        return NSMakeSize((cs == NSSmallControlSize || cs == NSMiniControlSize) ? 6.0 : 8.0, height);
     return NSMakeSize(tw + pad, height);
    }
    case NSHelpButtonBezelStyle:
     return NSMakeSize(box, box);
    case NSSmallSquareBezelStyle:
     if (!hasTitle)
        return NSMakeSize(2.0, 6.0);
     return NSMakeSize(tw + 6.0, titleSize.height + 6.0);
    case NSTexturedRoundedBezelStyle: {
     CGFloat pad = (cs == NSSmallControlSize) ? 14.0 : ((cs == NSMiniControlSize) ? 12.0 : 16.0);
     CGFloat height = (cs == NSSmallControlSize) ? 19.0 : ((cs == NSMiniControlSize) ? 16.0 : 23.0);
     if (!hasTitle)
        return NSMakeSize((cs == NSSmallControlSize) ? 10.0 : ((cs == NSMiniControlSize) ? 8.0 : 12.0), height);
     return NSMakeSize(tw + pad, height);
    }
    case NSRoundedDisclosureBezelStyle:
     return NSMakeSize(box, box);
    case NSInlineBezelStyle: {
     CGFloat width = hasTitle ? (tw + 6.0) : 18.0;
     return NSMakeSize(width, 18.0);
    }
    case NSRegularSquareBezelStyle:
    case NSThickSquareBezelStyle:
    case NSThickerSquareBezelStyle: {
     CGFloat width = hasTitle ? (tw + box) : box;
     CGFloat height;
     if (!hasTitle) {
      height = (cs == NSSmallControlSize) ? 20.0 : ((cs == NSMiniControlSize) ? 16.0 : ((cs == NSControlSizeLarge) ? 26.0 : 22.0));
     } else {
      height = (cs == NSMiniControlSize) ? 13.0 : box;
     }
     return NSMakeSize(width, height);
    }
    case NSRoundedBezelStyle:
    case NSRoundRectBezelStyle:
    case NSRecessedBezelStyle:
    default: {
     CGFloat width = hasTitle ? (tw + box) : box;
     return NSMakeSize(width, box);
    }
   }
}

@implementation NSButtonCell

// Margin between an image and the Button interior borders
static const float kImageMargin = 2.;

-(void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   [coder encodeObject:_titleOrAttributedTitle forKey:@"NSButtonCell title"];
   [coder encodeObject:_alternateTitle forKey:@"NSButtonCell alternateTitle"];
   [coder encodeInt:_imagePosition forKey:@"NSButtonCell imagePosition"];
   [coder encodeInteger:_highlightsBy forKey:@"NSButtonCell highlightsBy"];
   [coder encodeInteger:_showsStateBy forKey:@"NSButtonCell showsStateBy"];
   [coder encodeBool:_isTransparent forKey:@"NSButtonCell transparent"];
   [coder encodeBool:_imageDimsWhenDisabled forKey:@"NSButtonCell imageDimsWhenDisabled"];
   [coder encodeObject:_alternateImage forKey:@"NSButtonCell alternateImage"];
   [coder encodeObject:_keyEquivalent forKey:@"NSButtonCell keyEquivalent"];
   [coder encodeInteger:_keyEquivalentModifierMask forKey:@"NSButtonCell keyEquivalentModifierMask"];
}

-(id)initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];

   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    unsigned           flags=[keyed decodeIntForKey:@"NSButtonFlags"];
    unsigned           flags2=[keyed decodeIntForKey:@"NSButtonFlags2"];
    id                 check;

    _titleOrAttributedTitle=[[keyed decodeObjectForKey:@"NSContents"] retain];
    _alternateTitle=[[keyed decodeObjectForKey:@"NSAlternateContents"] retain];

    _imagePosition=NSNoImage;
    if((flags&0x00480000)==0x00400000)
     _imagePosition=NSImageOnly;
    else if((flags&0x00480000)==0x00480000)
     _imagePosition=NSImageOverlaps;
    else if((flags&0x00380000)==0x00380000)
     _imagePosition=NSImageLeft;
    else if((flags&0x00380000)==0x00280000)
     _imagePosition=NSImageRight;
    else if((flags&0x00380000)==0x00180000)
     _imagePosition=NSImageBelow;
    else if((flags&0x00380000)==0x00080000)
     _imagePosition=NSImageAbove;

    //  bits 6 and 7 in flags2, but not in order
    switch((flags2>>6)&0x3){

     case 0:
      _imageScaling=NSImageScaleNone;
      break;

     case 1:
      _imageScaling=NSImageScaleProportionallyUpOrDown;
      break;

     case 2:
      _imageScaling=NSImageScaleProportionallyDown;
      break;

     case 3:
      _imageScaling=NSImageScaleAxesIndependently;
      break;
    }

    _highlightsBy=0;
    _showsStateBy=0;

    if(flags&0x80000000)
     _highlightsBy|=NSPushInCellMask;
    if(flags&0x40000000)
     _showsStateBy|=NSContentsCellMask;
    if(flags&0x20000000)
     _showsStateBy|=NSChangeBackgroundCellMask;
    if(flags&0x10000000)
     _showsStateBy|=NSChangeGrayCellMask;
    if(flags&0x08000000)
     _highlightsBy|=NSContentsCellMask;
    if(flags&0x04000000)
     _highlightsBy|=NSChangeBackgroundCellMask;
    if(flags&0x02000000)
     _highlightsBy|=NSChangeGrayCellMask;

    _isBordered=(flags&0x00800000)?YES:NO; // err, this flag is in NSCell too

    _bezelStyle=(flags2&0x7)|(flags2&0x20>>2);

    if (_bezelStyle==0)  // this is how textured buttons are encoded by IB
     _bezelStyle=NSTexturedSquareBezelStyle;
    if (_bezelStyle==3)
     _bezelStyle=NSTexturedRoundedBezelStyle;
    if (_bezelStyle==4)
     _bezelStyle=NSRoundRectBezelStyle;

    _isTransparent=(flags&0x00008000)?YES:NO;
    _imageDimsWhenDisabled=(flags&0x00002000)?NO:YES;

    _showsBorderOnlyWhileMouseInside=(flags2&0x8)?YES:NO;

    check=[keyed decodeObjectForKey:@"NSAlternateImage"];
    if([check isKindOfClass:[NSImage class]])
     _alternateImage=[check retain];
    else if([check isKindOfClass:[NSButtonImageSource class]]){
     [_image release];
     _image=[[check normalImage] retain];
     _alternateImage=[[check alternateImage] retain];
    }
    else
     _alternateImage=nil;

/* _normalImage is a internal ivar in the system AppKit. Third party library BGHUDAppKit uses it to
   figure out what kind of standard button is being drawn. We emulate it for BGHUDAppKit. */
    _normalImage=[_image retain];

    _keyEquivalent=[[keyed decodeObjectForKey:@"NSKeyEquivalent"] retain];
    _keyEquivalentModifierMask=flags2>>8;
    [self setIntValue:_state];   // make the int value of NSButtonCell to be
                                 // in synch with the bare _state of NSCell
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class],[coder class]];
   }
   return self;
}

-(id)initTextCell:(NSString *)string {
   [super initTextCell:string];
   _titleOrAttributedTitle=[string copy];
   _alternateTitle=@"";
   _imagePosition=NSNoImage;
   _highlightsBy=NSPushInCellMask;
   _showsStateBy=0;
   _isTransparent=NO;
   _imageDimsWhenDisabled=NO;
   _alternateImage=nil;
   _keyEquivalent=@"";
   _keyEquivalentModifierMask=0;
   _showsBorderOnlyWhileMouseInside=NO;

   [self setBordered:YES];
   [self setBezeled:YES];
   [self setAlignment:NSCenterTextAlignment];
   [self setObjectValue:[NSNumber numberWithBool:NO]];

   return self;
}

-(id)initImageCell:(NSImage *)image {
   [super initImageCell:image];
   _titleOrAttributedTitle=@""; // empty string, not nil
   _imagePosition=NSImageOnly;
   [self setObjectValue:[NSNumber numberWithBool:NO]];

   return self;
}

-(id)init {
   return [self initTextCell:@"Button"];
}

-(void)dealloc {
   [_titleOrAttributedTitle release];
   [_normalImage release];
   [_alternateTitle release];
   [_alternateImage release];
   [_keyEquivalent release];
   [_sound release];
   [_keyEquivalentFont release];
   [_backgroundColor release];
   [super dealloc];
}

static char _edenButtonTypeAssocKey;

-(id)copyWithZone:(NSZone *)zone {
   NSButtonCell *result=[super copyWithZone:zone];

   result->_titleOrAttributedTitle=[_titleOrAttributedTitle copy];
   result->_alternateTitle =[_alternateTitle copy];
   result->_alternateImage=[_alternateImage retain];
   result->_keyEquivalent=[_keyEquivalent copy];
   result->_sound=[_sound retain];
   result->_keyEquivalentFont=[_keyEquivalentFont retain];
   result->_backgroundColor=[_backgroundColor retain];
   id bt = objc_getAssociatedObject(self, &_edenButtonTypeAssocKey);
   if (bt != nil)
      objc_setAssociatedObject(result, &_edenButtonTypeAssocKey, bt, OBJC_ASSOCIATION_RETAIN_NONATOMIC);

   return result;
}

-(BOOL)isTransparent {
   return _isTransparent;
}

-(NSString *)keyEquivalent {
   return _keyEquivalent;
}

-(NSCellImagePosition)imagePosition {
   return _imagePosition;
}

-(NSString *)title {
   if([_titleOrAttributedTitle isKindOfClass:[NSAttributedString class]])
    return [_titleOrAttributedTitle string];
   else
    return _titleOrAttributedTitle;
}

-(NSString *)alternateTitle {
   if([_alternateTitle isKindOfClass:[NSAttributedString class]])
    return [(NSAttributedString *)_alternateTitle string];
   return _alternateTitle;
}

-(NSImage *)alternateImage {
   return _alternateImage;
}

-(NSAttributedString *)attributedTitle {
   if([_titleOrAttributedTitle isKindOfClass:[NSAttributedString class]])
    return _titleOrAttributedTitle;
   else {
    NSMutableDictionary *attributes=[NSMutableDictionary dictionary];
    NSMutableParagraphStyle *paraStyle=[[[NSParagraphStyle defaultParagraphStyle] mutableCopy] autorelease];
    NSFont              *font=[self font];

    if(font!=nil)
     [attributes setObject:font forKey:NSFontAttributeName];

    [paraStyle setLineBreakMode:_lineBreakMode];
    [paraStyle setAlignment:_textAlignment];
    [attributes setObject:paraStyle forKey:NSParagraphStyleAttributeName];

    if([self isEnabled])
     [attributes setObject:[NSColor controlTextColor]
                   forKey:NSForegroundColorAttributeName];
    else
     [attributes setObject:[NSColor disabledControlTextColor]
                   forKey:NSForegroundColorAttributeName];

    return [[[NSAttributedString alloc] initWithString:[self title] attributes:attributes] autorelease];
   }
}

-(NSAttributedString *)attributedAlternateTitle {
   if([_alternateTitle isKindOfClass:[NSAttributedString class]])
    return _alternateTitle;
   NSMutableDictionary *attributes=[NSMutableDictionary dictionary];
   NSMutableParagraphStyle *paraStyle=[[[NSParagraphStyle defaultParagraphStyle] mutableCopy] autorelease];
   NSFont              *font=[self font];

   if(font!=nil)
    [attributes setObject:font forKey:NSFontAttributeName];

   [paraStyle setLineBreakMode:_lineBreakMode];
   [paraStyle setAlignment:_textAlignment];
   [attributes setObject:paraStyle forKey:NSParagraphStyleAttributeName];

   if([self isEnabled])
    [attributes setObject:[NSColor controlTextColor]
                   forKey:NSForegroundColorAttributeName];
   else
    [attributes setObject:[NSColor disabledControlTextColor]
                   forKey:NSForegroundColorAttributeName];


   return [[[NSAttributedString alloc] initWithString:[self alternateTitle] attributes:attributes] autorelease];
}

-(NSUInteger)highlightsBy {
   return _highlightsBy;
}

-(NSUInteger)showsStateBy {
   return _showsStateBy;
}

-(BOOL)imageDimsWhenDisabled {
   return _imageDimsWhenDisabled;
}

-(NSUInteger)keyEquivalentModifierMask {
   return _keyEquivalentModifierMask;
}

-(NSBezelStyle)bezelStyle {
   return _bezelStyle;
}

-(BOOL)showsBorderOnlyWhileMouseInside {
   return _showsBorderOnlyWhileMouseInside;
}

-(NSSound *)sound {
   return _sound;
}

-(NSGradientType)gradientType {
   return _gradientType;
}

-(NSImageScaling)imageScaling {
   return _imageScaling;
}

-(BOOL)isOpaque {
   if(_bezelStyle==NSDisclosureBezelStyle)
    return NO;
   if(_bezelStyle==NSTexturedSquareBezelStyle)
    return NO;
   if(_bezelStyle==NSTexturedRoundedBezelStyle)
    return NO;
   if(_bezelStyle==NSShadowlessSquareBezelStyle)
    return NO;
   if(_bezelStyle==NSRecessedBezelStyle)
    return NO;

   return ![self isTransparent] && [self isBordered];
}

-(NSFont *)keyEquivalentFont {
   return _keyEquivalentFont;
}

-(NSColor *)backgroundColor {
   return _backgroundColor;
}

-(void)getPeriodicDelay:(float *)delay interval:(float *)interval {
   *delay=_periodicDelay;
   *interval=_periodicInterval;
}

-(NSControlStateValue)state {
   return (NSControlStateValue)[self intValue];
}

-(void)setTransparent:(BOOL)flag {
   _isTransparent=flag;
}

-(void)setKeyEquivalent:(NSString *)keyEquivalent {
   keyEquivalent=[keyEquivalent copy];
   [_keyEquivalent release];
   _keyEquivalent=keyEquivalent;
}

-(void)setImagePosition:(NSCellImagePosition)position {
   _imagePosition=position;
}


-(void)setTitle:(NSString *)title {
   title=[title copy];
   [_titleOrAttributedTitle release];
   _titleOrAttributedTitle=title;
}

-(void)setAlternateTitle:(NSString *)title {
   title=[title copy];
   [_alternateTitle release];
   _alternateTitle=title;
}

-(void)setAlternateImage:(NSImage *)image {
   image=[image retain];
   [_alternateImage release];
   _alternateImage=image;
}

-(void)setAttributedTitle:(NSAttributedString *)title {
   title=[title copy];
   [_titleOrAttributedTitle release];
   _titleOrAttributedTitle=title;
}

-(void)setAttributedAlternateTitle:(NSAttributedString *)title {
   title=[title copy];
   [_alternateTitle release];
   _alternateTitle=title;
}

-(void)setHighlightsBy:(NSUInteger)type {
   _highlightsBy=type;
}

-(void)setShowsStateBy:(NSUInteger)type {
   _showsStateBy=type;
}

-(void)setImageDimsWhenDisabled:(BOOL)flag {
   _imageDimsWhenDisabled=flag;
}

-(void)setKeyEquivalentModifierMask:(NSUInteger)mask {
   _keyEquivalentModifierMask=mask;
}

-(void)setState:(NSControlStateValue)value {
   [self setIntValue:(int)value];
}

-(void)setNextState {
   [self setIntValue:[self nextState]];
}

-(void)setObjectValue:(id <NSCopying>)value {
    if ([(id)value respondsToSelector:@selector(intValue)])
      [super setState:[(NSNumber *)value intValue]];
   else
      [super setState:0];

    [[self controlView] willChangeValueForKey:@"objectValue"];
   [_objectValue release];
   _objectValue = [[NSNumber numberWithInt:[super state]] retain];
   [[self controlView] didChangeValueForKey:@"objectValue"];

   [self _edenUpdateControlView];
}

-(void)setBezelStyle:(NSBezelStyle)bezelStyle {
   _bezelStyle = bezelStyle;
}

-(void)setButtonType:(NSButtonType)buttonType {
   objc_setAssociatedObject(self, &_edenButtonTypeAssocKey,
                            [NSNumber numberWithInteger:(NSInteger)buttonType],
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   switch (buttonType)
   {
      case NSMomentaryLightButton:
         _highlightsBy = NSChangeBackgroundCellMask;
          _showsStateBy = NSNoCellMask;
         _imageDimsWhenDisabled = YES;
         break;

      case NSMomentaryPushInButton:
          _highlightsBy = NSPushInCellMask|NSChangeGrayCellMask;
          _showsStateBy = NSNoCellMask;
         _imageDimsWhenDisabled = YES;
         break;

      case NSMomentaryChangeButton:
          _highlightsBy = NSContentsCellMask;
          _showsStateBy = NSNoCellMask;
         _imageDimsWhenDisabled = YES;
         break;

      case NSPushOnPushOffButton:
          _highlightsBy = NSPushInCellMask|NSChangeGrayCellMask;
          _showsStateBy = NSChangeBackgroundCellMask;
         _imageDimsWhenDisabled = YES;
         break;

      case NSOnOffButton:
          _highlightsBy = NSChangeBackgroundCellMask|NSChangeGrayCellMask;
          _showsStateBy = NSChangeBackgroundCellMask|NSChangeGrayCellMask;
         _imageDimsWhenDisabled = YES;
         break;

      case NSToggleButton:
          _highlightsBy = NSPushInCellMask|NSContentsCellMask;
          _showsStateBy = NSContentsCellMask;
         _imageDimsWhenDisabled = YES;
         break;

      case NSSwitchButton:
          _highlightsBy = NSContentsCellMask;
          _showsStateBy = NSContentsCellMask;
         _imagePosition = NSImageLeft;
         _imageDimsWhenDisabled = NO;
          [self setImage:[NSImage imageNamed:@"NSSwitch"]];
          [self setAlternateImage:[NSImage imageNamed:@"NSHighlightedSwitch"]];
          [self setAlignment:NSLeftTextAlignment];
          [self setBordered:NO];
          [self setBezeled:NO];
         break;

      case NSRadioButton:
          _highlightsBy = NSContentsCellMask;
          _showsStateBy = NSContentsCellMask;
         _imagePosition = NSImageLeft;
         _imageDimsWhenDisabled = NO;
          [self setImage:[NSImage imageNamed:@"NSRadioButton"]];
          [self setAlternateImage:[NSImage imageNamed:@"NSHighlightedRadioButton"]];
          [self setAlignment:NSLeftTextAlignment];
          [self setBordered:NO];
          [self setBezeled:NO];
         break;
   }

   [self _edenUpdateControlView];
}

-(void)setShowsBorderOnlyWhileMouseInside:(BOOL)show {
   _showsBorderOnlyWhileMouseInside=show;
}

-(void)setSound:(NSSound *)sound {
   sound=[sound retain];
   [_sound release];
   _sound=sound;
}

-(void)setGradientType:(NSGradientType)value {
   _gradientType=value;
}

-(void)setBackgroundColor:(NSColor *)value {
   value=[value copy];
   [_backgroundColor release];
   _backgroundColor=value;
}

-(void)setImageScaling:(NSImageScaling)value {
   _imageScaling=value;
}

-(void)setKeyEquivalentFont:(NSFont *)value {
   value=[value retain];
   [_keyEquivalentFont release];
   _keyEquivalentFont=value;
}

-(void)setKeyEquivalentFont:(NSString *)value size:(CGFloat)size {
   NSFont *font=[NSFont fontWithName:value size:size];
   [self setKeyEquivalentFont:font];
}

-(void)setPeriodicDelay:(float)delay interval:(float)interval {
   _periodicDelay=delay;
   _periodicInterval=interval;
}

-(NSAttributedString *)titleForHighlight {
   if((([self highlightsBy]&NSContentsCellMask) && [self isHighlighted]) ||
      (([self showsStateBy]&NSContentsCellMask) && [self state])){
    NSAttributedString *result=[self attributedAlternateTitle];

    if([result length]>0)
     return result;
   }

   return [self attributedTitle];
}

-(NSImage *)imageForHighlight {
   if(_bezelStyle==NSDisclosureBezelStyle){

    if((([self highlightsBy]&NSContentsCellMask) && [self isHighlighted]))
     return [NSImage imageNamed:@"NSButtonCell_disclosure_highlighted"];
    else if([self state])
     return [NSImage imageNamed:@"NSButtonCell_disclosure_selected"];
    else
     return [NSImage imageNamed:@"NSButtonCell_disclosure_normal"];

    return nil;
   }
   else {
    if((([self highlightsBy]&NSContentsCellMask) && [self isHighlighted]) ||
       (([self showsStateBy]&NSContentsCellMask) && [self state]))
     return [self alternateImage];

    return [self image];
   }
}

static BOOL _edenButtonCellAppearanceIsDark(void) {
   NSAppearance *app = [NSAppearance currentDrawingAppearance];
   CUIHarmonyAppearance code = app ? (CUIHarmonyAppearance)[app _harmonyAppearanceCode]
                                   : CUIHarmonyAppearanceLight;
   return (code == CUIHarmonyAppearanceDark || code == CUIHarmonyAppearanceHighContrastDark);
}

static CGFloat _edenHarmonyControlCornerRadius(void) {
   NSHarmonyControlTheme ct;
   [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];
   return ct.controlCornerRadius;
}

static void _edenButtonFillVertGrad(NSBezierPath *path, NSRect r,
                                    const CGFloat top[4], const CGFloat bot[4],
                                    CGFloat alphaScale) {
   CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
   if (!ctx) return;
   CGContextSaveGState(ctx);
   [path addClip];
   CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
   CGFloat comps[8] = {
       top[0], top[1], top[2], top[3] * alphaScale,
       bot[0], bot[1], bot[2], bot[3] * alphaScale
   };
   CGFloat locs[2] = { 0.0, 1.0 };
   CGGradientRef grad = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
   /* Checkbox/radio localRect is unflipped (y increases upward) */
   CGContextDrawLinearGradient(ctx, grad,
                               CGPointMake(NSMidX(r), NSMaxY(r)),
                               CGPointMake(NSMidX(r), NSMinY(r)), 0);
   CGGradientRelease(grad);
   CGColorSpaceRelease(cs);
   CGContextRestoreGState(ctx);
}

-(BOOL)_isCheckboxButton {
   NSNumber *bt = objc_getAssociatedObject(self, &_edenButtonTypeAssocKey);
   if (bt != nil && [bt integerValue] == (NSInteger)NSSwitchButton)
    return YES;
   NSString *imgName = [_image name];
   NSString *altName = [_alternateImage name];
   return ((imgName != nil && [imgName isEqualToString:@"NSSwitch"]) ||
           (altName != nil && [altName isEqualToString:@"NSHighlightedSwitch"]));
}

-(BOOL)_isRadioButton {
   NSNumber *bt = objc_getAssociatedObject(self, &_edenButtonTypeAssocKey);
   if (bt != nil && [bt integerValue] == (NSInteger)NSRadioButton)
    return YES;
   NSString *imgName = [_image name];
   NSString *altName = [_alternateImage name];
   return ((imgName != nil && [imgName isEqualToString:@"NSRadioButton"]) ||
           (altName != nil && [altName isEqualToString:@"NSHighlightedRadioButton"]));
}

-(BOOL)_isPrimaryAccentButtonInView:(NSView *)controlView {
   if (![self isBordered])
    return NO;
   if ([self _isCheckboxButton] || [self _isRadioButton] || _bezelStyle == NSDisclosureBezelStyle)
    return NO;
   if ([[controlView window] defaultButtonCell] == self)
    return YES;
   if (_keyEquivalent != nil && [_keyEquivalent isEqualToString:@"\r"])
    return YES;
   return NO;
}

-(NSRect)imageRectForBounds:(NSRect)rect {
    if ([self _isCheckboxButton] || [self _isRadioButton]) {
        CGFloat dim = _edenButtonControlDimension(_controlSize);
        return NSMakeRect(rect.origin.x, rect.origin.y, dim, dim);
    }
    if (_bezelStyle == NSDisclosureBezelStyle) {
        return NSMakeRect(rect.origin.x, rect.origin.y, 13.0, 13.0);
    }
    NSImage *image = [self imageForHighlight];

    NSSize              imageSize= NSMakeSize(0,0);
    if (image != nil) {
        BOOL enabled = [self isEnabled] ? YES : ![self imageDimsWhenDisabled];
        BOOL mixed = [self state] == NSMixedState;
        imageSize = [[[self controlView] graphicsStyle] sizeOfButtonImage: image
                                                                  enabled: enabled
                                                                    mixed: mixed];
    }
    return NSMakeRect(rect.origin.x, rect.origin.y, imageSize.width, imageSize.height);
}

-(BOOL)isVisuallyHighlighted {
   return ((([self highlightsBy]&NSChangeGrayCellMask) && [self isHighlighted]) ||
           (([self showsStateBy]&NSChangeGrayCellMask) && [self state]));
}

-(NSRect)getControlSizeAdjustment: (BOOL)flipped
{
    NSRect frame = { { 0, 0 }, { 0, 0 } };

    if ([self isKindOfClass:[NSComboBoxCell class]])
    {
        switch (_controlSize)
        {
            case NSRegularControlSize:
                frame.size.width  = 2;
                frame.size.height = 1;
                frame.origin.x    = 1;
                break;

            case NSSmallControlSize:
                frame.size.width  = 4;
                frame.size.height = 8;
                frame.origin.x    = 2;
                frame.origin.y    = 6;
                break;

            case NSMiniControlSize:
                frame.size.width  = 6;
                frame.size.height = 4;
                frame.origin.x    = 3;
                frame.origin.y    = 4;
                break;
            default:
                break;
        }
    }
    else if ([self isKindOfClass:[NSPopUpButtonCell class]])
    {
        /* Harmony pop-up buttons render directly within their cell frame without
         * legacy Cocotron inset/downward shifts that clip text in compact table rows. */
        return frame;
    }

    return frame;
}

- (void)_drawTexturedBezelWithFrame:(NSRect)frame
{
    BOOL highlighted=[self isHighlighted];
    BOOL pressed=[self state] && ([self showsStateBy] & NSChangeBackgroundCellMask);

    BOOL renderDarkenBg=NO, renderOutlineShadow=NO;
    //CGFloat topGray=0.76, bottomGray=0.98, strokeGray=0.4;
    CGFloat topGray=0.98, bottomGray=0.76, strokeGray=0.4;
    if (pressed) {
        topGray=0.4;
        bottomGray=0.30;
    }
    renderDarkenBg=highlighted;
    renderOutlineShadow=highlighted || pressed;

    CGContextRef ctx=[[NSGraphicsContext currentContext] graphicsPort];
    CGContextSaveGState(ctx);

    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextSetFillColorSpace(ctx, colorSpace);
    CGContextSetStrokeColorSpace(ctx, colorSpace);
    CGColorSpaceRelease(colorSpace);

    frame = NSInsetRect(frame, 1.5, 1.5);
    const CGFloat rounding=1.5;

    const CGFloat baseY = floor(frame.origin.y);
    const CGFloat maxY = baseY + frame.size.height - 1.0;
    CGRect r = CGRectMake(floor(frame.origin.x), baseY, ceil(frame.size.width), 1.0);
    while (r.origin.y <= maxY) {
        CGFloat g = bottomGray + (topGray - bottomGray) * ((r.origin.y - baseY) / (maxY - baseY));
        CGFloat components[4] = { g, g, g, 1.0 };
        CGContextSetFillColor(ctx, components);

        if (r.origin.y < baseY+1.0f || r.origin.y > maxY-1.0f) {
            CGContextFillRect(ctx, CGRectMake(r.origin.x+1.0f, r.origin.y, r.size.width-2.0f, r.size.height));
        } else {
            CGContextFillRect(ctx, r);
        }
        r.origin.y += 1.0f;
    }

    const CGFloat lx = floor(frame.origin.x) + 0.5f;
    const CGFloat rx = floor(frame.origin.x + frame.size.width) + 0.5f;
    const CGFloat ty = floor(frame.origin.y) + 0.5f;
    const CGFloat by = floor(frame.origin.y + frame.size.height) + 0.5f;
    const CGFloat rlx = lx + rounding;
    const CGFloat rrx = rx - rounding;
    const CGFloat rty = ty + rounding;
    const CGFloat rby = by - rounding;
    CGContextBeginPath(ctx);
    CGContextMoveToPoint(ctx, rlx, ty);
    CGContextAddLineToPoint(ctx, rrx, ty);
    CGContextAddLineToPoint(ctx, rx, rty);
    CGContextAddLineToPoint(ctx, rx, rby);
    CGContextAddLineToPoint(ctx, rrx, by);
    CGContextAddLineToPoint(ctx, rlx, by);
    CGContextAddLineToPoint(ctx, lx, rby);
    CGContextAddLineToPoint(ctx, lx, rty);
    CGContextClosePath(ctx);

    CGFloat components[4] = { strokeGray, strokeGray, strokeGray, 1.0 };
    CGContextSetStrokeColor(ctx, components);
    CGContextSetLineWidth(ctx, 1.0);

    if (renderDarkenBg) {
        components[0] = components[1] = components[2] = 0.0;
        components[3] = 0.15;
        CGContextSetFillColor(ctx, components);
        CGContextDrawPath(ctx, kCGPathFillStroke);
    } else {
        CGContextStrokePath(ctx);
    }

    if (renderOutlineShadow) {  // a small interior shadow within the button's outline
        const CGFloat ins = 0.4f;
        CGContextBeginPath(ctx);
        CGContextMoveToPoint(ctx, lx+ins, ty+ins);
        CGContextAddLineToPoint(ctx, rx-ins, ty+ins);
        CGContextAddLineToPoint(ctx, rx-ins, by-ins);
        CGContextAddLineToPoint(ctx, lx+ins, by-ins);
        CGContextClosePath(ctx);

        components[0] = components[1] = components[2] = 0.0;
        components[3] = 0.3;
        CGContextSetStrokeColor(ctx, components);
        CGContextSetLineWidth(ctx, 0.9);
        CGContextStrokePath(ctx);
    }

    CGContextRestoreGState(ctx);
}

static void __attribute__((unused)) drawRoundedBezel(CGContextRef context,CGRect frame){
   CGFloat radius=frame.size.height/2;

   CGContextBeginPath(context);
   CGContextAddArc(context,CGRectGetMaxX(frame)-radius,CGRectGetMinY(frame)+radius,radius,M_PI_2,M_PI_2*3,YES);
   CGContextAddArc(context,CGRectGetMinX(frame)+radius,CGRectGetMinY(frame)+radius,radius,M_PI_2*3,M_PI_2,YES);
   CGContextClosePath(context);
   CGContextFillPath(context);
}

-(void)drawBezelWithFrame:(NSRect)frame inView:(NSView *)controlView {
   BOOL defaulted=[self _isPrimaryAccentButtonInView:controlView];

   NSRect adjustment = [self getControlSizeAdjustment:[controlView isFlipped] ];
   frame.size.width -= adjustment.size.width;
   frame.size.height -= adjustment.size.height;
   frame.origin.x += adjustment.origin.x;
   frame.origin.y += adjustment.origin.y;

   if (_bezelStyle == NSHelpButtonBezelStyle) {
      CGFloat side = MIN(frame.size.width, frame.size.height);
      NSRect circle = NSMakeRect(floor(NSMidX(frame) - side * 0.5) + 0.5,
                                 floor(NSMidY(frame) - side * 0.5) + 0.5,
                                 side - 1.0, side - 1.0);
      BOOL dark = _edenButtonCellAppearanceIsDark();
      NSBezierPath *path = [NSBezierPath bezierPathWithOvalInRect:circle];
      [(dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.10]
             : [NSColor colorWithCalibratedWhite:0.0 alpha:0.05]) setFill];
      [path fill];
      [(dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.30]
             : [NSColor colorWithCalibratedWhite:0.0 alpha:0.26]) setStroke];
      [path setLineWidth:1.0];
      [path stroke];
      return;
   }

   switch(_bezelStyle){

    case NSDisclosureBezelStyle:
     break;

    case NSRecessedBezelStyle:
     {
      BOOL mouseInside=NO;
      if([controlView respondsToSelector:@selector(_isMouseInside)])
       mouseInside=(BOOL)[(NSButton *)controlView _isMouseInside];
      BOOL active = [self isHighlighted] || [self isVisuallyHighlighted] || ([self state] != NSOffState) || mouseInside;
      if ([self isBordered] && active) {
       BOOL dark = _edenButtonCellAppearanceIsDark();
       NSRect pill = NSInsetRect(frame, 1.0, 1.0);
       CGFloat r = MIN(_edenHarmonyControlCornerRadius(), pill.size.height * 0.5);
       NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:r yRadius:r];
       CGFloat alpha = [self isHighlighted] ? (dark ? 0.24 : 0.18) : (dark ? 0.16 : 0.11);
       [(dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:alpha] : [NSColor colorWithCalibratedWhite:0.0 alpha:alpha]) setFill];
       [path fill];
       [(dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.10] : [NSColor colorWithCalibratedWhite:0.0 alpha:0.08]) setStroke];
       [path setLineWidth:0.5];
       [path stroke];
      }
     }
     break;

    default:
     {
      BOOL mouseInside=NO;
      if([_controlView respondsToSelector:@selector(_isMouseInside)])
       mouseInside=(BOOL)[(NSButton *)_controlView _isMouseInside];

      if(![self isBordered]){
       if ([self isHighlighted] || mouseInside) {
        BOOL dark = _edenButtonCellAppearanceIsDark();
        NSRect pill = NSInsetRect(frame, 0.5, 0.5);
        CGFloat r = MIN(_edenHarmonyControlCornerRadius(), pill.size.height * 0.5);
        NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:r yRadius:r];
        CGFloat alpha = [self isHighlighted] ? (dark ? 0.18 : 0.12) : (dark ? 0.10 : 0.06);
        [(dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:alpha] : [NSColor colorWithCalibratedWhite:0.0 alpha:alpha]) setFill];
        [path fill];
       } else {
        [[_controlView graphicsStyle] drawUnborderedButtonInRect:frame defaulted:defaulted];
       }
      }
      else if(_showsBorderOnlyWhileMouseInside && !mouseInside && ![self isHighlighted]){
      }
      else if(([self highlightsBy]&NSPushInCellMask) && [self isHighlighted])
       [[_controlView graphicsStyle] drawPushButtonPressedInRect:frame];
      else if([self isVisuallyHighlighted] ||
              (_showsBorderOnlyWhileMouseInside && mouseInside))
       [[_controlView graphicsStyle] drawPushButtonHighlightedInRect:frame];
      else
       [[_controlView graphicsStyle] drawPushButtonNormalInRect:frame defaulted:defaulted];
     }
     break;
   }
}

-(void)_drawModernCheckboxInRect:(NSRect)rect {
   BOOL dark = _edenButtonCellAppearanceIsDark();
   BOOL enabled = [self isEnabled];
   NSInteger st = [self state];
   BOOL checked = (st == NSOnState || st == NSMixedState);
   BOOL pressed = [self isHighlighted];
   CGFloat alphaScale = enabled ? 1.0 : 0.45;
   NSHarmonyControlTheme ct;
   [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];

   CGFloat side = MIN(rect.size.width, rect.size.height);
   NSRect box = NSMakeRect(floor(NSMidX(rect) - side * 0.5) + 0.5,
                           floor(NSMidY(rect) - side * 0.5) + 0.5,
                           side - 1.0, side - 1.0);
   CGFloat radius = ct.buttonClassic ? 3.0 : MAX(3.0, side * 0.24);
   NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:box xRadius:radius yRadius:radius];

   if (checked) {
    if (ct.buttonClassic) {
     _edenButtonFillVertGrad(path, box, ct.checkTop, ct.checkBottom, alphaScale);
     if (pressed) {
      [[NSColor colorWithCalibratedWhite:0.0 alpha:0.16] setFill];
      [path fill];
     }
     [[NSColor colorWithSRGBRed:ct.buttonAccentBorder[0] green:ct.buttonAccentBorder[1]
                           blue:ct.buttonAccentBorder[2] alpha:ct.buttonAccentBorder[3] * alphaScale] setStroke];
     [path setLineWidth:1.0];
     [path stroke];
    } else {
     NSColor *accent = [[NSColor controlAccentColor] colorWithAlphaComponent:alphaScale];
     [accent setFill];
     [path fill];

     NSRect topEdge = NSMakeRect(box.origin.x + 2.0, NSMaxY(box) - 1.5, MAX(0.0, box.size.width - 4.0), 1.0);
     [[NSColor colorWithCalibratedWhite:1.0 alpha:(pressed ? 0.05 : 0.24) * alphaScale] setFill];
     NSRectFillUsingOperation(topEdge, NSCompositeSourceOver);
     if (pressed) {
      [[NSColor colorWithCalibratedWhite:0.0 alpha:0.15] setFill];
      [path fill];
     }

     [[NSColor colorWithCalibratedWhite:0.0 alpha:0.12 * alphaScale] setStroke];
     [path setLineWidth:0.5];
     [path stroke];
    }

    NSBezierPath *glyph = [NSBezierPath bezierPath];
    [glyph setLineWidth:MAX(1.6, side * 0.13)];
    [glyph setLineCapStyle:NSRoundLineCapStyle];
    [glyph setLineJoinStyle:NSRoundLineJoinStyle];
    if (st == NSMixedState) {
     [glyph moveToPoint:NSMakePoint(box.origin.x + box.size.width * 0.26, NSMidY(box))];
     [glyph lineToPoint:NSMakePoint(box.origin.x + box.size.width * 0.74, NSMidY(box))];
    } else {
     [glyph moveToPoint:NSMakePoint(box.origin.x + box.size.width * 0.24, box.origin.y + box.size.height * 0.48)];
     [glyph lineToPoint:NSMakePoint(box.origin.x + box.size.width * 0.43, box.origin.y + box.size.height * 0.28)];
     [glyph lineToPoint:NSMakePoint(box.origin.x + box.size.width * 0.77, box.origin.y + box.size.height * 0.72)];
    }
    if (ct.buttonClassic) {
     [[NSColor colorWithSRGBRed:ct.checkGlyph[0] green:ct.checkGlyph[1]
                           blue:ct.checkGlyph[2] alpha:ct.checkGlyph[3] * alphaScale] setStroke];
    } else {
     [[NSColor colorWithCalibratedWhite:1.0 alpha:alphaScale] setStroke];
    }
    [glyph stroke];
   } else {
    if (ct.buttonClassic) {
     _edenButtonFillVertGrad(path, box,
                            pressed ? ct.buttonPressedTop : ct.buttonTop,
                            pressed ? ct.buttonPressedBottom : ct.buttonBottom,
                            alphaScale);
     [[NSColor colorWithSRGBRed:ct.buttonBorder[0] green:ct.buttonBorder[1]
                           blue:ct.buttonBorder[2] alpha:ct.buttonBorder[3] * alphaScale] setStroke];
     [path setLineWidth:1.0];
     [path stroke];
    } else {
     NSColor *fill = dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:(pressed ? 0.18 : 0.10) * alphaScale]
                          : [NSColor colorWithCalibratedWhite:(pressed ? 0.92 : 1.0) alpha:alphaScale];
     [fill setFill];
     [path fill];
     NSColor *border = dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.28 * alphaScale]
                            : [NSColor colorWithCalibratedWhite:0.0 alpha:0.24 * alphaScale];
     [border setStroke];
     [path setLineWidth:0.75];
     [path stroke];
    }
   }
}

-(void)_drawModernRadioInRect:(NSRect)rect {
   BOOL dark = _edenButtonCellAppearanceIsDark();
   BOOL enabled = [self isEnabled];
   BOOL checked = ([self state] == NSOnState);
   BOOL pressed = [self isHighlighted];
   CGFloat alphaScale = enabled ? 1.0 : 0.45;
   NSHarmonyControlTheme ct;
   [NSAppearance _getHarmonyControlTheme:&ct forAppearance:nil];

   CGFloat side = MIN(rect.size.width, rect.size.height);
   NSRect circle = NSMakeRect(floor(NSMidX(rect) - side * 0.5) + 0.5,
                              floor(NSMidY(rect) - side * 0.5) + 0.5,
                              side - 1.0, side - 1.0);
   NSBezierPath *outer = [NSBezierPath bezierPathWithOvalInRect:circle];

   if (checked) {
    if (ct.buttonClassic) {
     _edenButtonFillVertGrad(outer, circle, ct.checkTop, ct.checkBottom, alphaScale);
     if (pressed) {
      [[NSColor colorWithCalibratedWhite:0.0 alpha:0.16] setFill];
      [outer fill];
     }
     [[NSColor colorWithSRGBRed:ct.buttonAccentBorder[0] green:ct.buttonAccentBorder[1]
                           blue:ct.buttonAccentBorder[2] alpha:ct.buttonAccentBorder[3] * alphaScale] setStroke];
     [outer setLineWidth:1.0];
     [outer stroke];

     CGFloat dotSize = MAX(4.5, round(side * 0.36));
     NSRect dotRect = NSMakeRect(NSMidX(circle) - dotSize * 0.5,
                                 NSMidY(circle) - dotSize * 0.5,
                                 dotSize, dotSize);
     [[NSColor colorWithSRGBRed:ct.checkGlyph[0] green:ct.checkGlyph[1]
                           blue:ct.checkGlyph[2] alpha:ct.checkGlyph[3] * alphaScale] setFill];
     [[NSBezierPath bezierPathWithOvalInRect:dotRect] fill];
    } else {
     NSColor *accent = [[NSColor controlAccentColor] colorWithAlphaComponent:alphaScale];
     [accent setFill];
     [outer fill];
     if (pressed) {
      [[NSColor colorWithCalibratedWhite:0.0 alpha:0.15] setFill];
      [outer fill];
     }
     [[NSColor colorWithCalibratedWhite:0.0 alpha:0.12 * alphaScale] setStroke];
     [outer setLineWidth:0.5];
     [outer stroke];

     CGFloat dotSize = MAX(5.0, round(side * 0.40));
     NSRect dotRect = NSMakeRect(NSMidX(circle) - dotSize * 0.5,
                                 NSMidY(circle) - dotSize * 0.5,
                                 dotSize, dotSize);
     NSRect shadowDot = NSOffsetRect(dotRect, 0.0, -0.5);
     [[NSColor colorWithCalibratedWhite:0.0 alpha:0.18 * alphaScale] setFill];
     [[NSBezierPath bezierPathWithOvalInRect:shadowDot] fill];
     [[NSColor colorWithCalibratedWhite:1.0 alpha:alphaScale] setFill];
     [[NSBezierPath bezierPathWithOvalInRect:dotRect] fill];
    }
   } else {
    if (ct.buttonClassic) {
     _edenButtonFillVertGrad(outer, circle,
                            pressed ? ct.buttonPressedTop : ct.buttonTop,
                            pressed ? ct.buttonPressedBottom : ct.buttonBottom,
                            alphaScale);
     [[NSColor colorWithSRGBRed:ct.buttonBorder[0] green:ct.buttonBorder[1]
                           blue:ct.buttonBorder[2] alpha:ct.buttonBorder[3] * alphaScale] setStroke];
     [outer setLineWidth:1.0];
     [outer stroke];
    } else {
     NSColor *fill = dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:(pressed ? 0.18 : 0.10) * alphaScale]
                          : [NSColor colorWithCalibratedWhite:(pressed ? 0.92 : 1.0) alpha:alphaScale];
     [fill setFill];
     [outer fill];
     NSColor *border = dark ? [NSColor colorWithCalibratedWhite:1.0 alpha:0.28 * alphaScale]
                            : [NSColor colorWithCalibratedWhite:0.0 alpha:0.24 * alphaScale];
     [border setStroke];
     [outer setLineWidth:0.75];
     [outer stroke];
    }
   }
}

-(void)_drawModernDisclosureInRect:(NSRect)rect {
   BOOL expanded = ([self state] == NSOnState);
   NSBezierPath *chev = [NSBezierPath bezierPath];
   [chev setLineWidth:1.5];
   [chev setLineCapStyle:NSRoundLineCapStyle];
   [chev setLineJoinStyle:NSRoundLineJoinStyle];
   CGFloat cx = NSMidX(rect), cy = NSMidY(rect);
   if (expanded) {
    [chev moveToPoint:NSMakePoint(cx - 3.5, cy + 1.5)];
    [chev lineToPoint:NSMakePoint(cx, cy - 2.0)];
    [chev lineToPoint:NSMakePoint(cx + 3.5, cy + 1.5)];
   } else {
    [chev moveToPoint:NSMakePoint(cx - 1.5, cy + 3.5)];
    [chev lineToPoint:NSMakePoint(cx + 2.0, cy)];
    [chev lineToPoint:NSMakePoint(cx - 1.5, cy - 3.5)];
   }
   [[NSColor secondaryLabelColor] setStroke];
   [chev stroke];
}

-(void)drawImage:(NSImage *)image withFrame:(NSRect)rect inView:(NSView *)controlView {
   BOOL enabled=[self isEnabled]?YES:![self imageDimsWhenDisabled];
   BOOL mixed=([self state]==NSMixedState)?YES:NO;

   CGContextRef ctx=[[NSGraphicsContext currentContext] graphicsPort];
   CGContextSaveGState(ctx);
   CGContextTranslateCTM(ctx,rect.origin.x,rect.origin.y);
   if([controlView isFlipped]){
    CGContextTranslateCTM(ctx,0,rect.size.height);
    CGContextScaleCTM(ctx,1,-1);
   }
   NSRect localRect = NSMakeRect(0, 0, rect.size.width, rect.size.height);
   if ([self _isCheckboxButton]) {
    [self _drawModernCheckboxInRect:localRect];
   } else if ([self _isRadioButton]) {
    [self _drawModernRadioInRect:localRect];
   } else if (_bezelStyle == NSDisclosureBezelStyle) {
    [self _drawModernDisclosureInRect:localRect];
   } else if ([image isTemplate]) {
    NSColor *tint = nil;
    if ([controlView respondsToSelector:@selector(contentTintColor)]) {
     tint = [(id)controlView contentTintColor];
    }
    if (tint == nil) {
     tint = enabled ? [NSColor labelColor] : [NSColor disabledControlTextColor];
    } else if (!enabled) {
     tint = [tint colorWithAlphaComponent:0.45];
    }
    CGContextBeginTransparencyLayerWithRect(ctx, localRect, NULL);
    [image drawInRect:localRect fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:1.0];
    CGContextSetBlendMode(ctx, kCGBlendModeSourceIn);
    [tint setFill];
    CGContextFillRect(ctx, localRect);
    CGContextEndTransparencyLayer(ctx);
   } else {
    [[controlView graphicsStyle] drawButtonImage:image inRect:localRect enabled:enabled mixed:mixed];
   }
   CGContextRestoreGState(ctx);
}

-(NSRect)drawTitle:(NSAttributedString *)title withFrame:(NSRect)titleRect inView:(NSView *)controlView {
    [title _clipAndDrawInRect:titleRect];

    BOOL drawFocusRing=NO;

    if([[controlView window] firstResponder]==controlView){
     if([controlView isKindOfClass:[NSMatrix class]]){
      NSMatrix *matrix=(NSMatrix *)controlView;
      drawFocusRing=([matrix keyCell]==self)?YES:NO;
     }
     else if([controlView isKindOfClass:[NSControl class]]){
      NSControl *control=(NSControl *)controlView;
      drawFocusRing=([control selectedCell]==self)?YES:NO;
     }
    }

    if(drawFocusRing) {
     NSRect focusRect = NSInsetRect([controlView bounds], 1.5, 1.5);
     NSBezierPath *ring = [NSBezierPath bezierPathWithRoundedRect:focusRect xRadius:6.0 yRadius:6.0];
     [ring setLineWidth:2.5];
     [[[NSColor controlAccentColor] colorWithAlphaComponent:0.45] setStroke];
     [ring stroke];
    }

    return titleRect;
}

// This function is duplicated in NSImageCell, consolidate
static NSSize scaledImageSizeInFrameSize(NSSize imageSize,NSSize frameSize,NSImageScaling scaling){

   switch(scaling){
    case NSImageScaleProportionallyDown:{
     float xscale=frameSize.width/imageSize.width;
     float yscale=frameSize.height/imageSize.height;
     float scale=MIN(1.0,MIN(xscale,yscale));

     imageSize.width*=scale;
     imageSize.height*=scale;

     return imageSize;
     }

    case NSImageScaleAxesIndependently:
     return frameSize;

    case NSImageScaleProportionallyUpOrDown:{
     float xscale=frameSize.width/imageSize.width;
     float yscale=frameSize.height/imageSize.height;
     float scale=MIN(xscale,yscale);

     imageSize.width*=scale;
     imageSize.height*=scale;

     return imageSize;
     }

    default:
    case NSImageScaleNone:
     return imageSize;
   }
}

-(void)drawInteriorWithFrame:(NSRect)frame inView:(NSView *)controlView {
/* This method gets the original button frame. We have to compensate for borders.
   There is some duplication of rect calculation which can be split out
 */
   BOOL defaulted=([[controlView window] defaultButtonCell] == self);
   NSRect adjustment = [self getControlSizeAdjustment:[controlView isFlipped] ];
   frame.size.width -= adjustment.size.width;
   frame.size.height -= adjustment.size.height;
   frame.origin.x += adjustment.origin.x;
   frame.origin.y += adjustment.origin.y;

   if (_bezelStyle == NSHelpButtonBezelStyle) {
      CGFloat side = MIN(frame.size.width, frame.size.height);
      NSFont *glyphFont = [NSFont boldSystemFontOfSize:MAX(12.0, round(side * 0.70))];
      NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
      [ps setAlignment:NSCenterTextAlignment];
      NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:
          glyphFont, NSFontAttributeName,
          [NSColor controlTextColor], NSForegroundColorAttributeName,
          ps, NSParagraphStyleAttributeName, nil];
      NSAttributedString *mark = [[NSAttributedString alloc] initWithString:@"?" attributes:attrs];
      NSSize markSize = [mark size];
      NSRect markRect = NSMakeRect(NSMidX(frame) - markSize.width * 0.5,
                                   NSMidY(frame) - markSize.height * 0.5,
                                   markSize.width, markSize.height);
      [mark _clipAndDrawInRect:markRect];
      [ps release];
      return;
   }

   if(_bezelStyle==NSDisclosureBezelStyle)
    ;
   else if(![self isBordered]){
    if(defaulted)
     frame = NSInsetRect(frame,1,1);
   }
   else {
    frame=NSInsetRect(frame,2,2);
   }


   NSAttributedString *title=[self titleForHighlight];
   NSImage            *image=[self imageForHighlight];
    NSRect             imageRect = [self imageRectForBounds: frame];
    NSSize              imageSize=imageRect.size;
   NSPoint             imageOrigin=imageRect.origin;
   NSSize              titleSize=[title size];
    NSRect              titleRect=[self titleRectForBounds:frame];
   BOOL                drawImage=YES,drawTitle=YES;
   NSCellImagePosition imagePosition=[self imagePosition];

   if([self isTransparent])
    return;

// it doesnt actually change the image pos in the button but it draws like this
   if([self bezelStyle]==NSDisclosureBezelStyle)
    imagePosition=NSImageOnly;

   imageSize=scaledImageSizeInFrameSize(imageSize,frame.size,[self imageScaling]);

   imageOrigin.x+=floor((frame.size.width-imageSize.width)/2);
   imageOrigin.y+=floor((frame.size.height-imageSize.height)/2);

   titleRect.origin.y+=floor((titleRect.size.height-titleSize.height)/2);
   titleRect.size.height=titleSize.height;

    switch(imagePosition){

    case NSNoImage:
     drawImage=NO;
     break;

    case NSImageOnly:
     drawTitle=NO;
     break;

    case NSImageLeft:
     imageOrigin.x=frame.origin.x+kImageMargin;
     if (imageSize.width > 0.0) {
      titleRect.origin.x+=imageSize.width+4;
      titleRect.size.width-=imageSize.width+4;
     }
     break;

    case NSImageRight:
     imageOrigin.x=frame.origin.x+(frame.size.width-imageSize.width)-kImageMargin;
     if (imageSize.width > 0.0)
      titleRect.size.width-=(imageSize.width+4);
     break;

    case NSImageBelow:
     imageOrigin.y=frame.origin.y;
     titleRect.origin.y+=imageSize.height;
     imageOrigin.y = MAX(frame.origin.y, imageOrigin.y);
     titleRect.origin.y = MIN(frame.origin.y + frame.size.height - titleRect.size.height, titleRect.origin.y);
     break;

    case NSImageAbove:
     imageOrigin.y=frame.origin.y+(frame.size.height-imageSize.height);
     titleRect.origin.y-=imageSize.height;
     imageOrigin.y = MIN(frame.origin.y + frame.size.height - imageSize.height, imageOrigin.y);
     titleRect.origin.y = MAX(frame.origin.y, titleRect.origin.y);
     break;

    case NSImageOverlaps:
     break;
   }

   if(drawImage){
    NSRect rect=NSMakeRect(imageOrigin.x,imageOrigin.y,imageSize.width,imageSize.height);
    [self drawImage:image withFrame:rect inView:controlView];
   }

   if(drawTitle){
    if ([self _isPrimaryAccentButtonInView:controlView] && [title length] > 0) {
     NSMutableAttributedString *styled = [[title mutableCopy] autorelease];
     NSRange full = NSMakeRange(0, [styled length]);
     NSColor *fg = [self isEnabled] ? [NSColor whiteColor] : [NSColor colorWithCalibratedWhite:1.0 alpha:0.60];
     [styled addAttribute:NSForegroundColorAttributeName value:fg range:full];
     NSFont *baseFont = [self font];
     if (baseFont != nil) {
      NSFont *boldFont = [NSFont boldSystemFontOfSize:[baseFont pointSize]];
      if (boldFont != nil)
       [styled addAttribute:NSFontAttributeName value:boldFont range:full];
     }
     title = styled;
    }

    [self drawTitle:title withFrame:titleRect inView:controlView];
   }
     }

-(NSSize)cellSize  {
   NSSize              result=NSMakeSize(0,0);
   NSAttributedString *title=[self attributedTitle];
    NSImage            *image=[self image];
    BOOL                enabled=[self isEnabled]?YES:![self imageDimsWhenDisabled];
    BOOL                mixed=([self state]==NSMixedState)?YES:NO;
   NSSize              imageSize,titleSize;

   if ([self _isCheckboxButton] || [self _isRadioButton]) {
    CGFloat dim = _edenButtonControlDimension(_controlSize);
    imageSize = NSMakeSize(dim, dim);
   } else if(image==nil)
    imageSize=NSMakeSize(0,0);
   else if(_controlView)
    imageSize=[[_controlView graphicsStyle] sizeOfButtonImage:image enabled:enabled mixed:mixed];
   else {
    imageSize=[image size];
   }

    if(title==nil) {
        titleSize=NSMakeSize(0,0);
    }else {
        titleSize=[title size];
   }
   if ([self _isCheckboxButton] || [self _isRadioButton]) {
    BOOL hasTitle = (title != nil && [title length] > 0);
    if (hasTitle) {
     CGFloat gap = (_controlSize == NSSmallControlSize || _controlSize == NSMiniControlSize) ? 4.0 : 6.0;
     result.width = imageSize.width + gap + ceil(titleSize.width);
     result.height = MAX(imageSize.height, titleSize.height);
    } else {
     result.width = imageSize.width;
     result.height = imageSize.height;
    }
    return result;
   }
   if (([self isBordered] || [self isBezeled]) && imageSize.width <= 0.0)
      return _edenButtonStyledCellSize(_bezelStyle, _controlSize, titleSize, (title != nil && [title length] > 0));
   switch([self imagePosition]){

    case NSNoImage:
     result=titleSize;
     break;

    case NSImageOnly:
     result=imageSize;
     break;

    case NSImageLeft:
    case NSImageRight:
     result.width=imageSize.width+4+titleSize.width;
     result.height=MAX(imageSize.height,titleSize.height);
     break;

    case NSImageBelow:
    case NSImageAbove:
     result.width=MAX(imageSize.width,titleSize.width);
     result.height=imageSize.height+4+titleSize.height;
     break;

    case NSImageOverlaps:
     result.width=MAX(imageSize.width,titleSize.width);
     result.height=MAX(imageSize.height,titleSize.height);
     break;
    }

    // Add some margin
    result.width += 4;
    if( [self isBordered] || [self isBezeled] ){
        BOOL hasImage = ([self imagePosition] != NSNoImage) && (imageSize.width > 0.0);
        result.width += hasImage ? 16.0 : 20.0;
        result.height = MAX(_edenButtonControlHeight(_controlSize), result.height);
    }

    NSRect adjustment = [self getControlSizeAdjustment:NO];
    result.width += adjustment.size.width;
    result.height += adjustment.size.height;

    return result;
}

-(void)drawWithFrame:(NSRect)frame inView:(NSView *)control {
   _controlView=control;

   if([self isTransparent])
    return;

   [self drawBezelWithFrame:frame inView:control];
   [self drawInteriorWithFrame:frame inView:control];
}

-(void)performClick:sender {
   if([_controlView respondsToSelector:@selector(performClick:)])
    [_controlView performSelector:@selector(performClick:) withObject:sender];
}

-(void)mouseEntered:(NSEvent *)event {
   (void)event;
   [self setHighlighted:YES];
   [[self controlView] setNeedsDisplay:YES];
}

-(void)mouseExited:(NSEvent *)event {
   (void)event;
   [self setHighlighted:NO];
   [[self controlView] setNeedsDisplay:YES];
}

@end
