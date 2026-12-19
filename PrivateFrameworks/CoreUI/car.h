/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room CoreUI Assets.car catalog parser, rendition matcher, and payload
 * decoder for EdenOS.
 * References: Docs/specs/coreui-car.md, Docs/specs/coreui-deepmap2.md.
 */

#ifndef EDEN_COREUI_CAR_H
#define EDEN_COREUI_CAR_H

#include "bom.h"
#include "deepmap2.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CUI_OK = 0,
    CUI_ERR_INVALID_ARG = -1,
    CUI_ERR_IO = -2,
    CUI_ERR_BAD_FORMAT = -3,
    CUI_ERR_NOT_FOUND = -4,
    CUI_ERR_UNSUPPORTED = -5,
    CUI_ERR_NO_MEM = -6
} cui_status_t;

/* Rendition key attribute IDs (Docs/specs/coreui-car.md §2.3) */
typedef enum {
    CUI_ATTR_ELEMENT = 1,
    CUI_ATTR_PART = 2,
    CUI_ATTR_SIZE = 3,
    CUI_ATTR_DIRECTION = 4,
    CUI_ATTR_VALUE = 6,
    CUI_ATTR_APPEARANCE = 7,
    CUI_ATTR_DIMENSION1 = 8,
    CUI_ATTR_DIMENSION2 = 9,
    CUI_ATTR_STATE = 10,
    CUI_ATTR_LAYER = 11,
    CUI_ATTR_SCALE = 12,
    CUI_ATTR_LOCALIZATION = 13,
    CUI_ATTR_PRESENTATION_STATE = 14,
    CUI_ATTR_IDIOM = 15,
    CUI_ATTR_SUBTYPE = 16,
    CUI_ATTR_IDENTIFIER = 17,
    CUI_ATTR_PREVIOUS_VALUE = 18,
    CUI_ATTR_PREVIOUS_STATE = 19,
    CUI_ATTR_DISPLAY_GAMUT = 24,
    CUI_ATTR_DEPLOYMENT_TARGET = 25,
    CUI_ATTR_GLYPH_WEIGHT = 26,
    CUI_ATTR_GLYPH_SIZE = 27
} cui_attr_id_t;

/* CSI layout / rendition class IDs (Docs/specs/coreui-car.md §3.5) */
typedef enum {
    CUI_LAYOUT_VECTOR = 9,
    CUI_LAYOUT_ONE_PART_SCALE = 12,
    CUI_LAYOUT_NINE_PART_TILE = 30,
    CUI_LAYOUT_NINE_PART_SCALE = 31,
    CUI_LAYOUT_DATA = 1000,
    CUI_LAYOUT_INTERNAL_LINK = 1003,
    CUI_LAYOUT_PACKED_IMAGE = 1004,
    CUI_LAYOUT_TEXTURE = 1007,
    CUI_LAYOUT_TEXTURE_IMAGE = 1008,
    CUI_LAYOUT_COLOR = 1009,
    CUI_LAYOUT_MULTISIZE_IMAGE = 1010,
    CUI_LAYOUT_VECTOR_RAWD = 1017,
    CUI_LAYOUT_ICON_STACK = 1019,
    CUI_LAYOUT_ICON_GROUP = 1020,
    CUI_LAYOUT_GRADIENT = 1021
} cui_layout_t;

/* CSI color space IDs (Docs/specs/coreui-car.md §6.3) */
typedef enum {
    CUI_COLORSPACE_UNSPECIFIED = 0,
    CUI_COLORSPACE_SRGB = 1,
    CUI_COLORSPACE_GRAY_GAMMA_22 = 2,
    CUI_COLORSPACE_P3 = 3,
    CUI_COLORSPACE_EXTENDED_SRGB = 4,
    CUI_COLORSPACE_EXTENDED_GRAY = 6
} cui_colorspace_t;

/* Payload kind tags */
typedef enum {
    CUI_PAYLOAD_NONE = 0,
    CUI_PAYLOAD_CELM = 1,
    CUI_PAYLOAD_COLR = 2,
    CUI_PAYLOAD_RAWD = 3,
    CUI_PAYLOAD_ARGG = 4,
    CUI_PAYLOAD_SISM = 5,
    CUI_PAYLOAD_OTHER = 6
} cui_payload_kind_t;

typedef struct {
    uint32_t coreui_version;
    uint32_t storage_version;
    uint32_t storage_timestamp;
    uint32_t rendition_count;
    char main_version[128];
    char asset_storage_version[256];
    uint8_t uuid[16];
    uint32_t associated_checksum;
    uint32_t schema_version;
    uint32_t colorspace_id;
    uint32_t key_semantics;
} cui_car_header_t;

typedef struct {
    bool present;
    char thinning_args[256];
    char platform_version[256];
    char platform[256];
    char authoring_tool[256];
} cui_extended_metadata_t;

typedef struct {
    uint16_t attr_id;
    uint16_t value;
} cui_key_token_t;

typedef struct {
    uint32_t x, y, w, h;
} cui_rect_t;

typedef struct {
    uint32_t colorspace;
    uint32_t component_count;
    double components[4];
} cui_color_t;

typedef struct {
    float location;
    char color_name[128];
} cui_gradient_stop_t;

