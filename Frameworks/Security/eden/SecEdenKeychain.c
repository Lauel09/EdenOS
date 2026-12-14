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
#define ERR_NO_SUCH_ATTR -25303
#define EKKEY CFSTR("__eden_keydata")
extern CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error);
extern CFDataRef SecCertificateCopyData(SecCertificateRef certificate);
#define ERR_NO_KEYCHAIN -25294
#define ERR_DUPLICATE_KEYCHAIN -25296
#define ERR_PASSPHRASE_REQUIRED -25260
#define ERR_UNKNOWN_FORMAT -25257
#define ERR_UNSUPPORTED_FORMAT -25256
#define ITEM_MAGIC 0x5ec00021u
#define KC_MAGIC 0x5ec00022u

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

static CFTypeID itemTypeID = 0, kcTypeID = 0;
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
    itemTypeID = _CFRuntimeRegisterClass(&itemClass);
    kcTypeID = _CFRuntimeRegisterClass(&kcClass);
}
static void ensure_types(void) { pthread_once(&typesOnce, register_types); }

CFTypeID SecKeychainItemGetTypeID(void) { ensure_types(); return itemTypeID; }
CFTypeID SecKeychainGetTypeID(void) { ensure_types(); return kcTypeID; }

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
    return cf_equal(k, kSecMatchLimit) || cf_equal(k, kSecMatchItemList) || cf_equal(k, kSecMatchSearchList) || cf_equal(k, kSecUseKeychain) || cf_equal(k, kSecUseDataProtectionKeychain) || cf_equal(k, kSecUseItemList) || cf_equal(k, kSecUseAuthenticationUI) || cf_equal(k, kSecUseAuthenticationUIAllow) || cf_equal(k, kSecUseAuthenticationUIFail) || cf_equal(k, kSecUseAuthenticationUISkip) || cf_equal(k, kSecUseNoAuthenticationUI) || cf_equal(k, kSecUseAuthenticationContext) || cf_equal(k, kSecUseOperationPrompt) || cf_equal(k, kSecMatchPolicy) || cf_equal(k, kSecMatchCaseInsensitive) || cf_equal(k, kSecMatchDiacriticInsensitive) || cf_equal(k, kSecMatchWidthInsensitive) || cf_equal(k, kSecMatchIssuers) || cf_equal(k, kSecMatchValidOnDate) || cf_equal(k, kSecMatchTrustedOnly) || cf_equal(k, kSecMatchEmailAddressIfPresent) || cf_equal(k, kSecMatchHostOrSubdomainOfHost) || cf_equal(k, kSecAttrSynchronizable) || cf_equal(k, CFSTR("u_UserIndependentKeychain"));
}
static bool bool_value(CFTypeRef v) {
    return v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);
}
typedef struct { uint8_t *buf; size_t len, cap; } SerBuf;
static void sb_put(SerBuf *b, const void *p, size_t n) {
    if (b->len + n > b->cap) { size_t nc = (b->len + n) * 2 + 64; b->buf = realloc(b->buf, nc); b->cap = nc; }
    if (n) memcpy(b->buf + b->len, p, n);
    b->len += n;
}
static void sb_u32(SerBuf *b, uint32_t v) { sb_put(b, &v, 4); }
static void sb_u64(SerBuf *b, uint64_t v) { sb_put(b, &v, 8); }
static void sb_value(SerBuf *b, CFTypeRef v) {
    char tag = '?';
    uint8_t numbuf[8];
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
        CFIndex sl = CFStringGetLength(v);
        char *tmp = malloc((size_t)sl * 4 + 4);
        CFIndex bl = 0;
        if (tmp) { CFStringGetCString(v, tmp, (CFIndex)sl * 4 + 1, kCFStringEncodingUTF8); bl = (CFIndex)strlen(tmp); }
        tag = 's'; sb_put(b, &tag, 1); sb_u64(b, (uint64_t)bl); if (bl) sb_put(b, tmp, (size_t)bl);
        free(tmp); return;
    } else if (v && CFGetTypeID(v) == CFDataGetTypeID()) {
        tag = 'd'; sb_put(b, &tag, 1); sb_u64(b, (uint64_t)CFDataGetLength(v)); sb_put(b, CFDataGetBytePtr(v), (size_t)CFDataGetLength(v)); return;
    } else if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
        long long x = 0; CFNumberGetValue(v, kCFNumberLongLongType, &x); memcpy(numbuf, &x, 8); tag = 'n';
    } else if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) {
        numbuf[0] = CFBooleanGetValue(v) ? 1 : 0; tag = 'b';
    } else if (v && CFGetTypeID(v) == CFDateGetTypeID()) {
        double dv = CFDateGetAbsoluteTime(v); memcpy(numbuf, &dv, 8); tag = 't';
    } else { sb_put(b, &tag, 1); sb_u64(b, 0); return; }
    sb_put(b, &tag, 1);
    uint64_t vl = (tag == 'b') ? 1 : 8;
    sb_u64(b, vl); sb_put(b, numbuf, (size_t)vl);
}
static int key_cmp(const void *a, const void *b) {
    CFStringRef sa = *(CFStringRef const *)a, sb = *(CFStringRef const *)b;
    if (CFGetTypeID(sa) != CFStringGetTypeID() || CFGetTypeID(sb) != CFStringGetTypeID()) return 0;
    CFComparisonResult r = CFStringCompare(sa, sb, 0);
    return r == kCFCompareLessThan ? -1 : r == kCFCompareGreaterThan ? 1 : 0;
}
static CFDataRef persistent_for(CFDictionaryRef item) {
    SerBuf b = {0, 0, 0};
    CFIndex cnt = CFDictionaryGetCount(item);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(item, ks, vs);
    qsort(ks, (size_t)cnt, sizeof(void *), key_cmp);
    sb_u32(&b, (uint32_t)cnt);
    for (CFIndex i = 0; i < cnt; i++) {
        char kb[128]; CFIndex klen = 0;
        if (CFGetTypeID(ks[i]) == CFStringGetTypeID()) {
            klen = CFStringGetLength(ks[i]);
            if (klen >= (CFIndex)sizeof kb) klen = sizeof kb - 1;
            CFStringGetCString(ks[i], kb, (CFIndex)klen + 1, kCFStringEncodingUTF8);
        }
        const void *vv = vs[i];
        for (CFIndex j = 0; j < cnt; j++) if (ks[j] == ks[i]) { vv = vs[j]; break; }
        sb_u32(&b, (uint32_t)klen); sb_put(&b, kb, (size_t)klen); sb_value(&b, (CFTypeRef)vv);
    }
    free(ks); free(vs);
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, b.buf, (CFIndex)b.len);
    free(b.buf);
    return d;
}
extern OSStatus SecIdentityCopyCertificate(SecIdentityRef identityRef, SecCertificateRef *certificateRef);
extern OSStatus SecIdentityCopyPrivateKey(SecIdentityRef identityRef, SecKeyRef *privateKeyRef);
static bool data_eq(CFTypeRef a, CFTypeRef b) { return a && b && CFGetTypeID(a) == CFDataGetTypeID() && CFGetTypeID(b) == CFDataGetTypeID() && cf_equal(a, b); }
static bool elem_matches_item(CFDictionaryRef item, CFTypeRef el) {
    if (!el) return false;
    CFTypeID t = CFGetTypeID(el);
    if (t == CFDataGetTypeID()) {
        CFDataRef pr = persistent_for(item);
        bool eq = pr && cf_equal(pr, el);
        if (pr) CFRelease(pr);
        return eq;
    }
    if (t == SecKeychainItemGetTypeID()) {
        struct __SecKeychainItem *it = (struct __SecKeychainItem *)el;
        if (((struct __SecKeychainItem *)el)->magic != ITEM_MAGIC || !it->attrs) return false;
        if (CFDictionaryGetCount(it->attrs) != CFDictionaryGetCount(item)) return false;
        CFIndex cnt = CFDictionaryGetCount(it->attrs);
        const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
        const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
        CFDictionaryGetKeysAndValues(it->attrs, ks, vs);
        bool ok = true;
        for (CFIndex i = 0; i < cnt && ok; i++) {
            CFTypeRef iv = CFDictionaryGetValue(item, (CFStringRef)ks[i]);
            if (!iv || !cf_equal(iv, vs[i])) ok = false;
        }
        free(ks); free(vs);
        return ok;
    }
    if (t == SecKeyGetTypeID()) {
        CFDataRef ext = SecKeyCopyExternalRepresentation((SecKeyRef)el, NULL);
        bool eq = data_eq(ext, CFDictionaryGetValue(item, kSecValueData)) ||
                  data_eq(ext, CFDictionaryGetValue(item, EKKEY));
        if (ext) CFRelease(ext);
        return eq;
    }
    if (t == SecCertificateGetTypeID()) {
        CFDataRef d = SecCertificateCopyData((SecCertificateRef)el);
        bool eq = data_eq(d, CFDictionaryGetValue(item, kSecValueData));
        if (d) CFRelease(d);
        return eq;
    }
    if (t == SecIdentityGetTypeID()) {
        SecCertificateRef cert = NULL; SecKeyRef key = NULL;
        SecIdentityCopyCertificate((SecIdentityRef)el, &cert);
        SecIdentityCopyPrivateKey((SecIdentityRef)el, &key);
        CFDataRef cd = cert ? SecCertificateCopyData(cert) : NULL;
        CFDataRef kd = key ? SecKeyCopyExternalRepresentation(key, NULL) : NULL;
        bool eq = data_eq(cd, CFDictionaryGetValue(item, kSecValueData)) &&
                  (!kd || data_eq(kd, CFDictionaryGetValue(item, EKKEY)));
        if (cd) CFRelease(cd);
        if (kd) CFRelease(kd);
        if (cert) CFRelease(cert);
        if (key) CFRelease(key);
        return eq;
    }
    return false;
}
static bool bytes_find(const uint8_t *h, CFIndex hn, const uint8_t *n, CFIndex nn, bool ci) {
    if (nn == 0) return true;
    if (nn > hn) return false;
    for (CFIndex i = 0; i + nn <= hn; i++) {
        bool eq = true;
        for (CFIndex j = 0; j < nn; j++) {
            uint8_t a = h[i + j], b = n[j];
            if (ci) { if (a >= 'A' && a <= 'Z') a += 32; if (b >= 'A' && b <= 'Z') b += 32; }
            if (a != b) { eq = false; break; }
        }
        if (eq) return true;
    }
    return false;
}
static bool subject_match(CFDictionaryRef item, CFTypeRef qv, int mode, bool ci) {
    CFTypeRef subjv = CFDictionaryGetValue(item, kSecAttrSubject);
    CFTypeRef lbl = CFDictionaryGetValue(item, kSecAttrLabel);
    const uint8_t *subj = NULL; CFIndex slen = 0;
    if (subjv && CFGetTypeID(subjv) == CFDataGetTypeID()) { subj = CFDataGetBytePtr(subjv); slen = CFDataGetLength(subjv); }
    CFTypeRef arr[1];
    const CFTypeRef *elems = arr; CFIndex ne = 1;
    if (qv && CFGetTypeID(qv) == CFArrayGetTypeID()) { elems = NULL; ne = CFArrayGetCount(qv); }
    else arr[0] = qv;
    for (CFIndex i = 0; i < ne; i++) {
        CFTypeRef e = elems ? elems[i] : CFArrayGetValueAtIndex(qv, i);
        char tmp[256]; const uint8_t *nb = NULL; CFIndex nl = 0;
        if (e && CFGetTypeID(e) == CFStringGetTypeID()) {
            if (!CFStringGetCString(e, tmp, sizeof tmp, kCFStringEncodingUTF8)) continue;
            nb = (const uint8_t *)tmp; nl = (CFIndex)strlen(tmp);
        } else if (e && CFGetTypeID(e) == CFDataGetTypeID()) { nb = CFDataGetBytePtr(e); nl = CFDataGetLength(e); }
        else continue;
        if (mode == 3) {
            if (slen == nl && (nl == 0 || memcmp(subj, nb, (size_t)nl) == 0)) return true;
            if (lbl && CFGetTypeID(lbl) == CFStringGetTypeID()) {
                char lb[256];
                if (CFStringGetCString(lbl, lb, sizeof lb, kCFStringEncodingUTF8) && strcmp(lb, (const char *)nb) == 0) return true;
            }
            continue;
        }
        if (!subj) continue;
        if (mode == 0 && bytes_find(subj, slen, nb, nl, ci)) return true;
        if (mode == 1 && nl <= slen && bytes_find(subj, nl, nb, nl, ci) && (nl == 0 || memcmp(ci ? subj : subj, nb, 0) == 0 || true)) {
            size_t at = 0; bool found = false;
            for (CFIndex k = 0; k + nl <= slen; k++) {
                bool eq = true;
                for (CFIndex j = 0; j < nl; j++) { uint8_t a = subj[k + j], b2 = nb[j]; if (ci) { if (a >= 'A' && a <= 'Z') a += 32; if (b2 >= 'A' && b2 <= 'Z') b2 += 32; } if (a != b2) { eq = false; break; } }
                if (eq) { at = (size_t)k; found = true; break; }
            }
            if (found && at == 0) return true;
        }
        if (mode == 2 && bytes_find(subj, slen, nb, nl, ci)) {
            if (nl == 0) return true;
            CFIndex at = -1;
            for (CFIndex k = 0; k + nl <= slen; k++) {
                bool eq = true;
                for (CFIndex j = 0; j < nl; j++) { uint8_t a = subj[k + j], b2 = nb[j]; if (ci) { if (a >= 'A' && a <= 'Z') a += 32; if (b2 >= 'A' && b2 <= 'Z') b2 += 32; } if (a != b2) { eq = false; break; } }
                if (eq) { at = (CFIndex)k; break; }
            }
            if (at >= 0 && (CFIndex)(at + nl) == slen) return true;
        }
    }
    return false;
}
static bool item_matches(CFDictionaryRef item, CFDictionaryRef query) {
    CFTypeRef pv = CFDictionaryGetValue(query, kSecValuePersistentRef);
    if (pv && CFGetTypeID(pv) == CFDataGetTypeID()) {
        CFDataRef pr = persistent_for(item);
        bool eq = pr && cf_equal(pr, pv);
        if (pr) CFRelease(pr);
        if (!eq) return false;
    }
    CFTypeRef listv = CFDictionaryGetValue(query, kSecMatchItemList);
    if (!listv) listv = CFDictionaryGetValue(query, kSecUseItemList);
    if (listv && CFGetTypeID(listv) == CFArrayGetTypeID()) {
        bool any = false;
        for (CFIndex i = 0; i < CFArrayGetCount(listv) && !any; i++)
            any = elem_matches_item(item, CFArrayGetValueAtIndex(listv, i));
        if (!any) return false;
    }
    bool ci = bool_value(CFDictionaryGetValue(query, kSecMatchCaseInsensitive));
    CFIndex cnt = CFDictionaryGetCount(query);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(query, ks, vs);
    bool ok = true;
    for (CFIndex i = 0; i < cnt && ok; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) { ok = false; break; }
        if (cf_equal(k, kSecAttrSynchronizable)) {
            CFTypeRef qv = vs[i];
            if (qv && CFGetTypeID(qv) == CFStringGetTypeID() && cf_equal(qv, kSecAttrSynchronizableAny)) continue;
            if (!qv || CFGetTypeID(qv) != CFBooleanGetTypeID()) { ok = false; break; }
            bool want = CFBooleanGetValue(qv);
            CFTypeRef iv = CFDictionaryGetValue(item, k);
            bool have = iv && CFGetTypeID(iv) == CFBooleanGetTypeID() && CFBooleanGetValue(iv);
            if (have != want) ok = false;
            continue;
        }
        if (cf_equal(k, kSecMatchSubjectContains)) { if (!subject_match(item, vs[i], 0, ci)) ok = false; continue; }
        if (cf_equal(k, kSecMatchSubjectStartsWith)) { if (!subject_match(item, vs[i], 1, ci)) ok = false; continue; }
        if (cf_equal(k, kSecMatchSubjectEndsWith)) { if (!subject_match(item, vs[i], 2, ci)) ok = false; continue; }
        if (cf_equal(k, kSecMatchSubjectWholeString)) { if (!subject_match(item, vs[i], 3, ci)) ok = false; continue; }
        if (cf_equal(k, kSecMatchIssuers)) {
            CFTypeRef iss = CFDictionaryGetValue(item, kSecAttrIssuer);
            bool any = false;
            if (vs[i] && CFGetTypeID(vs[i]) == CFArrayGetTypeID()) {
                for (CFIndex j = 0; j < CFArrayGetCount(vs[i]) && !any; j++)
                    any = data_eq(iss, CFArrayGetValueAtIndex(vs[i], j));
            } else any = data_eq(iss, vs[i]);
            if (!any) ok = false;
            continue;
        }
        if (cf_equal(k, kSecValueRef)) { if (!elem_matches_item(item, vs[i])) ok = false; continue; }
        if (cf_equal(k, kSecValuePersistentRef)) continue;
        if (is_return_key(k) || is_match_opt_key(k)) continue;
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
extern SecIdentityRef SecIdentityCreate(CFAllocatorRef allocator, SecCertificateRef certificate, SecKeyRef privateKey);
extern CFDataRef SecCertificateCopyNormalizedSubjectSequence(SecCertificateRef certificate);
extern CFDataRef SecCertificateCopyNormalizedIssuerSequence(SecCertificateRef certificate);
extern CFDataRef SecCertificateCopySerialNumberData(SecCertificateRef certificate, CFErrorRef *error);
extern unsigned char *CC_SHA1(const void *data, uint32_t len, unsigned char *md);
extern CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error);
extern CFDataRef SecCertificateCopyData(SecCertificateRef certificate);
static bool is_internal_key(CFStringRef k) {
    char buf[16];
    if (!k || CFGetTypeID(k) != CFStringGetTypeID()) return false;
    if (!CFStringGetCString(k, buf, sizeof buf, kCFStringEncodingUTF8)) return false;
    return strncmp(buf, "__eden_", 7) == 0;
}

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
    if (cls && cf_equal(cls, kSecClassIdentity) && dv && CFGetTypeID(dv) == CFDataGetTypeID()) {
        CFTypeRef kd = CFDictionaryGetValue(item, EKKEY);
        SecCertificateRef cert = SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)dv);
        SecKeyRef key = (kd && CFGetTypeID(kd) == CFDataGetTypeID()) ? SecKeyCreateWithData((CFDataRef)kd, item, NULL) : NULL;
        SecIdentityRef id = (cert && key) ? SecIdentityCreate(kCFAllocatorDefault, cert, key) : NULL;
        if (cert) CFRelease(cert);
        if (key) CFRelease(key);
        if (id) return (CFTypeRef)id;
        return (CFTypeRef)item_new_from_dict(item);
    }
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
static CFMutableDictionaryRef clean_attrs(CFDictionaryRef item) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFIndex cnt = CFDictionaryGetCount(item);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(item, ks, vs);
    for (CFIndex i = 0; i < cnt; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) continue;
        if (is_internal_key(k)) continue;
        if (cf_equal(k, kSecValueData) || cf_equal(k, kSecValueRef) || cf_equal(k, kSecValuePersistentRef)) continue;
        CFDictionarySetValue(d, k, vs[i]);
    }
    free(ks); free(vs);
    return d;
}
static int return_count(CFDictionaryRef q, bool *wd, bool *wa, bool *wr, bool *wp) {
    *wd = bool_value(CFDictionaryGetValue(q, kSecReturnData));
    *wa = bool_value(CFDictionaryGetValue(q, kSecReturnAttributes));
    *wr = bool_value(CFDictionaryGetValue(q, kSecReturnRef));
    *wp = bool_value(CFDictionaryGetValue(q, kSecReturnPersistentRef));
    return (*wd) + (*wa) + (*wr) + (*wp);
}
static CFTypeRef make_return_value(CFDictionaryRef item, CFDictionaryRef query) {
    bool wd, wa, wr, wp;
    int n = return_count(query, &wd, &wa, &wr, &wp);
    if (n == 0) return NULL;
    if (n == 1) {
        if (wa) return (CFTypeRef)clean_attrs(item);
        if (wd) {
            CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
            return dv ? (CFTypeRef)CFRetain(dv) : (CFTypeRef)CFDataCreate(kCFAllocatorDefault, NULL, 0);
        }
        if (wr) return ref_for_item(item);
        return (CFTypeRef)persistent_for(item);
    }
    CFMutableDictionaryRef d = wa ? clean_attrs(item) : CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (wd) {
        CFTypeRef dv = CFDictionaryGetValue(item, kSecValueData);
        if (dv) CFDictionarySetValue(d, kSecValueData, dv);
    }
    if (wr) {
        CFTypeRef it = ref_for_item(item);
        if (it) { CFDictionarySetValue(d, kSecValueRef, it); CFRelease(it); }
    }
    if (wp) {
        CFDataRef pr = persistent_for(item);
        if (pr) { CFDictionarySetValue(d, kSecValuePersistentRef, pr); CFRelease(pr); }
    }
    return d;
}

