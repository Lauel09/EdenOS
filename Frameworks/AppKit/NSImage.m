/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#include <math.h>
#include <float.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSImageRep.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSAssetCatalog.h>
#import <CoreUI/CoreUI.h>
#import <CoreUI/CoreUISymbols.h>
#import <AppKit/NSCachedImageRep.h>
#import <AppKit/NSPDFImageRep.h>
#import <AppKit/NSEPSImageRep.h>
#import <AppKit/NSCustomImageRep.h>
#import <AppKit/NSPasteboard.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSGradient.h>
#import <CoreUI/HarmonyTheme.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSRaise.h>

#define ABS(x) ((x)>=0 ? (x) : -(x))

// Internal class used so the context knows the flipped status of a locked image
// 10.4 does something like that - probably for more than just getting the flippiness - 10.6 uses some special NSSnapshotBitmapGraphicsContext
@interface NSImageCacheView : NSView {
        BOOL _flipped;
}
- (id)initWithFlipped:(BOOL)flipped;
@end
@implementation NSImageCacheView
- (id)initWithFlipped:(BOOL)flipped
{
        if ((self = [super init])) {
                _flipped = flipped;
        }
        return self;
}
-(BOOL)isFlipped
{
        return _flipped;
}
@end

NSImageName const NSImageNameStopProgressTemplate = @"NSStopProgressTemplate";
NSImageName const NSImageNameAdvanced = @"NSAdvanced";
NSImageName const NSImageNameApplicationIcon = @"NSApplicationIcon";
NSImageName const NSImageNameColorPanel = @"NSColorPanel";
NSImageName const NSImageNamePreferencesGeneral = @"NSPreferencesGeneral";
NSImageName const NSImageNameTouchBarAddTemplate = @"NSTouchBarAddTemplate";
NSImageName const NSImageNameTouchBarBookmarksTemplate = @"NSTouchBarBookmarksTemplate";
NSImageName const NSImageNameTouchBarGoDownTemplate = @"NSTouchBarGoDownTemplate";
NSImageName const NSImageNameTouchBarGoUpTemplate = @"NSTouchBarGoUpTemplate";
NSImageName const NSImageNameCaution = @"NSCaution";
NSImageName const NSImageNameComputer = @"NSComputer";
NSImageName const NSImageNameFolder = @"NSFolder";
NSImageName const NSImageNameMultipleDocuments = @"NSMultipleDocuments";
NSImageName const NSImageNameNetwork = @"NSNetwork";
NSImageName const NSImageNameQuickLookTemplate = @"NSQuickLookTemplate";
NSImageName const NSImageNameShareTemplate = @"NSShareTemplate";
NSImageName const NSImageNameStatusAvailable = @"NSStatusAvailable";
NSImageName const NSImageNameStatusPartiallyAvailable = @"NSStatusPartiallyAvailable";
NSImageName const NSImageNameStatusUnavailable = @"NSStatusUnavailable";

@implementation NSImageSymbolConfiguration

+ (instancetype)configurationWithPointSize:(CGFloat)pointSize weight:(NSFontWeight)weight {
    NSImageSymbolConfiguration *cfg = [[[self alloc] init] autorelease];
    cfg->_pointSize = pointSize;
    cfg->_weight = weight;
    cfg->_hasPointSize = YES;
    cfg->_hasWeight = YES;
    return cfg;
}

+ (instancetype)configurationWithPointSize:(CGFloat)pointSize weight:(NSFontWeight)weight scale:(NSImageSymbolScale)scale {
    NSImageSymbolConfiguration *cfg = [[[self alloc] init] autorelease];
    cfg->_pointSize = pointSize;
    cfg->_weight = weight;
    cfg->_scale = scale;
    cfg->_hasPointSize = YES;
    cfg->_hasWeight = YES;
    cfg->_hasScale = YES;
    return cfg;
}

+ (instancetype)configurationWithScale:(NSImageSymbolScale)scale {
    NSImageSymbolConfiguration *cfg = [[[self alloc] init] autorelease];
    cfg->_scale = scale;
    cfg->_hasScale = YES;
    return cfg;
}

+ (instancetype)configurationWithHierarchicalColor:(NSColor *)hierarchicalColor {
    NSImageSymbolConfiguration *cfg = [[[self alloc] init] autorelease];
    cfg->_hierarchicalColor = [hierarchicalColor retain];
    return cfg;
}

+ (instancetype)configurationWithPaletteColors:(NSArray *)paletteColors {
    NSImageSymbolConfiguration *cfg = [[[self alloc] init] autorelease];
    cfg->_paletteColors = [paletteColors copy];
    return cfg;
}

+ (instancetype)configurationPreferringMulticolor {
    NSImageSymbolConfiguration *cfg = [[[self alloc] init] autorelease];
    cfg->_prefersMulticolor = YES;
    return cfg;
}

- (id)init {
    self = [super init];
    if (self) {
        _pointSize = 0.0;
        _weight = DBL_MAX;
        _scale = (NSImageSymbolScale)-1;
    }
    return self;
}

- (void)dealloc {
    [_hierarchicalColor release];
    [_paletteColors release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSImageSymbolConfiguration *copy = [[[self class] allocWithZone:zone] init];
    copy->_pointSize = _pointSize;
    copy->_weight = _weight;
    copy->_scale = _scale;
    copy->_hasPointSize = _hasPointSize;
    copy->_hasWeight = _hasWeight;
    copy->_hasScale = _hasScale;
    copy->_prefersMulticolor = _prefersMulticolor;
    copy->_hierarchicalColor = [_hierarchicalColor retain];
    copy->_paletteColors = [_paletteColors copy];
    return copy;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSImageSymbolConfiguration class]])
        return NO;
    NSImageSymbolConfiguration *other = (NSImageSymbolConfiguration *)object;
    if (_pointSize != other->_pointSize || _weight != other->_weight ||
        _scale != other->_scale || _prefersMulticolor != other->_prefersMulticolor)
        return NO;
    if ((_hierarchicalColor != nil) != (other->_hierarchicalColor != nil))
        return NO;
    if (_hierarchicalColor != nil && ![_hierarchicalColor isEqual:other->_hierarchicalColor])
        return NO;
    if ((_paletteColors != nil) != (other->_paletteColors != nil))
        return NO;
    if (_paletteColors != nil && ![_paletteColors isEqual:other->_paletteColors])
        return NO;
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeDouble:_pointSize forKey:@"NSPointSize"];
        [coder encodeDouble:_weight forKey:@"NSWeight"];
        [coder encodeInteger:_scale forKey:@"NSScale"];
        [coder encodeBool:_hasPointSize forKey:@"NSHasPointSize"];
        [coder encodeBool:_hasWeight forKey:@"NSHasWeight"];
        [coder encodeBool:_hasScale forKey:@"NSHasScale"];
        [coder encodeBool:_prefersMulticolor forKey:@"NSPrefersMulticolor"];
        if (_hierarchicalColor) [coder encodeObject:_hierarchicalColor forKey:@"NSHierarchicalColor"];
        if (_paletteColors) [coder encodeObject:_paletteColors forKey:@"NSPaletteColors"];
    }
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self && [coder allowsKeyedCoding]) {
        _pointSize = (CGFloat)[coder decodeDoubleForKey:@"NSPointSize"];
        _weight = (NSFontWeight)[coder decodeDoubleForKey:@"NSWeight"];
        _scale = (NSImageSymbolScale)[coder decodeIntegerForKey:@"NSScale"];
        _hasPointSize = [coder decodeBoolForKey:@"NSHasPointSize"];
        _hasWeight = [coder decodeBoolForKey:@"NSHasWeight"];
        _hasScale = [coder decodeBoolForKey:@"NSHasScale"];
        _prefersMulticolor = [coder decodeBoolForKey:@"NSPrefersMulticolor"];
        _hierarchicalColor = [[coder decodeObjectForKey:@"NSHierarchicalColor"] retain];
        _paletteColors = [[coder decodeObjectForKey:@"NSPaletteColors"] retain];
    }
    return self;
}

- (NSImageSymbolConfiguration *)configurationByApplyingConfiguration:(NSImageSymbolConfiguration *)configuration {
    NSImageSymbolConfiguration *merged = [[self copy] autorelease];
    if (configuration == nil) return merged;
    if (configuration->_hasPointSize) {
        merged->_pointSize = configuration->_pointSize;
        merged->_hasPointSize = YES;
    }
    if (configuration->_hasWeight) {
        merged->_weight = configuration->_weight;
        merged->_hasWeight = YES;
    }
    if (configuration->_hasScale) {
        merged->_scale = configuration->_scale;
        merged->_hasScale = YES;
    }
    if (configuration->_hierarchicalColor != nil) {
        [merged->_hierarchicalColor release];
        merged->_hierarchicalColor = [configuration->_hierarchicalColor retain];
        [merged->_paletteColors release];
        merged->_paletteColors = nil;
    }
    if (configuration->_paletteColors != nil) {
        [merged->_paletteColors release];
        merged->_paletteColors = [configuration->_paletteColors copy];
        [merged->_hierarchicalColor release];
        merged->_hierarchicalColor = nil;
    }
    if (configuration->_prefersMulticolor) {
        merged->_prefersMulticolor = YES;
    }
    return merged;
}

