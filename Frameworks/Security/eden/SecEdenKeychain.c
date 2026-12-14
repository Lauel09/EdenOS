// SPDX-License-Identifier: MPL-2.0
#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>
#include <sys/stat.h>
#include <errno.h>
#include <unistd.h>

#define ERR_PARAM -50
#define ERR_UNIMPL -4
#define ERR_NOT_FOUND -25300
#define ERR_DUPLICATE -25299
#define ERR_NO_KEYCHAIN -25294
#define ERR_DUPLICATE_KEYCHAIN -25296
#define ERR_PASSPHRASE_REQUIRED -25260
#define ERR_UNKNOWN_FORMAT -25257
#define ERR_UNSUPPORTED_FORMAT -25256
#define ITEM_MAGIC 0x5ec00021u
#define KC_MAGIC 0x5ec00022u
#define TASK_MAGIC 0x5ec00023u

typedef struct __SecKeychainItem *SecKeychainItemRef;
typedef struct __SecKeychain *SecKeychainRef;
typedef struct __SecTask *SecTaskRef;
typedef uint32_t SecKeychainStatus;
typedef struct SecKeychainAttribute { uint32_t tag; uint32_t length; void *data; } SecKeychainAttribute;
typedef struct SecKeychainAttributeList { uint32_t count; SecKeychainAttribute *attr; } SecKeychainAttributeList;

struct __SecKeychainItem {
    SecRuntimeBase base;
    uint32_t magic;
    CFMutableDictionaryRef attrs;
};

struct __SecKeychain {
    SecRuntimeBase base;
    uint32_t magic;
    char *path;
    bool locked;
};

struct __SecTask {
    SecRuntimeBase base;
    uint32_t magic;
};

static CFTypeID itemTypeID = 0, kcTypeID = 0, taskTypeID = 0;
static pthread_once_t typesOnce = PTHREAD_ONCE_INIT;
static bool uiAllowed = true;

static void item_finalize(CFTypeRef cf) {
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)cf;
    if (it->attrs) CFRelease(it->attrs);
}
static void kc_finalize(CFTypeRef cf) {
    struct __SecKeychain *kc = (struct __SecKeychain *)cf;
    free(kc->path);
}
static void register_types(void) {
    static const SecRuntimeClass itemClass = {0, "SecKeychainItem", NULL, NULL, item_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass kcClass = {0, "SecKeychain", NULL, NULL, kc_finalize, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    static const SecRuntimeClass taskClass = {0, "SecTask", NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0};
    itemTypeID = _CFRuntimeRegisterClass(&itemClass);
    kcTypeID = _CFRuntimeRegisterClass(&kcClass);
    taskTypeID = _CFRuntimeRegisterClass(&taskClass);
}
static void ensure_types(void) { pthread_once(&typesOnce, register_types); }

CFTypeID SecKeychainItemGetTypeID(void) { ensure_types(); return itemTypeID; }
CFTypeID SecKeychainGetTypeID(void) { ensure_types(); return kcTypeID; }
CFTypeID SecTaskGetTypeID(void) { ensure_types(); return taskTypeID; }

static SecKeychainItemRef item_new_from_dict(CFDictionaryRef dict) {
    ensure_types();
    SecKeychainItemRef it = (SecKeychainItemRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, itemTypeID, sizeof(struct __SecKeychainItem) - sizeof(SecRuntimeBase), NULL);
    if (!it) return NULL;
    it->magic = ITEM_MAGIC;
    it->attrs = dict ? CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, dict) : NULL;
    if (!it->attrs) { CFRelease(it); return NULL; }
    return it;
}

static void mkdir_parent(const char *path) {
    char buf[1024];
    size_t n = strlen(path);
    if (n >= sizeof buf) return;
    memcpy(buf, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (buf[i] == '/') {
            buf[i] = 0;
            mkdir(buf, 0700);
            buf[i] = '/';
        }
    }
}

static char *default_keychain_path(void) {
    const char *env = getenv("EDEN_KEYCHAIN_PATH");
    if (env && env[0]) {
        char *r = malloc(strlen(env) + 1);
        if (r) strcpy(r, env);
        return r;
    }
    const char *home = getenv("HOME");
    char buf[1024];
    if (!home || !home[0]) home = "/tmp";
    snprintf(buf, sizeof buf, "%s/Library/Keychains/login.keychain-db", home);
    char *r = malloc(strlen(buf) + 1);
    if (r) strcpy(r, buf);
    return r;
}

static int wr_u32(FILE *f, uint32_t v) { return fwrite(&v, 4, 1, f) == 1 ? 0 : -1; }
static int wr_u64(FILE *f, uint64_t v) { return fwrite(&v, 8, 1, f) == 1 ? 0 : -1; }
static int wr_bytes(FILE *f, const void *p, uint64_t n) { return (n == 0 || fwrite(p, 1, (size_t)n, f) == (size_t)n) ? 0 : -1; }
static int rd_u32(FILE *f, uint32_t *v) { return fread(v, 4, 1, f) == 1 ? 0 : -1; }
static int rd_u64(FILE *f, uint64_t *v) { return fread(v, 8, 1, f) == 1 ? 0 : -1; }
static int rd_bytes(FILE *f, void *p, uint64_t n) { return (n == 0 || fread(p, 1, (size_t)n, f) == (size_t)n) ? 0 : -1; }

static int save_store(const char *path, CFArrayRef items) {
    mkdir_parent(path);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    static const char magic[8] = {'E','D','E','N','K','C','0','1'};
    int rc = wr_bytes(f, magic, 8);
    CFIndex n = items ? CFArrayGetCount(items) : 0;
    if (wr_u32(f, (uint32_t)n)) rc = -1;
    for (CFIndex i = 0; i < n; i++) {
        CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        CFIndex cnt = CFDictionaryGetCount(d);
        if (wr_u32(f, (uint32_t)cnt)) rc = -1;
        const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
        const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
        CFDictionaryGetKeysAndValues(d, ks, vs);
        for (CFIndex j = 0; j < cnt; j++) {
            char kb[128];
            CFIndex klen = 0;
            if (CFGetTypeID(ks[j]) == CFStringGetTypeID()) {
                klen = CFStringGetLength(ks[j]);
                if (klen >= (CFIndex)sizeof kb) klen = sizeof kb - 1;
                CFStringGetCString(ks[j], kb, klen + 1, kCFStringEncodingUTF8);
            } else {
                kb[0] = 0; klen = 0;
            }
            if (wr_u32(f, (uint32_t)klen) || wr_bytes(f, kb, (uint64_t)klen)) rc = -1;
            CFTypeRef v = vs[j];
            char tag = '?';
            uint64_t vlen = 0;
            const uint8_t *vbytes = NULL;
            uint8_t numbuf[8];
            uint8_t boolbuf[1] = {0};
            double dateval = 0;
            if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
                tag = 's';
                CFIndex sl = CFStringGetLength(v);
                char *tmp = malloc(sl * 4 + 4);
                CFIndex bl = 0;
                if (tmp) {
                    CFStringGetCString(v, tmp, sl * 4 + 1, kCFStringEncodingUTF8);
                    bl = (CFIndex)strlen(tmp);
                }
                vbytes = (const uint8_t *)tmp; vlen = (uint64_t)bl;
                if (fputc(tag, f) == EOF) rc = -1;
                if (wr_u64(f, vlen) || wr_bytes(f, vbytes, vlen)) rc = -1;
                free(tmp);
                continue;
            } else if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
                tag = 'd'; vlen = (uint64_t)CFDataGetLength(v); vbytes = CFDataGetBytePtr(v);
            } else if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
                tag = 'n';
                long long x = 0;
                CFNumberGetValue(v, kCFNumberLongLongType, &x);
                memcpy(numbuf, &x, 8);
                vbytes = numbuf; vlen = 8;
            } else if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) {
                tag = 'b';
                boolbuf[0] = CFBooleanGetValue(v) ? 1 : 0;
                vbytes = boolbuf; vlen = 1;
            } else if (v && CFGetTypeID(v) == CFDateGetTypeID()) {
                tag = 't';
                dateval = CFDateGetAbsoluteTime(v);
                memcpy(numbuf, &dateval, 8);
                vbytes = numbuf; vlen = 8;
            } else {
                continue;
            }
            if (fputc(tag, f) == EOF) rc = -1;
            if (wr_u64(f, vlen) || wr_bytes(f, vbytes, vlen)) rc = -1;
        }
        free(ks); free(vs);
    }
    fclose(f);
    return rc;
}

