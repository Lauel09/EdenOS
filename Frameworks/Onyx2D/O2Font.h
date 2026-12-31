/* Copyright (c) 2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSObject.h>
#import <Onyx2D/O2Geometry.h>
#import <Onyx2D/O2AffineTransform.h>

@class O2Font, O2Encoding, O2Path;

typedef O2Font *O2FontRef;

typedef uint16_t O2Glyph;

#import <Onyx2D/O2Context.h>
#import <Onyx2D/O2DataProvider.h>
//#import <Onyx2D/O2Image.h>

#define O2FONTLOGGINGENABLED 0

#if O2FONTLOGGINGENABLED
#define O2FontLog(format, args...) NSLog(@"%s line: %d | %@", __PRETTY_FUNCTION__, __LINE__, [NSString stringWithFormat:format, ##args])
#else
#define O2FontLog(format, args...)
#endif

@class NSData, NSDictionary, NSArray;

typedef enum {
    O2FontPlatformTypeGDI,
    O2FontPlatformTypeFreeType,
} O2FontPlatformType;

@interface O2Font : NSObject {
    O2FontPlatformType _platformType;
    NSString *_name;
    NSCharacterSet *_coveredCharSet;
    O2DataProviderRef _provider;
    int _unitsPerEm;
    int _ascent;
    int _descent;
    int _leading;
    int _capHeight;
    int _xHeight;
    O2Float _italicAngle;
    O2Float _stemV;
    O2Rect _bbox;
    int _numberOfGlyphs;
    int *_advances;
    O2Glyph *_MacRomanEncoding;
    NSDictionary *_variations;
}

// Font name mapping : platform specific font class may override
// these methods in a category O2Font(<platformname>) if some
// mapping is needed between the font postscript names and the
// native names used by the platform
+ (NSString *)nativeFontNameForPostscriptName:(NSString *)name;
+ (NSString *)postscriptNameForNativeName:(NSString *)name;
+ (NSString *)postscriptNameForDisplayName:(NSString *)name;
+ (NSString *)displayNameForPostscriptName:(NSString *)name;
+ (NSString *)postscriptNameForFontName:(NSString *)name;

+ (NSArray *)preferredFontNames;
+ (void)setPreferredFontNames:(NSArray *)fontNames;

- initWithFontName:(NSString *)name;
- initWithDataProvider:(O2DataProviderRef)provider;

- (NSData *)copyTableForTag:(uint32_t)tag;
- (NSArray *)copyTableTags;

- (NSString *)copyPostScriptName;
- (NSString *)copyFullName;
- (NSDictionary *)copyVariations;
- (NSArray *)copyVariationAxes;
- (void)setVariations:(NSDictionary *)variations;
- (O2Font *)copyWithVariations:(NSDictionary *)variations;

- (O2Glyph)glyphWithGlyphName:(NSString *)name;
- (O2Glyph)glyphForUnicode:(uint16_t)code;
- (O2Glyph)glyphForCodePoint:(uint32_t)code;
- (CGRect)inkBoundsForGlyph:(O2Glyph)glyph;
- (O2Path *)createPathForGlyph:(O2Glyph)glyph transform:(const O2AffineTransform *)xform;
- (NSString *)copyGlyphNameForGlyph:(O2Glyph)glyph;

- (NSCharacterSet *)coveredCharacterSet;

- (float)nativeSizeForSize:(float)size;

- (void)fetchAdvances;

- (O2Encoding *)createEncodingForTextEncoding:(O2TextEncoding)encoding;

O2FontRef O2FontCreateWithFontName(NSString *name);
O2FontRef O2FontCreateWithDataProvider(O2DataProviderRef provider);
O2FontRef O2FontRetain(O2FontRef self);
void O2FontRelease(O2FontRef self);

O2FontPlatformType O2FontGetPlatformType(O2Font *self);
CFStringRef O2FontCopyFullName(O2FontRef self);
int O2FontGetUnitsPerEm(O2FontRef self);
int O2FontGetAscent(O2FontRef self);
int O2FontGetDescent(O2FontRef self);
int O2FontGetLeading(O2FontRef self);
int O2FontGetCapHeight(O2FontRef self);
int O2FontGetXHeight(O2FontRef self);
O2Float O2FontGetItalicAngle(O2FontRef self);
O2Float O2FontGetStemV(O2FontRef self);
O2Rect O2FontGetFontBBox(O2FontRef self);

NSCharacterSet *O2FontGetCoveredCharacterSet(O2FontRef self);

size_t O2FontGetNumberOfGlyphs(O2FontRef self);
BOOL O2FontGetGlyphAdvances(O2FontRef self, const O2Glyph *glyphs, size_t count, int *advances);

O2Glyph O2FontGetGlyphWithGlyphName(O2FontRef self, CFStringRef name);
NSString *O2FontCopyGlyphNameForGlyph(O2FontRef self, O2Glyph glyph);

NSData *O2FontCopyTableForTag(O2FontRef self, uint32_t tag);
NSArray *O2FontCopyTableTags(O2FontRef self);

NSString *O2FontCopyPostScriptName(O2FontRef self);
NSDictionary *O2FontCopyVariations(O2FontRef self);
NSArray *O2FontCopyVariationAxes(O2FontRef self);
O2FontRef O2FontCreateCopyWithVariations(O2FontRef self, NSDictionary *variations);

uint16_t O2FontUnicodeForGlyphName(CFStringRef name);

@end
