// SPDX-License-Identifier: MPL-2.0
// B47 Security breadth probe: SecBase64 codec and the digest / encode / decode
// transforms. Prints one "key=value" line per check; deterministic on the host.
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Private codec API (exported by Security.framework, declared in Apple's
// SecBase64.h): returns the required/used size; rc is 0 (OK), 1 (buffer),
// 2 (truncated input) or 3 (data error).
typedef uint32_t SecBase64Result;
typedef uint32_t SecBase64Flags;
extern size_t SecBase64Encode(void const *src, size_t srcSize, char *dest, size_t destLen);
extern size_t SecBase64Encode2(void const *src, size_t srcSize, char *dest, size_t destLen, unsigned flags, int lineLen, SecBase64Result *rc);
extern size_t SecBase64Decode(char const *src, size_t srcLen, void *dest, size_t destSize);
extern size_t SecBase64Decode2(char const *src, size_t srcLen, void *dest, size_t destSize, unsigned flags, char const **badChar, SecBase64Result *rc);

enum {
    B64_LINE_PARAM = 0x0000, B64_LINE_INFINITE = 0x0001, B64_LINE_64 = 0x0002, B64_LINE_76 = 0x0003, B64_LINE_MASK = 0x000f,
    B64_STOP_NOTHING = 0x0000, B64_STOP_UNKNOWN = 0x0100, B64_STOP_UNEXPECTED_WS = 0x0200, B64_STOP_BAD = 0x0300
};

static void hex(const char *k, const void *p, size_t n) {
    const unsigned char *b = p;
    printf("%s=", k);
    for (size_t i = 0; i < n; i++) printf("%02x", b[i]);
    printf("\n");
}

static void strval(const char *k, CFStringRef s) {
    char buf[256] = "";
    if (s) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
    printf("%s='%s'\n", k, buf);
}

static void errval(const char *k, CFErrorRef e) {
    if (!e) { printf("%s.err=none\n", k); return; }
    char buf[256] = "";
    if (CFErrorGetDomain(e)) CFStringGetCString(CFErrorGetDomain(e), buf, sizeof buf, kCFStringEncodingUTF8);
    printf("%s.err.domain=%s\n", k, buf);
    printf("%s.err.code=%ld\n", k, (long)CFErrorGetCode(e));
}

static void attrv(const char *k, SecTransformRef t, CFStringRef attr) {
    CFTypeRef v = SecTransformGetAttribute(t, attr);
    if (!v) { printf("%s=NULL\n", k); return; }
    CFTypeID ty = CFGetTypeID(v);
    if (ty == CFErrorGetTypeID()) {
        printf("%s=ERROR code=%ld\n", k, (long)CFErrorGetCode((CFErrorRef)v));
    } else if (ty == CFStringGetTypeID()) {
        char b[256]; CFStringGetCString((CFStringRef)v, b, sizeof b, kCFStringEncodingUTF8);
        printf("%s='%s'\n", k, b);
    } else if (ty == CFDataGetTypeID()) {
        hex(k, CFDataGetBytePtr((CFDataRef)v), (size_t)CFDataGetLength((CFDataRef)v));
    } else if (ty == CFNumberGetTypeID()) {
        long l = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberLongType, &l);
        printf("%s=%ld\n", k, l);
    } else {
        printf("%s=type%lu\n", k, (unsigned long)ty);
    }
}

