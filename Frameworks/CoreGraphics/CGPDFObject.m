/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CGPDFObject/Array/Dictionary/String/Stream over the Onyx2D PDF model.
 * The CG value types are Apple's (CGPDFInteger long, CGPDFReal CGFloat
 * double, CGPDFBoolean unsigned char); the O2 ones are int, float and
 * BOOL, so every value crosses through a local of the O2 type.
 */
#import <CoreGraphics/CGPDFObject.h>
#import <CoreGraphics/CGPDFArray.h>
#import <CoreGraphics/CGPDFDictionary.h>
#import <CoreGraphics/CGPDFString.h>
#import <CoreGraphics/CGPDFStream.h>
#import <Onyx2D/O2PDFObject.h>
#import <Onyx2D/O2PDFArray.h>
#import <Onyx2D/O2PDFDictionary.h>
#import <Onyx2D/O2PDFString.h>
#import <Onyx2D/O2PDFStream.h>
#import <CoreFoundation/CFString.h>
#import <CoreFoundation/CFDate.h>
#import <CoreFoundation/CFData.h>
#import <Foundation/NSData.h>
#import <Foundation/NSMapTable.h>
#import <objc/runtime.h>
#include <limits.h>
#include <stdio.h>

CGPDFObjectType CGPDFObjectGetType(CGPDFObjectRef object) {
    if (object == NULL)
        return (CGPDFObjectType)0;
    return (CGPDFObjectType)[(O2PDFObject *)object objectType];
}

bool CGPDFObjectGetValue(CGPDFObjectRef object, CGPDFObjectType type, void *value) {
    if (object == NULL)
        return false;
    O2PDFObject *obj = (O2PDFObject *)object;
    O2PDFObjectType actual = [obj objectType];

    /* Apple documents an integer object as convertible to kCGPDFObjectTypeReal. */
    if (actual == kO2PDFObjectTypeInteger && type == kCGPDFObjectTypeReal) {
        O2PDFInteger v = 0;
        if (![obj checkForType:actual value:&v])
            return false;
        if (value)
            *(CGPDFReal *)value = (CGPDFReal)v;
        return true;
    }
    if ((int)actual != (int)type)
        return false;
    if (value == NULL)
        return true;

    switch (type) {
    case kCGPDFObjectTypeNull:
        return true;
    case kCGPDFObjectTypeBoolean: {
        O2PDFBoolean v = 0;
        if (![obj checkForType:actual value:&v])
            return false;
        *(CGPDFBoolean *)value = (CGPDFBoolean)v;
        return true;
    }
    case kCGPDFObjectTypeInteger: {
        O2PDFInteger v = 0;
        if (![obj checkForType:actual value:&v])
            return false;
        *(CGPDFInteger *)value = v;
        return true;
    }
    case kCGPDFObjectTypeReal: {
        O2PDFReal v = 0;
        if (![obj checkForType:actual value:&v])
            return false;
        *(CGPDFReal *)value = v;
        return true;
    }
    case kCGPDFObjectTypeName: {
        const char *v = NULL;
        if (![obj checkForType:actual value:&v])
            return false;
        *(const char **)value = v;
        return true;
    }
    case kCGPDFObjectTypeString:
    case kCGPDFObjectTypeArray:
    case kCGPDFObjectTypeDictionary:
    case kCGPDFObjectTypeStream:
        /* O2 writes an object pointer of the matching class. */
        return [obj checkForType:actual value:value] ? true : false;
    default:
        return false;
    }
}

#define O2_ARRAY(a) ((O2PDFArray *)(a))
#define O2_DICT(d) ((O2PDFDictionary *)(d))

size_t CGPDFArrayGetCount(CGPDFArrayRef array) {
    if (array == NULL)
        return 0;
    return [O2_ARRAY(array) count];
}

bool CGPDFArrayGetObject(CGPDFArrayRef array, size_t index, CGPDFObjectRef *value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    O2PDFObject *v = nil;
    if (![O2_ARRAY(array) getObjectAtIndex:(unsigned)index value:&v])
        return false;
    if (value)
        *value = (CGPDFObjectRef)v;
    return true;
}

bool CGPDFArrayGetNull(CGPDFArrayRef array, size_t index) {
    if (array == NULL || index > UINT_MAX)
        return false;
    return [O2_ARRAY(array) getNullAtIndex:(unsigned)index] ? true : false;
}