static CFMutableArrayRef load_store(const char *path) {
    FILE *f = fopen(path, "rb");
    CFMutableArrayRef items = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!f) return items;
    char magic[8];
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "EDENKC01", 8) != 0) { fclose(f); return items; }
    uint32_t n = 0;
    if (rd_u32(f, &n)) { fclose(f); return items; }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t cnt = 0;
        if (rd_u32(f, &cnt)) break;
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        for (uint32_t j = 0; j < cnt; j++) {
            uint32_t klen = 0;
            if (rd_u32(f, &klen)) break;
            char *kb = malloc(klen + 1);
            if (rd_bytes(f, kb, klen)) { free(kb); break; }
            kb[klen] = 0;
            int tag = fgetc(f);
            uint64_t vlen = 0;
            if (tag == EOF || rd_u64(f, &vlen)) { free(kb); break; }
            uint8_t *vb = malloc(vlen ? (size_t)vlen : 1);
            if (rd_bytes(f, vb, (size_t)vlen)) { free(kb); free(vb); break; }
            CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, kb, kCFStringEncodingUTF8);
            CFTypeRef val = NULL;
            if (tag == 's') {
                char *tmp = malloc((size_t)vlen + 1);
                memcpy(tmp, vb, (size_t)vlen); tmp[vlen] = 0;
                val = CFStringCreateWithCString(kCFAllocatorDefault, tmp, kCFStringEncodingUTF8);
                free(tmp);
            } else if (tag == 'd') {
                val = CFDataCreate(kCFAllocatorDefault, vb, (CFIndex)vlen);
            } else if (tag == 'n') {
                long long x = 0;
                if (vlen >= 8) memcpy(&x, vb, 8);
                val = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &x);
            } else if (tag == 'b') {
                val = (vlen && vb[0]) ? kCFBooleanTrue : kCFBooleanFalse;
            } else if (tag == 't') {
                double dv = 0;
                if (vlen >= 8) memcpy(&dv, vb, 8);
                val = CFDateCreate(kCFAllocatorDefault, dv);
            }
            if (key && val) CFDictionarySetValue(d, key, val);
            if (key) CFRelease(key);
            if (val && tag != 'b') CFRelease(val);
            free(kb); free(vb);
        }
        CFArrayAppendValue(items, d);
        CFRelease(d);
    }
    fclose(f);
    return items;
}