static void section_base64(void) {
    static const char *vec[] = { "", "a", "ab", "abc", "abcd", "hello world" };
    static const size_t vlen[] = { 0, 1, 2, 3, 4, 11 };
    char buf[256];
    for (int i = 0; i < 6; i++) {
        char k[64];
        snprintf(k, sizeof k, "b64e.%d.size", i);
        printf("%s=%zu\n", k, SecBase64Encode(vec[i], vlen[i], NULL, 0));
        SecBase64Result rc = 99;
        size_t n = SecBase64Encode2(vec[i], vlen[i], buf, sizeof buf, B64_LINE_PARAM, 0, &rc);
        snprintf(k, sizeof k, "b64e.%d", i);
        hex(k, buf, n);
        printf("%s.rc=%u\n", k, (unsigned)rc);
    }
    SecBase64Result rc = 99;
    size_t n = SecBase64Encode2("hello world", 11, buf, sizeof buf, B64_LINE_64, 0, &rc);
    hex("b64e.l64", buf, n); printf("b64e.l64.rc=%u\n", (unsigned)rc);
    n = SecBase64Encode2("hello world", 11, buf, sizeof buf, B64_LINE_76, 0, &rc);
    hex("b64e.l76", buf, n); printf("b64e.l76.rc=%u\n", (unsigned)rc);
    n = SecBase64Encode2("hello world hello world hello world hello world", 47, buf, sizeof buf, B64_LINE_PARAM, 8, &rc);
    hex("b64e.l8", buf, n); printf("b64e.l8.rc=%u\n", (unsigned)rc);
    n = SecBase64Encode2("hello world hello world hello world hello world", 47, buf, 5, B64_LINE_PARAM, 0, &rc);
    hex("b64e.short", buf, n); printf("b64e.short.rc=%u\n", (unsigned)rc);

    struct { const char *name; const char *s; } dv[] = {
        { "yq", "YQ==" }, { "ywi", "YWI=" }, { "ywjj", "YWJj" }, { "ws", "Y W\nJj" },
        { "bang", "Y!Jj" }, { "trunc3", "YWJ" }, { "trunc1", "Y" }, { "badpad", "YQ=" },
        { "pad", "====" }, { "empty", "" }, { "long", "aGVsbG8gd29ybGQ=" },
    };
    for (size_t i = 0; i < sizeof dv / sizeof dv[0]; i++) {
        char k[64];
        snprintf(k, sizeof k, "b64d.%s.size", dv[i].name);
        printf("%s=%zu\n", k, SecBase64Decode(dv[i].s, strlen(dv[i].s), NULL, 0));
        unsigned char out[64];
        memset(out, 0xaa, sizeof out);
        SecBase64Result rc = 99;
        char const *bad = NULL;
        size_t n = SecBase64Decode2(dv[i].s, strlen(dv[i].s), out, sizeof out, B64_STOP_NOTHING, &bad, &rc);
        snprintf(k, sizeof k, "b64d.%s", dv[i].name);
        hex(k, out, n);
        printf("%s.rc=%u\n", k, (unsigned)rc);
        printf("%s.bad=%ld\n", k, bad ? (long)(bad - dv[i].s) : -1L);
        rc = 99; bad = NULL;
        n = SecBase64Decode2(dv[i].s, strlen(dv[i].s), out, sizeof out, B64_STOP_UNKNOWN, &bad, &rc);
        printf("%s.stop_unknown.rc=%u\n", k, (unsigned)rc);
        printf("%s.stop_unknown.bad=%ld\n", k, bad ? (long)(bad - dv[i].s) : -1L);
        rc = 99; bad = NULL;
        n = SecBase64Decode2(dv[i].s, strlen(dv[i].s), out, sizeof out, B64_STOP_BAD, &bad, &rc);
        printf("%s.stop_bad.rc=%u\n", k, (unsigned)rc);
        printf("%s.stop_bad.bad=%ld\n", k, bad ? (long)(bad - dv[i].s) : -1L);
        printf("%s.stop_bad.len=%zu\n", k, n);
        rc = 99;
        n = SecBase64Decode2(dv[i].s, strlen(dv[i].s), out, 2, B64_STOP_NOTHING, NULL, &rc);
        printf("%s.short.rc=%u\n", k, (unsigned)rc);
        printf("%s.short.len=%zu\n", k, n);
    }
}

static CFDataRef xf_exec(const char *k, SecTransformRef t, CFDataRef in, Boolean wantSecond) {
    CFErrorRef e = NULL;
    if (!t) { printf("%s.create=NULL\n", k); return NULL; }
    if (in) SecTransformSetAttribute(t, kSecTransformInputAttributeName, in, &e);
    CFTypeRef out = SecTransformExecute(t, &e);
    errval(k, e);
    if (e) { CFRelease(e); e = NULL; }
    CFDataRef r = NULL;
    if (out && CFGetTypeID(out) == CFDataGetTypeID()) r = (CFDataRef)out;
    if (wantSecond) {
        char k2[128]; snprintf(k2, sizeof k2, "%s.2", k);
        CFTypeRef o2 = SecTransformExecute(t, &e);
        errval(k2, e);
        printf("%s.out=%s\n", k2, o2 ? "nonnull" : "null");
        if (e) CFRelease(e);
        if (o2) CFRelease(o2);
    }
    return r;
}

static void outhex(const char *k, CFDataRef d) {
    char kk[128]; snprintf(kk, sizeof kk, "%s.out", k);
    if (!d) { printf("%s=NULL\n", kk); return; }
    hex(kk, CFDataGetBytePtr(d), (size_t)CFDataGetLength(d));
}