bool CGPDFArrayGetBoolean(CGPDFArrayRef array, size_t index, CGPDFBoolean *value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    O2PDFBoolean v = 0;
    if (![O2_ARRAY(array) getBooleanAtIndex:(unsigned)index value:&v])
        return false;
    if (value)
        *value = (CGPDFBoolean)v;
    return true;
}

bool CGPDFArrayGetInteger(CGPDFArrayRef array, size_t index, CGPDFInteger *value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    O2PDFInteger v = 0;
    if (![O2_ARRAY(array) getIntegerAtIndex:(unsigned)index value:&v])
        return false;
    if (value)
        *value = v;
    return true;
}

bool CGPDFArrayGetNumber(CGPDFArrayRef array, size_t index, CGPDFReal *value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    O2PDFReal v = 0;
    if ([O2_ARRAY(array) getNumberAtIndex:(unsigned)index value:&v]) {
        if (value)
            *value = v;
        return true;
    }
    O2PDFInteger i = 0;
    if (![O2_ARRAY(array) getIntegerAtIndex:(unsigned)index value:&i])
        return false;
    if (value)
        *value = (CGPDFReal)i;
    return true;
}

bool CGPDFArrayGetName(CGPDFArrayRef array, size_t index, const char **value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    const char *v = NULL;
    if (![O2_ARRAY(array) getNameAtIndex:(unsigned)index value:&v])
        return false;
    if (value)
        *value = v;
    return true;
}

bool CGPDFArrayGetString(CGPDFArrayRef array, size_t index, CGPDFStringRef *value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    O2PDFString *v = nil;
    if (![O2_ARRAY(array) getStringAtIndex:(unsigned)index value:&v])
        return false;
    if (value)
        *value = (CGPDFStringRef)v;
    return true;
}

bool CGPDFArrayGetArray(CGPDFArrayRef array, size_t index, CGPDFArrayRef *value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    O2PDFArray *v = nil;
    if (![O2_ARRAY(array) getArrayAtIndex:(unsigned)index value:&v])
        return false;
    if (value)
        *value = (CGPDFArrayRef)v;
    return true;
}

bool CGPDFArrayGetDictionary(CGPDFArrayRef array, size_t index, CGPDFDictionaryRef *value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    O2PDFDictionary *v = nil;
    if (![O2_ARRAY(array) getDictionaryAtIndex:(unsigned)index value:&v])
        return false;
    if (value)
        *value = (CGPDFDictionaryRef)v;
    return true;
}

bool CGPDFArrayGetStream(CGPDFArrayRef array, size_t index, CGPDFStreamRef *value) {
    if (array == NULL || index > UINT_MAX)
        return false;
    O2PDFStream *v = nil;
    if (![O2_ARRAY(array) getStreamAtIndex:(unsigned)index value:&v])
        return false;
    if (value)
        *value = (CGPDFStreamRef)v;
    return true;
}

size_t CGPDFDictionaryGetCount(CGPDFDictionaryRef dict) {
    if (dict == NULL)
        return 0;
    /* O2PDFDictionary exposes no count; its NSMapTable ivar does, but ravyn's
       NSMapTable has a count ivar and no -count method, so count the keys. */
    Ivar iv = class_getInstanceVariable([O2PDFDictionary class], "_table");
    if (iv == NULL)
        return 0;
    NSMapTable *table = object_getIvar((id)dict, iv);
    NSEnumerator *keys = [table keyEnumerator];
    size_t n = 0;
    while ([keys nextObject] != nil)
        n++;
    return n;
}

bool CGPDFDictionaryGetObject(CGPDFDictionaryRef dict, const char *key, CGPDFObjectRef *value) {
    if (dict == NULL || key == NULL)
        return false;
    O2PDFObject *v = nil;
    if (![O2_DICT(dict) getObjectForKey:key value:&v]) {
        if (value)
            *value = NULL;
        return false;
    }
    if (value)
        *value = (CGPDFObjectRef)v;
    return true;
}

bool CGPDFDictionaryGetBoolean(CGPDFDictionaryRef dict, const char *key, CGPDFBoolean *value) {
    if (dict == NULL || key == NULL)
        return false;
    O2PDFBoolean v = 0;
    if (![O2_DICT(dict) getBooleanForKey:key value:&v])
        return false;
    if (value)
        *value = (CGPDFBoolean)v;
    return true;
}

bool CGPDFDictionaryGetInteger(CGPDFDictionaryRef dict, const char *key, CGPDFInteger *value) {
    if (dict == NULL || key == NULL)
        return false;
    O2PDFInteger v = 0;
    if (![O2_DICT(dict) getIntegerForKey:key value:&v])
        return false;
    if (value)
        *value = v;
    return true;
}

