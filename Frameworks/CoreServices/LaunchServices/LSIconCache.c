/* SPDX-License-Identifier: MPL-2.0 */
/*
 * LSIconCache.c -- Bundle icon resolution & bounded LRU cache for LaunchServices.
 *
 * Resolution order for .app bundles:
 *   1. Info.plist CFBundleIconName -> Contents/Resources/Assets.car via CoreUI
 *   2. Info.plist CFBundleIconFile -> Contents/Resources/<file>[.icns|.png] via ImageIO
 *   3. Contents/Resources/AppIcon.icns or first *.icns in Contents/Resources/
 *   4. Generic fallback application icon
 *
 * Links only CoreFoundation + libSystem (zero circular dyld dependencies) by
 * lazily resolving CoreGraphics, ImageIO, and CoreUI entry points via dlopen/dlsym.
 */

#include "LaunchServices.h"

#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <dlfcn.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ========================================================================= */
/* Dynamic Framework Bindings (CoreGraphics, ImageIO, CoreUI)                */
/* ========================================================================= */

typedef struct CGImage *ls_cgimage_t;
typedef void *ls_cgcolorspace_t;
typedef void *ls_cgdataprovider_t;
typedef void *ls_cgimagesource_t;

/* CoreUI C ABI mirror (PrivateFrameworks/CoreUI/car.h & deepmap2.h) */
typedef int ls_cui_status_t;
typedef struct ls_cui_catalog ls_cui_catalog_t;
typedef struct ls_cui_rendition ls_cui_rendition_t;

typedef struct {
    const char *appearance_name;
    uint16_t scale;
    uint16_t display_gamut;
} ls_cui_lookup_query_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t bytes_per_pixel;
    uint32_t bytes_per_row;
    int format; /* 1=BGRA8, 2=GA8, 3=BGRA16, 4=GA16, 5=BGR8, 6=GRAY8 */
    uint32_t compression_id;
    uint8_t *pixels;
    size_t pixels_len;
} ls_cui_bitmap_t;

typedef struct {
    pthread_once_t once;
    void *cg_handle;
    void *iio_handle;
    void *cui_handle;

    /* CoreGraphics */
    ls_cgimage_t (*CGImageRetain)(ls_cgimage_t);
    void (*CGImageRelease)(ls_cgimage_t);
    size_t (*CGImageGetWidth)(ls_cgimage_t);
    size_t (*CGImageGetHeight)(ls_cgimage_t);
    ls_cgcolorspace_t (*CGColorSpaceCreateDeviceRGB)(void);
    void (*CGColorSpaceRelease)(ls_cgcolorspace_t);
    ls_cgdataprovider_t (*CGDataProviderCreateWithData)(void *, const void *, size_t, void (*)(void *, const void *, size_t));
    void (*CGDataProviderRelease)(ls_cgdataprovider_t);
    ls_cgimage_t (*CGImageCreate)(size_t, size_t, size_t, size_t, size_t,
                                  ls_cgcolorspace_t, uint32_t, ls_cgdataprovider_t,
                                  const double *, bool, int);

    /* ImageIO */
    ls_cgimagesource_t (*CGImageSourceCreateWithURL)(CFURLRef, CFDictionaryRef);
    size_t (*CGImageSourceGetCount)(ls_cgimagesource_t);
    CFDictionaryRef (*CGImageSourceCopyPropertiesAtIndex)(ls_cgimagesource_t, size_t, CFDictionaryRef);
    ls_cgimage_t (*CGImageSourceCreateImageAtIndex)(ls_cgimagesource_t, size_t, CFDictionaryRef);

    /* CoreUI */
    ls_cui_status_t (*cui_catalog_open_file)(const char *, ls_cui_catalog_t **);
    void (*cui_catalog_close)(ls_cui_catalog_t *);
    ls_cui_status_t (*cui_catalog_lookup_icon)(const ls_cui_catalog_t *, const char *,
                                               const ls_cui_lookup_query_t *, uint32_t,
                                               const ls_cui_rendition_t **);
    ls_cui_status_t (*cui_catalog_decode_bitmap)(const ls_cui_catalog_t *,
                                                 const ls_cui_rendition_t *,
                                                 ls_cui_bitmap_t *);
    void (*cui_bitmap_free)(ls_cui_bitmap_t *);
} ls_icon_syms_t;

