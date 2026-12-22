/* SPDX-License-Identifier: MPL-2.0 */
/* Host-only KTFont backend for the F52 differential harness: the shipped
   KTFont.m talks to Onyx2D, which does not exist on the macOS host, so this
   test build implements the same KTFont interface over public CGFont APIs.
   Only tools/tests/F52-probe/host uses this; nothing here ships. */
#import "KTFont.h"
#import <CoreGraphics/CGFont.h>
#import <CoreGraphics/CGPath.h>
#import <Foundation/NSCharacterSet.h>

extern bool CGFontGetGlyphsForUnichars(CGFontRef font, const UniChar chars[], CGGlyph glyphs[], size_t count);

@implementation KTFont

- initWithFont:(CGFontRef)font size:(CGFloat)size {
    self = [super init];
    _font = CGFontRetain(font);
    _unitsPerEm = CGFontGetUnitsPerEm(_font);
    _size = size;
    return self;
}

- initWithUIFontType:(CTFontUIFontType)uiFontType size:(CGFloat)size language:(NSString *)language {
    (void)uiFontType; (void)language;
    CGFontRef font = CGFontCreateWithFontName(CFSTR("Helvetica"));
    self = [self initWithFont:font size:size > 0 ? size : 12];
    if (font) CGFontRelease(font);
    return self;
}

- (void)dealloc {
    CGFontRelease(_font);
    [super dealloc];
}

- (CFStringRef)copyName { return CGFontCopyFullName(_font); }
- (CGFloat)pointSize { return _size; }
- (CGFloat)fontSize { return _size; }

- (CGRect)boundingRect {
    CGRect r = CGFontGetFontBBox(_font);
    CGFloat scale = _unitsPerEm > 0 ? _size / _unitsPerEm : 0;
    return CGRectMake(r.origin.x * scale, r.origin.y * scale, r.size.width * scale, r.size.height * scale);
}

- (CGFloat)ascender { return _unitsPerEm > 0 ? CGFontGetAscent(_font) * _size / _unitsPerEm : 0; }
- (CGFloat)descender { return _unitsPerEm > 0 ? -(CGFontGetDescent(_font) * _size / _unitsPerEm) : 0; }
- (CGFloat)leading { return _unitsPerEm > 0 ? CGFontGetLeading(_font) * _size / _unitsPerEm : 0; }
- (CGFloat)underlineThickness { return 0; }
- (CGFloat)underlinePosition { return 0; }
- (CGFloat)italicAngle { return CGFontGetItalicAngle(_font); }
- (CGFloat)xHeight { return _unitsPerEm > 0 ? CGFontGetXHeight(_font) * _size / _unitsPerEm : 0; }
- (CGFloat)capHeight { return _unitsPerEm > 0 ? CGFontGetCapHeight(_font) * _size / _unitsPerEm : 0; }

- (unsigned)numberOfGlyphs { return (unsigned)CGFontGetNumberOfGlyphs(_font); }

- (CGPoint)positionOfGlyph:(CGGlyph)current precededByGlyph:(CGGlyph)previous isNominal:(BOOL *)isNominalp {
    (void)current;
    int advance = 0;
    if (previous == 0) return CGPointMake(0, 0);
    if (isNominalp) *isNominalp = YES;
    CGFontGetGlyphAdvances(_font, &previous, 1, &advance);
    return CGPointMake(_unitsPerEm > 0 ? advance * _size / _unitsPerEm : 0, 0);
}

- (void)getGlyphs:(CGGlyph *)glyphs forCharacters:(const unichar *)characters length:(unsigned)length {
    CGFontGetGlyphsForUnichars(_font, characters, glyphs, length);
}

- (void)getAdvancements:(CGSize *)advancements forGlyphs:(const CGGlyph *)glyphs count:(unsigned)count {
    int *advances = malloc(sizeof(int) * (count > 0 ? count : 1));
    CGFontGetGlyphAdvances(_font, glyphs, count, advances);
    for (unsigned i = 0; i < count; i++) {
        advancements[i].width = _unitsPerEm > 0 ? advances[i] * _size / _unitsPerEm : 0;
        advancements[i].height = 0;
    }
    free(advances);
}

- (CGRect)inkBoundsForGlyph:(CGGlyph)glyph {
    CGRect r = CGRectNull;
    CGFontGetGlyphBBoxes(_font, &glyph, 1, &r);
    CGFloat scale = _unitsPerEm > 0 ? _size / _unitsPerEm : 0;
    return CGRectMake(r.origin.x * scale, r.origin.y * scale, r.size.width * scale, r.size.height * scale);
}

- (CGPathRef)createPathForGlyph:(CGGlyph)glyph transform:(CGAffineTransform *)xform {
    (void)glyph; (void)xform;
    return NULL;
}

- (CGFloat)defaultLineHeightForFont {
    return [self ascender] + [self descender] + [self leading];
}

- (CGFontRef)cgFont { return _font; }

@end
