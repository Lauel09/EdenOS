/*
 * Copyright (c) 2007 The Khronos Group Inc.
 * Copyright (c) 2026 EdenOS Contributors (P8-FONT-1, P8-CG-1)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and /or associated documentation files
 * (the "Materials "), to deal in the Materials without restriction,
 * including without limitation the rights to use, copy, modify, merge,
 * publish, distribute, sublicense, and/or sell copies of the Materials,
 * and to permit persons to whom the Materials are furnished to do so,
 * subject to the following conditions: 
 *
 * The above copyright notice and this permission notice shall be included 
 * in all copies or substantial portions of the Materials. 
 *
 * THE MATERIALS ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 * DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
 * OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE MATERIALS OR
 * THE USE OR OTHER DEALINGS IN THE MATERIALS.
 */
#include <sys/param.h>
#import <Onyx2D/O2Context_builtin.h>
#import <Onyx2D/O2MutablePath.h>
#import <Onyx2D/O2Image.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2Surface.h>
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2GraphicsState.h>
#import <Onyx2D/O2Font.h>
#import <Onyx2D/O2Font_freetype.h>
#ifdef FREETYPE_PRESENT
#include <pthread.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include FT_OUTLINE_H
#endif
#import <Onyx2D/O2Paint_image.h>
#import <Onyx2D/O2Paint_color.h>
#import <Onyx2D/O2Paint_ramp.h>
#import <Onyx2D/O2Paint_axialGradient.h>
#import <Onyx2D/O2Paint_radialGradient.h>
#import <Onyx2D/O2Paint_pattern.h>
#import <Onyx2D/O2ClipMask.h>
#import "O2ClipState.h"
#import "O2ClipPhase.h"
#import <Onyx2D/O2Shading.h>

#include "plutovg.h"
#include "plutovg-ft-raster.h"
#include "plutovg-ft-stroker.h"
#include "plutovg-ft-math.h"

#define MAX_SAMPLES     COVERAGE_MULTIPLIER
#define O2_SPAN_CHUNK   256

void O2DContextClipAndFillEdges(O2Context_builtin *self,int fillRuleMask);

@implementation O2Context_builtin

/* =========================================================================
 * P8-CG-1: In-Tree PlutoVG ftgrays Analytic 256-Level AA Rasterizer &
 * Unified Stroked-Path Outline Engine
 * ========================================================================= */

typedef struct {
    PVG_FT_Outline outline;
    int pointsCap;
    int contoursCap;
} O2FTOutlineBuf;

static void O2FTOutlineInit(O2FTOutlineBuf *buf) {
    memset(buf, 0, sizeof(*buf));
}

static void O2FTOutlineFree(O2FTOutlineBuf *buf) {
    free(buf->outline.points);
    free(buf->outline.tags);
    free(buf->outline.contours);
    free(buf->outline.contours_flag);
    memset(buf, 0, sizeof(*buf));
}

static BOOL O2FTOutlineEnsurePoints(O2FTOutlineBuf *buf, int add) {
    int need = buf->outline.n_points + add;
    if (need <= buf->pointsCap)
        return YES;
    int newCap = (buf->pointsCap == 0) ? 64 : buf->pointsCap;
    while (newCap < need)
        newCap *= 2;
    PVG_FT_Vector *np = (PVG_FT_Vector *)realloc(buf->outline.points, (size_t)newCap * sizeof(PVG_FT_Vector));
    char *nt = (char *)realloc(buf->outline.tags, (size_t)newCap * sizeof(char));
    if (np == NULL || nt == NULL) {
        if (np != NULL) buf->outline.points = np;
        if (nt != NULL) buf->outline.tags = nt;
        return NO;
    }
    buf->outline.points = np;
    buf->outline.tags = nt;
    buf->pointsCap = newCap;
    return YES;
}

static BOOL O2FTOutlineEnsureContours(O2FTOutlineBuf *buf, int add) {
    int need = buf->outline.n_contours + add;
    if (need <= buf->contoursCap)
        return YES;
    int newCap = (buf->contoursCap == 0) ? 16 : buf->contoursCap;
    while (newCap < need)
        newCap *= 2;
    int *nc = (int *)realloc(buf->outline.contours, (size_t)newCap * sizeof(int));
    char *nf = (char *)realloc(buf->outline.contours_flag, (size_t)newCap * sizeof(char));
    if (nc == NULL || nf == NULL) {
        if (nc != NULL) buf->outline.contours = nc;
        if (nf != NULL) buf->outline.contours_flag = nf;
        return NO;
    }
    buf->outline.contours = nc;
    buf->outline.contours_flag = nf;
    buf->contoursCap = newCap;
    return YES;
}

static inline PVG_FT_Pos O2FTCoord(float v) {
    /* Clamp to safe 26.6 fixed-point range to prevent overflow on extreme coords. */
    if (!isfinite(v))
        return 0;
    if (v > 32767.0f) v = 32767.0f;
    if (v < -32767.0f) v = -32767.0f;
    return (PVG_FT_Pos)lrintf(v * 64.0f);
}

static void O2FTOutlineAddPoint(O2FTOutlineBuf *buf, float x, float y, char tag) {
    if (!O2FTOutlineEnsurePoints(buf, 1))
        return;
    int idx = buf->outline.n_points++;
    buf->outline.points[idx].x = O2FTCoord(x);
    buf->outline.points[idx].y = O2FTCoord(y);
    buf->outline.tags[idx] = tag;
}

static void O2FTOutlineEndContour(O2FTOutlineBuf *buf, char openFlag) {
    if (!O2FTOutlineEnsureContours(buf, 1))
        return;
    int c = buf->outline.n_contours++;
    buf->outline.contours[c] = buf->outline.n_points - 1;
    buf->outline.contours_flag[c] = openFlag;
}

static plutovg_path_t *O2CreatePlutoVGPathFromO2Path(O2Path *path, O2AffineTransform xform) {
    plutovg_path_t *pvg = plutovg_path_create();
    if (pvg == NULL || path == nil)
        return pvg;

    unsigned count = O2PathNumberOfElements(path);
    const unsigned char *elems = O2PathElements(path);
    const O2Point *pts = O2PathPoints(path);
    unsigned pi = 0;

    for (unsigned i = 0; i < count; i++) {
        switch ((O2PathElementType)elems[i]) {
            case kO2PathElementMoveToPoint: {
                O2Point p0 = O2PointApplyAffineTransform(pts[pi++], xform);
                plutovg_path_move_to(pvg, p0.x, p0.y);
                break;
            }
            case kO2PathElementAddLineToPoint: {
                O2Point p0 = O2PointApplyAffineTransform(pts[pi++], xform);
                plutovg_path_line_to(pvg, p0.x, p0.y);
                break;
            }
            case kO2PathElementAddQuadCurveToPoint: {
                O2Point p0 = O2PointApplyAffineTransform(pts[pi++], xform);
                O2Point p1 = O2PointApplyAffineTransform(pts[pi++], xform);
                plutovg_path_quad_to(pvg, p0.x, p0.y, p1.x, p1.y);
                break;
            }
            case kO2PathElementAddCurveToPoint: {
                O2Point p0 = O2PointApplyAffineTransform(pts[pi++], xform);
                O2Point p1 = O2PointApplyAffineTransform(pts[pi++], xform);
                O2Point p2 = O2PointApplyAffineTransform(pts[pi++], xform);
                plutovg_path_cubic_to(pvg, p0.x, p0.y, p1.x, p1.y, p2.x, p2.y);
                break;
            }
            case kO2PathElementCloseSubpath:
                plutovg_path_close(pvg);
                break;
        }
    }
    return pvg;
}

static void O2PlutoVGPathToFTOutline(const plutovg_path_t *path, O2FTOutlineBuf *buf, BOOL evenOdd) {
    plutovg_path_iterator_t it;
    plutovg_path_iterator_init(&it, path);
    plutovg_point_t pts[3];
    int contourStart = -1;

    while (plutovg_path_iterator_has_next(&it)) {
        plutovg_path_command_t cmd = plutovg_path_iterator_next(&it, pts);
        switch (cmd) {
            case PLUTOVG_PATH_COMMAND_MOVE_TO:
                if (contourStart >= 0 && buf->outline.n_points > contourStart)
                    O2FTOutlineEndContour(buf, 1); /* open */
                contourStart = buf->outline.n_points;
                O2FTOutlineAddPoint(buf, pts[0].x, pts[0].y, PVG_FT_CURVE_TAG_ON);
                break;
            case PLUTOVG_PATH_COMMAND_LINE_TO:
                if (contourStart < 0)
                    contourStart = buf->outline.n_points;
                O2FTOutlineAddPoint(buf, pts[0].x, pts[0].y, PVG_FT_CURVE_TAG_ON);
                break;
            case PLUTOVG_PATH_COMMAND_CUBIC_TO:
                if (contourStart < 0)
                    contourStart = buf->outline.n_points;
                O2FTOutlineAddPoint(buf, pts[0].x, pts[0].y, PVG_FT_CURVE_TAG_CUBIC);
                O2FTOutlineAddPoint(buf, pts[1].x, pts[1].y, PVG_FT_CURVE_TAG_CUBIC);
                O2FTOutlineAddPoint(buf, pts[2].x, pts[2].y, PVG_FT_CURVE_TAG_ON);
                break;
            case PLUTOVG_PATH_COMMAND_CLOSE:
                if (contourStart >= 0 && buf->outline.n_points > contourStart)
                    O2FTOutlineEndContour(buf, 0); /* closed */
                contourStart = -1;
                break;
        }
    }

    if (contourStart >= 0 && buf->outline.n_points > contourStart)
        O2FTOutlineEndContour(buf, 1); /* open */

    buf->outline.flags = evenOdd ? PVG_FT_OUTLINE_EVEN_ODD_FILL : PVG_FT_OUTLINE_NONE;
}

static BOOL O2BuildStrokedFTOutline(O2Path *basePath,
                                    O2GState *gState,
                                    O2AffineTransform outTransform,
                                    O2FTOutlineBuf *outBuf) {
    if (basePath == nil || O2PathIsEmpty(basePath) || gState->_lineWidth <= 0.0f)
        return NO;

    /* Choose a working scale so 26.6 fixed-point stroker operates at >= device resolution. */
    float sx = hypotf(outTransform.a, outTransform.b);
    float sy = hypotf(outTransform.c, outTransform.d);
    float strokeScale = fmaxf(1.0f, fmaxf(sx, sy));

    O2AffineTransform baseToUser = O2AffineTransformInvert(gState->_userSpaceTransform);
    O2AffineTransform baseToWork = O2AffineTransformConcat(baseToUser, O2AffineTransformMakeScale(strokeScale, strokeScale));

    plutovg_path_t *workPath = O2CreatePlutoVGPathFromO2Path(basePath, baseToWork);
    if (workPath == NULL)
        return NO;

    plutovg_path_t *dashedPath = NULL;
    const plutovg_path_t *srcPath = workPath;
    if (gState->_dashLengthsCount > 0 && gState->_dashLengths != NULL) {
        int nd = gState->_dashLengthsCount;
        float stackDashes[32];
        float *scaledDashes = (nd <= 32) ? stackDashes : (float *)malloc((size_t)nd * sizeof(float));
        if (scaledDashes != NULL) {
            float sum = 0.0f;
            for (int i = 0; i < nd; i++) {
                float v = gState->_dashLengths[i] * strokeScale;
                if (v < 0.0f) v = 0.0f;
                scaledDashes[i] = v;
                sum += v;
            }
            if (sum > 1e-6f) {
                dashedPath = plutovg_path_clone_dashed(workPath, gState->_dashPhase * strokeScale, scaledDashes, nd);
                if (dashedPath != NULL)
                    srcPath = dashedPath;
            }
            if (scaledDashes != stackDashes)
                free(scaledDashes);
        }
    }

    O2FTOutlineBuf workOutline;
    O2FTOutlineInit(&workOutline);
    O2PlutoVGPathToFTOutline(srcPath, &workOutline, NO);

    if (dashedPath != NULL)
        plutovg_path_destroy(dashedPath);
    plutovg_path_destroy(workPath);

    if (workOutline.outline.n_points == 0 || workOutline.outline.n_contours == 0) {
        O2FTOutlineFree(&workOutline);
        return NO;
    }

    PVG_FT_Stroker stroker = NULL;
    if (PVG_FT_Stroker_New(&stroker) != 0 || stroker == NULL) {
        O2FTOutlineFree(&workOutline);
        return NO;
    }

    PVG_FT_Stroker_LineCap ftCap = PVG_FT_STROKER_LINECAP_BUTT;
    switch (gState->_lineCap) {
        case kO2LineCapRound:  ftCap = PVG_FT_STROKER_LINECAP_ROUND; break;
        case kO2LineCapSquare: ftCap = PVG_FT_STROKER_LINECAP_SQUARE; break;
        case kO2LineCapButt:
        default:               ftCap = PVG_FT_STROKER_LINECAP_BUTT; break;
    }

    PVG_FT_Stroker_LineJoin ftJoin = PVG_FT_STROKER_LINEJOIN_MITER_FIXED;
    switch (gState->_lineJoin) {
        case kO2LineJoinRound: ftJoin = PVG_FT_STROKER_LINEJOIN_ROUND; break;
        case kO2LineJoinBevel: ftJoin = PVG_FT_STROKER_LINEJOIN_BEVEL; break;
        case kO2LineJoinMiter:
        default:               ftJoin = PVG_FT_STROKER_LINEJOIN_MITER_FIXED; break;
    }

    PVG_FT_Fixed ftRadius = (PVG_FT_Fixed)lrintf((gState->_lineWidth * 0.5f * strokeScale) * 64.0f);
    PVG_FT_Fixed ftMiter = (PVG_FT_Fixed)lrintf(fmaxf(gState->_miterLimit, 1.0f) * 65536.0f);

    PVG_FT_Stroker_Set(stroker, ftRadius, ftCap, ftJoin, ftMiter);
    PVG_FT_Error err = PVG_FT_Stroker_ParseOutline(stroker, &workOutline.outline);
    O2FTOutlineFree(&workOutline);

    if (err != 0) {
        PVG_FT_Stroker_Done(stroker);
        return NO;
    }

    PVG_FT_UInt numPoints = 0, numContours = 0;
    PVG_FT_Stroker_GetCounts(stroker, &numPoints, &numContours);
    if (numPoints == 0 || numContours == 0) {
        PVG_FT_Stroker_Done(stroker);
        return NO;
    }

    if (!O2FTOutlineEnsurePoints(outBuf, (int)numPoints) ||
        !O2FTOutlineEnsureContours(outBuf, (int)numContours)) {
        PVG_FT_Stroker_Done(stroker);
        return NO;
    }

    outBuf->outline.n_points = 0;
    outBuf->outline.n_contours = 0;
    PVG_FT_Stroker_Export(stroker, &outBuf->outline);
    PVG_FT_Stroker_Done(stroker);

    /* Transform exported points from scaled user space to destination space. */
    float invScale = 1.0f / (64.0f * strokeScale);
    for (int i = 0; i < outBuf->outline.n_points; i++) {
        float ux = (float)outBuf->outline.points[i].x * invScale;
        float uy = (float)outBuf->outline.points[i].y * invScale;
        O2Point dp = O2PointApplyAffineTransform(O2PointMake(ux, uy), outTransform);
        outBuf->outline.points[i].x = O2FTCoord(dp.x);
        outBuf->outline.points[i].y = O2FTCoord(dp.y);
    }
    for (int c = 0; c < outBuf->outline.n_contours; c++)
        outBuf->outline.contours_flag[c] = 0;
    outBuf->outline.flags = PVG_FT_OUTLINE_NONE;
    return YES;
}

static void O2AppendFTOutlineToMutablePath(const PVG_FT_Outline *outline, O2MutablePath *dst) {
    if (outline == NULL || dst == nil || outline->n_contours <= 0)
        return;

    const float inv64 = 1.0f / 64.0f;
    int first = 0;
    for (int c = 0; c < outline->n_contours; c++) {
        int last = outline->contours[c];
        if (last < first || last >= outline->n_points) {
            first = last + 1;
            continue;
        }
        int n = last - first + 1;
        if (n < 2) {
            first = last + 1;
            continue;
        }

        O2Point startPt = O2PointMake(outline->points[first].x * inv64,
                                      outline->points[first].y * inv64);
        O2PathMoveToPoint(dst, NULL, startPt.x, startPt.y);

        int idx = first + 1;
        while (idx <= last) {
            char tag = PVG_FT_CURVE_TAG(outline->tags[idx]);
            if (tag == PVG_FT_CURVE_TAG_ON) {
                O2Point p = O2PointMake(outline->points[idx].x * inv64,
                                        outline->points[idx].y * inv64);
                O2PathAddLineToPoint(dst, NULL, p.x, p.y);
                idx++;
            } else if (tag == PVG_FT_CURVE_TAG_CUBIC && idx + 1 <= last) {
                O2Point c1 = O2PointMake(outline->points[idx].x * inv64,
                                         outline->points[idx].y * inv64);
                O2Point c2 = O2PointMake(outline->points[idx + 1].x * inv64,
                                         outline->points[idx + 1].y * inv64);
                O2Point endPt = (idx + 2 <= last)
                    ? O2PointMake(outline->points[idx + 2].x * inv64,
                                  outline->points[idx + 2].y * inv64)
                    : startPt;
                O2PathAddCurveToPoint(dst, NULL, c1.x, c1.y, c2.x, c2.y, endPt.x, endPt.y);
                idx += 3;
            } else if (tag == PVG_FT_CURVE_TAG_CONIC) {
                O2Point ctrl = O2PointMake(outline->points[idx].x * inv64,
                                           outline->points[idx].y * inv64);
                O2Point endPt;
                if (idx + 1 <= last && PVG_FT_CURVE_TAG(outline->tags[idx + 1]) == PVG_FT_CURVE_TAG_ON) {
                    endPt = O2PointMake(outline->points[idx + 1].x * inv64,
                                        outline->points[idx + 1].y * inv64);
                    idx += 2;
                } else if (idx + 1 <= last) {
                    O2Point nextCtrl = O2PointMake(outline->points[idx + 1].x * inv64,
                                                   outline->points[idx + 1].y * inv64);
                    endPt = O2PointMake(0.5f * (ctrl.x + nextCtrl.x), 0.5f * (ctrl.y + nextCtrl.y));
                    idx += 1;
                } else {
                    endPt = startPt;
                    idx += 1;
                }
                O2PathAddQuadCurveToPoint(dst, NULL, ctrl.x, ctrl.y, endPt.x, endPt.y);
            } else {
                idx++;
            }
        }
        O2PathCloseSubpath(dst);
        first = last + 1;
    }
}

