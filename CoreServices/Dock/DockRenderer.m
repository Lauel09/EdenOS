/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

static pthread_mutex_t g_icon_cache_lock = PTHREAD_MUTEX_INITIALIZER;

static int g_cui_init = 0;
static bool (*p_CUISystemSymbolExists)(CFStringRef) = NULL;
static CGImageRef (*p_CUICopyTintedSystemSymbolImage)(CFStringRef, double, double, double, double,
                                                      double, double) = NULL;
static bool (*p_CUIHarmonyThemeGetAccentColor)(CUIHarmonyAccent, CUIHarmonyAppearance, bool,
                                               double *, double *, double *, double *) = NULL;
static CGImageRef (*p_CUICopyHarmonyAppIcon)(CFStringRef, CUIHarmonyThemeFamily, double,
                                             double) = NULL;

static int g_ct_init = 0;
static dock_CTFontRef (*p_CTFontCreateWithName)(CFStringRef, CGFloat,
                                                const CGAffineTransform *) = NULL;
static CGFloat (*p_CTFontGetCapHeight)(dock_CTFontRef) = NULL;
static dock_CTLineRef (*p_CTLineCreateWithAttributedString)(CFAttributedStringRef) = NULL;
static void (*p_CTLineDraw)(dock_CTLineRef, CGContextRef) = NULL;
static double (*p_CTLineGetTypographicBounds)(dock_CTLineRef, CGFloat *, CGFloat *,
                                              CGFloat *) = NULL;
static dock_CTLineRef (*p_CTLineCreateTruncatedLine)(dock_CTLineRef, double,
                                                     dock_CTLineTruncationType,
                                                     dock_CTLineRef) = NULL;
static CFStringRef g_kCTFontAttr = NULL;
static CFStringRef g_kCTColorAttr = NULL;

dock_CTFontRef g_font_tip = NULL;
dock_CTFontRef g_font_ctx = NULL;
dock_CTFontRef g_font_hdr = NULL;
dock_CTFontRef g_font_hdr_sub = NULL;
dock_CTFontRef g_font_stack = NULL;
dock_CTFontRef g_font_badge = NULL;

void dock_init_coreui_once(void) {
    if (g_cui_init)
        return;
    g_cui_init = 1;
    void *h =
        dlopen("/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI", RTLD_LAZY | RTLD_LOCAL);
    if (!h)
        h = RTLD_DEFAULT;
    p_CUISystemSymbolExists = (bool (*)(CFStringRef))dlsym(h, "CUISystemSymbolExists");
    p_CUICopyTintedSystemSymbolImage =
        (CGImageRef (*)(CFStringRef, double, double, double, double, double, double))dlsym(
            h, "CUICopyTintedSystemSymbolImage");
    p_CUIHarmonyThemeGetAccentColor =
        (bool (*)(CUIHarmonyAccent, CUIHarmonyAppearance, bool, double *, double *, double *,
                  double *))dlsym(h, "CUIHarmonyThemeGetAccentColor");
    p_CUICopyHarmonyAppIcon = (CGImageRef (*)(CFStringRef, CUIHarmonyThemeFamily, double,
                                              double))dlsym(h, "CUICopyHarmonyAppIcon");
}

static dock_CTFontRef dock_make_font(const char *primary, const char *fallback, CGFloat size) {
    if (!p_CTFontCreateWithName)
        return NULL;
    CFStringRef n1 = CFStringCreateWithCString(kCFAllocatorDefault, primary, kCFStringEncodingUTF8);
    dock_CTFontRef f = n1 ? p_CTFontCreateWithName(n1, size, NULL) : NULL;
    if (n1)
        CFRelease(n1);
    if (!f && fallback) {
        CFStringRef n2 =
            CFStringCreateWithCString(kCFAllocatorDefault, fallback, kCFStringEncodingUTF8);
        f = n2 ? p_CTFontCreateWithName(n2, size, NULL) : NULL;
        if (n2)
            CFRelease(n2);
    }
    return f;
}

void dock_reload_coretext_fonts(void) {
    if (!p_CTFontCreateWithName)
        return;
    if (g_font_tip) {
        CFRelease(g_font_tip);
        g_font_tip = NULL;
    }
    if (g_font_ctx) {
        CFRelease(g_font_ctx);
        g_font_ctx = NULL;
    }
    if (g_font_hdr) {
        CFRelease(g_font_hdr);
        g_font_hdr = NULL;
    }
    if (g_font_hdr_sub) {
        CFRelease(g_font_hdr_sub);
        g_font_hdr_sub = NULL;
    }
    if (g_font_stack) {
        CFRelease(g_font_stack);
        g_font_stack = NULL;
    }
    if (g_font_badge) {
        CFRelease(g_font_badge);
        g_font_badge = NULL;
    }
    CGFloat sc = (CGFloat)hm_clamp_scale(g_backing_scale);
    g_font_tip = dock_make_font("Inter-Medium", "Helvetica", 12.0 * sc);
    g_font_ctx = dock_make_font("Inter-Regular", "Helvetica", 13.0 * sc);
    g_font_hdr = dock_make_font("Inter-SemiBold", "Helvetica", 13.0 * sc);
    g_font_hdr_sub = dock_make_font("Inter-Regular", "Helvetica", 11.0 * sc);
    g_font_stack = dock_make_font("Inter-Medium", "Helvetica", 11.0 * sc);
    g_font_badge = dock_make_font("Inter-SemiBold", "Helvetica", 10.0 * sc);
}

void dock_init_coretext_once(void) {
    if (g_ct_init)
        return;
    g_ct_init = 1;
    void *h =
        dlopen("/System/Library/Frameworks/CoreText.framework/CoreText", RTLD_LAZY | RTLD_LOCAL);
    if (!h)
        h = RTLD_DEFAULT;
    p_CTFontCreateWithName = (dock_CTFontRef (*)(
        CFStringRef, CGFloat, const CGAffineTransform *))dlsym(h, "CTFontCreateWithName");
    p_CTFontGetCapHeight = (CGFloat (*)(dock_CTFontRef))dlsym(h, "CTFontGetCapHeight");
    p_CTLineCreateWithAttributedString =
        (dock_CTLineRef (*)(CFAttributedStringRef))dlsym(h, "CTLineCreateWithAttributedString");
    p_CTLineDraw = (void (*)(dock_CTLineRef, CGContextRef))dlsym(h, "CTLineDraw");
    p_CTLineGetTypographicBounds = (double (*)(dock_CTLineRef, CGFloat *, CGFloat *,
                                               CGFloat *))dlsym(h, "CTLineGetTypographicBounds");
    p_CTLineCreateTruncatedLine =
        (dock_CTLineRef (*)(dock_CTLineRef, double, dock_CTLineTruncationType,
                            dock_CTLineRef))dlsym(h, "CTLineCreateTruncatedLine");

    CFStringRef *kf = (CFStringRef *)dlsym(h, "kCTFontAttributeName");
    CFStringRef *kc = (CFStringRef *)dlsym(h, "kCTForegroundColorAttributeName");
    g_kCTFontAttr = (kf && *kf) ? *kf : CFSTR("NSFont");
    g_kCTColorAttr = (kc && *kc) ? *kc : CFSTR("CTForegroundColor");

    dock_reload_coretext_fonts();
}

/* ---- Global State ---- */

/* ---- Emergency 5x7 fallback font (only used if CoreText unavailable) ---- */
static const uint8_t kFont[96][7] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04},
    {0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00}, {0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00},
    {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04}, {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03},
    {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D}, {0x04, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}, {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08},
    {0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}, {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x08}, {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}, {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10},
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}, {0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
    {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}, {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08},
    {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}, {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00},
    {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}, {0x0E, 0x11, 0x01, 0x06, 0x04, 0x00, 0x04},
    {0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E}, {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},
    {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}, {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F},
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F},
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}, {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11},
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11},
    {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}, {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D},
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, {0x0E, 0x11, 0x10, 0x0E, 0x01, 0x11, 0x0E},
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}, {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11},
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04},
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}, {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E},
    {0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01}, {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E},
    {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F},
    {0x08, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F},
    {0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x1E}, {0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E},
    {0x01, 0x01, 0x0F, 0x11, 0x11, 0x11, 0x0F}, {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E},
    {0x06, 0x08, 0x1C, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x0E},
    {0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x11}, {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E},
    {0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C}, {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12},
    {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, {0x00, 0x00, 0x1A, 0x15, 0x15, 0x15, 0x15},
    {0x00, 0x00, 0x1E, 0x11, 0x11, 0x11, 0x11}, {0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E},
    {0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10}, {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x01},
    {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10}, {0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E},
    {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06}, {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D},
    {0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04}, {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A},
    {0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11}, {0x00, 0x00, 0x11, 0x11, 0x0F, 0x01, 0x0E},
    {0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F},
};

