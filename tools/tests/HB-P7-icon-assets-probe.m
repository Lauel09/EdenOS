/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P7-icon-assets-probe.m -- Phase 7 P7-T5 Icon & Assets.car Verification Probe.
 *
 * Runs on both Host macOS (--host-mode, emits golden CRCs) and EdenOS guests
 * (arm64 HVF + amd64 TCG, verifies exact parity against Host macOS golden CRCs).
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#ifndef HOST_MODE
#import <CoreUI/CoreUI.h>
#include "LaunchServices.h"
#endif

static int g_fails = 0;

static void check_pass(const char *name, const char *detail)
{
    printf("CHECK %s: PASS (%s)\n", name, detail ? detail : "ok");
    fflush(stdout);
}

static void check_fail(const char *name, const char *detail)
{
    printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
    fflush(stdout);
    g_fails++;
}

typedef struct {
    size_t w;
    size_t h;
    uint32_t crc;
    size_t non_blank;
    size_t non_zero_alpha;
} img_metrics_t;

static BOOL measure_cgimage(CGImageRef img, img_metrics_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!img) return NO;
    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (w == 0 || h == 0) return NO;

    size_t bpr = w * 4;
    uint8_t *buf = (uint8_t *)calloc(h, bpr);
    if (!buf) return NO;

    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = cs ? CGBitmapContextCreate(
        buf, w, h, 8, bpr, cs,
        (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big)) : NULL;
    if (cs) CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return NO;
    }

    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
    CGContextRelease(ctx);

    size_t nb = 0, na = 0;
    for (size_t i = 0; i < w * h; i++) {
        uint8_t r = buf[i * 4 + 0];
        uint8_t g = buf[i * 4 + 1];
        uint8_t b = buf[i * 4 + 2];
        uint8_t a = buf[i * 4 + 3];
        if (a > 0) na++;
        if (a > 0 && (r || g || b)) nb++;
    }

    out->w = w;
    out->h = h;
    out->crc = (uint32_t)crc32(0L, buf, (uInt)(h * bpr));
    out->non_blank = nb;
    out->non_zero_alpha = na;
    free(buf);
    return YES;
}

static NSMutableDictionary *load_ref_map(const char *path)
{
    NSMutableDictionary *map = [NSMutableDictionary dictionary];
    if (!path || !path[0]) return map;
    FILE *f = fopen(path, "r");
    if (!f) return map;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char k[256], v[256];
        if (sscanf(line, "REF %255s %255s", k, v) == 2) {
            [map setObject:[NSString stringWithUTF8String:v]
                    forKey:[NSString stringWithUTF8String:k]];
        }
    }
    fclose(f);
    return map;
}

static void emit_ref(FILE *f, const char *key, const char *val)
{
    if (f) {
        fprintf(f, "REF %s %s\n", key, val);
        fflush(f);
    }
}

static BOOL check_ref_match(NSDictionary *refs, const char *key, const char *got)
{
    NSString *exp = [refs objectForKey:[NSString stringWithUTF8String:key]];
    if (!exp) return YES;
    return [exp isEqualToString:[NSString stringWithUTF8String:got]];
}