typedef struct {
    O2Context_builtin *context;
    O2Surface         *surface;
    O2ClipMask        *clipMask;
    O2Paint           *paint;
    BOOL               alias;
} O2FTDrawSpanContext;

static void O2FTDrawSpanCallback(int count, const PVG_FT_Span *spans, void *user) {
    O2FTDrawSpanContext *ctx = (O2FTDrawSpanContext *)user;
    O2Context_builtin *self = ctx->context;
    O2Surface *surface = ctx->surface;
    O2ClipMask *clipMask = ctx->clipMask;
    O2Paint *paint = ctx->paint;
    BOOL alias = ctx->alias;

    for (int i = 0; i < count; i++) {
        uint8_t rawCov = spans[i].coverage;
        if (rawCov == 0)
            continue;
        if (alias) {
            if (rawCov < 128)
                continue;
            rawCov = 255;
        }
        /* Map ftgrays 0..255 coverage to Onyx2D 0..256 coverage (255 -> 256). */
        int cov256 = (int)rawCov + (rawCov >> 7);
        self->_writeCoverageFunction(surface, (O2Surface *)clipMask, paint,
                                     spans[i].x, spans[i].y, cov256, spans[i].len,
                                     self->_blendFunction);
    }
}

typedef struct {
    O2ClipMask *clipMask;
    BOOL        alias;
} O2FTClipSpanContext;

static void O2FTClipSpanCallback(int count, const PVG_FT_Span *spans, void *user) {
    O2FTClipSpanContext *ctx = (O2FTClipSpanContext *)user;
    O2ClipMask *mask = ctx->clipMask;
    BOOL alias = ctx->alias;
    for (int i = 0; i < count; i++) {
        uint8_t cov = spans[i].coverage;
        if (cov == 0)
            continue;
        if (alias) {
            if (cov < 128)
                continue;
            cov = 255;
        }
        O2ClipMaskAppendSpan(mask, spans[i].x, spans[i].y, spans[i].len, cov);
    }
}

static void O2RasterizeFTOutline(O2Context_builtin *self, PVG_FT_Outline *outline) {
    if (self->_clipIsEmpty || self->_vpwidth <= 0 || self->_vpheight <= 0)
        return;
    if (outline == NULL || outline->n_points == 0 || outline->n_contours == 0)
        return;

    O2Surface *surface = ([self->_layerStack count] > 0)
        ? O2LayerGetSurface([self->_layerStack lastObject])
        : self->_surface;

    O2FTDrawSpanContext spanCtx;
    spanCtx.context = self;
    spanCtx.surface = surface;
    spanCtx.clipMask = self->_clipMask;
    spanCtx.paint = self->_paint;
    spanCtx.alias = (self->alias != 0);

    PVG_FT_Raster_Params params;
    memset(&params, 0, sizeof(params));
    params.source = outline;
    params.flags = PVG_FT_RASTER_FLAG_DIRECT | PVG_FT_RASTER_FLAG_AA | PVG_FT_RASTER_FLAG_CLIP;
    params.gray_spans = O2FTDrawSpanCallback;
    params.user = &spanCtx;
    params.clip_box.xMin = self->_vpx;
    params.clip_box.yMin = self->_vpy;
    params.clip_box.xMax = self->_vpx + self->_vpwidth;
    params.clip_box.yMax = self->_vpy + self->_vpheight;

    PVG_FT_Raster_Render(&params);
}

static void O2FillViewportWithCurrentPaint(O2Context_builtin *self) {
    if (self->_clipIsEmpty || self->_vpwidth <= 0 || self->_vpheight <= 0)
        return;

    O2Surface *surface = ([self->_layerStack count] > 0)
        ? O2LayerGetSurface([self->_layerStack lastObject])
        : self->_surface;

    int x0 = self->_vpx;
    int y0 = self->_vpy;
    int w = self->_vpwidth;
    int y1 = y0 + self->_vpheight;

    for (int y = y0; y < y1; y++) {
        self->_writeCoverageFunction(surface, (O2Surface *)self->_clipMask, self->_paint,
                                     x0, y, 256, w, self->_blendFunction);
    }
}

static BOOL O2TryFastFillAxisAlignedRect(O2Context_builtin *self, O2Path *path, O2AffineTransform xform) {
    /* Only bypass full rasterization when transform is axis-aligned (no rotation/shear). */
    if (fabsf(xform.b) > 1e-5f || fabsf(xform.c) > 1e-5f)
        return NO;

    O2Rect r;
    if (!O2PathIsRect(path, &r))
        return NO;

    O2Point p0 = O2PointApplyAffineTransform(r.origin, xform);
    O2Point p1 = O2PointApplyAffineTransform(O2PointMake(r.origin.x + r.size.width, r.origin.y + r.size.height), xform);

    float fx0 = fminf(p0.x, p1.x);
    float fx1 = fmaxf(p0.x, p1.x);
    float fy0 = fminf(p0.y, p1.y);
    float fy1 = fmaxf(p0.y, p1.y);

    if (!self->alias) {
        /* Require integer device coordinates for exact AA-equivalent fast bypass. */
        if (fabsf(fx0 - roundf(fx0)) > 1e-4f || fabsf(fx1 - roundf(fx1)) > 1e-4f ||
            fabsf(fy0 - roundf(fy0)) > 1e-4f || fabsf(fy1 - roundf(fy1)) > 1e-4f)
            return NO;
    }

    int ix0 = (int)lrintf(fx0);
    int ix1 = (int)lrintf(fx1);
    int iy0 = (int)lrintf(fy0);
    int iy1 = (int)lrintf(fy1);

    int vx0 = self->_vpx;
    int vy0 = self->_vpy;
    int vx1 = vx0 + self->_vpwidth;
    int vy1 = vy0 + self->_vpheight;

    if (ix0 < vx0) ix0 = vx0;
    if (iy0 < vy0) iy0 = vy0;
    if (ix1 > vx1) ix1 = vx1;
    if (iy1 > vy1) iy1 = vy1;
    if (ix0 >= ix1 || iy0 >= iy1)
        return YES;

    O2Surface *surface = ([self->_layerStack count] > 0)
        ? O2LayerGetSurface([self->_layerStack lastObject])
        : self->_surface;
    int len = ix1 - ix0;

    for (int y = iy0; y < iy1; y++) {
        self->_writeCoverageFunction(surface, (O2Surface *)self->_clipMask, self->_paint,
                                     ix0, y, 256, len, self->_blendFunction);
    }
    return YES;
}

+(BOOL)canInitBitmap {
   return YES;
}

+(BOOL)canInitBackingWithContext:(O2Context *)context deviceDictionary:(NSDictionary *)deviceDictionary {
   NSString *name=[deviceDictionary objectForKey:@"CGContext"];

   if(name==nil)
    return YES;
    
   return [name isEqual:@"Onyx"];
}

-(void)reallocateForSurface {
   /* Analytic PlutoVG ftgrays rasterizer needs no per-surface Hammersley winding buffers. */
   if(self->_winding!=NULL){
    free(self->_winding);
    self->_winding=NULL;
   }
   if(self->_increase!=NULL){
    free(self->_increase);
    self->_increase=NULL;
   }
}

-initWithSurface:(O2Surface *)surface flipped:(BOOL)flipped {
   [super initWithSurface:surface flipped:flipped];
        
   _clipContext=nil;
   _clipMask=nil;
   _clipIsEmpty=NO;
   
   O2PaintRef paint=[[O2Paint_color alloc] initWithGray:0 alpha:1 surfaceToPaintTransform:O2AffineTransformIdentity];

   O2ContextSetupPaintAndBlendMode(self,paint,kO2BlendModeNormal);

   O2PaintRelease(paint);
   
   _vpwidth=self->_vpheight=0;
   
   _edgeCount=0;
   _edgeCapacity=0;
   _edges=NULL;
   _sortCache=NULL;
   _winding=NULL;
   _increase=NULL;
   
   sampleSizeShift=0;
   numSamples=0;
   samplesWeight=0;
   samplesX=NULL;
   alias=0;

   O2RasterizerSetViewport(self,0,0,(int)O2ImageGetWidth(_surface),(int)O2ImageGetHeight(_surface));
   return self;
}

-initWithSize:(O2Size)size context:(O2Context *)context {
   O2Surface *surface=[context createSurfaceWithWidth:size.width height:size.height];
   
   if(surface==nil){
    [self dealloc];
    return nil;
   }
   
   [self initWithSurface:surface flipped:NO];
   
   [surface release];
   
   return self;
}

-(void)dealloc {
   [_clipContext release];
   [_clipMask release];
   [_paint release];
   
   if(_edges!=NULL){
    int i;
    for(i=0;i<_edgeCount;i++)
     NSZoneFree(NULL,_edges[i]);
    NSZoneFree(NULL,_edges);
   }
   if(_sortCache!=NULL)
    NSZoneFree(NULL,_sortCache);
   if(_winding!=NULL)
    free(_winding);
   if(_increase!=NULL)
    free(_increase);
   if(samplesX!=NULL)
    NSZoneFree(NULL,samplesX);
   
   [super dealloc];
}

-(O2Surface *)surface {
   return _surface;
}

-(void)setWidth:(size_t)width height:(size_t)height reallocateOnlyIfRequired:(BOOL)roir {
   [_surface setWidth:width height:height reallocateOnlyIfRequired:roir];
   [self reallocateForSurface];
   O2RasterizerSetViewport(self,0,0,(int)O2ImageGetWidth(_surface),(int)O2ImageGetHeight(_surface));
   O2AffineTransform flip={1,0,0,-1,0,O2ImageGetHeight(_surface)};
   O2GStateSetDeviceSpaceCTM(O2ContextCurrentGState(self),flip);
}

-(O2Surface *)createSurfaceWithWidth:(size_t)width height:(size_t)height {
  return [[[self surfaceClass] alloc] initWithBytes:NULL width:width height:height bitsPerComponent:O2ImageGetBitsPerComponent(_surface) bytesPerRow:0 colorSpace:O2ImageGetColorSpace(_surface) bitmapInfo:O2ImageGetBitmapInfo(_surface)];
}

-(O2Size)size {
   return O2SizeMake(O2ImageGetWidth(_surface),O2ImageGetHeight(_surface));
}

-(BOOL)supportsGlobalAlpha {
   return YES;
}

-(void)copyBitsInRect:(O2Rect)rect toPoint:(O2Point)point gState:(int)gState {
   (void)gState;
   if (self->_clipIsEmpty || self->_vpwidth <= 0 || self->_vpheight <= 0)
       return;
   O2Surface *targetSurface = ([self->_layerStack count] > 0)
                                  ? O2LayerGetSurface([self->_layerStack lastObject])
                                  : self->_surface;
   if (targetSurface == nil || rect.size.width <= 0.0f || rect.size.height <= 0.0f)
       return;
   O2GState *curState = O2ContextCurrentGState(self);
   if (curState == nil)
       return;
   O2AffineTransform tm = curState->_deviceSpaceTransform;
   O2Point sA = O2PointApplyAffineTransform(rect.origin, tm);
   O2Point sB = O2PointApplyAffineTransform(
       O2PointMake(rect.origin.x + rect.size.width, rect.origin.y + rect.size.height), tm);
   O2Point dA = O2PointApplyAffineTransform(point, tm);
   O2Point dB = O2PointApplyAffineTransform(
       O2PointMake(point.x + rect.size.width, point.y + rect.size.height), tm);

   int sx0 = (int)llround(fmin((double)sA.x, (double)sB.x));
   int sy0 = (int)llround(fmin((double)sA.y, (double)sB.y));
   int sx1 = (int)llround(fmax((double)sA.x, (double)sB.x));
   int sy1 = (int)llround(fmax((double)sA.y, (double)sB.y));
   int dx0 = (int)llround(fmin((double)dA.x, (double)dB.x));
   int dy0 = (int)llround(fmin((double)dA.y, (double)dB.y));

   int copyW = sx1 - sx0;
   int copyH = sy1 - sy0;
   if (copyW <= 0 || copyH <= 0)
       return;

   int surfW = (int)O2ImageGetWidth(targetSurface);
   int surfH = (int)O2ImageGetHeight(targetSurface);
   size_t bpp = O2ImageGetBitsPerPixel(targetSurface) / 8u;
   size_t bpr = O2SurfaceGetBytesPerRow(targetSurface);
   if (surfW <= 0 || surfH <= 0 || bpp == 0 || bpr == 0)
       return;

   int vx0 = self->_vpx;
   int vy0 = self->_vpy;
   int vx1 = vx0 + self->_vpwidth;
   int vy1 = vy0 + self->_vpheight;
   if (vx0 < 0) vx0 = 0;
   if (vy0 < 0) vy0 = 0;
   if (vx1 > surfW) vx1 = surfW;
   if (vy1 > surfH) vy1 = surfH;
   if (vx0 >= vx1 || vy0 >= vy1)
       return;

   if (sx0 < 0) { int d = -sx0; sx0 += d; dx0 += d; copyW -= d; }
   if (sy0 < 0) { int d = -sy0; sy0 += d; dy0 += d; copyH -= d; }
   if (dx0 < vx0) { int d = vx0 - dx0; sx0 += d; dx0 += d; copyW -= d; }
   if (dy0 < vy0) { int d = vy0 - dy0; sy0 += d; dy0 += d; copyH -= d; }
   if (sx0 + copyW > surfW) copyW = surfW - sx0;
   if (dx0 + copyW > vx1) copyW = vx1 - dx0;
   if (sy0 + copyH > surfH) copyH = surfH - sy0;
   if (dy0 + copyH > vy1) copyH = vy1 - dy0;
   if (copyW <= 0 || copyH <= 0)
       return;

   O2SurfaceLock(targetSurface);
   uint8_t *base = (uint8_t *)O2SurfaceGetPixelBytes(targetSurface);
   if (base != NULL) {
       size_t rowBytes = (size_t)copyW * bpp;
       if (self->_clipMask == nil) {
           if (dy0 > sy0) {
               for (int r = copyH - 1; r >= 0; r--) {
                   memmove(base + (size_t)(dy0 + r) * bpr + (size_t)dx0 * bpp,
                           base + (size_t)(sy0 + r) * bpr + (size_t)sx0 * bpp,
                           rowBytes);
               }
           } else {
               for (int r = 0; r < copyH; r++) {
                   memmove(base + (size_t)(dy0 + r) * bpr + (size_t)dx0 * bpp,
                           base + (size_t)(sy0 + r) * bpr + (size_t)sx0 * bpp,
                           rowBytes);
               }
           }
       } else {
           uint8_t *covRow = (uint8_t *)malloc((size_t)copyW);
           uint8_t *tmpRow = (dy0 == sy0 && dx0 != sx0) ? (uint8_t *)malloc(rowBytes) : NULL;
           if (covRow != NULL && (dy0 != sy0 || dx0 == sx0 || tmpRow != NULL)) {
               int rStart = (dy0 > sy0) ? (copyH - 1) : 0;
               int rEnd = (dy0 > sy0) ? -1 : copyH;
               int rStep = (dy0 > sy0) ? -1 : 1;
               for (int r = rStart; r != rEnd; r += rStep) {
                   uint8_t *dstRow = base + (size_t)(dy0 + r) * bpr + (size_t)dx0 * bpp;
                   const uint8_t *srcRow = base + (size_t)(sy0 + r) * bpr + (size_t)sx0 * bpp;
                   if (tmpRow != NULL) {
                       memcpy(tmpRow, srcRow, rowBytes);
                       srcRow = tmpRow;
                   }
                   O2ClipMaskReadSpan_a8u(self->_clipMask, dx0, dy0 + r, covRow, copyW);
                   for (int x = 0; x < copyW; x++) {
                       uint8_t cov = covRow[x];
                       if (cov == 0)
                           continue;
                       uint8_t *dstPx = dstRow + (size_t)x * bpp;
                       const uint8_t *srcPx = srcRow + (size_t)x * bpp;
                       if (cov == 255) {
                           memcpy(dstPx, srcPx, bpp);
                       } else if (bpp == 4) {
                           unsigned inv = 255u - (unsigned)cov;
                           dstPx[0] = (uint8_t)(((unsigned)dstPx[0] * inv + (unsigned)srcPx[0] * cov + 127u) / 255u);
                           dstPx[1] = (uint8_t)(((unsigned)dstPx[1] * inv + (unsigned)srcPx[1] * cov + 127u) / 255u);
                           dstPx[2] = (uint8_t)(((unsigned)dstPx[2] * inv + (unsigned)srcPx[2] * cov + 127u) / 255u);
                           dstPx[3] = (uint8_t)(((unsigned)dstPx[3] * inv + (unsigned)srcPx[3] * cov + 127u) / 255u);
                       } else if (cov >= 128) {
                           memcpy(dstPx, srcPx, bpp);
                       }
                   }
               }
           }
           free(tmpRow);
           free(covRow);
       }
   }
   O2SurfaceUnlock(targetSurface);
}

