/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSColor.h>
#import <AppKit/NSColor_catalog.h>
#import <AppKit/NSColor_CGColor.h>
#import <AppKit/NSColorList.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSBezierPath.h>

#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSAppearance.h>

#import <AppKit/NSPasteboard.h>
#import <AppKit/NSColorSpace.h>
#import <Foundation/NSKeyedArchiver.h>
#import <CoreUI/CoreUI.h>
#import <math.h>

NSString * const NSControlTintDidChangeNotification = @"NSControlTintDidChangeNotification";
NSString * const NSSystemColorsDidChangeNotification = @"NSSystemColorsDidChangeNotification";

/* Apple's ICC transform sRGB -> Generic Gamma 2.2 Gray (host probe:
 * D2-host-values.txt).  Matrix row Y from Apple's sRGB Profile.icc
 * rXYZ/gXYZ/bXYZ; both profiles use the sRGB tone-response curve, so the
 * gray output is encoded with the inverse sRGB curve.  Matches the host
 * within 1.3e-5. */
static CGFloat D2SRGBDecode(CGFloat c) {
    if (c <= 0.04045)
        return c / 12.92;
    return pow((c + 0.055) / 1.055, 2.4);
}

static CGFloat D2SRGBEncode(CGFloat y) {
    if (y <= 0.0031308)
        return 12.92 * y;
    return 1.055 * pow(y, 1.0 / 2.4) - 0.055;
}

static CGFloat D2GrayFromRGB(CGFloat r, CGFloat g, CGFloat b) {
    CGFloat y = 0.2224884033203125 * D2SRGBDecode(r)
              + 0.7168731689453125 * D2SRGBDecode(g)
              + 0.06060791015625   * D2SRGBDecode(b);
    return D2SRGBEncode(y);
}

@interface NSColor(private)
-(NSString *)catalogName;
-(NSString *)colorName;
@end

@interface NSColor_catalog (D2Private)
+ (NSColor *)colorWithCatalogName:(NSString *)catalogName colorName:(NSString *)colorName color:(NSColor *)color;
@end

/* Apple's semantic system colors are dynamic named colors; their Aqua
 * (light) values are host-probed (tools/tests/D2-host-values.txt, 2026-11-26)
 * as 8-bit sRGB components.  The staged System.clr is from an older macOS
 * vintage, so keep the faithful catalog colour *mechanism* but give these
 * names the host's palette.  Fractions are exact n/255 values. */
static NSColor *D2SystemColor(NSString *name, int r, int g, int b, int a)
{
    NSColor *base = [NSColor colorWithSRGBRed:r/255.0 green:g/255.0
                                         blue:b/255.0 alpha:a/255.0];
    return [NSColor_catalog colorWithCatalogName:@"System" colorName:name color:base];
}

@implementation NSColor

/* SDK NSGraphics.h declares it as NSColorSpaceName (NSString *), non-const. */
NSColorSpaceName NSCustomColorSpace = @"NSCustomColorSpace";

+(BOOL)supportsSecureCoding {
   return YES;
}

static void _edenParseComponentBytes(const uint8_t *bytes, NSUInteger length, CGFloat *values, int maxCount) {
   if (bytes == NULL || length == 0)
      return;
   while (length > 0 && bytes[length - 1] == 0)
      length--;
   if (length == 0)
      return;
   NSString *string = [[[NSString alloc] initWithBytes:bytes length:length encoding:NSUTF8StringEncoding] autorelease];
   if (string == nil)
      return;
   NSArray *components = [string componentsSeparatedByString:@" "];
   NSUInteger count = [components count];
   for (NSUInteger i = 0; i < count && (int)i < maxCount; i++) {
      values[i] = (CGFloat)[[components objectAtIndex:i] doubleValue];
   }
}

