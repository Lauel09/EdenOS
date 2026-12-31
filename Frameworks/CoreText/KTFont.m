/* Copyright (c) 2006-2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "KTFont.h"
#import "CTInternal.h"
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2Encoding.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSValue.h>
#include <math.h>
#include <stdint.h>

/* Apple holds each font metric as a 16.16 fixed-point fraction of the em
   (round to nearest) and scales that by the point size: hhea 800 of upem
   1000 at 17pt is 13.600051879882814, not 13.6 (host probe). */
static CGFloat KTScaleMetric(CGFloat units, NSUInteger upem, CGFloat size) {
    if (upem == 0) return 0;
    double fixed = floor((double)units * 65536.0 / (double)upem + 0.5);
    return (CGFloat)(fixed / 65536.0 * (double)size);
}

/* Spec Section 4.5: SFNS-calibrated tracking curve in /2048 em units for InterVariable UI fonts. */
CGFloat KTUIFontTrackingUnits(CGFloat pt) {
    static const struct {
        double pt;
        double units;
    } knots[] = {
        {9.0, 38.0},   {10.0, 24.0},  {11.0, 12.0},  {12.0, 0.0},   {13.0, -12.0},
        {14.0, -22.0}, {15.0, -32.0}, {16.0, -40.0}, {17.0, -52.0}, {20.0, -46.0},
        {24.0, 6.0},   {28.0, 18.0},  {32.0, 14.0},  {64.0, 0.0},
    };
    const int n = (int)(sizeof(knots) / sizeof(knots[0]));
    if (pt <= knots[0].pt)
        return (CGFloat)knots[0].units;
    if (pt >= knots[n - 1].pt)
        return (CGFloat)knots[n - 1].units;
    for (int i = 1; i < n; i++) {
        if (pt <= knots[i].pt) {
            double t = ((double)pt - knots[i - 1].pt) / (knots[i].pt - knots[i - 1].pt);
            return (CGFloat)(knots[i - 1].units + t * (knots[i].units - knots[i - 1].units));
        }
    }
    return 0.0;
}

/* Spec Section 4.5: Continuous NSFontWeight / kCTFontWeightTrait -> OpenType wght (100..900). */
double KTWeightTraitToWght(double weightTrait) {
    static const struct {
        double trait;
        double wght;
    } knots[] = {
        {-1.00, 100.0}, {-0.80, 200.0}, {-0.60, 250.0}, {-0.40, 300.0}, {0.00, 400.0},
        {0.23, 500.0},  {0.30, 600.0},  {0.40, 700.0},  {0.56, 800.0},  {0.62, 900.0},
    };
    const int n = (int)(sizeof(knots) / sizeof(knots[0]));
    if (weightTrait <= knots[0].trait)
        return 100.0;
    if (weightTrait >= knots[n - 1].trait)
        return 900.0;
    for (int i = 1; i < n; i++) {
        if (weightTrait <= knots[i].trait) {
            double t = (weightTrait - knots[i - 1].trait) / (knots[i].trait - knots[i - 1].trait);
            double w = knots[i - 1].wght + t * (knots[i].wght - knots[i - 1].wght);
            if (w < 100.0)
                w = 100.0;
            if (w > 900.0)
                w = 900.0;
            return w;
        }
    }
    return 400.0;
}

static uint32_t _KTParseAxisTag(id key) {
    if ([key isKindOfClass:[NSNumber class]]) {
        return [key unsignedIntValue];
    }
    if ([key isKindOfClass:[NSString class]]) {
        NSString *s = (NSString *)key;
        if ([s length] == 4) {
            const char *utf8 = [s UTF8String];
            if (utf8 != NULL) {
                return ((uint32_t)(unsigned char)utf8[0] << 24) |
                       ((uint32_t)(unsigned char)utf8[1] << 16) |
                       ((uint32_t)(unsigned char)utf8[2] << 8) | (uint32_t)(unsigned char)utf8[3];
            }
        }
        if ([s caseInsensitiveCompare:@"Weight"] == NSOrderedSame)
            return 'wght';
        if ([s caseInsensitiveCompare:@"Optical size"] == NSOrderedSame ||
            [s caseInsensitiveCompare:@"Optical Size"] == NSOrderedSame)
            return 'opsz';
        if ([s caseInsensitiveCompare:@"Width"] == NSOrderedSame)
            return 'wdth';
        if ([s caseInsensitiveCompare:@"Slant"] == NSOrderedSame)
            return 'slnt';
        if ([s caseInsensitiveCompare:@"Italic"] == NSOrderedSame)
            return 'ital';
    }
    return 0;
}

