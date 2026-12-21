/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Userspace codec binding helper for libapfs com.apple.decmpfs support.
 * Directly reuses in-tree Libraries/zlib (Zlib) and contrib/lzfse (BSD-3-Clause)
 * with zero duplication.
 */

#ifndef LIBAPFS_APFS_CODECS_H
#define LIBAPFS_APFS_CODECS_H

#include <apfs/apfs.h>
#include <lzfse.h>
#include <lzvn_decode_base.h>
#include <zlib.h>
#include <string.h>

static int apfs_codec_zlib_inflate(void *ctx, uint8_t *dst, size_t dst_cap,
                                   const uint8_t *src, size_t src_len,
                                   size_t *out_len) {
    (void)ctx;
    uLongf dlen = (uLongf)dst_cap;
    int rc = uncompress(dst, &dlen, src, (uLong)src_len);
    if (rc != Z_OK) return APFS_ERR_CORRUPT;
    if (out_len) *out_len = (size_t)dlen;
    return APFS_OK;
}

static int apfs_codec_lzvn_decode(void *ctx, uint8_t *dst, size_t dst_cap,
                                  const uint8_t *src, size_t src_len,
                                  size_t *out_len) {
    (void)ctx;
    lzvn_decoder_state st;
    memset(&st, 0, sizeof(st));
    st.src       = src;
    st.src_end   = src + src_len;
    st.dst       = dst;
    st.dst_begin = dst;
    st.dst_end   = dst + dst_cap;
    lzvn_decode(&st);
    if (out_len) *out_len = (size_t)(st.dst - dst);
    return APFS_OK;
}

static int apfs_codec_lzfse_decode(void *ctx, uint8_t *dst, size_t dst_cap,
                                   const uint8_t *src, size_t src_len,
                                   size_t *out_len) {
    (void)ctx;
    size_t got = lzfse_decode_buffer(dst, dst_cap, src, src_len, NULL);
    if (got == 0 && dst_cap > 0) return APFS_ERR_CORRUPT;
    if (out_len) *out_len = got;
    return APFS_OK;
}

static inline void apfs_ops_bind_in_tree_codecs(apfs_ops_t *ops) {
    if (!ops) return;
    ops->inflate      = apfs_codec_zlib_inflate;
    ops->lzvn_decode  = apfs_codec_lzvn_decode;
    ops->lzfse_decode = apfs_codec_lzfse_decode;
}

#endif /* LIBAPFS_APFS_CODECS_H */
