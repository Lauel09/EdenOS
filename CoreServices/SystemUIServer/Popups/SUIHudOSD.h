/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUIHudOSD.h -- Harmony translucent brightness / volume OSD HUD indicator.
 * Renders a crisp, auto-dismissing lower-third card with a Phosphor vector
 * icon and a 16-segment level meter styled strictly from HSUITheme tokens
 * (translucent rounded card in Harmony Modern, solid beveled card in Classic).
 */

#ifndef SUI_HUD_OSD_H
#define SUI_HUD_OSD_H

#include <HarmonyShellUI/HSUICanvas.h>
#include <HarmonyShellUI/HSUISurfaceWindow.h>
#include <HarmonyShellUI/HSUITheme.h>

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_HUD_SEGMENT_COUNT 16
#define SUI_HUD_DEFAULT_TIMEOUT_NS 1500000000ULL /* 1.5 s */
#define SUI_HUD_WIDTH_PT 204.0
#define SUI_HUD_HEIGHT_PT 78.0

typedef enum SUIHudKind {
    SUI_HUD_DISPLAY_BRIGHTNESS = 0,
    SUI_HUD_KEYBOARD_BRIGHTNESS = 1,
    SUI_HUD_VOLUME = 2,
    SUI_HUD_MUTE = 3,
    SUI_HUD_SCREENSHOT = 4,
} SUIHudKind;

typedef struct SUIHudLayout {
    bool valid;
    double widthPt;
    double heightPt;
    double cornerRadiusPt;
    HSUIRectPt iconBoxPt;
    double iconCenterXPt;
    double iconCenterYPt;
    double iconSizePt;
    HSUIRectPt labelRectPt;
    HSUIRectPt meterRectPt;
    HSUIRectPt segmentRectsPt[SUI_HUD_SEGMENT_COUNT];
} SUIHudLayout;

typedef struct SUIHudState {
    bool visible;
    SUIHudKind kind;
    float level; /* [0.0, 1.0] */
    bool muted;
    int filledSegments; /* [0, 16] */
    uint64_t timeoutNs;
    uint64_t lastShowNs;
    uint64_t dismissAtNs;
    uint32_t showCount;
    uint32_t dismissCount;
} SUIHudState;

typedef struct SUIHudOSD SUIHudOSD;

typedef struct SUIHudOSDConfig {
    const HSUISurfaceWindowOps *windowOps; /* NULL = live SkyLight + IOSurface */
    const HSUITheme *initialTheme;
    int displayWidthPt;
    int displayHeightPt;
    double backingScale;
    uint64_t timeoutNs; /* 0 = SUI_HUD_DEFAULT_TIMEOUT_NS */
} SUIHudOSDConfig;

/* Pure state & layout helpers (exposed for ASan/UBSan host unit tests). */
void SUIHudStateInit(SUIHudState *state, uint64_t timeoutNs);
float SUIHudClampLevel(float level);
int SUIHudComputeFilledSegments(float level, bool muted);
const char *SUIHudSymbolForKind(SUIHudKind kind, float level, bool muted);
const char *SUIHudLabelForKind(SUIHudKind kind, bool muted);
void SUIHudStateShow(SUIHudState *state, SUIHudKind kind, float level, bool muted, uint64_t nowNs);
bool SUIHudStateTick(SUIHudState *state, uint64_t nowNs);
void SUIHudStateHide(SUIHudState *state);

void SUIHudComputeRectPt(int displayWidthPt, int displayHeightPt, double widthPt, double heightPt,
                         double *outXPt, double *outYPt);
void SUIHudComputeRectForMenuBarPt(int displayWidthPt, int displayHeightPt, double widthPt,
                                   double heightPt, double menuBarHeightPt, double *outXPt,
                                   double *outYPt);
void SUIHudComputeLayout(const HSUITheme *theme, SUIHudLayout *outLayout);
void SUIHudDrawContent(HSUICanvas *canvas, const HSUITheme *theme, const SUIHudState *state,
                       const SUIHudLayout *layout);

/* Live OSD window controller (non-activating, zero input grab). */
SUIHudOSD *SUIHudOSDCreate(const SUIHudOSDConfig *config);
void SUIHudOSDDestroy(SUIHudOSD *osd);
void SUIHudOSDSetDisplayMetrics(SUIHudOSD *osd, int displayWidthPt, int displayHeightPt,
                                double backingScale);
void SUIHudOSDApplyTheme(SUIHudOSD *osd, const HSUITheme *theme);
void SUIHudOSDSetLocked(SUIHudOSD *osd, bool locked);
void SUIHudOSDShow(SUIHudOSD *osd, SUIHudKind kind, float level, bool muted);
void SUIHudOSDHide(SUIHudOSD *osd);
bool SUIHudOSDIsVisible(const SUIHudOSD *osd);
bool SUIHudOSDGetState(const SUIHudOSD *osd, SUIHudState *outState);

#ifdef __cplusplus
}
#endif

#endif /* SUI_HUD_OSD_H */