- (CGFloat)pointSize { return _pointSize; }
- (NSFontWeight)weight { return _weight; }
- (NSImageSymbolScale)scale { return _scale; }
- (NSColor *)hierarchicalColor { return _hierarchicalColor; }
- (NSArray *)paletteColors { return _paletteColors; }
- (NSArray *)colors {
    if (_hierarchicalColor != nil)
        return [NSArray arrayWithObject:_hierarchicalColor];
    return _paletteColors;
}
- (BOOL)prefersMulticolor { return _prefersMulticolor; }
- (BOOL)_edenHasWeight { return _hasWeight; }

@end

static NSString *_edenResolveCoreUISymbolName(NSString *symbolName) {
    if (symbolName == nil || [symbolName length] == 0) return nil;
    if (CUISystemSymbolExists((CFStringRef)symbolName)) return symbolName;
    if (![symbolName hasSuffix:@".fill"]) {
        NSString *filled = [symbolName stringByAppendingString:@".fill"];
        if (CUISystemSymbolExists((CFStringRef)filled)) return filled;
    } else if ([symbolName length] > 5) {
        NSString *base = [symbolName substringToIndex:[symbolName length] - 5];
        if (CUISystemSymbolExists((CFStringRef)base)) return base;
    }
    return nil;
}

static NSString *_edenFallbackSymbolForImageName(NSString *name, BOOL *outIsTemplate) {
    if ([name isEqualToString:NSImageNameStopProgressTemplate]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"xmark";
    }
    if ([name isEqualToString:NSImageNamePreferencesGeneral]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"gearshape";
    }
    if ([name isEqualToString:NSImageNameAdvanced]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"slider.horizontal.3";
    }
    if ([name isEqualToString:NSImageNameColorPanel]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"paintbrush";
    }
    if ([name isEqualToString:NSImageNameApplicationIcon]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"app.badge";
    }
    if ([name isEqualToString:NSImageNameTouchBarAddTemplate]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"plus";
    }
    if ([name isEqualToString:NSImageNameTouchBarBookmarksTemplate]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"bookmark";
    }
    if ([name isEqualToString:NSImageNameTouchBarGoDownTemplate]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"chevron.down";
    }
    if ([name isEqualToString:NSImageNameTouchBarGoUpTemplate]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"chevron.up";
    }
    if ([name isEqualToString:NSImageNameCaution]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"exclamationmark.triangle.fill";
    }
    if ([name isEqualToString:NSImageNameComputer]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"desktopcomputer";
    }
    if ([name isEqualToString:NSImageNameFolder]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"folder.fill";
    }
    if ([name isEqualToString:NSImageNameMultipleDocuments]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"doc.on.doc";
    }
    if ([name isEqualToString:NSImageNameNetwork]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"network";
    }
    if ([name isEqualToString:NSImageNameQuickLookTemplate]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"eye";
    }
    if ([name isEqualToString:NSImageNameShareTemplate]) {
        if (outIsTemplate) *outIsTemplate = YES;
        return @"square.and.arrow.up";
    }
    if ([name isEqualToString:NSImageNameStatusAvailable]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"circle.fill";
    }
    if ([name isEqualToString:NSImageNameStatusPartiallyAvailable]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"minus.circle.fill";
    }
    if ([name isEqualToString:NSImageNameStatusUnavailable]) {
        if (outIsTemplate) *outIsTemplate = NO;
        return @"xmark.circle.fill";
    }
    return nil;
}

static CGFloat _edenEffectiveSymbolPointSize(NSImageSymbolConfiguration *cfg) {
    CGFloat pt = (cfg && [cfg pointSize] > 0.0) ? [cfg pointSize] : 16.0;
    NSImageSymbolScale sc = cfg ? [cfg scale] : NSImageSymbolScaleMedium;
    if (sc == NSImageSymbolScaleSmall) pt *= 0.79;
    else if (sc == NSImageSymbolScaleLarge) pt *= 1.29;
    if (pt < 8.0) pt = 8.0;
    return pt;
}

static CUISymbolRenderMode _edenSymbolRenderMode(NSImageSymbolConfiguration *cfg,
                                                 double outRGBA[12],
                                                 size_t *outColorCount) {
    if (outColorCount) *outColorCount = 0;
    if (cfg == nil)
        return CUISymbolRenderModeMonochrome;

    NSArray *pal = [cfg paletteColors];
    if (pal != nil && [pal count] > 0) {
        size_t n = 0;
        for (NSUInteger i = 0; i < [pal count] && n < 3; i++) {
            id obj = [pal objectAtIndex:i];
            if (![obj isKindOfClass:[NSColor class]]) continue;
            NSColor *rgb = [(NSColor *)obj colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
            CGFloat r = 0.0, g = 0.0, b = 0.0, a = 1.0;
            if (rgb != nil) [rgb getRed:&r green:&g blue:&b alpha:&a];
            outRGBA[n * 4 + 0] = (double)r;
            outRGBA[n * 4 + 1] = (double)g;
            outRGBA[n * 4 + 2] = (double)b;
            outRGBA[n * 4 + 3] = (double)a;
            n++;
        }
        if (n > 0) {
            if (outColorCount) *outColorCount = n;
            return CUISymbolRenderModePalette;
        }
    }

    NSColor *hier = [cfg hierarchicalColor];
    if (hier != nil) {
        NSColor *rgb = [hier colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        CGFloat r = 0.0, g = 0.0, b = 0.0, a = 1.0;
        if (rgb != nil) [rgb getRed:&r green:&g blue:&b alpha:&a];
        outRGBA[0] = (double)r;
        outRGBA[1] = (double)g;
        outRGBA[2] = (double)b;
        outRGBA[3] = (double)a;
        if (outColorCount) *outColorCount = 1;
        return CUISymbolRenderModeHierarchical;
    }

    if ([cfg prefersMulticolor])
        return CUISymbolRenderModeMulticolor;

    return CUISymbolRenderModeMonochrome;
}

static void _edenPopulateSymbolReps(NSImage *image,
                                    NSString *resolvedName,
                                    CGFloat ptSize,
                                    NSImageSymbolConfiguration *cfg) {
    NSSize sz = NSMakeSize(ptSize, ptSize);
    [image setSize:sz];

    double rgbaColors[12] = {0};
    size_t colorCount = 0;
    CUISymbolRenderMode renderMode = _edenSymbolRenderMode(cfg, rgbaColors, &colorCount);
    double fontWeight = (cfg && [cfg _edenHasWeight]) ? (double)[cfg weight] : (double)NAN;

    const double scales[2] = { 1.0, 2.0 };
    for (int i = 0; i < 2; i++) {
        CGImageRef cgImg = CUICopySystemSymbolImageEx((CFStringRef)resolvedName,
                                                      (double)ptSize,
                                                      scales[i],
                                                      fontWeight,
                                                      renderMode,
                                                      colorCount > 0 ? rgbaColors : NULL,
                                                      colorCount);
        if (cgImg != NULL) {
            NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithCGImage:cgImg] autorelease];
            if (rep != nil) {
                [rep setSize:sz];
                [image addRepresentation:rep];
            }
            CGImageRelease(cgImg);
        }
    }
}

@implementation NSImage

+(NSArray *)imageFileTypes {
   return [self imageUnfilteredFileTypes];
}

+(NSArray *)imageUnfilteredFileTypes {
   NSMutableArray *result=[NSMutableArray array];
   NSArray        *allClasses=[NSImageRep registeredImageRepClasses];
   int             i,count=[allClasses count];

   for(i=0;i<count;i++)
    [result addObjectsFromArray:[[allClasses objectAtIndex:i] imageUnfilteredFileTypes]];

   return result;
}

+(NSArray *)imagePasteboardTypes {
   return [self imageUnfilteredPasteboardTypes];
}

+(NSArray *)imageUnfilteredPasteboardTypes{
   NSMutableArray *result=[NSMutableArray array];
   NSArray        *allClasses=[NSImageRep registeredImageRepClasses];
   int             i,count=[allClasses count];

   for(i=0;i<count;i++)
    [result addObjectsFromArray:[[allClasses objectAtIndex:i] imageUnfilteredPasteboardTypes]];

   return result;
}

