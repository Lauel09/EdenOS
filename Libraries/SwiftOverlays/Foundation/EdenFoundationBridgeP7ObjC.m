// SPDX-License-Identifier: MPL-2.0
// Objective-C runtime bridging helpers for EdenOS libswiftFoundation.dylib (P7-T17c).
// Compiled with -fno-objc-arc; every function returning `id` to Swift (@_silgen_name)
// returns a +1 retained object matching Swift's owned return convention.

#include <objc/runtime.h>
#include <objc/message.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern id objc_retain(id obj);
extern id objc_autorelease(id obj);

static inline id retain_ret(id obj) {
    return obj ? objc_retain(obj) : nil;
}

id eden_nsnotification_create(id name, id object, id userInfo) {
    Class cls = objc_getClass("NSNotification");
    id res = ((id (*)(id, SEL, id, id, id))objc_msgSend)(
        (id)cls, sel_registerName("notificationWithName:object:userInfo:"),
        name, object, userInfo);
    return retain_ret(res);
}

id eden_nsnotification_name(id notif) {
    if (!notif) {
        Class cls = objc_getClass("NSString");
        id empty = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("string"));
        return retain_ret(empty);
    }
    id res = ((id (*)(id, SEL))objc_msgSend)(notif, sel_registerName("name"));
    if (!res) {
        Class cls = objc_getClass("NSString");
        res = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("string"));
    }
    return retain_ret(res);
}

id eden_nsnotification_object(id notif) {
    if (!notif) return nil;
    id res = ((id (*)(id, SEL))objc_msgSend)(notif, sel_registerName("object"));
    return retain_ret(res);
}

id eden_nsnotification_user_info(id notif) {
    if (!notif) return nil;
    id res = ((id (*)(id, SEL))objc_msgSend)(notif, sel_registerName("userInfo"));
    return retain_ret(res);
}

id eden_nsurl_absolute_string(id url) {
    if (!url) return nil;
    id res = ((id (*)(id, SEL))objc_msgSend)(url, sel_registerName("absoluteString"));
    return retain_ret(res);
}

id eden_nsurl_path(id url) {
    if (!url) return nil;
    id res = ((id (*)(id, SEL))objc_msgSend)(url, sel_registerName("path"));
    return retain_ret(res);
}

int eden_nsurl_is_file_url(id url) {
    if (!url) return 0;
    return ((int (*)(id, SEL))objc_msgSend)(url, sel_registerName("isFileURL")) ? 1 : 0;
}

id eden_nsdata_create(const void *bytes, size_t length) {
    Class cls = objc_getClass("NSData");
    id res = ((id (*)(id, SEL, const void *, size_t))objc_msgSend)(
        (id)cls, sel_registerName("dataWithBytes:length:"), bytes, length);
    return retain_ret(res);
}

const void *eden_nsdata_bytes(id data) {
    if (!data) return NULL;
    return ((const void *(*)(id, SEL))objc_msgSend)(data, sel_registerName("bytes"));
}

size_t eden_nsdata_length(id data) {
    if (!data) return 0;
    return ((size_t (*)(id, SEL))objc_msgSend)(data, sel_registerName("length"));
}

id eden_nsarray_create(const id *objects, size_t count) {
    Class cls = objc_getClass("NSArray");
    id res = ((id (*)(id, SEL, const id *, size_t))objc_msgSend)(
        (id)cls, sel_registerName("arrayWithObjects:count:"), objects, count);
    return retain_ret(res);
}

id eden_nsdict_create(const id *keys, const id *values, size_t count) {
    Class cls = objc_getClass("NSDictionary");
    id res = ((id (*)(id, SEL, const id *, const id *, size_t))objc_msgSend)(
        (id)cls, sel_registerName("dictionaryWithObjects:forKeys:count:"), values, keys, count);
    return retain_ret(res);
}

id eden_nsnumber_from_long_long(long long v) {
    Class cls = objc_getClass("NSNumber");
    id res = ((id (*)(id, SEL, long long))objc_msgSend)(
        (id)cls, sel_registerName("numberWithLongLong:"), v);
    return retain_ret(res);
}

id eden_nsnumber_from_unsigned_long_long(unsigned long long v) {
    Class cls = objc_getClass("NSNumber");
    id res = ((id (*)(id, SEL, unsigned long long))objc_msgSend)(
        (id)cls, sel_registerName("numberWithUnsignedLongLong:"), v);
    return retain_ret(res);
}

id eden_nsnumber_from_double(double v) {
    Class cls = objc_getClass("NSNumber");
    id res = ((id (*)(id, SEL, double))objc_msgSend)(
        (id)cls, sel_registerName("numberWithDouble:"), v);
    return retain_ret(res);
}

id eden_nsnumber_from_float(float v) {
    Class cls = objc_getClass("NSNumber");
    id res = ((id (*)(id, SEL, float))objc_msgSend)(
        (id)cls, sel_registerName("numberWithFloat:"), v);
    return retain_ret(res);
}

id eden_nsnumber_from_bool(int v) {
    Class cls = objc_getClass("NSNumber");
    id res = ((id (*)(id, SEL, int))objc_msgSend)(
        (id)cls, sel_registerName("numberWithBool:"), v ? 1 : 0);
    return retain_ret(res);
}