static void section_digest(void) {
    UInt8 raw[] = "The quick brown fox jumps over the lazy dog";
    CFDataRef in = CFDataCreate(NULL, raw, sizeof raw - 1);
    CFDataRef empty = CFDataCreate(NULL, NULL, 0);
    char k[128];

    struct { const char *name; CFTypeRef type; CFIndex len; } dv[] = {
        { "md2", kSecDigestMD2, 0 }, { "md4", kSecDigestMD4, 0 }, { "md5", kSecDigestMD5, 0 },
        { "sha1", kSecDigestSHA1, 0 }, { "sha2-224", kSecDigestSHA2, 224 }, { "sha2-256", kSecDigestSHA2, 256 },
        { "sha2-384", kSecDigestSHA2, 384 }, { "sha2-512", kSecDigestSHA2, 512 }, { "sha2-0", kSecDigestSHA2, 0 },
        { "sha2-100", kSecDigestSHA2, 100 }, { "null", NULL, 0 }, { "bogus", CFSTR("bogus.digest"), 0 },
    };
    for (size_t i = 0; i < sizeof dv / sizeof dv[0]; i++) {
        CFErrorRef e = NULL;
        SecTransformRef t = SecDigestTransformCreate(dv[i].type, dv[i].len, &e);
        snprintf(k, sizeof k, "dig.%s", dv[i].name);
        errval(k, e);
        if (e) { CFRelease(e); e = NULL; }
        if (t) {
            attrv("dig.len", t, kSecDigestLengthAttribute);
            attrv("dig.type", t, kSecDigestTypeAttribute);
        }
        CFDataRef d = xf_exec(k, t, in, (i == 0));
        outhex(k, d);
        if (d) CFRelease(d);
        if (t) {
            attrv("dig.after.in", t, kSecTransformInputAttributeName);
            attrv("dig.after.out", t, kSecTransformOutputAttributeName);
            CFRelease(t);
        }
    }
    CFErrorRef e = NULL;
    SecTransformRef t = SecDigestTransformCreate(kSecDigestSHA1, 0, &e);
    CFDataRef d = xf_exec("dig.sha1-empty", t, empty, false);
    outhex("dig.sha1-empty", d); if (d) CFRelease(d);
    if (t) CFRelease(t);
    t = SecDigestTransformCreate(kSecDigestSHA1, 0, &e);
    d = xf_exec("dig.sha1-noinput", t, NULL, false);
    outhex("dig.sha1-noinput", d); if (d) CFRelease(d);
    if (t) CFRelease(t);
    d = xf_exec("dig.sha1-null", SecDigestTransformCreate(kSecDigestSHA1, 0, &e), NULL, false);
    outhex("dig.sha1-null", d); if (d) CFRelease(d);

    // HMAC
    {
        CFErrorRef e2 = NULL;
        CFDataRef key = CFDataCreate(NULL, (const UInt8 *)"key", 3);
        struct { const char *name; CFTypeRef type; CFIndex len; } hv[] = {
            { "hmac-md5", kSecDigestHMACMD5, 0 }, { "hmac-sha1", kSecDigestHMACSHA1, 0 }, { "hmac-sha2-256", kSecDigestHMACSHA2, 256 },
        };
        for (size_t i = 0; i < 3; i++) {
            SecTransformRef h = SecDigestTransformCreate(hv[i].type, hv[i].len, &e2);
            snprintf(k, sizeof k, "dig.%s", hv[i].name);
            errval(k, e2); if (e2) { CFRelease(e2); e2 = NULL; }
            if (h) {
                SecTransformSetAttribute(h, kSecDigestHMACKeyAttribute, key, &e2);
                errval("dig.hmac.setkey", e2); if (e2) { CFRelease(e2); e2 = NULL; }
            }
            CFDataRef hd = xf_exec(k, h, in, false);
            outhex(k, hd); if (hd) CFRelease(hd);
            if (h) CFRelease(h);
        }
        CFRelease(key);
    }
    CFRelease(in);
    CFRelease(empty);
}