static NSString *_KTAxisNameForTag(uint32_t tag) {
    switch (tag) {
    case 'wght':
        return @"Weight";
    case 'opsz':
        return @"Optical size";
    case 'wdth':
        return @"Width";
    case 'slnt':
        return @"Slant";
    case 'ital':
        return @"Italic";
    default: {
        char buf[5] = {(char)((tag >> 24) & 0xFF), (char)((tag >> 16) & 0xFF),
                       (char)((tag >> 8) & 0xFF), (char)(tag & 0xFF), 0};
        return [NSString stringWithUTF8String:buf];
    }
    }
}

/* NSFont toll-free bridge: CTFontRef objects are cast to NSFont * by apps
   and AppKit. NSFont's legacy -set/-setInContext: select fonts in the current
   NSGraphicsContext; KTFont supplies the same behavior using CoreGraphics
   without linking AppKit (NSGraphicsContext is looked up dynamically). */
@interface NSObject (EdenKTFontGraphicsContext)
+ (id)currentContext;
- (void *)graphicsPort;
- (BOOL)isFlipped;
@end

@implementation KTFont

-initWithFont:(CGFontRef)font size:(CGFloat)size {
    _baseFont = CGFontRetain(font);
    _font = CGFontRetain(font);
    _unitsPerEm = CGFontGetUnitsPerEm(_font);
    _size = size;
    _matrix = CGAffineTransformIdentity;
    _isUIFont = NO;
    _uiTrackingUnits = 0.0;
    return self;
}

-(void)setMatrix:(CGAffineTransform)matrix {
   _matrix=matrix;
}

-(CGAffineTransform)matrix {
   return _matrix;
}

-initWithUIFontType:(CTFontUIFontType)uiFontType size:(CGFloat)size language:(NSString *)language {
   (void)language;
   /* Spec Section 4.5 default UI sizes when size <= 0. */
   if (size <= 0) {
       if (uiFontType == kCTFontSmallSystemFontType ||
           uiFontType == kCTFontSmallEmphasizedSystemFontType)
           size = 11.0;
       else if (uiFontType == kCTFontMiniSystemFontType ||
                uiFontType == kCTFontMiniEmphasizedSystemFontType)
           size = 9.0;
       else if (uiFontType == kCTFontLabelFontType)
           size = 10.0;
       else
           size = 13.0;
   }
   CFStringRef family = CFSTR(".AppleSystemUIFont");
   BOOL isSystemUI = YES;
   if (uiFontType == 0) {
       family = CFSTR("Helvetica");
       isSystemUI = NO;
   } else if (uiFontType == 1) {
       family = CFSTR(".AppleSystemUIFontMonospaced");
       isSystemUI = NO;
   }

   BOOL bold = uiFontType == 3 || uiFontType == 5 || uiFontType == 7 ||
       uiFontType == 15 || uiFontType == 18 || uiFontType == 20;

   CGFontRef font = _EdenCTFontManagerCopyFontForFamilyAndTraits(family,
       bold ? kCTFontTraitBold : 0, bold ? 0.4 : 0.0);
   if (font == NULL && isSystemUI)
       font = _EdenCTFontManagerCopyFontForFamilyAndTraits(
           CFSTR("Inter"), bold ? kCTFontTraitBold : 0, bold ? 0.4 : 0.0);
   if (font == NULL) font = CGFontCreateWithFontName(family);
   if (font == NULL) return nil;

   self = [self initWithFont:font size:size];
   CGFontRelease(font);
   if (self == nil)
       return nil;

   if (isSystemUI) {
       _isUIFont = YES;
       _uiTrackingUnits = KTUIFontTrackingUnits(size);
       /* Apply InterVariable opsz = clamp(pt, 14.0, 32.0) and wght (400 / 700). */
       double opsz = (double)size;
       if (opsz < 14.0)
           opsz = 14.0;
       if (opsz > 32.0)
           opsz = 32.0;
       double wght = bold ? 700.0 : 400.0;
       NSDictionary *varDict =
           [NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithDouble:opsz],
                                                      [NSNumber numberWithUnsignedInt:'opsz'],
                                                      [NSNumber numberWithDouble:wght],
                                                      [NSNumber numberWithUnsignedInt:'wght'], nil];
       [self setVariation:varDict];
   }
   return self;
}

