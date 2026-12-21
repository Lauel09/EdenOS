/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * APFS CRC32C UTF-8 filename hashing, Unicode case-folding, and NFD canonical
 * normalization using static tables generated from in-tree Libraries/ICU.
 */

#include "apfs_internal.h"
#include "apfs_unicode_table.h"

/* =========================================================================
 * CRC32C (Castagnoli, polynomial 0x82F63B78)
 * ========================================================================= */

uint32_t apfs_crc32c(uint32_t init_crc, const uint8_t *data, size_t len) {
    uint32_t crc = init_crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (0x82F63B78U & mask);
        }
    }
    return crc;
}

/* =========================================================================
 * UTF-8 Decoder & Static Table Lookups
 * ========================================================================= */

static size_t apfs_utf8_decode_one(const uint8_t *s, size_t len, uint32_t *out_cp) {
    if (len == 0) { *out_cp = 0; return 0; }
    uint8_t b0 = s[0];
    if (b0 < 0x80U) {
        *out_cp = b0;
        return 1;
    } else if ((b0 & 0xE0U) == 0xC0U && len >= 2 && (s[1] & 0xC0U) == 0x80U) {
        uint32_t cp = ((uint32_t)(b0 & 0x1FU) << 6) | (uint32_t)(s[1] & 0x3FU);
        if (cp >= 0x80U) { *out_cp = cp; return 2; }
    } else if ((b0 & 0xF0U) == 0xE0U && len >= 3 &&
               (s[1] & 0xC0U) == 0x80U && (s[2] & 0xC0U) == 0x80U) {
        uint32_t cp = ((uint32_t)(b0 & 0x0FU) << 12) |
                      ((uint32_t)(s[1] & 0x3FU) << 6) |
                      (uint32_t)(s[2] & 0x3FU);
        if (cp >= 0x800U && !(cp >= 0xD800U && cp <= 0xDFFFU)) {
            *out_cp = cp;
            return 3;
        }
    } else if ((b0 & 0xF8U) == 0xF0U && len >= 4 &&
               (s[1] & 0xC0U) == 0x80U && (s[2] & 0xC0U) == 0x80U &&
               (s[3] & 0xC0U) == 0x80U) {
        uint32_t cp = ((uint32_t)(b0 & 0x07U) << 18) |
                      ((uint32_t)(s[1] & 0x3FU) << 12) |
                      ((uint32_t)(s[2] & 0x3FU) << 6) |
                      (uint32_t)(s[3] & 0x3FU);
        if (cp >= 0x10000U && cp <= 0x10FFFFU) {
            *out_cp = cp;
            return 4;
        }
    }
    /* Invalid byte: pass through as raw byte to stay deterministic */
    *out_cp = (uint32_t)b0;
    return 1;
}

static uint32_t apfs_case_fold_cp(uint32_t cp) {
    if (cp >= 'A' && cp <= 'Z') return cp + 32U;
    if (cp < 0x80U) return cp;

    size_t lo = 0;
    size_t hi = sizeof(g_apfs_cf_table) / sizeof(g_apfs_cf_table[0]);
    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        uint32_t s = g_apfs_cf_table[mid].src;
        if (s == cp) return g_apfs_cf_table[mid].dst;
        if (s < cp) lo = mid + 1;
        else hi = mid;
    }
    return cp;
}

static uint8_t apfs_ccc_lookup(uint32_t cp) {
    if (cp < 0x0300U || cp > 0xFFFFU) return 0;
    size_t lo = 0;
    size_t hi = sizeof(g_apfs_ccc_table) / sizeof(g_apfs_ccc_table[0]);
    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        uint16_t k = g_apfs_ccc_table[mid].cp;
        if (k == (uint16_t)cp) return g_apfs_ccc_table[mid].ccc;
        if (k < (uint16_t)cp) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

static bool apfs_nfd_lookup(uint32_t cp, uint32_t *d0, uint32_t *d1) {
    if (cp < 0x00C0U || cp > 0xFFFFU) return false;
    size_t lo = 0;
    size_t hi = sizeof(g_apfs_nfd_table) / sizeof(g_apfs_nfd_table[0]);
    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        uint16_t k = g_apfs_nfd_table[mid].src;
        if (k == (uint16_t)cp) {
            *d0 = g_apfs_nfd_table[mid].d0;
            *d1 = g_apfs_nfd_table[mid].d1;
            return true;
        }
        if (k < (uint16_t)cp) lo = mid + 1;
        else hi = mid;
    }
    return false;
}

