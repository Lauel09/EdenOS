/* SPDX-License-Identifier: MPL-2.0
 *
 * app_shared_sectransform_test.c — Differential parity test for APP-SHARED-SECTRANSFORM-1
 * Covers Security.framework SecTransform, SecDigestTransform, SecEncodeTransform,
 * SecDecodeTransform, SecSignTransform, SecVerifyTransform, SecGroupTransform,
 * and SecTransformCreateReadTransformWithReadStream imported by CotEditor,
 * Hex Fiend, iTerm2, MacVim, Transmission, and VLC.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wnonnull"

static const uint8_t kTestRSAPrivDER[] = {
    0x30, 0x82, 0x04, 0xa3, 0x02, 0x01, 0x00, 0x02, 0x82, 0x01, 0x01, 0x00, 0xc8, 0x75, 0xcd, 0xfa,
    0xee, 0x09, 0xe4, 0x80, 0x47, 0x71, 0xb5, 0xe5, 0xf6, 0x46, 0xbc, 0x5a, 0x61, 0x86, 0xa6, 0xa7,
    0x70, 0xd2, 0x88, 0x34, 0xf0, 0x3f, 0x8d, 0x9f, 0x70, 0x08, 0xb1, 0x1c, 0x24, 0xbb, 0xfa, 0xcd,
    0xf5, 0x48, 0x2e, 0xf6, 0x03, 0xe9, 0x44, 0x13, 0x65, 0xd0, 0x86, 0xb6, 0x96, 0x0b, 0x5f, 0x3a,
    0xe4, 0xd7, 0x84, 0xc6, 0x15, 0x46, 0x95, 0x66, 0x0e, 0x4d, 0x15, 0x34, 0x55, 0xb7, 0x52, 0xd4,
    0x73, 0x27, 0x4f, 0xc0, 0xa1, 0x6f, 0xd7, 0x7f, 0xaf, 0x55, 0x9c, 0x68, 0x44, 0xaf, 0xea, 0xda,
    0x74, 0x55, 0xed, 0x48, 0xe0, 0x64, 0x4d, 0x4a, 0x50, 0x60, 0x56, 0xdc, 0xec, 0x01, 0xf2, 0x53,
    0x1d, 0x63, 0xdd, 0x77, 0x3f, 0x60, 0x8c, 0x3e, 0x96, 0x65, 0x5f, 0x9c, 0x42, 0x92, 0xd7, 0xbc,
    0x68, 0x62, 0xfb, 0xb7, 0xb6, 0x7a, 0x92, 0xd4, 0x59, 0x4a, 0x70, 0x28, 0x55, 0x3d, 0x77, 0xd5,
    0x16, 0x9c, 0xec, 0xb9, 0x6d, 0xa4, 0x33, 0xe0, 0xc5, 0xab, 0x17, 0x7f, 0x0b, 0x8b, 0xa6, 0x5b,
    0x05, 0x15, 0x07, 0x64, 0xc0, 0xf2, 0xc1, 0xd3, 0xee, 0xb1, 0xec, 0x48, 0x4e, 0xd8, 0x24, 0x33,
    0xc6, 0xdf, 0x6d, 0x64, 0xc8, 0x79, 0x42, 0xee, 0xe1, 0xdd, 0x0b, 0xf0, 0xdb, 0x2f, 0x69, 0x14,
    0x3c, 0x07, 0x62, 0x18, 0x73, 0x3e, 0xdd, 0xfd, 0x31, 0x01, 0x97, 0xa3, 0x78, 0x0a, 0x88, 0xd0,
    0x49, 0xa0, 0x0f, 0x93, 0xa8, 0x75, 0xe5, 0x13, 0x7f, 0xb4, 0x8e, 0x42, 0x8d, 0x72, 0x6e, 0xcc,
    0x35, 0xf9, 0x39, 0x12, 0x40, 0x60, 0x9b, 0xd1, 0x3d, 0x69, 0x0a, 0x06, 0x64, 0x60, 0xc1, 0xd5,
    0x4b, 0xb6, 0x0c, 0x91, 0xbf, 0xc3, 0x8b, 0x83, 0x2d, 0x07, 0x3b, 0xdc, 0x8a, 0x0e, 0x26, 0xc1,
    0x8c, 0x89, 0x84, 0xd3, 0x65, 0x02, 0x32, 0x7f, 0x01, 0x2e, 0x20, 0xbd, 0x02, 0x03, 0x01, 0x00,
    0x01, 0x02, 0x82, 0x01, 0x00, 0x51, 0xa6, 0x5a, 0x3d, 0xe9, 0x13, 0x32, 0x75, 0x65, 0xa4, 0x55,
    0x58, 0xd3, 0x95, 0x40, 0x46, 0xf8, 0x0e, 0x66, 0x77, 0x31, 0x27, 0x2f, 0xbf, 0x90, 0x53, 0xf2,
    0x95, 0x8c, 0x86, 0x9d, 0xcd, 0x3e, 0xd1, 0x2a, 0x79, 0x15, 0x7d, 0x4f, 0x53, 0x79, 0x88, 0x5b,
    0xe8, 0x22, 0xc2, 0x6a, 0xfc, 0x97, 0xe5, 0x0d, 0xe6, 0xe9, 0x2b, 0x37, 0xb3, 0x8f, 0x1a, 0xee,
    0xe3, 0x60, 0xd3, 0xd8, 0xdd, 0x36, 0x44, 0xb3, 0x82, 0x41, 0x5d, 0x33, 0xc8, 0xdc, 0x78, 0xb7,
    0xa8, 0x14, 0x7c, 0xa4, 0x76, 0x7b, 0xf3, 0xc3, 0x8f, 0x33, 0x6f, 0x84, 0x74, 0xf8, 0xa1, 0x22,
    0x32, 0x30, 0xc6, 0xec, 0xda, 0x93, 0x6e, 0xbf, 0x8b, 0x47, 0x1f, 0x54, 0x27, 0xac, 0x32, 0xe1,
    0x2c, 0xe5, 0x09, 0x69, 0x86, 0x36, 0x3f, 0xa5, 0x8b, 0xe2, 0x60, 0xde, 0xf2, 0x97, 0x6b, 0x19,
    0xbf, 0x50, 0x97, 0x57, 0x52, 0xfd, 0xa4, 0x6f, 0x07, 0xd5, 0xd3, 0x9b, 0x50, 0x92, 0xcf, 0xb4,
    0x0d, 0xd9, 0x23, 0xff, 0xe4, 0xf6, 0xb4, 0xa6, 0xfd, 0xb6, 0x9a, 0x1b, 0x79, 0x55, 0x15, 0xab,
    0xd7, 0xac, 0x5d, 0x2f, 0xe7, 0x0d, 0xde, 0xd6, 0xbf, 0xc5, 0xad, 0x17, 0xb1, 0x1b, 0x6e, 0x87,
    0x64, 0xbd, 0xfb, 0xf7, 0x2e, 0x7f, 0x80, 0x23, 0x40, 0x90, 0x31, 0x63, 0xcc, 0x65, 0x3a, 0x6d,
    0x01, 0x5b, 0x7a, 0x31, 0x81, 0xe6, 0xa3, 0x56, 0xa3, 0xf7, 0x13, 0x66, 0x1e, 0xc3, 0xf5, 0xf8,
    0xb7, 0x49, 0xe0, 0xf2, 0x95, 0x59, 0x59, 0x76, 0xdf, 0xdf, 0xa0, 0x98, 0x8f, 0x91, 0xd1, 0x52,
    0x88, 0xba, 0x6d, 0xb5, 0xe7, 0x94, 0x68, 0x9c, 0x17, 0x7b, 0xce, 0x64, 0x03, 0x6e, 0xeb, 0x10,
    0xfc, 0xe9, 0xc6, 0x19, 0x73, 0x57, 0x27, 0x0e, 0x3b, 0xb7, 0xd1, 0xe1, 0x50, 0x75, 0x84, 0xd3,
    0xf4, 0xc7, 0x96, 0x3d, 0xe9, 0x02, 0x81, 0x81, 0x00, 0xeb, 0xc8, 0x68, 0x5b, 0x4c, 0xb3, 0x16,
    0x5b, 0x7c, 0x0c, 0x55, 0xe8, 0xaa, 0xce, 0x03, 0x1b, 0xab, 0x30, 0x3d, 0x83, 0xb4, 0xeb, 0x86,
    0x7f, 0x51, 0x8a, 0x5d, 0xa4, 0x8d, 0x8c, 0x34, 0x26, 0xf1, 0x45, 0x83, 0xf3, 0x7d, 0x8f, 0xe2,
    0xcc, 0x97, 0x6d, 0xf0, 0x11, 0xd1, 0x99, 0x20, 0x1b, 0xa7, 0x4b, 0x52, 0xda, 0xd5, 0x43, 0xe4,
    0x52, 0xcf, 0xcc, 0x27, 0x43, 0x7f, 0xbe, 0xd8, 0xc5, 0x7d, 0xea, 0xee, 0xd6, 0x96, 0xb2, 0xee,
    0xed, 0x64, 0xde, 0x57, 0xfa, 0xd0, 0x88, 0x81, 0x13, 0xe9, 0x37, 0x0f, 0xc5, 0x04, 0xb5, 0xa2,
    0x55, 0xfe, 0xcf, 0x76, 0x0e, 0xb6, 0x2d, 0x21, 0x60, 0x08, 0xf1, 0xb0, 0xc4, 0x4a, 0xb0, 0xcb,
    0x67, 0x96, 0x10, 0xfa, 0x5b, 0x91, 0xce, 0xbc, 0xaf, 0x8c, 0x6f, 0x72, 0x22, 0xc8, 0x53, 0x5e,
    0x7b, 0x3f, 0x44, 0xa0, 0x12, 0x9f, 0x5c, 0x95, 0xbf, 0x02, 0x81, 0x81, 0x00, 0xd9, 0xa6, 0x0a,
    0x63, 0xef, 0x20, 0xee, 0x79, 0x94, 0xd5, 0x9e, 0x95, 0x1a, 0x8e, 0xe4, 0x01, 0x91, 0xf1, 0x22,
    0x59, 0x8d, 0x32, 0x18, 0x76, 0xf3, 0x79, 0x56, 0x7f, 0x21, 0x1d, 0x78, 0x1a, 0xa2, 0xa9, 0x4f,
    0x75, 0x29, 0x98, 0xe9, 0x89, 0x07, 0x40, 0xf6, 0x93, 0x21, 0x19, 0x4f, 0x7d, 0x4a, 0xeb, 0xa2,
    0xfb, 0x65, 0x8e, 0x44, 0x14, 0x62, 0x12, 0xd9, 0x23, 0x10, 0x88, 0xa6, 0x02, 0x2b, 0x40, 0x68,
    0x21, 0xe2, 0x6c, 0x43, 0x35, 0xfb, 0x46, 0x69, 0x6d, 0x97, 0x05, 0x92, 0x40, 0xa7, 0x0b, 0x2b,
    0x3a, 0x74, 0xe8, 0x98, 0x70, 0xda, 0xc5, 0x5f, 0x47, 0xfe, 0xb9, 0x2c, 0x22, 0x11, 0x3e, 0x13,
    0x45, 0x71, 0xaa, 0xf9, 0x73, 0x7a, 0xfa, 0xa0, 0xe1, 0xfe, 0x5a, 0xaa, 0x16, 0x68, 0xdf, 0x63,
    0x36, 0x1e, 0x35, 0xa3, 0xe5, 0x44, 0xb4, 0x55, 0x02, 0xfd, 0x92, 0x80, 0x83, 0x02, 0x81, 0x80,
    0x2c, 0xd4, 0xbd, 0x2a, 0xe6, 0xe9, 0x82, 0x4d, 0xc0, 0xc7, 0x63, 0xaa, 0x4a, 0x97, 0xc3, 0x35,
    0x86, 0x96, 0x34, 0x8c, 0x0f, 0x61, 0x5d, 0x00, 0x66, 0x53, 0xa5, 0xbc, 0x7d, 0x01, 0x74, 0x85,
    0x17, 0x08, 0xfd, 0xae, 0xd5, 0x67, 0xff, 0x5a, 0xa1, 0x4c, 0x51, 0x02, 0x42, 0x55, 0x18, 0x2a,
    0xc9, 0xe3, 0x63, 0x8c, 0xa2, 0x52, 0x37, 0x5e, 0x9b, 0x8e, 0x18, 0xc5, 0x17, 0xcc, 0x04, 0xd1,
    0x80, 0x40, 0xa4, 0x4a, 0xfe, 0xfa, 0x64, 0xbd, 0x94, 0x99, 0x46, 0x27, 0x35, 0x71, 0x4f, 0x01,
    0xa7, 0x2d, 0x45, 0xfd, 0x53, 0x08, 0xea, 0x25, 0xe9, 0xbe, 0x2e, 0x97, 0x5b, 0x82, 0x37, 0x3f,
    0x58, 0x54, 0x04, 0x25, 0x3e, 0x82, 0x61, 0x1a, 0x80, 0x09, 0x18, 0x61, 0x42, 0xd7, 0x09, 0x3f,
    0x63, 0xb7, 0x68, 0xff, 0x3e, 0x11, 0xc3, 0xfc, 0x31, 0x2a, 0x6e, 0x39, 0x3c, 0x3d, 0xd1, 0x67,
    0x02, 0x81, 0x80, 0x33, 0xfd, 0x84, 0xc7, 0xe0, 0x6c, 0x66, 0x6a, 0xe6, 0x91, 0xac, 0xc3, 0x03,
    0x48, 0x14, 0xd1, 0x07, 0x32, 0xa9, 0xb8, 0xe8, 0x90, 0x89, 0xe5, 0x88, 0x3d, 0x78, 0xda, 0xff,
    0x67, 0x11, 0xb4, 0x93, 0x1c, 0x8c, 0x9d, 0x79, 0x25, 0x4c, 0xcb, 0xed, 0xce, 0xa7, 0xd7, 0xf7,
    0x75, 0x1b, 0x56, 0xdb, 0x99, 0xb4, 0x22, 0x07, 0x5d, 0x57, 0x87, 0xe2, 0xf1, 0x8b, 0xaa, 0xe3,
    0x9d, 0x30, 0xc2, 0x9d, 0xe0, 0x51, 0xbf, 0x9e, 0x5d, 0xac, 0x24, 0x6d, 0xf4, 0xa0, 0xe4, 0x8b,
    0xc9, 0xc9, 0xe8, 0xe5, 0xbe, 0x36, 0x42, 0x4d, 0x80, 0xee, 0x41, 0x2f, 0x11, 0x2c, 0xb4, 0x7e,
    0xf5, 0x6e, 0xc4, 0x68, 0x88, 0x02, 0x84, 0x79, 0x25, 0x95, 0x56, 0xef, 0x8e, 0x84, 0xf5, 0xd7,
    0x13, 0x83, 0x43, 0xbd, 0x23, 0x77, 0x88, 0x8a, 0xe8, 0xd7, 0x50, 0xc1, 0xfb, 0xad, 0xbe, 0xfc,
    0x21, 0x8d, 0xcf, 0x02, 0x81, 0x81, 0x00, 0xb8, 0xe2, 0x53, 0x04, 0x69, 0x7f, 0x2e, 0xe2, 0x33,
    0x9e, 0x0a, 0x23, 0x3e, 0x91, 0x06, 0xae, 0x67, 0x8c, 0x38, 0xa3, 0xdc, 0x23, 0x14, 0x76, 0x9c,
    0x0b, 0x41, 0x16, 0xb8, 0xee, 0xb0, 0x3a, 0x31, 0x23, 0x19, 0x57, 0xd0, 0x0f, 0x53, 0x3e, 0x49,
    0xa4, 0x1c, 0x09, 0x43, 0xb7, 0x3d, 0xfa, 0xef, 0x4b, 0xf5, 0x7a, 0xe5, 0x60, 0xda, 0xb4, 0x38,
    0xbb, 0x65, 0x0f, 0xf2, 0x75, 0x57, 0x15, 0x57, 0x05, 0x8a, 0x67, 0xaf, 0x09, 0xb2, 0xdd, 0xd1,
    0x19, 0x88, 0x72, 0x2f, 0x9f, 0x98, 0xe3, 0x9a, 0x52, 0xb7, 0xb1, 0x65, 0x43, 0x47, 0xb1, 0xec,
    0x4b, 0x60, 0x97, 0x82, 0xd9, 0xdb, 0x89, 0xf7, 0x83, 0x51, 0x42, 0x9b, 0xcd, 0xf0, 0x09, 0xd6,
    0x77, 0xb8, 0x7a, 0x29, 0xbf, 0xe8, 0x02, 0x63, 0x96, 0x4c, 0x54, 0x5d, 0xe8, 0xd0, 0x47, 0x7f,
    0x83, 0x8e, 0x15, 0x14, 0x29, 0x90, 0x42,
};

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long long got, long long want) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, got);
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%lld want=%lld\n", key, got, want);
        g_fails++;
    }
}

static void check_bool(const char *key, bool got, bool want) {
    check_int(key, got ? 1 : 0, want ? 1 : 0);
}

static void check_str(const char *key, const char *got, const char *want) {
    g_checks++;
    printf("CHECK %s: %s\n", key, got ? got : "<NULL>");
    if (!got || !want || strcmp(got, want) != 0) {
        fprintf(stderr, "FAIL %s: got=%s want=%s\n", key, got ? got : "<NULL>",
                want ? want : "<NULL>");
        g_fails++;
    }
}

static void check_cfstr(const char *key, CFStringRef got, const char *want) {
    char buf[256];
    const char *s = "<NULL>";
    if (got && CFGetTypeID(got) == CFStringGetTypeID()) {
        if (CFStringGetCString(got, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8))
            s = buf;
        else
            s = "<CONV_ERR>";
    }
    check_str(key, s, want);
}

static void bytes_to_hex(const uint8_t *bytes, size_t len, char *out, size_t out_cap) {
    static const char hex[] = "0123456789abcdef";
    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 2 < out_cap; i++) {
        out[pos++] = hex[bytes[i] >> 4];
        out[pos++] = hex[bytes[i] & 0x0f];
    }
    out[pos] = '\0';
}

static void check_data_hex(const char *key, CFTypeRef obj, const char *want_hex) {
    char buf[256];
    if (!obj || CFGetTypeID(obj) != CFDataGetTypeID()) {
        check_str(key, "<NOT_CFDATA>", want_hex);
        return;
    }
    CFDataRef d = (CFDataRef)obj;
    bytes_to_hex(CFDataGetBytePtr(d), (size_t)CFDataGetLength(d), buf, sizeof(buf));
    check_str(key, buf, want_hex);
}

static void check_error_domain(const char *key, CFErrorRef err, CFStringRef want_domain) {
    char got_buf[256];
    char want_buf[256];
    const char *g = "<NULL>";
    const char *w = "<NULL>";
    if (err) {
        CFStringRef dom = CFErrorGetDomain(err);
        if (dom &&
            CFStringGetCString(dom, got_buf, (CFIndex)sizeof(got_buf), kCFStringEncodingUTF8))
            g = got_buf;
    }
    if (want_domain &&
        CFStringGetCString(want_domain, want_buf, (CFIndex)sizeof(want_buf), kCFStringEncodingUTF8))
        w = want_buf;
    check_str(key, g, w);
}

static CFDataRef make_data_str(const char *s) {
    return CFDataCreate(kCFAllocatorDefault, (const UInt8 *)s, (CFIndex)strlen(s));
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);

    /* =========================================================================
     * 1. Exported string constants
     * ========================================================================= */
    check_cfstr("const_error_domain", kSecTransformErrorDomain,
                "com.apple.security.transforms.error");
    check_cfstr("const_input_attr", kSecTransformInputAttributeName, "INPUT");
    check_cfstr("const_output_attr", kSecTransformOutputAttributeName, "OUTPUT");
    check_cfstr("const_debug_attr", kSecTransformDebugAttributeName, "DEBUG");
    check_cfstr("const_name_attr", kSecTransformTransformName, "NAME");
    check_cfstr("const_abort_attr", kSecTransformAbortAttributeName, "ABORT");

    check_cfstr("const_digest_md5", kSecDigestMD5, "MD5 Digest");
    check_cfstr("const_digest_sha1", kSecDigestSHA1, "SHA1 Digest");
    check_cfstr("const_digest_sha2", kSecDigestSHA2, "SHA2 Digest Family");
    check_cfstr("const_digest_hmac_md5", kSecDigestHMACMD5, "HMAC-MD5");
    check_cfstr("const_digest_hmac_sha1", kSecDigestHMACSHA1, "HMAC-SHA1");
    check_cfstr("const_digest_hmac_sha2", kSecDigestHMACSHA2, "HMAC-SHA2 Digest Family");
    check_cfstr("const_digest_type_attr", kSecDigestTypeAttribute, "Digest Type");
    check_cfstr("const_digest_len_attr", kSecDigestLengthAttribute, "Digest Length");
    check_cfstr("const_digest_hmac_key_attr", kSecDigestHMACKeyAttribute, "HMAC Key");

    check_cfstr("const_base64_enc", kSecBase64Encoding, "base64");
    check_cfstr("const_base32_enc", kSecBase32Encoding, "base32");
    check_cfstr("const_zlib_enc", kSecZLibEncoding, "zlib");
    check_cfstr("const_encode_type_attr", kSecEncodeTypeAttribute, "EncodeType");
    check_cfstr("const_decode_type_attr", kSecDecodeTypeAttribute, "DecodeType");
    check_cfstr("const_key_attr", kSecKeyAttributeName, "KEY");
    check_cfstr("const_sig_attr", kSecSignatureAttributeName, "Signature");
    check_cfstr("const_input_is_attr", kSecInputIsAttributeName, "InputIs");
    check_cfstr("const_input_is_plain", kSecInputIsPlainText, "PlainText");
    check_cfstr("const_input_is_digest", kSecInputIsDigest, "Digest");
    check_cfstr("const_input_is_raw", kSecInputIsRaw, "Raw");

    /* =========================================================================
     * 2. Direct SecDigestTransformCreate (MD5, SHA1, SHA2-256/384/512, HMAC)
     *    & CFTypeID checks (after creating a transform so host type is initialized)
     * ========================================================================= */
    CFDataRef msg = make_data_str("The quick brown fox jumps over the lazy dog");
    CFErrorRef err = NULL;

    /* SHA1 */
    SecTransformRef d_sha1 = SecDigestTransformCreate(kSecDigestSHA1, 0, &err);
    check_bool("digest_sha1_created", d_sha1 != NULL && err == NULL, true);

    CFTypeID xf_tid = SecTransformGetTypeID();
    CFTypeID grp_tid = SecGroupTransformGetTypeID();
    CFTypeID dig_tid = SecDigestTransformGetTypeID();
    check_bool("typeid_xf_nonzero", xf_tid != 0, true);
    check_bool("typeid_grp_nonzero", grp_tid != 0, true);
    check_bool("typeid_dig_nonzero", dig_tid != 0, true);
    check_bool("typeid_dig_grp_distinct", dig_tid != grp_tid, true);
    check_bool("digest_sha1_typeid", d_sha1 && CFGetTypeID(d_sha1) == dig_tid, true);

    check_bool("digest_sha1_set_in",
               d_sha1 &&
                   SecTransformSetAttribute(d_sha1, kSecTransformInputAttributeName, msg, &err) &&
                   err == NULL,
               true);
    CFTypeRef out_sha1 = d_sha1 ? SecTransformExecute(d_sha1, &err) : NULL;
    check_bool("digest_sha1_err_null", err == NULL, true);
    check_data_hex("digest_sha1_val", out_sha1, "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12");
    if (out_sha1)
        CFRelease(out_sha1);
    if (d_sha1)
        CFRelease(d_sha1);

    /* MD5 */
    SecTransformRef d_md5 = SecDigestTransformCreate(kSecDigestMD5, 0, &err);
    check_bool("digest_md5_created", d_md5 != NULL && err == NULL, true);
    if (d_md5)
        SecTransformSetAttribute(d_md5, kSecTransformInputAttributeName, msg, &err);
    CFTypeRef out_md5 = d_md5 ? SecTransformExecute(d_md5, &err) : NULL;
    check_data_hex("digest_md5_val", out_md5, "9e107d9d372bb6826bd81d3542a419d6");
    if (out_md5)
        CFRelease(out_md5);
    if (d_md5)
        CFRelease(d_md5);

    /* SHA2-256 */
    SecTransformRef d_256 = SecDigestTransformCreate(kSecDigestSHA2, 256, &err);
    check_bool("digest_sha256_created", d_256 != NULL && err == NULL, true);
    if (d_256)
        SecTransformSetAttribute(d_256, kSecTransformInputAttributeName, msg, &err);
    CFTypeRef out_256 = d_256 ? SecTransformExecute(d_256, &err) : NULL;
    check_data_hex("digest_sha256_val", out_256,
                   "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
    if (out_256)
        CFRelease(out_256);
    if (d_256)
        CFRelease(d_256);

    /* SHA2-384 */
    SecTransformRef d_384 = SecDigestTransformCreate(kSecDigestSHA2, 384, &err);
    check_bool("digest_sha384_created", d_384 != NULL && err == NULL, true);
    if (d_384)
        SecTransformSetAttribute(d_384, kSecTransformInputAttributeName, msg, &err);
    CFTypeRef out_384 = d_384 ? SecTransformExecute(d_384, &err) : NULL;
    check_data_hex("digest_sha384_val", out_384,
                   "ca737f1014a48f4c0b6dd43cb177b0afd9e5169367544c494011e3317dbf9a509cb1e5dc1e85a94"
                   "1bbee3d7f2afbc9b1");
    if (out_384)
        CFRelease(out_384);
    if (d_384)
        CFRelease(d_384);

    /* SHA2-512 */
    SecTransformRef d_512 = SecDigestTransformCreate(kSecDigestSHA2, 512, &err);
    check_bool("digest_sha512_created", d_512 != NULL && err == NULL, true);
    if (d_512)
        SecTransformSetAttribute(d_512, kSecTransformInputAttributeName, msg, &err);
    CFTypeRef out_512 = d_512 ? SecTransformExecute(d_512, &err) : NULL;
    check_data_hex("digest_sha512_val", out_512,
                   "07e547d9586f6a73f73fbac0435ed76951218fb7d0c8d788a309d785436bbb642e93a252a954f23"
                   "912547d1e8a3b5ed6e1bfd7097821233fa0538f3db854fee6");
    if (out_512)
        CFRelease(out_512);
    if (d_512)
        CFRelease(d_512);

    /* HMAC-SHA1 and HMAC-SHA256 */
    CFDataRef hkey = make_data_str("key");
    SecTransformRef d_hmac1 = SecDigestTransformCreate(kSecDigestHMACSHA1, 0, &err);
    check_bool("digest_hmac_sha1_created", d_hmac1 != NULL && err == NULL, true);
    if (d_hmac1) {
        SecTransformSetAttribute(d_hmac1, kSecDigestHMACKeyAttribute, hkey, &err);
        SecTransformSetAttribute(d_hmac1, kSecTransformInputAttributeName, msg, &err);
    }
    CFTypeRef out_hmac1 = d_hmac1 ? SecTransformExecute(d_hmac1, &err) : NULL;
    check_data_hex("digest_hmac_sha1_val", out_hmac1, "de7c9b85b8b78aa6bc8a7a36f70a90701c9db4d9");
    if (out_hmac1)
        CFRelease(out_hmac1);
    if (d_hmac1)
        CFRelease(d_hmac1);

    SecTransformRef d_hmac256 = SecDigestTransformCreate(kSecDigestHMACSHA2, 256, &err);
    check_bool("digest_hmac_sha256_created", d_hmac256 != NULL && err == NULL, true);
    if (d_hmac256) {
        SecTransformSetAttribute(d_hmac256, kSecDigestHMACKeyAttribute, hkey, &err);
        SecTransformSetAttribute(d_hmac256, kSecTransformInputAttributeName, msg, &err);
    }
    CFTypeRef out_hmac256 = d_hmac256 ? SecTransformExecute(d_hmac256, &err) : NULL;
    check_data_hex("digest_hmac_sha256_val", out_hmac256,
                   "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8");
    if (out_hmac256)
        CFRelease(out_hmac256);
    if (d_hmac256)
        CFRelease(d_hmac256);
    CFRelease(hkey);

    /* =========================================================================
     * 3. Encode / Decode round-trip (Base64 & ZLib) in SecGroupTransformRef
     * ========================================================================= */
    SecTransformRef b64e = SecEncodeTransformCreate(kSecBase64Encoding, &err);
    SecTransformRef b64d = SecDecodeTransformCreate(kSecBase64Encoding, &err);
    SecGroupTransformRef b64_grp = SecTransformCreateGroupTransform();
    check_bool("group_created", b64_grp != NULL, true);
    check_bool("group_typeid", b64_grp && CFGetTypeID(b64_grp) == grp_tid, true);
    if (b64e && b64d && b64_grp) {
        SecTransformSetAttribute(b64e, kSecTransformInputAttributeName, msg, &err);
        SecGroupTransformRef conn =
            SecTransformConnectTransforms(b64e, kSecTransformOutputAttributeName, b64d,
                                          kSecTransformInputAttributeName, b64_grp, &err);
        check_bool("b64_connect_ok", conn == b64_grp && err == NULL, true);
        CFTypeRef roundtrip = SecTransformExecute(b64_grp, &err);
        check_bool("b64_roundtrip_match",
                   roundtrip && CFGetTypeID(roundtrip) == CFDataGetTypeID() &&
                       CFEqual(roundtrip, msg),
                   true);
        if (roundtrip)
            CFRelease(roundtrip);
    }
    if (b64e)
        CFRelease(b64e);
    if (b64d)
        CFRelease(b64d);
    if (b64_grp)
        CFRelease(b64_grp);

    /* ZLib encode -> decode in a group */
    SecTransformRef ze = SecEncodeTransformCreate(kSecZLibEncoding, &err);
    SecTransformRef zd = SecDecodeTransformCreate(kSecZLibEncoding, &err);
    SecGroupTransformRef z_grp = SecTransformCreateGroupTransform();
    if (ze && zd && z_grp) {
        SecTransformSetAttribute(ze, kSecTransformInputAttributeName, msg, &err);
        SecTransformConnectTransforms(ze, kSecTransformOutputAttributeName, zd,
                                      kSecTransformInputAttributeName, z_grp, &err);
        CFTypeRef z_rt = SecTransformExecute(z_grp, &err);
        check_bool("zlib_roundtrip_match",
                   z_rt && err == NULL && CFGetTypeID(z_rt) == CFDataGetTypeID() &&
                       CFEqual(z_rt, msg),
                   true);
        if (z_rt)
            CFRelease(z_rt);
    }
    if (ze)
        CFRelease(ze);
    if (zd)
        CFRelease(zd);
    if (z_grp)
        CFRelease(z_grp);

    /* =========================================================================
     * 4. SecTransformCreateReadTransformWithReadStream
     *    - Empty memory stream (standalone + connected to SHA256)
     *    - Small memory stream (standalone + connected to SHA1)
     *    - Multi-chunk (>64 KiB) file stream connected to SHA256
     * ========================================================================= */
    const uint8_t empty_buf[1] = {0};
    CFReadStreamRef rs_empty =
        CFReadStreamCreateWithBytesNoCopy(kCFAllocatorDefault, empty_buf, 0, kCFAllocatorNull);
    SecTransformRef rt_empty = SecTransformCreateReadTransformWithReadStream(rs_empty);
    check_bool("read_tx_empty_created", rt_empty != NULL, true);
    check_bool("read_tx_empty_typeid_nonzero", rt_empty && CFGetTypeID(rt_empty) != 0, true);
    CFTypeRef out_empty = rt_empty ? SecTransformExecute(rt_empty, &err) : NULL;
    check_bool("read_tx_empty_err_null", err == NULL, true);
    check_bool("read_tx_empty_is_data", out_empty && CFGetTypeID(out_empty) == CFDataGetTypeID(),
               true);
    check_int("read_tx_empty_len",
              (out_empty && CFGetTypeID(out_empty) == CFDataGetTypeID())
                  ? (long long)CFDataGetLength((CFDataRef)out_empty)
                  : -1,
              0);
    if (out_empty)
        CFRelease(out_empty);
    if (rt_empty)
        CFRelease(rt_empty);
    if (rs_empty)
        CFRelease(rs_empty);

    /* Empty memory stream -> SHA256 group */
    CFReadStreamRef rs_empty2 =
        CFReadStreamCreateWithBytesNoCopy(kCFAllocatorDefault, empty_buf, 0, kCFAllocatorNull);
    SecTransformRef rt_empty2 = SecTransformCreateReadTransformWithReadStream(rs_empty2);
    SecTransformRef d_empty256 = SecDigestTransformCreate(kSecDigestSHA2, 256, &err);
    SecGroupTransformRef g_empty = SecTransformCreateGroupTransform();
    SecTransformConnectTransforms(rt_empty2, kSecTransformOutputAttributeName, d_empty256,
                                  kSecTransformInputAttributeName, g_empty, &err);
    CFTypeRef out_empty256 = SecTransformExecute(g_empty, &err);
    check_bool("read_tx_empty_sha256_err_null", err == NULL, true);
    check_data_hex("read_tx_empty_sha256_val", out_empty256,
                   "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    if (out_empty256)
        CFRelease(out_empty256);
    CFRelease(g_empty);
    CFRelease(d_empty256);
    CFRelease(rt_empty2);
    CFRelease(rs_empty2);

    /* Small memory stream standalone */
    const char *small_str = "The quick brown fox jumps over the lazy dog";
    CFReadStreamRef rs_small =
        CFReadStreamCreateWithBytesNoCopy(kCFAllocatorDefault, (const UInt8 *)small_str,
                                          (CFIndex)strlen(small_str), kCFAllocatorNull);
    SecTransformRef rt_small = SecTransformCreateReadTransformWithReadStream(rs_small);
    CFTypeRef out_small = rt_small ? SecTransformExecute(rt_small, &err) : NULL;
    check_bool("read_tx_small_err_null", err == NULL, true);
    check_bool("read_tx_small_match",
               out_small && CFGetTypeID(out_small) == CFDataGetTypeID() && CFEqual(out_small, msg),
               true);
    if (out_small)
        CFRelease(out_small);
    if (rt_small)
        CFRelease(rt_small);
    if (rs_small)
        CFRelease(rs_small);

    /* Small memory stream -> SHA1 group */
    CFReadStreamRef rs_small2 =
        CFReadStreamCreateWithBytesNoCopy(kCFAllocatorDefault, (const UInt8 *)small_str,
                                          (CFIndex)strlen(small_str), kCFAllocatorNull);
    SecTransformRef rt_small2 = SecTransformCreateReadTransformWithReadStream(rs_small2);
    SecTransformRef d_small_sha1 = SecDigestTransformCreate(kSecDigestSHA1, 0, &err);
    SecGroupTransformRef g_small = SecTransformCreateGroupTransform();
    SecTransformConnectTransforms(rt_small2, kSecTransformOutputAttributeName, d_small_sha1,
                                  kSecTransformInputAttributeName, g_small, &err);
    CFTypeRef out_small_sha1 = SecTransformExecute(g_small, &err);
    check_bool("read_tx_small_sha1_err_null", err == NULL, true);
    check_data_hex("read_tx_small_sha1_val", out_small_sha1,
                   "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12");
    if (out_small_sha1)
        CFRelease(out_small_sha1);
    CFRelease(g_small);
    CFRelease(d_small_sha1);
    CFRelease(rt_small2);
    CFRelease(rs_small2);

    /* Multi-chunk (>64 KiB = 100,000 bytes) file CFReadStreamRef -> SHA256 group */
    const size_t big_len = 100000;
    uint8_t *big_buf = (uint8_t *)malloc(big_len);
    for (size_t i = 0; i < big_len; i++)
        big_buf[i] = (uint8_t)((i * 31 + 17) & 0xff);

    char tmp_path[] = "/tmp/sectransform_big_XXXXXX";
    int fd = mkstemp(tmp_path);
    check_bool("big_tmp_file_created", fd >= 0, true);
    if (fd >= 0) {
        size_t written = 0;
        while (written < big_len) {
            ssize_t w = write(fd, big_buf + written, big_len - written);
            if (w <= 0)
                break;
            written += (size_t)w;
        }
        close(fd);
    }

    /* Reference direct SHA256 of big_buf */
    CFDataRef big_data = CFDataCreate(kCFAllocatorDefault, big_buf, (CFIndex)big_len);
    SecTransformRef d_big_ref = SecDigestTransformCreate(kSecDigestSHA2, 256, &err);
    SecTransformSetAttribute(d_big_ref, kSecTransformInputAttributeName, big_data, &err);
    CFTypeRef out_big_ref = SecTransformExecute(d_big_ref, &err);
    char big_ref_hex[128] = {0};
    if (out_big_ref && CFGetTypeID(out_big_ref) == CFDataGetTypeID()) {
        bytes_to_hex(CFDataGetBytePtr((CFDataRef)out_big_ref),
                     (size_t)CFDataGetLength((CFDataRef)out_big_ref), big_ref_hex,
                     sizeof(big_ref_hex));
    }

    CFURLRef file_url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)tmp_path, (CFIndex)strlen(tmp_path), false);
    CFReadStreamRef rs_file = CFReadStreamCreateWithFile(kCFAllocatorDefault, file_url);
    SecTransformRef rt_file = SecTransformCreateReadTransformWithReadStream(rs_file);
    SecTransformRef d_file_sha256 = SecDigestTransformCreate(kSecDigestSHA2, 256, &err);
    SecGroupTransformRef g_file = SecTransformCreateGroupTransform();
    SecTransformConnectTransforms(rt_file, kSecTransformOutputAttributeName, d_file_sha256,
                                  kSecTransformInputAttributeName, g_file, &err);
    CFTypeRef out_file_sha256 = SecTransformExecute(g_file, &err);
    check_bool("read_tx_file_big_err_null", err == NULL, true);
    check_data_hex("read_tx_file_big_sha256", out_file_sha256, big_ref_hex);
    if (out_file_sha256)
        CFRelease(out_file_sha256);
    CFRelease(g_file);
    CFRelease(d_file_sha256);
    CFRelease(rt_file);
    CFRelease(rs_file);

    /* =========================================================================
     * 5. SecSignTransformCreate + SecVerifyTransformCreate
     *    - Direct valid / tampered data / tampered sig
     *    - Group pipeline: file CFReadStreamRef -> SecVerifyTransformCreate
     *      (Sparkle / app-updater pattern)
     * ========================================================================= */
    CFDataRef key_der =
        CFDataCreate(kCFAllocatorDefault, kTestRSAPrivDER, (CFIndex)sizeof(kTestRSAPrivDER));
    int key_bits = 2048;
    CFNumberRef bits_num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &key_bits);
    const void *kkeys[3] = {kSecAttrKeyType, kSecAttrKeyClass, kSecAttrKeySizeInBits};
    const void *kvals[3] = {kSecAttrKeyTypeRSA, kSecAttrKeyClassPrivate, bits_num};
    CFDictionaryRef kparams =
        CFDictionaryCreate(kCFAllocatorDefault, kkeys, kvals, 3, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFRelease(bits_num);

    err = NULL;
    SecKeyRef priv_key = SecKeyCreateWithData(key_der, kparams, &err);
    CFRelease(kparams);
    CFRelease(key_der);
    check_bool("rsa_priv_key_created", priv_key != NULL && err == NULL, true);
    SecKeyRef pub_key = priv_key ? SecKeyCopyPublicKey(priv_key) : NULL;
    check_bool("rsa_pub_key_copied", pub_key != NULL, true);

    int sha256_bits = 256;
    CFNumberRef sha256_num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &sha256_bits);

    /* Direct sign of big_data with SHA2-256 */
    err = NULL;
    SecTransformRef sign_tx = priv_key ? SecSignTransformCreate(priv_key, &err) : NULL;
    check_bool("sign_tx_created", sign_tx != NULL && err == NULL, true);
    CFTypeRef sig_obj = NULL;
    if (sign_tx && err == NULL) {
        SecTransformSetAttribute(sign_tx, kSecDigestTypeAttribute, kSecDigestSHA2, &err);
        SecTransformSetAttribute(sign_tx, kSecDigestLengthAttribute, sha256_num, &err);
        SecTransformSetAttribute(sign_tx, kSecTransformInputAttributeName, big_data, &err);
        sig_obj = SecTransformExecute(sign_tx, &err);
    }
    check_bool("sign_tx_exec_ok",
               sig_obj != NULL && err == NULL && CFGetTypeID(sig_obj) == CFDataGetTypeID() &&
                   CFDataGetLength((CFDataRef)sig_obj) == 256,
               true);
    if (err) {
        CFRelease(err);
        err = NULL;
    }
    if (sign_tx)
        CFRelease(sign_tx);

    /* Direct verify: valid */
    err = NULL;
    SecTransformRef ver_ok =
        (pub_key && sig_obj) ? SecVerifyTransformCreate(pub_key, (CFDataRef)sig_obj, &err) : NULL;
    check_bool("verify_direct_created", ver_ok != NULL && err == NULL, true);
    CFTypeRef ver_ok_res = NULL;
    if (ver_ok && err == NULL) {
        SecTransformSetAttribute(ver_ok, kSecDigestTypeAttribute, kSecDigestSHA2, &err);
        SecTransformSetAttribute(ver_ok, kSecDigestLengthAttribute, sha256_num, &err);
        SecTransformSetAttribute(ver_ok, kSecTransformInputAttributeName, big_data, &err);
        ver_ok_res = SecTransformExecute(ver_ok, &err);
    }
    check_bool("verify_direct_valid_true", ver_ok_res == kCFBooleanTrue && err == NULL, true);
    if (err) {
        CFRelease(err);
        err = NULL;
    }
    if (ver_ok_res)
        CFRelease(ver_ok_res);
    if (ver_ok)
        CFRelease(ver_ok);

    /* Direct verify: tampered data */
    CFMutableDataRef bad_data = CFDataCreateMutableCopy(kCFAllocatorDefault, 0, big_data);
    CFDataGetMutableBytePtr(bad_data)[0] ^= 0xff;
    err = NULL;
    SecTransformRef ver_bad_data =
        (pub_key && sig_obj) ? SecVerifyTransformCreate(pub_key, (CFDataRef)sig_obj, &err) : NULL;
    CFTypeRef ver_bd_res = NULL;
    if (ver_bad_data && err == NULL) {
        SecTransformSetAttribute(ver_bad_data, kSecDigestTypeAttribute, kSecDigestSHA2, &err);
        SecTransformSetAttribute(ver_bad_data, kSecDigestLengthAttribute, sha256_num, &err);
        SecTransformSetAttribute(ver_bad_data, kSecTransformInputAttributeName, bad_data, &err);
        ver_bd_res = SecTransformExecute(ver_bad_data, &err);
    }
    check_bool("verify_direct_tampered_data_false", ver_bd_res == kCFBooleanFalse && err == NULL,
               true);
    if (err) {
        CFRelease(err);
        err = NULL;
    }
    if (ver_bd_res)
        CFRelease(ver_bd_res);
    if (ver_bad_data)
        CFRelease(ver_bad_data);
    CFRelease(bad_data);

    /* Direct verify: tampered signature */
    CFMutableDataRef bad_sig =
        sig_obj ? CFDataCreateMutableCopy(kCFAllocatorDefault, 0, (CFDataRef)sig_obj) : NULL;
    if (bad_sig && CFDataGetLength(bad_sig) > 10)
        CFDataGetMutableBytePtr(bad_sig)[10] ^= 0x01;
    err = NULL;
    SecTransformRef ver_bad_sig =
        (pub_key && bad_sig) ? SecVerifyTransformCreate(pub_key, bad_sig, &err) : NULL;
    CFTypeRef ver_bs_res = NULL;
    if (ver_bad_sig && err == NULL) {
        SecTransformSetAttribute(ver_bad_sig, kSecDigestTypeAttribute, kSecDigestSHA2, &err);
        SecTransformSetAttribute(ver_bad_sig, kSecDigestLengthAttribute, sha256_num, &err);
        SecTransformSetAttribute(ver_bad_sig, kSecTransformInputAttributeName, big_data, &err);
        ver_bs_res = SecTransformExecute(ver_bad_sig, &err);
    }
    check_bool("verify_direct_tampered_sig_false", ver_bs_res == kCFBooleanFalse && err == NULL,
               true);
    if (err) {
        CFRelease(err);
        err = NULL;
    }
    if (ver_bs_res)
        CFRelease(ver_bs_res);
    if (ver_bad_sig)
        CFRelease(ver_bad_sig);

    /* Group pipeline: CFReadStreamRef (file) -> SecVerifyTransformCreate (valid) */
    err = NULL;
    CFReadStreamRef rs_ver = CFReadStreamCreateWithFile(kCFAllocatorDefault, file_url);
    SecTransformRef rt_ver = SecTransformCreateReadTransformWithReadStream(rs_ver);
    SecTransformRef ver_grp_tx =
        (pub_key && sig_obj) ? SecVerifyTransformCreate(pub_key, (CFDataRef)sig_obj, &err) : NULL;
    CFTypeRef g_ver_res = NULL;
    if (rt_ver && ver_grp_tx && err == NULL) {
        SecTransformSetAttribute(ver_grp_tx, kSecDigestTypeAttribute, kSecDigestSHA2, &err);
        SecTransformSetAttribute(ver_grp_tx, kSecDigestLengthAttribute, sha256_num, &err);
        SecGroupTransformRef g_ver = SecTransformCreateGroupTransform();
        SecTransformConnectTransforms(rt_ver, kSecTransformOutputAttributeName, ver_grp_tx,
                                      kSecTransformInputAttributeName, g_ver, &err);
        g_ver_res = SecTransformExecute(g_ver, &err);
        CFRelease(g_ver);
    }
    check_bool("verify_stream_group_valid_true", g_ver_res == kCFBooleanTrue && err == NULL, true);
    if (err) {
        CFRelease(err);
        err = NULL;
    }
    if (g_ver_res)
        CFRelease(g_ver_res);
    if (ver_grp_tx)
        CFRelease(ver_grp_tx);
    if (rt_ver)
        CFRelease(rt_ver);
    CFRelease(rs_ver);

    /* Group pipeline: CFReadStreamRef (file) -> SecVerifyTransformCreate (tampered sig) */
    err = NULL;
    CFReadStreamRef rs_ver2 = CFReadStreamCreateWithFile(kCFAllocatorDefault, file_url);
    SecTransformRef rt_ver2 = SecTransformCreateReadTransformWithReadStream(rs_ver2);
    SecTransformRef ver_grp_bad =
        (pub_key && bad_sig) ? SecVerifyTransformCreate(pub_key, bad_sig, &err) : NULL;
    CFTypeRef g_ver2_res = NULL;
    if (rt_ver2 && ver_grp_bad && err == NULL) {
        SecTransformSetAttribute(ver_grp_bad, kSecDigestTypeAttribute, kSecDigestSHA2, &err);
        SecTransformSetAttribute(ver_grp_bad, kSecDigestLengthAttribute, sha256_num, &err);
        SecGroupTransformRef g_ver2 = SecTransformCreateGroupTransform();
        SecTransformConnectTransforms(rt_ver2, kSecTransformOutputAttributeName, ver_grp_bad,
                                      kSecTransformInputAttributeName, g_ver2, &err);
        g_ver2_res = SecTransformExecute(g_ver2, &err);
        CFRelease(g_ver2);
    }
    check_bool("verify_stream_group_tampered_sig_false",
               g_ver2_res == kCFBooleanFalse && err == NULL, true);
    if (err) {
        CFRelease(err);
        err = NULL;
    }
    if (g_ver2_res)
        CFRelease(g_ver2_res);
    if (ver_grp_bad)
        CFRelease(ver_grp_bad);
    if (rt_ver2)
        CFRelease(rt_ver2);
    CFRelease(rs_ver2);

    if (bad_sig)
        CFRelease(bad_sig);
    if (sig_obj)
        CFRelease(sig_obj);
    CFRelease(sha256_num);
    if (pub_key)
        CFRelease(pub_key);
    if (priv_key)
        CFRelease(priv_key);

    /* Cleanup temp file */
    unlink(tmp_path);
    CFRelease(file_url);
    if (out_big_ref)
        CFRelease(out_big_ref);
    CFRelease(d_big_ref);
    CFRelease(big_data);
    free(big_buf);

    /* =========================================================================
     * 6. Error-path parity
     * ========================================================================= */
    /* Invalid digest type */
    err = NULL;
    SecTransformRef d_bad_alg = SecDigestTransformCreate(CFSTR("NotADigest"), 0, &err);
    check_bool("err_bad_digest_alg_null", d_bad_alg == NULL, true);
    check_bool("err_bad_digest_alg_err", err != NULL, true);
    check_error_domain("err_bad_digest_alg_domain", err, kSecTransformErrorDomain);
    check_int("err_bad_digest_alg_code", err ? (long long)CFErrorGetCode(err) : -1,
              kSecTransformErrorInvalidAlgorithm);
    if (err)
        CFRelease(err);
    if (d_bad_alg)
        CFRelease(d_bad_alg);

    /* Invalid digest length for SHA2 */
    err = NULL;
    SecTransformRef d_bad_len = SecDigestTransformCreate(kSecDigestSHA2, 123, &err);
    check_bool("err_bad_digest_len_null", d_bad_len == NULL, true);
    check_bool("err_bad_digest_len_err", err != NULL, true);
    check_error_domain("err_bad_digest_len_domain", err, kSecTransformErrorDomain);
    check_int("err_bad_digest_len_code", err ? (long long)CFErrorGetCode(err) : -1,
              kSecTransformErrorInvalidLength);
    if (err)
        CFRelease(err);
    if (d_bad_len)
        CFRelease(d_bad_len);

    /* Invalid encode type */
    err = NULL;
    SecTransformRef enc_bad = SecEncodeTransformCreate(CFSTR("NotAnEncoding"), &err);
    check_bool("err_bad_encode_null", enc_bad == NULL, true);
    check_bool("err_bad_encode_err", err != NULL, true);
    check_error_domain("err_bad_encode_domain", err, kSecTransformErrorDomain);
    check_int("err_bad_encode_code", err ? (long long)CFErrorGetCode(err) : -1,
              kSecTransformErrorInvalidInput);
    if (err)
        CFRelease(err);
    if (enc_bad)
        CFRelease(enc_bad);

    /* Execute digest without setting input */
    err = NULL;
    SecTransformRef d_no_in = SecDigestTransformCreate(kSecDigestSHA1, 0, &err);
    CFTypeRef out_no_in = d_no_in ? SecTransformExecute(d_no_in, &err) : NULL;
    check_bool("err_digest_no_input_null", out_no_in == NULL, true);
    check_bool("err_digest_no_input_err", err != NULL, true);
    check_error_domain("err_digest_no_input_domain", err, kSecTransformErrorDomain);
    check_int("err_digest_no_input_code", err ? (long long)CFErrorGetCode(err) : -1,
              kSecTransformErrorMissingParameter);
    if (err)
        CFRelease(err);
    if (out_no_in)
        CFRelease(out_no_in);
    if (d_no_in)
        CFRelease(d_no_in);

    /* Execute digest with wrong input type (CFString instead of CFData) */
    err = NULL;
    SecTransformRef d_bad_type = SecDigestTransformCreate(kSecDigestSHA1, 0, &err);
    SecTransformSetAttribute(d_bad_type, kSecTransformInputAttributeName, CFSTR("not_data"), &err);
    CFTypeRef out_bad_type = d_bad_type ? SecTransformExecute(d_bad_type, &err) : NULL;
    check_bool("err_digest_bad_type_null", out_bad_type == NULL, true);
    check_bool("err_digest_bad_type_err", err != NULL, true);
    check_error_domain("err_digest_bad_type_domain", err, kSecTransformErrorDomain);
    check_int("err_digest_bad_type_code", err ? (long long)CFErrorGetCode(err) : -1,
              kSecTransformErrorInvalidType);
    if (err)
        CFRelease(err);
    if (out_bad_type)
        CFRelease(out_bad_type);
    if (d_bad_type)
        CFRelease(d_bad_type);

    /* Connect NULL transforms */
    err = NULL;
    SecGroupTransformRef g_bad = SecTransformConnectTransforms(
        NULL, kSecTransformOutputAttributeName, NULL, kSecTransformInputAttributeName, NULL, &err);
    check_bool("err_connect_null_is_null", g_bad == NULL, true);
    check_bool("err_connect_null_err", err != NULL, true);
    check_error_domain("err_connect_null_domain", err, kSecTransformErrorDomain);
    check_int("err_connect_null_code", err ? (long long)CFErrorGetCode(err) : -1,
              kSecTransformErrorMissingParameter);
    if (err)
        CFRelease(err);
    if (g_bad)
        CFRelease(g_bad);

    /* Execute NULL transform */
    err = NULL;
    CFTypeRef out_null_xf = SecTransformExecute(NULL, &err);
    check_bool("err_exec_null_is_null", out_null_xf == NULL, true);
    check_bool("err_exec_null_err", err != NULL, true);
    check_error_domain("err_exec_null_domain", err, kSecTransformErrorDomain);
    check_int("err_exec_null_code", err ? (long long)CFErrorGetCode(err) : -1,
              kSecTransformInvalidArgument);
    if (err)
        CFRelease(err);
    if (out_null_xf)
        CFRelease(out_null_xf);

    CFRelease(msg);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-SECTRANSFORM-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}

#pragma clang diagnostic pop
