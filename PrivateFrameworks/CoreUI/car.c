/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room CoreUI Assets.car catalog parser, rendition matcher, and payload
 * decoder for EdenOS.
 * References: Docs/specs/coreui-car.md, Docs/specs/coreui-deepmap2.md.
 */

#include "car.h"
#include "lzfse.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define CAR_TAG_CTAR_LE 0x43544152u /* "RATC" on disk */
#define CAR_TAG_META_LE 0x4154454du /* "META" on disk */
#define CAR_TAG_KFMT_LE 0x6b666d74u /* "tmfk" on disk */
#define CAR_TAG_CTSI_LE 0x43545349u /* "ISTC" on disk */

#define PAY_TAG_CELM_LE 0x43454c4du /* "MLEC" on disk */
#define PAY_TAG_RAWD_LE 0x52415744u /* "DWAR" on disk */
#define PAY_TAG_COLR_LE 0x434f4c52u /* "RLOC" on disk */
#define PAY_TAG_ARGG_LE 0x47475241u /* "ARGG" on disk */
#define PAY_TAG_SISM_LE 0x4d534953u /* "SISM" on disk */

/* CSI pixel format fourccs (read as LE uint32) */
#define PIX_FOURCC_ARGB 0x41524742u /* "BGRA" on disk */
#define PIX_FOURCC_GA8  0x47413820u /* " 8AG" on disk */
#define PIX_FOURCC_RGBW 0x52474257u /* "WBGR" on disk */
#define PIX_FOURCC_GA16 0x47413136u /* "61AG" on disk */

/* CSI TLV type IDs */
#define TLV_SLICES         0x3e9u
#define TLV_METRICS        0x3ebu
#define TLV_BLEND_OPACITY  0x3ecu
#define TLV_UTI            0x3edu
#define TLV_EXIF           0x3eeu
#define TLV_INTERNAL_LINK  0x3f2u

typedef struct {
    char *name;
    uint16_t id;
} cui_appearance_entry_t;

typedef struct {
    char *name;
    uint16_t hotspot_x;
    uint16_t hotspot_y;
    uint16_t token_count;
    cui_key_token_t *tokens;
} cui_facet_entry_t;

struct cui_catalog {
    bom_store_t *bom;
    cui_car_header_t header;
    cui_extended_metadata_t metadata;

    uint32_t keyformat_count;
    uint32_t *keyformat;

    uint32_t appearance_count;
    uint32_t appearance_cap;
    cui_appearance_entry_t *appearances;

    uint32_t facet_count;
    uint32_t facet_cap;
    cui_facet_entry_t *facets;

    uint32_t rendition_count;
    uint32_t rendition_cap;
    cui_rendition_t *renditions;
    cui_key_token_t *key_token_pool;
    size_t key_token_pool_len;
    size_t key_token_pool_cap;
};