-(void)encodeWithCoder:(NSCoder *)coder {
   NSString *spaceName = [self colorSpaceName];

   if ([coder allowsKeyedCoding]) {
      if ([spaceName isEqualToString:NSCalibratedRGBColorSpace]) {
         CGFloat r = 0, g = 0, b = 0, a = 1;
         [self getRed:&r green:&g blue:&b alpha:&a];
         [coder encodeInt:1 forKey:@"NSColorSpace"];
         NSString *string = [NSString stringWithFormat:@"%g %g %g %g", (double)r, (double)g, (double)b, (double)a];
         NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
         [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSRGB"];
      } else if ([spaceName isEqualToString:NSDeviceRGBColorSpace]) {
         CGFloat r = 0, g = 0, b = 0, a = 1;
         [self getRed:&r green:&g blue:&b alpha:&a];
         [coder encodeInt:2 forKey:@"NSColorSpace"];
         NSString *string = [NSString stringWithFormat:@"%g %g %g %g", (double)r, (double)g, (double)b, (double)a];
         NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
         [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSRGB"];
      } else if ([spaceName isEqualToString:NSCalibratedWhiteColorSpace]) {
         CGFloat g = 0, a = 1;
         [self getWhite:&g alpha:&a];
         [coder encodeInt:3 forKey:@"NSColorSpace"];
         NSString *string = [NSString stringWithFormat:@"%g %g", (double)g, (double)a];
         NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
         [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSWhite"];
      } else if ([spaceName isEqualToString:NSDeviceWhiteColorSpace]) {
         CGFloat g = 0, a = 1;
         [self getWhite:&g alpha:&a];
         [coder encodeInt:4 forKey:@"NSColorSpace"];
         NSString *string = [NSString stringWithFormat:@"%g %g", (double)g, (double)a];
         NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
         [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSWhite"];
      } else if ([spaceName isEqualToString:NSDeviceCMYKColorSpace]) {
         CGFloat c = 0, m = 0, y = 0, k = 0, a = 1;
         [self getCyan:&c magenta:&m yellow:&y black:&k alpha:&a];
         [coder encodeInt:5 forKey:@"NSColorSpace"];
         NSString *string = [NSString stringWithFormat:@"%g %g %g %g %g", (double)c, (double)m, (double)y, (double)k, (double)a];
         NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
         [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSCMYK"];
      } else if ([spaceName isEqualToString:NSNamedColorSpace]) {
         [coder encodeInt:6 forKey:@"NSColorSpace"];
         [coder encodeObject:[self catalogName] forKey:@"NSCatalogName"];
         [coder encodeObject:[self colorName] forKey:@"NSColorName"];
         [coder encodeObject:[self color] forKey:@"NSColor"];
      } else if ([spaceName isEqualToString:NSCustomColorSpace]) {
         NSColorSpace *cs = [self colorSpace];
         NSInteger n = [self numberOfComponents];
         if (n == 2) {
            CGFloat g = 0, a = 1;
            [self getWhite:&g alpha:&a];
            [coder encodeInt:3 forKey:@"NSColorSpace"];
            NSString *string = [NSString stringWithFormat:@"%g %g", (double)g, (double)a];
            NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
            [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSWhite"];
         } else if (n == 5) {
            CGFloat c = 0, m = 0, y = 0, k = 0, a = 1;
            [self getCyan:&c magenta:&m yellow:&y black:&k alpha:&a];
            [coder encodeInt:5 forKey:@"NSColorSpace"];
            NSString *string = [NSString stringWithFormat:@"%g %g %g %g %g", (double)c, (double)m, (double)y, (double)k, (double)a];
            NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
            [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSCMYK"];
         } else {
            CGFloat r = 0, g = 0, b = 0, a = 1;
            [self getRed:&r green:&g blue:&b alpha:&a];
            [coder encodeInt:1 forKey:@"NSColorSpace"];
            NSString *string = [NSString stringWithFormat:@"%g %g %g %g", (double)r, (double)g, (double)b, (double)a];
            NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
            [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSRGB"];
         }
         if (cs != nil)
            [coder encodeObject:cs forKey:@"NSCustomColorSpace"];
      } else {
         CGFloat r = 0, g = 0, b = 0, a = 1;
         NSColor *rgb = [self colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
         if (rgb != nil)
            [rgb getRed:&r green:&g blue:&b alpha:&a];
         [coder encodeInt:1 forKey:@"NSColorSpace"];
         NSString *string = [NSString stringWithFormat:@"%g %g %g %g", (double)r, (double)g, (double)b, (double)a];
         NSData *data = [string dataUsingEncoding:NSASCIIStringEncoding];
         [coder encodeBytes:[data bytes] length:[data length] forKey:@"NSRGB"];
      }
   } else {
      /* Legacy unkeyed NSArchiver encoding (scalar encodeValueOfObjCType: for full NSArchiver compatibility) */
      int code = 1;
      if ([spaceName isEqualToString:NSCalibratedRGBColorSpace]) {
         CGFloat r = 0, g = 0, b = 0, a = 1;
         [self getRed:&r green:&g blue:&b alpha:&a];
         double dr = (double)r, dg = (double)g, db = (double)b, da = (double)a;
         code = 1;
         [coder encodeValueOfObjCType:@encode(int) at:&code];
         [coder encodeValueOfObjCType:@encode(double) at:&dr];
         [coder encodeValueOfObjCType:@encode(double) at:&dg];
         [coder encodeValueOfObjCType:@encode(double) at:&db];
         [coder encodeValueOfObjCType:@encode(double) at:&da];
      } else if ([spaceName isEqualToString:NSDeviceRGBColorSpace]) {
         CGFloat r = 0, g = 0, b = 0, a = 1;
         [self getRed:&r green:&g blue:&b alpha:&a];
         double dr = (double)r, dg = (double)g, db = (double)b, da = (double)a;
         code = 2;
         [coder encodeValueOfObjCType:@encode(int) at:&code];
         [coder encodeValueOfObjCType:@encode(double) at:&dr];
         [coder encodeValueOfObjCType:@encode(double) at:&dg];
         [coder encodeValueOfObjCType:@encode(double) at:&db];
         [coder encodeValueOfObjCType:@encode(double) at:&da];
      } else if ([spaceName isEqualToString:NSCalibratedWhiteColorSpace]) {
         CGFloat g = 0, a = 1;
         [self getWhite:&g alpha:&a];
         double dg = (double)g, da = (double)a;
         code = 3;
         [coder encodeValueOfObjCType:@encode(int) at:&code];
         [coder encodeValueOfObjCType:@encode(double) at:&dg];
         [coder encodeValueOfObjCType:@encode(double) at:&da];
      } else if ([spaceName isEqualToString:NSDeviceWhiteColorSpace]) {
         CGFloat g = 0, a = 1;
         [self getWhite:&g alpha:&a];
         double dg = (double)g, da = (double)a;
         code = 4;
         [coder encodeValueOfObjCType:@encode(int) at:&code];
         [coder encodeValueOfObjCType:@encode(double) at:&dg];
         [coder encodeValueOfObjCType:@encode(double) at:&da];
      } else if ([spaceName isEqualToString:NSDeviceCMYKColorSpace]) {
         CGFloat c = 0, m = 0, y = 0, k = 0, a = 1;
         [self getCyan:&c magenta:&m yellow:&y black:&k alpha:&a];
         double dc = (double)c, dm = (double)m, dy = (double)y, dk = (double)k, da = (double)a;
         code = 5;
         [coder encodeValueOfObjCType:@encode(int) at:&code];
         [coder encodeValueOfObjCType:@encode(double) at:&dc];
         [coder encodeValueOfObjCType:@encode(double) at:&dm];
         [coder encodeValueOfObjCType:@encode(double) at:&dy];
         [coder encodeValueOfObjCType:@encode(double) at:&dk];
         [coder encodeValueOfObjCType:@encode(double) at:&da];
      } else if ([spaceName isEqualToString:NSNamedColorSpace]) {
         code = 6;
         [coder encodeValueOfObjCType:@encode(int) at:&code];
         [coder encodeObject:[self catalogName]];
         [coder encodeObject:[self colorName]];
         [coder encodeObject:[self color]];
      } else if ([spaceName isEqualToString:NSCustomColorSpace]) {
         NSInteger n = [self numberOfComponents];
         if (n == 2) {
            CGFloat g = 0, a = 1;
            [self getWhite:&g alpha:&a];
            double dg = (double)g, da = (double)a;
            code = 7;
            [coder encodeValueOfObjCType:@encode(int) at:&code];
            [coder encodeValueOfObjCType:@encode(double) at:&dg];
            [coder encodeValueOfObjCType:@encode(double) at:&da];
         } else {
            CGFloat r = 0, g = 0, b = 0, a = 1;
            [self getRed:&r green:&g blue:&b alpha:&a];
            double dr = (double)r, dg = (double)g, db = (double)b, da = (double)a;
            code = 8;
            [coder encodeValueOfObjCType:@encode(int) at:&code];
            [coder encodeValueOfObjCType:@encode(double) at:&dr];
            [coder encodeValueOfObjCType:@encode(double) at:&dg];
            [coder encodeValueOfObjCType:@encode(double) at:&db];
            [coder encodeValueOfObjCType:@encode(double) at:&da];
         }
      } else {
         CGFloat r = 0, g = 0, b = 0, a = 1;
         NSColor *rgb = [self colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
         if (rgb != nil)
            [rgb getRed:&r green:&g blue:&b alpha:&a];
         double dr = (double)r, dg = (double)g, db = (double)b, da = (double)a;
         code = 1;
         [coder encodeValueOfObjCType:@encode(int) at:&code];
         [coder encodeValueOfObjCType:@encode(double) at:&dr];
         [coder encodeValueOfObjCType:@encode(double) at:&dg];
         [coder encodeValueOfObjCType:@encode(double) at:&db];
         [coder encodeValueOfObjCType:@encode(double) at:&da];
      }
   }
}

-(Class)classForCoder {
	return objc_lookUpClass("NSColor");
}

-initWithCoder:(NSCoder *)coder {
   NSColor *result = nil;

   if ([coder allowsKeyedCoding]) {
      int colorSpace = [coder decodeIntForKey:@"NSColorSpace"];
      NSColorSpace *customSpace = nil;
      if ([coder containsValueForKey:@"NSCustomColorSpace"]) {
         customSpace = [coder decodeObjectOfClass:[NSColorSpace class] forKey:@"NSCustomColorSpace"];
      }

      switch (colorSpace) {
         case 1: {
            NSUInteger length = 0;
            const uint8_t *rgb = [coder decodeBytesForKey:@"NSRGB" returnedLength:&length];
            CGFloat values[4] = {0, 0, 0, 1};
            _edenParseComponentBytes(rgb, length, values, 4);
            if (customSpace != nil)
               result = [NSColor colorWithColorSpace:customSpace components:values count:4];
            else
               result = [NSColor colorWithCalibratedRed:values[0] green:values[1] blue:values[2] alpha:values[3]];
            break;
         }
         case 2: {
            NSUInteger length = 0;
            const uint8_t *rgb = [coder decodeBytesForKey:@"NSRGB" returnedLength:&length];
            CGFloat values[4] = {0, 0, 0, 1};
            _edenParseComponentBytes(rgb, length, values, 4);
            result = [NSColor colorWithDeviceRed:values[0] green:values[1] blue:values[2] alpha:values[3]];
            break;
         }
         case 3: {
            NSUInteger length = 0;
            const uint8_t *white = [coder decodeBytesForKey:@"NSWhite" returnedLength:&length];
            CGFloat values[2] = {0, 1};
            _edenParseComponentBytes(white, length, values, 2);
            if (customSpace != nil)
               result = [NSColor colorWithColorSpace:customSpace components:values count:2];
            else
               result = [NSColor colorWithCalibratedWhite:values[0] alpha:values[1]];
            break;
         }
         case 4: {
            NSUInteger length = 0;
            const uint8_t *white = [coder decodeBytesForKey:@"NSWhite" returnedLength:&length];
            CGFloat values[2] = {0, 1};
            _edenParseComponentBytes(white, length, values, 2);
            result = [NSColor colorWithDeviceWhite:values[0] alpha:values[1]];
            break;
         }
         case 5: {
            NSUInteger length = 0;
            const uint8_t *cmyk = [coder decodeBytesForKey:@"NSCMYK" returnedLength:&length];
            CGFloat values[5] = {0, 0, 0, 0, 1};
            _edenParseComponentBytes(cmyk, length, values, 5);
            result = [NSColor colorWithDeviceCyan:values[0] magenta:values[1] yellow:values[2] black:values[3] alpha:values[4]];
            break;
         }
         case 6: {
            NSString *catalogName = [coder decodeObjectOfClass:[NSString class] forKey:@"NSCatalogName"];
            NSString *colorName = [coder decodeObjectOfClass:[NSString class] forKey:@"NSColorName"];
            NSColor *color = [coder decodeObjectOfClass:[NSColor class] forKey:@"NSColor"];
            result = [NSColor_catalog colorWithCatalogName:catalogName colorName:colorName color:color];
            break;
         }
         default:
            NSLog(@"-[%@ %s] unknown color space %d", [self class], sel_getName(_cmd), colorSpace);
            result = [NSColor blackColor];
            break;
      }
   } else {
      /* Legacy unkeyed NSUnarchiver decoding */
      int code = 0;
      [coder decodeValueOfObjCType:@encode(int) at:&code];
      switch (code) {
         case 1: {
            double dr = 0, dg = 0, db = 0, da = 1;
            [coder decodeValueOfObjCType:@encode(double) at:&dr];
            [coder decodeValueOfObjCType:@encode(double) at:&dg];
            [coder decodeValueOfObjCType:@encode(double) at:&db];
            [coder decodeValueOfObjCType:@encode(double) at:&da];
            result = [NSColor colorWithCalibratedRed:(CGFloat)dr green:(CGFloat)dg blue:(CGFloat)db alpha:(CGFloat)da];
            break;
         }
         case 2: {
            double dr = 0, dg = 0, db = 0, da = 1;
            [coder decodeValueOfObjCType:@encode(double) at:&dr];
            [coder decodeValueOfObjCType:@encode(double) at:&dg];
            [coder decodeValueOfObjCType:@encode(double) at:&db];
            [coder decodeValueOfObjCType:@encode(double) at:&da];
            result = [NSColor colorWithDeviceRed:(CGFloat)dr green:(CGFloat)dg blue:(CGFloat)db alpha:(CGFloat)da];
            break;
         }
         case 3: {
            double dg = 0, da = 1;
            [coder decodeValueOfObjCType:@encode(double) at:&dg];
            [coder decodeValueOfObjCType:@encode(double) at:&da];
            result = [NSColor colorWithCalibratedWhite:(CGFloat)dg alpha:(CGFloat)da];
            break;
         }
         case 4: {
            double dg = 0, da = 1;
            [coder decodeValueOfObjCType:@encode(double) at:&dg];
            [coder decodeValueOfObjCType:@encode(double) at:&da];
            result = [NSColor colorWithDeviceWhite:(CGFloat)dg alpha:(CGFloat)da];
            break;
         }
         case 5: {
            double dc = 0, dm = 0, dy = 0, dk = 0, da = 1;
            [coder decodeValueOfObjCType:@encode(double) at:&dc];
            [coder decodeValueOfObjCType:@encode(double) at:&dm];
            [coder decodeValueOfObjCType:@encode(double) at:&dy];
            [coder decodeValueOfObjCType:@encode(double) at:&dk];
            [coder decodeValueOfObjCType:@encode(double) at:&da];
            result = [NSColor colorWithDeviceCyan:(CGFloat)dc magenta:(CGFloat)dm yellow:(CGFloat)dy black:(CGFloat)dk alpha:(CGFloat)da];
            break;
         }
         case 6: {
            NSString *catalogName = [coder decodeObject];
            NSString *colorName = [coder decodeObject];
            NSColor *color = [coder decodeObject];
            result = [NSColor_catalog colorWithCatalogName:catalogName colorName:colorName color:color];
            break;
         }
         case 7: {
            double dg = 0, da = 1;
            [coder decodeValueOfObjCType:@encode(double) at:&dg];
            [coder decodeValueOfObjCType:@encode(double) at:&da];
            result = [NSColor colorWithGenericGamma22White:(CGFloat)dg alpha:(CGFloat)da];
            break;
         }
         case 8: {
            double dr = 0, dg = 0, db = 0, da = 1;
            [coder decodeValueOfObjCType:@encode(double) at:&dr];
            [coder decodeValueOfObjCType:@encode(double) at:&dg];
            [coder decodeValueOfObjCType:@encode(double) at:&db];
            [coder decodeValueOfObjCType:@encode(double) at:&da];
            result = [NSColor colorWithSRGBRed:(CGFloat)dr green:(CGFloat)dg blue:(CGFloat)db alpha:(CGFloat)da];
            break;
         }
         default:
            result = [NSColor blackColor];
            break;
      }
   }

   [self release];
   return [result retain];
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

+(NSColor *)alternateSelectedControlColor {
    return D2SystemColor(@"selectedContentBackgroundColor", 0, 99, 225, 255);
}

+(NSColor *)alternateSelectedControlTextColor {
    return D2SystemColor(@"alternateSelectedControlTextColor", 255, 255, 255, 255);
}

+ (NSColor *)keyboardFocusIndicatorColor {
    return D2SystemColor(@"keyboardFocusIndicatorColor", 0, 122, 255, 128);
}

+(NSColor *)highlightColor {
   return D2SystemColor(@"highlightColor", 255, 255, 255, 255);
}

+(NSColor *)shadowColor {
   return D2SystemColor(@"shadowColor", 0, 0, 0, 255);
}

+(NSColor *)gridColor {
   return D2SystemColor(@"gridColor", 230, 230, 230, 255);
}

+(NSColor *)controlColor {
   return D2SystemColor(@"controlColor", 255, 255, 255, 255);
}

+(NSColor *)selectedControlColor {
   return D2SystemColor(@"selectedControlColor", 179, 215, 255, 255);
}

+(NSColor *)secondarySelectedControlColor {
    return D2SystemColor(@"secondarySelectedControlColor", 220, 220, 220, 255);
}

+(NSColor *)controlTextColor {
   return D2SystemColor(@"controlTextColor", 0, 0, 0, 216);
}

+(NSColor *)selectedControlTextColor {
   return D2SystemColor(@"selectedControlTextColor", 0, 0, 0, 216);
}

+(NSColor *)disabledControlTextColor {
   return D2SystemColor(@"disabledControlTextColor", 0, 0, 0, 66);
}

+(NSColor *)controlBackgroundColor {
   return D2SystemColor(@"controlBackgroundColor", 255, 255, 255, 255);
}

+(NSColor *)controlDarkShadowColor {
   return D2SystemColor(@"controlDarkShadowColor", 0, 0, 0, 64);
}

+(NSColor *)controlHighlightColor {
   return D2SystemColor(@"controlHighlightColor", 255, 255, 255, 180);
}

+(NSColor *)controlLightHighlightColor {
   return D2SystemColor(@"controlLightHighlightColor", 255, 255, 255, 255);
}

+(NSColor *)controlShadowColor {
   return D2SystemColor(@"controlShadowColor", 0, 0, 0, 40);
}

// overwrite this, if you need a different set of alternating background colors
// NOTE: the list may contain more then two colors
+(NSArray *)controlAlternatingRowBackgroundColors {
   return [NSArray arrayWithObjects:
    [NSColor controlBackgroundColor],
    D2SystemColor(@"controlAlternatingRowColor", 244, 245, 245, 255),
    nil];
}

+(NSArray *)alternatingContentBackgroundColors {
   return [self controlAlternatingRowBackgroundColors];
}

+(NSColor *)textColor {
   return D2SystemColor(@"textColor", 0, 0, 0, 255);
}

+(NSColor *)textBackgroundColor {
   return D2SystemColor(@"textBackgroundColor", 255, 255, 255, 255);
}

+(NSColor *)selectedTextColor {
   return D2SystemColor(@"selectedTextColor", 0, 0, 0, 255);
}

+(NSColor *)selectedTextBackgroundColor {
   return D2SystemColor(@"selectedTextBackgroundColor", 179, 215, 255, 255);
}

+(NSColor *)headerColor {
   return D2SystemColor(@"headerColor", 255, 255, 255, 255);
}

+(NSColor *)headerTextColor {
   return D2SystemColor(@"headerTextColor", 0, 0, 0, 216);
}

+(NSColor *)scrollBarColor {
   return [NSColor colorWithCatalogName:@"System" colorName:@"scrollBarColor"];
}

+(NSColor *)knobColor {
   return [NSColor colorWithCatalogName:@"System" colorName:@"knobColor"];
}

+(NSColor *)selectedKnobColor {
   return [NSColor colorWithCatalogName:@"System" colorName:@"selectedKnobColor"];
}

+(NSColor *)windowBackgroundColor {
   return D2SystemColor(@"windowBackgroundColor", 236, 236, 236, 255);
}

+(NSColor *)windowFrameColor {
    return D2SystemColor(@"windowFrameColor", 170, 170, 170, 255);
}

+(NSColor *)windowFrameTextColor {
    return D2SystemColor(@"windowFrameTextColor", 28, 28, 30, 255);
}

+ (NSColor *)selectedMenuItemColor {
    return D2SystemColor(@"selectedContentBackgroundColor", 0, 99, 225, 255);
}

+ (NSColor *)selectedMenuItemTextColor {
    return D2SystemColor(@"selectedMenuItemTextColor", 255, 255, 255, 255);
}

+(NSColor *)menuBackgroundColor {
   return D2SystemColor(@"menuBackgroundColor", 246, 246, 246, 245);
}

+(NSColor *)mainMenuBarColor {
   return [NSColor windowBackgroundColor];
}

+(NSColor *)menuItemTextColor {
   return D2SystemColor(@"menuItemTextColor", 0, 0, 0, 216);
}

+(NSColor *)systemRedColor { return D2SystemColor(@"systemRedColor", 255, 59, 48, 255); }
+(NSColor *)systemGreenColor { return D2SystemColor(@"systemGreenColor", 40, 205, 65, 255); }
+(NSColor *)systemBlueColor { return D2SystemColor(@"systemBlueColor", 0, 122, 255, 255); }
+(NSColor *)systemOrangeColor { return D2SystemColor(@"systemOrangeColor", 255, 149, 0, 255); }
+(NSColor *)systemYellowColor { return D2SystemColor(@"systemYellowColor", 255, 204, 0, 255); }
+(NSColor *)systemBrownColor { return D2SystemColor(@"systemBrownColor", 162, 132, 94, 255); }
+(NSColor *)systemPinkColor { return D2SystemColor(@"systemPinkColor", 255, 45, 85, 255); }
+(NSColor *)systemPurpleColor { return D2SystemColor(@"systemPurpleColor", 175, 82, 222, 255); }
+(NSColor *)systemGrayColor { return D2SystemColor(@"systemGrayColor", 142, 142, 147, 255); }
+(NSColor *)systemTealColor { return D2SystemColor(@"systemTealColor", 89, 173, 196, 255); }
+(NSColor *)systemIndigoColor { return D2SystemColor(@"systemIndigoColor", 88, 86, 214, 255); }
+(NSColor *)systemMintColor { return D2SystemColor(@"systemMintColor", 0, 199, 190, 255); }
+(NSColor *)systemCyanColor { return D2SystemColor(@"systemCyanColor", 50, 173, 230, 255); }
+(NSColor *)labelColor { return D2SystemColor(@"labelColor", 0, 0, 0, 216); }
+(NSColor *)secondaryLabelColor { return D2SystemColor(@"secondaryLabelColor", 0, 0, 0, 127); }
+(NSColor *)tertiaryLabelColor { return D2SystemColor(@"tertiaryLabelColor", 0, 0, 0, 66); }
+(NSColor *)quaternaryLabelColor { return D2SystemColor(@"quaternaryLabelColor", 0, 0, 0, 26); }
+(NSColor *)placeholderTextColor { return D2SystemColor(@"placeholderTextColor", 0, 0, 0, 64); }
+(NSColor *)separatorColor { return D2SystemColor(@"separatorColor", 0, 0, 0, 26); }
+(NSColor *)underPageBackgroundColor { return D2SystemColor(@"underPageBackgroundColor", 226, 226, 228, 255); }
+(NSColor *)controlAccentColor { return D2SystemColor(@"controlAccentColor", 0, 122, 255, 255); }

+ (NSControlTint)currentControlTint {
    if ((CUIHarmonyAccent)[NSAppearance _harmonyAccent] == CUIHarmonyAccentGraphite)
        return NSGraphiteControlTint;
    return NSBlueControlTint;
}

+ (NSColor *)colorForControlTint:(NSControlTint)controlTint {
    if (controlTint == NSDefaultControlTint)
        controlTint = [self currentControlTint];
    switch (controlTint) {
        case NSBlueControlTint:
            return D2SystemColor(@"blueControlTintColor", 155, 193, 232, 255);
        case NSGraphiteControlTint:
            return D2SystemColor(@"graphiteControlTintColor", 186, 193, 204, 255);
        case NSClearControlTint:
        default:
            return D2SystemColor(@"clearControlTintColor", 209, 209, 209, 255);
    }
}
+(NSColor *)selectedContentBackgroundColor { return D2SystemColor(@"selectedContentBackgroundColor", 0, 99, 225, 255); }
+(NSColor *)unemphasizedSelectedContentBackgroundColor { return D2SystemColor(@"unemphasizedSelectedContentBackgroundColor", 220, 220, 220, 255); }
+(NSColor *)unemphasizedSelectedTextColor { return D2SystemColor(@"unemphasizedSelectedTextColor", 0, 0, 0, 255); }
+(NSColor *)unemphasizedSelectedTextBackgroundColor { return D2SystemColor(@"unemphasizedSelectedTextBackgroundColor", 220, 220, 220, 255); }
+(NSColor *)textInsertionPointColor { return D2SystemColor(@"textInsertionPointColor", 0, 122, 255, 255); }
+(NSColor *)linkColor { return D2SystemColor(@"linkColor", 0, 104, 218, 255); }
+(NSColor *)findHighlightColor { return D2SystemColor(@"findHighlightColor", 255, 255, 0, 255); }

/* Apple's standard colors: SDK NSColor.h lines 176-192 give fixed components
 * and, for apps built against the 10.13+ SDK, sRGB / genericGamma22Gray
 * color spaces (host probe: D2-host-values.txt).  Grays use gamma22 and
 * chromatic colors use sRGB; both report NSCustomColorSpace as their
 * -colorSpaceName.  The device constructors remain for explicit device use. */
+(NSColor *)clearColor {
   return [NSColor colorWithGenericGamma22White:0.0 alpha:0.0];
}

+(NSColor *)darkGrayColor {
   return [NSColor colorWithGenericGamma22White:1.0/3.0 alpha:1.0];
}

+(NSColor *)grayColor {
   return [NSColor colorWithGenericGamma22White:0.5 alpha:1.0];
}

+(NSColor *)lightGrayColor {
   return [NSColor colorWithGenericGamma22White:2.0/3.0 alpha:1.0];
}

+(NSColor *)blackColor {
   return [NSColor colorWithGenericGamma22White:0.0 alpha:1.0];
}

+(NSColor *)blueColor {
   return [NSColor colorWithSRGBRed:0 green:0 blue:1 alpha:1.0];
}

+(NSColor *)brownColor {
   return [NSColor colorWithSRGBRed:0.6 green:0.4 blue:0.2 alpha:1.0];
}

+(NSColor *)cyanColor {
   return [NSColor colorWithSRGBRed:0 green:1 blue:1 alpha:1.0];
}

+(NSColor *)greenColor {
   return [NSColor colorWithSRGBRed:0 green:1 blue:0 alpha:1.0];
}

+(NSColor *)magentaColor {
   return [NSColor colorWithSRGBRed:1 green:0 blue:1 alpha:1.0];
}

+(NSColor *)orangeColor {
   return [NSColor colorWithSRGBRed:1 green:0.5 blue:0 alpha:1.0];
}

+(NSColor *)purpleColor {
   return [NSColor colorWithSRGBRed:0.5 green:0 blue:0.5 alpha:1.0];
}

+(NSColor *)redColor {
   return [NSColor colorWithSRGBRed:1 green:0 blue:0 alpha:1.0];
}

+(NSColor *)yellowColor {
   return [NSColor colorWithSRGBRed:1 green:1 blue:0 alpha:1.0];
}

+(NSColor *)whiteColor {
   return [NSColor colorWithGenericGamma22White:1.0 alpha:1.0];
}

+(NSColor *)colorWithDeviceWhite:(CGFloat)white alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithGray:white alpha:alpha spaceName:NSDeviceWhiteColorSpace];
}

+(NSColor *)colorWithDeviceRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithRed:red green:green blue:blue alpha:alpha spaceName:NSDeviceRGBColorSpace];
}

+(NSColor *)colorWithDeviceHue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithHue:hue saturation:saturation brightness:brightness alpha:alpha spaceName:NSDeviceRGBColorSpace];
}

+(NSColor *)colorWithDeviceCyan:(CGFloat)cyan magenta:(CGFloat)magenta yellow:(CGFloat)yellow black:(CGFloat)black alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithCyan:cyan magenta:magenta yellow:yellow black:black alpha:alpha spaceName:NSDeviceCMYKColorSpace];
}

+(NSColor *)colorWithCalibratedWhite:(CGFloat)white alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithGray:white alpha:alpha spaceName:NSCalibratedWhiteColorSpace];
}

+(NSColor *)colorWithCalibratedRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithRed:red green:green blue:blue alpha:alpha spaceName:NSCalibratedRGBColorSpace];
}