static bool cf_equal(CFTypeRef a, CFTypeRef b) {
    if (!a || !b) return a == b;
    CFTypeID ta = CFGetTypeID(a), tb = CFGetTypeID(b);
    if (ta == CFStringGetTypeID() && tb == CFStringGetTypeID()) return CFStringCompare(a, b, 0) == kCFCompareEqualTo;
    if (ta == CFDataGetTypeID() && tb == CFDataGetTypeID()) {
        return CFDataGetLength(a) == CFDataGetLength(b) && (CFDataGetLength(a) == 0 || memcmp(CFDataGetBytePtr(a), CFDataGetBytePtr(b), CFDataGetLength(a)) == 0);
    }
    if (ta == CFNumberGetTypeID() && tb == CFNumberGetTypeID()) {
        long long x = 0, y = 0;
        CFNumberGetValue(a, kCFNumberLongLongType, &x);
        CFNumberGetValue(b, kCFNumberLongLongType, &y);
        return x == y;
    }
    if (ta == CFBooleanGetTypeID() && tb == CFBooleanGetTypeID()) return CFBooleanGetValue(a) == CFBooleanGetValue(b);
    if (ta == CFDateGetTypeID() && tb == CFDateGetTypeID()) return CFDateGetAbsoluteTime(a) == CFDateGetAbsoluteTime(b);
    if (ta != tb) return false;
    return a == b;
}
static bool is_dict(CFTypeRef o) { return o && CFGetTypeID(o) == CFDictionaryGetTypeID(); }
static bool is_return_key(CFStringRef k) {
    return cf_equal(k, kSecReturnData) || cf_equal(k, kSecReturnAttributes) || cf_equal(k, kSecReturnRef) || cf_equal(k, kSecReturnPersistentRef);
}
static bool is_match_opt_key(CFStringRef k) {
    return cf_equal(k, kSecMatchLimit) || cf_equal(k, kSecMatchItemList) || cf_equal(k, kSecMatchSearchList) || cf_equal(k, kSecUseKeychain) || cf_equal(k, kSecUseDataProtectionKeychain) || cf_equal(k, kSecUseItemList) || cf_equal(k, kSecUseAuthenticationUI) || cf_equal(k, kSecUseAuthenticationUIAllow) || cf_equal(k, kSecUseAuthenticationUIFail) || cf_equal(k, kSecUseAuthenticationUISkip) || cf_equal(k, kSecUseNoAuthenticationUI) || cf_equal(k, kSecUseAuthenticationContext) || cf_equal(k, kSecUseOperationPrompt) || cf_equal(k, kSecMatchPolicy) || cf_equal(k, kSecAttrSynchronizable);
}
static bool bool_value(CFTypeRef v) {
    return v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);
}
static bool item_matches(CFDictionaryRef item, CFDictionaryRef query) {
    CFIndex cnt = CFDictionaryGetCount(query);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(query, ks, vs);
    bool ok = true;
    for (CFIndex i = 0; i < cnt && ok; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) { ok = false; break; }
        if (is_return_key(k) || is_match_opt_key(k) || cf_equal(k, kSecValueRef)) continue;
        CFTypeRef iv = CFDictionaryGetValue(item, k);
        if (!iv || !cf_equal(iv, vs[i])) ok = false;
    }
    free(ks); free(vs);
    return ok;
}
static bool query_has_class(CFDictionaryRef q) {
    CFTypeRef c = CFDictionaryGetValue(q, kSecClass);
    return c && CFGetTypeID(c) == CFStringGetTypeID();
}
static bool known_class(CFStringRef c) {
    return cf_equal(c, kSecClassGenericPassword) || cf_equal(c, kSecClassInternetPassword) || cf_equal(c, kSecClassCertificate) || cf_equal(c, kSecClassKey) || cf_equal(c, kSecClassIdentity);
}

extern SecKeyRef SecKeyCreateWithData(CFDataRef keyData, CFDictionaryRef attributes, CFErrorRef *error);
extern CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error);
extern CFDictionaryRef SecKeyCopyAttributes(SecKeyRef key);
extern CFDataRef SecCertificateCopyData(SecCertificateRef certificate);
extern SecCertificateRef SecCertificateCreateWithData(CFAllocatorRef allocator, CFDataRef data);

static char *path_from_ref(CFTypeRef v) {
    if (!v) return NULL;
    if (CFGetTypeID(v) == SecKeychainGetTypeID()) {
        const char *p = ((struct __SecKeychain *)v)->path;
        if (!p) return NULL;
        char *r = malloc(strlen(p) + 1);
        if (r) strcpy(r, p);
        return r;
    }
    if (CFGetTypeID(v) == CFArrayGetTypeID()) {
        if (CFArrayGetCount((CFArrayRef)v) == 0) return NULL;
        return path_from_ref(CFArrayGetValueAtIndex((CFArrayRef)v, 0));
    }
    if (CFGetTypeID(v) == CFStringGetTypeID()) {
        char buf[1024];
        if (!CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8)) return NULL;
        char *r = malloc(strlen(buf) + 1);
        if (r) strcpy(r, buf);
        return r;
    }
    return NULL;
}
static CFMutableArrayRef paths_from_dict(CFDictionaryRef dict) {
    CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    CFTypeRef sl = dict ? CFDictionaryGetValue(dict, kSecMatchSearchList) : NULL;
    if (sl && CFGetTypeID(sl) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)sl) > 0) {
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)sl); i++) {
            char *p = path_from_ref(CFArrayGetValueAtIndex((CFArrayRef)sl, i));
            if (p) {
                CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8);
                if (s) { CFArrayAppendValue(out, s); CFRelease(s); }
                free(p);
            }
        }
        if (CFArrayGetCount(out) > 0) return out;
    }
    CFTypeRef uk = dict ? CFDictionaryGetValue(dict, kSecUseKeychain) : NULL;
    if (uk && CFGetTypeID(uk) == CFArrayGetTypeID()) {
        for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)uk); i++) {
            char *p = path_from_ref(CFArrayGetValueAtIndex((CFArrayRef)uk, i));
            if (p) {
                CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8);
                if (s) { CFArrayAppendValue(out, s); CFRelease(s); }
                free(p);
            }
        }
    } else {
        char *p = path_from_ref(uk);
        if (p) {
            CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8);
            if (s) { CFArrayAppendValue(out, s); CFRelease(s); }
            free(p);
        }
    }
    if (CFArrayGetCount(out) == 0) {
        char *p = default_keychain_path();
        if (p) {
            CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, p, kCFStringEncodingUTF8);
            if (s) { CFArrayAppendValue(out, s); CFRelease(s); }
            free(p);
        }
    }
    return out;
}
static char *path_at(CFArrayRef paths, CFIndex i) {
    CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(paths, i);
    char buf[1024];
    if (!CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) return NULL;
    char *r = malloc(strlen(buf) + 1);
    if (r) strcpy(r, buf);
    return r;
}
static CFMutableArrayRef load_all(CFArrayRef paths) {
    CFMutableArrayRef all = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < (paths ? CFArrayGetCount(paths) : 0); i++) {
        char *p = path_at(paths, i);
        if (!p) continue;
        CFArrayRef items = load_store(p);
        free(p);
        for (CFIndex j = 0; items && j < CFArrayGetCount(items); j++) CFArrayAppendValue(all, CFArrayGetValueAtIndex(items, j));
        if (items) CFRelease(items);
    }
    return all;
}
static CFTypeRef ref_for_item(CFDictionaryRef item);

