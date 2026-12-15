#import <CoreText/CoreTextExport.h>
#import <CoreText/CTFont.h>
#import <CoreText/CTStringAttributes.h>
#import <CoreGraphics/CGContext.h>
#import <CoreFoundation/CFAttributedString.h>
#import <Foundation/Foundation.h>

typedef struct __CTLine *CTLineRef;
typedef struct __CTRun *CTRunRef;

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
CORETEXT_EXPORT CTFontRef CTRunGetFont(CTRunRef run);
CORETEXT_EXPORT CFRange CTRunGetStringRange(CTRunRef run);
CORETEXT_EXPORT CFDictionaryRef CTRunGetAttributes(CTRunRef run);
CORETEXT_EXPORT CTRunRef CTRunRetain(CTRunRef run);
CORETEXT_EXPORT void CTRunRelease(CTRunRef run);

typedef enum {
    kCTRunStatusNoStatus = 0,
    kCTRunStatusRightToLeft = (1 << 0),
    kCTRunStatusNonMonotonic = (1 << 1),
    kCTRunStatusHasNonIdentityMatrix = (1 << 2)
} CTRunStatus;

CORETEXT_EXPORT CFTypeID CTRunGetTypeID(void);
CORETEXT_EXPORT CTRunStatus CTRunGetStatus(CTRunRef run);
CORETEXT_EXPORT void CTRunGetGlyphs(CTRunRef run, CFRange range, CGGlyph *buffer);
CORETEXT_EXPORT void CTRunGetPositions(CTRunRef run, CFRange range, CGPoint *buffer);
CORETEXT_EXPORT void CTRunGetAdvances(CTRunRef run, CFRange range, CGSize *buffer);
CORETEXT_EXPORT void CTRunGetStringIndices(CTRunRef run, CFRange range, CFIndex *buffer);
CORETEXT_EXPORT const CGGlyph *CTRunGetGlyphsPtr(CTRunRef run);
CORETEXT_EXPORT const CGPoint *CTRunGetPositionsPtr(CTRunRef run);
CORETEXT_EXPORT const CGSize *CTRunGetAdvancesPtr(CTRunRef run);
CORETEXT_EXPORT const CFIndex *CTRunGetStringIndicesPtr(CTRunRef run);
CORETEXT_EXPORT double CTRunGetTypographicBounds(CTRunRef run, CFRange range, CGFloat *ascent, CGFloat *descent, CGFloat *leading);
CORETEXT_EXPORT CGRect CTRunGetImageBounds(CTRunRef run, CGContextRef context, CFRange range);
CORETEXT_EXPORT CGAffineTransform CTRunGetTextMatrix(CTRunRef run);
CORETEXT_EXPORT void CTRunGetBaseAdvancesAndOrigins(CTRunRef run, CFRange range, CGSize *advancesBuffer, CGPoint *originsBuffer);
CORETEXT_EXPORT void CTRunDraw(CTRunRef run, CGContextRef context, CFRange range);

CORETEXT_EXPORT CFIndex CTLineGetGlyphCount(CTLineRef line);
CORETEXT_EXPORT CFArrayRef CTLineGetGlyphRuns(CTLineRef line);
CORETEXT_EXPORT double CTLineGetTrailingWhitespaceWidth(CTLineRef line);
CORETEXT_EXPORT double CTLineGetPenOffsetForFlush(CTLineRef line, CGFloat flushFactor, double flushWidth);
CORETEXT_EXPORT CGRect CTLineGetImageBounds(CTLineRef line, CGContextRef context);

typedef CFOptionFlags CTLineBoundsOptions;
enum {
    kCTLineBoundsExcludeTypographicLeading = 1 << 0,
    kCTLineBoundsExcludeTypographicShifts = 1 << 1,
    kCTLineBoundsUseHangingPunctuation = 1 << 2,
    kCTLineBoundsUseGlyphPathBounds = 1 << 3,
    kCTLineBoundsUseOpticalBounds = 1 << 4,
    kCTLineBoundsIncludeLanguageExtents = 1 << 5
};

CORETEXT_EXPORT CGRect CTLineGetBoundsWithOptions(CTLineRef line, CTLineBoundsOptions options);

typedef enum {
    kCTLineTruncationStart = 0,
    kCTLineTruncationEnd = 1,
    kCTLineTruncationMiddle = 2
} CTLineTruncationType;

CORETEXT_EXPORT CTLineRef CTLineCreateTruncatedLine(CTLineRef line, double width, CTLineTruncationType truncationType, CTLineRef truncationToken);
CORETEXT_EXPORT CTLineRef CTLineCreateJustifiedLine(CTLineRef line, CGFloat justificationFactor, double justificationWidth);
CORETEXT_EXPORT CGFloat CTLineGetOffsetForStringIndex(CTLineRef line, CFIndex charIndex, CGFloat *secondaryOffset);
CORETEXT_EXPORT CFIndex CTLineGetStringIndexForPosition(CTLineRef line, CGPoint position);
CORETEXT_EXPORT bool CTLineIsRightToLeft(CTLineRef line);
#if defined(__BLOCKS__)
CORETEXT_EXPORT void CTLineEnumerateCaretOffsets(CTLineRef line, void (^block)(double offset, CFIndex charIndex, bool leadingEdge, bool *stop));
#endif
