/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room Apple LZFSE (bvx-/bvxn/bvx1/bvx2/bvx$) and LZVN decompressor
 * for EdenOS CoreUI.
 */

#ifndef EDEN_COREUI_LZFSE_H
#define EDEN_COREUI_LZFSE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CUI_COMP_OK = 0,
    CUI_COMP_ERR_INVALID_ARG = -1,
    CUI_COMP_ERR_TRUNCATED = -2,
    CUI_COMP_ERR_CORRUPT = -3,
    CUI_COMP_ERR_DST_TOO_SMALL = -4,
    CUI_COMP_ERR_NO_MEM = -5
} cui_comp_status_t;

/*
 * Decompress a raw LZVN stream (no bvx* wrapper) into `dst`.
 * On success, `*out_written` receives the number of decoded bytes.
 */
cui_comp_status_t cui_lzvn_decode(const uint8_t *src, size_t src_len,
                                  uint8_t *dst, size_t dst_cap,
                                  size_t *out_written);

/*
 * Decompress an LZFSE stream (sequence of bvx-/bvxn/bvx1/bvx2 blocks ending
 * with bvx$) into `dst`.
 * On success, `*out_written` receives the number of decoded bytes.
 */
cui_comp_status_t cui_lzfse_decode(const uint8_t *src, size_t src_len,
                                   uint8_t *dst, size_t dst_cap,
                                   size_t *out_written);

/*
 * Auto-detect LZFSE (bvx-/bvxn/bvx1/bvx2/bvx$) vs raw LZVN and decompress
 * into a newly allocated buffer owned by the caller.
 */
cui_comp_status_t cui_decompress_auto_alloc(const uint8_t *src, size_t src_len,
                                            size_t expected_hint,
                                            uint8_t **out_buf,
                                            size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREUI_LZFSE_H */
