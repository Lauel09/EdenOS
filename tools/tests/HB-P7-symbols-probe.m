/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P7-symbols-probe.m -- Functional + 2x Retina Visual Showcase Probe for
 * Phase 7 P7-VF3 (CoreGlyphs.bundle + CoreUI System Symbol API).
 *
 * Usage:
 *   HB-P7-symbols-probe --check
 *   HB-P7-symbols-probe --showcase light|dark [--hold <seconds>]
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreUI/CoreUI.h>
#import <CoreUI/CoreUISymbols.h>

#ifndef HOST_MODE
#import <IOSurface/IOSurfaceRef.h>
#import "SkyLight.h"
#import "CARenderProto.h"
#endif

#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

/* ========================================================================= */
/* Functional Checks                                                         */
/* ========================================================================= */

static const char *const kRequiredSymbols[] = {
    /* Menu Bar & System Status */
    "wifi", "wifi.slash", "wifi.exclamationmark",
    "speaker.wave.3.fill", "speaker.wave.2.fill", "speaker.wave.1.fill", "speaker.slash.fill",
    "battery.100", "clock", "moon.fill", "sun.max.fill", "magnifyingglass",
    "apple.logo", "command", "bell", "bell.slash", "bluetooth",
    /* System Settings Sidebar & Panes */
    "gearshape", "gearshape.fill", "info.circle", "paintbrush", "display",
    "desktopcomputer", "network", "globe", "keyboard", "computermouse",
    "hand.point.up.left", "person.circle", "person.2", "lock", "lock.fill",
    "lock.open", "key.fill", "shield", "power", "arrow.clockwise", "zzz",
    /* Window Chrome, Navigation & Controls */
    "xmark", "xmark.circle.fill", "minus", "plus", "plus.circle",
    "checkmark", "checkmark.circle.fill", "chevron.left", "chevron.right",
    "chevron.up", "chevron.down", "arrow.left", "arrow.right", "arrow.up", "arrow.down",
    "sidebar.left", "ellipsis", "ellipsis.circle", "slider.horizontal.3",
    "square.grid.2x2", "list.bullet",
    /* Files, Dock, Finder, Installer & Apps */
    "folder", "folder.fill", "doc", "doc.text", "doc.zipper",
    "externaldrive", "opticaldiscdrive", "arrow.down.circle", "arrow.down.circle.fill",
    "tray.and.arrow.down", "trash", "trash.fill", "terminal", "hammer",
    "wrench.and.screwdriver", "safari", "app.badge", "shippingbox", "shippingbox.fill",
    "square.and.arrow.up", "square.and.arrow.down", "doc.on.doc", "scissors", "clipboard",
    /* Media & Alerts */
    "play.fill", "pause.fill", "stop.fill", "backward.fill", "forward.fill",
    "exclamationmark.triangle", "exclamationmark.triangle.fill",
    "exclamationmark.circle", "questionmark.circle",
    "star", "star.fill", "heart", "heart.fill", "eye", "eye.slash"
};

static size_t count_nonzero_alpha(CGImageRef img, uint8_t *max_r, uint8_t *max_g, uint8_t *max_b, uint8_t *max_a) {
    if (!img) return 0;
    CGDataProviderRef dp = CGImageGetDataProvider(img);
    if (!dp) return 0;
    CFDataRef data = CGDataProviderCopyData(dp);
    if (!data) return 0;
    const uint8_t *bytes = CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);
    size_t nz = 0;
    uint8_t mr = 0, mg = 0, mb = 0, ma = 0;
    for (CFIndex i = 0; i + 3 < len; i += 4) {
        uint8_t r = bytes[i + 0];
        uint8_t g = bytes[i + 1];
        uint8_t b = bytes[i + 2];
        uint8_t a = bytes[i + 3];
        if (a > 0) nz++;
        if (r > mr) mr = r;
        if (g > mg) mg = g;
        if (b > mb) mb = b;
        if (a > ma) ma = a;
    }
    CFRelease(data);
    if (max_r) *max_r = mr;
    if (max_g) *max_g = mg;
    if (max_b) *max_b = mb;
    if (max_a) *max_a = ma;
    return nz;
}

