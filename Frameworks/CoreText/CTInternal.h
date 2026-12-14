/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CGFont.h>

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
    _EdenCTTypesetterTypeID = 22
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
   registered through CTFontManager, or NULL. */
CGFontRef _EdenCTFontManagerCopyFontForName(CFStringRef name);
