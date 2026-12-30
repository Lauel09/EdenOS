/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
   Copyright (c) 2022-2024 Zoe Knox <zoe@ravynsoft.com>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#include <string.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSFontDescriptor.h>
#import <AppKit/NSFontFamily.h>
#import <AppKit/NSFontTypeface.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSFontManager.h>

#import <CoreText/CoreText.h>
#import <Onyx2D/O2Font.h>
#import <objc/runtime.h>

FOUNDATION_EXPORT char *NSUnicodeToSymbol(const unichar *characters,unsigned length,
  BOOL lossy,unsigned *resultLength,NSZone *zone);

@implementation NSNibFontNameTranslator
// It seems the default mapping should really go to some platform specific place
-(NSString *)translateToNibFontName:(NSString *)name {
        NSString *displayName = [O2Font displayNameForPostscriptName:name];
        if([displayName isEqual:@"Inter-Regular"])
                return[O2Font postscriptNameForDisplayName:@"Helvetica"];
        if([displayName isEqual:@"Inter-Bold"])
                return @"Helvetica-Bold";
        if([displayName isEqual:@"Inter-Italic"])
                return @"Helvetica-Oblique";
        if([displayName isEqual:@"Inter-Bold Italic"])
                return @"Helvetica-BoldOblique";

        if([displayName isEqual:@"Nimbus Roman-Regular"])
                return @"Times-Roman";
        if([displayName isEqual:@"JetBrainsMono-Regular"] || [displayName isEqual:@"Source Code Pro-Regular"])
                return @"Courier";

        return name;
}

-(NSString *)translateFromNibFontName:(NSString *)name {

        if ([name isEqual:@"Helvetica"] || [name isEqual:@".AppleSystemUIFont"])
                return [O2Font postscriptNameForDisplayName:@"Inter-Regular"];
        if([name isEqual:@"Helvetica-Bold"] || [name isEqual:@".AppleSystemUIFontBold"])
                return [O2Font postscriptNameForDisplayName:@"Inter-Bold"];
        if([name isEqual:@"Helvetica-Oblique"])
                return [O2Font postscriptNameForDisplayName:@"Inter-Italic"];
        if([name isEqual:@"Helvetica-BoldOblique"])
                return [O2Font postscriptNameForDisplayName:@"Inter-Bold Italic"];

        if([name isEqual:@"Times-Roman"])
                return [O2Font postscriptNameForDisplayName:@"Nimbus Roman-Regular"];
        if([name isEqual:@"Ohlfs"])
                return [O2Font postscriptNameForDisplayName:@"Nimbus Mono PS-Regular"];
        if([name isEqual:@"Courier"])
                return [O2Font postscriptNameForDisplayName:@"JetBrainsMono-Regular"];

        if([name isEqual:@"LucidaGrande"])
                return [O2Font postscriptNameForDisplayName:@"URW Bookman-Light"];
        if([name isEqual:@"LucidaGrande-Bold"])
                return [O2Font postscriptNameForDisplayName:@"URW Bookman-Demi"];

    // Special fonts used by Xcode 5 when compiling some xibs
        if([name isEqual:@".LucidaGrandeUI"])
                return [O2Font postscriptNameForDisplayName:@"URW Bookman-Light"];
        if([name isEqual:@".LucidaGrandeUI-Bold"])
                return [O2Font postscriptNameForDisplayName:@"URW Bookman-Demi"];

        if([name isEqual:@"HelveticaNeue-CondensedBold"])
                return [O2Font postscriptNameForDisplayName:@"Inter-Bold"];
        if([name isEqual:@"HelveticaNeue-Bold"])
                return [O2Font postscriptNameForDisplayName:@"Inter-Bold"];
        if([name isEqual:@"HelveticaNeue-Regular"])
                return [O2Font postscriptNameForDisplayName:@"Inter-Regular"];

        return name;
}

@end

@implementation NSFont

static char kNSFontRenderingModeKey;
static char kNSFontScreenFontsKey;
static NSNibFontNameTranslator* _nibFontTranslator = nil;

static unsigned _fontCacheCapacity=0;
static unsigned _fontCacheSize=0;
static NSFont **_fontCache=NULL;
static NSMutableDictionary *_uiFontCache=nil;

static NSLock *_cacheLock=nil;

+(void)initialize {
   if(self==[NSFont class]){
    _fontCacheCapacity=4;
    _fontCacheSize=0;
    _fontCache=NSZoneMalloc([self zone],sizeof(NSFont *)*_fontCacheCapacity);
    _uiFontCache=[[NSMutableDictionary alloc] init];
    _nibFontTranslator = [[NSNibFontNameTranslator alloc] init];
    _cacheLock = [[NSLock alloc] init];
   }
}

+(unsigned long)_cacheIndexOfFontWithName:(NSString *)name size:(CGFloat)size {
   unsigned long i;

   for(i=0;i<_fontCacheSize;i++){
    NSFont *check=_fontCache[i];

    if(check!=nil && [[check fontName] isEqualToString:name] && [check pointSize]==size)
     return i;
   }

   return NSNotFound;
}

+(NSFont *)cachedFontWithName:(NSString *)name size:(CGFloat)size {

    NSFont *font = nil;
    [_cacheLock lock];
    unsigned long i=[self _cacheIndexOfFontWithName:name size:size];

    font = (i==NSNotFound)?(NSFont *)nil:_fontCache[i];
    [_cacheLock unlock];
    return font;
}

