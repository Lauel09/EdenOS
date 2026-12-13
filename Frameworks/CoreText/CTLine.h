#import <CoreText/CoreTextExport.h>
#import <CoreText/CTFont.h>
#import <CoreGraphics/CGContext.h>
#import <CoreFoundation/CFAttributedString.h>
#import <Foundation/Foundation.h>

typedef struct __CTLine *CTLineRef;
typedef struct __CTRun *CTRunRef;

extern const CFStringRef kCTFontAttributeName;
extern const CFStringRef kCTForegroundColorAttributeName;

CORETEXT_EXPORT CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef string);
CORETEXT_EXPORT CGFloat CTLineGetTypographicBounds(CTLineRef line, CGFloat *ascent, CGFloat *descent, CGFloat *leading);
CORETEXT_EXPORT void CTLineDraw(CTLineRef line, CGContextRef context);
CORETEXT_EXPORT CFRange CTLineGetStringRange(CTLineRef line);
CORETEXT_EXPORT size_t CTLineGetRunCount(CTLineRef line);
CORETEXT_EXPORT CTRunRef CTLineGetRunWithGlyphIndex(CTLineRef line, size_t glyphIndex);
CORETEXT_EXPORT CFTypeID CTLineGetTypeID(void);
CORETEXT_EXPORT CTLineRef CTLineRetain(CTLineRef line);
CORETEXT_EXPORT void CTLineRelease(CTLineRef line);

CORETEXT_EXPORT size_t CTRunGetGlyphCount(CTRunRef run);
CORETEXT_EXPORT CFRange CTRunGetStringRange(CTRunRef run);
CORETEXT_EXPORT CFDictionaryRef CTRunGetAttributes(CTRunRef run);
CORETEXT_EXPORT CTRunRef CTRunRetain(CTRunRef run);
CORETEXT_EXPORT void CTRunRelease(CTRunRef run);

typedef enum {
    kCTLineTruncationStart = 0,
    kCTLineTruncationEnd = 1,
    kCTLineTruncationMiddle = 2
} CTLineTruncationType;

CORETEXT_EXPORT CTLineRef CTLineCreateTruncatedLine(CTLineRef line, double width, CTLineTruncationType truncationType, CTLineRef truncationToken);
CORETEXT_EXPORT CGFloat CTLineGetOffsetForStringIndex(CTLineRef line, CFIndex charIndex, CGFloat *secondaryOffset);
CORETEXT_EXPORT CFIndex CTLineGetStringIndexForPosition(CTLineRef line, CGPoint position);