id eden_nsnull(void) {
    Class cls = objc_getClass("NSNull");
    id res = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("null"));
    return retain_ret(res);
}

id eden_nspredicate_with_format_valist(id fmt, va_list args) {
    Class cls = objc_getClass("NSPredicate");
    id res = ((id (*)(id, SEL, id, va_list))objc_msgSend)(
        (id)cls, sel_registerName("predicateWithFormat:arguments:"), fmt, args);
    return retain_ret(res);
}

void eden_objc_autorelease_borrowed(id obj) {
    if (!obj) return;
    objc_autorelease(objc_retain(obj));
}

id eden_nsdate_create(double ti) {
    Class cls = objc_getClass("NSDate");
    id res = ((id (*)(id, SEL, double))objc_msgSend)(
        (id)cls, sel_registerName("dateWithTimeIntervalSinceReferenceDate:"), ti);
    return retain_ret(res);
}

double eden_nsdate_time_interval_since_ref(id date) {
    if (!date) return 0.0;
    return ((double (*)(id, SEL))objc_msgSend)(date, sel_registerName("timeIntervalSinceReferenceDate"));
}

int eden_is_nsnumber(id obj) {
    if (!obj) return 0;
    Class cls = objc_getClass("NSNumber");
    if (!cls) return 0;
    return ((BOOL (*)(id, SEL, Class))objc_msgSend)(obj, sel_registerName("isKindOfClass:"), cls) ? 1 : 0;
}

int eden_is_nsstring(id obj) {
    if (!obj) return 0;
    Class cls = objc_getClass("NSString");
    if (!cls) return 0;
    return ((BOOL (*)(id, SEL, Class))objc_msgSend)(obj, sel_registerName("isKindOfClass:"), cls) ? 1 : 0;
}

long long eden_nsnumber_to_long_long(id num) {
    if (!num) return 0;
    return ((long long (*)(id, SEL))objc_msgSend)(num, sel_registerName("longLongValue"));
}

extern id const NSLocalizedDescriptionKey;

id eden_nserror_user_info_localized_description(id obj) {
    if (!obj) return nil;
    Class errCls = objc_getClass("NSError");
    if (!errCls) return nil;
    if (!((BOOL (*)(id, SEL, Class))objc_msgSend)(obj, sel_registerName("isKindOfClass:"), errCls)) {
        return nil;
    }
    id userInfo = ((id (*)(id, SEL))objc_msgSend)(obj, sel_registerName("userInfo"));
    if (!userInfo) return nil;
    Class strCls = objc_getClass("NSString");
    if (!strCls) return nil;
    id val = nil;
    if (NSLocalizedDescriptionKey) {
        val = ((id (*)(id, SEL, id))objc_msgSend)(userInfo, sel_registerName("objectForKey:"), NSLocalizedDescriptionKey);
    }
    if (!val) {
        id key = ((id (*)(id, SEL, const char *))objc_msgSend)(
            (id)strCls, sel_registerName("stringWithUTF8String:"), "NSLocalizedDescription");
        if (key) {
            val = ((id (*)(id, SEL, id))objc_msgSend)(userInfo, sel_registerName("objectForKey:"), key);
        }
    }
    if (!val) return nil;
    if (!((BOOL (*)(id, SEL, Class))objc_msgSend)(val, sel_registerName("isKindOfClass:"), strCls)) {
        return nil;
    }
    return retain_ret(val);
}

id eden_p7_nserror_domain(id obj) {
    if (!obj) return nil;
    id res = ((id (*)(id, SEL))objc_msgSend)(obj, sel_registerName("domain"));
    return retain_ret(res);
}

long eden_p7_nserror_code(id obj) {
    if (!obj) return 0;
    return ((long (*)(id, SEL))objc_msgSend)(obj, sel_registerName("code"));
}

static id eden_swift_objectForKeyedSubscript(id self, SEL _cmd, id key) {
    (void)_cmd;
    id val = ((id (*)(id, SEL, id))objc_msgSend)(self, sel_registerName("objectForKey:"), key);
    if (!val && key) {
        SEL utf8Sel = sel_registerName("UTF8String");
        if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(key, sel_registerName("respondsToSelector:"), utf8Sel)) {
            const char *u = ((const char *(*)(id, SEL))objc_msgSend)(key, utf8Sel);
            if (u) {
                Class strCls = objc_getClass("NSString");
                id normKey = ((id (*)(id, SEL, const char *))objc_msgSend)(
                    (id)strCls, sel_registerName("stringWithUTF8String:"), u);
                if (normKey) {
                    val = ((id (*)(id, SEL, id))objc_msgSend)(self, sel_registerName("objectForKey:"), normKey);
                }
            }
        }
    }
    return val;
}

__attribute__((constructor))
static void eden_register_swift_foundation_objc_selectors(void) {
    Class dictCls = objc_getClass("NSDictionary");
    if (dictCls) {
        SEL sel = sel_registerName("__swift_objectForKeyedSubscript:");
        if (!class_getInstanceMethod(dictCls, sel)) {
            class_addMethod(dictCls, sel, (IMP)eden_swift_objectForKeyedSubscript, "@@:@");
        }
    }
}
