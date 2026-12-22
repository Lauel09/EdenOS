/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-CG-3a-color-image-gate.m -- Differential parity probe for P8-CG-3a:
 *   1. O2ColorTransformCache (Tier-0 identity, Tier-1 sRGB <-> Display P3,
 *      Tier-2 lcms2 ICC/CMYK/all-4-intents, deltaE2000 < 1.0 vs macOS host)
 *   2. O2ImageRead_CMYK8888_to_argb8u (opaque alpha + M/Y channel order)
 *   3. bicubic_largb8u_PRE (G/B channel order)
 *   4. RGBA64 16-bit-per-channel read path (no premature 8-bit truncation)
 *   5. CGImageCreateWithImageInRect bounds clamping (empty/OOB -> NULL, partial clamp)
 *   6. kCGImageAlphaFirst straight-alpha premultiplication & channel order
 *   7. CGImageCreateWithMaskingColors per-component [min, max] range masking
 *
 * Modes:
 *   --gen-ref <dir>   Generate host macOS reference outputs & ICC profiles
 *   --verify <dir>    Verify EdenOS outputs against host reference (diff-oracle)
 */
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef P8_CG_3A_TEST_INTERNALS
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2ColorTransformCache.h>
#import <Onyx2D/O2Image.h>
#endif

static int gPasses = 0;
static int gFails = 0;
static int gDiffMismatches = 0;

static void checkCond(int cond, const char *name, const char *detail) {
    if (cond) {
        gPasses++;
        printf("PASS %s (%s)\n", name, detail ? detail : "ok");
    } else {
        gFails++;
        printf("FAIL %s (%s)\n", name, detail ? detail : "failed");
    }
}

/* ---------- Exact CIEDE2000 (Sharma 2005) from sRGB 8-bit ---------- */

static double srgb8ToLinear(uint8_t c) {
    double v = (double)c / 255.0;
    if (v <= 0.04045)
        return v / 12.92;
    return pow((v + 0.055) / 1.055, 2.4);
}

static double labF(double t) {
    const double eps = 216.0 / 24389.0;
    const double kappa = 24389.0 / 27.0;
    return (t > eps) ? cbrt(t) : ((kappa * t + 16.0) / 116.0);
}

static void srgb8ToLab(uint8_t r8, uint8_t g8, uint8_t b8, double *L, double *a, double *b) {
    double r = srgb8ToLinear(r8);
    double g = srgb8ToLinear(g8);
    double bl = srgb8ToLinear(b8);
    /* sRGB D65 -> XYZ */
    double X = 0.4124564 * r + 0.3575761 * g + 0.1804375 * bl;
    double Y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * bl;
    double Z = 0.0193339 * r + 0.1191920 * g + 0.9503041 * bl;
    /* Normalize by D65 white point */
    double fx = labF(X / 0.95047);
    double fy = labF(Y / 1.00000);
    double fz = labF(Z / 1.08883);
    *L = 116.0 * fy - 16.0;
    *a = 500.0 * (fx - fy);
    *b = 200.0 * (fy - fz);
}

static double deltaE2000RGB8(uint8_t r1, uint8_t g1, uint8_t b1,
                             uint8_t r2, uint8_t g2, uint8_t b2) {
    double L1, a1, b1v, L2, a2, b2v;
    srgb8ToLab(r1, g1, b1, &L1, &a1, &b1v);
    srgb8ToLab(r2, g2, b2, &L2, &a2, &b2v);

    const double rad2deg = 180.0 / M_PI;
    const double deg2rad = M_PI / 180.0;

    double C1 = sqrt(a1 * a1 + b1v * b1v);
    double C2 = sqrt(a2 * a2 + b2v * b2v);
    double Cbar = 0.5 * (C1 + C2);
    double Cbar7 = pow(Cbar, 7.0);
    double G = 0.5 * (1.0 - sqrt(Cbar7 / (Cbar7 + pow(25.0, 7.0))));

    double a1p = (1.0 + G) * a1;
    double a2p = (1.0 + G) * a2;
    double C1p = sqrt(a1p * a1p + b1v * b1v);
    double C2p = sqrt(a2p * a2p + b2v * b2v);

    double h1p = (C1p < 1e-12) ? 0.0 : fmod(atan2(b1v, a1p) * rad2deg + 360.0, 360.0);
    double h2p = (C2p < 1e-12) ? 0.0 : fmod(atan2(b2v, a2p) * rad2deg + 360.0, 360.0);

    double dLp = L2 - L1;
    double dCp = C2p - C1p;
    double dhp = 0.0;
    if (C1p * C2p > 1e-12) {
        double diff = h2p - h1p;
        if (fabs(diff) <= 180.0)
            dhp = diff;
        else if (diff > 180.0)
            dhp = diff - 360.0;
        else
            dhp = diff + 360.0;
    }
    double dHp = 2.0 * sqrt(C1p * C2p) * sin(0.5 * dhp * deg2rad);

    double Lbarp = 0.5 * (L1 + L2);
    double Cbarp = 0.5 * (C1p + C2p);
    double hbarp = h1p + h2p;
    if (C1p * C2p > 1e-12) {
        if (fabs(h1p - h2p) <= 180.0)
            hbarp = 0.5 * (h1p + h2p);
        else if (h1p + h2p < 360.0)
            hbarp = 0.5 * (h1p + h2p + 360.0);
        else
            hbarp = 0.5 * (h1p + h2p - 360.0);
    }

    double T = 1.0 - 0.17 * cos((hbarp - 30.0) * deg2rad)
                   + 0.24 * cos((2.0 * hbarp) * deg2rad)
                   + 0.32 * cos((3.0 * hbarp + 6.0) * deg2rad)
                   - 0.20 * cos((4.0 * hbarp - 63.0) * deg2rad);
    double dTheta = 30.0 * exp(-pow((hbarp - 275.0) / 25.0, 2.0));
    double Cbarp7 = pow(Cbarp, 7.0);
    double Rc = 2.0 * sqrt(Cbarp7 / (Cbarp7 + pow(25.0, 7.0)));
    double L50 = Lbarp - 50.0;
    double Sl = 1.0 + (0.015 * L50 * L50) / sqrt(20.0 + L50 * L50);
    double Sc = 1.0 + 0.045 * Cbarp;
    double Sh = 1.0 + 0.015 * Cbarp * T;
    double Rt = -sin(2.0 * dTheta * deg2rad) * Rc;

    double tL = dLp / Sl;
    double tC = dCp / Sc;
    double tH = dHp / Sh;
    return sqrt(tL * tL + tC * tC + tH * tH + Rt * tC * tH);
}