bool CGPDFDictionaryGetNumber(CGPDFDictionaryRef dict, const char *key, CGPDFReal *value) {
    if (dict == NULL || key == NULL)
        return false;
    O2PDFReal v = 0;
    if ([O2_DICT(dict) getNumberForKey:key value:&v]) {
        if (value)
            *value = v;
        return true;
    }
    O2PDFInteger i = 0;
    if (![O2_DICT(dict) getIntegerForKey:key value:&i])
        return false;
    if (value)
        *value = (CGPDFReal)i;
    return true;
}

bool CGPDFDictionaryGetName(CGPDFDictionaryRef dict, const char *key, const char **value) {
    if (dict == NULL || key == NULL)
        return false;
    const char *v = NULL;
    if (![O2_DICT(dict) getNameForKey:key value:&v]) {
        if (value)
            *value = "";
        return false;
    }
    if (value)
        *value = v;
    return true;
}

bool CGPDFDictionaryGetString(CGPDFDictionaryRef dict, const char *key, CGPDFStringRef *value) {
    if (dict == NULL || key == NULL)
        return false;
    O2PDFString *v = nil;
    if (![O2_DICT(dict) getStringForKey:key value:&v]) {
        if (value)
            *value = NULL;
        return false;
    }
    if (value)
        *value = (CGPDFStringRef)v;
    return true;
}

bool CGPDFDictionaryGetArray(CGPDFDictionaryRef dict, const char *key, CGPDFArrayRef *value) {
    if (dict == NULL || key == NULL)
        return false;
    O2PDFArray *v = nil;
    if (![O2_DICT(dict) getArrayForKey:key value:&v]) {
        if (value)
            *value = NULL;
        return false;
    }
    if (value)
        *value = (CGPDFArrayRef)v;
    return true;
}

bool CGPDFDictionaryGetDictionary(CGPDFDictionaryRef dict, const char *key, CGPDFDictionaryRef *value) {
    if (dict == NULL || key == NULL)
        return false;
    O2PDFDictionary *v = nil;
    if (![O2_DICT(dict) getDictionaryForKey:key value:&v]) {
        if (value)
            *value = NULL;
        return false;
    }
    if (value)
        *value = (CGPDFDictionaryRef)v;
    return true;
}

bool CGPDFDictionaryGetStream(CGPDFDictionaryRef dict, const char *key, CGPDFStreamRef *value) {
    if (dict == NULL || key == NULL)
        return false;
    O2PDFStream *v = nil;
    if (![O2_DICT(dict) getStreamForKey:key value:&v])
        return false;
    if (value)
        *value = (CGPDFStreamRef)v;
    return true;
}

void CGPDFDictionaryApplyFunction(CGPDFDictionaryRef dict, CGPDFDictionaryApplierFunction function, void *info) {
    if (dict == NULL || function == NULL)
        return;
    Ivar iv = class_getInstanceVariable([O2PDFDictionary class], "_table");
    if (iv == NULL)
        return;
    NSMapTable *table = object_getIvar((id)dict, iv);
    NSEnumerator *keys = [table keyEnumerator];
    const char *key;
    while ((key = (const char *)[keys nextObject]) != NULL) {
        O2PDFObject *value = nil;
        if (![O2_DICT(dict) getObjectForKey:key value:&value])
            continue;
        function(key, (CGPDFObjectRef)value, info);
    }
}

void CGPDFDictionaryApplyBlock(CGPDFDictionaryRef dict, CGPDFDictionaryApplierBlock block, void *info) {
    if (dict == NULL || block == NULL)
        return;
    Ivar iv = class_getInstanceVariable([O2PDFDictionary class], "_table");
    if (iv == NULL)
        return;
    NSMapTable *table = object_getIvar((id)dict, iv);
    NSEnumerator *keys = [table keyEnumerator];
    const char *key;
    while ((key = (const char *)[keys nextObject]) != NULL) {
        O2PDFObject *value = nil;
        if (![O2_DICT(dict) getObjectForKey:key value:&value])
            continue;
        if (!block(key, (CGPDFObjectRef)value, info))
            break;
    }
}

void CGPDFArrayApplyBlock(CGPDFArrayRef array, CGPDFArrayApplierBlock block, void *info) {
    if (array == NULL || block == NULL)
        return;
    size_t n = CGPDFArrayGetCount(array);
    for (size_t i = 0; i < n; i++) {
        CGPDFObjectRef value = NULL;
        if (!CGPDFArrayGetObject(array, i, &value))
            continue;
        if (!block(i, value, info))
            break;
    }
}

