/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>

#include "HSUICanvas.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <CoreUI/CoreUI.h>
#include <CoreUI/CoreUISymbols.h>
#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <os/lock.h>
#include <stdlib.h>
#include <string.h>

/* ==========================================================================
 * Internal Helpers & Clamping
 * ========================================================================== */

static inline int32_t hsui_min_i32(int32_t a, int32_t b) {
    return a < b ? a : b;
}
static inline int32_t hsui_max_i32(int32_t a, int32_t b) {
    return a > b ? a : b;
}

static inline double hsui_clamp01(double v) {
    if (!isfinite(v) || v < 0.0) {
        return 0.0;
    }
    if (v > 1.0) {
        return 1.0;
    }
    return v;
}

static inline void hsui_canvas_clip_bounds(const HSUICanvas *c, int32_t *x0, int32_t *y0,
                                           int32_t *x1, int32_t *y1) {
    int32_t cx0 = 0;
    int32_t cy0 = 0;
    int32_t cx1 = c->widthPx;
    int32_t cy1 = c->heightPx;
    if (c->hasClip) {
        cx0 = hsui_max_i32(cx0, c->clipX);
        cy0 = hsui_max_i32(cy0, c->clipY);
        cx1 = hsui_min_i32(cx1, c->clipX + c->clipW);
        cy1 = hsui_min_i32(cy1, c->clipY + c->clipH);
    }
    *x0 = cx0;
    *y0 = cy0;
    *x1 = cx1;
    *y1 = cy1;
}

bool HSUICanvasInit(HSUICanvas *canvas, uint8_t *pixels, int32_t widthPx, int32_t heightPx,
                    size_t bytesPerRow, double scale) {
    if (!canvas || !pixels || widthPx <= 0 || heightPx <= 0) {
        return false;
    }
    if (bytesPerRow < (size_t)widthPx * 4u) {
        return false;
    }
    canvas->pixels = pixels;
    canvas->widthPx = widthPx;
    canvas->heightPx = heightPx;
    canvas->bytesPerRow = bytesPerRow;
    canvas->scale = hm_clamp_scale(scale);
    canvas->hasClip = false;
    canvas->clipX = 0;
    canvas->clipY = 0;
    canvas->clipW = widthPx;
    canvas->clipH = heightPx;
    return true;
}

void HSUICanvasSetClipRectPt(HSUICanvas *canvas, HSUIRectPt clipPt) {
    if (!canvas) {
        return;
    }
    int32_t x0 = hm_pt_to_px(clipPt.x, canvas->scale);
    int32_t y0 = hm_pt_to_px(clipPt.y, canvas->scale);
    int32_t x1 = hm_pt_to_px(clipPt.x + clipPt.width, canvas->scale);
    int32_t y1 = hm_pt_to_px(clipPt.y + clipPt.height, canvas->scale);
    if (x1 < x0) {
        x1 = x0;
    }
    if (y1 < y0) {
        y1 = y0;
    }
    canvas->hasClip = true;
    canvas->clipX = x0;
    canvas->clipY = y0;
    canvas->clipW = x1 - x0;
    canvas->clipH = y1 - y0;
}

void HSUICanvasClearClip(HSUICanvas *canvas) {
    if (!canvas) {
        return;
    }
    canvas->hasClip = false;
    canvas->clipX = 0;
    canvas->clipY = 0;
    canvas->clipW = canvas->widthPx;
    canvas->clipH = canvas->heightPx;
}

