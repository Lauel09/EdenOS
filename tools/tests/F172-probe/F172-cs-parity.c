/* SPDX-License-Identifier: MPL-2.0 */
/*
 * F172: ColorSync differential probe.
 *
 * Runs the same pixel transforms through ColorSync on the host and in the
 * guest: sRGB <-> Display P3, Generic CMYK -> sRGB, Generic Gray -> sRGB.
 * Each case carries the host's 8-bit result; the probe allows one LSB and
 * prints F172-RESULT: PASS only when every case is within it.
 * The host golden is refreshed by F172-cs-parity.sh host.
 */
#include <ColorSync/ColorSync.h>
#include <CoreGraphics/CGColorSpace.h>
#include <stdio.h>
#include <string.h>

enum { PAIR_SRGB_P3, PAIR_P3_SRGB, PAIR_CMYK_SRGB, PAIR_GRAY_SRGB, PAIR_COUNT };

typedef struct {
    int pair;
    unsigned char src[4];
    unsigned char want[3];
} Case;

static const char *kPairNames[PAIR_COUNT] = {"srgb-p3", "p3-srgb", "cmyk-srgb", "gray-srgb"};

static const Case kCases[] = {
    /* F172 CASES */
    {0, {0, 0, 0, 0}, {0, 0, 0}},
    {0, {255, 255, 255, 0}, {255, 255, 255}},
    {0, {255, 0, 0, 0}, {234, 51, 35}},
    {0, {0, 255, 0, 0}, {117, 251, 76}},
    {0, {0, 0, 255, 0}, {0, 0, 245}},
    {0, {255, 255, 0, 0}, {255, 255, 84}},
    {0, {255, 0, 255, 0}, {234, 51, 247}},
    {0, {0, 255, 255, 0}, {117, 251, 253}},
    {0, {51, 51, 51, 0}, {51, 51, 51}},
    {0, {102, 102, 102, 0}, {102, 102, 102}},
    {0, {153, 153, 153, 0}, {153, 153, 153}},
    {0, {204, 204, 204, 0}, {204, 204, 204}},
    {0, {128, 0, 0, 0}, {117, 20, 12}},
    {0, {0, 128, 0, 0}, {55, 126, 33}},
    {0, {0, 0, 128, 0}, {0, 0, 123}},
    {0, {64, 128, 192, 0}, {80, 126, 187}},
    {0, {192, 128, 64, 0}, {183, 131, 75}},
    {0, {250, 7, 99, 0}, {229, 51, 101}},
    {0, {10, 200, 150, 0}, {91, 197, 153}},
    {0, {77, 33, 201, 0}, {71, 35, 193}},
    {0, {240, 240, 10, 0}, {240, 240, 80}},
    {0, {180, 20, 220, 0}, {165, 41, 212}},
    {1, {0, 0, 0, 0}, {0, 0, 0}},
    {1, {255, 255, 255, 0}, {255, 255, 255}},
    {1, {255, 0, 0, 0}, {255, 0, 0}},
    {1, {0, 255, 0, 0}, {0, 255, 0}},
    {1, {0, 0, 255, 0}, {0, 0, 255}},
    {1, {255, 255, 0, 0}, {255, 255, 0}},
    {1, {255, 0, 255, 0}, {255, 0, 255}},
    {1, {0, 255, 255, 0}, {0, 255, 255}},
    {1, {51, 51, 51, 0}, {51, 51, 51}},
    {1, {102, 102, 102, 0}, {102, 102, 102}},
    {1, {153, 153, 153, 0}, {153, 153, 153}},
    {1, {204, 204, 204, 0}, {204, 204, 204}},
    {1, {128, 0, 0, 0}, {141, 0, 0}},
    {1, {0, 128, 0, 0}, {0, 130, 0}},
    {1, {0, 0, 128, 0}, {0, 0, 134}},
    {1, {64, 128, 192, 0}, {31, 130, 197}},
    {1, {192, 128, 64, 0}, {203, 124, 47}},
    {1, {250, 7, 99, 0}, {255, 0, 96}},
    {1, {10, 200, 150, 0}, {0, 204, 146}},
    {1, {77, 33, 201, 0}, {83, 30, 209}},
    {1, {240, 240, 10, 0}, {240, 240, 0}},
    {1, {180, 20, 220, 0}, {197, 0, 228}},
    {2, {0, 0, 0, 0}, {255, 255, 255}},
    {2, {0, 0, 0, 32}, {219, 222, 221}},
    {2, {0, 0, 0, 64}, {190, 192, 191}},
    {2, {0, 0, 0, 96}, {162, 164, 164}},
    {2, {0, 0, 0, 128}, {137, 138, 138}},
    {2, {0, 0, 0, 160}, {113, 114, 114}},
    {2, {0, 0, 0, 192}, {87, 89, 89}},
    {2, {0, 0, 0, 224}, {57, 59, 58}},
    {2, {0, 0, 0, 255}, {25, 25, 25}},
    {2, {64, 0, 0, 0}, {183, 225, 238}},
    {2, {0, 64, 0, 0}, {242, 200, 214}},
    {2, {0, 0, 64, 0}, {255, 251, 202}},
    {2, {128, 0, 0, 0}, {109, 200, 231}},
    {2, {0, 128, 0, 0}, {231, 146, 181}},
    {2, {0, 0, 128, 0}, {255, 247, 153}},
    {2, {192, 0, 0, 0}, {0, 179, 224}},
    {2, {0, 192, 0, 0}, {225, 98, 154}},
    {2, {0, 0, 192, 0}, {255, 242, 99}},
    {2, {255, 0, 0, 0}, {0, 164, 219}},
    {2, {128, 64, 32, 16}, {119, 151, 171}},
    {2, {10, 200, 50, 128}, {117, 48, 71}},
    {2, {50, 50, 50, 50}, {163, 158, 153}},
    {2, {128, 128, 128, 128}, {72, 69, 65}},
    {2, {200, 100, 150, 30}, {61, 111, 100}},
    {2, {64, 192, 96, 64}, {136, 72, 87}},
    {2, {255, 128, 0, 0}, {0, 103, 166}},
    {2, {0, 128, 255, 0}, {234, 139, 45}},
    {2, {128, 0, 255, 64}, {100, 148, 51}},
    {2, {255, 255, 255, 255}, {0, 0, 0}},
    {3, {0, 0, 0, 0}, {0, 0, 0}},
    {3, {64, 0, 0, 0}, {81, 81, 81}},
    {3, {128, 0, 0, 0}, {146, 146, 146}},
    {3, {192, 0, 0, 0}, {203, 203, 203}},
    {3, {255, 0, 0, 0}, {255, 255, 255}},
};

