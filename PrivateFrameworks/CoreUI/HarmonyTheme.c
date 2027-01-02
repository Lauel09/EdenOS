/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HarmonyTheme.c -- Thread-safe mmap'd HTHM v2 HarmonyTheme.car registry and token reader.
 *
 * Falls back to the build-time generated Modern blob (HarmonyThemeFallback.h)
 * if the catalog is missing, wrong-version, or corrupt.
 */

#include "HarmonyTheme.h"

#include <ctype.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <os/lock.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(EDEN_HARMONY_FALLBACK_HEADER)
#include EDEN_HARMONY_FALLBACK_HEADER
#define HTHM_HAS_BUILTIN_FALLBACK 1
#elif defined(__has_include)
#if __has_include("HarmonyThemeFallback.h")
#include "HarmonyThemeFallback.h"
#define HTHM_HAS_BUILTIN_FALLBACK 1
#endif
#endif

#define CUI_HARMONY_THEME_DEFAULT_PATH \
    "/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car"

#define HTHM_MAGIC   0x4D485448u /* 'HTHM' */
#define HTHM_VERSION 2u
#define HTHM_MAX_THEMES 64u

typedef struct __attribute__((packed)) hthm_header_s {
    uint32_t magic;
    uint32_t version;
    uint32_t flags;
    uint32_t theme_count;
    uint32_t color_count;
    uint32_t metric_count;
    uint32_t accent_count;
    uint32_t material_count;
    uint32_t style_count;
    uint32_t option_count;
    uint32_t str_off;
    uint32_t str_len;
    uint32_t default_theme_index;
} hthm_header_t;

typedef struct __attribute__((packed)) hthm_theme_rec_s {
    uint32_t theme_index;
    uint32_t legacy_family;
    uint32_t id_off;
    uint32_t name_off;
    uint32_t flags;
} hthm_theme_rec_t;

typedef struct __attribute__((packed)) hthm_color_rec_s {
    uint8_t  theme_index;
    uint8_t  appearance;
    uint16_t reserved;
    uint32_t name_off;
    uint64_t name_hash;
    float    r;
    float    g;
    float    b;
    float    a;
} hthm_color_rec_t;

typedef struct __attribute__((packed)) hthm_metric_rec_s {
    uint8_t  theme_index;
    uint8_t  pad[3];
    uint32_t name_off;
    uint64_t name_hash;
    double   value;
} hthm_metric_rec_t;

typedef struct __attribute__((packed)) hthm_accent_rec_s {
    uint32_t accent_id;
    uint32_t name_off;
    float    fills[4][4]; /* [appearance][rgba] */
    float    texts[4][4]; /* [appearance][rgba] */
} hthm_accent_rec_t;

typedef struct __attribute__((packed)) hthm_material_rec_s {
    uint8_t  theme_index;
    uint8_t  material_id;
    uint16_t reserved;
    float    blur_radius;
    float    saturation;
    float    corner_radius;
    float    light_r;
    float    light_g;
    float    light_b;
    float    light_alpha;
    float    dark_r;
    float    dark_g;
    float    dark_b;
    float    dark_alpha;
} hthm_material_rec_t;

typedef struct __attribute__((packed)) hthm_style_rec_s {
    uint8_t  theme_index;
    uint8_t  pad[3];
    uint32_t part_off;
    uint64_t part_hash;
    uint32_t value_off;
} hthm_style_rec_t;

typedef struct __attribute__((packed)) hthm_option_rec_s {
    uint8_t  theme_index;
    uint8_t  pad[3];
    uint32_t option_off;
    uint64_t option_hash;
} hthm_option_rec_t;

static os_unfair_lock g_theme_lock = OS_UNFAIR_LOCK_INIT;
static bool           g_theme_init = false;
static const uint8_t *g_theme_map  = NULL;
static size_t         g_theme_size = 0;
static bool           g_theme_mmapped = false;

static const hthm_header_t       *g_hdr       = NULL;
static const hthm_theme_rec_t    *g_themes    = NULL;
static const hthm_color_rec_t    *g_colors    = NULL;
static const hthm_metric_rec_t   *g_metrics   = NULL;
static const hthm_accent_rec_t   *g_accents   = NULL;
static const hthm_material_rec_t *g_materials = NULL;
static const hthm_style_rec_t    *g_styles    = NULL;
static const hthm_option_rec_t   *g_options   = NULL;
static const char                *g_strings   = NULL;
static uint32_t                   g_str_len   = 0;

