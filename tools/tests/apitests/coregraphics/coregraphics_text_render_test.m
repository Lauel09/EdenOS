/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: EdenOS Contributors
 * Contributor email: contributors@edenos.org
 * Year: 2026
 *
 * coregraphics_text_render_test.m -- Text rendering parity against recorded
 * macOS CoreGraphics/CoreText measurements (issue #173, building on #126).
 *
 * Renders InterVariable.ttf through the public CoreGraphics/CoreText path at
 * 9.5, 10, 11, 11.5, 12, 13, 15 and 17 pt, 1x and 2x, light and dark, at
 * whole and fractional glyph positions, plus a 1/8-px x-phase sweep and a
 * fractional-baseline y sweep. Checks layout advances and per-glyph
 * positions, rasterized ink (weight), stem FWHM, edge sharpness, horizontal
 * and vertical centroids and ink bounding boxes (baseline) against host
 * macOS measurements baked in text_render_macos_ref.h.
 */
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "text_render_macos_ref.h"

/* Tolerances derived from the host reference and the remaining FreeType vs
 * CoreGraphics unhinted rasterization differences (issue #173):
 *   layout advance and per-glyph positions: 0.05 px / 0.02 px (CoreText
 *     HarfBuzz + variation rounding; observed <= 0.014 px)
 *   ink (weight): 7% for the H stem sample (observed max 6.2% at 11 pt 1x
 *     white), 6% for the mixed phrase (observed max 4.8%)
 *   FWHM (stem width): 0.25 px (observed max 0.18 px at 17 pt 2x white)
 *   edge sharpness: mean midtone coverage of the phrase within 0.08
 *     (observed max 0.054; the single-glyph H metric is too noisy)
 *   centroid x: 0.85 px main grid (observed max 0.73 px at 17 pt 2x
 *     light-on-dark; see measuring-effect note below), 0.50 px on the 13 pt
 *     phase/baseline sweeps (observed max 0.40 px)
 *   centroid y / baseline: 0.35 px (observed max 0.30 px); on the baseline
 *     sweep the H ink bbox rows must match exactly (0 px) across fy
 *
 * The max centroid-x value is a measuring effect, not a 0.73 px line shift:
 * at 17 pt 2x the 10-H advance is 25.068 px; macOS rasterizes each H at
 * floor(layout x) with identical ink while Onyx uses 1/8 px subpixel phases.
 * Ink varies <=1.8% across phases and adds ~0.40 px when ink-weighted; equal
 * glyph weights leave 0.335 px (<=0.53 px/glyph, origins <=0.001 px from
 * layout, bbox exact; <=0.095 px after normalizing each raster origin).
 *   ink bbox edges: 1 px (threshold rounding) */
#define ADV_ABS_TOL 0.05
#define LAYOUT_ABS_TOL 0.02
#define INK_REL_TOL 0.07
#define PINK_REL_TOL 0.06
#define FWHM_ABS_TOL 0.25
#define PEDGE_ABS_TOL 0.08
#define CX_MAIN_ABS_TOL 0.85
#define CX_SWEEP_ABS_TOL 0.50
#define CY_ABS_TOL 0.35
#define PCY_ABS_TOL 0.35
#define BBOX_ABS_TOL 1

static const char *kSampleH = "HHHHHHHHHH";
static const char *kSamplePhrase = "Hamburgefonstiv 0123456789";
static int g_fails = 0;

static CGFontRef load_font(const char *path) {
    CGDataProviderRef prov = CGDataProviderCreateWithFilename(path);
    if (!prov)
        return NULL;
    CGFontRef f = CGFontCreateWithDataProvider(prov);
    CGDataProviderRelease(prov);
    return f;
}

static CTFontRef make_font(CGFontRef base, double wght, double opsz, double pt) {
    CFStringRef keys[2] = {CFSTR("Weight"), CFSTR("Optical size")};
    CFNumberRef vals[2];
    vals[0] = CFNumberCreate(NULL, kCFNumberDoubleType, &wght);
    vals[1] = CFNumberCreate(NULL, kCFNumberDoubleType, &opsz);
    CFDictionaryRef vars =
        CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 2,
                           &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(vals[0]);
    CFRelease(vals[1]);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        NULL, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontVariationAttribute, vars);
    CFRelease(vars);
    CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes(attrs);
    CFRelease(attrs);
    CTFontRef bf = CTFontCreateWithGraphicsFont(base, (CGFloat)pt, NULL, NULL);
    CTFontRef out = CTFontCreateCopyWithAttributes(bf, (CGFloat)pt, NULL, desc);
    CFRelease(bf);
    CFRelease(desc);
    return out;
}

