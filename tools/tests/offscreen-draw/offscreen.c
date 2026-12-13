#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static uint64_t fnv(const unsigned char *p, size_t n) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}
static uint32_t px(const unsigned char *d, int x, int y) {
    const unsigned char *q = d + (y * 64 + x) * 4;
    return (q[0] << 16) | (q[1] << 8) | q[2];
}
static CGContextRef make_ctx(unsigned char **out) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    unsigned char *d = calloc(64 * 64, 4);
    CGContextRef c = CGBitmapContextCreate(d, 64, 64, 8, 256, cs,
        kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    *out = d;
    return c;
}
static void white_bg(CGContextRef c) {
    CGContextSetRGBFillColor(c, 1, 1, 1, 1);
    CGContextFillRect(c, CGRectMake(0, 0, 64, 64));
}
static void write_png(CGContextRef c, const char *dir, const char *name,
                      uint64_t *pngfnv, long *pnglen, int *sigok) {
    (void)dir;
    CGImageRef img = CGBitmapContextCreateImage(c);
    CFMutableDataRef md = CFDataCreateMutable(kCFAllocatorDefault, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(md,
        CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(dst, img, NULL);
    CGImageDestinationFinalize(dst);
    const unsigned char *buf = CFDataGetBytePtr(md);
    CFIndex n = CFDataGetLength(md);
    *pnglen = (long)n;
    *pngfnv = fnv(buf, (size_t)n);
    *sigok = (n > 24 && memcmp(buf, "\x89PNG\r\n\x1a\n", 8) == 0 &&
              memcmp(buf + 12, "IHDR", 4) == 0) ? 1 : 0;
    CFRelease(dst); CFRelease(md); CFRelease(img);
}
static void emit(const char *name, CGContextRef c, unsigned char *d,
                 const char *dir) {
    uint64_t pf; long pl; int sig;
    write_png(c, dir, name, &pf, &pl, &sig);
    printf("CASE %s fnv=%016llx pngfnv=%016llx pnglen=%ld pngsig=%s w=64 h=64\n",
           name, (unsigned long long)fnv(d, 64 * 64 * 4),
           (unsigned long long)pf, pl, sig ? "OK" : "FAIL");
    static const int g[8] = {4, 12, 20, 28, 36, 44, 52, 60};
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++)
            printf("PX %s %d %d %06x\n", name, g[i], g[j], px(d, g[i], g[j]));
}
int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "/tmp";
    printf("OFFSCREEN-BEGIN\n");
    unsigned char *d; CGContextRef c;
    c = make_ctx(&d); white_bg(c);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(8, 8, 32, 32));
    emit("fill", c, d, dir); CGContextRelease(c); free(d);
    c = make_ctx(&d); white_bg(c);
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathAddEllipseInRect(p, NULL, CGRectMake(10, 14, 44, 36));
    CGContextSetRGBFillColor(c, 0, 0, 1, 1);
    CGContextAddPath(c, p); CGContextFillPath(c);
    CGPathRelease(p);
    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 8, 52); CGPathAddLineToPoint(p, NULL, 32, 12);
    CGPathAddLineToPoint(p, NULL, 56, 52); CGPathCloseSubpath(p);
    CGContextSetRGBStrokeColor(c, 1, 0, 0, 1);
    CGContextSetLineWidth(c, 3);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinRound);
    CGContextAddPath(c, p); CGContextStrokePath(c);
    CGPathRelease(p);
    emit("path", c, d, dir); CGContextRelease(c); free(d);
    c = make_ctx(&d); white_bg(c);
    CGContextSaveGState(c);
    CGContextClipToRect(c, CGRectMake(16, 16, 32, 32));
    CGContextSetRGBFillColor(c, 0, 1, 0, 1);
    CGContextFillRect(c, CGRectMake(-8, -8, 80, 80));
    CGContextRestoreGState(c);
    emit("clip", c, d, dir); CGContextRelease(c); free(d);
    c = make_ctx(&d); white_bg(c);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comp[8] = {1,0,0,1, 0,0,1,1};
    CGGradientRef gr = CGGradientCreateWithColorComponents(cs, comp, NULL, 2);
    CGContextSaveGState(c);
    CGContextClipToRect(c, CGRectMake(4, 4, 56, 56));
    CGContextDrawLinearGradient(c, gr, CGPointMake(0, 0),
                                 CGPointMake(64, 64), 0);
    CGContextRestoreGState(c);
    CGGradientRelease(gr); CGColorSpaceRelease(cs);
    emit("gradient", c, d, dir); CGContextRelease(c); free(d);
    c = make_ctx(&d); white_bg(c);
    CFStringRef s = CFSTR("Ag");
    CFMutableAttributedStringRef as = CFAttributedStringCreateMutable(kCFAllocatorDefault, 0);
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 28, NULL);
    CFAttributedStringReplaceString(as, CFRangeMake(0, 0), s);
    CFAttributedStringSetAttribute(as, CFRangeMake(0, 2),
        kCTFontAttributeName, font);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextTranslateCTM(c, 6, 18);
    CTLineDraw(line, c);
    CFRelease(line); CFRelease(font); CFRelease(as);
    emit("text", c, d, dir); CGContextRelease(c); free(d);
    c = make_ctx(&d); white_bg(c);
    p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 6, 20); CGPathAddLineToPoint(p, NULL, 30, 32);
    CGPathAddLineToPoint(p, NULL, 58, 14);
    CGContextSetRGBStrokeColor(c, 1, 0, 1, 1);
    CGContextSetLineWidth(c, 5);
    CGContextSetLineCap(c, kCGLineCapSquare);
    CGContextSetLineJoin(c, kCGLineJoinMiter);
    CGContextAddPath(c, p); CGContextStrokePath(c);
    CGPathRelease(p);
    emit("stroke", c, d, dir); CGContextRelease(c); free(d);
    printf("OFFSCREEN-END\n");
    return 0;
}
