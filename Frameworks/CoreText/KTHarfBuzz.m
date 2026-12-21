/* SPDX-License-Identifier: MPL-2.0 */
#import "KTHarfBuzz.h"
#import <Onyx2D/O2Font.h>
@class O2Font_freetype;
extern uint64_t O2FontFreeTypeUniqueID(O2Font_freetype *font);
extern uint32_t O2FontFreeTypeVariationHash(O2Font_freetype *font);
#include <harfbuzz/hb.h>
#include <harfbuzz/hb-ot.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* ---- Thread-safe hb_face_t / hb_font_t cache ---- */

#define KTHB_CACHE_SLOTS 64

typedef struct {
    uint64_t fontID;
    uint32_t varHash;
    uint64_t lruTick;
    hb_face_t *face;
    hb_font_t *font;
} KTHBCacheEntry;

static pthread_mutex_t sKTHBCacheLock = PTHREAD_MUTEX_INITIALIZER;
static KTHBCacheEntry sKTHBCache[KTHB_CACHE_SLOTS];
static uint64_t sKTHBLRUTick = 1;

static void _KTHBReleaseCFData(void *userData) {
    if (userData)
        CFRelease((CFDataRef)userData);
}

static void _KTHBReleaseCGFont(void *userData) {
    if (userData)
        CGFontRelease((CGFontRef)userData);
}

static hb_blob_t *_KTHBReferenceTable(hb_face_t *face, hb_tag_t tag, void *userData) {
    (void)face;
    CGFontRef cgFont = (CGFontRef)userData;
    if (cgFont == NULL)
        return hb_blob_get_empty();
    CFDataRef data = CGFontCopyTableForTag(cgFont, (uint32_t)tag);
    if (data == NULL)
        return hb_blob_get_empty();
    CFIndex len = CFDataGetLength(data);
    if (len <= 0) {
        CFRelease(data);
        return hb_blob_get_empty();
    }
    return hb_blob_create((const char *)CFDataGetBytePtr(data), (unsigned int)len,
                          HB_MEMORY_MODE_READONLY, (void *)data, _KTHBReleaseCFData);
}

static uint32_t _KTHBVariationHashForKTFont(KTFont *ktFont, CGFontRef cgFont) {
    uint32_t h = 2166136261u;
    if (cgFont != NULL) {
        uint32_t o2h = O2FontFreeTypeVariationHash((O2Font_freetype *)cgFont);
        h ^= o2h;
        h *= 16777619u;
    }
    NSDictionary *var = ktFont ? [ktFont variation] : nil;
    if ([var isKindOfClass:[NSDictionary class]] && [var count] > 0) {
        for (id key in var) {
            uint32_t tag = 0;
            if ([key isKindOfClass:[NSNumber class]]) {
                tag = [key unsignedIntValue];
            } else if ([key isKindOfClass:[NSString class]] && [(NSString *)key length] == 4) {
                const char *s = [(NSString *)key UTF8String];
                if (s)
                    tag = HB_TAG(s[0], s[1], s[2], s[3]);
            }
            id val = [var objectForKey:key];
            if (tag != 0 && [val isKindOfClass:[NSNumber class]]) {
                float fv = (float)[val doubleValue];
                uint32_t bits = 0;
                memcpy(&bits, &fv, sizeof(bits));
                h ^= tag;
                h *= 16777619u;
                h ^= bits;
                h *= 16777619u;
            }
        }
    }
    return h;
}

static unsigned _KTHBExtractVariations(KTFont *ktFont, hb_variation_t *outVars, unsigned maxVars) {
    NSDictionary *var = ktFont ? [ktFont variation] : nil;
    if (![var isKindOfClass:[NSDictionary class]] || [var count] == 0)
        return 0;
    unsigned n = 0;
    for (id key in var) {
        if (n >= maxVars)
            break;
        hb_tag_t tag = HB_TAG_NONE;
        if ([key isKindOfClass:[NSNumber class]]) {
            tag = (hb_tag_t)[key unsignedIntValue];
        } else if ([key isKindOfClass:[NSString class]]) {
            NSString *ks = (NSString *)key;
            if ([ks length] == 4) {
                const char *s = [ks UTF8String];
                if (s)
                    tag = HB_TAG(s[0], s[1], s[2], s[3]);
            } else if ([ks caseInsensitiveCompare:@"Weight"] == NSOrderedSame) {
                tag = HB_TAG('w', 'g', 'h', 't');
            } else if ([ks caseInsensitiveCompare:@"Optical size"] == NSOrderedSame ||
                       [ks caseInsensitiveCompare:@"Optical Size"] == NSOrderedSame) {
                tag = HB_TAG('o', 'p', 's', 'z');
            } else if ([ks caseInsensitiveCompare:@"Width"] == NSOrderedSame) {
                tag = HB_TAG('w', 'd', 't', 'h');
            } else if ([ks caseInsensitiveCompare:@"Slant"] == NSOrderedSame) {
                tag = HB_TAG('s', 'l', 'n', 't');
            } else if ([ks caseInsensitiveCompare:@"Italic"] == NSOrderedSame) {
                tag = HB_TAG('i', 't', 'a', 'l');
            }
        }
        id val = [var objectForKey:key];
        if (tag != HB_TAG_NONE && [val isKindOfClass:[NSNumber class]]) {
            outVars[n].tag = tag;
            outVars[n].value = (float)[val doubleValue];
            n++;
        }
    }
    return n;
}