/* ---------- File I/O helpers ---------- */

static int writeBytes(const char *dir, const char *name, const void *buf, size_t len) {
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    size_t nw = fwrite(buf, 1, len, f);
    fclose(f);
    return nw == len;
}

static uint8_t *readBytes(const char *dir, const char *name, size_t *outLen) {
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) {
        fclose(f);
        return NULL;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *outLen = (size_t)sz;
    return buf;
}

static CGContextRef createRGBAContext(size_t w, size_t h, CGColorSpaceRef cs, uint8_t **outBuf) {
    uint8_t *buf = (uint8_t *)calloc(w * h * 4, 1);
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
                                             (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big));
    *outBuf = buf;
    return ctx;
}

static void compareRGBA(const char *name, const uint8_t *got, const char *refDir,
                        const char *refFile, size_t w, size_t h, int maxChanTol,
                        double maxDeltaE, int genRef) {
    size_t len = w * h * 4;
    if (genRef) {
        int ok = writeBytes(refDir, refFile, got, len);
        checkCond(ok, name, "wrote host reference");
        return;
    }
    size_t refLen = 0;
    uint8_t *ref = readBytes(refDir, refFile, &refLen);
    if (!ref || refLen != len) {
        free(ref);
        gDiffMismatches++;
        checkCond(0, name, "missing or size-mismatched host reference");
        return;
    }
    int worstChan = 0;
    double worstDE = 0.0;
    int worstAlpha = 0;
    for (size_t i = 0; i < w * h; i++) {
        int dr = abs((int)got[i * 4 + 0] - (int)ref[i * 4 + 0]);
        int dg = abs((int)got[i * 4 + 1] - (int)ref[i * 4 + 1]);
        int db = abs((int)got[i * 4 + 2] - (int)ref[i * 4 + 2]);
        int da = abs((int)got[i * 4 + 3] - (int)ref[i * 4 + 3]);
        if (dr > worstChan) worstChan = dr;
        if (dg > worstChan) worstChan = dg;
        if (db > worstChan) worstChan = db;
        if (da > worstAlpha) worstAlpha = da;
        if (maxDeltaE > 0.0) {
            double de = deltaE2000RGB8(got[i * 4 + 0], got[i * 4 + 1], got[i * 4 + 2],
                                       ref[i * 4 + 0], ref[i * 4 + 1], ref[i * 4 + 2]);
            if (de > worstDE) worstDE = de;
        }
    }
    free(ref);
    int pass = 1;
    if (maxChanTol >= 0 && (worstChan > maxChanTol || worstAlpha > maxChanTol))
        pass = 0;
    if (maxDeltaE > 0.0 && (worstDE >= maxDeltaE || worstAlpha > 2))
        pass = 0;
    if (!pass)
        gDiffMismatches++;
    char detail[160];
    if (maxDeltaE > 0.0)
        snprintf(detail, sizeof(detail), "max_dE2000=%.4f max_chan=%d max_a=%d", worstDE, worstChan, worstAlpha);
    else
        snprintf(detail, sizeof(detail), "max_chan=%d max_a=%d tol=%d", worstChan, worstAlpha, maxChanTol);
    checkCond(pass, name, detail);
}

/* ---------- Test palette (16 diverse patches) ---------- */

static const uint8_t kPatchRGB[16][3] = {
    {220,  40,  30}, { 30, 200,  50}, { 40,  70, 230}, {240, 210,  40},
    {210,  50, 200}, { 40, 200, 210}, {245, 130,  40}, {130,  60, 200},
    { 30,  30,  30}, {128, 128, 128}, {200, 200, 200}, {255, 255, 255},
    {180,  90,  70}, { 80, 150, 110}, { 70, 100, 170}, {160, 140,  90},
};