typedef struct {
    int W, H, bpr;
    uint8_t *buf;
    double adv;
    int glyphs;
    double asc, desc;
    CTLineRef line;
} RDraw;

static void rdraw_free(RDraw *d) {
    if (d->buf)
        free(d->buf);
    if (d->line)
        CFRelease(d->line);
    d->buf = NULL;
    d->line = NULL;
}

static int rdraw(CGFontRef base, double pt, int scale, int dark, double fx_dev, double fy_dev,
                 const char *text, int direct_positions, RDraw *out) {
    memset(out, 0, sizeof(*out));
    double opsz = pt < 14 ? 14.0 : (pt > 32 ? 32.0 : pt);
    CTFontRef font = make_font(base, 400.0, opsz, pt);
    if (!font)
        return 0;
    CFStringRef str = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    double fg = dark ? 1.0 : 0.0, bg = dark ? 0.0 : 1.0;
    CGFloat fgc[4] = {fg, fg, fg, 1.0};
    CGColorRef fgcol = CGColorCreate(cs, fgc);
    const void *keys[2] = {kCTFontAttributeName, kCTForegroundColorAttributeName};
    const void *vals[2] = {font, fgcol};
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, str, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    if (!line) {
        CFRelease(as);
        CFRelease(attrs);
        CGColorRelease(fgcol);
        CGColorSpaceRelease(cs);
        CFRelease(str);
        CFRelease(font);
        return 0;
    }
    CGFloat asc = 0, desc = 0, lead = 0;
    double width = (double)CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    int nglyphs = 0;
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    if (runs) {
        for (CFIndex i = 0; i < CFArrayGetCount(runs); i++) {
            CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, i);
            nglyphs += (int)CTRunGetGlyphCount(run);
        }
    }
    double margin = 12.0;
    int W = (int)ceil((ceil(width) + margin * 2 + 2) * scale);
    int H = (int)ceil((ceil(asc + desc) + margin * 2 + 4) * scale);
    size_t bpr = (size_t)W * 4;
    uint8_t *buf = (uint8_t *)calloc((size_t)H, bpr);
    CGContextRef ctx = CGBitmapContextCreate(
        buf, (size_t)W, (size_t)H, 8, bpr, cs,
        (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big));
    if (!ctx || !buf) {
        if (ctx)
            CGContextRelease(ctx);
        free(buf);
        CFRelease(line);
        CFRelease(as);
        CFRelease(attrs);
        CGColorRelease(fgcol);
        CGColorSpaceRelease(cs);
        CFRelease(str);
        CFRelease(font);
        return 0;
    }
    CGContextScaleCTM(ctx, scale, scale);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, true);
    CGContextSetAllowsFontSubpixelPositioning(ctx, true);
    CGContextSetShouldSubpixelPositionFonts(ctx, true);
    CGContextSetRGBFillColor(ctx, bg, bg, bg, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, W, H));
    CGContextSetRGBFillColor(ctx, fg, fg, fg, 1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
    int rowInt = (int)floor((margin + asc + 2.0) * scale);
    double yUser = ((double)H - ((double)rowInt + fy_dev)) / (double)scale;
    double xUser = ((double)margin * scale + fx_dev) / (double)scale;
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
    if (direct_positions) {
        /* Draw through the double-precision glyph positions API so tiny
           baseline offsets survive; CGContextSetTextPosition stores O2Float
           in Onyx and would round +/-1e-9 away before rasterization. */
        CGContextSetTextPosition(ctx, 0, 0);
        CFArrayRef runs = CTLineGetGlyphRuns(line);
        for (CFIndex ri = 0; runs && ri < CFArrayGetCount(runs); ri++) {
            CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, ri);
            CFIndex n = CTRunGetGlyphCount(run);
            CGGlyph *glyphs = (CGGlyph *)malloc((size_t)n * sizeof(CGGlyph));
            CGPoint *positions = (CGPoint *)malloc((size_t)n * sizeof(CGPoint));
            if (glyphs && positions) {
                CTRunGetGlyphs(run, CFRangeMake(0, n), glyphs);
                CTRunGetPositions(run, CFRangeMake(0, n), positions);
                for (CFIndex gi = 0; gi < n; gi++) {
                    positions[gi].x += xUser;
                    positions[gi].y += yUser;
                }
                CTFontDrawGlyphs(font, glyphs, positions, (size_t)n, ctx);
            }
            free(glyphs);
            free(positions);
        }
    } else {
        CGContextSetTextPosition(ctx, (CGFloat)xUser, (CGFloat)yUser);
        CTLineDraw(line, ctx);
    }
    CGContextRelease(ctx);
    CFRelease(as);
    CFRelease(attrs);
    CGColorRelease(fgcol);
    CGColorSpaceRelease(cs);
    CFRelease(str);
    CFRelease(font);
    out->W = W;
    out->H = H;
    out->bpr = (int)bpr;
    out->buf = buf;
    out->adv = width;
    out->glyphs = nglyphs;
    out->asc = asc;
    out->desc = desc;
    out->line = line;
    return 1;
}