/* ---- Premultiplied BGRA 2D Drawing Helpers ---- */

static inline void put_px(uint8_t *base, size_t bpr, int w, int h, int x, int y, uint8_t r,
                          uint8_t g, uint8_t b, uint8_t a) {
    if (x < 0 || y < 0 || x >= w || y >= h || a == 0)
        return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
    if (a == 255) {
        row[x] = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        return;
    }
    uint32_t sr = ((uint32_t)r * a + 127u) / 255u;
    uint32_t sg = ((uint32_t)g * a + 127u) / 255u;
    uint32_t sb = ((uint32_t)b * a + 127u) / 255u;
    uint32_t dst = row[x];
    uint32_t da = (dst >> 24) & 0xFFu;
    if (da == 0) {
        row[x] = ((uint32_t)a << 24) | (sr << 16) | (sg << 8) | sb;
        return;
    }
    uint32_t dr = (dst >> 16) & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = dst & 0xFFu;
    uint32_t ia = 255u - a;
    uint32_t oa = a + (da * ia + 127u) / 255u;
    uint32_t or_ = sr + (dr * ia + 127u) / 255u;
    uint32_t og = sg + (dg * ia + 127u) / 255u;
    uint32_t ob = sb + (db * ia + 127u) / 255u;
    if (oa > 255u)
        oa = 255u;
    if (or_ > 255u)
        or_ = 255u;
    if (og > 255u)
        og = 255u;
    if (ob > 255u)
        ob = 255u;
    row[x] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static inline void blend_premul_px(uint8_t *base, size_t bpr, int w, int h, int x, int y,
                                   uint32_t sr, uint32_t sg, uint32_t sb, uint32_t sa) {
    if (x < 0 || y < 0 || x >= w || y >= h || sa == 0)
        return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
    if (sa == 255u) {
        row[x] = (255u << 24) | (sr << 16) | (sg << 8) | sb;
        return;
    }
    uint32_t dst = row[x];
    uint32_t da = (dst >> 24) & 0xFFu;
    if (da == 0) {
        row[x] = (sa << 24) | (sr << 16) | (sg << 8) | sb;
        return;
    }
    uint32_t dr = (dst >> 16) & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = dst & 0xFFu;
    uint32_t ia = 255u - sa;
    uint32_t oa = sa + (da * ia + 127u) / 255u;
    uint32_t or_ = sr + (dr * ia + 127u) / 255u;
    uint32_t og = sg + (dg * ia + 127u) / 255u;
    uint32_t ob = sb + (db * ia + 127u) / 255u;
    if (oa > 255u)
        oa = 255u;
    if (or_ > 255u)
        or_ = 255u;
    if (og > 255u)
        og = 255u;
    if (ob > 255u)
        ob = 255u;
    row[x] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

void fill_rrect(uint8_t *base, size_t bpr, int w, int h, int rx, int ry, int rw, int rh, int rad,
                uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (rw <= 0 || rh <= 0 || a == 0)
        return;
    if (rad < 0)
        rad = 0;
    if (rad * 2 > rw)
        rad = rw / 2;
    if (rad * 2 > rh)
        rad = rh / 2;
    for (int y = 0; y < rh; y++) {
        for (int x = 0; x < rw; x++) {
            float dx = 0.0f, dy = 0.0f;
            if (x < rad)
                dx = (float)(rad - x);
            else if (x >= rw - rad)
                dx = (float)(x - (rw - rad - 1));
            if (y < rad)
                dy = (float)(rad - y);
            else if (y >= rh - rad)
                dy = (float)(y - (rh - rad - 1));
            if (dx > 0.0f && dy > 0.0f) {
                float d = sqrtf(dx * dx + dy * dy);
                if (d > (float)rad + 0.5f)
                    continue;
                uint8_t pa = a;
                if (d > (float)rad - 0.5f) {
                    float f = (float)rad + 0.5f - d;
                    if (f < 0.0f)
                        f = 0.0f;
                    if (f > 1.0f)
                        f = 1.0f;
                    pa = (uint8_t)((float)a * f);
                }
                put_px(base, bpr, w, h, rx + x, ry + y, r, g, b, pa);
            } else {
                put_px(base, bpr, w, h, rx + x, ry + y, r, g, b, a);
            }
        }
    }
}

void fill_circle(uint8_t *base, size_t bpr, int w, int h, int cx, int cy, float rad, uint8_t r,
                 uint8_t g, uint8_t b, uint8_t a) {
    int ir = (int)ceilf(rad) + 1;
    for (int y = cy - ir; y <= cy + ir; y++) {
        for (int x = cx - ir; x <= cx + ir; x++) {
            float d = sqrtf((float)((x - cx) * (x - cx) + (y - cy) * (y - cy)));
            if (d <= rad + 0.5f) {
                uint8_t pa = a;
                if (d > rad - 0.5f) {
                    float f = rad + 0.5f - d;
                    if (f < 0.0f)
                        f = 0.0f;
                    if (f > 1.0f)
                        f = 1.0f;
                    pa = (uint8_t)((float)a * f);
                }
                put_px(base, bpr, w, h, x, y, r, g, b, pa);
            }
        }
    }
}

static void draw_text_fallback(uint8_t *base, size_t bpr, int w, int h, int x, int y, const char *s,
                               int scale, uint8_t r, uint8_t g, uint8_t b) {
    if (!s || scale <= 0)
        return;
    int cx = x;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char ch = *p;
        if (ch < 32 || ch > 122)
            ch = '?';
        const uint8_t *rows = kFont[ch - 32];
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
                if (rows[row] & (1u << (4 - col))) {
                    for (int sy = 0; sy < scale; sy++)
                        for (int sx = 0; sx < scale; sx++)
                            put_px(base, bpr, w, h, cx + col * scale + sx, y + row * scale + sy, r,
                                   g, b, 255);
                }
            }
        }
        cx += 6 * scale;
    }
}

/* ---- CoreText Typography Helpers ---- */

static dock_CTLineRef dock_create_ct_line(const char *utf8, dock_CTFontRef font, uint8_t r,
                                          uint8_t g, uint8_t b, uint8_t a, double max_width) {
    dock_init_coretext_once();
    if (!utf8 || !utf8[0] || !font || !p_CTLineCreateWithAttributedString || !p_CTLineDraw)
        return NULL;

    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (!cfStr)
        return NULL;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[4] = {(CGFloat)r / 255.0, (CGFloat)g / 255.0, (CGFloat)b / 255.0,
                        (CGFloat)a / 255.0};
    CGColorRef color = cs ? CGColorCreate(cs, comps) : NULL;
    if (cs)
        CGColorSpaceRelease(cs);

    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, g_kCTFontAttr, font);
    if (color)
        CFDictionarySetValue(attrs, g_kCTColorAttr, color);

    CFAttributedStringRef attrStr = CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs);
    CFRelease(cfStr);
    dock_CTLineRef line = attrStr ? p_CTLineCreateWithAttributedString(attrStr) : NULL;
    if (attrStr)
        CFRelease(attrStr);

    if (line && max_width > 0.0 && p_CTLineGetTypographicBounds && p_CTLineCreateTruncatedLine) {
        double w = p_CTLineGetTypographicBounds(line, NULL, NULL, NULL);
        if (w > max_width) {
            CFStringRef ellStr = CFStringCreateWithCString(kCFAllocatorDefault, "\xE2\x80\xA6",
                                                           kCFStringEncodingUTF8);
            CFAttributedStringRef ellAttr =
                ellStr ? CFAttributedStringCreate(kCFAllocatorDefault, ellStr, attrs) : NULL;
            dock_CTLineRef ellLine = ellAttr ? p_CTLineCreateWithAttributedString(ellAttr) : NULL;
            if (ellLine) {
                dock_CTLineRef trunc =
                    p_CTLineCreateTruncatedLine(line, max_width, DOCK_CT_TRUNCATION_END, ellLine);
                if (trunc) {
                    CFRelease(line);
                    line = trunc;
                }
                CFRelease(ellLine);
            }
            if (ellAttr)
                CFRelease(ellAttr);
            if (ellStr)
                CFRelease(ellStr);
        }
    }

    CFRelease(attrs);
    if (color)
        CGColorRelease(color);
    return line;
}

double dock_measure_text(const char *utf8, dock_CTFontRef font) {
    dock_init_coretext_once();
    if (!utf8 || !utf8[0])
        return 0.0;
    if (font && p_CTLineCreateWithAttributedString && p_CTLineGetTypographicBounds) {
        dock_CTLineRef line = dock_create_ct_line(utf8, font, 255, 255, 255, 255, 0.0);
        if (line) {
            double w = p_CTLineGetTypographicBounds(line, NULL, NULL, NULL);
            CFRelease(line);
            return w;
        }
    }
    return (double)strlen(utf8) * 6.5;
}