static ls_icon_syms_t g_syms = { .once = PTHREAD_ONCE_INIT };

static void *ls_dlopen_any(const char *p1, const char *p2)
{
    void *h = dlopen(p1, RTLD_LAZY | RTLD_LOCAL);
    if (!h && p2) h = dlopen(p2, RTLD_LAZY | RTLD_LOCAL);
    return h;
}

static void ls_init_syms(void)
{
    g_syms.cg_handle = ls_dlopen_any(
        "/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics",
        "/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics");
    if (g_syms.cg_handle) {
        g_syms.CGImageRetain = dlsym(g_syms.cg_handle, "CGImageRetain");
        g_syms.CGImageRelease = dlsym(g_syms.cg_handle, "CGImageRelease");
        g_syms.CGImageGetWidth = dlsym(g_syms.cg_handle, "CGImageGetWidth");
        g_syms.CGImageGetHeight = dlsym(g_syms.cg_handle, "CGImageGetHeight");
        g_syms.CGColorSpaceCreateDeviceRGB = dlsym(g_syms.cg_handle, "CGColorSpaceCreateDeviceRGB");
        g_syms.CGColorSpaceRelease = dlsym(g_syms.cg_handle, "CGColorSpaceRelease");
        g_syms.CGDataProviderCreateWithData = dlsym(g_syms.cg_handle, "CGDataProviderCreateWithData");
        g_syms.CGDataProviderRelease = dlsym(g_syms.cg_handle, "CGDataProviderRelease");
        g_syms.CGImageCreate = dlsym(g_syms.cg_handle, "CGImageCreate");
    }

    g_syms.iio_handle = ls_dlopen_any(
        "/System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO",
        "/System/Library/Frameworks/ImageIO.framework/ImageIO");
    if (g_syms.iio_handle) {
        g_syms.CGImageSourceCreateWithURL = dlsym(g_syms.iio_handle, "CGImageSourceCreateWithURL");
        g_syms.CGImageSourceGetCount = dlsym(g_syms.iio_handle, "CGImageSourceGetCount");
        g_syms.CGImageSourceCopyPropertiesAtIndex = dlsym(g_syms.iio_handle, "CGImageSourceCopyPropertiesAtIndex");
        g_syms.CGImageSourceCreateImageAtIndex = dlsym(g_syms.iio_handle, "CGImageSourceCreateImageAtIndex");
    }

    g_syms.cui_handle = ls_dlopen_any(
        "/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI",
        "/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI");
    if (g_syms.cui_handle) {
        g_syms.cui_catalog_open_file = dlsym(g_syms.cui_handle, "cui_catalog_open_file");
        g_syms.cui_catalog_close = dlsym(g_syms.cui_handle, "cui_catalog_close");
        g_syms.cui_catalog_lookup_icon = dlsym(g_syms.cui_handle, "cui_catalog_lookup_icon");
        g_syms.cui_catalog_decode_bitmap = dlsym(g_syms.cui_handle, "cui_catalog_decode_bitmap");
        g_syms.cui_bitmap_free = dlsym(g_syms.cui_handle, "cui_bitmap_free");
    }
}

static void ls_free_rgba_cb(void *info, const void *data, size_t size)
{
    (void)info;
    (void)size;
    free((void *)data);
}

static ls_cgimage_t ls_make_rgba_cgimage(uint8_t *rgba_owned, uint32_t w, uint32_t h)
{
    if (!rgba_owned || w == 0 || h == 0) {
        free(rgba_owned);
        return NULL;
    }
    if (!g_syms.CGColorSpaceCreateDeviceRGB || !g_syms.CGDataProviderCreateWithData || !g_syms.CGImageCreate) {
        free(rgba_owned);
        return NULL;
    }
    size_t bpr = (size_t)w * 4u;
    size_t len = bpr * (size_t)h;
    ls_cgcolorspace_t cs = g_syms.CGColorSpaceCreateDeviceRGB();
    ls_cgdataprovider_t dp = g_syms.CGDataProviderCreateWithData(NULL, rgba_owned, len, ls_free_rgba_cb);
    ls_cgimage_t img = NULL;
    if (cs && dp) {
        img = g_syms.CGImageCreate(w, h, 8, 32, bpr, cs, 1u /* kCGImageAlphaPremultipliedLast */, dp, NULL, false, 0);
    }
    if (dp && g_syms.CGDataProviderRelease) g_syms.CGDataProviderRelease(dp);
    else if (!dp) free(rgba_owned);
    if (cs && g_syms.CGColorSpaceRelease) g_syms.CGColorSpaceRelease(cs);
    return img;
}

