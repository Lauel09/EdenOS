/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>

#include <HarmonyShellUI/HSUICanvas.h>
#include <HarmonyShellUI/HSUIControls.h>
#include <HarmonyShellUI/HSUITheme.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Base class stub so the real PrivateFrameworks/CoreUI/CoreUISymbols.m category links on host. */
@interface CUICatalog : NSObject
@end
@implementation CUICatalog
@end

static bool write_bgra_png(const char *path, const uint8_t *pixels, int widthPx, int heightPx,
                           size_t bytesPerRow) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (!cs) {
        return false;
    }
    CGDataProviderRef provider =
        CGDataProviderCreateWithData(NULL, pixels, bytesPerRow * (size_t)heightPx, NULL);
    if (!provider) {
        CGColorSpaceRelease(cs);
        return false;
    }

    CGBitmapInfo info =
        (CGBitmapInfo)kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaPremultipliedFirst;
    CGImageRef img = CGImageCreate((size_t)widthPx, (size_t)heightPx, 8, 32, bytesPerRow, cs, info,
                                   provider, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(cs);
    if (!img) {
        return false;
    }

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path,
                                                           (CFIndex)strlen(path), false);
    if (!url) {
        CGImageRelease(img);
        return false;
    }

    CGImageDestinationRef dest = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL);
    CFRelease(url);
    if (!dest) {
        CGImageRelease(img);
        return false;
    }

    CGImageDestinationAddImage(dest, img, NULL);
    bool ok = CGImageDestinationFinalize(dest);
    CFRelease(dest);
    CGImageRelease(img);
    return ok;
}

