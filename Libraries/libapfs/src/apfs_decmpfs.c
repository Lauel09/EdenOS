/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Freestanding com.apple.decmpfs parser & chunked resource-fork decoder
 * (types 3/4 zlib, 7/8 LZVN, 11/12 LZFSE). Dispatches decompression through
 * caller-bound apfs_ops_t hooks (reusing in-tree contrib/lzfse & Libraries/zlib).
 */

#include "apfs_internal.h"

static bool decmpfs_decompress_rsrc(apfs_volume_t *vol, uint32_t ctype,
                                    const uint8_t *rsrc, size_t rlen,
                                    uint8_t *out, uint64_t out_sz) {
    const apfs_ops_t *ops = &vol->nx->ops;

    /* Direct single-buffer LZFSE decode if magic starts with 'bvx' */
    if (ctype == APFS_DECMPFS_TYPE_LZFSE_RSRC && rlen >= 4 &&
        apfs_memcmp(rsrc, "bvx", 3) == 0 && ops->lzfse_decode) {
        size_t got = 0;
        if (ops->lzfse_decode(ops->user_ctx, out, (size_t)out_sz, rsrc, rlen, &got) == APFS_OK &&
            got == (size_t)out_sz) {
            return true;
        }
    }

    /* Parse Apple Resource Fork header if present */
    const uint8_t *tbl = rsrc;
    size_t tbl_len = rlen;
    if (rlen >= 260) {
        uint32_t data_off = apfs_rd_be32(rsrc + 0);
        uint32_t data_len = apfs_rd_be32(rsrc + 8);
        if (data_off == 256U && (uint64_t)data_off + data_len <= rlen && data_len >= 8U) {
            uint32_t rdata_len = apfs_rd_be32(rsrc + data_off);
            if ((uint64_t)rdata_len + 4U <= data_len) {
                tbl     = rsrc + data_off + 4U;
                tbl_len = rdata_len;
            }
        }
    }

    if (ctype == APFS_DECMPFS_TYPE_ZLIB_RSRC) {
        if (tbl_len < 4) return false;
        uint32_t nblocks = apfs_rd_le32(tbl);
        if (nblocks == 0 || 4ULL + (uint64_t)nblocks * 8ULL > tbl_len) return false;
        size_t pos = 0;
        for (uint32_t i = 0; i < nblocks && pos < out_sz; i++) {
            uint32_t boff = apfs_rd_le32(tbl + 4U + (size_t)i * 8U);
            uint32_t bsz  = apfs_rd_le32(tbl + 8U + (size_t)i * 8U);
            if ((uint64_t)boff + bsz > tbl_len || bsz == 0) return false;
            const uint8_t *chunk = tbl + boff;
            size_t avail = (size_t)(out_sz - pos);
            if (chunk[0] == 0xFFU) {
                size_t raw = bsz - 1U;
                if (raw > avail) raw = avail;
                apfs_memcpy(out + pos, chunk + 1, raw);
                pos += raw;
            } else {
                if (!ops->inflate) return false;
                size_t got = 0;
                if (ops->inflate(ops->user_ctx, out + pos, avail, chunk, bsz, &got) != APFS_OK) {
                    return false;
                }
                pos += got;
            }
        }
        return pos == out_sz;
    }

    /* LZVN (type 8) / LZFSE (type 12) resource fork: table of u32 LE offsets */
    if (tbl_len < 8) return false;
    uint32_t first_off = apfs_rd_le32(tbl);
    if (first_off < 8U || (first_off & 3U) != 0 || first_off > tbl_len) return false;
    uint32_t nblocks = (first_off / 4U) - 1U;
    size_t pos = 0;

    for (uint32_t i = 0; i < nblocks && pos < out_sz; i++) {
        uint32_t boff = apfs_rd_le32(tbl + (size_t)i * 4U);
        uint32_t bend = apfs_rd_le32(tbl + ((size_t)i + 1U) * 4U);
        if (bend < boff || bend > tbl_len) return false;
        size_t bsz = bend - boff;
        if (bsz == 0) continue;
        const uint8_t *chunk = tbl + boff;
        size_t avail = (size_t)(out_sz - pos);

        if (ctype == APFS_DECMPFS_TYPE_LZVN_RSRC) {
            if (chunk[0] == 0x06U) {
                size_t raw = bsz - 1U;
                if (raw > avail) raw = avail;
                apfs_memcpy(out + pos, chunk + 1, raw);
                pos += raw;
            } else {
                if (!ops->lzvn_decode) return false;
                size_t got = 0;
                if (ops->lzvn_decode(ops->user_ctx, out + pos, avail, chunk, bsz, &got) != APFS_OK) {
                    return false;
                }
                pos += got;
            }
        } else {
            if (chunk[0] == 0xFFU) {
                size_t raw = bsz - 1U;
                if (raw > avail) raw = avail;
                apfs_memcpy(out + pos, chunk + 1, raw);
                pos += raw;
            } else {
                if (!ops->lzfse_decode) return false;
                size_t got = 0;
                if (ops->lzfse_decode(ops->user_ctx, out + pos, avail, chunk, bsz, &got) != APFS_OK ||
                    got == 0) {
                    return false;
                }
                pos += got;
            }
        }
    }
    return pos == out_sz;
}