-(void)beginTransparencyLayerWithInfo:(NSDictionary *)unused {
   O2LayerRef layer=O2LayerCreateWithContext(self,[self size],unused);
   
   [self->_layerStack addObject:layer];
   O2LayerRelease(layer);
   O2ContextSaveGState(self);
	
	O2GStateSetBlendMode(O2ContextCurrentGState(self), kO2BlendModeNormal);
	[O2ContextCurrentGState(self) setShadowOffset:O2SizeZero blur:0. color:nil];
	O2GStateSetAlpha(O2ContextCurrentGState(self), 1.);
}

-(void)beginTransparencyLayerWithRect:(O2Rect)rect info:(NSDictionary *)unused {
   [self beginTransparencyLayerWithInfo:unused];
   O2LayerSetBounds([self->_layerStack lastObject],rect);
   O2ContextClipToRect(self,rect);
}

static void O2CompositeHardShadow(O2Surface *dst,O2Surface *src,O2ColorRef color) {
   size_t width=O2ImageGetWidth(src),height=O2ImageGetHeight(src);
   size_t count=O2ColorGetNumberOfComponents(color);
   const float *components=O2ColorGetComponents(color);
   O2Float r=0,g=0,b=0,a=1;

   if(count==2) { r=g=b=components[0]; a=components[1]; }
   else if(count>=4) { r=components[0]; g=components[1]; b=components[2]; a=components[3]; }

   O2argb32f *row=NSZoneMalloc(NULL,sizeof(O2argb32f)*width);
   size_t y,x;

   for(y=0;y<height;y++) {
    O2Image_read_argb32f(src,0,y,row,width);
    for(x=0;x<width;x++) {
     row[x].a=row[x].a*a;
     row[x].r=r*row[x].a;
     row[x].g=g*row[x].a;
     row[x].b=b*row[x].a;
    }
    O2SurfaceWriteSpan_largb32f_PRE(dst,0,y,row,width);
   }
   NSZoneFree(NULL,row);
}

-(void)endTransparencyLayer {
   if([self->_layerStack count]==0)
    return;

   O2LayerRef layer=O2LayerRetain([self->_layerStack lastObject]);

   O2ContextRestoreGState(self);
   [self->_layerStack removeLastObject];

   O2Size size=[self size];
   O2GState *shadowState=O2ContextCurrentGState(self);

   if (shadowState->_shadowKernel) {
    O2Surface *shadow=[self createSurfaceWithWidth:O2ImageGetWidth(_surface) height:O2ImageGetHeight(_surface)];
    O2Size shadowOffset=shadowState->_shadowOffset;
    O2GaussianKernelRef kernel=O2GaussianKernelRetain((O2GaussianKernelRef)shadowState->_shadowKernel);
    O2ColorRef shadowColor=O2ColorRetain(shadowState->_shadowColor);

    O2ContextSaveGState(self);
    [O2ContextCurrentGState(self) setShadowOffset:O2SizeZero blur:0. color:nil];
    O2SurfaceGaussianBlur(shadow,O2LayerGetSurface(layer),kernel,shadowColor);
    O2ContextDrawImage(self,O2RectMake(shadowOffset.width,shadowOffset.height,size.width,size.height),shadow);
    O2ContextRestoreGState(self);
    [shadow release];
    O2GaussianKernelRelease(kernel);
    O2ColorRelease(shadowColor);
   }
   else if (shadowState->_shadowColor) {
    O2Surface *shadow=[self createSurfaceWithWidth:O2ImageGetWidth(_surface) height:O2ImageGetHeight(_surface)];
    O2Size shadowOffset=shadowState->_shadowOffset;
    O2ColorRef shadowColor=O2ColorRetain(shadowState->_shadowColor);

    O2ContextSaveGState(self);
    [O2ContextCurrentGState(self) setShadowOffset:O2SizeZero blur:0. color:nil];
    O2CompositeHardShadow(shadow,O2LayerGetSurface(layer),shadowColor);
    O2ContextDrawImage(self,O2RectMake(shadowOffset.width,shadowOffset.height,size.width,size.height),shadow);
    O2ContextRestoreGState(self);
    [shadow release];
    O2ColorRelease(shadowColor);
   }

   O2ContextSaveGState(self);
   if(O2LayerHasBounds(layer))
    O2ContextClipToRect(self,O2LayerGetBounds(layer));
   O2ContextDrawLayerInRect(self,O2RectMake(0,0,size.width,size.height),layer);
   O2ContextRestoreGState(self);
   O2LayerRelease(layer);
}

void O2ContextDeviceClipReset_builtin(O2Context_builtin *self){
   O2RasterizerSetViewport(self,0,0,(int)O2ImageGetWidth(self->_surface),(int)O2ImageGetHeight(self->_surface));
}

ONYX2D_STATIC void O2ContextClipViewportToRect(O2Context_builtin *self, O2Rect rect) {
   int vx0 = self->_vpx;
   int vy0 = self->_vpy;
   int vx1 = vx0 + self->_vpwidth;
   int vy1 = vy0 + self->_vpheight;

   float fx0 = fminf(rect.origin.x, rect.origin.x + rect.size.width);
   float fx1 = fmaxf(rect.origin.x, rect.origin.x + rect.size.width);
   float fy0 = fminf(rect.origin.y, rect.origin.y + rect.size.height);
   float fy1 = fmaxf(rect.origin.y, rect.origin.y + rect.size.height);

   int rx0 = (int)floorf(fx0);
   int ry0 = (int)floorf(fy0);
   int rx1 = (int)ceilf(fx1);
   int ry1 = (int)ceilf(fy1);

   if (rx0 > vx0) vx0 = rx0;
   if (ry0 > vy0) vy0 = ry0;
   if (rx1 < vx1) vx1 = rx1;
   if (ry1 < vy1) vy1 = ry1;

   if (vx1 <= vx0 || vy1 <= vy0) {
    self->_vpx = 0;
    self->_vpy = 0;
    self->_vpwidth = 0;
    self->_vpheight = 0;
   } else {
    self->_vpx = vx0;
    self->_vpy = vy0;
    self->_vpwidth = vx1 - vx0;
    self->_vpheight = vy1 - vy0;
   }
}

ONYX2D_STATIC void O2ContextClipViewportToPath(O2Context_builtin *self,O2Path *path) {
   O2Rect rect = O2PathGetBoundingBox(path);
   O2ContextClipViewportToRect(self, rect);
}

void O2ContextDeviceClipToNonZeroPath_builtin(O2Context_builtin *self,O2Path *path){
   O2ContextClipViewportToPath(self,path);
}

void O2ContextDeviceClipToEvenOddPath_builtin(O2Context_builtin *self,O2Path *path){
   O2ContextClipViewportToPath(self,path);
}

static uint8_t O2SampleMaskGray(O2Image *image,int x,int y) {
   uint8_t value=0;
   int width=(int)O2ImageGetWidth(image),height=(int)O2ImageGetHeight(image);

   if(width<=0 || height<=0)
    return 0;
   if(x<0) x=0;
   if(y<0) y=0;
   if(x>=width) x=width-1;
   if(y>=height) y=height-1;
   if(image->_read_a8u!=NULL)
    image->_read_a8u(image,x,y,&value,1);
   else
    O2Image_read_a8u_src_argb8u(image,x,y,&value,1);
   return value;
}

static void O2RenderImageMaskToClipMask(O2ClipMask *clipMask, O2Image *mask, O2Rect rect, O2AffineTransform transform,
                                        int vx0, int vy0, int vw, int vh) {
   int imageWidth=(int)O2ImageGetWidth(mask),imageHeight=(int)O2ImageGetHeight(mask);
   if(imageWidth<=0 || imageHeight<=0 || rect.size.width<=0 || rect.size.height<=0 || vw<=0 || vh<=0)
    return;

   O2AffineTransform inverse=O2AffineTransformInvert(transform);
   int vx1=vx0+vw;
   int vy1=vy0+vh;

   for(int y=vy0;y<vy1;y++){
    for(int x=vx0;x<vx1;x++){
     O2Point userPoint=O2PointApplyAffineTransform(O2PointMake((O2Float)x+0.5f,(O2Float)y+0.5f),inverse);
     if(userPoint.x<(double)rect.origin.x || userPoint.x>=(double)(rect.origin.x+rect.size.width) ||
        userPoint.y<(double)rect.origin.y || userPoint.y>=(double)(rect.origin.y+rect.size.height))
      continue;

     double fx=((double)userPoint.x-(double)rect.origin.x)/(double)rect.size.width*(double)imageWidth-0.5;
     double fy=(double)imageHeight-1.0-(((double)userPoint.y-(double)rect.origin.y)/(double)rect.size.height*(double)imageHeight-0.5);
     int x0=(int)floor(fx),y0=(int)floor(fy);
     double tx=fx-(double)x0,ty=fy-(double)y0;
     double top=(double)O2SampleMaskGray(mask,x0,y0)*(1.0-tx)+(double)O2SampleMaskGray(mask,x0+1,y0)*tx;
     double bottom=(double)O2SampleMaskGray(mask,x0,y0+1)*(1.0-tx)+(double)O2SampleMaskGray(mask,x0+1,y0+1)*tx;
     uint8_t gray=(uint8_t)(top*(1.0-ty)+bottom*ty+0.5);
     if(gray>0)
      O2ClipMaskAppendSpan(clipMask,x,y,1,gray);
    }
   }
}

static inline BOOL O2RectIsIntegerAligned(O2Rect r) {
   return (fabsf(r.origin.x - roundf(r.origin.x)) < 1e-4f &&
           fabsf(r.origin.y - roundf(r.origin.y)) < 1e-4f &&
           fabsf(r.size.width - roundf(r.size.width)) < 1e-4f &&
           fabsf(r.size.height - roundf(r.size.height)) < 1e-4f);
}

-(void)clipToState:(O2ClipState *)clipState {
   O2GState *gState=O2ContextCurrentGState(self);
   O2ClipState *state=(clipState!=nil)?clipState:O2GStateClipState(gState);
   NSArray *phases=[state clipPhases];
   NSUInteger count=[phases count];

   [_clipContext release];
   _clipContext=nil;
   [_clipMask release];
   _clipMask=nil;
   _clipIsEmpty=NO;

   O2ContextDeviceClipReset_builtin(self);

   if(count==0)
    return;

   BOOL shouldAA = O2ContextAllowsAntialiasing(self) && gState->_shouldAntialias;
   BOOL needsMask = NO;

   /* Pass 1: Tighten device viewport across all clip phases and determine Tier 0 vs Tier 1. */
   for(NSUInteger i=0;i<count;i++){
    O2ClipPhase *phase=[phases objectAtIndex:i];
    switch(O2ClipPhasePhaseType(phase)){
     case O2ClipPhaseNonZeroPath:
     case O2ClipPhaseEOPath: {
      O2Path *path=O2ClipPhaseObject(phase);
      O2Rect r;
      if(O2PathIsRect(path,&r)){
       O2ContextClipViewportToRect(self,r);
       if(shouldAA && !O2RectIsIntegerAligned(r))
        needsMask=YES;
      } else {
       O2ContextClipViewportToPath(self,path);
       needsMask=YES;
      }
      break;
     }
     case O2ClipPhaseMask: {
      needsMask=YES;
      break;
     }
    }
    if(_vpwidth<=0 || _vpheight<=0){
     _clipIsEmpty=YES;
     return;
    }
   }

   /* Tier 0 (Rect-Clip Fast Path): ZERO clip mask memory allocated! */
   if(!needsMask)
    return;

   /* Tier 1 (Compact 8-Bit RLE O2ClipMask): intersect non-trivial clip phases in tight viewport. */
   for(NSUInteger i=0;i<count;i++){
    O2ClipPhase *phase=[phases objectAtIndex:i];
    O2ClipPhaseType ptype=O2ClipPhasePhaseType(phase);

    if(ptype==O2ClipPhaseNonZeroPath || ptype==O2ClipPhaseEOPath){
     O2Path *path=O2ClipPhaseObject(phase);
     O2Rect r;
     /* Skip integer-aligned rect phases already enforced exactly by the viewport. */
     if(O2PathIsRect(path,&r) && (!shouldAA || O2RectIsIntegerAligned(r)))
      continue;

     O2ClipMask *phaseMask=[[O2ClipMask alloc] initWithBoundsX:_vpx y:_vpy width:_vpwidth height:_vpheight];
     plutovg_path_t *pvg=O2CreatePlutoVGPathFromO2Path(path,O2AffineTransformIdentity);
     if(pvg!=NULL){
      O2FTOutlineBuf obuf;
      O2FTOutlineInit(&obuf);
      O2PlutoVGPathToFTOutline(pvg,&obuf,(ptype==O2ClipPhaseEOPath));
      plutovg_path_destroy(pvg);

      if(obuf.outline.n_points>0 && obuf.outline.n_contours>0){
       O2FTClipSpanContext cctx;
       cctx.clipMask=phaseMask;
       cctx.alias=!shouldAA;

       PVG_FT_Raster_Params params;
       memset(&params,0,sizeof(params));
       params.source=&obuf.outline;
       params.flags=PVG_FT_RASTER_FLAG_DIRECT|PVG_FT_RASTER_FLAG_AA|PVG_FT_RASTER_FLAG_CLIP;
       params.gray_spans=O2FTClipSpanCallback;
       params.user=&cctx;
       params.clip_box.xMin=_vpx;
       params.clip_box.yMin=_vpy;
       params.clip_box.xMax=_vpx+_vpwidth;
       params.clip_box.yMax=_vpy+_vpheight;
       PVG_FT_Raster_Render(&params);
      }
      O2FTOutlineFree(&obuf);
     }
     O2ClipMaskFinalizeAndTighten(phaseMask);

     if(_clipMask==nil){
      _clipMask=phaseMask;
     } else {
      O2ClipMaskIntersectWithMask(_clipMask,phaseMask);
      [phaseMask release];
     }
    } else if(ptype==O2ClipPhaseMask){
     O2ClipMask *phaseMask=[[O2ClipMask alloc] initWithBoundsX:_vpx y:_vpy width:_vpwidth height:_vpheight];
     O2RenderImageMaskToClipMask(phaseMask,(O2Image *)O2ClipPhaseObject(phase),
                                 O2ClipPhaseRect(phase),O2ClipPhaseTransform(phase),
                                 _vpx,_vpy,_vpwidth,_vpheight);
     O2ClipMaskFinalizeAndTighten(phaseMask);

     if(_clipMask==nil){
      _clipMask=phaseMask;
     } else {
      O2ClipMaskIntersectWithMask(_clipMask,phaseMask);
      [phaseMask release];
     }
    }

    if(O2ClipMaskIsEmpty(_clipMask)){
     [_clipMask release];
     _clipMask=nil;
     _vpwidth=0;
     _vpheight=0;
     _clipIsEmpty=YES;
     return;
    }

    /* Tighten viewport to active RLE mask bounds for subsequent phases & draws. */
    _vpx=_clipMask->_x;
    _vpy=_clipMask->_y;
    _vpwidth=_clipMask->_width;
    _vpheight=_clipMask->_height;
   }
}

ONYX2D_STATIC O2argb32f O2ExtractUnpremulColor32f(O2ColorRef color, O2ColorSpaceRef surfaceSpace) {
   if(color==nil)
    return O2argb32fInit(0,0,0,1);
   size_t count=O2ColorGetNumberOfComponents(color);
   const float *components=O2ColorGetComponents(color);
   O2Float converted[8];

   if(surfaceSpace!=NULL &&
      O2ColorSpaceConvertComponents(O2ColorGetColorSpace(color),components,count,surfaceSpace,converted,8)){
    BOOL hasAlpha=count>O2ColorSpaceGetNumberOfComponents(O2ColorGetColorSpace(color));
    components=converted;
    count=O2ColorSpaceGetNumberOfComponents(surfaceSpace)+(hasAlpha?1:0);
   }
   if(count==2)
    return O2argb32fInit(components[0],components[0],components[0],components[1]);
   if(count==4)
    return O2argb32fInit(components[0],components[1],components[2],components[3]);
   if(count==5)
    return O2argb32fInit((1.0f-components[0])*(1.0f-components[3]),
                         (1.0f-components[1])*(1.0f-components[3]),
                         (1.0f-components[2])*(1.0f-components[3]),
                         components[4]);
   return O2argb32fInit(0,0,0,1);
}