static bool is_meta_key(CFStringRef k) {
    return is_return_key(k) || is_match_opt_key(k) || cf_equal(k, kSecValueData) || cf_equal(k, kSecValueRef) || cf_equal(k, kSecValuePersistentRef);
}
static CFStringRef class_of_dict(CFDictionaryRef dict) {
    if (!dict || !is_dict(dict)) return NULL;
    CFTypeRef c = CFDictionaryGetValue(dict, kSecClass);
    if (c && CFGetTypeID(c) == CFStringGetTypeID()) return (CFStringRef)c;
    CFTypeRef vr = CFDictionaryGetValue(dict, kSecValueRef);
    if (vr) {
        CFTypeID t = CFGetTypeID(vr);
        if (t == SecKeyGetTypeID()) return kSecClassKey;
        if (t == SecCertificateGetTypeID()) return kSecClassCertificate;
        if (t == SecIdentityGetTypeID()) return kSecClassIdentity;
    }
    return NULL;
}
static bool attr_allowed(CFStringRef k, CFStringRef cls) {
    if (cf_equal(k, kSecClass)) return true;
    if (is_meta_key(k)) return true;
    if (cf_equal(k, CFSTR("sha1"))) return true;
    bool genp = cf_equal(cls, kSecClassGenericPassword);
    bool inet = cf_equal(cls, kSecClassInternetPassword);
    bool cert = cf_equal(cls, kSecClassCertificate);
    bool key = cf_equal(cls, kSecClassKey);
    bool idnt = cf_equal(cls, kSecClassIdentity);
    if (cf_equal(k, kSecAttrSynchronizable) || cf_equal(k, kSecAttrAccessible) || cf_equal(k, kSecAttrAccessControl) || cf_equal(k, kSecAttrAccessGroup) || cf_equal(k, kSecAttrLabel)) {
        if (cert && cf_equal(k, kSecAttrAccessGroup)) return true;
        return genp || inet || cert || key || idnt;
    }
    if (cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate) || cf_equal(k, kSecAttrDescription) || cf_equal(k, kSecAttrComment) || cf_equal(k, kSecAttrCreator) || cf_equal(k, kSecAttrType) || cf_equal(k, kSecAttrIsInvisible) || cf_equal(k, kSecAttrIsNegative) || cf_equal(k, kSecAttrAccount)) {
        return genp || inet || key || idnt;
    }
    if (cf_equal(k, kSecAttrAccess)) return genp || inet || key || idnt;
    if (cf_equal(k, kSecAttrService) || cf_equal(k, kSecAttrGeneric)) return genp;
    if (cf_equal(k, kSecAttrServer) || cf_equal(k, kSecAttrProtocol) || cf_equal(k, kSecAttrPort) || cf_equal(k, kSecAttrPath) || cf_equal(k, kSecAttrSecurityDomain) || cf_equal(k, kSecAttrAuthenticationType)) return inet;
    if (cf_equal(k, kSecAttrSubject) || cf_equal(k, kSecAttrIssuer) || cf_equal(k, kSecAttrSerialNumber) || cf_equal(k, kSecAttrSubjectKeyID) || cf_equal(k, kSecAttrPublicKeyHash) || cf_equal(k, kSecAttrCertificateType) || cf_equal(k, kSecAttrCertificateEncoding)) return cert || idnt;
    if (cf_equal(k, kSecAttrKeyClass) || cf_equal(k, kSecAttrApplicationLabel) || cf_equal(k, kSecAttrIsPermanent) || cf_equal(k, kSecAttrIsSensitive) || cf_equal(k, kSecAttrIsExtractable) || cf_equal(k, kSecAttrApplicationTag) || cf_equal(k, kSecAttrPRF) || cf_equal(k, kSecAttrSalt) || cf_equal(k, kSecAttrRounds) || cf_equal(k, kSecAttrKeySizeInBits) || cf_equal(k, kSecAttrEffectiveKeySize) || cf_equal(k, kSecAttrCanEncrypt) || cf_equal(k, kSecAttrCanDecrypt) || cf_equal(k, kSecAttrCanDerive) || cf_equal(k, kSecAttrCanSign) || cf_equal(k, kSecAttrCanVerify) || cf_equal(k, kSecAttrCanWrap) || cf_equal(k, kSecAttrCanUnwrap) || cf_equal(k, kSecAttrTokenID)) return key || idnt;
    return false;
}
static bool accessible_valid(CFStringRef v) {
    return cf_equal(v, kSecAttrAccessibleWhenUnlocked) || cf_equal(v, kSecAttrAccessibleAfterFirstUnlock) || cf_equal(v, kSecAttrAccessibleAlways) || cf_equal(v, kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly) || cf_equal(v, kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly) || cf_equal(v, kSecAttrAccessibleWhenUnlockedThisDeviceOnly) || cf_equal(v, kSecAttrAccessibleAlwaysThisDeviceOnly);
}
static OSStatus validate_attrs(CFDictionaryRef dict, CFStringRef cls) {
    CFIndex cnt = CFDictionaryGetCount(dict);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(dict, ks, NULL);
    OSStatus st = 0;
    for (CFIndex i = 0; i < cnt; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) { st = ERR_PARAM; break; }
        if (is_internal_key(k)) { st = ERR_NO_SUCH_ATTR; break; }
        if (!attr_allowed(k, cls)) { st = ERR_NO_SUCH_ATTR; break; }
    }
    free(ks);
    return st;
}
static OSStatus validate_types(CFDictionaryRef dict, CFStringRef cls, bool isQuery) {
    CFIndex cnt = CFDictionaryGetCount(dict);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(dict, ks, vs);
    OSStatus st = 0;
    bool iskeyclass = cls && cf_equal(cls, kSecClassKey);
    for (CFIndex i = 0; i < cnt && st == 0; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        CFTypeRef v = vs[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) { st = ERR_PARAM; break; }
        if (is_return_key(k) || cf_equal(k, kSecMatchLimit) || cf_equal(k, kSecMatchItemList) || cf_equal(k, kSecMatchSearchList) || cf_equal(k, kSecUseItemList) || cf_equal(k, kSecValueRef) || cf_equal(k, kSecValuePersistentRef)) continue;
        CFTypeID vt = v ? CFGetTypeID(v) : 0;
        if (cf_equal(k, kSecValueData)) { if (vt != CFDataGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrAccount) || cf_equal(k, kSecAttrService) || cf_equal(k, kSecAttrLabel) || cf_equal(k, kSecAttrServer) || cf_equal(k, kSecAttrProtocol) || cf_equal(k, kSecAttrAuthenticationType) || cf_equal(k, kSecAttrPath) || cf_equal(k, kSecAttrSecurityDomain) || cf_equal(k, kSecAttrDescription) || cf_equal(k, kSecAttrComment) || cf_equal(k, kSecAttrAccessGroup) || cf_equal(k, kSecAttrTokenID)) { if (vt != CFStringGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrAccessible)) { if (vt != CFStringGetTypeID() || (!isQuery && !accessible_valid((CFStringRef)v))) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrApplicationTag) || cf_equal(k, kSecAttrGeneric) || cf_equal(k, kSecAttrApplicationLabel) || cf_equal(k, kSecAttrSubject) || cf_equal(k, kSecAttrIssuer) || cf_equal(k, kSecAttrSerialNumber) || cf_equal(k, kSecAttrSubjectKeyID) || cf_equal(k, kSecAttrPublicKeyHash)) { if (vt != CFDataGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrPort) || cf_equal(k, kSecAttrKeySizeInBits) || cf_equal(k, kSecAttrEffectiveKeySize) || cf_equal(k, kSecAttrCertificateType) || cf_equal(k, kSecAttrCertificateEncoding) || cf_equal(k, kSecAttrCreator)) { if (vt != CFNumberGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrType)) { if (iskeyclass) { if (vt != CFStringGetTypeID()) st = ERR_PARAM; } else if (vt != CFNumberGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrKeyClass)) { if (vt != CFStringGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrIsInvisible) || cf_equal(k, kSecAttrIsNegative) || cf_equal(k, kSecAttrIsPermanent) || cf_equal(k, kSecAttrIsSensitive) || cf_equal(k, kSecAttrIsExtractable) || cf_equal(k, kSecAttrCanEncrypt) || cf_equal(k, kSecAttrCanDecrypt) || cf_equal(k, kSecAttrCanDerive) || cf_equal(k, kSecAttrCanSign) || cf_equal(k, kSecAttrCanVerify) || cf_equal(k, kSecAttrCanWrap) || cf_equal(k, kSecAttrCanUnwrap)) { if (vt != CFBooleanGetTypeID()) st = ERR_PARAM; }
        else if (cf_equal(k, kSecAttrSynchronizable)) {
            if (vt == CFBooleanGetTypeID()) {}
            else if (isQuery && vt == CFStringGetTypeID() && cf_equal(v, kSecAttrSynchronizableAny)) {}
            else st = ERR_PARAM;
        }
    }
    free(ks); free(vs);
    return st;
}
static OSStatus validate_query(CFDictionaryRef query, bool *hasClass) {
    if (!is_dict(query)) return ERR_PARAM;
    if (CFDictionaryGetValue(query, kSecValueData)) return ERR_PARAM;
    CFStringRef cls = class_of_dict(query);
    *hasClass = cls != NULL;
    if (cls && !known_class(cls)) return ERR_PARAM;
    if (!cls) {
        if (CFDictionaryGetValue(query, kSecValuePersistentRef)) return 0;
        return ERR_PARAM;
    }
    OSStatus st = validate_attrs(query, cls);
    if (st) return st;
    return validate_types(query, cls, true);
}
static int der_len(const uint8_t *p, CFIndex avail, CFIndex *hdr) {
    if (avail < 2) return -1;
    uint8_t b = p[1];
    if (b < 0x80) { *hdr = 2; return b; }
    int nb = b & 0x7f;
    if (nb == 0 || nb > 4 || avail < 2 + nb) return -1;
    int v = 0;
    for (int i = 0; i < nb; i++) v = (v << 8) | p[2 + i];
    *hdr = 2 + nb;
    return v;
}
static void enrich_cert(CFMutableDictionaryRef stored) {
    CFTypeRef dv = CFDictionaryGetValue(stored, kSecValueData);
    if (!dv || CFGetTypeID(dv) != CFDataGetTypeID()) return;
    SecCertificateRef cert = SecCertificateCreateWithData(kCFAllocatorDefault, (CFDataRef)dv);
    if (!cert) return;
    CFDataRef subj = SecCertificateCopyNormalizedSubjectSequence(cert);
    if (subj) { CFDictionarySetValue(stored, kSecAttrSubject, subj); CFRelease(subj); }
    CFDataRef iss = SecCertificateCopyNormalizedIssuerSequence(cert);
    if (iss) { CFDictionarySetValue(stored, kSecAttrIssuer, iss); CFRelease(iss); }
    CFDataRef ser = SecCertificateCopySerialNumberData(cert, NULL);
    if (ser) { CFDictionarySetValue(stored, kSecAttrSerialNumber, ser); CFRelease(ser); }
    if (cert->spkiDer && cert->spkiDerLen > 0) {
        uint8_t hash[20];
        if (CC_SHA1(cert->spkiDer, (uint32_t)cert->spkiDerLen, hash)) {
            CFDataRef pk = CFDataCreate(kCFAllocatorDefault, hash, 20);
            if (pk) { CFDictionarySetValue(stored, kSecAttrPublicKeyHash, pk); CFRelease(pk); }
        }
    }
    long ctyp = 1;
    if (cert->tbs && cert->tbsLen > 2) {
        CFIndex thdr = 0;
        int tl = der_len(cert->tbs, cert->tbsLen, &thdr);
        if (tl > 0 && thdr + 4 <= cert->tbsLen && cert->tbs[thdr] == 0xA0) {
            CFIndex vh = 0;
            der_len(cert->tbs + thdr, cert->tbsLen - thdr, &vh);
            if (vh + 2 < cert->tbsLen - thdr) ctyp = (long)cert->tbs[thdr + vh + 2] + 1;
        }
    }
    CFNumberRef cn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &ctyp);
    if (cn) { CFDictionarySetValue(stored, kSecAttrCertificateType, cn); CFRelease(cn); }
    long cenc = 3;
    cn = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongType, &cenc);
    if (cn) { CFDictionarySetValue(stored, kSecAttrCertificateEncoding, cn); CFRelease(cn); }
    const uint8_t *der = CFDataGetBytePtr(dv); CFIndex dlen = CFDataGetLength(dv);
    static const uint8_t skidOid[5] = {0x06, 0x03, 0x55, 0x1d, 0x0e};
    for (CFIndex i = 0; i + 5 <= dlen; i++) {
        if (memcmp(der + i, skidOid, 5) != 0) continue;
        CFIndex hdr = 0; CFIndex pos = i + 5;
        int outer = der_len(der + pos, dlen - pos, &hdr);
        if (outer < 0) continue;
        pos += hdr;
        if (pos >= dlen || der[pos] != 0x04) continue;
        int inner = der_len(der + pos, dlen - pos, &hdr);
        if (inner < 0) continue;
        pos += hdr;
        if (pos >= dlen || der[pos] != 0x04) continue;
        int val = der_len(der + pos, dlen - pos, &hdr);
        if (val < 0) continue;
        pos += hdr;
        if (pos + val <= dlen) {
            CFDataRef sk = CFDataCreate(kCFAllocatorDefault, der + pos, val);
            if (sk) { CFDictionarySetValue(stored, kSecAttrSubjectKeyID, sk); CFRelease(sk); }
        }
        break;
    }
    if (!CFDictionaryGetValue(stored, kSecAttrLabel) && cert->cn) {
        CFStringRef lbl = CFStringCreateWithCString(kCFAllocatorDefault, cert->cn, kCFStringEncodingUTF8);
        if (lbl) { CFDictionarySetValue(stored, kSecAttrLabel, lbl); CFRelease(lbl); }
    }
    CFRelease(cert);
}
static void copy_key_attrs_if_absent(CFMutableDictionaryRef stored, CFDictionaryRef srcAttrs, SecKeyRef k) {
    if (!k) return;
    CFDictionaryRef ka = SecKeyCopyAttributes(k);
    if (!ka) return;
    CFStringRef keysList[14] = {kSecAttrKeyType, kSecAttrKeyClass, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrIsSensitive, kSecAttrIsExtractable, kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap};
    for (int i = 0; i < 14; i++) {
        if (CFDictionaryGetValue(stored, keysList[i])) continue;
        if (srcAttrs && CFDictionaryGetValue(srcAttrs, keysList[i])) continue;
        CFTypeRef v = CFDictionaryGetValue(ka, keysList[i]);
        if (v) CFDictionarySetValue(stored, keysList[i], v);
    }
    CFRelease(ka);
}
static void enrich_key_data(CFMutableDictionaryRef stored, CFTypeRef datav) {
    if (!datav || CFGetTypeID(datav) != CFDataGetTypeID()) return;
    SecKeyRef k = SecKeyCreateWithData((CFDataRef)datav, stored, NULL);
    if (!k) return;
    CFDictionaryRef ka = SecKeyCopyAttributes(k);
    if (ka) {
        static CFStringRef const copyKeys[] = {NULL};
        (void)copyKeys;
        CFStringRef keysList[14] = {kSecAttrKeyType, kSecAttrKeyClass, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrIsSensitive, kSecAttrIsExtractable, kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap};
        for (int i = 0; i < 14; i++) {
            if (CFDictionaryGetValue(stored, keysList[i])) continue;
            CFTypeRef v = CFDictionaryGetValue(ka, keysList[i]);
            if (v) CFDictionarySetValue(stored, keysList[i], v);
        }
        CFRelease(ka);
    }
    CFRelease(k);
}
static void enrich_item(CFMutableDictionaryRef stored) {
    CFTypeRef cls = CFDictionaryGetValue(stored, kSecClass);
    if (!cls) return;
    if (cf_equal(cls, kSecClassCertificate)) enrich_cert(stored);
    else if (cf_equal(cls, kSecClassKey)) enrich_key_data(stored, CFDictionaryGetValue(stored, kSecValueData));
    else if (cf_equal(cls, kSecClassIdentity)) {
        enrich_cert(stored);
        CFTypeRef kd = CFDictionaryGetValue(stored, EKKEY);
        if (kd) enrich_key_data(stored, kd);
    }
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
        } else if (cls && cf_equal(cls, kSecClassIdentity)) {
            CFTypeRef sd = CFDictionaryGetValue(stored, kSecValueData);
            CFTypeRef ed = CFDictionaryGetValue(ex, kSecValueData);
            CFTypeRef sk = CFDictionaryGetValue(stored, EKKEY);
            CFTypeRef ek = CFDictionaryGetValue(ex, EKKEY);
            CFTypeRef sat = CFDictionaryGetValue(stored, kSecAttrApplicationTag);
            CFTypeRef eat = CFDictionaryGetValue(ex, kSecAttrApplicationTag);
            if (sd && ed && cf_equal(sd, ed) && (!sk || !ek || cf_equal(sk, ek)) && (!sat || !eat || cf_equal(sat, eat))) { dup = true; break; }
            prim[nprim++] = kSecAttrApplicationTag;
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
            if (compared == 0) {
                dup = false;
                if (cls && (cf_equal(cls, kSecClassKey) || cf_equal(cls, kSecClassIdentity))) {
                    CFTypeRef sd = CFDictionaryGetValue(stored, kSecValueData);
                    CFTypeRef ed = CFDictionaryGetValue(ex, kSecValueData);
                    CFTypeRef sk = CFDictionaryGetValue(stored, EKKEY);
                    CFTypeRef ek = CFDictionaryGetValue(ex, EKKEY);
                    if (sd && ed && cf_equal(sd, ed) && (!sk || !ek || cf_equal(sk, ek))) dup = true;
                    if (!dup && sk && ek && cf_equal(sk, ek) && cf_equal(cls, kSecClassKey)) dup = true;
                }
            }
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

static bool primaries_dup(CFDictionaryRef a, CFDictionaryRef b, CFStringRef const *prim, int nprim) {
    bool any = false;
    for (int i = 0; i < nprim; i++) {
        CFTypeRef av = CFDictionaryGetValue(a, prim[i]);
        if (!av) continue;
        CFTypeRef bv = CFDictionaryGetValue(b, prim[i]);
        if (!bv || !cf_equal(av, bv)) return false;
        any = true;
    }
    return any;
}
static bool primary_dup(CFDictionaryRef a, CFDictionaryRef b) {
    CFTypeRef cls = CFDictionaryGetValue(a, kSecClass);
    if (!cls || !cf_equal(cls, CFDictionaryGetValue(b, kSecClass))) return false;
    if (cf_equal(cls, kSecClassGenericPassword)) {
        CFStringRef prim[3] = {kSecAttrService, kSecAttrAccount, kSecAttrAccessGroup};
        return primaries_dup(a, b, prim, 3);
    }
    if (cf_equal(cls, kSecClassInternetPassword)) {
        CFStringRef prim[8] = {kSecAttrServer, kSecAttrAccount, kSecAttrPath, kSecAttrProtocol, kSecAttrPort, kSecAttrSecurityDomain, kSecAttrAuthenticationType, kSecAttrAccessGroup};
        return primaries_dup(a, b, prim, 8);
    }
    if (cf_equal(cls, kSecClassKey)) {
        CFStringRef prim[2] = {kSecAttrApplicationTag, kSecAttrAccessGroup};
        if (primaries_dup(a, b, prim, 2)) return true;
        return data_eq(CFDictionaryGetValue(a, kSecValueData), CFDictionaryGetValue(b, kSecValueData));
    }
    if (cf_equal(cls, kSecClassCertificate)) {
        if (data_eq(CFDictionaryGetValue(a, kSecValueData), CFDictionaryGetValue(b, kSecValueData))) return true;
        CFStringRef prim[3] = {kSecAttrSubject, kSecAttrIssuer, kSecAttrSerialNumber};
        return primaries_dup(a, b, prim, 3);
    }
    if (cf_equal(cls, kSecClassIdentity)) {
        bool certEq = data_eq(CFDictionaryGetValue(a, kSecValueData), CFDictionaryGetValue(b, kSecValueData));
        CFTypeRef ak = CFDictionaryGetValue(a, EKKEY), bk = CFDictionaryGetValue(b, EKKEY);
        CFTypeRef at = CFDictionaryGetValue(a, kSecAttrApplicationTag), bt = CFDictionaryGetValue(b, kSecAttrApplicationTag);
        return certEq && (!ak || !bk || cf_equal(ak, bk)) && (!at || !bt || cf_equal(at, bt));
    }
    return false;
}
static OSStatus SecItemAddOne(CFDictionaryRef attributes, CFTypeRef *result);
OSStatus SecItemAdd(CFDictionaryRef attributes, CFTypeRef *result) {
    if (!is_dict(attributes)) return ERR_PARAM;
    CFTypeRef listv = CFDictionaryGetValue(attributes, kSecUseItemList);
    if (listv) {
        if (CFGetTypeID(listv) != CFArrayGetTypeID()) return ERR_PARAM;
        CFMutableArrayRef out = result ? CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks) : NULL;
        OSStatus st = 0;
        for (CFIndex i = 0; i < CFArrayGetCount(listv); i++) {
            CFMutableDictionaryRef sub = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, attributes);
            CFDictionaryRemoveValue(sub, kSecUseItemList);
            CFDictionarySetValue(sub, kSecValueRef, CFArrayGetValueAtIndex(listv, i));
            CFTypeRef elemRes = NULL;
            st = SecItemAddOne(sub, result ? &elemRes : NULL);
            if (elemRes) { if (out) CFArrayAppendValue(out, elemRes); CFRelease(elemRes); }
            CFRelease(sub);
            if (st != 0) break;
        }
        if (result) {
            if (st == 0 && out) *result = (CFTypeRef)out;
            else if (out) CFRelease(out);
        }
        return st;
    }
    return SecItemAddOne(attributes, result);
}
static OSStatus SecItemAddOne(CFDictionaryRef attributes, CFTypeRef *result) {
    if (!is_dict(attributes)) return ERR_PARAM;
    CFStringRef cls = class_of_dict(attributes);
    if (!cls || !known_class(cls)) return ERR_PARAM;
    CFTypeRef vref = CFDictionaryGetValue(attributes, kSecValueRef);
    if (vref) {
        CFTypeID vt = CFGetTypeID(vref);
        if (vt == SecKeyGetTypeID() && !cf_equal(cls, kSecClassKey)) return ERR_PARAM;
        if (vt == SecCertificateGetTypeID() && !cf_equal(cls, kSecClassCertificate)) return ERR_PARAM;
        if (vt == SecIdentityGetTypeID() && !cf_equal(cls, kSecClassIdentity)) return ERR_PARAM;
    }
    OSStatus vst = validate_attrs(attributes, cls);
    if (vst) return vst;
    vst = validate_types(attributes, cls, false);
    if (vst) return vst;
    if (cf_equal(cls, kSecClassGenericPassword)) {
        if (!CFDictionaryGetValue(attributes, kSecAttrService) && !CFDictionaryGetValue(attributes, kSecAttrAccount)) return ERR_PARAM;
    } else if (cf_equal(cls, kSecClassInternetPassword)) {
        if (!CFDictionaryGetValue(attributes, kSecAttrServer)) return ERR_PARAM;
    } else if (cf_equal(cls, kSecClassCertificate)) {
        if (!CFDictionaryGetValue(attributes, kSecValueData) && !vref) return ERR_PARAM;
    } else if (cf_equal(cls, kSecClassKey)) {
        if (!CFDictionaryGetValue(attributes, kSecValueData) && !vref) return ERR_PARAM;
    } else if (cf_equal(cls, kSecClassIdentity)) {
        if (!vref || CFGetTypeID(vref) != SecIdentityGetTypeID()) return ERR_PARAM;
    }
    CFMutableDictionaryRef stored = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFIndex cnt = CFDictionaryGetCount(attributes);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(attributes, ks, vs);
    CFDataRef converted = NULL;
    CFDataRef convertedKey = NULL;
    if (vref && CFGetTypeID(vref) == SecKeyGetTypeID()) {
        converted = SecKeyCopyExternalRepresentation((SecKeyRef)vref, NULL);
        copy_key_attrs_if_absent(stored, attributes, (SecKeyRef)vref);
    } else if (vref && CFGetTypeID(vref) == SecCertificateGetTypeID()) {
        converted = SecCertificateCopyData((SecCertificateRef)vref);
    } else if (vref && CFGetTypeID(vref) == SecIdentityGetTypeID()) {
        SecCertificateRef cert = NULL; SecKeyRef key = NULL;
        SecIdentityCopyCertificate((SecIdentityRef)vref, &cert);
        SecIdentityCopyPrivateKey((SecIdentityRef)vref, &key);
        converted = cert ? SecCertificateCopyData(cert) : NULL;
        convertedKey = key ? SecKeyCopyExternalRepresentation(key, NULL) : NULL;
        if (key) copy_key_attrs_if_absent(stored, attributes, key);
        if (cert) CFRelease(cert);
        if (key) CFRelease(key);
    }
    for (CFIndex i = 0; i < cnt; i++) {
        CFStringRef k = (CFStringRef)ks[i];
        if (CFGetTypeID(k) != CFStringGetTypeID()) continue;
        if ((is_return_key(k) || is_match_opt_key(k)) && !cf_equal(k, kSecAttrSynchronizable)) continue;
        if (cf_equal(k, kSecValueRef) || cf_equal(k, kSecValuePersistentRef)) continue;
        if (cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate)) continue;
        if (cf_equal(k, CFSTR("sha1"))) continue;
        CFDictionarySetValue(stored, k, vs[i]);
    }
    free(ks); free(vs);
    CFDictionarySetValue(stored, kSecClass, cls);
    if (converted) { CFDictionarySetValue(stored, kSecValueData, converted); CFRelease(converted); }
    if (convertedKey) { CFDictionarySetValue(stored, EKKEY, convertedKey); CFRelease(convertedKey); }
    CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
    if (now) {
        CFDictionarySetValue(stored, kSecAttrCreationDate, now);
        CFDictionarySetValue(stored, kSecAttrModificationDate, now);
        CFRelease(now);
    }
    enrich_item(stored);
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
    if (st == 0 && cf_equal(cls, kSecClassIdentity)) {
        CFTypeRef cdv = CFDictionaryGetValue(stored, kSecValueData);
        CFTypeRef kdv = CFDictionaryGetValue(stored, EKKEY);
        if (cdv) {
            CFMutableDictionaryRef comp = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, (CFDictionaryRef)clean_attrs(stored));
            CFDictionarySetValue(comp, kSecClass, kSecClassCertificate);
            CFDictionarySetValue(comp, kSecValueData, cdv);
            CFDictionaryRemoveValue(comp, kSecAttrKeyClass);
            CFDictionaryRemoveValue(comp, kSecAttrKeyType);
            CFDictionaryRemoveValue(comp, kSecAttrApplicationTag);
            store_add(path, comp, NULL);
            CFRelease(comp);
        }
        if (kdv) {
            CFMutableDictionaryRef comp = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, (CFDictionaryRef)clean_attrs(stored));
            CFDictionarySetValue(comp, kSecClass, kSecClassKey);
            CFDictionarySetValue(comp, kSecValueData, kdv);
            CFDictionaryRemoveValue(comp, kSecAttrSubject);
            CFDictionaryRemoveValue(comp, kSecAttrIssuer);
            CFDictionaryRemoveValue(comp, kSecAttrSerialNumber);
            CFDictionaryRemoveValue(comp, kSecAttrCertificateType);
            CFDictionaryRemoveValue(comp, kSecAttrCertificateEncoding);
            CFDictionaryRemoveValue(comp, kSecAttrPublicKeyHash);
            CFDictionaryRemoveValue(comp, kSecAttrSubjectKeyID);
            enrich_item(comp);
            store_add(path, comp, NULL);
            CFRelease(comp);
        }
    }
    free(path);
    if (st == 0 && result) {
        bool wd, wa, wr, wp;
        int n = return_count(attributes, &wd, &wa, &wr, &wp);
        *result = n > 0 ? make_return_value(stored, attributes) : ref_for_item(stored);
    }
    CFRelease(stored);
    return st;
}

OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result) {
    if (!result) return ERR_PARAM;
    if (!is_dict(query)) return ERR_PARAM;
    *result = NULL;
    bool hasClass = false;
    OSStatus vst = validate_query(query, &hasClass);
    if (vst) return vst;
    bool wd, wa, wr, wp;
    int nret = return_count(query, &wd, &wa, &wr, &wp);
    long maxResults = 1;
    bool arrayMode = false;
    CFTypeRef limv = CFDictionaryGetValue(query, kSecMatchLimit);
    if (limv) {
        if (CFGetTypeID(limv) == CFStringGetTypeID()) {
            if (cf_equal(limv, kSecMatchLimitAll)) { arrayMode = true; maxResults = 0x3fffffff; }
            else if (!cf_equal(limv, kSecMatchLimitOne)) return ERR_PARAM;
        } else if (CFGetTypeID(limv) == CFNumberGetTypeID()) {
            long long x = 0;
            CFNumberGetValue(limv, kCFNumberLongLongType, &x);
            if (x > 1) { arrayMode = true; maxResults = (long)x; }
        } else return ERR_PARAM;
    }
    CFMutableArrayRef paths = paths_from_dict(query);
    CFMutableArrayRef items = load_all(paths);
    CFRelease(paths);
    CFMutableArrayRef arr = arrayMode ? CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks) : NULL;
    bool found = false;
    long got = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
        CFDictionaryRef item = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
        if (!item_matches(item, query)) continue;
        found = true;
        if (nret == 0) {
            if (!arrayMode) break;
            continue;
        }
        CFTypeRef rv = make_return_value(item, query);
        if (!rv) continue;
        if (arrayMode) {
            CFArrayAppendValue(arr, rv);
            CFRelease(rv);
            got++;
            if (got >= maxResults) break;
        } else {
            *result = rv;
            break;
        }
    }
    CFRelease(items);
    if (!found) {
        if (arr) CFRelease(arr);
        return ERR_NOT_FOUND;
    }
    if (arrayMode) {
        *result = (CFTypeRef)arr;
    }
    return 0;
}

