// F127 helper: sample host blend formulas for 8-bit bitmap contexts.
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static CGContextRef ctx(void) {
    CGColorSpaceRef s = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(NULL, 1, 1, 8, 0, s,
                                          kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(s);
    return c;
}

static void px(CGContextRef c, CGBlendMode mode, const char *name, double sr, double sg, double sb,
               double sa, double dr, double dg, double db) {
    CGFloat d[4] = {(CGFloat)dr, (CGFloat)dg, (CGFloat)db, 1.0};
    CGFloat s[4] = {(CGFloat)sr, (CGFloat)sg, (CGFloat)sb, (CGFloat)sa};
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorRef dc = CGColorCreate(cs, d);
    CGColorRef sc = CGColorCreate(cs, s);
    CGColorSpaceRelease(cs);
    CGContextSetBlendMode(c, kCGBlendModeNormal);
    CGContextSetFillColorWithColor(c, dc);
    CGContextFillRect(c, CGRectMake(0, 0, 1, 1));
    CGContextSetBlendMode(c, mode);
    CGContextSetFillColorWithColor(c, sc);
    CGContextFillRect(c, CGRectMake(0, 0, 1, 1));
    unsigned char *p = CGBitmapContextGetData(c);
    printf("%s s=%.2f,%.2f,%.2f,%.2f d=%.2f,%.2f,%.2f -> %d,%d,%d,%d\n",
           name, sr, sg, sb, sa, dr, dg, db, p[0], p[1], p[2], p[3]);
    CGColorRelease(dc);
    CGColorRelease(sc);
}

int main(void) {
    static const double vals[] = {0.0, 0.25, 0.5, 0.75, 1.0};
    static const double alphas[] = {1.0, 0.75, 0.5};
    int i, j, a;
    CGBlendMode modes[] = {kCGBlendModeColorBurn, kCGBlendModePlusDarker,
                           kCGBlendModeScreen, kCGBlendModeSoftLight,
                           kCGBlendModeHardLight, kCGBlendModeLighten};
    const char *names[] = {"colorburn", "plusdarker", "screen", "softlight",
                           "hardlight", "lighten"};
    for (i = 0; i < 5; i++) {
        for (j = 0; j < 5; j++) {
            for (a = 0; a < 3; a++) {
                int m;
                for (m = 0; m < 6; m++) {
                    CGContextRef c = ctx();
                    px(c, modes[m], names[m], vals[i], vals[i] * 0.5 + 0.1, vals[j],
                       alphas[a], vals[j], vals[i], 0.5);
                    CGContextRelease(c);
                }
            }
        }
    }
    return 0;
}