/* Draws crisp CoreText string vertically centered in [box_y, box_y + box_h],
 * aligned left (align=0), center (align=1), or right (align=2) inside [box_x, box_x + box_w]. */
void dock_draw_ct_text(uint8_t *base, size_t bpr, int W, int H, const char *utf8,
                       dock_CTFontRef font, int box_x, int box_y, int box_w, int box_h, int align,
                       double max_width, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!utf8 || !utf8[0])
        return;
    dock_CTLineRef line = dock_create_ct_line(utf8, font, r, g, b, a, max_width);
    if (!line) {
        int tw = (int)strlen(utf8) * 6;
        int tx = (align == 1)   ? box_x + (box_w - tw) / 2
                 : (align == 2) ? box_x + box_w - tw
                                : box_x;
        draw_text_fallback(base, bpr, W, H, tx, box_y + (box_h - 7) / 2, utf8, 1, r, g, b);
        return;
    }

    CGFloat asc = 9.0, desc = 3.0, lead = 0.0;
    double line_w = p_CTLineGetTypographicBounds
                        ? p_CTLineGetTypographicBounds(line, &asc, &desc, &lead)
                        : (double)strlen(utf8) * 6.5;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = cs ? CGBitmapContextCreate(base, (size_t)W, (size_t)H, 8, bpr, cs,
                                                  (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst |
                                                                 kCGBitmapByteOrder32Little))
                          : NULL;
    if (cs)
        CGColorSpaceRelease(cs);

    if (ctx) {
        double tx = (double)box_x;
        if (align == 1)
            tx = (double)box_x + ((double)box_w - line_w) * 0.5;
        else if (align == 2)
            tx = (double)box_x + (double)box_w - line_w;
        if (tx < (double)box_x)
            tx = (double)box_x;
        /* Exact optical vertical centering in Quartz (bottom-left origin) coordinates.
         * Translate the CTM and keep text position at (0,0) because CTLineDraw adds
         * CGContextGetTextPosition to glyph positions before CGContextShowGlyphsAtPositions
         * applies the text matrix, which would otherwise double-translate (tx, cg_y). */
        double box_bottom_cg = (double)H - (double)(box_y + box_h);
        double cap_h = (p_CTFontGetCapHeight && font) ? (double)p_CTFontGetCapHeight(font) : 0.0;
        double cg_y = (cap_h > 0.5)
                          ? (box_bottom_cg + ((double)box_h - cap_h) * 0.5)
                          : (box_bottom_cg + ((double)box_h - ((double)asc + (double)desc)) * 0.5 +
                             (double)desc);
        CGContextTranslateCTM(ctx, (CGFloat)round(tx), (CGFloat)round(cg_y));
        CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
        CGContextSetTextPosition(ctx, 0.0, 0.0);
        p_CTLineDraw(line, ctx);
        CGContextRelease(ctx);
    }
    CFRelease(line);
}

/* ---- CoreUI Vector System Symbol Cache ---- */

static dock_sym_entry_t *dock_load_symbol_locked(const char *sym_name, int pt_size, uint8_t r,
                                                 uint8_t g, uint8_t b, uint8_t a) {
    dock_init_coreui_once();
    if (!sym_name || !sym_name[0] || !p_CUISystemSymbolExists || !p_CUICopyTintedSystemSymbolImage)
        return NULL;

    char key[96];
    snprintf(key, sizeof(key), "%s|%d|%02x%02x%02x%02x", sym_name, pt_size, r, g, b, a);
    int empty = -1;
    for (int i = 0; i < DOCK_SYM_CACHE_SZ; i++) {
        if (g_sym_cache[i].used && strcmp(g_sym_cache[i].key, key) == 0)
            return &g_sym_cache[i];
        if (!g_sym_cache[i].used && empty < 0)
            empty = i;
    }

    CFStringRef cfName =
        CFStringCreateWithCString(kCFAllocatorDefault, sym_name, kCFStringEncodingUTF8);
    if (!cfName)
        return NULL;
    bool exists = p_CUISystemSymbolExists(cfName);
    if (!exists) {
        CFRelease(cfName);
        return NULL;
    }

    double sc =
        (g_backing_scale >= 1.5) ? 2.0 : 2.0; /* always rasterize at 2x for crisp downsampling */
    CGImageRef img =
        p_CUICopyTintedSystemSymbolImage(cfName, (double)pt_size, sc, (double)r / 255.0,
                                         (double)g / 255.0, (double)b / 255.0, (double)a / 255.0);
    CFRelease(cfName);
    if (!img)
        return NULL;

    int dim = (int)CGImageGetWidth(img);
    if (dim <= 0)
        dim = pt_size * 2;
    uint32_t *pix = (uint32_t *)calloc((size_t)dim * (size_t)dim, sizeof(uint32_t));
    if (!pix) {
        CGImageRelease(img);
        return NULL;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        cs ? CGBitmapContextCreate(
                 pix, (size_t)dim, (size_t)dim, 8, (size_t)dim * 4, cs,
                 (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little))
           : NULL;
    if (cs)
        CGColorSpaceRelease(cs);
    if (!ctx) {
        free(pix);
        CGImageRelease(img);
        return NULL;
    }
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)dim, (CGFloat)dim), img);
    CGContextRelease(ctx);
    CGImageRelease(img);

    int slot = (empty >= 0) ? empty : (DOCK_SYM_CACHE_SZ - 1);
    if (g_sym_cache[slot].used && g_sym_cache[slot].pixels)
        free(g_sym_cache[slot].pixels);
    g_sym_cache[slot].used = 1;
    strncpy(g_sym_cache[slot].key, key, sizeof(g_sym_cache[slot].key) - 1);
    g_sym_cache[slot].key[sizeof(g_sym_cache[slot].key) - 1] = '\0';
    g_sym_cache[slot].dim = dim;
    g_sym_cache[slot].pixels = pix;
    return &g_sym_cache[slot];
}

/* ---- Harmony Theme & Appearance Sync (SkyLight + org.edenos.harmony.themeChanged) ---- */

void dock_get_accent_rgb(uint8_t *out_r, uint8_t *out_g, uint8_t *out_b) {
    double r = 0.059, g = 0.463, b = 0.431, a = 1.0;
    dock_init_coreui_once();
    if (p_CUIHarmonyThemeGetAccentColor) {
        CUIHarmonyAppearance app =
            g_dark_mode ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
        (void)p_CUIHarmonyThemeGetAccentColor((CUIHarmonyAccent)g_harmony_accent, app, true, &r, &g,
                                              &b, &a);
    }
    if (out_r)
        *out_r = (uint8_t)(r * 255.0 + 0.5);
    if (out_g)
        *out_g = (uint8_t)(g * 255.0 + 0.5);
    if (out_b)
        *out_b = (uint8_t)(b * 255.0 + 0.5);
}

int dock_query_sls_dark_mode(void) {
    if (g_carender == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_comp_stats_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_COMP_STATS;
    int dark = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 1500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_comp_stats_rep_t rep;
            unsigned char raw[256];
        } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     1500, MACH_PORT_NULL) == KERN_SUCCESS &&
            rbuf.rep.status == 0) {
            dark = rbuf.rep.dark_mode ? 1 : 0;
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    return dark;
}

int dock_read_global_plist_dark_mode(void) {
    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    char path[512];
    snprintf(path, sizeof(path), "%s/Library/Preferences/.GlobalPreferences.plist", home);

    struct stat st;
    static int s_cached = -1;
    static time_t s_mtime = 0;
    static off_t s_size = -1;
    if (stat(path, &st) != 0) {
        s_cached = 0;
        s_mtime = 0;
        s_size = -1;
        return 0;
    }
    if (s_cached >= 0 && st.st_mtime == s_mtime && st.st_size == s_size)
        return s_cached;

    int dark = 0;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSDictionary *dict =
        [NSDictionary dictionaryWithContentsOfFile:[NSString stringWithUTF8String:path]];
    id style = [dict objectForKey:@"AppleInterfaceStyle"];
    if ([style isKindOfClass:[NSString class]] &&
        [(NSString *)style caseInsensitiveCompare:@"Dark"] == NSOrderedSame) {
        dark = 1;
    }
    [pool release];
    s_cached = dark;
    s_mtime = st.st_mtime;
    s_size = st.st_size;
    return dark;
}

