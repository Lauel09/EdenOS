// SPDX-License-Identifier: MPL-2.0
// EdenOS Objective-C runtime bridge helpers for Swift Foundation overlays.

#include <objc/runtime.h>
#include <objc/message.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

extern id objc_retain(id obj);
extern void objc_release(id obj);

static inline id retain_ret(id obj) {
    return obj ? objc_retain(obj) : nil;
}

id eden_nsstring_from_utf8(const char *utf8, size_t len) {
    Class cls = objc_getClass("NSString");
    id obj = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("alloc"));
    return ((id (*)(id, SEL, const void *, size_t, unsigned long))objc_msgSend)(
        obj, sel_registerName("initWithBytes:length:encoding:"), utf8, len, 4UL /* NSUTF8StringEncoding */);
}

const char *eden_nsstring_utf8_bytes(id str, size_t *outLen) {
    if (!str) { if (outLen) *outLen = 0; return ""; }
    const char *cstr = ((const char *(*)(id, SEL))objc_msgSend)(str, sel_registerName("UTF8String"));
    if (!cstr) cstr = "";
    if (outLen) *outLen = strlen(cstr);
    return cstr;
}

id eden_nsurl_from_file_path(const char *utf8, size_t len, int isDir) {
    id ns = eden_nsstring_from_utf8(utf8, len);
    Class cls = objc_getClass("NSURL");
    id alloc = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("alloc"));
    id url = ((id (*)(id, SEL, id, int))objc_msgSend)(
        alloc, sel_registerName("initFileURLWithPath:isDirectory:"), ns, isDir);
    objc_release(ns);
    return url;
}

id eden_nsurl_from_absolute_string(const char *utf8, size_t len) {
    id ns = eden_nsstring_from_utf8(utf8, len);
    Class cls = objc_getClass("NSURL");
    id alloc = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("alloc"));
    id url = ((id (*)(id, SEL, id))objc_msgSend)(alloc, sel_registerName("initWithString:"), ns);
    objc_release(ns);
    return url;
}

size_t eden_nsarray_count(id arr) {
    if (!arr) return 0;
    return ((size_t (*)(id, SEL))objc_msgSend)(arr, sel_registerName("count"));
}

id eden_nsarray_object_at(id arr, size_t idx) {
    if (!arr) return nil;
    id res = ((id (*)(id, SEL, size_t))objc_msgSend)(arr, sel_registerName("objectAtIndex:"), idx);
    return retain_ret(res);
}

id eden_nsdict_all_keys(id dict) {
    if (!dict) return nil;
    id res = ((id (*)(id, SEL))objc_msgSend)(dict, sel_registerName("allKeys"));
    return retain_ret(res);
}

id eden_nsdict_object_for_key(id dict, id key) {
    if (!dict || !key) return nil;
    id res = ((id (*)(id, SEL, id))objc_msgSend)(dict, sel_registerName("objectForKey:"), key);
    return retain_ret(res);
}

long eden_nserror_code(id err) {
    if (!err) return 0;
    return ((long (*)(id, SEL))objc_msgSend)(err, sel_registerName("code"));
}

id eden_nserror_domain(id err) {
    if (!err) return nil;
    id res = ((id (*)(id, SEL))objc_msgSend)(err, sel_registerName("domain"));
    return retain_ret(res);
}