/* Iterative canonical NFD decomposition + optional case folding into UTF-32 buffer */
static size_t apfs_normalize_utf32(const char *name, size_t name_len,
                                   bool case_insensitive,
                                   uint32_t *out, size_t out_cap) {
    const uint8_t *p = (const uint8_t *)name;
    size_t pos = 0;
    size_t n = 0;

    while (pos < name_len && n < out_cap) {
        uint32_t cp = 0;
        size_t adv = apfs_utf8_decode_one(p + pos, name_len - pos, &cp);
        if (adv == 0) break;
        pos += adv;
        if (cp == 0) break;

        if (case_insensitive) {
            cp = apfs_case_fold_cp(cp);
        }

        /* Algorithmic Hangul syllable decomposition (U+AC00..U+D7A3) */
        if (cp >= 0xAC00U && cp <= 0xD7A3U) {
            uint32_t s_index = cp - 0xAC00U;
            uint32_t l = 0x1100U + s_index / 588U;
            uint32_t v = 0x1161U + (s_index % 588U) / 28U;
            uint32_t t = s_index % 28U;
            if (n < out_cap) out[n++] = l;
            if (n < out_cap) out[n++] = v;
            if (t != 0 && n < out_cap) out[n++] = 0x11A7U + t;
            continue;
        }

        /* Bounded iterative NFD expansion (max 8 stack entries) */
        uint32_t stack[8];
        int sp = 0;
        stack[sp++] = cp;
        while (sp > 0 && n < out_cap) {
            uint32_t cur = stack[--sp];
            uint32_t d0 = 0, d1 = 0;
            if (apfs_nfd_lookup(cur, &d0, &d1) && sp + 2 <= 8) {
                if (case_insensitive) {
                    d0 = apfs_case_fold_cp(d0);
                    if (d1 != 0) d1 = apfs_case_fold_cp(d1);
                }
                if (d1 != 0) stack[sp++] = d1;
                stack[sp++] = d0;
            } else {
                out[n++] = cur;
            }
        }
    }

    /* Canonical combining class (CCC) stable insertion sort */
    for (size_t i = 1; i < n; i++) {
        uint8_t c_cur = apfs_ccc_lookup(out[i]);
        if (c_cur == 0) continue;
        uint32_t val = out[i];
        size_t j = i;
        while (j > 0) {
            uint8_t c_prev = apfs_ccc_lookup(out[j - 1]);
            if (c_prev == 0 || c_prev <= c_cur) break;
            out[j] = out[j - 1];
            j--;
        }
        out[j] = val;
    }

    return n;
}

/* =========================================================================
 * APFS Directory Entry Name Hash & Comparator
 * ========================================================================= */

uint32_t apfs_hash_filename(const char *name, size_t name_len, bool case_insensitive) {
    if (!name || name_len == 0) return 0;
    /* Strip trailing NUL if caller included it */
    while (name_len > 0 && name[name_len - 1] == '\0') name_len--;

    uint32_t cps[300];
    size_t n = apfs_normalize_utf32(name, name_len, case_insensitive, cps, 300);

    uint32_t crc = 0xFFFFFFFFU;
    uint8_t le[4];
    for (size_t i = 0; i < n; i++) {
        apfs_wr_le32(le, cps[i]);
        crc = apfs_crc32c(crc, le, 4);
    }
    return crc & 0x003FFFFFU;
}

int apfs_name_compare(const char *a, size_t a_len,
                      const char *b, size_t b_len,
                      bool case_insensitive) {
    while (a_len > 0 && a[a_len - 1] == '\0') a_len--;
    while (b_len > 0 && b[b_len - 1] == '\0') b_len--;

    if (!case_insensitive) {
        size_t min_len = (a_len < b_len) ? a_len : b_len;
        int c = apfs_memcmp(a, b, min_len);
        if (c != 0) return c;
        if (a_len < b_len) return -1;
        if (a_len > b_len) return 1;
        return 0;
    }

    uint32_t ca[300], cb[300];
    size_t na = apfs_normalize_utf32(a, a_len, true, ca, 300);
    size_t nb = apfs_normalize_utf32(b, b_len, true, cb, 300);
    size_t min_n = (na < nb) ? na : nb;
    for (size_t i = 0; i < min_n; i++) {
        if (ca[i] < cb[i]) return -1;
        if (ca[i] > cb[i]) return 1;
    }
    if (na < nb) return -1;
    if (na > nb) return 1;
    return 0;
}
