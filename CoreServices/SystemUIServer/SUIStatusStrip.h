/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_STATUS_STRIP_H
#define SUI_STATUS_STRIP_H

#include <HarmonyShellUI/HSUICanvas.h>
#include <HarmonyShellUI/HSUISurfaceWindow.h>
#include <HarmonyShellUI/HSUITheme.h>

#include "StatusBarIPC.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SUIStatusStrip SUIStatusStrip;

/*
 * Snapshot of one visible third-party NSStatusItem passed into SUIStatusStrip
 * layout and rendering. Either iconSurfaceId (live EdenOS IOSurface) or
 * iconPixels (premultiplied BGRA8 buffer for offscreen tests/renders) may be set.
 */
typedef struct SUIStatusStripClientItem {
    uint32_t itemId;
    char title[SUI_TITLE_MAX];
    float length;
    bool visible;
    uint32_t iconSurfaceId;
    IOSurfaceRef iconSurface;
    const uint8_t *iconPixels;
    int32_t iconWidthPx;
    int32_t iconHeightPx;
    size_t iconBytesPerRow;
} SUIStatusStripClientItem;

/* Complete state rendered by the top-right status strip. */
typedef struct SUIStatusStripSnapshot {
    const char *clockText;
    bool darkMode;
    bool wifiUp;
    bool netUp;
    bool audioMuted;
    float audioVolume;
    uint32_t activePopover; /* SUI_POPOVER_* */
    uint32_t hoverBuiltin;  /* SUI_POPOVER_* */
    uint32_t hoverItemId;   /* Client item_id or 0 */
    const SUIStatusStripClientItem *clientItems;
    size_t clientItemCount;
    int8_t wallpaperTopDark; /* 0=unset, 1=light wallpaper, 2=dark wallpaper */
} SUIStatusStripSnapshot;

/*
 * Single-source-of-truth status strip layout in logical points.
 * Both drawing and hit-testing consume this exact struct.
 */
typedef struct SUIStatusStripLayout {
    double originXPt; /* Screen X of strip left edge (displayWidthPt - widthPt) */
    double widthPt;   /* Dynamic strip width computed from real items */
    double heightPt;  /* Strip height in logical points */
    double scale;     /* Backing scale used to measure text */

    HSUIRectPt clockRect;      /* Strip-local */
    HSUIRectPt appearanceRect; /* Strip-local */
    HSUIRectPt wifiRect;       /* Strip-local */
    HSUIRectPt soundRect;      /* Strip-local */

    bool hasDivider;
    double dividerXPt; /* Strip-local */

    size_t visibleClientCount;
    uint32_t clientIds[SUI_MAX_CLIENT_ITEMS];
    HSUIRectPt clientRects[SUI_MAX_CLIENT_ITEMS]; /* Strip-local */
} SUIStatusStripLayout;

typedef enum SUIStatusStripHitKind {
    SUI_STRIP_HIT_NONE = 0,
    SUI_STRIP_HIT_BUILTIN = 1,
    SUI_STRIP_HIT_CLIENT_ITEM = 2,
} SUIStatusStripHitKind;

typedef struct SUIStatusStripHitResult {
    SUIStatusStripHitKind kind;
    uint32_t builtinPopover; /* Valid when kind == SUI_STRIP_HIT_BUILTIN */
    uint32_t clientItemId;   /* Valid when kind == SUI_STRIP_HIT_CLIENT_ITEM */
    HSUIRectPt screenRect;   /* Screen-space rect of hit item */
} SUIStatusStripHitResult;

typedef struct SUIStatusStripConfig {
    double displayWidthPt;
    double heightPt;
    double backingScale;
    int32_t windowLevel; /* Default 26 (menubar extra level) when <= 0 */
    const HSUITheme *initialTheme;
    const HSUISurfaceWindowOps *windowOps; /* NULL = live SkyLight + IOSurface */
} SUIStatusStripConfig;

/* Pure layout computation: computes dynamic strip width and right-to-left rects. */
bool SUIStatusStripComputeLayout(const HSUITheme *theme, double displayWidthPt, double heightPt,
                                 double backingScale, const SUIStatusStripSnapshot *snap,
                                 SUIStatusStripLayout *outLayout);

/* Pure drawing onto an HSUICanvas using the exact layout produced by ComputeLayout. */
bool SUIStatusStripDrawCanvas(HSUICanvas *canvas, const HSUITheme *theme,
                              const SUIStatusStripSnapshot *snap,
                              const SUIStatusStripLayout *layout);

/* Pure hit-testing in screen coordinates against a computed layout. */
SUIStatusStripHitResult SUIStatusStripHitTestLayout(const SUIStatusStripLayout *layout,
                                                    double screenXPt, double screenYPt);

/* Lifecycle & live window operations backed by HSUISurfaceWindow. */
SUIStatusStrip *SUIStatusStripCreate(const SUIStatusStripConfig *cfg);
void SUIStatusStripDestroy(SUIStatusStrip *strip);

uint32_t SUIStatusStripGetWindowID(const SUIStatusStrip *strip);
bool SUIStatusStripApplyTheme(SUIStatusStrip *strip, const HSUITheme *theme);
bool SUIStatusStripSetDisplayMetrics(SUIStatusStrip *strip, double displayWidthPt,
                                     double backingScale);
bool SUIStatusStripRender(SUIStatusStrip *strip, const SUIStatusStripSnapshot *snap);

/*
 * Lock-shield transition handling:
 * - On lock (false -> true): renders a clean strip (clearing any hover/active
 *   pill) if cleanSnap is provided, then suppresses subsequent draws while
 *   keeping the strip window ordered-in beneath SkyLight's lock shield so
 *   unlock never flashes SkyLight's fallback clock.
 * - On unlock (true -> false): clears locked, renders the full strip, and
 *   orders the strip window above.
 */
void SUIStatusStripSetLocked(SUIStatusStrip *strip, bool locked,
                             const SUIStatusStripSnapshot *cleanSnap);
bool SUIStatusStripIsLocked(const SUIStatusStrip *strip);
bool SUIStatusStripOrderAbove(SUIStatusStrip *strip);

SUIStatusStripLayout SUIStatusStripGetLayout(const SUIStatusStrip *strip);
SUIStatusStripHitResult SUIStatusStripHitTest(const SUIStatusStrip *strip, double screenXPt,
                                              double screenYPt);

#ifdef __cplusplus
}
#endif

#endif /* SUI_STATUS_STRIP_H */