+(BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard {
   NSString *available=[pasteboard availableTypeFromArray:[self imageUnfilteredPasteboardTypes]];

   return (available!=nil)?YES:NO;
}

+(NSArray *)_checkBundles {
   return [NSArray arrayWithObjects:
           [NSBundle mainBundle], // Check the main bundle first according to the doc
           [NSBundle bundleForClass:self],
    nil];
}

+(NSMutableDictionary *)allImages {
   NSMutableDictionary *result=[[[NSThread currentThread] threadDictionary] objectForKey:@"__allImages"];

   if(result==nil){
    result=[NSMutableDictionary dictionary];
    [[[NSThread currentThread] threadDictionary] setObject:result forKey:@"__allImages"];
   }

   return result;
}

+ (NSImage *)_imageFromAssetCatalog:(NSAssetCatalog *)catalog name:(NSString *)name {
    NSArray *renditions=[catalog renditionsForName:name];
    if([renditions count]==0)
     return nil;

    NSImage *image=[[[NSImage alloc] init] autorelease];
    NSSize   bestSize=NSMakeSize(0,0);
    for(NSAssetCatalogRendition *rendition in renditions){
     NSData *rgba=D2CARDecodeRGBA(rendition);
     if(rgba==nil)
      continue;
     NSBitmapImageRep *rep=[[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL
                      pixelsWide:(int)rendition->_pixelWidth
                      pixelsHigh:(int)rendition->_pixelHeight
                   bitsPerSample:8
                 samplesPerPixel:4
                        hasAlpha:YES
                        isPlanar:NO
                  colorSpaceName:NSDeviceRGBColorSpace
                     bytesPerRow:0
                    bitsPerPixel:32];
     if(rep==nil)
      continue;
     memcpy([rep bitmapData],[rgba bytes],[rgba length]);
     NSSize pointSize=NSMakeSize(rendition->_pixelWidth/rendition->_scale,
                                 rendition->_pixelHeight/rendition->_scale);
     [rep setSize:pointSize];
     [image addRepresentation:rep];
     [rep release];
     if(pointSize.width*pointSize.height> bestSize.width*bestSize.height)
      bestSize=pointSize;
    }
    if([[image representations] count]==0)
     return nil;
    [image setSize:bestSize];
    return image;
}

static CGPathRef _edenCreateRoundedTrianglePath(NSRect rect, CGFloat radius) {
   CGFloat minX = NSMinX(rect);
   CGFloat maxX = NSMaxX(rect);
   CGFloat minY = NSMinY(rect);
   CGFloat maxY = NSMaxY(rect);
   CGFloat midX = NSMidX(rect);

   /* Vertices in AppKit non-flipped coordinates (origin bottom-left):
      top apex, bottom-right, bottom-left. */
   CGPoint top = CGPointMake(midX, maxY);
   CGPoint br  = CGPointMake(maxX, minY);
   CGPoint bl  = CGPointMake(minX, minY);

   CGMutablePathRef path = CGPathCreateMutable();
   CGPathMoveToPoint(path, NULL, (bl.x + top.x) * 0.5, (bl.y + top.y) * 0.5);
   CGPathAddArcToPoint(path, NULL, top.x, top.y, br.x, br.y, radius);
   CGPathAddArcToPoint(path, NULL, br.x, br.y, bl.x, bl.y, radius);
   CGPathAddArcToPoint(path, NULL, bl.x, bl.y, top.x, top.y, radius);
   CGPathCloseSubpath(path);
   return path;
}

static NSImage *_edenCreateSystemWarningEmblem(BOOL isCritical) {
   return [NSImage imageWithSize:NSMakeSize(64.0, 64.0) flipped:NO drawingHandler:^BOOL(NSRect dstRect) {
      CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
      if (ctx == NULL)
         return NO;

      CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
      BOOL isClassic = (family == CUIHarmonyThemeFamilyClassic);
      NSAppearance *app = [NSAppearance currentDrawingAppearance];
      BOOL isDark = (app != nil && [app _harmonyAppearanceCode] == CUIHarmonyAppearanceDark);

      CGFloat side = MIN(dstRect.size.width, dstRect.size.height);
      if (side <= 1.0)
         return NO;

      CGFloat triW = side * 0.86;
      CGFloat triH = side * 0.78;
      NSRect triRect = NSMakeRect(NSMidX(dstRect) - triW * 0.5,
                                  NSMidY(dstRect) - triH * 0.5 + side * 0.02,
                                  triW, triH);
      CGFloat cornerR = side * (isClassic ? 0.095 : 0.115);
      CGPathRef triPath = _edenCreateRoundedTrianglePath(triRect, cornerR);

      CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();

      /* 1. Soft drop shadow */
      CGContextSaveGState(ctx);
      CGFloat shadowAlpha = isDark ? 0.42 : 0.24;
      CGFloat shadowComps[4] = { 0.0, 0.0, 0.0, shadowAlpha };
      CGColorRef shadowColor = CGColorCreate(cs, shadowComps);
      CGContextSetShadowWithColor(ctx, CGSizeMake(0.0, -side * 0.025), side * 0.05, shadowColor);
      CGContextAddPath(ctx, triPath);
      CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, 1.0);
      CGContextFillPath(ctx);
      CGColorRelease(shadowColor);
      CGContextRestoreGState(ctx);

      /* 2. Gradient fill clipped to rounded triangle */
      CGContextSaveGState(ctx);
      CGContextAddPath(ctx, triPath);
      CGContextClip(ctx);

      CGFloat gradComps[8];
      if (isCritical) {
         if (isClassic) {
            /* Classic glossy crimson */
            gradComps[0] = 0.93; gradComps[1] = 0.39; gradComps[2] = 0.36; gradComps[3] = 1.0;
            gradComps[4] = 0.76; gradComps[5] = 0.19; gradComps[6] = 0.17; gradComps[7] = 1.0;
         } else if (isDark) {
            /* Modern dark critical red */
            gradComps[0] = 0.87; gradComps[1] = 0.35; gradComps[2] = 0.35; gradComps[3] = 1.0;
            gradComps[4] = 0.72; gradComps[5] = 0.24; gradComps[6] = 0.24; gradComps[7] = 1.0;
         } else {
            /* Modern light critical red (#C94A4A family) */
            gradComps[0] = 0.88; gradComps[1] = 0.36; gradComps[2] = 0.36; gradComps[3] = 1.0;
            gradComps[4] = 0.77; gradComps[5] = 0.26; gradComps[6] = 0.26; gradComps[7] = 1.0;
         }
      } else {
         if (isClassic) {
            if (isDark) {
               /* Classic dark brushed amber */
               gradComps[0] = 0.93; gradComps[1] = 0.76; gradComps[2] = 0.27; gradComps[3] = 1.0;
               gradComps[4] = 0.79; gradComps[5] = 0.55; gradComps[6] = 0.10; gradComps[7] = 1.0;
            } else {
               /* Classic Mavericks Aqua amber-gold */
               gradComps[0] = 1.00; gradComps[1] = 0.87; gradComps[2] = 0.37; gradComps[3] = 1.0;
               gradComps[4] = 0.91; gradComps[5] = 0.66; gradComps[6] = 0.12; gradComps[7] = 1.0;
            }
         } else if (isDark) {
            /* Modern dark warm amber (#C88A2E family) */
            gradComps[0] = 0.95; gradComps[1] = 0.73; gradComps[2] = 0.29; gradComps[3] = 1.0;
            gradComps[4] = 0.79; gradComps[5] = 0.54; gradComps[6] = 0.18; gradComps[7] = 1.0;
         } else {
            /* Modern light warm amber */
            gradComps[0] = 0.96; gradComps[1] = 0.75; gradComps[2] = 0.31; gradComps[3] = 1.0;
            gradComps[4] = 0.84; gradComps[5] = 0.57; gradComps[6] = 0.16; gradComps[7] = 1.0;
         }
      }
      CGFloat locs[2] = { 0.0, 1.0 };
      CGGradientRef grad = CGGradientCreateWithColorComponents(cs, gradComps, locs, 2);
      CGContextDrawLinearGradient(ctx, grad,
                                  CGPointMake(NSMidX(triRect), NSMaxY(triRect)),
                                  CGPointMake(NSMidX(triRect), NSMinY(triRect)),
                                  0);
      CGGradientRelease(grad);

      /* 3. Top highlight sheen (stronger Aqua glass sheen in Classic, subtle rim in Modern) */
      if (isClassic) {
         CGFloat sheenComps[8] = {
            1.0, 1.0, 1.0, isDark ? 0.30 : 0.44,
            1.0, 1.0, 1.0, 0.04
         };
         CGGradientRef sheen = CGGradientCreateWithColorComponents(cs, sheenComps, locs, 2);
         CGFloat midY = NSMinY(triRect) + triH * 0.48;
         CGContextSaveGState(ctx);
         CGContextBeginPath(ctx);
         CGContextMoveToPoint(ctx, NSMinX(triRect), NSMaxY(triRect));
         CGContextAddLineToPoint(ctx, NSMaxX(triRect), NSMaxY(triRect));
         CGContextAddLineToPoint(ctx, NSMaxX(triRect), midY);
         CGContextAddQuadCurveToPoint(ctx, NSMidX(triRect), midY - triH * 0.08, NSMinX(triRect), midY);
         CGContextClosePath(ctx);
         CGContextClip(ctx);
         CGContextDrawLinearGradient(ctx, sheen,
                                     CGPointMake(NSMidX(triRect), NSMaxY(triRect)),
                                     CGPointMake(NSMidX(triRect), midY),
                                     0);
         CGContextRestoreGState(ctx);
         CGGradientRelease(sheen);
      } else {
         /* Subtle inner top-light bevel in Modern */
         NSRect innerRect = NSInsetRect(triRect, side * 0.018, side * 0.018);
         CGPathRef innerPath = _edenCreateRoundedTrianglePath(innerRect, MAX(2.0, cornerR - side * 0.015));
         CGContextAddPath(ctx, innerPath);
         CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, isDark ? 0.22 : 0.35);
         CGContextSetLineWidth(ctx, MAX(1.0, side * 0.016));
         CGContextStrokePath(ctx);
         CGPathRelease(innerPath);
      }
      CGContextRestoreGState(ctx);

      /* 4. Crisp outer border */
      CGContextSaveGState(ctx);
      CGContextAddPath(ctx, triPath);
      if (isCritical) {
         CGContextSetRGBStrokeColor(ctx, 0.49, 0.11, 0.09, isDark ? 0.85 : 0.72);
      } else if (isClassic) {
         CGContextSetRGBStrokeColor(ctx, 0.48, 0.34, 0.06, isDark ? 0.88 : 0.78);
      } else {
         CGContextSetRGBStrokeColor(ctx, 0.62, 0.41, 0.09, isDark ? 0.75 : 0.55);
      }
      CGContextSetLineWidth(ctx, MAX(1.0, side * (isClassic ? 0.024 : 0.018)));
      CGContextStrokePath(ctx);
      CGContextRestoreGState(ctx);

      /* 5. Crisp centered exclamation mark */
      CGFloat cx = NSMidX(triRect);
      CGFloat stemTop = NSMinY(triRect) + triH * 0.67;
      CGFloat stemBot = NSMinY(triRect) + triH * 0.33;
      CGFloat stemWTop = side * 0.092;
      CGFloat stemWBot = side * 0.062;
      CGFloat dotR = side * 0.048;
      CGFloat dotCY = NSMinY(triRect) + triH * 0.18;

      CGMutablePathRef exclPath = CGPathCreateMutable();
      /* Tapered rounded stem */
      CGFloat topR = stemWTop * 0.5;
      CGFloat botR = stemWBot * 0.5;
      CGPathMoveToPoint(exclPath, NULL, cx - topR, stemTop - topR);
      CGPathAddArc(exclPath, NULL, cx, stemTop - topR, topR, (CGFloat)M_PI, 0.0, true);
      CGPathAddLineToPoint(exclPath, NULL, cx + botR, stemBot + botR);
      CGPathAddArc(exclPath, NULL, cx, stemBot + botR, botR, 0.0, (CGFloat)M_PI, true);
      CGPathCloseSubpath(exclPath);
      /* Dot */
      CGPathAddEllipseInRect(exclPath, NULL, CGRectMake(cx - dotR, dotCY - dotR, dotR * 2.0, dotR * 2.0));

      /* Classic engraved highlight under exclamation */
      if (isClassic && !isCritical) {
         CGContextSaveGState(ctx);
         CGContextTranslateCTM(ctx, 0.0, -MAX(0.75, side * 0.014));
         CGContextAddPath(ctx, exclPath);
         CGContextSetRGBFillColor(ctx, 1.0, 0.96, 0.78, 0.55);
         CGContextFillPath(ctx);
         CGContextRestoreGState(ctx);
      }

      CGContextSaveGState(ctx);
      CGContextAddPath(ctx, exclPath);
      if (isCritical) {
         CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 0.97);
      } else {
         CGContextSetRGBFillColor(ctx, 0.13, 0.10, 0.06, 0.94);
      }
      CGContextFillPath(ctx);
      CGContextRestoreGState(ctx);

      CGPathRelease(exclPath);
      CGPathRelease(triPath);
      CGColorSpaceRelease(cs);
      return YES;
   }];
}

