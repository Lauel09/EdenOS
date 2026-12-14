/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CoreTextExport.h>
#import <CoreFoundation/CFDictionary.h>
#import <CoreGraphics/CGGeometry.h>

typedef struct __CTRunDelegate *CTRunDelegateRef;

enum { kCTRunDelegateVersion1 = 1, kCTRunDelegateCurrentVersion = kCTRunDelegateVersion1 };

typedef void (*CTRunDelegateDeallocateCallback)(void *refCon);
typedef CGFloat (*CTRunDelegateGetAscentCallback)(void *refCon);
typedef CGFloat (*CTRunDelegateGetDescentCallback)(void *refCon);
typedef CGFloat (*CTRunDelegateGetWidthCallback)(void *refCon);

typedef struct {
    CFIndex version;
    CTRunDelegateDeallocateCallback dealloc;
    CTRunDelegateGetAscentCallback getAscent;
    CTRunDelegateGetDescentCallback getDescent;
    CTRunDelegateGetWidthCallback getWidth;
} CTRunDelegateCallbacks;

CORETEXT_EXPORT CFTypeID CTRunDelegateGetTypeID(void);
CORETEXT_EXPORT CTRunDelegateRef CTRunDelegateCreate(const CTRunDelegateCallbacks *callbacks, void *refCon);
CORETEXT_EXPORT void *CTRunDelegateGetRefCon(CTRunDelegateRef runDelegate);