/* ========================================================================= */
/* Bounded Thread-Safe LRU Cache                                             */
/* ========================================================================= */

#define LS_ICON_CACHE_CAP 64

typedef struct {
    bool used;
    char path[PATH_MAX];
    uint32_t pt_x100;
    uint32_t scale_x100;
    time_t mtime;
    uint64_t lru_tick;
    LSIconSourceKind source_kind;
    ls_cgimage_t image;
} ls_icon_cache_entry_t;

static pthread_mutex_t g_cache_mu = PTHREAD_MUTEX_INITIALIZER;
static ls_icon_cache_entry_t g_cache[LS_ICON_CACHE_CAP];
static uint64_t g_lru_clock = 0;

void LSClearIconCache(void)
{
    pthread_once(&g_syms.once, ls_init_syms);
    pthread_mutex_lock(&g_cache_mu);
    for (int i = 0; i < LS_ICON_CACHE_CAP; i++) {
        if (g_cache[i].used && g_cache[i].image && g_syms.CGImageRelease) {
            g_syms.CGImageRelease(g_cache[i].image);
        }
        memset(&g_cache[i], 0, sizeof(g_cache[i]));
    }
    g_lru_clock = 0;
    pthread_mutex_unlock(&g_cache_mu);
}

static ls_cgimage_t ls_cache_lookup(const char *path, uint32_t pt_x100,
                                    uint32_t scale_x100, time_t mtime,
                                    LSIconSourceKind *out_kind)
{
    ls_cgimage_t hit = NULL;
    pthread_mutex_lock(&g_cache_mu);
    for (int i = 0; i < LS_ICON_CACHE_CAP; i++) {
        if (!g_cache[i].used) continue;
        if (g_cache[i].pt_x100 == pt_x100 &&
            g_cache[i].scale_x100 == scale_x100 &&
            g_cache[i].mtime == mtime &&
            strcmp(g_cache[i].path, path) == 0) {
            g_cache[i].lru_tick = ++g_lru_clock;
            if (out_kind) *out_kind = g_cache[i].source_kind;
            hit = g_cache[i].image;
            if (hit && g_syms.CGImageRetain) {
                hit = g_syms.CGImageRetain(hit);
            }
            break;
        }
    }
    pthread_mutex_unlock(&g_cache_mu);
    return hit;
}

static void ls_cache_insert(const char *path, uint32_t pt_x100,
                            uint32_t scale_x100, time_t mtime,
                            LSIconSourceKind kind, ls_cgimage_t img)
{
    if (!img || !g_syms.CGImageRetain) return;
    pthread_mutex_lock(&g_cache_mu);

    int slot = -1;
    uint64_t oldest_tick = UINT64_MAX;
    for (int i = 0; i < LS_ICON_CACHE_CAP; i++) {
        if (!g_cache[i].used) {
            slot = i;
            break;
        }
        if (g_cache[i].pt_x100 == pt_x100 &&
            g_cache[i].scale_x100 == scale_x100 &&
            strcmp(g_cache[i].path, path) == 0) {
            slot = i;
            break;
        }
        if (g_cache[i].lru_tick < oldest_tick) {
            oldest_tick = g_cache[i].lru_tick;
            slot = i;
        }
    }

    if (slot >= 0) {
        if (g_cache[slot].used && g_cache[slot].image && g_syms.CGImageRelease) {
            g_syms.CGImageRelease(g_cache[slot].image);
        }
        g_cache[slot].used = true;
        snprintf(g_cache[slot].path, sizeof(g_cache[slot].path), "%s", path);
        g_cache[slot].pt_x100 = pt_x100;
        g_cache[slot].scale_x100 = scale_x100;
        g_cache[slot].mtime = mtime;
        g_cache[slot].lru_tick = ++g_lru_clock;
        g_cache[slot].source_kind = kind;
        g_cache[slot].image = g_syms.CGImageRetain(img);
    }

    pthread_mutex_unlock(&g_cache_mu);
}

