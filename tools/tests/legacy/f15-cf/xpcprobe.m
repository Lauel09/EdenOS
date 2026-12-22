/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <CoreFoundation/CoreFoundation.h>

typedef void *xpc_object_t;
typedef void *xpc_type_t;

static xpc_type_t T_STRING, T_INT64, T_UINT64, T_DOUBLE, T_BOOL, T_DATA, T_DATE, T_UUID, T_ARRAY, T_DICT, T_NULL;
static xpc_type_t (*get_type)(xpc_object_t);
static void *(*get_val)(void *, const char *);
static const char *(*str_ptr)(xpc_object_t);
static int64_t (*i64_val)(xpc_object_t);
static uint64_t (*u64_val)(xpc_object_t);
static double (*dbl_val)(xpc_object_t);
static int (*bool_val)(xpc_object_t);
static const void *(*data_ptr)(xpc_object_t);
static size_t (*data_len)(xpc_object_t);
static uint64_t (*date_val)(xpc_object_t);
static const unsigned char *(*uuid_bytes)(xpc_object_t);
static size_t (*arr_count)(xpc_object_t);
static size_t (*dict_count)(xpc_object_t);

static void *sym(void *h, const char *n) { return dlsym(h, n); }
#define LOAD(v, h, n) do { v = (__typeof__(v))sym(h, n); if (!v) { printf("missing %s\n", n); return 0; } } while (0)
#define LOADT(v, h, n) do { v = (xpc_type_t)sym(h, n); if (!v) { printf("missing %s\n", n); return 0; } } while (0)

static void show(const char *label, xpc_object_t o) {
    if (!o) { printf("%s -> (null)\n", label); return; }
    xpc_type_t t = get_type(o);
    if (t == T_STRING) printf("%s -> string:%s\n", label, str_ptr(o));
    else if (t == T_INT64) printf("%s -> int64:%lld\n", label, (long long)i64_val(o));
    else if (t == T_UINT64) printf("%s -> uint64:%llu\n", label, (unsigned long long)u64_val(o));
    else if (t == T_DOUBLE) printf("%s -> double:%f\n", label, dbl_val(o));
    else if (t == T_BOOL) printf("%s -> bool:%s\n", label, bool_val(o) ? "true" : "false");
    else if (t == T_DATA) {
        const unsigned char *p = data_ptr(o);
        printf("%s -> data:%zu:", label, data_len(o));
        for (size_t i = 0; i < data_len(o); i++) printf("%02x", p[i]);
        printf("\n");
    } else if (t == T_DATE) printf("%s -> date:%llu\n", label, (unsigned long long)date_val(o));
    else if (t == T_UUID) {
        const unsigned char *p = uuid_bytes(o);
        printf("%s -> uuid:", label);
        for (int i = 0; i < 16; i++) printf("%02x", p[i]);
        printf("\n");
    } else if (t == T_ARRAY) printf("%s -> array:%zu\n", label, arr_count(o));
    else if (t == T_DICT) printf("%s -> dict:%zu\n", label, dict_count(o));
    else if (t == T_NULL) printf("%s -> null\n", label);
    else printf("%s -> other\n", label);
}