static hb_font_t *_KTHBCopyHBFont(KTFont *ktFont, CGFontRef cgFont) {
    if (cgFont == NULL && ktFont != nil)
        cgFont = [ktFont cgFont];
    if (cgFont == NULL)
        return NULL;

    uint64_t fontID = O2FontFreeTypeUniqueID((O2Font_freetype *)cgFont);
    if (fontID == 0)
        fontID = (uint64_t)(uintptr_t)cgFont;
    uint32_t varHash = _KTHBVariationHashForKTFont(ktFont, cgFont);

    pthread_mutex_lock(&sKTHBCacheLock);
    for (int i = 0; i < KTHB_CACHE_SLOTS; i++) {
        if (sKTHBCache[i].font != NULL && sKTHBCache[i].fontID == fontID &&
            sKTHBCache[i].varHash == varHash) {
            sKTHBCache[i].lruTick = ++sKTHBLRUTick;
            hb_font_t *ret = hb_font_reference(sKTHBCache[i].font);
            pthread_mutex_unlock(&sKTHBCacheLock);
            return ret;
        }
    }
    pthread_mutex_unlock(&sKTHBCacheLock);

    hb_face_t *face = hb_face_create_for_tables(_KTHBReferenceTable, (void *)CGFontRetain(cgFont),
                                                _KTHBReleaseCGFont);
    if (face == NULL)
        return NULL;
    int upem = CGFontGetUnitsPerEm(cgFont);
    if (upem <= 0)
        upem = (int)hb_face_get_upem(face);
    if (upem <= 0)
        upem = 1000;
    hb_face_set_upem(face, (unsigned int)upem);

    hb_font_t *hbFont = hb_font_create(face);
    hb_ot_font_set_funcs(hbFont);
    hb_font_set_scale(hbFont, upem, upem);
    hb_font_set_ppem(hbFont, 0, 0);

    hb_variation_t vars[16];
    unsigned nVars = _KTHBExtractVariations(ktFont, vars, 16);
    if (nVars > 0) {
        hb_font_set_variations(hbFont, vars, nVars);
    }

    pthread_mutex_lock(&sKTHBCacheLock);
    int slot = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < KTHB_CACHE_SLOTS; i++) {
        if (sKTHBCache[i].font == NULL) {
            slot = i;
            break;
        }
        if (sKTHBCache[i].lruTick < oldest) {
            oldest = sKTHBCache[i].lruTick;
            slot = i;
        }
    }
    if (slot >= 0) {
        if (sKTHBCache[slot].font)
            hb_font_destroy(sKTHBCache[slot].font);
        if (sKTHBCache[slot].face)
            hb_face_destroy(sKTHBCache[slot].face);
        sKTHBCache[slot].fontID = fontID;
        sKTHBCache[slot].varHash = varHash;
        sKTHBCache[slot].lruTick = ++sKTHBLRUTick;
        sKTHBCache[slot].face = hb_face_reference(face);
        sKTHBCache[slot].font = hb_font_reference(hbFont);
    }
    pthread_mutex_unlock(&sKTHBCacheLock);

    hb_face_destroy(face);
    return hbFont;
}

/* ---- Shaping ---- */

void KTHarfBuzzFreeShapedRun(KTHBShapedRun *run) {
    if (!run)
        return;
    free(run->glyphs);
    free(run->clusters);
    free(run->advances);
    free(run->offsets);
    free(run->attached);
    memset(run, 0, sizeof(*run));
}

static hb_script_t _KTHBScriptFromICU(UScriptCode icuScript) {
    if (icuScript == USCRIPT_INVALID_CODE || icuScript == USCRIPT_UNKNOWN)
        return HB_SCRIPT_UNKNOWN;
    if (icuScript == USCRIPT_COMMON)
        return HB_SCRIPT_COMMON;
    if (icuScript == USCRIPT_INHERITED)
        return HB_SCRIPT_INHERITED;
    const char *shortName = uscript_getShortName(icuScript);
    if (shortName && shortName[0]) {
        return hb_script_from_string(shortName, -1);
    }
    return HB_SCRIPT_COMMON;
}