bool apfs_decmpfs_is_compressed(apfs_volume_t *vol, uint64_t ino, uint64_t *out_uncomp_size) {
    if (!vol) return false;
    uint8_t *xd = NULL;
    size_t xlen = 0;
    if (apfs_read_xattr_internal(vol, ino, "com.apple.decmpfs", &xd, &xlen) != APFS_OK) {
        return false;
    }
    bool ok = false;
    if (xlen >= 16 && apfs_rd_le32(xd) == APFS_DECMPFS_MAGIC) {
        if (out_uncomp_size) *out_uncomp_size = apfs_rd_le64(xd + 8);
        ok = true;
    }
    apfs_free(&vol->nx->ops, xd);
    return ok;
}

int apfs_decmpfs_read(apfs_volume_t *vol, uint64_t ino, uint64_t offset,
                      void *buf, size_t len, size_t *out_read) {
    if (!vol || (!buf && len > 0)) return APFS_ERR_INVAL;
    if (out_read) *out_read = 0;

    uint8_t *xd = NULL;
    size_t xlen = 0;
    int rc = apfs_read_xattr_internal(vol, ino, "com.apple.decmpfs", &xd, &xlen);
    if (rc != APFS_OK) return rc;
    if (xlen < 16 || apfs_rd_le32(xd) != APFS_DECMPFS_MAGIC) {
        apfs_free(&vol->nx->ops, xd);
        return APFS_ERR_CORRUPT;
    }

    uint32_t ctype = apfs_rd_le32(xd + 4);
    uint64_t usz   = apfs_rd_le64(xd + 8);
    if (usz > 128ULL * 1024ULL * 1024ULL) {
        apfs_free(&vol->nx->ops, xd);
        return APFS_ERR_RANGE;
    }

    uint8_t *out = (uint8_t *)apfs_zalloc(&vol->nx->ops, usz ? (size_t)usz : 1U);
    if (!out) {
        apfs_free(&vol->nx->ops, xd);
        return APFS_ERR_NOMEM;
    }

    const apfs_ops_t *ops = &vol->nx->ops;
    bool ok = false;

    if (usz == 0) {
        ok = true;
    } else if (ctype == APFS_DECMPFS_TYPE_ZLIB_ATTR && xlen > 16) {
        if (xd[16] == 0xFFU) {
            if (xlen - 17U >= usz) { apfs_memcpy(out, xd + 17, (size_t)usz); ok = true; }
        } else if (ops->inflate) {
            size_t got = 0;
            if (ops->inflate(ops->user_ctx, out, (size_t)usz, xd + 16, xlen - 16U, &got) == APFS_OK &&
                got == usz) {
                ok = true;
            }
        }
    } else if (ctype == APFS_DECMPFS_TYPE_LZVN_ATTR && xlen > 16) {
        if (xd[16] == 0x06U) {
            if (xlen - 17U >= usz) { apfs_memcpy(out, xd + 17, (size_t)usz); ok = true; }
        } else if (ops->lzvn_decode) {
            size_t got = 0;
            if (ops->lzvn_decode(ops->user_ctx, out, (size_t)usz, xd + 16, xlen - 16U, &got) == APFS_OK &&
                got == usz) {
                ok = true;
            }
        }
    } else if (ctype == APFS_DECMPFS_TYPE_LZFSE_ATTR && xlen > 16) {
        if (xd[16] == 0xFFU) {
            if (xlen - 17U >= usz) { apfs_memcpy(out, xd + 17, (size_t)usz); ok = true; }
        } else if (ops->lzfse_decode) {
            size_t got = 0;
            if (ops->lzfse_decode(ops->user_ctx, out, (size_t)usz, xd + 16, xlen - 16U, &got) == APFS_OK &&
                got == usz) {
                ok = true;
            }
        }
    } else if (ctype == APFS_DECMPFS_TYPE_ZLIB_RSRC ||
               ctype == APFS_DECMPFS_TYPE_LZVN_RSRC ||
               ctype == APFS_DECMPFS_TYPE_LZFSE_RSRC) {
        uint8_t *rsrc = NULL;
        size_t rlen = 0;
        if (apfs_read_xattr_internal(vol, ino, "com.apple.ResourceFork", &rsrc, &rlen) == APFS_OK) {
            ok = decmpfs_decompress_rsrc(vol, ctype, rsrc, rlen, out, usz);
            apfs_free(&vol->nx->ops, rsrc);
        }
    }

    apfs_free(&vol->nx->ops, xd);
    if (!ok) {
        apfs_free(&vol->nx->ops, out);
        return APFS_ERR_CORRUPT;
    }

    if (offset < usz && len > 0) {
        size_t avail = (size_t)(usz - offset);
        if (avail > len) avail = len;
        apfs_memcpy(buf, out + offset, avail);
        if (out_read) *out_read = avail;
    }
    apfs_free(&vol->nx->ops, out);
    return APFS_OK;
}
