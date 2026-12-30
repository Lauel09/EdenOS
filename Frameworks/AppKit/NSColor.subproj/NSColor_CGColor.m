/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSColor_CGColor.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSColorSpace.h>
#import <Foundation/NSGeometry.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <ApplicationServices/ApplicationServices.h>

#import <AppKit/conversions.h>


/* Dynamic colors created by +colorWithName:dynamicProvider: resolve through the
 * provider using the current drawing appearance, matching the macOS laziness:
 * creating the color does not invoke the provider. */
@interface NSColor_EdenDynamicColor : NSColor {
@private
   NSString *_edenName;
   NSColor *(^_edenProvider)(NSAppearance *);
}
- initWithName:(NSString *)name provider:(NSColor *(^)(NSAppearance *))provider;
@end

@implementation NSColor_EdenDynamicColor

-initWithName:(NSString *)name provider:(NSColor *(^)(NSAppearance *))provider {
   self = [super init];
   if (self != nil) {
      _edenName = [(name != nil ? name : [[NSUUID UUID] UUIDString]) copy];
      _edenProvider = provider ? (NSColor *(^)(NSAppearance *))Block_copy(provider) : NULL;
   }
   return self;
}

-(void)dealloc {
   [_edenName release];
   if (_edenProvider != NULL)
      Block_release(_edenProvider);
   [super dealloc];
}

-(NSColor *)_edenResolvedColor {
   NSColor *color = nil;
   if (_edenProvider != NULL) {
      NSAppearance *appearance = [NSAppearance currentDrawingAppearance];
      color = _edenProvider(appearance);
   }
   if (color == nil)
      color = [NSColor colorWithGenericGamma22White:0.5 alpha:1.0];
   return color;
}

-(NSString *)colorSpaceName {
   return NSNamedColorSpace;
}

-(NSColorSpace *)colorSpace {
   return [[self _edenResolvedColor] colorSpace];
}

-(NSColor *)colorUsingColorSpace:(NSColorSpace *)space {
   NSColor *resolved = [self _edenResolvedColor];
   if (space == nil)
      return resolved;
   NSColor *converted = [resolved colorUsingColorSpace:space];
   return converted != nil ? converted : resolved;
}

-(NSInteger)numberOfComponents {
   return [[self _edenResolvedColor] numberOfComponents];
}

-(void)getComponents:(CGFloat *)components {
   [[self _edenResolvedColor] getComponents:components];
}

-(CGFloat)alphaComponent {
   return [[self _edenResolvedColor] alphaComponent];
}

-(void)getRed:(CGFloat *)red green:(CGFloat *)green blue:(CGFloat *)blue alpha:(CGFloat *)alpha {
   [[self _edenResolvedColor] getRed:red green:green blue:blue alpha:alpha];
}

-(void)getWhite:(CGFloat *)white alpha:(CGFloat *)alpha {
   [[self _edenResolvedColor] getWhite:white alpha:alpha];
}

-(void)getHue:(CGFloat *)hue saturation:(CGFloat *)saturation brightness:(CGFloat *)brightness alpha:(CGFloat *)alpha {
   [[self _edenResolvedColor] getHue:hue saturation:saturation brightness:brightness alpha:alpha];
}

-(void)getCyan:(CGFloat *)cyan magenta:(CGFloat *)magenta yellow:(CGFloat *)yellow black:(CGFloat *)black alpha:(CGFloat *)alpha {
   [[self _edenResolvedColor] getCyan:cyan magenta:magenta yellow:yellow black:black alpha:alpha];
}

-(NSColor *)colorWithAlphaComponent:(CGFloat)alpha {
   return [[self _edenResolvedColor] colorWithAlphaComponent:alpha];
}

-(CGColorRef)CGColorRef {
   return [[self _edenResolvedColor] CGColorRef];
}

-(CGColorRef)CGColor {
   return [[self _edenResolvedColor] CGColor];
}

-(void)setFill {
   [[self _edenResolvedColor] setFill];
}