ONYX2D_STATIC O2Paint *paintFromColor(O2Context_builtin *self,O2ColorRef color,O2AffineTransform surfaceToPaintMatrix){
   O2Paint      *result=nil;
   O2PatternRef pattern=O2ColorGetPattern(color);
   
   if(pattern!=NULL){
    O2GState        *gState=O2ContextCurrentGState(self);
    O2Rect           bounds=[pattern bounds];
    O2Float          bx=floorf(bounds.origin.x);
    O2Float          by=floorf(bounds.origin.y);
    int              bw=(int)ceilf(bounds.origin.x+bounds.size.width)-(int)bx;
    int              bh=(int)ceilf(bounds.origin.y+bounds.size.height)-(int)by;
    if(bw<1) bw=1;
    if(bh<1) bh=1;
    if(bw>4096) bw=4096;
    if(bh>4096) bh=4096;

    /* Look up cached pattern tile surface before invoking pattern callback. */
    O2Surface *surface=[O2Paint_pattern cachedSurfaceForPattern:pattern];
    if(surface==nil){
     surface=[self createSurfaceWithWidth:(size_t)bw height:(size_t)bh];
     O2BitmapContext *context=[[object_getClass(self) alloc] initWithSurface:surface flipped:NO];
     O2ContextClearRect(context,O2RectMake(0,0,(O2Float)bw,(O2Float)bh));
     if(bx!=0.0f || by!=0.0f)
      O2ContextTranslateCTM(context,-bx,-by);
     if(![pattern isColored]){
      /* Render stencil alpha with opaque white default; O2Paint_pattern tints alpha. */
      O2ContextSetRGBFillColor(context,1,1,1,1);
      O2ContextSetRGBStrokeColor(context,1,1,1,1);
     }
     [pattern drawInContext:context];
     O2ContextRelease(context);
     [O2Paint_pattern cacheSurface:surface forPattern:pattern];
    }

    /* Pattern matrix maps pattern space -> base/user space, shifted by pattern phase,
       then mapped to device surface via gState->_deviceSpaceTransform. */
    O2Size phase=O2GStatePatternPhase(gState);
    O2AffineTransform p2u=O2AffineTransformConcat([pattern matrix],O2AffineTransformMakeTranslation(phase.width,phase.height));
    O2AffineTransform p2s=O2AffineTransformConcat(p2u,gState->_deviceSpaceTransform);
    O2AffineTransform s2p=O2AffineTransformInvert(p2s);

    BOOL isStencil=![pattern isColored];
    O2argb32f stencilColor=O2argb32fInit(1,1,1,1);
    if(isStencil){
     O2ColorSpaceRef base=[O2ColorGetColorSpace(color) baseColorSpace];
     if(base!=NULL){
      O2ColorRef baseColor=O2ColorCreate(base,O2ColorGetComponents(color));
      stencilColor=O2ExtractUnpremulColor32f(baseColor,O2ImageGetColorSpace([(O2BitmapContext *)self surface]));
      O2ColorRelease(baseColor);
     }
    }

    result=[[O2Paint_pattern alloc] initWithImage:surface
                        surfaceToPatternTransform:s2p
                                     boundsOrigin:O2PointMake(bx,by)
                                            xStep:[pattern xstep]
                                            yStep:[pattern ystep]
                                        isStencil:isStencil
                                     stencilColor:stencilColor];
    [surface release];
   }
   else {
    size_t    count=O2ColorGetNumberOfComponents(color);
    const float *components=O2ColorGetComponents(color);
    O2ColorSpaceRef surfaceSpace=O2ImageGetColorSpace([(O2BitmapContext *)self surface]);
    O2Float   converted[8];

    if(O2ColorSpaceConvertComponents(O2ColorGetColorSpace(color),components,count,surfaceSpace,converted,8)){
     BOOL hasAlpha=count>O2ColorSpaceGetNumberOfComponents(O2ColorGetColorSpace(color));

     components=converted;
     count=O2ColorSpaceGetNumberOfComponents(surfaceSpace)+(hasAlpha?1:0);
    }

    if(count==2)
     result=[[O2Paint_color alloc] initWithGray:components[0]  alpha:components[1] surfaceToPaintTransform:surfaceToPaintMatrix];
    else if(count==5 && (O2ColorSpaceGetModel(surfaceSpace)==kO2ColorSpaceModelCMYK ||
                         O2ColorSpaceGetModel(O2ColorGetColorSpace(color))==kO2ColorSpaceModelCMYK))
     result=[[O2Paint_color alloc] initWithRed:(1-components[0])*(1-components[3]) green:(1-components[1])*(1-components[3]) blue:(1-components[2])*(1-components[3]) alpha:components[4] surfaceToPaintTransform:surfaceToPaintMatrix];
    else if(count==4)
     result=[[O2Paint_color alloc] initWithRed:components[0] green:components[1] blue:components[2] alpha:components[3] surfaceToPaintTransform:surfaceToPaintMatrix];
    else
     result=[[O2Paint_color alloc] initWithGray:0 alpha:1 surfaceToPaintTransform:surfaceToPaintMatrix];
   }
    
   return result;
}

-(void)replacePathWithStrokedPath {
   O2GState *gState=O2ContextCurrentGState(self);
   if(_path==nil || O2PathIsEmpty(_path) || gState->_lineWidth<=0.0f){
    O2PathReset(_path);
    return;
   }

   O2FTOutlineBuf stroked;
   O2FTOutlineInit(&stroked);
   /* Output outline in base space (_userSpaceTransform) to match O2Context._path convention. */
   BOOL ok=O2BuildStrokedFTOutline(_path,gState,gState->_userSpaceTransform,&stroked);
   O2PathReset(_path);
   if(ok)
    O2AppendFTOutlineToMutablePath(&stroked.outline,_path);
   O2FTOutlineFree(&stroked);
}

-(void)drawPath:(O2PathDrawingMode)drawingMode {
   O2GState *gState=O2ContextCurrentGState(self);
   if(_clipIsEmpty || _vpwidth<=0 || _vpheight<=0 || _path==nil || O2PathIsEmpty(_path)){
    O2PathReset(_path);
    return;
   }

   BOOL effectiveAA = O2ContextAllowsAntialiasing(self) && gState->_shouldAntialias;
   O2RasterizerSetShouldAntialias(self,effectiveAA,gState->_antialiasingQuality);

   O2AffineTransform userToSurfaceMatrix=gState->_deviceSpaceTransform;
   O2AffineTransform baseToSurfaceMatrix=O2AffineTransformConcat(O2AffineTransformInvert(gState->_userSpaceTransform),userToSurfaceMatrix);

   if(drawingMode!=kO2PathStroke){
    O2AffineTransform surfaceToPaintMatrix=O2AffineTransformInvert(userToSurfaceMatrix);
    O2Paint *paint=paintFromColor(self,gState->_fillColor,surfaceToPaintMatrix);
    O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
    O2PaintRelease(paint);

    /* Fast path: sharp axis-aligned integer rect bypasses full path tessellation. */
    if(!O2TryFastFillAxisAlignedRect(self,_path,baseToSurfaceMatrix)){
     plutovg_path_t *pvg=O2CreatePlutoVGPathFromO2Path(_path,baseToSurfaceMatrix);
     if(pvg!=NULL){
      O2FTOutlineBuf obuf;
      O2FTOutlineInit(&obuf);
      BOOL evenOdd=(drawingMode==kO2PathEOFill || drawingMode==kO2PathEOFillStroke);
      O2PlutoVGPathToFTOutline(pvg,&obuf,evenOdd);
      plutovg_path_destroy(pvg);
      O2RasterizeFTOutline(self,&obuf.outline);
      O2FTOutlineFree(&obuf);
     }
    }
   }

   if(drawingMode>=kO2PathStroke){
    if(gState->_lineWidth > 0.0f){
     O2AffineTransform surfaceToPaintMatrix=O2AffineTransformInvert(userToSurfaceMatrix);
     O2Paint *paint=paintFromColor(self,gState->_strokeColor,surfaceToPaintMatrix);
     O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
     O2PaintRelease(paint);

     O2FTOutlineBuf stroked;
     O2FTOutlineInit(&stroked);
     if(O2BuildStrokedFTOutline(_path,gState,userToSurfaceMatrix,&stroked))
      O2RasterizeFTOutline(self,&stroked.outline);
     O2FTOutlineFree(&stroked);
    }
   }

   O2ContextSetPaint(self,nil);
   O2PathReset(_path);
}

#ifdef FREETYPE_PRESENT
typedef struct {
   O2Context_builtin *context;
   O2AffineTransform   transform;
   O2Point             current;
} O2GlyphOutline;

static O2Point O2GlyphOutlinePoint(O2GlyphOutline *info,const FT_Vector *vector) {
   O2Point point=O2PointMake(vector->x/64.0,vector->y/64.0);

   return O2PointApplyAffineTransform(point,info->transform);
}

static int O2GlyphOutlineMoveTo(const FT_Vector *to,void *info) {
   O2GlyphOutline *outline=info;
   O2Point         point=O2GlyphOutlinePoint(outline,to);

   outline->current=O2PointMake(to->x/64.0,to->y/64.0);
   O2ContextMoveToPoint(outline->context,point.x,point.y);
   return 0;
}

static int O2GlyphOutlineLineTo(const FT_Vector *to,void *info) {
   O2GlyphOutline *outline=info;
   O2Point         point=O2GlyphOutlinePoint(outline,to);

   outline->current=O2PointMake(to->x/64.0,to->y/64.0);
   O2ContextAddLineToPoint(outline->context,point.x,point.y);
   return 0;
}

static int O2GlyphOutlineConicTo(const FT_Vector *control,const FT_Vector *to,void *info) {
   O2GlyphOutline *outline=info;
   O2Point         start=outline->current;
   O2Point         quadControl=O2PointMake(control->x/64.0,control->y/64.0);
   O2Point         end=O2PointMake(to->x/64.0,to->y/64.0);
   O2Point         control1=O2PointMake(start.x+(quadControl.x-start.x)*2.0/3.0,start.y+(quadControl.y-start.y)*2.0/3.0);
   O2Point         control2=O2PointMake(end.x+(quadControl.x-end.x)*2.0/3.0,end.y+(quadControl.y-end.y)*2.0/3.0);
   O2Point         p1=O2PointApplyAffineTransform(control1,outline->transform);
   O2Point         p2=O2PointApplyAffineTransform(control2,outline->transform);
   O2Point         p3=O2PointApplyAffineTransform(end,outline->transform);

   outline->current=end;
   O2ContextAddCurveToPoint(outline->context,p1.x,p1.y,p2.x,p2.y,p3.x,p3.y);
   return 0;
}

static int O2GlyphOutlineCubicTo(const FT_Vector *control1,const FT_Vector *control2,const FT_Vector *to,void *info) {
   O2GlyphOutline *outline=info;
   O2Point         p1=O2GlyphOutlinePoint(outline,control1);
   O2Point         p2=O2GlyphOutlinePoint(outline,control2);
   O2Point         p3=O2GlyphOutlinePoint(outline,to);

   outline->current=O2PointMake(to->x/64.0,to->y/64.0);
   O2ContextAddCurveToPoint(outline->context,p1.x,p1.y,p2.x,p2.y,p3.x,p3.y);
   return 0;
}

static const FT_Outline_Funcs O2GlyphOutlineFuncs={
   O2GlyphOutlineMoveTo,
   O2GlyphOutlineLineTo,
   O2GlyphOutlineConicTo,
   O2GlyphOutlineCubicTo,
   0,0
};
/* P8-FONT-1: Thread-safe 4-way set-associative O2GlyphCache (4096 slots,
   1024 sets, 16 shard locks, 32 MiB hard bitmap cap), unhinted 1/4-px
   subpixel rasterization with anisotropic TrueType FT_Outline_EmboldenXY
   stem darkening, and 256-entry integer dual-polarity opaque + frosted-glass
   blitter (Skia SkMaskGamma analytic pre-blend model). */
#define O2_GLYPH_CACHE_SETS       1024u
#define O2_GLYPH_CACHE_WAYS       4u
#define O2_GLYPH_CACHE_SHARDS     16u
#define O2_GLYPH_CACHE_MAX_BYTES  (32u * 1024u * 1024u)

typedef struct {
   uint64_t font_id;          /* Monotonic O2Font_freetype._uniqueFontID (never raw FT_Face*) */
   int32_t  px_size_x_26_6;   /* round(pointSize * scaleX * 64.0) */
   int32_t  px_size_y_26_6;   /* round(pointSize * scaleY * 64.0) */
   uint32_t var_coords_hash;  /* FNV-1a of FT_Fixed[num_axis], 0 for static faces */
   uint16_t glyph_id;         /* CGGlyph */
   uint8_t  subpixel_x_phase; /* 0, 1, 2, 3 (in 1/4-px increments; 0 when unpositioned) */
   uint8_t  raster_flags;     /* bit0: AA, bit1..3: darken_style (0..4), bit4: color, bit5..7: smoothing level (0..4) */
} O2GlyphCacheKey;

_Static_assert(sizeof(O2GlyphCacheKey) == 24, "O2GlyphCacheKey must be 24 bytes");

typedef struct {
   O2GlyphCacheKey key;
   uint64_t        lru_tick;
   uint8_t        *buffer;
   size_t          buffer_len;
   int             width;
   int             rows;
   int             pitch;
   int             left;
   int             top;
   uint8_t         pixelMode;
   uint8_t         inUse;
} O2GlyphCacheSlot;

typedef struct {
   O2GlyphCacheSlot ways[O2_GLYPH_CACHE_WAYS];
} O2GlyphCacheSet;

typedef struct {
   int      width;
   int      rows;
   int      pitch;
   int      left;
   int      top;
   uint8_t  pixelMode;
   uint8_t *buffer;
   uint8_t *heapBuf;
   uint8_t  inlineBuf[4096];
} O2GlyphSnapshot;

static O2GlyphCacheSet gO2GlyphSets[O2_GLYPH_CACHE_SETS];
static pthread_mutex_t gO2GlyphShardLocks[O2_GLYPH_CACHE_SHARDS];
static pthread_once_t  gO2GlyphCacheInitOnce = PTHREAD_ONCE_INIT;
static uint64_t        gO2GlyphCacheClock = 1;
static size_t          gO2GlyphCacheBytes = 0;

static pthread_once_t  gO2LutOnce = PTHREAD_ONCE_INIT;
static uint8_t         gSrgbCovLUT[6][256];

/* macOS 26.0 baseline snapping in device pixels: a fractional baseline up to
   0.001 px above a row stays on that row; 0.001001 moves to the next row.
   Measured identically at 9.5/13/17 pt, 1x and 2x, matching ceil(y - 0.001). */
static const double kO2BaselineSnapTolerance = 0.001;

static void O2InitGlyphCacheShards(void) {
   unsigned i;
   for(i=0;i<O2_GLYPH_CACHE_SHARDS;i++)
    pthread_mutex_init(&gO2GlyphShardLocks[i],NULL);
}

static void O2InitSrgbCovLUT(void) {
   /* CoreGraphics grayscale text blends coverage directly in sRGB space;
      smoothing-off uses a coverage gamma of 0.92 fitted against measured
      Inter ink. Font smoothing boosts coverage with a gain that grows with
      the text-brightness smoothing level (linear from level 0 to level 4). */
   static const double kBaseGamma = 0.92;
   static const double kSmoothGamma[2] = { 0.9920522352, 1.0096906687 };
   static const double kSmoothGain[2]  = { 1.0230128340, 1.0910712946 };
   int s,i;

   for(s=0;s<6;s++){
    double gamma=(s==0)?kBaseGamma:(kSmoothGamma[0]+(kSmoothGamma[1]-kSmoothGamma[0])*(double)(s-1)/4.0);
    double gain=(s==0)?1.0:(kSmoothGain[0]+(kSmoothGain[1]-kSmoothGain[0])*(double)(s-1)/4.0);
    for(i=0;i<256;i++){
     double t=(double)i/255.0;
     double cov=(i==0)?0.0:((i==255)?1.0:pow(t,gamma));
     cov*=gain;
     if(cov>1.0) cov=1.0;
     int q=(int)llround(255.0*cov);
     if(q<0) q=0;
     if(q>255) q=255;
     gSrgbCovLUT[s][i]=(uint8_t)q;
    }
   }
}

static inline uint32_t O2HashGlyphKey(const O2GlyphCacheKey *key) {
   const uint8_t *p=(const uint8_t *)key;
   uint64_t h=14695981039346656037ULL;
   size_t i;
   for(i=0;i<sizeof(O2GlyphCacheKey);i++){
    h^=(uint64_t)p[i];
    h*=1099511628211ULL;
   }
   h^=h>>33;
   h*=0xff51afd7ed558ccdULL;
   h^=h>>33;
   return (uint32_t)(h & (O2_GLYPH_CACHE_SETS-1u));
}

static inline int O2GlyphKeysEqual(const O2GlyphCacheKey *a,const O2GlyphCacheKey *b) {
   return memcmp(a,b,sizeof(O2GlyphCacheKey))==0;
}

static void O2GlyphCacheFreeSlotLocked(O2GlyphCacheSlot *slot) {
   if(slot->buffer!=NULL){
    size_t freed=slot->buffer_len;
    free(slot->buffer);
    slot->buffer=NULL;
    slot->buffer_len=0;
    if(freed>0)
     __atomic_sub_fetch(&gO2GlyphCacheBytes,freed,__ATOMIC_RELAXED);
   }
   slot->inUse=0;
}

size_t O2GlyphCacheCurrentBytes(void) {
   return __atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED);
}