static bool     g_theme_valid[HTHM_MAX_THEMES];
static uint32_t g_valid_theme_indices[HTHM_MAX_THEMES];
static uint32_t g_valid_theme_count = 0;

static uint64_t hthm_fnv1a64(const char *s) {
    uint64_t h = 0xcbf29ce484222325ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= (uint64_t)(*p);
        h *= 0x100000001b3ULL;
    }
    return h;
}

static bool hthm_strieq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static const char *hthm_str_at(uint32_t off) {
    if (!g_strings || off >= g_str_len) return NULL;
    return g_strings + off;
}

static bool hthm_is_known_style(const char *part, const char *val) {
    if (!part || !val) return false;
    if (strcmp(part, "dock.shape") == 0) {
        return strcmp(val, "pill") == 0 || strcmp(val, "shelf") == 0;
    }
    if (strcmp(part, "dock.indicator") == 0) {
        return strcmp(val, "dot") == 0 || strcmp(val, "glow") == 0;
    }
    if (strcmp(part, "dock.reflection") == 0) {
        return strcmp(val, "none") == 0 || strcmp(val, "shelf") == 0;
    }
    if (strcmp(part, "dock.separator") == 0) {
        return strcmp(val, "hairline") == 0 || strcmp(val, "shelf") == 0;
    }
    if (strcmp(part, "dock.tooltip") == 0 || strcmp(part, "dock.badge") == 0) {
        return strcmp(val, "pill") == 0 || strcmp(val, "classic") == 0;
    }
    if (strcmp(part, "menu.style") == 0 || strcmp(part, "menuBar.style") == 0 ||
        strcmp(part, "popover.style") == 0 || strcmp(part, "button.style") == 0 ||
        strcmp(part, "tooltip.style") == 0 || strcmp(part, "window.style") == 0 ||
        strcmp(part, "loginScreen.style") == 0) {
        return strcmp(val, "modern") == 0 || strcmp(val, "classic") == 0;
    }
    if (strcmp(part, "window.controls") == 0) {
        return strcmp(val, "flat") == 0 || strcmp(val, "glossy") == 0;
    }
    return false;
}

static bool hthm_has_color_locked(uint32_t theme_idx, uint8_t app, const char *token) {
    uint64_t h = hthm_fnv1a64(token);
    for (uint32_t i = 0; i < g_hdr->color_count; ++i) {
        const hthm_color_rec_t *rec = &g_colors[i];
        if (rec->theme_index == theme_idx && rec->appearance == app && rec->name_hash == h) {
            const char *name = hthm_str_at(rec->name_off);
            if (name && strcmp(name, token) == 0) return true;
        }
    }
    return false;
}

static bool hthm_has_metric_locked(uint32_t theme_idx, const char *metric) {
    uint64_t h = hthm_fnv1a64(metric);
    for (uint32_t i = 0; i < g_hdr->metric_count; ++i) {
        const hthm_metric_rec_t *rec = &g_metrics[i];
        if (rec->theme_index == theme_idx && rec->name_hash == h) {
            const char *name = hthm_str_at(rec->name_off);
            if (name && strcmp(name, metric) == 0) return true;
        }
    }
    return false;
}

