/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>

#include "SUIStatusStrip.h"

#include <IOSurface/IOSurface.h>
#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/*
 * Status strip layout constants (logical points).
 * Right-edge spacing matches SkyLightServer's menubar baseline and keeps
 * built-in anchors (Sound, Wi-Fi, Appearance, Clock) invariant when third-party
 * NSStatusItems are added or removed.
 */
static const double kSUIStripRightMarginPt = 10.0;
static const double kSUIStripLeftPadPt = 8.0;
static const double kSUIStripBuiltinGapPt = 4.0;
static const double kSUIStripBuiltinIconW = 28.0;
static const double kSUIStripClockFloorW = 104.0;
static const double kSUIStripClockPadPt = 14.0;
static const double kSUIStripDividerLeadPt = 8.0;
static const double kSUIStripDividerTrailPt = 7.0;
static const double kSUIStripClientGapPt = 6.0;
static const double kSUIStripClientIconSlotW = 20.0;
static const double kSUIStripClientIconPt = 16.0;
static const double kSUIStripClientPadPt = HM_STATUS_BAR_CONTENT_PADDING_PT;
static const double kSUIStripClientMinW = 26.0;
static const double kSUIStripBuiltinSymbolPt = 16.0;
static const double kSUIStripAudioSymbolPt = 16.5;
static const double kSUIStripClockFontPt = 13.0;
static const double kSUIStripClientFontPt = 12.0;

struct SUIStatusStrip {
    HSUISurfaceWindow *window;
    HSUITheme theme;
    bool hasTheme;
    double displayWidthPt;
    double heightPt;
    double scale;
    bool locked;
    SUIStatusStripLayout layout;
};

static const char *sui_strip_sound_symbol(float vol, bool muted) {
    if (muted)
        return "speaker.slash.fill";
    if (vol > 0.66f)
        return "speaker.wave.3.fill";
    if (vol > 0.33f)
        return "speaker.wave.2.fill";
    if (vol > 0.02f)
        return "speaker.wave.1.fill";
    return "speaker.fill";
}

static size_t sui_strip_collect_visible_clients(const SUIStatusStripSnapshot *snap,
                                                size_t outIndices[SUI_MAX_CLIENT_ITEMS]) {
    if (!snap || !snap->clientItems || snap->clientItemCount == 0)
        return 0;
    size_t cnt = 0;
    size_t limit = snap->clientItemCount;
    if (limit > SUI_MAX_CLIENT_ITEMS)
        limit = SUI_MAX_CLIENT_ITEMS;
    for (size_t i = 0; i < limit; i++) {
        if (snap->clientItems[i].visible && snap->clientItems[i].itemId != 0)
            outIndices[cnt++] = i;
    }
    /* Deterministic insertion sort by ascending itemId (immune to slot reuse). */
    for (size_t i = 1; i < cnt; i++) {
        size_t key = outIndices[i];
        size_t j = i;
        while (j > 0 &&
               snap->clientItems[outIndices[j - 1]].itemId > snap->clientItems[key].itemId) {
            outIndices[j] = outIndices[j - 1];
            j--;
        }
        outIndices[j] = key;
    }
    return cnt;
}

static double sui_strip_measure_client_width(const SUIStatusStripClientItem *it, double scale) {
    bool hasIcon = (it->iconSurface != NULL || it->iconPixels != NULL);
    const char *lbl = it->title[0] ? it->title : (hasIcon ? "" : "*");
    double tw =
        lbl[0]
            ? ceil(HSUICanvasMeasureText(lbl, kSUIStripClientFontPt, HSUIFontStyleRegular, scale))
            : 0.0;
    double iw = (hasIcon ? kSUIStripClientIconSlotW : 0.0) + tw + kSUIStripClientPadPt;
    if (it->length > 0.0f && ceil((double)it->length) > iw)
        iw = ceil((double)it->length);
    if (iw < kSUIStripClientMinW)
        iw = kSUIStripClientMinW;
    return iw;
}