BOOL KTHarfBuzzShapeRun(KTFont *font, const unichar *fullUTF16, NSUInteger fullLen,
                        NSUInteger runStart, NSUInteger runLen, BOOL isRTL, UScriptCode icuScript,
                        int ligatureLevel, BOOL kernEnabled, double extraTrackingPts,
                        KTHBShapedRun *out) {
    if (!out)
        return NO;
    memset(out, 0, sizeof(*out));
    if (font == nil || fullUTF16 == NULL || runLen == 0 || runStart + runLen > fullLen)
        return NO;

    CGFontRef cgFont = [font cgFont];
    hb_font_t *hbFont = _KTHBCopyHBFont(font, cgFont);
    if (hbFont == NULL)
        return NO;

    hb_face_t *face = hb_font_get_face(hbFont);
    double upem = (double)CGFontGetUnitsPerEm(cgFont);
    if (upem <= 0.0)
        upem = (double)hb_face_get_upem(face);
    if (upem <= 0.0)
        upem = 1000.0;
    double scale = (double)[font pointSize] / upem;

    hb_buffer_t *buf = hb_buffer_create();
    hb_buffer_set_cluster_level(buf, HB_BUFFER_CLUSTER_LEVEL_MONOTONE_CHARACTERS);
    hb_buffer_add_utf16(buf, (const uint16_t *)fullUTF16, (int)fullLen, (unsigned int)runStart,
                        (int)runLen);
    hb_buffer_set_direction(buf, isRTL ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);

    hb_script_t hbScript = _KTHBScriptFromICU(icuScript);
    if (hbScript != HB_SCRIPT_UNKNOWN && hbScript != HB_SCRIPT_COMMON &&
        hbScript != HB_SCRIPT_INHERITED) {
        hb_buffer_set_script(buf, hbScript);
    }
    hb_buffer_guess_segment_properties(buf);
    /* Restore explicit direction in case guess_segment_properties altered it. */
    hb_buffer_set_direction(buf, isRTL ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);

    hb_feature_t features[6];
    unsigned int nFeatures = 0;
    if (ligatureLevel == 0) {
        features[nFeatures++] = (hb_feature_t){HB_TAG('l', 'i', 'g', 'a'), 0, 0, (unsigned int)-1};
        features[nFeatures++] = (hb_feature_t){HB_TAG('c', 'l', 'i', 'g'), 0, 0, (unsigned int)-1};
    } else if (ligatureLevel >= 2) {
        features[nFeatures++] = (hb_feature_t){HB_TAG('d', 'l', 'i', 'g'), 1, 0, (unsigned int)-1};
    }
    if (!kernEnabled) {
        features[nFeatures++] = (hb_feature_t){HB_TAG('k', 'e', 'r', 'n'), 0, 0, (unsigned int)-1};
    }

    hb_shape(hbFont, buf, features, nFeatures);

    unsigned int glyphCount = 0;
    hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(buf, &glyphCount);
    hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(buf, &glyphCount);

    if (glyphCount > 0) {
        out->glyphs = (CGGlyph *)malloc(glyphCount * sizeof(CGGlyph));
        out->clusters = (unsigned *)malloc(glyphCount * sizeof(unsigned));
        out->advances = (CGSize *)calloc(glyphCount, sizeof(CGSize));
        out->offsets = (CGPoint *)calloc(glyphCount, sizeof(CGPoint));
        out->attached = (unsigned char *)calloc(glyphCount, 1);
        if (!out->glyphs || !out->clusters || !out->advances || !out->offsets || !out->attached) {
            KTHarfBuzzFreeShapedRun(out);
            hb_buffer_destroy(buf);
            hb_font_destroy(hbFont);
            return NO;
        }
        out->count = glyphCount;

        for (unsigned int i = 0; i < glyphCount; i++) {
            /* HarfBuzz outputs RTL runs in visual L->R order; store logical
               order here so CTLine's RTL reversal produces visual order once. */
            unsigned int src = isRTL ? (glyphCount - 1 - i) : i;
            CGGlyph gid = (CGGlyph)(infos[src].codepoint & 0xFFFFu);
            unsigned int cl = infos[src].cluster;
            if (cl < runStart)
                cl = (unsigned int)runStart;
            if (cl >= runStart + runLen)
                cl = (unsigned int)(runStart + runLen - 1);

            out->glyphs[i] = gid;
            out->clusters[i] = cl;

            double advX = (double)pos[src].x_advance * scale;
            double advY = (double)pos[src].y_advance * scale;
            double offX = (double)pos[src].x_offset * scale;
            double offY = (double)pos[src].y_offset * scale;

            /* Apply tracking (explicit kCTKernAttributeName or UI font tracking)
               to spacing glyphs (skip zero-advance combining marks). */
            if (extraTrackingPts != 0.0) {
                hb_ot_layout_glyph_class_t gcls = hb_ot_layout_get_glyph_class(face, gid);
                if (gcls != HB_OT_LAYOUT_GLYPH_CLASS_MARK && advX > 0.0) {
                    advX += extraTrackingPts;
                }
            }

            out->advances[i] = CGSizeMake((CGFloat)advX, (CGFloat)advY);
            out->offsets[i] = CGPointMake((CGFloat)offX, (CGFloat)offY);
            if (pos[src].x_offset != 0 || pos[src].y_offset != 0) {
                out->attached[i] = 1;
            }
        }
    }

    hb_buffer_destroy(buf);
    hb_font_destroy(hbFont);
    return YES;
}

int KTHarfBuzzGlyphIsMark(CGFontRef cgFont, CGGlyph glyph) {
    if (cgFont == NULL || glyph == 0)
        return 0;
    hb_font_t *hbFont = _KTHBCopyHBFont(nil, cgFont);
    if (hbFont == NULL)
        return 0;
    hb_face_t *face = hb_font_get_face(hbFont);
    int isMark =
        (hb_ot_layout_get_glyph_class(face, (hb_codepoint_t)glyph) == HB_OT_LAYOUT_GLYPH_CLASS_MARK)
            ? 1
            : 0;
    hb_font_destroy(hbFont);
    return isMark;
}

/* ---- COLRv1 / COLRv0 Color Glyph Paint Engine ---- */

BOOL KTHarfBuzzFontHasColor(KTFont *font) {
    if (font == nil)
        return NO;
    hb_font_t *hbFont = _KTHBCopyHBFont(font, [font cgFont]);
    if (hbFont == NULL)
        return NO;
    hb_face_t *face = hb_font_get_face(hbFont);
    BOOL hasColor = (hb_ot_color_has_paint(face) || hb_ot_color_has_layers(face)) ? YES : NO;
    hb_font_destroy(hbFont);
    return hasColor;
}

