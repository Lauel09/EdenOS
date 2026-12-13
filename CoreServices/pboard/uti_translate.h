/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Canonical pasteboard name aliasing, legacy NSPasteboardType <-> UTI mapping,
 * and UTF-8 <-> UTF-16LE/BE(BOM) transcoding for EdenOS /usr/libexec/pboard.
 */

#ifndef EDEN_PBOARD_UTI_TRANSLATE_H
#define EDEN_PBOARD_UTI_TRANSLATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Normalize legacy AppKit pasteboard names (e.g. "NSGeneralPboard") to their
 * canonical CoreServices names (e.g. "com.apple.pasteboard.clipboard").
 * Returns `name` unchanged if no alias applies.
 */
const char *pb_canonical_pboard_name(const char *name);

/*
 * Map a legacy NSPasteboardType (e.g. "NSStringPboardType") to its canonical
 * UTI (e.g. "public.utf8-plain-text"). Returns `type` unchanged if already
 * canonical or unknown.
 */
const char *pb_canonical_uti(const char *type);

/*
 * Return true if `uti` is one of the plain-text Unicode UTIs that pboard can
 * transcode on the fly:
 *   - "public.utf8-plain-text"
 *   - "public.utf16-plain-text"          (native/little-endian UTF-16, no BOM)
 *   - "public.utf16-external-plain-text" (UTF-16 with BOM, emitted as UTF-16LE + BOM)
 */
bool pb_is_unicode_text_uti(const char *uti);

/*
 * Transcode plain-text bytes from `src_uti` to `dst_uti`.
 * Allocates `*out_buf` (caller frees) and sets `*out_len`.
 * Returns true on success, false if unsupported or out of memory.
 */
bool pb_transcode_unicode_text(const char *src_uti, const uint8_t *src,
                               size_t src_len, const char *dst_uti,
                               uint8_t **out_buf, size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_PBOARD_UTI_TRANSLATE_H */