bool SUIStatusStripComputeLayout(const HSUITheme *theme, double displayWidthPt, double heightPt,
                                 double backingScale, const SUIStatusStripSnapshot *snap,
                                 SUIStatusStripLayout *outLayout) {
    (void)theme;
    if (!outLayout || displayWidthPt <= 0.0)
        return false;

    double scale = hm_clamp_scale(backingScale);
    double h = (heightPt > 0.0) ? heightPt : HM_MENUBAR_HEIGHT_PT;
    const char *clockText =
        (snap && snap->clockText && snap->clockText[0]) ? snap->clockText : "Sat 12:00 AM";

    double clockTw =
        ceil(HSUICanvasMeasureText(clockText, kSUIStripClockFontPt, HSUIFontStyleRegular, scale));
    double refClockW = ceil(HSUICanvasMeasureText("Wed 00:00 PM", kSUIStripClockFontPt,
                                                  HSUIFontStyleRegular, scale)) +
                       kSUIStripClockPadPt;
    if (refClockW < kSUIStripClockFloorW)
        refClockW = kSUIStripClockFloorW;
    double clockW = clockTw + kSUIStripClockPadPt;
    if (clockW < refClockW)
        clockW = refClockW;

    double builtinW = kSUIStripRightMarginPt + clockW + kSUIStripBuiltinGapPt +
                      kSUIStripBuiltinIconW + kSUIStripBuiltinGapPt + kSUIStripBuiltinIconW +
                      kSUIStripBuiltinGapPt + kSUIStripBuiltinIconW;

    size_t order[SUI_MAX_CLIENT_ITEMS];
    size_t visCount = sui_strip_collect_visible_clients(snap, order);
    double clientWidths[SUI_MAX_CLIENT_ITEMS];
    size_t fittedCount = 0;
    double totalW = builtinW + kSUIStripLeftPadPt;

    if (visCount > 0) {
        double usedW = builtinW + kSUIStripDividerLeadPt + 1.0 + kSUIStripDividerTrailPt;
        for (size_t k = 0; k < visCount; k++) {
            double iw = sui_strip_measure_client_width(&snap->clientItems[order[k]], scale);
            double nextW = usedW + iw + kSUIStripClientGapPt;
            if (nextW + kSUIStripLeftPadPt > displayWidthPt)
                break;
            clientWidths[fittedCount] = iw;
            order[fittedCount] = order[k];
            fittedCount++;
            usedW = nextW;
        }
        if (fittedCount > 0)
            totalW = usedW + kSUIStripLeftPadPt;
    }

    if (totalW > displayWidthPt)
        totalW = displayWidthPt;
    if (totalW < 1.0)
        totalW = 1.0;

    memset(outLayout, 0, sizeof(*outLayout));
    outLayout->widthPt = ceil(totalW);
    if (outLayout->widthPt > displayWidthPt)
        outLayout->widthPt = displayWidthPt;
    outLayout->originXPt = displayWidthPt - outLayout->widthPt;
    if (outLayout->originXPt < 0.0)
        outLayout->originXPt = 0.0;
    outLayout->heightPt = h;
    outLayout->scale = scale;

    /* Pack right-to-left from right margin so built-in screen coordinates stay
     * invariant regardless of how many third-party NSStatusItems are shown. */
    double rx = outLayout->widthPt - kSUIStripRightMarginPt;

    rx -= clockW;
    outLayout->clockRect = HSUIRectMake(rx, 0.0, clockW, h);
    rx -= kSUIStripBuiltinGapPt;

    rx -= kSUIStripBuiltinIconW;
    outLayout->appearanceRect = HSUIRectMake(rx, 0.0, kSUIStripBuiltinIconW, h);
    rx -= kSUIStripBuiltinGapPt;

    rx -= kSUIStripBuiltinIconW;
    outLayout->wifiRect = HSUIRectMake(rx, 0.0, kSUIStripBuiltinIconW, h);
    rx -= kSUIStripBuiltinGapPt;

    rx -= kSUIStripBuiltinIconW;
    outLayout->soundRect = HSUIRectMake(rx, 0.0, kSUIStripBuiltinIconW, h);

    if (fittedCount > 0) {
        rx -= kSUIStripDividerLeadPt;
        outLayout->hasDivider = true;
        outLayout->dividerXPt = rx;
        rx -= (1.0 + kSUIStripDividerTrailPt);

        for (size_t k = 0; k < fittedCount; k++) {
            double iw = clientWidths[k];
            rx -= iw;
            outLayout->clientIds[k] = snap->clientItems[order[k]].itemId;
            outLayout->clientRects[k] = HSUIRectMake(rx, 0.0, iw, h);
            rx -= kSUIStripClientGapPt;
        }
        outLayout->visibleClientCount = fittedCount;
    }

    return true;
}