/* ========================================================================= */
/* Bundle Helpers: Path, mtime, Info.plist                                   */
/* ========================================================================= */

static bool ls_url_to_path(CFURLRef url, char *out, size_t out_cap)
{
    if (!url || !out || out_cap == 0) return false;
    if (CFURLGetFileSystemRepresentation(url, true, (UInt8 *)out, (CFIndex)out_cap)) {
        size_t len = strlen(out);
        while (len > 1 && out[len - 1] == '/') out[--len] = '\0';
        return true;
    }
    return false;
}

static time_t ls_bundle_mtime(const char *bundle_path)
{
    time_t best = 0;
    struct stat st;
    char p[PATH_MAX];

    if (stat(bundle_path, &st) == 0 && st.st_mtime > best) best = st.st_mtime;

    snprintf(p, sizeof(p), "%s/Contents/Info.plist", bundle_path);
    if (stat(p, &st) == 0 && st.st_mtime > best) best = st.st_mtime;

    snprintf(p, sizeof(p), "%s/Contents/Resources", bundle_path);
    if (stat(p, &st) == 0 && st.st_mtime > best) best = st.st_mtime;

    snprintf(p, sizeof(p), "%s/Contents/Resources/Assets.car", bundle_path);
    if (stat(p, &st) == 0 && st.st_mtime > best) best = st.st_mtime;

    return best;
}

static CFDictionaryRef ls_load_info_plist(const char *bundle_path)
{
    char plist_path[PATH_MAX];
    snprintf(plist_path, sizeof(plist_path), "%s/Contents/Info.plist", bundle_path);

    FILE *f = fopen(plist_path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); return NULL; }
    rewind(f);

    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (nr != (size_t)sz) { free(buf); return NULL; }

    CFDataRef data = CFDataCreate(kCFAllocatorDefault, buf, (CFIndex)sz);
    free(buf);
    if (!data) return NULL;

    CFPropertyListRef plist = CFPropertyListCreateWithData(
        kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
    CFRelease(data);
    if (!plist) return NULL;
    if (CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
        CFRelease(plist);
        return NULL;
    }
    return (CFDictionaryRef)plist;
}

static bool ls_dict_get_cstr(CFDictionaryRef dict, CFStringRef key, char *out, size_t cap)
{
    if (!dict || !key || !out || cap == 0) return false;
    CFTypeRef v = CFDictionaryGetValue(dict, key);
    if (!v || CFGetTypeID(v) != CFStringGetTypeID()) return false;
    return CFStringGetCString((CFStringRef)v, out, (CFIndex)cap, kCFStringEncodingUTF8) && out[0] != '\0';
}

/* ========================================================================= */
/* Layer 1: Assets.car via CoreUI                                            */
/* ========================================================================= */