static bool hthm_validate_theme_locked(uint32_t theme_idx, const char **out_reason) {
    static const char *const kReqColors[] = {
        "windowBackgroundColor", "underPageBackgroundColor", "controlBackgroundColor",
        "titlebarBackgroundColor", "titlebarBottomColor", "menuBackgroundColor",
        "labelColor", "secondaryLabelColor", "tertiaryLabelColor", "separatorColor",
        "systemRedColor", "systemOrangeColor", "systemGreenColor", "systemBlueColor",
    };
    static const char *const kReqMetrics[] = {
        "windowCornerRadius", "controlCornerRadius", "cardCornerRadius",
        "menuCornerRadius", "popoverCornerRadius", "dockCornerRadius",
        "titlebarHeight", "menuBarHeight", "spacingUnit", "cardInset",
        "borderWidth", "bevelStrength", "ambientShadowRadius", "contactShadowRadius",
        "titlebarFontSize", "bodyFontSize", "captionFontSize",
    };
    static const char *const kReqStyles[] = {
        "dock.shape", "dock.indicator", "dock.reflection",
        "menu.style", "popover.style", "button.style", "tooltip.style",
    };

    const char *tid = hthm_str_at(g_themes[theme_idx].id_off);
    if (!tid || tid[0] == '\0') {
        *out_reason = "missing id";
        return false;
    }

    for (uint8_t app = 0; app < 2; ++app) {
        for (size_t i = 0; i < sizeof(kReqColors) / sizeof(kReqColors[0]); ++i) {
            if (!hthm_has_color_locked(theme_idx, app, kReqColors[i])) {
                *out_reason = "missing required color";
                return false;
            }
        }
    }
    for (size_t i = 0; i < sizeof(kReqMetrics) / sizeof(kReqMetrics[0]); ++i) {
        if (!hthm_has_metric_locked(theme_idx, kReqMetrics[i])) {
            *out_reason = "missing required metric";
            return false;
        }
    }

    /* Validate all declared styles are known, and required styles are present. */
    uint32_t req_found_mask = 0;
    for (uint32_t i = 0; i < g_hdr->style_count; ++i) {
        const hthm_style_rec_t *rec = &g_styles[i];
        if (rec->theme_index != theme_idx) continue;
        const char *part = hthm_str_at(rec->part_off);
        const char *val = hthm_str_at(rec->value_off);
        if (!hthm_is_known_style(part, val)) {
            *out_reason = "unknown style";
            return false;
        }
        for (size_t r = 0; r < sizeof(kReqStyles) / sizeof(kReqStyles[0]); ++r) {
            if (strcmp(part, kReqStyles[r]) == 0) {
                req_found_mask |= (1u << r);
            }
        }
    }
    uint32_t want_mask = (1u << (sizeof(kReqStyles) / sizeof(kReqStyles[0]))) - 1u;
    if ((req_found_mask & want_mask) != want_mask) {
        *out_reason = "missing required style";
        return false;
    }

    /* Require all 7 SkyLight blur materials only when the theme declares "backdropBlur". */
    bool supports_blur = false;
    for (uint32_t i = 0; i < g_hdr->option_count; ++i) {
        if (g_options[i].theme_index != theme_idx) continue;
        const char *opt = hthm_str_at(g_options[i].option_off);
        if (opt && strcmp(opt, "backdropBlur") == 0) {
            supports_blur = true;
            break;
        }
    }
    if (supports_blur) {
        uint32_t mat_mask = 0;
        for (uint32_t i = 0; i < g_hdr->material_count; ++i) {
            if (g_materials[i].theme_index != theme_idx) continue;
            uint8_t mid = g_materials[i].material_id;
            if (mid >= 1u && mid <= 7u) mat_mask |= (1u << (mid - 1u));
        }
        if (mat_mask != 0x7Fu) {
            *out_reason = "missing required blur material";
            return false;
        }
    }
    return true;
}

static void hthm_unmap_locked(void) {
    if (g_theme_mmapped && g_theme_map && g_theme_size > 0) {
        munmap((void *)g_theme_map, g_theme_size);
    }
    g_theme_map = NULL;
    g_theme_size = 0;
    g_theme_mmapped = false;
    g_hdr = NULL;
    g_themes = NULL;
    g_colors = NULL;
    g_metrics = NULL;
    g_accents = NULL;
    g_materials = NULL;
    g_styles = NULL;
    g_options = NULL;
    g_strings = NULL;
    g_str_len = 0;
    memset(g_theme_valid, 0, sizeof(g_theme_valid));
    g_valid_theme_count = 0;
}

