/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreUISymbols.m -- Thread-safe System Symbol Pack loader & template renderer.
 *
 * Reads SymbolMap.plist and optical-size PNG alpha-templates from
 * /System/Library/CoreServices/CoreGlyphs.bundle using zlib (zero ImageIO/AppKit
 * dependency), caches decoded alpha masks in a bounded os_unfair_lock-protected
 * LRU cache, and resamples with 2D Lanczos-2 filtering for crisp Retina output.
 */

#import <Foundation/Foundation.h>
#import "CoreUI.h"
#import "CoreUISymbols.h"

#include <dlfcn.h>
#include <math.h>
#include <os/lock.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define CUI_SYM_DEFAULT_BUNDLE "/System/Library/CoreServices/CoreGlyphs.bundle"
#define CUI_SYM_LRU_CAPACITY   256

static const int kOpticalBuckets[] = { 16, 24, 32, 48, 64 };
static const size_t kOpticalBucketCount = sizeof(kOpticalBuckets) / sizeof(kOpticalBuckets[0]);

/* ========================================================================= */
/* Minimal 8-bit RGBA PNG decoder (zlib-backed, zero ImageIO dependency)     */
/* ========================================================================= */

static uint32_t cui_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static uint8_t cui_paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = abs(p - a);
    int pb = abs(p - b);
    int pc = abs(p - c);
    if (pa <= pb && pa <= pc) return (uint8_t)a;
    return (pb <= pc) ? (uint8_t)b : (uint8_t)c;
}

/* Decodes an 8-bit RGBA (color_type=6) PNG into a freshly malloc'd alpha mask
 * of width * height bytes. Returns true on success. */
static bool cui_decode_png_alpha(const uint8_t *png, size_t len,
                                 uint8_t **out_alpha, uint32_t *out_w, uint32_t *out_h) {
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    if (!png || len < 33 || memcmp(png, sig, 8) != 0) return false;

    uint32_t w = 0, h = 0;
    uint8_t depth = 0, ctype = 0;
    uint8_t *idat = NULL;
    size_t idat_len = 0, idat_cap = 0;

    size_t pos = 8;
    while (pos + 12 <= len) {
        uint32_t clen = cui_be32(png + pos);
        const uint8_t *ctype_p = png + pos + 4;
        if (pos + 12 + (size_t)clen > len) break;
        const uint8_t *cdata = png + pos + 8;
        pos += 12 + (size_t)clen;

        if (memcmp(ctype_p, "IHDR", 4) == 0 && clen >= 13) {
            w = cui_be32(cdata);
            h = cui_be32(cdata + 4);
            depth = cdata[8];
            ctype = cdata[9];
        } else if (memcmp(ctype_p, "IDAT", 4) == 0 && clen > 0) {
            if (idat_len + clen > idat_cap) {
                size_t ncap = idat_cap ? idat_cap * 2 : 4096;
                while (ncap < idat_len + clen) ncap *= 2;
                uint8_t *nb = (uint8_t *)realloc(idat, ncap);
                if (!nb) { free(idat); return false; }
                idat = nb;
                idat_cap = ncap;
            }
            memcpy(idat + idat_len, cdata, clen);
            idat_len += clen;
        } else if (memcmp(ctype_p, "IEND", 4) == 0) {
            break;
        }
    }

    if (w == 0 || h == 0 || w > 1024 || h > 1024 || depth != 8 || ctype != 6 || !idat) {
        free(idat);
        return false;
    }

    size_t stride = (size_t)w * 4;
    size_t raw_len = (size_t)h * (stride + 1);
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    if (!raw) { free(idat); return false; }

    uLongf dest_len = (uLongf)raw_len;
    int zrc = uncompress(raw, &dest_len, idat, (uLong)idat_len);
    free(idat);
    if (zrc != Z_OK || dest_len != raw_len) {
        free(raw);
        return false;
    }

    uint8_t *prev = (uint8_t *)calloc(1, stride);
    uint8_t *cur  = (uint8_t *)malloc(stride);
    uint8_t *alpha = (uint8_t *)malloc((size_t)w * (size_t)h);
    if (!prev || !cur || !alpha) {
        free(raw); free(prev); free(cur); free(alpha);
        return false;
    }

    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *in_row = raw + (size_t)y * (stride + 1);
        uint8_t ftype = in_row[0];
        memcpy(cur, in_row + 1, stride);
        if (ftype == 1) {
            for (size_t i = 4; i < stride; i++) cur[i] = (uint8_t)(cur[i] + cur[i - 4]);
        } else if (ftype == 2) {
            for (size_t i = 0; i < stride; i++) cur[i] = (uint8_t)(cur[i] + prev[i]);
        } else if (ftype == 3) {
            for (size_t i = 0; i < stride; i++) {
                int left = (i >= 4) ? cur[i - 4] : 0;
                cur[i] = (uint8_t)(cur[i] + ((left + prev[i]) >> 1));
            }
        } else if (ftype == 4) {
            for (size_t i = 0; i < stride; i++) {
                int left = (i >= 4) ? cur[i - 4] : 0;
                int up = prev[i];
                int ul = (i >= 4) ? prev[i - 4] : 0;
                cur[i] = (uint8_t)(cur[i] + cui_paeth(left, up, ul));
            }
        }
        uint8_t *dst_a = alpha + (size_t)y * (size_t)w;
        for (uint32_t x = 0; x < w; x++) {
            dst_a[x] = cur[x * 4 + 3];
        }
        uint8_t *tmp = prev; prev = cur; cur = tmp;
    }

    free(raw);
    free(prev);
    free(cur);
    *out_alpha = alpha;
    *out_w = w;
    *out_h = h;
    return true;
}