void HSUICanvasClear(HSUICanvas *canvas, HSUIColor color) {
    if (!canvas || !canvas->pixels || canvas->widthPx <= 0 || canvas->heightPx <= 0) {
        return;
    }
    uint8_t a = color.a8;
    uint8_t pr = (a == 255) ? color.r8 : (uint8_t)(((uint32_t)color.r8 * a + 127u) / 255u);
    uint8_t pg = (a == 255) ? color.g8 : (uint8_t)(((uint32_t)color.g8 * a + 127u) / 255u);
    uint8_t pb = (a == 255) ? color.b8 : (uint8_t)(((uint32_t)color.b8 * a + 127u) / 255u);
    uint32_t px = ((uint32_t)a << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;

    int32_t x0, y0, x1, y1;
    hsui_canvas_clip_bounds(canvas, &x0, &y0, &x1, &y1);
    for (int32_t y = y0; y < y1; y++) {
        uint32_t *row = (uint32_t *)(canvas->pixels + (size_t)y * canvas->bytesPerRow);
        for (int32_t x = x0; x < x1; x++) {
            row[x] = px;
        }
    }
}

/* ==========================================================================
 * Premultiplied BGRA8 Pixel Primitives (Ported from SystemUIServer.m)
 * ========================================================================== */

static inline void hsui_put_px_premul_unchecked(uint8_t *base, size_t bpr, int32_t x, int32_t y,
                                                uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa) {
    if (sa == 0) {
        return;
    }
    /* Defensively enforce premultiplied invariant: r, g, b <= a. */
    if (sr > sa) {
        sr = sa;
    }
    if (sg > sa) {
        sg = sa;
    }
    if (sb > sa) {
        sb = sa;
    }
    uint32_t *dst = (uint32_t *)(base + (size_t)y * bpr) + x;
    if (sa == 255) {
        *dst = (255u << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | (uint32_t)sb;
        return;
    }
    uint32_t d = *dst;
    uint32_t da = (d >> 24) & 0xffu;
    if (da == 0) {
        *dst = ((uint32_t)sa << 24) | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | (uint32_t)sb;
        return;
    }
    uint32_t inv = 255u - (uint32_t)sa;
    uint32_t or_ = (uint32_t)sr + (((d >> 16) & 0xffu) * inv + 127u) / 255u;
    uint32_t og = (uint32_t)sg + (((d >> 8) & 0xffu) * inv + 127u) / 255u;
    uint32_t ob = (uint32_t)sb + ((d & 0xffu) * inv + 127u) / 255u;
    uint32_t oa = (uint32_t)sa + (da * inv + 127u) / 255u;
    if (or_ > 255u) {
        or_ = 255u;
    }
    if (og > 255u) {
        og = 255u;
    }
    if (ob > 255u) {
        ob = 255u;
    }
    if (oa > 255u) {
        oa = 255u;
    }
    if (or_ > oa) {
        or_ = oa;
    }
    if (og > oa) {
        og = oa;
    }
    if (ob > oa) {
        ob = oa;
    }
    *dst = (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

void HSUICanvasPutPixelPremulPx(HSUICanvas *canvas, int32_t x, int32_t y, uint8_t pr, uint8_t pg,
                                uint8_t pb, uint8_t sa) {
    if (!canvas || !canvas->pixels || sa == 0) {
        return;
    }
    int32_t x0, y0, x1, y1;
    hsui_canvas_clip_bounds(canvas, &x0, &y0, &x1, &y1);
    if (x < x0 || y < y0 || x >= x1 || y >= y1) {
        return;
    }
    hsui_put_px_premul_unchecked(canvas->pixels, canvas->bytesPerRow, x, y, pr, pg, pb, sa);
}

void HSUICanvasPutPixelStraightPx(HSUICanvas *canvas, int32_t x, int32_t y, HSUIColor color) {
    if (!canvas || !canvas->pixels || color.a8 == 0) {
        return;
    }
    uint8_t a = color.a8;
    uint8_t pr = (a == 255) ? color.r8 : (uint8_t)(((uint32_t)color.r8 * a + 127u) / 255u);
    uint8_t pg = (a == 255) ? color.g8 : (uint8_t)(((uint32_t)color.g8 * a + 127u) / 255u);
    uint8_t pb = (a == 255) ? color.b8 : (uint8_t)(((uint32_t)color.b8 * a + 127u) / 255u);
    HSUICanvasPutPixelPremulPx(canvas, x, y, pr, pg, pb, a);
}

static inline void hsui_put_straight_unchecked(uint8_t *base, size_t bpr, int32_t x, int32_t y,
                                               uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0) {
        return;
    }
    if (a == 255) {
        hsui_put_px_premul_unchecked(base, bpr, x, y, r, g, b, 255);
    } else {
        uint8_t pr = (uint8_t)(((uint32_t)r * a + 127u) / 255u);
        uint8_t pg = (uint8_t)(((uint32_t)g * a + 127u) / 255u);
        uint8_t pb = (uint8_t)(((uint32_t)b * a + 127u) / 255u);
        hsui_put_px_premul_unchecked(base, bpr, x, y, pr, pg, pb, a);
    }
}

void HSUICanvasFillRectPx(HSUICanvas *canvas, int32_t x, int32_t y, int32_t w, int32_t h,
                          HSUIColor color) {
    if (!canvas || !canvas->pixels || w <= 0 || h <= 0 || color.a8 == 0) {
        return;
    }
    int32_t cx0, cy0, cx1, cy1;
    hsui_canvas_clip_bounds(canvas, &cx0, &cy0, &cx1, &cy1);
    int32_t rx0 = hsui_max_i32(x, cx0);
    int32_t ry0 = hsui_max_i32(y, cy0);
    int32_t rx1 = hsui_min_i32(x + w, cx1);
    int32_t ry1 = hsui_min_i32(y + h, cy1);
    if (rx0 >= rx1 || ry0 >= ry1) {
        return;
    }
    uint8_t a = color.a8;
    uint8_t pr = (a == 255) ? color.r8 : (uint8_t)(((uint32_t)color.r8 * a + 127u) / 255u);
    uint8_t pg = (a == 255) ? color.g8 : (uint8_t)(((uint32_t)color.g8 * a + 127u) / 255u);
    uint8_t pb = (a == 255) ? color.b8 : (uint8_t)(((uint32_t)color.b8 * a + 127u) / 255u);
    for (int32_t py = ry0; py < ry1; py++) {
        for (int32_t px = rx0; px < rx1; px++) {
            hsui_put_px_premul_unchecked(canvas->pixels, canvas->bytesPerRow, px, py, pr, pg, pb,
                                         a);
        }
    }
}

void HSUICanvasFillRectPt(HSUICanvas *canvas, HSUIRectPt rect, HSUIColor color) {
    if (!canvas || rect.width <= 0.0 || rect.height <= 0.0 || color.a8 == 0) {
        return;
    }
    int32_t x0 = hm_pt_to_px(rect.x, canvas->scale);
    int32_t y0 = hm_pt_to_px(rect.y, canvas->scale);
    int32_t x1 = hm_pt_to_px(rect.x + rect.width, canvas->scale);
    int32_t y1 = hm_pt_to_px(rect.y + rect.height, canvas->scale);
    HSUICanvasFillRectPx(canvas, x0, y0, x1 - x0, y1 - y0, color);
}

/* Signed distance from pixel center (fx, fy) to rounded box [0, rw] x [0, rh].
 * Negative inside, positive outside. */
static inline double hsui_rounded_box_sdf(double fx, double fy, double rw, double rh, double rad) {
    double cx = rw * 0.5;
    double cy = rh * 0.5;
    double qx = fabs(fx - cx) - (cx - rad);
    double qy = fabs(fy - cy) - (cy - rad);
    double ox = qx > 0.0 ? qx : 0.0;
    double oy = qy > 0.0 ? qy : 0.0;
    double outside = sqrt(ox * ox + oy * oy);
    double inside = (qx > qy ? qx : qy);
    if (inside > 0.0) {
        inside = 0.0;
    }
    return outside + inside - rad;
}

void HSUICanvasFillRoundedRectPx(HSUICanvas *canvas, int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                                 double radiusPx, HSUIColor color) {
    if (!canvas || !canvas->pixels || rw <= 0 || rh <= 0 || color.a8 == 0) {
        return;
    }
    double rad = radiusPx;
    if (!isfinite(rad) || rad < 0.0) {
        rad = 0.0;
    }
    if (rad * 2.0 > (double)rw) {
        rad = (double)rw * 0.5;
    }
    if (rad * 2.0 > (double)rh) {
        rad = (double)rh * 0.5;
    }
    int32_t cx0, cy0, cx1, cy1;
    hsui_canvas_clip_bounds(canvas, &cx0, &cy0, &cx1, &cy1);
    int32_t xStart = hsui_max_i32(0, cx0 - rx);
    int32_t yStart = hsui_max_i32(0, cy0 - ry);
    int32_t xEnd = hsui_min_i32(rw, cx1 - rx);
    int32_t yEnd = hsui_min_i32(rh, cy1 - ry);
    if (xStart >= xEnd || yStart >= yEnd) {
        return;
    }
    for (int32_t y = yStart; y < yEnd; y++) {
        double fy = (double)y + 0.5;
        double dy = 0.0;
        if (fy < rad) {
            dy = rad - fy;
        } else if (fy > (double)rh - rad) {
            dy = fy - ((double)rh - rad);
        }
        for (int32_t x = xStart; x < xEnd; x++) {
            double fx = (double)x + 0.5;
            double dx = 0.0;
            if (fx < rad) {
                dx = rad - fx;
            } else if (fx > (double)rw - rad) {
                dx = fx - ((double)rw - rad);
            }
            if (dx > 0.0 && dy > 0.0) {
                double d = sqrt(dx * dx + dy * dy);
                double cov = rad - d + 0.5;
                if (cov <= 0.0) {
                    continue;
                }
                if (cov > 1.0) {
                    cov = 1.0;
                }
                uint8_t pa = (uint8_t)((double)color.a8 * cov + 0.5);
                hsui_put_straight_unchecked(canvas->pixels, canvas->bytesPerRow, rx + x, ry + y,
                                            color.r8, color.g8, color.b8, pa);
            } else {
                hsui_put_straight_unchecked(canvas->pixels, canvas->bytesPerRow, rx + x, ry + y,
                                            color.r8, color.g8, color.b8, color.a8);
            }
        }
    }
}

void HSUICanvasFillRoundedRectPt(HSUICanvas *canvas, HSUIRectPt rect, double radiusPt,
                                 HSUIColor color) {
    if (!canvas || rect.width <= 0.0 || rect.height <= 0.0 || color.a8 == 0) {
        return;
    }
    int32_t x0 = hm_pt_to_px(rect.x, canvas->scale);
    int32_t y0 = hm_pt_to_px(rect.y, canvas->scale);
    int32_t x1 = hm_pt_to_px(rect.x + rect.width, canvas->scale);
    int32_t y1 = hm_pt_to_px(rect.y + rect.height, canvas->scale);
    HSUICanvasFillRoundedRectPx(canvas, x0, y0, x1 - x0, y1 - y0, radiusPt * canvas->scale, color);
}

void HSUICanvasStrokeRoundedRectPt(HSUICanvas *canvas, HSUIRectPt rect, double radiusPt,
                                   double strokeWidthPt, HSUIColor color) {
    if (!canvas || !canvas->pixels || rect.width <= 0.0 || rect.height <= 0.0 ||
        strokeWidthPt <= 0.0 || color.a8 == 0) {
        return;
    }
    int32_t x0 = hm_pt_to_px(rect.x, canvas->scale);
    int32_t y0 = hm_pt_to_px(rect.y, canvas->scale);
    int32_t x1 = hm_pt_to_px(rect.x + rect.width, canvas->scale);
    int32_t y1 = hm_pt_to_px(rect.y + rect.height, canvas->scale);
    int32_t rw = x1 - x0;
    int32_t rh = y1 - y0;
    if (rw <= 0 || rh <= 0) {
        return;
    }
    double swPx = strokeWidthPt * canvas->scale;
    if (swPx < 1.0) {
        swPx = 1.0;
    }
    double rad = radiusPt * canvas->scale;
    if (rad < 0.0) {
        rad = 0.0;
    }
    if (rad * 2.0 > (double)rw) {
        rad = (double)rw * 0.5;
    }
    if (rad * 2.0 > (double)rh) {
        rad = (double)rh * 0.5;
    }

    int32_t cx0, cy0, cx1, cy1;
    hsui_canvas_clip_bounds(canvas, &cx0, &cy0, &cx1, &cy1);
    int32_t xStart = hsui_max_i32(0, cx0 - x0);
    int32_t yStart = hsui_max_i32(0, cy0 - y0);
    int32_t xEnd = hsui_min_i32(rw, cx1 - x0);
    int32_t yEnd = hsui_min_i32(rh, cy1 - y0);
    if (xStart >= xEnd || yStart >= yEnd) {
        return;
    }

    for (int32_t y = yStart; y < yEnd; y++) {
        double fy = (double)y + 0.5;
        for (int32_t x = xStart; x < xEnd; x++) {
            double fx = (double)x + 0.5;
            double sdf = hsui_rounded_box_sdf(fx, fy, (double)rw, (double)rh, rad);
            /* Stroke lies in [-swPx, 0] with 1px AA transition on both edges. */
            double outerCov = hsui_clamp01(0.5 - sdf);
            double innerCov = hsui_clamp01(0.5 - (sdf + swPx));
            double ringCov = outerCov - innerCov;
            if (ringCov <= 0.001) {
                continue;
            }
            uint8_t pa = (uint8_t)((double)color.a8 * ringCov + 0.5);
            hsui_put_straight_unchecked(canvas->pixels, canvas->bytesPerRow, x0 + x, y0 + y,
                                        color.r8, color.g8, color.b8, pa);
        }
    }
}

void HSUICanvasFillCirclePt(HSUICanvas *canvas, double cxPt, double cyPt, double radiusPt,
                            HSUIColor color) {
    if (!canvas || !canvas->pixels || radiusPt <= 0.0 || color.a8 == 0) {
        return;
    }
    double cx = cxPt * canvas->scale;
    double cy = cyPt * canvas->scale;
    double rad = radiusPt * canvas->scale;
    int32_t minX = (int32_t)floor(cx - rad - 1.0);
    int32_t maxX = (int32_t)ceil(cx + rad + 1.0);
    int32_t minY = (int32_t)floor(cy - rad - 1.0);
    int32_t maxY = (int32_t)ceil(cy + rad + 1.0);

    int32_t cx0, cy0, cx1, cy1;
    hsui_canvas_clip_bounds(canvas, &cx0, &cy0, &cx1, &cy1);
    minX = hsui_max_i32(minX, cx0);
    minY = hsui_max_i32(minY, cy0);
    maxX = hsui_min_i32(maxX, cx1);
    maxY = hsui_min_i32(maxY, cy1);

    for (int32_t y = minY; y < maxY; y++) {
        double dy = ((double)y + 0.5) - cy;
        for (int32_t x = minX; x < maxX; x++) {
            double dx = ((double)x + 0.5) - cx;
            double d = sqrt(dx * dx + dy * dy);
            double cov = hsui_clamp01(rad - d + 0.5);
            if (cov <= 0.001) {
                continue;
            }
            uint8_t pa = (uint8_t)((double)color.a8 * cov + 0.5);
            hsui_put_straight_unchecked(canvas->pixels, canvas->bytesPerRow, x, y, color.r8,
                                        color.g8, color.b8, pa);
        }
    }
}

void HSUICanvasDrawHairlineH(HSUICanvas *canvas, double xPt, double yPt, double widthPt,
                             HSUIColor color) {
    if (!canvas || widthPt <= 0.0 || color.a8 == 0) {
        return;
    }
    int32_t x0 = hm_pt_to_px(xPt, canvas->scale);
    int32_t x1 = hm_pt_to_px(xPt + widthPt, canvas->scale);
    int32_t y0 = hm_pt_to_px(yPt, canvas->scale);
    HSUICanvasFillRectPx(canvas, x0, y0, x1 - x0, 1, color);
}

void HSUICanvasDrawHairlineV(HSUICanvas *canvas, double xPt, double yPt, double heightPt,
                             HSUIColor color) {
    if (!canvas || heightPt <= 0.0 || color.a8 == 0) {
        return;
    }
    int32_t x0 = hm_pt_to_px(xPt, canvas->scale);
    int32_t y0 = hm_pt_to_px(yPt, canvas->scale);
    int32_t y1 = hm_pt_to_px(yPt + heightPt, canvas->scale);
    HSUICanvasFillRectPx(canvas, x0, y0, 1, y1 - y0, color);
}

void HSUICanvasDrawClassicBevelPt(HSUICanvas *canvas, HSUIRectPt rect, double radiusPt,
                                  HSUIColor topHighlight, HSUIColor bottomShadow) {
    if (!canvas || !canvas->pixels || rect.width <= 0.0 || rect.height <= 0.0 ||
        (topHighlight.a8 == 0 && bottomShadow.a8 == 0)) {
        return;
    }

    double sc = canvas->scale;
    int32_t x0 = hm_pt_to_px(rect.x, sc);
    int32_t y0 = hm_pt_to_px(rect.y, sc);
    int32_t x1 = hm_pt_to_px(rect.x + rect.width, sc);
    int32_t y1 = hm_pt_to_px(rect.y + rect.height, sc);
    int32_t rw = x1 - x0;
    int32_t rh = y1 - y0;

    /* Inset strictly clears a 1pt outer border at every scale (1px @1x, 2px @1.5x/2x). */
    int32_t insetPx = (int32_t)ceil(1.0 * sc);
    if (insetPx < 1) {
        insetPx = 1;
    }
    int32_t ix0 = x0 + insetPx;
    int32_t iy0 = y0 + insetPx;
    int32_t irw = rw - 2 * insetPx;
    int32_t irh = rh - 2 * insetPx;
    if (irw <= 0 || irh <= 0) {
        return;
    }

    double radPx = (isfinite(radiusPt) && radiusPt > 0.0) ? (radiusPt * sc) : 0.0;
    if (radPx * 2.0 > (double)rw) {
        radPx = (double)rw * 0.5;
    }
    if (radPx * 2.0 > (double)rh) {
        radPx = (double)rh * 0.5;
    }
    double irad = radPx - (double)insetPx;
    if (irad < 0.0) {
        irad = 0.0;
    }
    if (irad * 2.0 > (double)irw) {
        irad = (double)irw * 0.5;
    }
    if (irad * 2.0 > (double)irh) {
        irad = (double)irh * 0.5;
    }

    /* Integer device-pixel bevel thickness keeps straight top/bottom bands razor-sharp
     * without vertical sub-pixel smear (1px @1x/1.5x, 2px @2x, 3px @3x, 4px @4x). */
    int32_t bevelPx = (int32_t)floor(sc + 1e-6);
    if (bevelPx < 1) {
        bevelPx = 1;
    }
    if (bevelPx * 2 > irh) {
        bevelPx = irh / 2;
        if (bevelPx < 1) {
            bevelPx = 1;
        }
    }
    double bwPx = (double)bevelPx;

    int32_t cx0, cy0, cx1, cy1;
    hsui_canvas_clip_bounds(canvas, &cx0, &cy0, &cx1, &cy1);
    int32_t xStart = hsui_max_i32(0, cx0 - ix0);
    int32_t yStart = hsui_max_i32(0, cy0 - iy0);
    int32_t xEnd = hsui_min_i32(irw, cx1 - ix0);
    int32_t yEnd = hsui_min_i32(irh, cy1 - iy0);
    if (xStart >= xEnd || yStart >= yEnd) {
        return;
    }

    double cx = (double)irw * 0.5;
    double cy = (double)irh * 0.5;
    double innerHalfW = cx - irad;
    double innerHalfH = cy - irad;

    /* Skip interior middle rows that cannot intersect either top or bottom bevel arcs. */
    int32_t bandH = (int32_t)ceil(fmax(bwPx, irad)) + 1;
    int32_t topMaxY = hsui_min_i32(irh, bandH);
    int32_t botMinY = hsui_max_i32(0, irh - bandH);

    for (int32_t y = yStart; y < yEnd; y++) {
        if (y >= topMaxY && y < botMinY) {
            y = botMinY - 1;
            continue;
        }
        double fy = (double)y + 0.5;
        double sy = fy - cy;
        double qy = fabs(sy) - innerHalfH;
        for (int32_t x = xStart; x < xEnd; x++) {
            double fx = (double)x + 0.5;
            double sx = fx - cx;
            double qx = fabs(sx) - innerHalfW;

            double ny = 0.0;
            if (qx > 0.0 && qy > 0.0) {
                /* Rounded corner quadrant: radial outward normal tapers highlight/shadow smoothly. */
                double len = sqrt(qx * qx + qy * qy);
                if (len > 1e-9) {
                    ny = (sy < 0.0 ? -qy : qy) / len;
                }
            } else if (qy >= qx) {
                /* Straight top or bottom edge (including 45-degree miter when irad == 0). */
                ny = (sy < 0.0) ? -1.0 : 1.0;
            } else {
                /* Straight vertical left/right edge carries no top/bottom bevel. */
                continue;
            }

            HSUIColor col = (ny < 0.0) ? topHighlight : bottomShadow;
            if (col.a8 == 0) {
                continue;
            }

            double sdf = hsui_rounded_box_sdf(fx, fy, (double)irw, (double)irh, irad);
            double outerCov = hsui_clamp01(0.5 - sdf);
            double innerCov = hsui_clamp01(0.5 - (sdf + bwPx));
            double ringCov = outerCov - innerCov;
            if (ringCov <= 0.001) {
                continue;
            }

            double weight = (ny < 0.0) ? -ny : ny;
            uint8_t pa = (uint8_t)((double)col.a8 * ringCov * weight + 0.5);
            if (pa == 0) {
                continue;
            }
            hsui_put_straight_unchecked(canvas->pixels, canvas->bytesPerRow, ix0 + x, iy0 + y,
                                        col.r8, col.g8, col.b8, pa);
        }
    }
}

/* Distance from point (px, py) to segment (ax, ay)-(bx, by). */
static double hsui_dist_to_segment(double px, double py, double ax, double ay, double bx,
                                   double by) {
    double vx = bx - ax;
    double vy = by - ay;
    double wx = px - ax;
    double wy = py - ay;
    double len2 = vx * vx + vy * vy;
    double t = (len2 > 1e-9) ? ((wx * vx + wy * vy) / len2) : 0.0;
    if (t < 0.0) {
        t = 0.0;
    } else if (t > 1.0) {
        t = 1.0;
    }
    double dx = px - (ax + t * vx);
    double dy = py - (ay + t * vy);
    return sqrt(dx * dx + dy * dy);
}

static void hsui_draw_aa_segment_px(HSUICanvas *canvas, double ax, double ay, double bx, double by,
                                    double halfWidthPx, HSUIColor color) {
    int32_t minX = (int32_t)floor((ax < bx ? ax : bx) - halfWidthPx - 1.5);
    int32_t maxX = (int32_t)ceil((ax > bx ? ax : bx) + halfWidthPx + 1.5);
    int32_t minY = (int32_t)floor((ay < by ? ay : by) - halfWidthPx - 1.5);
    int32_t maxY = (int32_t)ceil((ay > by ? ay : by) + halfWidthPx + 1.5);

    int32_t cx0, cy0, cx1, cy1;
    hsui_canvas_clip_bounds(canvas, &cx0, &cy0, &cx1, &cy1);
    minX = hsui_max_i32(minX, cx0);
    minY = hsui_max_i32(minY, cy0);
    maxX = hsui_min_i32(maxX, cx1);
    maxY = hsui_min_i32(maxY, cy1);

    for (int32_t y = minY; y < maxY; y++) {
        for (int32_t x = minX; x < maxX; x++) {
            double d = hsui_dist_to_segment((double)x + 0.5, (double)y + 0.5, ax, ay, bx, by);
            double cov = hsui_clamp01(halfWidthPx - d + 0.5);
            if (cov <= 0.001) {
                continue;
            }
            uint8_t pa = (uint8_t)((double)color.a8 * cov + 0.5);
            hsui_put_straight_unchecked(canvas->pixels, canvas->bytesPerRow, x, y, color.r8,
                                        color.g8, color.b8, pa);
        }
    }
}

void HSUICanvasDrawCheckmarkPt(HSUICanvas *canvas, HSUIRectPt boxPt, HSUIColor color) {
    if (!canvas || !canvas->pixels || boxPt.width <= 0.0 || boxPt.height <= 0.0 || color.a8 == 0) {
        return;
    }
    double sc = canvas->scale;
    double s = (boxPt.width < boxPt.height ? boxPt.width : boxPt.height) * sc;
    double cx = (boxPt.x + boxPt.width * 0.5) * sc;
    double cy = (boxPt.y + boxPt.height * 0.5) * sc;
    double p0x = cx - s * 0.30;
    double p0y = cy + s * 0.02;
    double p1x = cx - s * 0.06;
    double p1y = cy + s * 0.26;
    double p2x = cx + s * 0.34;
    double p2y = cy - s * 0.24;
    double hw = 0.85 * sc;
    if (hw < 0.65) {
        hw = 0.65;
    }
    hsui_draw_aa_segment_px(canvas, p0x, p0y, p1x, p1y, hw, color);
    hsui_draw_aa_segment_px(canvas, p1x, p1y, p2x, p2y, hw, color);
}

void HSUICanvasDrawChevronRightPt(HSUICanvas *canvas, HSUIRectPt boxPt, HSUIColor color) {
    if (!canvas || !canvas->pixels || boxPt.width <= 0.0 || boxPt.height <= 0.0 || color.a8 == 0) {
        return;
    }
    double sc = canvas->scale;
    double s = (boxPt.width < boxPt.height ? boxPt.width : boxPt.height) * sc;
    double cx = (boxPt.x + boxPt.width * 0.5) * sc;
    double cy = (boxPt.y + boxPt.height * 0.5) * sc;
    double p0x = cx - s * 0.16;
    double p0y = cy - s * 0.28;
    double p1x = cx + s * 0.18;
    double p1y = cy;
    double p2x = cx - s * 0.16;
    double p2y = cy + s * 0.28;
    double hw = 0.75 * sc;
    if (hw < 0.60) {
        hw = 0.60;
    }
    hsui_draw_aa_segment_px(canvas, p0x, p0y, p1x, p1y, hw, color);
    hsui_draw_aa_segment_px(canvas, p1x, p1y, p2x, p2y, hw, color);
}

/* ==========================================================================
 * Premultiplied & Straight Blitters (Strict 4-Edge Clipping, Bilinear Scaling)
 * ========================================================================== */

typedef enum hsui_src_format {
    HSUI_SRC_PREMUL_BGRA = 0,
    HSUI_SRC_PREMUL_RGBA = 1,
    HSUI_SRC_STRAIGHT_RGBA = 2
} hsui_src_format_t;

static inline void hsui_sample_premul_pixel(const uint8_t *src, size_t bpr, int32_t sx, int32_t sy,
                                            hsui_src_format_t fmt, double *pr, double *pg,
                                            double *pb, double *pa) {
    const uint8_t *p = src + (size_t)sy * bpr + (size_t)sx * 4u;
    if (fmt == HSUI_SRC_PREMUL_BGRA) {
        double a = (double)p[3];
        double r = (double)p[2];
        double g = (double)p[1];
        double b = (double)p[0];
        /* Defensively clamp corrupt source channels to <= alpha. */
        *pr = r > a ? a : r;
        *pg = g > a ? a : g;
        *pb = b > a ? a : b;
        *pa = a;
    } else if (fmt == HSUI_SRC_PREMUL_RGBA) {
        double a = (double)p[3];
        double r = (double)p[0];
        double g = (double)p[1];
        double b = (double)p[2];
        *pr = r > a ? a : r;
        *pg = g > a ? a : g;
        *pb = b > a ? a : b;
        *pa = a;
    } else {
        /* Straight RGBA: premultiply BEFORE bilinear filtering so transparent
         * neighbor colors never bleed into opaque edges. */
        double a = (double)p[3];
        double af = a / 255.0;
        *pr = (double)p[0] * af;
        *pg = (double)p[1] * af;
        *pb = (double)p[2] * af;
        *pa = a;
    }
}

static void hsui_blit_internal(HSUICanvas *canvas, HSUIRectPt dstRectPt, const uint8_t *srcPixels,
                               int32_t srcW, int32_t srcH, size_t srcBpr, double opacity,
                               hsui_src_format_t fmt) {
    if (!canvas || !canvas->pixels || !srcPixels || srcW <= 0 || srcH <= 0) {
        return;
    }
    if (srcBpr < (size_t)srcW * 4u) {
        return;
    }
    double op = hsui_clamp01(opacity);
    if (op <= 0.0 || dstRectPt.width <= 0.0 || dstRectPt.height <= 0.0) {
        return;
    }

    int32_t dx0 = hm_pt_to_px(dstRectPt.x, canvas->scale);
    int32_t dy0 = hm_pt_to_px(dstRectPt.y, canvas->scale);
    int32_t dx1 = hm_pt_to_px(dstRectPt.x + dstRectPt.width, canvas->scale);
    int32_t dy1 = hm_pt_to_px(dstRectPt.y + dstRectPt.height, canvas->scale);
    int32_t dw = dx1 - dx0;
    int32_t dh = dy1 - dy0;
    if (dw <= 0 || dh <= 0) {
        return;
    }

    int32_t cx0, cy0, cx1, cy1;
    hsui_canvas_clip_bounds(canvas, &cx0, &cy0, &cx1, &cy1);
    int32_t xStart = hsui_max_i32(dx0, cx0);
    int32_t yStart = hsui_max_i32(dy0, cy0);
    int32_t xEnd = hsui_min_i32(dx1, cx1);
    int32_t yEnd = hsui_min_i32(dy1, cy1);
    if (xStart >= xEnd || yStart >= yEnd) {
        return;
    }

    /* Exact 1:1 fast path (no resampling blur). */
    if (dw == srcW && dh == srcH) {
        for (int32_t y = yStart; y < yEnd; y++) {
            int32_t sy = y - dy0;
            for (int32_t x = xStart; x < xEnd; x++) {
                int32_t sx = x - dx0;
                double pr, pg, pb, pa;
                hsui_sample_premul_pixel(srcPixels, srcBpr, sx, sy, fmt, &pr, &pg, &pb, &pa);
                if (op < 1.0) {
                    pr *= op;
                    pg *= op;
                    pb *= op;
                    pa *= op;
                }
                uint8_t sa = (uint8_t)(pa + 0.5);
                if (sa > 0) {
                    hsui_put_px_premul_unchecked(canvas->pixels, canvas->bytesPerRow, x, y,
                                                 (uint8_t)(pr + 0.5), (uint8_t)(pg + 0.5),
                                                 (uint8_t)(pb + 0.5), sa);
                }
            }
        }
        return;
    }

    /* Bilinear scaling in premultiplied space. */
    for (int32_t y = yStart; y < yEnd; y++) {
        double v = (((double)(y - dy0) + 0.5) * (double)srcH / (double)dh) - 0.5;
        if (v < 0.0) {
            v = 0.0;
        }
        if (v > (double)(srcH - 1)) {
            v = (double)(srcH - 1);
        }
        int32_t sy0 = (int32_t)floor(v);
        int32_t sy1 = (sy0 + 1 < srcH) ? (sy0 + 1) : sy0;
        double fy = v - (double)sy0;

        for (int32_t x = xStart; x < xEnd; x++) {
            double u = (((double)(x - dx0) + 0.5) * (double)srcW / (double)dw) - 0.5;
            if (u < 0.0) {
                u = 0.0;
            }
            if (u > (double)(srcW - 1)) {
                u = (double)(srcW - 1);
            }
            int32_t sx0 = (int32_t)floor(u);
            int32_t sx1 = (sx0 + 1 < srcW) ? (sx0 + 1) : sx0;
            double fx = u - (double)sx0;

            double r00, g00, b00, a00;
            double r10, g10, b10, a10;
            double r01, g01, b01, a01;
            double r11, g11, b11, a11;
            hsui_sample_premul_pixel(srcPixels, srcBpr, sx0, sy0, fmt, &r00, &g00, &b00, &a00);
            hsui_sample_premul_pixel(srcPixels, srcBpr, sx1, sy0, fmt, &r10, &g10, &b10, &a10);
            hsui_sample_premul_pixel(srcPixels, srcBpr, sx0, sy1, fmt, &r01, &g01, &b01, &a01);
            hsui_sample_premul_pixel(srcPixels, srcBpr, sx1, sy1, fmt, &r11, &g11, &b11, &a11);

            double w00 = (1.0 - fx) * (1.0 - fy);
            double w10 = fx * (1.0 - fy);
            double w01 = (1.0 - fx) * fy;
            double w11 = fx * fy;

            double pr = (r00 * w00 + r10 * w10 + r01 * w01 + r11 * w11) * op;
            double pg = (g00 * w00 + g10 * w10 + g01 * w01 + g11 * w11) * op;
            double pb = (b00 * w00 + b10 * w10 + b01 * w01 + b11 * w11) * op;
            double pa = (a00 * w00 + a10 * w10 + a01 * w01 + a11 * w11) * op;

            uint8_t sa = (uint8_t)(pa + 0.5);
            if (sa > 0) {
                hsui_put_px_premul_unchecked(canvas->pixels, canvas->bytesPerRow, x, y,
                                             (uint8_t)(pr + 0.5), (uint8_t)(pg + 0.5),
                                             (uint8_t)(pb + 0.5), sa);
            }
        }
    }
}

void HSUICanvasBlitPremulBGRA(HSUICanvas *canvas, HSUIRectPt dstRectPt, const uint8_t *srcPixels,
                              int32_t srcW, int32_t srcH, size_t srcBpr, double opacity) {
    hsui_blit_internal(canvas, dstRectPt, srcPixels, srcW, srcH, srcBpr, opacity,
                       HSUI_SRC_PREMUL_BGRA);
}

void HSUICanvasBlitPremulRGBA(HSUICanvas *canvas, HSUIRectPt dstRectPt, const uint8_t *srcPixels,
                              int32_t srcW, int32_t srcH, size_t srcBpr, double opacity) {
    hsui_blit_internal(canvas, dstRectPt, srcPixels, srcW, srcH, srcBpr, opacity,
                       HSUI_SRC_PREMUL_RGBA);
}

void HSUICanvasBlitStraightRGBA(HSUICanvas *canvas, HSUIRectPt dstRectPt, const uint8_t *srcPixels,
                                int32_t srcW, int32_t srcH, size_t srcBpr, double opacity) {
    hsui_blit_internal(canvas, dstRectPt, srcPixels, srcW, srcH, srcBpr, opacity,
                       HSUI_SRC_STRAIGHT_RGBA);
}

bool HSUICanvasBlitIOSurface(HSUICanvas *canvas, HSUIRectPt dstRectPt, IOSurfaceRef surface,
                             double opacity) {
    if (!canvas || !surface) {
        return false;
    }
    if (IOSurfaceLock(surface, kIOSurfaceLockReadOnly, NULL) != 0) {
        return false;
    }
    const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surface);
    size_t sw = IOSurfaceGetWidth(surface);
    size_t sh = IOSurfaceGetHeight(surface);
    size_t sbpr = IOSurfaceGetBytesPerRow(surface);
    bool ok = false;
    if (base && sw > 0 && sh > 0 && sbpr >= sw * 4u) {
        HSUICanvasBlitPremulBGRA(canvas, dstRectPt, base, (int32_t)sw, (int32_t)sh, sbpr, opacity);
        ok = true;
    }
    IOSurfaceUnlock(surface, kIOSurfaceLockReadOnly, NULL);
    return ok;
}

/* ==========================================================================
 * CoreText Typography, Font Cache & Ellipsis Truncation (Zero dlopen)
 * ========================================================================== */

#define HSUI_FONT_CACHE_CAP 48

typedef struct hsui_font_cache_entry {
    bool used;
    HSUIFontStyle style;
    int32_t pxSizeTenths;
    uint64_t lastUsed;
    CTFontRef font;
} hsui_font_cache_entry_t;

static os_unfair_lock g_font_lock = OS_UNFAIR_LOCK_INIT;
static hsui_font_cache_entry_t g_font_cache[HSUI_FONT_CACHE_CAP];
static uint64_t g_font_tick = 0;

static CTFontRef hsui_create_ct_font(HSUIFontStyle style, double pxSize) {
    const char *primary = "Inter-Regular";
    const char *fallback = "Helvetica";
    switch (style) {
    case HSUIFontStyleMedium:
        primary = "Inter-Medium";
        fallback = "Helvetica";
        break;
    case HSUIFontStyleSemibold:
        primary = "Inter-SemiBold";
        fallback = "Helvetica-Bold";
        break;
    case HSUIFontStyleBold:
        primary = "Inter-Bold";
        fallback = "Helvetica-Bold";
        break;
    case HSUIFontStyleMonospace:
        primary = "Menlo-Regular";
        fallback = "Courier";
        break;
    case HSUIFontStyleRegular:
    default:
        primary = "Inter-Regular";
        fallback = "Helvetica";
        break;
    }
    CFStringRef name =
        CFStringCreateWithCString(kCFAllocatorDefault, primary, kCFStringEncodingUTF8);
    CTFontRef font = name ? CTFontCreateWithName(name, (CGFloat)pxSize, NULL) : NULL;
    if (name) {
        CFRelease(name);
    }
    if (!font) {
        CFStringRef fb =
            CFStringCreateWithCString(kCFAllocatorDefault, fallback, kCFStringEncodingUTF8);
        if (fb) {
            font = CTFontCreateWithName(fb, (CGFloat)pxSize, NULL);
            CFRelease(fb);
        }
    }
    return font;
}

static CTFontRef hsui_copy_cached_font(HSUIFontStyle style, double ptSize, double scale) {
    double s = hm_clamp_scale(scale);
    if (!isfinite(ptSize) || ptSize < 6.0) {
        ptSize = 13.0;
    }
    double pxSize = ptSize * s;
    int32_t pxTenths = (int32_t)llround(pxSize * 10.0);

    os_unfair_lock_lock(&g_font_lock);
    for (int i = 0; i < HSUI_FONT_CACHE_CAP; i++) {
        if (g_font_cache[i].used && g_font_cache[i].style == style &&
            g_font_cache[i].pxSizeTenths == pxTenths && g_font_cache[i].font) {
            g_font_cache[i].lastUsed = ++g_font_tick;
            CTFontRef ret = (CTFontRef)CFRetain(g_font_cache[i].font);
            os_unfair_lock_unlock(&g_font_lock);
            return ret;
        }
    }
    os_unfair_lock_unlock(&g_font_lock);

    CTFontRef created = hsui_create_ct_font(style, (double)pxTenths / 10.0);
    if (!created) {
        return NULL;
    }

    os_unfair_lock_lock(&g_font_lock);
    int slot = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < HSUI_FONT_CACHE_CAP; i++) {
        if (!g_font_cache[i].used) {
            slot = i;
            break;
        }
        if (g_font_cache[i].lastUsed < oldest) {
            oldest = g_font_cache[i].lastUsed;
            slot = i;
        }
    }
    if (slot >= 0) {
        if (g_font_cache[slot].used && g_font_cache[slot].font) {
            CFRelease(g_font_cache[slot].font);
        }
        g_font_cache[slot].used = true;
        g_font_cache[slot].style = style;
        g_font_cache[slot].pxSizeTenths = pxTenths;
        g_font_cache[slot].lastUsed = ++g_font_tick;
        g_font_cache[slot].font = (CTFontRef)CFRetain(created);
    }
    os_unfair_lock_unlock(&g_font_lock);
    return created;
}

static CTLineRef hsui_create_ct_line(const char *utf8, size_t byteLen, CTFontRef font,
                                     CGColorRef color, double maxWidthPx, bool truncateEnd,
                                     bool *outTruncated) {
    if (outTruncated) {
        *outTruncated = false;
    }
    if (!utf8 || byteLen == 0 || !font) {
        return NULL;
    }

    CFStringRef cfStr = CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8 *)utf8,
                                                (CFIndex)byteLen, kCFStringEncodingUTF8, false);
    if (!cfStr) {
        return NULL;
    }

    const void *keys[2];
    const void *vals[2];
    CFIndex count = 0;
    keys[count] = kCTFontAttributeName;
    vals[count] = (const void *)font;
    count++;
    if (color) {
        keys[count] = kCTForegroundColorAttributeName;
        vals[count] = (const void *)color;
        count++;
    }

    CFDictionaryRef attrs =
        CFDictionaryCreate(kCFAllocatorDefault, keys, vals, count, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef attrStr =
        attrs ? CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs) : NULL;
    CTLineRef line = attrStr ? CTLineCreateWithAttributedString(attrStr) : NULL;
    if (attrStr) {
        CFRelease(attrStr);
    }
    CFRelease(cfStr);

    if (line && truncateEnd && maxWidthPx > 0.0) {
        double w = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
        if (w > maxWidthPx + 0.25) {
            CFStringRef ellStr = CFStringCreateWithCString(kCFAllocatorDefault, "\xE2\x80\xA6",
                                                           kCFStringEncodingUTF8);
            CFAttributedStringRef ellAttr =
                (ellStr && attrs) ? CFAttributedStringCreate(kCFAllocatorDefault, ellStr, attrs)
                                  : NULL;
            CTLineRef ellLine = ellAttr ? CTLineCreateWithAttributedString(ellAttr) : NULL;
            if (ellLine) {
                CTLineRef trunc =
                    CTLineCreateTruncatedLine(line, maxWidthPx, kCTLineTruncationEnd, ellLine);
                if (trunc) {
                    CFRelease(line);
                    line = trunc;
                    if (outTruncated) {
                        *outTruncated = true;
                    }
                }
                CFRelease(ellLine);
            }
            if (ellAttr) {
                CFRelease(ellAttr);
            }
            if (ellStr) {
                CFRelease(ellStr);
            }
        }
    }

    if (attrs) {
        CFRelease(attrs);
    }
    return line;
}

