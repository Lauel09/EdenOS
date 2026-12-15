/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CoreTextExport.h>
#import <CoreText/CTLine.h>
#import <CoreText/CTFrame.h>
#import <CoreGraphics/CGPath.h>
#import <CoreFoundation/CFAttributedString.h>

typedef struct __CTFramesetter *CTFramesetterRef;
typedef struct __CTTypesetter *CTTypesetterRef;

CORETEXT_EXPORT CFTypeID CTFramesetterGetTypeID(void);
CORETEXT_EXPORT CTFramesetterRef CTFramesetterCreateWithAttributedString(CFAttributedStringRef string);
CORETEXT_EXPORT CTFramesetterRef CTFramesetterCreateWithTypesetter(CTTypesetterRef typesetter);
CORETEXT_EXPORT CTFrameRef CTFramesetterCreateFrame(CTFramesetterRef framesetter, CFRange stringRange, CGPathRef path, CFDictionaryRef frameAttributes);
CORETEXT_EXPORT CTTypesetterRef CTFramesetterGetTypesetter(CTFramesetterRef framesetter);
CORETEXT_EXPORT CGSize CTFramesetterSuggestFrameSizeWithConstraints(CTFramesetterRef framesetter, CFRange stringRange, CFDictionaryRef frameAttributes, CGSize constraints, CFRange *fitRange);
CORETEXT_EXPORT CTFramesetterRef CTFramesetterRetain(CTFramesetterRef framesetter);
CORETEXT_EXPORT void CTFramesetterRelease(CTFramesetterRef framesetter);