int dock_sync_harmony_state(int *out_dark, uint32_t *out_family, uint32_t *out_accent,
                            uint32_t *out_blur) {
    int sls_dark = dock_query_sls_dark_mode();
    int plist_dark = dock_read_global_plist_dark_mode();
    int dark = ((sls_dark > 0) || (plist_dark > 0)) ? 1 : 0;
    uint32_t fam = g_harmony_family;
    uint32_t acc = g_harmony_accent;
    uint32_t blur = g_harmony_blur;
    if (g_cid != 0) {
        SLHarmonyPreferences hp;
        memset(&hp, 0, sizeof(hp));
        if (SLSGetHarmonyPreferences(g_cid, &hp) == kSLSErrorSuccess) {
            fam = hp.theme_family;
            acc = hp.accent_color;
            blur = hp.enable_backdrop_blur ? 1u : 0u;
        }
    }
    int changed = (dark != g_dark_mode || fam != g_harmony_family || acc != g_harmony_accent ||
                   blur != g_harmony_blur);
    if (out_dark)
        *out_dark = dark;
    if (out_family)
        *out_family = fam;
    if (out_accent)
        *out_accent = acc;
    if (out_blur)
        *out_blur = blur;
    return changed;
}

void dock_theme_changed_cb(CFNotificationCenterRef center, void *observer, CFNotificationName name,
                           const void *object, CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)name;
    (void)object;
    (void)userInfo;
    dock_signal_event(DOCK_DIRTY_THEME);
}

/* ---- High-Res App Icons via LaunchServices (LSCopyIconForBundleURLWithInfo) ---- */

static dock_icon_entry_t *dock_load_icon_cache_locked(const char *app_path) {
    if (!app_path || app_path[0] == '\0')
        return NULL;
    g_icon_clock++;
    int empty_slot = -1;
    int lru_slot = 0;
    uint64_t lru_clock = UINT64_MAX;
    for (int i = 0; i < DOCK_ICON_CACHE_SZ; i++) {
        if (g_icon_cache[i].used && strcmp(g_icon_cache[i].path, app_path) == 0) {
            g_icon_cache[i].last_use = g_icon_clock;
            return &g_icon_cache[i];
        }
        if (!g_icon_cache[i].used && empty_slot < 0)
            empty_slot = i;
        if (g_icon_cache[i].used && g_icon_cache[i].last_use < lru_clock) {
            lru_clock = g_icon_cache[i].last_use;
            lru_slot = i;
        }
    }

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app_path, (CFIndex)strlen(app_path), true);
    if (!url)
        return NULL;

    LSIconResolveInfo info;
    memset(&info, 0, sizeof(info));
    CGImageRef cgImg = (CGImageRef)LSCopyIconForBundleURLWithInfo(url, 64.0, 2.0, &info);
    CFRelease(url);
    if (!cgImg)
        return NULL;

    int slot = (empty_slot >= 0) ? empty_slot : lru_slot;
    dock_icon_entry_t *e = &g_icon_cache[slot];
    memset(e, 0, sizeof(*e));

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        cs ? CGBitmapContextCreate(
                 e->pixels, DOCK_ICON_TEX_DIM, DOCK_ICON_TEX_DIM, 8, DOCK_ICON_TEX_DIM * 4, cs,
                 (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little))
           : NULL;
    if (cs)
        CGColorSpaceRelease(cs);
    if (!ctx) {
        CGImageRelease(cgImg);
        return NULL;
    }

    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(
        ctx, CGRectMake(0, 0, (CGFloat)DOCK_ICON_TEX_DIM, (CGFloat)DOCK_ICON_TEX_DIM), cgImg);
    CGContextRelease(ctx);
    CGImageRelease(cgImg);

    /* Verify rendered icon has non-empty alpha */
    int non_empty = 0;
    for (int i = 0; i < DOCK_ICON_TEX_DIM * DOCK_ICON_TEX_DIM; i++) {
        if ((e->pixels[i] >> 24) & 0xFFu) {
            non_empty = 1;
            break;
        }
    }
    if (!non_empty)
        return NULL;

    e->used = 1;
    strncpy(e->path, app_path, sizeof(e->path) - 1);
    e->source_kind = (int)info.sourceKind;
    e->last_use = g_icon_clock;
    return e;
}

dock_icon_entry_t *dock_load_icon_locked(const char *app_path) {
    pthread_mutex_lock(&g_icon_cache_lock);
    dock_icon_entry_t *e = dock_load_icon_cache_locked(app_path);
    pthread_mutex_unlock(&g_icon_cache_lock);
    return e;
}

static void dock_blit_premul_scaled(uint8_t *base, size_t bpr, int W, int H, const uint32_t *src,
                                    int sw, int sh, int dx0, int dy0, int dw, int dh) {
    if (!src || dw <= 0 || dh <= 0)
        return;
    for (int y = 0; y < dh; y++) {
        float fy = ((float)y + 0.5f) * (float)sh / (float)dh - 0.5f;
        int y0 = (int)floorf(fy);
        int y1 = y0 + 1;
        float wy = fy - (float)y0;
        if (y0 < 0)
            y0 = 0;
        if (y1 >= sh)
            y1 = sh - 1;
        for (int x = 0; x < dw; x++) {
            float fx = ((float)x + 0.5f) * (float)sw / (float)dw - 0.5f;
            int x0 = (int)floorf(fx);
            int x1 = x0 + 1;
            float wx = fx - (float)x0;
            if (x0 < 0)
                x0 = 0;
            if (x1 >= sw)
                x1 = sw - 1;

            uint32_t p00 = src[y0 * sw + x0];
            uint32_t p10 = src[y0 * sw + x1];
            uint32_t p01 = src[y1 * sw + x0];
            uint32_t p11 = src[y1 * sw + x1];

            float w00 = (1.0f - wx) * (1.0f - wy);
            float w10 = wx * (1.0f - wy);
            float w01 = (1.0f - wx) * wy;
            float w11 = wx * wy;

            float fa = ((p00 >> 24) & 0xFFu) * w00 + ((p10 >> 24) & 0xFFu) * w10 +
                       ((p01 >> 24) & 0xFFu) * w01 + ((p11 >> 24) & 0xFFu) * w11;
            if (fa < 0.5f)
                continue;

            float fr = ((p00 >> 16) & 0xFFu) * w00 + ((p10 >> 16) & 0xFFu) * w10 +
                       ((p01 >> 16) & 0xFFu) * w01 + ((p11 >> 16) & 0xFFu) * w11;
            float fg = ((p00 >> 8) & 0xFFu) * w00 + ((p10 >> 8) & 0xFFu) * w10 +
                       ((p01 >> 8) & 0xFFu) * w01 + ((p11 >> 8) & 0xFFu) * w11;
            float fb = (p00 & 0xFFu) * w00 + (p10 & 0xFFu) * w10 + (p01 & 0xFFu) * w01 +
                       (p11 & 0xFFu) * w11;

            uint32_t r = (uint32_t)(fr + 0.5f);
            uint32_t g = (uint32_t)(fg + 0.5f);
            uint32_t b = (uint32_t)(fb + 0.5f);
            uint32_t a = (uint32_t)(fa + 0.5f);
            if (a > 255u)
                a = 255u;
            if (r > a)
                r = a;
            if (g > a)
                g = a;
            if (b > a)
                b = a;
            blend_premul_px(base, bpr, W, H, dx0 + x, dy0 + y, r, g, b, a);
        }
    }
}

/* ---- SkyLightServer IPC helpers ---- */

IOSurfaceRef dock_create_surface(int w, int h) {
    int bpe = 4, bpr = w * bpe, pf = (int)0x42475241;
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nW = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef nH = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef nBPE = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
    CFNumberRef nPF = CFNumberCreate(NULL, kCFNumberIntType, &pf);
    CFDictionarySetValue(props, kIOSurfaceWidth, nW);
    CFDictionarySetValue(props, kIOSurfaceHeight, nH);
    CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
    CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
    CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(nW);
    CFRelease(nH);
    CFRelease(nBPE);
    CFRelease(nBPR);
    CFRelease(nPF);
    CFRelease(props);
    return s;
}

void dock_clear_surface(IOSurfaceRef surf) {
    if (!surf)
        return;
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS)
        return;
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    size_t h = IOSurfaceGetHeight(surf);
    memset(base, 0, bpr * h);
    IOSurfaceUnlock(surf, 0, NULL);
}

void dock_set_window_bounds(CGSWindowID wid, int x, int y, int w, int h) {
    if (wid == 0 || w <= 0 || h <= 0)
        return;
    CGRect localR = CGRectMake(0, 0, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&localR, &rgn) == kSLSErrorSuccess && rgn) {
        (void)SLSSetWindowShape(g_cid, wid, (float)x, (float)y, rgn);
        SLSReleaseRegion(rgn);
    }
}

int dock_sls_set_surface(uint32_t wid, IOSurfaceRef surf) {
    mach_port_t sport = IOSurfaceCreateMachPort(surf);
    if (sport == MACH_PORT_NULL)
        return -1;
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), sport);
        return -1;
    }
    ca_msg_win_set_surface_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                           MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_SURFACE;
    req.body.msgh_descriptor_count = 1;
    req.surface_port.name = sport;
    req.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.wid = wid;
    int rc = -1;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        if (mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                     2500, MACH_PORT_NULL) == KERN_SUCCESS)
            rc = rbuf.rep.status;
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), sport);
    return rc;
}