double HSUICanvasMeasureTextPrefix(const char *utf8, size_t byteLen, double ptSize,
                                   HSUIFontStyle style, double scale) {
    if (!utf8 || byteLen == 0) {
        return 0.0;
    }
    double s = hm_clamp_scale(scale);
    @autoreleasepool {
        CTFontRef font = hsui_copy_cached_font(style, ptSize, s);
        if (!font) {
            return (double)byteLen * ptSize * 0.55;
        }
        CTLineRef line = hsui_create_ct_line(utf8, byteLen, font, NULL, 0.0, false, NULL);
        double wPx = 0.0;
        if (line) {
            wPx = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
            CFRelease(line);
        }
        CFRelease(font);
        return hm_px_to_pt(wPx, s);
    }
}

double HSUICanvasMeasureText(const char *utf8, double ptSize, HSUIFontStyle style, double scale) {
    if (!utf8 || !utf8[0]) {
        return 0.0;
    }
    return HSUICanvasMeasureTextPrefix(utf8, strlen(utf8), ptSize, style, scale);
}

void HSUICanvasDrawText(HSUICanvas *canvas, HSUIRectPt boxPt, const char *utf8, double ptSize,
                        HSUIFontStyle style, HSUITextAlign align, HSUIColor color, bool truncateEnd,
                        bool *outTruncated, double *outDrawnWidthPt) {
    if (outTruncated) {
        *outTruncated = false;
    }
    if (outDrawnWidthPt) {
        *outDrawnWidthPt = 0.0;
    }
    if (!canvas || !canvas->pixels || !utf8 || !utf8[0] || color.a8 == 0 || boxPt.width <= 0.0 ||
        boxPt.height <= 0.0) {
        return;
    }

    double sc = canvas->scale;
    @autoreleasepool {
        CTFontRef font = hsui_copy_cached_font(style, ptSize, sc);
        if (!font) {
            return;
        }
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        if (!cs) {
            CFRelease(font);
            return;
        }
        CGBitmapInfo bi = (CGBitmapInfo)kCGBitmapByteOrder32Little |
                          (CGBitmapInfo)kCGImageAlphaPremultipliedFirst;
        CGContextRef ctx =
            CGBitmapContextCreate(canvas->pixels, (size_t)canvas->widthPx, (size_t)canvas->heightPx,
                                  8, canvas->bytesPerRow, cs, bi);
        if (!ctx) {
            CGColorSpaceRelease(cs);
            CFRelease(font);
            return;
        }

        CGContextSetAllowsAntialiasing(ctx, true);
        CGContextSetShouldAntialias(ctx, true);
        CGContextSetAllowsFontSmoothing(ctx, true);
        CGContextSetShouldSmoothFonts(ctx, true);

        /* Respect canvas clip rect AND boxPt bounds in CG bottom-up coordinates. */
        int32_t cx0, cy0, cx1, cy1;
        hsui_canvas_clip_bounds(canvas, &cx0, &cy0, &cx1, &cy1);
        CGRect clipCg = CGRectMake((CGFloat)cx0, (CGFloat)(canvas->heightPx - cy1),
                                   (CGFloat)(cx1 - cx0), (CGFloat)(cy1 - cy0));
        CGContextClipToRect(ctx, clipCg);

        CGFloat rgba[4] = {(CGFloat)color.r, (CGFloat)color.g, (CGFloat)color.b, (CGFloat)color.a};
        CGColorRef cgColor = CGColorCreate(cs, rgba);

        double maxWidthPx = boxPt.width * sc;
        bool truncated = false;
        CTLineRef line = hsui_create_ct_line(utf8, strlen(utf8), font, cgColor, maxWidthPx,
                                             truncateEnd, &truncated);
        if (outTruncated) {
            *outTruncated = truncated;
        }
        if (line) {
            double lineWPx = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
            if (outDrawnWidthPt) {
                *outDrawnWidthPt = hm_px_to_pt(lineWPx, sc);
            }
            double xPx = boxPt.x * sc;
            if (align == HSUITextAlignCenter) {
                xPx += (maxWidthPx - lineWPx) * 0.5;
            } else if (align == HSUITextAlignRight) {
                xPx += (maxWidthPx - lineWPx);
            }
            xPx = floor(xPx + 0.5);

            CGFloat capH = CTFontGetCapHeight(font);
            if (capH <= 0.0) {
                capH = (CGFloat)(ptSize * sc * 0.72);
            }
            double boxBottomCg = (double)canvas->heightPx - (boxPt.y + boxPt.height) * sc;
            double baselineY = floor(boxBottomCg + (boxPt.height * sc - (double)capH) * 0.5 + 0.5);

            CGContextTranslateCTM(ctx, (CGFloat)xPx, (CGFloat)baselineY);
            CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
            CGContextSetTextPosition(ctx, 0.0, 0.0);
            CTLineDraw(line, ctx);
            CFRelease(line);
        }

        if (cgColor) {
            CGColorRelease(cgColor);
        }
        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
        CFRelease(font);
    }
}