-(void)dealloc {
   CGFontRelease(_font);
   CGFontRelease(_baseFont);
   [_variation release];
   [_uiUsage release];
   [super dealloc];
}

-(CGFontRef)baseFont {
   return _baseFont;
}

-(NSString *)uiUsage {
   return _uiUsage;
}

-(void)setUIUsage:(NSString *)usage {
   usage=[usage retain];
   [_uiUsage release];
   _uiUsage=usage;
}

- (BOOL)isUIFont {
    return _isUIFont;
}

- (void)setIsUIFont:(BOOL)isUIFont {
    _isUIFont = isUIFont;
    _uiTrackingUnits = isUIFont ? KTUIFontTrackingUnits(_size) : 0.0;
}

- (CGFloat)uiTrackingUnits {
    return _uiTrackingUnits;
}

- (CGFloat)uiTrackingPoints {
    if (!_isUIFont || _uiTrackingUnits == 0.0)
        return 0.0;
    return (_uiTrackingUnits * _size) / 2048.0;
}

-(CFStringRef)copyName {
   return CGFontCopyFullName(_font);
}

-(CGFloat)pointSize {
	return _size;
}

-(CGFloat)fontSize {
	return _size;
}

-(CGRect)boundingRect {
   CGRect bbox=CGFontGetFontBBox(_font);
   CGFloat scale=_unitsPerEm>0 ? _size/_unitsPerEm : 0;
   return CGRectMake(bbox.origin.x*scale,bbox.origin.y*scale,bbox.size.width*scale,bbox.size.height*scale);
}

-(CGFloat)ascender {
   CGFloat a=KTScaleMetric(CGFontGetAscent(_font), _unitsPerEm, _size);
   /* Host probe (F162 metric2 copy-attrs): a rotated matrix reports the y
      component of the transformed ascent, 25.5047 = 29.0625 * 0.8776. */
   return a*_matrix.d;
}

// CT descenter is the opposite of the CG one on Cocoa
-(CGFloat)descender {
   return -KTScaleMetric(CGFontGetDescent(_font), _unitsPerEm, _size);
}

-(CGFloat)leading {
   CGFloat leading=CGFontGetLeading(_font);
   if(leading==0 && _font){
    /* Eden O2Font reports no leading; Apple returns the hhea lineGap. */
    CFDataRef hhea=CGFontCopyTableForTag(_font,'hhea');
    if(hhea){
     if(CFDataGetLength(hhea)>=10){
      const uint8_t *p=CFDataGetBytePtr(hhea);
      int gap=(p[8]<<8)|p[9];
      if(gap>=32768) gap-=65536;
      leading=gap;
     }
     CFRelease(hhea);
    }
   }
   return KTScaleMetric(leading, _unitsPerEm, _size);
}

-(CGFloat)underlineThickness {
   int16_t value=0;
   CFDataRef post=CGFontCopyTableForTag(_font,'post');
   if(post){
    if(CFDataGetLength(post)>=12) value=(int16_t)((((const uint8_t *)CFDataGetBytePtr(post))[10]<<8)|((const uint8_t *)CFDataGetBytePtr(post))[11]);
    CFRelease(post);
   }
   return _unitsPerEm>0 ? ((CGFloat)value/_unitsPerEm)*_size : 0;
}

-(CGFloat)underlinePosition {
   int16_t value=0;
   CFDataRef post=CGFontCopyTableForTag(_font,'post');
   if(post){
    if(CFDataGetLength(post)>=12) value=(int16_t)((((const uint8_t *)CFDataGetBytePtr(post))[8]<<8)|((const uint8_t *)CFDataGetBytePtr(post))[9]);
    CFRelease(post);
   }
   return _unitsPerEm>0 ? ((CGFloat)value/_unitsPerEm)*_size : 0;
}

-(CGFloat)italicAngle {
   return CGFontGetItalicAngle(_font);
}

-(CGFloat)xHeight {
   CGFloat xHeight=CGFontGetXHeight(_font);

   return (xHeight/_unitsPerEm)*_size;
}

-(CGFloat)capHeight {
   CGFloat capHeight=CGFontGetCapHeight(_font);
   
   return (capHeight/_unitsPerEm)*_size;
}