+(void)addFontToCache:(NSFont *)font {

        if (font == nil) {
                return;
        }
   unsigned long i;

    /* A20: the cache must retain: fonts are created autoreleased
     * (+fontWithName:) and stored here from -initWithName:; without a
     * retain the end-of-event pool drain frees them and the cache
     * dangles (first reuse crashes - menu tracking drew with fresh
     * menu fonts, then died at the next pool drain). Fonts are
     * effectively immortal once cached, as in the system font cache. */
    [_cacheLock lock];
   for(i=0;i<_fontCacheSize;i++){
    if(_fontCache[i]==nil){
     _fontCache[i]=[font retain];
        [_cacheLock unlock];
     return;
    }
   }

   if(_fontCacheSize>=_fontCacheCapacity){
    _fontCacheCapacity*=2;
    _fontCache=NSZoneRealloc([self zone],_fontCache,sizeof(NSFont *)*_fontCacheCapacity);
   }
   _fontCache[_fontCacheSize++]=[font retain];
    [_cacheLock unlock];
}

+(void)removeFontFromCache:(NSFont *)font {
    [_cacheLock lock];
   unsigned long i=[self _cacheIndexOfFontWithName:[font fontName] size:[font pointSize]];

   if(i!=NSNotFound) {
    _fontCache[i]=nil;
   }
    [_cacheLock unlock];
}

+(CGFloat)systemFontSize {
   return 13.0;
}

+(CGFloat)smallSystemFontSize {
   return 11.0;
}

+(CGFloat)labelFontSize {
   return 10.0;
}

+(CGFloat)systemFontSizeForControlSize:(NSControlSize)size {
   switch(size){
    default:
    case NSRegularControlSize:
     return 13.0;

    case NSSmallControlSize:
     return 11.0;

    case NSMiniControlSize:
     return 9.0;

    case NSControlSizeLarge:
     return 13.0;
   }
}

-(id)_initWithCTFont:(CTFontRef)ctFont name:(NSString *)name {
   if (ctFont == NULL) {
      [self release];
      return nil;
   }
   _ctFont = (CTFontRef)CFRetain(ctFont);
   _cgFont = CTFontCopyGraphicsFont(_ctFont, NULL);
   if (_cgFont == NULL) {
      CFRelease(_ctFont);
      _ctFont = NULL;
      [self release];
      return nil;
   }

   _pointSize = CTFontGetSize(_ctFont);
   if (_pointSize <= 0.0) {
      _pointSize = 13.0;
   }
   _matrix[0] = _pointSize;
   _matrix[1] = 0;
   _matrix[2] = 0;
   _matrix[3] = _pointSize;
   _matrix[4] = 0;
   _matrix[5] = 0;

   if (name != nil && [name length] > 0) {
      _name = [name copy];
   } else {
      NSString *ps = (NSString *)CTFontCopyPostScriptName(_ctFont);
      if (ps != nil && [ps length] > 0) {
         _name = ps;
      } else {
         if (ps != nil)
            [ps release];
         NSString *full = (NSString *)CTFontCopyFullName(_ctFont);
         _name = (full != nil && [full length] > 0) ? full : [@"Inter-Regular" copy];
      }
   }

   if ([_name isEqualToString:@"Symbol"])
      _encoding = NSSymbolStringEncoding;
   else
      _encoding = NSUnicodeStringEncoding;

   return self;
}

+(NSFont *)_uiFontOfType:(CTFontUIFontType)type size:(CGFloat)size fallbackName:(NSString *)fallbackName
{
   NSString *cacheKey = [NSString stringWithFormat:@"ui_%u_%.3f", (unsigned)type, (double)size];
   [_cacheLock lock];
   NSFont *cached = [_uiFontCache objectForKey:cacheKey];
   [_cacheLock unlock];
   if (cached != nil) {
      return cached;
   }

   NSFont *result = nil;
   CTFontRef ctFont = CTFontCreateUIFontForLanguage(type, size, nil);
   if (ctFont != NULL) {
      result = [[[NSFont alloc] _initWithCTFont:ctFont name:nil] autorelease];
      CFRelease(ctFont);
   }
   if (result == nil) {
      CGFloat fallbackSize = (size <= 0.0) ? 13.0 : size;
      result = [NSFont fontWithName:[O2Font postscriptNameForDisplayName:fallbackName] size:fallbackSize];
   }
   if (result != nil) {
      [_cacheLock lock];
      [_uiFontCache setObject:result forKey:cacheKey];
      [_cacheLock unlock];
   }
   O2FontLog(@"asked for type: %d got font: %@", type, result);
   return result;
}

+(NSFont *)boldSystemFontOfSize:(CGFloat)size {
   return [self _uiFontOfType:kCTFontEmphasizedSystemFontType
                         size:(size <= 0.0) ? 13.0 : size
                 fallbackName:@"Inter-Bold"];
}

+(NSFont *)controlContentFontOfSize:(CGFloat)size {
   return [self _uiFontOfType:kCTFontControlContentFontType
                         size:(size <= 0.0) ? 12.0 : size
                 fallbackName:@"Inter-Regular"];
}

+(NSFont *)labelFontOfSize:(CGFloat)size {
   return [self _uiFontOfType:kCTFontLabelFontType
                         size:(size <= 0.0) ? 10.0 : size
                 fallbackName:@"Inter-Regular"];
}

+(NSFont *)menuFontOfSize:(CGFloat)size {
   return [self _uiFontOfType:kCTFontMenuItemFontType
                         size:(size <= 0.0) ? 13.0 : size
                 fallbackName:@"Inter-Regular"];
}

+(NSFont *)menuBarFontOfSize:(CGFloat)size {
   return [self _uiFontOfType:kCTFontMenuTitleFontType
                         size:(size <= 0.0) ? 13.0 : size
                 fallbackName:@"Inter-Regular"];
}

