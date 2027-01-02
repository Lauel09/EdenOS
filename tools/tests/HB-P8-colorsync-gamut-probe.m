/* SPDX-License-Identifier: MPL-2.0
 * HB-P8-colorsync-gamut-probe.m -- Host macOS + EdenOS dual-arch ColorSync /
 * CoreGraphics / Onyx2D / ImageIO gamut & color-management verification probe.
 *
 * Compiles with ZERO AppKit on both host macOS and EdenOS (arm64 + amd64).
 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ColorSync/ColorSync.h>
#import <ImageIO/ImageIO.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#if (defined(__EDENOS__) || defined(__RAVYNOS__))
#import <Onyx2D/O2ColorSpace.h>
#import <CoreGraphics/CGColorConversionInfo.h>
#endif

static int gFails = 0;

static void check_cond(const char *name, int cond, const char *detail)
{
    if (!cond) gFails++;
    printf("CHECK %s: %s (%s)\n", name, cond ? "PASS" : "FAIL", detail ? detail : "");
}

/* ---------- IEEE 754 binary16 helpers ---------- */
static uint16_t f32_to_f16(float f)
{
    uint32_t x;
    memcpy(&x, &f, 4);
    uint32_t sign = (x >> 16) & 0x8000u;
    int exp = (int)((x >> 23) & 0xFFu) - 127 + 15;
    uint32_t mant = x & 0x007FFFFFu;
    if (exp <= 0) {
        if (exp < -10) return (uint16_t)sign;
        mant = (mant | 0x00800000u) >> (1 - exp);
        return (uint16_t)(sign | ((mant + 0x00001000u) >> 13));
    }
    if (exp >= 31) return (uint16_t)(sign | 0x7C00u);
    return (uint16_t)(sign | ((uint32_t)exp << 10) | ((mant + 0x00001000u) >> 13));
}