/* ==========================================================================
 * Geometric Shortcut Modifier Glyphs (⌘, ⇧, ⌥, ⌃)
 * ========================================================================== */

static void hsui_stroke_box_pt(HSUICanvas *c, double x, double y, double w, double h,
                               HSUIColor col) {
    if (w < 2.0 || h < 2.0) {
        return;
    }
    HSUICanvasFillRectPt(c, HSUIRectMake(x, y, w, 1.0), col);
    HSUICanvasFillRectPt(c, HSUIRectMake(x, y + h - 1.0, w, 1.0), col);
    HSUICanvasFillRectPt(c, HSUIRectMake(x, y + 1.0, 1.0, h - 2.0), col);
    HSUICanvasFillRectPt(c, HSUIRectMake(x + w - 1.0, y + 1.0, 1.0, h - 2.0), col);
}

static void hsui_draw_command_glyph_pt(HSUICanvas *c, double x, HSUIRectPt box, HSUIColor col) {
    double gy = box.y + (box.height - 9.0) * 0.5;
    hsui_stroke_box_pt(c, x + 2.0, gy + 2.0, 5.0, 5.0, col);
    hsui_stroke_box_pt(c, x, gy, 3.0, 3.0, col);
    hsui_stroke_box_pt(c, x + 6.0, gy, 3.0, 3.0, col);
    hsui_stroke_box_pt(c, x, gy + 6.0, 3.0, 3.0, col);
    hsui_stroke_box_pt(c, x + 6.0, gy + 6.0, 3.0, 3.0, col);
}