-(void)setStroke {
   [[self _edenResolvedColor] setStroke];
}

-(void)set {
   [[self _edenResolvedColor] set];
}

-(NSColor *)colorUsingColorSpaceName:(NSString *)space device:(NSDictionary *)device {
   NSColor *resolved = [self _edenResolvedColor];
   if (space == nil)
      return resolved;
   NSColor *converted = [resolved colorUsingColorSpaceName:space device:device];
   return converted ? converted : resolved;
}

-(NSString *)description {
   return [NSString stringWithFormat:@"Catalog color: #$customDynamic %@", _edenName];
}

-(BOOL)isEqual:(id)other {
   if (self == other)
      return YES;
   if ([other isKindOfClass:[NSColor_EdenDynamicColor class]])
      return [_edenName isEqualToString:((NSColor_EdenDynamicColor *)other)->_edenName];
   return NO;
}

@end

@implementation NSColor (EdenMissingColorMethods)

+(NSColor *)colorWithWhite:(CGFloat)white alpha:(CGFloat)alpha {
   return [self colorWithGenericGamma22White:white alpha:alpha];
}

+(NSColor *)colorWithHue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha {
   float red, green, blue;
   NSColorHSBToRGB((float)hue, (float)saturation, (float)brightness, &red, &green, &blue);
   return [self colorWithSRGBRed:red green:green blue:blue alpha:alpha];
}

+(NSColor *)colorWithColorSpace:(NSColorSpace *)space hue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha {
   if (space == nil || [space colorSpaceModel] != NSColorSpaceModelRGB)
      [NSException raise:NSInvalidArgumentException
                  format:@"*** Invalid color space argument %@ in colorWithColorSpace:hue:saturation:brightness:alpha:.",
                         space != nil ? space : (id)@"(null)"];
   CGFloat components[4];
   float red, green, blue;
   NSColorHSBToRGB((float)hue, (float)saturation, (float)brightness, &red, &green, &blue);
   components[0] = red;
   components[1] = green;
   components[2] = blue;
   components[3] = alpha;
   return [self colorWithColorSpace:space components:components count:4];
}

+(NSColor *)colorWithName:(NSString *)colorName dynamicProvider:(NSColor *(^)(NSAppearance *))dynamicProvider {
   return [[[NSColor_EdenDynamicColor alloc] initWithName:colorName provider:dynamicProvider] autorelease];
}

static BOOL _edenColorAppearanceIsDark(NSAppearance *appearance) {
   NSString *name = appearance != nil ? [appearance name] : nil;
   if (name == nil)
      name = [[NSAppearance currentDrawingAppearance] name];
   return name != nil && [name rangeOfString:@"Dark"].location != NSNotFound;
}

+(NSColor *)quaternarySystemFillColor {
   return [self colorWithName:@"System quaternarySystemFillColor"
              dynamicProvider:^NSColor *(NSAppearance *appearance) {
      if (_edenColorAppearanceIsDark(appearance))
         return [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.0275];
      return [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.0275];
   }];
}

+(NSColor *)secondarySystemFillColor {
   return [self colorWithName:@"System secondarySystemFillColor"
              dynamicProvider:^NSColor *(NSAppearance *appearance) {
      if (_edenColorAppearanceIsDark(appearance))
         return [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.0784];
      return [NSColor colorWithSRGBRed:0.0 green:0.0 blue:0.0 alpha:0.0784];
   }];
}

@end

@implementation NSColor_CGColor

-initWithColorRef:(CGColorRef)colorRef spaceName:(NSString *)spaceName {
   _colorRef=CGColorRetain(colorRef);
   _colorSpaceName=[spaceName copy];
   return self;
}

-(void)dealloc {
   CGColorRelease(_colorRef);
   [_colorSpaceName release];
   [super dealloc];
}

+(NSColor *)colorWithColorRef:(CGColorRef)colorRef spaceName:(NSString *)spaceName {
   return [[[self alloc] initWithColorRef:colorRef spaceName:spaceName] autorelease];
}

