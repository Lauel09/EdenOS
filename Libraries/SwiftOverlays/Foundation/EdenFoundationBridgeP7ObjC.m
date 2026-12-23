// SPDX-License-Identifier: MPL-2.0
// Objective-C runtime bridging helpers for EdenOS libswiftFoundation.dylib (P7-T17c).
// Compiled with -fno-objc-arc; every function returning `id` to Swift (@_silgen_name)
// returns a +1 retained object matching Swift's owned return convention.

#include <objc/runtime.h>
#include <objc/message.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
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

id eden_p7_nserror_user_info(id obj) {
    if (!obj) return nil;
    id res = ((id (*)(id, SEL))objc_msgSend)(obj, sel_registerName("userInfo"));
    return retain_ret(res);
}

id eden_p7_nserror_create(id domain, long code, id userInfo) {
    Class cls = objc_getClass("NSError");
    if (!cls) return nil;
    id res = ((id (*)(id, SEL, id, long, id))objc_msgSend)(
        (id)cls, sel_registerName("errorWithDomain:code:userInfo:"), domain, code, userInfo);
    return retain_ret(res);
}

extern void objc_release(id obj);

enum {
    EDEN_CHARSET_HANDLE_BASE = 1024
};

static pthread_mutex_t eden_charset_lock = PTHREAD_MUTEX_INITIALIZER;
static id *eden_charset_table = NULL;
static size_t eden_charset_count = 0;
static size_t eden_charset_cap = 0;

static long eden_charset_register(id nsCharset) {
    if (!nsCharset) return 0;
    id immutable = ((id (*)(id, SEL))objc_msgSend)(nsCharset, sel_registerName("copy"));
    if (!immutable) return 0;

    pthread_mutex_lock(&eden_charset_lock);
    if (eden_charset_count == eden_charset_cap) {
        size_t newCap = eden_charset_cap ? eden_charset_cap * 2 : 32;
        id *newTable = (id *)realloc(eden_charset_table, newCap * sizeof(id));
        if (!newTable) {
            pthread_mutex_unlock(&eden_charset_lock);
            objc_release(immutable);
            return 0;
        }
        eden_charset_table = newTable;
        eden_charset_cap = newCap;
    }
    size_t idx = eden_charset_count++;
    eden_charset_table[idx] = immutable;
    pthread_mutex_unlock(&eden_charset_lock);
    return (long)(EDEN_CHARSET_HANDLE_BASE + idx);
}

static id eden_charset_lookup_borrowed(long handle) {
    Class cls = objc_getClass("NSCharacterSet");
    if (!cls) return nil;
    switch (handle) {
        case 1:
            return ((id (*)(id, SEL))objc_msgSend)(
                (id)cls, sel_registerName("whitespaceCharacterSet"));
        case 2:
            return ((id (*)(id, SEL))objc_msgSend)(
                (id)cls, sel_registerName("newlineCharacterSet"));
        case 3:
            return ((id (*)(id, SEL))objc_msgSend)(
                (id)cls, sel_registerName("whitespaceAndNewlineCharacterSet"));
        case 4:
            return ((id (*)(id, SEL))objc_msgSend)(
                (id)cls, sel_registerName("alphanumericCharacterSet"));
        case 5:
            return ((id (*)(id, SEL))objc_msgSend)(
                (id)cls, sel_registerName("decimalDigitCharacterSet"));
        case 6:
            return ((id (*)(id, SEL))objc_msgSend)(
                (id)cls, sel_registerName("lowercaseLetterCharacterSet"));
        case 7:
            return ((id (*)(id, SEL))objc_msgSend)(
                (id)cls, sel_registerName("uppercaseLetterCharacterSet"));
        default:
            break;
    }
    if (handle >= EDEN_CHARSET_HANDLE_BASE) {
        size_t idx = (size_t)(handle - EDEN_CHARSET_HANDLE_BASE);
        id found = nil;
        pthread_mutex_lock(&eden_charset_lock);
        if (idx < eden_charset_count) {
            found = eden_charset_table[idx];
        }
        pthread_mutex_unlock(&eden_charset_lock);
        if (found) return found;
    }
    Class strCls = objc_getClass("NSString");
    id empty = ((id (*)(id, SEL))objc_msgSend)((id)strCls, sel_registerName("string"));
    return ((id (*)(id, SEL, id))objc_msgSend)(
        (id)cls, sel_registerName("characterSetWithCharactersInString:"), empty);
}

id eden_charset_to_nsobject(long handle) {
    id cs = eden_charset_lookup_borrowed(handle);
    return retain_ret(cs);
}

long eden_charset_create_from_utf8(const uint8_t *utf8, size_t len) {
    Class strCls = objc_getClass("NSString");
    Class csCls = objc_getClass("NSCharacterSet");
    if (!strCls || !csCls) return 0;

    id str = nil;
    if (utf8 && len > 0) {
        id allocStr = ((id (*)(id, SEL))objc_msgSend)((id)strCls, sel_registerName("alloc"));
        /* NSUTF8StringEncoding == 4 */
        str = ((id (*)(id, SEL, const void *, size_t, unsigned long))objc_msgSend)(
            allocStr, sel_registerName("initWithBytes:length:encoding:"), utf8, len, 4UL);
    } else {
        str = retain_ret(((id (*)(id, SEL))objc_msgSend)((id)strCls, sel_registerName("string")));
    }
    if (!str) return 0;

    id cs = ((id (*)(id, SEL, id))objc_msgSend)(
        (id)csCls, sel_registerName("characterSetWithCharactersInString:"), str);
    long handle = eden_charset_register(cs);
    objc_release(str);
    return handle;
}