typedef struct {
    int tid;
    int fails;
} thread_ctx_t;

static void *thread_worker(void *arg) {
    thread_ctx_t *ctx = (thread_ctx_t *)arg;
    const size_t nreq = sizeof(kRequiredSymbols) / sizeof(kRequiredSymbols[0]);
    for (int iter = 0; iter < 40; iter++) {
        const char *sym = kRequiredSymbols[(ctx->tid * 17 + iter * 7) % nreq];
        CFStringRef cf = CFStringCreateWithCString(kCFAllocatorDefault, sym, kCFStringEncodingUTF8);
        double pt = (iter % 3 == 0) ? 13.0 : ((iter % 3 == 1) ? 16.0 : 24.0);
        double sc = (iter % 2 == 0) ? 2.0 : 1.0;
        CGImageRef img = CUICopySystemSymbolImage(cf, pt, sc);
        CFRelease(cf);
        if (!img) {
            ctx->fails++;
        } else {
            size_t want = (size_t)llround(pt * sc);
            if (CGImageGetWidth(img) != want || CGImageGetHeight(img) != want) {
                ctx->fails++;
            }
            CGImageRelease(img);
        }
    }
    return NULL;
}

static int run_functional_checks(void) {
    int fails = 0;
    const size_t nreq = sizeof(kRequiredSymbols) / sizeof(kRequiredSymbols[0]);

    /* 1. Catalog count & existence */
    CFArrayRef allNames = CUICopyAllSystemSymbolNames();
    CFIndex totalCount = allNames ? CFArrayGetCount(allNames) : 0;
    int missing = 0;
    for (size_t i = 0; i < nreq; i++) {
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, kRequiredSymbols[i], kCFStringEncodingUTF8);
        bool ex = CUISystemSymbolExists(s);
        CFRelease(s);
        if (!ex) {
            fprintf(stderr, "  MISSING symbol: %s\n", kRequiredSymbols[i]);
            missing++;
        }
    }
    bool bogusExists = CUISystemSymbolExists(CFSTR("nonexistent.symbol.xyz")) ||
                       CUISystemSymbolExists(CFSTR("")) ||
                       CUISystemSymbolExists(NULL);
    bool aliasOk = CUISystemSymbolExists(CFSTR("gear")) &&
                   CUISystemSymbolExists(CFSTR("person.crop.circle"));
    if (totalCount >= 80 && missing == 0 && !bogusExists && aliasOk) {
        printf("CHECK SYMBOLS_CATALOG_COUNT: PASS (total=%ld required=%zu missing=0 aliases=ok)\n",
               (long)totalCount, nreq);
    } else {
        printf("CHECK SYMBOLS_CATALOG_COUNT: FAIL (total=%ld missing=%d bogus=%d alias=%d)\n",
               (long)totalCount, missing, (int)bogusExists, (int)aliasOk);
        fails++;
    }

    /* 2. Optical dimensions & non-zero alpha coverage across all symbols */
    const double testPts[] = { 13.0, 16.0, 24.0 };
    const double testScales[] = { 1.0, 2.0 };
    int dimFails = 0;
    int alphaFails = 0;
    int checkedImgs = 0;

    for (CFIndex i = 0; i < totalCount; i++) {
        CFStringRef sym = (CFStringRef)CFArrayGetValueAtIndex(allNames, i);
        /* Verify all 6 size/scale combos for first 24 symbols, and 13pt@2x + 16pt@2x for every symbol */
        for (size_t pi = 0; pi < 3; pi++) {
            for (size_t si = 0; si < 2; si++) {
                if (i >= 24 && !(si == 1 && (pi == 0 || pi == 1))) continue;
                double pt = testPts[pi];
                double sc = testScales[si];
                size_t want = (size_t)llround(pt * sc);
                CGImageRef img = CUICopySystemSymbolImage(sym, pt, sc);
                checkedImgs++;
                if (!img) {
                    dimFails++;
                    continue;
                }
                size_t w = CGImageGetWidth(img);
                size_t h = CGImageGetHeight(img);
                if (w != want || h != want) {
                    dimFails++;
                }
                uint8_t mr = 0, mg = 0, mb = 0, ma = 0;
                size_t nz = count_nonzero_alpha(img, &mr, &mg, &mb, &ma);
                if (nz == 0 || ma < 64) {
                    alphaFails++;
                }
                CGImageRelease(img);
            }
        }
    }
    if (dimFails == 0 && alphaFails == 0 && checkedImgs > 0) {
        printf("CHECK SYMBOLS_OPTICAL_DIMENSIONS: PASS (checked=%d exact_dims=ok alpha_ok=100%%)\n",
               checkedImgs);
    } else {
        printf("CHECK SYMBOLS_OPTICAL_DIMENSIONS: FAIL (checked=%d dim_fails=%d alpha_fails=%d)\n",
               checkedImgs, dimFails, alphaFails);
        fails++;
    }

    /* 3. Light / Dark / Accent tinting accuracy */
    struct {
        const char *label;
        double r, g, b, a;
    } tints[] = {
        { "LightLabel",  29.0/255.0,  29.0/255.0,  31.0/255.0, 1.0 },
        { "DarkLabel",  245.0/255.0, 245.0/255.0, 247.0/255.0, 1.0 },
        { "AccentBlue",  10.0/255.0, 132.0/255.0, 255.0/255.0, 1.0 },
    };
    int tintFails = 0;
    for (size_t t = 0; t < 3; t++) {
        CGImageRef img = CUICopyTintedSystemSymbolImage(CFSTR("star.fill"), 24.0, 2.0,
                                                        tints[t].r, tints[t].g, tints[t].b, tints[t].a);
        if (!img) {
            tintFails++;
            continue;
        }
        uint8_t mr = 0, mg = 0, mb = 0, ma = 0;
        size_t nz = count_nonzero_alpha(img, &mr, &mg, &mb, &ma);
        int er = (int)llround(tints[t].r * ma);
        int eg = (int)llround(tints[t].g * ma);
        int eb = (int)llround(tints[t].b * ma);
        if (nz < 50 || ma < 240 || abs((int)mr - er) > 2 || abs((int)mg - eg) > 2 || abs((int)mb - eb) > 2) {
            fprintf(stderr, "  TINT mismatch %s: got (%u,%u,%u,a=%u) want (%d,%d,%d)\n",
                    tints[t].label, mr, mg, mb, ma, er, eg, eb);
            tintFails++;
        }
        CGImageRelease(img);
    }
    if (tintFails == 0) {
        printf("CHECK SYMBOLS_TINTING_ACCURACY: PASS (Light/Dark/AccentBlue exact within +/-2)\n");
    } else {
        printf("CHECK SYMBOLS_TINTING_ACCURACY: FAIL (mismatches=%d)\n", tintFails);
        fails++;
    }

    /* 4. Objective-C CUICatalog category helper */
    CGImageRef catImg = [CUICatalog systemSymbolImageWithName:@"gearshape.fill"
                                                    pointSize:16.0
                                                  scaleFactor:2.0];
    bool catOk = (catImg != NULL && CGImageGetWidth(catImg) == 32 && CGImageGetHeight(catImg) == 32);
    if (catImg) CGImageRelease(catImg);
    if (catOk) {
        printf("CHECK SYMBOLS_CUICATALOG_OBJC: PASS (32x32 CGImageRef)\n");
    } else {
        printf("CHECK SYMBOLS_CUICATALOG_OBJC: FAIL\n");
        fails++;
    }

    /* 5. Multi-threaded LRU cache safety */
    pthread_t th[4];
    thread_ctx_t ctx[4];
    for (int i = 0; i < 4; i++) {
        ctx[i].tid = i;
        ctx[i].fails = 0;
        pthread_create(&th[i], NULL, thread_worker, &ctx[i]);
    }
    int thrFails = 0;
    for (int i = 0; i < 4; i++) {
        pthread_join(th[i], NULL);
        thrFails += ctx[i].fails;
    }
    if (thrFails == 0) {
        printf("CHECK SYMBOLS_LRU_THREAD_SAFETY: PASS (4 threads x 40 lookups)\n");
    } else {
        printf("CHECK SYMBOLS_LRU_THREAD_SAFETY: FAIL (fails=%d)\n", thrFails);
        fails++;
    }

    if (allNames) CFRelease(allNames);
    printf("=== SUMMARY: FAILS=%d %s ===\n", fails, fails == 0 ? "PASS" : "FAIL");
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