+(NSColor *)colorWithGray:(CGFloat)gray alpha:(CGFloat)alpha spaceName:(NSString *)spaceName {
   /* ravyn: use the scalar generic constructor.  Apple's CG API is
      CGFloat-based (double on LP64), but Onyx2D's rasterizer is O2Float
      (float); CoreGraphics' CGColorCreate(const CGFloat *) forwards the
      pointer straight to O2ColorCreate(const O2Float *), so a CGFloat[]
      is reinterpreted as float[] and every component is garbled (green
      (0,1,0,1) becomes ~0).  The scalar constructors convert at the call
      site and are ABI-correct.  Real fix belongs in CoreGraphics (Z2). */
   CGColorRef cgColor=CGColorCreateGenericGray(gray,alpha);
   NSColor *result=[self colorWithColorRef:cgColor spaceName:spaceName];
   CGColorRelease(cgColor);
   return result;
}

+(NSColor *)colorWithCyan:(CGFloat)cyan magenta:(CGFloat)magenta yellow:(CGFloat)yellow black:(CGFloat)black alpha:(CGFloat)alpha spaceName:(NSString *)spaceName {
   /* See colorWithGray: scalar constructor avoids the CGFloat pointer /
      O2Float pointer ABI mismatch in CoreGraphics CGColorCreate. */
   CGColorRef cgColor=CGColorCreateGenericCMYK(cyan,magenta,yellow,black,alpha);
   NSColor *result=[self colorWithColorRef:cgColor spaceName:spaceName];
   CGColorRelease(cgColor);
   return result;
}

+(NSColor *)colorWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha spaceName:(NSString *)spaceName {
   /* See colorWithGray: scalar constructor avoids the CGFloat pointer /
      O2Float pointer ABI mismatch in CoreGraphics CGColorCreate.  This
      restores the solid-green content view (w1-check-appkitwin) after
      Y2's CGFloat=double change. */
   CGColorRef cgColor=CGColorCreateGenericRGB(red,green,blue,alpha);
   NSColor *result=[self colorWithColorRef:cgColor spaceName:spaceName];
   CGColorRelease(cgColor);
   return result;
}

+(NSColor *)colorWithHue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha spaceName:(NSString *)spaceName {
   CGFloat red,green,blue;

   NSColorHSBToRGB(hue,saturation,brightness,&red,&green,&blue);

   return [self colorWithRed:red green:green blue:blue alpha:alpha spaceName:spaceName];
}


-(BOOL)isEqual:otherObject {
   if(self==otherObject)
    return YES;

   if([otherObject isKindOfClass:[self class]]){
    NSColor_CGColor *other=otherObject;

    return CGColorEqualToColor(_colorRef,other->_colorRef);
   }

   return NO;
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%@ colorRef=%@>",[self class], _colorRef];
}

-(NSInteger)numberOfComponents {
   return CGColorGetNumberOfComponents(_colorRef);
}

-(void)getComponents:(CGFloat *)components {
   NSInteger  i,count=CGColorGetNumberOfComponents(_colorRef);
   const CGFloat *comps=CGColorGetComponents(_colorRef);

   for(i=0;i<count;i++)
    components[i]=comps[i];
}

-(CGFloat)alphaComponent {
   return CGColorGetAlpha(_colorRef);
}

-(NSColor *)colorWithAlphaComponent:(CGFloat)alpha {
   CGColorRef ref=CGColorCreateCopyWithAlpha(_colorRef,alpha);
   NSColor   *result=[[[[self class] alloc] initWithColorRef:ref spaceName:_colorSpaceName] autorelease];

   CGColorRelease(ref);
   return result;
}


#define REC601_LUMINANCE_R   0.299f
#define REC601_LUMINANCE_G   0.587f
#define REC601_LUMINANCE_B   0.114f