static inline uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline float rd_le_f32(const uint8_t *p) {
    uint32_t u = rd_le32(p);
    float f = 0.0f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

static inline double rd_le_f64(const uint8_t *p) {
    uint64_t u = (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
    double d = 0.0;
    memcpy(&d, &u, sizeof(d));
    return d;
}

static void copy_cstr(char *dst, size_t dst_cap, const uint8_t *src,
                      size_t src_len) {
    if (dst_cap == 0u) return;
    size_t n = 0u;
    while (n < src_len && n + 1u < dst_cap && src[n] != 0u) {
        dst[n] = (char)src[n];
        n++;
    }
    dst[n] = '\0';
}

static cui_pixfmt_t fourcc_to_pixfmt(uint32_t fourcc) {
    switch (fourcc) {
    case PIX_FOURCC_ARGB: return CUI_PIXFMT_BGRA8;
    case PIX_FOURCC_GA8:  return CUI_PIXFMT_GA8;
    case PIX_FOURCC_RGBW: return CUI_PIXFMT_BGRA16;
    case PIX_FOURCC_GA16: return CUI_PIXFMT_GA16;
    default:              return CUI_PIXFMT_UNKNOWN;
    }
}

/* =========================================================================
 * BOM Tree Visitors
 * ========================================================================= */

static int visit_appearance(const uint8_t *key, uint32_t key_len,
                            const uint8_t *val, uint32_t val_len, void *ctx) {
    cui_catalog_t *cat = (cui_catalog_t *)ctx;
    if (key_len == 0u || val_len < 2u) {
        return 0;
    }
    if (cat->appearance_count == cat->appearance_cap) {
        uint32_t ncap = cat->appearance_cap ? cat->appearance_cap * 2u : 16u;
        cui_appearance_entry_t *na = (cui_appearance_entry_t *)realloc(
            cat->appearances, (size_t)ncap * sizeof(*na));
        if (!na) return 1;
        cat->appearances = na;
        cat->appearance_cap = ncap;
    }
    size_t slen = 0u;
    while (slen < key_len && key[slen] != 0u) slen++;
    char *s = (char *)malloc(slen + 1u);
    if (!s) return 1;
    memcpy(s, key, slen);
    s[slen] = '\0';

    cat->appearances[cat->appearance_count].name = s;
    cat->appearances[cat->appearance_count].id = rd_le16(val);
    cat->appearance_count++;
    return 0;
}

static int visit_facet(const uint8_t *key, uint32_t key_len,
                       const uint8_t *val, uint32_t val_len, void *ctx) {
    cui_catalog_t *cat = (cui_catalog_t *)ctx;
    if (key_len == 0u || val_len < 6u) {
        return 0;
    }
    uint16_t hx = rd_le16(val + 0);
    uint16_t hy = rd_le16(val + 2);
    uint16_t count = rd_le16(val + 4);
    if (6u + (size_t)count * 4u > val_len) {
        return 0;
    }

    if (cat->facet_count == cat->facet_cap) {
        uint32_t ncap = cat->facet_cap ? cat->facet_cap * 2u : 64u;
        cui_facet_entry_t *nf = (cui_facet_entry_t *)realloc(
            cat->facets, (size_t)ncap * sizeof(*nf));
        if (!nf) return 1;
        cat->facets = nf;
        cat->facet_cap = ncap;
    }

    size_t slen = 0u;
    while (slen < key_len && key[slen] != 0u) slen++;
    char *s = (char *)malloc(slen + 1u);
    if (!s) return 1;
    memcpy(s, key, slen);
    s[slen] = '\0';

    cui_key_token_t *toks = NULL;
    if (count > 0u) {
        toks = (cui_key_token_t *)malloc((size_t)count * sizeof(*toks));
        if (!toks) {
            free(s);
            return 1;
        }
        for (uint16_t i = 0; i < count; i++) {
            toks[i].attr_id = rd_le16(val + 6u + (size_t)i * 4u);
            toks[i].value = rd_le16(val + 6u + (size_t)i * 4u + 2u);
        }
    }

    cui_facet_entry_t *fe = &cat->facets[cat->facet_count++];
    fe->name = s;
    fe->hotspot_x = hx;
    fe->hotspot_y = hy;
    fe->token_count = count;
    fe->tokens = toks;
    return 0;
}

static void parse_csi_tlvs(const uint8_t *tlv, uint32_t tlv_len,
                           cui_rendition_t *r) {
    size_t pos = 0u;
    while (pos + 8u <= tlv_len) {
        uint32_t type = rd_le32(tlv + pos);
        uint32_t vlen = rd_le32(tlv + pos + 4u);
        pos += 8u;
        if (vlen > tlv_len - pos) {
            break;
        }
        const uint8_t *v = tlv + pos;

        if (type == TLV_BLEND_OPACITY && vlen >= 8u) {
            r->has_blend_opacity = true;
            r->blend_mode = rd_le32(v + 0);
            r->opacity = rd_le_f32(v + 4);
        } else if (type == TLV_EXIF && vlen >= 4u) {
            r->has_exif_orientation = true;
            r->exif_orientation = rd_le32(v);
        } else if (type == TLV_UTI && vlen >= 4u) {
            uint32_t slen = rd_le32(v);
            if (slen <= vlen - 4u) {
                copy_cstr(r->uti, sizeof(r->uti), v + 4u, slen);
            }
        } else if (type == TLV_INTERNAL_LINK && vlen >= 30u) {
            /* Apple CoreUI TLV 1010 (INTERNAL_LINK):
             *   0..7:   header / flags (2 x uint32)
             *   8..23:  frame rect x, y, w, h (4 x uint32)
             *   24..25: layout (uint16)
             *   26..29: reference key byte length (uint32)
             *   30..:   reference rendition key tokens as (uint16 attr, uint16 val) pairs
             */
            r->has_internal_link = true;
            r->internal_link_frame.x = rd_le32(v + 8u);
            r->internal_link_frame.y = rd_le32(v + 12u);
            r->internal_link_frame.w = rd_le32(v + 16u);
            r->internal_link_frame.h = rd_le32(v + 20u);
            r->internal_link_layout = rd_le16(v + 24u);

            uint32_t ntok = 0u;
            size_t tpos = 30u;
            while (tpos + 4u <= vlen && ntok < 24u) {
                uint16_t aid = rd_le16(v + tpos);
                uint16_t aval = rd_le16(v + tpos + 2u);
                tpos += 4u;
                if (aid == 0u && aval == 0u) {
                    break;
                }
                r->internal_link_tokens[ntok].attr_id = aid;
                r->internal_link_tokens[ntok].value = aval;
                ntok++;
            }
            r->internal_link_key_count = ntok;
        }

        pos += vlen;
    }
}

static int visit_rendition(const uint8_t *key, uint32_t key_len,
                           const uint8_t *val, uint32_t val_len, void *ctx) {
    cui_catalog_t *cat = (cui_catalog_t *)ctx;
    if (val_len < 180u || rd_le32(val) != CAR_TAG_CTSI_LE) {
        return 0;
    }
    uint32_t tlv_len = rd_le32(val + 168u);
    uint32_t bmp_count = rd_le32(val + 172u);
    if (bmp_count > 1024u) {
        return 0;
    }
    size_t hdr_and_bmps = 180u + (size_t)bmp_count * 4u;
    if (hdr_and_bmps > val_len || tlv_len > val_len - hdr_and_bmps) {
        return 0;
    }

    if (cat->rendition_count == cat->rendition_cap) {
        uint32_t ncap = cat->rendition_cap ? cat->rendition_cap * 2u : 64u;
        cui_rendition_t *nr = (cui_rendition_t *)realloc(
            cat->renditions, (size_t)ncap * sizeof(*nr));
        if (!nr) return 1;
        cat->renditions = nr;
        cat->rendition_cap = ncap;
    }

    /* Decode rendition key tokens into pool */
    uint32_t kcount = cat->keyformat_count;
    if ((size_t)kcount * 2u > key_len) {
        kcount = key_len / 2u;
    }
    if (cat->key_token_pool_len + kcount > cat->key_token_pool_cap) {
        size_t ncap = cat->key_token_pool_cap ? cat->key_token_pool_cap * 2u : 512u;
        while (ncap < cat->key_token_pool_len + kcount) ncap *= 2u;
        cui_key_token_t *np = (cui_key_token_t *)realloc(
            cat->key_token_pool, ncap * sizeof(*np));
        if (!np) return 1;
        cat->key_token_pool = np;
        cat->key_token_pool_cap = ncap;
    }
    size_t pool_offset = cat->key_token_pool_len;
    for (uint32_t i = 0; i < kcount; i++) {
        cat->key_token_pool[pool_offset + i].attr_id = (uint16_t)cat->keyformat[i];
        cat->key_token_pool[pool_offset + i].value = rd_le16(key + (size_t)i * 2u);
    }
    cat->key_token_pool_len += kcount;

    cui_rendition_t *r = &cat->renditions[cat->rendition_count++];
    memset(r, 0, sizeof(*r));
    r->version = rd_le32(val + 4u);
    r->flags = rd_le32(val + 8u);
    r->width = rd_le32(val + 12u);
    r->height = rd_le32(val + 16u);
    r->scale_factor = rd_le32(val + 20u);
    r->pixel_format_fourcc = rd_le32(val + 24u);
    r->pixfmt = fourcc_to_pixfmt(r->pixel_format_fourcc);
    r->colorspace = rd_le32(val + 28u);
    r->mod_time = rd_le32(val + 32u);
    r->layout = rd_le16(val + 36u);
    copy_cstr(r->name, sizeof(r->name), val + 40u, 128u);
    r->size_on_disk = val_len;
    r->key_count = kcount;
    /* Temporarily store pool_offset as pointer-offset; fixed up after walk. */
    r->key_tokens = (const cui_key_token_t *)(uintptr_t)pool_offset;

    const uint8_t *tlv_ptr = val + hdr_and_bmps;
    parse_csi_tlvs(tlv_ptr, tlv_len, r);

    size_t pay_off = hdr_and_bmps + (size_t)tlv_len;
    uint32_t pay_len = (uint32_t)(val_len - pay_off);
    r->payload = (pay_len > 0u) ? (val + pay_off) : NULL;
    r->payload_len = pay_len;

    if (pay_len >= 4u) {
        uint32_t tag = rd_le32(r->payload);
        r->payload_tag_le = tag;
        if (tag == PAY_TAG_CELM_LE)      r->payload_kind = CUI_PAYLOAD_CELM;
        else if (tag == PAY_TAG_COLR_LE) r->payload_kind = CUI_PAYLOAD_COLR;
        else if (tag == PAY_TAG_RAWD_LE) r->payload_kind = CUI_PAYLOAD_RAWD;
        else if (tag == PAY_TAG_ARGG_LE) r->payload_kind = CUI_PAYLOAD_ARGG;
        else if (tag == PAY_TAG_SISM_LE) r->payload_kind = CUI_PAYLOAD_SISM;
        else                             r->payload_kind = CUI_PAYLOAD_OTHER;
    } else {
        r->payload_kind = CUI_PAYLOAD_NONE;
    }

    return 0;
}

/* =========================================================================
 * Catalog Open / Close
 * ========================================================================= */

static cui_status_t init_catalog(cui_catalog_t *cat) {
    /* 1. CARHEADER (required, 436 bytes) */
    bom_slice_t hdr_blk;
    if (bom_store_get_var_block(cat->bom, "CARHEADER", &hdr_blk) != BOM_OK ||
        hdr_blk.length < 436u || rd_le32(hdr_blk.data) != CAR_TAG_CTAR_LE) {
        return CUI_ERR_BAD_FORMAT;
    }
    const uint8_t *h = hdr_blk.data;
    cat->header.coreui_version = rd_le32(h + 4u);
    cat->header.storage_version = rd_le32(h + 8u);
    cat->header.storage_timestamp = rd_le32(h + 12u);
    cat->header.rendition_count = rd_le32(h + 16u);
    copy_cstr(cat->header.main_version, sizeof(cat->header.main_version),
              h + 20u, 128u);
    copy_cstr(cat->header.asset_storage_version,
              sizeof(cat->header.asset_storage_version), h + 148u, 256u);
    memcpy(cat->header.uuid, h + 404u, 16u);
    cat->header.associated_checksum = rd_le32(h + 420u);
    cat->header.schema_version = rd_le32(h + 424u);
    cat->header.colorspace_id = rd_le32(h + 428u);
    cat->header.key_semantics = rd_le32(h + 432u);

    /* 2. EXTENDED_METADATA (optional, 1028 bytes) */
    bom_slice_t meta_blk;
    if (bom_store_get_var_block(cat->bom, "EXTENDED_METADATA", &meta_blk) == BOM_OK &&
        meta_blk.length >= 1028u && rd_le32(meta_blk.data) == CAR_TAG_META_LE) {
        cat->metadata.present = true;
        copy_cstr(cat->metadata.thinning_args, sizeof(cat->metadata.thinning_args),
                  meta_blk.data + 4u, 256u);
        copy_cstr(cat->metadata.platform_version,
                  sizeof(cat->metadata.platform_version), meta_blk.data + 260u, 256u);
        copy_cstr(cat->metadata.platform, sizeof(cat->metadata.platform),
                  meta_blk.data + 516u, 256u);
        copy_cstr(cat->metadata.authoring_tool,
                  sizeof(cat->metadata.authoring_tool), meta_blk.data + 772u, 256u);
    }

    /* 3. KEYFORMAT (required) */
    bom_slice_t kf_blk;
    if (bom_store_get_var_block(cat->bom, "KEYFORMAT", &kf_blk) != BOM_OK ||
        kf_blk.length < 12u || rd_le32(kf_blk.data) != CAR_TAG_KFMT_LE) {
        return CUI_ERR_BAD_FORMAT;
    }
    uint32_t kf_cnt = rd_le32(kf_blk.data + 8u);
    if (kf_cnt == 0u || kf_cnt > 128u ||
        12u + (size_t)kf_cnt * 4u > kf_blk.length) {
        return CUI_ERR_BAD_FORMAT;
    }
    cat->keyformat = (uint32_t *)malloc((size_t)kf_cnt * sizeof(uint32_t));
    if (!cat->keyformat) {
        return CUI_ERR_NO_MEM;
    }
    cat->keyformat_count = kf_cnt;
    for (uint32_t i = 0; i < kf_cnt; i++) {
        cat->keyformat[i] = rd_le32(kf_blk.data + 12u + (size_t)i * 4u);
    }

    /* 4. APPEARANCEKEYS (optional) */
    bom_tree_header_t app_tree;
    if (bom_tree_open(cat->bom, "APPEARANCEKEYS", &app_tree) == BOM_OK) {
        (void)bom_tree_walk(cat->bom, &app_tree, visit_appearance, cat);
    }

    /* 5. FACETKEYS (required in normal catalogs; tolerate empty) */
    bom_tree_header_t facet_tree;
    if (bom_tree_open(cat->bom, "FACETKEYS", &facet_tree) == BOM_OK) {
        if (bom_tree_walk(cat->bom, &facet_tree, visit_facet, cat) != BOM_OK) {
            return CUI_ERR_BAD_FORMAT;
        }
    }

    /* 6. RENDITIONS (required) */
    bom_tree_header_t rend_tree;
    if (bom_tree_open(cat->bom, "RENDITIONS", &rend_tree) != BOM_OK) {
        return CUI_ERR_BAD_FORMAT;
    }
    if (bom_tree_walk(cat->bom, &rend_tree, visit_rendition, cat) != BOM_OK) {
        return CUI_ERR_BAD_FORMAT;
    }

    /* Fix up key_tokens pointers into finalized pool */
    for (uint32_t i = 0; i < cat->rendition_count; i++) {
        size_t off = (size_t)(uintptr_t)cat->renditions[i].key_tokens;
        cat->renditions[i].key_tokens =
            cat->key_token_pool ? (cat->key_token_pool + off) : NULL;
    }

    return CUI_OK;
}

cui_status_t cui_catalog_open_file(const char *path, cui_catalog_t **out_cat) {
    if (!path || !out_cat) return CUI_ERR_INVALID_ARG;
    *out_cat = NULL;

    bom_store_t *bom = NULL;
    bom_status_t bst = bom_store_open_file(path, &bom);
    if (bst != BOM_OK) {
        return (bst == BOM_ERR_NOT_FOUND) ? CUI_ERR_IO : CUI_ERR_BAD_FORMAT;
    }

    cui_catalog_t *cat = (cui_catalog_t *)calloc(1, sizeof(*cat));
    if (!cat) {
        bom_store_close(bom);
        return CUI_ERR_NO_MEM;
    }
    cat->bom = bom;

    cui_status_t st = init_catalog(cat);
    if (st != CUI_OK) {
        cui_catalog_close(cat);
        return st;
    }
    *out_cat = cat;
    return CUI_OK;
}

cui_status_t cui_catalog_open_memory(const uint8_t *buf, size_t size,
                                     cui_catalog_t **out_cat) {
    if (!buf || !out_cat) return CUI_ERR_INVALID_ARG;
    *out_cat = NULL;

    bom_store_t *bom = NULL;
    bom_status_t bst = bom_store_open_memory(buf, size, &bom);
    if (bst != BOM_OK) {
        return CUI_ERR_BAD_FORMAT;
    }

    cui_catalog_t *cat = (cui_catalog_t *)calloc(1, sizeof(*cat));
    if (!cat) {
        bom_store_close(bom);
        return CUI_ERR_NO_MEM;
    }
    cat->bom = bom;

    cui_status_t st = init_catalog(cat);
    if (st != CUI_OK) {
        cui_catalog_close(cat);
        return st;
    }
    *out_cat = cat;
    return CUI_OK;
}

void cui_catalog_close(cui_catalog_t *cat) {
    if (!cat) return;
    free(cat->keyformat);
    for (uint32_t i = 0; i < cat->appearance_count; i++) {
        free(cat->appearances[i].name);
    }
    free(cat->appearances);
    for (uint32_t i = 0; i < cat->facet_count; i++) {
        free(cat->facets[i].name);
        free(cat->facets[i].tokens);
    }
    free(cat->facets);
    free(cat->renditions);
    free(cat->key_token_pool);
    bom_store_close(cat->bom);
    free(cat);
}

const cui_car_header_t *cui_catalog_header(const cui_catalog_t *cat) {
    return cat ? &cat->header : NULL;
}

const cui_extended_metadata_t *cui_catalog_metadata(const cui_catalog_t *cat) {
    return cat ? &cat->metadata : NULL;
}

uint32_t cui_catalog_keyformat_count(const cui_catalog_t *cat) {
    return cat ? cat->keyformat_count : 0u;
}

const uint32_t *cui_catalog_keyformat(const cui_catalog_t *cat) {
    return cat ? cat->keyformat : NULL;
}

uint32_t cui_catalog_appearance_count(const cui_catalog_t *cat) {
    return cat ? cat->appearance_count : 0u;
}

bool cui_catalog_find_appearance_id(const cui_catalog_t *cat, const char *name,
                                    uint16_t *out_id) {
    if (!cat || !name || !out_id) return false;
    for (uint32_t i = 0; i < cat->appearance_count; i++) {
        if (strcmp(cat->appearances[i].name, name) == 0) {
            *out_id = cat->appearances[i].id;
            return true;
        }
    }
    return false;
}

uint32_t cui_catalog_facet_count(const cui_catalog_t *cat) {
    return cat ? cat->facet_count : 0u;
}

uint32_t cui_catalog_rendition_count(const cui_catalog_t *cat) {
    return cat ? cat->rendition_count : 0u;
}

const cui_rendition_t *cui_catalog_rendition_at(const cui_catalog_t *cat,
                                                uint32_t index) {
    if (!cat || index >= cat->rendition_count) return NULL;
    return &cat->renditions[index];
}

/* =========================================================================
 * Rendition Key Lookup & Scoring
 * ========================================================================= */

static bool rendition_get_attr(const cui_rendition_t *r, uint16_t attr_id,
                               uint16_t *out_val) {
    for (uint32_t i = 0; i < r->key_count; i++) {
        if (r->key_tokens[i].attr_id == attr_id) {
            *out_val = r->key_tokens[i].value;
            return true;
        }
    }
    return false;
}

cui_status_t cui_catalog_lookup(const cui_catalog_t *cat,
                                const char *asset_name,
                                const cui_lookup_query_t *query,
                                const cui_rendition_t **out_rend) {
    if (!cat || !asset_name || !out_rend) return CUI_ERR_INVALID_ARG;
    *out_rend = NULL;

    /* 1. Locate facet by exact name */
    const cui_facet_entry_t *facet = NULL;
    for (uint32_t i = 0; i < cat->facet_count; i++) {
        if (strcmp(cat->facets[i].name, asset_name) == 0) {
            facet = &cat->facets[i];
            break;
        }
    }
    if (!facet) {
        return CUI_ERR_NOT_FOUND;
    }

    /* 2. Resolve requested appearance ID with macOS Aqua -> System fallback */
    bool have_target_app = false;
    uint16_t target_app = 0u;
    if (query && query->appearance_name && query->appearance_name[0] != '\0') {
        if (cui_catalog_find_appearance_id(cat, query->appearance_name,
                                           &target_app)) {
            have_target_app = true;
        } else if (strcmp(query->appearance_name, "NSAppearanceNameAqua") == 0) {
            if (cui_catalog_find_appearance_id(cat, "NSAppearanceNameSystem",
                                               &target_app)) {
                have_target_app = true;
            }
        }
    }

    uint16_t target_scale = (query && query->scale > 0u) ? query->scale : 1u;
    uint16_t target_gamut = query ? query->display_gamut : 0u;

    /* 3. Score all renditions matching the facet's tokens */
    const cui_rendition_t *best = NULL;
    int best_score = INT_MIN;

    for (uint32_t i = 0; i < cat->rendition_count; i++) {
        const cui_rendition_t *r = &cat->renditions[i];

        /* Every attribute specified in the facet must match the rendition key */
        bool facet_match = true;
        for (uint16_t t = 0; t < facet->token_count; t++) {
            uint16_t rval = 0u;
            if (!rendition_get_attr(r, facet->tokens[t].attr_id, &rval) ||
                rval != facet->tokens[t].value) {
                facet_match = false;
                break;
            }
        }
        if (!facet_match) {
            continue;
        }

        int score = 0;

        /* Appearance scoring */
        uint16_t rapp = 0u;
        if (rendition_get_attr(r, CUI_ATTR_APPEARANCE, &rapp)) {
            if (have_target_app) {
                if (rapp == target_app) score += 10000;
                else if (rapp == 0u)    score += 2000;
                else                    score -= 5000;
            } else {
                if (rapp == 0u) score += 5000;
            }
        }

        /* Scale scoring: exact > higher > lower > scale 0 (vector) */
        uint16_t rscale = 0u;
        if (rendition_get_attr(r, CUI_ATTR_SCALE, &rscale)) {
            if (rscale == target_scale) {
                score += 1000;
            } else if (rscale == 0u) {
                score += 400; /* resolution-independent vector */
            } else if (rscale > target_scale) {
                score += 600 - (int)(rscale - target_scale) * 50;
            } else {
                score += 300 - (int)(target_scale - rscale) * 50;
            }
        }

        /* Display gamut scoring */
        uint16_t rgamut = 0u;
        if (rendition_get_attr(r, CUI_ATTR_DISPLAY_GAMUT, &rgamut)) {
            if (rgamut == target_gamut) score += 200;
            else if (rgamut == 0u)      score += 100;
        }

        /* Prefer default state/presentation/size/direction (0) when unspecified */
        uint16_t v = 0u;
        if (rendition_get_attr(r, CUI_ATTR_STATE, &v) && v == 0u) score += 20;
        if (rendition_get_attr(r, CUI_ATTR_PRESENTATION_STATE, &v) && v == 0u) score += 20;
        if (rendition_get_attr(r, CUI_ATTR_DIRECTION, &v) && v == 0u) score += 10;
        if (rendition_get_attr(r, CUI_ATTR_SIZE, &v) && v == 0u) score += 10;

        /* Prefer decodable renditions over non-bitmap container records
           (MultiSized Image / IconStack / IconGroup) when both match a facet */
        if (r->layout == CUI_LAYOUT_MULTISIZE_IMAGE ||
            r->layout == CUI_LAYOUT_ICON_STACK ||
            r->layout == CUI_LAYOUT_ICON_GROUP) {
            score -= 8000;
        }

        if (score > best_score) {
            best_score = score;
            best = r;
        }
    }

    if (!best) {
        return CUI_ERR_NOT_FOUND;
    }
    *out_rend = best;
    return CUI_OK;
}

cui_status_t cui_catalog_lookup_icon(const cui_catalog_t *cat,
                                     const char *asset_name,
                                     const cui_lookup_query_t *query,
                                     uint32_t desired_point_size,
                                     const cui_rendition_t **out_rend) {
    if (!cat || !asset_name || !out_rend) return CUI_ERR_INVALID_ARG;
    *out_rend = NULL;

    /* 1. Locate facet by exact name */
    const cui_facet_entry_t *facet = NULL;
    for (uint32_t i = 0; i < cat->facet_count; i++) {
        if (strcmp(cat->facets[i].name, asset_name) == 0) {
            facet = &cat->facets[i];
            break;
        }
    }
    if (!facet) {
        return CUI_ERR_NOT_FOUND;
    }

    /* 2. Resolve requested appearance ID with macOS Aqua -> System fallback */
    bool have_target_app = false;
    uint16_t target_app = 0u;
    if (query && query->appearance_name && query->appearance_name[0] != '\0') {
        if (cui_catalog_find_appearance_id(cat, query->appearance_name,
                                           &target_app)) {
            have_target_app = true;
        } else if (strcmp(query->appearance_name, "NSAppearanceNameAqua") == 0) {
            if (cui_catalog_find_appearance_id(cat, "NSAppearanceNameSystem",
                                               &target_app)) {
                have_target_app = true;
            }
        }
    }

    uint16_t target_scale = (query && query->scale > 0u) ? query->scale : 1u;
    uint16_t target_gamut = query ? query->display_gamut : 0u;
    uint32_t target_px = desired_point_size * (uint32_t)target_scale;

    const cui_rendition_t *best = NULL;
    int best_score = INT_MIN;

    for (uint32_t i = 0; i < cat->rendition_count; i++) {
        const cui_rendition_t *r = &cat->renditions[i];

        /* Require a decodable bitmap rendition with non-zero dimensions */
        bool decodable = (r->payload_kind == CUI_PAYLOAD_CELM) ||
                         (r->layout == CUI_LAYOUT_INTERNAL_LINK && r->has_internal_link);
        if (!decodable || r->width == 0u || r->height == 0u) {
            continue;
        }
        if (r->layout == CUI_LAYOUT_MULTISIZE_IMAGE ||
            r->layout == CUI_LAYOUT_ICON_STACK ||
            r->layout == CUI_LAYOUT_ICON_GROUP ||
            r->layout == CUI_LAYOUT_PACKED_IMAGE) {
            continue;
        }

        /* Every attribute specified in the facet must match the rendition key */
        bool facet_match = true;
        for (uint16_t t = 0; t < facet->token_count; t++) {
            uint16_t rval = 0u;
            if (!rendition_get_attr(r, facet->tokens[t].attr_id, &rval) ||
                rval != facet->tokens[t].value) {
                facet_match = false;
                break;
            }
        }
        if (!facet_match) {
            continue;
        }

        int score = 0;

        /* Appearance scoring */
        uint16_t rapp = 0u;
        if (rendition_get_attr(r, CUI_ATTR_APPEARANCE, &rapp)) {
            if (have_target_app) {
                if (rapp == target_app) score += 10000;
                else if (rapp == 0u)    score += 2000;
                else                    score -= 5000;
            } else {
                if (rapp == 0u) score += 5000;
            }
        }

        /* Scale scoring */
        uint16_t rscale = 0u;
        if (!rendition_get_attr(r, CUI_ATTR_SCALE, &rscale) || rscale == 0u) {
            rscale = (r->scale_factor >= 100u) ? (uint16_t)(r->scale_factor / 100u) : 1u;
        }
        if (rscale == target_scale) {
            score += 4000;
        } else if (rscale > target_scale) {
            score += 1200 - (int)(rscale - target_scale) * 100;
        } else {
            score += 600 - (int)(target_scale - rscale) * 100;
        }

        /* Point-size & pixel-size scoring */
        uint32_t pt_size = (rscale > 0u) ? (r->width / (uint32_t)rscale) : r->width;
        if (desired_point_size > 0u) {
            if (pt_size == desired_point_size && rscale == target_scale) {
                score += 8000;
            } else if (r->width == target_px) {
                score += 6000;
            } else if (r->width > target_px) {
                uint32_t diff = r->width - target_px;
                score += 3000 - (int)(diff > 2000u ? 2000u : diff);
            } else {
                uint32_t diff = target_px - r->width;
                score += 1500 - (int)(diff > 1000u ? 1000u : diff) * 2;
            }
        } else {
            score += (int)(r->width > 2048u ? 2048u : r->width);
        }

        /* Display gamut scoring */
        uint16_t rgamut = 0u;
        if (rendition_get_attr(r, CUI_ATTR_DISPLAY_GAMUT, &rgamut)) {
            if (rgamut == target_gamut) score += 200;
            else if (rgamut == 0u)      score += 100;
        }

        if (score > best_score) {
            best_score = score;
            best = r;
        }
    }

    if (!best) {
        return CUI_ERR_NOT_FOUND;
    }
    *out_rend = best;
    return CUI_OK;
}

/* =========================================================================
 * Bitmap Decoding (Direct CELM + Layout 1003 Internal Link -> 1004 Atlas)
 * ========================================================================= */

static const cui_rendition_t *find_linked_atlas(const cui_catalog_t *cat,
                                                const cui_rendition_t *link) {
    if (!link->has_internal_link || link->internal_link_key_count == 0u) {
        return NULL;
    }
    for (uint32_t i = 0; i < cat->rendition_count; i++) {
        const cui_rendition_t *cand = &cat->renditions[i];
        if (cand == link || cand->payload_kind != CUI_PAYLOAD_CELM) {
            continue;
        }
        bool match = true;
        for (uint32_t t = 0; t < link->internal_link_key_count; t++) {
            uint16_t rval = 0u;
            if (!rendition_get_attr(cand, link->internal_link_tokens[t].attr_id,
                                    &rval) ||
                rval != link->internal_link_tokens[t].value) {
                match = false;
                break;
            }
        }
        if (match) {
            return cand;
        }
    }
    return NULL;
}

cui_status_t cui_catalog_decode_bitmap(const cui_catalog_t *cat,
                                       const cui_rendition_t *rend,
                                       cui_bitmap_t *out_bmp) {
    if (!cat || !rend || !out_bmp) return CUI_ERR_INVALID_ARG;
    memset(out_bmp, 0, sizeof(*out_bmp));

    if (rend->payload_kind == CUI_PAYLOAD_CELM) {
        cui_img_status_t ist = cui_celm_decode(
            rend->payload, rend->payload_len, rend->width, rend->height,
            rend->pixfmt, out_bmp);
        if (ist == CUI_IMG_OK) return CUI_OK;
        return (ist == CUI_IMG_ERR_UNSUPPORTED) ? CUI_ERR_UNSUPPORTED
                                                : CUI_ERR_BAD_FORMAT;
    }

    if (rend->layout == CUI_LAYOUT_INTERNAL_LINK && rend->has_internal_link) {
        const cui_rendition_t *atlas_rend = find_linked_atlas(cat, rend);
        if (!atlas_rend) {
            return CUI_ERR_NOT_FOUND;
        }
        cui_bitmap_t atlas;
        cui_status_t st = cui_catalog_decode_bitmap(cat, atlas_rend, &atlas);
        if (st != CUI_OK) {
            return st;
        }

        cui_rect_t fr = rend->internal_link_frame;
        if (fr.w == 0u || fr.h == 0u ||
            fr.x > atlas.width || fr.w > atlas.width - fr.x ||
            fr.y > atlas.height || fr.h > atlas.height - fr.y) {
            cui_bitmap_free(&atlas);
            return CUI_ERR_BAD_FORMAT;
        }

        size_t sub_row = (size_t)fr.w * (size_t)atlas.bytes_per_pixel;
        size_t sub_total = sub_row * (size_t)fr.h;
        uint8_t *sub_px = (uint8_t *)malloc(sub_total);
        if (!sub_px) {
            cui_bitmap_free(&atlas);
            return CUI_ERR_NO_MEM;
        }
        /* Apple CoreUI TLV_INTERNAL_LINK frame.y is measured from the bottom of the atlas. */
        uint32_t src_y0 = atlas.height - fr.y - fr.h;
        for (uint32_t y = 0; y < fr.h; y++) {
            const uint8_t *src_row =
                atlas.pixels + ((size_t)(src_y0 + y) * (size_t)atlas.bytes_per_row) +
                (size_t)fr.x * (size_t)atlas.bytes_per_pixel;
            memcpy(sub_px + (size_t)y * sub_row, src_row, sub_row);
        }

        out_bmp->width = fr.w;
        out_bmp->height = fr.h;
        out_bmp->bytes_per_pixel = atlas.bytes_per_pixel;
        out_bmp->bytes_per_row = (uint32_t)sub_row;
        out_bmp->format = atlas.format;
        out_bmp->compression_id = atlas.compression_id;
        out_bmp->pixels = sub_px;
        out_bmp->pixels_len = sub_total;
        cui_bitmap_free(&atlas);
        return CUI_OK;
    }

    return CUI_ERR_UNSUPPORTED;
}

/* =========================================================================
 * COLR / RAWD / ARGG / SISM Payload Decoders
 * ========================================================================= */

cui_status_t cui_rendition_decode_color(const cui_rendition_t *rend,
                                        cui_color_t *out_color) {
    if (!rend || !out_color) return CUI_ERR_INVALID_ARG;
    memset(out_color, 0, sizeof(*out_color));
    if (rend->payload_kind != CUI_PAYLOAD_COLR || rend->payload_len < 16u) {
        return CUI_ERR_BAD_FORMAT;
    }
    const uint8_t *p = rend->payload;
    uint32_t cspace = rd_le32(p + 8u);
    uint32_t count = rd_le32(p + 12u);
    if (count == 0u || count > 4u || 16u + (size_t)count * 8u > rend->payload_len) {
        return CUI_ERR_BAD_FORMAT;
    }
    out_color->colorspace = cspace;
    out_color->component_count = count;
    for (uint32_t i = 0; i < count; i++) {
        out_color->components[i] = rd_le_f64(p + 16u + (size_t)i * 8u);
    }
    return CUI_OK;
}

cui_status_t cui_rendition_decode_rawdata(const cui_rendition_t *rend,
                                          uint8_t **out_data,
                                          size_t *out_len) {
    if (!rend || !out_data || !out_len) return CUI_ERR_INVALID_ARG;
    *out_data = NULL;
    *out_len = 0u;
    if (rend->payload_kind != CUI_PAYLOAD_RAWD || rend->payload_len < 12u) {
        return CUI_ERR_BAD_FORMAT;
    }
    const uint8_t *p = rend->payload;
    uint32_t version = rd_le32(p + 4u);
    uint32_t dlen = rd_le32(p + 8u);
    if (dlen > rend->payload_len - 12u) {
        return CUI_ERR_BAD_FORMAT;
    }
    if (version == 0u) {
        uint8_t *buf = (uint8_t *)malloc(dlen ? dlen : 1u);
        if (!buf) return CUI_ERR_NO_MEM;
        if (dlen > 0u) memcpy(buf, p + 12u, dlen);
        *out_data = buf;
        *out_len = dlen;
        return CUI_OK;
    }
    if (version == 1u) {
        cui_comp_status_t cst =
            cui_decompress_auto_alloc(p + 12u, dlen, dlen * 4u, out_data, out_len);
        return (cst == CUI_COMP_OK) ? CUI_OK : CUI_ERR_BAD_FORMAT;
    }
    return CUI_ERR_UNSUPPORTED;
}

cui_status_t cui_rendition_decode_gradient(const cui_rendition_t *rend,
                                           cui_gradient_t *out_grad) {
    if (!rend || !out_grad) return CUI_ERR_INVALID_ARG;
    memset(out_grad, 0, sizeof(*out_grad));
    if (rend->payload_kind != CUI_PAYLOAD_ARGG || rend->payload_len < 32u) {
        return CUI_ERR_BAD_FORMAT;
    }
    const uint8_t *p = rend->payload;
    /* ARGG: tag(0), version(4), stop_count(8), grad_type(12), start_x(16), start_y(20), end_x(24), end_y(28) */
    uint32_t stop_count = rd_le32(p + 8u);
    uint32_t grad_type = rd_le32(p + 12u);
    if (stop_count > 256u) {
        return CUI_ERR_BAD_FORMAT;
    }
    out_grad->gradient_type = grad_type;
    out_grad->start_x = rd_le_f32(p + 16u);
    out_grad->start_y = rd_le_f32(p + 20u);
    out_grad->end_x = rd_le_f32(p + 24u);
    out_grad->end_y = rd_le_f32(p + 28u);

    if (stop_count == 0u) {
        return CUI_OK;
    }
    out_grad->stops = (cui_gradient_stop_t *)calloc(stop_count, sizeof(*out_grad->stops));
    if (!out_grad->stops) return CUI_ERR_NO_MEM;

    size_t pos = 32u;
    for (uint32_t i = 0; i < stop_count; i++) {
        if (pos + 8u > rend->payload_len) {
            cui_gradient_free(out_grad);
            return CUI_ERR_BAD_FORMAT;
        }
        out_grad->stops[i].location = rd_le_f32(p + pos);
        uint32_t nlen = rd_le32(p + pos + 4u);
        pos += 8u;
        if (nlen > rend->payload_len - pos) {
            cui_gradient_free(out_grad);
            return CUI_ERR_BAD_FORMAT;
        }
        copy_cstr(out_grad->stops[i].color_name,
                  sizeof(out_grad->stops[i].color_name), p + pos, nlen);
        pos += nlen;
    }
    out_grad->stop_count = stop_count;
    return CUI_OK;
}

void cui_gradient_free(cui_gradient_t *grad) {
    if (!grad) return;
    free(grad->stops);
    memset(grad, 0, sizeof(*grad));
}

cui_status_t cui_rendition_decode_multisize(const cui_rendition_t *rend,
                                            cui_multisize_set_t *out_set) {
    if (!rend || !out_set) return CUI_ERR_INVALID_ARG;
    memset(out_set, 0, sizeof(*out_set));
    if (rend->payload_kind != CUI_PAYLOAD_SISM || rend->payload_len < 12u) {
        return CUI_ERR_BAD_FORMAT;
    }
    const uint8_t *p = rend->payload;
    uint32_t count = rd_le32(p + 8u);
    if (count > 256u || 12u + (size_t)count * 12u > rend->payload_len) {
        return CUI_ERR_BAD_FORMAT;
    }
    if (count == 0u) return CUI_OK;

    out_set->entries = (cui_multisize_entry_t *)calloc(count, sizeof(*out_set->entries));
    if (!out_set->entries) return CUI_ERR_NO_MEM;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = p + 12u + (size_t)i * 12u;
        out_set->entries[i].width = rd_le32(e + 0u);
        out_set->entries[i].height = rd_le32(e + 4u);
        out_set->entries[i].level = rd_le32(e + 8u);
    }
    out_set->count = count;
    return CUI_OK;
}

void cui_multisize_free(cui_multisize_set_t *set) {
    if (!set) return;
    free(set->entries);
    memset(set, 0, sizeof(*set));
}

const char *cui_attr_name(uint32_t attr_id) {
    switch (attr_id) {
    case CUI_ATTR_ELEMENT:            return "Element";
    case CUI_ATTR_PART:               return "Part";
    case CUI_ATTR_SIZE:               return "Size";
    case CUI_ATTR_DIRECTION:          return "Direction";
    case CUI_ATTR_VALUE:              return "Value";
    case CUI_ATTR_APPEARANCE:         return "Appearance";
    case CUI_ATTR_DIMENSION1:         return "Dimension1";
    case CUI_ATTR_DIMENSION2:         return "Dimension2";
    case CUI_ATTR_STATE:              return "State";
    case CUI_ATTR_LAYER:              return "Layer";
    case CUI_ATTR_SCALE:              return "Scale";
    case CUI_ATTR_LOCALIZATION:       return "Localization";
    case CUI_ATTR_PRESENTATION_STATE: return "PresentationState";
    case CUI_ATTR_IDIOM:              return "Idiom";
    case CUI_ATTR_SUBTYPE:            return "Subtype";
    case CUI_ATTR_IDENTIFIER:         return "Identifier";
    case CUI_ATTR_PREVIOUS_VALUE:     return "PreviousValue";
    case CUI_ATTR_PREVIOUS_STATE:     return "PreviousState";
    case CUI_ATTR_DISPLAY_GAMUT:      return "DisplayGamut";
    case CUI_ATTR_DEPLOYMENT_TARGET:  return "DeploymentTarget";
    case CUI_ATTR_GLYPH_WEIGHT:       return "GlyphWeight";
    case CUI_ATTR_GLYPH_SIZE:         return "GlyphSize";
    default:                          return "Unknown";
    }
}
