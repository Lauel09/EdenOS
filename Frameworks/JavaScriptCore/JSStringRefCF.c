/* SPDX-License-Identifier: MPL-2.0 */
#include <JavaScriptCore/JSStringRef.h>
#include <JavaScriptCore/JSStringRefCF.h>
#include <stdlib.h>

JSStringRef JSStringCreateWithCFString(CFStringRef string) {
    if (!string)
        return JSStringCreateWithCharacters(NULL, 0);

    CFIndex len = CFStringGetLength(string);
    if (len <= 0)
        return JSStringCreateWithCharacters(NULL, 0);

    const UniChar *direct = CFStringGetCharactersPtr(string);
    if (direct)
        return JSStringCreateWithCharacters((const JSChar *)direct, (size_t)len);

    JSChar *buf = (JSChar *)malloc((size_t)len * sizeof(JSChar));
    if (!buf)
        return JSStringCreateWithCharacters(NULL, 0);

    CFStringGetCharacters(string, CFRangeMake(0, len), (UniChar *)buf);
    JSStringRef result = JSStringCreateWithCharacters(buf, (size_t)len);
    free(buf);
    return result;
}

CFStringRef JSStringCopyCFString(CFAllocatorRef alloc, JSStringRef string) {
    if (!string)
        return CFStringCreateWithCharacters(alloc, NULL, 0);

    size_t len = JSStringGetLength(string);
    const JSChar *chars = JSStringGetCharactersPtr(string);
    return CFStringCreateWithCharacters(alloc, (const UniChar *)chars, (CFIndex)len);
}
