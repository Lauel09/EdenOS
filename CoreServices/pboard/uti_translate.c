/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Canonical pasteboard name aliasing, legacy NSPasteboardType <-> UTI mapping,
 * and UTF-8 <-> UTF-16LE/BE(BOM) transcoding for EdenOS /usr/libexec/pboard.
 */

#include "uti_translate.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *alias;
    const char *canonical;
} pb_alias_t;

static const pb_alias_t k_pboard_aliases[] = {
    {"NSGeneralPboard", "com.apple.pasteboard.clipboard"},
    {"Apple CFPasteboard general", "com.apple.pasteboard.clipboard"},
    {"NSFindPboard", "com.apple.pasteboard.find"},
    {"Apple CFPasteboard find", "com.apple.pasteboard.find"},
    {"NSDragPboard", "com.apple.pasteboard.drag"},
    {"Apple CFPasteboard drag", "com.apple.pasteboard.drag"},
    {"NSFontPboard", "com.apple.pasteboard.font"},
    {"Apple CFPasteboard font", "com.apple.pasteboard.font"},
    {"NSRulerPboard", "com.apple.pasteboard.ruler"},
    {"Apple CFPasteboard ruler", "com.apple.pasteboard.ruler"},
};

static const pb_alias_t k_uti_aliases[] = {
    {"NSStringPboardType", "public.utf8-plain-text"},
    {"NSPasteboardTypeString", "public.utf8-plain-text"},
    {"NSRTFPboardType", "public.rtf"},
    {"NeXT Rich Text Format v1.0 pasteboard type", "public.rtf"},
    {"NSPasteboardTypeRTF", "public.rtf"},
    {"NSRTFDPboardType", "com.apple.flat-rtfd"},
    {"NeXT RTFD pasteboard type", "com.apple.flat-rtfd"},
    {"NSPasteboardTypeRTFD", "com.apple.flat-rtfd"},
    {"NSTIFFPboardType", "public.tiff"},
    {"NeXT TIFF v4.0 pasteboard type", "public.tiff"},
    {"NSPasteboardTypeTIFF", "public.tiff"},
    {"NSPDFPboardType", "com.adobe.pdf"},
    {"Apple PDF pasteboard type", "com.adobe.pdf"},
    {"NSPasteboardTypePDF", "com.adobe.pdf"},
    {"NSPICTPboardType", "com.apple.pict"},
    {"Apple PICT pasteboard type", "com.apple.pict"},
    {"NSPostScriptPboardType", "com.adobe.encapsulated-postscript"},
    {"NeXT Encapsulated PostScript v1.2 pasteboard type", "com.adobe.encapsulated-postscript"},
    {"NSHTMLPboardType", "public.html"},
    {"NSPasteboardTypeHTML", "public.html"},
    {"NSPasteboardTypePNG", "public.png"},
    {"NSFilenamesPboardType", "public.file-url"},
    {"NSPasteboardTypeFileURL", "public.file-url"},
    {"NSURLPboardType", "public.url"},
    {"Apple URL pasteboard type", "public.url"},
    {"NSPasteboardTypeURL", "public.url"},
    {"NSColorPboardType", "com.apple.cocoa.pasteboard.color"},
    {"NSColor pasteboard type", "com.apple.cocoa.pasteboard.color"},
    {"NSPasteboardTypeColor", "com.apple.cocoa.pasteboard.color"},
    {"NSFontPboardType", "com.apple.cocoa.pasteboard.character-formatting"},
    {"NeXT font pasteboard type", "com.apple.cocoa.pasteboard.character-formatting"},
    {"NSPasteboardTypeFont", "com.apple.cocoa.pasteboard.character-formatting"},
    {"NSRulerPboardType", "com.apple.cocoa.pasteboard.paragraph-formatting"},
    {"NeXT ruler pasteboard type", "com.apple.cocoa.pasteboard.paragraph-formatting"},
    {"NSPasteboardTypeRuler", "com.apple.cocoa.pasteboard.paragraph-formatting"},
    {"NSTabularTextPboardType", "public.utf8-tab-separated-values-text"},
    {"NeXT tabular text pasteboard type", "public.utf8-tab-separated-values-text"},
    {"NSPasteboardTypeTabularText", "public.utf8-tab-separated-values-text"},
    {"NSFileContentsPboardType", "com.apple.cocoa.pasteboard.file-contents"},
    {"NXFileContentsPboardType", "com.apple.cocoa.pasteboard.file-contents"},
};

const char *pb_canonical_pboard_name(const char *name) {
    if (!name) return NULL;
    for (size_t i = 0; i < sizeof(k_pboard_aliases) / sizeof(k_pboard_aliases[0]); i++) {
        if (strcmp(name, k_pboard_aliases[i].alias) == 0) {
            return k_pboard_aliases[i].canonical;
        }
    }
    return name;
}

