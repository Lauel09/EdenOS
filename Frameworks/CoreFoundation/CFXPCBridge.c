/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CFDictionary.h>
#include <CoreFoundation/CFArray.h>
#include <CoreFoundation/CFString.h>
#include <CoreFoundation/CFNumber.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFDate.h>
#include <CoreFoundation/CFUUID.h>
#include <CoreFoundation/CFURL.h>
#include <CoreFoundation/CFBase.h>
#include <xpc/xpc.h>
#include <stdlib.h>
#include <string.h>

CFTypeRef _CFXPCCreateCFObjectFromXPCObject(xpc_object_t object);
xpc_object_t _CFXPCCreateXPCObjectFromCFObject(CFTypeRef object);

/* Host-verified CFURL XPC serialization marker UUID: C3853DCC-9776-4114-B6C1-FD9F51944A6D */
static const uint8_t kCFURLXPCMagicUUID[16] = {
	0xC3, 0x85, 0x3D, 0xCC, 0x97, 0x76, 0x41, 0x14,
	0xB6, 0xC1, 0xFD, 0x9F, 0x51, 0x94, 0x4A, 0x6D
};

static char *
copyCFStringUTF8(CFStringRef s, char *stackBuf, size_t stackSize)
{
	if (CFStringGetCString(s, stackBuf, (CFIndex)stackSize, kCFStringEncodingUTF8))
		return stackBuf;
	CFIndex len = CFStringGetLength(s);
	CFIndex maxSz = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
	char *heapBuf = (char *)malloc((size_t)maxSz);
	if (!heapBuf)
		return NULL;
	if (!CFStringGetCString(s, heapBuf, maxSz, kCFStringEncodingUTF8)) {
		free(heapBuf);
		return NULL;
	}
	return heapBuf;
}

