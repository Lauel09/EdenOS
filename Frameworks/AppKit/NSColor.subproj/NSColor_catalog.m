/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSColor_catalog.h>
#import <AppKit/NSColorList.h>
#import <AppKit/NSGraphics.h>

@interface NSColor(NSAppKitPrivate)
-(CGColorRef)CGColorRef;
@end

void NSColorSetCatalogColor(NSString *catalogName,NSString *colorName,NSColor *color);
NSColor *NSColorGetCatalogColor(NSString *catalogName,NSString *colorName);

@implementation NSColor_catalog

-initWithCatalogName:(NSString *)catalogName colorName:(NSString *)colorName color:(NSColor *)color {
   _catalogName=[catalogName copy];
   _colorName=[colorName copy];
   _color=[color copy];
   return self;
}

-(void)dealloc {
   [_colorName release];
   [_catalogName release];
   [_color release];
   NSDeallocateObject(self);
   return;
   [super dealloc];
}

-(BOOL)isEqual:otherObject {
   if(self==otherObject)
    return YES;

   if([otherObject isKindOfClass:[self class]]){
    NSColor_catalog *other=otherObject;

    return ([_catalogName isEqualToString:other->_catalogName] && [_colorName isEqualToString:other-> _colorName]);
   }

   return NO;
}

-(NSString *)description {
    return [NSString stringWithFormat:@"<%@ catalogName: %@ colorName: %@ color:%@>",
        [[self class] description], _catalogName, _colorName, _color];
}

+(NSColor *)colorWithCatalogName:(NSString *)catalogName colorName:(NSString *)colorName color:(NSColor *)color {
   return [[[self alloc] initWithCatalogName:catalogName colorName:colorName color:color] autorelease];
}