BOOL KTHarfBuzzGlyphHasColorPaint(KTFont *font, CGGlyph glyph) {
    if (font == nil || glyph == 0)
        return NO;
    hb_font_t *hbFont = _KTHBCopyHBFont(font, [font cgFont]);
    if (hbFont == NULL)
        return NO;
    hb_face_t *face = hb_font_get_face(hbFont);
    BOOL hasPaint = NO;
    if (hb_ot_color_has_paint(face) && hb_ot_color_glyph_has_paint(face, (hb_codepoint_t)glyph)) {
        hasPaint = YES;
    } else if (hb_ot_color_has_layers(face)) {
        unsigned int n = hb_ot_color_glyph_get_layers(face, (hb_codepoint_t)glyph, 0, NULL, NULL);
        if (n > 0)
            hasPaint = YES;
    }
    hb_font_destroy(hbFont);
    return hasPaint;
}

/* Draw funcs: HarfBuzz glyph outline -> CGMutablePathRef */
static void _KTHBDrawMoveTo(hb_draw_funcs_t *dfuncs, void *drawData, hb_draw_state_t *st,
                            float to_x, float to_y, void *userData) {
    (void)dfuncs;
    (void)st;
    (void)userData;
    CGPathMoveToPoint((CGMutablePathRef)drawData, NULL, (CGFloat)to_x, (CGFloat)to_y);
}

static void _KTHBDrawLineTo(hb_draw_funcs_t *dfuncs, void *drawData, hb_draw_state_t *st,
                            float to_x, float to_y, void *userData) {
    (void)dfuncs;
    (void)st;
    (void)userData;
    CGPathAddLineToPoint((CGMutablePathRef)drawData, NULL, (CGFloat)to_x, (CGFloat)to_y);
}

static void _KTHBDrawQuadTo(hb_draw_funcs_t *dfuncs, void *drawData, hb_draw_state_t *st, float cx,
                            float cy, float to_x, float to_y, void *userData) {
    (void)dfuncs;
    (void)st;
    (void)userData;
    CGPathAddQuadCurveToPoint((CGMutablePathRef)drawData, NULL, (CGFloat)cx, (CGFloat)cy,
                              (CGFloat)to_x, (CGFloat)to_y);
}

static void _KTHBDrawCubicTo(hb_draw_funcs_t *dfuncs, void *drawData, hb_draw_state_t *st,
                             float c1x, float c1y, float c2x, float c2y, float to_x, float to_y,
                             void *userData) {
    (void)dfuncs;
    (void)st;
    (void)userData;
    CGPathAddCurveToPoint((CGMutablePathRef)drawData, NULL, (CGFloat)c1x, (CGFloat)c1y,
                          (CGFloat)c2x, (CGFloat)c2y, (CGFloat)to_x, (CGFloat)to_y);
}

static void _KTHBDrawClosePath(hb_draw_funcs_t *dfuncs, void *drawData, hb_draw_state_t *st,
                               void *userData) {
    (void)dfuncs;
    (void)st;
    (void)userData;
    CGPathCloseSubpath((CGMutablePathRef)drawData);
}

static hb_draw_funcs_t *_KTHBGetDrawFuncs(void) {
    static hb_draw_funcs_t *sDrawFuncs = NULL;
    static pthread_mutex_t sDrawLock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&sDrawLock);
    if (sDrawFuncs == NULL) {
        sDrawFuncs = hb_draw_funcs_create();
        hb_draw_funcs_set_move_to_func(sDrawFuncs, _KTHBDrawMoveTo, NULL, NULL);
        hb_draw_funcs_set_line_to_func(sDrawFuncs, _KTHBDrawLineTo, NULL, NULL);
        hb_draw_funcs_set_quadratic_to_func(sDrawFuncs, _KTHBDrawQuadTo, NULL, NULL);
        hb_draw_funcs_set_cubic_to_func(sDrawFuncs, _KTHBDrawCubicTo, NULL, NULL);
        hb_draw_funcs_set_close_path_func(sDrawFuncs, _KTHBDrawClosePath, NULL, NULL);
        hb_draw_funcs_make_immutable(sDrawFuncs);
    }
    pthread_mutex_unlock(&sDrawLock);
    return sDrawFuncs;
}

typedef struct {
    CGContextRef ctx;
    hb_font_t *hbFont;
    CGColorSpaceRef rgbSpace;
    CGFloat fgR, fgG, fgB, fgA;
    CGFloat upem;
} KTHBPaintState;

static void _KTHBColorToRGBA(hb_color_t color, hb_bool_t isForeground, const KTHBPaintState *st,
                             CGFloat *r, CGFloat *g, CGFloat *b, CGFloat *a) {
    if (isForeground) {
        *r = st->fgR;
        *g = st->fgG;
        *b = st->fgB;
        *a = st->fgA * ((CGFloat)hb_color_get_alpha(color) / 255.0);
    } else {
        *r = (CGFloat)hb_color_get_red(color) / 255.0;
        *g = (CGFloat)hb_color_get_green(color) / 255.0;
        *b = (CGFloat)hb_color_get_blue(color) / 255.0;
        *a = (CGFloat)hb_color_get_alpha(color) / 255.0;
    }
}