void dock_sls_set_attrs(uint32_t wid, uint32_t mask, int32_t level, uint32_t opaque) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_set_attrs_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_SET_ATTRS;
    req.wid = wid;
    req.mask = mask;
    req.level = level;
    req.opaque = opaque;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                       2500, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

void dock_sls_flush(uint32_t wid, int w, int h) {
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return;
    ca_msg_win_flush_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = g_carender;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_FLUSH;
    req.wid = wid;
    req.dirty_w = w;
    req.dirty_h = h;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL,
                 2500, MACH_PORT_NULL) == KERN_SUCCESS) {
        union {
            ca_msg_win_rep_t rep;
            unsigned char raw[128];
        } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply,
                       2500, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

/* ---- High-Craft macOS Rounded-Squircle & CoreUI Vector Icon Rendering ---- */

squircle_style_t dock_style_for_app(const char *name, const char *bundle_id,
                                    dock_tile_kind_t kind) {
    squircle_style_t st;
    if (kind == DOCK_TILE_STACK_APPS) {
        st = (squircle_style_t){72, 166, 255, 14, 102, 232, 255, 255, 255, "square.grid.2x2", 0};
        return st;
    }
    if (kind == DOCK_TILE_STACK_DOWNLOADS) {
        st = (squircle_style_t){66, 206, 238, 12, 128, 214, 255, 255, 255, "arrow.down.circle.fill",
                                0};
        return st;
    }
    if (kind == DOCK_TILE_MINIMIZED && (!bundle_id || !bundle_id[0]) &&
        (!name || !name[0] || strcmp(name, "Window") == 0)) {
        st = (squircle_style_t){126, 138, 158, 72, 82, 100, 255, 255, 255, "display", 0};
        return st;
    }

    const char *n = name ? name : "";
    const char *b = bundle_id ? bundle_id : "";

    if (strcasestr(n, "Atlas") || strcasestr(n, "Filer") || strcasestr(b, "finder")) {
        st = (squircle_style_t){28, 152, 142, 15, 118, 110, 255, 255, 255, "folder.fill", 0};
        return st;
    }
    if (strcasestr(n, "Terminal") || strcasestr(n, "Alacritty") || strcasestr(b, "terminal")) {
        st = (squircle_style_t){54, 60, 74, 22, 25, 32, 238, 242, 248, "terminal", 0};
        return st;
    }
    if (strcasestr(n, "Settings") || strcasestr(n, "Preferences") || strcasestr(b, "preferences")) {
        st = (squircle_style_t){214, 220, 228, 142, 150, 164, 40, 46, 56, "gearshape.fill", 0};
        return st;
    }
    if (strcasestr(n, "Trash")) {
        st = (squircle_style_t){176, 184, 198, 112, 120, 134, 255, 255, 255, "trash.fill", 0};
        return st;
    }
    if (strcasestr(n, "Status") || strcasestr(n, "Monitor")) {
        st = (squircle_style_t){62, 208, 134, 22, 148, 86, 255, 255, 255, "slider.horizontal.3", 0};
        return st;
    }
    if (strcasestr(n, "Storyboard") || strcasestr(n, "Design")) {
        st = (squircle_style_t){166, 114, 252, 98, 56, 212, 255, 255, 255, "paintbrush", 0};
        return st;
    }

    /* Authentic modern macOS generic application fallback icon:
     * neutral frosted-silver-to-cool-slate metallic squircle + crisp vector app window glyph.
     * Adapts cleanly to both Light and Dark Mode (never a flat box or red-star tile). */
    if (g_dark_mode) {
        st = (squircle_style_t){126, 136, 154, 64, 72, 86, 246, 250, 255, "app.badge", 1};
    } else {
        st = (squircle_style_t){244, 248, 253, 192, 201, 218, 38, 48, 66, "app.badge", 1};
    }
    return st;
}

/* Smooth continuous squircle SDF (n = 4.6) with vertical gradient,
 * inner top specular highlight, subtle outer rim, drop shadow, and CoreUI symbol. */
void dock_draw_squircle_icon_locked(uint8_t *base, size_t bpr, int W, int H, int tx, int ty, int sz,
                                    int pressed, const squircle_style_t *st) {
    if (sz < 8 || !st)
        return;
    float half = (float)sz * 0.5f;
    float cx = (float)tx + half;
    float cy = (float)ty + half;
    float p_exp = 4.6f;
    float inv_p = 1.0f / p_exp;

    /* 1. Soft diffused drop shadow below squircle */
    int pad = 5;
    for (int y = ty - 1; y < ty + sz + pad; y++) {
        float ny = fabsf(((float)y + 0.5f - (cy + 2.5f)) / (half + 1.5f));
        if (ny > 1.25f)
            continue;
        float nyp = powf(ny, p_exp);
        for (int x = tx - 3; x < tx + sz + 3; x++) {
            float nx = fabsf(((float)x + 0.5f - cx) / (half + 1.0f));
            if (nx > 1.25f)
                continue;
            float r = powf(powf(nx, p_exp) + nyp, inv_p);
            if (r >= 1.16f)
                continue;
            float alpha_f = (r <= 0.88f) ? 1.0f : (1.16f - r) / 0.28f;
            alpha_f = alpha_f * alpha_f;
            uint8_t sa = (uint8_t)(alpha_f * (g_dark_mode ? 88.0f : 56.0f));
            put_px(base, bpr, W, H, x, y, 6, 10, 20, sa);
        }
    }

    /* 2. Squircle body with vertical gradient + inner top specular + crisp rim */
    for (int y = ty - 1; y <= ty + sz; y++) {
        float fy = ((float)y + 0.5f - (float)ty) / (float)sz; /* 0..1 top->bottom */
        float dy = ((float)y + 0.5f - cy) / (half - 0.5f);
        float ady = fabsf(dy);
        if (ady > 1.15f)
            continue;
        float adyp = powf(ady, p_exp);
        float t = fy;
        if (t < 0.0f)
            t = 0.0f;
        if (t > 1.0f)
            t = 1.0f;

        float br = (float)st->top_r + ((float)st->bot_r - (float)st->top_r) * t;
        float bg = (float)st->top_g + ((float)st->bot_g - (float)st->top_g) * t;
        float bb = (float)st->top_b + ((float)st->bot_b - (float)st->top_b) * t;

        for (int x = tx - 1; x <= tx + sz; x++) {
            float dx = ((float)x + 0.5f - cx) / (half - 0.5f);
            float adx = fabsf(dx);
            if (adx > 1.15f)
                continue;
            float r = powf(powf(adx, p_exp) + adyp, inv_p);
            float dist_px = (r - 1.0f) * (half - 0.5f);
            if (dist_px > 0.75f)
                continue;

            float cov = 1.0f;
            if (dist_px > -0.75f) {
                cov = (0.75f - dist_px) / 1.5f;
                if (cov < 0.0f)
                    cov = 0.0f;
                if (cov > 1.0f)
                    cov = 1.0f;
            }

            float rr = br, gg = bg, bb2 = bb;
            /* Soft top glass sheen */
            if (t < 0.48f) {
                float sheen = (1.0f - t / 0.48f) * 0.14f;
                rr = rr + (255.0f - rr) * sheen;
                gg = gg + (255.0f - gg) * sheen;
                bb2 = bb2 + (255.0f - bb2) * sheen;
            }
            /* Crisp 1px inner rim: bright top specular, subtle dark bottom bevel */
            if (dist_px > -1.5f && dist_px <= 0.1f) {
                if (dy < 0.0f) {
                    float rim_k = st->is_generic_app ? (g_dark_mode ? 0.44f : 0.65f) : 0.32f;
                    float rim = (-dy) * rim_k;
                    rr = rr + (255.0f - rr) * rim;
                    gg = gg + (255.0f - gg) * rim;
                    bb2 = bb2 + (255.0f - bb2) * rim;
                } else {
                    float shade_k = st->is_generic_app ? 0.24f : 0.18f;
                    float shade = dy * shade_k;
                    rr *= (1.0f - shade);
                    gg *= (1.0f - shade);
                    bb2 *= (1.0f - shade);
                }
            }
            /* Subtle 1px outer hairline border on metallic generic app icon for crisp glass edge */
            if (st->is_generic_app && dist_px > -0.65f && dist_px <= 0.35f) {
                if (g_dark_mode) {
                    rr = rr + (255.0f - rr) * 0.22f;
                    gg = gg + (255.0f - gg) * 0.22f;
                    bb2 = bb2 + (255.0f - bb2) * 0.22f;
                } else {
                    rr *= 0.84f;
                    gg *= 0.84f;
                    bb2 *= 0.84f;
                }
            }
            if (pressed) {
                rr *= 0.80f;
                gg *= 0.80f;
                bb2 *= 0.80f;
            }
            put_px(base, bpr, W, H, x, y, (uint8_t)fminf(255.0f, rr + 0.5f),
                   (uint8_t)fminf(255.0f, gg + 0.5f), (uint8_t)fminf(255.0f, bb2 + 0.5f),
                   (uint8_t)(cov * 255.0f + 0.5f));
        }
    }

    /* 3. Centered CoreUI Vector Symbol with crisp metallic emboss / drop shadow */
    int sym_draw = (int)llroundf((float)sz * (st->is_generic_app ? 0.58f : 0.52f));
    if (sym_draw < 18)
        sym_draw = 18;
    int sx = tx + (sz - sym_draw) / 2;
    int sy = ty + (sz - sym_draw) / 2;

    /* For generic macOS app fallback icon, render a dimensional frosted miniature window
     * backdrop + titlebar + subtle drafting lines aligned inside the app-window-mac glyph. */
    if (st->is_generic_app) {
        int wx = sx + (int)llroundf((float)sym_draw * (2.5f / 24.0f));
        int wy = sy + (int)llroundf((float)sym_draw * (4.5f / 24.0f));
        int ww = (int)llroundf((float)sym_draw * (19.0f / 24.0f));
        int wh = (int)llroundf((float)sym_draw * (15.0f / 24.0f));
        int wr = (sym_draw >= 32) ? 3 : 2;
        int tbh = (int)llroundf((float)wh * 0.30f);
        if (tbh < 4)
            tbh = 4;

        /* Soft drop shadow under inner window card */
        fill_rrect(base, bpr, W, H, wx, wy + 2, ww, wh, wr, 0, 0, 0, g_dark_mode ? 88 : 34);
        /* Frosted inner window body */
        fill_rrect(base, bpr, W, H, wx, wy, ww, wh, wr, g_dark_mode ? 38 : 255,
                   g_dark_mode ? 44 : 255, g_dark_mode ? 56 : 255, g_dark_mode ? 205 : 190);
        /* Subtle miniature titlebar strip */
        fill_rrect(base, bpr, W, H, wx, wy, ww, tbh, wr, g_dark_mode ? 78 : 214,
                   g_dark_mode ? 88 : 222, g_dark_mode ? 106 : 236, g_dark_mode ? 215 : 205);
        /* Titlebar bottom hairline */
        fill_rrect(base, bpr, W, H, wx + 1, wy + tbh, ww - 2, 1, 0, g_dark_mode ? 255 : 42,
                   g_dark_mode ? 255 : 52, g_dark_mode ? 255 : 70, g_dark_mode ? 42 : 48);
        /* Subtle cool-blue drafting content bars inside window body */
        int lx = wx + (int)llroundf((float)ww * 0.16f);
        int lw1 = (int)llroundf((float)ww * 0.68f);
        int lw2 = (int)llroundf((float)ww * 0.46f);
        int ly1 = wy + tbh + (int)llroundf((float)(wh - tbh) * 0.30f);
        int ly2 = wy + tbh + (int)llroundf((float)(wh - tbh) * 0.62f);
        int lh = (sym_draw >= 36) ? 2 : 1;
        fill_rrect(base, bpr, W, H, lx, ly1, lw1, lh, 1, g_dark_mode ? 116 : 52,
                   g_dark_mode ? 178 : 114, g_dark_mode ? 255 : 210, g_dark_mode ? 150 : 125);
        fill_rrect(base, bpr, W, H, lx, ly2, lw2, lh, 1, g_dark_mode ? 186 : 92,
                   g_dark_mode ? 196 : 104, g_dark_mode ? 214 : 124, g_dark_mode ? 120 : 105);
    }

    const char *sym_name = st->symbol ? st->symbol : "app.badge";
    pthread_mutex_lock(&g_icon_cache_lock);
    dock_sym_entry_t *sym =
        dock_load_symbol_locked(sym_name, 32, st->sym_r, st->sym_g, st->sym_b, 250);
    if (!sym && strcmp(sym_name, "app.badge") != 0)
        sym = dock_load_symbol_locked("app.badge", 32, st->sym_r, st->sym_g, st->sym_b, 250);

    if (sym && sym->pixels) {
        uint8_t sh_r = (st->is_generic_app && !g_dark_mode) ? 255 : 0;
        uint8_t sh_g = (st->is_generic_app && !g_dark_mode) ? 255 : 0;
        uint8_t sh_b = (st->is_generic_app && !g_dark_mode) ? 255 : 0;
        uint8_t sh_a = (st->is_generic_app && !g_dark_mode) ? 140 : 64;
        dock_sym_entry_t *shd = dock_load_symbol_locked(sym_name, 32, sh_r, sh_g, sh_b, sh_a);
        if (!shd && strcmp(sym_name, "app.badge") != 0)
            shd = dock_load_symbol_locked("app.badge", 32, sh_r, sh_g, sh_b, sh_a);
        if (shd && shd->pixels) {
            dock_blit_premul_scaled(base, bpr, W, H, shd->pixels, shd->dim, shd->dim, sx, sy + 1,
                                    sym_draw, sym_draw);
        }
        dock_blit_premul_scaled(base, bpr, W, H, sym->pixels, sym->dim, sym->dim, sx, sy, sym_draw,
                                sym_draw);
    }
    pthread_mutex_unlock(&g_icon_cache_lock);
}

typedef struct dock_harmony_icon_entry {
    int used;
    char app_id[32];
    uint32_t family;
    int dim;
    uint32_t *pixels; /* premultiplied BGRA */
} dock_harmony_icon_entry_t;

static dock_harmony_icon_entry_t g_harmony_icons[16];

const char *dock_harmony_icon_id(const char *name, const char *bundle_id) {
    const char *n = name ? name : "";
    const char *b = bundle_id ? bundle_id : "";
    if (strcasestr(n, "Atlas") || strcasestr(n, "Filer") || strcasestr(b, "finder"))
        return "atlas";
    if (strcasestr(n, "Settings") || strcasestr(n, "Preferences") || strcasestr(b, "preferences"))
        return "settings";
    if (strcasestr(n, "Alacritty") || strcasestr(n, "Terminal") || strcasestr(n, "Console") ||
        strcasestr(b, "terminal"))
        return "console";
    if (strcasestr(n, "Beacon") || strcasestr(n, "Browser"))
        return "beacon";
    if (strcasestr(n, "Pulse") || strcasestr(n, "Monitor") || strcasestr(n, "Activity"))
        return "pulse";
    if (strcasestr(n, "Disk"))
        return "disk-utility";
    if (strcasestr(n, "Installer"))
        return "installer";
    return NULL;
}

static dock_harmony_icon_entry_t *dock_load_harmony_icon_locked(const char *app_id,
                                                                uint32_t family) {
    if (!app_id || !app_id[0])
        return NULL;
    int empty = -1;
    for (int i = 0; i < 16; i++) {
        if (g_harmony_icons[i].used && g_harmony_icons[i].family == family &&
            strcmp(g_harmony_icons[i].app_id, app_id) == 0)
            return &g_harmony_icons[i];
        if (!g_harmony_icons[i].used && empty < 0)
            empty = i;
    }

    dock_init_coreui_once();
    if (!p_CUICopyHarmonyAppIcon)
        return NULL;
    CFStringRef cfId =
        CFStringCreateWithCString(kCFAllocatorDefault, app_id, kCFStringEncodingUTF8);
    if (!cfId)
        return NULL;
    CGImageRef img = p_CUICopyHarmonyAppIcon(cfId, (CUIHarmonyThemeFamily)family, 64.0, 2.0);
    CFRelease(cfId);
    if (!img)
        return NULL;

    int dim = DOCK_ICON_TEX_DIM;
    uint32_t *pix = (uint32_t *)calloc((size_t)dim * (size_t)dim, sizeof(uint32_t));
    if (!pix) {
        CGImageRelease(img);
        return NULL;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        CGBitmapContextCreate(pix, (size_t)dim, (size_t)dim, 8, (size_t)dim * 4, cs,
                              kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    if (ctx) {
        CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)dim, (CGFloat)dim), img);
        CGContextRelease(ctx);
    }
    if (cs)
        CGColorSpaceRelease(cs);
    CGImageRelease(img);

    int slot = (empty >= 0) ? empty : 15;
    if (g_harmony_icons[slot].used && g_harmony_icons[slot].pixels)
        free(g_harmony_icons[slot].pixels);
    g_harmony_icons[slot].used = 1;
    snprintf(g_harmony_icons[slot].app_id, sizeof(g_harmony_icons[slot].app_id), "%s", app_id);
    g_harmony_icons[slot].family = family;
    g_harmony_icons[slot].dim = dim;
    g_harmony_icons[slot].pixels = pix;
    return &g_harmony_icons[slot];
}

