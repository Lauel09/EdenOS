/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreUISymbols.m -- Thread-safe Harmony Vector Symbol Pack loader & PlutoSVG renderer.
 *
 * Reads SymbolMap.plist and mmap'd zlib-compressed HarmonySymbols.pack (HSYM v1)
 * from /System/Library/CoreServices/CoreGlyphs.bundle (or EDEN_COREGLYPHS_BUNDLE),
 * rasterizes arbitrary-DPI vector SVGs with PlutoSVG + PlutoVG (pure C99), and
 * caches premultiplied RGBA8 bitmaps in a bounded os_unfair_lock-protected LRU
 * cache (<= 256 slots AND <= 4 MB memory cap).
 */

#import <Foundation/Foundation.h>
#import "CoreUI.h"
#import "CoreUISymbols.h"

#define PLUTOVG_BUILD_STATIC 1
#define PLUTOSVG_BUILD_STATIC 1
#include <plutosvg.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <math.h>
#include <os/lock.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define CUI_SYM_DEFAULT_BUNDLE "/System/Library/CoreServices/CoreGlyphs.bundle"
#define CUI_SYM_LRU_MAX_SLOTS  256u
#define CUI_SYM_LRU_MAX_BYTES  (4u * 1024u * 1024u) /* 4 MB hard cap */

#define HSYM_MAGIC   0x4D595348u /* 'HSYM' */
#define HSYM_VERSION 1u

/* ========================================================================= */
/* HSYM v1 Binary Archive Structures                                         */
/* ========================================================================= */

typedef struct __attribute__((packed)) hsym_header_s {
    uint32_t magic;
    uint32_t version;
    uint32_t entry_count;
    uint32_t index_off;
    uint32_t str_off;
    uint32_t str_len;
    uint32_t data_off;
    uint32_t data_len;
} hsym_header_t;

typedef struct __attribute__((packed)) hsym_record_s {
    uint64_t hash;
    uint32_t name_off;
    uint32_t name_len;
    uint32_t data_off;
    uint32_t comp_size;
    uint32_t raw_size;
    uint32_t flags;
} hsym_record_t;

static uint64_t cui_fnv1a64(const char *s, size_t len) {
    uint64_t h = 0xcbf29ce484222325ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint64_t)(unsigned char)s[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}

static const char *const kWeightNames[6] = {
    "thin", "light", "regular", "bold", "fill", "duotone"
};

/* ========================================================================= */
/* Bounded LRU Cache (<= 256 slots AND <= 4 MB bytes)                        */
/* ========================================================================= */

typedef struct cui_lru_node_s {
    char     *key;
    uint8_t  *rgba;
    size_t    byte_size;
    int       px;
    struct cui_lru_node_s *prev;
    struct cui_lru_node_s *next;
} cui_lru_node_t;

static os_unfair_lock   g_sym_lock       = OS_UNFAIR_LOCK_INIT;
static bool             g_sym_loaded     = false;
static const uint8_t   *g_pack_map       = NULL;
static size_t           g_pack_size      = 0;
static const hsym_header_t *g_pack_hdr   = NULL;
static const hsym_record_t *g_pack_index = NULL;
static const char      *g_pack_strings   = NULL;

static NSDictionary    *g_symbols_dict   = nil;
static NSDictionary    *g_aliases_dict   = nil;
static NSDictionary    *g_app_icons_dict = nil;
static NSArray         *g_sorted_names   = nil;

static cui_lru_node_t  *g_lru_head       = NULL;
static cui_lru_node_t  *g_lru_tail       = NULL;
static size_t           g_lru_count      = 0;
static size_t           g_lru_bytes      = 0;

static void cui_lru_unlink_locked(cui_lru_node_t *node) {
    if (node->prev) node->prev->next = node->next;
    else g_lru_head = node->next;
    if (node->next) node->next->prev = node->prev;
    else g_lru_tail = node->prev;
    node->prev = NULL;
    node->next = NULL;
}

static void cui_lru_push_front_locked(cui_lru_node_t *node) {
    node->prev = NULL;
    node->next = g_lru_head;
    if (g_lru_head) g_lru_head->prev = node;
    else g_lru_tail = node;
    g_lru_head = node;
}

