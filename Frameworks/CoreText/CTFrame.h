/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CoreTextExport.h>
#import <CoreText/CTLine.h>
#import <CoreGraphics/CGPath.h>
#import <CoreFoundation/CFArray.h>

typedef struct __CTFrame *CTFrameRef;

typedef enum {
    kCTFrameProgressionTopToBottom = 0,
    kCTFrameProgressionRightToLeft = 1,
    kCTFrameProgressionLeftToRight = 2
} CTFrameProgression;

CORETEXT_EXPORT const CFStringRef kCTFrameProgressionAttributeName;
CORETEXT_EXPORT const CFStringRef kCTFramePathFillRuleAttributeName;
CORETEXT_EXPORT const CFStringRef kCTFramePathWidthAttributeName;
CORETEXT_EXPORT const CFStringRef kCTFrameClippingPathsAttributeName;
CORETEXT_EXPORT const CFStringRef kCTFramePathClippingPathAttributeName;

CORETEXT_EXPORT CFTypeID CTFrameGetTypeID(void);
CORETEXT_EXPORT CFArrayRef CTFrameGetLines(CTFrameRef frame);
CORETEXT_EXPORT void CTFrameGetLineOrigins(CTFrameRef frame, CFRange range, CGPoint origins[]);
CORETEXT_EXPORT CGPathRef CTFrameGetPath(CTFrameRef frame);
CORETEXT_EXPORT CFRange CTFrameGetStringRange(CTFrameRef frame);
CORETEXT_EXPORT CFRange CTFrameGetVisibleStringRange(CTFrameRef frame);
CORETEXT_EXPORT CFDictionaryRef CTFrameGetFrameAttributes(CTFrameRef frame);
CORETEXT_EXPORT CTFrameRef CTFrameRetain(CTFrameRef frame);
CORETEXT_EXPORT void CTFrameRelease(CTFrameRef frame);
CORETEXT_EXPORT CFStringRef CTFrameCopyVisibleString(CTFrameRef frame);
CORETEXT_EXPORT void CTFrameDraw(CTFrameRef frame, CGContextRef context);
