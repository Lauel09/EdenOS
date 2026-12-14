// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CoreFoundation.h>
#include <stdlib.h>

extern CFPropertyListRef _CFPreferencesCopyAppValueWithContainer(CFStringRef, CFStringRef, CFStringRef);
extern Boolean _CFPreferencesSynchronizeWithContainer(CFStringRef, CFStringRef, CFStringRef, CFStringRef);

Boolean _CFPreferencesGetBooleanValueWithValue(CFPropertyListRef value, Boolean *keyExistsAndHasValidFormat) {
    Boolean localValid = false;
    Boolean *vp = keyExistsAndHasValidFormat ? keyExistsAndHasValidFormat : &localValid;
    if (!value) { *vp = false; return false; }
    CFTypeID tid = CFGetTypeID(value);
    if (tid == CFBooleanGetTypeID()) {
        *vp = true;
        return value == kCFBooleanTrue;
    }
    if (tid == CFNumberGetTypeID()) {
        double d = 0;
        CFNumberGetValue((CFNumberRef)value, kCFNumberDoubleType, &d);
        *vp = true;
        return d != 0;
    }
    if (tid == CFStringGetTypeID()) {
        if (CFStringCompare((CFStringRef)value, CFSTR("true"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
            CFStringCompare((CFStringRef)value, CFSTR("YES"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
            CFStringCompare((CFStringRef)value, CFSTR("1"), kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
            *vp = true;
            return true;
        }
        if (CFStringCompare((CFStringRef)value, CFSTR("false"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
            CFStringCompare((CFStringRef)value, CFSTR("NO"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
            CFStringCompare((CFStringRef)value, CFSTR("0"), kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
            *vp = true;
            return false;
        }
        *vp = false;
        return false;
    }
    *vp = false;
    return false;
}

CFPropertyListRef _CFPreferencesCopyValueNoCache(CFStringRef key, CFStringRef applicationID, CFStringRef userName, CFStringRef hostName) {
    if (!key || !applicationID || !userName || !hostName) return NULL;
    return CFPreferencesCopyValue(key, applicationID, userName, hostName);
}

Boolean _CFPreferencesHasAppValue(CFStringRef key, CFStringRef applicationID, CFStringRef containerPath) {
    if (!key || !applicationID) return false;
    CFPropertyListRef v = _CFPreferencesCopyAppValueWithContainer(key, applicationID, containerPath);
    if (!v) return false;
    CFRelease(v);
    return true;
}

CFIndex _CFPreferencesGetAppIntegerValueWithContainer(CFStringRef key, CFStringRef applicationID, CFStringRef containerPath, Boolean *keyExistsAndHasValidFormat) {
    Boolean localValid = false;
    Boolean *vp = keyExistsAndHasValidFormat ? keyExistsAndHasValidFormat : &localValid;
    if (!containerPath) return CFPreferencesGetAppIntegerValue(key, applicationID, keyExistsAndHasValidFormat);
    if (!key || !applicationID) { *vp = false; return 0; }
    CFPropertyListRef v = _CFPreferencesCopyAppValueWithContainer(key, applicationID, containerPath);
    if (!v) { *vp = false; return 0; }
    CFIndex result = 0;
    CFTypeID tid = CFGetTypeID(v);
    if (tid == CFStringGetTypeID()) {
        char buf[128];
        if (CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8) && buf[0]) {
            char *end = NULL;
            long long parsed = strtoll(buf, &end, 10);
            if (end && *end == 0 && end != buf) {
                *vp = true;
                result = (CFIndex)parsed;
            } else {
                *vp = false;
                result = 0;
            }
        } else {
            *vp = false;
            result = 0;
        }
    } else if (tid == CFNumberGetTypeID()) {
        if (CFNumberIsFloatType((CFNumberRef)v)) {
            double d = 0;
            CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
            result = (CFIndex)d;
            *vp = false;
        } else {
            CFNumberGetValue((CFNumberRef)v, kCFNumberCFIndexType, &result);
            *vp = true;
        }
    } else {
        *vp = false;
        result = 0;
    }
    CFRelease(v);
    return result;
}

Boolean _CFPreferencesAppSynchronizeWithContainer(CFStringRef applicationID, CFStringRef userName, CFStringRef hostName, CFStringRef containerPath) {
    if (!applicationID) return false;
    if (!containerPath) return CFPreferencesAppSynchronize(applicationID);
    return _CFPreferencesSynchronizeWithContainer(applicationID, userName, hostName, containerPath);
}