static CGImageRef createPatchImage(CGColorSpaceRef cs, CGColorRenderingIntent intent) {
    uint8_t pixels[16 * 4];
    for (int i = 0; i < 16; i++) {
        pixels[i * 4 + 0] = kPatchRGB[i][0];
        pixels[i * 4 + 1] = kPatchRGB[i][1];
        pixels[i * 4 + 2] = kPatchRGB[i][2];
        pixels[i * 4 + 3] = 255;
    }
    CFDataRef data = CFDataCreate(NULL, pixels, sizeof(pixels));
    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
    CGImageRef img = CGImageCreate(4, 4, 8, 32, 16, cs,
                                   (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big),
                                   prov, NULL, false, intent);
    CGDataProviderRelease(prov);
    CFRelease(data);
    return img;
}

static CGColorSpaceRef loadOrExportICC(const char *refDir, const char *filename,
                                       CFStringRef hostName, int genRef) {
    if (genRef) {
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(hostName);
        if (!cs)
            return NULL;
        CFDataRef icc = CGColorSpaceCopyICCData(cs);
        if (icc) {
            writeBytes(refDir, filename, CFDataGetBytePtr(icc), (size_t)CFDataGetLength(icc));
            CGColorSpaceRef iccCS = CGColorSpaceCreateWithICCData(icc);
            CFRelease(icc);
            CGColorSpaceRelease(cs);
            return iccCS;
        }
        return cs;
    }
    size_t len = 0;
    uint8_t *bytes = readBytes(refDir, filename, &len);
    if (!bytes)
        return NULL;
    CFDataRef icc = CFDataCreate(NULL, bytes, (CFIndex)len);
    free(bytes);
    CGColorSpaceRef cs = CGColorSpaceCreateWithICCData(icc);
    CFRelease(icc);
    return cs;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        int genRef = 0;
        const char *refDir = "/tmp/p8-cg-3a-ref";
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--gen-ref") == 0 && i + 1 < argc) {
                genRef = 1;
                refDir = argv[++i];
            } else if (strcmp(argv[i], "--verify") == 0 && i + 1 < argc) {
                genRef = 0;
                refDir = argv[++i];
            }
        }

        CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGColorSpaceRef p3 = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
        checkCond(srgb != NULL && p3 != NULL, "colorspace_create_srgb_p3", "created");

        /* ---- 1. Tier-0 Identity & Tier-1 sRGB <-> Display P3 ---- */
        {
            /* 1a. sRGB -> sRGB identity */
            CGImageRef src = createPatchImage(srgb, kCGRenderingIntentDefault);
            uint8_t *dstBuf = NULL;
            CGContextRef ctx = createRGBAContext(4, 4, srgb, &dstBuf);
            CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
            CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 4), src);
            compareRGBA("tier0_srgb_identity", dstBuf, refDir, "tier0_srgb.rgba", 4, 4, 0, 0.0, genRef);
            CGContextRelease(ctx);
            free(dstBuf);
            CGImageRelease(src);
        }
        {
            /* 1b. Display P3 -> sRGB (Tier-1) */
            CGImageRef src = createPatchImage(p3, kCGRenderingIntentPerceptual);
            uint8_t *dstBuf = NULL;
            CGContextRef ctx = createRGBAContext(4, 4, srgb, &dstBuf);
            CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
            CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 4), src);
            compareRGBA("tier1_p3_to_srgb", dstBuf, refDir, "tier1_p3_to_srgb.rgba", 4, 4, -1, 1.0, genRef);
            CGContextRelease(ctx);
            free(dstBuf);
            CGImageRelease(src);
        }
        {
            /* 1c. sRGB -> Display P3 (Tier-1 via O2ColorSpaceConvertComponents + fill) */
            uint8_t *dstBuf = NULL;
            CGContextRef ctx = createRGBAContext(4, 4, p3, &dstBuf);
            for (int y = 0; y < 4; y++) {
                for (int x = 0; x < 4; x++) {
                    int idx = y * 4 + x;
                    CGFloat comps[4] = {
                        (CGFloat)kPatchRGB[idx][0] / 255.0,
                        (CGFloat)kPatchRGB[idx][1] / 255.0,
                        (CGFloat)kPatchRGB[idx][2] / 255.0,
                        1.0
                    };
                    CGColorRef col = CGColorCreate(srgb, comps);
                    CGContextSetFillColorWithColor(ctx, col);
                    CGContextFillRect(ctx, CGRectMake(x, 3 - y, 1, 1));
                    CGColorRelease(col);
                }
            }
            compareRGBA("tier1_srgb_to_p3", dstBuf, refDir, "tier1_srgb_to_p3.rgba", 4, 4, -1, 1.0, genRef);
            CGContextRelease(ctx);
            free(dstBuf);
        }

        /* ---- 2. Tier-2 ICC (AdobeRGB & CMYK) + all 4 rendering intents ---- */
        {
            CGColorSpaceRef adobeCS = loadOrExportICC(refDir, "adobergb.icc", kCGColorSpaceAdobeRGB1998, genRef);
            checkCond(adobeCS != NULL, "tier2_adobergb_icc_load", "loaded");
            if (adobeCS) {
                const CGColorRenderingIntent intents[4] = {
                    kCGRenderingIntentPerceptual,
                    kCGRenderingIntentRelativeColorimetric,
                    kCGRenderingIntentSaturation,
                    kCGRenderingIntentAbsoluteColorimetric,
                };
                const char *intentNames[4] = {
                    "tier2_icc_intent_perceptual",
                    "tier2_icc_intent_relcol",
                    "tier2_icc_intent_saturation",
                    "tier2_icc_intent_abscol",
                };
                const char *intentFiles[4] = {
                    "tier2_adobe_perceptual.rgba",
                    "tier2_adobe_relcol.rgba",
                    "tier2_adobe_saturation.rgba",
                    "tier2_adobe_abscol.rgba",
                };
                for (int k = 0; k < 4; k++) {
                    CGImageRef src = createPatchImage(adobeCS, intents[k]);
                    uint8_t *dstBuf = NULL;
                    CGContextRef ctx = createRGBAContext(4, 4, srgb, &dstBuf);
                    CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
                    CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 4), src);
                    compareRGBA(intentNames[k], dstBuf, refDir, intentFiles[k], 4, 4, -1, 1.0, genRef);
                    CGContextRelease(ctx);
                    free(dstBuf);
                    CGImageRelease(src);
                }
                CGColorSpaceRelease(adobeCS);
            }
        }
        {
            /* 2b. CMYK8888 with ICC profile + DeviceCMYK M/Y order & opaque alpha */
            static const uint8_t cmykPixels[4 * 4] = {
                255,   0,   0,   0, /* Cyan */
                  0, 255,   0,   0, /* Magenta */
                  0,   0, 255,   0, /* Yellow */
                 40, 120, 200,  30, /* Mixed */
            };
            CGColorSpaceRef cmykICC = loadOrExportICC(refDir, "cmyk.icc", kCGColorSpaceGenericCMYK, genRef);
            checkCond(cmykICC != NULL, "tier2_cmyk_icc_load", "loaded");
            if (cmykICC) {
                CFDataRef data = CFDataCreate(NULL, cmykPixels, sizeof(cmykPixels));
                CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
                CGImageRef img = CGImageCreate(4, 1, 8, 32, 16, cmykICC,
                                               (CGBitmapInfo)(kCGImageAlphaNone | kCGBitmapByteOrderDefault),
                                               prov, NULL, false, kCGRenderingIntentRelativeColorimetric);
                CGDataProviderRelease(prov);
                CFRelease(data);
                uint8_t *dstBuf = NULL;
                CGContextRef ctx = createRGBAContext(4, 1, srgb, &dstBuf);
                CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
                CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 1), img);
                /* All pixels must be opaque (a == 255) and M/Y not swapped */
                int allOpaque = (dstBuf[3] == 255 && dstBuf[7] == 255 && dstBuf[11] == 255 && dstBuf[15] == 255);
                int myOrderOk = (dstBuf[4] > dstBuf[5] && dstBuf[6] > dstBuf[5]) && /* Magenta: R>G, B>G */
                                (dstBuf[8] > dstBuf[10] && dstBuf[9] > dstBuf[10]); /* Yellow: R>B, G>B */
                checkCond(allOpaque && myOrderOk, "cmyk8888_icc_opaque_and_my_order",
                          allOpaque && myOrderOk ? "a=255, M/Y ok" : "bad alpha or M/Y swap");
                /* Compare ICC CMYK->sRGB against host macOS within deltaE2000 < 1.0 */
                compareRGBA("tier2_cmyk_icc_to_srgb", dstBuf, refDir, "tier2_cmyk_icc.rgba", 4, 1, -1, 1.0, genRef);
                CGContextRelease(ctx);
                free(dstBuf);
                CGImageRelease(img);
                CGColorSpaceRelease(cmykICC);
            }
            /* DeviceCMYK opaque & M/Y order check */
            {
                CGColorSpaceRef devCMYK = CGColorSpaceCreateDeviceCMYK();
                CFDataRef data = CFDataCreate(NULL, cmykPixels, sizeof(cmykPixels));
                CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
                CGImageRef img = CGImageCreate(4, 1, 8, 32, 16, devCMYK,
                                               (CGBitmapInfo)(kCGImageAlphaNone | kCGBitmapByteOrderDefault),
                                               prov, NULL, false, kCGRenderingIntentDefault);
                CGDataProviderRelease(prov);
                CFRelease(data);
                uint8_t *dstBuf = NULL;
                CGContextRef ctx = createRGBAContext(4, 1, srgb, &dstBuf);
                CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
                CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 1), img);
                int ok = (dstBuf[3] == 255 && dstBuf[7] == 255 && dstBuf[11] == 255 && dstBuf[15] == 255) &&
                         (dstBuf[1] > dstBuf[0] && dstBuf[2] > dstBuf[0]) && /* Cyan: G>R, B>R */
                         (dstBuf[4] > dstBuf[5] && dstBuf[6] > dstBuf[5]) && /* Magenta: R>G, B>G */
                         (dstBuf[8] > dstBuf[10] && dstBuf[9] > dstBuf[10]); /* Yellow: R>B, G>B */
                char det[128];
                snprintf(det, sizeof(det), "C=(%u,%u,%u,%u) M=(%u,%u,%u,%u) Y=(%u,%u,%u,%u)",
                         dstBuf[0], dstBuf[1], dstBuf[2], dstBuf[3],
                         dstBuf[4], dstBuf[5], dstBuf[6], dstBuf[7],
                         dstBuf[8], dstBuf[9], dstBuf[10], dstBuf[11]);
                checkCond(ok, "cmyk8888_device_opaque_and_channels", det);
                CGContextRelease(ctx);
                free(dstBuf);
                CGImageRelease(img);
                CGColorSpaceRelease(devCMYK);
            }
        }

        /* ---- 3. Bicubic interpolation (no G/B swap) ---- */
        {
            uint8_t gbPixels[4 * 4 * 4];
            for (int y = 0; y < 4; y++) {
                for (int x = 0; x < 4; x++) {
                    int idx = (y * 4 + x) * 4;
                    gbPixels[idx + 0] = (uint8_t)(x * 40);
                    gbPixels[idx + 1] = (y < 2) ? 240 : 20;  /* top half green */
                    gbPixels[idx + 2] = (y < 2) ? 20 : 240;  /* bottom half blue */
                    gbPixels[idx + 3] = 255;
                }
            }
            CFDataRef data = CFDataCreate(NULL, gbPixels, sizeof(gbPixels));
            CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
            CGImageRef img = CGImageCreate(4, 4, 8, 32, 16, srgb,
                                           (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big),
                                           prov, NULL, true, kCGRenderingIntentDefault);
            CGDataProviderRelease(prov);
            CFRelease(data);
            uint8_t *dstBuf = NULL;
            CGContextRef ctx = createRGBAContext(16, 16, srgb, &dstBuf);
            CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
            CGContextDrawImage(ctx, CGRectMake(0, 0, 16, 16), img);
            /* Verify top-center is green (G >> B) and bottom-center is blue (B >> G) */
            int topIdx = (2 * 16 + 8) * 4;
            int botIdx = (13 * 16 + 8) * 4;
            int gbOk = (dstBuf[topIdx + 1] > 200 && dstBuf[topIdx + 2] < 50) &&
                       (dstBuf[botIdx + 2] > 200 && dstBuf[botIdx + 1] < 50);
            checkCond(gbOk, "bicubic_high_quality_no_gb_swap", gbOk ? "top=G, bot=B" : "G/B swapped");
            CGContextRelease(ctx);
            free(dstBuf);
            CGImageRelease(img);
        }

        /* ---- 4. RGBA64 16-bit-per-channel read path ---- */
        {
            /* 4x1 RGBA64BE (AlphaLast) + 4x1 RGBA64LE (NoneSkipLast) */
            uint16_t rawBE[16] = {
                /* Pixel 0: half-alpha red */
                0xFFFF, 0x4000, 0x0000, 0x8000,
                /* Pixel 1: full opaque gradient */
                0xC000, 0x8000, 0x4000, 0xFFFF,
                /* Pixel 2: quarter-alpha teal */
                0x0000, 0xFFFF, 0xC000, 0x4000,
                /* Pixel 3: subtle 16-bit value */
                0x1234, 0x5678, 0x9ABC, 0xDEF0,
            };
            uint8_t beBytes[32];
            for (int i = 0; i < 16; i++) {
                beBytes[i * 2 + 0] = (uint8_t)(rawBE[i] >> 8);
                beBytes[i * 2 + 1] = (uint8_t)(rawBE[i] & 0xFF);
            }
            CFDataRef dBE = CFDataCreate(NULL, beBytes, sizeof(beBytes));
            CGDataProviderRef pBE = CGDataProviderCreateWithCFData(dBE);
            CGImageRef imgBE = CGImageCreate(4, 1, 16, 64, 32, srgb,
                                             (CGBitmapInfo)(kCGImageAlphaLast | kCGBitmapByteOrder16Big),
                                             pBE, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(pBE);
            CFRelease(dBE);
            uint8_t *dstBuf = NULL;
            CGContextRef ctx = createRGBAContext(4, 1, srgb, &dstBuf);
            CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
            CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 1), imgBE);
            compareRGBA("rgba64_be_alpha_last", dstBuf, refDir, "rgba64_be.rgba", 4, 1, 2, 0.0, genRef);
            CGContextRelease(ctx);
            free(dstBuf);
            CGImageRelease(imgBE);

            /* RGBA64LE with AlphaNoneSkipLast (skipped alpha = 0x0000 must render opaque!) */
            uint8_t leBytes[32];
            for (int i = 0; i < 4; i++) {
                uint16_t r = (uint16_t)(i * 0x4000 + 0x2000);
                uint16_t g = (uint16_t)(0xFFFF - i * 0x3000);
                uint16_t b = (uint16_t)(0x5555 + i * 0x2222);
                uint16_t skip = 0x0000;
                uint16_t px[4] = {r, g, b, skip};
                for (int c = 0; c < 4; c++) {
                    leBytes[(i * 4 + c) * 2 + 0] = (uint8_t)(px[c] & 0xFF);
                    leBytes[(i * 4 + c) * 2 + 1] = (uint8_t)(px[c] >> 8);
                }
            }
            CFDataRef dLE = CFDataCreate(NULL, leBytes, sizeof(leBytes));
            CGDataProviderRef pLE = CGDataProviderCreateWithCFData(dLE);
            CGImageRef imgLE = CGImageCreate(4, 1, 16, 64, 32, srgb,
                                             (CGBitmapInfo)(kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder16Little),
                                             pLE, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(pLE);
            CFRelease(dLE);
            ctx = createRGBAContext(4, 1, srgb, &dstBuf);
            CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
            CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 1), imgLE);
            compareRGBA("rgba64_le_none_skip_last", dstBuf, refDir, "rgba64_le_skip.rgba", 4, 1, 2, 0.0, genRef);
            CGContextRelease(ctx);
            free(dstBuf);
            CGImageRelease(imgLE);
        }

        /* ---- 5. CGImageCreateWithImageInRect bounds clamping ---- */
        {
            uint8_t srcPx[8 * 8 * 4];
            for (int y = 0; y < 8; y++) {
                for (int x = 0; x < 8; x++) {
                    int idx = (y * 8 + x) * 4;
                    srcPx[idx + 0] = (uint8_t)(x * 30 + 10);
                    srcPx[idx + 1] = (uint8_t)(y * 30 + 10);
                    srcPx[idx + 2] = 128;
                    srcPx[idx + 3] = 255;
                }
            }
            CFDataRef d = CFDataCreate(NULL, srcPx, sizeof(srcPx));
            CGDataProviderRef p = CGDataProviderCreateWithCFData(d);
            CGImageRef img = CGImageCreate(8, 8, 8, 32, 32, srgb,
                                           (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big),
                                           p, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(p);
            CFRelease(d);

            CGImageRef emptyCrop = CGImageCreateWithImageInRect(img, CGRectMake(2, 2, 0, 4));
            CGImageRef oobRight = CGImageCreateWithImageInRect(img, CGRectMake(10, 10, 4, 4));
            CGImageRef oobLeft = CGImageCreateWithImageInRect(img, CGRectMake(-10, -10, 4, 4));
            checkCond(emptyCrop == NULL && oobRight == NULL && oobLeft == NULL,
                      "image_in_rect_empty_and_oob_null", "all returned NULL");
            CGImageRelease(emptyCrop);
            CGImageRelease(oobRight);
            CGImageRelease(oobLeft);

            CGImageRef partialTL = CGImageCreateWithImageInRect(img, CGRectMake(-2, -2, 6, 6));
            int tlDims = (partialTL != NULL && CGImageGetWidth(partialTL) == 4 && CGImageGetHeight(partialTL) == 4);
            checkCond(tlDims, "image_in_rect_clamp_top_left_dims", tlDims ? "4x4" : "wrong dims");
            if (tlDims) {
                uint8_t *dstBuf = NULL;
                CGContextRef ctx = createRGBAContext(4, 4, srgb, &dstBuf);
                CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
                CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 4), partialTL);
                compareRGBA("image_in_rect_clamp_top_left_px", dstBuf, refDir, "crop_tl.rgba", 4, 4, 0, 0.0, genRef);
                CGContextRelease(ctx);
                free(dstBuf);
            }
            CGImageRelease(partialTL);

            CGImageRef partialBR = CGImageCreateWithImageInRect(img, CGRectMake(5, 6, 8, 8));
            int brDims = (partialBR != NULL && CGImageGetWidth(partialBR) == 3 && CGImageGetHeight(partialBR) == 2);
            checkCond(brDims, "image_in_rect_clamp_bot_right_dims", brDims ? "3x2" : "wrong dims");
            if (brDims) {
                uint8_t *dstBuf = NULL;
                CGContextRef ctx = createRGBAContext(3, 2, srgb, &dstBuf);
                CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
                CGContextDrawImage(ctx, CGRectMake(0, 0, 3, 2), partialBR);
                compareRGBA("image_in_rect_clamp_bot_right_px", dstBuf, refDir, "crop_br.rgba", 3, 2, 0, 0.0, genRef);
                CGContextRelease(ctx);
                free(dstBuf);
            }
            CGImageRelease(partialBR);
            CGImageRelease(img);
        }

        /* ---- 6. kCGImageAlphaFirst (straight alpha premultiplication & channel order) ---- */
        {
            /* 6a. Default byte order (big-endian ARGB straight alpha) */
            static const uint8_t argbPx[4 * 4] = {
                128, 255, 100,  50, /* half alpha */
                  0, 255, 255, 255, /* zero alpha (must not leak RGB) */
                255,  40, 180, 220, /* full opaque */
                 64, 200, 120,  80, /* quarter alpha */
            };
            CFDataRef d = CFDataCreate(NULL, argbPx, sizeof(argbPx));
            CGDataProviderRef p = CGDataProviderCreateWithCFData(d);
            CGImageRef img = CGImageCreate(4, 1, 8, 32, 16, srgb,
                                           (CGBitmapInfo)(kCGImageAlphaFirst | kCGBitmapByteOrderDefault),
                                           p, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(p);
            CFRelease(d);
            checkCond(img != NULL, "alpha_first_default_create", img ? "created" : "NULL");
            if (img) {
                uint8_t *dstBuf = NULL;
                CGContextRef ctx = createRGBAContext(4, 1, srgb, &dstBuf);
                CGContextSetRGBFillColor(ctx, 0.2, 0.3, 0.4, 1.0);
                CGContextFillRect(ctx, CGRectMake(0, 0, 4, 1));
                CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
                CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 1), img);
                compareRGBA("alpha_first_default_render", dstBuf, refDir, "alpha_first_be.rgba", 4, 1, 2, 0.0, genRef);
                CGContextRelease(ctx);
                free(dstBuf);
                CGImageRelease(img);
            }

            /* 6b. Little-endian 32-bit (BGRA straight alpha) */
            static const uint8_t bgraPx[4 * 4] = {
                 50, 100, 255, 128, /* half alpha */
                255, 255, 255,   0, /* zero alpha */
                220, 180,  40, 255, /* full opaque */
                 80, 120, 200,  64, /* quarter alpha */
            };
            d = CFDataCreate(NULL, bgraPx, sizeof(bgraPx));
            p = CGDataProviderCreateWithCFData(d);
            img = CGImageCreate(4, 1, 8, 32, 16, srgb,
                                (CGBitmapInfo)(kCGImageAlphaFirst | kCGBitmapByteOrder32Little),
                                p, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(p);
            CFRelease(d);
            checkCond(img != NULL, "alpha_first_le32_create", img ? "created" : "NULL");
            if (img) {
                uint8_t *dstBuf = NULL;
                CGContextRef ctx = createRGBAContext(4, 1, srgb, &dstBuf);
                CGContextSetRGBFillColor(ctx, 0.2, 0.3, 0.4, 1.0);
                CGContextFillRect(ctx, CGRectMake(0, 0, 4, 1));
                CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
                CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 1), img);
                compareRGBA("alpha_first_le32_render", dstBuf, refDir, "alpha_first_le.rgba", 4, 1, 2, 0.0, genRef);
                CGContextRelease(ctx);
                free(dstBuf);
                CGImageRelease(img);
            }
        }

        /* ---- 7. CGImageCreateWithMaskingColors ---- */
        {
            uint8_t srcPx[4 * 4 * 4];
            for (int y = 0; y < 4; y++) {
                for (int x = 0; x < 4; x++) {
                    int idx = (y * 4 + x) * 4;
                    if (y < 2 && x < 2) {          /* pure green -> masked */
                        srcPx[idx + 0] = 0; srcPx[idx + 1] = 255; srcPx[idx + 2] = 0;
                    } else if (y < 2 && x >= 2) {  /* near green -> masked */
                        srcPx[idx + 0] = 15; srcPx[idx + 1] = 240; srcPx[idx + 2] = 18;
                    } else if (y >= 2 && x < 2) {  /* red -> kept */
                        srcPx[idx + 0] = 220; srcPx[idx + 1] = 40; srcPx[idx + 2] = 30;
                    } else {                       /* blue -> kept */
                        srcPx[idx + 0] = 30; srcPx[idx + 1] = 50; srcPx[idx + 2] = 230;
                    }
                    srcPx[idx + 3] = 255;
                }
            }
            CFDataRef d = CFDataCreate(NULL, srcPx, sizeof(srcPx));
            CGDataProviderRef p = CGDataProviderCreateWithCFData(d);
            CGImageRef img = CGImageCreate(4, 4, 8, 32, 16, srgb,
                                           (CGBitmapInfo)(kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big),
                                           p, NULL, false, kCGRenderingIntentDefault);
            CGImageRef alphaImg = CGImageCreate(4, 4, 8, 32, 16, srgb,
                                                (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big),
                                                p, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(p);
            CFRelease(d);

            const CGFloat maskRange[6] = { 0.0, 20.0, 235.0, 255.0, 0.0, 20.0 };
            CGImageRef badMasked = CGImageCreateWithMaskingColors(alphaImg, maskRange);
            checkCond(badMasked == NULL, "masking_colors_rejects_alpha_image", badMasked == NULL ? "NULL" : "non-NULL");
            CGImageRelease(badMasked);

            CGImageRef masked = CGImageCreateWithMaskingColors(img, maskRange);
            checkCond(masked != NULL, "masking_colors_create", masked ? "created" : "NULL");
            if (masked) {
                uint8_t *dstBuf = NULL;
                CGContextRef ctx = createRGBAContext(4, 4, srgb, &dstBuf);
                CGContextSetRGBFillColor(ctx, 1.0, 0.0, 1.0, 1.0); /* magenta backdrop */
                CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));
                CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
                CGContextDrawImage(ctx, CGRectMake(0, 0, 4, 4), masked);
                compareRGBA("masking_colors_render", dstBuf, refDir, "masking_colors.rgba", 4, 4, 1, 0.0, genRef);
                CGContextRelease(ctx);
                free(dstBuf);
                CGImageRelease(masked);
            }
            CGImageRelease(img);
            CGImageRelease(alphaImg);
        }