+(id)imageNamed:(NSString *)name {
   NSImage *image=[[self allImages] objectForKey:name];
   if(image==nil){
    if ([name isEqualToString:@"NSAlertPanelExclamation"] ||
        [name isEqualToString:NSImageNameCaution]) {
     image = _edenCreateSystemWarningEmblem(NO);
     if (image != nil) {
      [image setName:name];
      return image;
     }
    } else if ([name isEqualToString:@"NSAlertPanelCritical"]) {
     image = _edenCreateSystemWarningEmblem(YES);
     if (image != nil) {
      [image setName:name];
      return image;
     }
    }
    NSArray *bundles=[self _checkBundles];
    int      i,count=[bundles count];

    for(i=0;i<count;i++){
     NSBundle *bundle=[bundles objectAtIndex:i];
     NSString *path=[bundle pathForImageResource:name];

     if(path!=nil){
         image=[[[NSImage alloc] initWithContentsOfFile:path] autorelease];
     } else {
         NSString *catalogPath=[bundle resourcePath];
         if(catalogPath!=nil){
          catalogPath=[catalogPath stringByAppendingPathComponent:@"Assets.car"];
          if([[NSFileManager defaultManager] fileExistsAtPath:catalogPath]){
           CUICatalog *cui=[[[CUICatalog alloc] initWithURL:[NSURL fileURLWithPath:catalogPath] error:NULL] autorelease];
           if(cui!=nil){
            CUINamedImage *named=[cui imageWithName:name scaleFactor:1.0];
            if(named!=nil){
             CGImageRef cgImg=[named createCGImage];
             if(cgImg!=NULL){
              NSSize ptSize=[named size];
              if(ptSize.width<=0 || ptSize.height<=0)
               ptSize=NSMakeSize(CGImageGetWidth(cgImg), CGImageGetHeight(cgImg));
              image=[[[NSImage alloc] initWithCGImage:cgImg size:ptSize] autorelease];
              CGImageRelease(cgImg);
             }
            }
           }
           if(image==nil){
            NSAssetCatalog *catalog=[NSAssetCatalog catalogWithContentsOfFile:catalogPath];
            if(catalog!=nil)
             image=[self _imageFromAssetCatalog:catalog name:name];
           }
          }
         }
     }
     if(image!=nil){
         [image setName:name];
         break;
     }
    }
    if(image==nil){
     BOOL isTmpl = YES;
     NSString *sym = _edenFallbackSymbolForImageName(name, &isTmpl);
     if(sym!=nil){
      image=[self imageWithSystemSymbolName:sym accessibilityDescription:name];
      if(image!=nil){
       [image setTemplate:isTmpl];
       [image setName:name];
      }
     }
    }
   }

  // Cocoa AppKit always returns the same shared cached image
   return image;
}

+ (instancetype)imageWithSize:(NSSize)size
                      flipped:(BOOL)drawingHandlerShouldBeCalledWithFlippedContext
               drawingHandler:(BOOL (^)(NSRect dstRect))drawingHandler {
   NSImage *image = [[[self alloc] initWithSize:size] autorelease];
   if (image == nil)
      return nil;

   NSCustomImageRep *rep = [[[NSCustomImageRep alloc]
       initWithSize:size
            flipped:drawingHandlerShouldBeCalledWithFlippedContext
     drawingHandler:drawingHandler] autorelease];
   if (rep != nil)
      [image addRepresentation:rep];
   return image;
}

+ (instancetype)imageWithSystemSymbolName:(NSString *)symbolName accessibilityDescription:(NSString *)description {
   NSString *resolved = _edenResolveCoreUISymbolName(symbolName);
   if (resolved == nil)
      return nil;

   NSImage *image = [[[NSImage alloc] initWithSize:NSMakeSize(16.0, 16.0)] autorelease];
   image->_symbolName = [resolved copy];
   image->_accessibilityDescription = [description copy];
   image->_isTemplate = YES;
   _edenPopulateSymbolReps(image, resolved, 16.0, nil);
   if ([[image representations] count] == 0)
      return nil;
   return image;
}