static bool hthm_mount_blob_locked(const uint8_t *base, size_t sz, bool mmapped,
                                   const char **out_err) {
    if (!base || sz < sizeof(hthm_header_t)) {
        *out_err = "file too small";
        return false;
    }
    const hthm_header_t *hdr = (const hthm_header_t *)base;
    if (hdr->magic != HTHM_MAGIC) {
        *out_err = "bad magic";
        return false;
    }
    if (hdr->version != HTHM_VERSION) {
        *out_err = "unsupported version";
        return false;
    }
    if (hdr->theme_count == 0 || hdr->theme_count > HTHM_MAX_THEMES) {
        *out_err = "invalid theme count";
        return false;
    }

    size_t off = sizeof(hthm_header_t);
    size_t off_themes    = off; off += (size_t)hdr->theme_count * sizeof(hthm_theme_rec_t);
    size_t off_colors    = off; off += (size_t)hdr->color_count * sizeof(hthm_color_rec_t);
    size_t off_metrics   = off; off += (size_t)hdr->metric_count * sizeof(hthm_metric_rec_t);
    size_t off_accents   = off; off += (size_t)hdr->accent_count * sizeof(hthm_accent_rec_t);
    size_t off_materials = off; off += (size_t)hdr->material_count * sizeof(hthm_material_rec_t);
    size_t off_styles    = off; off += (size_t)hdr->style_count * sizeof(hthm_style_rec_t);
    size_t off_options   = off; off += (size_t)hdr->option_count * sizeof(hthm_option_rec_t);

    if (off > sz ||
        (size_t)hdr->str_off > sz ||
        (size_t)hdr->str_off + (size_t)hdr->str_len > sz ||
        hdr->str_len == 0 ||
        ((const char *)base)[hdr->str_off + hdr->str_len - 1] != '\0') {
        *out_err = "corrupt table bounds";
        return false;
    }

    g_theme_map     = base;
    g_theme_size    = sz;
    g_theme_mmapped = mmapped;
    g_hdr           = hdr;
    g_themes        = (const hthm_theme_rec_t *)(base + off_themes);
    g_colors        = (const hthm_color_rec_t *)(base + off_colors);
    g_metrics       = (const hthm_metric_rec_t *)(base + off_metrics);
    g_accents       = (const hthm_accent_rec_t *)(base + off_accents);
    g_materials     = (const hthm_material_rec_t *)(base + off_materials);
    g_styles        = (const hthm_style_rec_t *)(base + off_styles);
    g_options       = (const hthm_option_rec_t *)(base + off_options);
    g_strings       = (const char *)(base + hdr->str_off);
    g_str_len       = hdr->str_len;

    g_valid_theme_count = 0;
    for (uint32_t i = 0; i < hdr->theme_count; ++i) {
        const char *reason = NULL;
        if (hthm_validate_theme_locked(i, &reason)) {
            g_theme_valid[i] = true;
            g_valid_theme_indices[g_valid_theme_count++] = i;
        } else {
            g_theme_valid[i] = false;
            const char *tid = hthm_str_at(g_themes[i].id_off);
            fprintf(stderr, "HarmonyTheme: theme '%s' invalid (%s); falling back to modern\n",
                    tid ? tid : "?", reason ? reason : "unknown");
        }
    }

    if (g_valid_theme_count == 0) {
        hthm_unmap_locked();
        *out_err = "no valid themes in catalog";
        return false;
    }
    return true;
}

static void hthm_mount_builtin_fallback_locked(const char *reason) {
#if defined(HTHM_HAS_BUILTIN_FALLBACK)
    const char *err = NULL;
    fprintf(stderr, "HarmonyTheme: %s; falling back to built-in modern theme\n",
            reason ? reason : "catalog unavailable");
    (void)hthm_mount_blob_locked(kHarmonyThemeFallbackBlob, sizeof(kHarmonyThemeFallbackBlob),
                                 false, &err);
#else
    fprintf(stderr, "HarmonyTheme: %s (no built-in fallback compiled)\n",
            reason ? reason : "catalog unavailable");
#endif
}

static void hthm_ensure_loaded_locked(void) {
    if (g_theme_init) return;
    g_theme_init = true;

    const char *path = getenv("EDEN_HARMONY_THEME_PATH");
    if (!path || path[0] == '\0') {
        path = CUI_HARMONY_THEME_DEFAULT_PATH;
    }

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        hthm_mount_builtin_fallback_locked("catalog file not found");
        return;
    }

    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < (off_t)sizeof(hthm_header_t)) {
        close(fd);
        hthm_mount_builtin_fallback_locked("catalog file too small");
        return;
    }

    size_t sz = (size_t)st.st_size;
    void *base = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (base == MAP_FAILED) {
        hthm_mount_builtin_fallback_locked("mmap failed");
        return;
    }

    const char *err = NULL;
    if (!hthm_mount_blob_locked((const uint8_t *)base, sz, true, &err)) {
        munmap(base, sz);
        hthm_mount_builtin_fallback_locked(err);
    }
}