const char *pb_canonical_uti(const char *type) {
    if (!type) return NULL;
    for (size_t i = 0; i < sizeof(k_uti_aliases) / sizeof(k_uti_aliases[0]); i++) {
        if (strcmp(type, k_uti_aliases[i].alias) == 0) {
            return k_uti_aliases[i].canonical;
        }
    }
    return type;
}

typedef enum {
    TEXT_ENC_NONE = 0,
    TEXT_ENC_UTF8,
    TEXT_ENC_UTF16_NATIVE,
    TEXT_ENC_UTF16_EXTERNAL
} text_enc_t;

static text_enc_t classify_text_uti(const char *uti) {
    if (!uti) return TEXT_ENC_NONE;
    const char *canon = pb_canonical_uti(uti);
    if (strcmp(canon, "public.utf8-plain-text") == 0) {
        return TEXT_ENC_UTF8;
    }
    if (strcmp(canon, "public.utf16-plain-text") == 0) {
        return TEXT_ENC_UTF16_NATIVE;
    }
    if (strcmp(canon, "public.utf16-external-plain-text") == 0) {
        return TEXT_ENC_UTF16_EXTERNAL;
    }
    return TEXT_ENC_NONE;
}

bool pb_is_unicode_text_uti(const char *uti) {
    return classify_text_uti(uti) != TEXT_ENC_NONE;
}

/* Decode next UTF-8 codepoint; invalid sequences yield U+FFFD and advance by 1. */
static uint32_t utf8_next(const uint8_t *s, size_t len, size_t *pos) {
    uint8_t b0 = s[*pos];
    if (b0 < 0x80u) {
        (*pos)++;
        return b0;
    }
    if ((b0 & 0xe0u) == 0xc0u && *pos + 1u < len) {
        uint8_t b1 = s[*pos + 1u];
        if ((b1 & 0xc0u) == 0x80u) {
            uint32_t cp = ((uint32_t)(b0 & 0x1fu) << 6) | (uint32_t)(b1 & 0x3fu);
            if (cp >= 0x80u) {
                *pos += 2u;
                return cp;
            }
        }
    } else if ((b0 & 0xf0u) == 0xe0u && *pos + 2u < len) {
        uint8_t b1 = s[*pos + 1u];
        uint8_t b2 = s[*pos + 2u];
        if ((b1 & 0xc0u) == 0x80u && (b2 & 0xc0u) == 0x80u) {
            uint32_t cp = ((uint32_t)(b0 & 0x0fu) << 12) |
                          ((uint32_t)(b1 & 0x3fu) << 6) |
                          (uint32_t)(b2 & 0x3fu);
            if (cp >= 0x800u && !(cp >= 0xd800u && cp <= 0xdfffu)) {
                *pos += 3u;
                return cp;
            }
        }
    } else if ((b0 & 0xf8u) == 0xf0u && *pos + 3u < len) {
        uint8_t b1 = s[*pos + 1u];
        uint8_t b2 = s[*pos + 2u];
        uint8_t b3 = s[*pos + 3u];
        if ((b1 & 0xc0u) == 0x80u && (b2 & 0xc0u) == 0x80u &&
            (b3 & 0xc0u) == 0x80u) {
            uint32_t cp = ((uint32_t)(b0 & 0x07u) << 18) |
                          ((uint32_t)(b1 & 0x3fu) << 12) |
                          ((uint32_t)(b2 & 0x3fu) << 6) |
                          (uint32_t)(b3 & 0x3fu);
            if (cp >= 0x10000u && cp <= 0x10ffffu) {
                *pos += 4u;
                return cp;
            }
        }
    }
    (*pos)++;
    return 0xfffdu;
}

static size_t utf8_emit(uint8_t *dst, uint32_t cp) {
    if (cp < 0x80u) {
        dst[0] = (uint8_t)cp;
        return 1u;
    }
    if (cp < 0x800u) {
        dst[0] = (uint8_t)(0xc0u | (cp >> 6));
        dst[1] = (uint8_t)(0x80u | (cp & 0x3fu));
        return 2u;
    }
    if (cp < 0x10000u) {
        dst[0] = (uint8_t)(0xe0u | (cp >> 12));
        dst[1] = (uint8_t)(0x80u | ((cp >> 6) & 0x3fu));
        dst[2] = (uint8_t)(0x80u | (cp & 0x3fu));
        return 3u;
    }
    dst[0] = (uint8_t)(0xf0u | (cp >> 18));
    dst[1] = (uint8_t)(0x80u | ((cp >> 12) & 0x3fu));
    dst[2] = (uint8_t)(0x80u | ((cp >> 6) & 0x3fu));
    dst[3] = (uint8_t)(0x80u | (cp & 0x3fu));
    return 4u;
}

static uint16_t rd_u16(const uint8_t *p, bool big_endian) {
    if (big_endian) {
        return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
    }
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void wr_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)(v >> 8);
}

