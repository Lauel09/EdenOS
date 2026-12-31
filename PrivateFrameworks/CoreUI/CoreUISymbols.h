/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreUISymbols.h -- EdenOS Harmony Vector Symbol & App Icon API for CoreUI.
 *
 * Loads compressed SVG vector symbols and EdenOS app icons from:
 *   /System/Library/CoreServices/CoreGlyphs.bundle/Contents/Resources/HarmonySymbols.pack
 * (or EDEN_COREGLYPHS_BUNDLE when set for host/unit testing)
 * and rasterizes crisp arbitrary-DPI Retina CGImageRefs via PlutoSVG + PlutoVG.
 */

#ifndef EDEN_COREUI_SYMBOLS_H
#define EDEN_COREUI_SYMBOLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGImage.h>
#include "HarmonyTheme.h"

#if defined(__cplusplus)
#define CUI_SYM_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define CUI_SYM_EXTERN extern __attribute__((visibility("default")))
#endif

typedef enum CUISymbolWeight {
    CUISymbolWeightThin    = 0,
    CUISymbolWeightLight   = 1,
    CUISymbolWeightRegular = 2,
    CUISymbolWeightBold    = 3,
    CUISymbolWeightFill    = 4,
    CUISymbolWeightDuotone = 5
} CUISymbolWeight;

typedef enum CUISymbolRenderMode {
    CUISymbolRenderModeMonochrome   = 0,
    CUISymbolRenderModeHierarchical = 1,
    CUISymbolRenderModePalette      = 2,
    CUISymbolRenderModeMulticolor   = 3
} CUISymbolRenderMode;

/* Maps an NSFontWeight-style scalar (-1.0 .. +1.0, 0.0 = Regular) to CUISymbolWeight. */
CUI_SYM_EXTERN CUISymbolWeight CUISymbolWeightFromFontWeight(double fontWeight);

/* Returns true iff symbolName (or an alias) exists in CoreGlyphs.bundle.
 * Returns false for unmapped names (does not count the questionmark fallback). */
CUI_SYM_EXTERN bool CUISystemSymbolExists(CFStringRef _Nullable symbolName);

/* Returns a newly retained CFArrayRef of all canonical CFStringRef symbol names
 * sorted lexicographically. Caller owns the returned array (CFRelease). */
CUI_SYM_EXTERN CFArrayRef _Nonnull CUICopyAllSystemSymbolNames(void);

/* Returns a newly retained pure-white (#FFFFFF) premultiplied RGBA8 alpha-template
 * CGImageRef sized to round(pointSize * scaleFactor) pixels square.
 * Caller owns returned CGImageRef (CGImageRelease). */
CUI_SYM_EXTERN CGImageRef _Nullable CUICopySystemSymbolImage(CFStringRef _Nullable symbolName,
                                                             double pointSize,
                                                             double scaleFactor);

/* Returns a newly retained premultiplied RGBA8 CGImageRef tinted to exact RGBA
 * (r, g, b, a in [0.0, 1.0]). Caller owns returned CGImageRef. */
CUI_SYM_EXTERN CGImageRef _Nullable CUICopyTintedSystemSymbolImage(CFStringRef _Nullable symbolName,
                                                                   double pointSize,
                                                                   double scaleFactor,
                                                                   double r,
                                                                   double g,
                                                                   double b,
                                                                   double a);

/* Extended vector symbol rasterizer supporting optical weights, hierarchical/palette
 * duotone tinting, and arbitrary DPI scaling.
 * - fontWeight: NSFontWeight-style scalar (e.g. -0.6 Thin, -0.4 Light, 0.0 Regular, +0.4 Bold),
 *   or NAN to use the symbol's default weight.
 * - renderMode: Monochrome, Hierarchical, Palette, or Multicolor.
 * - rgbaColors: optional array of (colorCount * 4) doubles in [0, 1] (R,G,B,A per color).
 *   If NULL or colorCount == 0, defaults to opaque white (#FFFFFF).
 *   For Palette mode with colorCount >= 2, color[0] tints primary and color[1] tints secondary.
 *   For Hierarchical mode, color[0] tints primary and secondary uses 35% alpha of color[0].
 * Caller owns returned CGImageRef. */
CUI_SYM_EXTERN CGImageRef _Nullable CUICopySystemSymbolImageEx(CFStringRef _Nullable symbolName,
                                                               double pointSize,
                                                               double scaleFactor,
                                                               double fontWeight,
                                                               CUISymbolRenderMode renderMode,
                                                               const double * _Nullable rgbaColors,
                                                               size_t colorCount);

/* Renders an original EdenOS Harmony application icon ("atlas", "beacon", "pulse",
 * "settings", "terminal", "console", "disk-utility", "installer", "eden-leaf") in either
 * Harmony Modern or Harmony Classic style. Caller owns returned CGImageRef. */
CUI_SYM_EXTERN CGImageRef _Nullable CUICopyHarmonyAppIcon(CFStringRef _Nullable appIdentifier,
                                                          CUIHarmonyThemeFamily themeFamily,
                                                          double pointSize,
                                                          double scaleFactor);

/* Diagnostics / cache telemetry. */
CUI_SYM_EXTERN void CUIGetSymbolCacheStats(size_t * _Nullable outEntries,
                                           size_t * _Nullable outBytesUsed,
                                           size_t * _Nullable outByteBudget);
CUI_SYM_EXTERN size_t CUIGetSymbolPackSize(void);
CUI_SYM_EXTERN size_t CUIGetSymbolCount(void);

#ifdef __OBJC__
#import <Foundation/NSString.h>

@class CUICatalog;

@interface CUICatalog (CUISystemSymbols)

/* Returns a newly retained alpha-template CGImageRef (caller owns / CGImageRelease). */
- (nullable CGImageRef)systemSymbolImageWithName:(nonnull NSString *)name
                                       pointSize:(CGFloat)pointSize
                                     scaleFactor:(CGFloat)scaleFactor CF_RETURNS_RETAINED;

/* Class-level convenience wrapper for callers without an Assets.car CUICatalog instance. */
+ (nullable CGImageRef)systemSymbolImageWithName:(nonnull NSString *)name
                                       pointSize:(CGFloat)pointSize
                                     scaleFactor:(CGFloat)scaleFactor CF_RETURNS_RETAINED;

/* Extended vector symbol convenience wrapper. */
+ (nullable CGImageRef)systemSymbolImageWithName:(nonnull NSString *)name
                                       pointSize:(CGFloat)pointSize
                                     scaleFactor:(CGFloat)scaleFactor
                                      fontWeight:(double)fontWeight
                                      renderMode:(CUISymbolRenderMode)renderMode CF_RETURNS_RETAINED;

/* EdenOS Harmony application icon convenience wrapper. */
+ (nullable CGImageRef)harmonyAppIconWithIdentifier:(nonnull NSString *)appId
                                        themeFamily:(CUIHarmonyThemeFamily)themeFamily
                                          pointSize:(CGFloat)pointSize
                                        scaleFactor:(CGFloat)scaleFactor CF_RETURNS_RETAINED;

@end
#endif /* __OBJC__ */

#endif /* EDEN_COREUI_SYMBOLS_H */
