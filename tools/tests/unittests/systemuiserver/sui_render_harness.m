/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>

#include "Popups/SUIAppearancePopover.h"
#include "Popups/SUIClockPopover.h"
#include "Popups/SUISoundPopover.h"
#include "Popups/SUIWiFiPopover.h"
#include "SUIStatusStrip.h"

#include <HarmonyShellUI/HSUICanvas.h>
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
    if (!cs)
        return false;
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
    if (!img)
        return false;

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

/* ---- Deterministic mock backends feeding REAL SystemUIServer popovers ---- */

static size_t mock_sound_list(void *ctx, SUISoundDevice *outDevices, size_t maxDevices) {
    (void)ctx;
    if (maxDevices < 2)
        return 0;
    memset(outDevices, 0, sizeof(SUISoundDevice) * 2u);
    outDevices[0].deviceId = 1;
    snprintf(outDevices[0].name, sizeof(outDevices[0].name), "Built-in Output");
    outDevices[0].isDefault = true;
    outDevices[1].deviceId = 2;
    snprintf(outDevices[1].name, sizeof(outDevices[1].name), "Studio Monitor Audio");
    outDevices[1].isDefault = false;
    return 2;
}

static bool mock_sound_get(void *ctx, uint32_t deviceId, float *outVol, bool *outMuted) {
    (void)ctx;
    (void)deviceId;
    if (outVol)
        *outVol = 0.68f;
    if (outMuted)
        *outMuted = false;
    return true;
}

static bool mock_wifi_query(void *ctx, SUIWiFiSnapshot *outSnap) {
    (void)ctx;
    memset(outSnap, 0, sizeof(*outSnap));
    outSnap->hasHardware = true;
    outSnap->powerOn = true;
    outSnap->connected = true;
    snprintf(outSnap->connectedSsid, sizeof(outSnap->connectedSsid), "Harmony Studio 5G");
    outSnap->connectedRssi = -48;
    outSnap->connectedSecured = true;
    snprintf(outSnap->wifiIpv4, sizeof(outSnap->wifiIpv4), "192.168.1.42");
    outSnap->ethernet.active = true;
    snprintf(outSnap->ethernet.ifName, sizeof(outSnap->ethernet.ifName), "en0");
    snprintf(outSnap->ethernet.ipv4, sizeof(outSnap->ethernet.ipv4), "10.0.2.15");
    snprintf(outSnap->ethernet.dns, sizeof(outSnap->ethernet.dns), "10.0.2.3");
    return true;
}

static size_t mock_wifi_scan(void *ctx, SUIWiFiNetworkEntry *outNets, size_t maxNets) {
    (void)ctx;
    if (maxNets < 3)
        return 0;
    memset(outNets, 0, sizeof(SUIWiFiNetworkEntry) * 3u);
    snprintf(outNets[0].ssid, sizeof(outNets[0].ssid), "Harmony Studio 5G");
    snprintf(outNets[0].bssid, sizeof(outNets[0].bssid), "aa:bb:cc:dd:ee:01");
    outNets[0].rssi = -48;
    outNets[0].security = 1;
    outNets[0].secured = true;
    outNets[0].connected = true;

    snprintf(outNets[1].ssid, sizeof(outNets[1].ssid), "Conference Guest Network Hall B");
    snprintf(outNets[1].bssid, sizeof(outNets[1].bssid), "aa:bb:cc:dd:ee:02");
    outNets[1].rssi = -64;
    outNets[1].security = 1;
    outNets[1].secured = true;

    snprintf(outNets[2].ssid, sizeof(outNets[2].ssid), "Cafe Open WiFi");
    snprintf(outNets[2].bssid, sizeof(outNets[2].bssid), "aa:bb:cc:dd:ee:03");
    outNets[2].rssi = -78;
    outNets[2].security = 0;
    outNets[2].secured = false;
    return 3;
}

