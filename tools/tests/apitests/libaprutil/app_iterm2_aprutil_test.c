/* SPDX-License-Identifier: MPL-2.0
 *
 * app_iterm2_aprutil_test.c -- macOS-clean differential parity probe for
 * /usr/lib/libaprutil-1.0.dylib (APP-ITERM2-APRUTIL-1).
 */

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int apr_base64_encode_len(int len);
extern int apr_base64_encode(char *coded_dst, const char *plain_src, int len_plain_src);
extern int apr_base64_encode_binary(char *coded_dst, const unsigned char *plain_src,
                                    int len_plain_src);
extern int apr_base64_decode_len(const char *coded_src);
extern int apr_base64_decode(char *plain_dst, const char *coded_src);
extern int apr_base64_decode_binary(unsigned char *plain_dst, const char *coded_src);

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    int ok = cond ? 1 : 0;
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, ok);
}

int main(void) {
    static const char *const k_syms[] = {
        "apr_base64_encode_len", "apr_base64_encode", "apr_base64_encode_binary",
        "apr_base64_decode_len", "apr_base64_decode", "apr_base64_decode_binary",
    };

    void *handle = dlopen("/usr/lib/libaprutil-1.0.dylib", RTLD_NOW);
    int dlopen_ok = (handle != NULL);
    size_t i;

    for (i = 0; i < sizeof(k_syms) / sizeof(k_syms[0]); i++) {
        if (handle == NULL || dlsym(handle, k_syms[i]) == NULL) {
            dlopen_ok = 0;
        }
    }
    check("dlopen_dlsym_libaprutil_6", dlopen_ok);

    /* apr_base64_encode_len exact values */
    check("encode_len_0", apr_base64_encode_len(0) == 1);
    check("encode_len_1", apr_base64_encode_len(1) == 5);
    check("encode_len_2", apr_base64_encode_len(2) == 5);
    check("encode_len_3", apr_base64_encode_len(3) == 5);
    check("encode_len_4", apr_base64_encode_len(4) == 9);
    check("encode_len_5", apr_base64_encode_len(5) == 9);
    check("encode_len_6", apr_base64_encode_len(6) == 9);
    check("encode_len_7", apr_base64_encode_len(7) == 13);
    check("encode_len_256", apr_base64_encode_len(256) == 345);

    /* RFC 4648 test vectors: encode & encode_binary + exact return length & NUL */
    {
        static const struct {
            const char *name;
            const char *plain;
            const char *expected;
        } k_vecs[] = {
            {"rfc_empty", "", ""},
            {"rfc_f", "f", "Zg=="},
            {"rfc_fo", "fo", "Zm8="},
            {"rfc_foo", "foo", "Zm9v"},
            {"rfc_foob", "foob", "Zm9vYg=="},
            {"rfc_fooba", "fooba", "Zm9vYmE="},
            {"rfc_foobar", "foobar", "Zm9vYmFy"},
        };

        for (i = 0; i < sizeof(k_vecs) / sizeof(k_vecs[0]); i++) {
            char dst1[32];
            char dst2[32];
            int plen = (int)strlen(k_vecs[i].plain);
            int elen = (int)strlen(k_vecs[i].expected) + 1;
            int r1;
            int r2;

            memset(dst1, 0x5A, sizeof(dst1));
            memset(dst2, 0x5A, sizeof(dst2));
            r1 = apr_base64_encode(dst1, k_vecs[i].plain, plen);
            r2 = apr_base64_encode_binary(dst2, (const unsigned char *)k_vecs[i].plain, plen);

            check(k_vecs[i].name, r1 == elen && r2 == elen && r1 == apr_base64_encode_len(plen) &&
                                      dst1[r1 - 1] == '\0' && dst2[r2 - 1] == '\0' &&
                                      strcmp(dst1, k_vecs[i].expected) == 0 &&
                                      strcmp(dst2, k_vecs[i].expected) == 0 && dst1[r1] == 0x5A &&
                                      dst2[r2] == 0x5A);
        }
    }

    /* Full 0x00..0xFF binary roundtrip + canary checks */
    {
        unsigned char raw[256];
        char encoded[512];
        unsigned char dec_bin[300];
        char dec_str[300];
        int enc_len;
        int dec_max;
        int dec_bin_len;
        int dec_str_len;

        for (i = 0; i < 256; i++) {
            raw[i] = (unsigned char)i;
        }

        memset(encoded, 0x5A, sizeof(encoded));
        enc_len = apr_base64_encode_binary(encoded, raw, 256);
        check("binary_256_encode_len", enc_len == apr_base64_encode_len(256) && enc_len == 345 &&
                                           encoded[344] == '\0' && encoded[345] == 0x5A);

        dec_max = apr_base64_decode_len(encoded);
        check("binary_256_decode_len", dec_max == 259);

        memset(dec_bin, 0xAA, sizeof(dec_bin));
        dec_bin_len = apr_base64_decode_binary(dec_bin, encoded);
        check("binary_256_decode_binary",
              dec_bin_len == 256 && memcmp(dec_bin, raw, 256) == 0 && dec_bin[256] == 0xAA);

        memset(dec_str, 0x55, sizeof(dec_str));
        dec_str_len = apr_base64_decode(dec_str, encoded);
        check("binary_256_decode_nul", dec_str_len == 256 && memcmp(dec_str, raw, 256) == 0 &&
                                           dec_str[256] == '\0' && dec_str[257] == 0x55);
    }

    /* Edge cases: padding, unpadded, embedded non-base64/whitespace/high-bit terminators */
    {
        static const struct {
            const char *name;
            const char *coded;
            int exp_decode_len;
            int exp_len;
            const char *exp_bytes;
        } k_dec[] = {
            {"dec_empty", "", 1, 0, ""},
            {"dec_pad2", "Zg==", 4, 1, "f"},
            {"dec_pad1", "Zm8=", 4, 2, "fo"},
            {"dec_pad0", "Zm9v", 4, 3, "foo"},
            {"dec_foobar", "Zm9vYmFy", 7, 6, "foobar"},
            {"dec_term_newline", "Zm9v\nYmFy", 4, 3, "foo"},
            {"dec_term_space", "Zm9v YmFy", 4, 3, "foo"},
            {"dec_term_bang", "Zm9v!YmFy", 4, 3, "foo"},
            {"dec_term_highbit", "Zm9v\x80YmFy", 4, 3, "foo"},
            {"dec_unpadded_2", "Zg", 4, 1, "f"},
            {"dec_unpadded_3", "Zm8", 4, 2, "fo"},
            {"dec_single_char", "Z", 4, 0, ""},
            {"dec_only_eq", "==", 1, 0, ""},
            {"dec_trailing_eq", "Zm9v==", 4, 3, "foo"},
            {"dec_mid_eq", "Zg=a", 4, 1, "f"},
        };

        for (i = 0; i < sizeof(k_dec) / sizeof(k_dec[0]); i++) {
            unsigned char out_bin[32];
            char out_str[32];
            int dl = apr_base64_decode_len(k_dec[i].coded);
            int r_bin;
            int r_str;

            memset(out_bin, 0xAA, sizeof(out_bin));
            memset(out_str, 0x55, sizeof(out_str));
            r_bin = apr_base64_decode_binary(out_bin, k_dec[i].coded);
            r_str = apr_base64_decode(out_str, k_dec[i].coded);

            check(k_dec[i].name,
                  dl == k_dec[i].exp_decode_len && r_bin == k_dec[i].exp_len &&
                      r_str == k_dec[i].exp_len &&
                      (k_dec[i].exp_len == 0 ||
                       (memcmp(out_bin, k_dec[i].exp_bytes, (size_t)k_dec[i].exp_len) == 0 &&
                        memcmp(out_str, k_dec[i].exp_bytes, (size_t)k_dec[i].exp_len) == 0)) &&
                      out_bin[r_bin] == 0xAA && out_str[r_str] == '\0' &&
                      out_str[r_str + 1] == 0x55);
        }
    }

    if (handle != NULL) {
        dlclose(handle);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-ITERM2-APRUTIL-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