static inline CGFloat calibratedWhiteFromRGB(CGFloat r, CGFloat g, CGFloat b) {
   return (REC601_LUMINANCE_R*r + REC601_LUMINANCE_G*g + REC601_LUMINANCE_B*b);
}


-(NSColor *)colorUsingColorSpaceName:(NSString *)otherSpaceName device:(NSDictionary *)device {
   if(otherSpaceName==nil || [otherSpaceName isEqualToString:_colorSpaceName])
    return self;

// Most of these are crude

   CGColorSpaceRef colorSpace=CGColorGetColorSpace(_colorRef);
   const CGFloat  *components=CGColorGetComponents(_colorRef);

   if([_colorSpaceName isEqualToString:NSDeviceBlackColorSpace]){
   }
   else if([_colorSpaceName isEqualToString:NSDeviceWhiteColorSpace]){
    CGFloat white=components[0];
    CGFloat alpha=components[1];

    if([otherSpaceName isEqualToString:NSCalibratedRGBColorSpace] || colorSpace == nil)
     return [NSColor colorWithCalibratedRed:white green:white blue:white alpha:alpha];

    if([otherSpaceName isEqualToString:NSDeviceRGBColorSpace])
     return [NSColor colorWithDeviceRed:white green:white blue:white alpha:alpha];

    if([otherSpaceName isEqualToString:NSDeviceCMYKColorSpace])
     return [NSColor colorWithDeviceCyan:0 magenta:0 yellow:0 black:1-white alpha:alpha];
   }
   else if([_colorSpaceName isEqualToString:NSDeviceRGBColorSpace]){
    CGFloat red=components[0];
    CGFloat green=components[1];
    CGFloat blue=components[2];
    CGFloat alpha=components[3];

    if([otherSpaceName isEqualToString:NSDeviceWhiteColorSpace])
     return [NSColor colorWithDeviceWhite:calibratedWhiteFromRGB(red, green, blue) alpha:alpha];

    if([otherSpaceName isEqualToString:NSDeviceCMYKColorSpace])
     return [NSColor colorWithDeviceCyan:1.0-red magenta:1.0-green yellow:1.0-blue black:0.0 alpha:alpha];

    if([otherSpaceName isEqualToString:NSCalibratedRGBColorSpace])
     return [NSColor colorWithCalibratedRed:red green:green blue:blue alpha:alpha];

    if([otherSpaceName isEqualToString:NSCalibratedWhiteColorSpace])
     return [NSColor colorWithCalibratedWhite:calibratedWhiteFromRGB(red, green, blue) alpha:alpha];
   }
   else if([_colorSpaceName isEqualToString:NSDeviceCMYKColorSpace]){
    CGFloat cyan=components[0];
    CGFloat magenta=components[1];
    CGFloat yellow=components[2];
    CGFloat black=components[3];
    CGFloat alpha=components[4];

    if([otherSpaceName isEqualToString:NSCalibratedRGBColorSpace]){
     CGFloat white = 1 - black;
     CGFloat red=(cyan > white ? 0 : white - cyan);
     CGFloat green=(magenta > white ? 0 : white - magenta);
     CGFloat blue=(yellow > white ? 0 : white - yellow);

     return [NSColor colorWithCalibratedRed:red green:green blue:blue alpha:alpha];
    }

    if([otherSpaceName isEqualToString:NSCalibratedWhiteColorSpace]){
     CGFloat white = 1 - cyan - magenta - yellow - black;

     return [NSColor colorWithCalibratedWhite:(white > 0 ? white : 0) alpha:alpha];
    }
   }
   else if([_colorSpaceName isEqualToString:NSCalibratedBlackColorSpace]){
   }
   else if([_colorSpaceName isEqualToString:NSCalibratedWhiteColorSpace]){
    CGFloat white=components[0];
    CGFloat alpha=components[1];

    if([otherSpaceName isEqualToString:NSCalibratedRGBColorSpace] || colorSpace == nil)
     return [NSColor colorWithCalibratedRed:white green:white blue:white alpha:alpha];

    if([otherSpaceName isEqualToString:NSDeviceRGBColorSpace])
     return [NSColor colorWithDeviceRed:white green:white blue:white alpha:alpha];

    if([otherSpaceName isEqualToString:NSDeviceCMYKColorSpace])
     return [NSColor colorWithDeviceCyan:0 magenta:0 yellow:0 black:1-white alpha:alpha];
   }
   else if([_colorSpaceName isEqualToString:NSCalibratedRGBColorSpace]){
    CGFloat red=components[0];
    CGFloat green=components[1];
    CGFloat blue=components[2];
    CGFloat alpha=components[3];

    if([otherSpaceName isEqualToString:NSDeviceWhiteColorSpace])
     return [NSColor colorWithDeviceWhite:calibratedWhiteFromRGB(red, green, blue) alpha:alpha];

    if([otherSpaceName isEqualToString:NSDeviceCMYKColorSpace])
     return [NSColor colorWithDeviceCyan:1.0-red magenta:1.0-green yellow:1.0-blue black:0.0 alpha:alpha];

    if([otherSpaceName isEqualToString:NSCalibratedWhiteColorSpace])
     return [NSColor colorWithCalibratedWhite:calibratedWhiteFromRGB(red, green, blue) alpha:alpha];

    if([otherSpaceName isEqualToString:NSDeviceRGBColorSpace])
     return [NSColor colorWithDeviceRed:red green:green blue:blue alpha:alpha];
   }
   else if([_colorSpaceName isEqualToString:NSCustomColorSpace]){
    CGColorSpaceModel model=CGColorSpaceGetModel(colorSpace);
    if(model==kCGColorSpaceModelRGB){
     CGFloat red=components[0];
     CGFloat green=components[1];
     CGFloat blue=components[2];
     CGFloat alpha=components[3];

     if([otherSpaceName isEqualToString:NSCalibratedRGBColorSpace])
      return [NSColor colorWithCalibratedRed:red green:green blue:blue alpha:alpha];

     if([otherSpaceName isEqualToString:NSDeviceRGBColorSpace])
      return [NSColor colorWithDeviceRed:red green:green blue:blue alpha:alpha];

     if([otherSpaceName isEqualToString:NSCalibratedWhiteColorSpace])
      return [NSColor colorWithCalibratedWhite:calibratedWhiteFromRGB(red, green, blue) alpha:alpha];

     if([otherSpaceName isEqualToString:NSDeviceWhiteColorSpace])
      return [NSColor colorWithDeviceWhite:calibratedWhiteFromRGB(red, green, blue) alpha:alpha];

     if([otherSpaceName isEqualToString:NSDeviceCMYKColorSpace])
      return [NSColor colorWithDeviceCyan:1.0-red magenta:1.0-green yellow:1.0-blue black:0.0 alpha:alpha];
    }
    else if(model==kCGColorSpaceModelMonochrome){
     CGFloat white=components[0];
     CGFloat alpha=components[1];

     if([otherSpaceName isEqualToString:NSCalibratedWhiteColorSpace])
      return [NSColor colorWithCalibratedWhite:white alpha:alpha];

     if([otherSpaceName isEqualToString:NSDeviceWhiteColorSpace])
      return [NSColor colorWithDeviceWhite:white alpha:alpha];

     if([otherSpaceName isEqualToString:NSCalibratedRGBColorSpace])
      return [NSColor colorWithCalibratedRed:white green:white blue:white alpha:alpha];

     if([otherSpaceName isEqualToString:NSDeviceRGBColorSpace])
      return [NSColor colorWithDeviceRed:white green:white blue:white alpha:alpha];

     if([otherSpaceName isEqualToString:NSDeviceCMYKColorSpace])
      return [NSColor colorWithDeviceCyan:0 magenta:0 yellow:0 black:1.0-white alpha:alpha];
    }
   }

   //if(NSDebugEnabled)
    NSLog(@"Unable to convert color to space %@",otherSpaceName);
   return nil;
}