- (NSImage *)imageWithSymbolConfiguration:(NSImageSymbolConfiguration *)configuration {
   if (_symbolName == nil)
      return [[self copy] autorelease];

   NSImageSymbolConfiguration *merged = _symbolConfiguration
       ? [_symbolConfiguration configurationByApplyingConfiguration:configuration]
       : [[configuration copy] autorelease];

   CGFloat ptSize = _edenEffectiveSymbolPointSize(merged);
   double dummyRGBA[12];
   size_t dummyCount = 0;
   CUISymbolRenderMode renderMode = _edenSymbolRenderMode(merged, dummyRGBA, &dummyCount);

   NSImage *result = [[[NSImage alloc] initWithSize:NSMakeSize(ptSize, ptSize)] autorelease];
   result->_symbolName = [_symbolName copy];
   result->_symbolConfiguration = [merged retain];
   result->_accessibilityDescription = [_accessibilityDescription copy];
   result->_isTemplate = (renderMode == CUISymbolRenderModeMonochrome) ? YES : NO;
   _edenPopulateSymbolReps(result, _symbolName, ptSize, merged);
   return result;
}

- (NSImageSymbolConfiguration *)symbolConfiguration {
   return _symbolConfiguration;
}

- (NSString *)accessibilityDescription {
   return _accessibilityDescription;
}

- (void)setAccessibilityDescription:(NSString *)description {
   description = [description copy];
   [_accessibilityDescription release];
   _accessibilityDescription = description;
}

- (NSEdgeInsets)capInsets {
   return _capInsets;
}

- (void)setCapInsets:(NSEdgeInsets)capInsets {
   _capInsets = capInsets;
}

- (NSImageResizingMode)resizingMode {
   return _resizingMode;
}

- (void)setResizingMode:(NSImageResizingMode)resizingMode {
   _resizingMode = resizingMode;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   if([coder isKindOfClass:[NSKeyedArchiver class]]) {
        NSKeyedArchiver *keyed = (NSKeyedArchiver *)coder;
        NSData *data = [self TIFFRepresentation];

        [keyed encodeBytes:[data bytes] length:[data length]
            forKey:@"NSTIFFRepresentation"];
    } else {
        [NSException raise:NSInvalidArgumentException
            format:@"-[%@ %s] is not implemented for coder %@",
            [self class], sel_getName(_cmd), coder];
    }
}

-(id)initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    NSUInteger            length;
    const unsigned char  *tiff=[keyed decodeBytesForKey:@"NSTIFFRepresentation" returnedLength:&length];
    NSBitmapImageRep     *rep;

    if(tiff==NULL){
        [self release];
     return nil;
    }

    rep=[NSBitmapImageRep imageRepWithData:[NSData dataWithBytes:tiff length:length]];
    if(rep==nil){
        [self release];
     return nil;
    }

    _name=nil;
    _size=NSMakeSize(0,0);
    _representations=[NSMutableArray new];
    _capInsets=NSEdgeInsetsZero;
    _resizingMode=NSImageResizingModeStretch;

    [_representations addObject:rep];
    return self;
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not implemented for coder %@",[self class],sel_getName(_cmd),coder];
   }
   return nil;
}

-(id)initWithSize:(NSSize)size {
   _name=nil;
   _size=size;
   _representations=[NSMutableArray new];
   _capInsets=NSEdgeInsetsZero;
   _resizingMode=NSImageResizingModeStretch;
   return self;
}

-(id)init {
   return [self initWithSize:NSMakeSize(0,0)];
}

-(id)initWithData:(NSData *)data {
        Class repClass = [NSImageRep imageRepClassForData:data];
    NSArray *reps=nil;

    if([repClass respondsToSelector:@selector(imageRepsWithData:)])
     reps=[repClass performSelector:@selector(imageRepsWithData:) withObject:data];
    else if([repClass respondsToSelector:@selector(imageRepWithData:)]){
     NSImageRep *rep=[repClass performSelector:@selector(imageRepWithData:) withObject:data];

     if(rep!=nil)
      reps=[NSArray arrayWithObject:rep];
    }

        if([reps count]==0){
       [self release];
                return nil;
        }

        _name=nil;
    _size=NSMakeSize(0,0);
        _representations=[NSMutableArray new];
        _capInsets=NSEdgeInsetsZero;
        _resizingMode=NSImageResizingModeStretch;

        [_representations addObjectsFromArray:reps];

        return self;
}

-(id)initWithContentsOfFile:(NSString *)path {
   NSArray *reps=[NSImageRep imageRepsWithContentsOfFile:path];

   if([reps count]==0){
       [self release];
    return nil;
   }

   _name=nil;
   _size=NSMakeSize(0,0);
   _representations=[NSMutableArray new];
   _capInsets=NSEdgeInsetsZero;
   _resizingMode=NSImageResizingModeStretch;

   [_representations addObjectsFromArray:reps];

   return self;
}

-(id)initWithContentsOfURL:(NSURL *)url {
   NSData *data=[NSData dataWithContentsOfURL:url];

   if(data==nil){
    [self release];
    return nil;
}

   return [self initWithData:data];
}

-(id)initWithCGImage:(CGImageRef)cgImage size:(NSSize)size
{
    if (self = [self initWithSize:size]) {
        NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithCGImage:cgImage] autorelease];
        [_representations addObject:rep];
    }
    return self;
}

-(id)initWithPasteboard:(NSPasteboard *)pasteboard {

        NSString *available=[pasteboard availableTypeFromArray:[[self class] imageUnfilteredPasteboardTypes]];
        NSData *data = [pasteboard dataForType:available];
        if (data == nil) {
                [self release];
                return nil;
        }
        return [self initWithData:data];
}

-(id)initByReferencingFile:(NSString *)path {
   return [self initWithContentsOfFile:path];
}

-(id)initByReferencingURL:(NSURL *)url {
        // Better than nothing
        return [self initWithContentsOfURL:url];
}

-(void)dealloc {
   [_name release];
   [_backgroundColor release];
   [_representations release];
   [_symbolName release];
   [_symbolConfiguration release];
   [_accessibilityDescription release];
   [super dealloc];
}

-(id)copyWithZone:(NSZone *)zone {
   NSImage *result=NSCopyObject(self,0,zone);

   result->_name=[_name copy];
   result->_backgroundColor=[_backgroundColor copy];
   result->_representations=[_representations mutableCopy];
   result->_symbolName=[_symbolName copy];
   result->_symbolConfiguration=[_symbolConfiguration copy];
   result->_accessibilityDescription=[_accessibilityDescription copy];

   return result;
}

-(NSString *)name {
   return _name;
}

-(NSSize)size {
   if(_size.width==0.0 && _size.height==0.0){
    int i,count=[_representations count];
    NSSize  largestSize=NSMakeSize(0,0);

    for(i=0;i<count;i++){
     NSImageRep *check=[_representations objectAtIndex:i];
     NSSize      checkSize=[check size];

     if(checkSize.width*checkSize.height>largestSize.width*largestSize.height)
      largestSize=checkSize;
    }

    return largestSize;
   }

   return _size;
}

-(NSColor *)backgroundColor {
   return _backgroundColor;
}

-(BOOL)isFlipped {
   return _isFlipped;
}

-(BOOL)isTemplate {
   return _isTemplate;
}

-(BOOL)scalesWhenResized {
   return _scalesWhenResized;
}

-(BOOL)matchesOnMultipleResolution {
   return _matchesOnMultipleResolution;
}

-(BOOL)usesEPSOnResolutionMismatch {
   return _usesEPSOnResolutionMismatch;
}

-(BOOL)prefersColorMatch {
   return _prefersColorMatch;
}

-(NSImageCacheMode)cacheMode {
   return _cacheMode;
}

-(BOOL)isCachedSeparately {
   return _isCachedSeparately;
}

-(BOOL)cacheDepthMatchesImageDepth {
   return _cacheDepthMatchesImageDepth;
}

-(BOOL)isDataRetained {
   return _isDataRetained;
}

-(id)delegate {
   return _delegate;
}

-(BOOL)setName:(NSString *)name {
   if(_name!=nil && [[NSImage allImages] objectForKey:_name]==self)
    [[NSImage allImages] removeObjectForKey:_name];

   name=[name copy];
   [_name release];
   _name=name;

   if([[NSImage allImages] objectForKey:_name]!=nil)
    return NO;

   [[NSImage allImages] setObject:self forKey:_name];
   return YES;
}

-(void)setSize:(NSSize)size {
   _size=size;
   [self recache];
}

-(void)setBackgroundColor:(NSColor *)value {
   value=[value copy];
   [_backgroundColor release];
   _backgroundColor=value;
}

-(void)setFlipped:(BOOL)value {
   _isFlipped=value;
}

-(void)setTemplate:(BOOL)value {
   _isTemplate=value;
}

-(void)setScalesWhenResized:(BOOL)value {
   _scalesWhenResized=value;
}

-(void)setMatchesOnMultipleResolution:(BOOL)value {
   _matchesOnMultipleResolution=value;
}

-(void)setUsesEPSOnResolutionMismatch:(BOOL)value {
   _usesEPSOnResolutionMismatch=value;
}

-(void)setPrefersColorMatch:(BOOL)value {
   _prefersColorMatch=value;
}

-(void)setCacheMode:(NSImageCacheMode)value {
   _cacheMode=value;
}