void O2GlyphCacheInvalidateFontID(uint64_t fontID) {
   unsigned s,setIdx,w;
   if(fontID==0)
    return;
   pthread_once(&gO2GlyphCacheInitOnce,O2InitGlyphCacheShards);
   for(s=0;s<O2_GLYPH_CACHE_SHARDS;s++){
    pthread_mutex_lock(&gO2GlyphShardLocks[s]);
    for(setIdx=s;setIdx<O2_GLYPH_CACHE_SETS;setIdx+=O2_GLYPH_CACHE_SHARDS){
     O2GlyphCacheSet *set=&gO2GlyphSets[setIdx];
     for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
      if(set->ways[w].inUse && set->ways[w].key.font_id==fontID)
       O2GlyphCacheFreeSlotLocked(&set->ways[w]);
     }
    }
    pthread_mutex_unlock(&gO2GlyphShardLocks[s]);
   }
}

void O2GlyphCacheInvalidateFace(FT_Face face) {
   (void)face;
}

static void O2GlyphCacheEvictGlobalToCap(size_t needBytes) {
   unsigned s,setIdx,w;
   size_t target=(needBytes<O2_GLYPH_CACHE_MAX_BYTES)?(O2_GLYPH_CACHE_MAX_BYTES-needBytes):0;
   int pass;
   for(pass=0;pass<4 && __atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)>target;pass++){
    for(s=0;s<O2_GLYPH_CACHE_SHARDS && __atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)>target;s++){
     pthread_mutex_lock(&gO2GlyphShardLocks[s]);
     int evictions=0;
     while(__atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)>target && evictions<32){
      O2GlyphCacheSlot *oldestSlot=NULL;
      uint64_t oldestTick=UINT64_MAX;
      for(setIdx=s;setIdx<O2_GLYPH_CACHE_SETS;setIdx+=O2_GLYPH_CACHE_SHARDS){
       O2GlyphCacheSet *set=&gO2GlyphSets[setIdx];
       for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
        if(set->ways[w].inUse && set->ways[w].buffer_len>0 && set->ways[w].lru_tick<oldestTick){
         oldestTick=set->ways[w].lru_tick;
         oldestSlot=&set->ways[w];
        }
       }
      }
      if(oldestSlot==NULL)
       break;
      O2GlyphCacheFreeSlotLocked(oldestSlot);
      evictions++;
     }
     pthread_mutex_unlock(&gO2GlyphShardLocks[s]);
    }
   }
}

static inline void O2GlyphSnapshotRelease(O2GlyphSnapshot *snap) {
   if(snap->heapBuf!=NULL){
    free(snap->heapBuf);
    snap->heapBuf=NULL;
   }
   snap->buffer=NULL;
}

static BOOL O2GlyphSnapshotCopyFrom(O2GlyphSnapshot *snap,const O2GlyphCacheSlot *slot) {
   size_t need=slot->buffer_len;
   snap->width=slot->width;
   snap->rows=slot->rows;
   snap->pitch=slot->pitch;
   snap->left=slot->left;
   snap->top=slot->top;
   snap->pixelMode=slot->pixelMode;
   snap->heapBuf=NULL;
   if(need==0 || slot->buffer==NULL){
    snap->buffer=NULL;
    return YES;
   }
   if(need<=sizeof(snap->inlineBuf)){
    memcpy(snap->inlineBuf,slot->buffer,need);
    snap->buffer=snap->inlineBuf;
   } else {
    snap->heapBuf=(uint8_t *)malloc(need);
    if(snap->heapBuf==NULL)
     return NO;
    memcpy(snap->heapBuf,slot->buffer,need);
    snap->buffer=snap->heapBuf;
   }
   return YES;
}

static unsigned O2FontSmoothingLevel(uint32_t r,uint32_t g,uint32_t b) {
   /* Five macOS font-smoothing levels by text brightness (thresholds
      100/165/208/241), with rounded Rec.709 luma so red and blue match
      the measured second level. */
   uint32_t lum=(54u*r+183u*g+19u*b+128u)>>8;
   if(lum<100u) return 0u;
   if(lum<165u) return 1u;
   if(lum<208u) return 2u;
   if(lum<241u) return 3u;
   return 4u;
}

static double O2TrueTypeDarkenEm1000(double ppem,unsigned smoothingLevel) {
   /* Fitted stem thickening (ten-thousandths of an em) from macOS ink
      and stem-width measurements against Inter 9.5-64 px at 1x and 2x.
      Dark text (level 0) needs less dilation than light text (level 4);
      intermediate smoothing levels interpolate linearly and the required
      em ratio tapers with pixel size to keep stems within 0.2 px. */
   static const double kPx[9]={ 11.0, 13.0, 15.0, 17.0, 24.0, 26.0, 30.0, 42.0, 64.0 };
   static const double kEm0[9]={ 111.849, 146.347, 122.598, 121.799, 111.024, 117.336, 105.324, 103.325, 106.426 };
   static const double kEm4[9]={ 258.617, 255.975, 297.741, 290.731, 242.072, 235.774, 176.054, 119.635, 96.220 };
   double e0,e4;
   int i;

   if(ppem<=kPx[0]){ e0=kEm0[0]; e4=kEm4[0]; }
   else if(ppem>=kPx[8]){ e0=kEm0[8]; e4=kEm4[8]; }
   else {
    for(i=1;i<9 && ppem>kPx[i];i++)
     ;
    double t=(ppem-kPx[i-1])/(kPx[i]-kPx[i-1]);
    e0=kEm0[i-1]+t*(kEm0[i]-kEm0[i-1]);
    e4=kEm4[i-1]+t*(kEm4[i]-kEm4[i-1]);
   }
   unsigned lvl=(smoothingLevel<5u)?smoothingLevel:4u;
   return e0+(e4-e0)*(double)lvl/4.0;
}

static BOOL O2GlyphCacheLookupOrRender(O2Font_freetype *font,
                                       const O2GlyphCacheKey *key,
                                       O2GlyphSnapshot *outSnap) {
   pthread_once(&gO2GlyphCacheInitOnce,O2InitGlyphCacheShards);

   uint32_t setIdx=O2HashGlyphKey(key);
   uint32_t shard=setIdx & (O2_GLYPH_CACHE_SHARDS-1u);
   O2GlyphCacheSet *set=&gO2GlyphSets[setIdx];
   unsigned w;

   pthread_mutex_lock(&gO2GlyphShardLocks[shard]);
   for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
    O2GlyphCacheSlot *slot=&set->ways[w];
    if(slot->inUse && O2GlyphKeysEqual(&slot->key,key)){
     slot->lru_tick=__atomic_add_fetch(&gO2GlyphCacheClock,1,__ATOMIC_RELAXED);
     BOOL ok=O2GlyphSnapshotCopyFrom(outSnap,slot);
     pthread_mutex_unlock(&gO2GlyphShardLocks[shard]);
     return ok;
    }
   }
   pthread_mutex_unlock(&gO2GlyphShardLocks[shard]);

   FT_Face face=O2FontFreeTypeFace(font);
   pthread_mutex_t *faceLock=O2FontFreeTypeFaceLock(font);
   if(face==NULL || faceLock==NULL)
    return NO;

   BOOL antialias=(key->raster_flags & 0x01u)!=0;
   unsigned darkenMode=(key->raster_flags>>1)&0x07u;
   unsigned smoothingLevel=(key->raster_flags>>5)&0x07u;
   uint8_t phase=key->subpixel_x_phase & 7u;

   uint8_t *renderedBuf=NULL;
   size_t renderedLen=0;
   int rWidth=0,rRows=0,rPitch=0,rLeft=0,rTop=0;
   uint8_t rPixelMode=FT_PIXEL_MODE_GRAY;

   pthread_mutex_lock(faceLock);
   FT_Error err=FT_Set_Char_Size(face,(FT_F26Dot6)key->px_size_x_26_6,(FT_F26Dot6)key->px_size_y_26_6,72,72);
   if(err!=0 && face->num_fixed_sizes>0){
    int targetPx=(int)(key->px_size_y_26_6>>6);
    int bestIdx=0,bestDiff=INT_MAX,fi;
    for(fi=0;fi<face->num_fixed_sizes;fi++){
     int d=abs(face->available_sizes[fi].height-targetPx);
     if(d<bestDiff){ bestDiff=d; bestIdx=fi; }
    }
    err=FT_Select_Size(face,bestIdx);
   }
   if(err!=0){
    pthread_mutex_unlock(faceLock);
    return NO;
   }

   FT_Set_Transform(face,NULL,NULL);
   BOOL loadedColor=NO;
   if(FT_HAS_COLOR(face)){
    FT_Error cerr=FT_Load_Glyph(face,key->glyph_id,
                                FT_LOAD_COLOR|FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT|FT_LOAD_RENDER|FT_LOAD_TARGET_NORMAL);
    if(cerr==0 && face->glyph->bitmap.pixel_mode==FT_PIXEL_MODE_BGRA){
     loadedColor=YES;
     err=0;
    }
   }

   if(!loadedColor){
    FT_Int32 loadFlags=FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT|FT_LOAD_NO_BITMAP;
    err=FT_Load_Glyph(face,key->glyph_id,loadFlags);
    if(err!=0 && face->num_fixed_sizes>0){
     err=FT_Load_Glyph(face,key->glyph_id,FT_LOAD_COLOR|FT_LOAD_RENDER);
    }
    if(err!=0){
     pthread_mutex_unlock(faceLock);
     return NO;
    }

    FT_GlyphSlot slot=face->glyph;
    if(slot->format==FT_GLYPH_FORMAT_OUTLINE){
     FT_Pos dx_26_6=0,dy_26_6=0;
     if(antialias && darkenMode>0){
      static const double kMult[5]={ 0.0, 0.55, 0.85, 1.00, 1.25 };
      double ms=(darkenMode<5)?kMult[darkenMode]:1.00;
      double ppem=(double)key->px_size_y_26_6/64.0;
      double dEm=O2TrueTypeDarkenEm1000(ppem,smoothingLevel);
      if(dEm>0.0 && ms>0.0){
       dx_26_6=(FT_Pos)(llround(ms*(dEm/10000.0)*ppem*64.0*0.5)*2);
       dy_26_6=dx_26_6;
      }
     }
     if(dx_26_6>0){
      FT_Outline_EmboldenXY(&slot->outline,dx_26_6,dy_26_6);
      FT_Outline_Translate(&slot->outline,-(dx_26_6>>1)+(FT_Pos)(phase*8),-(dy_26_6>>2));
     } else if(phase!=0){
      FT_Outline_Translate(&slot->outline,(FT_Pos)(phase*8),0);
     }
     err=FT_Render_Glyph(slot,antialias?FT_RENDER_MODE_NORMAL:FT_RENDER_MODE_MONO);
     if(err!=0){
      pthread_mutex_unlock(faceLock);
      return NO;
     }
    }
   }

   FT_GlyphSlot slot=face->glyph;
   FT_Bitmap *bm=&slot->bitmap;
   rPitch=bm->pitch;
   if(rPitch<0) rPitch=-rPitch;
   rWidth=(int)bm->width;
   rRows=(int)bm->rows;
   rLeft=slot->bitmap_left;
   rTop=slot->bitmap_top;
   rPixelMode=bm->pixel_mode;
   renderedLen=(size_t)rPitch*(size_t)rRows;

   if(renderedLen>0 && bm->buffer!=NULL){
    renderedBuf=(uint8_t *)malloc(renderedLen);
    if(renderedBuf==NULL){
     pthread_mutex_unlock(faceLock);
     return NO;
    }
    if(bm->pitch>=0){
     memcpy(renderedBuf,bm->buffer,renderedLen);
    } else {
     int r;
     for(r=0;r<rRows;r++)
      memcpy(renderedBuf+(size_t)r*(size_t)rPitch,
             bm->buffer+(size_t)(rRows-1-r)*(size_t)rPitch,(size_t)rPitch);
    }
   }
   pthread_mutex_unlock(faceLock);

   outSnap->width=rWidth;
   outSnap->rows=rRows;
   outSnap->pitch=rPitch;
   outSnap->left=rLeft;
   outSnap->top=rTop;
   outSnap->pixelMode=rPixelMode;
   outSnap->heapBuf=NULL;
   if(renderedLen==0 || renderedBuf==NULL){
    outSnap->buffer=NULL;
   } else if(renderedLen<=sizeof(outSnap->inlineBuf)){
    memcpy(outSnap->inlineBuf,renderedBuf,renderedLen);
    outSnap->buffer=outSnap->inlineBuf;
   } else {
    outSnap->heapBuf=(uint8_t *)malloc(renderedLen);
    if(outSnap->heapBuf==NULL){
     free(renderedBuf);
     return NO;
    }
    memcpy(outSnap->heapBuf,renderedBuf,renderedLen);
    outSnap->buffer=outSnap->heapBuf;
   }

   if(renderedLen>O2_GLYPH_CACHE_MAX_BYTES){
    free(renderedBuf);
    return YES;
   }
   if(__atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)+renderedLen>O2_GLYPH_CACHE_MAX_BYTES)
    O2GlyphCacheEvictGlobalToCap(renderedLen);

   pthread_mutex_lock(&gO2GlyphShardLocks[shard]);
   for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
    O2GlyphCacheSlot *existing=&set->ways[w];
    if(existing->inUse && O2GlyphKeysEqual(&existing->key,key)){
     existing->lru_tick=__atomic_add_fetch(&gO2GlyphCacheClock,1,__ATOMIC_RELAXED);
     pthread_mutex_unlock(&gO2GlyphShardLocks[shard]);
     free(renderedBuf);
     return YES;
    }
   }
   unsigned victim=0;
   uint64_t oldest=UINT64_MAX;
   for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
    if(!set->ways[w].inUse){
     victim=w;
     break;
    }
    if(set->ways[w].lru_tick<oldest){
     oldest=set->ways[w].lru_tick;
     victim=w;
    }
   }
   O2GlyphCacheSlot *dstSlot=&set->ways[victim];
   O2GlyphCacheFreeSlotLocked(dstSlot);
   if(__atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)+renderedLen<=O2_GLYPH_CACHE_MAX_BYTES){
    dstSlot->key=*key;
    dstSlot->lru_tick=__atomic_add_fetch(&gO2GlyphCacheClock,1,__ATOMIC_RELAXED);
    dstSlot->buffer=renderedBuf;
    dstSlot->buffer_len=renderedLen;
    dstSlot->width=rWidth;
    dstSlot->rows=rRows;
    dstSlot->pitch=rPitch;
    dstSlot->left=rLeft;
    dstSlot->top=rTop;
    dstSlot->pixelMode=rPixelMode;
    dstSlot->inUse=1;
    if(renderedLen>0)
     __atomic_add_fetch(&gO2GlyphCacheBytes,renderedLen,__ATOMIC_RELAXED);
   } else {
    free(renderedBuf);
   }
   pthread_mutex_unlock(&gO2GlyphShardLocks[shard]);
   return YES;
}

