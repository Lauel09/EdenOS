/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * LZFSE and raw LZVN decompression for CoreUI, on top of the upstream decoder
 * in contrib/lzfse (liblzfse.a).
 */

#include "lzfse.h"

#include "lzvn_decode_base.h" /* contrib/lzfse/src; also lzfse_internal.h */

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

cui_comp_status_t cui_lzvn_decode(const uint8_t *src, size_t src_len,
                                  uint8_t *dst, size_t dst_cap,
                                  size_t *out_written) {
    if (!src || !dst || !out_written) {
        return CUI_COMP_ERR_INVALID_ARG;
    }

    lzvn_decoder_state s;
    memset(&s, 0, sizeof(s));
    s.src = src;
    s.src_end = src + src_len;
    s.dst = dst;
    s.dst_begin = dst;
    s.dst_end = dst + dst_cap;
    lzvn_decode(&s);

    if (s.end_of_stream) {
        *out_written = (size_t)(s.dst - dst);
        return CUI_COMP_OK;
    }
    /* lzvn_decode() has no status: it stops where it cannot go on. */
    if (s.dst == s.dst_end) {
        return CUI_COMP_ERR_DST_TOO_SMALL;
    }
    return s.src == s.src_end ? CUI_COMP_ERR_TRUNCATED : CUI_COMP_ERR_CORRUPT;
}

cui_comp_status_t cui_lzfse_decode(const uint8_t *src, size_t src_len,
                                   uint8_t *dst, size_t dst_cap,
                                   size_t *out_written) {
    if (!src || !dst || !out_written) {
        return CUI_COMP_ERR_INVALID_ARG;
    }

    /* lzfse_decode_buffer() cannot tell "full" from "exact fit"; the state API
       can.  The state holds a whole literal block, too big for a stack. */
    lzfse_decoder_state *s = (lzfse_decoder_state *)calloc(1, sizeof(*s));
    if (!s) {
        return CUI_COMP_ERR_NO_MEM;
    }
    s->src = src;
    s->src_begin = src;
    s->src_end = src + src_len;
    s->dst = dst;
    s->dst_begin = dst;
    s->dst_end = dst + dst_cap;
    int status = lzfse_decode(s);
    size_t written = (size_t)(s->dst - dst);
    free(s);

    switch (status) {
        case LZFSE_STATUS_OK:
            *out_written = written;
            return CUI_COMP_OK;
        case LZFSE_STATUS_DST_FULL:
            return CUI_COMP_ERR_DST_TOO_SMALL;
        case LZFSE_STATUS_SRC_EMPTY:
            return CUI_COMP_ERR_TRUNCATED;
        default:
            return CUI_COMP_ERR_CORRUPT;
    }
}

/* Every LZFSE block starts with "bvx" and a type byte. */
static bool has_lzfse_magic(const uint8_t *src, size_t src_len) {
    return src_len >= 4u && memcmp(src, "bvx", 3) == 0 &&
           memchr("-n12$", src[3], 5) != NULL;
}

cui_comp_status_t cui_decompress_auto_alloc(const uint8_t *src, size_t src_len,
                                            size_t expected_hint,
                                            uint8_t **out_buf,
                                            size_t *out_len) {
    if (!src || !out_buf || !out_len) {
        return CUI_COMP_ERR_INVALID_ARG;
    }
    *out_buf = NULL;
    *out_len = 0u;

    bool is_lzfse = has_lzfse_magic(src, src_len);
    size_t cap = expected_hint > 0u ? expected_hint : (src_len * 4u + 1024u);
    if (cap < 256u) {
        cap = 256u;
    }
    const size_t max_cap = 256u * 1024u * 1024u;

    for (;;) {
        uint8_t *buf = (uint8_t *)malloc(cap);
        if (!buf) {
            return CUI_COMP_ERR_NO_MEM;
        }
        size_t written = 0u;
        cui_comp_status_t st =
            is_lzfse ? cui_lzfse_decode(src, src_len, buf, cap, &written)
                     : cui_lzvn_decode(src, src_len, buf, cap, &written);
        if (st == CUI_COMP_OK) {
            *out_buf = buf;
            *out_len = written;
            return CUI_COMP_OK;
        }
        free(buf);
        if (st != CUI_COMP_ERR_DST_TOO_SMALL || cap >= max_cap) {
            return st;
        }
        cap = cap > max_cap / 2u ? max_cap : cap * 2u;
    }
}