+(NSColor *)colorWithCalibratedHue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithHue:hue saturation:saturation brightness:brightness alpha:alpha spaceName:NSCalibratedRGBColorSpace];
}

/* SDK NSColor.h lines 85-92: sRGB / gamma22 / P3 constructors.  Ravyn's
 * CoreGraphics has no sRGB CG space, so the CGColor is the deviceRGB/
 * deviceGray equivalent; NSCustomColorSpace plus the component count tells
 * -colorSpace which named NSColorSpace to report (host probe: D2-values). */
+(NSColor *)colorWithSRGBRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithRed:red green:green blue:blue alpha:alpha spaceName:NSCustomColorSpace];
}

+(NSColor *)colorWithGenericGamma22White:(CGFloat)white alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithGray:white alpha:alpha spaceName:NSCustomColorSpace];
}

+(NSColor *)colorWithDisplayP3Red:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha {
   return [NSColor_CGColor colorWithRed:red green:green blue:blue alpha:alpha spaceName:NSCustomColorSpace];
}

+(NSColor *)colorWithColorSpace:(NSColorSpace *)space components:(const CGFloat *)components count:(NSInteger)count {
    if (space == nil || components == NULL || count < 1)
        return nil;
    CGFloat alpha = (count > 3) ? components[3] : 1.0;
    NSInteger kind = [space _d2Kind];

    if ([space colorSpaceModel] == NSColorSpaceModelGray) {
        CGFloat white = components[0];
        if (kind == D2SpaceDeviceGray)
            return [NSColor colorWithDeviceWhite:white alpha:alpha];
        if (kind == D2SpaceGenericGray)
            return [NSColor colorWithCalibratedWhite:white alpha:alpha];
        return [NSColor colorWithGenericGamma22White:white alpha:alpha];
    }
    if (count < 3)
        return nil;
    if (kind == D2SpaceDeviceRGB)
        return [NSColor colorWithDeviceRed:components[0] green:components[1]
                                      blue:components[2] alpha:alpha];
    if (kind == D2SpaceGenericRGB)
        return [NSColor colorWithCalibratedRed:components[0] green:components[1]
                                          blue:components[2] alpha:alpha];
    return [NSColor colorWithSRGBRed:components[0] green:components[1]
                                blue:components[2] alpha:alpha];
}