/* ========================================================================= */
/* 2x Retina Light/Dark Visual Showcase Sheet (SkyLight IOSurface Window)    */
/* ========================================================================= */

#ifndef HOST_MODE

static inline uint32_t bgra_pack(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void fill_rect(uint32_t *fb, int fbw, int fbh, int x, int y, int w, int h,
                      uint8_t r, uint8_t g, uint8_t b) {
    uint32_t px = bgra_pack(r, g, b, 255);
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w) > fbw ? fbw : (x + w);
    int y1 = (y + h) > fbh ? fbh : (y + h);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = fb + (size_t)yy * (size_t)fbw;
        for (int xx = x0; xx < x1; xx++) row[xx] = px;
    }
}

static void fill_rounded_rect(uint32_t *fb, int fbw, int fbh, int x, int y, int w, int h,
                              int radius, uint8_t r, uint8_t g, uint8_t b,
                              bool has_border, uint8_t br, uint8_t bg, uint8_t bb) {
    double rad = (double)radius;
    for (int yy = y; yy < y + h; yy++) {
        if (yy < 0 || yy >= fbh) continue;
        for (int xx = x; xx < x + w; xx++) {
            if (xx < 0 || xx >= fbw) continue;
            double dx = 0.0, dy = 0.0;
            if (xx < x + radius) dx = (x + radius) - xx;
            else if (xx >= x + w - radius) dx = xx - (x + w - radius - 1);
            if (yy < y + radius) dy = (y + radius) - yy;
            else if (yy >= y + h - radius) dy = yy - (y + h - radius - 1);
            double dist = sqrt(dx * dx + dy * dy);
            if (dist > rad + 0.5) continue;

            double cov = (dist <= rad - 0.5) ? 1.0 : (rad + 0.5 - dist);
            if (cov < 0.0) cov = 0.0;
            if (cov > 1.0) cov = 1.0;

            uint8_t cr = r, cg = g, cb = b;
            if (has_border) {
                bool on_edge = (xx == x || xx == x + w - 1 || yy == y || yy == y + h - 1 ||
                                (dist >= rad - 1.2 && dist <= rad + 0.2));
                if (on_edge) { cr = br; cg = bg; cb = bb; }
            }

            uint32_t dst = fb[(size_t)yy * (size_t)fbw + (size_t)xx];
            uint8_t dr = (dst >> 16) & 0xFF;
            uint8_t dg = (dst >> 8) & 0xFF;
            uint8_t db = dst & 0xFF;
            uint8_t or_ = (uint8_t)llround(cr * cov + dr * (1.0 - cov));
            uint8_t og_ = (uint8_t)llround(cg * cov + dg * (1.0 - cov));
            uint8_t ob_ = (uint8_t)llround(cb * cov + db * (1.0 - cov));
            fb[(size_t)yy * (size_t)fbw + (size_t)xx] = bgra_pack(or_, og_, ob_, 255);
        }
    }
}