static uint32_t hthm_find_theme_index_locked(const char *themeId, bool *outMatched) {
    if (outMatched) *outMatched = false;
    if (!g_hdr || !g_themes || g_valid_theme_count == 0) return 0;

    if (themeId && themeId[0] != '\0') {
        for (uint32_t i = 0; i < g_valid_theme_count; ++i) {
            uint32_t idx = g_valid_theme_indices[i];
            const char *tid = hthm_str_at(g_themes[idx].id_off);
            if (tid && hthm_strieq(tid, themeId)) {
                if (outMatched) *outMatched = true;
                return idx;
            }
        }
    }

    /* Fall back to "modern" if present, otherwise first valid theme. */
    for (uint32_t i = 0; i < g_valid_theme_count; ++i) {
        uint32_t idx = g_valid_theme_indices[i];
        const char *tid = hthm_str_at(g_themes[idx].id_off);
        if (tid && strcmp(tid, "modern") == 0) return idx;
    }
    return g_valid_theme_indices[0];
}

void CUIHarmonyThemeReloadForTesting(void) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_unmap_locked();
    g_theme_init = false;
    hthm_ensure_loaded_locked();
    os_unfair_lock_unlock(&g_theme_lock);
}

uint32_t CUIHarmonyThemeGetThemeCount(void) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    uint32_t n = g_valid_theme_count;
    os_unfair_lock_unlock(&g_theme_lock);
    return n;
}

bool CUIHarmonyThemeGetThemeInfo(uint32_t index, char *outId, size_t idCap,
                                 char *outName, size_t nameCap) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    if (!g_hdr || index >= g_valid_theme_count) {
        os_unfair_lock_unlock(&g_theme_lock);
        return false;
    }
    uint32_t idx = g_valid_theme_indices[index];
    const char *tid = hthm_str_at(g_themes[idx].id_off);
    const char *tname = hthm_str_at(g_themes[idx].name_off);
    if (outId && idCap > 0) {
        snprintf(outId, idCap, "%s", tid ? tid : "");
    }
    if (outName && nameCap > 0) {
        snprintf(outName, nameCap, "%s", tname ? tname : (tid ? tid : ""));
    }
    os_unfair_lock_unlock(&g_theme_lock);
    return true;
}

bool CUIHarmonyThemeExists(const char *themeId) {
    if (!themeId || themeId[0] == '\0') return false;
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    bool matched = false;
    (void)hthm_find_theme_index_locked(themeId, &matched);
    os_unfair_lock_unlock(&g_theme_lock);
    return matched;
}

bool CUIHarmonyThemeResolveId(const char *requestedId, char *outResolvedId, size_t outCap) {
    if (!outResolvedId || outCap == 0) return false;
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    bool matched = false;
    uint32_t idx = hthm_find_theme_index_locked(requestedId, &matched);
    const char *tid = (g_hdr && g_themes) ? hthm_str_at(g_themes[idx].id_off) : "modern";
    snprintf(outResolvedId, outCap, "%s", tid ? tid : "modern");
    if (!matched && requestedId && requestedId[0] != '\0') {
        /* Only log if the theme wasn't already logged as invalid during catalog load. */
        bool was_invalid = false;
        if (g_hdr && g_themes) {
            for (uint32_t i = 0; i < g_hdr->theme_count; ++i) {
                const char *cand = hthm_str_at(g_themes[i].id_off);
                if (cand && hthm_strieq(cand, requestedId) && !g_theme_valid[i]) {
                    was_invalid = true;
                    break;
                }
            }
        }
        if (!was_invalid) {
            fprintf(stderr, "HarmonyTheme: theme '%s' not found; falling back to %s\n",
                    requestedId, outResolvedId);
        }
    }
    os_unfair_lock_unlock(&g_theme_lock);
    return matched;
}

const char *CUIHarmonyThemeIdFromLegacyFamily(CUIHarmonyThemeFamily family) {
    return (family == CUIHarmonyThemeFamilyClassic) ? "classic" : "modern";
}

CUIHarmonyThemeFamily CUIHarmonyThemeLegacyFamilyFromId(const char *themeId) {
    if (themeId && hthm_strieq(themeId, "classic")) {
        return CUIHarmonyThemeFamilyClassic;
    }
    return CUIHarmonyThemeFamilyModern;
}