static const SUIStatusStripClientItem *sui_strip_find_client(const SUIStatusStripSnapshot *snap,
                                                             uint32_t itemId) {
    if (!snap || !snap->clientItems || itemId == 0)
        return NULL;
    for (size_t i = 0; i < snap->clientItemCount; i++) {
        if (snap->clientItems[i].itemId == itemId && snap->clientItems[i].visible)
            return &snap->clientItems[i];
    }
    return NULL;
}

static inline bool sui_strip_is_classic(const HSUITheme *theme) {
    return theme != NULL && strcmp(theme->styles.menuBarStyle, "classic") == 0;
}

static void sui_strip_fill_vgrad_pt(HSUICanvas *canvas, HSUIRectPt rect, HSUIColor top,
                                    HSUIColor bot) {
    if (!canvas || rect.width <= 0.0 || rect.height <= 0.0)
        return;
    int32_t x0 = (int32_t)llround(rect.x * canvas->scale);
    int32_t y0 = (int32_t)llround(rect.y * canvas->scale);
    int32_t w = (int32_t)llround(rect.width * canvas->scale);
    int32_t h = (int32_t)llround(rect.height * canvas->scale);
    if (w <= 0 || h <= 0)
        return;
    int32_t denom = (h > 1) ? (h - 1) : 1;
    for (int32_t dy = 0; dy < h; dy++) {
        double t = (double)dy / (double)denom;
        uint8_t r = (uint8_t)(top.r8 + (bot.r8 - top.r8) * t + 0.5);
        uint8_t g = (uint8_t)(top.g8 + (bot.g8 - top.g8) * t + 0.5);
        uint8_t b = (uint8_t)(top.b8 + (bot.b8 - top.b8) * t + 0.5);
        uint8_t a = (uint8_t)(top.a8 + (bot.a8 - top.a8) * t + 0.5);
        HSUICanvasFillRectPx(canvas, x0, y0 + dy, w, 1, HSUIColorFromRGBA8(r, g, b, a));
    }
}

static void sui_strip_draw_pill(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt slot,
                                bool active, bool hovered) {
    if (!active && !hovered)
        return;
    if (sui_strip_is_classic(theme)) {
        if (active) {
            sui_strip_fill_vgrad_pt(canvas, HSUIRectMake(slot.x, 0.0, slot.width, slot.height),
                                    theme->palette.menuBarSelectionTop,
                                    theme->palette.menuBarSelectionBottom);
            int32_t sx = (int32_t)llround(slot.x * canvas->scale);
            int32_t sw = (int32_t)llround(slot.width * canvas->scale);
            int32_t sh = (int32_t)llround(slot.height * canvas->scale);
            if (sw > 0 && sh > 1) {
                if (theme->palette.menuBarSelectionBorderTop.a8 > 0)
                    HSUICanvasFillRectPx(canvas, sx, 0, sw, 1,
                                         theme->palette.menuBarSelectionBorderTop);
                if (theme->palette.menuBarSelectionBorderBottom.a8 > 0)
                    HSUICanvasFillRectPx(canvas, sx, sh - 1, sw, 1,
                                         theme->palette.menuBarSelectionBorderBottom);
            }
        } else {
            double alpha = theme->dark ? 0.14 : 0.10;
            HSUIColor fill = HSUIColorScaleAlpha(theme->palette.label, alpha);
            HSUICanvasFillRectPt(canvas, HSUIRectMake(slot.x, 0.0, slot.width, slot.height - 1.0),
                                 fill);
        }
        return;
    }
    double inset = theme->metrics.menuBarSelectionInsetY;
    double radius = theme->metrics.menuBarSelectionRadius;
    if (inset < 0.0)
        inset = 0.0;
    if (radius < 0.0)
        radius = 0.0;
    double alpha = active ? (theme->dark ? 0.23 : 0.17) : (theme->dark ? 0.14 : 0.10);
    HSUIColor fill = active ? theme->palette.menuBarSelectionTop
                            : HSUIColorScaleAlpha(theme->palette.label, alpha);
    HSUIRectPt pill = HSUIRectMake(slot.x, inset, slot.width, slot.height - 2.0 * inset);
    HSUICanvasFillRoundedRectPt(canvas, pill, radius, fill);
}

