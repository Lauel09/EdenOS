/*
 * MTLTypes.h - Core Metal geometry and origin/size/region types
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>
#include <stdint.h>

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

static inline MTLOrigin MTLOriginMake(NSUInteger x, NSUInteger y, NSUInteger z) {
    MTLOrigin o = { x, y, z };
    return o;
}

static inline MTLSize MTLSizeMake(NSUInteger width, NSUInteger height, NSUInteger depth) {
    MTLSize s = { width, height, depth };
    return s;
}

static inline MTLRegion MTLRegionMake1D(NSUInteger x, NSUInteger width) {
    MTLRegion r = { { x, 0, 0 }, { width, 1, 1 } };
    return r;
}

static inline MTLRegion MTLRegionMake2D(NSUInteger x, NSUInteger y,
                                        NSUInteger width, NSUInteger height) {
    MTLRegion r = { { x, y, 0 }, { width, height, 1 } };
    return r;
}

static inline MTLRegion MTLRegionMake3D(NSUInteger x, NSUInteger y, NSUInteger z,
                                        NSUInteger width, NSUInteger height, NSUInteger depth) {
    MTLRegion r = { { x, y, z }, { width, height, depth } };
    return r;
}

static inline MTLClearColor MTLClearColorMake(double r, double g, double b, double a) {
    MTLClearColor c = { r, g, b, a };
    return c;
}