size_t CGPDFStringGetLength(CGPDFStringRef string) {
    if (string == NULL)
        return 0;
    return O2PDFStringGetLength((O2PDFStringRef)string);
}

const unsigned char *CGPDFStringGetBytePtr(CGPDFStringRef string) {
    if (string == NULL)
        return NULL;
    return O2PDFStringGetBytePtr((O2PDFStringRef)string);
}

/* Apple decodes a UTF-16 byte order mark, otherwise PDFDocEncoding. The
   non-BOM case here is Latin-1 (PDFDocEncoding differs in a few control
   positions): a known limit, Docs/compat/F41.md. */
CFStringRef CGPDFStringCopyTextString(CGPDFStringRef string) {
    size_t length = CGPDFStringGetLength(string);
    const unsigned char *bytes = CGPDFStringGetBytePtr(string);
    if (bytes == NULL || length == 0)
        return CFStringCreateWithCString(NULL, "", kCFStringEncodingUTF8);
    CFStringEncoding encoding = kCFStringEncodingISOLatin1;
    if (length >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF) {
        encoding = kCFStringEncodingUTF16BE;
        bytes += 2;
        length -= 2;
    } else if (length >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE) {
        encoding = kCFStringEncodingUTF16LE;
        bytes += 2;
        length -= 2;
    }
    return CFStringCreateWithBytes(NULL, bytes, length, encoding, false);
}

/* PDF date: D:YYYYMMDDHHmmSSOHH'mm' (trailing fields optional). */
CFDateRef CGPDFStringCopyDate(CGPDFStringRef string) {
    size_t length = CGPDFStringGetLength(string);
    const unsigned char *bytes = CGPDFStringGetBytePtr(string);
    if (bytes == NULL || length == 0)
        return NULL;
    char buf[32];
    size_t n = length < sizeof buf - 1 ? length : sizeof buf - 1;
    for (size_t i = 0; i < n; i++)
        buf[i] = (char)bytes[i];
    buf[n] = 0;
    const char *p = buf;
    if (p[0] == 'D' && p[1] == ':')
        p += 2;
    int year = 0, month = 1, day = 1, hour = 0, minute = 0, second = 0;
    int tzh = 0, tzm = 0, tzsign = 0;
    int consumed = 0;
    if (sscanf(p, "%4d%2d%2d%2d%2d%2d%n", &year, &month, &day, &hour, &minute, &second, &consumed) < 1)
        return NULL;
    const char *q = p + consumed;
    if (*q == 'Z') {
        tzsign = 1;
    } else if (*q == '+' || *q == '-') {
        tzsign = *q == '+' ? 1 : -1;
        sscanf(q + 1, "%2d'%2d", &tzh, &tzm);
    }
    /* Days from 1970-01-01, then the CF epoch (2001-01-01) offset. */
    int y = year - (month <= 2);
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long days = (long)era * 146097 + doe - 719468;
    long long unix = ((long long)days * 24 + hour) * 3600 + minute * 60 + second;
    unix -= (long long)tzsign * (tzh * 3600 + tzm * 60);
    return CFDateCreate(NULL, (CFAbsoluteTime)unix - 978307200.0);
}

CGPDFDictionaryRef CGPDFStreamGetDictionary(CGPDFStreamRef stream) {
    if (stream == NULL)
        return NULL;
    return (CGPDFDictionaryRef)[(O2PDFStream *)stream dictionary];
}

CFDataRef CGPDFStreamCopyData(CGPDFStreamRef stream, CGPDFDataFormat *format) {
    if (stream == NULL)
        return NULL;
    NSData *data = [(O2PDFStream *)stream data];
    if (data == NULL)
        return NULL;
    CGPDFDataFormat fmt = CGPDFDataFormatRaw;
    const unsigned char *bytes = [data bytes];
    if ([data length] >= 2 && bytes[0] == 0xFF && bytes[1] == 0xD8)
        fmt = CGPDFDataFormatJPEGEncoded;
    else if ([data length] >= 4 && bytes[0] == 0x00 && bytes[1] == 0x00 &&
             bytes[2] == 0x00 && bytes[3] == 0x0C)
        fmt = CGPDFDataFormatJPEG2000;
    if (format)
        *format = fmt;
    return (CFDataRef)[data retain];
}
