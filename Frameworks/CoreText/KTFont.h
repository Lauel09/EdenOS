/* Copyright (c) 2006-2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSString.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CTFont.h>

enum {
    CGNullGlyph = 0x0
};

/* Spec Section 4.5: SFNS-calibrated tracking curve in /2048 em units for InterVariable UI fonts,
   and continuous NSFontWeight/kCTFontWeightTrait (-0.80..+0.62) -> OpenType wght (100..900). */
CGFloat KTUIFontTrackingUnits(CGFloat pointSize);
double KTWeightTraitToWght(double weightTrait);

@interface KTFont : NSObject {
    CGFontRef _baseFont;
    CGFontRef _font;
    CGFloat _size;
    CGFloat _unitsPerEm;
    CGGlyph **_twoLevel;
    NSDictionary *_variation;
    NSString *_uiUsage;
    CGAffineTransform _matrix;
    BOOL _isUIFont;
    CGFloat _uiTrackingUnits;
}

- initWithFont:(CGFontRef)font size:(CGFloat)size;
- initWithUIFontType:(CTFontUIFontType)uiFontType size:(CGFloat)size language:(NSString *)language;

- (void)setMatrix:(CGAffineTransform)matrix;
- (CGAffineTransform)matrix;

- (CFStringRef)copyName;
- (CGFloat)pointSize;
/* The font before variations: what covers which characters does not vary. */
- (CGFontRef)baseFont;
- (CGFloat)fontSize;

- (CGRect)boundingRect;
- (CGFloat)ascender;
- (CGFloat)descender;
- (CGFloat)leading;
- (CGFloat)underlineThickness;
- (CGFloat)underlinePosition;
- (CGFloat)italicAngle;
- (CGFloat)leading;
- (CGFloat)xHeight;
- (CGFloat)capHeight;

- (unsigned)numberOfGlyphs;

- (CGPoint)positionOfGlyph:(CGGlyph)current precededByGlyph:(CGGlyph)previous isNominal:(BOOL *)isNominalp;

- (void)getGlyphs:(CGGlyph *)glyphs forCharacters:(const unichar *)characters length:(unsigned)length;

- (void)getAdvancements:(CGSize *)advancements forGlyphs:(const CGGlyph *)glyphs count:(unsigned)count;
- (CFStringRef)copyStringForGlyph:(CGGlyph)glyph;
- (CGRect)inkBoundsForGlyph:(CGGlyph)glyph;

- (CGPathRef)createPathForGlyph:(CGGlyph)glyph transform:(const CGAffineTransform *)xform;
- (CGFloat)defaultLineHeightForFont;
- (BOOL)hasOpticalBounds;
- (CGFontRef)cgFont;

- (NSDictionary *)variation;
- (void)setVariation:(NSDictionary *)variation;
- (NSString *)uiUsage;
- (void)setUIUsage:(NSString *)usage;

- (BOOL)isUIFont;
- (void)setIsUIFont:(BOOL)isUIFont;
- (CGFloat)uiTrackingUnits;
- (CGFloat)uiTrackingPoints;

@end
