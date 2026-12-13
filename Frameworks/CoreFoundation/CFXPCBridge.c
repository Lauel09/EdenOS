/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CFDictionary.h>
#include <CoreFoundation/CFArray.h>
#include <CoreFoundation/CFString.h>
#include <CoreFoundation/CFNumber.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFDate.h>
#include <CoreFoundation/CFUUID.h>
#include <CoreFoundation/CFBase.h>
#include <xpc/xpc.h>
#include <string.h>

CFTypeRef _CFXPCCreateCFObjectFromXPCObject(xpc_object_t object);

static CFTypeRef
createCFObjectFromXPCObject(xpc_object_t object)
{
	if (object == NULL)
		return NULL;
	xpc_type_t type = xpc_get_type(object);
	if (type == XPC_TYPE_DICTIONARY) {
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
		CFAbsoluteTime value = (CFAbsoluteTime)xpc_date_get_value(object) / 1000000000.0;
		return CFDateCreate(kCFAllocatorDefault, value);
	} else if (type == XPC_TYPE_UUID) {
		const uint8_t *bytes = xpc_uuid_get_bytes(object);
		CFUUIDBytes uuidBytes;
		memcpy(&uuidBytes, bytes, 16);
		return CFUUIDCreateFromUUIDBytes(kCFAllocatorDefault, uuidBytes);
	}
	return (CFTypeRef)kCFNull;
}

CFTypeRef
_CFXPCCreateCFObjectFromXPCObject(xpc_object_t object)
{
	return createCFObjectFromXPCObject(object);
}