static void hsui_draw_shift_glyph_pt(HSUICanvas *c, double x, HSUIRectPt box, HSUIColor col) {
    double sc = c->scale;
    double gy = (box.y + (box.height - 9.0) * 0.5) * sc;
    double gx = x * sc;
    double hw = 0.55 * sc;
    hsui_draw_aa_segment_px(c, gx + 4.5 * sc, gy + 0.5 * sc, gx + 0.5 * sc, gy + 4.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 4.5 * sc, gy + 0.5 * sc, gx + 8.5 * sc, gy + 4.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 0.5 * sc, gy + 4.5 * sc, gx + 2.5 * sc, gy + 4.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 6.5 * sc, gy + 4.5 * sc, gx + 8.5 * sc, gy + 4.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 2.5 * sc, gy + 4.5 * sc, gx + 2.5 * sc, gy + 8.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 6.5 * sc, gy + 4.5 * sc, gx + 6.5 * sc, gy + 8.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 2.5 * sc, gy + 8.5 * sc, gx + 6.5 * sc, gy + 8.5 * sc, hw, col);
}

static void hsui_draw_option_glyph_pt(HSUICanvas *c, double x, HSUIRectPt box, HSUIColor col) {
    double sc = c->scale;
    double gy = (box.y + (box.height - 9.0) * 0.5) * sc;
    double gx = x * sc;
    double hw = 0.55 * sc;
    hsui_draw_aa_segment_px(c, gx + 0.5 * sc, gy + 1.5 * sc, gx + 3.0 * sc, gy + 1.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 3.0 * sc, gy + 1.5 * sc, gx + 6.0 * sc, gy + 7.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 6.0 * sc, gy + 7.5 * sc, gx + 8.5 * sc, gy + 7.5 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 5.0 * sc, gy + 1.5 * sc, gx + 8.5 * sc, gy + 1.5 * sc, hw, col);
}