+(NSFont *)messageFontOfSize:(CGFloat)size {
   return [self _uiFontOfType:kCTFontSystemFontType
                         size:(size <= 0.0) ? 13.0 : size
                 fallbackName:@"Inter-Regular"];
}

+(NSFont *)paletteFontOfSize:(CGFloat)size {
   return [self _uiFontOfType:kCTFontPaletteFontType
                         size:(size <= 0.0) ? 11.0 : size
                 fallbackName:@"Inter-Regular"];
}

+(NSFont *)systemFontOfSize:(CGFloat)size {
   return [self messageFontOfSize:size];
}

+(NSFont *)systemFontOfSize:(CGFloat)fontSize weight:(CGFloat)weight {
   CGFloat sz = (fontSize <= 0.0) ? 13.0 : fontSize;
   NSString *cacheKey = [NSString stringWithFormat:@"sysw_%.3f_%.3f", (double)sz, (double)weight];
   [_cacheLock lock];
   NSFont *cached = [_uiFontCache objectForKey:cacheKey];
   [_cacheLock unlock];
   if (cached != nil) {
      return cached;
   }

   NSFont *font = nil;
   NSDictionary *traits = [NSDictionary dictionaryWithObject:[NSNumber numberWithDouble:(double)weight]
                                                      forKey:(id)kCTFontWeightTrait];
   NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:@".AppleSystemUIFont", (id)kCTFontFamilyNameAttribute, traits, (id)kCTFontTraitsAttribute, nil];
   CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes((CFDictionaryRef)attrs);
   if (desc != NULL) {
      CTFontRef ctFont = CTFontCreateWithFontDescriptor(desc, sz, NULL);
      CFRelease(desc);
      if (ctFont != NULL) {
         font = [[[NSFont alloc] _initWithCTFont:ctFont name:nil] autorelease];
         CFRelease(ctFont);
      }
   }

   if (font == nil) {
      if (weight >= NSFontWeightBold - 0.01) {
         font = [self boldSystemFontOfSize:sz];
      } else {
         font = [self systemFontOfSize:sz];
      }
   }
   if (font != nil) {
      [_cacheLock lock];
      [_uiFontCache setObject:font forKey:cacheKey];
      [_cacheLock unlock];
   }
   return font;
}

+(NSFont *)monospacedSystemFontOfSize:(CGFloat)fontSize weight:(CGFloat)weight {
   CGFloat sz = (fontSize <= 0.0) ? 13.0 : fontSize;
   NSFont *font = nil;

   if (weight >= NSFontWeightBold - 0.01) {
      font = [NSFont fontWithName:@"JetBrainsMono-Bold" size:sz];
   } else if (weight >= NSFontWeightSemibold - 0.01) {
      font = [NSFont fontWithName:@"JetBrainsMono-SemiBold" size:sz];
   }
   if (font == nil) {
      font = [self userFixedPitchFontOfSize:sz];
   }
   return font ? font : [self systemFontOfSize:sz];
}

+(NSFont *)monospacedDigitSystemFontOfSize:(CGFloat)fontSize weight:(CGFloat)weight {
   CGFloat sz = (fontSize <= 0.0) ? 13.0 : fontSize;
   NSString *cacheKey = [NSString stringWithFormat:@"monodigit_%.3f_%.3f", (double)sz, (double)weight];
   [_cacheLock lock];
   NSFont *cached = [_uiFontCache objectForKey:cacheKey];
   [_cacheLock unlock];
   if (cached != nil) {
      return cached;
   }

   NSDictionary *traits = [NSDictionary dictionaryWithObject:[NSNumber numberWithDouble:(double)weight]
                                                      forKey:(id)kCTFontWeightTrait];
   NSDictionary *attrs = [NSDictionary dictionaryWithObjectsAndKeys:@".AppleSystemUIFont", (id)kCTFontFamilyNameAttribute, traits, (id)kCTFontTraitsAttribute, nil];
   CTFontDescriptorRef baseDesc = CTFontDescriptorCreateWithAttributes((CFDictionaryRef)attrs);
   NSFont *font = nil;
   if (baseDesc != NULL) {
      NSNumber *type = [NSNumber numberWithInt:6]; /* kNumberSpacingType */
      NSNumber *selector = [NSNumber numberWithInt:1]; /* monospaced numbers */
      CTFontDescriptorRef featureDesc = CTFontDescriptorCreateCopyWithFeature(baseDesc, (CFNumberRef)type, (CFNumberRef)selector);
      CFRelease(baseDesc);
      if (featureDesc != NULL) {
         CTFontRef ctFont = CTFontCreateWithFontDescriptor(featureDesc, sz, NULL);
         CFRelease(featureDesc);
         if (ctFont != NULL) {
            font = [[[NSFont alloc] _initWithCTFont:ctFont name:nil] autorelease];
            CFRelease(ctFont);
         }
      }
   }
   if (font == nil)
      font = [self monospacedSystemFontOfSize:sz weight:weight];
   if (font == nil)
      font = [self systemFontOfSize:sz];
   if (font != nil) {
      [_cacheLock lock];
      [_uiFontCache setObject:font forKey:cacheKey];
      [_cacheLock unlock];
   }
   return font;
}

+(NSFont *)titleBarFontOfSize:(CGFloat)size {
   return [self boldSystemFontOfSize:size];
}

+(NSFont *)toolTipsFontOfSize:(CGFloat)size {
   return [self _uiFontOfType:kCTFontToolTipFontType
                         size:(size <= 0.0) ? 11.0 : size
                 fallbackName:@"Inter-Regular"];
}

