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
   if (cls != Nil && [cls respondsToSelector:@selector(currentAppearance)]) {
      id app = [cls performSelector:@selector(currentAppearance)];
      if (app != nil && [app respondsToSelector:@selector(name)]) {
         NSString *name = [app performSelector:@selector(name)];
         if (name != nil && [name rangeOfString:@"Dark"].location != NSNotFound)
            return YES;
      }
   }
   return NO;
}

-(NSColor *)_resolvedColor {
   if ([_catalogName isEqualToString:@"System"] && _colorName != nil) {
      BOOL dark = _edenCurrentAppearanceIsDark();
      if ([_colorName isEqualToString:@"windowBackgroundColor"])
         return dark ? [NSColor colorWithSRGBRed:50.0/255.0 green:50.0/255.0 blue:50.0/255.0 alpha:1.0]
                     : [NSColor colorWithSRGBRed:236.0/255.0 green:236.0/255.0 blue:236.0/255.0 alpha:1.0];
      if ([_colorName isEqualToString:@"controlBackgroundColor"] ||
          [_colorName isEqualToString:@"textBackgroundColor"])
         return dark ? [NSColor colorWithSRGBRed:30.0/255.0 green:30.0/255.0 blue:30.0/255.0 alpha:1.0]
                     : [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:1.0];
      if ([_colorName isEqualToString:@"underPageBackgroundColor"])
         return dark ? [NSColor colorWithSRGBRed:40.0/255.0 green:40.0/255.0 blue:40.0/255.0 alpha:1.0]
                     : [NSColor colorWithSRGBRed:236.0/255.0 green:236.0/255.0 blue:236.0/255.0 alpha:1.0];
      if ([_colorName isEqualToString:@"labelColor"] ||
          [_colorName isEqualToString:@"controlTextColor"])
         return dark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:216.0/255.0]
                     : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:216.0/255.0];
      if ([_colorName isEqualToString:@"secondaryLabelColor"])
         return dark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:140.0/255.0]
                     : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:127.0/255.0];
      if ([_colorName isEqualToString:@"tertiaryLabelColor"])
         return dark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:64.0/255.0]
                     : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:64.0/255.0];
      if ([_colorName isEqualToString:@"quaternaryLabelColor"] ||
          [_colorName isEqualToString:@"separatorColor"])
         return dark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:26.0/255.0]
                     : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:26.0/255.0];
      if ([_colorName isEqualToString:@"textColor"])
         return dark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:1.0]
                     : [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:1.0];
      if ([_colorName isEqualToString:@"gridColor"])
         return dark ? [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:26.0/255.0]
                     : [NSColor colorWithSRGBRed:230.0/255.0 green:230.0/255.0 blue:230.0/255.0 alpha:1.0];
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
