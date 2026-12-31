/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for Issue #504: Terminal.app and Console.app have distinct
 * Harmony icon IDs, rendered Harmony vector icons (Modern + Classic), and
 * distinct bundle AppIcon.icns resources.
 */

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "CoreUI.h"
#include "CoreUISymbols.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char *dock_harmony_icon_id(const char *name, const char *bundle_id);

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: %s\n", (msg));                                                  \
            g_failures++;                                                                          \
        }                                                                                          \
    } while (0)

static uint32_t *copy_rgba_pixels(CGImageRef img, size_t *out_bytes) {
    if (!img)
        return NULL;
    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (w == 0 || h == 0)
        return NULL;
    size_t bpr = w * 4u;
    size_t total = bpr * h;
    uint32_t *buf = (uint32_t *)calloc(total, 1u);
    if (!buf)
        return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, bpr, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return NULL;
    }
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
    CGContextRelease(ctx);
    if (out_bytes)
        *out_bytes = total;
    return buf;
}

static size_t count_diff_pixels(const uint32_t *a, const uint32_t *b, size_t bytes) {
    if (!a || !b)
        return 0;
    size_t n = bytes / 4u;
    size_t diff = 0;
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i])
            diff++;
    }
    return diff;
}

static void check_icon_id_mapping(void) {
    const char *term = dock_harmony_icon_id("Terminal", "local.terminal");
    const char *alac = dock_harmony_icon_id("Alacritty", "org.alacritty");
    const char *term_by_bid = dock_harmony_icon_id("MyShell", "com.example.terminal");
    const char *cons = dock_harmony_icon_id("Console", "dev.local.ConsoleCatalina");
    const char *cons_by_bid = dock_harmony_icon_id("LogViewer", "com.example.console");

    CHECK(term != NULL && strcmp(term, "terminal") == 0,
          "Terminal maps to Harmony icon id 'terminal'");
    CHECK(alac != NULL && strcmp(alac, "terminal") == 0,
          "Alacritty maps to Harmony icon id 'terminal'");
    CHECK(term_by_bid != NULL && strcmp(term_by_bid, "terminal") == 0,
          "bundle id containing 'terminal' maps to 'terminal'");
    CHECK(cons != NULL && strcmp(cons, "console") == 0,
          "Console maps to Harmony icon id 'console'");
    CHECK(cons_by_bid != NULL && strcmp(cons_by_bid, "console") == 0,
          "bundle id containing 'console' maps to 'console'");
    CHECK(term != NULL && cons != NULL && strcmp(term, cons) != 0,
          "Terminal and Console map to distinct Harmony icon IDs");
}

static void check_harmony_rendering(void) {
    CUIHarmonyThemeFamily families[2] = {CUIHarmonyThemeFamilyModern, CUIHarmonyThemeFamilyClassic};
    const char *fnames[2] = {"Modern", "Classic"};

    for (int i = 0; i < 2; i++) {
        CGImageRef termImg = CUICopyHarmonyAppIcon(CFSTR("terminal"), families[i], 64.0, 2.0);
        CGImageRef consImg = CUICopyHarmonyAppIcon(CFSTR("console"), families[i], 64.0, 2.0);
        CHECK(termImg != NULL,
              i == 0 ? "CUICopyHarmonyAppIcon('terminal', Modern) returns image"
                     : "CUICopyHarmonyAppIcon('terminal', Classic) returns image");
        CHECK(consImg != NULL,
              i == 0 ? "CUICopyHarmonyAppIcon('console', Modern) returns image"
                     : "CUICopyHarmonyAppIcon('console', Classic) returns image");
        if (termImg && consImg) {
            size_t tbytes = 0, cbytes = 0;
            uint32_t *tpix = copy_rgba_pixels(termImg, &tbytes);
            uint32_t *cpix = copy_rgba_pixels(consImg, &cbytes);
            CHECK(tpix != NULL && cpix != NULL && tbytes == cbytes,
                  "rendered terminal and console pixel buffers have matching sizes");
            if (tpix && cpix && tbytes == cbytes) {
                size_t diff = count_diff_pixels(tpix, cpix, tbytes);
                char msg[128];
                snprintf(msg, sizeof(msg),
                         "%s terminal and console icons differ visually (diff=%zu px)",
                         fnames[i], diff);
                CHECK(diff > (tbytes / 4u) / 10u, msg);
            }
            free(tpix);
            free(cpix);
        }
        if (termImg)
            CGImageRelease(termImg);
        if (consImg)
            CGImageRelease(consImg);
    }
}

static void check_bundle_resources(const char *repoRoot) {
    @autoreleasepool {
        NSString *root = [NSString stringWithUTF8String:repoRoot];
        NSString *termPlistPath =
            [root stringByAppendingPathComponent:@"Applications/Terminal/Resources/Info.plist"];
        NSString *termIcnsPath =
            [root stringByAppendingPathComponent:@"Applications/Terminal/Resources/AppIcon.icns"];
        NSString *consIcnsPath =
            [root stringByAppendingPathComponent:@"Applications/Console/Resources/AppIcon.icns"];

        NSDictionary *plist = [NSDictionary dictionaryWithContentsOfFile:termPlistPath];
        CHECK(plist != nil, "Terminal Info.plist parses cleanly");
        CHECK([plist[@"CFBundleIconFile"] isEqualToString:@"AppIcon"],
              "Terminal Info.plist sets CFBundleIconFile=AppIcon");

        NSData *termIcns = [NSData dataWithContentsOfFile:termIcnsPath];
        NSData *consIcns = [NSData dataWithContentsOfFile:consIcnsPath];
        CHECK(termIcns != nil && termIcns.length > 8, "Terminal AppIcon.icns exists and is non-empty");
        CHECK(consIcns != nil && consIcns.length > 8, "Console AppIcon.icns exists and is non-empty");
        if (termIcns && termIcns.length > 8) {
            CHECK(memcmp(termIcns.bytes, "icns", 4) == 0,
                  "Terminal AppIcon.icns has valid 'icns' magic");
        }
        if (termIcns && consIcns) {
            CHECK(![termIcns isEqualToData:consIcns],
                  "Terminal and Console AppIcon.icns differ byte-for-byte");
        }
    }
}

int main(int argc, const char *argv[]) {
    const char *repoRoot = (argc > 1) ? argv[1] : ".";
    check_icon_id_mapping();
    check_harmony_rendering();
    check_bundle_resources(repoRoot);
    printf("dock_terminal_console_icon_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