static void cui_lru_evict_tail_locked(void) {
    cui_lru_node_t *victim = g_lru_tail;
    if (!victim) return;
    cui_lru_unlink_locked(victim);
    g_lru_count--;
    if (g_lru_bytes >= victim->byte_size) g_lru_bytes -= victim->byte_size;
    else g_lru_bytes = 0;
    free(victim->key);
    free(victim->rgba);
    free(victim);
}

static uint8_t *cui_lru_lookup_copy_locked(const char *cache_key, int px) {
    for (cui_lru_node_t *n = g_lru_head; n; n = n->next) {
        if (n->px == px && strcmp(n->key, cache_key) == 0) {
            if (n != g_lru_head) {
                cui_lru_unlink_locked(n);
                cui_lru_push_front_locked(n);
            }
            uint8_t *copy = (uint8_t *)malloc(n->byte_size);
            if (copy) memcpy(copy, n->rgba, n->byte_size);
            return copy;
        }
    }
    return NULL;
}

static void cui_lru_insert_locked(const char *cache_key, int px, const uint8_t *rgba, size_t byte_size) {
    if (!cache_key || !rgba || byte_size == 0 || byte_size > CUI_SYM_LRU_MAX_BYTES) {
        return;
    }
    /* Avoid duplicates if another thread raced to insert the same key. */
    for (cui_lru_node_t *n = g_lru_head; n; n = n->next) {
        if (n->px == px && strcmp(n->key, cache_key) == 0) {
            if (n != g_lru_head) {
                cui_lru_unlink_locked(n);
                cui_lru_push_front_locked(n);
            }
            return;
        }
    }
    while ((g_lru_count >= CUI_SYM_LRU_MAX_SLOTS ||
            g_lru_bytes + byte_size > CUI_SYM_LRU_MAX_BYTES) &&
           g_lru_tail != NULL) {
        cui_lru_evict_tail_locked();
    }
    if (g_lru_count >= CUI_SYM_LRU_MAX_SLOTS ||
        g_lru_bytes + byte_size > CUI_SYM_LRU_MAX_BYTES) {
        return;
    }

    cui_lru_node_t *node = (cui_lru_node_t *)calloc(1, sizeof(cui_lru_node_t));
    if (!node) return;
    node->key = strdup(cache_key);
    node->rgba = (uint8_t *)malloc(byte_size);
    if (!node->key || !node->rgba) {
        free(node->key);
        free(node->rgba);
        free(node);
        return;
    }
    memcpy(node->rgba, rgba, byte_size);
    node->byte_size = byte_size;
    node->px = px;
    cui_lru_push_front_locked(node);
    g_lru_count++;
    g_lru_bytes += byte_size;
}

/* ========================================================================= */
/* Pack Loader & Binary Search                                               */
/* ========================================================================= */

static void cui_sym_ensure_loaded_locked(void) {
    if (g_sym_loaded) return;
    g_sym_loaded = true;

    const char *env_bundle = getenv("EDEN_COREGLYPHS_BUNDLE");
    NSString *bundlePath = (env_bundle && env_bundle[0])
        ? [NSString stringWithUTF8String:env_bundle]
        : @CUI_SYM_DEFAULT_BUNDLE;

    NSString *resDir = [bundlePath stringByAppendingPathComponent:@"Contents/Resources"];
    NSString *plistPath = [resDir stringByAppendingPathComponent:@"SymbolMap.plist"];
    NSString *packPath  = [resDir stringByAppendingPathComponent:@"HarmonySymbols.pack"];

    NSData *plistData = [NSData dataWithContentsOfFile:plistPath];
    if (plistData) {
        id obj = [NSPropertyListSerialization propertyListWithData:plistData
                                                           options:NSPropertyListImmutable
                                                            format:NULL
                                                             error:NULL];
        if ([obj isKindOfClass:[NSDictionary class]]) {
            NSDictionary *root = (NSDictionary *)obj;
            id syms = root[@"Symbols"];
            id aliases = root[@"Aliases"];
            id apps = root[@"HarmonyAppIcons"];
            if ([syms isKindOfClass:[NSDictionary class]]) {
                g_symbols_dict = syms;
                g_sorted_names = [[syms allKeys] sortedArrayUsingSelector:@selector(compare:)];
            }
            if ([aliases isKindOfClass:[NSDictionary class]]) {
                g_aliases_dict = aliases;
            }
            if ([apps isKindOfClass:[NSDictionary class]]) {
                g_app_icons_dict = apps;
            }
        }
    }

    int fd = open([packPath fileSystemRepresentation], O_RDONLY);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < (off_t)sizeof(hsym_header_t)) {
        close(fd);
        return;
    }
    size_t sz = (size_t)st.st_size;
    void *base = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (base == MAP_FAILED) return;

    const hsym_header_t *hdr = (const hsym_header_t *)base;
    if (hdr->magic != HSYM_MAGIC || hdr->version != HSYM_VERSION) {
        munmap(base, sz);
        return;
    }
    size_t idx_end = (size_t)hdr->index_off + (size_t)hdr->entry_count * sizeof(hsym_record_t);
    size_t str_end = (size_t)hdr->str_off + (size_t)hdr->str_len;
    size_t dat_end = (size_t)hdr->data_off + (size_t)hdr->data_len;
    if (idx_end > sz || str_end > sz || dat_end > sz) {
        munmap(base, sz);
        return;
    }

    g_pack_map     = (const uint8_t *)base;
    g_pack_size    = sz;
    g_pack_hdr     = hdr;
    g_pack_index   = (const hsym_record_t *)(g_pack_map + hdr->index_off);
    g_pack_strings = (const char *)(g_pack_map + hdr->str_off);
}