static CGBlendMode _KTHBMapCompositeMode(hb_paint_composite_mode_t mode) {
    switch (mode) {
    case HB_PAINT_COMPOSITE_MODE_CLEAR:
        return kCGBlendModeClear;
    case HB_PAINT_COMPOSITE_MODE_SRC:
        return kCGBlendModeCopy;
    case HB_PAINT_COMPOSITE_MODE_DEST:
        return kCGBlendModeDestinationOver;
    case HB_PAINT_COMPOSITE_MODE_SRC_OVER:
        return kCGBlendModeNormal;
    case HB_PAINT_COMPOSITE_MODE_DEST_OVER:
        return kCGBlendModeDestinationOver;
    case HB_PAINT_COMPOSITE_MODE_SRC_IN:
        return kCGBlendModeSourceIn;
    case HB_PAINT_COMPOSITE_MODE_DEST_IN:
        return kCGBlendModeDestinationIn;
    case HB_PAINT_COMPOSITE_MODE_SRC_OUT:
        return kCGBlendModeSourceOut;
    case HB_PAINT_COMPOSITE_MODE_DEST_OUT:
        return kCGBlendModeDestinationOut;
    case HB_PAINT_COMPOSITE_MODE_SRC_ATOP:
        return kCGBlendModeSourceAtop;
    case HB_PAINT_COMPOSITE_MODE_DEST_ATOP:
        return kCGBlendModeDestinationAtop;
    case HB_PAINT_COMPOSITE_MODE_XOR:
        return kCGBlendModeXOR;
    case HB_PAINT_COMPOSITE_MODE_PLUS:
        return kCGBlendModePlusLighter;
    case HB_PAINT_COMPOSITE_MODE_SCREEN:
        return kCGBlendModeScreen;
    case HB_PAINT_COMPOSITE_MODE_OVERLAY:
        return kCGBlendModeOverlay;
    case HB_PAINT_COMPOSITE_MODE_DARKEN:
        return kCGBlendModeDarken;
    case HB_PAINT_COMPOSITE_MODE_LIGHTEN:
        return kCGBlendModeLighten;
    case HB_PAINT_COMPOSITE_MODE_COLOR_DODGE:
        return kCGBlendModeColorDodge;
    case HB_PAINT_COMPOSITE_MODE_COLOR_BURN:
        return kCGBlendModeColorBurn;
    case HB_PAINT_COMPOSITE_MODE_HARD_LIGHT:
        return kCGBlendModeHardLight;
    case HB_PAINT_COMPOSITE_MODE_SOFT_LIGHT:
        return kCGBlendModeSoftLight;
    case HB_PAINT_COMPOSITE_MODE_DIFFERENCE:
        return kCGBlendModeDifference;
    case HB_PAINT_COMPOSITE_MODE_EXCLUSION:
        return kCGBlendModeExclusion;
    case HB_PAINT_COMPOSITE_MODE_MULTIPLY:
        return kCGBlendModeMultiply;
    case HB_PAINT_COMPOSITE_MODE_HSL_HUE:
        return kCGBlendModeHue;
    case HB_PAINT_COMPOSITE_MODE_HSL_SATURATION:
        return kCGBlendModeSaturation;
    case HB_PAINT_COMPOSITE_MODE_HSL_COLOR:
        return kCGBlendModeColor;
    case HB_PAINT_COMPOSITE_MODE_HSL_LUMINOSITY:
        return kCGBlendModeLuminosity;
    default:
        return kCGBlendModeNormal;
    }
}

static void _KTHBPushTransform(hb_paint_funcs_t *pfuncs, void *paintData, float xx, float yx,
                               float xy, float yy, float dx, float dy, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    CGContextSaveGState(st->ctx);
    CGContextConcatCTM(st->ctx, CGAffineTransformMake(xx, yx, xy, yy, dx, dy));
}

static void _KTHBPopTransform(hb_paint_funcs_t *pfuncs, void *paintData, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    CGContextRestoreGState(st->ctx);
}

static void _KTHBPushClipGlyph(hb_paint_funcs_t *pfuncs, void *paintData, hb_codepoint_t glyph,
                               hb_font_t *font, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    CGContextSaveGState(st->ctx);
    CGMutablePathRef path = CGPathCreateMutable();
    if (path != NULL) {
        hb_font_draw_glyph(font ? font : st->hbFont, glyph, _KTHBGetDrawFuncs(), path);
        CGContextBeginPath(st->ctx);
        CGContextAddPath(st->ctx, path);
        CGContextClip(st->ctx);
        CGPathRelease(path);
    }
}

static void _KTHBPushClipRect(hb_paint_funcs_t *pfuncs, void *paintData, float xmin, float ymin,
                              float xmax, float ymax, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    CGContextSaveGState(st->ctx);
    CGContextClipToRect(st->ctx, CGRectMake(xmin, ymin, xmax - xmin, ymax - ymin));
}

static void _KTHBPopClip(hb_paint_funcs_t *pfuncs, void *paintData, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    CGContextRestoreGState(st->ctx);
}

static void _KTHBPaintColor(hb_paint_funcs_t *pfuncs, void *paintData, hb_bool_t isForeground,
                            hb_color_t color, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    CGFloat r, g, b, a;
    _KTHBColorToRGBA(color, isForeground, st, &r, &g, &b, &a);
    CGContextSetRGBFillColor(st->ctx, r, g, b, a);
    CGFloat span = st->upem * 4.0;
    CGContextFillRect(st->ctx, CGRectMake(-span, -span, span * 2.0, span * 2.0));
}

static int _KTHBCompareStops(const void *a, const void *b) {
    float oa = ((const hb_color_stop_t *)a)->offset;
    float ob = ((const hb_color_stop_t *)b)->offset;
    return (oa < ob) ? -1 : (oa > ob ? 1 : 0);
}