void dock_draw_app_icon_locked(uint8_t *base, size_t bpr, int W, int H, const char *name,
                               const char *bundle_id, const char *app_path, dock_tile_kind_t kind,
                               int tx, int ty, int sz, int pressed) {
    if (kind == DOCK_TILE_STACK_APPS || kind == DOCK_TILE_STACK_DOWNLOADS) {
        squircle_style_t st = dock_style_for_app(name, bundle_id, kind);
        dock_draw_squircle_icon_locked(base, bpr, W, H, tx, ty, sz, pressed, &st);
        return;
    }

    /* 1. EdenOS CoreUI Harmony first-party app icon (Modern vs Classic) */
    const char *hid = dock_harmony_icon_id(name, bundle_id);
    if (hid != NULL) {
        pthread_mutex_lock(&g_icon_cache_lock);
        dock_harmony_icon_entry_t *hic = dock_load_harmony_icon_locked(hid, g_harmony_family);
        if (hic && hic->pixels) {
            int rad = (g_harmony_family == CUIHarmonyThemeFamilyClassic) ? (sz / 6) : (sz / 4);
            fill_rrect(base, bpr, W, H, tx + 1, ty + 3, sz - 2, sz - 1, rad, 6, 10, 22,
                       g_dark_mode ? 84 : 52);
            dock_blit_premul_scaled(base, bpr, W, H, hic->pixels, hic->dim, hic->dim, tx, ty, sz,
                                    sz);
            pthread_mutex_unlock(&g_icon_cache_lock);
            if (pressed)
                fill_rrect(base, bpr, W, H, tx, ty, sz, sz, rad, 10, 16, 28, 72);
            return;
        }
        pthread_mutex_unlock(&g_icon_cache_lock);
    }

    /* 2. Real high-res bundle icon (Assets.car / CFBundleIconFile .icns / fallback .icns) */
    if (app_path && app_path[0]) {
        pthread_mutex_lock(&g_icon_cache_lock);
        dock_icon_entry_t *ic = dock_load_icon_cache_locked(app_path);
        if (ic != NULL && ic->source_kind >= 1 && ic->source_kind <= 3) {
            int rad = sz / 4;
            fill_rrect(base, bpr, W, H, tx + 1, ty + 3, sz - 2, sz - 1, rad, 6, 10, 22,
                       g_dark_mode ? 84 : 56);
            dock_blit_premul_scaled(base, bpr, W, H, ic->pixels, DOCK_ICON_TEX_DIM,
                                    DOCK_ICON_TEX_DIM, tx, ty, sz, sz);
            pthread_mutex_unlock(&g_icon_cache_lock);
            if (pressed)
                fill_rrect(base, bpr, W, H, tx, ty, sz, sz, rad, 10, 16, 28, 72);
            return;
        }
        pthread_mutex_unlock(&g_icon_cache_lock);
    }

    /* 3. Squircle + CoreUI vector symbol for generic apps */
    squircle_style_t st = dock_style_for_app(name, bundle_id, kind);
    dock_draw_squircle_icon_locked(base, bpr, W, H, tx, ty, sz, pressed, &st);
}

