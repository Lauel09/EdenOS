/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreUISymbols.h -- Apple-compatible System Symbol Pack API for CoreUI.
 *
 * Loads optical-size alpha-template glyphs from:
 *   /System/Library/CoreServices/CoreGlyphs.bundle
 * (or EDEN_COREGLYPHS_BUNDLE when set for host/unit testing)
 * and produces crisp Retina-ready CGImageRef templates and tinted images.
 */

#ifndef EDEN_COREUI_SYMBOLS_H
#define EDEN_COREUI_SYMBOLS_H

#include <stdbool.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGImage.h>

#if defined(__cplusplus)
#define CUI_SYM_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define CUI_SYM_EXTERN extern __attribute__((visibility("default")))
#endif

/* Returns true if symbolName (or an alias) exists in CoreGlyphs.bundle. */
CUI_SYM_EXTERN bool CUISystemSymbolExists(CFStringRef _Nullable symbolName);

/* Returns a newly retained CFArrayRef of all canonical CFStringRef symbol names
 * sorted lexicographically. Caller owns the returned array (CFRelease). */
CUI_SYM_EXTERN CFArrayRef _Nonnull CUICopyAllSystemSymbolNames(void);

/* Returns a newly retained pure-white (#FFFFFF) premultiplied RGBA8 alpha-template
 * CGImageRef sized to round(pointSize * scaleFactor) pixels square.
 * Selects the nearest optical size bucket >= ceil(pointSize * scaleFactor) and
 * applies high-quality Lanczos resampling when needed. Caller owns CGImageRef. */
CUI_SYM_EXTERN CGImageRef _Nullable CUICopySystemSymbolImage(CFStringRef _Nullable symbolName,
                                                             double pointSize,
                                                             double scaleFactor);

/* Returns a newly retained premultiplied RGBA8 CGImageRef with the symbol's alpha
 * template tinted to exact RGBA (r, g, b, a in [0.0, 1.0]). Caller owns CGImageRef. */
CUI_SYM_EXTERN CGImageRef _Nullable CUICopyTintedSystemSymbolImage(CFStringRef _Nullable symbolName,
                                                                   double pointSize,
                                                                   double scaleFactor,
                                                                   double r,
                                                                   double g,
                                                                   double b,
                                                                   double a);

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

@end
#endif /* __OBJC__ */

#endif /* EDEN_COREUI_SYMBOLS_H */