static ls_cgimage_t ls_decode_from_assets_car(const char *car_path,
                                              const char *icon_name,
                                              double point_size,
                                              double scale)
{
    if (!car_path || !icon_name || icon_name[0] == '\0') return NULL;
    if (!g_syms.cui_catalog_open_file || !g_syms.cui_catalog_lookup_icon ||
        !g_syms.cui_catalog_decode_bitmap || !g_syms.cui_catalog_close ||
        !g_syms.cui_bitmap_free) {
        return NULL;
    }

    ls_cui_catalog_t *cat = NULL;
    if (g_syms.cui_catalog_open_file(car_path, &cat) != 0 || !cat) {
        return NULL;
    }

    ls_cui_lookup_query_t q;
    memset(&q, 0, sizeof(q));
    q.scale = (scale >= 1.5) ? 2u : 1u;
    q.display_gamut = 0u;
    uint32_t pt = (point_size > 0.0) ? (uint32_t)llround(point_size) : 128u;

    const ls_cui_rendition_t *rend = NULL;
    ls_cgimage_t result = NULL;
    if (g_syms.cui_catalog_lookup_icon(cat, icon_name, &q, pt, &rend) == 0 && rend) {
        ls_cui_bitmap_t bmp;
        memset(&bmp, 0, sizeof(bmp));
        if (g_syms.cui_catalog_decode_bitmap(cat, rend, &bmp) == 0 &&
            bmp.pixels && bmp.width > 0 && bmp.height > 0) {
            size_t out_bpr = (size_t)bmp.width * 4u;
            uint8_t *rgba = (uint8_t *)malloc(out_bpr * (size_t)bmp.height);
            if (rgba) {
                uint32_t sbpr = bmp.bytes_per_row ? bmp.bytes_per_row : (bmp.width * bmp.bytes_per_pixel);
                for (uint32_t y = 0; y < bmp.height; y++) {
                    size_t row_off = (size_t)y * (size_t)sbpr;
                    uint8_t *dst = rgba + (size_t)y * out_bpr;
                    for (uint32_t x = 0; x < bmp.width; x++) {
                        uint8_t r = 0, g = 0, b = 0, a = 255;
                        if (bmp.format == 4 /* BGRA8 */ && row_off + (size_t)x * 4u + 4u <= bmp.pixels_len) {
                            const uint8_t *p = bmp.pixels + row_off + (size_t)x * 4u;
                            b = p[0]; g = p[1]; r = p[2]; a = p[3];
                        } else if (bmp.format == 3 /* BGR8 */ && row_off + (size_t)x * 3u + 3u <= bmp.pixels_len) {
                            const uint8_t *p = bmp.pixels + row_off + (size_t)x * 3u;
                            b = p[0]; g = p[1]; r = p[2]; a = 255;
                        } else if (bmp.format == 2 /* GA8 */ && row_off + (size_t)x * 2u + 2u <= bmp.pixels_len) {
                            const uint8_t *p = bmp.pixels + row_off + (size_t)x * 2u;
                            r = g = b = p[0]; a = p[1];
                        } else if (bmp.format == 1 /* GRAY8 */ && row_off + (size_t)x + 1u <= bmp.pixels_len) {
                            r = g = b = bmp.pixels[row_off + x]; a = 255;
                        }
                        dst[x * 4 + 0] = r;
                        dst[x * 4 + 1] = g;
                        dst[x * 4 + 2] = b;
                        dst[x * 4 + 3] = a;
                    }
                }
                result = ls_make_rgba_cgimage(rgba, bmp.width, bmp.height);
            }
            g_syms.cui_bitmap_free(&bmp);
        }
    }

    g_syms.cui_catalog_close(cat);
    return result;
}

/* ========================================================================= */
/* Layer 2 & 3: .icns / .png via ImageIO                                     */
/* ========================================================================= */

static ls_cgimage_t ls_decode_image_file(const char *file_path,
                                         double point_size,
                                         double scale)
{
    if (!file_path || access(file_path, R_OK) != 0) return NULL;
    if (!g_syms.CGImageSourceCreateWithURL || !g_syms.CGImageSourceGetCount ||
        !g_syms.CGImageSourceCreateImageAtIndex) {
        return NULL;
    }

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)file_path, (CFIndex)strlen(file_path), false);
    if (!url) return NULL;

    ls_cgimagesource_t src = g_syms.CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (!src) return NULL;

    size_t count = g_syms.CGImageSourceGetCount(src);
    if (count == 0) {
        CFRelease(src);
        return NULL;
    }

    double target_px = (point_size > 0.0 ? point_size : 128.0) * (scale > 0.0 ? scale : 1.0);
    int target_dpi = (scale >= 1.5) ? 144 : 72;

    size_t best_idx = 0;
    int best_score = INT_MIN;

    for (size_t i = 0; i < count; i++) {
        int w = 0, dpi = 72;
        if (g_syms.CGImageSourceCopyPropertiesAtIndex) {
            CFDictionaryRef props = g_syms.CGImageSourceCopyPropertiesAtIndex(src, i, NULL);
            if (props) {
                CFNumberRef nw = (CFNumberRef)CFDictionaryGetValue(props, CFSTR("PixelWidth"));
                if (nw && CFGetTypeID(nw) == CFNumberGetTypeID()) {
                    CFNumberGetValue(nw, kCFNumberIntType, &w);
                }
                CFNumberRef nd = (CFNumberRef)CFDictionaryGetValue(props, CFSTR("DPIWidth"));
                if (nd && CFGetTypeID(nd) == CFNumberGetTypeID()) {
                    CFNumberGetValue(nd, kCFNumberIntType, &dpi);
                }
                CFRelease(props);
            }
        }
        int score = 0;
        if (w > 0) {
            int tpx = (int)llround(target_px);
            if (w == tpx) {
                score += 10000;
            } else if (w > tpx) {
                int diff = w - tpx;
                score += 5000 - (diff > 4000 ? 4000 : diff);
            } else {
                int diff = tpx - w;
                score += 2000 - (diff > 2000 ? 2000 : diff) * 2;
            }
            if (dpi == target_dpi) score += 250;
        }
        if (score > best_score) {
            best_score = score;
            best_idx = i;
        }
    }

    ls_cgimage_t img = g_syms.CGImageSourceCreateImageAtIndex(src, best_idx, NULL);
    CFRelease(src);
    return img;
}

