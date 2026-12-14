/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CoreTextExport.h>
#import <CoreText/CTFont.h>
#import <CoreGraphics/CGFont.h>

typedef struct __CTGlyphInfo *CTGlyphInfoRef;

typedef uint16_t CTCharacterCollection;
enum {
    kCTCharacterCollectionIdentityMapping = 0,
    kCTCharacterCollectionAdobeCNS1 = 1,
    kCTCharacterCollectionAdobeGB1 = 2,
    kCTCharacterCollectionAdobeJapan1 = 3,
    kCTCharacterCollectionAdobeJapan2 = 4,
    kCTCharacterCollectionAdobeKorea1 = 5
};

CORETEXT_EXPORT CFTypeID CTGlyphInfoGetTypeID(void);
CORETEXT_EXPORT CTGlyphInfoRef CTGlyphInfoCreateWithGlyphName(CFStringRef glyphName, CTFontRef font, CFStringRef baseString);
CORETEXT_EXPORT CTGlyphInfoRef CTGlyphInfoCreateWithGlyph(CGGlyph glyph, CTFontRef font, CFStringRef baseString);
CORETEXT_EXPORT CTGlyphInfoRef CTGlyphInfoCreateWithCharacterIdentifier(CGFontIndex cid, CTCharacterCollection collection, CFStringRef baseString);
CORETEXT_EXPORT CFStringRef CTGlyphInfoGetGlyphName(CTGlyphInfoRef glyphInfo);
CORETEXT_EXPORT CGGlyph CTGlyphInfoGetGlyph(CTGlyphInfoRef glyphInfo);
CORETEXT_EXPORT CGFontIndex CTGlyphInfoGetCharacterIdentifier(CTGlyphInfoRef glyphInfo);
CORETEXT_EXPORT CTCharacterCollection CTGlyphInfoGetCharacterCollection(CTGlyphInfoRef glyphInfo);
