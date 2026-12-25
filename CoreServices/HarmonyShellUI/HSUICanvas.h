/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef HARMONY_SHELL_UI_CANVAS_H
#define HARMONY_SHELL_UI_CANVAS_H

#include <IOSurface/IOSurface.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "HSUITheme.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * Logical-Point Geometry Types (top-left origin)
 * ========================================================================== */

typedef struct HSUIPointPt {
    double x;
    double y;
} HSUIPointPt;

typedef struct HSUISizePt {
    double width;
    double height;
} HSUISizePt;

typedef struct HSUIRectPt {
    double x;
    double y;
    double width;
    double height;
} HSUIRectPt;

static inline HSUIRectPt HSUIRectMake(double x, double y, double width, double height) {
    HSUIRectPt r = {x, y, width, height};
    return r;
}

static inline bool HSUIRectContainsPoint(HSUIRectPt r, HSUIPointPt p) {
    if (r.width <= 0.0 || r.height <= 0.0) {
        return false;
    }
    return p.x >= r.x && p.x < (r.x + r.width) && p.y >= r.y && p.y < (r.y + r.height);
}

static inline HSUIColor HSUIColorFromRGBA8(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    HSUIColor c;
    c.r = (double)r / 255.0;
    c.g = (double)g / 255.0;
    c.b = (double)b / 255.0;
    c.a = (double)a / 255.0;
    c.r8 = r;
    c.g8 = g;
    c.b8 = b;
    c.a8 = a;
    return c;
}

static inline HSUIColor HSUIColorScaleAlpha(HSUIColor c, double factor) {
    if (factor < 0.0) {
        factor = 0.0;
    }
    if (factor > 1.0) {
        factor = 1.0;
    }
    c.a *= factor;
    double a255 = c.a * 255.0 + 0.5;
    if (a255 < 0.0) {
        a255 = 0.0;
    }
    if (a255 > 255.0) {
        a255 = 255.0;
    }
    c.a8 = (uint8_t)a255;
    return c;
}

/* ==========================================================================
 * Canvas Target (Premultiplied BGRA8888, top-left origin)
 * ========================================================================== */

typedef struct HSUICanvas {
    uint8_t *pixels;
    int32_t widthPx;
    int32_t heightPx;
    size_t bytesPerRow;
    double scale; /* Always clamped to [1.0, 4.0]. */
    bool hasClip;
    int32_t clipX;
    int32_t clipY;
    int32_t clipW;
    int32_t clipH;
} HSUICanvas;

/* Initialize a canvas over caller-owned BGRA8 premultiplied pixel memory.
 * Returns false if pixels == NULL, dimensions <= 0, or bytesPerRow < widthPx * 4. */
bool HSUICanvasInit(HSUICanvas *canvas, uint8_t *pixels, int32_t widthPx, int32_t heightPx,
                    size_t bytesPerRow, double scale);

void HSUICanvasSetClipRectPt(HSUICanvas *canvas, HSUIRectPt clipPt);
void HSUICanvasClearClip(HSUICanvas *canvas);

/* Fill entire canvas (ignoring blend) with premultiplied color. */
void HSUICanvasClear(HSUICanvas *canvas, HSUIColor color);

/* ==========================================================================
 * Pixel & Vector-Shape Primitives
 * ========================================================================== */

/* Composite a single premultiplied pixel (pr, pg, pb, sa) over BGRA8 dst.
 * Defensively clamps pr, pg, pb <= sa to guarantee valid premultiplied output. */
void HSUICanvasPutPixelPremulPx(HSUICanvas *canvas, int32_t x, int32_t y, uint8_t pr, uint8_t pg,
                                uint8_t pb, uint8_t sa);

/* Composite a straight (non-premultiplied) color over BGRA8 dst. */
void HSUICanvasPutPixelStraightPx(HSUICanvas *canvas, int32_t x, int32_t y, HSUIColor color);

void HSUICanvasFillRectPx(HSUICanvas *canvas, int32_t x, int32_t y, int32_t w, int32_t h,
                          HSUIColor color);
void HSUICanvasFillRectPt(HSUICanvas *canvas, HSUIRectPt rect, HSUIColor color);

void HSUICanvasFillRoundedRectPx(HSUICanvas *canvas, int32_t x, int32_t y, int32_t w, int32_t h,
                                 double radiusPx, HSUIColor color);
void HSUICanvasFillRoundedRectPt(HSUICanvas *canvas, HSUIRectPt rect, double radiusPt,
                                 HSUIColor color);

void HSUICanvasStrokeRoundedRectPt(HSUICanvas *canvas, HSUIRectPt rect, double radiusPt,
                                   double strokeWidthPt, HSUIColor color);

void HSUICanvasFillCirclePt(HSUICanvas *canvas, double cxPt, double cyPt, double radiusPt,
                            HSUIColor color);

/* Draw a crisp 1-physical-pixel (or scaled hairline) horizontal/vertical rule. */
void HSUICanvasDrawHairlineH(HSUICanvas *canvas, double xPt, double yPt, double widthPt,
                             HSUIColor color);
void HSUICanvasDrawHairlineV(HSUICanvas *canvas, double xPt, double yPt, double heightPt,
                             HSUIColor color);

/* Harmony Classic inner bevel highlight (top) + shadow (bottom), aligned to
 * device pixels inside a 1pt outer border and following the rounded corners. */
void HSUICanvasDrawClassicBevelPt(HSUICanvas *canvas, HSUIRectPt rect, double radiusPt,
                                  HSUIColor topHighlight, HSUIColor bottomShadow);