static bool ls_find_first_icns(const char *res_dir, char *out, size_t out_cap)
{
    DIR *d = opendir(res_dir);
    if (!d) return false;
    bool found = false;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        size_t n = strlen(de->d_name);
        if (n > 5 && strcasecmp(de->d_name + n - 5, ".icns") == 0) {
            snprintf(out, out_cap, "%s/%s", res_dir, de->d_name);
            found = true;
            break;
        }
    }
    closedir(d);
    return found;
}

/* ========================================================================= */
/* Layer 4: Generic Fallback Icon                                            */
/* ========================================================================= */

static ls_cgimage_t ls_make_generic_icon(double point_size, double scale)
{
    int px = (int)llround((point_size > 0.0 ? point_size : 64.0) * (scale > 0.0 ? scale : 1.0));
    if (px < 16) px = 16;
    if (px > 512) px = 512;

    uint32_t w = (uint32_t)px, h = (uint32_t)px;
    uint8_t *rgba = (uint8_t *)calloc((size_t)w * (size_t)h, 4u);
    if (!rgba) return NULL;

    double pad = (double)w * 0.1;
    double rad = (double)w * 0.18;
    double x0 = pad, y0 = pad, x1 = (double)w - pad, y1 = (double)h - pad;

    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            double cx = (double)x + 0.5, cy = (double)y + 0.5;
            double dx = 0.0, dy = 0.0;
            if (cx < x0 + rad) dx = (x0 + rad) - cx;
            else if (cx > x1 - rad) dx = cx - (x1 - rad);
            if (cy < y0 + rad) dy = (y0 + rad) - cy;
            else if (cy > y1 - rad) dy = cy - (y1 - rad);
            if (dx * dx + dy * dy <= rad * rad) {
                double t = (double)y / (double)h;
                uint8_t r = (uint8_t)(72.0 + 36.0 * (1.0 - t));
                uint8_t g = (uint8_t)(124.0 + 52.0 * (1.0 - t));
                uint8_t b = (uint8_t)(198.0 + 44.0 * (1.0 - t));
                uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
                p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
            }
        }
    }

    return ls_make_rgba_cgimage(rgba, w, h);
}

/* ========================================================================= */
/* Public API                                                                */
/* ========================================================================= */