static void blit_symbol(uint32_t *fb, int fbw, int fbh, int dx, int dy,
                        const char *symName, double pointSize, double scaleFactor,
                        uint8_t r, uint8_t g, uint8_t b, double alpha) {
    CFStringRef cf = CFStringCreateWithCString(kCFAllocatorDefault, symName, kCFStringEncodingUTF8);
    if (!cf) return;
    CGImageRef img = CUICopyTintedSystemSymbolImage(cf, pointSize, scaleFactor,
                                                    r / 255.0, g / 255.0, b / 255.0, alpha);
    CFRelease(cf);
    if (!img) return;

    int iw = (int)CGImageGetWidth(img);
    int ih = (int)CGImageGetHeight(img);
    CGDataProviderRef dp = CGImageGetDataProvider(img);
    CFDataRef data = dp ? CGDataProviderCopyData(dp) : NULL;
    if (data) {
        const uint8_t *src = CFDataGetBytePtr(data);
        for (int sy = 0; sy < ih; sy++) {
            int yy = dy + sy;
            if (yy < 0 || yy >= fbh) continue;
            for (int sx = 0; sx < iw; sx++) {
                int xx = dx + sx;
                if (xx < 0 || xx >= fbw) continue;
                const uint8_t *p = src + ((size_t)sy * (size_t)iw + (size_t)sx) * 4;
                uint8_t sa = p[3];
                if (sa == 0) continue;
                /* p[0..2] are premultiplied RGBA */
                uint32_t dst = fb[(size_t)yy * (size_t)fbw + (size_t)xx];
                uint8_t dr = (dst >> 16) & 0xFF;
                uint8_t dg = (dst >> 8) & 0xFF;
                uint8_t db = dst & 0xFF;
                double invA = (255.0 - sa) / 255.0;
                int or_ = (int)p[0] + (int)llround(dr * invA);
                int og_ = (int)p[1] + (int)llround(dg * invA);
                int ob_ = (int)p[2] + (int)llround(db * invA);
                if (or_ > 255) or_ = 255;
                if (og_ > 255) og_ = 255;
                if (ob_ > 255) ob_ = 255;
                fb[(size_t)yy * (size_t)fbw + (size_t)xx] = bgra_pack((uint8_t)or_, (uint8_t)og_, (uint8_t)ob_, 255);
            }
        }
        CFRelease(data);
    }
    CGImageRelease(img);
}