static bool hthm_get_accent_locked(CUIHarmonyAccent accent,
                                   CUIHarmonyAppearance appearance,
                                   bool isFill,
                                   double *outR,
                                   double *outG,
                                   double *outB,
                                   double *outA) {
    if (!g_hdr || !g_accents) return false;
    uint32_t app_idx = (uint32_t)appearance;
    if (app_idx > 3u) app_idx = 0u;

    for (uint32_t i = 0; i < g_hdr->accent_count; ++i) {
        if (g_accents[i].accent_id == (uint32_t)accent) {
            const float *rgba = isFill ? g_accents[i].fills[app_idx]
                                       : g_accents[i].texts[app_idx];
            if (outR) *outR = (double)rgba[0];
            if (outG) *outG = (double)rgba[1];
            if (outB) *outB = (double)rgba[2];
            if (outA) *outA = (double)rgba[3];
            return true;
        }
    }
    return false;
}

bool CUIHarmonyThemeGetAccentColor(CUIHarmonyAccent accent,
                                   CUIHarmonyAppearance appearance,
                                   bool isFill,
                                   double *outR,
                                   double *outG,
                                   double *outB,
                                   double *outA) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    bool ok = hthm_get_accent_locked(accent, appearance, isFill, outR, outG, outB, outA);
    os_unfair_lock_unlock(&g_theme_lock);
    return ok;
}

bool CUIHarmonyThemeCopyColorForId(const char *themeId,
                                   CUIHarmonyAppearance appearance,
                                   CUIHarmonyAccent accent,
                                   const char *tokenName,
                                   double *outR,
                                   double *outG,
                                   double *outB,
                                   double *outA) {
    if (!tokenName || tokenName[0] == '\0') return false;

    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    if (!g_hdr || !g_colors) {
        os_unfair_lock_unlock(&g_theme_lock);
        return false;
    }

    if (strcmp(tokenName, "controlAccentColor") == 0 ||
        strcmp(tokenName, "selectedContentBackgroundColor") == 0) {
        bool ok = hthm_get_accent_locked(accent, appearance, true, outR, outG, outB, outA);
        os_unfair_lock_unlock(&g_theme_lock);
        return ok;
    }
    if (strcmp(tokenName, "keyboardFocusIndicatorColor") == 0) {
        double r = 0, g = 0, b = 0, a = 1;
        bool ok = hthm_get_accent_locked(accent, appearance, true, &r, &g, &b, &a);
        if (ok) {
            bool is_hc = (appearance == CUIHarmonyAppearanceHighContrastLight ||
                          appearance == CUIHarmonyAppearanceHighContrastDark);
            if (outR) *outR = r;
            if (outG) *outG = g;
            if (outB) *outB = b;
            if (outA) *outA = is_hc ? 0.90 : 0.50;
        }
        os_unfair_lock_unlock(&g_theme_lock);
        return ok;
    }
    if (strcmp(tokenName, "linkColor") == 0) {
        bool ok = hthm_get_accent_locked(accent, appearance, false, outR, outG, outB, outA);
        os_unfair_lock_unlock(&g_theme_lock);
        return ok;
    }

    uint32_t t_idx = hthm_find_theme_index_locked(themeId, NULL);
    uint64_t h = hthm_fnv1a64(tokenName);
    uint8_t app = (uint8_t)appearance;

    for (uint32_t i = 0; i < g_hdr->color_count; ++i) {
        const hthm_color_rec_t *rec = &g_colors[i];
        if (rec->theme_index == t_idx && rec->appearance == app && rec->name_hash == h) {
            const char *name = hthm_str_at(rec->name_off);
            if (name && strcmp(name, tokenName) == 0) {
                if (outR) *outR = (double)rec->r;
                if (outG) *outG = (double)rec->g;
                if (outB) *outB = (double)rec->b;
                if (outA) *outA = (double)rec->a;
                os_unfair_lock_unlock(&g_theme_lock);
                return true;
            }
        }
    }

    os_unfair_lock_unlock(&g_theme_lock);
    return false;
}