struct CGImage *LSCopyIconForBundleURLWithInfo(CFURLRef inBundleURL,
                                               double inPointSize,
                                               double inScale,
                                               LSIconResolveInfo *outInfo)
{
    if (outInfo) memset(outInfo, 0, sizeof(*outInfo));
    if (!inBundleURL) return NULL;

    pthread_once(&g_syms.once, ls_init_syms);

    char raw_path[PATH_MAX];
    if (!ls_url_to_path(inBundleURL, raw_path, sizeof(raw_path))) {
        return NULL;
    }

    char canon_path[PATH_MAX];
    if (!realpath(raw_path, canon_path)) {
        snprintf(canon_path, sizeof(canon_path), "%s", raw_path);
    }

    double pt = (inPointSize > 0.0) ? inPointSize : 128.0;
    double sc = (inScale > 0.0) ? inScale : 1.0;
    uint32_t pt_x100 = (uint32_t)llround(pt * 100.0);
    uint32_t sc_x100 = (uint32_t)llround(sc * 100.0);
    time_t mtime = ls_bundle_mtime(canon_path);

    /* 0. Cache lookup */
    LSIconSourceKind cached_kind = kLSIconSourceNone;
    ls_cgimage_t img = ls_cache_lookup(canon_path, pt_x100, sc_x100, mtime, &cached_kind);
    if (img) {
        if (outInfo) {
            outInfo->sourceKind = cached_kind;
            outInfo->cacheHit = true;
            outInfo->pixelWidth = g_syms.CGImageGetWidth ? (uint32_t)g_syms.CGImageGetWidth(img) : 0;
            outInfo->pixelHeight = g_syms.CGImageGetHeight ? (uint32_t)g_syms.CGImageGetHeight(img) : 0;
        }
        return img;
    }

    CFDictionaryRef plist = ls_load_info_plist(canon_path);
    char res_dir[PATH_MAX];
    snprintf(res_dir, sizeof(res_dir), "%s/Contents/Resources", canon_path);

    LSIconSourceKind kind = kLSIconSourceNone;

    /* 1. CFBundleIconName -> Contents/Resources/Assets.car */
    if (plist) {
        char icon_name[256];
        if (ls_dict_get_cstr(plist, CFSTR("CFBundleIconName"), icon_name, sizeof(icon_name))) {
            char car_path[PATH_MAX];
            snprintf(car_path, sizeof(car_path), "%s/Assets.car", res_dir);
            if (access(car_path, R_OK) == 0) {
                img = ls_decode_from_assets_car(car_path, icon_name, pt, sc);
                if (img) kind = kLSIconSourceAssetsCar;
            }
        }
    }

    /* 2. CFBundleIconFile -> .icns / .png in Contents/Resources/ */
    if (!img && plist) {
        char icon_file[256];
        if (ls_dict_get_cstr(plist, CFSTR("CFBundleIconFile"), icon_file, sizeof(icon_file))) {
            char candidate[PATH_MAX];
            snprintf(candidate, sizeof(candidate), "%s/%s", res_dir, icon_file);
            if (access(candidate, R_OK) == 0) {
                img = ls_decode_image_file(candidate, pt, sc);
            }
            if (!img) {
                snprintf(candidate, sizeof(candidate), "%s/%s.icns", res_dir, icon_file);
                if (access(candidate, R_OK) == 0) {
                    img = ls_decode_image_file(candidate, pt, sc);
                }
            }
            if (!img) {
                snprintf(candidate, sizeof(candidate), "%s/%s.png", res_dir, icon_file);
                if (access(candidate, R_OK) == 0) {
                    img = ls_decode_image_file(candidate, pt, sc);
                }
            }
            if (img) kind = kLSIconSourceIconFile;
        }
    }

    if (plist) CFRelease(plist);

    /* 3. Fallback: AppIcon.icns or first *.icns in Contents/Resources/ */
    if (!img) {
        char fallback[PATH_MAX];
        snprintf(fallback, sizeof(fallback), "%s/AppIcon.icns", res_dir);
        if (access(fallback, R_OK) == 0) {
            img = ls_decode_image_file(fallback, pt, sc);
        }
        if (!img && ls_find_first_icns(res_dir, fallback, sizeof(fallback))) {
            img = ls_decode_image_file(fallback, pt, sc);
        }
        if (img) kind = kLSIconSourceFallbackICNS;
    }

    /* 4. Fallback: generic app icon */
    if (!img) {
        img = ls_make_generic_icon(pt, sc);
        if (img) kind = kLSIconSourceGeneric;
    }

    if (img) {
        ls_cache_insert(canon_path, pt_x100, sc_x100, mtime, kind, img);
        if (outInfo) {
            outInfo->sourceKind = kind;
            outInfo->cacheHit = false;
            outInfo->pixelWidth = g_syms.CGImageGetWidth ? (uint32_t)g_syms.CGImageGetWidth(img) : 0;
            outInfo->pixelHeight = g_syms.CGImageGetHeight ? (uint32_t)g_syms.CGImageGetHeight(img) : 0;
        }
    }

    return img;
}

struct CGImage *LSCopyIconForBundleURL(CFURLRef inBundleURL,
                                       double inPointSize,
                                       double inScale)
{
    return LSCopyIconForBundleURLWithInfo(inBundleURL, inPointSize, inScale, NULL);
}