static SecTransformRef encode_make(const char *name, CFTypeRef type, CFTypeRef lineLen, const char *k) {
    CFErrorRef e = NULL;
    SecTransformRef t = SecEncodeTransformCreate(type, &e);
    errval(k, e); if (e) { CFRelease(e); e = NULL; }
    if (t && lineLen) {
        char kk[128]; snprintf(kk, sizeof kk, "%s.setline", k);
        SecTransformSetAttribute(t, kSecEncodeLineLengthAttribute, lineLen, &e);
        errval(kk, e); if (e) { CFRelease(e); e = NULL; }
    }
    return t;
}

static void section_encode(void) {
    UInt8 raw[100];
    for (int i = 0; i < 100; i++) raw[i] = (UInt8)('A' + i % 26);
    CFDataRef in = CFDataCreate(NULL, raw, 100);
    int n = 10;
    CFNumberRef num10 = CFNumberCreate(NULL, kCFNumberIntType, &n);
    n = 7;
    CFNumberRef num7 = CFNumberCreate(NULL, kCFNumberIntType, &n);
    n = -5;
    CFNumberRef numNeg = CFNumberCreate(NULL, kCFNumberIntType, &n);
    CFArrayRef arr = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    CFDataRef d;

    struct { const char *name; CFTypeRef type; CFTypeRef line; } ev[] = {
        { "b64.default", kSecBase64Encoding, NULL },
        { "b64.l64", kSecBase64Encoding, kSecLineLength64 },
        { "b64.l76", kSecBase64Encoding, kSecLineLength76 },
        { "b64.n10", kSecBase64Encoding, num10 },
        { "b64.n7", kSecBase64Encoding, num7 },
        { "b64.neg", kSecBase64Encoding, numNeg },
        { "b64.badstr", kSecBase64Encoding, CFSTR("abc") },
        { "b64.array", kSecBase64Encoding, arr },
        { "b32.default", kSecBase32Encoding, NULL },
        { "bogus", CFSTR("bogus.enc"), NULL },
        { "null", NULL, NULL },
    };
    for (size_t i = 0; i < sizeof ev / sizeof ev[0]; i++) {
        SecTransformRef t = encode_make(ev[i].name, ev[i].type, ev[i].line, ev[i].name);
        if (t) {
            attrv("enc.get.type", t, kSecEncodeTypeAttribute);
            attrv("enc.get.line", t, kSecEncodeLineLengthAttribute);
        }
        d = xf_exec(ev[i].name, t, in, (i == 0));
        outhex(ev[i].name, d); if (d) CFRelease(d);
        if (t) CFRelease(t);
    }
    // zlib: output is checked by decode round-trip (deflate bytes vary by zlib version)
    {
        CFErrorRef e = NULL;
        SecTransformRef t = SecEncodeTransformCreate(kSecZLibEncoding, &e);
        errval("zlib", e); if (e) { CFRelease(e); e = NULL; }
        CFDataRef z = xf_exec("zlib", t, in, false);
        printf("zlib.out=%s\n", z ? "data" : "NULL");
        if (z) {
            CFErrorRef e2 = NULL;
            SecTransformRef dt = SecDecodeTransformCreate(kSecZLibEncoding, &e2);
            errval("zlib.rt", e2); if (e2) { CFRelease(e2); e2 = NULL; }
            CFDataRef back = xf_exec("zlib.rt", dt, z, false);
            printf("zlib.rt.equal=%d\n", back && CFEqual(back, in) ? 1 : 0);
            if (back) CFRelease(back);
            if (dt) CFRelease(dt);
            CFRelease(z);
        }
        if (t) CFRelease(t);
    }
    // missing input
    {
        SecTransformRef t = SecEncodeTransformCreate(kSecBase64Encoding, NULL);
        d = xf_exec("enc.noinput", t, NULL, false);
        outhex("enc.noinput", d); if (d) CFRelease(d);
        if (t) CFRelease(t);
    }
    CFRelease(in);
    CFRelease(num10);
    CFRelease(num7);
    CFRelease(numNeg);
    CFRelease(arr);
}