/* ========================================================================= */
/* 2D Lanczos-3 alpha resampler with peak-preserving stroke crispness        */
/* ========================================================================= */

static double cui_lanczos3(double x) {
    if (x == 0.0) return 1.0;
    double ax = fabs(x);
    if (ax >= 3.0) return 0.0;
    double px = M_PI * ax;
    return (sin(px) / px) * (sin(px / 3.0) / (px / 3.0));
}

static uint8_t *cui_resample_alpha(const uint8_t *src, uint32_t sw, uint32_t sh,
                                   uint32_t dw, uint32_t dh) {
    if (!src || sw == 0 || sh == 0 || dw == 0 || dh == 0) return NULL;
    size_t dlen = (size_t)dw * (size_t)dh;
    uint8_t *dst = (uint8_t *)malloc(dlen);
    if (!dst) return NULL;

    if (sw == dw && sh == dh) {
        memcpy(dst, src, dlen);
        return dst;
    }

    uint8_t src_max = 0;
    size_t slen = (size_t)sw * (size_t)sh;
    for (size_t i = 0; i < slen; i++) {
        if (src[i] > src_max) src_max = src[i];
    }

    double *tmp = (double *)malloc((size_t)dw * (size_t)sh * sizeof(double));
    if (!tmp) { free(dst); return NULL; }

    double scale_x = (double)sw / (double)dw;
    double support_x = (scale_x > 1.0) ? (3.0 * scale_x) : 3.0;
    double inv_scale_x = (scale_x > 1.0) ? (1.0 / scale_x) : 1.0;

    for (uint32_t y = 0; y < sh; y++) {
        const uint8_t *srow = src + (size_t)y * (size_t)sw;
        double *trow = tmp + (size_t)y * (size_t)dw;
        for (uint32_t x = 0; x < dw; x++) {
            double center = ((double)x + 0.5) * scale_x - 0.5;
            int left = (int)floor(center - support_x);
            int right = (int)ceil(center + support_x);
            if (left < 0) left = 0;
            if (right >= (int)sw) right = (int)sw - 1;
            double sum = 0.0, wsum = 0.0;
            for (int sx = left; sx <= right; sx++) {
                double w = cui_lanczos3(((double)sx - center) * inv_scale_x);
                sum += (double)srow[sx] * w;
                wsum += w;
            }
            trow[x] = (wsum > 1e-9) ? (sum / wsum) : 0.0;
        }
    }

    double scale_y = (double)sh / (double)dh;
    double support_y = (scale_y > 1.0) ? (3.0 * scale_y) : 3.0;
    double inv_scale_y = (scale_y > 1.0) ? (1.0 / scale_y) : 1.0;

    uint8_t dst_max = 0;
    for (uint32_t y = 0; y < dh; y++) {
        double center = ((double)y + 0.5) * scale_y - 0.5;
        int top = (int)floor(center - support_y);
        int bottom = (int)ceil(center + support_y);
        if (top < 0) top = 0;
        if (bottom >= (int)sh) bottom = (int)sh - 1;
        uint8_t *drow = dst + (size_t)y * (size_t)dw;
        for (uint32_t x = 0; x < dw; x++) {
            double sum = 0.0, wsum = 0.0;
            for (int sy = top; sy <= bottom; sy++) {
                double w = cui_lanczos3(((double)sy - center) * inv_scale_y);
                sum += tmp[(size_t)sy * (size_t)dw + x] * w;
                wsum += w;
            }
            double val = (wsum > 1e-9) ? (sum / wsum) : 0.0;
            if (val < 0.0) val = 0.0;
            if (val > 255.0) val = 255.0;
            uint8_t q = (uint8_t)llround(val);
            if (q > dst_max) dst_max = q;
            drow[x] = q;
        }
    }

    /* Restore stroke peak contrast when downsampling thin icons (e.g. 32->26/30px). */
    if (src_max >= 220 && dst_max > 0 && dst_max < src_max) {
        double gain = (double)src_max / (double)dst_max;
        if (gain > 1.15) gain = 1.15;
        for (size_t i = 0; i < dlen; i++) {
            double v = (double)dst[i] * gain;
            dst[i] = (v >= 255.0) ? 255 : (uint8_t)llround(v);
        }
    }

    free(tmp);
    return dst;
}

