/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTSESSION_H
#define EDEN_VIDEOTOOLBOX_VTSESSION_H

#include <VideoToolbox/VTBase.h>
#include <VideoToolbox/VTErrors.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef CFTypeRef VTSessionRef;

VT_EXPORT OSStatus VTSessionCopySupportedPropertyDictionary(
    VTSessionRef session,
    CFDictionaryRef *supportedPropertyDictionaryOut);

VT_EXPORT const CFStringRef kVTPropertyTypeKey;
VT_EXPORT const CFStringRef kVTPropertyType_Enumeration;
VT_EXPORT const CFStringRef kVTPropertyType_Boolean;
VT_EXPORT const CFStringRef kVTPropertyType_Number;
VT_EXPORT const CFStringRef kVTPropertyReadWriteStatusKey;
VT_EXPORT const CFStringRef kVTPropertyReadWriteStatus_ReadOnly;
VT_EXPORT const CFStringRef kVTPropertyReadWriteStatus_ReadWrite;
VT_EXPORT const CFStringRef kVTPropertyShouldBeSerializedKey;

VT_EXPORT OSStatus VTSessionSetProperty(
    VTSessionRef session,
    CFStringRef propertyKey,
    CFTypeRef propertyValue);

VT_EXPORT OSStatus VTSessionCopyProperty(
    VTSessionRef session,
    CFStringRef propertyKey,
    CFAllocatorRef allocator,
    void *propertyValueOut);

VT_EXPORT OSStatus VTSessionSetProperties(
    VTSessionRef session,
    CFDictionaryRef propertyDictionary);

VT_EXPORT OSStatus VTSessionCopySerializableProperties(
    VTSessionRef session,
    CFAllocatorRef allocator,
    CFDictionaryRef *dictionaryOut);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTSESSION_H */