static bool render_variant(const char *outDir, CUIHarmonyThemeFamily family,
                           CUIHarmonyAppearance appearance, double scale, const char *tag) {
    HSUITheme theme;
    bool loaded = HSUIThemeLoadFor(family, appearance, CUIHarmonyAccentTeal, false, false, &theme);
    if (!loaded || !theme.valid) {
        fprintf(stderr, "FAIL: HSUIThemeLoadFor failed for %s\n", tag);
        return false;
    }

    HSUITextFieldState pwField;
    if (!HSUITextFieldInit(&pwField, true, 64, NULL)) {
        fprintf(stderr, "FAIL: HSUITextFieldInit failed\n");
        return false;
    }
    const char *pwSample = "hunter2!";
    assert(HSUITextFieldInsertText(&pwField, pwSample, strlen(pwSample)));

    HSUIPopoverItem items[10];
    memset(items, 0, sizeof(items));

    items[0].kind = HSUIControlKindHeader;
    items[0].itemId = 1;
    items[0].label = "Wi-Fi";
    items[0].symbolName = "wifi";
    items[0].enabled = true;

    items[1].kind = HSUIControlKindSwitch;
    items[1].itemId = 2;
    items[1].label = "Wi-Fi Enabled";
    items[1].symbolName = "wifi";
    items[1].enabled = true;
    items[1].checked = true;

    items[2].kind = HSUIControlKindSlider;
    items[2].itemId = 3;
    items[2].label = "Output Volume";
    items[2].secondaryText = "68%";
    items[2].symbolName = "speaker.2.fill";
    items[2].enabled = true;
    items[2].sliderMin = 0.0;
    items[2].sliderMax = 1.0;
    items[2].sliderValue = 0.68;

    items[3].kind = HSUIControlKindSeparator;
    items[3].itemId = 4;

    items[4].kind = HSUIControlKindMenuRow;
    items[4].itemId = 5;
    items[4].label = "Studio Fiber 5G";
    items[4].shortcutText = "⌘1";
    items[4].symbolName = "wifi";
    items[4].enabled = true;
    items[4].checked = true;

    items[5].kind = HSUIControlKindMenuRow;
    items[5].itemId = 6;
    items[5].label = "Guest Network With Very Long Conference Hall Name";
    items[5].symbolName = "wifi";
    items[5].enabled = true;
    items[5].hasSubmenu = true;

    items[6].kind = HSUIControlKindMenuRow;
    items[6].itemId = 7;
    items[6].label = "Network Settings...";
    items[6].shortcutText = "⌘,";
    items[6].symbolName = "gear";
    items[6].enabled = true;

    items[7].kind = HSUIControlKindMenuRow;
    items[7].itemId = 8;
    items[7].label = "Diagnostics Unavailable";
    items[7].symbolName = "bluetooth";
    items[7].enabled = false;

    items[8].kind = HSUIControlKindSeparator;
    items[8].itemId = 9;

    items[9].kind = HSUIControlKindTextField;
    items[9].itemId = 10;
    items[9].label = "Password";
    items[9].placeholder = "Enter password";
    items[9].enabled = true;
    items[9].textField = &pwField;

    HSUILayoutResult layout;
    if (!HSUIPopoverLayoutCompute(&theme, HM_SHELL_SURFACE_POPOVER, 312.0, items, 10, &layout)) {
        fprintf(stderr, "FAIL: HSUIPopoverLayoutCompute failed for %s\n", tag);
        HSUITextFieldDestroy(&pwField);
        return false;
    }

    const double marginPt = 20.0;
    const double totalWPt = layout.widthPt + 2.0 * marginPt;
    const double totalHPt = layout.totalHeightPt + 2.0 * marginPt;
    const int32_t widthPx = (int32_t)llround(totalWPt * scale);
    const int32_t heightPx = (int32_t)llround(totalHPt * scale);
    const size_t bytesPerRow = (size_t)widthPx * 4u;
    uint8_t *pixels = (uint8_t *)calloc(bytesPerRow * (size_t)heightPx, 1u);
    if (!pixels) {
        HSUITextFieldDestroy(&pwField);
        return false;
    }

    HSUICanvas canvas;
    if (!HSUICanvasInit(&canvas, pixels, widthPx, heightPx, bytesPerRow, scale)) {
        free(pixels);
        HSUITextFieldDestroy(&pwField);
        return false;
    }

    /* Frame popover over theme underPageBackground so edges/corners are visible. */
    HSUIColor bg = theme.palette.underPageBackground;
    double shift = theme.dark ? -0.05 : -0.06;
    uint8_t br = (uint8_t)llround(fmax(0.0, fmin(1.0, bg.r + shift)) * 255.0);
    uint8_t bgc = (uint8_t)llround(fmax(0.0, fmin(1.0, bg.g + shift)) * 255.0);
    uint8_t bb = (uint8_t)llround(fmax(0.0, fmin(1.0, bg.b + shift)) * 255.0);
    HSUICanvasClear(&canvas, HSUIColorFromRGBA8(br, bgc, bb, 255));

    const int32_t popWPx = (int32_t)llround(layout.widthPt * scale);
    const int32_t popHPx = (int32_t)llround(layout.totalHeightPt * scale);
    const size_t popBpr = (size_t)popWPx * 4u;
    uint8_t *popPixels = (uint8_t *)calloc(popBpr * (size_t)popHPx, 1u);
    if (!popPixels) {
        free(pixels);
        HSUITextFieldDestroy(&pwField);
        return false;
    }

    HSUICanvas popCanvas;
    assert(HSUICanvasInit(&popCanvas, popPixels, popWPx, popHPx, popBpr, scale));

    HSUIControlsState istate;
    HSUIControlsStateInit(&istate);
    istate.hoveredIndex = 4; /* Highlight "Studio Fiber 5G" */
    istate.focusedIndex = 9; /* Focus Password field with visible caret & ring */

    assert(HSUIControlsDraw(&popCanvas, &theme, items, &layout, &istate));

    HSUICanvasBlitPremulBGRA(&canvas,
                             HSUIRectMake(marginPt, marginPt, layout.widthPt, layout.totalHeightPt),
                             popPixels, popWPx, popHPx, popBpr, 1.0);

    char outPath[1024];
    snprintf(outPath, sizeof(outPath), "%s/hsui_%s.png", outDir, tag);
    bool wrote = write_bgra_png(outPath, pixels, widthPx, heightPx, bytesPerRow);

    free(popPixels);
    free(pixels);
    HSUITextFieldDestroy(&pwField);

    if (!wrote) {
        fprintf(stderr, "FAIL: write_bgra_png failed for %s\n", outPath);
        return false;
    }
    printf("RENDERED %s (%dx%d px @ %.1fx)\n", outPath, widthPx, heightPx, scale);
    return true;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        const char *outDir =
            (argc > 1 && argv[1][0] != '\0')
                ? argv[1]
                : "/Users/ariya/eden-os/tracks/shell-ui/build/evidence/hsui-renders";
        (void)mkdir(outDir, 0755);

        /* Ensure we use the REAL CoreUISymbols provider (never a test fake). */
        HSUICanvasSetSymbolProvider(NULL, NULL);

        const struct {
            CUIHarmonyThemeFamily family;
            const char *familyTag;
        } families[2] = {
            {CUIHarmonyThemeFamilyModern, "modern"},
            {CUIHarmonyThemeFamilyClassic, "classic"},
        };

        const struct {
            CUIHarmonyAppearance appearance;
            const char *appTag;
        } appearances[2] = {
            {CUIHarmonyAppearanceLight, "light"},
            {CUIHarmonyAppearanceDark, "dark"},
        };

        const struct {
            double scale;
            const char *scaleTag;
        } scales[3] = {
            {1.0, "1x"},
            {1.5, "1_5x"},
            {2.0, "2x"},
        };

        int count = 0;
        for (int f = 0; f < 2; ++f) {
            for (int a = 0; a < 2; ++a) {
                for (int s = 0; s < 3; ++s) {
                    char tag[64];
                    snprintf(tag, sizeof(tag), "%s_%s_%s", families[f].familyTag,
                             appearances[a].appTag, scales[s].scaleTag);
                    if (!render_variant(outDir, families[f].family, appearances[a].appearance,
                                        scales[s].scale, tag)) {
                        return 1;
                    }
                    count++;
                }
            }
        }
        printf("PASS hsui_render_matrix: %d/12 variants rendered\n", count);
    }
    return 0;
}