void dock_draw_tile_icon_locked(uint8_t *base, size_t bpr, int W, int H, const dock_tile_t *t,
                                int tx, int ty, int sz, int pressed) {
    dock_draw_app_icon_locked(base, bpr, W, H, t->name, t->bundle_id, t->app_path, t->kind, tx, ty,
                              sz, pressed);
}

int dock_ensure_surface_size(IOSurfaceRef *surf_ptr, int *cur_w, int *cur_h, CGSWindowID wid, int w,
                             int h) {
    if (!surf_ptr || !cur_w || !cur_h || wid == 0 || w <= 0 || h <= 0)
        return -1;
    if (*surf_ptr && *cur_w == w && *cur_h == h)
        return 0;
    IOSurfaceRef ns = dock_create_surface(w, h);
    if (!ns)
        return -1;
    dock_clear_surface(ns);
    if (dock_sls_set_surface(wid, ns) != 0) {
        CFRelease(ns);
        return -1;
    }
    if (*surf_ptr)
        CFRelease(*surf_ptr);
    *surf_ptr = ns;
    *cur_w = w;
    *cur_h = h;
    return 0;
}

int dock_ensure_popup_window(CGSWindowID *wid_ptr, IOSurfaceRef *surf_ptr, int *surf_w_ptr,
                             int *surf_h_ptr, int init_w, int init_h, int32_t level) {
    if (*wid_ptr != 0 && *surf_ptr != NULL)
        return 1;
    if (g_cid == 0)
        return 0;
    CGRect r = CGRectMake(0, 0, (CGFloat)init_w, (CGFloat)init_h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&r, &rgn) != kSLSErrorSuccess || !rgn)
        return 0;
    CGSWindowID wid = 0;
    if (SLSNewWindow(g_cid, 2, 100.0f, 100.0f, rgn, &wid) == kSLSErrorSuccess && wid != 0) {
        IOSurfaceRef s = dock_create_surface(init_w, init_h);
        if (s) {
            dock_clear_surface(s);
            if (dock_sls_set_surface(wid, s) == 0) {
                dock_sls_set_attrs(wid, CA_WIN_ATTR_LEVEL | CA_WIN_ATTR_OPAQUE, level, 0);
                SLSOrderWindow(g_cid, wid, kCGSOrderOut, 0);
                *wid_ptr = wid;
                *surf_ptr = s;
                if (surf_w_ptr)
                    *surf_w_ptr = init_w;
                if (surf_h_ptr)
                    *surf_h_ptr = init_h;
                SLSReleaseRegion(rgn);
                return 1;
            }
            CFRelease(s);
        }
    }
    SLSReleaseRegion(rgn);
    return 0;
}

/* ---- Frosted Floating Tooltip Window (g_tip_wid, SLBackdropMaterialPopover) ---- */