bool SUIStatusStripDrawCanvas(HSUICanvas *canvas, const HSUITheme *theme,
                              const SUIStatusStripSnapshot *snap,
                              const SUIStatusStripLayout *layout) {
    if (!canvas || !theme || !theme->valid || !snap || !layout)
        return false;

    bool classicBar = sui_strip_is_classic(theme);
    const double h = layout->heightPt;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));

    /* Tahoe wallpaper-adaptive ink: when Modern top bar is transparent or
     * translucent over the desktop wallpaper (non-Classic, non-High-Contrast),
     * adapt foreground ink and selection tokens to the wallpaper's top-band
     * luminance using the active theme's Light/Dark CoreUI tokens. */
    HSUITheme adaptedTheme = *theme;
    if (!classicBar && !theme->highContrast && snap->wallpaperTopDark != 0) {
        bool darkBackdrop = (snap->wallpaperTopDark == 2);
        if (darkBackdrop != theme->dark) {
            CUIHarmonyAppearance inkApp =
                darkBackdrop ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
            double r = 0.0, g = 0.0, b = 0.0, a = 1.0;
            adaptedTheme.dark = darkBackdrop;
            if (CUIHarmonyThemeCopyColorForId(theme->themeId, inkApp, theme->accent, "labelColor",
                                              &r, &g, &b, &a)) {
                adaptedTheme.palette.label =
                    HSUIColorFromRGBA8((uint8_t)llround(r * 255.0), (uint8_t)llround(g * 255.0),
                                       (uint8_t)llround(b * 255.0), (uint8_t)llround(a * 255.0));
            }
            if (CUIHarmonyThemeCopyColorForId(theme->themeId, inkApp, theme->accent,
                                              "secondaryLabelColor", &r, &g, &b, &a)) {
                adaptedTheme.palette.secondaryLabel =
                    HSUIColorFromRGBA8((uint8_t)llround(r * 255.0), (uint8_t)llround(g * 255.0),
                                       (uint8_t)llround(b * 255.0), (uint8_t)llround(a * 255.0));
            }
            if (CUIHarmonyThemeCopyColorForId(theme->themeId, inkApp, theme->accent,
                                              "menuBarSelectionTopColor", &r, &g, &b, &a)) {
                adaptedTheme.palette.menuBarSelectionTop =
                    HSUIColorFromRGBA8((uint8_t)llround(r * 255.0), (uint8_t)llround(g * 255.0),
                                       (uint8_t)llround(b * 255.0), (uint8_t)llround(a * 255.0));
            }
            if (CUIHarmonyThemeCopyColorForId(theme->themeId, inkApp, theme->accent,
                                              "menuBarSelectionTextColor", &r, &g, &b, &a)) {
                adaptedTheme.palette.menuBarSelectionText =
                    HSUIColorFromRGBA8((uint8_t)llround(r * 255.0), (uint8_t)llround(g * 255.0),
                                       (uint8_t)llround(b * 255.0), (uint8_t)llround(a * 255.0));
            }
            theme = &adaptedTheme;
        }
    }

    HSUIColor fg = theme->palette.label;
    HSUIColor dimFg = theme->palette.secondaryLabel;
    HSUIColor mutedFg = theme->palette.systemRed;
    HSUIColor activeInk = theme->palette.menuBarSelectionText;
    HSUIColor embossInk = theme->palette.menuBarTextEmboss;
    bool hasEmboss = (embossInk.a8 > 0);
    const double cy = h * 0.5;

    /* 1. Clock */
    const char *clockText =
        (snap->clockText && snap->clockText[0]) ? snap->clockText : "Sat 12:00 AM";
    bool clockActive = (snap->activePopover == SUI_POPOVER_CLOCK);
    sui_strip_draw_pill(canvas, theme, layout->clockRect, clockActive,
                        snap->hoverBuiltin == SUI_POPOVER_CLOCK);
    HSUIFontStyle clockStyle = classicBar ? HSUIFontStyleMedium : HSUIFontStyleRegular;
    if (hasEmboss && !clockActive) {
        HSUIRectPt embRect = HSUIRectMake(layout->clockRect.x, layout->clockRect.y + 1.0,
                                          layout->clockRect.width, layout->clockRect.height);
        HSUICanvasDrawText(canvas, embRect, clockText, kSUIStripClockFontPt, clockStyle,
                           HSUITextAlignCenter, embossInk, false, NULL, NULL);
    }
    HSUICanvasDrawText(canvas, layout->clockRect, clockText, kSUIStripClockFontPt, clockStyle,
                       HSUITextAlignCenter, clockActive ? activeInk : fg, false, NULL, NULL);

    /* 2. Appearance */
    bool appActive = (snap->activePopover == SUI_POPOVER_APPEARANCE);
    sui_strip_draw_pill(canvas, theme, layout->appearanceRect, appActive,
                        snap->hoverBuiltin == SUI_POPOVER_APPEARANCE);
    double appCx = layout->appearanceRect.x + layout->appearanceRect.width * 0.5;
    if (hasEmboss && !appActive) {
        (void)HSUICanvasDrawSymbol(canvas, appCx, cy + 1.0,
                                   snap->darkMode ? "moon.fill" : "sun.max.fill",
                                   kSUIStripBuiltinSymbolPt, embossInk);
    }
    (void)HSUICanvasDrawSymbol(canvas, appCx, cy, snap->darkMode ? "moon.fill" : "sun.max.fill",
                               kSUIStripBuiltinSymbolPt, appActive ? activeInk : fg);

    /* 3. Wi-Fi / Network */
    bool wifiActive = (snap->activePopover == SUI_POPOVER_NETWORK);
    sui_strip_draw_pill(canvas, theme, layout->wifiRect, wifiActive,
                        snap->hoverBuiltin == SUI_POPOVER_NETWORK);
    bool netActive = (snap->wifiUp || snap->netUp);
    HSUIColor wifiInk = wifiActive ? activeInk : (netActive ? fg : dimFg);
    double wifiCx = layout->wifiRect.x + layout->wifiRect.width * 0.5;
    if (hasEmboss && !wifiActive) {
        (void)HSUICanvasDrawSymbol(canvas, wifiCx, cy + 0.5, netActive ? "wifi" : "wifi.slash",
                                   kSUIStripAudioSymbolPt, embossInk);
    }
    (void)HSUICanvasDrawSymbol(canvas, wifiCx, cy - 0.5, netActive ? "wifi" : "wifi.slash",
                               kSUIStripAudioSymbolPt, wifiInk);

    /* 4. Sound */
    bool soundActive = (snap->activePopover == SUI_POPOVER_SOUND);
    sui_strip_draw_pill(canvas, theme, layout->soundRect, soundActive,
                        snap->hoverBuiltin == SUI_POPOVER_SOUND);
    const char *sndSym = sui_strip_sound_symbol(snap->audioVolume, snap->audioMuted);
    HSUIColor sndInk = soundActive ? activeInk : (snap->audioMuted ? mutedFg : fg);
    double sndCx = layout->soundRect.x + layout->soundRect.width * 0.5;
    if (hasEmboss && !soundActive) {
        (void)HSUICanvasDrawSymbol(canvas, sndCx, cy + 1.0, sndSym, kSUIStripAudioSymbolPt,
                                   embossInk);
    }
    (void)HSUICanvasDrawSymbol(canvas, sndCx, cy, sndSym, kSUIStripAudioSymbolPt, sndInk);

    /* 5. Divider + third-party NSStatusItems */
    if (layout->hasDivider && layout->visibleClientCount > 0) {
        HSUICanvasDrawHairlineV(canvas, layout->dividerXPt, 6.0, h - 12.0,
                                theme->palette.separator);
    }

    for (size_t k = 0; k < layout->visibleClientCount; k++) {
        uint32_t itemId = layout->clientIds[k];
        const SUIStatusStripClientItem *it = sui_strip_find_client(snap, itemId);
        if (!it)
            continue;
        HSUIRectPt slot = layout->clientRects[k];
        bool hovered = (snap->hoverItemId == itemId);
        if (hovered) {
            if (classicBar) {
                HSUIColor fill =
                    HSUIColorScaleAlpha(theme->palette.label, theme->dark ? 0.14 : 0.10);
                HSUICanvasFillRectPt(
                    canvas, HSUIRectMake(slot.x, 0.0, slot.width, slot.height - 1.0), fill);
            } else {
                double inset = theme->metrics.menuBarSelectionInsetY;
                double radius = theme->metrics.menuBarSelectionRadius;
                if (inset < 0.0)
                    inset = 0.0;
                if (radius < 0.0)
                    radius = 0.0;
                HSUIRectPt pill =
                    HSUIRectMake(slot.x, inset, slot.width, slot.height - 2.0 * inset);
                HSUICanvasFillRoundedRectPt(canvas, pill, radius,
                                            theme->palette.menuBarSelectionTop);
            }
        }

        bool hasIcon = (it->iconSurface != NULL || it->iconPixels != NULL);
        const char *lbl = it->title[0] ? it->title : (hasIcon ? "" : "*");
        double tw = lbl[0] ? ceil(HSUICanvasMeasureText(lbl, kSUIStripClientFontPt,
                                                        HSUIFontStyleRegular, canvas->scale))
                           : 0.0;
        double contentW = (hasIcon ? kSUIStripClientIconSlotW : 0.0) + tw;
        double cx = slot.x + (slot.width - contentW) * 0.5;
        if (cx < slot.x + 4.0)
            cx = slot.x + 4.0;

        if (hasIcon) {
            HSUIRectPt iconRect = HSUIRectMake(cx, (h - kSUIStripClientIconPt) * 0.5,
                                               kSUIStripClientIconPt, kSUIStripClientIconPt);
            if (it->iconPixels != NULL && it->iconWidthPx > 0 && it->iconHeightPx > 0 &&
                it->iconBytesPerRow >= (size_t)it->iconWidthPx * 4u) {
                HSUICanvasBlitPremulBGRA(canvas, iconRect, it->iconPixels, it->iconWidthPx,
                                         it->iconHeightPx, it->iconBytesPerRow, 1.0);
            } else if (it->iconSurface != NULL) {
#if !defined(HSUI_HOST_TEST)
                (void)HSUICanvasBlitIOSurface(canvas, iconRect, it->iconSurface, 1.0);
#endif
            }
            cx += kSUIStripClientIconSlotW;
        }
        if (lbl[0]) {
            double availW = (slot.x + slot.width - 4.0) - cx;
            if (availW > 0.0) {
                HSUIRectPt textBox = HSUIRectMake(cx, 0.0, availW, h);
                HSUICanvasDrawText(canvas, textBox, lbl, kSUIStripClientFontPt,
                                   HSUIFontStyleRegular, HSUITextAlignLeft, fg, true, NULL, NULL);
            }
        }
    }

    return true;
}