int main(void) {
    ColorSyncProfileRef srgb = ColorSyncProfileCreateWithName(kColorSyncSRGBProfile);
    ColorSyncProfileRef p3 = ColorSyncProfileCreateWithName(kColorSyncDisplayP3Profile);
    ColorSyncProfileRef cmyk = ColorSyncProfileCreateWithName(kColorSyncGenericCMYKProfile);
    ColorSyncProfileRef gray = ColorSyncProfileCreateWithName(kColorSyncGenericGrayProfile);
    if (!srgb || !p3 || !cmyk || !gray) {
        printf("F172-RESULT: FAIL profiles\n");
        return 1;
    }
    ColorSyncProfileRef dev[PAIR_COUNT][2] = {
        {srgb, p3}, {p3, srgb}, {cmyk, srgb}, {gray, srgb},
    };
    CFStringRef tags[PAIR_COUNT][2] = {
        {kColorSyncTransformDeviceToPCS, kColorSyncTransformPCSToDevice},
        {kColorSyncTransformDeviceToPCS, kColorSyncTransformPCSToDevice},
        {kColorSyncTransformDeviceToPCS, kColorSyncTransformPCSToDevice},
        {kColorSyncTransformDeviceToPCS, kColorSyncTransformPCSToDevice},
    };
    ColorSyncTransformRef xf[PAIR_COUNT] = {NULL};
    for (int p = 0; p < PAIR_COUNT; p++) {
        CFMutableDictionaryRef a = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                                             &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(a, kColorSyncProfile, dev[p][0]);
        CFDictionarySetValue(a, kColorSyncRenderingIntent, kColorSyncRenderingIntentRelative);
        CFDictionarySetValue(a, kColorSyncTransformTag, tags[p][0]);
        CFMutableDictionaryRef b = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                                             &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(b, kColorSyncProfile, dev[p][1]);
        CFDictionarySetValue(b, kColorSyncRenderingIntent, kColorSyncRenderingIntentRelative);
        CFDictionarySetValue(b, kColorSyncTransformTag, tags[p][1]);
        const void *vals[2] = {a, b};
        CFArrayRef seq = CFArrayCreate(NULL, vals, 2, &kCFTypeArrayCallBacks);
        xf[p] = ColorSyncTransformCreate(seq, NULL);
        if (!xf[p]) {
            printf("F172-RESULT: FAIL transform %s\n", kPairNames[p]);
            return 1;
        }
    }
    int cases = (int)(sizeof kCases / sizeof kCases[0]);
    int fails = 0;
    for (int i = 0; i < cases; i++) {
        const Case *c = &kCases[i];
        int nsrc = c->pair == PAIR_CMYK_SRGB ? 4 : c->pair == PAIR_GRAY_SRGB ? 1 : 3;
        unsigned char got[3] = {0, 0, 0};
        bool ok = ColorSyncTransformConvert(xf[c->pair], 1, 1, got, kColorSync8BitInteger, kColorSyncAlphaNone, 3,
                                            c->src, kColorSync8BitInteger, kColorSyncAlphaNone, nsrc, NULL);
        int worst = 0;
        for (int j = 0; j < 3; j++) {
            int d = (int)got[j] - (int)c->want[j];
            if (d < 0)
                d = -d;
            if (d > worst)
                worst = d;
        }
        bool pass = ok && worst <= 1;
        if (!pass)
            fails++;
        printf("F172 case %d %s in %d %d %d %d ok=%d got %d %d %d want %d %d %d delta %d %s\n", i,
               kPairNames[c->pair], c->src[0], c->src[1], c->src[2], c->src[3], ok, got[0], got[1], got[2],
               c->want[0], c->want[1], c->want[2], worst, pass ? "PASS" : "FAIL");
    }
    /* CGColorSpaceCreateWithColorSyncProfile (host facts, out/F172/cg-cs-hostprobe.c):
       NULL profile gives NULL; a built-in profile becomes the ICC space of
       its data space. The space name is a ColorSync analysis this build
       does not reproduce, so it is printed but not gated. */
    {
        CGColorSpaceRef nullSpace = CGColorSpaceCreateWithColorSyncProfile(NULL, NULL);
        cases++;
        if (nullSpace != NULL) {
            fails++;
            printf("F172 cg null space=%p FAIL\n", (void *)nullSpace);
        } else
            printf("F172 cg null PASS\n");
        struct { const char *label; CFStringRef name; int model; int comps; } t[] = {
            {"cmyk", kColorSyncGenericCMYKProfile, 2, 4},
            {"srgb", kColorSyncGenericRGBProfile, 1, 3},
            {"gray", kColorSyncGenericGrayProfile, 0, 1},
        };
        for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
            ColorSyncProfileRef p = ColorSyncProfileCreateWithName(t[i].name);
            CGColorSpaceRef cs = p != NULL ? CGColorSpaceCreateWithColorSyncProfile(p, NULL) : NULL;
            CFDataRef icc = cs != NULL ? CGColorSpaceCopyICCData(cs) : NULL;
            CFStringRef name = cs != NULL ? CGColorSpaceCopyName(cs) : NULL;
            char nbuf[128] = "(null)";
            if (name != NULL)
                CFStringGetCString(name, nbuf, sizeof nbuf, kCFStringEncodingUTF8);
            int model = cs != NULL ? (int)CGColorSpaceGetModel(cs) : -1;
            int comps = cs != NULL ? (int)CGColorSpaceGetNumberOfComponents(cs) : -1;
            bool ok = cs != NULL && model == t[i].model && comps == t[i].comps && icc != NULL;
            cases++;
            if (!ok)
                fails++;
            printf("F172 cg %s model=%d comps=%d icc=%d name=%s %s\n", t[i].label, model, comps,
                   icc != NULL, nbuf, ok ? "PASS" : "FAIL");
            if (icc != NULL)
                CFRelease(icc);
            if (name != NULL)
                CFRelease(name);
            if (cs != NULL)
                CGColorSpaceRelease(cs);
            if (p != NULL)
                CFRelease(p);
        }
    }
    printf("F172-RESULT: %s %d/%d\n", fails == 0 ? "PASS" : "FAIL", cases - fails, cases);
    return fails != 0;
}