static CGGradientRef _KTHBCreateGradientFromColorLine(hb_color_line_t *colorLine,
                                                      const KTHBPaintState *st, float *minOffOut,
                                                      float *maxOffOut) {
    unsigned int total = hb_color_line_get_color_stops(colorLine, 0, NULL, NULL);
    if (total == 0)
        return NULL;
    hb_color_stop_t *stops = (hb_color_stop_t *)malloc(total * sizeof(hb_color_stop_t));
    if (!stops)
        return NULL;
    unsigned int count = total;
    hb_color_line_get_color_stops(colorLine, 0, &count, stops);
    if (count == 0) {
        free(stops);
        return NULL;
    }
    qsort(stops, count, sizeof(hb_color_stop_t), _KTHBCompareStops);

    float minOff = stops[0].offset;
    float maxOff = stops[count - 1].offset;
    float span = maxOff - minOff;
    if (minOffOut)
        *minOffOut = minOff;
    if (maxOffOut)
        *maxOffOut = maxOff;

    CGFloat *comps = (CGFloat *)malloc(count * 4 * sizeof(CGFloat));
    CGFloat *locs = (CGFloat *)malloc(count * sizeof(CGFloat));
    CGGradientRef grad = NULL;
    if (comps && locs) {
        for (unsigned int i = 0; i < count; i++) {
            _KTHBColorToRGBA(stops[i].color, stops[i].is_foreground, st, &comps[i * 4 + 0],
                             &comps[i * 4 + 1], &comps[i * 4 + 2], &comps[i * 4 + 3]);
            locs[i] = (span > 1e-6f) ? (CGFloat)((stops[i].offset - minOff) / span)
                                     : (CGFloat)(i ? 1.0 : 0.0);
        }
        grad = CGGradientCreateWithColorComponents(st->rgbSpace, comps, locs, count);
    }
    free(comps);
    free(locs);
    free(stops);
    return grad;
}

static void _KTHBPaintLinearGradient(hb_paint_funcs_t *pfuncs, void *paintData,
                                     hb_color_line_t *colorLine, float x0, float y0, float x1,
                                     float y1, float x2, float y2, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    float minOff = 0.0f, maxOff = 1.0f;
    CGGradientRef grad = _KTHBCreateGradientFromColorLine(colorLine, st, &minOff, &maxOff);
    if (!grad)
        return;

    /* COLRv1 reduce_anchors: project (p1 - p0) perpendicular to (p2 - p0). */
    double ux = (double)(x2 - x0), uy = (double)(y2 - y0);
    double vx = (double)(x1 - x0), vy = (double)(y1 - y0);
    double nx = -uy, ny = ux;
    double nlen2 = nx * nx + ny * ny;
    double gx0 = x0, gy0 = y0, gx1 = x1, gy1 = y1;
    if (nlen2 > 1e-9) {
        double scale = (vx * nx + vy * ny) / nlen2;
        gx1 = x0 + scale * nx;
        gy1 = y0 + scale * ny;
    }
    double dx = gx1 - gx0, dy = gy1 - gy0;
    CGPoint p0 = CGPointMake(gx0 + minOff * dx, gy0 + minOff * dy);
    CGPoint p1 = CGPointMake(gx0 + maxOff * dx, gy0 + maxOff * dy);
    CGContextDrawLinearGradient(st->ctx, grad, p0, p1,
                                kCGGradientDrawsBeforeStartLocation |
                                    kCGGradientDrawsAfterEndLocation);
    CGGradientRelease(grad);
}

static void _KTHBPaintRadialGradient(hb_paint_funcs_t *pfuncs, void *paintData,
                                     hb_color_line_t *colorLine, float x0, float y0, float r0,
                                     float x1, float y1, float r1, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    float minOff = 0.0f, maxOff = 1.0f;
    CGGradientRef grad = _KTHBCreateGradientFromColorLine(colorLine, st, &minOff, &maxOff);
    if (!grad)
        return;

    double dx = (double)(x1 - x0), dy = (double)(y1 - y0), dr = (double)(r1 - r0);
    CGPoint p0 = CGPointMake(x0 + minOff * dx, y0 + minOff * dy);
    CGFloat sr0 = (CGFloat)(r0 + minOff * dr);
    CGPoint p1 = CGPointMake(x0 + maxOff * dx, y0 + maxOff * dy);
    CGFloat sr1 = (CGFloat)(r0 + maxOff * dr);
    if (sr0 < 0)
        sr0 = 0;
    if (sr1 < 0)
        sr1 = 0;
    CGContextDrawRadialGradient(st->ctx, grad, p0, sr0, p1, sr1,
                                kCGGradientDrawsBeforeStartLocation |
                                    kCGGradientDrawsAfterEndLocation);
    CGGradientRelease(grad);
}