SUIStatusStripHitResult SUIStatusStripHitTestLayout(const SUIStatusStripLayout *layout,
                                                    double screenXPt, double screenYPt) {
    SUIStatusStripHitResult res;
    memset(&res, 0, sizeof(res));
    if (!layout || layout->widthPt <= 0.0 || layout->heightPt <= 0.0)
        return res;
    if (screenYPt < 0.0 || screenYPt >= layout->heightPt)
        return res;
    if (screenXPt < layout->originXPt || screenXPt >= layout->originXPt + layout->widthPt)
        return res;

    HSUIPointPt localPt = {screenXPt - layout->originXPt, screenYPt};

    if (HSUIRectContainsPoint(layout->clockRect, localPt)) {
        res.kind = SUI_STRIP_HIT_BUILTIN;
        res.builtinPopover = SUI_POPOVER_CLOCK;
        res.screenRect = HSUIRectMake(layout->originXPt + layout->clockRect.x, layout->clockRect.y,
                                      layout->clockRect.width, layout->clockRect.height);
        return res;
    }
    if (HSUIRectContainsPoint(layout->appearanceRect, localPt)) {
        res.kind = SUI_STRIP_HIT_BUILTIN;
        res.builtinPopover = SUI_POPOVER_APPEARANCE;
        res.screenRect =
            HSUIRectMake(layout->originXPt + layout->appearanceRect.x, layout->appearanceRect.y,
                         layout->appearanceRect.width, layout->appearanceRect.height);
        return res;
    }
    if (HSUIRectContainsPoint(layout->wifiRect, localPt)) {
        res.kind = SUI_STRIP_HIT_BUILTIN;
        res.builtinPopover = SUI_POPOVER_NETWORK;
        res.screenRect = HSUIRectMake(layout->originXPt + layout->wifiRect.x, layout->wifiRect.y,
                                      layout->wifiRect.width, layout->wifiRect.height);
        return res;
    }
    if (HSUIRectContainsPoint(layout->soundRect, localPt)) {
        res.kind = SUI_STRIP_HIT_BUILTIN;
        res.builtinPopover = SUI_POPOVER_SOUND;
        res.screenRect = HSUIRectMake(layout->originXPt + layout->soundRect.x, layout->soundRect.y,
                                      layout->soundRect.width, layout->soundRect.height);
        return res;
    }
    for (size_t k = 0; k < layout->visibleClientCount; k++) {
        if (HSUIRectContainsPoint(layout->clientRects[k], localPt)) {
            res.kind = SUI_STRIP_HIT_CLIENT_ITEM;
            res.clientItemId = layout->clientIds[k];
            res.screenRect =
                HSUIRectMake(layout->originXPt + layout->clientRects[k].x, layout->clientRects[k].y,
                             layout->clientRects[k].width, layout->clientRects[k].height);
            return res;
        }
    }
    return res;
}