bool CUIHarmonyThemeGetMetricForId(const char *themeId,
                                   const char *metricName,
                                   double *outValue) {
    if (!metricName || metricName[0] == '\0' || !outValue) return false;

    /* Backward compatibility alias for old metric name. */
    const char *lookup = metricName;
    if (strcmp(metricName, "classicBevelStrength") == 0) {
        lookup = "bevelStrength";
    }

    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    if (!g_hdr || !g_metrics) {
        os_unfair_lock_unlock(&g_theme_lock);
        return false;
    }

    uint32_t t_idx = hthm_find_theme_index_locked(themeId, NULL);
    uint64_t h = hthm_fnv1a64(lookup);

    for (uint32_t i = 0; i < g_hdr->metric_count; ++i) {
        const hthm_metric_rec_t *rec = &g_metrics[i];
        if (rec->theme_index == t_idx && rec->name_hash == h) {
            const char *name = hthm_str_at(rec->name_off);
            if (name && strcmp(name, lookup) == 0) {
                *outValue = rec->value;
                os_unfair_lock_unlock(&g_theme_lock);
                return true;
            }
        }
    }

    os_unfair_lock_unlock(&g_theme_lock);
    return false;
}

bool CUIHarmonyThemeGetStyleForId(const char *themeId,
                                  const char *partName,
                                  char *outStyle,
                                  size_t outCap) {
    if (!partName || partName[0] == '\0' || !outStyle || outCap == 0) return false;

    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    if (!g_hdr || !g_styles) {
        os_unfair_lock_unlock(&g_theme_lock);
        return false;
    }

    uint32_t t_idx = hthm_find_theme_index_locked(themeId, NULL);
    uint64_t h = hthm_fnv1a64(partName);

    for (uint32_t i = 0; i < g_hdr->style_count; ++i) {
        const hthm_style_rec_t *rec = &g_styles[i];
        if (rec->theme_index == t_idx && rec->part_hash == h) {
            const char *part = hthm_str_at(rec->part_off);
            if (part && strcmp(part, partName) == 0) {
                const char *val = hthm_str_at(rec->value_off);
                snprintf(outStyle, outCap, "%s", val ? val : "");
                os_unfair_lock_unlock(&g_theme_lock);
                return val != NULL;
            }
        }
    }

    os_unfair_lock_unlock(&g_theme_lock);
    return false;
}

bool CUIHarmonyThemeSupportsOptionForId(const char *themeId, const char *optionName) {
    if (!optionName || optionName[0] == '\0') return false;

    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    if (!g_hdr || !g_options) {
        os_unfair_lock_unlock(&g_theme_lock);
        return false;
    }

    uint32_t t_idx = hthm_find_theme_index_locked(themeId, NULL);
    uint64_t h = hthm_fnv1a64(optionName);

    for (uint32_t i = 0; i < g_hdr->option_count; ++i) {
        const hthm_option_rec_t *rec = &g_options[i];
        if (rec->theme_index == t_idx && rec->option_hash == h) {
            const char *opt = hthm_str_at(rec->option_off);
            if (opt && strcmp(opt, optionName) == 0) {
                os_unfair_lock_unlock(&g_theme_lock);
                return true;
            }
        }
    }

    os_unfair_lock_unlock(&g_theme_lock);
    return false;
}

bool CUIHarmonyThemeGetMaterialForId(const char *themeId,
                                     uint32_t materialId,
                                     CUIHarmonyMaterial *outMaterial) {
    if (!outMaterial || materialId == 0) return false;

    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    if (!g_hdr || !g_materials) {
        os_unfair_lock_unlock(&g_theme_lock);
        return false;
    }

    uint32_t t_idx = hthm_find_theme_index_locked(themeId, NULL);
    for (uint32_t i = 0; i < g_hdr->material_count; ++i) {
        const hthm_material_rec_t *rec = &g_materials[i];
        if (rec->theme_index == t_idx && rec->material_id == materialId) {
            outMaterial->materialId   = rec->material_id;
            outMaterial->blurRadius   = rec->blur_radius;
            outMaterial->saturation   = rec->saturation;
            outMaterial->cornerRadius = rec->corner_radius;
            outMaterial->lightR       = rec->light_r;
            outMaterial->lightG       = rec->light_g;
            outMaterial->lightB       = rec->light_b;
            outMaterial->lightAlpha   = rec->light_alpha;
            outMaterial->darkR        = rec->dark_r;
            outMaterial->darkG        = rec->dark_g;
            outMaterial->darkB        = rec->dark_b;
            outMaterial->darkAlpha    = rec->dark_alpha;
            os_unfair_lock_unlock(&g_theme_lock);
            return true;
        }
    }

    os_unfair_lock_unlock(&g_theme_lock);
    return false;
}