static const hsym_record_t *cui_pack_find_locked(const char *key) {
    if (!g_pack_hdr || !g_pack_index || !key) return NULL;
    size_t klen = strlen(key);
    uint64_t h = cui_fnv1a64(key, klen);

    uint32_t lo = 0, hi = g_pack_hdr->entry_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        const hsym_record_t *rec = &g_pack_index[mid];
        if (rec->hash < h) {
            lo = mid + 1u;
        } else if (rec->hash > h) {
            hi = mid;
        } else {
            /* Hash match; compare key string lexicographically. */
            if ((size_t)rec->name_off + (size_t)rec->name_len > g_pack_hdr->str_len) return NULL;
            const char *rname = g_pack_strings + rec->name_off;
            int cmp = strncmp(rname, key, klen);
            if (cmp == 0 && rec->name_len == (uint32_t)klen) return rec;
            if (cmp < 0 || (cmp == 0 && rec->name_len < (uint32_t)klen)) lo = mid + 1u;
            else hi = mid;
        }
    }
    return NULL;
}

/* Copies and decompresses the SVG bytes for `pack_key` (caller frees). */
static char *cui_pack_copy_svg_locked(const char *pack_key, size_t *out_len) {
    const hsym_record_t *rec = cui_pack_find_locked(pack_key);
    if (!rec || rec->raw_size == 0 || rec->raw_size > 2u * 1024u * 1024u) return NULL;
    if ((size_t)rec->data_off + (size_t)rec->comp_size > g_pack_size) return NULL;

    char *svg = (char *)malloc((size_t)rec->raw_size + 1u);
    if (!svg) return NULL;

    uLongf dest_len = (uLongf)rec->raw_size;
    int rc = uncompress((Bytef *)svg, &dest_len,
                        (const Bytef *)(g_pack_map + rec->data_off),
                        (uLong)rec->comp_size);
    if (rc != Z_OK || dest_len != (uLongf)rec->raw_size) {
        free(svg);
        return NULL;
    }
    svg[rec->raw_size] = '\0';
    if (out_len) *out_len = (size_t)rec->raw_size;
    return svg;
}

/* ========================================================================= */
/* Symbol Lookup & 3-Stage Fallback                                          */
/* ========================================================================= */

CUISymbolWeight CUISymbolWeightFromFontWeight(double fontWeight) {
    if (isnan(fontWeight)) return CUISymbolWeightRegular;
    if (fontWeight <= -0.55) return CUISymbolWeightThin;
    if (fontWeight <= -0.25) return CUISymbolWeightLight;
    if (fontWeight >= 0.30)  return CUISymbolWeightBold;
    return CUISymbolWeightRegular;
}