/* ========================================================================= */
/* Thread-safe CoreGlyphs.bundle state & bounded LRU alpha cache             */
/* ========================================================================= */

typedef struct cui_sym_cache_node {
    char *key; /* "<asset_id>@<px>" */
    uint32_t px;
    uint8_t *alpha; /* px * px bytes */
    struct cui_sym_cache_node *prev;
    struct cui_sym_cache_node *next;
} cui_sym_cache_node_t;

static os_unfair_lock g_sym_lock = OS_UNFAIR_LOCK_INIT;
static bool g_sym_loaded = false;
static NSString *g_bundle_path = nil;
static NSDictionary *g_symbols_map = nil;   /* SF Name -> NSDictionary */
static NSDictionary *g_aliases_map = nil;   /* Alias -> Canonical SF Name */
static NSArray *g_sorted_names = nil;

static cui_sym_cache_node_t *g_lru_head = NULL;
static cui_sym_cache_node_t *g_lru_tail = NULL;
static size_t g_lru_count = 0;

/* Caller holds g_sym_lock. */
static void cui_sym_ensure_loaded_locked(void) {
    if (g_sym_loaded) return;
    g_sym_loaded = true;

    const char *envPath = getenv("EDEN_COREGLYPHS_BUNDLE");
    NSString *bundlePath = (envPath && envPath[0] != '\0')
        ? [NSString stringWithUTF8String:envPath]
        : @CUI_SYM_DEFAULT_BUNDLE;
    g_bundle_path = [bundlePath copy];

    NSString *plistPath = [g_bundle_path stringByAppendingPathComponent:
                           @"Contents/Resources/SymbolMap.plist"];
    NSData *data = [NSData dataWithContentsOfFile:plistPath];
    if (!data || [data length] == 0) return;

    NSError *err = nil;
    id plist = [NSPropertyListSerialization propertyListWithData:data
                                                         options:NSPropertyListImmutable
                                                          format:NULL
                                                           error:&err];
    if (![plist isKindOfClass:[NSDictionary class]]) return;

    NSDictionary *root = (NSDictionary *)plist;
    id syms = root[@"Symbols"];
    id aliases = root[@"Aliases"];
    if ([syms isKindOfClass:[NSDictionary class]]) {
        g_symbols_map = [syms copy];
        g_sorted_names = [[[g_symbols_map allKeys] sortedArrayUsingSelector:@selector(compare:)] copy];
    }
    if ([aliases isKindOfClass:[NSDictionary class]]) {
        g_aliases_map = [aliases copy];
    }
}

/* Caller holds g_sym_lock. Resolves symbolName (or alias) to its AssetID. */
static NSString *cui_sym_resolve_asset_id_locked(NSString *name) {
    if (!name || [name length] == 0 || !g_symbols_map) return nil;
    NSDictionary *entry = g_symbols_map[name];
    if (!entry && g_aliases_map) {
        NSString *target = g_aliases_map[name];
        if ([target isKindOfClass:[NSString class]]) {
            entry = g_symbols_map[target];
        }
    }
    if (![entry isKindOfClass:[NSDictionary class]]) return nil;
    id aid = entry[@"AssetID"];
    return [aid isKindOfClass:[NSString class]] ? (NSString *)aid : nil;
}

