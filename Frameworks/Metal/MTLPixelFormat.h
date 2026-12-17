/*
 * MTLPixelFormat.h - Metal pixel format constants
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>

typedef NS_ENUM(NSUInteger, MTLPixelFormat) {
    MTLPixelFormatInvalid        = 0,
    MTLPixelFormatA8Unorm        = 1,
    MTLPixelFormatR8Unorm        = 10,
    MTLPixelFormatR8Snorm        = 12,
    MTLPixelFormatR8Uint         = 13,
    MTLPixelFormatR8Sint         = 14,
    MTLPixelFormatR16Unorm       = 20,
    MTLPixelFormatR16Float       = 25,
    MTLPixelFormatRG8Unorm       = 30,
    MTLPixelFormatR32Float       = 55,
    MTLPixelFormatRG16Float      = 65,
    MTLPixelFormatRGBA8Unorm     = 70,
    MTLPixelFormatRGBA8Unorm_sRGB= 71,
    MTLPixelFormatBGRA8Unorm     = 80,
    MTLPixelFormatBGRA8Unorm_sRGB= 81,
    MTLPixelFormatRGB10A2Unorm   = 90,
    MTLPixelFormatRG32Float      = 105,
    MTLPixelFormatRGBA16Float    = 115,
    MTLPixelFormatRGBA32Float    = 125,
    MTLPixelFormatDepth16Unorm   = 250,
    MTLPixelFormatDepth32Float   = 252,
    MTLPixelFormatStencil8       = 253,
    MTLPixelFormatDepth24Unorm_Stencil8 = 255,
    MTLPixelFormatDepth32Float_Stencil8 = 260,
};

static inline NSUInteger MTLPixelFormatBytesPerPixel(MTLPixelFormat fmt) {
    switch (fmt) {
    case MTLPixelFormatA8Unorm:
    case MTLPixelFormatR8Unorm:
    case MTLPixelFormatR8Snorm:
    case MTLPixelFormatR8Uint:
    case MTLPixelFormatR8Sint:
    case MTLPixelFormatStencil8:
        return 1;
    case MTLPixelFormatR16Unorm:
    case MTLPixelFormatR16Float:
    case MTLPixelFormatRG8Unorm:
    case MTLPixelFormatDepth16Unorm:
        return 2;
    case MTLPixelFormatRGBA16Float:
    case MTLPixelFormatRG32Float:
    case MTLPixelFormatDepth32Float_Stencil8:
        return 8;
    case MTLPixelFormatRGBA32Float:
        return 16;
    case MTLPixelFormatInvalid:
        return 0;
    default:
        return 4;
    }
}
