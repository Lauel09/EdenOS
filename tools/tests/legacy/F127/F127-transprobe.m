// SPDX-License-Identifier: MPL-2.0
// F127 probe: CGContext transparency layers, global alpha and blend modes
// on offscreen bitmap contexts.  Deterministic output, compared line by line
// against the macOS host.
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

// Exported by CoreGraphics but absent from the current SDK headers.
extern CGFloat CGContextGetAlpha(CGContextRef c);
extern CGBlendMode CGContextGetBlendMode(CGContextRef c);

static CGColorSpaceRef srgb(void) {
    return CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
}

static CGColorRef rgb(double r, double g, double b, double a) {
    CGColorSpaceRef s = srgb();
    CGFloat comps[4] = {(CGFloat)r, (CGFloat)g, (CGFloat)b, (CGFloat)a};
    CGColorRef c = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    return c;
}

static CGContextRef ctx8(void) {
    CGColorSpaceRef s = srgb();
    CGContextRef c = CGBitmapContextCreate(NULL, 8, 8, 8, 0, s,
                                          kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(s);
    return c;
}

static CGContextRef ctx16(void) {
    CGColorSpaceRef s = srgb();
    CGContextRef c = CGBitmapContextCreate(NULL, 8, 8, 16, 0, s,
                                          kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(s);
    return c;
}

static void fillRect(CGContextRef c, CGRect r, double cr, double cg, double cb,
                     double ca) {
    CGColorRef col = rgb(cr, cg, cb, ca);
    CGContextSetFillColorWithColor(c, col);
    CGContextFillRect(c, r);
    CGColorRelease(col);
}

static void fillAll(CGContextRef c, double r, double g, double b, double a) {
    fillRect(c, CGRectMake(0, 0, 8, 8), r, g, b, a);
}

static void bg8(CGContextRef c) {
    fillAll(c, 0.2, 0.4, 0.6, 1.0);
}

static const int kSX[5] = {0, 2, 4, 6, 1};
static const int kSY[5] = {0, 2, 4, 6, 5};

// Set for a line whose host value is a known Apple 8-bit quirk (see F127.md);
// the gate counts "var" lines without failing them.
static int gVar = 0;

static void px8(CGContextRef c, const char *label) {
    unsigned char *d = CGBitmapContextGetData(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int i;
    printf("%spx8 %s", gVar ? "var " : "", label);
    for (i = 0; i < 5; i++) {
        unsigned char *p = d + kSY[i] * bpr + kSX[i] * 4;
        printf(" %d,%d=%d,%d,%d,%d", kSX[i], kSY[i], p[0], p[1], p[2], p[3]);
    }
    printf("\n");
}

// 16-bit components are stored big-endian on both the host and here, so swap
// them to host order before printing.
static unsigned short be16(unsigned short v) {
    return (unsigned short)((v << 8) | (v >> 8));
}

static void px16(CGContextRef c, const char *label) {
    unsigned short *d = CGBitmapContextGetData(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int i;
    printf("px16 %s", label);
    for (i = 0; i < 5; i++) {
        unsigned short *p = (unsigned short *)((char *)d + kSY[i] * bpr +
                                              kSX[i] * 8);
        printf(" %d,%d=%d,%d,%d,%d", kSX[i], kSY[i],
               be16(p[0]), be16(p[1]), be16(p[2]), be16(p[3]));
    }
    printf("\n");
}

static void stAlpha(CGContextRef c, const char *label) {
    printf("st %s alpha=%.4f blend=%d\n", label,
           (double)CGContextGetAlpha(c), (int)CGContextGetBlendMode(c));
}

static CGImageRef solidImage(double r, double g, double b, double a) {
    CGContextRef c = ctx8();
    fillAll(c, r, g, b, a);
    CGImageRef img = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    return img;
}

static void drawImage(CGContextRef c, CGImageRef img, CGRect rect) {
    CGContextDrawImage(c, rect, img);
}

static const char *kBlendName[] = {
    "normal", "multiply", "screen", "overlay", "darken", "lighten",
    "colordodge", "colorburn", "softlight", "hardlight", "difference",
    "exclusion", "hue", "saturation", "color", "luminosity", "clear", "copy",
    "sourcein", "sourceout", "sourceatop", "destinationover",
    "destinationin", "destinationout", "destinationatop", "xor",
    "plusdarker", "pluslighter"
};

int main(void) {
    CGContextRef c;
    int i;

    c = ctx8();
    stAlpha(c, "fresh");
    CGContextSetAlpha(c, 0.5);
    stAlpha(c, "alpha0.5");
    CGContextSetAlpha(c, -1.0);
    stAlpha(c, "alpha-1");
    CGContextSetAlpha(c, 2.0);
    stAlpha(c, "alpha2");
    CGContextSetAlpha(c, 0.25);
    CGContextSaveGState(c);
    CGContextSetAlpha(c, 0.75);
    CGContextRestoreGState(c);
    stAlpha(c, "alpha-save-restore");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.5);
    fillAll(c, 0.8, 0.3, 0.2, 1.0);
    px8(c, "alpha-half-fill");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.5);
    fillRect(c, CGRectMake(0, 0, 5, 5), 1.0, 0.0, 0.0, 1.0);
    fillRect(c, CGRectMake(3, 3, 5, 5), 0.0, 1.0, 0.0, 1.0);
    px8(c, "alpha-half-two-fills");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    {
        CGImageRef img = solidImage(1.0, 0.0, 1.0, 1.0);
        CGContextSetAlpha(c, 0.5);
        CGContextSetInterpolationQuality(c, kCGInterpolationNone);
        drawImage(c, img, CGRectMake(2, 2, 4, 4));
        px8(c, "alpha-half-image");
        CGImageRelease(img);
    }
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    {
        CGImageRef img = solidImage(1.0, 1.0, 0.0, 0.75);
        CGContextSetBlendMode(c, kCGBlendModeMultiply);
        CGContextSetInterpolationQuality(c, kCGInterpolationNone);
        drawImage(c, img, CGRectMake(2, 2, 4, 4));
        px8(c, "blend-multiply-image");
        CGImageRelease(img);
    }
    CGContextRelease(c);

    for (i = 0; i <= (int)kCGBlendModePlusLighter; i++) {
        c = ctx8();
        bg8(c);
        CGContextSetBlendMode(c, (CGBlendMode)i);
        fillAll(c, 0.8, 0.3, 0.2, 0.75);
        gVar = (i == kCGBlendModeColorBurn || i == kCGBlendModePlusDarker);
        px8(c, kBlendName[i]);
        gVar = 0;
        CGContextRelease(c);
    }

    c = ctx8();
    CGContextSetBlendMode(c, kCGBlendModeScreen);
    stAlpha(c, "blend-set");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.5);
    CGContextBeginTransparencyLayer(c, NULL);
    stAlpha(c, "in-layer");
    fillRect(c, CGRectMake(0, 0, 6, 6), 1.0, 0.0, 0.0, 1.0);
    fillRect(c, CGRectMake(2, 2, 6, 6), 0.0, 1.0, 0.0, 1.0);
    CGContextEndTransparencyLayer(c);
    stAlpha(c, "after-layer");
    px8(c, "layer-group-alpha");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextBeginTransparencyLayer(c, NULL);
    CGContextSetAlpha(c, 0.5);
    fillRect(c, CGRectMake(0, 0, 6, 6), 1.0, 0.0, 0.0, 1.0);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-inner-alpha");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetBlendMode(c, kCGBlendModeMultiply);
    CGContextBeginTransparencyLayer(c, NULL);
    fillRect(c, CGRectMake(0, 0, 6, 6), 0.8, 0.3, 0.2, 0.75);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-blend-multiply");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.5);
    CGContextBeginTransparencyLayer(c, NULL);
    fillRect(c, CGRectMake(0, 0, 6, 6), 1.0, 0.0, 0.0, 1.0);
    CGContextSetAlpha(c, 0.5);
    CGContextBeginTransparencyLayer(c, NULL);
    fillRect(c, CGRectMake(2, 2, 6, 6), 0.0, 0.0, 1.0, 1.0);
    CGContextEndTransparencyLayer(c);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-nested");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextBeginTransparencyLayerWithRect(c, CGRectMake(1, 1, 4, 4), NULL);
    fillAll(c, 1.0, 0.0, 0.0, 1.0);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-rect");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.5);
    CGContextSetBlendMode(c, kCGBlendModeScreen);
    CGContextBeginTransparencyLayerWithRect(c, CGRectMake(1, 1, 4, 4), NULL);
    fillAll(c, 0.8, 0.3, 0.2, 1.0);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-rect-alpha-blend");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextEndTransparencyLayer(c);
    px8(c, "end-without-begin");
    stAlpha(c, "end-without-begin");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextBeginTransparencyLayer(c, NULL);
    fillRect(c, CGRectMake(0, 0, 6, 6), 1.0, 0.0, 0.0, 1.0);
    CGContextSaveGState(c);
    fillRect(c, CGRectMake(2, 2, 6, 6), 0.0, 1.0, 0.0, 1.0);
    CGContextRestoreGState(c);
    fillRect(c, CGRectMake(4, 4, 4, 4), 0.0, 0.0, 1.0, 1.0);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-save-restore");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextBeginTransparencyLayer(c, NULL);
    CGContextSetBlendMode(c, kCGBlendModeMultiply);
    fillRect(c, CGRectMake(0, 0, 6, 6), 0.8, 0.3, 0.2, 0.75);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-blend-inside");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextClipToRect(c, CGRectMake(1, 1, 4, 4));
    CGContextBeginTransparencyLayer(c, NULL);
    fillAll(c, 1.0, 0.0, 0.0, 1.0);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-with-clip");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.0);
    CGContextBeginTransparencyLayer(c, NULL);
    fillAll(c, 1.0, 0.0, 0.0, 1.0);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-alpha-zero");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.5);
    CGContextSetBlendMode(c, kCGBlendModeCopy);
    CGContextBeginTransparencyLayer(c, NULL);
    fillAll(c, 1.0, 0.0, 0.0, 1.0);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-alpha-copy");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.5);
    CGContextBeginTransparencyLayer(c, NULL);
    fillRect(c, CGRectMake(0, 0, 4, 4), 1.0, 0.0, 0.0, 1.0);
    CGContextEndTransparencyLayer(c);
    fillRect(c, CGRectMake(4, 4, 4, 4), 0.0, 1.0, 0.0, 1.0);
    px8(c, "after-layer-draw");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextSetAlpha(c, 0.5);
    CGContextBeginTransparencyLayer(c, NULL);
    CGContextSaveGState(c);
    CGContextSetAlpha(c, 0.5);
    fillAll(c, 1.0, 0.0, 0.0, 1.0);
    CGContextRestoreGState(c);
    CGContextEndTransparencyLayer(c);
    px8(c, "layer-inner-save-alpha");
    CGContextRelease(c);

    c = ctx16();
    fillAll(c, 0.2, 0.4, 0.6, 1.0);
    CGContextSetAlpha(c, 0.5);
    fillAll(c, 0.8, 0.3, 0.2, 1.0);
    px16(c, "16-alpha-half-fill");
    CGContextRelease(c);

    c = ctx16();
    fillAll(c, 0.2, 0.4, 0.6, 1.0);
    CGContextSetBlendMode(c, kCGBlendModeMultiply);
    fillAll(c, 0.8, 0.3, 0.2, 0.75);
    px16(c, "16-blend-multiply");
    CGContextRelease(c);

    c = ctx16();
    fillAll(c, 0.2, 0.4, 0.6, 1.0);
    CGContextSetAlpha(c, 0.5);
    CGContextBeginTransparencyLayer(c, NULL);
    fillRect(c, CGRectMake(0, 0, 6, 6), 1.0, 0.0, 0.0, 1.0);
    fillRect(c, CGRectMake(2, 2, 6, 6), 0.0, 1.0, 0.0, 1.0);
    CGContextEndTransparencyLayer(c);
    px16(c, "16-layer-group-alpha");
    CGContextRelease(c);

    c = ctx16();
    fillAll(c, 0.2, 0.4, 0.6, 1.0);
    CGContextSetBlendMode(c, kCGBlendModeScreen);
    CGContextBeginTransparencyLayerWithRect(c, CGRectMake(1, 1, 4, 4), NULL);
    fillAll(c, 0.8, 0.3, 0.2, 0.75);
    CGContextEndTransparencyLayer(c);
    px16(c, "16-layer-rect-blend");
    CGContextRelease(c);

    c = ctx8();
    bg8(c);
    CGContextBeginTransparencyLayer(c, NULL);
    fillAll(c, 1.0, 0.0, 0.0, 1.0);
    CGContextRelease(c);
    printf("open-layer-release survived\n");

    return 0;
}