static void hsui_draw_control_glyph_pt(HSUICanvas *c, double x, HSUIRectPt box, HSUIColor col) {
    double sc = c->scale;
    double gy = (box.y + (box.height - 9.0) * 0.5) * sc;
    double gx = x * sc;
    double hw = 0.55 * sc;
    hsui_draw_aa_segment_px(c, gx + 1.0 * sc, gy + 6.0 * sc, gx + 4.5 * sc, gy + 2.0 * sc, hw, col);
    hsui_draw_aa_segment_px(c, gx + 4.5 * sc, gy + 2.0 * sc, gx + 8.0 * sc, gy + 6.0 * sc, hw, col);
}

static int hsui_match_modifier(const unsigned char *p) {
    if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0x98) {
        return 1; /* Command ⌘ */
    }
    if (p[0] == 0xE2 && p[1] == 0x87 && p[2] == 0xA7) {
        return 2; /* Shift ⇧ */
    }
    if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0xA5) {
        return 3; /* Option ⌥ */
    }
    if (p[0] == 0xE2 && p[1] == 0x8C && p[2] == 0x83) {
        return 4; /* Control ⌃ */
    }
    return 0;
}

double HSUICanvasMeasureShortcut(const char *utf8, double ptSize, double scale) {
    if (!utf8 || !utf8[0]) {
        return 0.0;
    }
    double w = 0.0;
    const unsigned char *p = (const unsigned char *)utf8;
    while (*p) {
        if (hsui_match_modifier(p) != 0) {
            w += 11.0;
            p += 3;
        } else {
            w += HSUICanvasMeasureText((const char *)p, ptSize, HSUIFontStyleRegular, scale);
            break;
        }
    }
    return w;
}

