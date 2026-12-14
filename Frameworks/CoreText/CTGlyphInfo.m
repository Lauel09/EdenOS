/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTGlyphInfo.h>
#import <CoreText/CTInternal.h>

@interface _EdenCTGlyphInfo : NSObject {
@public
    CFStringRef _glyphName;
    CGGlyph _glyph;
    CGFontIndex _cid;
    CTCharacterCollection _collection;
    CFStringRef _baseString;
    CTFontRef _font;
}
- initWithGlyphName:(CFStringRef)name glyph:(CGGlyph)glyph cid:(CGFontIndex)cid collection:(CTCharacterCollection)collection baseString:(CFStringRef)base font:(CTFontRef)font;
@end

@implementation _EdenCTGlyphInfo
- initWithGlyphName:(CFStringRef)name glyph:(CGGlyph)glyph cid:(CGFontIndex)cid collection:(CTCharacterCollection)collection baseString:(CFStringRef)base font:(CTFontRef)font {
    self = [super init];
    _glyphName = name ? (CFStringRef)CFRetain(name) : NULL;
    _glyph = glyph;
    _cid = cid;
    _collection = collection;
    _baseString = base ? (CFStringRef)CFRetain(base) : NULL;
    _font = font ? (CTFontRef)[(id)font retain] : NULL;
    return self;
}
- (void)dealloc {
    if (_glyphName) CFRelease(_glyphName);
    if (_baseString) CFRelease(_baseString);
    if (_font) [(id)_font release];
    [super dealloc];
}
@end

CFTypeID CTGlyphInfoGetTypeID(void) { return (CFTypeID)_EdenCTGlyphInfoTypeID; }

CTGlyphInfoRef CTGlyphInfoCreateWithGlyphName(CFStringRef glyphName, CTFontRef font, CFStringRef baseString) {
    if (glyphName == NULL || font == NULL || baseString == NULL) return NULL;
    CGGlyph glyph = CTFontGetGlyphWithName(font, glyphName);
    if (glyph == 0) return NULL;
    /* Apple's CTGlyphInfoGetGlyph reports 0 for name-based info, so the
       looked-up glyph is validated here but not stored. */
    return (CTGlyphInfoRef)[[_EdenCTGlyphInfo alloc] initWithGlyphName:glyphName glyph:0 cid:0
        collection:kCTCharacterCollectionIdentityMapping baseString:baseString font:font];
}

CTGlyphInfoRef CTGlyphInfoCreateWithGlyph(CGGlyph glyph, CTFontRef font, CFStringRef baseString) {
    if (font == NULL || baseString == NULL) return NULL;
    return (CTGlyphInfoRef)[[_EdenCTGlyphInfo alloc] initWithGlyphName:NULL glyph:glyph cid:0
        collection:kCTCharacterCollectionIdentityMapping baseString:baseString font:font];
}

CTGlyphInfoRef CTGlyphInfoCreateWithCharacterIdentifier(CGFontIndex cid, CTCharacterCollection collection, CFStringRef baseString) {
    if (baseString == NULL) return NULL;
    return (CTGlyphInfoRef)[[_EdenCTGlyphInfo alloc] initWithGlyphName:NULL glyph:0 cid:cid
        collection:collection baseString:baseString font:NULL];
}

CFStringRef CTGlyphInfoGetGlyphName(CTGlyphInfoRef glyphInfo) {
    _EdenCTGlyphInfo *g = (_EdenCTGlyphInfo *)glyphInfo;
    return g ? g->_glyphName : NULL;
}

CGGlyph CTGlyphInfoGetGlyph(CTGlyphInfoRef glyphInfo) {
    _EdenCTGlyphInfo *g = (_EdenCTGlyphInfo *)glyphInfo;
    return g ? g->_glyph : 0;
}

CGFontIndex CTGlyphInfoGetCharacterIdentifier(CTGlyphInfoRef glyphInfo) {
    _EdenCTGlyphInfo *g = (_EdenCTGlyphInfo *)glyphInfo;
    return g ? g->_cid : 0;
}

CTCharacterCollection CTGlyphInfoGetCharacterCollection(CTGlyphInfoRef glyphInfo) {
    _EdenCTGlyphInfo *g = (_EdenCTGlyphInfo *)glyphInfo;
    return g ? g->_collection : kCTCharacterCollectionIdentityMapping;
}