/* Apple: named/system colors come from the System/Basic/Web .clr catalogs
 * (System/Library/Colors), loaded through NSColorList (SDK NSColorList.h:
 * availableColorLists, colorListNamed:).  There is no in-process color table. */

static NSColor *_edenSystemCatalogColorNamed(NSString *colorName) {
    if (colorName == nil || [colorName length] == 0)
        return nil;
    /* Resolve known NSColor System catalog selectors so modern dynamic
     * system colors match host macOS even when absent from System.clr. */
    static NSString *const kSystemColorNames[] = {
        @"alternateSelectedControlColor", @"alternateSelectedControlTextColor",
        @"controlAccentColor", @"controlBackgroundColor", @"controlColor",
        @"controlDarkShadowColor", @"controlHighlightColor",
        @"controlLightHighlightColor", @"controlShadowColor",
        @"controlTextColor", @"disabledControlTextColor",
        @"findHighlightColor", @"gridColor", @"headerColor",
        @"headerTextColor", @"highlightColor", @"keyboardFocusIndicatorColor",
        @"labelColor", @"linkColor", @"menuBackgroundColor",
        @"menuItemTextColor", @"placeholderTextColor",
        @"quaternaryLabelColor", @"secondaryLabelColor",
        @"secondarySelectedControlColor", @"selectedContentBackgroundColor",
        @"selectedControlColor", @"selectedControlTextColor",
        @"selectedMenuItemColor", @"selectedMenuItemTextColor",
        @"selectedTextBackgroundColor", @"selectedTextColor",
        @"separatorColor", @"shadowColor", @"systemBlueColor",
        @"systemBrownColor", @"systemCyanColor", @"systemGrayColor",
        @"systemGreenColor", @"systemIndigoColor", @"systemMintColor",
        @"systemOrangeColor", @"systemPinkColor", @"systemPurpleColor",
        @"systemRedColor", @"systemTealColor", @"systemYellowColor",
        @"tertiaryLabelColor", @"textBackgroundColor", @"textColor",
        @"textInsertionPointColor", @"underPageBackgroundColor",
        @"unemphasizedSelectedContentBackgroundColor",
        @"unemphasizedSelectedTextBackgroundColor",
        @"unemphasizedSelectedTextColor", @"windowBackgroundColor",
        @"windowFrameColor", @"windowFrameTextColor"
    };
    size_t count = sizeof(kSystemColorNames) / sizeof(kSystemColorNames[0]);
    for (size_t i = 0; i < count; i++) {
        if ([colorName isEqualToString:kSystemColorNames[i]]) {
            SEL sel = NSSelectorFromString(colorName);
            if (sel != NULL && [NSColor respondsToSelector:sel]) {
                id resolved = [NSColor performSelector:sel];
                if ([resolved isKindOfClass:[NSColor class]])
                    return (NSColor *)resolved;
            }
            break;
        }
    }
    return nil;
}