typedef struct {
    uint32_t gradient_type;
    float start_x, start_y;
    float end_x, end_y;
    uint32_t stop_count;
    cui_gradient_stop_t *stops;
} cui_gradient_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t level;
} cui_multisize_entry_t;

typedef struct {
    uint32_t count;
    cui_multisize_entry_t *entries;
} cui_multisize_set_t;

typedef struct {
    /* CSI Header */
    uint32_t version;
    uint32_t flags;
    uint32_t width;
    uint32_t height;
    uint32_t scale_factor; /* hundredths: 100 = 1x, 200 = 2x */
    uint32_t pixel_format_fourcc;
    cui_pixfmt_t pixfmt;
    uint32_t colorspace;
    uint32_t mod_time;
    uint16_t layout;
    char name[128];
    uint32_t size_on_disk;

    /* Rendition key tokens (aligned to catalog keyformat) */
    uint32_t key_count;
    const cui_key_token_t *key_tokens;

    /* Parsed TLV metadata */
    bool has_internal_link;
    cui_rect_t internal_link_frame;
    uint32_t internal_link_layout;
    uint32_t internal_link_key_count;
    cui_key_token_t internal_link_tokens[24];

    bool has_blend_opacity;
    uint32_t blend_mode;
    float opacity;

    bool has_exif_orientation;
    uint32_t exif_orientation;

    char uti[128];

    /* Payload slice (points into catalog's BOMStore memory) */
    cui_payload_kind_t payload_kind;
    uint32_t payload_tag_le;
    const uint8_t *payload;
    uint32_t payload_len;
} cui_rendition_t;

typedef struct {
    const char *appearance_name; /* e.g. "NSAppearanceNameAqua", "NSAppearanceNameDarkAqua", or NULL */
    uint16_t scale;              /* 1, 2, 3, or 0 for default */
    uint16_t display_gamut;      /* 0 = sRGB, 1 = P3 */
} cui_lookup_query_t;

typedef struct cui_catalog cui_catalog_t;

cui_status_t cui_catalog_open_file(const char *path, cui_catalog_t **out_cat);
cui_status_t cui_catalog_open_memory(const uint8_t *buf, size_t size,
                                     cui_catalog_t **out_cat);
void cui_catalog_close(cui_catalog_t *cat);

const cui_car_header_t *cui_catalog_header(const cui_catalog_t *cat);
const cui_extended_metadata_t *cui_catalog_metadata(const cui_catalog_t *cat);

uint32_t cui_catalog_keyformat_count(const cui_catalog_t *cat);
const uint32_t *cui_catalog_keyformat(const cui_catalog_t *cat);

uint32_t cui_catalog_appearance_count(const cui_catalog_t *cat);
bool cui_catalog_find_appearance_id(const cui_catalog_t *cat, const char *name,
                                    uint16_t *out_id);

uint32_t cui_catalog_facet_count(const cui_catalog_t *cat);
uint32_t cui_catalog_rendition_count(const cui_catalog_t *cat);
const cui_rendition_t *cui_catalog_rendition_at(const cui_catalog_t *cat,
                                                uint32_t index);

/*
 * Find the best matching rendition for `asset_name` under `query`.
 * Follows macOS CoreUI lookup rules (FACETKEYS + APPEARANCEKEYS + scale/gamut).
 */
cui_status_t cui_catalog_lookup(const cui_catalog_t *cat,
                                const char *asset_name,
                                const cui_lookup_query_t *query,
                                const cui_rendition_t **out_rend);

/*
 * Find the best matching decodable bitmap rendition for a multi-size icon set
 * (e.g. AppIcon) given a requested point size (`desired_point_size`, or 0 for
 * largest available) and `query` (scale 1/2, appearance, gamut).
 */
cui_status_t cui_catalog_lookup_icon(const cui_catalog_t *cat,
                                     const char *asset_name,
                                     const cui_lookup_query_t *query,
                                     uint32_t desired_point_size,
                                     const cui_rendition_t **out_rend);

/*
 * Decode a bitmap rendition (handles both direct CELM bitmaps and layout 1003
 * internal links into layout 1004 packed image atlases).
 */
cui_status_t cui_catalog_decode_bitmap(const cui_catalog_t *cat,
                                       const cui_rendition_t *rend,
                                       cui_bitmap_t *out_bmp);

/* Decode a COLR named color rendition. */
cui_status_t cui_rendition_decode_color(const cui_rendition_t *rend,
                                        cui_color_t *out_color);

/* Decode a RAWD data/PDF/SVG rendition (decompresses version 1 bvxn/LZFSE). */
cui_status_t cui_rendition_decode_rawdata(const cui_rendition_t *rend,
                                          uint8_t **out_data,
                                          size_t *out_len);

/* Decode an ARGG named gradient rendition. Caller frees via cui_gradient_free. */
cui_status_t cui_rendition_decode_gradient(const cui_rendition_t *rend,
                                           cui_gradient_t *out_grad);
void cui_gradient_free(cui_gradient_t *grad);

/* Decode a SISM multisize image set rendition. Caller frees via cui_multisize_free. */
cui_status_t cui_rendition_decode_multisize(const cui_rendition_t *rend,
                                            cui_multisize_set_t *out_set);
void cui_multisize_free(cui_multisize_set_t *set);

/* Human-readable attribute name (matches assetutil without kCRTheme/Name). */
const char *cui_attr_name(uint32_t attr_id);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREUI_CAR_H */
