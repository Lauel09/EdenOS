/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSColor_catalog.h>
#import <AppKit/NSColorList.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSAppearance.h>
#import <CoreUI/HarmonyTheme.h>

@interface NSColor(NSAppKitPrivate)
-(CGColorRef)CGColorRef;
@end

void NSColorSetCatalogColor(NSString *catalogName,NSString *colorName,NSColor *color);
NSColor *NSColorGetCatalogColor(NSString *catalogName,NSString *colorName);

@implementation NSColor_catalog

-(id)initWithCatalogName:(NSString *)catalogName colorName:(NSString *)colorName color:(NSColor *)color {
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

static inline NSColor *_edenSRGB(double r, double g, double b, double a) {
   return [NSColor colorWithSRGBRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a];
}

static NSColor *_edenHarmonyTokenColor(CUIHarmonyThemeFamily family,
                                       CUIHarmonyAppearance appearance,
                                       CUIHarmonyAccent accent,
                                       const char *tokenName,
                                       double alphaScale) {
   double r = 0.0, g = 0.0, b = 0.0, a = 1.0;
   if (tokenName != NULL && CUIHarmonyThemeCopyColor(family, appearance, accent, tokenName, &r, &g, &b, &a)) {
      return _edenSRGB(r, g, b, a * alphaScale);
   }
   return nil;
}

static NSColor *_edenHarmonyAccentPaletteColor(CUIHarmonyAccent accent,
                                               CUIHarmonyAppearance appearance,
                                               bool isFill) {
   double r = 0.0, g = 0.0, b = 0.0, a = 1.0;
   if (CUIHarmonyThemeGetAccentColor(accent, appearance, isFill, &r, &g, &b, &a)) {
      return _edenSRGB(r, g, b, a);
   }
   return nil;
}

-(NSColor *)_resolvedColor {
   if ([_catalogName isEqualToString:@"System"] && _colorName != nil) {
      NSAppearance *app = [NSAppearance currentDrawingAppearance];
      CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
      CUIHarmonyAppearance appearance = app ? (CUIHarmonyAppearance)[app _harmonyAppearanceCode]
                                            : CUIHarmonyAppearanceLight;
      CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

      /* 1. Direct token match in CoreUI HarmonyTheme (covers all primary
       *    semantic tokens, active accent tokens, and system status colors). */
      NSColor *direct = _edenHarmonyTokenColor(family, appearance, accent, [_colorName UTF8String], 1.0);
      if (direct != nil)
         return direct;

      /* 2. Semantic aliases routed through CoreUI HarmonyTheme tokens. */
      if ([_colorName isEqualToString:@"controlTextColor"] ||
          [_colorName isEqualToString:@"headerTextColor"] ||
          [_colorName isEqualToString:@"menuItemTextColor"] ||
          [_colorName isEqualToString:@"windowFrameTextColor"] ||
          [_colorName isEqualToString:@"textColor"] ||
          [_colorName isEqualToString:@"selectedTextColor"] ||
          [_colorName isEqualToString:@"selectedControlTextColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "labelColor", 1.0);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"disabledControlTextColor"] ||
          [_colorName isEqualToString:@"placeholderTextColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "tertiaryLabelColor", 1.0);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"quaternaryLabelColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "tertiaryLabelColor", 0.65);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"alternateSelectedControlTextColor"] ||
          [_colorName isEqualToString:@"selectedMenuItemTextColor"]) {
         return [NSColor whiteColor];
      }
      if ([_colorName isEqualToString:@"textBackgroundColor"] ||
          [_colorName isEqualToString:@"headerColor"] ||
          [_colorName isEqualToString:@"controlColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "controlBackgroundColor", 1.0);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"controlAlternatingRowColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "underPageBackgroundColor", 1.0);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"alternateSelectedControlColor"] ||
          [_colorName isEqualToString:@"selectedMenuItemColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "selectedContentBackgroundColor", 1.0);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"secondarySelectedControlColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "unemphasizedSelectedContentBackgroundColor", 1.0);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"selectedControlColor"] ||
          [_colorName isEqualToString:@"selectedTextBackgroundColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "selectedContentBackgroundColor", 0.30);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"gridColor"] ||
          [_colorName isEqualToString:@"windowFrameColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "separatorColor", 1.0);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"controlShadowColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "separatorColor", 0.55);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"controlDarkShadowColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "separatorColor", 0.85);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"controlHighlightColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "controlBackgroundColor", 0.55);
         if (c != nil) return c;
      }
      if ([_colorName isEqualToString:@"controlLightHighlightColor"]) {
         NSColor *c = _edenHarmonyTokenColor(family, appearance, accent, "controlBackgroundColor", 0.85);
         if (c != nil) return c;
      }

      /* 3. Extended system palette colors mapped via CoreUI Eden accents. */
      if ([_colorName isEqualToString:@"systemTealColor"])
         return _edenHarmonyAccentPaletteColor(CUIHarmonyAccentTeal, appearance, false);
      if ([_colorName isEqualToString:@"systemIndigoColor"])
         return _edenHarmonyAccentPaletteColor(CUIHarmonyAccentIndigo, appearance, false);
      if ([_colorName isEqualToString:@"systemGrayColor"])
         return _edenHarmonyAccentPaletteColor(CUIHarmonyAccentGraphite, appearance, false);
      if ([_colorName isEqualToString:@"systemYellowColor"])
         return _edenHarmonyAccentPaletteColor(CUIHarmonyAccentAmber, appearance, false);
      if ([_colorName isEqualToString:@"systemBrownColor"])
         return _edenHarmonyAccentPaletteColor(CUIHarmonyAccentTerracotta, appearance, false);
      if ([_colorName isEqualToString:@"systemMintColor"])
         return _edenHarmonyAccentPaletteColor(CUIHarmonyAccentSage, appearance, false);
      if ([_colorName isEqualToString:@"systemCyanColor"])
         return _edenHarmonyAccentPaletteColor(CUIHarmonyAccentTeal, appearance, true);
      if ([_colorName isEqualToString:@"systemPurpleColor"])
         return _edenHarmonyAccentPaletteColor(CUIHarmonyAccentIndigo, appearance, true);
      if ([_colorName isEqualToString:@"systemPinkColor"])
         return _edenHarmonyTokenColor(family, appearance, accent, "systemRedColor", 1.0);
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

-(NSString *)catalogNameComponent {
   return _catalogName;
}

-(NSString *)colorNameComponent {
   return _colorName;
}

-(NSString *)localizedCatalogNameComponent {
   return _catalogName;
}

-(NSString *)localizedColorNameComponent {
   return _colorName;
}

- (NSColor *)colorUsingType:(NSColorType)type {
   if (type == NSColorTypeCatalog)
      return self;
   if (type == NSColorTypeComponentBased) {
      NSColor *resolved = [self _resolvedColor];
      if (resolved == nil)
         return nil;
      if ([resolved type] == NSColorTypeComponentBased)
         return resolved;
      return [resolved colorUsingType:NSColorTypeComponentBased];
   }
   return nil;
}

- (NSColor *)colorUsingColorSpace:(NSColorSpace *)space {
   /* SDK NSColor.h: catalog colors resolve their underlying component color
    * lazily before any color-space operation. */
   if (space == nil)
      return nil;
   NSColor *resolved = [self _resolvedColor];
   if (resolved == nil)
      return nil;
   return [resolved colorUsingColorSpace:space];
}

-(NSColor *)colorUsingColorSpaceName:(NSString *)colorSpace device:(NSDictionary *)device {
   if (colorSpace == nil)
    return nil;
   if ([colorSpace isEqualToString:[self colorSpaceName]])
    return self;

   NSColor *resolved = [self _resolvedColor];
   if (resolved == nil)
    return nil;
   if ([colorSpace isEqualToString:[resolved colorSpaceName]])
    return resolved;

   NSColor *result = [resolved colorUsingColorSpaceName:colorSpace device:device];
   if (result == nil)
    NSLog(@"result ==nil %@ %@", _colorName, colorSpace);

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