OSStatus SecItemUpdate(CFDictionaryRef query, CFDictionaryRef attributesToUpdate) {
    if (!is_dict(query) || !is_dict(attributesToUpdate)) return ERR_PARAM;
    bool hasClass = false;
    OSStatus vst = validate_query(query, &hasClass);
    if (vst || !hasClass) return ERR_PARAM;
    if (CFDictionaryGetCount(attributesToUpdate) == 0) return ERR_PARAM;
    CFStringRef cls = class_of_dict(query);
    CFIndex cnt = CFDictionaryGetCount(attributesToUpdate);
    const void **ks = malloc(sizeof(void *) * (cnt ? cnt : 1));
    const void **vs = malloc(sizeof(void *) * (cnt ? cnt : 1));
    CFDictionaryGetKeysAndValues(attributesToUpdate, ks, vs);
    for (CFIndex j = 0; j < cnt; j++) {
        CFStringRef k = (CFStringRef)ks[j];
        if (CFGetTypeID(k) != CFStringGetTypeID() || cf_equal(k, kSecClass) || is_return_key(k) || is_match_opt_key(k) || cf_equal(k, kSecValuePersistentRef)) {
            free(ks); free(vs);
            return ERR_PARAM;
        }
    }
    vst = validate_attrs(attributesToUpdate, cls);
    if (vst) { free(ks); free(vs); return vst; }
    vst = validate_types(attributesToUpdate, cls, false);
    if (vst) { free(ks); free(vs); return vst; }
    CFDataRef converted = NULL;
    CFDataRef convertedKey = NULL;
    CFMutableDictionaryRef urefKeyAttrs = NULL;
    CFTypeRef uref = CFDictionaryGetValue(attributesToUpdate, kSecValueRef);
    if (uref) {
        CFTypeID vt = CFGetTypeID(uref);
        bool bad = (vt == SecKeyGetTypeID() && !cf_equal(cls, kSecClassKey)) ||
                   (vt == SecCertificateGetTypeID() && !cf_equal(cls, kSecClassCertificate)) ||
                   (vt == SecIdentityGetTypeID() && !cf_equal(cls, kSecClassIdentity));
        if (bad) { free(ks); free(vs); return ERR_PARAM; }
        if (vt == SecKeyGetTypeID()) {
            converted = SecKeyCopyExternalRepresentation((SecKeyRef)uref, NULL);
            { CFDictionaryRef ka = SecKeyCopyAttributes((SecKeyRef)uref); if (ka) { urefKeyAttrs = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, ka); CFRelease(ka); } }
        }
        else if (vt == SecCertificateGetTypeID()) converted = SecCertificateCopyData((SecCertificateRef)uref);
        else if (vt == SecIdentityGetTypeID()) {
            SecCertificateRef cert = NULL; SecKeyRef key = NULL;
            SecIdentityCopyCertificate((SecIdentityRef)uref, &cert);
            SecIdentityCopyPrivateKey((SecIdentityRef)uref, &key);
            converted = cert ? SecCertificateCopyData(cert) : NULL;
            convertedKey = key ? SecKeyCopyExternalRepresentation(key, NULL) : NULL;
            if (key) { CFDictionaryRef ka = SecKeyCopyAttributes(key); if (ka) { urefKeyAttrs = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, ka); CFRelease(ka); } }
            if (cert) CFRelease(cert);
            if (key) CFRelease(key);
        }
    }
    CFMutableArrayRef paths = paths_from_dict(query);
    bool any = false;
    int rc = 0;
    for (CFIndex pi = 0; pi < CFArrayGetCount(paths); pi++) {
        char *path = path_at(paths, pi);
        if (!path) continue;
        CFMutableArrayRef items = load_store(path);
        CFMutableArrayRef newItems = CFArrayCreateMutableCopy(kCFAllocatorDefault, 0, items);
        bool storeAny = false;
        OSStatus dupSt = 0;
        for (CFIndex i = 0; i < CFArrayGetCount(items) && dupSt == 0; i++) {
            CFDictionaryRef orig = (CFDictionaryRef)CFArrayGetValueAtIndex(items, i);
            if (!item_matches(orig, query)) continue;
            storeAny = true;
            any = true;
            CFMutableDictionaryRef item = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, orig);
            for (CFIndex j = 0; j < cnt; j++) {
                CFStringRef k = (CFStringRef)ks[j];
                if (cf_equal(k, kSecAttrCreationDate) || cf_equal(k, kSecAttrModificationDate)) continue;
                if (cf_equal(k, kSecValueRef)) continue;
                CFDictionarySetValue(item, k, vs[j]);
            }
            if (converted) CFDictionarySetValue(item, kSecValueData, converted);
            if (convertedKey) CFDictionarySetValue(item, EKKEY, convertedKey);
            if (urefKeyAttrs) {
                CFStringRef keysList[14] = {kSecAttrKeyType, kSecAttrKeyClass, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrIsSensitive, kSecAttrIsExtractable, kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap};
                for (int qi = 0; qi < 14; qi++) {
                    if (CFDictionaryGetValue(attributesToUpdate, keysList[qi])) continue;
                    CFTypeRef qv = CFDictionaryGetValue(urefKeyAttrs, keysList[qi]);
                    if (qv && !CFDictionaryGetValue(item, keysList[qi])) CFDictionarySetValue(item, keysList[qi], qv);
                    else if (qv && (cf_equal(cls, kSecClassKey) || cf_equal(cls, kSecClassIdentity))) CFDictionarySetValue(item, keysList[qi], qv);
                }
            }
            enrich_item(item);
            CFDateRef now = CFDateCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent());
            if (now) { CFDictionarySetValue(item, kSecAttrModificationDate, now); CFRelease(now); }
            CFArraySetValueAtIndex(newItems, i, item);
            for (CFIndex m = 0; m < CFArrayGetCount(newItems); m++) {
                if (m == i) continue;
                if (primary_dup(item, (CFDictionaryRef)CFArrayGetValueAtIndex(newItems, m))) { dupSt = ERR_DUPLICATE; break; }
            }
            CFRelease(item);
        }
        CFRelease(items);
        if (dupSt) { CFRelease(newItems); free(path); CFRelease(paths); free(ks); free(vs); if (converted) CFRelease(converted); if (convertedKey) CFRelease(convertedKey); if (urefKeyAttrs) CFRelease(urefKeyAttrs); return dupSt; }
        if (storeAny && save_store(path, newItems)) rc = -36;
        CFRelease(newItems);
        free(path);
    }
    CFRelease(paths);
    free(ks); free(vs);
    if (converted) CFRelease(converted);
    if (convertedKey) CFRelease(convertedKey);
    if (urefKeyAttrs) CFRelease(urefKeyAttrs);
    if (!any) return ERR_NOT_FOUND;
    return rc == 0 ? 0 : -36;
}

OSStatus SecItemDelete(CFDictionaryRef query) {
    if (!is_dict(query)) return ERR_PARAM;
    {
        bool hasClass = false;
        OSStatus vst = validate_query(query, &hasClass);
        if (vst) return vst;
    }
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