static NSDictionary *cui_lookup_exact_locked(NSString *name) {
    if (!name || !g_symbols_dict) return nil;
    id entry = g_symbols_dict[name];
    if ([entry isKindOfClass:[NSDictionary class]]) return (NSDictionary *)entry;
    if (g_aliases_dict) {
        NSString *canon = g_aliases_dict[name];
        if ([canon isKindOfClass:[NSString class]]) {
            entry = g_symbols_dict[canon];
            if ([entry isKindOfClass:[NSDictionary class]]) return (NSDictionary *)entry;
        }
    }
    return nil;
}

/* Resolves symbolName -> HSYM pack key.
 * If allowFallback is false, only exact/alias matches succeed.
 * If allowFallback is true, performs 3-stage deterministic fallback:
 *   1. Exact / alias match (and automatic .fill -> base with fill weight)
 *   2. Strip .circle.fill / .square.fill / .fill / .circle / .square
 *   3. Deterministic questionmark.square.dashed fallback.
 */
static bool cui_resolve_pack_key_locked(NSString *symbolName,
                                        double fontWeight,
                                        CUISymbolRenderMode renderMode,
                                        bool allowFallback,
                                        char *out_key,
                                        size_t out_key_cap,
                                        bool *out_is_multicolor) {
    if (out_is_multicolor) *out_is_multicolor = false;
    if (!symbolName || symbolName.length == 0) return false;

    bool requested_fill = false;
    NSDictionary *entry = cui_lookup_exact_locked(symbolName);

    if (!entry && [symbolName hasSuffix:@".fill"]) {
        NSString *base = [symbolName substringToIndex:symbolName.length - 5];
        entry = cui_lookup_exact_locked(base);
        if (entry) requested_fill = true;
    }

    if (!entry && allowFallback) {
        static NSString *const suffixes[] = {
            @".circle.fill", @".square.fill", @".circle", @".square", @".fill"
        };
        for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i) {
            if ([symbolName hasSuffix:suffixes[i]] && symbolName.length > suffixes[i].length) {
                NSString *base = [symbolName substringToIndex:symbolName.length - suffixes[i].length];
                entry = cui_lookup_exact_locked(base);
                if (entry) {
                    if ([suffixes[i] hasSuffix:@".fill"]) requested_fill = true;
                    break;
                }
            }
        }
    }

    if (!entry && allowFallback) {
        entry = cui_lookup_exact_locked(@"questionmark.square.dashed");
        if (!entry) entry = cui_lookup_exact_locked(@"questionmark.circle");
    }

    if (!entry) return false;

    NSString *source = entry[@"Source"];
    NSString *assetId = entry[@"AssetID"];
    NSString *defWeight = entry[@"DefaultWeight"];
    if (![source isKindOfClass:[NSString class]] || ![assetId isKindOfClass:[NSString class]]) {
        return false;
    }

    if ([source isEqualToString:@"phosphor"]) {
        const char *wstr = "regular";
        if (renderMode == CUISymbolRenderModeHierarchical ||
            renderMode == CUISymbolRenderModePalette) {
            wstr = "duotone";
        } else if (requested_fill ||
                   ([defWeight isKindOfClass:[NSString class]] && [defWeight isEqualToString:@"fill"])) {
            wstr = "fill";
        } else if (!isnan(fontWeight)) {
            CUISymbolWeight w = CUISymbolWeightFromFontWeight(fontWeight);
            wstr = kWeightNames[(int)w];
        } else if ([defWeight isKindOfClass:[NSString class]] && defWeight.length > 0) {
            wstr = [defWeight UTF8String];
        }
        snprintf(out_key, out_key_cap, "p:%s:%s", [assetId UTF8String], wstr);
        return true;
    }
    if ([source isEqualToString:@"lucide"]) {
        snprintf(out_key, out_key_cap, "l:%s", [assetId UTF8String]);
        return true;
    }
    if ([source isEqualToString:@"eden"]) {
        snprintf(out_key, out_key_cap, "e:%s", [assetId UTF8String]);
        return true;
    }
    return false;
}

/* ========================================================================= */
/* PlutoSVG Rasterizer + Palette Callback + CGImage Creation                 */
/* ========================================================================= */

typedef struct cui_palette_ctx_s {
    plutovg_color_t secondary;
    bool            has_secondary;
} cui_palette_ctx_t;