static NSFont *sUserFont = nil;
static NSFont *sUserFixedPitchFont = nil;

+(NSFont *)userFontOfSize:(CGFloat)size {
   if(sUserFont!=nil)
      return [sUserFont fontWithSize:(size <= 0.0) ? 12.0 : size];
   return [NSFont fontWithName:@"Inter-Regular" size:(size <= 0.0) ? 12.0 : size];
}

+(NSFont *)userFixedPitchFontOfSize:(CGFloat)size {
   if(sUserFixedPitchFont!=nil)
      return [sUserFixedPitchFont fontWithSize:(size <= 0.0) ? 11.0 : size];
   return [NSFont fontWithName:@"JetBrainsMono-Regular" size:(size <= 0.0) ? 11.0 : size];
}

+(void)setUserFont:(NSFont *)value {
   value=[value retain];
   [sUserFont release];
   sUserFont=value;
   [[NSNotificationCenter defaultCenter] postNotificationName:NSFontSetChangedNotification object:nil];
}

+(void)setUserFixedPitchFont:(NSFont *)value {
   value=[value retain];
   [sUserFixedPitchFont release];
   sUserFixedPitchFont=value;
   [[NSNotificationCenter defaultCenter] postNotificationName:NSFontSetChangedNotification object:nil];
}

static NSArray *_preferredFontNames = nil;

+(NSArray *)preferredFontNames
{
    if (_preferredFontNames == nil) {
        _preferredFontNames = [[NSArray alloc] initWithObjects:@"Inter-Regular", @"DejaVuSans", @"JetBrainsMono-Regular", @"SourceSerif4-Regular", nil];
    }
    return _preferredFontNames;
}

+(void)setPreferredFontNames:(NSArray *)fontNames
{
    [_preferredFontNames release];
    _preferredFontNames = [fontNames copy];
    [O2Font setPreferredFontNames:fontNames];
}


-(void)encodeWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
     [coder encodeObject:[[NSFont nibFontTranslator] translateToNibFontName:_name] forKey:@"NSName"];
     [coder encodeFloat:_pointSize forKey:@"NSSize"];
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not encodeWithCoder:%@",[self class],[coder class]];
   }
}

-(id)initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
       NSString *fontName = [keyed decodeObjectForKey:@"NSName"];
    NSString          *name=[[NSFont nibFontTranslator] translateFromNibFontName: fontName];
    float              size=[keyed decodeFloatForKey:@"NSSize"];
    // int                flags=[keyed decodeIntForKey:@"NSfFlags"]; // ?

    [self dealloc];

    NSFont *realFont = [[NSFont fontWithName:name size:size] retain];
       O2FontLog(@"coded font name: %@ translated font name: %@ rendered font: %@", fontName, name, realFont);
       return realFont;
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class],[coder class]];
   }
   return nil;
}


-(id)initWithName:(NSString *)name size:(CGFloat)size {
   _name=[name copy];
   _pointSize=(size <= 0.0) ? 13.0 : size;
   _matrix[0]=_pointSize;
   _matrix[1]=0;
   _matrix[2]=0;
   _matrix[3]=_pointSize;
   _matrix[4]=0;
   _matrix[5]=0;

   if([_name isEqualToString:@"Symbol"])
    _encoding=NSSymbolStringEncoding;
   else
    _encoding=NSUnicodeStringEncoding;

   _ctFont = CTFontCreateWithName((CFStringRef)_name, _pointSize, NULL);
   if (_ctFont != NULL) {
      _cgFont = CTFontCopyGraphicsFont(_ctFont, NULL);
   }
   if (_cgFont == NULL) {
      _cgFont = CGFontCreateWithFontName((CFStringRef)_name);
      if (_cgFont != NULL) {
         if (_ctFont != NULL) {
            CFRelease(_ctFont);
         }
         _ctFont = CTFontCreateWithGraphicsFont(_cgFont, _pointSize, NULL, NULL);
      }
   }
   if (_cgFont != NULL && _ctFont != NULL) {
      [[self class] addFontToCache:self];
      O2FontLog(@"name: %@ _cgFont: %@ _ctFont: %@", name, _cgFont, _ctFont);
   } else {
      [self release];
      self = nil;
   }
   return self;
}

-(void)dealloc {
   if (objc_getAssociatedObject(self, &kNSFontRenderingModeKey) == nil)
      [[self class] removeFontFromCache:self];

   [_name release];
   CGFontRelease(_cgFont);
   [_ctFont release];
   [super dealloc];
}

+(NSFont *)fontWithName:(NSString *)name size:(CGFloat)size {
   NSFont *result;

   if(name==nil)
    [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] name==nil",self,sel_getName(_cmd)];

        // Name can be PS name or a display name - internally we want a PS name - that's what Cocoa is doing
        name = [O2Font postscriptNameForFontName:name];

   result=[self cachedFontWithName:name size:size];

    if(result==nil) {
        result=[[[NSFont alloc] initWithName:name size:size] autorelease];
    }

   return result;
}

+(NSFont *)fontWithName:(NSString *)name matrix:(const CGFloat *)matrix {
   return [self fontWithName:name size:matrix[0]];
}