int main(void) {
    typedef xpc_object_t (*ConvFn)(CFTypeRef);
    ConvFn conv = (ConvFn)dlsym(RTLD_DEFAULT, "_CFXPCCreateXPCObjectFromCFObject");
    void *h = dlopen("/usr/lib/system/libxpc.dylib", RTLD_LAZY);
    printf("conv=%s libxpc=%s\n", conv ? "found" : "missing", h ? "loaded" : "missing");
    if (!conv || !h) return 0;
    LOAD(get_type, h, "xpc_get_type");
    LOAD(get_val, h, "xpc_dictionary_get_value");
    LOADT(T_STRING, h, "_xpc_type_string"); LOADT(T_INT64, h, "_xpc_type_int64");
    LOADT(T_UINT64, h, "_xpc_type_uint64"); LOADT(T_DOUBLE, h, "_xpc_type_double");
    LOADT(T_BOOL, h, "_xpc_type_bool"); LOADT(T_DATA, h, "_xpc_type_data");
    LOADT(T_DATE, h, "_xpc_type_date"); LOADT(T_UUID, h, "_xpc_type_uuid");
    LOADT(T_ARRAY, h, "_xpc_type_array"); LOADT(T_DICT, h, "_xpc_type_dictionary");
    LOADT(T_NULL, h, "_xpc_type_null");
    LOAD(str_ptr, h, "xpc_string_get_string_ptr"); LOAD(i64_val, h, "xpc_int64_get_value");
    LOAD(u64_val, h, "xpc_uint64_get_value"); LOAD(dbl_val, h, "xpc_double_get_value");
    LOAD(bool_val, h, "xpc_bool_get_value"); LOAD(data_ptr, h, "xpc_data_get_bytes_ptr");
    LOAD(data_len, h, "xpc_data_get_length"); LOAD(date_val, h, "xpc_date_get_value");
    LOAD(uuid_bytes, h, "xpc_uuid_get_bytes"); LOAD(arr_count, h, "xpc_array_get_count");
    LOAD(dict_count, h, "xpc_dictionary_get_count");

    show("NULL", conv(NULL));
    show("CFNull", conv(kCFNull));
    show("string", conv(CFSTR("hello")));
    int32_t i32 = -7; show("int32 -7", conv(CFNumberCreate(0, kCFNumberSInt32Type, &i32)));
    int64_t i64 = 1234567890123LL; show("int64", conv(CFNumberCreate(0, kCFNumberSInt64Type, &i64)));
    double d = 2.5; show("double 2.5", conv(CFNumberCreate(0, kCFNumberDoubleType, &d)));
    char b = 1; show("char 1", conv(CFNumberCreate(0, kCFNumberCharType, &b)));
    show("bool true", conv(kCFBooleanTrue));
    show("bool false", conv(kCFBooleanFalse));
    show("data abc", conv(CFDataCreate(0, (const UInt8 *)"abc", 3)));
    show("date 0", conv(CFDateCreate(0, 0.0)));
    CFUUIDBytes ub = {0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,0x10};
    show("uuid", conv(CFUUIDCreateFromUUIDBytes(0, ub)));
    CFArrayRef arr = CFArrayCreate(0, (const void *[]){CFSTR("x"), CFNumberCreate(0, kCFNumberSInt32Type, &i32)}, 2, &kCFTypeArrayCallBacks);
    show("array", conv(arr));
    CFDictionaryRef dict = CFDictionaryCreate(0, (const void *[]){CFSTR("k")}, (const void *[]){CFSTR("v")}, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    show("dict", conv(dict));
    CFMutableArrayRef numKey = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
    CFDictionaryRef badKey = CFDictionaryCreate(0, (const void *[]){numKey}, (const void *[]){CFSTR("v")}, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    show("dict nonstring key", conv(badKey));
    show("url", conv(CFURLCreateWithString(0, CFSTR("http://example.com/"), NULL)));
    {
        typedef CFTypeRef (*RevFn)(xpc_object_t);
        RevFn rev = (RevFn)dlsym(RTLD_DEFAULT, "_CFXPCCreateCFObjectFromXPCObject");
        if (rev) {
            CFTypeRef rdate = rev(conv(CFDateCreate(0, 0.0)));
            printf("RT date0=%.1f\n", (rdate && CFGetTypeID(rdate) == CFDateGetTypeID()) ? CFDateGetAbsoluteTime((CFDateRef)rdate) : -1.0);
            if (rdate) CFRelease(rdate);
            CFURLRef base = CFURLCreateWithString(0, CFSTR("http://example.com/dir/"), NULL);
            CFURLRef rel = CFURLCreateWithString(0, CFSTR("sub/file.txt"), base);
            printf("RT url pre rel=%d str=%d base=%d\n", rel != NULL, rel && CFURLGetString(rel) != NULL, rel && CFURLGetBaseURL(rel) != NULL);
            xpc_object_t enc = conv(rel);
            printf("RT url enc=%d count=%zu\n", enc != NULL, enc ? dict_count(enc) : 0);
            xpc_object_t estr = enc ? get_val(enc, "com.apple.CFURL.string") : NULL;
            xpc_object_t ebase = enc ? get_val(enc, "com.apple.CFURL.base") : NULL;
            printf("RT url parts str=%d base=%d\n", estr != NULL, ebase != NULL);
            xpc_object_t ebstr = ebase ? get_val(ebase, "com.apple.CFURL.string") : NULL;
            printf("RT url base magic=%d count=%zu str=%d\n", ebase && get_val(ebase, "com.apple.CFURL.magic") != NULL, ebase ? dict_count(ebase) : 0, ebstr != NULL);
            const char *bstrval = ebstr ? str_ptr(ebstr) : NULL;
            printf("RT url base strval=%s\n", bstrval ? bstrval : "<null>");
            CFURLRef base2 = CFURLCreateWithString(0, CFSTR("http://example.com/dir/"), NULL);
            printf("RT url base literal=%d\n", base2 != NULL);
            if (base2) CFRelease(base2);
            CFTypeRef rbase = ebase ? rev(ebase) : NULL;
            printf("RT url rbase=%d isurl=%d\n", rbase != NULL, rbase && CFGetTypeID(rbase) == CFURLGetTypeID());
            if (rbase && CFGetTypeID(rbase) == CFURLGetTypeID()) {
                char bb[128] = "<null>";
                CFStringGetCString(CFURLGetString((CFURLRef)rbase), bb, sizeof bb, kCFStringEncodingUTF8);
                printf("RT url rbasestr=%s\n", bb);
            }
            if (rbase) CFRelease(rbase);
            CFTypeRef rurl = enc ? rev(enc) : NULL;
            printf("RT url back=%d isurl=%d\n", rurl != NULL, rurl && CFGetTypeID(rurl) == CFURLGetTypeID());
            char ub[128] = "<null>";
            if (rurl && CFGetTypeID(rurl) == CFURLGetTypeID())
                CFStringGetCString(CFURLGetString((CFURLRef)rurl), ub, sizeof ub, kCFStringEncodingUTF8);
            printf("RT url str=%s hasBase=%d\n", ub, (rurl && CFGetTypeID(rurl) == CFURLGetTypeID() && CFURLGetBaseURL((CFURLRef)rurl) != NULL) ? 1 : 0);
            if (rurl) CFRelease(rurl);
            CFRelease(rel);
            CFRelease(base);
        }
    }
    return 0;
}
