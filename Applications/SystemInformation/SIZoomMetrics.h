/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SI_ZOOM_METRICS_H
#define SI_ZOOM_METRICS_H

#include <math.h>

/*
 * Pure C zoom scale and layout-metric helpers for System Information.
 * Base values match the macOS 10.15 Catalina reference geometry in
 * SILayoutMetrics.h (11 pt caption font, 13 pt detail line height,
 * 16 pt sidebar row height, value tab at 186.0 - 15.5 = 170.5 pt).
 */

static const double kSIZoomScaleDefault = 1.0;
static const double kSIZoomScaleMin = 0.75;
static const double kSIZoomScaleMax = 2.5;
static const double kSIZoomScaleStep = 0.1;

static const double kSIZoomBaseDetailHeadingFontSize = 11.0;
static const double kSIZoomBaseDetailBodyFontSize = 11.0;
static const double kSIZoomBaseDetailLineHeight = 13.0;
static const double kSIZoomBaseDetailHeadingAfterSpacing = 13.0;
static const double kSIZoomBaseDetailValueTabX = 170.5;
static const double kSIZoomBaseSidebarFontSize = 11.0;
static const double kSIZoomBaseSidebarRowHeight = 16.0;
static const double kSIZoomBaseBottomBarFontSize = 11.0;

typedef struct SIZoomScaledMetrics {
    double scale;
    double detailHeadingFontSize;
    double detailBodyFontSize;
    double detailLineHeight;
    double detailHeadingAfterSpacing;
    double valueTabX;
    double sidebarFontSize;
    double sidebarRowHeight;
    double bottomBarFontSize;
} SIZoomScaledMetrics;

static inline double SIZoomClampScale(double scale) {
    if (!isfinite(scale)) {
        return kSIZoomScaleDefault;
    }
    if (scale < kSIZoomScaleMin) {
        return kSIZoomScaleMin;
    }
    if (scale > kSIZoomScaleMax) {
        return kSIZoomScaleMax;
    }
    return scale;
}

static inline double SIZoomStepUp(double scale) {
    double next = SIZoomClampScale(scale) + kSIZoomScaleStep;
    return SIZoomClampScale(round(next * 100.0) / 100.0);
}

static inline double SIZoomStepDown(double scale) {
    double next = SIZoomClampScale(scale) - kSIZoomScaleStep;
    return SIZoomClampScale(round(next * 100.0) / 100.0);
}

static inline double SIZoomResetScale(void) {
    return kSIZoomScaleDefault;
}

static inline SIZoomScaledMetrics SIZoomComputeMetrics(double scale) {
    double s = SIZoomClampScale(scale);
    SIZoomScaledMetrics m;
    m.scale = s;
    m.detailHeadingFontSize = round((kSIZoomBaseDetailHeadingFontSize * s) * 2.0) / 2.0;
    m.detailBodyFontSize = round((kSIZoomBaseDetailBodyFontSize * s) * 2.0) / 2.0;
    m.detailLineHeight = ceil(kSIZoomBaseDetailLineHeight * s);
    m.detailHeadingAfterSpacing = ceil(kSIZoomBaseDetailHeadingAfterSpacing * s);
    m.valueTabX = kSIZoomBaseDetailValueTabX * s;
    m.sidebarFontSize = round((kSIZoomBaseSidebarFontSize * s) * 2.0) / 2.0;
    m.sidebarRowHeight = ceil(kSIZoomBaseSidebarRowHeight * s);
    m.bottomBarFontSize = round((kSIZoomBaseBottomBarFontSize * s) * 2.0) / 2.0;
    return m;
}

#endif /* SI_ZOOM_METRICS_H */