typedef struct {
    double ink, edge, cx, cy;
    int bbox[4];
} RMetrics;

static void measure(const RDraw *d, int dark, RMetrics *m) {
    double ink = 0, mid = 0, cx = 0, cy = 0;
    int midn = 0, x0 = d->W, y0 = d->H, x1 = -1, y1 = -1;
    for (int y = 0; y < d->H; y++) {
        const uint8_t *row = d->buf + (size_t)y * d->bpr;
        for (int x = 0; x < d->W; x++) {
            const uint8_t *p = row + (size_t)x * 4;
            double l = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
            double c = dark ? l : (1.0 - l);
            ink += c;
            cx += c * (x + 0.5);
            cy += c * (y + 0.5);
            if (c > 0.25 && c < 0.75) {
                mid += c;
                midn++;
            }
            if (c > 0.15) {
                if (x < x0)
                    x0 = x;
                if (x > x1)
                    x1 = x;
                if (y < y0)
                    y0 = y;
                if (y > y1)
                    y1 = y;
            }
        }
    }
    m->ink = ink;
    m->edge = midn ? mid / midn : 0.0;
    m->cx = ink > 0 ? cx / ink : 0.0;
    m->cy = ink > 0 ? cy / ink : 0.0;
    m->bbox[0] = x0;
    m->bbox[1] = y0;
    m->bbox[2] = x1;
    m->bbox[3] = y1;
}

static double measure_fwhm(const RDraw *d, int dark) {
    int yMin = d->H, yMax = -1;
    for (int y = 0; y < d->H; y++) {
        const uint8_t *row = d->buf + (size_t)y * d->bpr;
        for (int x = 0; x < d->W; x++) {
            const uint8_t *p = row + (size_t)x * 4;
            double l = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
            double c = dark ? l : (1.0 - l);
            if (c > 0.15) {
                if (y < yMin)
                    yMin = y;
                if (y > yMax)
                    yMax = y;
            }
        }
    }
    double fwhm = 0.0;
    if (yMax > yMin + 4) {
        int gh = yMax - yMin + 1;
        int r1a = yMin + (int)floor(gh * 0.20), r1b = yMin + (int)floor(gh * 0.34);
        int r2a = yMin + (int)floor(gh * 0.66), r2b = yMin + (int)floor(gh * 0.80);
        double *prof = (double *)calloc((size_t)d->W, sizeof(double));
        int rows = 0;
        for (int y = yMin; y <= yMax; y++) {
            if (!((y >= r1a && y <= r1b) || (y >= r2a && y <= r2b)))
                continue;
            const uint8_t *row = d->buf + (size_t)y * d->bpr;
            for (int x = 0; x < d->W; x++) {
                const uint8_t *p = row + (size_t)x * 4;
                double l = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
                prof[x] += dark ? l : (1.0 - l);
            }
            rows++;
        }
        if (rows > 0) {
            for (int x = 0; x < d->W; x++)
                prof[x] /= rows;
            double maxV = 0;
            for (int x = 0; x < d->W; x++)
                if (prof[x] > maxV)
                    maxV = prof[x];
            double half = maxV * 0.5;
            int in = 0, stems = 0;
            double start = 0, sum = 0;
            for (int x = 0; x < d->W; x++) {
                double v = prof[x];
                if (!in && v >= half) {
                    if (x > 0) {
                        double pv = prof[x - 1];
                        start = (pv >= half) ? x : (x - 1 + (half - pv) / (v - pv));
                    } else
                        start = x;
                    in = 1;
                } else if (in && v < half) {
                    double pv = prof[x - 1];
                    double end = x - 1 + (pv - half) / (pv - v);
                    double wid = end - start;
                    if (wid > 0.15 && wid < 20.0) {
                        sum += wid;
                        stems++;
                    }
                    in = 0;
                }
            }
            if (stems > 0)
                fwhm = sum / stems;
        }
        free(prof);
    }
    return fwhm;
}