typedef struct SUIStatusStripDrawCtx {
    const HSUITheme *theme;
    const SUIStatusStripSnapshot *snap;
    const SUIStatusStripLayout *layout;
} SUIStatusStripDrawCtx;

static void sui_strip_draw_cb(HSUICanvas *canvas, void *userCtx) {
    SUIStatusStripDrawCtx *ctx = (SUIStatusStripDrawCtx *)userCtx;
    if (!ctx)
        return;
    (void)SUIStatusStripDrawCanvas(canvas, ctx->theme, ctx->snap, ctx->layout);
}

SUIStatusStrip *SUIStatusStripCreate(const SUIStatusStripConfig *cfg) {
    if (!cfg || cfg->displayWidthPt <= 0.0)
        return NULL;

    SUIStatusStrip *strip = (SUIStatusStrip *)calloc(1u, sizeof(SUIStatusStrip));
    if (!strip)
        return NULL;

    strip->displayWidthPt = cfg->displayWidthPt;
    strip->heightPt = (cfg->heightPt > 0.0) ? cfg->heightPt : HM_MENUBAR_HEIGHT_PT;
    strip->scale = hm_clamp_scale(cfg->backingScale);

    if (cfg->initialTheme && cfg->initialTheme->valid) {
        strip->theme = *cfg->initialTheme;
        strip->hasTheme = true;
    } else {
        HSUITheme loaded;
        memset(&loaded, 0, sizeof(loaded));
        if (HSUIThemeLoadCurrent(&loaded)) {
            strip->theme = loaded;
            strip->hasTheme = true;
        }
    }

    SUIStatusStripSnapshot emptySnap;
    memset(&emptySnap, 0, sizeof(emptySnap));
    emptySnap.clockText = "Sat 12:00 AM";
    (void)SUIStatusStripComputeLayout(strip->hasTheme ? &strip->theme : NULL, strip->displayWidthPt,
                                      strip->heightPt, strip->scale, &emptySnap, &strip->layout);

    HSUISurfaceWindowDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.surfaceKind = HM_SHELL_SURFACE_MENU;
    desc.windowLevel = (cfg->windowLevel > 0) ? cfg->windowLevel : 26;
    desc.originXPt = strip->layout.originXPt;
    desc.originYPt = 0.0;
    desc.widthPt = strip->layout.widthPt;
    desc.heightPt = strip->layout.heightPt;
    desc.backingScale = strip->scale;
    desc.opaque = false;
    desc.allowBackdropBlur = false;
    /* Leave desc.theme NULL so HSUISurfaceWindow does not apply a floating
     * backdrop material or drop shadow over SkyLight's frosted menu bar. */
    desc.theme = NULL;

    strip->window = cfg->windowOps ? HSUISurfaceWindowCreateWithOps(&desc, cfg->windowOps)
                                   : HSUISurfaceWindowCreate(&desc);
    if (!strip->window) {
        free(strip);
        return NULL;
    }
    (void)HSUISurfaceWindowShow(strip->window);
    return strip;
}