void dock_render(void) {
    /* Sync window bounds & surfaces with SkyLight outside g_lock first. */
    dock_sync_window_bounds();

    int order_out_ctx = 0;
    CGSWindowID ctx_wid_out = 0;
    dock_tile_t tiles_snap[DOCK_MAX_TILES];
    int tile_count = 0;
    double sc = 1.0;
    int W = 0, H = 0, dock_x = 0, dock_y = 0;
    int pill_h = 0, pill_y = 0, pad_x = 0, sep_gap = 0, tile_gap = 0;
    int dark_mode = 0, hover_idx = -1, press_idx = -1, ctx_open = 0, stack_open = 0;
    uint32_t harmony_family = 0, harmony_blur = 0;
    int bounce_active = 0, bounce_offset_y = 0;
    char bounce_name[64];
    char bounce_path[256];
    CGSWindowID pill_wid = 0, wid = 0;
    IOSurfaceRef surf = NULL;

    pthread_mutex_lock(&g_lock);
    if (g_ctx_needs_order_out) {
        order_out_ctx = 1;
        ctx_wid_out = g_ctx_wid;
        g_ctx_needs_order_out = 0;
    }
    if (!g_surf) {
        pthread_mutex_unlock(&g_lock);
        if (order_out_ctx && ctx_wid_out != 0)
            SLSOrderWindow(g_cid, ctx_wid_out, kCGSOrderOut, 0);
        return;
    }
    dock_compute_layout_locked();
    g_last_rendered_layout_hash = dock_layout_hash_locked();
    dock_write_ready_file_locked();
    dock_emit_layout_log_locked();

    sc = hm_clamp_scale(g_backing_scale);
    W = g_dock_w;
    H = g_dock_h;
    dock_x = g_dock_x;
    dock_y = g_dock_y;
    pill_h = g_pill_h_px;
    pill_y = g_pill_y_local;
    pad_x = g_pad_x_px;
    sep_gap = g_sep_gap_px;
    tile_gap = g_tile_gap_px;
    dark_mode = g_dark_mode;
    harmony_family = g_harmony_family;
    harmony_blur = g_harmony_blur;
    hover_idx = g_hover_idx;
    press_idx = g_press_idx;
    ctx_open = g_ctx_open;
    stack_open = g_stack_open;
    bounce_active = g_bounce_active;
    bounce_offset_y = g_bounce_offset_y;
    memcpy(bounce_name, g_bounce_name, sizeof(bounce_name));
    memcpy(bounce_path, g_bounce_path, sizeof(bounce_path));
    tile_count = g_tile_count;
    if (tile_count > DOCK_MAX_TILES)
        tile_count = DOCK_MAX_TILES;
    if (tile_count > 0)
        memcpy(tiles_snap, g_tiles, (size_t)tile_count * sizeof(dock_tile_t));
    pill_wid = g_pill_wid;
    wid = g_wid;
    surf = g_surf;
    pthread_mutex_unlock(&g_lock);

    if (order_out_ctx && ctx_wid_out != 0)
        SLSOrderWindow(g_cid, ctx_wid_out, kCGSOrderOut, 0);

    int is_classic = (harmony_family == CUIHarmonyThemeFamilyClassic);
    int edge_inset = hm_pt_to_px(6.0, sc);
    int pill_x = edge_inset;
    int pill_w = W - edge_inset * 2;
    if (tile_count > 0) {
        int left_edge = tiles_snap[0].local_x - tiles_snap[0].draw_size / 2 - pad_x;
        int right_edge =
            tiles_snap[tile_count - 1].local_x + tiles_snap[tile_count - 1].draw_size / 2 + pad_x;
        if (left_edge < edge_inset)
            left_edge = edge_inset;
        if (right_edge > W - edge_inset)
            right_edge = W - edge_inset;
        if (right_edge - left_edge >= hm_pt_to_px(120.0, sc)) {
            pill_x = left_edge;
            pill_w = right_edge - left_edge;
        }
    }

    /* 1. Update tight SkyLight Dock backdrop window (g_pill_wid, level 20):
     *    Harmony Modern = floating capsule (16pt radius, 6pt bottom margin)
     *    Harmony Classic = anchored bottom shelf (6pt radius, flush to screen bottom) */
    if (pill_wid != 0) {
        int abs_px = dock_x + pill_x;
        int abs_py = dock_y + pill_y;
        int need_surf = (g_pill_surf == NULL);
        if (abs_px != g_pill_x || abs_py != g_pill_y || pill_w != g_pill_w || pill_h != g_pill_h) {
            g_pill_x = abs_px;
            g_pill_y = abs_py;
            g_pill_w = pill_w;
            g_pill_h = pill_h;
            /* g_pill_surf is a 100% transparent backdrop-only surface; updating
             * window bounds via SLSSetWindowShape already marks old+new rects dirty
             * without reallocating IOSurface on every hover-magnification step. */
            dock_set_window_bounds(pill_wid, abs_px, abs_py, pill_w, pill_h);
        }
        if (need_surf) {
            (void)dock_ensure_surface_size(&g_pill_surf, &g_pill_surf_w, &g_pill_surf_h, pill_wid,
                                           pill_w, pill_h);
        }
        if (g_pill_dark_applied != dark_mode || g_pill_family_applied != (int)harmony_family ||
            g_pill_blur_applied != (int)harmony_blur) {
            g_pill_dark_applied = dark_mode;
            g_pill_family_applied = (int)harmony_family;
            g_pill_blur_applied = (int)harmony_blur;
            float corner_r = (float)((is_classic ? 6.0 : 16.0) * sc);
            float blur_r = harmony_blur ? (float)((is_classic ? 20.0 : 28.0) * sc) : 0.0f;
            (void)SLSWindowSetBackdropMaterial(g_cid, pill_wid, SLBackdropMaterialDock,
                                               dark_mode ? SLBackdropAppearanceDark
                                                         : SLBackdropAppearanceLight,
                                               blur_r, corner_r, -1.0f);
            (void)SLSSetWindowShadowAndRimParameters(
                g_cid, pill_wid, (is_classic ? 10.0 : 18.0) * sc, is_classic ? 0.24 : 0.34, 0,
                (is_classic ? 3.0 : 6.0) * sc, 1);
        }
    }

    /* 2. Draw transparent overlay (icons, Classic bevel rim, thin separators, running indicators, badges) */
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS)
        return;
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)H);
    if (!base) {
        IOSurfaceUnlock(surf, 0, NULL);
        return;
    }

    /* Harmony Classic: crisp 1pt top specular bevel rim along the anchored shelf */
    if (is_classic && pill_w > hm_pt_to_px(16.0, sc)) {
        int rim_h = hm_pt_to_px(1.0, sc);
        if (rim_h < 1)
            rim_h = 1;
        fill_rrect(base, bpr, W, H, pill_x + hm_pt_to_px(4.0, sc), pill_y,
                   pill_w - hm_pt_to_px(8.0, sc), rim_h, 0, 255, 255, 255, dark_mode ? 72 : 160);
    }

    uint8_t acc_r = 15, acc_g = 118, acc_b = 110;
    dock_get_accent_rgb(&acc_r, &acc_g, &acc_b);

    int prev_group = -1;
    int baseline_y = pill_y + pill_h - hm_pt_to_px(is_classic ? 9.0 : 11.0, sc);
    int min_ty = hm_pt_to_px(28.0, sc);
    int sep_w = hm_pt_to_px(1.0, sc);
    if (sep_w < 1)
        sep_w = 1;
    int sep_pad_y = hm_pt_to_px(12.0, sc);
    int tip_show = 0;
    const char *tip_text = NULL;
    int tip_anchor_x = 0;
    int tip_tile_top = pill_y;

    for (int i = 0; i < tile_count; i++) {
        const dock_tile_t *t = &tiles_snap[i];
        int grp = (t->kind == DOCK_TILE_PINNED) ? 0 : (t->kind == DOCK_TILE_TRANSIENT) ? 1 : 2;
        int sz = t->draw_size;
        int tx = t->local_x - sz / 2;

        /* Crisp 1pt translucent vertical separator between pinned, transient, and stacks */
        if (prev_group != -1 && grp != prev_group) {
            int sx = tx - (sep_gap + tile_gap) / 2;
            if (dark_mode)
                fill_rrect(base, bpr, W, H, sx, pill_y + sep_pad_y, sep_w, pill_h - sep_pad_y * 2,
                           0, 255, 255, 255, 64);
            else
                fill_rrect(base, bpr, W, H, sx, pill_y + sep_pad_y, sep_w, pill_h - sep_pad_y * 2,
                           0, 20, 28, 42, 56);
        }
        prev_group = grp;

        int hovered = (i == hover_idx);
        int pressed = (i == press_idx);
        int bounce_y = 0;
        if (bounce_active && ((bounce_path[0] && strcmp(t->app_path, bounce_path) == 0) ||
                              (bounce_name[0] && strcasecmp(t->name, bounce_name) == 0))) {
            bounce_y = (int)llround((double)bounce_offset_y * sc);
        }

        int hover_lift = hovered ? -hm_pt_to_px(2.0, sc) : 0;
        int press_shift = pressed ? hm_pt_to_px(2.0, sc) : 0;
        int ty = baseline_y - sz + press_shift + bounce_y + hover_lift;
        if (ty < min_ty)
            ty = min_ty;

        dock_draw_tile_icon_locked(base, bpr, W, H, t, tx, ty, sz, pressed);

        /* Running-app indicator: Harmony Modern 6x3pt accent capsule vs Classic 4x4pt dot */
        if (t->is_running && t->kind != DOCK_TILE_STACK_APPS &&
            t->kind != DOCK_TILE_STACK_DOWNLOADS) {
            int dot_y = pill_y + pill_h - hm_pt_to_px(is_classic ? 4.0 : 5.0, sc);
            if (!is_classic) {
                int cw = hm_pt_to_px(6.0, sc);
                int ch = hm_pt_to_px(3.0, sc);
                fill_rrect(base, bpr, W, H, t->local_x - cw / 2, dot_y - ch / 2, cw, ch, ch / 2,
                           acc_r, acc_g, acc_b, 245);
            } else {
                fill_circle(base, bpr, W, H, t->local_x, dot_y, (float)(2.0 * sc), acc_r, acc_g,
                            acc_b, 245);
            }
        }

        /* Red NSDockTile notification badge pill (top-right) */
        if (t->badge[0] != '\0') {
            dock_init_coretext_once();
            double bw_f = dock_measure_text(t->badge, g_font_badge);
            int bw = (int)ceil(bw_f) + hm_pt_to_px(10.0, sc);
            int min_bw = hm_pt_to_px(17.0, sc);
            if (bw < min_bw)
                bw = min_bw;
            int bh = hm_pt_to_px(16.0, sc);
            int bx = tx + sz - bw + hm_pt_to_px(5.0, sc);
            int by = ty - hm_pt_to_px(4.0, sc);
            fill_rrect(base, bpr, W, H, bx, by + hm_pt_to_px(1.0, sc), bw, bh, bh / 2, 0, 0, 0, 56);
            fill_rrect(base, bpr, W, H, bx, by, bw, bh, bh / 2, 255, 59, 48, 255);
            dock_draw_ct_text(base, bpr, W, H, t->badge, g_font_badge, bx, by, bw, bh, 1,
                              (double)(bw - hm_pt_to_px(4.0, sc)), 255, 255, 255, 255);
        }

        if (hovered && t->name[0] != '\0' && !ctx_open && !stack_open) {
            tip_show = 1;
            tip_text = t->name;
            tip_anchor_x = t->local_x;
            tip_tile_top = ty;
        }
    }

    eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(surf), bpr * (size_t)H);
    IOSurfaceUnlock(surf, 0, NULL);
    dock_sls_flush(wid, W, H);
    dock_update_tooltip(tip_show, tip_text, tip_anchor_x, tip_tile_top);
}

/* ---- Right-Click Frosted Context Menu Rendering & Actions ---- */
