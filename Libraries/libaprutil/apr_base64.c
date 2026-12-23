/* SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.
 * The ASF licenses this file to You under the Apache License, Version 2.0
 * (the "License"); you may not use this file except in compliance with
 * the License.  You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * Based on Apache Portable Runtime Utility Library (APR-util)
 * encoding/apr_base64.c.
 */

#include "apr_base64.h"

#include <stddef.h>

/* ASCII -> 6-bit value lookup table; 64 marks any non-base64 terminator. */
static const unsigned char pr2six[256] = {
    /* 0x00 .. 0x0F */
    64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
    /* 0x10 .. 0x1F */
    64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
    /* 0x20 .. 0x2F: '+' = 62, '/' = 63 */
    64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 62, 64, 64, 64, 63,
    /* 0x30 .. 0x3F: '0'-'9' = 52..61 */
    52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 64, 64, 64, 64, 64, 64,
    /* 0x40 .. 0x4F: 'A'-'O' = 0..14 */
    64, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14,
    /* 0x50 .. 0x5F: 'P'-'Z' = 15..25 */
    15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 64, 64, 64, 64, 64,
    /* 0x60 .. 0x6F: 'a'-'o' = 26..40 */
    64, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
    /* 0x70 .. 0x7F: 'p'-'z' = 41..51 */
    41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 64, 64, 64, 64, 64,
    /* 0x80 .. 0xFF */
    64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
    64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
    64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
    64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
    64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
    64, 64, 64, 64, 64, 64, 64, 64};

static const char basis_64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

APU_DECLARE(int) apr_base64_decode_len(const char *bufcoded) {
    const unsigned char *bufin = (const unsigned char *)bufcoded;
    size_t nprbytes;

    while (pr2six[*(bufin++)] <= 63) {
    }

    nprbytes = (size_t)(bufin - (const unsigned char *)bufcoded) - 1U;
    return (int)((((nprbytes + 3U) / 4U) * 3U) + 1U);
}

APU_DECLARE(int) apr_base64_decode(char *bufplain, const char *bufcoded) {
    int len = apr_base64_decode_binary((unsigned char *)bufplain, bufcoded);
    bufplain[len] = '\0';
    return len;
}

APU_DECLARE(int) apr_base64_decode_binary(unsigned char *bufplain, const char *bufcoded) {
    const unsigned char *bufin = (const unsigned char *)bufcoded;
    unsigned char *bufout = bufplain;
    size_t nprbytes;
    size_t nbytesdecoded;

    while (pr2six[*(bufin++)] <= 63) {
    }

    nprbytes = (size_t)(bufin - (const unsigned char *)bufcoded) - 1U;
    nbytesdecoded = ((nprbytes + 3U) / 4U) * 3U;

    bufin = (const unsigned char *)bufcoded;
    while (nprbytes > 4U) {
        *(bufout++) = (unsigned char)(((unsigned int)pr2six[bufin[0]] << 2) |
                                      ((unsigned int)pr2six[bufin[1]] >> 4));
        *(bufout++) = (unsigned char)(((unsigned int)pr2six[bufin[1]] << 4) |
                                      ((unsigned int)pr2six[bufin[2]] >> 2));
        *(bufout++) =
            (unsigned char)(((unsigned int)pr2six[bufin[2]] << 6) | (unsigned int)pr2six[bufin[3]]);
        bufin += 4;
        nprbytes -= 4U;
    }

    if (nprbytes > 1U) {
        *(bufout++) = (unsigned char)(((unsigned int)pr2six[bufin[0]] << 2) |
                                      ((unsigned int)pr2six[bufin[1]] >> 4));
    }
    if (nprbytes > 2U) {
        *(bufout++) = (unsigned char)(((unsigned int)pr2six[bufin[1]] << 4) |
                                      ((unsigned int)pr2six[bufin[2]] >> 2));
    }
    if (nprbytes > 3U) {
        *(bufout++) =
            (unsigned char)(((unsigned int)pr2six[bufin[2]] << 6) | (unsigned int)pr2six[bufin[3]]);
    }

    nbytesdecoded -= (4U - nprbytes) & 3U;
    return (int)nbytesdecoded;
}

APU_DECLARE(int) apr_base64_encode_len(int len) {
    return ((len + 2) / 3 * 4) + 1;
}

APU_DECLARE(int) apr_base64_encode_binary(char *encoded, const unsigned char *string, int len) {
    int i;
    char *p = encoded;

    for (i = 0; i < len - 2; i += 3) {
        *p++ = basis_64[(string[i] >> 2) & 0x3FU];
        *p++ = basis_64[((string[i] & 0x03U) << 4) | ((unsigned int)(string[i + 1] & 0xF0U) >> 4)];
        *p++ =
            basis_64[((string[i + 1] & 0x0FU) << 2) | ((unsigned int)(string[i + 2] & 0xC0U) >> 6)];
        *p++ = basis_64[string[i + 2] & 0x3FU];
    }

    if (i < len) {
        *p++ = basis_64[(string[i] >> 2) & 0x3FU];
        if (i == (len - 1)) {
            *p++ = basis_64[(string[i] & 0x03U) << 4];
            *p++ = '=';
        } else {
            *p++ =
                basis_64[((string[i] & 0x03U) << 4) | ((unsigned int)(string[i + 1] & 0xF0U) >> 4)];
            *p++ = basis_64[(string[i + 1] & 0x0FU) << 2];
        }
        *p++ = '=';
    }

    *p++ = '\0';
    return (int)(p - encoded);
}

APU_DECLARE(int) apr_base64_encode(char *encoded, const char *string, int len) {
    return apr_base64_encode_binary(encoded, (const unsigned char *)string, len);
}