static void O2BlitCachedGlyph(O2Surface *surface,O2ClipMask *clipMask,int vpx,int vpy,int vpw,int vph,
                              const O2GlyphSnapshot *g,int dstX0,int dstY0,
                              uint32_t fgR8,uint32_t fgG8,uint32_t fgB8,uint32_t fgA255,
                              uint32_t globalAlpha255,unsigned covLutIndex) {
   if(surface==NULL || g->width<=0 || g->rows<=0 || g->buffer==NULL)
    return;
   /* Clip the destination to both the device viewport and the backing surface.
    * A viewport or clip state retained across a window resize can be larger
    * than the new surface; the BGRA fast path below writes straight through
    * the surface read pointer, so an unclamped span would run past the
    * allocation and corrupt adjacent heap memory. */
   int surfW=(int)O2ImageGetWidth(surface);
   int surfH=(int)O2ImageGetHeight(surface);
   if(surfW<=0 || surfH<=0)
    return;
   int64_t vx0=(vpx>0)?(int64_t)vpx:0;
   int64_t vy0=(vpy>0)?(int64_t)vpy:0;
   int64_t vx1=(int64_t)vpx+(int64_t)vpw;
   int64_t vy1=(int64_t)vpy+(int64_t)vph;
   if(vx1>(int64_t)surfW) vx1=(int64_t)surfW;
   if(vy1>(int64_t)surfH) vy1=(int64_t)surfH;
   if(vx0>=vx1 || vy0>=vy1)
    return;
   int64_t gx0=(int64_t)dstX0;
   int64_t gy0=(int64_t)dstY0;
   int64_t gx1=gx0+(int64_t)g->width;
   int64_t gy1=gy0+(int64_t)g->rows;
   int64_t xMin64=MAX(vx0,gx0);
   int64_t yMin64=MAX(vy0,gy0);
   int64_t xMax64=MIN(vx1,gx1);
   int64_t yMax64=MIN(vy1,gy1);
   if(xMin64>=xMax64 || yMin64>=yMax64)
    return;
   int xMin=(int)xMin64;
   int yMin=(int)yMin64;
   int xMax=(int)xMax64;
   int yMax=(int)yMax64;

   O2argb8u tmpRow[O2_SPAN_CHUNK];
   uint8_t  maskRow[O2_SPAN_CHUNK];

   pthread_once(&gO2LutOnce,O2InitSrgbCovLUT);
   const uint8_t *covLut=gSrgbCovLUT[(covLutIndex<6u)?covLutIndex:0u];

   for(int y=yMin;y<yMax;y++){
    int srcY=y-dstY0;
    const uint8_t *srcLine=g->buffer+(size_t)srcY*(size_t)g->pitch;
    int curX=xMin;
    while(curX<xMax){
     int chunk=xMax-curX;
     if(chunk>O2_SPAN_CHUNK) chunk=O2_SPAN_CHUNK;

     O2argb8u *direct=surface->_read_argb8u(surface,curX,y,tmpRow,chunk);
     O2argb8u *dst=(direct!=NULL)?direct:tmpRow;

     if(clipMask!=nil)
      O2ClipMaskReadSpan_a8u(clipMask,curX,y,maskRow,chunk);

     if(g->pixelMode==FT_PIXEL_MODE_BGRA){
      for(int c=0;c<chunk;c++){
       int srcX=(curX-dstX0)+c;
       const uint8_t *px=srcLine+srcX*4;
       unsigned sB=px[0],sG=px[1],sR=px[2],sA=px[3];
       if(sA==0) continue;
       unsigned scaleA=globalAlpha255;
       if(clipMask!=nil) scaleA=(scaleA*maskRow[c]+127u)/255u;
       if(scaleA<255u){
        sB=(sB*scaleA+127u)/255u;
        sG=(sG*scaleA+127u)/255u;
        sR=(sR*scaleA+127u)/255u;
        sA=(sA*scaleA+127u)/255u;
       }
       unsigned invA=255u-sA;
       dst[c].a=(uint8_t)(sA+(dst[c].a*invA+127u)/255u);
       dst[c].r=(uint8_t)(sR+(dst[c].r*invA+127u)/255u);
       dst[c].g=(uint8_t)(sG+(dst[c].g*invA+127u)/255u);
       dst[c].b=(uint8_t)(sB+(dst[c].b*invA+127u)/255u);
      }
     } else if(g->pixelMode==FT_PIXEL_MODE_GRAY || g->pixelMode==FT_PIXEL_MODE_MONO){
      for(int c=0;c<chunk;c++){
       int srcX=(curX-dstX0)+c;
       uint8_t rawCov;
       if(g->pixelMode==FT_PIXEL_MODE_GRAY)
        rawCov=srcLine[srcX];
       else
        rawCov=((srcLine[srcX>>3]>>(7-(srcX&7)))&1)?255u:0u;
       if(rawCov==0) continue;

       uint32_t effA=fgA255;
       if(clipMask!=nil) effA=(effA*maskRow[c]+127u)/255u;
       if(effA==0) continue;

       O2argb8u d=dst[c];
       uint32_t cov=(covLut[rawCov]*effA+127u)/255u;
       if(cov==0) continue;
       if(d.a==255u){
        uint32_t inv=255u-cov;
        dst[c].r=(uint8_t)((fgR8*cov+d.r*inv+127u)/255u);
        dst[c].g=(uint8_t)((fgG8*cov+d.g*inv+127u)/255u);
        dst[c].b=(uint8_t)((fgB8*cov+d.b*inv+127u)/255u);
        dst[c].a=255u;
       } else {
        uint32_t sr=(fgR8*cov+127u)/255u;
        uint32_t sg=(fgG8*cov+127u)/255u;
        uint32_t sb=(fgB8*cov+127u)/255u;
        uint32_t inv=255u-cov;
        dst[c].a=(uint8_t)(cov+(d.a*inv+127u)/255u);
        dst[c].r=(uint8_t)(sr+(d.r*inv+127u)/255u);
        dst[c].g=(uint8_t)(sg+(d.g*inv+127u)/255u);
        dst[c].b=(uint8_t)(sb+(d.b*inv+127u)/255u);
       }
      }
     }
     if(direct==NULL)
      O2SurfaceWriteSpan_argb8u_PRE(surface,curX,y,dst,chunk);
     curX+=chunk;
    }
   }
}

static void O2ExtractColorRGBA8(O2ColorRef color,O2ColorSpaceRef surfaceSpace,
                                uint32_t *outR,uint32_t *outG,uint32_t *outB,float *outA) {
   size_t compCount=O2ColorGetNumberOfComponents(color);
   const float *comps=O2ColorGetComponents(color);
   O2Float converted[8];
   if(surfaceSpace!=NULL &&
      O2ColorSpaceConvertComponents(O2ColorGetColorSpace(color),comps,compCount,surfaceSpace,converted,8)){
    BOOL hasAlpha=compCount>O2ColorSpaceGetNumberOfComponents(O2ColorGetColorSpace(color));
    comps=converted;
    compCount=O2ColorSpaceGetNumberOfComponents(surfaceSpace)+(hasAlpha?1:0);
   }
   float r=0.0f,g=0.0f,b=0.0f,a=1.0f;
   if(compCount==2){ r=g=b=comps[0]; a=comps[1]; }
   else if(compCount==4){ r=comps[0]; g=comps[1]; b=comps[2]; a=comps[3]; }
   else if(compCount==5){ r=(1.0f-comps[0])*(1.0f-comps[3]); g=(1.0f-comps[1])*(1.0f-comps[3]); b=(1.0f-comps[2])*(1.0f-comps[3]); a=comps[4]; }
   *outR=(uint32_t)lrintf(RI_CLAMP(r,0.0f,1.0f)*255.0f);
   *outG=(uint32_t)lrintf(RI_CLAMP(g,0.0f,1.0f)*255.0f);
   *outB=(uint32_t)lrintf(RI_CLAMP(b,0.0f,1.0f)*255.0f);
   if(outA!=NULL) *outA=RI_CLAMP(a,0.0f,1.0f);
}

typedef struct {
   O2Surface  *targetSurface;
   O2ClipMask *clipMask;
   uint32_t    fgR8,fgG8,fgB8,fgA255,globalAlpha255;
   int32_t     sizeX26_6,sizeY26_6;
   uint8_t     rasterFlags;
   BOOL        effectiveSubpixelPos;
} O2FastGlyphBatchParams;

static BOOL O2PrepareFastGlyphBatch(O2Context_builtin *self,O2GState *gState,O2Font_freetype *font,
                                    O2AffineTransform glyphToSurface,O2FastGlyphBatchParams *out) {
   if(self->_clipIsEmpty || self->_vpwidth<=0 || self->_vpheight<=0)
    return NO;

   O2Float pointSize=O2GStatePointSize(gState);
   O2Surface *targetSurface=([self->_layerStack count]>0)?O2LayerGetSurface([self->_layerStack lastObject]):self->_surface;
   double scaleX=glyphToSurface.a;
   double scaleY=-glyphToSurface.d;
   double physH=pointSize*scaleY;
   int textDrawingMode=gState->_textDrawingMode;

   if(!(textDrawingMode==kO2TextFill &&
        gState->_blendMode==kO2BlendModeNormal &&
        gState->_fillColor!=nil &&
        O2ColorGetPattern(gState->_fillColor)==NULL &&
        targetSurface!=nil &&
        O2ImageGetBitsPerComponent(targetSurface)==8 &&
        fabs(glyphToSurface.b)<1e-4 && fabs(glyphToSurface.c)<1e-4 &&
        scaleX>1e-4 && scaleY>1e-4 &&
        physH>=4.0 && physH<=256.0))
    return NO;

   O2ColorSpaceRef surfaceSpace=O2ImageGetColorSpace(targetSurface);
   float fgA=1.0f;
   O2ExtractColorRGBA8(gState->_fillColor,surfaceSpace,&out->fgR8,&out->fgG8,&out->fgB8,&fgA);
   float globalAlpha=RI_CLAMP(O2GStateAlpha(gState),0.0f,1.0f);
   out->globalAlpha255=(uint32_t)lrintf(globalAlpha*255.0f);
   out->fgA255=(uint32_t)lrintf(RI_CLAMP(fgA*globalAlpha,0.0f,1.0f)*255.0f);

   out->targetSurface=targetSurface;
   out->clipMask=self->_clipMask;
   out->sizeX26_6=(int32_t)llround(pointSize*scaleX*64.0);
   out->sizeY26_6=(int32_t)llround(pointSize*scaleY*64.0);

   BOOL effectiveAntialias=O2ContextAllowsAntialiasing(self) && gState->_shouldAntialias;
   BOOL effectiveSmooth=effectiveAntialias && O2ContextAllowsFontSmoothing(self) && gState->_shouldSmoothFonts;
   out->effectiveSubpixelPos=effectiveAntialias && O2ContextAllowsFontSubpixelPositioning(self) && gState->_shouldSubpixelPositionFonts;

   int style=gState->_fontSmoothingStyle;
   unsigned darkenMode=0;
   unsigned smoothingLevel=0;
   if(effectiveAntialias){
    if(!effectiveSmooth){
     darkenMode=0;
    } else {
     smoothingLevel=O2FontSmoothingLevel(out->fgR8,out->fgG8,out->fgB8);
     if(style==0) darkenMode=1;
     else if(style==1) darkenMode=2;
     else if(style==3) darkenMode=4;
     else darkenMode=3;
    }
   }
   out->rasterFlags=(uint8_t)((effectiveAntialias?1u:0u)|((darkenMode&7u)<<1)|(FT_HAS_COLOR(O2FontFreeTypeFace(font))?0x10u:0u)|((smoothingLevel&7u)<<5));
   return YES;
}

static inline void O2QuantizeSubpixelX(double fx,BOOL subpixelPos,int *outIx,uint8_t *outPhase) {
   if(subpixelPos){
    int64_t q=(int64_t)floor(fx*8.0+0.5);
    int ix=(int)floor((double)q/8.0);
    *outIx=ix;
    *outPhase=(uint8_t)(q-(int64_t)ix*8);
   } else {
    *outIx=(int)floor(fx+0.5);
    *outPhase=0;
   }
}
#endif

-(void)showGlyphs:(const O2Glyph *)glyphs positions:(const O2Point *)positions count:(size_t)count {
   O2GState *gState=O2ContextCurrentGState(self);
   O2Font   *font=O2GStateFont(gState);
   size_t    i;

   if(font==nil || glyphs==NULL || positions==NULL || count==0)
    return;

#ifdef FREETYPE_PRESENT
   if(O2FontGetPlatformType(font)==O2FontPlatformTypeFreeType){
    O2Font_freetype *ftFont=(O2Font_freetype *)font;
    FT_Face    face=O2FontFreeTypeFace(ftFont);
    O2Float    pointSize=O2GStatePointSize(gState);
    O2Float    unitsPerEm=O2FontGetUnitsPerEm(font);
    int        textDrawingMode=gState->_textDrawingMode;
    BOOL       draws=YES;
    BOOL       clips=NO;
    O2PathDrawingMode pathMode=kO2PathFill;

    switch(textDrawingMode){
     case kO2TextFill: pathMode=kO2PathFill; break;
     case kO2TextStroke: pathMode=kO2PathStroke; break;
     case kO2TextFillStroke: pathMode=kO2PathFillStroke; break;
     case kO2TextInvisible: draws=NO; break;
     case kO2TextFillClip: pathMode=kO2PathFill; clips=YES; break;
     case kO2TextStrokeClip: pathMode=kO2PathStroke; clips=YES; break;
     case kO2TextFillStrokeClip: pathMode=kO2PathFillStroke; clips=YES; break;
     case kO2TextClip: draws=NO; clips=YES; break;
     default: draws=NO; break;
    }

    O2AffineTransform initialTM=O2ContextGetTextMatrix(self);
    O2AffineTransform glyphToSurface=O2AffineTransformConcat(initialTM,gState->_deviceSpaceTransform);
    O2FastGlyphBatchParams bp;

    if(!clips && O2PrepareFastGlyphBatch(self,gState,ftFont,glyphToSurface,&bp)){
     O2GlyphCacheKey key;
     key.font_id=O2FontFreeTypeUniqueID(ftFont);
     key.px_size_x_26_6=bp.sizeX26_6;
     key.px_size_y_26_6=bp.sizeY26_6;
     key.var_coords_hash=O2FontFreeTypeVariationHash(ftFont);
     key.raster_flags=bp.rasterFlags;

     for(i=0;i<count;i++){
      double px=positions[i].x;
      double py=positions[i].y;
      double fx=glyphToSurface.a*px+glyphToSurface.c*py+glyphToSurface.tx;
      double fy=glyphToSurface.b*px+glyphToSurface.d*py+glyphToSurface.ty;
      int ix=0;
      uint8_t phase=0;
      O2QuantizeSubpixelX(fx,bp.effectiveSubpixelPos,&ix,&phase);
      key.glyph_id=glyphs[i];
      key.subpixel_x_phase=phase;

      O2GlyphSnapshot snap;
      if(O2GlyphCacheLookupOrRender(ftFont,&key,&snap)){
       if(snap.width>0 && snap.rows>0){
        int dstX0=ix+snap.left;
        int dstY0=(int)ceil(fy-kO2BaselineSnapTolerance)-snap.top;
        O2BlitCachedGlyph(bp.targetSurface,bp.clipMask,self->_vpx,self->_vpy,self->_vpwidth,self->_vpheight,
                          &snap,dstX0,dstY0,bp.fgR8,bp.fgG8,bp.fgB8,bp.fgA255,
                          bp.globalAlpha255,
                          (((bp.rasterFlags>>1)&7u)>0u && ((bp.rasterFlags>>5)&7u)<5u)?(1u+((bp.rasterFlags>>5)&7u)):0u);
       }
       O2GlyphSnapshotRelease(&snap);
      }
     }
    } else {
     pthread_mutex_t *faceLock=O2FontFreeTypeFaceLock(ftFont);
     if(faceLock!=NULL) pthread_mutex_lock(faceLock);
     FT_Set_Char_Size(face,0,(FT_F26Dot6)(unitsPerEm*64),72,72);
     for(i=0;i<count;i++){
      O2AffineTransform tm=O2AffineTransformTranslate(initialTM,positions[i].x,positions[i].y);
      O2AffineTransform transform=O2AffineTransformMakeScale(pointSize/unitsPerEm,pointSize/unitsPerEm);
      transform=O2AffineTransformConcat(transform,tm);
      if(FT_Load_Glyph(face,glyphs[i],FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT|FT_LOAD_NO_BITMAP)==0){
       O2GlyphOutline outline;
       outline.context=self;
       outline.transform=transform;
       outline.current=O2PointMake(0,0);
       FT_Outline_Decompose(&face->glyph->outline,&O2GlyphOutlineFuncs,&outline);
      }
     }
     if(faceLock!=NULL) pthread_mutex_unlock(faceLock);

     if(clips && !O2PathIsEmpty(_path)){
      O2MutablePathRef savedPath=O2PathCreateMutableCopy(_path);
      if(draws) [self drawPath:pathMode];
      else O2PathReset(_path);
      [_path release];
      _path=savedPath;
      O2ContextClip(self);
     }
     else if(draws && !O2PathIsEmpty(_path))
      [self drawPath:pathMode];
     else
      O2PathReset(_path);
    }
    return;
   }
#endif
}