static CFTypeRef ref_for_item(CFDictionaryRef item) {
    CFTypeRef cls = CFDictionaryGetValue(item, kSecClass);
    CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
    if (dv && CFGetTypeID(dv) == CFDataGetTypeID()) {
        if (cls && cf_equal(cls, kSecClassKey)) {
            SecKeyRef k = SecKeyCreateWithData((CFDataRef)dv, item, NULL);
            if (k) return (CFTypeRef)k;
        } else if (cls && cf_equal(cls, kSecClassCertificate)) {
            SecCertificateRef c = SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)dv);
            if (c) return (CFTypeRef)c;
        }
    }
    return (CFTypeRef)item_new_from_dict(item);
}
static CFTypeRef make_return_value(CFDictionaryRef item, bool wantData, bool wantAttrs, bool wantRef) {
    if (wantAttrs) {
        CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, item);
        CFDictionaryRemoveValue(d, kSecValueData);
        CFDictionaryRemoveValue(d, kSecValueRef);
        if (wantData) {
            CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
            if (dv) CFDictionarySetValue(d, kSecValueData, dv);
        }
        return d;
    }
    if (wantRef && wantData) {
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFTypeRef it = ref_for_item(item);
        if (it) { CFDictionarySetValue(d, kSecValueRef, it); CFRelease(it); }
        CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
        if (dv) CFDictionarySetValue(d, kSecValueData, dv);
        return d;
    }
    if (wantRef) return ref_for_item(item);
    if (wantData) {
        CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
        if (dv) return (CFTypeRef)CFRetain(dv);
        return CFDataCreate(kCFAllocatorDefault, NULL, 0);
    }
    return ref_for_item(item);
}

static OSStatus store_add(const char *path, CFMutableDictionaryRef stored, SecKeychainItemRef *outRef) {
    CFMutableArrayRef items = load_store(path);
    CFIndex cnt = CFDictionaryGetCount(stored);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(stored, ks, vs);
    bool dup = false;
    for (CFIndex i = 0; items && i < CFArrayGetCount(items) && !dup; i++) {
        CFDictionaryRef ex = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        CFTypeRef cls = CFDictionaryGetValue(stored, kSecClass);
        if (!cf_equal(CFDictionaryGetValue(ex, kSecClass), cls)) continue;
        CFStringRef prim[8];
        int nprim = 0;
        if (cls && cf_equal(cls, kSecClassGenericPassword)) {
            prim[nprim++] = kSecAttrService; prim[nprim++] = kSecAttrAccount; prim[nprim++] = kSecAttrAccessGroup;
        } else if (cls && cf_equal(cls, kSecClassInternetPassword)) {
            prim[nprim++] = kSecAttrServer; prim[nprim++] = kSecAttrAccount; prim[nprim++] = kSecAttrPath;
            prim[nprim++] = kSecAttrProtocol; prim[nprim++] = kSecAttrPort; prim[nprim++] = kSecAttrSecurityDomain;
            prim[nprim++] = kSecAttrAuthenticationType; prim[nprim++] = kSecAttrAccessGroup;
        } else if (cls && cf_equal(cls, kSecClassKey)) {
            prim[nprim++] = kSecAttrApplicationTag; prim[nprim++] = kSecAttrAccessGroup;
        } else if (cls && cf_equal(cls, kSecClassCertificate)) {
            CFTypeRef sd = CFDictionaryGetValue(stored, kSecValueData);
            CFTypeRef ed = CFDictionaryGetValue(ex, kSecValueData);
            if (sd && ed && cf_equal(sd, ed)) { dup = true; break; }
            prim[nprim++] = kSecAttrSubject; prim[nprim++] = kSecAttrIssuer; prim[nprim++] = kSecAttrSerialNumber;
        }
        int compared = 0;
        dup = true;
        if (nprim > 0) {
            for (int j = 0; j < nprim; j++) {
                CFTypeRef sv = CFDictionaryGetValue(stored, prim[j]);
                if (!sv) continue;
                compared++;
                CFTypeRef ev = CFDictionaryGetValue(ex, prim[j]);
                if (!ev || !cf_equal(ev, sv)) { dup = false; break; }
            }
            if (compared == 0) dup = false;
        } else {
            dup = true;
            for (CFIndex j = 0; j < cnt; j++) {
                CFStringRef k = (CFStringRef)ks[j];
                if (CFGetTypeID(k) != CFStringGetTypeID()) continue;
                if (cf_equal(k, kSecValueData) || cf_equal(k, kSecValueRef) || cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate) || cf_equal(k, kSecClass)) continue;
                CFTypeRef ev = CFDictionaryGetValue(ex, k);
                if (!ev || !cf_equal(ev, vs[j])) { dup = false; break; }
            }
        }
    }
    free(ks); free(vs);
    if (dup) { CFRelease(items); return ERR_DUPLICATE; }
    CFArrayAppendValue(items, stored);
    int rc = save_store(path, items);
    if (outRef) *outRef = item_new_from_dict(stored);
    CFRelease(items);
    return rc == 0 ? 0 : -36;
}