static void section_decode(void) {
    struct { const char *name; CFTypeRef type; const char *s; } dv[] = {
        { "b64.valid", kSecBase64Encoding, "aGVsbG8gd29ybGQ=" },
        { "b64.wrapped", kSecBase64Encoding, "aGVsbG8g\nd29ybGQ=\n" },
        { "b64.garbage", kSecBase64Encoding, "!!not base64!!" },
        { "b32.valid", kSecBase32Encoding, "NBSWY3DPEB3W64TMMQ======" },
        { "bogus", CFSTR("bogus.dec"), "AAAA" },
        { "null", NULL, "AAAA" },
    };
    for (size_t i = 0; i < sizeof dv / sizeof dv[0]; i++) {
        CFErrorRef e = NULL;
        SecTransformRef t = SecDecodeTransformCreate(dv[i].type, &e);
        errval(dv[i].name, e); if (e) { CFRelease(e); e = NULL; }
        if (t) attrv("dec.get.type", t, kSecDecodeTypeAttribute);
        CFDataRef in = CFDataCreate(NULL, (const UInt8 *)dv[i].s, (CFIndex)strlen(dv[i].s));
        CFDataRef d = xf_exec(dv[i].name, t, in, false);
        outhex(dv[i].name, d); if (d) CFRelease(d);
        if (t) CFRelease(t);
        CFRelease(in);
    }
    // zlib decode of a fixed deflate stream ("The quick brown fox jumps over the lazy dog")
    {
        static const unsigned char z[] = { 0x78, 0x9c, 0x0b, 0xc9, 0x48, 0x55, 0x28, 0x2c, 0xcd, 0x4c, 0xce, 0x56, 0x48, 0x2a, 0xca, 0x2f, 0xcf, 0x53, 0x48, 0xcb, 0xaf, 0x50, 0xc8, 0x2a, 0xcd, 0x2d, 0x28, 0x56, 0xc8, 0x2f, 0x4b, 0x2d, 0x52, 0x28, 0x01, 0x4a, 0xe7, 0x24, 0x56, 0x55, 0x2a, 0xa4, 0xe4, 0xa7, 0x03, 0x00, 0x5b, 0xdc, 0x0f, 0xda };
        CFErrorRef e = NULL;
        SecTransformRef t = SecDecodeTransformCreate(kSecZLibEncoding, &e);
        errval("zlib.dec.create", e); if (e) { CFRelease(e); e = NULL; }
        CFDataRef in = CFDataCreate(NULL, z, sizeof z);
        CFDataRef d = xf_exec("zlib.dec", t, in, false);
        outhex("zlib.dec", d); if (d) CFRelease(d);
        if (t) CFRelease(t);
        CFRelease(in);
    }
    // empty and missing input
    {
        CFDataRef empty = CFDataCreate(NULL, NULL, 0);
        SecTransformRef t = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
        CFDataRef d = xf_exec("dec.empty", t, empty, false);
        outhex("dec.empty", d); if (d) CFRelease(d);
        if (t) CFRelease(t);
        t = SecDecodeTransformCreate(kSecBase64Encoding, NULL);
        d = xf_exec("dec.noinput", t, NULL, false);
        outhex("dec.noinput", d); if (d) CFRelease(d);
        if (t) CFRelease(t);
        CFRelease(empty);
    }
}

int main(void) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    strval("kSecDigestMD2", kSecDigestMD2);
    strval("kSecDigestMD4", kSecDigestMD4);
    strval("kSecDigestMD5", kSecDigestMD5);
    strval("kSecDigestSHA1", kSecDigestSHA1);
    strval("kSecDigestSHA2", kSecDigestSHA2);
    strval("kSecDigestHMACMD5", kSecDigestHMACMD5);
    strval("kSecDigestHMACSHA1", kSecDigestHMACSHA1);
    strval("kSecDigestHMACSHA2", kSecDigestHMACSHA2);
    strval("kSecDigestTypeAttribute", kSecDigestTypeAttribute);
    strval("kSecDigestLengthAttribute", kSecDigestLengthAttribute);
    strval("kSecDigestHMACKeyAttribute", kSecDigestHMACKeyAttribute);
    strval("kSecBase64Encoding", kSecBase64Encoding);
    strval("kSecBase32Encoding", kSecBase32Encoding);
    strval("kSecZLibEncoding", kSecZLibEncoding);
    strval("kSecEncodeTypeAttribute", kSecEncodeTypeAttribute);
    strval("kSecEncodeLineLengthAttribute", kSecEncodeLineLengthAttribute);
    strval("kSecLineLength64", kSecLineLength64);
    strval("kSecLineLength76", kSecLineLength76);
    strval("kSecCompressionRatio", kSecCompressionRatio);
    strval("kSecDecodeTypeAttribute", kSecDecodeTypeAttribute);
    strval("kSecTransformInputAttributeName", kSecTransformInputAttributeName);
    strval("kSecTransformOutputAttributeName", kSecTransformOutputAttributeName);
    section_base64();
    section_digest();
    section_encode();
    section_decode();
    return 0;
}