-(void)setCachedSeparately:(BOOL)value {
   _isCachedSeparately=value;
}

-(void)setCacheDepthMatchesImageDepth:(BOOL)value {
   _cacheDepthMatchesImageDepth=value;
}

-(void)setDataRetained:(BOOL)value {
   _isDataRetained=value;
}

-(void)setDelegate:delegate {
   _delegate=delegate;
}

-(BOOL)isValid {
   if(_representations==nil || [_representations count]==0)
    return NO;
   for(NSImageRep *rep in _representations)
    if(rep!=nil)
     return YES;
   return NO;
}

-(NSArray *)representations {
   return _representations;
}

-(void)addRepresentation:(NSImageRep *)representation {
   if(representation!=nil)
    [_representations addObject:representation];
}

-(void)addRepresentations:(NSArray *)array {
   int i,count=[array count];

   for(i=0;i<count;i++)
    [self addRepresentation:[array objectAtIndex:i]];
}

-(void)removeRepresentation:(NSImageRep *)representation {
   [_representations removeObjectIdenticalTo:representation];
}

-(NSCachedImageRep *)_cachedImageRepCreateIfNeeded {
   int count=[_representations count];

   while(--count>=0){
    NSCachedImageRep *check=[_representations objectAtIndex:count];

    if([check isKindOfClass:[NSCachedImageRep class]]){

     if(_cacheIsValid)
     return check;

     [_representations removeObjectAtIndex:count];
   }
   }

   NSCachedImageRep *cached=[[NSCachedImageRep alloc] initWithSize:[self size] depth:0 separate:_isCachedSeparately alpha:YES];
   [self addRepresentation:cached];
   [cached release];
   return cached;
}

-(NSImageRep *)_bestUncachedRepresentationForDevice:(NSDictionary *)device {
   int i,count=[_representations count];

   for(i=0;i<count;i++){
    NSImageRep *check=[_representations objectAtIndex:i];

    if(![check isKindOfClass:[NSCachedImageRep class]]){
     return check;
    }
   }

   return nil;

}

-(NSImageRep *)_bestUncachedFallbackCachedRepresentationForDevice:(NSDictionary *)device size:(NSSize)size {
   int i,count=[_representations count];
   NSImageRep *best=nil;

   size.width=ABS(size.width);
   size.height=ABS(size.height);

   for(i=0;i<count;i++){
    NSImageRep *check=[_representations objectAtIndex:i];

    if(![check isKindOfClass:[NSCachedImageRep class]]){
     if(best==nil)
      best=check;
     else {
      NSSize checkSize=[check size];
      NSSize bestSize=[best size];
      float  checkArea=checkSize.width*checkSize.height;
      float  bestArea=bestSize.width*bestSize.height;
      float  desiredArea=size.width*size.height;

      // downsampling is better than upsampling
      if(bestArea<desiredArea && checkArea>=desiredArea)
       best=check;
      // downsampling a closer image is better
      if(checkArea<bestArea && checkArea>=desiredArea)
       best=check;
      // if we have to upsample, biggest is better
      if(checkArea>bestArea && bestArea<desiredArea)
       best=check;
    }
   }
   }

   if(best!=nil)
    return best;

   for(i=0;i<count;i++){
    NSImageRep *check=[_representations objectAtIndex:i];

    if([check isKindOfClass:[NSCachedImageRep class]]){
     return check;
    }
   }

   return nil;
}

-(NSImageRep *)bestRepresentationForDevice:(NSDictionary *)device {
   if(device==nil)
    device=[[NSGraphicsContext currentContext] deviceDescription];

   if([device objectForKey:NSDeviceIsPrinter]!=nil){
    int i,count=[_representations count];

    for(i=0;i<count;i++){
     NSImageRep *check=[_representations objectAtIndex:i];

     if(![check isKindOfClass:[NSCachedImageRep class]])
      return check;
    }
   }

   if([device objectForKey:NSDeviceIsScreen]!=nil){
    NSImageRep      *uncached=[self _bestUncachedRepresentationForDevice:device];
    NSImageCacheMode caching=_cacheMode;

    if(caching==NSImageCacheDefault){
     if([uncached isKindOfClass:[NSBitmapImageRep class]])
      caching=NSImageCacheBySize;
     else if([uncached isKindOfClass:[NSPDFImageRep class]])
      caching=NSImageCacheAlways;
     else if([uncached isKindOfClass:[NSEPSImageRep class]])
      caching=NSImageCacheAlways;
     else if([uncached isKindOfClass:[NSCustomImageRep class]])
      caching=NSImageCacheAlways;
    }

    switch(caching){

     case NSImageCacheDefault:
     case NSImageCacheAlways:
      break;

     case NSImageCacheBySize:
      if([[uncached colorSpaceName] isEqual:[device objectForKey:NSDeviceColorSpaceName]]){
       NSSize size=[self size];

       if((size.width==[uncached pixelsWide]) && (size.height==[uncached pixelsHigh])){
        int deviceBPS=[[device objectForKey:NSDeviceBitsPerSample] intValue];

        if(deviceBPS==[uncached bitsPerSample])
         return uncached;
       }
      }
      break;

     case NSImageCacheNever:
      return uncached;
    }

    NSCachedImageRep *cached=[self _cachedImageRepCreateIfNeeded];

    if(!_cacheIsValid){
     [self lockFocusOnRepresentation:cached];
     NSRect rect;
     rect.origin.x=0;
     rect.origin.y=0;
     rect.size=[self size];

     if([self scalesWhenResized]){
      [self drawRepresentation:uncached inRect:rect];
     }
     else
      [uncached drawAtPoint:rect.origin];

     [self unlockFocus];
     _cacheIsValid=YES;
    }

    return cached;
   }

   return [_representations lastObject];
}

-(void)recache {
// This doesn't actually remove the cache, it just marks it as invalid
// This is important because you can change the size of a drawn image
// and it doesn't destroy the cache. It is recached next time it is drawn.
   _cacheIsValid=NO;
}

-(void)cancelIncrementalLoad {
   for(NSImageRep *rep in [NSArray arrayWithArray:_representations])
    if([rep respondsToSelector:@selector(cancelIncrementalLoad)])
     [rep performSelector:@selector(cancelIncrementalLoad)];
   [self recache];
}

-(NSData *)TIFFRepresentation {
   return [self TIFFRepresentationUsingCompression:NSTIFFCompressionNone factor:0.0];
}

-(NSData *)TIFFRepresentationUsingCompression:(NSTIFFCompression)compression factor:(float)factor {
   NSMutableArray *bitmaps=[NSMutableArray array];
   NSArray        *reps=[NSArray arrayWithArray:_representations];
   BOOL            hasUncached=([self _bestUncachedRepresentationForDevice:nil]!=nil);

        for(NSImageRep *check in reps){
                if([check isKindOfClass:[NSBitmapImageRep class]]) {
                        [bitmaps addObject:check];
                } else if([check isKindOfClass:[NSCachedImageRep class]]) {
                        if(hasUncached)
                                continue;
                        // Focus directly on the cached rep instead of [self lockFocus]
                        // so _representations is neither mutated nor cleared.
                        NSRect r = { .origin = NSZeroPoint, .size = check.size };
                        [self lockFocusOnRepresentation:check];
                        NSBitmapImageRep *image = [[NSBitmapImageRep alloc] initWithFocusedViewRect: r];
                        [self unlockFocus];

                        if(image!=nil){
                                [bitmaps addObject:image];
                                [image release];
                        }
                } else {
                        NSSize size=[check size];
                        if(size.width<=0 || size.height<=0)
                                size=[self size];
                        if(size.width<=0 || size.height<=0)
                                continue;
                        NSBitmapImageRep *image=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:size.width pixelsHigh:size.height bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:32];

                        [self lockFocusOnRepresentation:image];
                        [check drawInRect:NSMakeRect(0,0,size.width,size.height)];
                        [self unlockFocus];

                        [bitmaps addObject:image];
                        [image release];
                }

   }

   return [NSBitmapImageRep TIFFRepresentationOfImageRepsInArray:bitmaps usingCompression:compression factor:factor];
}

-(void)lockFocus {
   [self lockFocusOnRepresentation:nil];
}