void SUIStatusStripDestroy(SUIStatusStrip *strip) {
    if (!strip)
        return;
    if (strip->window) {
        HSUISurfaceWindowDestroy(strip->window);
        strip->window = NULL;
    }
    free(strip);
}

uint32_t SUIStatusStripGetWindowID(const SUIStatusStrip *strip) {
    if (!strip || !strip->window)
        return 0;
    return HSUISurfaceWindowGetWindowID(strip->window);
}

bool SUIStatusStripApplyTheme(SUIStatusStrip *strip, const HSUITheme *theme) {
    if (!strip || !theme || !theme->valid)
        return false;
    strip->theme = *theme;
    strip->hasTheme = true;
    if (theme->metrics.menuBarHeight > 0.0)
        strip->heightPt = theme->metrics.menuBarHeight;
    return true;
}

bool SUIStatusStripSetDisplayMetrics(SUIStatusStrip *strip, double displayWidthPt,
                                     double backingScale) {
    if (!strip || displayWidthPt <= 0.0)
        return false;
    strip->displayWidthPt = displayWidthPt;
    strip->scale = hm_clamp_scale(backingScale);
    return true;
}

bool SUIStatusStripRender(SUIStatusStrip *strip, const SUIStatusStripSnapshot *snap) {
    if (!strip || !strip->window || !snap)
        return false;

    SUIStatusStripLayout nextLayout;
    if (!SUIStatusStripComputeLayout(strip->hasTheme ? &strip->theme : NULL, strip->displayWidthPt,
                                     strip->heightPt, strip->scale, snap, &nextLayout)) {
        return false;
    }
    strip->layout = nextLayout;

    if (strip->locked || !strip->hasTheme)
        return true;

    HarmonyRectPt curFrame = HSUISurfaceWindowGetFramePt(strip->window);
    double curScale = HSUISurfaceWindowGetBackingScale(strip->window);
    if (fabs(curFrame.x - nextLayout.originXPt) > 0.25 ||
        fabs(curFrame.width - nextLayout.widthPt) > 0.25 ||
        fabs(curFrame.height - nextLayout.heightPt) > 0.25 ||
        fabs(curScale - strip->scale) > 0.001) {
        if (!HSUISurfaceWindowSetFrame(strip->window, nextLayout.originXPt, 0.0, nextLayout.widthPt,
                                       nextLayout.heightPt, strip->scale)) {
            return false;
        }
    }

    SUIStatusStripDrawCtx dctx = {
        .theme = &strip->theme,
        .snap = snap,
        .layout = &strip->layout,
    };
    return HSUISurfaceWindowDraw(strip->window, sui_strip_draw_cb, &dctx);
}