OSStatus SecItemAdd(CFDictionaryRef attributes, CFTypeRef *result) {
    if (result) *result = NULL;
    if (!is_dict(attributes)) return ERR_PARAM;
    CFTypeRef cls = CFDictionaryGetValue(attributes, kSecClass);
    if (!cls || CFGetTypeID(cls) != CFStringGetTypeID() || !known_class((CFStringRef)cls)) return ERR_PARAM;
    CFMutableDictionaryRef stored = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFIndex cnt = CFDictionaryGetCount(attributes);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(attributes, ks, vs);
    CFDataRef converted = NULL;
    CFTypeRef vref = CFDictionaryGetValue(attributes, kSecValueRef);
    if (vref && CFGetTypeID(vref) == SecKeyGetTypeID()) {
        converted = SecKeyCopyExternalRepresentation((SecKeyRef)vref, NULL);
        CFDictionaryRef ka = SecKeyCopyAttributes((SecKeyRef)vref);
        if (ka) {
            CFTypeRef kt = CFDictionaryGetValue(ka, kSecAttrKeyType);
            CFTypeRef kc = CFDictionaryGetValue(ka, kSecAttrKeyClass);
            if (kt && !CFDictionaryGetValue(attributes, kSecAttrKeyType)) CFDictionarySetValue(stored, kSecAttrKeyType, kt);
            if (kc && !CFDictionaryGetValue(attributes, kSecAttrKeyClass)) CFDictionarySetValue(stored, kSecAttrKeyClass, kc);
            CFRelease(ka);
        }
    } else if (vref && CFGetTypeID(vref) == SecCertificateGetTypeID()) {
        converted = SecCertificateCopyData((SecCertificateRef)vref);
    }
    for (CFIndex i = 0; i < cnt; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) continue;
        if (is_return_key(k) || is_match_opt_key(k)) continue;
        if (cf_equal(k, kSecValueRef)) continue;
        if (cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate)) continue;
        CFDictionarySetValue(stored, k, vs[i]);
    }
    free(ks); free(vs);
    if (converted) {
        CFDictionarySetValue(stored, kSecValueData, converted);
        CFRelease(converted);
    }
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) {
        CFDictionarySetValue(stored, kSecAttrCreationDate, now);
        CFDictionarySetValue(stored, kSecAttrModificationDate, now);
        CFRelease(now);
    }
    if (!CFDictionaryGetValue(stored, kSecAttrLabel)) {
        CFTypeRef lbl = NULL;
        if (cf_equal(cls, kSecClassInternetPassword)) lbl = CFDictionaryGetValue(stored, kSecAttrServer);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrService);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrAccount);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrApplicationTag);
        if (lbl && CFGetTypeID(lbl) == CFStringGetTypeID()) CFDictionarySetValue(stored, kSecAttrLabel, lbl);
    }
    CFMutableArrayRef paths = paths_from_dict(attributes);
    char *path = path_at(paths, 0);
    CFRelease(paths);
    OSStatus st = store_add(path, stored, NULL);
    free(path);
    if (st == 0 && result) {
        bool wantData = bool_value(CFDictionaryGetValue(attributes, kSecReturnData));
        bool wantAttrs = bool_value(CFDictionaryGetValue(attributes, kSecReturnAttributes));
        bool wantRef = bool_value(CFDictionaryGetValue(attributes, kSecReturnRef)) || bool_value(CFDictionaryGetValue(attributes, kSecReturnPersistentRef));
        if (wantData || wantAttrs || wantRef) *result = make_return_value(stored, wantData, wantAttrs, wantRef);
        else *result = ref_for_item(stored);
    }
    CFRelease(stored);
    return st;
}

OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result) {
    if (!result) return ERR_PARAM;
    *result = NULL;
    if (!is_dict(query) || !query_has_class(query)) return ERR_PARAM;
    bool wantData = bool_value(CFDictionaryGetValue(query, kSecReturnData));
    bool wantAttrs = bool_value(CFDictionaryGetValue(query, kSecReturnAttributes));
    bool wantRef = bool_value(CFDictionaryGetValue(query, kSecReturnRef)) || bool_value(CFDictionaryGetValue(query, kSecReturnPersistentRef));
    bool limitAll = false;
    CFTypeRef limv = CFDictionaryGetValue(query, kSecMatchLimit);
    if (limv && CFGetTypeID(limv) == CFStringGetTypeID() && cf_equal(limv, kSecMatchLimitAll)) limitAll = true;
    CFMutableArrayRef paths = paths_from_dict(query);
    CFMutableArrayRef items = load_all(paths);
    CFRelease(paths);
    CFMutableArrayRef arr = NULL;
    if (limitAll) arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    OSStatus st = ERR_NOT_FOUND;
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        if (!item_matches(item, query)) continue;
        CFTypeRef rv = make_return_value(item, wantData, wantAttrs, wantRef);
        if (!rv) continue;
        if (limitAll) {
            CFArrayAppendValue(arr, rv);
            CFRelease(rv);
            st = 0;
        } else {
            *result = rv;
            st = 0;
            break;
        }
    }
    CFRelease(items);
    if (limitAll) {
        if (st == 0) *result = (CFTypeRef)arr;
        else CFRelease(arr);
    }
    return st;
}

OSStatus SecItemUpdate(CFDictionaryRef query, CFDictionaryRef attributesToUpdate) {
    if (!is_dict(query) || !is_dict(attributesToUpdate) || !query_has_class(query)) return ERR_PARAM;
    CFIndex cnt = CFDictionaryGetCount(attributesToUpdate);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(attributesToUpdate, ks, vs);
    CFMutableArrayRef paths = paths_from_dict(query);
    bool any = false;
    int rc = 0;
    for (CFIndex pi = 0; pi < CFArrayGetCount(paths); pi++) {
        char *path = path_at(paths, pi);
        if (!path) continue;
        CFMutableArrayRef items = load_store(path);
        bool storeAny = false;
        for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
            CFMutableDictionaryRef item = (CFMutableDictionaryRef)CFArrayGetValueAtIndex(items, i);
            if (!item_matches(item, query)) continue;
            storeAny = true;
            any = true;
            for (CFIndex j = 0; j < cnt; j++) {
                CFStringRef k = (CFStringRef)ks[j];
                if (CFGetTypeID(k) != CFStringGetTypeID()) continue;
                if (cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate)) continue;
                CFDictionarySetValue(item, k, vs[j]);
            }
            CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
            if (now) { CFDictionarySetValue(item, kSecAttrModificationDate, now); CFRelease(now); }
        }
        if (storeAny && save_store(path, items)) rc = -36;
        CFRelease(items);
        free(path);
    }
    CFRelease(paths);
    free(ks); free(vs);
    if (!any) return ERR_NOT_FOUND;
    return rc == 0 ? 0 : -36;
}

OSStatus SecItemDelete(CFDictionaryRef query) {
    if (!is_dict(query) || !query_has_class(query)) return ERR_PARAM;
    CFMutableArrayRef paths = paths_from_dict(query);
    bool any = false;
    int rc = 0;
    for (CFIndex pi = 0; pi < CFArrayGetCount(paths); pi++) {
        char *path = path_at(paths, pi);
        if (!path) continue;
        CFMutableArrayRef items = load_store(path);
        bool storeAny = false;
        for (CFIndex i = (CFIndex)CFArrayGetCount(items) - 1; i >= 0; i--) {
            CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
            if (item_matches(item, query)) {
                CFArrayRemoveValueAtIndex(items, i);
                storeAny = true;
                any = true;
            }
        }
        if (storeAny && save_store(path, items)) rc = -36;
        CFRelease(items);
        free(path);
    }
    CFRelease(paths);
    if (!any) return ERR_NOT_FOUND;
    return rc == 0 ? 0 : -36;
}