+(NSColor *)colorWithCatalogName:(NSString *)catalogName colorName:(NSString *)colorName {
    if (catalogName == nil || colorName == nil)
        return nil;

    if ([catalogName isEqualToString:@"System"]) {
        NSColor *sysColor = _edenSystemCatalogColorNamed(colorName);
        if (sysColor != nil)
            return sysColor;
    }

    NSColorList *list = [NSColorList colorListNamed:catalogName];
    if(!list) {
        return nil;
    }

    NSColor *color = [list colorWithKey:colorName];
    if(!color) {
        return nil;
    }

    // Resolve any alias chain to its underlying component color while
    // preserving the NSColor_catalog wrapper (NSNamedColorSpace / Catalog type).
    NSColor *resolved = color;
    int depth = 0;
    while([resolved isKindOfClass:[NSColor_catalog class]] && depth < 8) {
        NSColor *inner = [(NSColor_catalog *)resolved color];
        if (inner == nil || inner == resolved)
            break;
        resolved = inner;
        depth++;
    }

    if ([color isKindOfClass:[NSColor_catalog class]] &&
        [[(NSColor_catalog *)color catalogName] isEqualToString:catalogName] &&
        [[(NSColor_catalog *)color colorName] isEqualToString:colorName]) {
        return color;
    }

    return [NSColor_catalog colorWithCatalogName:catalogName colorName:colorName color:resolved];
}