/* Crisp anti-aliased checkmark and right chevron primitives (used by menu rows). */
void HSUICanvasDrawCheckmarkPt(HSUICanvas *canvas, HSUIRectPt boxPt, HSUIColor color);
void HSUICanvasDrawChevronRightPt(HSUICanvas *canvas, HSUIRectPt boxPt, HSUIColor color);

/* ==========================================================================
 * Premultiplied & Straight Blitters (Strict 4-Edge Clipping)
 * ========================================================================== */

/* Blit premultiplied BGRA8 source pixels without double-premultiplying. */
void HSUICanvasBlitPremulBGRA(HSUICanvas *canvas, HSUIRectPt dstRectPt, const uint8_t *srcPixels,
                              int32_t srcW, int32_t srcH, size_t srcBpr, double opacity);

/* Blit premultiplied RGBA8 source pixels (e.g., CoreUI rasterized symbols). */
void HSUICanvasBlitPremulRGBA(HSUICanvas *canvas, HSUIRectPt dstRectPt, const uint8_t *srcPixels,
                              int32_t srcW, int32_t srcH, size_t srcBpr, double opacity);

/* Blit straight (non-premultiplied) RGBA8 source pixels, premultiplying before
 * bilinear filtering to eliminate dark fringes along translucent edges. */
void HSUICanvasBlitStraightRGBA(HSUICanvas *canvas, HSUIRectPt dstRectPt, const uint8_t *srcPixels,
                                int32_t srcW, int32_t srcH, size_t srcBpr, double opacity);

/* Blit an IOSurface (assumed BGRA8 premultiplied) into dstRectPt. Locks the
 * surface read-only using its real bytes-per-row and unlocks before returning. */
bool HSUICanvasBlitIOSurface(HSUICanvas *canvas, HSUIRectPt dstRectPt, IOSurfaceRef surface,
                             double opacity);

/* ==========================================================================
 * Typography, Ellipsis Truncation & Shortcut Glyphs (CoreText, Zero dlopen)
 * ========================================================================== */

typedef enum HSUIFontStyle {
    HSUIFontStyleRegular = 0,
    HSUIFontStyleMedium = 1,
    HSUIFontStyleSemibold = 2,
    HSUIFontStyleBold = 3,
    HSUIFontStyleMonospace = 4
} HSUIFontStyle;

typedef enum HSUITextAlign {
    HSUITextAlignLeft = 0,
    HSUITextAlignCenter = 1,
    HSUITextAlignRight = 2
} HSUITextAlign;

/* Measure full UTF-8 string width in logical points at the given scale. */
double HSUICanvasMeasureText(const char *utf8, double ptSize, HSUIFontStyle style, double scale);

/* Measure a prefix of byteLen bytes of utf8 (used for text-field caret positioning). */
double HSUICanvasMeasureTextPrefix(const char *utf8, size_t byteLen, double ptSize,
                                   HSUIFontStyle style, double scale);

/* Draw UTF-8 text optically centered vertically inside boxPt.
 * When truncateEnd is true and the string exceeds boxPt.width, truncates cleanly
 * with U+2026 ("...") via CTLineCreateTruncatedLine and sets *outTruncated = true. */
void HSUICanvasDrawText(HSUICanvas *canvas, HSUIRectPt boxPt, const char *utf8, double ptSize,
                        HSUIFontStyle style, HSUITextAlign align, HSUIColor color, bool truncateEnd,
                        bool *outTruncated, double *outDrawnWidthPt);

/* Measure and draw menu key-equivalent strings containing geometric modifier glyphs
 * (Command U+2318, Shift U+21E7, Option U+2325, Control U+2303) plus key labels. */
double HSUICanvasMeasureShortcut(const char *utf8, double ptSize, double scale);
void HSUICanvasDrawShortcut(HSUICanvas *canvas, HSUIRectPt boxPt, const char *utf8, double ptSize,
                            HSUITextAlign align, HSUIColor color);

/* ==========================================================================
 * CoreUI Vector System Symbols (Bounded 128-Entry LRU Cache)
 * ========================================================================== */

typedef struct HSUISymbolCacheStats {
    size_t entries;
    size_t capacity;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
} HSUISymbolCacheStats;

/* Draw a CoreUI system symbol centered at (centerXPt, centerYPt), rasterized at
 * round(pointSize * canvas->scale) and tinted with tint. */
bool HSUICanvasDrawSymbol(HSUICanvas *canvas, double centerXPt, double centerYPt,
                          const char *symbolName, double pointSize, HSUIColor tint);

/* Test-only symbol rasterizer override. Production code and the offscreen render
 * harness MUST keep the default real CoreUISymbols provider (pass NULL to reset).
 * Callback allocates *outPremulRGBA with malloc(); HSUICanvas takes ownership. */
typedef bool (*HSUISymbolRasterizeFn)(const char *symbolName, double pointSize, double scale,
                                      HSUIColor tint, uint8_t **outPremulRGBA, size_t *outW,
                                      size_t *outH, size_t *outBpr, void *ctx);

void HSUICanvasSetSymbolProvider(HSUISymbolRasterizeFn fn, void *ctx);
void HSUICanvasClearSymbolCache(void);
void HSUICanvasGetSymbolCacheStats(HSUISymbolCacheStats *outStats);

#ifdef __cplusplus
}
#endif

#endif /* HARMONY_SHELL_UI_CANVAS_H */