OSStatus SecItemImport(CFDataRef data, CFStringRef fileNameOrExtension, uint32_t *inputFormat, uint32_t *itemType, uint32_t flags, const void *keyParams, void *importKeychain, CFArrayRef *outItems) {
    (void)fileNameOrExtension; (void)itemType; (void)flags; (void)importKeychain;
    if (outItems) *outItems = NULL;
    if (!data) return ERR_PARAM;
    uint32_t fmt = inputFormat ? *inputFormat : 0;
    if (fmt == 0) return ERR_UNKNOWN_FORMAT;
    if (fmt != 12) return ERR_UNSUPPORTED_FORMAT;
    if (!keyParams) return ERR_PASSPHRASE_REQUIRED;
    sec_unimpl_once("SecItemImport PKCS12 decrypt");
    return ERR_UNIMPL;
}

OSStatus SecItemExport(CFTypeRef query, CFDataRef *data, uint32_t a3, void *a4) {
    (void)query; (void)a3; (void)a4;
    if (data) *data = NULL;
    sec_unimpl_once("SecItemExport");
    return ERR_UNIMPL;
}

SecIdentityRef SecIdentityCopyPreferred(CFStringRef name, CFArrayRef keyUsage, CFArrayRef validIssuers) {
    (void)name; (void)keyUsage; (void)validIssuers;
    return NULL;
}

SecTaskRef SecTaskCreateFromSelf(CFAllocatorRef allocator) {
    (void)allocator;
    ensure_types();
    SecTaskRef t = (SecTaskRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, taskTypeID, sizeof(struct __SecTask) - sizeof(SecRuntimeBase), NULL);
    if (t) t->magic = TASK_MAGIC;
    return t;
}

CFTypeRef SecTaskCopyValueForEntitlement(SecTaskRef task, CFStringRef entitlement, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!task || !entitlement || ((struct __SecTask *)task)->magic != TASK_MAGIC) {
        if (error) *error = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainOSStatus, ERR_PARAM, NULL);
        return NULL;
    }
    return NULL;
}

static SecKeychainRef kc_new(const char *path) {
    ensure_types();
    SecKeychainRef kc = (SecKeychainRef)_CFRuntimeCreateInstance(kCFAllocatorDefault, kcTypeID, sizeof(struct __SecKeychain) - sizeof(SecRuntimeBase), NULL);
    if (!kc) return NULL;
    kc->magic = KC_MAGIC;
    kc->path = malloc(strlen(path) + 1);
    if (kc->path) strcpy(kc->path, path);
    kc->locked = false;
    return kc;
}
static bool is_kc(CFTypeRef o) {
    if (!o) return false;
    if (((struct __SecKeychain *)o)->magic == KC_MAGIC) return true;
    return CFGetTypeID(o) == SecKeychainGetTypeID();
}
static const char *kc_path(SecKeychainRef kc, char *buf, size_t bufsz) {
    if (kc && is_kc(kc) && ((struct __SecKeychain *)kc)->path) return ((struct __SecKeychain *)kc)->path;
    char *p = default_keychain_path();
    snprintf(buf, bufsz, "%s", p ? p : "");
    free(p);
    return buf;
}

OSStatus SecKeychainOpen(const char *pathName, SecKeychainRef *keychain) {
    if (!keychain) return ERR_PARAM;
    char *path = NULL;
    if (pathName) path = malloc(strlen(pathName) + 1);
    if (path) strcpy(path, pathName);
    else path = default_keychain_path();
    if (!path) return ERR_PARAM;
    struct stat stb;
    if (stat(path, &stb) != 0) {
        mkdir_parent(path);
        CFMutableArrayRef empty = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        save_store(path, empty);
        CFRelease(empty);
    }
    *keychain = kc_new(path);
    free(path);
    return *keychain ? 0 : -36;
}

OSStatus SecKeychainCreate(const char *pathName, uint32_t passwordLength, const void *password, bool promptUser, void *initialAccess, SecKeychainRef *keychain) {
    (void)passwordLength; (void)password; (void)promptUser; (void)initialAccess;
    if (!keychain) return ERR_PARAM;
    char *path = NULL;
    if (pathName) path = malloc(strlen(pathName) + 1);
    if (path) strcpy(path, pathName);
    else path = default_keychain_path();
    if (!path) return ERR_PARAM;
    struct stat stb;
    if (stat(path, &stb) == 0) {
        free(path);
        return ERR_DUPLICATE_KEYCHAIN;
    }
    mkdir_parent(path);
    CFMutableArrayRef empty = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    int rc = save_store(path, empty);
    CFRelease(empty);
    if (rc) { free(path); return -36; }
    *keychain = kc_new(path);
    free(path);
    return *keychain ? 0 : -36;
}

OSStatus SecKeychainGetStatus(SecKeychainRef keychain, SecKeychainStatus *status) {
    if (!is_kc(keychain) || !status) return ERR_PARAM;
    *status = ((struct __SecKeychain *)keychain)->locked ? 0 : 1;
    return 0;
}
OSStatus SecKeychainLock(SecKeychainRef keychain) {
    if (!is_kc(keychain)) return ERR_PARAM;
    ((struct __SecKeychain *)keychain)->locked = true;
    return 0;
}
OSStatus SecKeychainUnlock(SecKeychainRef keychain, uint32_t passwordLength, const void *password, bool usePassword) {
    (void)passwordLength; (void)password; (void)usePassword;
    if (!is_kc(keychain)) return ERR_PARAM;
    ((struct __SecKeychain *)keychain)->locked = false;
    return 0;
}
OSStatus SecKeychainSetUserInteractionAllowed(bool state) {
    uiAllowed = state;
    return 0;
}
OSStatus SecKeychainClose(SecKeychainRef keychain) {
    (void)keychain;
    return 0;
}