static void test_icns_file(const char *checkName, const char *prefix,
                           const char *path, size_t expectedMinCount,
                           BOOL checkDPI, NSDictionary *refs, FILE *refOut)
{
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path, (CFIndex)strlen(path), false);
    if (!url) {
        check_fail(checkName, "invalid URL");
        return;
    }
    CGImageSourceRef src = CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (!src) {
        check_fail(checkName, "CGImageSourceCreateWithURL returned NULL");
        return;
    }

    CFStringRef uti = CGImageSourceGetType(src);
    if (!uti || !CFEqual(uti, CFSTR("com.apple.icns"))) {
        check_fail(checkName, "UTI != com.apple.icns");
        CFRelease(src);
        return;
    }

    size_t count = CGImageSourceGetCount(src);
    char cntStr[32];
    snprintf(cntStr, sizeof(cntStr), "%zu", count);
    char cntKey[128];
    snprintf(cntKey, sizeof(cntKey), "%s_COUNT", prefix);
    emit_ref(refOut, cntKey, cntStr);

    if (count < expectedMinCount) {
        char msg[128];
        snprintf(msg, sizeof(msg), "count=%zu < %zu", count, expectedMinCount);
        check_fail(checkName, msg);
        CFRelease(src);
        return;
    }
    if (!check_ref_match(refs, cntKey, cntStr)) {
        char msg[128];
        snprintf(msg, sizeof(msg), "count=%zu != host ref", count);
        check_fail(checkName, msg);
        CFRelease(src);
        return;
    }

    int bad = 0;
    int retinaCount = 0;
    for (size_t i = 0; i < count; i++) {
        CFDictionaryRef props = CGImageSourceCopyPropertiesAtIndex(src, i, NULL);
        int pw = 0, ph = 0, dpiW = 0, dpiH = 0;
        if (props) {
            CFNumberRef n;
            if ((n = (CFNumberRef)CFDictionaryGetValue(props, kCGImagePropertyPixelWidth)))
                CFNumberGetValue(n, kCFNumberIntType, &pw);
            if ((n = (CFNumberRef)CFDictionaryGetValue(props, kCGImagePropertyPixelHeight)))
                CFNumberGetValue(n, kCFNumberIntType, &ph);
            if ((n = (CFNumberRef)CFDictionaryGetValue(props, kCGImagePropertyDPIWidth)))
                CFNumberGetValue(n, kCFNumberIntType, &dpiW);
            if ((n = (CFNumberRef)CFDictionaryGetValue(props, kCGImagePropertyDPIHeight)))
                CFNumberGetValue(n, kCFNumberIntType, &dpiH);
            CFRelease(props);
        }
        if (dpiW >= 144 && dpiH >= 144) retinaCount++;

        CGImageRef img = CGImageSourceCreateImageAtIndex(src, i, NULL);
        img_metrics_t m;
        BOOL ok = measure_cgimage(img, &m);
        if (img) CGImageRelease(img);

        if (!ok || m.w != (size_t)pw || m.h != (size_t)ph || m.non_blank == 0) {
            printf("  %s[%zu]: FAIL ok=%d dims=%zux%zu prop=%dx%d nonBlank=%zu\n",
                   prefix, i, (int)ok, m.w, m.h, pw, ph, m.non_blank);
            bad++;
            continue;
        }

        char val[128], key[128];
        snprintf(key, sizeof(key), "%s_REP_%zu", prefix, i);
        snprintf(val, sizeof(val), "%zux%zu:%08x", m.w, m.h, m.crc);
        emit_ref(refOut, key, val);

        BOOL refOk = check_ref_match(refs, key, val);
        printf("  %s[%zu]: %zux%zu dpi=%dx%d nonBlank=%zu crc=%08x%s\n",
               prefix, i, m.w, m.h, dpiW, dpiH, m.non_blank, m.crc,
               refOk ? "" : " [REF_MISMATCH]");
        if (!refOk) bad++;
    }

    CFRelease(src);

    if (checkDPI && retinaCount == 0) {
        check_fail(checkName, "no @2x DPIWidth=144 representations reported");
        return;
    }
    if (bad > 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "%d representation failures", bad);
        check_fail(checkName, msg);
    } else {
        char msg[128];
        snprintf(msg, sizeof(msg), "count=%zu retina=%d all-parity-ok", count, retinaCount);
        check_pass(checkName, msg);
    }
}

