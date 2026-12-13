// SPDX-License-Identifier: MPL-2.0
// Hyphenation is declared by CFString.h but needs linguistic hyphenation
// pattern data (Apple's engine reads it from its linguistic data path); no
// such data ships in this tree, so report it as unavailable instead of
// leaving the public symbols undefined.
#include <CoreFoundation/CoreFoundation.h>
#include "../../Libraries/Libsystem/eden_unimpl.h"

Boolean
CFStringIsHyphenationAvailableForLocale(CFLocaleRef locale)
{
    (void)locale;
    EDEN_UNIMPL_LOG("CoreFoundation", CFStringIsHyphenationAvailableForLocale);
    return (false);
}

CFIndex
CFStringGetHyphenationLocationBeforeIndex(CFStringRef string, CFIndex location,
    CFRange limitRange, CFOptionFlags options, CFLocaleRef locale,
    UTF32Char *character)
{
    (void)string;
    (void)location;
    (void)limitRange;
    (void)options;
    (void)locale;
    (void)character;
    EDEN_UNIMPL_LOG("CoreFoundation", CFStringGetHyphenationLocationBeforeIndex);
    return (kCFNotFound);
}