static bool mock_clock_time(void *ctx, struct tm *outTm) {
    (void)ctx;
    memset(outTm, 0, sizeof(*outTm));
    outTm->tm_year = 2026 - 1900;
    outTm->tm_mon = 11; /* December */
    outTm->tm_mday = 25;
    outTm->tm_wday = 5; /* Friday */
    outTm->tm_hour = 9;
    outTm->tm_min = 41;
    outTm->tm_sec = 0;
    return true;
}

typedef struct MockAppearCtx {
    bool dark;
    uint32_t family;
    bool blur;
} MockAppearCtx;

static void mock_appear_get(void *ctx, bool *outDark, uint32_t *outFamily, bool *outBlur) {
    MockAppearCtx *a = (MockAppearCtx *)ctx;
    if (outDark)
        *outDark = a->dark;
    if (outFamily)
        *outFamily = a->family;
    if (outBlur)
        *outBlur = a->blur;
}

static void render_popover_into(HSUICanvas *sheet, double dstXPt, double dstYPt, double scale,
                                const HSUITheme *theme, SUIPopoverProvider *prov, int *outW,
                                int *outH) {
    int pw = 268;
    int ph = 200;
    prov->measure(prov->ctx, theme, &pw, &ph);
    if (outW)
        *outW = pw;
    if (outH)
        *outH = ph;

    int32_t wPx = (int32_t)llround((double)pw * scale);
    int32_t hPx = (int32_t)llround((double)ph * scale);
    size_t bpr = (size_t)wPx * 4u;
    uint8_t *buf = (uint8_t *)calloc(bpr * (size_t)hPx, 1u);
    assert(buf != NULL);

    HSUICanvas popCanvas;
    assert(HSUICanvasInit(&popCanvas, buf, wPx, hPx, bpr, scale));
    prov->draw(prov->ctx, &popCanvas, theme, pw, ph);

    /* Subtle 1px outer drop halo so popover bounds stay readable on any backdrop. */
    HSUIColor halo = HSUIColorFromRGBA8(0, 0, 0, theme->dark ? 90 : 32);
    HSUIRectPt shadowRect = HSUIRectMake(dstXPt + 2.0, dstYPt + 3.0, (double)pw, (double)ph);
    HSUICanvasFillRoundedRectPt(sheet, shadowRect, theme->metrics.menuCornerRadius, halo);

    HSUICanvasBlitPremulBGRA(sheet, HSUIRectMake(dstXPt, dstYPt, (double)pw, (double)ph), buf, wPx,
                             hPx, bpr, 1.0);
    free(buf);
}