+(NSFont *)fontWithDescriptor:(NSFontDescriptor *)descriptor size:(CGFloat)size {

        NSDictionary* attributes = [descriptor fontAttributes];
        NSString* fontName = [attributes objectForKey: NSFontNameAttribute];
        if (fontName) {
                return [NSFont fontWithName: fontName size: size];
        }

        NSString* fontFamily = [attributes objectForKey: NSFontFamilyAttribute];

        if (fontFamily) {
                NSFontManager* fontMgr = [NSFontManager sharedFontManager];

                NSArray* matchingFonts = [fontMgr availableMembersOfFontFamily: fontFamily];

                if ([matchingFonts count] == 1) {
                        // won't find anything better than this
                        NSArray* members = [matchingFonts objectAtIndex: 0];
                        return [NSFont fontWithName: [members objectAtIndex: 0] size: size];
                } else {
                        // Let's hope that we've got more to go on.
                        NSString* fontFace = [attributes objectForKey: NSFontFaceAttribute];
                        if (fontFace != nil) {
                                int i = 0;
                                for (i = 0; i < (int)[matchingFonts count]; i++) {
                                        NSArray* members = [matchingFonts objectAtIndex: i];
                                        NSString* candidateFace = [members objectAtIndex: 1];
                                        if ([candidateFace isEqualToString: fontFace]) {
                                                return [NSFont fontWithName: [members objectAtIndex: 0] size: size];
                                        }
                                }
                        } else {
                                // just take the first one
                                NSArray* members = [matchingFonts objectAtIndex: 0];
                                return [NSFont fontWithName: [members objectAtIndex: 0] size: size];
                        }

                }
        }
        NSLog(@"unable to match font descriptor: %@", descriptor);
        return nil;
}

+(NSFont *)fontWithDescriptor:(NSFontDescriptor *)descriptor size:(CGFloat)size textTransform:(NSAffineTransform *)transform {
   if (descriptor == nil)
      return nil;
   CGFloat baseSize = 12.0;
   NSNumber *sizeNumber = [[descriptor fontAttributes] objectForKey:NSFontSizeAttribute];
   if ([sizeNumber isKindOfClass:[NSNumber class]])
      baseSize = [sizeNumber doubleValue];
   else if ([sizeNumber isKindOfClass:[NSString class]])
      baseSize = [sizeNumber doubleValue];
   if (baseSize <= 0.0)
      baseSize = 12.0;
   if (size > 0.0)
      baseSize = size;
   NSFont *font = [self fontWithDescriptor:descriptor size:baseSize];
   if (font == nil)
      return nil;
   if (transform == nil)
      return font;
   NSAffineTransformStruct t = [transform transformStruct];
   /* m11=1,m12=0,m21=0,m22=1 (pure translation/identity) is ignored by
    * AppKit; otherwise the full linear part becomes the font matrix. */
   if (t.m11 == 1.0 && t.m12 == 0.0 && t.m21 == 0.0 && t.m22 == 1.0)
      return font;
   CGFloat scaledSize = baseSize * t.m22;
   CGFloat ctSize = scaledSize < 0.0 ? -scaledSize : scaledSize;
   if (ctSize <= 0.0)
      ctSize = baseSize;
   NSFont *result = [[NSFont alloc] initWithName:[font fontName] size:ctSize];
   if (result == nil)
      result = [font retain];
   result->_pointSize = scaledSize;
   result->_matrix[0] = t.m11;
   result->_matrix[1] = t.m12;
   result->_matrix[2] = t.m21;
   result->_matrix[3] = t.m22;
   result->_matrix[4] = 0.0;
   result->_matrix[5] = 0.0;
   return [result autorelease];
}

+(NSFont *)fontWithDescriptor:(NSFontDescriptor *)descriptor textTransform:(NSAffineTransform *)transform {
   return [self fontWithDescriptor:descriptor size:0.0 textTransform:transform];
}

-(id)copyWithZone:(NSZone *)zone {
   return [self retain];
}

-(CGFloat)pointSize {
   return _pointSize;
}

-(NSString *)fontName {
   return _name;
}

-(const CGFloat *)matrix {
   return _matrix;
}

-(NSAffineTransform *)textTransform {
   NSAffineTransform      *result=[NSAffineTransform transform];
   NSAffineTransformStruct fields={
    _matrix[0],_matrix[1],_matrix[2],
    _matrix[3],_matrix[4],_matrix[5],
   };

   [result setTransformStruct:fields];

   return result;
}

-(NSFontRenderingMode)renderingMode {
   NSNumber *mode = objc_getAssociatedObject(self, &kNSFontRenderingModeKey);
   return mode != nil ? (NSFontRenderingMode)[mode unsignedIntegerValue] : NSFontAntialiasedRenderingMode;
}

-(NSCharacterSet *)coveredCharacterSet {
   if (_ctFont != NULL) {
      CFCharacterSetRef cs = CTFontCopyCharacterSet(_ctFont);
      if (cs != NULL) {
         return [(NSCharacterSet *)cs autorelease];
      }
   }
   return O2FontGetCoveredCharacterSet((O2FontRef)_cgFont);
}

-(NSStringEncoding)mostCompatibleStringEncoding {
   return _encoding;
}

-(NSString *)familyName {
   NSString *familyName = [[NSFontFamily fontFamilyWithTypefaceName:_name]
name];
   if (familyName == nil)
   {
      NSString *blank = @" ";
      NSMutableArray *nameComponents = [NSMutableArray
arrayWithArray:[_name componentsSeparatedByString:blank]];
      while ([nameComponents count] > 1 && familyName == nil)
      {
         [nameComponents removeLastObject];
         familyName = [[NSFontFamily fontFamilyWithName:
[nameComponents componentsJoinedByString:blank]] name];
      }
   }

        // Fall back to using the font name - nil is not an option
        if (familyName == nil) {
                familyName = _name;
        }
   return familyName;
}

-(NSString *)displayName {
        NSFontTypeface *typeFace = [NSFontFamily fontTypefaceWithName:_name];
   return [typeFace displayName];
}