static int check_layout(CGFontRef base) {
    const double pt = 13.0;
    CTFontRef font = make_font(base, 400.0, 14.0, pt);
    CFStringRef str = CFStringCreateWithCString(NULL, kSamplePhrase, kCFStringEncodingUTF8);
    const void *keys[1] = {kCTFontAttributeName};
    const void *vals[1] = {font};
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, str, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    double max_pos_err = 0.0, max_adv_err = 0.0;
    int count = 0, fail = 0;
    if (line) {
        CFArrayRef runs = CTLineGetGlyphRuns(line);
        for (CFIndex ri = 0; runs && ri < CFArrayGetCount(runs); ri++) {
            CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, ri);
            CFIndex n = CTRunGetGlyphCount(run);
            CGGlyph glyphs[64];
            CGPoint pos[64];
            CGSize adv[64];
            if (n > 64)
                n = 64;
            CTRunGetGlyphs(run, CFRangeMake(0, n), glyphs);
            CTRunGetPositions(run, CFRangeMake(0, n), pos);
            CTRunGetAdvances(run, CFRangeMake(0, n), adv);
            for (CFIndex i = 0; i < n && count < kTRLayoutCount; i++, count++) {
                if ((int)glyphs[i] != (int)kTRLayoutGlyph[count])
                    fail++;
                double pe = fabs((double)pos[i].x - kTRLayoutX[count]);
                double ae = fabs((double)adv[i].width - kTRLayoutAdv[count]);
                if (pe > max_pos_err)
                    max_pos_err = pe;
                if (ae > max_adv_err)
                    max_adv_err = ae;
                if (pe > LAYOUT_ABS_TOL || ae > LAYOUT_ABS_TOL)
                    fail++;
            }
        }
        CFRelease(line);
    } else
        fail++;
    if (count != kTRLayoutCount)
        fail++;
    CFRelease(as);
    CFRelease(attrs);
    CFRelease(str);
    CFRelease(font);
    int ok = (fail == 0);
    if (!ok)
        g_fails++;
    printf(
        "CHECK render_layout_glyphs: %s glyphs=%d/%d max_pos_err=%.5f max_adv_err=%.5f tol=%.2f\n",
        ok ? "PASS" : "FAIL", count, kTRLayoutCount, max_pos_err, max_adv_err, LAYOUT_ABS_TOL);
    return ok;
}