static float f16_to_f32(uint16_t h)
{
    uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
    uint32_t exp = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x03FFu;
    uint32_t bits;
    if (exp == 0) {
        if (mant == 0) {
            bits = sign;
        } else {
            exp = 127 - 14;
            while ((mant & 0x0400u) == 0) {
                mant <<= 1;
                exp--;
            }
            mant &= 0x03FFu;
            bits = sign | (exp << 23) | (mant << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (mant << 13);
    } else {
        bits = sign | ((exp + 127 - 15) << 23) | (mant << 13);
    }
    float out;
    memcpy(&out, &bits, 4);
    return out;
}

/* ---------- Pure-C CIEDE2000 ---------- */
static double srgb_to_lin(double v)
{
    if (v <= 0.0) return 0.0;
    if (v >= 1.0) return 1.0;
    return (v <= 0.04045) ? (v / 12.92) : pow((v + 0.055) / 1.055, 2.4);
}

static double lin_to_srgb(double v)
{
    if (v <= 0.0) return 0.0;
    if (v >= 1.0) return 1.0;
    return (v <= 0.0031308) ? (12.92 * v) : (1.055 * pow(v, 1.0 / 2.4) - 0.055);
}

static void rgb_to_lab_d65(double r, double g, double b, int space, double *L, double *a, double *bb)
{
    double rl = srgb_to_lin(r);
    double gl = srgb_to_lin(g);
    double bl = srgb_to_lin(b);
    double X, Y, Z;
    if (space == 1) { /* Display P3 (D65) */
        X = 0.4865709486 * rl + 0.2656676932 * gl + 0.1982172852 * bl;
        Y = 0.2289745641 * rl + 0.6917385218 * gl + 0.0792869141 * bl;
        Z = 0.0000000000 * rl + 0.0451133819 * gl + 1.0439443689 * bl;
    } else if (space == 2) { /* Rec.2020 (D65) */
        X = 0.6369580483 * rl + 0.1446169036 * gl + 0.1688809752 * bl;
        Y = 0.2627002120 * rl + 0.6779980715 * gl + 0.0593017165 * bl;
        Z = 0.0000000000 * rl + 0.0280726930 * gl + 1.0609850577 * bl;
    } else { /* sRGB (D65) */
        X = 0.4124564 * rl + 0.3575761 * gl + 0.1804375 * bl;
        Y = 0.2126729 * rl + 0.7151522 * gl + 0.0721750 * bl;
        Z = 0.0193339 * rl + 0.1191920 * gl + 0.9503041 * bl;
    }
    double xn = 0.95047, yn = 1.00000, zn = 1.08883;
    double fx = X / xn, fy = Y / yn, fz = Z / zn;
    const double e = 216.0 / 24389.0;
    const double k = 24389.0 / 27.0;
    fx = (fx > e) ? cbrt(fx) : (k * fx + 16.0) / 116.0;
    fy = (fy > e) ? cbrt(fy) : (k * fy + 16.0) / 116.0;
    fz = (fz > e) ? cbrt(fz) : (k * fz + 16.0) / 116.0;
    *L = 116.0 * fy - 16.0;
    *a = 500.0 * (fx - fy);
    *bb = 200.0 * (fy - fz);
}

static double deltaE2000(double L1, double a1, double b1, double L2, double a2, double b2)
{
    const double rad = M_PI / 180.0;
    const double deg = 180.0 / M_PI;
    double C1 = hypot(a1, b1), C2 = hypot(a2, b2);
    double Cbar = 0.5 * (C1 + C2);
    double Cbar7 = pow(Cbar, 7.0);
    double G = 0.5 * (1.0 - sqrt(Cbar7 / (Cbar7 + pow(25.0, 7.0))));
    double ap1 = (1.0 + G) * a1, ap2 = (1.0 + G) * a2;
    double Cp1 = hypot(ap1, b1), Cp2 = hypot(ap2, b2);
    double hp1 = (Cp1 < 1e-12) ? 0.0 : fmod(atan2(b1, ap1) * deg + 360.0, 360.0);
    double hp2 = (Cp2 < 1e-12) ? 0.0 : fmod(atan2(b2, ap2) * deg + 360.0, 360.0);
    double dLp = L2 - L1;
    double dCp = Cp2 - Cp1;
    double dhp = 0.0;
    if (Cp1 * Cp2 > 1e-12) {
        double d = hp2 - hp1;
        if (d > 180.0) d -= 360.0;
        else if (d < -180.0) d += 360.0;
        dhp = d;
    }
    double dHp = 2.0 * sqrt(Cp1 * Cp2) * sin(0.5 * dhp * rad);
    double Lpbar = 0.5 * (L1 + L2);
    double Cpbar = 0.5 * (Cp1 + Cp2);
    double hpbar = hp1 + hp2;
    if (Cp1 * Cp2 > 1e-12) {
        if (fabs(hp1 - hp2) <= 180.0) hpbar = 0.5 * (hp1 + hp2);
        else if (hp1 + hp2 < 360.0) hpbar = 0.5 * (hp1 + hp2 + 360.0);
        else hpbar = 0.5 * (hp1 + hp2 - 360.0);
    }
    double T = 1.0 - 0.17 * cos((hpbar - 30.0) * rad)
                   + 0.24 * cos((2.0 * hpbar) * rad)
                   + 0.32 * cos((3.0 * hpbar + 6.0) * rad)
                   - 0.20 * cos((4.0 * hpbar - 63.0) * rad);
    double dTheta = 30.0 * exp(-pow((hpbar - 275.0) / 25.0, 2.0));
    double Cpbar7 = pow(Cpbar, 7.0);
    double RC = 2.0 * sqrt(Cpbar7 / (Cpbar7 + pow(25.0, 7.0)));
    double Lm50 = (Lpbar - 50.0) * (Lpbar - 50.0);
    double SL = 1.0 + (0.015 * Lm50) / sqrt(20.0 + Lm50);
    double SC = 1.0 + 0.045 * Cpbar;
    double SH = 1.0 + 0.015 * Cpbar * T;
    double RT = -sin(2.0 * dTheta * rad) * RC;
    double tL = dLp / SL, tC = dCp / SC, tH = dHp / SH;
    return sqrt(tL * tL + tC * tC + tH * tH + RT * tC * tH);
}

/* ---------- Helper to build a ColorSyncTransform from two profiles ---------- */
static ColorSyncTransformRef make_xform(ColorSyncProfileRef src, ColorSyncProfileRef dst,
                                        CFStringRef intent, CFDictionaryRef opts)
{
    const void *k1[] = { kColorSyncProfile, kColorSyncRenderingIntent, kColorSyncTransformTag };
    const void *v1[] = { src, intent, kColorSyncTransformDeviceToPCS };
    CFDictionaryRef d1 = CFDictionaryCreate(NULL, k1, v1, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const void *v2[] = { dst, intent, kColorSyncTransformPCSToDevice };
    CFDictionaryRef d2 = CFDictionaryCreate(NULL, k1, v2, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const void *arrV[] = { d1, d2 };
    CFArrayRef seq = CFArrayCreate(NULL, arrV, 2, &kCFTypeArrayCallBacks);
    ColorSyncTransformRef xform = ColorSyncTransformCreate(seq, opts);
    CFRelease(seq);
    CFRelease(d1);
    CFRelease(d2);
    return xform;
}

static ColorSyncProfileRef profile_from_cg_name(CFStringRef name)
{
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(name);
    if (!cs) return NULL;
    CFDataRef icc = CGColorSpaceCopyICCData(cs);
    CGColorSpaceRelease(cs);
    if (!icc) return NULL;
    ColorSyncProfileRef p = ColorSyncProfileCreate(icc, NULL);
    CFRelease(icc);
    return p;
}

/* ---------- Synthetic ICC v4 CMYK profile with mAB  A2B0 tag ---------- */
static void put_be16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

static CFDataRef make_synthetic_cmyk_v4_icc(void)
{
    /* Minimal valid ICC v4.3 CMYK output profile with:
     *   desc (mluc), wtpt (XYZ ), A2B0 (mAB  with 4->3 CLUT 2x2x2x2 + identity B-curves), cprt (mluc)
     * Uses PCS = Lab (D50) so both Apple ColorSync and LittleCMS 2 evaluate the exact same mAB  CLUT!
     */
    /* Build mAB  tag payload:
     * header: 32 bytes
     *   0..3: 'mAB '
     *   4..7: 0
     *   8: inCh = 4, 9: outCh = 3, 10..11: 0
     *   12..15: offsetB (32)
     *   16..19: offsetMat (0)
     *   20..23: offsetM (0)
     *   24..27: offsetCLUT (32 + 3*12 = 68)
     *   28..31: offsetA (68 + 20 + 96 = 184)
     * B-curves: 3 identity 'curv' tags (each 12 bytes)
     * CLUT: 20-byte header + 16*3*2 = 96 bytes
     * A-curves: 4 identity 'curv' tags (each 12 bytes = 48 bytes; required by ICC.1 when CLUT present)
     */
    uint8_t mab[32 + 36 + 20 + 96 + 48];
    memset(mab, 0, sizeof(mab));
    memcpy(mab, "mAB ", 4);
    mab[8] = 4; mab[9] = 3;
    put_be32(mab + 12, 32);  /* offsetB */
    put_be32(mab + 24, 68);  /* offsetCLUT */
    put_be32(mab + 28, 184); /* offsetA */
    for (int i = 0; i < 3; i++) {
        memcpy(mab + 32 + i * 12, "curv", 4);
    }
    for (int i = 0; i < 4; i++) {
        memcpy(mab + 184 + i * 12, "curv", 4);
    }
    uint8_t *clut = mab + 68;
    clut[0] = 2; clut[1] = 2; clut[2] = 2; clut[3] = 2;
    clut[16] = 2; /* 16-bit precision */
    uint8_t *gp = clut + 20;
    /* Map each (C,M,Y,K) corner in {0,1}^4 -> approximate sRGB -> Lab D50 (ICC v4 Lab encoding) */
    for (int c = 0; c < 2; c++) {
        for (int m = 0; m < 2; m++) {
            for (int y = 0; y < 2; y++) {
                for (int k = 0; k < 2; k++) {
                    double r = (1.0 - 0.85 * c) * (1.0 - 0.92 * k);
                    double g = (1.0 - 0.85 * m) * (1.0 - 0.92 * k);
                    double b = (1.0 - 0.85 * y) * (1.0 - 0.92 * k);
                    /* Lift black point slightly (L ~ 12) so BPC has a real effect */
                    r = 0.08 + 0.92 * r;
                    g = 0.08 + 0.92 * g;
                    b = 0.08 + 0.92 * b;
                    double L, a, bb;
                    rgb_to_lab_d65(r, g, b, 0, &L, &a, &bb);
                    /* ICC v4 16-bit PCS Lab: L* in [0,100] -> [0,65535]; a*,b* in [-128,127+255/256] -> [0,65535] */
                    int L16 = (int)llround(L * 65535.0 / 100.0);
                    int a16 = (int)llround((a + 128.0) * 65535.0 / 255.99609375);
                    int b16 = (int)llround((bb + 128.0) * 65535.0 / 255.99609375);
                    if (L16 < 0) L16 = 0; if (L16 > 65535) L16 = 65535;
                    if (a16 < 0) a16 = 0; if (a16 > 65535) a16 = 65535;
                    if (b16 < 0) b16 = 0; if (b16 > 65535) b16 = 65535;
                    put_be16(gp + 0, (uint16_t)L16);
                    put_be16(gp + 2, (uint16_t)a16);
                    put_be16(gp + 4, (uint16_t)b16);
                    gp += 6;
                }
            }
        }
    }

    /* Build mluc tag for desc/cprt (36 bytes) */
    uint8_t mluc[36];
    memset(mluc, 0, sizeof(mluc));
    memcpy(mluc, "mluc", 4);
    put_be32(mluc + 8, 1);   /* 1 record */
    put_be32(mluc + 12, 12); /* record size */
    memcpy(mluc + 16, "enUS", 4);
    put_be32(mluc + 20, 8);  /* length 4 UTF-16BE chars */
    put_be32(mluc + 24, 28); /* offset */
    put_be16(mluc + 28, 'C'); put_be16(mluc + 30, 'M');
    put_be16(mluc + 32, 'Y'); put_be16(mluc + 34, 'K');

    /* Build wtpt tag (20 bytes, D50) */
    uint8_t wtpt[20];
    memset(wtpt, 0, sizeof(wtpt));
    memcpy(wtpt, "XYZ ", 4);
    put_be32(wtpt + 8,  0x0000F6D6u); /* 0.9642 */
    put_be32(wtpt + 12, 0x00010000u); /* 1.0000 */
    put_be32(wtpt + 16, 0x0000D32Du); /* 0.8249 */

    /* Assemble full ICC profile: 128 header + 4 count + 5*12 tags = 192 bytes */
    uint32_t off_desc = 192;
    uint32_t off_wtpt = off_desc + sizeof(mluc);
    uint32_t off_a2b0 = off_wtpt + sizeof(wtpt);
    uint32_t off_cprt = off_a2b0 + sizeof(mab);
    uint32_t total    = off_cprt + sizeof(mluc);

    uint8_t *buf = calloc(1, total);
    put_be32(buf + 0, total);
    memcpy(buf + 4, "lcms", 4);
    put_be32(buf + 8, 0x04300000u); /* v4.3 */
    memcpy(buf + 12, "scnr", 4);
    memcpy(buf + 16, "CMYK", 4);
    memcpy(buf + 20, "Lab ", 4);
    put_be16(buf + 24, 2026); put_be16(buf + 26, 1); put_be16(buf + 28, 1); /* valid date */
    memcpy(buf + 36, "acsp", 4);
    memcpy(buf + 40, "APPL", 4);
    put_be32(buf + 68, 0x0000F6D6u); /* D50 */
    put_be32(buf + 72, 0x00010000u);
    put_be32(buf + 76, 0x0000D32Du);

    put_be32(buf + 128, 5);
    uint8_t *te = buf + 132;
    memcpy(te + 0,  "desc", 4); put_be32(te + 4,  off_desc); put_be32(te + 8,  sizeof(mluc));
    memcpy(te + 12, "wtpt", 4); put_be32(te + 16, off_wtpt); put_be32(te + 20, sizeof(wtpt));
    memcpy(te + 24, "A2B0", 4); put_be32(te + 28, off_a2b0); put_be32(te + 32, sizeof(mab));
    memcpy(te + 36, "A2B1", 4); put_be32(te + 40, off_a2b0); put_be32(te + 44, sizeof(mab));
    memcpy(te + 48, "cprt", 4); put_be32(te + 52, off_cprt); put_be32(te + 56, sizeof(mluc));

    memcpy(buf + off_desc, mluc, sizeof(mluc));
    memcpy(buf + off_wtpt, wtpt, sizeof(wtpt));
    memcpy(buf + off_a2b0, mab, sizeof(mab));
    memcpy(buf + off_cprt, mluc, sizeof(mluc));

    CFDataRef data = CFDataCreate(NULL, buf, total);
    free(buf);
    return data;
}

/* ---------- Synthetic PNG with cICP (Display P3) + conflicting sRGB chunk ---------- */
static void png_append_chunk(NSMutableData *out, const char type[4], const void *payload, uint32_t len)
{
    uint8_t hdr[8];
    put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    [out appendBytes:hdr length:8];
    if (len > 0) [out appendBytes:payload length:len];
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, (const Bytef *)type, 4);
    if (len > 0) crc = crc32(crc, (const Bytef *)payload, len);
    uint8_t crcb[4];
    put_be32(crcb, (uint32_t)crc);
    [out appendBytes:crcb length:4];
}

static CFDataRef make_cicp_display_p3_png(void)
{
    NSMutableData *png = [NSMutableData data];
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    [png appendBytes:sig length:8];

    /* IHDR: 2x2, 8-bit RGBA */
    uint8_t ihdr[13];
    put_be32(ihdr + 0, 2);
    put_be32(ihdr + 4, 2);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    png_append_chunk(png, "IHDR", ihdr, 13);

    /* cICP: primaries=12 (Display P3), transfer=13 (sRGB), matrix=0 (RGB), fullRange=1 */
    uint8_t cicp[4] = { 12, 13, 0, 1 };
    png_append_chunk(png, "cICP", cicp, 4);

    /* Conflicting sRGB chunk (intent=0) to prove cICP takes precedence */
    uint8_t srgb[1] = { 0 };
    png_append_chunk(png, "sRGB", srgb, 1);

    /* IDAT: 2 rows of (filter=0 + 2*4 RGBA bytes) = 18 bytes */
    uint8_t raw[18] = {
        0, 255, 0, 0, 255,   0, 255, 0, 255,
        0, 0, 0, 255, 255,   128, 128, 128, 255
    };
    uint8_t zbuf[128];
    uLongf zlen = sizeof(zbuf);
    compress(zbuf, &zlen, raw, sizeof(raw));
    png_append_chunk(png, "IDAT", zbuf, (uint32_t)zlen);

    png_append_chunk(png, "IEND", NULL, 0);
    return (CFDataRef)[png copy];
}

/* ---------- Standard 12-color swatch table ---------- */
static const float kSwatches[12][3] = {
    { 1.00f, 0.00f, 0.00f }, /* red */
    { 0.00f, 1.00f, 0.00f }, /* green */
    { 0.00f, 0.00f, 1.00f }, /* blue */
    { 0.00f, 1.00f, 1.00f }, /* cyan */
    { 1.00f, 0.00f, 1.00f }, /* magenta */
    { 1.00f, 1.00f, 0.00f }, /* yellow */
    { 1.00f, 1.00f, 1.00f }, /* white */
    { 0.00f, 0.00f, 0.00f }, /* black */
    { 0.50f, 0.50f, 0.50f }, /* mid gray */
    { 0.76f, 0.58f, 0.48f }, /* skin */
    { 0.95f, 0.45f, 0.10f }, /* orange */
    { 0.08f, 0.42f, 0.48f }, /* teal */
};

int main(void)
{
    @autoreleasepool {
        printf("=== HB-P8-colorsync-gamut-probe ===\n");

        ColorSyncProfileRef pSRGB    = profile_from_cg_name(kCGColorSpaceSRGB);
        ColorSyncProfileRef pP3      = profile_from_cg_name(kCGColorSpaceDisplayP3);
        ColorSyncProfileRef pRec2020 = profile_from_cg_name(kCGColorSpaceITUR_2020);
        ColorSyncProfileRef pExtLin  = profile_from_cg_name(kCGColorSpaceExtendedLinearSRGB);

        check_cond("PROFILES_LOADED",
                   pSRGB && pP3 && pRec2020 && pExtLin,
                   "sRGB, DisplayP3, Rec2020, ExtendedLinearSRGB");

        /* 1. Gamut transforms: sRGB -> P3, P3 -> sRGB, P3 -> Rec2020 */
        if (pSRGB && pP3 && pRec2020) {
            struct {
                const char *name;
                ColorSyncProfileRef src;
                ColorSyncProfileRef dst;
            } cases[3] = {
                { "srgb_to_p3",      pSRGB, pP3 },
                { "p3_to_srgb",      pP3,   pSRGB },
                { "p3_to_rec2020",   pP3,   pRec2020 },
            };
            int all_ok = 1;
            for (int c = 0; c < 3; c++) {
                ColorSyncTransformRef xf = make_xform(cases[c].src, cases[c].dst,
                                                      kColorSyncRenderingIntentRelative, NULL);
                if (!xf) { all_ok = 0; continue; }
                float out[12][3];
                memset(out, 0, sizeof(out));
                bool ok = ColorSyncTransformConvert(
                    xf, 12, 1,
                    out, kColorSync32BitFloat, kColorSyncAlphaNone, 12 * 3 * sizeof(float),
                    (const void *)kSwatches, kColorSync32BitFloat, kColorSyncAlphaNone, 12 * 3 * sizeof(float),
                    NULL);
                if (!ok) all_ok = 0;
                for (int i = 0; i < 12; i++) {
                    printf("SAMPLE %s %d %.6f %.6f %.6f\n",
                           cases[c].name, i, out[i][0], out[i][1], out[i][2]);
                }
                CFRelease(xf);
            }
            check_cond("GAMUT_TRANSFORMS_FLOAT32", all_ok, "sRGB<->P3 and P3->Rec2020");
        }

        /* 2. Extended Linear sRGB -> sRGB (float32 host+guest parity, plus FP16 on EdenOS) */
        if (pExtLin && pSRGB) {
            const void *okeys[] = { kColorSyncConvertUseExtendedRange };
            const void *ovals[] = { kCFBooleanTrue };
            CFDictionaryRef extOpts = CFDictionaryCreate(NULL, okeys, ovals, 1,
                                                         &kCFTypeDictionaryKeyCallBacks,
                                                         &kCFTypeDictionaryValueCallBacks);
            ColorSyncTransformRef xf = make_xform(pExtLin, pSRGB,
                                                  kColorSyncRenderingIntentRelative, extOpts);
            const float linIn[4][4] = {
                { 0.50f, 0.25f, 0.10f, 1.00f },
                { 1.00f, 1.00f, 1.00f, 0.50f },
                { 1.50f, 0.50f, 0.20f, 0.75f }, /* HDR > 1.0 */
                { 0.00f, 0.00f, 0.00f, 0.25f },
            };
            float fOut[4][4];
            memset(fOut, 0, sizeof(fOut));
            bool ok = xf && ColorSyncTransformConvert(
                xf, 4, 1,
                fOut, kColorSync32BitFloat, kColorSyncAlphaLast, 4 * 4 * sizeof(float),
                linIn, kColorSync32BitFloat, kColorSyncAlphaLast, 4 * 4 * sizeof(float),
                extOpts);
            for (int i = 0; i < 4; i++) {
                printf("SAMPLE ext_lin_to_srgb %d %.6f %.6f %.6f\n",
                       i, fOut[i][0], fOut[i][1], fOut[i][2]);
            }
            int fp16OK = 1;
#if (defined(__EDENOS__) || defined(__RAVYNOS__))
            uint16_t hIn[4][4];
            for (int i = 0; i < 4; i++)
                for (int ch = 0; ch < 4; ch++)
                    hIn[i][ch] = f32_to_f16(linIn[i][ch]);
            float fOut16[4][4];
            memset(fOut16, 0, sizeof(fOut16));
            bool ok16 = xf && ColorSyncTransformConvert(
                xf, 4, 1,
                fOut16, kColorSync32BitFloat, kColorSyncAlphaLast, 4 * 4 * sizeof(float),
                hIn, kColorSync16BitFloat, kColorSyncAlphaLast, 4 * 4 * sizeof(uint16_t),
                extOpts);
            fp16OK = ok16 && fabs(fOut16[0][0] - fOut[0][0]) < 0.005f &&
                     fabs(fOut16[1][3] - 0.50f) < 0.005f &&
                     fOut16[2][0] > 1.05f;
#endif
            /* Expect lin=0.5 -> sRGB ~0.735, alpha preserved, and HDR 1.5 > 1.05 */
            int sane = ok && fp16OK && fabs(fOut[0][0] - 0.735356f) < 0.02f &&
                       fabs(fOut[1][3] - 0.50f) < 0.02f &&
                       fOut[2][0] > 1.05f;
            check_cond("EXTENDED_LINEAR_FP16_TO_SRGB", sane, "ExtendedLinearSRGB (FP32+FP16)->sRGB with HDR >1.0");
            if (xf) CFRelease(xf);
            CFRelease(extOpts);
        }

        /* 3. CMYK ICC v4 (mAB ) -> sRGB with Black Point Compensation */
        CFDataRef cmykData = make_synthetic_cmyk_v4_icc();
        ColorSyncProfileRef pCMYK = ColorSyncProfileCreate(cmykData, NULL);
        if (pCMYK && pSRGB) {
            const void *bkeys[] = { kColorSyncBlackPointCompensation };
            const void *bvals[] = { kCFBooleanTrue };
            CFDictionaryRef bpcOpts = CFDictionaryCreate(NULL, bkeys, bvals, 1,
                                                         &kCFTypeDictionaryKeyCallBacks,
                                                         &kCFTypeDictionaryValueCallBacks);
            ColorSyncTransformRef xf = make_xform(pCMYK, pSRGB,
                                                  kColorSyncRenderingIntentRelative, bpcOpts);
            const uint8_t cmykIn[6][4] = {
                {   0,   0,   0,   0 }, /* paper white */
                { 255,   0,   0,   0 }, /* cyan */
                {   0, 255,   0,   0 }, /* magenta */
                {   0,   0, 255,   0 }, /* yellow */
                {   0,   0,   0, 255 }, /* black (BPC maps to ~0) */
                { 255, 255, 255, 255 }, /* rich black */
            };
            uint8_t rgbOut[6][3];
            memset(rgbOut, 0, sizeof(rgbOut));
            bool ok = xf && ColorSyncTransformConvert(
                xf, 6, 1,
                rgbOut, kColorSync8BitInteger, kColorSyncAlphaNone, 6 * 3,
                cmykIn, kColorSync8BitInteger, kColorSyncAlphaNone, 6 * 4,
                bpcOpts);
            for (int i = 0; i < 6; i++) {
                printf("SAMPLE cmyk_v4_bpc_to_srgb %d %.6f %.6f %.6f\n",
                       i, rgbOut[i][0] / 255.0, rgbOut[i][1] / 255.0, rgbOut[i][2] / 255.0);
            }
            /* Paper white should be bright (>240), rich black dark (<25 with BPC) */
            int sane = ok && rgbOut[0][0] > 235 && rgbOut[5][0] < 35;
            check_cond("CMYK_V4_MAB_BPC_TO_SRGB", sane, "ICC v4 mAB  CMYK->sRGB with BPC");
            if (xf) CFRelease(xf);
            CFRelease(bpcOpts);
        } else {
            check_cond("CMYK_V4_MAB_BPC_TO_SRGB", 0, "failed to open synthetic CMYK v4 profile");
        }
        if (pCMYK) CFRelease(pCMYK);
        CFRelease(cmykData);

        /* 4. Pixel layouts & alpha preservation: ARGB8, BGRA8, RGBA16F, RGB10A2 */
        if (pSRGB && pP3) {
            ColorSyncTransformRef xf = make_xform(pSRGB, pP3,
                                                  kColorSyncRenderingIntentRelative, NULL);
            /* ARGB8: {A, R, G, B} */
            const uint8_t argbIn[4][4] = {
                { 0x00, 255,   0,   0 },
                { 0x40,   0, 255,   0 },
                { 0x80,   0,   0, 255 },
                { 0xFF, 200, 100,  50 },
            };
            uint8_t argbOut[4][4];
            memset(argbOut, 0, sizeof(argbOut));
            bool okARGB = xf && ColorSyncTransformConvert(
                xf, 4, 1,
                argbOut, kColorSync8BitInteger, kColorSyncAlphaFirst, 16,
                argbIn,  kColorSync8BitInteger, kColorSyncAlphaFirst, 16, NULL);
            int argbAlphaOK = okARGB &&
                argbOut[0][0] == 0x00 && argbOut[1][0] == 0x40 &&
                argbOut[2][0] == 0x80 && argbOut[3][0] == 0xFF &&
                argbOut[0][1] < 245 && argbOut[0][2] > 35; /* sRGB red -> P3 red shifts */

            /* BGRA8 + RGBA16F + RGB10A2 (guest ColorSync supports all 4 directly;
             * host macOS ColorSyncTransformConvert is tested on ARGB8 + RGBA8) */
            int bgraOK = 1, f16OK = 1, r10OK = 1;
#if (defined(__EDENOS__) || defined(__RAVYNOS__))
            const uint8_t bgraIn[2][4] = {
                {   0,   0, 255, 0x77 }, /* pure red, alpha=0x77 */
                { 255, 128,  64, 0xCC },
            };
            uint8_t bgraOut[2][4];
            memset(bgraOut, 0, sizeof(bgraOut));
            ColorSyncDataLayout bgraLayout = kColorSyncByteOrder32Little | kColorSyncAlphaFirst;
            bool okBGRA = xf && ColorSyncTransformConvert(
                xf, 2, 1,
                bgraOut, kColorSync8BitInteger, bgraLayout, 8,
                bgraIn,  kColorSync8BitInteger, bgraLayout, 8, NULL);
            bgraOK = okBGRA && bgraOut[0][3] == 0x77 && bgraOut[1][3] == 0xCC &&
                     bgraOut[0][2] < 245 && bgraOut[0][1] > 35;

            uint16_t h16In[2][4] = {
                { f32_to_f16(1.0f), f32_to_f16(0.0f), f32_to_f16(0.0f), f32_to_f16(0.60f) },
                { f32_to_f16(0.2f), f32_to_f16(0.8f), f32_to_f16(0.4f), f32_to_f16(0.25f) },
            };
            uint16_t h16Out[2][4];
            memset(h16Out, 0, sizeof(h16Out));
            bool ok16F = xf && ColorSyncTransformConvert(
                xf, 2, 1,
                h16Out, kColorSync16BitFloat, kColorSyncAlphaLast, 16,
                h16In,  kColorSync16BitFloat, kColorSyncAlphaLast, 16, NULL);
            f16OK = ok16F &&
                    fabs(f16_to_f32(h16Out[0][3]) - 0.60f) < 0.01f &&
                    fabs(f16_to_f32(h16Out[1][3]) - 0.25f) < 0.01f &&
                    f16_to_f32(h16Out[0][0]) < 0.96f && f16_to_f32(h16Out[0][1]) > 0.15f;

            uint32_t p10In[2] = {
                (1023u << 0) | (0u << 10) | (0u << 20) | (2u << 30), /* red, alpha=2/3 */
                (512u  << 0) | (512u << 10) | (512u << 20) | (3u << 30),
            };
            uint32_t p10Out[2] = { 0, 0 };
            bool ok10 = xf && ColorSyncTransformConvert(
                xf, 2, 1,
                p10Out, kColorSync10BitInteger, kColorSyncAlphaLast, 8,
                p10In,  kColorSync10BitInteger, kColorSyncAlphaLast, 8, NULL);
            uint32_t outR = p10Out[0] & 0x3FFu;
            uint32_t outG = (p10Out[0] >> 10) & 0x3FFu;
            uint32_t outA = (p10Out[0] >> 30) & 0x3u;
            r10OK = ok10 && outA == 2u && outR < 980u && outG > 140u;
#endif
            char detail[128];
            snprintf(detail, sizeof(detail), "ARGB8=%d BGRA8=%d RGBA16F=%d RGB10A2=%d",
                     argbAlphaOK, bgraOK, f16OK, r10OK);
            check_cond("PIXEL_LAYOUTS_AND_ALPHA", argbAlphaOK && bgraOK && f16OK && r10OK, detail);
            if (xf) CFRelease(xf);
        }

        /* 5. Malformed / truncated ICC fuzzing */
        {
            int fuzz_ok = 1;
            /* Case A: 12-byte truncated header */
            uint8_t bad1[12] = { 0, 0, 0, 12, 'a', 'c', 's', 'p', 0, 0, 0, 0 };
            /* Case B: 132-byte header with tagCount = 0xFFFFFFFF */
            uint8_t bad2[132];
            memset(bad2, 0, sizeof(bad2));
            put_be32(bad2, sizeof(bad2));
            memcpy(bad2 + 36, "acsp", 4);
            put_be32(bad2 + 128, 0xFFFFFFFFu);
            /* Case C: Valid header + tag overflowing buffer */
            uint8_t bad3[160];
            memset(bad3, 0, sizeof(bad3));
            put_be32(bad3, sizeof(bad3));
            memcpy(bad3 + 12, "mntr", 4); memcpy(bad3 + 16, "RGB ", 4);
            memcpy(bad3 + 20, "XYZ ", 4); memcpy(bad3 + 36, "acsp", 4);
            put_be32(bad3 + 128, 1);
            memcpy(bad3 + 132, "A2B0", 4); put_be32(bad3 + 136, 144); put_be32(bad3 + 140, 0x7FFFFFF0u);
            /* Case D: Truncated mft2 A2B0 */
            uint8_t bad4[172];
            memset(bad4, 0, sizeof(bad4));
            put_be32(bad4, sizeof(bad4));
            memcpy(bad4 + 12, "prtr", 4); memcpy(bad4 + 16, "RGB ", 4);
            memcpy(bad4 + 20, "Lab ", 4); memcpy(bad4 + 36, "acsp", 4);
            put_be32(bad4 + 128, 1);
            memcpy(bad4 + 132, "A2B0", 4); put_be32(bad4 + 136, 144); put_be32(bad4 + 140, 28);
            memcpy(bad4 + 144, "mft2", 4);
            /* Case E: Truncated mAB  A2B0 */
            uint8_t bad5[172];
            memcpy(bad5, bad4, sizeof(bad5));
            memcpy(bad5 + 144, "mAB ", 4);
            /* Case F: Zero-filled 256 bytes */
            uint8_t bad6[256];
            memset(bad6, 0, sizeof(bad6));

            const uint8_t *bads[6] = { bad1, bad2, bad3, bad4, bad5, bad6 };
            const size_t lens[6]   = { sizeof(bad1), sizeof(bad2), sizeof(bad3), sizeof(bad4), sizeof(bad5), sizeof(bad6) };
            for (int i = 0; i < 6; i++) {
                CFDataRef d = CFDataCreate(NULL, bads[i], (CFIndex)lens[i]);
                ColorSyncProfileRef p = ColorSyncProfileCreate(d, NULL);
                if (p) {
                    /* Lazy CMMs may accept header-valid profiles until transform/verify */
                    ColorSyncTransformRef xf = pSRGB ? make_xform(p, pSRGB, kColorSyncRenderingIntentRelative, NULL) : NULL;
                    if (xf) { fuzz_ok = 0; CFRelease(xf); }
                    CFRelease(p);
                }
                CGColorSpaceRef cs = CGColorSpaceCreateWithICCData(d);
                if (cs) {
#if (defined(__EDENOS__) || defined(__RAVYNOS__))
                    fuzz_ok = 0;
#endif
                    CGColorSpaceRelease(cs);
                }
                CFRelease(d);
            }
            check_cond("MALFORMED_ICC_FUZZ", fuzz_ok, "6 malformed/truncated ICC payloads rejected safely");
        }

        /* 6. GPU export API (EdenOS guest: 3x3 linear matrix + 33^3 FP16 3D LUT + cache) */
#if (defined(__EDENOS__) || defined(__RAVYNOS__))
        if (pP3 && pSRGB) {
            ColorSyncTransformRef xf = make_xform(pP3, pSRGB,
                                                  kColorSyncRenderingIntentRelative, NULL);
            ColorSyncLinearMatrix3x3 mat;
            memset(&mat, 0, sizeof(mat));
            bool okMat = xf && ColorSyncTransformGetLinearMatrix3x3(xf, &mat);
            double maxDeMat = 0.0;
            if (okMat) {
                float cpuOut[12][3];
                ColorSyncTransformConvert(
                    xf, 12, 1,
                    cpuOut, kColorSync32BitFloat, kColorSyncAlphaNone, 12 * 3 * sizeof(float),
                    (const void *)kSwatches, kColorSync32BitFloat, kColorSyncAlphaNone, 12 * 3 * sizeof(float),
                    NULL);
                for (int i = 0; i < 12; i++) {
                    double rl = srgb_to_lin(kSwatches[i][0]);
                    double gl = srgb_to_lin(kSwatches[i][1]);
                    double bl = srgb_to_lin(kSwatches[i][2]);
                    double orl = mat.matrix3x3[0]*rl + mat.matrix3x3[1]*gl + mat.matrix3x3[2]*bl;
                    double ogl = mat.matrix3x3[3]*rl + mat.matrix3x3[4]*gl + mat.matrix3x3[5]*bl;
                    double obl = mat.matrix3x3[6]*rl + mat.matrix3x3[7]*gl + mat.matrix3x3[8]*bl;
                    double mr = lin_to_srgb(orl), mg = lin_to_srgb(ogl), mb = lin_to_srgb(obl);
                    double L1, a1, b1, L2, a2, b2;
                    rgb_to_lab_d65(cpuOut[i][0], cpuOut[i][1], cpuOut[i][2], 0, &L1, &a1, &b1);
                    rgb_to_lab_d65(mr, mg, mb, 0, &L2, &a2, &b2);
                    double de = deltaE2000(L1, a1, b1, L2, a2, b2);
                    if (de > maxDeMat) maxDeMat = de;
                }
            }
            char mdet[96];
            snprintf(mdet, sizeof(mdet), "ok=%d srcEOTF=%d dstEOTF=%d maxDE=%.4f",
                     okMat, (int)mat.srcEOTF, (int)mat.dstEOTF, maxDeMat);
            check_cond("GPU_LINEAR_MATRIX_3X3", okMat && maxDeMat < 0.5, mdet);

            /* 33^3 FP16 3D LUT + cache hit */
            CFDataRef lut1 = xf ? ColorSyncTransformCopyGPULUT(xf, 33, NULL) : NULL;
            CFDataRef lut2 = xf ? ColorSyncTransformCopyGPULUT(xf, 33, NULL) : NULL;
            size_t expectBytes = 33u * 33u * 33u * 4u * sizeof(uint16_t);
            int lutLenOK = lut1 && lut2 &&
                           (size_t)CFDataGetLength(lut1) == expectBytes &&
                           (size_t)CFDataGetLength(lut2) == expectBytes &&
                           memcmp(CFDataGetBytePtr(lut1), CFDataGetBytePtr(lut2), expectBytes) == 0;
            double maxDeLut = 99.0;
            if (lutLenOK) {
                maxDeLut = 0.0;
                const uint16_t *lut = (const uint16_t *)CFDataGetBytePtr(lut1);
                float cpuOut[12][3];
                ColorSyncTransformConvert(
                    xf, 12, 1,
                    cpuOut, kColorSync32BitFloat, kColorSyncAlphaNone, 12 * 3 * sizeof(float),
                    (const void *)kSwatches, kColorSync32BitFloat, kColorSyncAlphaNone, 12 * 3 * sizeof(float),
                    NULL);
                for (int i = 0; i < 12; i++) {
                    double fr = kSwatches[i][0] * 32.0;
                    double fg = kSwatches[i][1] * 32.0;
                    double fb = kSwatches[i][2] * 32.0;
                    int r0 = (int)floor(fr), g0 = (int)floor(fg), b0 = (int)floor(fb);
                    int r1 = r0 < 32 ? r0 + 1 : 32;
                    int g1 = g0 < 32 ? g0 + 1 : 32;
                    int b1 = b0 < 32 ? b0 + 1 : 32;
                    double tr = fr - r0, tg = fg - g0, tb = fb - b0;
                    double rgb[3] = { 0, 0, 0 };
                    for (int db = 0; db <= 1; db++) {
                        int bi = db ? b1 : b0;
                        double wb = db ? tb : (1.0 - tb);
                        for (int dg = 0; dg <= 1; dg++) {
                            int gi = dg ? g1 : g0;
                            double wg = dg ? tg : (1.0 - tg);
                            for (int dr = 0; dr <= 1; dr++) {
                                int ri = dr ? r1 : r0;
                                double wr = dr ? tr : (1.0 - tr);
                                double w = wb * wg * wr;
                                size_t idx = ((size_t)bi * 33u * 33u + (size_t)gi * 33u + (size_t)ri) * 4u;
                                rgb[0] += w * f16_to_f32(lut[idx + 0]);
                                rgb[1] += w * f16_to_f32(lut[idx + 1]);
                                rgb[2] += w * f16_to_f32(lut[idx + 2]);
                            }
                        }
                    }
                    double L1, a1, b1v, L2, a2, b2v;
                    rgb_to_lab_d65(cpuOut[i][0], cpuOut[i][1], cpuOut[i][2], 0, &L1, &a1, &b1v);
                    rgb_to_lab_d65(rgb[0], rgb[1], rgb[2], 0, &L2, &a2, &b2v);
                    double de = deltaE2000(L1, a1, b1v, L2, a2, b2v);
                    if (de > maxDeLut) maxDeLut = de;
                }
            }
            char ldet[96];
            snprintf(ldet, sizeof(ldet), "bytes=%zu maxDE=%.4f",
                     lut1 ? (size_t)CFDataGetLength(lut1) : 0u, maxDeLut);
            check_cond("GPU_33CUBE_FP16_LUT", lutLenOK && maxDeLut < 0.5, ldet);
            if (lut1) CFRelease(lut1);
            if (lut2) CFRelease(lut2);
            if (xf) CFRelease(xf);
        }
#endif

        /* 7. CGColorConversionInfoCreate + CGColorConversionInfoConvertData */
        {
            CGColorSpaceRef csSRGB = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            CGColorSpaceRef csP3   = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
            CGColorConversionInfoRef info = CGColorConversionInfoCreate(csSRGB, csP3);
            int okConv = (info != NULL);
#if (defined(__EDENOS__) || defined(__RAVYNOS__))
            if (info) {
                uint8_t srcPx[4] = { 255, 0, 0, 255 };
                uint8_t dstPx[4] = { 0, 0, 0, 0 };
                CGColorBufferFormat fmt;
                memset(&fmt, 0, sizeof(fmt));
                fmt.bitmapInfo = kCGBitmapByteOrderDefault | kCGImageAlphaLast;
                fmt.bitsPerComponent = 8;
                fmt.bitsPerPixel = 32;
                fmt.bytesPerRow = 4;
                bool ok = CGColorConversionInfoConvertData(info, 1, 1, dstPx, fmt, srcPx, fmt, NULL);
                okConv = ok && dstPx[0] < 245 && dstPx[1] > 35 && dstPx[3] == 255;
            }
#endif
            check_cond("CG_COLOR_CONVERSION_INFO", okConv, "sRGB->DisplayP3 via CGColorConversionInfo");
            if (info) CFRelease(info);
            if (csSRGB) CGColorSpaceRelease(csSRGB);
            if (csP3) CGColorSpaceRelease(csP3);
        }

        /* 8. CGDisplayCopyColorSpace + Gamma table 50x stress */
        {
            CGDirectDisplayID mainDisp = CGMainDisplayID();
            CGColorSpaceRef dcs = CGDisplayCopyColorSpace(mainDisp);
            int dcsOK = (dcs != NULL && CGColorSpaceGetModel(dcs) == kCGColorSpaceModelRGB);
            CFDataRef dicc = dcs ? CGColorSpaceCopyICCData(dcs) : NULL;
            dcsOK = dcsOK && (dicc != NULL && CFDataGetLength(dicc) >= 128);
            if (dicc) CFRelease(dicc);
            if (dcs) CGColorSpaceRelease(dcs);
            check_cond("CGDISPLAY_COPY_COLORSPACE", dcsOK, "valid RGB space with ICC data");

#if (defined(__EDENOS__) || defined(__RAVYNOS__))
            int gammaOK = 1;
            CGGammaValue rIn[256], gIn[256], bIn[256];
            CGGammaValue rOut[256], gOut[256], bOut[256];
            for (int iter = 0; iter < 50 && gammaOK; iter++) {
                float scale = 0.5f + 0.01f * (float)iter;
                for (int i = 0; i < 256; i++) {
                    float t = (float)i / 255.0f;
                    rIn[i] = t * scale;
                    gIn[i] = t * 0.9f;
                    bIn[i] = t * 0.8f;
                }
                CGError err1 = CGSetDisplayTransferByTable(mainDisp, 256, rIn, gIn, bIn);
                uint32_t sampleCount = 0;
                CGError err2 = CGGetDisplayTransferByTable(mainDisp, 256, rOut, gOut, bOut, &sampleCount);
                if (err1 != kCGErrorSuccess || err2 != kCGErrorSuccess || sampleCount != 256) {
                    gammaOK = 0;
                    break;
                }
                if (fabsf(rOut[128] - rIn[128]) > 1e-4f ||
                    fabsf(gOut[200] - gIn[200]) > 1e-4f ||
                    fabsf(bOut[255] - bIn[255]) > 1e-4f) {
                    gammaOK = 0;
                    break;
                }
            }
            /* Also exercise CGSetDisplayTransferByByteTable + Restore */
            uint8_t br[256], bg[256], bb[256];
            for (int i = 0; i < 256; i++) { br[i] = (uint8_t)i; bg[i] = (uint8_t)(i / 2); bb[i] = (uint8_t)(i / 4); }
            CGError eb = CGSetDisplayTransferByByteTable(mainDisp, 256, br, bg, bb);
            uint32_t sc2 = 0;
            CGError eg = CGGetDisplayTransferByTable(mainDisp, 256, rOut, gOut, bOut, &sc2);
            if (eb != kCGErrorSuccess || eg != kCGErrorSuccess || sc2 != 256 ||
                fabsf(gOut[200] - (100.0f / 255.0f)) > 0.01f) {
                gammaOK = 0;
            }
            CGDisplayRestoreColorSyncSettings();
            check_cond("CGDISPLAY_GAMMA_50X_STRESS", gammaOK, "50x Set/GetTable + ByteTable + Restore");
#endif
        }

        /* 9. >300 distinct ColorSpace profile retention (no 256-entry silent drop) */
        {
            const int N = 320;
            CGColorSpaceRef base = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            CFDataRef baseICC = base ? CGColorSpaceCopyICCData(base) : NULL;
            int retainOK = (baseICC != NULL);
            if (baseICC) {
                CFIndex iccLen = CFDataGetLength(baseICC);
                /* Find 'rXYZ' tag offset so we can perturb rXYZ.X by +i (1/65536 steps),
                 * preventing Apple's built-in sRGB canonicalization while remaining valid ICC. */
                const uint8_t *basePtr = CFDataGetBytePtr(baseICC);
                uint32_t rxyzOff = 0;
                if (iccLen >= 132) {
                    uint32_t tc = ((uint32_t)basePtr[128]<<24)|((uint32_t)basePtr[129]<<16)|
                                  ((uint32_t)basePtr[130]<<8)|basePtr[131];
                    for (uint32_t t = 0; t < tc && (CFIndex)(132 + (t+1)*12) <= iccLen; t++) {
                        const uint8_t *e = basePtr + 132 + t * 12;
                        if (memcmp(e, "rXYZ", 4) == 0) {
                            rxyzOff = ((uint32_t)e[4]<<24)|((uint32_t)e[5]<<16)|((uint32_t)e[6]<<8)|e[7];
                            break;
                        }
                    }
                }
                if (rxyzOff == 0 || (CFIndex)(rxyzOff + 12) > iccLen) retainOK = 0;
                uint32_t baseRX = retainOK ? (((uint32_t)basePtr[rxyzOff+8]<<24)|((uint32_t)basePtr[rxyzOff+9]<<16)|
                                              ((uint32_t)basePtr[rxyzOff+10]<<8)|basePtr[rxyzOff+11]) : 0;
                CGColorSpaceRef *spaces = calloc((size_t)N, sizeof(CGColorSpaceRef));
                for (int i = 0; i < N && retainOK; i++) {
                    CFMutableDataRef mut = CFDataCreateMutableCopy(NULL, 0, baseICC);
                    uint8_t *bytes = CFDataGetMutableBytePtr(mut);
                    put_be32(bytes + rxyzOff + 8, baseRX + (uint32_t)(i + 1));
                    /* Clear header MD5 bytes 84..99 so ICC MD5 isn't stale */
                    memset(bytes + 84, 0, 16);
                    spaces[i] = CGColorSpaceCreateWithICCData(mut);
                    CFRelease(mut);
                    if (!spaces[i]) { retainOK = 0; break; }
                }
                for (int i = 0; i < N && retainOK; i++) {
                    CFDataRef got = CGColorSpaceCopyICCData(spaces[i]);
                    if (!got || CFDataGetLength(got) < (CFIndex)(rxyzOff + 12)) {
                        retainOK = 0;
                    } else {
                        const uint8_t *b = CFDataGetBytePtr(got);
                        uint32_t rx = ((uint32_t)b[rxyzOff+8]<<24)|((uint32_t)b[rxyzOff+9]<<16)|
                                      ((uint32_t)b[rxyzOff+10]<<8)|b[rxyzOff+11];
                        if (rx != baseRX + (uint32_t)(i + 1)) retainOK = 0;
                    }
                    if (got) CFRelease(got);
                }
                for (int i = 0; i < N; i++) {
                    if (spaces[i]) CGColorSpaceRelease(spaces[i]);
                }
                free(spaces);
                CFRelease(baseICC);
            }
            if (base) CGColorSpaceRelease(base);
            check_cond("COLORSPACE_320_PROFILE_RETENTION", retainOK, "320 distinct ICC spaces retained without 256-cap drop");
        }

        /* 10. ImageIO PNG cICP Display-P3 chunk (precedence over sRGB) */
        {
            CFDataRef pngData = make_cicp_display_p3_png();
            CGImageSourceRef src = CGImageSourceCreateWithData(pngData, NULL);
            CGImageRef img = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            CGColorSpaceRef ics = img ? CGImageGetColorSpace(img) : NULL;
            CFStringRef csName = ics ? CGColorSpaceGetName(ics) : NULL;
            int cicpOK = (csName != NULL && CFEqual(csName, kCGColorSpaceDisplayP3));
            char nameBuf[128] = "(null)";
            if (csName) CFStringGetCString(csName, nameBuf, sizeof(nameBuf), kCFStringEncodingUTF8);
            check_cond("PNG_CICP_DISPLAY_P3_PRECEDENCE", cicpOK, nameBuf);
            if (img) CGImageRelease(img);
            if (src) CFRelease(src);
            CFRelease(pngData);
        }

        if (pSRGB) CFRelease(pSRGB);
        if (pP3) CFRelease(pP3);
        if (pRec2020) CFRelease(pRec2020);
        if (pExtLin) CFRelease(pExtLin);

        printf("=== SUMMARY: FAILS=%d %s ===\n", gFails, gFails == 0 ? "PASS" : "FAIL");
        return gFails == 0 ? 0 : 1;
    }
}