bool CUIHarmonyThemeDefaultBackdropBlurForId(const char *themeId) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    if (!g_hdr || !g_themes) {
        os_unfair_lock_unlock(&g_theme_lock);
        return false;
    }
    uint32_t t_idx = hthm_find_theme_index_locked(themeId, NULL);
    bool supports_blur = false;
    for (uint32_t i = 0; i < g_hdr->option_count; ++i) {
        if (g_options[i].theme_index != t_idx) continue;
        const char *opt = hthm_str_at(g_options[i].option_off);
        if (opt && strcmp(opt, "backdropBlur") == 0) {
            supports_blur = true;
            break;
        }
    }
    bool blur = supports_blur && ((g_themes[t_idx].flags & 1u) != 0u);
    os_unfair_lock_unlock(&g_theme_lock);
    return blur;
}

CGColorRef CUIHarmonyThemeCreateCGColorForId(const char *themeId,
                                             CUIHarmonyAppearance appearance,
                                             CUIHarmonyAccent accent,
                                             const char *tokenName) {
    double r = 0, g = 0, b = 0, a = 1;
    if (!CUIHarmonyThemeCopyColorForId(themeId, appearance, accent, tokenName, &r, &g, &b, &a)) {
        return NULL;
    }

    typedef void *(*fn_cs_t)(void);
    typedef CGColorRef (*fn_col_t)(void *, const double *);
    typedef void (*fn_rel_t)(void *);

    fn_cs_t fnCS = (fn_cs_t)dlsym(RTLD_DEFAULT, "CGColorSpaceCreateDeviceRGB");
    fn_col_t fnCol = (fn_col_t)dlsym(RTLD_DEFAULT, "CGColorCreate");
    fn_rel_t fnRelCS = (fn_rel_t)dlsym(RTLD_DEFAULT, "CGColorSpaceRelease");
    if (!fnCS || !fnCol) return NULL;

    void *cs = fnCS();
    if (!cs) return NULL;
    double comps[4] = { r, g, b, a };
    CGColorRef col = fnCol(cs, comps);
    if (fnRelCS) fnRelCS(cs);
    return col;
}

/* ---- Legacy Family-Based Wrappers ---- */

bool CUIHarmonyThemeCopyColor(CUIHarmonyThemeFamily family,
                              CUIHarmonyAppearance appearance,
                              CUIHarmonyAccent accent,
                              const char *tokenName,
                              double *outR,
                              double *outG,
                              double *outB,
                              double *outA) {
    return CUIHarmonyThemeCopyColorForId(CUIHarmonyThemeIdFromLegacyFamily(family),
                                         appearance, accent, tokenName, outR, outG, outB, outA);
}

bool CUIHarmonyThemeGetMetric(CUIHarmonyThemeFamily family,
                              const char *metricName,
                              double *outValue) {
    return CUIHarmonyThemeGetMetricForId(CUIHarmonyThemeIdFromLegacyFamily(family),
                                         metricName, outValue);
}

bool CUIHarmonyThemeSupportsClassicBevel(CUIHarmonyThemeFamily family) {
    double v = 0.0;
    if (CUIHarmonyThemeGetMetricForId(CUIHarmonyThemeIdFromLegacyFamily(family),
                                      "bevelStrength", &v)) {
        return v > 0.0;
    }
    return false;
}

uint32_t CUIHarmonyThemeGetTokenCount(void) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    uint32_t n = g_hdr ? g_hdr->color_count : 0u;
    os_unfair_lock_unlock(&g_theme_lock);
    return n;
}

uint32_t CUIHarmonyThemeGetMetricCount(void) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    uint32_t n = g_hdr ? g_hdr->metric_count : 0u;
    os_unfair_lock_unlock(&g_theme_lock);
    return n;
}

uint32_t CUIHarmonyThemeGetAccentCount(void) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    uint32_t n = g_hdr ? g_hdr->accent_count : 0u;
    os_unfair_lock_unlock(&g_theme_lock);
    return n;
}

CGColorRef CUIHarmonyThemeCreateCGColor(CUIHarmonyThemeFamily family,
                                        CUIHarmonyAppearance appearance,
                                        CUIHarmonyAccent accent,
                                        const char *tokenName) {
    return CUIHarmonyThemeCreateCGColorForId(CUIHarmonyThemeIdFromLegacyFamily(family),
                                             appearance, accent, tokenName);
}