int main(int argc, char **argv) {
    const char *font_path = argc > 1 ? argv[1] : "/System/Library/Fonts/InterVariable.ttf";
    CGFontRef base = load_font(font_path);
    if (!base) {
        printf("CHECK render_font: FAIL path=%s\n", font_path);
        printf("PROBE_DONE FAILS=1\n");
        return 1;
    }
    printf("TEXT_RENDER_TEST font=%s rows=%d tolerances adv=%.2f glyph=%.2f ink=%.1f%% pink=%.1f%% "
           "fwhm=%.2fpx pedge=%.2f cx=%.2f/%.2f cy=%.2f bbox=%dpx\n",
           font_path, kTRRefCount, ADV_ABS_TOL, LAYOUT_ABS_TOL, INK_REL_TOL * 100.0,
           PINK_REL_TOL * 100.0, FWHM_ABS_TOL, PEDGE_ABS_TOL, CX_MAIN_ABS_TOL, CX_SWEEP_ABS_TOL,
           CY_ABS_TOL, BBOX_ABS_TOL);
    check_layout(base);

    for (int i = 0; i < kTRRefCount; i++) {
        const TRRefRow *r = &kTRRefRows[i];
        RDraw dh, dp;
        int fail = 0;
        double ink_rel = 0, pink_rel = 0, fwhm_err = 0, pedge_err = 0;
        double cx_err = 0, cy_err = 0, pcy_err = 0, adv_err = 0, padv_err = 0;
        int bbox_err = 0, pbbox_err = 0, snap_err = 0;
        int direct_positions = strcmp(r->tag, "PS") == 0;
        if (!rdraw(base, r->pt, r->sc, r->dk, r->fx, r->fy, kSampleH, direct_positions, &dh) ||
            !rdraw(base, r->pt, r->sc, r->dk, r->fx, r->fy, kSamplePhrase, direct_positions, &dp)) {
            printf("CHECK render_%s_%.1fpt_%dx_dk%d_fx%.2f_fy%.6g: FAIL render\n", r->tag, r->pt,
                   r->sc, r->dk, r->fx, r->fy);
            g_fails++;
            continue;
        }
        RMetrics mh, mp;
        measure(&dh, r->dk, &mh);
        measure(&dp, r->dk, &mp);
        fwhm_err = measure_fwhm(&dh, r->dk) - r->fwhm;
        ink_rel = (mh.ink - r->ink) / r->ink;
        pink_rel = (mp.ink - r->pink) / r->pink;
        pedge_err = mp.edge - r->pedge;
        cx_err = mh.cx - r->cx;
        cy_err = mh.cy - r->cy;
        pcy_err = mp.cy - r->pcy;
        adv_err = dh.adv - r->adv;
        padv_err = dp.adv - r->padv;
        for (int k = 0; k < 4; k++) {
            int de = abs(mh.bbox[k] - r->bbox[k]);
            int dpe = abs(mp.bbox[k] - r->pbbox[k]);
            if (de > bbox_err)
                bbox_err = de;
            if (dpe > pbbox_err)
                pbbox_err = dpe;
        }
        int is_y = (strcmp(r->tag, "PY") == 0 || strcmp(r->tag, "PS") == 0);
        int sweep = (strcmp(r->tag, "PX") == 0 || is_y);
        if (is_y) {
            /* Baseline snap: top and bottom ink rows must match host exactly. */
            if (mh.bbox[1] != r->bbox[1] || mh.bbox[3] != r->bbox[3])
                snap_err = 1;
        }
        double cx_tol = sweep ? CX_SWEEP_ABS_TOL : CX_MAIN_ABS_TOL;
        if (fabs(ink_rel) > INK_REL_TOL)
            fail++;
        if (fabs(pink_rel) > PINK_REL_TOL)
            fail++;
        if (fabs(fwhm_err) > FWHM_ABS_TOL)
            fail++;
        if (fabs(pedge_err) > PEDGE_ABS_TOL)
            fail++;
        if (fabs(cx_err) > cx_tol)
            fail++;
        if (fabs(cy_err) > CY_ABS_TOL)
            fail++;
        if (fabs(pcy_err) > PCY_ABS_TOL)
            fail++;
        if (fabs(adv_err) > ADV_ABS_TOL)
            fail++;
        if (fabs(padv_err) > ADV_ABS_TOL)
            fail++;
        if (bbox_err > BBOX_ABS_TOL || pbbox_err > BBOX_ABS_TOL)
            fail++;
        if (snap_err)
            fail++;
        if (dp.glyphs != r->png || dh.glyphs != 10)
            fail++;
        if (fail) {
            g_fails++;
            printf("FAIL_DETAIL %s %.1fpt sc=%d dk=%d fx=%.3f fy=%.9g ink=%+.2f%% pink=%+.2f%% "
                   "fwhm=%+.3f pedge=%+.3f cx=%+.3f cy=%+.3f pcy=%+.3f adv=%+.4f padv=%+.4f "
                   "bbox_err=%d pbbox_err=%d snap_err=%d\n",
                   r->tag, r->pt, r->sc, r->dk, r->fx, r->fy, ink_rel * 100.0, pink_rel * 100.0,
                   fwhm_err, pedge_err, cx_err, cy_err, pcy_err, adv_err, padv_err, bbox_err,
                   pbbox_err, snap_err);
        }
        printf("CHECK render_%s_%.1fpt_%dx_dk%d_fx%.2f_fy%.6g: %s ink=%+.2f%% pink=%+.2f%% "
               "fwhm=%+.3f pedge=%+.3f cx=%+.3f cy=%+.3f pcy=%+.3f adv=%+.4f padv=%+.4f "
               "bbox_err=%d pbbox_err=%d snap_err=%d\n",
               r->tag, r->pt, r->sc, r->dk, r->fx, r->fy, fail ? "FAIL" : "PASS", ink_rel * 100.0,
               pink_rel * 100.0, fwhm_err, pedge_err, cx_err, cy_err, pcy_err, adv_err, padv_err,
               bbox_err, pbbox_err, snap_err);
        rdraw_free(&dh);
        rdraw_free(&dp);
    }
    CGFontRelease(base);
    printf("RENDER_SUMMARY rows=%d FAILS=%d\n", kTRRefCount, g_fails);
    printf("PROBE_DONE FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