+(NSColor *)colorWithCGColor:(CGColorRef)cgColor {
    if (cgColor == NULL)
        return nil;
    return [NSColor_CGColor colorWithColorRef:cgColor spaceName:NSCustomColorSpace];
}

+(NSColor *)colorNamed:(NSString *)name {
    return [self colorNamed:name bundle:nil];
}

+(NSColor *)colorNamed:(NSString *)name bundle:(NSBundle *)bundle {
    if (name == nil || [name length] == 0)
        return nil;
    NSBundle *targetBundle = (bundle != nil) ? bundle : [NSBundle mainBundle];
    NSString *resPath = [targetBundle resourcePath];
    if (resPath != nil) {
        NSString *carPath = [resPath stringByAppendingPathComponent:@"Assets.car"];
        if ([[NSFileManager defaultManager] fileExistsAtPath:carPath]) {
            CUICatalog *cui = [[[CUICatalog alloc] initWithURL:[NSURL fileURLWithPath:carPath] error:NULL] autorelease];
            CUINamedColor *named = [cui colorWithName:name displayGamut:CUIDisplayGamutSRGB];
            if (named != nil) {
                CGColorRef cg = [named cgColor];
                if (cg != NULL)
                    return [NSColor colorWithCGColor:cg];
                return [NSColor colorWithSRGBRed:[named redComponent]
                                           green:[named greenComponent]
                                            blue:[named blueComponent]
                                           alpha:[named alphaComponent]];
            }
        }
    }
    return nil;
}