-(void)lockFocusOnRepresentation:(NSImageRep *)representation {
   NSGraphicsContext *context=nil;
   CGContextRef       graphicsPort;

   if(representation==nil){
// FIXME: Cocoa doesn't add the cached rep until the unlockFocus, it just creates the drawing context
// then snaps the image during unlock and adds it
    representation=[self _cachedImageRepCreateIfNeeded];

      [self lockFocusOnRepresentation:representation];
      NSRect rect;
      id uncached=[self _bestUncachedRepresentationForDevice:nil];
      rect.origin.x=0;
      rect.origin.y=0;
      rect.size=[self size];

  //    if([self scalesWhenResized])
         [uncached drawInRect:rect];
         // drawAtPoint: is not working with NSPDFImageRep
         // Should probably ditch all the caching stuff anyway as it is deprecated
    //   else
      //   [uncached drawAtPoint:rect.origin];

      [self unlockFocus];
      if (uncached != nil) {
         // Match macOS: lockFocus replaces uncached reps with the cached snapshot
         // so subsequent drawInRect: renders the lockFocus drawing instead of stale reps.
         [representation retain];
         [_representations removeAllObjects];
         [_representations addObject:representation];
         [representation release];
      }
      _cacheIsValid=YES;
   }

   NSGraphicsContext *prevContext = [NSGraphicsContext currentContext];
   if([representation isKindOfClass:[NSCachedImageRep class]])
    context=[NSGraphicsContext graphicsContextWithWindow:[(NSCachedImageRep *)representation window]];
   else if([representation isKindOfClass:[NSBitmapImageRep class]])
    context=[NSGraphicsContext graphicsContextWithBitmapImageRep:(NSBitmapImageRep *)representation];
   if ([NSGraphicsContext currentContext] != prevContext)
    [NSGraphicsContext setCurrentContext:prevContext];

   if(context==nil){
    [NSException raise:NSInvalidArgumentException format:@"NSImageRep %@ can not be lockFocus'd"];
    return;
   }

   [NSGraphicsContext saveGraphicsState];
   [NSGraphicsContext setCurrentContext:context];

   graphicsPort=NSCurrentGraphicsPort();
   CGContextSaveGState(graphicsPort);
   CGContextClipToRect(graphicsPort,NSMakeRect(0,0,[representation size].width,[representation size].height));

        // Some fake view, just so the context knows if it's flipped or not
        NSView *view = [[[NSImageCacheView alloc] initWithFlipped:[self isFlipped]] autorelease];
        (void)view;
    [[context focusStack] addObject:self];

        if([self isFlipped]){
    CGAffineTransform flip={1,0,0,-1,0,[self size].height};
    CGContextConcatCTM(graphicsPort,flip);
   }

}

-(void)unlockFocus {
        // Remove the pushed view
        [[[NSGraphicsContext currentContext] focusStack] removeLastObject];

        CGContextRef graphicsPort=NSCurrentGraphicsPort();

   CGContextRestoreGState(graphicsPort);

   [NSGraphicsContext restoreGraphicsState];
}

-(BOOL)drawRepresentation:(NSImageRep *)representation inRect:(NSRect)rect {
   NSColor *bg=[self backgroundColor];

   if(bg!=nil){
    [bg setFill];
   NSRectFill(rect);
   }

   return [representation drawInRect:rect];
}

-(void)compositeToPoint:(NSPoint)point fromRect:(NSRect)rect operation:(NSCompositingOperation)operation {
   [self compositeToPoint:point fromRect:rect operation:operation fraction:1.0];
}

-(void)compositeToPoint:(NSPoint)point fromRect:(NSRect)source operation:(NSCompositingOperation)operation fraction:(CGFloat)fraction {
   /* Compositing is a blitting operation. We simulate it using the draw operation.

      Compositing does not honor all aspects of the CTM, e.g. it will keep an image upright regardless of the orientation of CTM.
      To deal with that we use a negative height in a flipped coordinate system.
      There are probably other cases which are not right here.
    */

   NSSize size=[self size];
   NSRect rect=NSMakeRect(point.x,point.y,size.width,size.height);

   NSGraphicsContext *graphicsContext=[NSGraphicsContext currentContext];
   CGContextRef context=[graphicsContext graphicsPort];

   CGContextSaveGState(context);
   if([[NSGraphicsContext currentContext] isFlipped]){
    rect.size.height=-rect.size.height;
   }

   [self drawInRect:rect fromRect:source operation:operation fraction:fraction];
   CGContextRestoreGState(context);
}

-(void)compositeToPoint:(NSPoint)point operation:(NSCompositingOperation)operation {
   [self compositeToPoint:point operation:operation fraction:1.0];
}

-(void)compositeToPoint:(NSPoint)point operation:(NSCompositingOperation)operation fraction:(CGFloat)fraction {
   [self compositeToPoint:point fromRect:NSZeroRect operation:operation fraction:fraction];
}

-(void)dissolveToPoint:(NSPoint)point fraction:(CGFloat)fraction {
   [self dissolveToPoint:point fromRect:NSZeroRect fraction:fraction];
}

-(void)dissolveToPoint:(NSPoint)point fromRect:(NSRect)rect fraction:(CGFloat)fraction {
   [self compositeToPoint:point fromRect:rect operation:NSCompositeSourceOver fraction:fraction];
}

-(void)drawAtPoint:(NSPoint)point fromRect:(NSRect)source operation:(NSCompositingOperation)operation fraction:(CGFloat)fraction {
   NSSize size=[self size];

   [self drawInRect:NSMakeRect(point.x,point.y,size.width,size.height) fromRect:source operation:operation fraction:fraction];
}

-(BOOL)_edenDrawNineSlicedInRect:(NSRect)rect operation:(NSCompositingOperation)operation fraction:(CGFloat)fraction {
    NSSize imgSize = [self size];
    if (imgSize.width <= 0.0 || imgSize.height <= 0.0 || rect.size.width <= 0.0 || rect.size.height <= 0.0)
        return NO;

    CGFloat capL = MAX(0.0, _capInsets.left);
    CGFloat capR = MAX(0.0, _capInsets.right);
    CGFloat capB = MAX(0.0, _capInsets.bottom);
    CGFloat capT = MAX(0.0, _capInsets.top);
    if (capL == 0.0 && capR == 0.0 && capB == 0.0 && capT == 0.0)
        return NO;
    if (capL + capR >= imgSize.width || capB + capT >= imgSize.height)
        return NO;

    CGFloat dstL = capL, dstR = capR;
    if (dstL + dstR > rect.size.width) {
        CGFloat s = rect.size.width / (dstL + dstR);
        dstL *= s;
        dstR *= s;
    }
    CGFloat dstB = capB, dstT = capT;
    if (dstB + dstT > rect.size.height) {
        CGFloat s = rect.size.height / (dstB + dstT);
        dstB *= s;
        dstT *= s;
    }

    CGContextRef context = NSCurrentGraphicsPort();
    NSImageRep *rep = [self _bestUncachedFallbackCachedRepresentationForDevice:nil size:rect.size];
    CGImageRef cgImg = [rep isKindOfClass:[NSBitmapImageRep class]] ? [(NSBitmapImageRep *)rep CGImage] : NULL;
    if (context == NULL || cgImg == NULL)
        return NO;

    CGFloat pxW = (CGFloat)CGImageGetWidth(cgImg);
    CGFloat pxH = (CGFloat)CGImageGetHeight(cgImg);
    CGFloat sxScale = pxW / imgSize.width;
    CGFloat syScale = pxH / imgSize.height;

    CGFloat srcX[3] = { 0.0, capL * sxScale, (imgSize.width - capR) * sxScale };
    CGFloat srcW[3] = { capL * sxScale, (imgSize.width - capL - capR) * sxScale, capR * sxScale };
    CGFloat dstX[3] = { rect.origin.x, rect.origin.x + dstL, rect.origin.x + rect.size.width - dstR };
    CGFloat dstW[3] = { dstL, rect.size.width - dstL - dstR, dstR };

    CGFloat srcY[3] = { (imgSize.height - capB) * syScale, capT * syScale, 0.0 };
    CGFloat srcH[3] = { capB * syScale, (imgSize.height - capB - capT) * syScale, capT * syScale };
    CGFloat dstY[3] = { rect.origin.y, rect.origin.y + dstB, rect.origin.y + rect.size.height - dstT };
    CGFloat dstH[3] = { dstB, rect.size.height - dstB - dstT, dstT };
    if (_isFlipped) {
        /* Match NSImage -isFlipped: mirror the slice rows vertically inside rect. */
        for (int row = 0; row < 3; row++) {
            dstY[row] = rect.origin.y + rect.size.height - (dstY[row] - rect.origin.y) - dstH[row];
        }
    }
    CGFloat tileW = imgSize.width - capL - capR;
    CGFloat tileH = imgSize.height - capB - capT;

    CGContextSaveGState(context);
    if (CGContextSupportsGlobalAlpha(context))
        CGContextSetAlpha(context, fraction);
    [[NSGraphicsContext currentContext] setCompositingOperation:operation];

    for (int row = 0; row < 3; row++) {
        if (srcH[row] <= 0.0 || dstH[row] <= 0.0)
            continue;
        for (int col = 0; col < 3; col++) {
            if (srcW[col] <= 0.0 || dstW[col] <= 0.0)
                continue;
            CGRect crop = CGRectMake(srcX[col], srcY[row], srcW[col], srcH[row]);
            CGImageRef slice = CGImageCreateWithImageInRect(cgImg, crop);
            if (slice == NULL)
                continue;
            CGRect dRect = CGRectMake(dstX[col], dstY[row], dstW[col], dstH[row]);
            if (_resizingMode == NSImageResizingModeTile && (col == 1 || row == 1)) {
                CGFloat stepX = (col == 1 && tileW > 0.0) ? tileW : dRect.size.width;
                CGFloat stepY = (row == 1 && tileH > 0.0) ? tileH : dRect.size.height;
                CGContextSaveGState(context);
                CGContextClipToRect(context, dRect);
                for (CGFloat ty = dRect.origin.y; ty < dRect.origin.y + dRect.size.height; ty += stepY) {
                    for (CGFloat tx = dRect.origin.x; tx < dRect.origin.x + dRect.size.width; tx += stepX) {
                        CGContextDrawImage(context, CGRectMake(tx, ty, stepX, stepY), slice);
                    }
                }
                CGContextRestoreGState(context);
            } else {
                CGContextDrawImage(context, dRect, slice);
            }
            CGImageRelease(slice);
        }
    }

    CGContextRestoreGState(context);
    return YES;
}