static void _KTHBPaintSweepGradient(hb_paint_funcs_t *pfuncs, void *paintData,
                                    hb_color_line_t *colorLine, float cx, float cy,
                                    float startAngle, float endAngle, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    unsigned int total = hb_color_line_get_color_stops(colorLine, 0, NULL, NULL);
    if (total == 0)
        return;
    hb_color_stop_t *stops = (hb_color_stop_t *)malloc(total * sizeof(hb_color_stop_t));
    if (!stops)
        return;
    unsigned int count = total;
    hb_color_line_get_color_stops(colorLine, 0, &count, stops);
    if (count == 0) {
        free(stops);
        return;
    }
    qsort(stops, count, sizeof(hb_color_stop_t), _KTHBCompareStops);

    const int kSteps = 36;
    CGFloat radius = st->upem * 4.0;
    double a0 = (double)startAngle;
    double a1 = (double)endAngle;
    if (fabs(a1 - a0) < 1e-6)
        a1 = a0 + 2.0 * M_PI;

    for (int s = 0; s < kSteps; s++) {
        double t0 = (double)s / (double)kSteps;
        double t1 = (double)(s + 1) / (double)kSteps;
        double tm = 0.5 * (t0 + t1);
        double ang0 = a0 + t0 * (a1 - a0);
        double ang1 = a0 + t1 * (a1 - a0);

        /* Interpolate stop color at tm. */
        CGFloat r = 0, g = 0, b = 0, a = 1;
        if (tm <= stops[0].offset || count == 1) {
            _KTHBColorToRGBA(stops[0].color, stops[0].is_foreground, st, &r, &g, &b, &a);
        } else if (tm >= stops[count - 1].offset) {
            _KTHBColorToRGBA(stops[count - 1].color, stops[count - 1].is_foreground, st, &r, &g, &b,
                             &a);
        } else {
            for (unsigned int i = 1; i < count; i++) {
                if (tm <= stops[i].offset) {
                    CGFloat r0, g0, b0, a0c, r1, g1, b1, a1c;
                    _KTHBColorToRGBA(stops[i - 1].color, stops[i - 1].is_foreground, st, &r0, &g0,
                                     &b0, &a0c);
                    _KTHBColorToRGBA(stops[i].color, stops[i].is_foreground, st, &r1, &g1, &b1,
                                     &a1c);
                    double denom = (double)(stops[i].offset - stops[i - 1].offset);
                    double f = denom > 1e-6 ? (tm - stops[i - 1].offset) / denom : 0.0;
                    r = r0 + (r1 - r0) * f;
                    g = g0 + (g1 - g0) * f;
                    b = b0 + (b1 - b0) * f;
                    a = a0c + (a1c - a0c) * f;
                    break;
                }
            }
        }
        CGContextSetRGBFillColor(st->ctx, r, g, b, a);
        CGContextBeginPath(st->ctx);
        CGContextMoveToPoint(st->ctx, cx, cy);
        CGContextAddLineToPoint(st->ctx, cx + radius * cos(ang0), cy + radius * sin(ang0));
        CGContextAddLineToPoint(st->ctx, cx + radius * cos(ang1), cy + radius * sin(ang1));
        CGContextClosePath(st->ctx);
        CGContextFillPath(st->ctx);
    }
    free(stops);
}

static void _KTHBPushGroup(hb_paint_funcs_t *pfuncs, void *paintData, void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    CGContextBeginTransparencyLayer(st->ctx, NULL);
}

static void _KTHBPopGroup(hb_paint_funcs_t *pfuncs, void *paintData, hb_paint_composite_mode_t mode,
                          void *userData) {
    (void)pfuncs;
    (void)userData;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    CGContextSetBlendMode(st->ctx, _KTHBMapCompositeMode(mode));
    CGContextEndTransparencyLayer(st->ctx);
    CGContextSetBlendMode(st->ctx, kCGBlendModeNormal);
}

static hb_bool_t _KTHBPaintImage(hb_paint_funcs_t *pfuncs, void *paintData, hb_blob_t *image,
                                 unsigned int width, unsigned int height, hb_tag_t format,
                                 float slant, hb_glyph_extents_t *extents, void *userData) {
    (void)pfuncs;
    (void)width;
    (void)height;
    (void)slant;
    (void)userData;
    if (format != HB_TAG('p', 'n', 'g', ' ') || !image || !extents)
        return 0;
    KTHBPaintState *st = (KTHBPaintState *)paintData;
    unsigned int len = 0;
    const char *bytes = hb_blob_get_data(image, &len);
    if (!bytes || len == 0)
        return 0;
    CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, bytes, len, NULL);
    if (!prov)
        return 0;
    CGImageRef img = CGImageCreateWithPNGDataProvider(prov, NULL, true, kCGRenderingIntentDefault);
    CGDataProviderRelease(prov);
    if (!img)
        return 0;
    CGRect rect =
        CGRectMake((CGFloat)extents->x_bearing, (CGFloat)(extents->y_bearing + extents->height),
                   (CGFloat)extents->width, (CGFloat)(-extents->height));
    CGContextDrawImage(st->ctx, rect, img);
    CGImageRelease(img);
    return 1;
}

static hb_paint_funcs_t *_KTHBGetPaintFuncs(void) {
    static hb_paint_funcs_t *sPaintFuncs = NULL;
    static pthread_mutex_t sPaintLock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&sPaintLock);
    if (sPaintFuncs == NULL) {
        sPaintFuncs = hb_paint_funcs_create();
        hb_paint_funcs_set_push_transform_func(sPaintFuncs, _KTHBPushTransform, NULL, NULL);
        hb_paint_funcs_set_pop_transform_func(sPaintFuncs, _KTHBPopTransform, NULL, NULL);
        hb_paint_funcs_set_push_clip_glyph_func(sPaintFuncs, _KTHBPushClipGlyph, NULL, NULL);
        hb_paint_funcs_set_push_clip_rectangle_func(sPaintFuncs, _KTHBPushClipRect, NULL, NULL);
        hb_paint_funcs_set_pop_clip_func(sPaintFuncs, _KTHBPopClip, NULL, NULL);
        hb_paint_funcs_set_color_func(sPaintFuncs, _KTHBPaintColor, NULL, NULL);
        hb_paint_funcs_set_linear_gradient_func(sPaintFuncs, _KTHBPaintLinearGradient, NULL, NULL);
        hb_paint_funcs_set_radial_gradient_func(sPaintFuncs, _KTHBPaintRadialGradient, NULL, NULL);
        hb_paint_funcs_set_sweep_gradient_func(sPaintFuncs, _KTHBPaintSweepGradient, NULL, NULL);
        hb_paint_funcs_set_push_group_func(sPaintFuncs, _KTHBPushGroup, NULL, NULL);
        hb_paint_funcs_set_pop_group_func(sPaintFuncs, _KTHBPopGroup, NULL, NULL);
        hb_paint_funcs_set_image_func(sPaintFuncs, _KTHBPaintImage, NULL, NULL);
        hb_paint_funcs_make_immutable(sPaintFuncs);
    }
    pthread_mutex_unlock(&sPaintLock);
    return sPaintFuncs;
}