static bool render_variant(const char *outDir, CUIHarmonyThemeFamily family,
                           CUIHarmonyAppearance appearance, double scale, const char *tag) {
    HSUITheme theme;
    if (!HSUIThemeLoadFor(family, appearance, CUIHarmonyAccentTeal, false, false, &theme) ||
        !theme.valid) {
        fprintf(stderr, "FAIL: HSUIThemeLoadFor failed for %s\n", tag);
        return false;
    }

    /* Instantiate the 4 REAL SystemUIServer popovers. */
    SUISoundBackendOps soundOps;
    memset(&soundOps, 0, sizeof(soundOps));
    soundOps.listOutputDevices = mock_sound_list;
    soundOps.getVolumeAndMute = mock_sound_get;
    SUISoundPopoverConfig soundCfg;
    memset(&soundCfg, 0, sizeof(soundCfg));
    soundCfg.backend = &soundOps;
    soundCfg.initialVolume = 0.68f;
    soundCfg.initialDeviceId = 1;
    SUISoundPopover *sound = SUISoundPopoverCreate(&soundCfg);
    assert(sound != NULL);
    SUIPopoverProvider soundProv = SUISoundPopoverMakeProvider(sound);
    soundProv.onOpen(soundProv.ctx, NULL);
    SUISoundPopoverDrainAsyncWork(sound);

    SUIWiFiBackendOps wifiOps;
    memset(&wifiOps, 0, sizeof(wifiOps));
    wifiOps.querySnapshot = mock_wifi_query;
    wifiOps.scanNetworks = mock_wifi_scan;
    SUIWiFiPopoverConfig wifiCfg;
    memset(&wifiCfg, 0, sizeof(wifiCfg));
    wifiCfg.backend = &wifiOps;
    SUIWiFiPopover *wifi = SUIWiFiPopoverCreate(&wifiCfg);
    assert(wifi != NULL);
    SUIPopoverProvider wifiProv = SUIWiFiPopoverMakeProvider(wifi);
    wifiProv.onOpen(wifiProv.ctx, NULL);
    SUIWiFiPopoverDrainAsyncWork(wifi);

    SUIClockBackendOps clockOps;
    memset(&clockOps, 0, sizeof(clockOps));
    clockOps.getCurrentTime = mock_clock_time;
    SUIClockPopoverConfig clockCfg;
    memset(&clockCfg, 0, sizeof(clockCfg));
    clockCfg.backend = &clockOps;
    SUIClockPopover *clockPop = SUIClockPopoverCreate(&clockCfg);
    assert(clockPop != NULL);
    SUIPopoverProvider clockProv = SUIClockPopoverMakeProvider(clockPop);
    clockProv.onOpen(clockProv.ctx, NULL);

    MockAppearCtx appearCtx = {.dark = theme.dark, .family = (uint32_t)family, .blur = false};
    SUIAppearanceBackendOps appearOps;
    memset(&appearOps, 0, sizeof(appearOps));
    appearOps.ctx = &appearCtx;
    appearOps.getState = mock_appear_get;
    SUIAppearancePopoverConfig appearCfg;
    memset(&appearCfg, 0, sizeof(appearCfg));
    appearCfg.backend = &appearOps;
    appearCfg.initialDark = theme.dark;
    appearCfg.initialFamily = (uint32_t)family;
    appearCfg.initialBlur = false;
    SUIAppearancePopover *appear = SUIAppearancePopoverCreate(&appearCfg);
    assert(appear != NULL);
    SUIPopoverProvider appearProv = SUIAppearancePopoverMakeProvider(appear);
    appearProv.onOpen(appearProv.ctx, NULL);

    /* Measure all 4 popovers so the composite canvas fits cleanly at any scale. */
    int sw = 0, sh = 0, ww = 0, wh = 0, cw = 0, ch = 0, aw = 0, ah = 0;
    soundProv.measure(soundProv.ctx, &theme, &sw, &sh);
    wifiProv.measure(wifiProv.ctx, &theme, &ww, &wh);
    clockProv.measure(clockProv.ctx, &theme, &cw, &ch);
    appearProv.measure(appearProv.ctx, &theme, &aw, &ah);

    const double gapPt = 16.0;
    const double menubarHPt = 26.0;
    const double row1H = fmax((double)sh, (double)wh);
    const double row2H = fmax((double)ch, (double)ah);
    const double colW = fmax(fmax((double)sw, (double)ww), fmax((double)cw, (double)aw));
    const double sheetWPt = fmax(640.0, gapPt + colW + gapPt + colW + gapPt);
    const double sheetHPt = menubarHPt + gapPt + row1H + gapPt + row2H + gapPt;

    const int32_t widthPx = (int32_t)llround(sheetWPt * scale);
    const int32_t heightPx = (int32_t)llround(sheetHPt * scale);
    const size_t bpr = (size_t)widthPx * 4u;
    uint8_t *pixels = (uint8_t *)calloc(bpr * (size_t)heightPx, 1u);
    assert(pixels != NULL);

    HSUICanvas sheet;
    assert(HSUICanvasInit(&sheet, pixels, widthPx, heightPx, bpr, scale));

    /* Desktop backdrop behind menubar + popovers (blur OFF by default). */
    HSUIColor deskBg =
        theme.dark ? HSUIColorFromRGBA8(28, 34, 44, 255) : HSUIColorFromRGBA8(208, 218, 232, 255);
    HSUICanvasClear(&sheet, deskBg);

    /* Simulated SkyLight menubar bar across the top. */
    HSUIColor barBg =
        theme.dark ? HSUIColorFromRGBA8(36, 38, 42, 245) : HSUIColorFromRGBA8(242, 244, 248, 245);
    HSUICanvasFillRectPt(&sheet, HSUIRectMake(0.0, 0.0, sheetWPt, menubarHPt), barBg);
    HSUICanvasDrawHairlineH(&sheet, 0.0, menubarHPt - 1.0, sheetWPt, theme.palette.separator);

    /* Left-side simulated app menu title for context. */
    HSUICanvasDrawText(&sheet, HSUIRectMake(14.0, 0.0, 220.0, menubarHPt),
                       "Harmony   File   Edit   View", 13.0, HSUIFontStyleSemibold,
                       HSUITextAlignLeft, theme.palette.label, false, NULL, NULL);

    /* Render the REAL SUIStatusStrip onto the top-right of the menubar. */
    uint8_t clientIcon[16 * 16 * 4];
    memset(clientIcon, 0, sizeof(clientIcon));
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            double nx = ((double)x - 7.5) / 6.0;
            double ny = (double)y;
            double halfW = (ny < 8.0) ? 1.0 : fmax(0.0, 1.0 - (ny - 8.0) / 6.5);
            bool inShield = (ny >= 2.0 && ny <= 14.0 && fabs(nx) <= halfW);
            bool inKeyHead = (((double)x - 7.5) * ((double)x - 7.5) +
                              ((double)y - 6.8) * ((double)y - 6.8)) <= 2.4;
            bool inKeyStem = (x >= 7 && x <= 8 && y >= 8 && y <= 11);
            if (!inShield)
                continue;
            uint8_t *p = clientIcon + ((size_t)y * 16u + (size_t)x) * 4u;
            if (inKeyHead || inKeyStem) {
                p[0] = 255;
                p[1] = 255;
                p[2] = 255;
                p[3] = 255;
            } else {
                p[0] = 176;
                p[1] = 148;
                p[2] = 18;
                p[3] = 255;
            }
        }
    }
    SUIStatusStripClientItem clientItems[2];
    memset(clientItems, 0, sizeof(clientItems));
    clientItems[0].itemId = 1;
    snprintf(clientItems[0].title, sizeof(clientItems[0].title), "VPN");
    clientItems[0].visible = true;
    clientItems[0].iconPixels = clientIcon;
    clientItems[0].iconWidthPx = 16;
    clientItems[0].iconHeightPx = 16;
    clientItems[0].iconBytesPerRow = 16 * 4;

    clientItems[1].itemId = 2;
    snprintf(clientItems[1].title, sizeof(clientItems[1].title), "98%%");
    clientItems[1].visible = true;

    SUIStatusStripSnapshot stripSnap;
    memset(&stripSnap, 0, sizeof(stripSnap));
    stripSnap.clockText = "Fri 9:41 AM";
    stripSnap.darkMode = theme.dark;
    stripSnap.wifiUp = true;
    stripSnap.netUp = true;
    stripSnap.audioVolume = 0.68f;
    stripSnap.activePopover = SUI_POPOVER_SOUND;
    stripSnap.hoverItemId = 1;
    stripSnap.clientItems = clientItems;
    stripSnap.clientItemCount = 2;

    SUIStatusStripLayout stripLayout;
    assert(
        SUIStatusStripComputeLayout(&theme, sheetWPt, menubarHPt, scale, &stripSnap, &stripLayout));
    int32_t stripWPx = (int32_t)llround(stripLayout.widthPt * scale);
    int32_t stripHPx = (int32_t)llround(stripLayout.heightPt * scale);
    size_t stripBpr = (size_t)stripWPx * 4u;
    uint8_t *stripPx = (uint8_t *)calloc(stripBpr * (size_t)stripHPx, 1u);
    assert(stripPx != NULL);
    HSUICanvas stripCanvas;
    assert(HSUICanvasInit(&stripCanvas, stripPx, stripWPx, stripHPx, stripBpr, scale));
    assert(SUIStatusStripDrawCanvas(&stripCanvas, &theme, &stripSnap, &stripLayout));
    HSUICanvasBlitPremulBGRA(
        &sheet, HSUIRectMake(stripLayout.originXPt, 0.0, stripLayout.widthPt, stripLayout.heightPt),
        stripPx, stripWPx, stripHPx, stripBpr, 1.0);
    free(stripPx);

    /* Render all 4 REAL popovers in a clean 2x2 grid beneath the menubar. */
    double col1X = gapPt;
    double col2X = gapPt + colW + gapPt;
    double row1Y = menubarHPt + gapPt;
    double row2Y = menubarHPt + gapPt + row1H + gapPt;

    render_popover_into(&sheet, col1X, row1Y, scale, &theme, &soundProv, NULL, NULL);
    render_popover_into(&sheet, col2X, row1Y, scale, &theme, &wifiProv, NULL, NULL);
    render_popover_into(&sheet, col1X, row2Y, scale, &theme, &clockProv, NULL, NULL);
    render_popover_into(&sheet, col2X, row2Y, scale, &theme, &appearProv, NULL, NULL);

    char outPath[1024];
    snprintf(outPath, sizeof(outPath), "%s/sui_%s.png", outDir, tag);
    bool wrote = write_bgra_png(outPath, pixels, widthPx, heightPx, bpr);

    free(pixels);
    SUISoundPopoverDestroy(sound);
    SUIWiFiPopoverDestroy(wifi);
    SUIClockPopoverDestroy(clockPop);
    SUIAppearancePopoverDestroy(appear);

    if (!wrote) {
        fprintf(stderr, "FAIL: write_bgra_png failed for %s\n", outPath);
        return false;
    }
    printf("RENDERED %s (%dx%d px @ %.1fx, strip=%.0fpt)\n", outPath, widthPx, heightPx, scale,
           stripLayout.widthPt);
    return true;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        const char *outDir =
            (argc > 1 && argv[1][0] != '\0')
                ? argv[1]
                : "/Users/ariya/eden-os/tracks/shell-menubar/build/evidence/sui-renders";
        (void)mkdir(outDir, 0755);

        /* Use the REAL CoreUISymbols provider (never a fake). */
        HSUICanvasSetSymbolProvider(NULL, NULL);

        const struct {
            CUIHarmonyThemeFamily family;
            const char *tag;
        } families[2] = {
            {CUIHarmonyThemeFamilyModern, "modern"},
            {CUIHarmonyThemeFamilyClassic, "classic"},
        };

        const struct {
            CUIHarmonyAppearance appearance;
            const char *tag;
        } appearances[2] = {
            {CUIHarmonyAppearanceLight, "light"},
            {CUIHarmonyAppearanceDark, "dark"},
        };

        const struct {
            double scale;
            const char *tag;
        } scales[3] = {
            {1.0, "1x"},
            {1.5, "1_5x"},
            {2.0, "2x"},
        };

        int count = 0;
        for (int f = 0; f < 2; f++) {
            for (int a = 0; a < 2; a++) {
                for (int s = 0; s < 3; s++) {
                    char tag[64];
                    snprintf(tag, sizeof(tag), "%s_%s_%s", families[f].tag, appearances[a].tag,
                             scales[s].tag);
                    if (!render_variant(outDir, families[f].family, appearances[a].appearance,
                                        scales[s].scale, tag)) {
                        return 1;
                    }
                    count++;
                }
            }
        }
        printf("PASS sui_render_harness: %d/12 variants rendered\n", count);
    }
    return 0;
}
