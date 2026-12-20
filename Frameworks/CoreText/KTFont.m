/* Copyright (c) 2006-2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "KTFont.h"
#import "CTInternal.h"
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2Encoding.h>
#import <Foundation/NSArray.h>

/* Apple holds each font metric as a 16.16 fixed-point fraction of the em
   (round to nearest) and scales that by the point size: hhea 800 of upem
   1000 at 17pt is 13.600051879882814, not 13.6 (host probe). */
static CGFloat KTScaleMetric(CGFloat units, NSUInteger upem, CGFloat size) {
    if (upem == 0) return 0;
    double fixed = floor((double)units * 65536.0 / (double)upem + 0.5);
    return (CGFloat)(fixed / 65536.0 * (double)size);
}

@implementation KTFont

-initWithFont:(CGFontRef)font size:(CGFloat)size {
   _font=CGFontRetain(font);
   _unitsPerEm=CGFontGetUnitsPerEm(_font);
   _size=size;
   _matrix=CGAffineTransformIdentity;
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
   /* Host probe: type 0 is Helvetica, 1 Menlo (monospaced), everything else
      the system UI font (Inter / Inter Display at >=20pt), bold for the
      emphasized types 3, 5, 7, 15, 18 and 20. */
   if (size <= 0) size = 12.0;
   CFStringRef family = CFSTR(".AppleSystemUIFont");
   if (uiFontType == 0) family = CFSTR("Helvetica");
   else if (uiFontType == 1) family = CFSTR(".AppleSystemUIFontMonospaced");
   else if (size >= 20.0) family = CFSTR("Inter Display");
   BOOL bold = uiFontType == 3 || uiFontType == 5 || uiFontType == 7 ||
       uiFontType == 15 || uiFontType == 18 || uiFontType == 20;
   CGFontRef font = _EdenCTFontManagerCopyFontForFamilyAndTraits(family,
       bold ? kCTFontTraitBold : 0, bold ? 0.4 : 0.0);
   if (font == NULL && uiFontType != 0 && uiFontType != 1)
       font = _EdenCTFontManagerCopyFontForFamilyAndTraits(CFSTR(".AppleSystemUIFont"),
           bold ? kCTFontTraitBold : 0, bold ? 0.4 : 0.0);
   if (font == NULL) font = CGFontCreateWithFontName(family);
   if (font == NULL) return nil;
   self = [self initWithFont:font size:size];
   CGFontRelease(font);
   return self;
}

-(void)dealloc {
   CGFontRelease(_font);
   [_variation release];
   [_uiUsage release];
   [super dealloc];
}

-(NSString *)uiUsage {
   return _uiUsage;
}

-(void)setUIUsage:(NSString *)usage {
   usage=[usage retain];
   [_uiUsage release];
   _uiUsage=usage;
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

   return CGPointMake(((CGFloat)advancement/_unitsPerEm)*_size,0);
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
   variation=[variation retain];
   [_variation release];
   _variation=variation;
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
   for(int i=0;i<count;i++) clean[i]= glyphs[i]==0xFFFF ? 0 : glyphs[i];
   CGFontGetGlyphAdvances(_font,clean,count,advances);
   for(int i=0;i<count;i++){
    if(glyphs[i]==0xFFFF) advances[i]=0;
    advancements[i].width=((CGFloat)advances[i]*_size)/(CGFloat)_unitsPerEm;
    advancements[i].height=0;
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

-(CGPathRef)createPathForGlyph:(CGGlyph)glyph transform:(CGAffineTransform *)xform {
   O2InvalidAbstractInvocation();
   return nil;
}

/* Apple: default line height is ascent + descent + leading for the font. */
-(CGFloat)defaultLineHeightForFont {
   return [self ascender] + [self descender] + [self leading];
}

@end