-(unsigned)numberOfGlyphs {
   return CGFontGetNumberOfGlyphs(_font);
}

-(CGPoint)positionOfGlyph:(CGGlyph)current precededByGlyph:(CGGlyph)previous isNominal:(BOOL *)isNominalp {
   int advancement;
   
   if(previous==0)
    return CGPointMake(0,0);

   *isNominalp=YES;
   CGFontGetGlyphAdvances(_font,&previous,1,&advancement);

   CGFloat w=((CGFloat)advancement/(CGFloat)_unitsPerEm)*_size;
   CGFloat uiTrack=[self uiTrackingPoints];
   if(uiTrack!=0.0 && advancement>0)
    w+=uiTrack;
   return CGPointMake(w,0);
}

-(void)setInContext:(id)context {
    if (context == nil)
        return;
    CGContextRef cg = (CGContextRef)[context graphicsPort];
    if (cg == NULL)
        return;
    CGContextSetFont(cg, _font);
    CGContextSetFontSize(cg, _size);
    CGAffineTransform textMatrix = CGAffineTransformIdentity;
    Class gcClass = NSClassFromString(@"NSGraphicsContext");
    id current = nil;
    if (gcClass != Nil)
        current = [(id)gcClass currentContext];
    if (current != nil && [current isFlipped])
        textMatrix = CGAffineTransformMake(1, 0, 0, -1, 0, 0);
    CGContextSetTextMatrix(cg, textMatrix);
}

-(void)set {
    Class gcClass = NSClassFromString(@"NSGraphicsContext");
    if (gcClass != Nil)
        [self setInContext:[(id)gcClass currentContext]];
}

-(CGFontRef)cgFont {
   return _font;
}

-(BOOL)hasOpticalBounds {
   CFDataRef opbd=CGFontCopyTableForTag(_font,'opbd');
   if(opbd==NULL) return NO;
   CFRelease(opbd);
   return YES;
}

-(NSDictionary *)variation {
   return _variation;
}

-(void)setVariation:(NSDictionary *)variation {
    if (variation == nil || [variation count] == 0) {
        [_variation release];
        _variation = nil;
        if (_baseFont != NULL && _font != _baseFont) {
            CGFontRelease(_font);
            _font = CGFontRetain(_baseFont);
            _unitsPerEm = CGFontGetUnitsPerEm(_font);
        }
        return;
    }

    /* Normalize axis keys: accept both OSType CFNumberRef tags ('wght', 'opsz')
      and axis-name CFStringRefs ("Weight", "Optical size", "wght", "opsz"). */
    NSMutableDictionary *ctNorm = [NSMutableDictionary dictionary];
    NSMutableDictionary *cgVarDict = [NSMutableDictionary dictionary];

    for (id key in variation) {
        id val = [variation objectForKey:key];
        if (![val isKindOfClass:[NSNumber class]])
            continue;
        uint32_t tag = _KTParseAxisTag(key);
        if (tag != 0) {
            [ctNorm setObject:val forKey:[NSNumber numberWithUnsignedInt:tag]];
            [cgVarDict setObject:val forKey:[NSNumber numberWithUnsignedInt:tag]];
            NSString *axisName = _KTAxisNameForTag(tag);
            if (axisName != nil)
                [cgVarDict setObject:val forKey:axisName];
        } else if ([key isKindOfClass:[NSString class]]) {
            [ctNorm setObject:val forKey:key];
            [cgVarDict setObject:val forKey:key];
        }
    }

    NSDictionary *stored = [ctNorm copy];
    [_variation release];
    _variation = stored;

    if (_baseFont != NULL && [cgVarDict count] > 0) {
        CGFontRef varied = CGFontCreateCopyWithVariations(_baseFont, (CFDictionaryRef)cgVarDict);
        if (varied != NULL) {
            CGFontRelease(_font);
            _font = varied;
            _unitsPerEm = CGFontGetUnitsPerEm(_font);
        }
    }
}

/* Unicode -> glyph via the font's MacRoman encoding table (covers ASCII and
   Latin-1 range); characters outside it fall back to the single-character
   glyph name lookup.  Previously _twoLevel was never built, so every glyph
   resolved to 0 (.notdef). */