static void test_assets_car(const char *carPath, NSDictionary *refs, FILE *refOut, BOOL hostMode)
{
    if (!carPath || !carPath[0]) {
        check_fail("COREUI_ASSETS_CAR_APPICON", "no --car path");
        return;
    }

    NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:carPath]];
    NSError *err = nil;

    CGImageRef img1x = NULL;
    CGImageRef img2x = NULL;
    CGImageRef img256_2x = NULL;

    if (hostMode) {
        /* Host macOS: dynamically query Apple CoreUI CUICatalog */
        dlopen("/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI", RTLD_LAZY | RTLD_GLOBAL);
        Class catCls = NSClassFromString(@"CUICatalog");
        if (!catCls) {
            check_fail("COREUI_ASSETS_CAR_APPICON", "host CUICatalog class unavailable");
            return;
        }
        id cat = [[catCls alloc] performSelector:@selector(initWithURL:error:) withObject:url withObject:(id)&err];
        if (!cat) {
            check_fail("COREUI_ASSETS_CAR_APPICON", "host CUICatalog initWithURL failed");
            return;
        }
        if ([cat respondsToSelector:@selector(imagesWithName:)]) {
            NSArray *imgs = [cat performSelector:@selector(imagesWithName:) withObject:@"AppIcon"];
            for (id ni in imgs) {
                if (![ni respondsToSelector:@selector(image)]) continue;
                CGImageRef cg = (CGImageRef)[ni performSelector:@selector(image)];
                if (!cg) continue;
                size_t w = CGImageGetWidth(cg);
                size_t h = CGImageGetHeight(cg);
                if (w == 128 && h == 128 && !img1x) img1x = CGImageRetain(cg);
                else if (w == 256 && h == 256 && !img2x) img2x = CGImageRetain(cg);
                else if (w == 512 && h == 512 && !img256_2x) img256_2x = CGImageRetain(cg);
            }
        }
        [cat release];
    } else {
#ifndef HOST_MODE
        CUICatalog *cat = [[CUICatalog alloc] initWithURL:url error:&err];
        if (!cat) {
            check_fail("COREUI_ASSETS_CAR_APPICON", "EdenOS CUICatalog initWithURL failed");
            return;
        }
        CUINamedImage *ni1 = [cat iconImageWithName:@"AppIcon" scaleFactor:1.0 pointSize:128.0];
        CUINamedImage *ni2 = [cat iconImageWithName:@"AppIcon" scaleFactor:2.0 pointSize:128.0];
        CUINamedImage *ni3 = [cat imageWithName:@"AppIcon" scaleFactor:2.0 desiredSize:CGSizeMake(256.0, 256.0)];
        CUINamedImage *niDefault = [cat imageWithName:@"AppIcon" scaleFactor:1.0];
        if (!niDefault || niDefault.pixelWidth == 0) {
            check_fail("COREUI_ASSETS_CAR_APPICON", "imageWithName:scaleFactor: returned non-bitmap/empty");
            [cat release];
            return;
        }
        img1x = ni1 ? [ni1 createCGImage] : NULL;
        img2x = ni2 ? [ni2 createCGImage] : NULL;
        img256_2x = ni3 ? [ni3 createCGImage] : NULL;
        [cat release];
#endif
    }

    img_metrics_t m1, m2, m3;
    BOOL ok1 = measure_cgimage(img1x, &m1);
    BOOL ok2 = measure_cgimage(img2x, &m2);
    BOOL ok3 = measure_cgimage(img256_2x, &m3);
    if (img1x) CGImageRelease(img1x);
    if (img2x) CGImageRelease(img2x);
    if (img256_2x) CGImageRelease(img256_2x);

    char v1[64], v2[64], v3[64];
    snprintf(v1, sizeof(v1), "%zux%zu:%08x", m1.w, m1.h, m1.crc);
    snprintf(v2, sizeof(v2), "%zux%zu:%08x", m2.w, m2.h, m2.crc);
    snprintf(v3, sizeof(v3), "%zux%zu:%08x", m3.w, m3.h, m3.crc);
    emit_ref(refOut, "CAR_APPICON_128_1X", v1);
    emit_ref(refOut, "CAR_APPICON_128_2X", v2);
    emit_ref(refOut, "CAR_APPICON_256_2X", v3);

    printf("  CAR AppIcon 128@1x: %s nonBlank=%zu\n", v1, m1.non_blank);
    printf("  CAR AppIcon 128@2x: %s nonBlank=%zu\n", v2, m2.non_blank);
    printf("  CAR AppIcon 256@2x: %s nonBlank=%zu\n", v3, m3.non_blank);

    BOOL dimsOk = ok1 && ok2 && ok3 &&
                  m1.w == 128 && m1.h == 128 && m1.non_blank > 0 &&
                  m2.w == 256 && m2.h == 256 && m2.non_blank > 0 &&
                  m3.w == 512 && m3.h == 512 && m3.non_blank > 0 &&
                  (m1.crc != m2.crc);

    BOOL parityOk = check_ref_match(refs, "CAR_APPICON_128_1X", v1) &&
                    check_ref_match(refs, "CAR_APPICON_128_2X", v2) &&
                    check_ref_match(refs, "CAR_APPICON_256_2X", v3);

    if (!dimsOk) {
        check_fail("COREUI_ASSETS_CAR_APPICON", "invalid @1x/@2x dimensions or blank pixels");
    } else if (!parityOk) {
        check_fail("COREUI_ASSETS_CAR_APPICON", "pixel CRC mismatch vs host macOS");
    } else {
        check_pass("COREUI_ASSETS_CAR_APPICON", "128@1x=128px 128@2x=256px 256@2x=512px parity-ok");
    }
}