/* Caller holds g_sym_lock. */
static void cui_lru_move_to_front_locked(cui_sym_cache_node_t *node) {
    if (!node || node == g_lru_head) return;
    if (node->prev) node->prev->next = node->next;
    if (node->next) node->next->prev = node->prev;
    if (node == g_lru_tail) g_lru_tail = node->prev;
    node->prev = NULL;
    node->next = g_lru_head;
    if (g_lru_head) g_lru_head->prev = node;
    g_lru_head = node;
    if (!g_lru_tail) g_lru_tail = node;
}

/* Caller holds g_sym_lock. */
static cui_sym_cache_node_t *cui_lru_find_locked(const char *key) {
    for (cui_sym_cache_node_t *n = g_lru_head; n != NULL; n = n->next) {
        if (strcmp(n->key, key) == 0) {
            cui_lru_move_to_front_locked(n);
            return n;
        }
    }
    return NULL;
}

/* Caller holds g_sym_lock. Takes ownership of alpha. */
static void cui_lru_insert_locked(const char *key, uint32_t px, uint8_t *alpha) {
    cui_sym_cache_node_t *node = (cui_sym_cache_node_t *)calloc(1, sizeof(*node));
    if (!node) { free(alpha); return; }
    node->key = strdup(key);
    if (!node->key) { free(node); free(alpha); return; }
    node->px = px;
    node->alpha = alpha;

    node->next = g_lru_head;
    if (g_lru_head) g_lru_head->prev = node;
    g_lru_head = node;
    if (!g_lru_tail) g_lru_tail = node;
    g_lru_count++;

    while (g_lru_count > CUI_SYM_LRU_CAPACITY && g_lru_tail) {
        cui_sym_cache_node_t *ev = g_lru_tail;
        g_lru_tail = ev->prev;
        if (g_lru_tail) g_lru_tail->next = NULL;
        else g_lru_head = NULL;
        free(ev->key);
        free(ev->alpha);
        free(ev);
        g_lru_count--;
    }
}

static int cui_select_optical_bucket(int target_px) {
    for (size_t i = 0; i < kOpticalBucketCount; i++) {
        if (kOpticalBuckets[i] >= target_px) return kOpticalBuckets[i];
    }
    return kOpticalBuckets[kOpticalBucketCount - 1];
}

/* Returns a newly malloc'd alpha mask of target_px * target_px bytes. */
static uint8_t *cui_copy_symbol_alpha(CFStringRef symbolName, int target_px) {
    if (!symbolName || target_px <= 0) return NULL;
    if (target_px > 512) target_px = 512;

    NSString *nsName = (__bridge NSString *)symbolName;
    NSString *assetId = nil;
    NSString *pngPath = nil;
    char cacheKey[256];

    os_unfair_lock_lock(&g_sym_lock);
    cui_sym_ensure_loaded_locked();
    assetId = cui_sym_resolve_asset_id_locked(nsName);
    if (!assetId) {
        os_unfair_lock_unlock(&g_sym_lock);
        return NULL;
    }

    snprintf(cacheKey, sizeof(cacheKey), "%s@%d", [assetId UTF8String], target_px);
    cui_sym_cache_node_t *hit = cui_lru_find_locked(cacheKey);
    if (hit && hit->alpha && hit->px == (uint32_t)target_px) {
        size_t sz = (size_t)target_px * (size_t)target_px;
        uint8_t *copy = (uint8_t *)malloc(sz);
        if (copy) memcpy(copy, hit->alpha, sz);
        os_unfair_lock_unlock(&g_sym_lock);
        return copy;
    }

    int bucket = cui_select_optical_bucket(target_px);
    pngPath = [NSString stringWithFormat:@"%@/Contents/Resources/glyphs/%d/%@.png",
               g_bundle_path, bucket, assetId];
    os_unfair_lock_unlock(&g_sym_lock);

    /* Decode PNG and resample outside the lock. */
    NSData *pngData = [NSData dataWithContentsOfFile:pngPath];
    if (!pngData || [pngData length] == 0) return NULL;

    uint8_t *rawAlpha = NULL;
    uint32_t rw = 0, rh = 0;
    if (!cui_decode_png_alpha((const uint8_t *)[pngData bytes], [pngData length],
                              &rawAlpha, &rw, &rh)) {
        return NULL;
    }

    uint8_t *finalAlpha = rawAlpha;
    if ((int)rw != target_px || (int)rh != target_px) {
        finalAlpha = cui_resample_alpha(rawAlpha, rw, rh, (uint32_t)target_px, (uint32_t)target_px);
        free(rawAlpha);
        if (!finalAlpha) return NULL;
    }

    size_t sz = (size_t)target_px * (size_t)target_px;
    uint8_t *outCopy = (uint8_t *)malloc(sz);
    if (!outCopy) {
        free(finalAlpha);
        return NULL;
    }
    memcpy(outCopy, finalAlpha, sz);

    os_unfair_lock_lock(&g_sym_lock);
    if (!cui_lru_find_locked(cacheKey)) {
        cui_lru_insert_locked(cacheKey, (uint32_t)target_px, finalAlpha);
    } else {
        free(finalAlpha);
    }
    os_unfair_lock_unlock(&g_sym_lock);

    return outCopy;
}