static BOOL _edenCurrentAppearanceIsDark(void) {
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

static inline NSColor *_edenRGBA(int r, int g, int b, int a) {
   return [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:a/255.0];
}

-(NSColor *)_resolvedColor {
   if ([_catalogName isEqualToString:@"System"] && _colorName != nil) {
      BOOL dark = _edenCurrentAppearanceIsDark();

      /* ---- Labels ---- */
      if ([_colorName isEqualToString:@"labelColor"] ||
          [_colorName isEqualToString:@"controlTextColor"] ||
          [_colorName isEqualToString:@"headerTextColor"] ||
          [_colorName isEqualToString:@"menuItemTextColor"] ||
          [_colorName isEqualToString:@"windowFrameTextColor"])
         return dark ? _edenRGBA(242, 242, 247, 255) : _edenRGBA(28, 28, 30, 255);
      if ([_colorName isEqualToString:@"secondaryLabelColor"])
         return dark ? _edenRGBA(162, 162, 168, 255) : _edenRGBA(110, 110, 115, 255);
      if ([_colorName isEqualToString:@"tertiaryLabelColor"] ||
          [_colorName isEqualToString:@"disabledControlTextColor"])
         return dark ? _edenRGBA(114, 114, 120, 255) : _edenRGBA(158, 158, 164, 255);
      if ([_colorName isEqualToString:@"quaternaryLabelColor"])
         return dark ? _edenRGBA(78, 78, 82, 255)    : _edenRGBA(196, 196, 200, 255);
      if ([_colorName isEqualToString:@"placeholderTextColor"])
         return dark ? _edenRGBA(118, 118, 124, 255) : _edenRGBA(142, 142, 147, 255);
      if ([_colorName isEqualToString:@"textColor"])
         return dark ? _edenRGBA(255, 255, 255, 255) : _edenRGBA(0, 0, 0, 255);
      if ([_colorName isEqualToString:@"selectedTextColor"] ||
          [_colorName isEqualToString:@"selectedControlTextColor"])
         return dark ? _edenRGBA(255, 255, 255, 255) : _edenRGBA(28, 28, 30, 255);
      if ([_colorName isEqualToString:@"alternateSelectedControlTextColor"] ||
          [_colorName isEqualToString:@"selectedMenuItemTextColor"])
         return _edenRGBA(255, 255, 255, 255);

      /* ---- Backgrounds ---- */
      if ([_colorName isEqualToString:@"windowBackgroundColor"])
         return dark ? _edenRGBA(42, 42, 44, 255)    : _edenRGBA(236, 236, 236, 255);
      if ([_colorName isEqualToString:@"underPageBackgroundColor"])
         return dark ? _edenRGBA(30, 30, 32, 255)    : _edenRGBA(226, 226, 228, 255);
      if ([_colorName isEqualToString:@"controlBackgroundColor"] ||
          [_colorName isEqualToString:@"textBackgroundColor"] ||
          [_colorName isEqualToString:@"headerColor"])
         return dark ? _edenRGBA(30, 30, 32, 255)    : _edenRGBA(255, 255, 255, 255);
      if ([_colorName isEqualToString:@"controlAlternatingRowColor"])
         return dark ? _edenRGBA(40, 40, 43, 255)    : _edenRGBA(244, 245, 245, 255);
      if ([_colorName isEqualToString:@"selectedContentBackgroundColor"] ||
          [_colorName isEqualToString:@"alternateSelectedControlColor"] ||
          [_colorName isEqualToString:@"selectedMenuItemColor"])
         return dark ? _edenRGBA(0, 88, 208, 255)    : _edenRGBA(0, 99, 225, 255);
      if ([_colorName isEqualToString:@"unemphasizedSelectedContentBackgroundColor"] ||
          [_colorName isEqualToString:@"secondarySelectedControlColor"])
         return dark ? _edenRGBA(70, 70, 72, 255)    : _edenRGBA(220, 220, 220, 255);
      if ([_colorName isEqualToString:@"selectedControlColor"] ||
          [_colorName isEqualToString:@"selectedTextBackgroundColor"])
         return dark ? _edenRGBA(63, 99, 139, 255)   : _edenRGBA(179, 215, 255, 255);
      if ([_colorName isEqualToString:@"menuBackgroundColor"])
         return dark ? _edenRGBA(44, 44, 46, 245)    : _edenRGBA(246, 246, 246, 245);

      /* ---- Controls & Chrome ---- */
      if ([_colorName isEqualToString:@"controlColor"])
         return dark ? _edenRGBA(66, 66, 70, 255)    : _edenRGBA(255, 255, 255, 255);
      if ([_colorName isEqualToString:@"controlAccentColor"])
         return dark ? _edenRGBA(10, 132, 255, 255)  : _edenRGBA(0, 122, 255, 255);
      if ([_colorName isEqualToString:@"separatorColor"])
         return dark ? _edenRGBA(64, 64, 68, 255)    : _edenRGBA(209, 209, 214, 255);
      if ([_colorName isEqualToString:@"gridColor"])
         return dark ? _edenRGBA(58, 58, 62, 255)    : _edenRGBA(224, 224, 228, 255);
      if ([_colorName isEqualToString:@"keyboardFocusIndicatorColor"])
         return dark ? _edenRGBA(10, 132, 255, 140)  : _edenRGBA(0, 122, 255, 128);
      if ([_colorName isEqualToString:@"windowFrameColor"])
         return dark ? _edenRGBA(90, 90, 94, 255)    : _edenRGBA(170, 170, 170, 255);
      if ([_colorName isEqualToString:@"controlShadowColor"])
         return dark ? _edenRGBA(0, 0, 0, 90)        : _edenRGBA(0, 0, 0, 40);
      if ([_colorName isEqualToString:@"controlDarkShadowColor"])
         return dark ? _edenRGBA(0, 0, 0, 130)       : _edenRGBA(0, 0, 0, 64);
      if ([_colorName isEqualToString:@"controlHighlightColor"])
         return dark ? _edenRGBA(255, 255, 255, 38)  : _edenRGBA(255, 255, 255, 180);
      if ([_colorName isEqualToString:@"controlLightHighlightColor"])
         return dark ? _edenRGBA(255, 255, 255, 64)  : _edenRGBA(255, 255, 255, 255);

      /* ---- System Palette (macOS Sequoia/Sonoma Light & Dark) ---- */
      if ([_colorName isEqualToString:@"systemBlueColor"])
         return dark ? _edenRGBA(10, 132, 255, 255)  : _edenRGBA(0, 122, 255, 255);
      if ([_colorName isEqualToString:@"systemGreenColor"])
         return dark ? _edenRGBA(50, 215, 75, 255)   : _edenRGBA(40, 205, 65, 255);
      if ([_colorName isEqualToString:@"systemRedColor"])
         return dark ? _edenRGBA(255, 69, 58, 255)   : _edenRGBA(255, 59, 48, 255);
      if ([_colorName isEqualToString:@"systemOrangeColor"])
         return dark ? _edenRGBA(255, 159, 10, 255)  : _edenRGBA(255, 149, 0, 255);
      if ([_colorName isEqualToString:@"systemYellowColor"])
         return dark ? _edenRGBA(255, 214, 10, 255)  : _edenRGBA(255, 204, 0, 255);
      if ([_colorName isEqualToString:@"systemPurpleColor"])
         return dark ? _edenRGBA(191, 90, 242, 255)  : _edenRGBA(175, 82, 222, 255);
      if ([_colorName isEqualToString:@"systemPinkColor"])
         return dark ? _edenRGBA(255, 55, 95, 255)   : _edenRGBA(255, 45, 85, 255);
      if ([_colorName isEqualToString:@"systemTealColor"])
         return dark ? _edenRGBA(106, 196, 220, 255) : _edenRGBA(89, 173, 196, 255);
      if ([_colorName isEqualToString:@"systemIndigoColor"])
         return dark ? _edenRGBA(94, 92, 230, 255)   : _edenRGBA(88, 86, 214, 255);
      if ([_colorName isEqualToString:@"systemGrayColor"])
         return dark ? _edenRGBA(152, 152, 157, 255) : _edenRGBA(142, 142, 147, 255);
      if ([_colorName isEqualToString:@"systemBrownColor"])
         return dark ? _edenRGBA(172, 142, 104, 255) : _edenRGBA(162, 132, 94, 255);
      if ([_colorName isEqualToString:@"systemMintColor"])
         return dark ? _edenRGBA(102, 212, 207, 255) : _edenRGBA(0, 199, 190, 255);
      if ([_colorName isEqualToString:@"systemCyanColor"])
         return dark ? _edenRGBA(100, 210, 255, 255) : _edenRGBA(50, 173, 230, 255);
   }
   return _color;
}

-(NSColor *)color { return [self _resolvedColor]; }

-(NSString *)colorSpaceName {
   return NSNamedColorSpace;
}

-(NSString *)catalogName {
   return _catalogName;
}

-(NSString *)colorName {
   return _colorName;
}

- (NSColor *)colorUsingColorSpace:(NSColorSpace *)space {
   /* SDK NSColor.h: catalog colors resolve their underlying component color
    * lazily before any color-space operation. */
   NSColor *resolved = [self _resolvedColor];
   if(resolved==nil)
      return nil;
   return [resolved colorUsingColorSpace:space];
}

-(NSColor *)colorUsingColorSpaceName:(NSString *)colorSpace device:(NSDictionary *)device {
   NSColor *resolved = [self _resolvedColor];
   NSColor *result;

   if ([colorSpace isEqualToString:[self colorSpaceName]])
    return self;
   if([colorSpace isEqualToString:[resolved colorSpaceName]])
    return resolved;

   result=[resolved colorUsingColorSpaceName:colorSpace device:device];
   
   if(result==nil)
    NSLog(@"result ==nil %@ %@",_colorName,colorSpace);
    
   return result;
}

-(CGColorRef)CGColorRef {
   return [[self _resolvedColor] CGColorRef];
}

-(CGColorRef)CGColor {
   return [[self _resolvedColor] CGColorRef];
}

-(void)setFill {
   NSColor *resolved = [self _resolvedColor];
   if(resolved==nil)
    [NSException raise:@"NSUnknownColor" format:@"Unknown color %@ in catalog %@",_colorName,_catalogName];
    
   [resolved setFill];
}

-(void)setStroke {
   NSColor *resolved = [self _resolvedColor];
   if(resolved==nil)
    [NSException raise:@"NSUnknownColor" format:@"Unknown color %@ in catalog %@",_colorName,_catalogName];
    
   [resolved setStroke];
}

-(NSInteger)numberOfComponents {
   NSColor *resolved = [self _resolvedColor];
   if (resolved != nil) return [resolved numberOfComponents];
   [NSException raise:NSInvalidArgumentException format:@"-numberOfComponents not valid for the NSColor Catalog color: %@ %@; need to first convert colorspace.",_catalogName,_colorName];
   return 0;
}

-(void)getComponents:(CGFloat *)components {
   NSColor *resolved = [self _resolvedColor];
   if (resolved != nil) { [resolved getComponents:components]; return; }
   [NSException raise:NSInvalidArgumentException format:@"-getComponents not valid for the NSColor Catalog color: %@ %@; need to first convert colorspace.",_catalogName,_colorName];
}

-(CGFloat)alphaComponent {
   NSColor *resolved = [self _resolvedColor];
   if (resolved != nil) return [resolved alphaComponent];
   return 1.0;
}

-(NSColor *)colorWithAlphaComponent:(CGFloat)alpha {
   NSColor *resolved = [self _resolvedColor];
   if (resolved != nil) return [resolved colorWithAlphaComponent:alpha];
   return self;
}

-(void)getWhite:(CGFloat *)white alpha:(CGFloat *)alpha {
   NSColor *resolved = [[self _resolvedColor] colorUsingColorSpaceName:NSCalibratedWhiteColorSpace];
   if (resolved != nil) { [resolved getWhite:white alpha:alpha]; return; }
   [NSException raise:NSInvalidArgumentException format:@"getWhite not valid for the NSColor Catalog color: %@ %@; need to first convert colorspace.",_catalogName,_colorName];
}

-(void)getRed:(CGFloat *)red green:(CGFloat *)green blue:(CGFloat *)blue alpha:(CGFloat *)alpha {
   NSColor *resolved = [self _resolvedColor];
   if (resolved != nil) {
      NSColor *rgb = [resolved colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
      if (rgb == nil) rgb = [resolved colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
      if (rgb != nil) { [rgb getRed:red green:green blue:blue alpha:alpha]; return; }
   }
   [NSException raise:NSInvalidArgumentException format:@"-getRed not valid for the NSColor Catalog color: %@ %@; need to first convert colorspace.",_catalogName,_colorName];
}

-(void)getHue:(CGFloat *)huep saturation:(CGFloat *)saturationp brightness:(CGFloat *)brightnessp alpha:(CGFloat *)alphap {
   NSColor *resolved = [[self _resolvedColor] colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
   if (resolved != nil) { [resolved getHue:huep saturation:saturationp brightness:brightnessp alpha:alphap]; return; }
   [NSException raise:NSInvalidArgumentException format:@"-getHue not valid for the NSColor Catalog color: %@ %@; need to first convert colorspace.",_catalogName,_colorName];
}

-(void)getCyan:(CGFloat *)cyan magenta:(CGFloat *)magenta yellow:(CGFloat *)yellow black:(CGFloat *)black alpha:(CGFloat *)alpha {
   NSColor *resolved = [[self _resolvedColor] colorUsingColorSpaceName:NSDeviceCMYKColorSpace];
   if (resolved != nil) { [resolved getCyan:cyan magenta:magenta yellow:yellow black:black alpha:alpha]; return; }
   [NSException raise:NSInvalidArgumentException format:@"-getCyan not valid for the NSColor Catalog color: %@ %@; need to first convert colorspace.",_catalogName,_colorName];
}

@end