-(void)drawInRect:(NSRect)rect fromRect:(NSRect)source operation:(NSCompositingOperation)operation fraction:(CGFloat)fraction {

        // Keep a lid on any intermediate allocations while producing caches
        NSAutoreleasePool *pool=[NSAutoreleasePool new];

        if (_capInsets.top > 0.0 || _capInsets.left > 0.0 || _capInsets.bottom > 0.0 || _capInsets.right > 0.0) {
            NSRect capFullRect = { .origin = NSZeroPoint, .size = self.size };
            if (NSIsEmptyRect(source) || NSEqualRects(source, capFullRect)) {
                if ([self _edenDrawNineSlicedInRect:rect operation:operation fraction:fraction]) {
                    [pool release];
                    return;
                }
            }
        }

        if (_symbolName != nil && NSIsEmptyRect(source)) {
            CGContextRef ctx = NSCurrentGraphicsPort();
            if (ctx != NULL && rect.size.width > 0 && rect.size.height > 0) {
                double rgbaColors[12] = {0};
                size_t colorCount = 0;
                CUISymbolRenderMode renderMode = _edenSymbolRenderMode(_symbolConfiguration, rgbaColors, &colorCount);
                if (renderMode == CUISymbolRenderModeMonochrome && _isTemplate) {
                    NSColor *labelRgb = [[NSColor labelColor] colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
                    CGFloat r = 0.0, g = 0.0, b = 0.0, a = 1.0;
                    if (labelRgb != nil) [labelRgb getRed:&r green:&g blue:&b alpha:&a];
                    rgbaColors[0] = (double)r;
                    rgbaColors[1] = (double)g;
                    rgbaColors[2] = (double)b;
                    rgbaColors[3] = (double)a;
                    colorCount = 1;
                }
                double fontWeight = (_symbolConfiguration && [_symbolConfiguration _edenHasWeight])
                    ? (double)[_symbolConfiguration weight]
                    : (double)NAN;
                double ptSize = (double)MAX(rect.size.width, rect.size.height);
                CGImageRef cgImg = CUICopySystemSymbolImageEx((CFStringRef)_symbolName,
                                                              ptSize,
                                                              2.0,
                                                              fontWeight,
                                                              renderMode,
                                                              colorCount > 0 ? rgbaColors : NULL,
                                                              colorCount);
                if (cgImg != NULL) {
                    CGContextSaveGState(ctx);
                    if (CGContextSupportsGlobalAlpha(ctx))
                        CGContextSetAlpha(ctx, fraction);
                    [[NSGraphicsContext currentContext] setCompositingOperation:operation];
                    CGContextDrawImage(ctx, rect, cgImg);
                    CGContextRestoreGState(ctx);
                    CGImageRelease(cgImg);
                    [pool release];
                    return;
                }
            }
        }
   NSImageRep        *any=[[[self _bestUncachedFallbackCachedRepresentationForDevice:nil size:rect.size] retain] autorelease];
   if (any == nil) {
    [pool release];
    return;
   }
   NSImageRep        *cachedRep=nil;
   CGContextRef       context;
        NSRect fullRect = { .origin = NSZeroPoint, .size = self.size };
        BOOL drawFullImage = (NSIsEmptyRect(source) || NSEqualRects(source, fullRect));
        BOOL isVectorRep = ([any isKindOfClass:[NSPDFImageRep class]] ||
                            [any isKindOfClass:[NSEPSImageRep class]] ||
                            [any isKindOfClass:[NSCustomImageRep class]]);
        BOOL canCache = drawFullImage && !_isFlipped && !isVectorRep;

        if (drawFullImage) {
                // An NSCachedImageRep from lockFocus already reflects _isFlipped;
                // uncached bitmap and vector reps can be drawn directly when unflipped,
                // preserving resolution-independent rendering at arbitrary scale factors.
                if([any isKindOfClass:[NSCachedImageRep class]] ||
                   (!_isFlipped && ([any isKindOfClass:[NSBitmapImageRep class]] || isVectorRep))) {
                        cachedRep=any;
                }
        }

        if(cachedRep==nil) {
                // Looks like we need to create a cached rep for this image
                NSImageRep       *uncached=any;
                NSSize            uncachedSize=[uncached size];
                BOOL              useSourceRect=NSIsEmptyRect(source)?NO:YES;
                NSSize            cachedSize=useSourceRect?source.size:uncachedSize;

                // Create a cached image rep to hold our image
                NSCachedImageRep *cached=[[[NSCachedImageRep alloc] initWithSize:cachedSize depth:0 separate:YES alpha:YES] autorelease]; // remember that pool we created earlier

                // a non-nil object passed here means we need to manually add the rep
                [self lockFocusOnRepresentation: cached];

                context=NSCurrentGraphicsPort();
                if(useSourceRect) {
                        // move to the origin of the source rect - remember we've locked focus so we've got a fresh CTM to work with
                        CGContextTranslateCTM(context,-source.origin.x,-source.origin.y);
                }
                // lockFocusOnRepresentation: already flipped the CTM when _isFlipped is YES;
                // do not flip a second time here.
                // Draw into the new cache rep
                [self drawRepresentation:uncached inRect:NSMakeRect(0,0,uncachedSize.width,uncachedSize.height)];

                [self unlockFocus];

                // And keep it if it makes sense
                if (canCache) {
                        [self addRepresentation: cached];
                }

                cachedRep=cached;
        }

        // OK now we've got a rep we can draw

        context=NSCurrentGraphicsPort();

        CGContextSaveGState(context);

        if (CGContextSupportsGlobalAlpha(context) == NO) {
                // That should really be done by setting the context alpha - and the compositing done in the context implementation
                if(fraction!=1.0){
                        // fraction is accomplished with a 1x1 alpha mask
                        // FIXME: could use a float format image to completely preserve fraction
                        uint8_t           bytes[1]={ MIN(MAX(0,fraction*255),255) };
                        CGDataProviderRef provider=CGDataProviderCreateWithData(NULL,bytes,1,NULL);
                        CGImageRef        mask=CGImageMaskCreate(1,1,8,8,1,provider,NULL,NO);

                        CGContextClipToMask(context,rect,mask);
                        CGImageRelease(mask);
                        CGDataProviderRelease(provider);
                }
        } else {
                CGContextSetAlpha(context, fraction);
        }
        [[NSGraphicsContext currentContext] setCompositingOperation:operation];

        BOOL useTransparencyLayer = (isVectorRep && cachedRep == any &&
                                     (fraction != 1.0 || operation != NSCompositeSourceOver));
        if (useTransparencyLayer) {
                CGContextBeginTransparencyLayerWithRect(context, rect, NULL);
        }

        [self drawRepresentation: cachedRep inRect:rect];

        if (useTransparencyLayer) {
                CGContextEndTransparencyLayer(context);
        }

        CGContextRestoreGState(context);

        [pool release];
}

-(NSString *)description {
   NSSize size=[self size];

   return [NSString stringWithFormat:@"<%@[0x%lx] name: %@ size: { %f, %f } representations: %@>", [self class], self, _name, size.width, size.height, _representations];
}

@end

@implementation NSBundle(NSImage)

-(NSString *)pathForImageResource:(NSString *)name {
    NSString *extension = [name pathExtension];
    if (extension && extension.length) {
        NSString *baseName=[name stringByDeletingPathExtension];
        return [self pathForResource:baseName ofType:extension];
    }
   NSArray *types=[NSImage imageFileTypes];
   int      i,count=[types count];

   for(i=0;i<count;i++){
    NSString *type=[types objectAtIndex:i];
    NSString *path=[self pathForResource:name ofType:type];

    if(path!=nil)
     return path;
   }

   return [self pathForResource:[name stringByDeletingPathExtension] ofType:[name pathExtension]];
}

@end