static void cui_sym_free_rgba_cb(void *info, const void *data, size_t size) {
    (void)info;
    (void)size;
    free((void *)data);
}

static double cui_clamp01(double v) {
    if (isnan(v) || v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

static CGImageRef cui_make_cgimage_from_alpha(const uint8_t *alpha, int px,
                                              double r, double g, double b, double a) {
    if (!alpha || px <= 0) return NULL;
    r = cui_clamp01(r);
    g = cui_clamp01(g);
    b = cui_clamp01(b);
    a = cui_clamp01(a);

    size_t npix = (size_t)px * (size_t)px;
    size_t bpr = (size_t)px * 4;
    size_t total = bpr * (size_t)px;
    uint8_t *rgba = (uint8_t *)malloc(total);
    if (!rgba) return NULL;

    for (size_t i = 0; i < npix; i++) {
        double eff_a = ((double)alpha[i] / 255.0) * a;
        uint8_t oa = (uint8_t)llround(eff_a * 255.0);
        /* Premultiplied RGBA8 (kCGImageAlphaPremultipliedLast) */
        rgba[i * 4 + 0] = (uint8_t)llround(r * eff_a * 255.0);
        rgba[i * 4 + 1] = (uint8_t)llround(g * eff_a * 255.0);
        rgba[i * 4 + 2] = (uint8_t)llround(b * eff_a * 255.0);
        rgba[i * 4 + 3] = oa;
    }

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

/* ========================================================================= */
/* Public C API                                                              */
/* ========================================================================= */

bool CUISystemSymbolExists(CFStringRef symbolName) {
    if (!symbolName) return false;
    @autoreleasepool {
        os_unfair_lock_lock(&g_sym_lock);
        cui_sym_ensure_loaded_locked();
        bool found = (cui_sym_resolve_asset_id_locked((__bridge NSString *)symbolName) != nil);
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

CGImageRef CUICopySystemSymbolImage(CFStringRef symbolName, double pointSize, double scaleFactor) {
    return CUICopyTintedSystemSymbolImage(symbolName, pointSize, scaleFactor,
                                          1.0, 1.0, 1.0, 1.0);
}

CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName,
                                          double pointSize,
                                          double scaleFactor,
                                          double r,
                                          double g,
                                          double b,
                                          double a) {
    if (!symbolName) return NULL;
    if (pointSize <= 0.0 || isnan(pointSize)) pointSize = 16.0;
    if (scaleFactor <= 0.0 || isnan(scaleFactor)) scaleFactor = 1.0;

    int target_px = (int)llround(pointSize * scaleFactor);
    if (target_px < 1) target_px = 1;
    if (target_px > 512) target_px = 512;

    @autoreleasepool {
        uint8_t *alpha = cui_copy_symbol_alpha(symbolName, target_px);
        if (!alpha) return NULL;
        CGImageRef img = cui_make_cgimage_from_alpha(alpha, target_px, r, g, b, a);
        free(alpha);
        return img;
    }
}

/* ========================================================================= */
/* Objective-C CUICatalog System Symbol Helpers                              */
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

@end