+(NSColor *)colorFromPasteboard:(NSPasteboard *)pasteboard {
   NSData *data=[pasteboard dataForType:NSColorPboardType];

   return [NSKeyedUnarchiver unarchiveObjectWithData:data];
}

static void drawPattern(void *info,CGContextRef cgContext){
   NSImage *image=(NSImage *)info;
   NSSize   size=[image size];
   NSGraphicsContext *context=[NSGraphicsContext graphicsContextWithGraphicsPort:cgContext flipped:NO];
   
   [NSGraphicsContext saveGraphicsState];
   [NSGraphicsContext setCurrentContext:context];
   [image drawInRect:NSMakeRect(0,0,size.width,size.height) fromRect:NSZeroRect operation:NSCompositeCopy fraction:1.0];
   [NSGraphicsContext restoreGraphicsState];
}

static void releasePatternInfo(void *info){
   [(NSImage *)info release];
}

+(NSColor *)colorWithPatternImage:(NSImage *)image {
   NSSize       size=[image size];
   CGPatternCallbacks callbacks={0,drawPattern,releasePatternInfo};
   [image retain];
   CGPatternRef    pattern=CGPatternCreate(image,CGRectMake(0,0,size.width,size.height),CGAffineTransformIdentity,size.width,size.height,kCGPatternTilingNoDistortion,YES,&callbacks);
   CGColorSpaceRef colorSpace=CGColorSpaceCreateDeviceRGB();
   CGFloat         components[4]={1,1,1,1};
   CGColorRef      cgColor=CGColorCreateWithPattern(colorSpace,pattern,components);
   
   NSColor *result=[[[NSColor_CGColor alloc] initWithColorRef:cgColor spaceName:NSPatternColorSpace] autorelease];
   
   CGColorRelease(cgColor);
   CGColorSpaceRelease(colorSpace);
   CGPatternRelease(pattern);
   
   return result;
}

-(NSString *)colorSpaceName {
   NSInvalidAbstractInvocation();
   return nil;
}

/* SDK NSColor.h type/colorSpace: derive from the legacy -colorSpaceName so
 * every subclass (component, catalog, pattern) reports the SDK value. */
-(NSColorType)type {
   NSString *name=[self colorSpaceName];
   if([name isEqualToString:NSNamedColorSpace])
      return NSColorTypeCatalog;
   if([name isEqualToString:NSPatternColorSpace])
      return NSColorTypePattern;
   return NSColorTypeComponentBased;
}

-(NSColor *)colorUsingType:(NSColorType)type {
   if([self type]==type)
      return self;
   return nil;
}

-(NSColorSpace *)colorSpace {
   NSString *name=[self colorSpaceName];

   if([name isEqualToString:NSDeviceRGBColorSpace])
      return [NSColorSpace deviceRGBColorSpace];
   if([name isEqualToString:NSDeviceWhiteColorSpace])
      return [NSColorSpace deviceGrayColorSpace];
   if([name isEqualToString:NSDeviceCMYKColorSpace])
      return [NSColorSpace deviceCMYKColorSpace];
   if([name isEqualToString:NSCalibratedRGBColorSpace])
      return [NSColorSpace genericRGBColorSpace];
   if([name isEqualToString:NSCalibratedWhiteColorSpace])
      return [NSColorSpace genericGrayColorSpace];
   if([name isEqualToString:NSCustomColorSpace]) {
      /* sRGB vs gamma22: both are NSCustomColorSpace; the component count
       * distinguishes them (host probe: D2-host-values.txt). */
      if([self numberOfComponents] == 2)
         return [NSColorSpace genericGamma22GrayColorSpace];
      return [NSColorSpace sRGBColorSpace];
   }
   return nil;
}

/* SDK NSColor.h line 161.  sRGB <-> deviceRGB is an identity mapping and
 * gray <-> RGB replicates/luminance-converts, matching the host probe. */