- (NSDictionary*)_fontTraitsAsDictionary
{
        NSFontManager* fm = [NSFontManager sharedFontManager];

        NSMutableDictionary* traitsDictionary = [NSMutableDictionary dictionaryWithCapacity: 4];
        NSFontFamily   *family=[NSFontFamily fontFamilyWithTypefaceName:[self fontName]];
        NSFontTypeface *typeface=[family typefaceWithName:[self fontName]];
        NSFontTraitMask symbolicTraits=[typeface traits];
        [traitsDictionary setObject: [NSNumber numberWithInt: symbolicTraits] forKey: NSFontSymbolicTrait];
        [traitsDictionary setObject: [NSNumber numberWithInt: [fm weightOfFont: self]] forKey: NSFontWeightTrait];
//      [traitsDictionary setObject: [NSNumber numberWithInt: ??] forKey: NSFontWidthTrait]; // not sure what's put here
        [traitsDictionary setObject: [NSNumber numberWithFloat: [self italicAngle]] forKey: NSFontSlantTrait];
        return traitsDictionary;
}

-(NSFontDescriptor *)fontDescriptor {

        NSFontFamily   *fontFamily=[NSFontFamily fontFamilyWithName: [self familyName]];
        NSFontTypeface *typeface=[fontFamily typefaceWithName:[self fontName]];

        NSDictionary* attributes = [NSDictionary dictionaryWithObjectsAndKeys:
                                                                [self fontName],        NSFontNameAttribute,
                                                                [self familyName],      NSFontFamilyAttribute,
                                                                [[NSNumber numberWithFloat: [self pointSize]] stringValue], NSFontSizeAttribute,
//                                                              [self matrix], NSFontMatrixAttribute, // currently returns nil
                                                                [self coveredCharacterSet], NSFontCharacterSetAttribute,
                                                                [self _fontTraitsAsDictionary], NSFontTraitsAttribute,
                                                                [typeface traitName], NSFontFaceAttribute,
                                                                [NSNumber numberWithFloat: [self maximumAdvancement].width], NSFontFixedAdvanceAttribute,
                                                                [self displayName], NSFontVisibleNameAttribute,
                                                                nil];

        NSFontDescriptor* descriptor = [NSFontDescriptor fontDescriptorWithFontAttributes: attributes];
        return descriptor;
}

-(NSFont *)fontWithSize:(CGFloat)fontSize {
   CGFloat sz = (fontSize <= 0.0) ? 12.0 : fontSize;
   return [[self class] fontWithName:_name size:sz];
}

-(NSSize)advancementForCGGlyph:(CGGlyph)glyph {
   CGSize cgSize;
   CTFontGetAdvancesForGlyphs(_ctFont, 0, &glyph, &cgSize, 1);
   return NSMakeSize(cgSize.width, cgSize.height);
}

-(NSFont *)printerFont {
   return self;
}

-(NSFont *)screenFont {
   return self;
}