long eden_charset_inverted(long handle) {
    id cs = eden_charset_lookup_borrowed(handle);
    if (!cs) return 0;
    id inv = ((id (*)(id, SEL))objc_msgSend)(cs, sel_registerName("invertedSet"));
    return eden_charset_register(inv);
}

long eden_charset_union(long h1, long h2) {
    id cs1 = eden_charset_lookup_borrowed(h1);
    id cs2 = eden_charset_lookup_borrowed(h2);
    if (!cs1) return h2;
    if (!cs2) return h1;

    id mut = ((id (*)(id, SEL))objc_msgSend)(cs1, sel_registerName("mutableCopy"));
    if (!mut) return 0;
    ((void (*)(id, SEL, id))objc_msgSend)(
        mut, sel_registerName("formUnionWithCharacterSet:"), cs2);
    long handle = eden_charset_register(mut);
    objc_release(mut);
    return handle;
}

int eden_charset_is_superset(long h1, long h2) {
    id cs1 = eden_charset_lookup_borrowed(h1);
    id cs2 = eden_charset_lookup_borrowed(h2);
    if (!cs1 || !cs2) return 0;
    return ((BOOL (*)(id, SEL, id))objc_msgSend)(
        cs1, sel_registerName("isSupersetOfSet:"), cs2) ? 1 : 0;
}

long eden_charset_register_nscharset(id nsCharset) {
    return eden_charset_register(nsCharset);
}

int eden_charset_contains_scalar(long handle, uint32_t scalar) {
    id cs = eden_charset_lookup_borrowed(handle);
    if (!cs) return 0;
    SEL longSel = sel_registerName("longCharacterIsMember:");
    if (((BOOL (*)(id, SEL, SEL))objc_msgSend)(cs, sel_registerName("respondsToSelector:"), longSel)) {
        return ((BOOL (*)(id, SEL, uint32_t))objc_msgSend)(cs, longSel, scalar) ? 1 : 0;
    }
    if (scalar <= 0xFFFF) {
        return ((BOOL (*)(id, SEL, uint16_t))objc_msgSend)(
            cs, sel_registerName("characterIsMember:"), (uint16_t)scalar) ? 1 : 0;
    }
    return 0;
}

typedef struct {
    unsigned long location;
    unsigned long length;
} EdenNSRange;

id eden_nsindexset_create_from_ranges(const unsigned long *locs, const unsigned long *lens, size_t count) {
    if (!locs || !lens || count == 0) {
        Class cls = objc_getClass("NSIndexSet");
        if (!cls) return nil;
        id allocObj = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("alloc"));
        return ((id (*)(id, SEL))objc_msgSend)(allocObj, sel_registerName("init"));
    }
    if (count == 1) {
        Class cls = objc_getClass("NSIndexSet");
        if (!cls) return nil;
        EdenNSRange r = { locs[0], lens[0] };
        id allocObj = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("alloc"));
        return ((id (*)(id, SEL, EdenNSRange))objc_msgSend)(
            allocObj, sel_registerName("initWithIndexesInRange:"), r);
    }
    Class mutCls = objc_getClass("NSMutableIndexSet");
    if (!mutCls) return nil;
    id allocMut = ((id (*)(id, SEL))objc_msgSend)((id)mutCls, sel_registerName("alloc"));
    id mut = ((id (*)(id, SEL))objc_msgSend)(allocMut, sel_registerName("init"));
    if (!mut) return nil;
    SEL addSel = sel_registerName("addIndexesInRange:");
    for (size_t i = 0; i < count; i++) {
        if (lens[i] == 0) continue;
        EdenNSRange r = { locs[i], lens[i] };
        ((void (*)(id, SEL, EdenNSRange))objc_msgSend)(mut, addSel, r);
    }
    id immutable = ((id (*)(id, SEL))objc_msgSend)(mut, sel_registerName("copy"));
    objc_release(mut);
    return immutable;
}

size_t eden_nsindexset_copy_ranges(id nsIndexSet, unsigned long *outLocs, unsigned long *outLens, size_t cap) {
    if (!nsIndexSet) return 0;
    __block size_t total = 0;
    void (^enumerator)(EdenNSRange, BOOL *) = ^(EdenNSRange r, BOOL *stop) {
        (void)stop;
        if (r.length == 0) return;
        if (outLocs && outLens && total < cap) {
            outLocs[total] = r.location;
            outLens[total] = r.length;
        }
        total++;
    };
    ((void (*)(id, SEL, void (^)(EdenNSRange, BOOL *)))objc_msgSend)(
        nsIndexSet, sel_registerName("enumerateRangesUsingBlock:"), enumerator);
    return total;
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