-(void)showGlyphs:(const O2Glyph *)glyphs advances:(const O2Size *)advances count:(unsigned)count {
   O2GState *gState=O2ContextCurrentGState(self);
   O2Font   *font=O2GStateFont(gState);
   O2Size   *defaultAdvances=NULL;
   unsigned  i;

   if(font==nil || count==0)
    return;

   if(advances==NULL){
    defaultAdvances=NSZoneMalloc(NULL,sizeof(O2Size)*count);
    O2ContextGetDefaultAdvances(self,glyphs,defaultAdvances,count);
    advances=defaultAdvances;
   }

#ifdef FREETYPE_PRESENT
   if(O2FontGetPlatformType(font)==O2FontPlatformTypeFreeType){
    O2Font_freetype *ftFont=(O2Font_freetype *)font;
    FT_Face    face=O2FontFreeTypeFace(ftFont);
    O2Float    pointSize=O2GStatePointSize(gState);
    O2Float    unitsPerEm=O2FontGetUnitsPerEm(font);
    int        textDrawingMode=gState->_textDrawingMode;
    BOOL       draws=YES;
    BOOL       clips=NO;
    O2PathDrawingMode pathMode=kO2PathFill;

    switch(textDrawingMode){
     case kO2TextFill: pathMode=kO2PathFill; break;
     case kO2TextStroke: pathMode=kO2PathStroke; break;
     case kO2TextFillStroke: pathMode=kO2PathFillStroke; break;
     case kO2TextInvisible: draws=NO; break;
     case kO2TextFillClip: pathMode=kO2PathFill; clips=YES; break;
     case kO2TextStrokeClip: pathMode=kO2PathStroke; clips=YES; break;
     case kO2TextFillStrokeClip: pathMode=kO2PathFillStroke; clips=YES; break;
     case kO2TextClip: draws=NO; clips=YES; break;
     default: {
      static int warned=0;
      draws=NO;
      if(!warned){
       warned=1;
       NSLog(@"[EDEN-UNIMPL] O2Context showGlyphs: text drawing mode %d",textDrawingMode);
      }
     } break;
    }

    O2AffineTransform initialTM=O2ContextGetTextMatrix(self);
    O2AffineTransform glyphToSurface=O2AffineTransformConcat(initialTM,gState->_deviceSpaceTransform);
    O2FastGlyphBatchParams bp;

    if(!clips && O2PrepareFastGlyphBatch(self,gState,ftFont,glyphToSurface,&bp)){
     O2GlyphCacheKey key;
     key.font_id=O2FontFreeTypeUniqueID(ftFont);
     key.px_size_x_26_6=bp.sizeX26_6;
     key.px_size_y_26_6=bp.sizeY26_6;
     key.var_coords_hash=O2FontFreeTypeVariationHash(ftFont);
     key.raster_flags=bp.rasterFlags;

     for(i=0;i<count;i++){
      O2AffineTransform tm=O2ContextGetTextMatrix(self);
      O2AffineTransform g2s=O2AffineTransformConcat(tm,gState->_deviceSpaceTransform);
      double fx=g2s.tx;
      double fy=g2s.ty;
      int ix=0;
      uint8_t phase=0;
      O2QuantizeSubpixelX(fx,bp.effectiveSubpixelPos,&ix,&phase);
      key.glyph_id=glyphs[i];
      key.subpixel_x_phase=phase;

      O2GlyphSnapshot snap;
      if(O2GlyphCacheLookupOrRender(ftFont,&key,&snap)){
       if(snap.width>0 && snap.rows>0){
        int dstX0=ix+snap.left;
        int dstY0=(int)ceil(fy-kO2BaselineSnapTolerance)-snap.top;
        O2BlitCachedGlyph(bp.targetSurface,bp.clipMask,self->_vpx,self->_vpy,self->_vpwidth,self->_vpheight,
                          &snap,dstX0,dstY0,bp.fgR8,bp.fgG8,bp.fgB8,bp.fgA255,
                          bp.globalAlpha255,
                          (((bp.rasterFlags>>1)&7u)>0u && ((bp.rasterFlags>>5)&7u)<5u)?(1u+((bp.rasterFlags>>5)&7u)):0u);
       }
       O2GlyphSnapshotRelease(&snap);
      }
      O2ContextConcatAdvancesToTextMatrix(self,advances+i,1);
     }
    } else {
     pthread_mutex_t *faceLock=O2FontFreeTypeFaceLock(ftFont);
     if(faceLock!=NULL) pthread_mutex_lock(faceLock);
     FT_Set_Char_Size(face,0,(FT_F26Dot6)(unitsPerEm*64),72,72);
     for(i=0;i<count;i++){
      O2AffineTransform textMatrix=O2ContextGetTextMatrix(self);
      O2AffineTransform transform=O2AffineTransformMakeScale(pointSize/unitsPerEm,pointSize/unitsPerEm);
      transform=O2AffineTransformConcat(transform,textMatrix);

      if(FT_Load_Glyph(face,glyphs[i],FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT|FT_LOAD_NO_BITMAP)==0){
       O2GlyphOutline outline;
       outline.context=self;
       outline.transform=transform;
       outline.current=O2PointMake(0,0);
       FT_Outline_Decompose(&face->glyph->outline,&O2GlyphOutlineFuncs,&outline);
      }
      O2ContextConcatAdvancesToTextMatrix(self,advances+i,1);
     }
     if(faceLock!=NULL) pthread_mutex_unlock(faceLock);

     if(clips && !O2PathIsEmpty(_path)){
      O2MutablePathRef savedPath=O2PathCreateMutableCopy(_path);
      if(draws) [self drawPath:pathMode];
      else O2PathReset(_path);
      [_path release];
      _path=savedPath;
      O2ContextClip(self);
     }
     else if(draws && !O2PathIsEmpty(_path))
      [self drawPath:pathMode];
     else
      O2PathReset(_path);
    }
   }
   else
#endif
   {
    for(i=0;i<count;i++)
     O2ContextConcatAdvancesToTextMatrix(self,advances+i,1);
   }

   if(defaultAdvances!=NULL)
    NSZoneFree(NULL,defaultAdvances);
}

-(void)drawShading:(O2Shading *)shading {
   if(_clipIsEmpty || _vpwidth<=0 || _vpheight<=0)
    return;

   O2GState *gState=O2ContextCurrentGState(self);
   O2Paint  *paint=nil;

   O2RasterizerSetShouldAntialias(self,gState->_shouldAntialias,gState->_antialiasingQuality);

   if([shading isAxial])
    paint=[[O2Paint_axialGradient alloc] initWithShading:shading deviceTransform:gState->_deviceSpaceTransform];
   else
    paint=[[O2Paint_radialGradient alloc] initWithShading:shading deviceTransform:gState->_deviceSpaceTransform];

   if(paint==nil)
    return;

   O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
   O2PaintRelease(paint);

   O2FillViewportWithCurrentPaint(self);
   O2ContextSetPaint(self,nil);
}

void O2ContextDrawLinearGradient_builtin(O2Context_builtin *self,
                                         O2Point start, O2Point end,
                                         BOOL extendStart, BOOL extendEnd,
                                         size_t stopCount,
                                         const O2Float *locations,
                                         const O2argb32f *unpremulColors) {
   if(self==nil || self->_clipIsEmpty || self->_vpwidth<=0 || self->_vpheight<=0)
    return;

   O2GState *gState=O2ContextCurrentGState(self);
   O2Paint *paint=[[O2Paint_axialGradient alloc] initWithStartPoint:start
                                                           endPoint:end
                                                        extendStart:extendStart
                                                          extendEnd:extendEnd
                                                    deviceTransform:gState->_deviceSpaceTransform
                                                          stopCount:stopCount
                                                      stopLocations:locations
                                                         stopColors:unpremulColors];
   if(paint==nil)
    return;

   O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
   O2PaintRelease(paint);

   O2FillViewportWithCurrentPaint(self);
   O2ContextSetPaint(self,nil);
}

void O2ContextDrawRadialGradient_builtin(O2Context_builtin *self,
                                         O2Point start, O2Float startRadius,
                                         O2Point end, O2Float endRadius,
                                         BOOL extendStart, BOOL extendEnd,
                                         size_t stopCount,
                                         const O2Float *locations,
                                         const O2argb32f *unpremulColors) {
   if(self==nil || self->_clipIsEmpty || self->_vpwidth<=0 || self->_vpheight<=0)
    return;

   O2GState *gState=O2ContextCurrentGState(self);
   O2Paint *paint=[[O2Paint_radialGradient alloc] initWithStartPoint:start
                                                         startRadius:startRadius
                                                            endPoint:end
                                                           endRadius:endRadius
                                                         extendStart:extendStart
                                                           extendEnd:extendEnd
                                                     deviceTransform:gState->_deviceSpaceTransform
                                                           stopCount:stopCount
                                                       stopLocations:locations
                                                          stopColors:unpremulColors];
   if(paint==nil)
    return;

   O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
   O2PaintRelease(paint);

   O2FillViewportWithCurrentPaint(self);
   O2ContextSetPaint(self,nil);
}

void O2ContextDrawConicGradient_builtin(O2Context_builtin *self,
                                        O2Point center, O2Float angle,
                                        size_t stopCount,
                                        const O2Float *locations,
                                        const O2argb32f *unpremulColors) {
   if(self==nil || self->_clipIsEmpty || self->_vpwidth<=0 || self->_vpheight<=0)
    return;

   O2GState *gState=O2ContextCurrentGState(self);
   O2Paint *paint=[[O2Paint_conicGradient alloc] initWithCenter:center
                                                          angle:angle
                                                deviceTransform:gState->_deviceSpaceTransform
                                                      stopCount:stopCount
                                                  stopLocations:locations
                                                     stopColors:unpremulColors];
   if(paint==nil)
    return;

   O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
   O2PaintRelease(paint);

   O2FillViewportWithCurrentPaint(self);
   O2ContextSetPaint(self,nil);
}

static inline O2AffineTransform createImageToSurfaceTransform(O2ImageRef image,O2Rect rect,O2AffineTransform deviceTransform){
   O2AffineTransform result=O2AffineTransformMakeTranslation(rect.origin.x,rect.origin.y);
   result=O2AffineTransformScale(result,rect.size.width/(O2Float)O2ImageGetWidth(image),rect.size.height/(O2Float)O2ImageGetHeight(image));
   result=O2AffineTransformConcat(result,deviceTransform);
   
   O2AffineTransform i2u=O2AffineTransformMakeTranslation(0,O2ImageGetHeight(image));
   i2u=O2AffineTransformScale(i2u,1,-1);
   result=O2AffineTransformConcat(i2u,result);
   return result;
}

-(void)drawImage:(O2Image *)image inRect:(O2Rect)rect {
   if(_clipIsEmpty || _vpwidth<=0 || _vpheight<=0 || image==nil)
    return;

   O2GState  *gState=O2ContextCurrentGState(self);
   O2ImageRef softMask=O2ImageGetMask(image);
        
   O2AffineTransform imageToSurface=createImageToSurfaceTransform(image,rect,gState->_deviceSpaceTransform);

   /* Fast path: axis-aligned 1:1 integer-translated (or pure Y-flipped) 32-bit
      BGRA image onto a 32-bit BGRA surface with rect-only clip and full alpha.
      Bypasses FreeType polygon rasterization for IOSurface/CALayer blits. */
   if (softMask == NULL && _clipMask == nil && _clipContext == nil &&
       gState->_alpha >= 0.9999f &&
       (gState->_blendMode == kO2BlendModeNormal || gState->_blendMode == kO2BlendModeCopy) &&
       fabsf(imageToSurface.b) < 1e-4f && fabsf(imageToSurface.c) < 1e-4f &&
       fabsf(imageToSurface.a - 1.0f) < 1e-4f &&
       (fabsf(imageToSurface.d - 1.0f) < 1e-4f || fabsf(imageToSurface.d + 1.0f) < 1e-4f)) {
      long tx = lroundf(imageToSurface.tx);
      long ty = lroundf(imageToSurface.ty);
      if (fabsf(imageToSurface.tx - (O2Float)tx) < 1e-4f &&
          fabsf(imageToSurface.ty - (O2Float)ty) < 1e-4f) {
         O2Surface *targetSurface = ([self->_layerStack count] > 0)
            ? O2LayerGetSurface([self->_layerStack lastObject])
            : self->_surface;
         O2BitmapInfo srcBI = O2ImageGetBitmapInfo(image);
         O2BitmapInfo dstBI = targetSurface ? O2ImageGetBitmapInfo(targetSurface) : 0;
         O2ImageAlphaInfo srcAlpha = (O2ImageAlphaInfo)(srcBI & kO2BitmapAlphaInfoMask);
         O2ImageAlphaInfo dstAlpha = (O2ImageAlphaInfo)(dstBI & kO2BitmapAlphaInfoMask);
         BOOL srcBGRA = (O2ImageGetBitsPerComponent(image) == 8 &&
                         O2ImageGetBitsPerPixel(image) == 32 &&
                         (srcBI & kO2BitmapByteOrderMask) == kO2BitmapByteOrder32Little &&
                         (srcAlpha == kO2ImageAlphaPremultipliedFirst || srcAlpha == kO2ImageAlphaNoneSkipFirst));
         uint8_t *dstBase = targetSurface ? (uint8_t *)[targetSurface pixelBytes] : NULL;
         BOOL dstBGRA = (targetSurface != nil &&
                         dstBase != NULL &&
                         O2ImageGetBitsPerComponent(targetSurface) == 8 &&
                         O2ImageGetBitsPerPixel(targetSurface) == 32 &&
                         (dstBI & kO2BitmapByteOrderMask) == kO2BitmapByteOrder32Little &&
                         (dstAlpha == kO2ImageAlphaPremultipliedFirst || dstAlpha == kO2ImageAlphaNoneSkipFirst));
         O2DataProvider *prov = srcBGRA ? O2ImageGetDataProvider(image) : nil;
         if (srcBGRA && dstBGRA && prov != nil && [prov isDirectAccess]) {
            size_t imgW = O2ImageGetWidth(image);
            size_t imgH = O2ImageGetHeight(image);
            size_t srcBpr = O2ImageGetBytesPerRow(image);
            const uint8_t *srcBase = (const uint8_t *)[prov bytes];
            size_t srcLen = [prov length];
            if (srcBase != NULL && imgW > 0 && imgH > 0 && srcBpr >= imgW * 4 &&
                srcLen >= (imgH - 1) * srcBpr + imgW * 4) {
               BOOL flipY = (imageToSurface.d < 0.0f);
               long dstX0 = tx;
               long dstX1 = tx + (long)imgW;
               long dstY0 = flipY ? (ty - (long)imgH) : ty;
               long dstY1 = flipY ? ty : (ty + (long)imgH);

               long clipX0 = _vpx > 0 ? _vpx : 0;
               long clipY0 = _vpy > 0 ? _vpy : 0;
               long clipX1 = _vpx + _vpwidth;
               long clipY1 = _vpy + _vpheight;
               long dstW = (long)O2ImageGetWidth(targetSurface);
               long dstH = (long)O2ImageGetHeight(targetSurface);
               if (clipX1 > dstW) clipX1 = dstW;
               if (clipY1 > dstH) clipY1 = dstH;

               if (dstX0 < clipX0) dstX0 = clipX0;
               if (dstY0 < clipY0) dstY0 = clipY0;
               if (dstX1 > clipX1) dstX1 = clipX1;
               if (dstY1 > clipY1) dstY1 = clipY1;

               if (dstX0 < dstX1 && dstY0 < dstY1) {
                  size_t copyW = (size_t)(dstX1 - dstX0);
                  long srcX0 = dstX0 - tx;
                  size_t dstBpr = O2ImageGetBytesPerRow(targetSurface);
                  BOOL opaqueCopy = (gState->_blendMode == kO2BlendModeCopy ||
                                     srcAlpha == kO2ImageAlphaNoneSkipFirst);

                  O2SurfaceLock(targetSurface);
                  for (long dy = dstY0; dy < dstY1; dy++) {
                     long sy = flipY ? (ty - 1 - dy) : (dy - ty);
                     const uint32_t *srcRow = (const uint32_t *)(srcBase + (size_t)sy * srcBpr) + srcX0;
                     uint32_t *dstRow = (uint32_t *)(dstBase + (size_t)dy * dstBpr) + dstX0;
                     if (opaqueCopy) {
                        if (srcAlpha == kO2ImageAlphaNoneSkipFirst && dstAlpha == kO2ImageAlphaPremultipliedFirst) {
                           for (size_t x = 0; x < copyW; x++)
                              dstRow[x] = srcRow[x] | 0xFF000000u;
                        } else {
                           memcpy(dstRow, srcRow, copyW * 4);
                        }
                     } else {
                        for (size_t x = 0; x < copyW; x++) {
                           uint32_t s = srcRow[x];
                           uint32_t sa = s >> 24;
                           if (sa == 0xFFu) {
                              dstRow[x] = s;
                           } else if (sa != 0u) {
                              uint32_t d = dstRow[x];
                              uint32_t invA = 255u - sa;
                              uint32_t rb = (s & 0x00FF00FFu) + ((((d & 0x00FF00FFu) * invA + 0x00800080u) >> 8) & 0x00FF00FFu);
                              uint32_t ag = ((s >> 8) & 0x00FF00FFu) + (((((d >> 8) & 0x00FF00FFu) * invA + 0x00800080u) >> 8) & 0x00FF00FFu);
                              if (rb & 0x01000000u) rb = (rb & 0x0000FFFFu) | 0x00FF0000u;
                              if (rb & 0x00000100u) rb = (rb & 0xFFFF0000u) | 0x000000FFu;
                              if (ag & 0x01000000u) ag = (ag & 0x0000FFFFu) | 0x00FF0000u;
                              if (ag & 0x00000100u) ag = (ag & 0xFFFF0000u) | 0x000000FFu;
                              dstRow[x] = (rb & 0x00FF00FFu) | ((ag & 0x00FF00FFu) << 8);
                           }
                        }
                     }
                  }
                  O2SurfaceUnlock(targetSurface);
               }
               return;
            }
         }
      }
   }

   O2AffineTransform maskToSurface=(softMask==NULL)?O2AffineTransformIdentity:createImageToSurfaceTransform(softMask,rect,gState->_deviceSpaceTransform);

   O2Point p0=O2PointApplyAffineTransform(O2PointMake(0, 0),imageToSurface);
   O2Point p1=O2PointApplyAffineTransform(O2PointMake(0, (O2Float)O2ImageGetHeight(image)),imageToSurface);
   O2Point p2=O2PointApplyAffineTransform(O2PointMake((O2Float)O2ImageGetWidth(image), (O2Float)O2ImageGetHeight(image)),imageToSurface);
   O2Point p3=O2PointApplyAffineTransform(O2PointMake((O2Float)O2ImageGetWidth(image), 0),imageToSurface);

   O2RasterizerSetShouldAntialias(self,O2ContextAllowsAntialiasing(self) && gState->_shouldAntialias,gState->_antialiasingQuality);

   O2AffineTransform surfaceToPaintMatrix=O2AffineTransformInvert(imageToSurface);
   O2Paint *paint=paintFromColor(self,gState->_fillColor,surfaceToPaintMatrix);
   O2InterpolationQuality iq=(gState->_interpolationQuality==kO2InterpolationDefault)?kO2InterpolationLow:gState->_interpolationQuality;

   O2Paint *imagePaint=[[O2Paint_image allocWithZone:NULL] initWithImage:image mask:softMask mode:VG_DRAW_IMAGE_NORMAL paint:paint interpolationQuality:iq surfaceToImage:O2AffineTransformInvert(imageToSurface) surfaceToMask:O2AffineTransformInvert(maskToSurface)];
        
   O2ContextSetupPaintAndBlendMode(self,imagePaint,gState->_blendMode);
   O2PaintRelease(paint);
   O2PaintRelease(imagePaint);

   O2FTOutlineBuf quad;
   O2FTOutlineInit(&quad);
   O2FTOutlineAddPoint(&quad,p0.x,p0.y,PVG_FT_CURVE_TAG_ON);
   O2FTOutlineAddPoint(&quad,p1.x,p1.y,PVG_FT_CURVE_TAG_ON);
   O2FTOutlineAddPoint(&quad,p2.x,p2.y,PVG_FT_CURVE_TAG_ON);
   O2FTOutlineAddPoint(&quad,p3.x,p3.y,PVG_FT_CURVE_TAG_ON);
   O2FTOutlineEndContour(&quad,0);
   quad.outline.flags=PVG_FT_OUTLINE_NONE;
   O2RasterizeFTOutline(self,&quad.outline);
   O2FTOutlineFree(&quad);

   O2ContextSetPaint(self,nil);
}