-(NSString *)colorSpaceName {
   return _colorSpaceName;
}

-(void)getWhite:(CGFloat *)white alpha:(CGFloat *)alpha {
   CGColorSpaceRef   colorSpace=CGColorGetColorSpace(_colorRef);
   CGColorSpaceModel model=CGColorSpaceGetModel(colorSpace);
   const CGFloat    *components=CGColorGetComponents(_colorRef);

   if(model==kCGColorSpaceModelMonochrome){
    if(white!=NULL)
     *white = components[0];
    if(alpha!=NULL)
     *alpha = components[1];
    return;
   }

   NSLog(@"-[%@ %s] failed, space=%@",[self class],_cmd,_colorSpaceName);
}

-(void)getRed:(CGFloat *)red green:(CGFloat *)green blue:(CGFloat *)blue alpha:(CGFloat *)alpha {
   CGColorSpaceRef   colorSpace=CGColorGetColorSpace(_colorRef);
   CGColorSpaceModel model=CGColorSpaceGetModel(colorSpace);
   const CGFloat    *components=CGColorGetComponents(_colorRef);

   if(model==kCGColorSpaceModelRGB){
    if(red!=NULL)
     *red = components[0];
    if(green!=NULL)
     *green = components[1];
    if(blue!=NULL)
     *blue = components[2];
    if(alpha!=NULL)
     *alpha = components[3];
    return;
   }

   if(model==kCGColorSpaceModelMonochrome){
    if(red!=NULL)
     *red = components[0];
    if(green!=NULL)
     *green = components[0];
    if(blue!=NULL)
     *blue = components[0];
    if(alpha!=NULL)
     *alpha = components[1];
    return;
   }

   NSLog(@"-[%@ %s] failed, space=%@",[self class],_cmd,_colorSpaceName);
}