void HSUICanvasDrawShortcut(HSUICanvas *canvas, HSUIRectPt boxPt, const char *utf8, double ptSize,
                            HSUITextAlign align, HSUIColor color) {
    if (!canvas || !utf8 || !utf8[0] || color.a8 == 0 || boxPt.width <= 0.0 ||
        boxPt.height <= 0.0) {
        return;
    }
    double totalW = HSUICanvasMeasureShortcut(utf8, ptSize, canvas->scale);
    double cx = boxPt.x;
    if (align == HSUITextAlignRight) {
        cx = boxPt.x + boxPt.width - totalW;
    } else if (align == HSUITextAlignCenter) {
        cx = boxPt.x + (boxPt.width - totalW) * 0.5;
    }

    const unsigned char *p = (const unsigned char *)utf8;
    while (*p) {
        int mod = hsui_match_modifier(p);
        if (mod == 1) {
            hsui_draw_command_glyph_pt(canvas, cx, boxPt, color);
            cx += 11.0;
            p += 3;
        } else if (mod == 2) {
            hsui_draw_shift_glyph_pt(canvas, cx, boxPt, color);
            cx += 11.0;
            p += 3;
        } else if (mod == 3) {
            hsui_draw_option_glyph_pt(canvas, cx, boxPt, color);
            cx += 11.0;
            p += 3;
        } else if (mod == 4) {
            hsui_draw_control_glyph_pt(canvas, cx, boxPt, color);
            cx += 11.0;
            p += 3;
        } else {
            double remW = (boxPt.x + boxPt.width) - cx;
            if (remW > 0.0) {
                HSUICanvasDrawText(canvas, HSUIRectMake(cx, boxPt.y, remW, boxPt.height),
                                   (const char *)p, ptSize, HSUIFontStyleRegular, HSUITextAlignLeft,
                                   color, false, NULL, NULL);
            }
            break;
        }
    }
}

/* ==========================================================================
 * CoreUI Vector Symbol Renderer with Bounded 128-Entry LRU Cache
 * ========================================================================== */

#define HSUI_SYM_CACHE_CAP 128

typedef struct hsui_sym_entry {
    bool used;
    char name[64];
    int32_t ptTenths;
    int32_t scaleHundredths;
    uint32_t rgba32;
    uint64_t lastUsed;
    size_t w;
    size_t h;
    size_t bpr;
    uint8_t *rgba;
} hsui_sym_entry_t;

