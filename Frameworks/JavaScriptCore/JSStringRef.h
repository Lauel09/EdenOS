/* SPDX-License-Identifier: MPL-2.0 */
#ifndef JSStringRef_h
#define JSStringRef_h

#include <JavaScriptCore/JSBase.h>
#include <stddef.h>
#include <stdint.h>
#ifndef __cplusplus
#include <stdbool.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef uint16_t JSChar;

JS_EXPORT JSStringRef JSStringCreateWithCharacters(const JSChar *chars, size_t numChars);
JS_EXPORT JSStringRef JSStringCreateWithUTF8CString(const char *string);
JS_EXPORT JSStringRef JSStringRetain(JSStringRef string);
JS_EXPORT void JSStringRelease(JSStringRef string);
JS_EXPORT size_t JSStringGetLength(JSStringRef string);
JS_EXPORT const JSChar *JSStringGetCharactersPtr(JSStringRef string);
JS_EXPORT size_t JSStringGetMaximumUTF8CStringSize(JSStringRef string);
JS_EXPORT size_t JSStringGetUTF8CString(JSStringRef string, char *buffer, size_t bufferSize);
JS_EXPORT bool JSStringIsEqual(JSStringRef a, JSStringRef b);
JS_EXPORT bool JSStringIsEqualToUTF8CString(JSStringRef a, const char *b);

#ifdef __cplusplus
}
#endif

#endif /* JSStringRef_h */