void SUIStatusStripSetLocked(SUIStatusStrip *strip, bool locked,
                             const SUIStatusStripSnapshot *cleanSnap) {
    if (!strip)
        return;
    if (strip->locked == locked)
        return;
    if (locked) {
        /* Render a clean strip (no active/hover pill) while still unlocked so
         * the kept window surface under SkyLight's lock shield stays clean,
         * and intentionally do NOT order the window out (P2-LIVE-29). */
        if (cleanSnap != NULL) {
            SUIStatusStripSnapshot sanitized = *cleanSnap;
            sanitized.activePopover = SUI_POPOVER_NONE;
            sanitized.hoverBuiltin = 0;
            sanitized.hoverItemId = 0;
            (void)SUIStatusStripRender(strip, &sanitized);
        }
        strip->locked = true;
    } else {
        strip->locked = false;
        if (cleanSnap != NULL)
            (void)SUIStatusStripRender(strip, cleanSnap);
        (void)SUIStatusStripOrderAbove(strip);
    }
}

bool SUIStatusStripIsLocked(const SUIStatusStrip *strip) {
    return strip ? strip->locked : false;
}

bool SUIStatusStripOrderAbove(SUIStatusStrip *strip) {
    if (!strip || !strip->window)
        return false;
    return HSUISurfaceWindowShow(strip->window);
}

SUIStatusStripLayout SUIStatusStripGetLayout(const SUIStatusStrip *strip) {
    SUIStatusStripLayout empty;
    memset(&empty, 0, sizeof(empty));
    return strip ? strip->layout : empty;
}

SUIStatusStripHitResult SUIStatusStripHitTest(const SUIStatusStrip *strip, double screenXPt,
                                              double screenYPt) {
    SUIStatusStripHitResult empty;
    memset(&empty, 0, sizeof(empty));
    if (!strip || strip->locked)
        return empty;
    return SUIStatusStripHitTestLayout(&strip->layout, screenXPt, screenYPt);
}