-(NSFont *)screenFontWithRenderingMode:(NSFontRenderingMode)mode {
   if (mode > NSFontAntialiasedIntegerAdvancementsRenderingMode)
      [NSException raise:NSInvalidArgumentException format:@"Invalid NSFontRenderingMode %d requested.", (int)mode];
   if (mode == NSFontDefaultRenderingMode || mode == NSFontAntialiasedRenderingMode ||
       (NSUInteger)[self renderingMode] == (NSUInteger)mode)
      return self;
   NSMutableDictionary *screenFonts = objc_getAssociatedObject(self, &kNSFontScreenFontsKey);
   if (screenFonts == nil) {
      screenFonts = [[NSMutableDictionary alloc] init];
      objc_setAssociatedObject(self, &kNSFontScreenFontsKey, screenFonts, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      [screenFonts release];
   }
   NSNumber *key = [NSNumber numberWithUnsignedInteger:(NSUInteger)mode];
   NSFont *result = [screenFonts objectForKey:key];
   if (result == nil) {
      result = [[[NSFont alloc] init] autorelease];
      result->_name = [_name copy];
      result->_pointSize = _pointSize;
      memcpy(result->_matrix, _matrix, sizeof(_matrix));
      result->_encoding = _encoding;
      if (_cgFont != NULL)
         result->_cgFont = CGFontRetain(_cgFont);
      if (_ctFont != NULL)
         result->_ctFont = _ctFont;
      if (_ctFont != NULL)
         CFRetain(result->_ctFont);
      objc_setAssociatedObject(result, &kNSFontRenderingModeKey, key, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      [screenFonts setObject:result forKey:key];
   }
   return result;
}

-(NSRect)boundingRectForFont {
   return CTFontGetBoundingBox(_ctFont);
}

-(NSRect)boundingRectForGlyph:(NSGlyph)glyph {
   if(_ctFont==NULL)
      return NSZeroRect;
   CGGlyph cgGlyph=(CGGlyph)glyph;
   CGRect rect=CGRectZero;
   CTFontGetBoundingRectsForGlyphs(_ctFont,0,&cgGlyph,&rect,1);
   return NSMakeRect(rect.origin.x,rect.origin.y,rect.size.width,rect.size.height);
}

-(NSMultibyteGlyphPacking)glyphPacking {
   return NSNativeShortGlyphPacking;
}

-(NSUInteger)numberOfGlyphs {
   return CTFontGetGlyphCount(_ctFont);
}

-(NSGlyph)glyphWithName:(NSString *)name {
   if(_ctFont==NULL || name==nil)
      return 0;
   CGGlyph glyph=CTFontGetGlyphWithName(_ctFont,(CFStringRef)name);
   return (NSGlyph)glyph;
}

-(BOOL)glyphIsEncoded:(NSGlyph)glyph {
   return (glyph<CTFontGetGlyphCount(_ctFont))?YES:NO;
}

-(NSSize)advancementForGlyph:(NSGlyph)glyph {
   CGSize  cgSize;
   CGGlyph cgGlyphs[1]={glyph};

   CTFontGetAdvancesForGlyphs(_ctFont,0,cgGlyphs,&cgSize,1);

   return NSMakeSize(cgSize.width,cgSize.height);
}

-(NSSize)maximumAdvancement {
   int unitsPerEm=CGFontGetUnitsPerEm(_cgFont);
   CFDataRef hhea=CGFontCopyTableForTag(_cgFont,'hhea');

   if(hhea!=NULL){
    if(CFDataGetLength(hhea)>=12 && unitsPerEm>0){
     const unsigned char *bytes=CFDataGetBytePtr(hhea);
     unsigned maxUnits=(bytes[10]<<8)|bytes[11];
     CFRelease(hhea);
     return NSMakeSize((CGFloat)maxUnits*_pointSize/(CGFloat)unitsPerEm,0.0);
    }
    CFRelease(hhea);
   }

   int glyphCount=CTFontGetGlyphCount(_ctFont);
   CGFloat maxWidth=0.0;
   if(glyphCount<=0)
    return NSMakeSize(0.0,0.0);

   const int chunk=256;
   CGGlyph *glyphs=NSZoneMalloc(NULL,sizeof(CGGlyph)*chunk);
   CGSize *advances=NSZoneMalloc(NULL,sizeof(CGSize)*chunk);
   if(glyphs==NULL || advances==NULL){
    NSZoneFree(NULL,glyphs);
    NSZoneFree(NULL,advances);
    return NSMakeSize(0.0,0.0);
   }

   for(int start=0;start<glyphCount;start+=chunk){
    int count=MIN(chunk,glyphCount-start);
    for(int i=0;i<count;i++)
     glyphs[i]=(CGGlyph)(start+i);
    CTFontGetAdvancesForGlyphs(_ctFont,0,glyphs,advances,count);
    for(int i=0;i<count;i++)
     maxWidth=MAX(maxWidth,advances[i].width);
   }

   NSZoneFree(NULL,glyphs);
   NSZoneFree(NULL,advances);
   return NSMakeSize(maxWidth,0.0);
}

-(CGFloat)underlinePosition {
   return CTFontGetUnderlinePosition(_ctFont);
}

-(CGFloat)underlineThickness {
   return CTFontGetUnderlineThickness(_ctFont);
}

-(CGFloat)ascender {
   return CTFontGetAscent(_ctFont);
}

// CT & NS descender value have opposite value on Cocoa
-(CGFloat)descender {
   return -CTFontGetDescent(_ctFont);
}

-(CGFloat)leading {
   return CTFontGetLeading(_ctFont);
}

-(CGFloat)defaultLineHeightForFont {
   return roundf(CTFontGetAscent(_ctFont) + CTFontGetDescent(_ctFont) + CTFontGetLeading(_ctFont));
}

-(BOOL)isFixedPitch {
   CFDataRef post=CGFontCopyTableForTag(_cgFont,'post');
   BOOL fixed=NO;

   if(post!=NULL){
    if(CFDataGetLength(post)>=16){
     const unsigned char *bytes=CFDataGetBytePtr(post);
     fixed=((bytes[12]<<24)|(bytes[13]<<16)|(bytes[14]<<8)|bytes[15])!=0;
    }
    CFRelease(post);
   }

   return fixed;
}

-(CGFloat)italicAngle {
   return CTFontGetSlantAngle(_ctFont);
}

-(CGFloat)xHeight {
   return CTFontGetXHeight(_ctFont);
}

-(CGFloat)capHeight {
   return CTFontGetCapHeight(_ctFont);
}

-(void)setInContext:(NSGraphicsContext *)context {
   CGContextRef cgContext=[context graphicsPort];

   CGContextSetFont(cgContext,_cgFont);
   CGContextSetFontSize(cgContext,_pointSize);

   CGAffineTransform textMatrix;

// FIX, should check the focusView in the context instead of NSView's
   if([[NSGraphicsContext currentContext] isFlipped])
    textMatrix=(CGAffineTransform){1,0,0,-1,0,0};
   else
    textMatrix=CGAffineTransformIdentity;

   CGContextSetTextMatrix(cgContext,textMatrix);
}

-(void)set {
   [self setInContext:[NSGraphicsContext currentContext]];
}

-(NSPoint)positionOfGlyph:(NSGlyph)current precededByGlyph:(NSGlyph)previous isNominal:(BOOL *)isNominalp {
   return [_ctFont positionOfGlyph:current precededByGlyph:previous isNominal:isNominalp];
}

-(CGFontRef)cgFont {
   return _cgFont;
}

-(CGRect)boundingRect {
   return [self boundingRectForFont];
}

-(CGRect)inkBoundsForGlyph:(CGGlyph)glyph {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(inkBoundsForGlyph:)])
      ? [(id)_ctFont inkBoundsForGlyph:glyph] : CGRectZero;
}

-(NSDictionary *)variation {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(variation)])
      ? [(id)_ctFont variation] : nil;
}

-(void)setVariation:(NSDictionary *)variation {
   if (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(setVariation:)])
      [(id)_ctFont setVariation:variation];
}

-(NSString *)uiUsage {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(uiUsage)])
      ? [(id)_ctFont uiUsage] : nil;
}

-(void)setUIUsage:(NSString *)usage {
   if (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(setUIUsage:)])
      [(id)_ctFont setUIUsage:usage];
}