-(void)drawLayer:(O2LayerRef)layer inRect:(O2Rect)rect {
   O2ImageRef image=O2LayerGetSurface(layer);
   [self drawImage:image inRect:rect];
}

void O2RasterizerSetViewport(O2Context_builtin *self,int x,int y,int width,int height) {
   RI_ASSERT(width >= 0 && height >= 0);
   self->_vpx=x;
   self->_vpy=y;
   self->_vpwidth=width;
   self->_vpheight=height;
}

void O2RasterizerClear(O2Context_builtin *self) {
   int i;
   for(i=0;i<self->_edgeCount;i++)
    NSZoneFree(NULL,self->_edges[i]);
   self->_edgeCount=0;
}

void O2DContextAddEdge(O2Context_builtin *self,const O2Point v0, const O2Point v1) {
   (void)self; (void)v0; (void)v1;
}

void O2RasterizerSetShouldAntialias(O2Context_builtin *self,BOOL antialias,int quality) {
   quality=RI_INT_CLAMP(quality,1,MAX_SAMPLES);
   self->alias=(!antialias || quality==1)?YES:NO;
   self->numSamples=256;
}

ONYX2D_STATIC void O2ApplyCoverageAndMaskToSpan_largb32f_PRE(O2argb32f *dst,int icoverage,O2Float *mask,O2argb32f *src,int length){
   O2Float coverage=zeroToOneFromCoverage(icoverage);
   for(int i=0;i<length;i++){
    O2argb32f r=src[i];
    O2argb32f d=dst[i];
    O2Float cov=mask[i]*coverage;
    dst[i]=O2argb32fAdd(O2argb32fMultiplyByFloat(r , cov) , O2argb32fMultiplyByFloat(d , (1.0f - cov)));
   }
}

ONYX2D_STATIC void O2ApplyCoverageToSpan_largb32f_PRE(O2argb32f *dst,int icoverage,O2argb32f *src,int length){
   O2Float coverage=zeroToOneFromCoverage(icoverage);
   for(int i=0;i<length;i++){
    O2argb32f r=src[i];
    O2argb32f d=dst[i];
    dst[i]=O2argb32fAdd(O2argb32fMultiplyByFloat(r , coverage) , O2argb32fMultiplyByFloat(d , (1.0f - coverage)));
   }
}

/* Chunked span writers (ZERO __builtin_alloca, works seamlessly with Tier-0 NULL mask
   and Tier-1 O2ClipMask RLE spans). */
ONYX2D_STATIC void O2RasterizeWriteCoverageSpan8888_Normal(O2Surface *surface,O2Surface *maskObj,O2Paint *paint,int x, int y,int coverage,int length,O2BlendSpan_argb8u blendFunction) {
   (void)blendFunction;
   O2ClipMask *clipMask=(O2ClipMask *)maskObj;
   O2argb8u dstBuf[O2_SPAN_CHUNK];
   O2argb8u srcBuf[O2_SPAN_CHUNK];
   uint8_t  maskBuf[O2_SPAN_CHUNK];

   while(length>0){
    int spanLen=(length>O2_SPAN_CHUNK)?O2_SPAN_CHUNK:length;
    O2argb8u *direct=surface->_read_argb8u(surface,x,y,dstBuf,spanLen);
    O2argb8u *dst=(direct!=NULL)?direct:dstBuf;
    O2argb8u *src=srcBuf;
    int rem=spanLen;
    int curX=x;

    while(rem>0){
     int chunk=O2PaintReadSpan_argb8u_PRE(paint,curX,y,src,rem);
     if(chunk<0){
      chunk=-chunk;
     } else if(clipMask!=nil){
      O2ClipMaskReadSpan_a8u(clipMask,curX,y,maskBuf,chunk);
      for(int mi=0;mi<chunk;mi++){
       if(maskBuf[mi]>0)
        O2argb8u_sover_by_coverage(src+mi,dst+mi,(unsigned)((coverage*(int)maskBuf[mi]+127)/255),1);
      }
      if(direct==NULL)
       O2SurfaceWriteSpan_argb8u_PRE(surface,curX,y,dst,chunk);
     } else {
      O2argb8u_sover_by_coverage(src,dst,(unsigned)coverage,chunk);
      if(direct==NULL)
       O2SurfaceWriteSpan_argb8u_PRE(surface,curX,y,dst,chunk);
     }
     rem-=chunk;
     curX+=chunk;
     src+=chunk;
     dst+=chunk;
    }

    x+=spanLen;
    length-=spanLen;
   }
}

ONYX2D_STATIC void O2RasterizeWriteCoverageSpan8888_Copy(O2Surface *surface,O2Surface *maskObj,O2Paint *paint,int x, int y,int coverage,int length,O2BlendSpan_argb8u blendFunction) {
   (void)blendFunction;
   O2ClipMask *clipMask=(O2ClipMask *)maskObj;
   O2argb8u dstBuf[O2_SPAN_CHUNK];
   O2argb8u srcBuf[O2_SPAN_CHUNK];
   uint8_t  maskBuf[O2_SPAN_CHUNK];

   while(length>0){
    int spanLen=(length>O2_SPAN_CHUNK)?O2_SPAN_CHUNK:length;
    O2argb8u *direct=surface->_read_argb8u(surface,x,y,dstBuf,spanLen);
    O2argb8u *dst=(direct!=NULL)?direct:dstBuf;
    O2argb8u *src=srcBuf;
    int rem=spanLen;
    int curX=x;

    while(rem>0){
     int chunk=O2PaintReadSpan_argb8u_PRE(paint,curX,y,src,rem);
     if(chunk<0){
      chunk=-chunk;
     } else if(clipMask!=nil){
      O2ClipMaskReadSpan_a8u(clipMask,curX,y,maskBuf,chunk);
      for(int mi=0;mi<chunk;mi++){
       if(maskBuf[mi]>0)
        O2argb8u_copy_by_coverage(src+mi,dst+mi,(unsigned)((coverage*(int)maskBuf[mi]+127)/255),1);
      }
      if(direct==NULL)
       O2SurfaceWriteSpan_argb8u_PRE(surface,curX,y,dst,chunk);
     } else {
      O2argb8u_copy_by_coverage(src,dst,(unsigned)coverage,chunk);
      if(direct==NULL)
       O2SurfaceWriteSpan_argb8u_PRE(surface,curX,y,dst,chunk);
     }
     rem-=chunk;
     curX+=chunk;
     src+=chunk;
     dst+=chunk;
    }

    x+=spanLen;
    length-=spanLen;
   }
}

ONYX2D_STATIC void O2RasterizeWriteCoverageSpan8888(O2Surface *surface,O2Surface *maskObj,O2Paint *paint,int x, int y,int coverage,int length,O2BlendSpan_argb8u blendFunction) {
   O2ClipMask *clipMask=(O2ClipMask *)maskObj;
   O2argb8u dstBuf[O2_SPAN_CHUNK];
   O2argb8u srcBuf[O2_SPAN_CHUNK];
   uint8_t  maskBuf[O2_SPAN_CHUNK];

   while(length>0){
    int spanLen=(length>O2_SPAN_CHUNK)?O2_SPAN_CHUNK:length;
    O2argb8u *direct=surface->_read_argb8u(surface,x,y,dstBuf,spanLen);
    O2argb8u *dst=(direct!=NULL)?direct:dstBuf;
    O2argb8u *src=srcBuf;
    int rem=spanLen;
    int curX=x;

    while(rem>0){
     int chunk=O2PaintReadSpan_argb8u_PRE(paint,curX,y,src,rem);
     if(chunk<0){
      chunk=-chunk;
     } else {
      blendFunction(src,dst,chunk);
      if(clipMask==nil){
       O2ApplyCoverageToSpan_largb8u_PRE(dst,coverage,src,chunk);
      } else {
       O2ClipMaskReadSpan_a8u(clipMask,curX,y,maskBuf,chunk);
       O2ApplyCoverageAndMaskToSpan_largb8u_PRE(dst,coverage,maskBuf,src,chunk);
      }
      if(direct==NULL)
       O2SurfaceWriteSpan_argb8u_PRE(surface,curX,y,dst,chunk);
     }
     rem-=chunk;
     curX+=chunk;
     src+=chunk;
     dst+=chunk;
    }

    x+=spanLen;
    length-=spanLen;
   }
}

ONYX2D_STATIC void O2RasterizeWriteCoverageSpanffff(O2Surface *surface,O2Surface *maskObj,O2Paint *paint,int x, int y,int coverage,int length,O2BlendSpan_argb32f blendFunction) {
   O2ClipMask *clipMask=(O2ClipMask *)maskObj;
   O2argb32f dstBuf[O2_SPAN_CHUNK];
   O2argb32f srcBuf[O2_SPAN_CHUNK];
   O2Float   maskBuf[O2_SPAN_CHUNK];

   while(length>0){
    int spanLen=(length>O2_SPAN_CHUNK)?O2_SPAN_CHUNK:length;
    O2argb32f *direct=O2Image_read_argb32f(surface,x,y,dstBuf,spanLen);
    O2argb32f *dst=(direct!=NULL)?direct:dstBuf;
    O2argb32f *src=srcBuf;
    int rem=spanLen;
    int curX=x;

    while(rem>0){
     int chunk=O2PaintReadSpan_largb32f_PRE(paint,curX,y,src,rem);
     if(chunk<0){
      chunk=-chunk;
     } else {
      blendFunction(src,dst,chunk);
      if(clipMask==nil){
       O2ApplyCoverageToSpan_largb32f_PRE(dst,coverage,src,chunk);
      } else {
       O2ClipMaskReadSpan_af(clipMask,curX,y,maskBuf,chunk);
       O2ApplyCoverageAndMaskToSpan_largb32f_PRE(dst,coverage,maskBuf,src,chunk);
      }
      if(direct==NULL)
       O2SurfaceWriteSpan_largb32f_PRE(surface,curX,y,dst,chunk);
     }
     rem-=chunk;
     curX+=chunk;
     src+=chunk;
     dst+=chunk;
    }

    x+=spanLen;
    length-=spanLen;
   }
}

void O2DContextClipAndFillEdges(O2Context_builtin *self,int fillRuleMask){
   (void)self; (void)fillRuleMask;
}

void O2ContextSetupPaintAndBlendMode(O2Context_builtin *self,O2PaintRef paint,O2BlendMode blendMode) {
   RI_ASSERT(blendMode >= kO2BlendModeNormal && blendMode <= kO2BlendModePlusLighter);
   
   self->_blend_argb8u_PRE=NULL;
   self->_writeCoverage_argb8u_PRE=NULL;
   
   O2ContextSetPaint(self,paint);

   O2Float globalAlpha=O2GStateAlpha(O2ContextCurrentGState(self));

   if(O2PaintIsOpaque(self->_paint) && (blendMode==kO2BlendModeNormal) && globalAlpha>=1.0f)
    blendMode=kO2BlendModeCopy;
   
   switch(blendMode){
    case kO2BlendModeNormal:
     self->_blend_argb8u_PRE=O2BlendSpanNormal_8888;
     self->_blend_argb32f_PRE=O2BlendSpanNormal_ffff;
     self->_writeCoverage_argb8u_PRE=O2RasterizeWriteCoverageSpan8888_Normal;
     break;
    case kO2BlendModeMultiply:
     self->_blend_argb32f_PRE=O2BlendSpanMultiply_ffff;
     break;
    case kO2BlendModeScreen:
     self->_blend_argb32f_PRE=O2BlendSpanScreen_ffff;
     break;
    case kO2BlendModeOverlay:
     self->_blend_argb32f_PRE=O2BlendSpanOverlay_ffff;
     break;
    case kO2BlendModeDarken:
     self->_blend_argb32f_PRE=O2BlendSpanDarken_ffff;
     break;
    case kO2BlendModeLighten:
     self->_blend_argb32f_PRE=O2BlendSpanLighten_ffff;
     break;
    case kO2BlendModeColorDodge:
     self->_blend_argb32f_PRE=O2BlendSpanColorDodge_ffff;
     break;
    case kO2BlendModeColorBurn:
     self->_blend_argb32f_PRE=O2BlendSpanColorBurn_ffff;
     break;
    case kO2BlendModeHardLight:
     self->_blend_argb32f_PRE=O2BlendSpanHardLight_ffff;
     break;
    case kO2BlendModeSoftLight:
     self->_blend_argb32f_PRE=O2BlendSpanSoftLight_ffff;
     break;
    case kO2BlendModeDifference:
     self->_blend_argb32f_PRE=O2BlendSpanDifference_ffff;
     break;
    case kO2BlendModeExclusion:
     self->_blend_argb32f_PRE=O2BlendSpanExclusion_ffff;
     break;
    case kO2BlendModeHue:
     self->_blend_argb32f_PRE=O2BlendSpanHue_ffff;
     break;
    case kO2BlendModeSaturation:
     self->_blend_argb32f_PRE=O2BlendSpanSaturation_ffff;
     break;
    case kO2BlendModeColor:
     self->_blend_argb32f_PRE=O2BlendSpanColor_ffff;
     break;
    case kO2BlendModeLuminosity:
     self->_blend_argb32f_PRE=O2BlendSpanLuminosity_ffff;
     break;
    case kO2BlendModeClear:
     self->_blend_argb8u_PRE=O2BlendSpanClear_8888;
     self->_blend_argb32f_PRE=O2BlendSpanClear_ffff;
     break;
    case kO2BlendModeCopy:
     self->_blend_argb8u_PRE=O2BlendSpanCopy_8888;
     self->_blend_argb32f_PRE=O2BlendSpanCopy_ffff;
     self->_writeCoverage_argb8u_PRE=O2RasterizeWriteCoverageSpan8888_Copy;
     break;
    case kO2BlendModeSourceIn:
     self->_blend_argb8u_PRE=O2BlendSpanSourceIn_8888;
     self->_blend_argb32f_PRE=O2BlendSpanSourceIn_ffff;
     break;
    case kO2BlendModeSourceOut:
     self->_blend_argb32f_PRE=O2BlendSpanSourceOut_ffff;
     break;
    case kO2BlendModeSourceAtop:
     self->_blend_argb32f_PRE=O2BlendSpanSourceAtop_ffff;
     break;
    case kO2BlendModeDestinationOver:
     self->_blend_argb32f_PRE=O2BlendSpanDestinationOver_ffff;
     break;
    case kO2BlendModeDestinationIn:
     self->_blend_argb32f_PRE=O2BlendSpanDestinationIn_ffff;
     break;
    case kO2BlendModeDestinationOut:
     self->_blend_argb32f_PRE=O2BlendSpanDestinationOut_ffff;
     break;
    case kO2BlendModeDestinationAtop:
     self->_blend_argb32f_PRE=O2BlendSpanDestinationAtop_ffff;
     break;
    case kO2BlendModeXOR:
     self->_blend_argb8u_PRE=O2BlendSpanXOR_8888;
     self->_blend_argb32f_PRE=O2BlendSpanXOR_ffff;
     break;
    case kO2BlendModePlusDarker:
     self->_blend_argb32f_PRE=O2BlendSpanPlusDarker_ffff;
     break;
    case kO2BlendModePlusLighter:
     self->_blend_argb8u_PRE=O2BlendSpanPlusLighter_8888;
     self->_blend_argb32f_PRE=O2BlendSpanPlusLighter_ffff;
     break;
   }

   if(globalAlpha<1.0f){
    O2Paint *alphaPaint=[[O2Paint_alpha alloc] initWithPaint:self->_paint alpha:globalAlpha];
    O2ContextSetPaint(self,alphaPaint);
    [alphaPaint release];
   }

   BOOL highPrecision = O2ImageGetBitsPerComponent(self->_surface) > 8;

   if(!highPrecision && self->_writeCoverage_argb8u_PRE!=NULL){
    self->_blendFunction=NULL;
    self->_writeCoverageFunction=self->_writeCoverage_argb8u_PRE;
   }
   else if(self->_blend_argb32f_PRE!=NULL){
    self->_blendFunction=self->_blend_argb32f_PRE;
    self->_writeCoverageFunction=O2RasterizeWriteCoverageSpanffff;
   }
   else {
    if(self->_blend_argb8u_PRE!=NULL){
     self->_blendFunction=self->_blend_argb8u_PRE;
     self->_writeCoverageFunction=O2RasterizeWriteCoverageSpan8888;
    }
   }
}

void O2ContextSetPaint(O2Context_builtin *self,O2PaintRef paint) {
   paint=O2PaintRetain(paint);
   O2PaintRelease(self->_paint);
   self->_paint=paint;
}

@end
