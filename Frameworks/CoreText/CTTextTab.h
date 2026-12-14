/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CoreTextExport.h>
#import <CoreText/CTParagraphStyle.h>
#import <CoreFoundation/CFDictionary.h>

typedef struct __CTTextTab *CTTextTabRef;

CORETEXT_EXPORT const CFStringRef kCTTabColumnTerminatorsAttributeName;

CORETEXT_EXPORT CFTypeID CTTextTabGetTypeID(void);
CORETEXT_EXPORT CTTextTabRef CTTextTabCreate(CTTextAlignment alignment, double location, CFDictionaryRef options);
CORETEXT_EXPORT CTTextAlignment CTTextTabGetAlignment(CTTextTabRef tab);
CORETEXT_EXPORT double CTTextTabGetLocation(CTTextTabRef tab);
CORETEXT_EXPORT CFDictionaryRef CTTextTabGetOptions(CTTextTabRef tab);