-(BOOL)isUIFont {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(isUIFont)])
      ? [(id)_ctFont isUIFont] : NO;
}

-(void)setIsUIFont:(BOOL)isUIFont {
   if (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(setIsUIFont:)])
      [(id)_ctFont setIsUIFont:isUIFont];
}

-(CGFloat)uiTrackingUnits {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(uiTrackingUnits)])
      ? [(id)_ctFont uiTrackingUnits] : 0.0;
}

-(CGFloat)uiTrackingPoints {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(uiTrackingPoints)])
      ? [(id)_ctFont uiTrackingPoints] : 0.0;
}

-(CGFloat)fontSize {
   return (CGFloat)_pointSize;
}

-(BOOL)hasOpticalBounds {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(hasOpticalBounds)])
      ? [(id)_ctFont hasOpticalBounds] : NO;
}

-(id)forwardingTargetForSelector:(SEL)aSelector {
   if (_ctFont != NULL && [(id)_ctFont respondsToSelector:aSelector])
      return (id)_ctFont;
   return [super forwardingTargetForSelector:aSelector];
}

-(CGPathRef)createPathForGlyph:(CGGlyph)glyph transform:(CGAffineTransform *)xform {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(createPathForGlyph:transform:)])
      ? [(id)_ctFont createPathForGlyph:glyph transform:xform] : NULL;
}

-(CFStringRef)copyName {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(copyName)])
      ? [(id)_ctFont copyName] : (CFStringRef)[_name copy];
}

-(CFStringRef)copyStringForGlyph:(CGGlyph)glyph {
   return (_ctFont != NULL && [(id)_ctFont respondsToSelector:@selector(copyStringForGlyph:)])
      ? [(id)_ctFont copyStringForGlyph:glyph] : NULL;
}

-(void)getAdvancements:(NSSize *)advancements forGlyphs:(const NSGlyph *)glyphs count:(NSUInteger)count {
   if(_ctFont == NULL || advancements == NULL || glyphs == NULL || count == 0)
    return;
   CGGlyph stackBuf[256];
   CGGlyph *cgGlyphs = (count <= 256) ? stackBuf : NSZoneMalloc(NULL, count * sizeof(CGGlyph));
   for(NSUInteger i = 0; i < count; i++)
    cgGlyphs[i] = (CGGlyph)glyphs[i];
   CTFontGetAdvancesForGlyphs(_ctFont,0,cgGlyphs,advancements,(CFIndex)count);
   if(cgGlyphs != stackBuf)
    NSZoneFree(NULL, cgGlyphs);
}

-(void)getAdvancements:(NSSize *)advancements forPackedGlyphs:(const void *)packed length:(NSUInteger)length {
   if(_ctFont == NULL || advancements == NULL || packed == NULL || length == 0)
    return;
   CTFontGetAdvancesForGlyphs(_ctFont,0,packed,advancements,(CFIndex)length);
}

-(void)getBoundingRects:(NSRect *)rects forGlyphs:(const NSGlyph *)glyphs count:(NSUInteger)count {
   if(_ctFont==NULL || rects==NULL || glyphs==NULL || count==0)
      return;
   CGGlyph stackBuffer[256];
   CGGlyph *cgGlyphs=(count<=256) ? stackBuffer : NSZoneMalloc(NULL,count*sizeof(CGGlyph));
   if(cgGlyphs==NULL)
      return;
   for(NSUInteger i=0;i<count;i++)
      cgGlyphs[i]=(CGGlyph)glyphs[i];
   CTFontGetBoundingRectsForGlyphs(_ctFont,0,cgGlyphs,(CGRect *)rects,(CFIndex)count);
   if(cgGlyphs!=stackBuffer)
      NSZoneFree(NULL,cgGlyphs);
}

-(void)getGlyphs:(CGGlyph *)glyphs forCharacters:(const unichar *)characters length:(unsigned)length {
   if(_ctFont == NULL || glyphs == NULL || characters == NULL || length == 0)
    return;
   CTFontGetGlyphsForCharacters(_ctFont,characters,glyphs,length);
}

-(unsigned)_getNSGlyphs:(NSGlyph *)glyphs forCharacters:(const unichar *)characters length:(unsigned)length {
   CGGlyph  cgGlyphs[length];
   unsigned i;

   CTFontGetGlyphsForCharacters(_ctFont,characters,cgGlyphs,length);

   for(i=0;i<length;i++){
    unichar check=characters[i];

    if(check<' ' || (check>=0x7F && check<=0x9F) || check==0x200B || check==0x2028 || check==0x2029)
     glyphs[i]=NSControlGlyph;
    else
     glyphs[i]=cgGlyphs[i];
   }

   return length;
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%@ %@ %f>",[self class],_name,_pointSize];
}

int NSConvertGlyphsToPackedGlyphs(NSGlyph *glyphs,int length,NSMultibyteGlyphPacking packing,char *outputX) {
   int      i,result=0;
   (void)packing;

   for(i=0;i<length;i++){
    NSGlyph check=glyphs[i];

    if(check!=NSNullGlyph && check!=NSControlGlyph){
     CGGlyph glyph=(CGGlyph)check;
     memcpy(outputX+result*sizeof(CGGlyph),&glyph,sizeof(glyph));
     result++;
    }
   }

   return result*2;
}

@end

@implementation NSFont (PortatibilityAdditions)

+ (void)setNibFontTranslator:(NSNibFontNameTranslator*)fontTranslator
{
        [fontTranslator retain];
        [_nibFontTranslator release];
        _nibFontTranslator = fontTranslator;
}

+ (NSNibFontNameTranslator*)nibFontTranslator
{
        return _nibFontTranslator;
}

@end
