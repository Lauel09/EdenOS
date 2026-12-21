/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Apple APFS Fletcher-64 checksum, freestanding memory/string helpers,
 * and verified block I/O primitives.
 */

#include "apfs_internal.h"

/* =========================================================================
 * Freestanding Memory & String Primitives (Zero libc/POSIX Dependency)
 * ========================================================================= */

void *apfs_memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) {
        d[i] = s[i];
    }
    return dst;
}

void *apfs_memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) return dst;
    if (d < s) {
        for (size_t i = 0; i < n; i++) d[i] = s[i];
    } else {
        for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
    }
    return dst;
}

void *apfs_memset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    uint8_t v = (uint8_t)c;
    for (size_t i = 0; i < n; i++) {
        d[i] = v;
    }
    return dst;
}

int apfs_memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *p = (const uint8_t *)a;
    const uint8_t *q = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (p[i] != q[i]) return (int)p[i] - (int)q[i];
    }
    return 0;
}

size_t apfs_strlen(const char *s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

int apfs_strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

int apfs_strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i] || a[i] == '\0') {
            return (int)(uint8_t)a[i] - (int)(uint8_t)b[i];
        }
    }
    return 0;
}

/* =========================================================================
 * Exact Apple APFS Fletcher-64 Checksum (Apple APFS Reference 2020-06-22)
 * ========================================================================= */

uint64_t apfs_fletcher64_compute(const uint8_t *blk, size_t block_size) {
    if (!blk || block_size < 16 || (block_size & 3U) != 0) return 0;

    uint64_t sum1 = 0;
    uint64_t sum2 = 0;
    const uint64_t mod = 0xFFFFFFFFULL;

    /* Skip first 8 bytes (o_cksum field) */
    for (size_t off = 8; off < block_size; off += 4) {
        uint32_t word = apfs_rd_le32(blk + off);
        sum1 = (sum1 + (uint64_t)word) % mod;
        sum2 = (sum2 + sum1) % mod;
    }

    uint64_t check1 = mod - ((sum1 + sum2) % mod);
    uint64_t check2 = mod - ((sum1 + check1) % mod);

    return (check2 << 32) | check1;
}

bool apfs_fletcher64_verify(const uint8_t *blk, size_t block_size) {
    if (!blk || block_size < 16 || (block_size & 3U) != 0) return false;
    uint64_t stored = apfs_rd_le64(blk);
    uint64_t calc   = apfs_fletcher64_compute(blk, block_size);
    return stored == calc;
}

void apfs_fletcher64_stamp(uint8_t *blk, size_t block_size) {
    if (!blk || block_size < 16 || (block_size & 3U) != 0) return;
    uint64_t cksum = apfs_fletcher64_compute(blk, block_size);
    apfs_wr_le64(blk, cksum);
}

/* =========================================================================
 * Block I/O Wrappers (Mandatory Checksum Verification & Stamping)
 * ========================================================================= */

int apfs_read_raw_block(const apfs_ops_t *ops, uint64_t part_offset,
                        uint32_t block_size, uint64_t paddr, uint8_t *buf) {
    if (!ops || !ops->read || !buf || block_size == 0) return APFS_ERR_INVAL;
    if (paddr > (UINT64_MAX - part_offset) / block_size) return APFS_ERR_RANGE;
    int rc = ops->read(ops->user_ctx, part_offset + paddr * (uint64_t)block_size, buf, block_size);
    return (rc == 0) ? APFS_OK : APFS_ERR_IO;
}

int apfs_write_raw_block(const apfs_ops_t *ops, uint64_t part_offset,
                         uint32_t block_size, uint64_t paddr, const uint8_t *buf) {
    if (!ops || !ops->write || !buf || block_size == 0) return APFS_ERR_INVAL;
    if (paddr > (UINT64_MAX - part_offset) / block_size) return APFS_ERR_RANGE;
    int rc = ops->write(ops->user_ctx, part_offset + paddr * (uint64_t)block_size, buf, block_size);
    return (rc == 0) ? APFS_OK : APFS_ERR_IO;
}

int apfs_read_obj_block(const apfs_ops_t *ops, uint64_t part_offset,
                        uint32_t block_size, uint64_t paddr, uint8_t *buf) {
    int rc = apfs_read_raw_block(ops, part_offset, block_size, paddr, buf);
    if (rc != APFS_OK) return rc;
    if (!apfs_fletcher64_verify(buf, block_size)) return APFS_ERR_CKSUM;
    return APFS_OK;
}

int apfs_write_obj_block(const apfs_ops_t *ops, uint64_t part_offset,
                         uint32_t block_size, uint64_t paddr, uint8_t *buf) {
    if (!buf || block_size < 32) return APFS_ERR_INVAL;
    apfs_fletcher64_stamp(buf, block_size);
    return apfs_write_raw_block(ops, part_offset, block_size, paddr, buf);
}