static IOSurfaceRef create_showcase_surface(int w, int h, bool dark) {
    int32_t iw = w, ih = h, bpe = 4, bpr = w * 4, pfmt = 0x42475241;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);
    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    CFDictionarySetValue(dict, kIOSurfaceIsGlobal, kCFBooleanTrue);
    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt); CFRelease(dict);
    if (!surf) return NULL;

    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint32_t *fb = (uint32_t *)IOSurfaceGetBaseAddress(surf);

        /* Palette tokens matching macOS Light / Dark semantic system colors */
        uint8_t bgR = dark ? 28  : 245, bgG = dark ? 28  : 245, bgB = dark ? 30  : 247;
        uint8_t cardR = dark ? 44 : 255, cardG = dark ? 44 : 255, cardB = dark ? 46 : 255;
        uint8_t brdR = dark ? 58 : 229, brdG = dark ? 58 : 229, brdB = dark ? 60 : 234;
        uint8_t lblR = dark ? 245 : 29,  lblG = dark ? 245 : 29,  lblB = dark ? 247 : 31;
        uint8_t secR = dark ? 174 : 110, secG = dark ? 174 : 110, secB = dark ? 178 : 115;

        fill_rect(fb, w, h, 0, 0, w, h, bgR, bgG, bgB);

        /* ---- Row 1 Card: Menu Bar & System Status (13pt & 15pt @2x -> 26px & 30px) ---- */
        fill_rounded_rect(fb, w, h, 24, 24, w - 48, 156, 14, cardR, cardG, cardB, true, brdR, brdG, brdB);
        /* Authentic menu-bar strip inside Row 1 */
        uint8_t mbR = dark ? 32 : 232, mbG = dark ? 34 : 235, mbB = dark ? 40 : 240;
        fill_rounded_rect(fb, w, h, 44, 44, w - 88, 48, 10, mbR, mbG, mbB, true, brdR, brdG, brdB);

        const char *row1Menu[] = {
            "apple.logo", "wifi", "wifi.slash", "wifi.exclamationmark",
            "speaker.wave.3.fill", "speaker.wave.2.fill", "speaker.wave.1.fill", "speaker.slash.fill",
            "battery.100", "battery.100.bolt", "clock", "moon.fill",
            "sun.max.fill", "magnifyingglass", "bell", "bluetooth"
        };
        /* 13pt @2x = 26px in top menu bar strip */
        for (int i = 0; i < 16; i++) {
            int cx = 64 + i * 58;
            blit_symbol(fb, w, h, cx, 55, row1Menu[i], 13.0, 2.0, lblR, lblG, lblB, 1.0);
        }
        /* 15pt @2x = 30px below strip in primary & secondary contrast */
        for (int i = 0; i < 16; i++) {
            int cx = 62 + i * 58;
            uint8_t cr = (i % 4 == 3) ? secR : lblR;
            uint8_t cg = (i % 4 == 3) ? secG : lblG;
            uint8_t cb = (i % 4 == 3) ? secB : lblB;
            blit_symbol(fb, w, h, cx, 118, row1Menu[i], 15.0, 2.0, cr, cg, cb, 1.0);
        }

        /* ---- Row 2 Card: System Settings Sidebar (16pt @2x -> 32px) with Accent Tinting ---- */
        fill_rounded_rect(fb, w, h, 24, 200, w - 48, 176, 14, cardR, cardG, cardB, true, brdR, brdG, brdB);

        struct {
            const char *sym;
            uint8_t r, g, b;
        } row2Badges[] = {
            { "wifi",                         10, 132, 255 }, /* Blue   #0A84FF */
            { "bluetooth",                    10, 132, 255 },
            { "network",                      10, 132, 255 },
            { "display",                      10, 132, 255 },
            { "battery.100",                  48, 209,  88 }, /* Green  #30D158 */
            { "lock.open",                    48, 209,  88 },
            { "checkmark.circle.fill",        48, 209,  88 },
            { "sun.max.fill",                255, 159,  10 }, /* Orange #FF9F0A */
            { "bell",                        255, 159,  10 },
            { "exclamationmark.triangle.fill",255, 159, 10 },
            { "heart.fill",                  255,  69,  58 }, /* Red    #FF453A */
            { "power",                       255,  69,  58 },
            { "paintbrush",                  191,  90, 242 }, /* Purple #BF5AF2 */
            { "key.fill",                    191,  90, 242 },
            { "shield.fill",                 191,  90, 242 },
            { "gearshape.fill",              142, 142, 147 }, /* System Gray */
        };
        /* Top sub-row: macOS System Settings rounded square badges with pure white 16pt@2x symbol */
        for (int i = 0; i < 16; i++) {
            int bx = 52 + i * 59;
            int by = 224;
            fill_rounded_rect(fb, w, h, bx, by, 44, 44, 10,
                              row2Badges[i].r, row2Badges[i].g, row2Badges[i].b,
                              false, 0, 0, 0);
            blit_symbol(fb, w, h, bx + 6, by + 6, row2Badges[i].sym, 16.0, 2.0, 255, 255, 255, 1.0);
        }
        /* Bottom sub-row: Direct accent-tinted 16pt@2x symbols on Light/Dark card surface */
        const char *row2Direct[] = {
            "gearshape", "info.circle", "globe", "desktopcomputer",
            "keyboard", "computermouse", "hand.point.up.left", "person.circle",
            "person.2", "lock", "lock.fill", "arrow.clockwise",
            "zzz", "bell.slash", "eye", "eye.slash"
        };
        for (int i = 0; i < 16; i++) {
            int cx = 58 + i * 59;
            uint8_t cr = row2Badges[i].r, cg = row2Badges[i].g, cb = row2Badges[i].b;
            if (i >= 12) { cr = lblR; cg = lblG; cb = lblB; }
            blit_symbol(fb, w, h, cx, 304, row2Direct[i], 16.0, 2.0, cr, cg, cb, 1.0);
        }

        /* ---- Row 3 Card: Window Chrome, Files, Dock & Media (20pt & 24pt @2x -> 40px & 48px) ---- */
        fill_rounded_rect(fb, w, h, 24, 396, w - 48, 200, 14, cardR, cardG, cardB, true, brdR, brdG, brdB);

        const char *row3Files[] = {
            "folder", "folder.fill", "doc", "doc.text", "doc.zipper",
            "externaldrive", "opticaldiscdrive", "arrow.down.circle.fill",
            "tray.and.arrow.down", "trash", "terminal", "hammer",
            "wrench.and.screwdriver", "safari", "shippingbox", "square.and.arrow.up"
        };
        /* 20pt @2x = 40px */
        for (int i = 0; i < 16; i++) {
            int cx = 54 + i * 59;
            uint8_t cr = lblR, cg = lblG, cb = lblB;
            if (i == 0 || i == 1 || i == 7 || i == 13) { cr = 10; cg = 132; cb = 255; }
            blit_symbol(fb, w, h, cx, 422, row3Files[i], 20.0, 2.0, cr, cg, cb, 1.0);
        }

        const char *row3Large[] = {
            "play.fill", "pause.fill", "stop.fill", "backward.fill", "forward.fill",
            "star", "star.fill", "heart", "heart.fill",
            "sidebar.left", "slider.horizontal.3", "square.grid.2x2", "list.bullet",
            "xmark.circle.fill"
        };
        /* 24pt @2x = 48px */
        for (int i = 0; i < 14; i++) {
            int cx = 56 + i * 68;
            uint8_t cr = lblR, cg = lblG, cb = lblB;
            if (i == 6) { cr = 255; cg = 159; cb = 10; }
            else if (i == 8 || i == 13) { cr = 255; cg = 69; cb = 58; }
            else if (i >= 9 && i <= 12) { cr = 10; cg = 132; cb = 255; }
            blit_symbol(fb, w, h, cx, 512, row3Large[i], 24.0, 2.0, cr, cg, cb, 1.0);
        }

        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

