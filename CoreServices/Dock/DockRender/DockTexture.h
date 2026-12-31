/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockTexture.h -- BGRA IOSurface rasterization helpers.
 *
 * Every visual atom (shelf caps/fill, dots, separators, badges, label
 * cartouches, icon artwork) is rasterized once into an IOSurfaceRef and then
 * attached directly to CALayer.contents.  CARenderServer.m accepts an
 * IOSurfaceRef on `contents` zero-copy; CGImageRef contents would be uploaded
 * again on every commit.
 */

#ifndef DOCK_TEXTURE_H
#define DOCK_TEXTURE_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <IOSurface/IOSurface.h>
#import "DockTypes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* BGRA8 premultiplied-first IOSurface; caller owns one CF reference. */
IOSurfaceRef DockTextureCreate(size_t pixelWidth, size_t pixelHeight);

/* Locks + wraps the surface in a CGBitmapContext with y-up coordinates. */
CGContextRef DockTextureBegin(IOSurfaceRef surface);

/* Flushes and releases the context, then unlocks the surface. */
void DockTextureEnd(IOSurfaceRef surface, CGContextRef context);

void DockTextureRelease(IOSurfaceRef surface);

/* ---- CoreGraphics helpers -------------------------------------------- */

CGColorRef DockCGCreateColor(DockColor c);
CGColorRef DockCGCreateColorScaled(DockColor c, CGFloat alphaScale);

/* Fills + optionally strokes a rounded rect with a vertical gradient. */
void DockDrawGradientRoundedRect(CGContextRef ctx, CGRect rect, CGFloat radius,
                                 DockColor top, DockColor bottom,
                                 DockColor stroke, CGFloat strokeWidth);

/* Fills + optionally strokes a rounded rect with a flat color. */
void DockDrawRoundedRect(CGContextRef ctx, CGRect rect, CGFloat radius,
                         DockColor fill, DockColor stroke, CGFloat strokeWidth);

/* Fills an ellipse (for dots). */
void DockDrawEllipse(CGContextRef ctx, CGRect rect, DockColor fill, DockColor stroke,
                     CGFloat strokeWidth);

/* Draws a single line of CoreText centered in `rect`; returns the text width
 * and, through outAscent/outDescent when non-NULL, the line metrics. */
CGFloat DockDrawTextCentered(CGContextRef ctx, NSString *text, CGRect rect, CGFloat fontSize,
                             DockColor color, BOOL bold, CGFloat *outAscent, CGFloat *outDescent);

/* Measures a single line of CoreText in logical units of `fontSize`. */
CGSize DockMeasureText(NSString *text, CGFloat fontSize, BOOL bold);

/* Shared system font for `fontSize`; caller releases it. */
CTFontRef DockCreateUIFont(CGFloat fontSize, BOOL bold);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_TEXTURE_H */