-(NSColor *)colorUsingColorSpace:(NSColorSpace *)space {
   if(space==nil)
      return nil;

   NSColorSpace *source=[self colorSpace];
   if(source==nil)
      return nil;

   NSInteger srcKind=[source _d2Kind];
   NSInteger dstKind=[space _d2Kind];
   if(source==space || (srcKind!=D2SpaceOther && srcKind==dstKind))
      return self;

   BOOL srcGray=(srcKind==D2SpaceGenericGamma22Gray ||
                 srcKind==D2SpaceExtendedGenericGamma22Gray ||
                 srcKind==D2SpaceDeviceGray || srcKind==D2SpaceGenericGray);
   BOOL dstGray=(dstKind==D2SpaceGenericGamma22Gray ||
                 dstKind==D2SpaceExtendedGenericGamma22Gray ||
                 dstKind==D2SpaceDeviceGray || dstKind==D2SpaceGenericGray);

   CGFloat comps[4]={0,0,0,1};
   NSInteger n=[self numberOfComponents];
   if(n>4) n=4;
   [self getComponents:comps];
   CGFloat alpha=(n>1 && (srcGray ? n==2 : n==4)) ? comps[n-1] : 1.0;

   if(dstGray) {
      CGFloat white;
      if(srcGray)
         white=comps[0];
      else
         white=D2GrayFromRGB(comps[0],comps[1],comps[2]);
      if(dstKind==D2SpaceDeviceGray)
         return [NSColor colorWithDeviceWhite:white alpha:alpha];
      if(dstKind==D2SpaceGenericGray)
         return [NSColor colorWithCalibratedWhite:white alpha:alpha];
      return [NSColor colorWithGenericGamma22White:white alpha:alpha];
   }

   CGFloat r,g,b;
   if(srcGray)
      r=g=b=comps[0];
   else {
      r=comps[0]; g=comps[1]; b=comps[2];
   }
   if(dstKind==D2SpaceDeviceRGB)
      return [NSColor colorWithDeviceRed:r green:g blue:b alpha:alpha];
   if(dstKind==D2SpaceGenericRGB)
      return [NSColor colorWithCalibratedRed:r green:g blue:b alpha:alpha];
   return [NSColor colorWithSRGBRed:r green:g blue:b alpha:alpha];
}

-(NSInteger)numberOfComponents {
   NSInvalidAbstractInvocation();
   return 0;
}

-(void)getComponents:(CGFloat *)components {
   NSInvalidAbstractInvocation();
}

-(void)getWhite:(CGFloat *)white alpha:(CGFloat *)alpha {
    NSInvalidAbstractInvocation();
}

-(void)getRed:(CGFloat *)red green:(CGFloat *)green blue:(CGFloat *)blue alpha:(CGFloat *)alpha {
   NSInvalidAbstractInvocation();
}

-(void)getHue:(CGFloat *)hue saturation:(CGFloat *)saturation brightness:(CGFloat *)brightness alpha:(CGFloat *)alpha {
   NSInvalidAbstractInvocation();
}

-(void)getCyan:(CGFloat *)cyan magenta:(CGFloat *)magenta yellow:(CGFloat *)yellow black:(CGFloat *)black alpha:(CGFloat *)alpha {
    NSInvalidAbstractInvocation();
}

-(CGFloat)whiteComponent {
    CGFloat white;

    [self getWhite:&white alpha:NULL];
    return white;
}

-(CGFloat)redComponent {
   CGFloat red;

   [self getRed:&red green:NULL blue:NULL alpha:NULL];

   return red;
}

-(CGFloat)greenComponent {
   CGFloat green;

   [self getRed:NULL green:&green blue:NULL alpha:NULL];

   return green;
}

-(CGFloat)blueComponent {
   CGFloat blue;

   [self getRed:NULL green:NULL blue:&blue alpha:NULL];

   return blue;
}

-(CGFloat)hueComponent {
   CGFloat hue;

   [self getHue:&hue saturation:NULL brightness:NULL alpha:NULL];

   return hue;
}

-(CGFloat)saturationComponent {
   CGFloat saturation;

   [self getHue:NULL saturation:&saturation brightness:NULL alpha:NULL];

   return saturation;
}

-(CGFloat)brightnessComponent {
   CGFloat brightness;

   [self getHue:NULL saturation:NULL brightness:&brightness alpha:NULL];

   return brightness;
}

-(CGFloat)cyanComponent {
    CGFloat cyan;

    [self getCyan:&cyan magenta:NULL yellow:NULL black:NULL alpha:NULL];
    return cyan;
}

-(CGFloat)magentaComponent {
    CGFloat magenta;

    [self getCyan:NULL magenta:&magenta yellow:NULL black:NULL alpha:NULL];
    return magenta;
}

-(CGFloat)yellowComponent {
    CGFloat yellow;

    [self getCyan:NULL magenta:NULL yellow:&yellow black:NULL alpha:NULL];
    return yellow;
}

-(CGFloat)blackComponent {
    CGFloat black;

    [self getCyan:NULL magenta:NULL yellow:NULL black:&black alpha:NULL];
    return black;
}

-(CGFloat)alphaComponent {
    return 1.0;
}

-(NSColor *)colorWithAlphaComponent:(CGFloat)alpha {
   if (alpha >= 1.0)
    return self; 
   return nil; 
}

-(NSColor *)colorUsingColorSpaceName:(NSString *)colorSpace {
    return [self colorUsingColorSpaceName:colorSpace device:nil];
}

-(NSColor *)colorUsingColorSpaceName:(NSString *)colorSpace device:(NSDictionary *)device {
   if([[self colorSpaceName] isEqualToString:colorSpace])
    return self;

   //NSLog(@"Warning, ignoring differences between color space %@ and %@", colorSpace, [self colorSpaceName]);
   return self;
}

-(NSColor *)blendedColorWithFraction:(CGFloat)fraction ofColor:(NSColor *)color {
   NSColor *primary=[color colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
   NSColor *secondary=[self colorUsingColorSpaceName:NSCalibratedRGBColorSpace];

   if(primary==nil || secondary==nil)
    return nil;
   else {
    CGFloat pr,pg,pb,pa;
    CGFloat sr,sg,sb,sa;
    CGFloat rr,rg,rb,ra;

    [primary getRed:&pr green:&pg blue:&pb alpha:&pa];
    [secondary getRed:&sr green:&sg blue:&sb alpha:&sa];

    rr=pr*fraction+sr*(1-fraction);
    rg=pg*fraction+sg*(1-fraction);
    rb=pb*fraction+sb*(1-fraction);
    ra=pa*fraction+sa*(1-fraction);

    return [NSColor colorWithCalibratedRed:rr green:rg blue:rb alpha:ra];
   }
}

-(void)set {
    [self setStroke];
    [self setFill];
}

-(void)setFill {
    NSInvalidAbstractInvocation();
}

-(void)setStroke {
    NSInvalidAbstractInvocation();
}

-(void)drawSwatchInRect:(NSRect)rect {
    // Draw some B&W triangle background so we can see the color alpha component
    [[NSColor whiteColor] setFill];
    NSRectFill(rect);
    [[NSColor blackColor] setFill];
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(NSMinX(rect), NSMaxY(rect))];
    [path lineToPoint:NSMakePoint(NSMaxX(rect), NSMaxY(rect))];
    [path lineToPoint:NSMakePoint(NSMinX(rect), NSMinY(rect))];
    [path closePath];
    [path fill];
    
    [self setFill];
    NSRectFillUsingOperation(rect, NSCompositeSourceOver);
}

-(void)writeToPasteboard:(NSPasteboard *)pasteboard {
   NSData *data=[NSKeyedArchiver archivedDataWithRootObject:self];

   [pasteboard setData:data forType:NSColorPboardType];
}

@end