-(void)getHue:(CGFloat *)huep saturation:(CGFloat *)saturationp brightness:(CGFloat *)brightnessp alpha:(CGFloat *)alphap {
   CGColorSpaceRef   colorSpace=CGColorGetColorSpace(_colorRef);
   CGColorSpaceModel model=CGColorSpaceGetModel(colorSpace);
   const CGFloat    *components=CGColorGetComponents(_colorRef);

   if(model==kCGColorSpaceModelRGB){
    CGFloat red=components[0];
    CGFloat green=components[1];
    CGFloat blue=components[2];
    CGFloat alpha=components[3];

    NSColorRGBToHSB(red,green,blue,huep,saturationp,brightnessp);

    if(alphap!=NULL)
     *alphap=alpha;

    return;
   }

   NSLog(@"-[%@ %s] failed, space=%@",[self class],_cmd,_colorSpaceName);
}

-(void)getCyan:(CGFloat *)cyan magenta:(CGFloat *)magenta yellow:(CGFloat *)yellow black:(CGFloat *)black alpha:(CGFloat *)alpha {
   CGColorSpaceRef   colorSpace=CGColorGetColorSpace(_colorRef);
   CGColorSpaceModel model=CGColorSpaceGetModel(colorSpace);
   const CGFloat    *components=CGColorGetComponents(_colorRef);

   if(model==kCGColorSpaceModelCMYK){
    if(cyan!=NULL)
     *cyan = components[0];
    if(magenta!=NULL)
     *magenta = components[1];
    if(yellow!=NULL)
     *yellow = components[2];
    if(black!=NULL)
     *black = components[3];
    if(alpha!=NULL)
     *alpha = components[4];
    return;
   }

   NSLog(@"-[%@ %s] failed",[self class],_cmd);
}

-(CGColorRef)CGColorRef {
   return CGColorRetain(_colorRef);
}

-(CGColorRef)CGColor {
   return _colorRef;
}

-(void)setStroke {
   CGContextSetStrokeColorWithColor(NSCurrentGraphicsPort(),_colorRef);
}

-(void)setFill {
   CGContextSetFillColorWithColor(NSCurrentGraphicsPort(),_colorRef);
}

@end