static CFTypeRef
createCFObjectFromXPCObject(xpc_object_t object)
{
	if (object == NULL)
		return NULL;
	xpc_type_t type = xpc_get_type(object);
	if (type == XPC_TYPE_DICTIONARY) {
		xpc_object_t magic = xpc_dictionary_get_value(object, "com.apple.CFURL.magic");
		if (magic && xpc_get_type(magic) == XPC_TYPE_UUID &&
		    xpc_dictionary_get_count(object) == 3 &&
		    memcmp(xpc_uuid_get_bytes(magic), kCFURLXPCMagicUUID, 16) == 0) {
			xpc_object_t strObj = xpc_dictionary_get_value(object, "com.apple.CFURL.string");
			if (strObj && xpc_get_type(strObj) == XPC_TYPE_STRING) {
				CFStringRef urlStr = CFStringCreateWithCString(kCFAllocatorDefault, xpc_string_get_string_ptr(strObj), kCFStringEncodingUTF8);
				if (!urlStr)
					return NULL;
				xpc_object_t baseObj = xpc_dictionary_get_value(object, "com.apple.CFURL.base");
				CFURLRef baseURL = NULL;
				if (baseObj && xpc_get_type(baseObj) != XPC_TYPE_NULL) {
					CFTypeRef baseCF = createCFObjectFromXPCObject(baseObj);
					if (!baseCF || CFGetTypeID(baseCF) != CFURLGetTypeID()) {
						if (baseCF) CFRelease(baseCF);
						CFRelease(urlStr);
						return NULL;
					}
					baseURL = (CFURLRef)baseCF;
				}
				CFURLRef url = CFURLCreateWithString(kCFAllocatorDefault, urlStr, baseURL);
				CFRelease(urlStr);
				if (baseURL) CFRelease(baseURL);
				return url;
			}
		}
		CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		if (dict == NULL)
			return NULL;
		xpc_dictionary_apply(object, ^bool(const char *key, xpc_object_t value) {
			CFTypeRef cfValue = createCFObjectFromXPCObject(value);
			if (cfValue != NULL) {
				CFStringRef cfKey = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
				if (cfKey != NULL) {
					CFDictionarySetValue(dict, cfKey, cfValue);
					CFRelease(cfKey);
				}
				CFRelease(cfValue);
			}
			return true;
		});
		return dict;
	} else if (type == XPC_TYPE_ARRAY) {
		CFMutableArrayRef array = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
		if (array == NULL)
			return NULL;
		xpc_array_apply(object, ^bool(size_t index, xpc_object_t value) {
			(void)index;
			CFTypeRef cfValue = createCFObjectFromXPCObject(value);
			if (cfValue != NULL) {
				CFArrayAppendValue(array, cfValue);
				CFRelease(cfValue);
			}
			return true;
		});
		return array;
	} else if (type == XPC_TYPE_STRING) {
		return CFStringCreateWithCString(kCFAllocatorDefault, xpc_string_get_string_ptr(object), kCFStringEncodingUTF8);
	} else if (type == XPC_TYPE_INT64) {
		int64_t value = xpc_int64_get_value(object);
		return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &value);
	} else if (type == XPC_TYPE_UINT64) {
		uint64_t value = xpc_uint64_get_value(object);
		int64_t svalue;
		if (value <= (uint64_t)INT64_MAX) {
			svalue = (int64_t)value;
			return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &svalue);
		}
		double dvalue = (double)value;
		return CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &dvalue);
	} else if (type == XPC_TYPE_DOUBLE) {
		double value = xpc_double_get_value(object);
		return CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &value);
	} else if (type == XPC_TYPE_BOOL) {
		return xpc_bool_get_value(object) ? (CFTypeRef)kCFBooleanTrue : (CFTypeRef)kCFBooleanFalse;
	} else if (type == XPC_TYPE_DATA) {
		return CFDataCreate(kCFAllocatorDefault, xpc_data_get_bytes_ptr(object), xpc_data_get_length(object));
	} else if (type == XPC_TYPE_DATE) {
		CFAbsoluteTime value = (CFAbsoluteTime)xpc_date_get_value(object) / 1000000000.0 - kCFAbsoluteTimeIntervalSince1970;
		return CFDateCreate(kCFAllocatorDefault, value);
	} else if (type == XPC_TYPE_UUID) {
		const uint8_t *bytes = xpc_uuid_get_bytes(object);
		CFUUIDBytes uuidBytes;
		memcpy(&uuidBytes, bytes, 16);
		return CFUUIDCreateFromUUIDBytes(kCFAllocatorDefault, uuidBytes);
	} else if (type == XPC_TYPE_NULL) {
		return (CFTypeRef)kCFNull;
	}
	return NULL;
}

CFTypeRef
_CFXPCCreateCFObjectFromXPCObject(xpc_object_t object)
{
	return createCFObjectFromXPCObject(object);
}