static int run_showcase(bool dark, int hold_sec) {
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        fprintf(stderr, "SYMBOLS_SHOWCASE_ERR SLSNewConnection failed\n");
        return 1;
    }

    int x = 100, y = 90, w = 1080, h = 620;
    CGRect r = CGRectMake((CGFloat)x, (CGFloat)y, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&r, &rgn) != 0 || !rgn) {
        fprintf(stderr, "SYMBOLS_SHOWCASE_ERR SLSNewRegionWithRect failed\n");
        SLSReleaseConnection(cid);
        return 1;
    }

    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        fprintf(stderr, "SYMBOLS_SHOWCASE_ERR SLSNewWindow failed\n");
        SLSReleaseRegion(rgn);
        SLSReleaseConnection(cid);
        return 1;
    }
    SLSReleaseRegion(rgn);

    IOSurfaceRef surf = create_showcase_surface(w, h, dark);
    if (!surf) {
        fprintf(stderr, "SYMBOLS_SHOWCASE_ERR IOSurfaceCreate failed\n");
        SLSReleaseWindow(cid, wid);
        SLSReleaseConnection(cid);
        return 1;
    }
    SLSSetWindowSurface(cid, wid, surf);

    const char *title = dark ? "EdenOS System Symbols - Dark Mode (2x Retina)"
                             : "EdenOS System Symbols - Light Mode (2x Retina)";
    CFStringRef cfTitle = CFStringCreateWithCString(kCFAllocatorDefault, title, kCFStringEncodingUTF8);
    if (cfTitle) {
        SLSSetWindowTitle(cid, wid, cfTitle);
        CFRelease(cfTitle);
    }
    SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);

    printf("SYMBOLS_SHOWCASE_READY mode=%s wid=%u pid=%d x=%d y=%d w=%d h=%d\n",
           dark ? "dark" : "light", (unsigned)wid, (int)getpid(), x, y, w, h);
    fflush(stdout);

    int elapsed = 0;
    while (!g_stop && (hold_sec <= 0 || elapsed < hold_sec * 20)) {
        usleep(50000);
        elapsed++;
    }

    SLSReleaseWindow(cid, wid);
    CFRelease(surf);
    SLSReleaseConnection(cid);
    return 0;
}
#endif /* !HOST_MODE */

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc >= 3 && strcmp(argv[1], "--showcase") == 0) {
#ifdef HOST_MODE
            fprintf(stderr, "--showcase is guest-only\n");
            return 2;
#else
            bool dark = (strcmp(argv[2], "dark") == 0);
            int hold = 60;
            if (argc >= 5 && strcmp(argv[3], "--hold") == 0) {
                hold = atoi(argv[4]);
            }
            return run_showcase(dark, hold);
#endif
        }
        return run_functional_checks();
    }
}
