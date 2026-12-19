/*
 * MTLTypes.h - Metal geometry, region, viewport, and clear color types
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>

typedef struct {
    NSUInteger x, y, z;
} MTLOrigin;

typedef struct {
    NSUInteger width, height, depth;
} MTLSize;

typedef struct {
    MTLOrigin origin;
    MTLSize   size;
} MTLRegion;

typedef struct {
    double red;
    double green;
    double blue;
    double alpha;
} MTLClearColor;

typedef struct {
    double originX, originY, width, height, znear, zfar;
} MTLViewport;

typedef struct {
    NSUInteger x, y, width, height;
} MTLScissorRect;

static inline MTLOrigin MTLOriginMake(NSUInteger x, NSUInteger y, NSUInteger z) {
    MTLOrigin o = { x, y, z };
    return o;
}

static inline MTLSize MTLSizeMake(NSUInteger w, NSUInteger h, NSUInteger d) {
    MTLSize s = { w, h, d };
    return s;
}

static inline MTLRegion MTLRegionMake2D(NSUInteger x, NSUInteger y, NSUInteger w, NSUInteger h) {
    MTLRegion r = { { x, y, 0 }, { w, h, 1 } };
    return r;
}

static inline MTLClearColor MTLClearColorMake(double r, double g, double b, double a) {
    MTLClearColor c = { r, g, b, a };
    return c;
}