static CFStringRef cfstr_from_bytes(const char *p, uint32_t len) {
    char *tmp = malloc(len + 1);
    if (!tmp) return NULL;
    if (len) memcpy(tmp, p, len);
    tmp[len] = 0;
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, tmp, kCFStringEncodingUTF8);
    free(tmp);
    return s;
}
static bool keychain_item_matches_legacy(CFDictionaryRef item, CFStringRef cls, CFStringRef *keys, CFTypeRef *vals, int nkeys) {
    CFTypeRef c = CFDictionaryGetValue(item, kSecClass);
    if (!c || !cf_equal(c, cls)) return false;
    for (int i = 0; i < nkeys; i++) {
        if (!keys[i]) continue;
        CFTypeRef iv = CFDictionaryGetValue(item, keys[i]);
        if (!iv || !cf_equal(iv, vals[i])) return false;
    }
    return true;
}
static OSStatus legacy_find(SecKeychainRef kc, CFStringRef cls, CFStringRef *keys, CFTypeRef *vals, int nkeys, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef) {
    char buf[1024];
    const char *path = kc_path(kc, buf, sizeof buf);
    char *pathcopy = malloc(strlen(path) + 1);
    strcpy(pathcopy, path);
    CFMutableArrayRef items = load_store(pathcopy);
    free(pathcopy);
    OSStatus st = ERR_NOT_FOUND;
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        if (!keychain_item_matches_legacy(item, cls, keys, vals, nkeys)) continue;
        CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
        if (passwordData) {
            CFIndex dl = dv ? CFDataGetLength(dv) : 0;
            uint8_t *copy = malloc(dl ? (size_t)dl : 1);
            if (dl) memcpy(copy, CFDataGetBytePtr(dv), (size_t)dl);
            *passwordData = copy;
            if (passwordLength) *passwordLength = (uint32_t)dl;
        } else if (passwordLength) {
            *passwordLength = 0;
        }
        if (itemRef) *itemRef = item_new_from_dict(item);
        st = 0;
        break;
    }
    CFRelease(items);
    return st;
}
static OSStatus legacy_add(SecKeychainRef kc, CFMutableDictionaryRef stored, SecKeychainItemRef *itemRef) {
    char buf[1024];
    const char *path = kc_path(kc, buf, sizeof buf);
    char *pathcopy = malloc(strlen(path) + 1);
    strcpy(pathcopy, path);
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) {
        CFDictionarySetValue(stored, kSecAttrCreationDate, now);
        CFDictionarySetValue(stored, kSecAttrModificationDate, now);
        CFRelease(now);
    }
    if (!CFDictionaryGetValue(stored, kSecAttrLabel)) {
        CFTypeRef lbl = CFDictionaryGetValue(stored, kSecAttrServer);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrService);
        if (!lbl) lbl = CFDictionaryGetValue(stored, kSecAttrAccount);
        if (lbl) CFDictionarySetValue(stored, kSecAttrLabel, lbl);
    }
    SecKeychainItemRef ref = NULL;
    OSStatus st = store_add(pathcopy, stored, itemRef ? &ref : NULL);
    free(pathcopy);
    if (st == 0 && itemRef) *itemRef = ref;
    else if (ref) CFRelease(ref);
    return st;
}

OSStatus SecKeychainFindGenericPassword(SecKeychainRef keychain, uint32_t serviceNameLength, const char *serviceName, uint32_t accountNameLength, const char *accountName, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef) {
    CFStringRef keys[2] = {kSecAttrService, kSecAttrAccount};
    CFStringRef sv = serviceName ? cfstr_from_bytes(serviceName, serviceNameLength) : NULL;
    CFStringRef ac = accountName ? cfstr_from_bytes(accountName, accountNameLength) : NULL;
    CFTypeRef vals[2] = {(CFTypeRef)sv, (CFTypeRef)ac};
    int nk = 0;
    if (sv) nk = 1;
    if (sv && ac) nk = 2;
    else if (ac && !sv) { keys[0] = kSecAttrAccount; vals[0] = (CFTypeRef)ac; nk = 1; }
    OSStatus st = legacy_find(keychain, kSecClassGenericPassword, keys, vals, nk, passwordLength, passwordData, itemRef);
    if (sv) CFRelease(sv);
    if (ac) CFRelease(ac);
    return st;
}
OSStatus SecKeychainAddGenericPassword(SecKeychainRef keychain, uint32_t serviceNameLength, const char *serviceName, uint32_t accountNameLength, const char *accountName, uint32_t passwordLength, const void *passwordData, SecKeychainItemRef *itemRef) {
    if (!serviceName || !accountName) return ERR_PARAM;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kSecClass, kSecClassGenericPassword);
    CFStringRef sv = cfstr_from_bytes(serviceName, serviceNameLength);
    CFStringRef ac = cfstr_from_bytes(accountName, accountNameLength);
    if (sv) CFDictionarySetValue(d, kSecAttrService, sv);
    if (ac) CFDictionarySetValue(d, kSecAttrAccount, ac);
    if (sv) CFRelease(sv);
    if (ac) CFRelease(ac);
    if (passwordData) {
        CFDataRef dd = CFDataCreate(kCFAllocatorDefault, passwordData, passwordLength);
        CFDictionarySetValue(d, kSecValueData, dd);
        CFRelease(dd);
    }
    OSStatus st = legacy_add(keychain, d, itemRef);
    CFRelease(d);
    return st;
}
static CFStringRef fourcc_string(uint32_t v) {
    char tmp[5];
    tmp[0] = (char)(v >> 24); tmp[1] = (char)(v >> 16); tmp[2] = (char)(v >> 8); tmp[3] = (char)v; tmp[4] = 0;
    return CFStringCreateWithCString(kCFAllocatorDefault, tmp, kCFStringEncodingUTF8);
}
OSStatus SecKeychainFindInternetPassword(SecKeychainRef keychain, uint32_t serverNameLength, const char *serverName, uint32_t securityDomainLength, const char *securityDomain, uint32_t accountNameLength, const char *accountName, uint32_t pathLength, const char *path, uint16_t port, uint32_t protocol, uint32_t authenticationType, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef) {
    CFStringRef keys[6];
    CFTypeRef vals[6];
    CFStringRef owned[6] = {NULL, NULL, NULL, NULL, NULL, NULL};
    int nk = 0;
    if (serverName && serverNameLength) { owned[nk] = cfstr_from_bytes(serverName, serverNameLength); keys[nk] = kSecAttrServer; vals[nk] = owned[nk]; nk++; }
    if (securityDomain && securityDomainLength) { owned[nk] = cfstr_from_bytes(securityDomain, securityDomainLength); keys[nk] = kSecAttrSecurityDomain; vals[nk] = owned[nk]; nk++; }
    if (accountName && accountNameLength) { owned[nk] = cfstr_from_bytes(accountName, accountNameLength); keys[nk] = kSecAttrAccount; vals[nk] = owned[nk]; nk++; }
    if (path && pathLength) { owned[nk] = cfstr_from_bytes(path, pathLength); keys[nk] = kSecAttrPath; vals[nk] = owned[nk]; nk++; }
    long portv = port;
    CFNumberRef portn = NULL;
    if (port) { portn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &portv); keys[nk] = kSecAttrPort; vals[nk] = portn; nk++; }
    if (protocol) { owned[nk] = fourcc_string(protocol); keys[nk] = kSecAttrProtocol; vals[nk] = owned[nk]; nk++; }
    if (authenticationType) { owned[nk] = fourcc_string(authenticationType); keys[nk] = kSecAttrAuthenticationType; vals[nk] = owned[nk]; nk++; }
    OSStatus st = legacy_find(keychain, kSecClassInternetPassword, keys, vals, nk, passwordLength, passwordData, itemRef);
    for (int i = 0; i < 6; i++) if (owned[i]) CFRelease(owned[i]);
    if (portn) CFRelease(portn);
    return st;
}
OSStatus SecKeychainAddInternetPassword(SecKeychainRef keychain, uint32_t serverNameLength, const char *serverName, uint32_t securityDomainLength, const char *securityDomain, uint32_t accountNameLength, const char *accountName, uint32_t pathLength, const char *path, uint16_t port, uint32_t protocol, uint32_t authenticationType, uint32_t passwordLength, const void *passwordData, SecKeychainItemRef *itemRef) {
    if (!serverName) return ERR_PARAM;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kSecClass, kSecClassInternetPassword);
    CFStringRef sv = cfstr_from_bytes(serverName, serverNameLength);
    if (sv) { CFDictionarySetValue(d, kSecAttrServer, sv); CFRelease(sv); }
    if (securityDomain && securityDomainLength) { CFStringRef s = cfstr_from_bytes(securityDomain, securityDomainLength); CFDictionarySetValue(d, kSecAttrSecurityDomain, s); CFRelease(s); }
    if (accountName && accountNameLength) { CFStringRef s = cfstr_from_bytes(accountName, accountNameLength); CFDictionarySetValue(d, kSecAttrAccount, s); CFRelease(s); }
    if (path && pathLength) { CFStringRef s = cfstr_from_bytes(path, pathLength); CFDictionarySetValue(d, kSecAttrPath, s); CFRelease(s); }
    if (port) { long pv = port; CFNumberRef pn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &pv); CFDictionarySetValue(d, kSecAttrPort, pn); CFRelease(pn); }
    if (protocol) { CFStringRef s = fourcc_string(protocol); CFDictionarySetValue(d, kSecAttrProtocol, s); CFRelease(s); }
    if (authenticationType) { CFStringRef s = fourcc_string(authenticationType); CFDictionarySetValue(d, kSecAttrAuthenticationType, s); CFRelease(s); }
    if (passwordData) {
        CFDataRef dd = CFDataCreate(kCFAllocatorDefault, passwordData, passwordLength);
        CFDictionarySetValue(d, kSecValueData, dd);
        CFRelease(dd);
    }
    OSStatus st = legacy_add(keychain, d, itemRef);
    CFRelease(d);
    return st;
}