xpc_object_t
_CFXPCCreateXPCObjectFromCFObject(CFTypeRef object)
{
	if (object == NULL)
		return NULL;
	CFTypeID tid = CFGetTypeID(object);
	if (tid == CFNullGetTypeID()) {
		return xpc_null_create();
	} else if (tid == CFStringGetTypeID()) {
		char stackBuf[512];
		char *s = copyCFStringUTF8((CFStringRef)object, stackBuf, sizeof stackBuf);
		if (!s) return NULL;
		xpc_object_t xo = xpc_string_create(s);
		if (s != stackBuf) free(s);
		return xo;
	} else if (tid == CFNumberGetTypeID()) {
		CFNumberRef num = (CFNumberRef)object;
		if (CFNumberIsFloatType(num)) {
			double d = 0.0;
			CFNumberGetValue(num, kCFNumberDoubleType, &d);
			return xpc_double_create(d);
		}
		int64_t v = 0;
		CFNumberGetValue(num, kCFNumberSInt64Type, &v);
		return xpc_int64_create(v);
	} else if (tid == CFBooleanGetTypeID()) {
		return xpc_bool_create(CFBooleanGetValue((CFBooleanRef)object));
	} else if (tid == CFDataGetTypeID()) {
		CFDataRef data = (CFDataRef)object;
		const UInt8 *bytes = CFDataGetBytePtr(data);
		CFIndex len = CFDataGetLength(data);
		return xpc_data_create(bytes ? bytes : (const UInt8 *)"", (size_t)len);
	} else if (tid == CFDateGetTypeID()) {
		CFAbsoluteTime t = CFDateGetAbsoluteTime((CFDateRef)object);
		int64_t ns = (int64_t)((t + kCFAbsoluteTimeIntervalSince1970) * 1000000000.0);
		return xpc_date_create(ns);
	} else if (tid == CFUUIDGetTypeID()) {
		CFUUIDBytes ub = CFUUIDGetUUIDBytes((CFUUIDRef)object);
		return xpc_uuid_create((const uint8_t *)&ub);
	} else if (tid == CFArrayGetTypeID()) {
		CFArrayRef arr = (CFArrayRef)object;
		CFIndex count = CFArrayGetCount(arr);
		xpc_object_t xa = xpc_array_create(NULL, 0);
		if (!xa) return NULL;
		for (CFIndex i = 0; i < count; i++) {
			xpc_object_t elem = _CFXPCCreateXPCObjectFromCFObject(CFArrayGetValueAtIndex(arr, i));
			if (!elem) {
				xpc_release(xa);
				return NULL;
			}
			xpc_array_append_value(xa, elem);
			xpc_release(elem);
		}
		return xa;
	} else if (tid == CFDictionaryGetTypeID()) {
		CFDictionaryRef dict = (CFDictionaryRef)object;
		CFIndex count = CFDictionaryGetCount(dict);
		xpc_object_t xd = xpc_dictionary_create(NULL, NULL, 0);
		if (!xd) return NULL;
		if (count > 0) {
			CFTypeRef *keys = (CFTypeRef *)malloc(sizeof(CFTypeRef) * (size_t)count);
			CFTypeRef *vals = (CFTypeRef *)malloc(sizeof(CFTypeRef) * (size_t)count);
			if (!keys || !vals) {
				free(keys);
				free(vals);
				xpc_release(xd);
				return NULL;
			}
			CFDictionaryGetKeysAndValues(dict, (const void **)keys, (const void **)vals);
			Boolean ok = true;
			for (CFIndex i = 0; i < count; i++) {
				if (!keys[i] || CFGetTypeID(keys[i]) != CFStringGetTypeID()) {
					ok = false;
					break;
				}
				char stackKey[256];
				char *kstr = copyCFStringUTF8((CFStringRef)keys[i], stackKey, sizeof stackKey);
				if (!kstr) {
					ok = false;
					break;
				}
				xpc_object_t xval = _CFXPCCreateXPCObjectFromCFObject(vals[i]);
				if (!xval) {
					if (kstr != stackKey) free(kstr);
					ok = false;
					break;
				}
				xpc_dictionary_set_value(xd, kstr, xval);
				xpc_release(xval);
				if (kstr != stackKey) free(kstr);
			}
			free(keys);
			free(vals);
			if (!ok) {
				xpc_release(xd);
				return NULL;
			}
		}
		return xd;
	} else if (tid == CFURLGetTypeID()) {
		CFURLRef url = (CFURLRef)object;
		CFURLRef base = CFURLGetBaseURL(url);
		CFStringRef str = CFURLGetString(url);
		xpc_object_t xstr = _CFXPCCreateXPCObjectFromCFObject(str);
		if (!xstr) return NULL;
		xpc_object_t xbase = base ? _CFXPCCreateXPCObjectFromCFObject(base) : xpc_null_create();
		if (!xbase) {
			xpc_release(xstr);
			return NULL;
		}
		xpc_object_t xd = xpc_dictionary_create(NULL, NULL, 0);
		if (!xd) {
			xpc_release(xstr);
			xpc_release(xbase);
			return NULL;
		}
		xpc_object_t xmagic = xpc_uuid_create(kCFURLXPCMagicUUID);
		xpc_dictionary_set_value(xd, "com.apple.CFURL.magic", xmagic);
		xpc_dictionary_set_value(xd, "com.apple.CFURL.base", xbase);
		xpc_dictionary_set_value(xd, "com.apple.CFURL.string", xstr);
		xpc_release(xmagic);
		xpc_release(xbase);
		xpc_release(xstr);
		return xd;
	}
	return NULL;
}