-(void)getGlyphs:(CGGlyph *)glyphs forCharacters:(const unichar *)characters length:(unsigned)length {
   for(unsigned i=0;i<length;i++){
    unichar code=characters[i];
    if(code>=0xD800 && code<=0xDBFF && i+1<length){
     unichar lo=characters[i+1];
     if(lo>=0xDC00 && lo<=0xDFFF){
      uint32_t cp=0x10000u + (((uint32_t)(code-0xD800)<<10) | (uint32_t)(lo-0xDC00));
      glyphs[i]=(CGGlyph)[(O2Font *)_font glyphForCodePoint:cp];
      glyphs[i+1]=0;
      i++;
      continue;
     }
    }
    CGGlyph g=[(O2Font *)_font glyphForUnicode:code];
    if(g==0 && code<256){
     /* direct unicode codepoint via glyph name for ASCII letters/digits */
     NSString *name=[NSString stringWithCharacters:&code length:1];
     g=[(O2Font *)_font glyphWithGlyphName:name];
    }
    if(g==0 && code=='\t')
     g=[(O2Font *)_font glyphForUnicode:' '];
    glyphs[i]=(CGGlyph)g;
   }
}

-(void)getAdvancements:(CGSize *)advancements forGlyphs:(const CGGlyph *)glyphs count:(unsigned)count {
   int advances[count];
   CGGlyph clean[count];

   /* 0xFFFF is the empty GSUB Multiple sentinel (host probe): advance 0,
      and never ask CGFont (Onyx2D logs unknown glyph, corrupting stdout). */
   for (unsigned i = 0; i < count; i++)
       clean[i] = glyphs[i] == 0xFFFF ? 0 : glyphs[i];
   CGFontGetGlyphAdvances(_font,clean,count,advances);
   CGFloat uiTrack = [self uiTrackingPoints];
   for (unsigned i = 0; i < count; i++) {
       if (glyphs[i] == 0xFFFF)
           advances[i] = 0;
       CGFloat w = ((CGFloat)advances[i] * _size) / (CGFloat)_unitsPerEm;
       if (uiTrack != 0.0 && advances[i] > 0)
           w += uiTrack;
       advancements[i].width = w;
       advancements[i].height = 0;
   }
}

/* Reverse of getGlyphs: the MacRoman table first (ASCII and Latin-1), then
   direct Unicode lookups.  Host probe: .notdef and unmapped glyphs give "". */
-(CFStringRef)copyStringForGlyph:(CGGlyph)glyph {
   if(glyph==0)
    return CFStringCreateWithCharacters(NULL,NULL,0);
   O2Encoding *enc=[(O2Font *)_font createEncodingForTextEncoding:kO2EncodingMacRoman];
   if(enc){
    O2Glyph encGlyphs[256]; unichar encUnicode[256];
    [enc getGlyphs:encGlyphs];
    [enc getUnicode:encUnicode];
    [enc release];
    for(int j=0;j<256;j++)
     if(encGlyphs[j]==glyph)
      return CFStringCreateWithCharacters(NULL,&encUnicode[j],1);
   }
   for(uint32_t c=0x100;c<=0xFFFF;c++){
    unichar u=(unichar)c;
    if([(O2Font *)_font glyphForUnicode:u]==glyph)
     return CFStringCreateWithCharacters(NULL,&u,1);
   }
   return CFStringCreateWithCharacters(NULL,NULL,0);
}

-(CGRect)inkBoundsForGlyph:(CGGlyph)glyph {
   return [(O2Font *)_font inkBoundsForGlyph:glyph];
}

-(CGPathRef)createPathForGlyph:(CGGlyph)glyph transform:(const CGAffineTransform *)xform {
   if (_font == NULL || _unitsPerEm <= 0)
    return NULL;
   CGFloat scale = _size / _unitsPerEm;
   O2AffineTransform t = O2AffineTransformMake(
     _matrix.a * scale, _matrix.b * scale,
     _matrix.c * scale, _matrix.d * scale,
     0.0, 0.0);
   if (xform != NULL) {
    O2AffineTransform extra = O2AffineTransformMake(
      xform->a, xform->b, xform->c, xform->d, xform->tx, xform->ty);
    t = O2AffineTransformConcat(t, extra);
   }
   return (CGPathRef)[(O2Font *)_font createPathForGlyph:glyph transform:&t];
}

/* Apple: default line height is ascent + descent + leading for the font. */
-(CGFloat)defaultLineHeightForFont {
   return [self ascender] + [self descender] + [self leading];
}

@end