OSStatus SecKeychainItemCopyContent(SecKeychainItemRef itemRef, uint32_t *itemClass, SecKeychainAttributeList *attrList, uint32_t *length, void **outData) {
    if (!itemRef || ((struct __SecKeychainItem *)itemRef)->magic != ITEM_MAGIC) return ERR_PARAM;
    struct __SecKeychainItem *it = (struct __SecKeychainItem *)itemRef;
    if (itemClass) {
        CFTypeRef c = CFDictionaryGetValue(it->attrs, kSecClass);
        uint32_t v = 0;
        if (c && CFGetTypeID(c) == CFStringGetTypeID()) {
            char tmp[8] = {0};
            CFStringGetCString(c, tmp, sizeof tmp, kCFStringEncodingUTF8);
            v = ((uint32_t)(uint8_t)tmp[0] << 24) | ((uint32_t)(uint8_t)tmp[1] << 16) | ((uint32_t)(uint8_t)tmp[2] << 8) | (uint8_t)tmp[3];
        }
        *itemClass = v;
    }
    if (attrList && attrList->attr && attrList->count) {
        for (uint32_t i = 0; i < attrList->count; i++) {
            uint32_t tag = attrList->attr[i].tag;
            char tb[5];
            tb[0] = (char)(tag >> 24); tb[1] = (char)(tag >> 16); tb[2] = (char)(tag >> 8); tb[3] = (char)tag; tb[4] = 0;
            CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, tb, kCFStringEncodingUTF8);
            CFTypeRef v = key ? CFDictionaryGetValue(it->attrs, key) : NULL;
            if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
                CFIndex sl = CFStringGetLength(v);
                char *copy = malloc(sl + 1);
                if (copy) CFStringGetCString(v, copy, sl + 1, kCFStringEncodingUTF8);
                attrList->attr[i].data = copy;
                attrList->attr[i].length = (uint32_t)sl;
            } else if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
                CFIndex dl = CFDataGetLength(v);
                uint8_t *copy = malloc(dl ? (size_t)dl : 1);
                if (dl) memcpy(copy, CFDataGetBytePtr(v), (size_t)dl);
                attrList->attr[i].data = copy;
                attrList->attr[i].length = (uint32_t)dl;
            } else {
                attrList->attr[i].data = NULL;
                attrList->attr[i].length = 0;
            }
            if (key) CFRelease(key);
        }
    }
    if (outData) {
        CFTypeRef dv = CFDictionaryGetValue(it->attrs, kSecValueData);
        CFIndex dl = (dv && CFGetTypeID(dv) == CFDataGetTypeID()) ? CFDataGetLength(dv) : 0;
        uint8_t *copy = malloc(dl ? (size_t)dl : 1);
        if (dl) memcpy(copy, CFDataGetBytePtr(dv), (size_t)dl);
        *outData = copy;
        if (length) *length = (uint32_t)dl;
    }
    return 0;
}
OSStatus SecKeychainItemFreeContent(SecKeychainAttributeList *attrList, void *data) {
    if (attrList && attrList->attr) {
        for (uint32_t i = 0; i < attrList->count; i++) free(attrList->attr[i].data);
    }
    free(data);
    return 0;
}
