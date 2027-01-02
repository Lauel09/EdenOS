/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CGFont.h>
#import <CoreText/CTFontTraits.h>
#import <CoreText/CTRunDelegate.h>
#import <CoreText/CTRubyAnnotation.h>

/* Type IDs for the CoreText objects; each is distinct and stable for the
   lifetime of the process (Apple's are CF-assigned, ours are fixed). */
enum {
    _EdenCTLineTypeID = 11,
    _EdenCTFrameTypeID = 12,
    _EdenCTFramesetterTypeID = 13,
    _EdenCTRunTypeID = 14,
    _EdenCTFontTypeID = 15,
    _EdenCTFontDescriptorTypeID = 16,
    _EdenCTFontCollectionTypeID = 17,
    _EdenCTParagraphStyleTypeID = 18,
    _EdenCTTextTabTypeID = 19,
    _EdenCTGlyphInfoTypeID = 20,
    _EdenCTRunDelegateTypeID = 21,
    _EdenCTTypesetterTypeID = 22,
    _EdenCTRubyAnnotationTypeID = 23
};

@interface _EdenCTFontDescriptor : NSObject {
    NSMutableDictionary *_attributes;
    CFTypeRef _sourceCGFont;
    CFURLRef _url;
    int _format;
}
- initWithAttributes:(CFDictionaryRef)attributes;
- (NSDictionary *)attributes;
- (id)attributeForKey:(CFStringRef)key;
- (void)setAttribute:(id)value forKey:(CFStringRef)key;
- (void)removeAttributeForKey:(CFStringRef)key;
- (void)setSourceCGFont:(CFTypeRef)font;
- (CFTypeRef)sourceCGFont;
- (void)setURL:(CFURLRef)url;
- (CFURLRef)url;
- (void)setFormat:(int)format;
- (int)format;
@end

/* Internal cross-file helper: a CTLine over a substring whose string range
   starts at range.location (used by CTTypesetter). */
CFTypeRef _EdenCTLineCreateWithAttributedStringRange(CFAttributedStringRef string, CFRange range);

/* Attributed-string substring built run by run; avoids
   CFAttributedStringCreateWithSubstring, which misbehaves on bridged
   NSAttributedString under Eden's CoreFoundation. Caller owns (+1). */
CFAttributedStringRef _EdenCFAttributedStringSubstring(CFAttributedStringRef string, CFRange range);

/* OpenType name-table name IDs used by CTFont naming functions. */
enum {
    _EdenNameIDFamily = 1,
    _EdenNameIDSubFamily = 2,
    _EdenNameIDFull = 4,
    _EdenNameIDPostScript = 6,
    _EdenNameIDTypographyFamily = 16,
    _EdenNameIDTypographySubFamily = 17
};

/* Process-scoped font registry hook: returns a +1 CGFont for a name
   registered through CTFontManager or installed in system font dirs, or NULL. */
CGFontRef _EdenCTFontManagerCopyFontForName(CFStringRef name);

/* Resolve the file URL for a font's PostScript name (+1 CFURLRef or NULL). */
CFURLRef _EdenCTFontManagerCopyURLForPostScriptName(CFStringRef psName);

/* Read PostScript name (nameID 6) from raw SFNT data (+1 CFStringRef or NULL). */
CFStringRef _EdenCTFontManagerCopyPostScriptNameForData(CFDataRef data, unsigned face);

/* Best face of a family for the wanted symbolic traits (bold/italic bits)
   and normalized weight target; a +1 CGFont or NULL. Searches the installed
   and process-registered faces. */
CGFontRef _EdenCTFontManagerCopyFontForFamilyAndTraits(CFStringRef family, CTFontSymbolicTraits traits, double weight);

/* Normalized kCTFontWeightTrait value for an OS/2 weight class. */
double _EdenWeightTrait(unsigned weight);

/* Installed faces matching every family/name attribute in the query
   attributes; NULL when nothing matches (host: plural descriptor matching).
   An empty query returns every available font descriptor. */
CFArrayRef _EdenCTFontManagerCreateMatchingDescriptors(CFDictionaryRef query);

/* Paths of every font file under the standard font directories, via POSIX
   readdir (NSFileManager's listing is not reliable here). */
NSArray *_EdenCopyInstalledFontPaths(void);

/* Font files registered in this process, in registration order. */
NSArray *_EdenCopyRegisteredFontPaths(void);

/* Callbacks stored in a CTRunDelegate (CTRunDelegate.m). */
const CTRunDelegateCallbacks *_EdenCTRunDelegateCallbacks(CTRunDelegateRef delegate);
BOOL _EdenCTRunDelegateIsDelegate(CFTypeRef obj);

/* A CTFont object (KTFont) regardless of the CF type-ID bridge. */
BOOL _EdenCTFontIsFont(CFTypeRef obj);

/* Attributed string owned by a typesetter (borrowed), or NULL. */
struct __CTTypesetter;
CFAttributedStringRef _EdenCTTypesetterGetString(struct __CTTypesetter *typesetter);

/* Mandatory line-break controls (LF, VT, FF, CR, NEL, LS, PS): host layout
   maps them to the space glyph with a zero advance. */
BOOL _EdenIsLineBreakChar(UniChar c);

/* YES when the character at index i continues the grapheme cluster of the
   one before it (Grapheme_Extend marks, variation selectors, ZWJ, low
   surrogate after a high one). */
BOOL _EdenStringClusterExtends(CFStringRef string, CFIndex i);

/* Attributes a ruby annotation was created with, or NULL. */
CFDictionaryRef _EdenCTRubyAnnotationGetAttributes(CTRubyAnnotationRef rubyAnnotation);
BOOL _EdenCTRubyAnnotationIsRuby(CFTypeRef obj);