static void test_launchservices(const char *appIcnsPath, const char *appCarPath,
                                const char *appGenericPath, BOOL hostMode)
{
    if (hostMode) {
        check_pass("LAUNCHSERVICES_ICON_CACHE", "host-mode-baseline-only");
        return;
    }

#ifndef HOST_MODE
    LSClearIconCache();

    /* 1. .icns-based bundle (Alacritty.app) */
    CFURLRef uIcns = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)appIcnsPath, (CFIndex)strlen(appIcnsPath), true);
    LSIconResolveInfo info1, info2;
    CGImageRef img1 = LSCopyIconForBundleURLWithInfo(uIcns, 64.0, 2.0, &info1);
    CGImageRef img2 = LSCopyIconForBundleURLWithInfo(uIcns, 64.0, 2.0, &info2);
    CFRelease(uIcns);

    img_metrics_t mi1, mi2;
    BOOL ok1 = measure_cgimage(img1, &mi1);
    BOOL ok2 = measure_cgimage(img2, &mi2);
    if (img1) CGImageRelease(img1);
    if (img2) CGImageRelease(img2);

    printf("  LS icns-app call1: src=%d hit=%d dims=%zux%zu crc=%08x\n",
           (int)info1.sourceKind, (int)info1.cacheHit, mi1.w, mi1.h, mi1.crc);
    printf("  LS icns-app call2: src=%d hit=%d dims=%zux%zu crc=%08x\n",
           (int)info2.sourceKind, (int)info2.cacheHit, mi2.w, mi2.h, mi2.crc);

    BOOL icnsOk = ok1 && ok2 &&
                  info1.sourceKind == kLSIconSourceIconFile && !info1.cacheHit &&
                  info2.sourceKind == kLSIconSourceIconFile && info2.cacheHit &&
                  mi1.w == 128 && mi1.h == 128 && mi1.non_blank > 0 &&
                  mi1.crc == mi2.crc;

    /* 2. Assets.car-based bundle */
    CFURLRef uCar = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)appCarPath, (CFIndex)strlen(appCarPath), true);
    LSIconResolveInfo c1, c2, c3, c4;
    CGImageRef ci1 = LSCopyIconForBundleURLWithInfo(uCar, 128.0, 1.0, &c1);
    CGImageRef ci2 = LSCopyIconForBundleURLWithInfo(uCar, 128.0, 1.0, &c2);
    CGImageRef ci3 = LSCopyIconForBundleURLWithInfo(uCar, 128.0, 2.0, &c3);
    CGImageRef ci4 = LSCopyIconForBundleURLWithInfo(uCar, 128.0, 2.0, &c4);
    CFRelease(uCar);

    img_metrics_t mc1, mc2, mc3, mc4;
    BOOL cok1 = measure_cgimage(ci1, &mc1);
    BOOL cok2 = measure_cgimage(ci2, &mc2);
    BOOL cok3 = measure_cgimage(ci3, &mc3);
    BOOL cok4 = measure_cgimage(ci4, &mc4);
    if (ci1) CGImageRelease(ci1);
    if (ci2) CGImageRelease(ci2);
    if (ci3) CGImageRelease(ci3);
    if (ci4) CGImageRelease(ci4);

    printf("  LS car-app 128@1x: src=%d hit1=%d hit2=%d dims=%zux%zu crc=%08x\n",
           (int)c1.sourceKind, (int)c1.cacheHit, (int)c2.cacheHit, mc1.w, mc1.h, mc1.crc);
    printf("  LS car-app 128@2x: src=%d hit1=%d hit2=%d dims=%zux%zu crc=%08x\n",
           (int)c3.sourceKind, (int)c3.cacheHit, (int)c4.cacheHit, mc3.w, mc3.h, mc3.crc);

    BOOL carOk = cok1 && cok2 && cok3 && cok4 &&
                 c1.sourceKind == kLSIconSourceAssetsCar && !c1.cacheHit && c2.cacheHit &&
                 c3.sourceKind == kLSIconSourceAssetsCar && !c3.cacheHit && c4.cacheHit &&
                 mc1.w == 128 && mc1.h == 128 && mc1.crc == mc2.crc &&
                 mc3.w == 256 && mc3.h == 256 && mc3.crc == mc4.crc;

    /* 3. Generic fallback bundle */
    CFURLRef uGen = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)appGenericPath, (CFIndex)strlen(appGenericPath), true);
    LSIconResolveInfo g1;
    CGImageRef gi1 = LSCopyIconForBundleURLWithInfo(uGen, 64.0, 1.0, &g1);
    CFRelease(uGen);
    img_metrics_t mg1;
    BOOL gok = measure_cgimage(gi1, &mg1);
    if (gi1) CGImageRelease(gi1);

    printf("  LS generic-app: src=%d dims=%zux%zu nonBlank=%zu\n",
           (int)g1.sourceKind, mg1.w, mg1.h, mg1.non_blank);
    BOOL genOk = gok && g1.sourceKind == kLSIconSourceGeneric &&
                 mg1.w == 64 && mg1.h == 64 && mg1.non_blank > 0;

    if (icnsOk && carOk && genOk) {
        check_pass("LAUNCHSERVICES_ICON_CACHE", "icns+car+generic+lru-hits-ok");
    } else {
        char msg[128];
        snprintf(msg, sizeof(msg), "icnsOk=%d carOk=%d genOk=%d", (int)icnsOk, (int)carOk, (int)genOk);
        check_fail("LAUNCHSERVICES_ICON_CACHE", msg);
    }