static bool cui_plutosvg_palette_cb(void *closure,
                                    const char *name,
                                    int length,
                                    plutovg_color_t *color) {
    const cui_palette_ctx_t *ctx = (const cui_palette_ctx_t *)closure;
    if (!ctx || !ctx->has_secondary || !name || !color) return false;
    if ((length == 9 && strncmp(name, "secondary", 9) == 0) ||
        (length == 11 && strncmp(name, "--secondary", 11) == 0)) {
        *color = ctx->secondary;
        return true;
    }
    return false;
}

static double cui_clamp01(double v) {
    if (isnan(v) || v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

static uint32_t cui_pack_rgba32(plutovg_color_t c) {
    uint32_t r = (uint32_t)llround(cui_clamp01(c.r) * 255.0);
    uint32_t g = (uint32_t)llround(cui_clamp01(c.g) * 255.0);
    uint32_t b = (uint32_t)llround(cui_clamp01(c.b) * 255.0);
    uint32_t a = (uint32_t)llround(cui_clamp01(c.a) * 255.0);
    return (r << 24) | (g << 16) | (b << 8) | a;
}

/* Renders an SVG buffer into a newly malloc'd premultiplied RGBA8 buffer of px*px*4 bytes. */
static uint8_t *cui_rasterize_svg_rgba(const char *svg_data,
                                       size_t svg_len,
                                       int px,
                                       const plutovg_color_t *primary,
                                       const cui_palette_ctx_t *palette_ctx) {
    if (!svg_data || svg_len == 0 || px <= 0) return NULL;

    plutosvg_document_t *doc = plutosvg_document_load_from_data(
        svg_data, (int)svg_len, (float)px, (float)px, NULL, NULL);
    if (!doc) return NULL;

    plutovg_surface_t *surf = plutosvg_document_render_to_surface(
        doc, NULL, px, px, primary,
        (palette_ctx && palette_ctx->has_secondary) ? cui_plutosvg_palette_cb : NULL,
        (void *)palette_ctx);
    plutosvg_document_destroy(doc);
    if (!surf) return NULL;

    int w = plutovg_surface_get_width(surf);
    int h = plutovg_surface_get_height(surf);
    int stride = plutovg_surface_get_stride(surf);
    const uint8_t *src = plutovg_surface_get_data(surf);

    if (!src || w != px || h != px) {
        plutovg_surface_destroy(surf);
        return NULL;
    }

    size_t total = (size_t)px * (size_t)px * 4u;
    uint8_t *rgba = (uint8_t *)malloc(total);
    if (!rgba) {
        plutovg_surface_destroy(surf);
        return NULL;
    }

    /* Swizzle PlutoVG premultiplied ARGB32 (little-endian BGRA) -> premultiplied RGBA8. */
    for (int y = 0; y < px; ++y) {
        const uint8_t *srow = src + (size_t)y * (size_t)stride;
        uint8_t *drow = rgba + (size_t)y * (size_t)px * 4u;
        for (int x = 0; x < px; ++x) {
            drow[x * 4 + 0] = srow[x * 4 + 2]; /* R */
            drow[x * 4 + 1] = srow[x * 4 + 1]; /* G */
            drow[x * 4 + 2] = srow[x * 4 + 0]; /* B */
            drow[x * 4 + 3] = srow[x * 4 + 3]; /* A */
        }
    }

    plutovg_surface_destroy(surf);
    return rgba;
}

static void cui_sym_free_rgba_cb(void *info, const void *data, size_t size) {
    (void)info;
    (void)size;
    free((void *)data);
}

/* Takes ownership of `rgba` (which MUST be malloc'd of px*px*4 bytes). */
static CGImageRef cui_make_cgimage_from_rgba_owned(uint8_t *rgba, int px) {
    if (!rgba || px <= 0) {
        free(rgba);
        return NULL;
    }
    size_t bpr = (size_t)px * 4u;
    size_t total = bpr * (size_t)px;

    typedef void *(*fn_cs_t)(void);
    typedef void *(*fn_dp_t)(void *, const void *, size_t, void *);
    typedef CGImageRef (*fn_img_t)(size_t, size_t, size_t, size_t, size_t, void *, uint32_t,
                                   void *, const CGFloat *, bool, int);
    typedef void (*fn_rel_t)(void *);

    fn_cs_t fnCS = (fn_cs_t)dlsym(RTLD_DEFAULT, "CGColorSpaceCreateDeviceRGB");
    fn_dp_t fnDP = (fn_dp_t)dlsym(RTLD_DEFAULT, "CGDataProviderCreateWithData");
    fn_img_t fnImg = (fn_img_t)dlsym(RTLD_DEFAULT, "CGImageCreate");
    fn_rel_t fnRelCS = (fn_rel_t)dlsym(RTLD_DEFAULT, "CGColorSpaceRelease");
    fn_rel_t fnRelDP = (fn_rel_t)dlsym(RTLD_DEFAULT, "CGDataProviderRelease");

    if (!fnCS || !fnDP || !fnImg) {
        free(rgba);
        return NULL;
    }

    void *cs = fnCS();
    void *dp = fnDP(NULL, rgba, total, (void *)&cui_sym_free_rgba_cb);
    CGImageRef img = NULL;
    if (cs && dp) {
        img = fnImg((size_t)px, (size_t)px, 8, 32, bpr, cs,
                    1 /* kCGImageAlphaPremultipliedLast */, dp, NULL, false, 0);
    }
    if (dp && fnRelDP) fnRelDP(dp);
    else if (!dp) free(rgba);
    if (cs && fnRelCS) fnRelCS(cs);
    return img;
}

static CGImageRef cui_render_pack_key_cached(const char *pack_key,
                                             int px,
                                             CUISymbolRenderMode renderMode,
                                             const plutovg_color_t *primary,
                                             const cui_palette_ctx_t *palette_ctx) {
    char cache_key[256];
    uint32_t pcol = primary ? cui_pack_rgba32(*primary) : 0xFFFFFFFFu;
    uint32_t scol = (palette_ctx && palette_ctx->has_secondary)
        ? cui_pack_rgba32(palette_ctx->secondary) : 0u;
    snprintf(cache_key, sizeof(cache_key), "%s|%d|%u|%08x|%08x",
             pack_key, px, (unsigned)renderMode, pcol, scol);

    /* Fast path: LRU hit. */
    os_unfair_lock_lock(&g_sym_lock);
    uint8_t *cached = cui_lru_lookup_copy_locked(cache_key, px);
    if (cached) {
        os_unfair_lock_unlock(&g_sym_lock);
        return cui_make_cgimage_from_rgba_owned(cached, px);
    }

    /* Decompress SVG while holding lock, then rasterize lock-free. */
    size_t svg_len = 0;
    char *svg_data = cui_pack_copy_svg_locked(pack_key, &svg_len);
    os_unfair_lock_unlock(&g_sym_lock);

    if (!svg_data) return NULL;

    uint8_t *rgba = cui_rasterize_svg_rgba(svg_data, svg_len, px, primary, palette_ctx);
    free(svg_data);
    if (!rgba) return NULL;

    size_t byte_size = (size_t)px * (size_t)px * 4u;
    os_unfair_lock_lock(&g_sym_lock);
    cui_lru_insert_locked(cache_key, px, rgba, byte_size);
    os_unfair_lock_unlock(&g_sym_lock);

    return cui_make_cgimage_from_rgba_owned(rgba, px);
}

/* ========================================================================= */
/* Public C API                                                              */
/* ========================================================================= */

bool CUISystemSymbolExists(CFStringRef symbolName) {
    if (!symbolName) return false;
    @autoreleasepool {
        char pack_key[160];
        os_unfair_lock_lock(&g_sym_lock);
        cui_sym_ensure_loaded_locked();
        bool found = cui_resolve_pack_key_locked((__bridge NSString *)symbolName,
                                                 NAN,
                                                 CUISymbolRenderModeMonochrome,
                                                 false /* strict */,
                                                 pack_key, sizeof(pack_key), NULL);
        if (found) {
            found = (cui_pack_find_locked(pack_key) != NULL);
        }
        os_unfair_lock_unlock(&g_sym_lock);
        return found;
    }
}

CFArrayRef CUICopyAllSystemSymbolNames(void) {
    @autoreleasepool {
        os_unfair_lock_lock(&g_sym_lock);
        cui_sym_ensure_loaded_locked();
        NSArray *names = g_sorted_names ? [g_sorted_names copy] : @[];
        os_unfair_lock_unlock(&g_sym_lock);
        return (__bridge_retained CFArrayRef)names;
    }
}

CGImageRef CUICopySystemSymbolImage(CFStringRef symbolName,
                                    double pointSize,
                                    double scaleFactor) {
    static const double white[4] = { 1.0, 1.0, 1.0, 1.0 };
    return CUICopySystemSymbolImageEx(symbolName, pointSize, scaleFactor,
                                      NAN, CUISymbolRenderModeMonochrome, white, 1);
}

CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName,
                                          double pointSize,
                                          double scaleFactor,
                                          double r,
                                          double g,
                                          double b,
                                          double a) {
    double rgba[4] = { r, g, b, a };
    return CUICopySystemSymbolImageEx(symbolName, pointSize, scaleFactor,
                                      NAN, CUISymbolRenderModeMonochrome, rgba, 1);
}

CGImageRef CUICopySystemSymbolImageEx(CFStringRef symbolName,
                                      double pointSize,
                                      double scaleFactor,
                                      double fontWeight,
                                      CUISymbolRenderMode renderMode,
                                      const double *rgbaColors,
                                      size_t colorCount) {
    if (!symbolName) return NULL;
    if (pointSize <= 0.0 || isnan(pointSize)) pointSize = 16.0;
    if (scaleFactor <= 0.0 || isnan(scaleFactor)) scaleFactor = 1.0;

    int px = (int)llround(pointSize * scaleFactor);
    if (px < 1) px = 1;
    if (px > 1024) px = 1024;

    plutovg_color_t primary = PLUTOVG_MAKE_COLOR(1.0f, 1.0f, 1.0f, 1.0f);
    if (rgbaColors && colorCount >= 1) {
        primary = PLUTOVG_MAKE_COLOR(
            (float)cui_clamp01(rgbaColors[0]),
            (float)cui_clamp01(rgbaColors[1]),
            (float)cui_clamp01(rgbaColors[2]),
            (float)cui_clamp01(rgbaColors[3]));
    }

    cui_palette_ctx_t pctx;
    memset(&pctx, 0, sizeof(pctx));
    if (renderMode == CUISymbolRenderModePalette && rgbaColors && colorCount >= 2) {
        pctx.has_secondary = true;
        pctx.secondary = PLUTOVG_MAKE_COLOR(
            (float)cui_clamp01(rgbaColors[4]),
            (float)cui_clamp01(rgbaColors[5]),
            (float)cui_clamp01(rgbaColors[6]),
            (float)cui_clamp01(rgbaColors[7]));
    } else if (renderMode == CUISymbolRenderModeHierarchical) {
        pctx.has_secondary = true;
        pctx.secondary = PLUTOVG_MAKE_COLOR(
            primary.r, primary.g, primary.b, primary.a * 0.35f);
    } else {
        pctx.has_secondary = true;
        pctx.secondary = PLUTOVG_MAKE_COLOR(
            primary.r, primary.g, primary.b, primary.a * 0.25f);
    }

    @autoreleasepool {
        char pack_key[160];
        os_unfair_lock_lock(&g_sym_lock);
        cui_sym_ensure_loaded_locked();
        bool ok = cui_resolve_pack_key_locked((__bridge NSString *)symbolName,
                                              fontWeight,
                                              renderMode,
                                              true /* allowFallback */,
                                              pack_key, sizeof(pack_key), NULL);
        os_unfair_lock_unlock(&g_sym_lock);
        if (!ok) return NULL;
        return cui_render_pack_key_cached(pack_key, px, renderMode, &primary, &pctx);
    }
}

CGImageRef CUICopyHarmonyAppIcon(CFStringRef appIdentifier,
                                 CUIHarmonyThemeFamily themeFamily,
                                 double pointSize,
                                 double scaleFactor) {
    if (!appIdentifier) return NULL;
    if (pointSize <= 0.0 || isnan(pointSize)) pointSize = 64.0;
    if (scaleFactor <= 0.0 || isnan(scaleFactor)) scaleFactor = 2.0;

    int px = (int)llround(pointSize * scaleFactor);
    if (px < 1) px = 1;
    if (px > 1024) px = 1024;

    @autoreleasepool {
        NSString *appId = [(__bridge NSString *)appIdentifier lowercaseString];
        const char *style = (themeFamily == CUIHarmonyThemeFamilyClassic) ? "classic" : "modern";
        char pack_key[160];

        os_unfair_lock_lock(&g_sym_lock);
        cui_sym_ensure_loaded_locked();
        snprintf(pack_key, sizeof(pack_key), "app:%s:%s", style, [appId UTF8String]);
        bool found = (cui_pack_find_locked(pack_key) != NULL);
        if (!found) {
            snprintf(pack_key, sizeof(pack_key), "gen:%s", [appId UTF8String]);
            found = (cui_pack_find_locked(pack_key) != NULL);
        }
        os_unfair_lock_unlock(&g_sym_lock);

        if (!found) return NULL;

        plutovg_color_t defColor = PLUTOVG_MAKE_COLOR(1.0f, 1.0f, 1.0f, 1.0f);
        cui_palette_ctx_t pctx;
        memset(&pctx, 0, sizeof(pctx));
        return cui_render_pack_key_cached(pack_key, px, CUISymbolRenderModeMulticolor,
                                          &defColor, &pctx);
    }
}

void CUIGetSymbolCacheStats(size_t *outEntries,
                            size_t *outBytesUsed,
                            size_t *outByteBudget) {
    os_unfair_lock_lock(&g_sym_lock);
    if (outEntries) *outEntries = g_lru_count;
    if (outBytesUsed) *outBytesUsed = g_lru_bytes;
    if (outByteBudget) *outByteBudget = CUI_SYM_LRU_MAX_BYTES;
    os_unfair_lock_unlock(&g_sym_lock);
}

size_t CUIGetSymbolPackSize(void) {
    os_unfair_lock_lock(&g_sym_lock);
    cui_sym_ensure_loaded_locked();
    size_t sz = g_pack_size;
    os_unfair_lock_unlock(&g_sym_lock);
    return sz;
}

size_t CUIGetSymbolCount(void) {
    os_unfair_lock_lock(&g_sym_lock);
    cui_sym_ensure_loaded_locked();
    size_t n = g_sorted_names ? [g_sorted_names count] : 0u;
    os_unfair_lock_unlock(&g_sym_lock);
    return n;
}

/* ========================================================================= */
/* Objective-C CUICatalog System Symbol & Harmony Icon Helpers               */
/* ========================================================================= */

@implementation CUICatalog (CUISystemSymbols)

- (nullable CGImageRef)systemSymbolImageWithName:(NSString *)name
                                       pointSize:(CGFloat)pointSize
                                     scaleFactor:(CGFloat)scaleFactor {
    if (!name) return NULL;
    return CUICopySystemSymbolImage((__bridge CFStringRef)name,
                                    (double)pointSize,
                                    (double)scaleFactor);
}

+ (nullable CGImageRef)systemSymbolImageWithName:(NSString *)name
                                       pointSize:(CGFloat)pointSize
                                     scaleFactor:(CGFloat)scaleFactor {
    if (!name) return NULL;
    return CUICopySystemSymbolImage((__bridge CFStringRef)name,
                                    (double)pointSize,
                                    (double)scaleFactor);
}

+ (nullable CGImageRef)systemSymbolImageWithName:(NSString *)name
                                       pointSize:(CGFloat)pointSize
                                     scaleFactor:(CGFloat)scaleFactor
                                      fontWeight:(double)fontWeight
                                      renderMode:(CUISymbolRenderMode)renderMode {
    if (!name) return NULL;
    return CUICopySystemSymbolImageEx((__bridge CFStringRef)name,
                                      (double)pointSize,
                                      (double)scaleFactor,
                                      fontWeight,
                                      renderMode,
                                      NULL, 0);
}

+ (nullable CGImageRef)harmonyAppIconWithIdentifier:(NSString *)appId
                                        themeFamily:(CUIHarmonyThemeFamily)themeFamily
                                          pointSize:(CGFloat)pointSize
                                        scaleFactor:(CGFloat)scaleFactor {
    if (!appId) return NULL;
    return CUICopyHarmonyAppIcon((__bridge CFStringRef)appId,
                                 themeFamily,
                                 (double)pointSize,
                                 (double)scaleFactor);
}

@end
