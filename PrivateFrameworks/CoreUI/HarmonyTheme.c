/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HarmonyTheme.c -- Thread-safe mmap'd HTHM v1 HarmonyTheme.car token reader.
 */

#include "HarmonyTheme.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <os/lock.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define CUI_HARMONY_THEME_DEFAULT_PATH \
    "/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car"

#define HTHM_MAGIC   0x4D485448u /* 'HTHM' */
#define HTHM_VERSION 1u

typedef struct __attribute__((packed)) hthm_header_s {
    uint32_t magic;
    uint32_t version;
    uint32_t flags;
    uint32_t color_count;
    uint32_t metric_count;
    uint32_t accent_count;
    uint32_t str_off;
    uint32_t str_len;
} hthm_header_t;

typedef struct __attribute__((packed)) hthm_color_rec_s {
    uint8_t  family;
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
    uint8_t  family;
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

static os_unfair_lock g_theme_lock = OS_UNFAIR_LOCK_INIT;
static bool           g_theme_init = false;
static const uint8_t *g_theme_map  = NULL;
static size_t         g_theme_size = 0;

static const hthm_header_t     *g_hdr     = NULL;
static const hthm_color_rec_t  *g_colors  = NULL;
static const hthm_metric_rec_t *g_metrics = NULL;
static const hthm_accent_rec_t *g_accents = NULL;
static const char              *g_strings = NULL;
static uint32_t                 g_str_len = 0;

static uint64_t hthm_fnv1a64(const char *s) {
    uint64_t h = 0xcbf29ce484222325ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= (uint64_t)(*p);
        h *= 0x100000001b3ULL;
    }
    return h;
}

static const char *hthm_str_at(uint32_t off) {
    if (!g_strings || off >= g_str_len) return NULL;
    return g_strings + off;
}

static void hthm_ensure_loaded_locked(void) {
    if (g_theme_init) return;
    g_theme_init = true;

    const char *path = getenv("EDEN_HARMONY_THEME_PATH");
    if (!path || path[0] == '\0') {
        path = CUI_HARMONY_THEME_DEFAULT_PATH;
    }

    int fd = open(path, O_RDONLY);
    if (fd < 0) return;

    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < (off_t)sizeof(hthm_header_t)) {
        close(fd);
        return;
    }

    size_t sz = (size_t)st.st_size;
    void *base = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (base == MAP_FAILED) return;

    const hthm_header_t *hdr = (const hthm_header_t *)base;
    if (hdr->magic != HTHM_MAGIC || hdr->version != HTHM_VERSION) {
        munmap(base, sz);
        return;
    }

    size_t off_colors  = sizeof(hthm_header_t);
    size_t off_metrics = off_colors + (size_t)hdr->color_count * sizeof(hthm_color_rec_t);
    size_t off_accents = off_metrics + (size_t)hdr->metric_count * sizeof(hthm_metric_rec_t);
    size_t end_tables  = off_accents + (size_t)hdr->accent_count * sizeof(hthm_accent_rec_t);

    if (end_tables > sz ||
        (size_t)hdr->str_off > sz ||
        (size_t)hdr->str_off + (size_t)hdr->str_len > sz ||
        hdr->str_len == 0 ||
        ((const char *)base)[hdr->str_off + hdr->str_len - 1] != '\0') {
        munmap(base, sz);
        return;
    }

    g_theme_map  = (const uint8_t *)base;
    g_theme_size = sz;
    g_hdr        = hdr;
    g_colors     = (const hthm_color_rec_t *)(g_theme_map + off_colors);
    g_metrics    = (const hthm_metric_rec_t *)(g_theme_map + off_metrics);
    g_accents    = (const hthm_accent_rec_t *)(g_theme_map + off_accents);
    g_strings    = (const char *)(g_theme_map + hdr->str_off);
    g_str_len    = hdr->str_len;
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

bool CUIHarmonyThemeCopyColor(CUIHarmonyThemeFamily family,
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

    /* Dynamic accent substitution for accent-driven semantic tokens. */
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

    uint64_t h = hthm_fnv1a64(tokenName);
    uint8_t fam = (uint8_t)family;
    uint8_t app = (uint8_t)appearance;

    for (uint32_t i = 0; i < g_hdr->color_count; ++i) {
        const hthm_color_rec_t *rec = &g_colors[i];
        if (rec->family == fam && rec->appearance == app && rec->name_hash == h) {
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

bool CUIHarmonyThemeGetMetric(CUIHarmonyThemeFamily family,
                              const char *metricName,
                              double *outValue) {
    if (!metricName || metricName[0] == '\0' || !outValue) return false;

    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    if (!g_hdr || !g_metrics) {
        os_unfair_lock_unlock(&g_theme_lock);
        return false;
    }

    uint64_t h = hthm_fnv1a64(metricName);
    uint8_t fam = (uint8_t)family;

    for (uint32_t i = 0; i < g_hdr->metric_count; ++i) {
        const hthm_metric_rec_t *rec = &g_metrics[i];
        if (rec->family == fam && rec->name_hash == h) {
            const char *name = hthm_str_at(rec->name_off);
            if (name && strcmp(name, metricName) == 0) {
                *outValue = rec->value;
                os_unfair_lock_unlock(&g_theme_lock);
                return true;
            }
        }
    }

    os_unfair_lock_unlock(&g_theme_lock);
    return false;
}

bool CUIHarmonyThemeSupportsClassicBevel(CUIHarmonyThemeFamily family) {
    double v = 0.0;
    if (CUIHarmonyThemeGetMetric(family, "supportsClassicBevel", &v)) {
        return v >= 0.5;
    }
    return (family == CUIHarmonyThemeFamilyClassic);
}

bool CUIHarmonyThemeDefaultBackdropBlur(void) {
    os_unfair_lock_lock(&g_theme_lock);
    hthm_ensure_loaded_locked();
    bool blur = g_hdr ? ((g_hdr->flags & 1u) != 0u) : false;
    os_unfair_lock_unlock(&g_theme_lock);
    return blur;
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
    double r = 0, g = 0, b = 0, a = 1;
    if (!CUIHarmonyThemeCopyColor(family, appearance, accent, tokenName, &r, &g, &b, &a)) {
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