BOOL KTHarfBuzzPaintGlyph(KTFont *font, CGGlyph glyph, CGPoint position, CGContextRef ctx,
                          CGColorRef foregroundColor) {
    if (font == nil || glyph == 0 || ctx == NULL)
        return NO;
    CGFontRef cgFont = [font cgFont];
    hb_font_t *hbFont = _KTHBCopyHBFont(font, cgFont);
    if (hbFont == NULL)
        return NO;
    hb_face_t *face = hb_font_get_face(hbFont);

    BOOL isV1 =
        hb_ot_color_has_paint(face) && hb_ot_color_glyph_has_paint(face, (hb_codepoint_t)glyph);
    BOOL isV0 = NO;
    if (!isV1 && hb_ot_color_has_layers(face)) {
        isV0 = hb_ot_color_glyph_get_layers(face, (hb_codepoint_t)glyph, 0, NULL, NULL) > 0;
    }
    if (!isV1 && !isV0) {
        hb_font_destroy(hbFont);
        return NO;
    }

    double upem = (double)CGFontGetUnitsPerEm(cgFont);
    if (upem <= 0.0)
        upem = (double)hb_face_get_upem(face);
    if (upem <= 0.0)
        upem = 1000.0;
    CGFloat size = [font pointSize];
    CGFloat scale = size / (CGFloat)upem;

    /* Optical vertical centering on capHeight/2 when glyph extents are known. */
    CGFloat opticalShiftY = 0.0;
    hb_glyph_extents_t ext;
    if (hb_font_get_glyph_extents(hbFont, (hb_codepoint_t)glyph, &ext) && ext.height != 0) {
        CGFloat capH = [font capHeight];
        if (capH <= 0.0)
            capH = size * 0.72;
        CGFloat glyphCenterY = ((CGFloat)ext.y_bearing + (CGFloat)ext.height * 0.5) * scale;
        opticalShiftY = (capH * 0.5) - glyphCenterY;
    }

    KTHBPaintState st;
    memset(&st, 0, sizeof(st));
    st.ctx = ctx;
    st.hbFont = hbFont;
    st.rgbSpace = CGColorSpaceCreateDeviceRGB();
    st.fgR = 0.0;
    st.fgG = 0.0;
    st.fgB = 0.0;
    st.fgA = 1.0;
    st.upem = (CGFloat)upem;
    if (foregroundColor != NULL) {
        size_t nc = CGColorGetNumberOfComponents(foregroundColor);
        const CGFloat *c = CGColorGetComponents(foregroundColor);
        if (c != NULL) {
            if (nc >= 4) {
                st.fgR = c[0];
                st.fgG = c[1];
                st.fgB = c[2];
                st.fgA = c[3];
            } else if (nc >= 2) {
                st.fgR = c[0];
                st.fgG = c[0];
                st.fgB = c[0];
                st.fgA = c[1];
            }
        }
    }

    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, position.x, position.y + opticalShiftY);
    CGContextScaleCTM(ctx, scale, scale);

    hb_color_t fgHB = HB_COLOR((uint8_t)(st.fgB * 255.0), (uint8_t)(st.fgG * 255.0),
                               (uint8_t)(st.fgR * 255.0), (uint8_t)(st.fgA * 255.0));

    if (isV1) {
        hb_font_paint_glyph(hbFont, (hb_codepoint_t)glyph, _KTHBGetPaintFuncs(), &st, 0, fgHB);
    } else if (isV0) {
        unsigned int nLayers =
            hb_ot_color_glyph_get_layers(face, (hb_codepoint_t)glyph, 0, NULL, NULL);
        hb_ot_color_layer_t *layers =
            (hb_ot_color_layer_t *)malloc(nLayers * sizeof(hb_ot_color_layer_t));
        unsigned int nColors = hb_ot_color_palette_get_colors(face, 0, 0, NULL, NULL);
        hb_color_t *colors =
            nColors > 0 ? (hb_color_t *)malloc(nColors * sizeof(hb_color_t)) : NULL;
        if (colors)
            hb_ot_color_palette_get_colors(face, 0, 0, &nColors, colors);
        if (layers) {
            hb_ot_color_glyph_get_layers(face, (hb_codepoint_t)glyph, 0, &nLayers, layers);
            for (unsigned int i = 0; i < nLayers; i++) {
                CGFloat r = st.fgR, g = st.fgG, b = st.fgB, a = st.fgA;
                if (layers[i].color_index != 0xFFFF && colors && layers[i].color_index < nColors) {
                    _KTHBColorToRGBA(colors[layers[i].color_index], 0, &st, &r, &g, &b, &a);
                }
                CGMutablePathRef path = CGPathCreateMutable();
                if (path) {
                    hb_font_draw_glyph(hbFont, layers[i].glyph, _KTHBGetDrawFuncs(), path);
                    CGContextSetRGBFillColor(ctx, r, g, b, a);
                    CGContextBeginPath(ctx);
                    CGContextAddPath(ctx, path);
                    CGContextFillPath(ctx);
                    CGPathRelease(path);
                }
            }
            free(layers);
        }
        free(colors);
    }

    CGContextRestoreGState(ctx);
    if (st.rgbSpace)
        CGColorSpaceRelease(st.rgbSpace);
    hb_font_destroy(hbFont);
    return YES;
}