static os_unfair_lock g_sym_lock = OS_UNFAIR_LOCK_INIT;
static hsui_sym_entry_t g_sym_cache[HSUI_SYM_CACHE_CAP];
static uint64_t g_sym_tick = 0;
static uint64_t g_sym_hits = 0;
static uint64_t g_sym_misses = 0;
static uint64_t g_sym_evictions = 0;
static HSUISymbolRasterizeFn g_sym_provider = NULL;
static void *g_sym_provider_ctx = NULL;

static bool hsui_default_coreui_symbol_rasterize(const char *symbolName, double pointSize,
                                                 double scale, HSUIColor tint,
                                                 uint8_t **outPremulRGBA, size_t *outW,
                                                 size_t *outH, size_t *outBpr, void *ctx) {
    (void)ctx;
    if (!symbolName || !symbolName[0] || !outPremulRGBA || !outW || !outH || !outBpr) {
        return false;
    }
    CFStringRef cfName =
        CFStringCreateWithCString(kCFAllocatorDefault, symbolName, kCFStringEncodingUTF8);
    if (!cfName) {
        return false;
    }
    CGImageRef img =
        CUICopyTintedSystemSymbolImage(cfName, pointSize, scale, tint.r, tint.g, tint.b, tint.a);
    CFRelease(cfName);
    if (!img) {
        return false;
    }

    size_t iw = CGImageGetWidth(img);
    size_t ih = CGImageGetHeight(img);
    size_t ibpr = CGImageGetBytesPerRow(img);
    if (iw == 0 || ih == 0 || ibpr < iw * 4u) {
        CGImageRelease(img);
        return false;
    }

    CGDataProviderRef prov = CGImageGetDataProvider(img);
    CFDataRef data = prov ? CGDataProviderCopyData(prov) : NULL;
    if (!data) {
        CGImageRelease(img);
        return false;
    }
    const uint8_t *bytes = CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);
    size_t need = ih * ibpr;
    if (!bytes || (size_t)len < need) {
        CFRelease(data);
        CGImageRelease(img);
        return false;
    }

    uint8_t *copy = (uint8_t *)malloc(need);
    if (!copy) {
        CFRelease(data);
        CGImageRelease(img);
        return false;
    }
    memcpy(copy, bytes, need);
    CFRelease(data);
    CGImageRelease(img);

    *outPremulRGBA = copy;
    *outW = iw;
    *outH = ih;
    *outBpr = ibpr;
    return true;
}

void HSUICanvasSetSymbolProvider(HSUISymbolRasterizeFn fn, void *ctx) {
    os_unfair_lock_lock(&g_sym_lock);
    g_sym_provider = fn;
    g_sym_provider_ctx = ctx;
    for (int i = 0; i < HSUI_SYM_CACHE_CAP; i++) {
        free(g_sym_cache[i].rgba);
        g_sym_cache[i].rgba = NULL;
        g_sym_cache[i].used = false;
    }
    g_sym_tick = 0;
    g_sym_hits = 0;
    g_sym_misses = 0;
    g_sym_evictions = 0;
    os_unfair_lock_unlock(&g_sym_lock);
}

void HSUICanvasClearSymbolCache(void) {
    os_unfair_lock_lock(&g_sym_lock);
    for (int i = 0; i < HSUI_SYM_CACHE_CAP; i++) {
        free(g_sym_cache[i].rgba);
        g_sym_cache[i].rgba = NULL;
        g_sym_cache[i].used = false;
    }
    g_sym_tick = 0;
    g_sym_hits = 0;
    g_sym_misses = 0;
    g_sym_evictions = 0;
    os_unfair_lock_unlock(&g_sym_lock);
}

void HSUICanvasGetSymbolCacheStats(HSUISymbolCacheStats *outStats) {
    if (!outStats) {
        return;
    }
    os_unfair_lock_lock(&g_sym_lock);
    size_t count = 0;
    for (int i = 0; i < HSUI_SYM_CACHE_CAP; i++) {
        if (g_sym_cache[i].used) {
            count++;
        }
    }
    outStats->entries = count;
    outStats->capacity = HSUI_SYM_CACHE_CAP;
    outStats->hits = g_sym_hits;
    outStats->misses = g_sym_misses;
    outStats->evictions = g_sym_evictions;
    os_unfair_lock_unlock(&g_sym_lock);
}

bool HSUICanvasDrawSymbol(HSUICanvas *canvas, double centerXPt, double centerYPt,
                          const char *symbolName, double pointSize, HSUIColor tint) {
    if (!canvas || !canvas->pixels || !symbolName || !symbolName[0] || pointSize <= 0.0 ||
        tint.a8 == 0) {
        return false;
    }
    double sc = canvas->scale;
    int32_t ptTenths = (int32_t)llround(pointSize * 10.0);
    int32_t scHundredths = (int32_t)llround(sc * 100.0);
    uint32_t rgba32 = ((uint32_t)tint.r8 << 24) | ((uint32_t)tint.g8 << 16) |
                      ((uint32_t)tint.b8 << 8) | (uint32_t)tint.a8;

    os_unfair_lock_lock(&g_sym_lock);
    for (int i = 0; i < HSUI_SYM_CACHE_CAP; i++) {
        hsui_sym_entry_t *e = &g_sym_cache[i];
        if (e->used && e->ptTenths == ptTenths && e->scaleHundredths == scHundredths &&
            e->rgba32 == rgba32 && strcmp(e->name, symbolName) == 0 && e->rgba) {
            e->lastUsed = ++g_sym_tick;
            g_sym_hits++;
            size_t iw = e->w;
            size_t ih = e->h;
            size_t ibpr = e->bpr;
            /* Copy out pointer data under lock or blit directly? Blitting is fast
             * and strictly touches caller's canvas, while holding the small mutex
             * guarantees e->rgba stays alive without an extra malloc per draw. */
            double wPt = hm_px_to_pt((double)iw, sc);
            double hPt = hm_px_to_pt((double)ih, sc);
            HSUIRectPt dst = HSUIRectMake(centerXPt - wPt * 0.5, centerYPt - hPt * 0.5, wPt, hPt);
            HSUICanvasBlitPremulRGBA(canvas, dst, e->rgba, (int32_t)iw, (int32_t)ih, ibpr, 1.0);
            os_unfair_lock_unlock(&g_sym_lock);
            return true;
        }
    }
    HSUISymbolRasterizeFn provider =
        g_sym_provider ? g_sym_provider : hsui_default_coreui_symbol_rasterize;
    void *providerCtx = g_sym_provider ? g_sym_provider_ctx : NULL;
    g_sym_misses++;
    os_unfair_lock_unlock(&g_sym_lock);

    uint8_t *rgba = NULL;
    size_t iw = 0, ih = 0, ibpr = 0;
    if (!provider(symbolName, pointSize, sc, tint, &rgba, &iw, &ih, &ibpr, providerCtx) || !rgba ||
        iw == 0 || ih == 0 || ibpr < iw * 4u) {
        free(rgba);
        return false;
    }

    double wPt = hm_px_to_pt((double)iw, sc);
    double hPt = hm_px_to_pt((double)ih, sc);
    HSUIRectPt dst = HSUIRectMake(centerXPt - wPt * 0.5, centerYPt - hPt * 0.5, wPt, hPt);
    HSUICanvasBlitPremulRGBA(canvas, dst, rgba, (int32_t)iw, (int32_t)ih, ibpr, 1.0);

    os_unfair_lock_lock(&g_sym_lock);
    int slot = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < HSUI_SYM_CACHE_CAP; i++) {
        if (!g_sym_cache[i].used) {
            slot = i;
            break;
        }
        if (g_sym_cache[i].lastUsed < oldest) {
            oldest = g_sym_cache[i].lastUsed;
            slot = i;
        }
    }
    if (slot >= 0) {
        hsui_sym_entry_t *e = &g_sym_cache[slot];
        if (e->used) {
            free(e->rgba);
            g_sym_evictions++;
        }
        e->used = true;
        strncpy(e->name, symbolName, sizeof(e->name) - 1);
        e->name[sizeof(e->name) - 1] = '\0';
        e->ptTenths = ptTenths;
        e->scaleHundredths = scHundredths;
        e->rgba32 = rgba32;
        e->lastUsed = ++g_sym_tick;
        e->w = iw;
        e->h = ih;
        e->bpr = ibpr;
        e->rgba = rgba;
    } else {
        free(rgba);
    }
    os_unfair_lock_unlock(&g_sym_lock);
    return true;
}
