/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include <math.h>
#include <stdio.h>

#include "../../../../Applications/SystemInformation/SIZoomMetrics.h"

static int gPass = 0;
static int gFail = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (cond) {                                                                                \
            gPass++;                                                                               \
        } else {                                                                                   \
            gFail++;                                                                               \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
        }                                                                                          \
    } while (0)

static int approxEqual(double a, double b) {
    return fabs(a - b) < 1e-9;
}

int main(void) {
    CHECK(approxEqual(kSIZoomScaleDefault, 1.0), "default scale is 1.0");
    CHECK(approxEqual(kSIZoomScaleMin, 0.75), "min scale is 0.75");
    CHECK(approxEqual(kSIZoomScaleMax, 2.5), "max scale is 2.5");
    CHECK(approxEqual(kSIZoomScaleStep, 0.1), "step is 0.1");

    /* Clamping */
    CHECK(approxEqual(SIZoomClampScale(NAN), 1.0), "NaN clamps to default 1.0");
    CHECK(approxEqual(SIZoomClampScale(INFINITY), 1.0), "+Inf clamps to default 1.0");
    CHECK(approxEqual(SIZoomClampScale(-INFINITY), 1.0), "-Inf clamps to default 1.0");
    CHECK(approxEqual(SIZoomClampScale(-1.0), 0.75), "negative clamps to min 0.75");
    CHECK(approxEqual(SIZoomClampScale(0.0), 0.75), "0.0 clamps to min 0.75");
    CHECK(approxEqual(SIZoomClampScale(0.5), 0.75), "0.5 clamps to min 0.75");
    CHECK(approxEqual(SIZoomClampScale(0.75), 0.75), "0.75 stays 0.75");
    CHECK(approxEqual(SIZoomClampScale(1.25), 1.25), "1.25 stays 1.25");
    CHECK(approxEqual(SIZoomClampScale(2.5), 2.5), "2.5 stays 2.5");
    CHECK(approxEqual(SIZoomClampScale(9.9), 2.5), "9.9 clamps to max 2.5");

    /* Step up/down and drift freedom */
    double s = SIZoomResetScale();
    CHECK(approxEqual(s, 1.0), "reset returns 1.0");
    s = SIZoomStepUp(s);
    CHECK(approxEqual(s, 1.1), "1.0 + step = 1.1");
    s = SIZoomStepUp(s);
    CHECK(approxEqual(s, 1.2), "1.1 + step = 1.2");
    s = SIZoomStepDown(s);
    CHECK(approxEqual(s, 1.1), "1.2 - step = 1.1");
    s = SIZoomStepDown(s);
    CHECK(approxEqual(s, 1.0), "1.1 - step = 1.0");

    /* Walk all the way to max and verify clamp */
    for (int i = 0; i < 30; i++) {
        s = SIZoomStepUp(s);
    }
    CHECK(approxEqual(s, 2.5), "repeated step up clamps at 2.5");
    CHECK(approxEqual(SIZoomStepUp(2.5), 2.5), "step up at max stays 2.5");

    /* Walk all the way to min and verify clamp */
    for (int i = 0; i < 30; i++) {
        s = SIZoomStepDown(s);
    }
    CHECK(approxEqual(s, 0.75), "repeated step down clamps at 0.75");
    CHECK(approxEqual(SIZoomStepDown(0.75), 0.75), "step down at min stays 0.75");

    /* Baseline metrics at 1.0 */
    SIZoomScaledMetrics base = SIZoomComputeMetrics(1.0);
    CHECK(approxEqual(base.scale, 1.0), "base.scale == 1.0");
    CHECK(approxEqual(base.detailHeadingFontSize, 11.0), "base.detailHeadingFontSize == 11.0");
    CHECK(approxEqual(base.detailBodyFontSize, 11.0), "base.detailBodyFontSize == 11.0");
    CHECK(approxEqual(base.detailLineHeight, 13.0), "base.detailLineHeight == 13.0");
    CHECK(approxEqual(base.detailHeadingAfterSpacing, 13.0),
          "base.detailHeadingAfterSpacing == 13.0");
    CHECK(approxEqual(base.valueTabX, 170.5), "base.valueTabX == 170.5");
    CHECK(approxEqual(base.sidebarFontSize, 11.0), "base.sidebarFontSize == 11.0");
    CHECK(approxEqual(base.sidebarRowHeight, 16.0), "base.sidebarRowHeight == 16.0");
    CHECK(approxEqual(base.bottomBarFontSize, 11.0), "base.bottomBarFontSize == 11.0");

    /* Out-of-range inputs clamp inside SIZoomComputeMetrics */
    SIZoomScaledMetrics lo = SIZoomComputeMetrics(0.1);
    SIZoomScaledMetrics hi = SIZoomComputeMetrics(10.0);
    CHECK(approxEqual(lo.scale, 0.75), "computeMetrics clamps low scale to 0.75");
    CHECK(approxEqual(hi.scale, 2.5), "computeMetrics clamps high scale to 2.5");
    CHECK(hi.detailHeadingFontSize > base.detailHeadingFontSize, "max heading > base heading");
    CHECK(lo.detailHeadingFontSize < base.detailHeadingFontSize, "min heading < base heading");

    /* Monotonicity and spacing invariants across range */
    SIZoomScaledMetrics prev = SIZoomComputeMetrics(kSIZoomScaleMin);
    int monoOk = 1;
    int lineOk = 1;
    int tabOk = 1;
    for (int step = 0; step <= 35; step++) {
        double curScale = kSIZoomScaleMin + (double)step * 0.05;
        SIZoomScaledMetrics cur = SIZoomComputeMetrics(curScale);
        if (cur.detailHeadingFontSize < prev.detailHeadingFontSize ||
            cur.detailBodyFontSize < prev.detailBodyFontSize ||
            cur.detailLineHeight < prev.detailLineHeight ||
            cur.detailHeadingAfterSpacing < prev.detailHeadingAfterSpacing ||
            cur.valueTabX < prev.valueTabX || cur.sidebarFontSize < prev.sidebarFontSize ||
            cur.sidebarRowHeight < prev.sidebarRowHeight ||
            cur.bottomBarFontSize < prev.bottomBarFontSize) {
            monoOk = 0;
        }
        if (cur.detailLineHeight <= cur.detailBodyFontSize ||
            cur.sidebarRowHeight <= cur.sidebarFontSize) {
            lineOk = 0;
        }
        if (cur.valueTabX <= 0.0) {
            tabOk = 0;
        }
        prev = cur;
    }
    CHECK(monoOk, "all scaled metrics are monotonically non-decreasing");
    CHECK(lineOk, "line height and row height strictly exceed font size");
    CHECK(tabOk, "valueTabX stays positive across zoom range");

    printf("si_zoom_metrics_test: %d checks, %d failures\n", gPass + gFail, gFail);
    return gFail == 0 ? 0 : 1;
}