/* Decode UTF-16 (LE or BE, optional BOM) to UTF-8. */
static bool utf16_to_utf8(const uint8_t *src, size_t src_len,
                          uint8_t **out_buf, size_t *out_len) {
    bool big_endian = false;
    size_t pos = 0u;
    if (src_len >= 2u) {
        if (src[0] == 0xfeu && src[1] == 0xffu) {
            big_endian = true;
            pos = 2u;
        } else if (src[0] == 0xffu && src[1] == 0xfeu) {
            big_endian = false;
            pos = 2u;
        }
    }
    /* Worst case: each 2-byte code unit expands to 3 UTF-8 bytes */
    size_t max_out = ((src_len - pos) / 2u + 1u) * 3u + 4u;
    uint8_t *dst = (uint8_t *)malloc(max_out);
    if (!dst) return false;
    size_t w = 0u;

    while (pos + 2u <= src_len) {
        uint16_t u1 = rd_u16(src + pos, big_endian);
        pos += 2u;
        uint32_t cp = u1;
        if (u1 >= 0xd800u && u1 <= 0xdbffu) {
            if (pos + 2u <= src_len) {
                uint16_t u2 = rd_u16(src + pos, big_endian);
                if (u2 >= 0xdc00u && u2 <= 0xdfffu) {
                    pos += 2u;
                    cp = 0x10000u + (((uint32_t)(u1 - 0xd800u) << 10) |
                                     (uint32_t)(u2 - 0xdc00u));
                } else {
                    cp = 0xfffdu;
                }
            } else {
                cp = 0xfffdu;
            }
        } else if (u1 >= 0xdc00u && u1 <= 0xdfffu) {
            cp = 0xfffdu;
        }
        w += utf8_emit(dst + w, cp);
    }
    if (pos < src_len) {
        /* Trailing odd byte */
        w += utf8_emit(dst + w, 0xfffdu);
    }

    *out_buf = dst;
    *out_len = w;
    return true;
}

/* Encode UTF-8 to UTF-16LE (with optional leading BOM). */
static bool utf8_to_utf16(const uint8_t *src, size_t src_len, bool with_bom,
                          uint8_t **out_buf, size_t *out_len) {
    size_t max_out = (src_len + 2u) * 2u + 4u;
    uint8_t *dst = (uint8_t *)malloc(max_out);
    if (!dst) return false;
    size_t w = 0u;
    if (with_bom) {
        wr_u16_le(dst, 0xfeffu);
        w += 2u;
    }

    size_t pos = 0u;
    while (pos < src_len) {
        uint32_t cp = utf8_next(src, src_len, &pos);
        if (cp < 0x10000u) {
            wr_u16_le(dst + w, (uint16_t)cp);
            w += 2u;
        } else {
            uint32_t v = cp - 0x10000u;
            uint16_t hi = (uint16_t)(0xd800u + (v >> 10));
            uint16_t lo = (uint16_t)(0xdc00u + (v & 0x3ffu));
            wr_u16_le(dst + w, hi);
            wr_u16_le(dst + w + 2u, lo);
            w += 4u;
        }
    }

    *out_buf = dst;
    *out_len = w;
    return true;
}

bool pb_transcode_unicode_text(const char *src_uti, const uint8_t *src,
                               size_t src_len, const char *dst_uti,
                               uint8_t **out_buf, size_t *out_len) {
    if (!src_uti || !dst_uti || !out_buf || !out_len) return false;
    *out_buf = NULL;
    *out_len = 0u;

    text_enc_t se = classify_text_uti(src_uti);
    text_enc_t de = classify_text_uti(dst_uti);
    if (se == TEXT_ENC_NONE || de == TEXT_ENC_NONE) return false;

    if (se == de) {
        uint8_t *copy = (uint8_t *)malloc(src_len ? src_len : 1u);
        if (!copy) return false;
        if (src_len > 0u && src) memcpy(copy, src, src_len);
        *out_buf = copy;
        *out_len = src_len;
        return true;
    }

    if (se == TEXT_ENC_UTF8) {
        return utf8_to_utf16(src, src_len, de == TEXT_ENC_UTF16_EXTERNAL,
                             out_buf, out_len);
    }

    /* Decode UTF-16 to intermediate UTF-8 first */
    uint8_t *utf8 = NULL;
    size_t utf8_len = 0u;
    if (!utf16_to_utf8(src, src_len, &utf8, &utf8_len)) {
        return false;
    }
    if (de == TEXT_ENC_UTF8) {
        *out_buf = utf8;
        *out_len = utf8_len;
        return true;
    }
    bool ok = utf8_to_utf16(utf8, utf8_len, de == TEXT_ENC_UTF16_EXTERNAL,
                            out_buf, out_len);
    free(utf8);
    return ok;
}