#ifdef P8_CG_3A_TEST_INTERNALS
        /* ---- 8. Direct Onyx2D internals verification ---- */
        {
            /* 8a. Verify Tier-0 & Tier-1 cache tiers */
            O2ColorTransformSpaceDesc dSRGB = { kO2ColorSpaceModelRGB, kO2ColorSpaceProfileSRGB, NULL, 0 };
            O2ColorTransformSpaceDesc dP3 = { kO2ColorSpaceModelRGB, kO2ColorSpaceProfileDisplayP3, NULL, 0 };
            O2ColorTransformRef t0 = O2ColorTransformCacheGet(&dSRGB, &dSRGB, kO2RenderingIntentDefault);
            O2ColorTransformRef t1 = O2ColorTransformCacheGet(&dP3, &dSRGB, kO2RenderingIntentPerceptual);
            O2ColorTransformRef t1Hit = O2ColorTransformCacheGet(&dP3, &dSRGB, kO2RenderingIntentPerceptual);
            int tiersOk = (t0 != NULL && O2ColorTransformGetTier(t0) == kO2ColorTransformTier0Identity &&
                           O2ColorTransformIsIdentity(t0)) &&
                          (t1 != NULL && O2ColorTransformGetTier(t1) == kO2ColorTransformTier1MatrixLUT &&
                           t1Hit == t1);
            checkCond(tiersOk, "internal_cache_tier0_tier1_hit", tiersOk ? "tier0+tier1 cached" : "bad tier/cache");
            O2ColorTransformRelease(t0);
            O2ColorTransformRelease(t1);
            O2ColorTransformRelease(t1Hit);

            /* 8b. Direct O2ImageBicubic_largb8u_PRE G/B channel check */
            uint8_t greenPx[4 * 4 * 4];
            for (int i = 0; i < 16; i++) {
                greenPx[i * 4 + 0] = 0;
                greenPx[i * 4 + 1] = 250;
                greenPx[i * 4 + 2] = 10;
                greenPx[i * 4 + 3] = 255;
            }
            CFDataRef gd = CFDataCreate(NULL, greenPx, sizeof(greenPx));
            O2DataProviderRef gp = O2DataProviderCreateWithCFData(gd);
            O2ColorSpaceRef o2srgb = O2ColorSpaceCreateDeviceRGB();
            O2ImageRef o2img = O2ImageCreate(4, 4, 8, 32, 16, o2srgb,
                                             kO2ImageAlphaPremultipliedLast | kO2BitmapByteOrder32Big,
                                             gp, NULL, YES, kO2RenderingIntentDefault);
            O2argb8u bicSpan[4];
            O2AffineTransform idXform = O2AffineTransformIdentity;
            idXform.tx = 0.5;
            idXform.ty = 0.5;
            O2ImageBicubic_largb8u_PRE(o2img, 0, 1, bicSpan, 4, idXform);
            int bicOk = (bicSpan[1].g >= 245 && bicSpan[1].b <= 15 && bicSpan[1].r <= 5 && bicSpan[1].a == 255);
            char bdet[96];
            snprintf(bdet, sizeof(bdet), "r=%u g=%u b=%u a=%u", bicSpan[1].r, bicSpan[1].g, bicSpan[1].b, bicSpan[1].a);
            checkCond(bicOk, "internal_bicubic_largb8u_no_gb_swap", bdet);
            O2ImageRelease(o2img);
            O2DataProviderRelease(gp);
            CFRelease(gd);

            /* 8c. Direct RGBA64 16-bit precision (not truncated to 8-bit) */
            uint8_t p16[16] = {
                0x00, 0x00, 0x00, 0x80, 0x00, 0xFF, 0xFF, 0xFF,
                0x01, 0x00, 0x80, 0x00, 0xFF, 0xFE, 0xFF, 0xFF,
            };
            CFDataRef d16 = CFDataCreate(NULL, p16, sizeof(p16));
            O2DataProviderRef prov16 = O2DataProviderCreateWithCFData(d16);
            O2ImageRef img16 = O2ImageCreate(2, 1, 16, 64, 16, o2srgb,
                                             kO2ImageAlphaPremultipliedLast | kO2BitmapByteOrder16Big,
                                             prov16, NULL, NO, kO2RenderingIntentDefault);
            O2argb32f span32f[2];
            O2ImageRead_RGBA64BE_to_argb32f(img16, 0, 0, span32f, 2);
            /* 0x0080/65535 = 0.00195315; 0x00FF/65535 = 0.00389105; 8-bit truncation would yield 0.0 or 1/255 */
            int precOk = (fabsf(span32f[0].g - (128.0f / 65535.0f)) < 1e-5f) &&
                         (fabsf(span32f[0].b - (255.0f / 65535.0f)) < 1e-5f) &&
                         (fabsf(span32f[1].b - (65534.0f / 65535.0f)) < 1e-5f);
            char pdet[96];
            snprintf(pdet, sizeof(pdet), "g=%.6f b=%.6f b1=%.6f", span32f[0].g, span32f[0].b, span32f[1].b);
            checkCond(precOk, "internal_rgba64_16bit_precision", pdet);
            O2ImageRelease(img16);
            O2DataProviderRelease(prov16);
            CFRelease(d16);
            O2ColorSpaceRelease(o2srgb);
        }
#endif

        CGColorSpaceRelease(srgb);
        CGColorSpaceRelease(p3);

        printf("SUMMARY passes=%d fails=%d\n", gPasses, gFails);
        printf("DIFF-ORACLE mismatches=%d\n", gDiffMismatches);
        return (gFails == 0 && gDiffMismatches == 0) ? 0 : 1;
    }
}