#endif
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        const char *icnsPath = NULL;
        const char *alacrittyPath = NULL;
        const char *carPath = NULL;
        const char *appIcnsPath = NULL;
        const char *appCarPath = NULL;
        const char *appGenericPath = NULL;
        const char *refInPath = NULL;
        const char *refOutPath = NULL;
        BOOL hostMode = NO;

        for (int i = 1; i < argc; i++) {
            if (!strcmp(argv[i], "--icns") && i + 1 < argc) icnsPath = argv[++i];
            else if (!strcmp(argv[i], "--alacritty") && i + 1 < argc) alacrittyPath = argv[++i];
            else if (!strcmp(argv[i], "--car") && i + 1 < argc) carPath = argv[++i];
            else if (!strcmp(argv[i], "--app-icns") && i + 1 < argc) appIcnsPath = argv[++i];
            else if (!strcmp(argv[i], "--app-car") && i + 1 < argc) appCarPath = argv[++i];
            else if (!strcmp(argv[i], "--app-generic") && i + 1 < argc) appGenericPath = argv[++i];
            else if (!strcmp(argv[i], "--ref-in") && i + 1 < argc) refInPath = argv[++i];
            else if (!strcmp(argv[i], "--ref-out") && i + 1 < argc) refOutPath = argv[++i];
            else if (!strcmp(argv[i], "--host-mode")) hostMode = YES;
        }

        NSDictionary *refs = load_ref_map(refInPath);
        FILE *refOut = refOutPath ? fopen(refOutPath, "w") : NULL;

        printf("=== HB-P7-icon-assets-probe (%s) ===\n", hostMode ? "host" : "guest");

        if (icnsPath) {
            test_icns_file("ICNS_SYNTHETIC_MULTI_REP", "SYNTH", icnsPath, 9, !hostMode, refs, refOut);
        } else {
            check_fail("ICNS_SYNTHETIC_MULTI_REP", "missing --icns");
        }

        if (alacrittyPath) {
            test_icns_file("ICNS_ALACRITTY_REAL", "ALACRITTY", alacrittyPath, 10, !hostMode, refs, refOut);
        } else {
            check_fail("ICNS_ALACRITTY_REAL", "missing --alacritty");
        }

        test_assets_car(carPath, refs, refOut, hostMode);
        test_launchservices(appIcnsPath, appCarPath, appGenericPath, hostMode);

        if (refOut) fclose(refOut);

        printf("=== SUMMARY: FAILS=%d %s ===\n", g_fails, g_fails == 0 ? "PASS" : "FAIL");
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
