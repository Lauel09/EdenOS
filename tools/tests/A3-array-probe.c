/* A3 item 1 gate: compile UNCHANGED for the macOS host and the ravynOS guest.
 *
 * Public CoreGraphics API only.  CGFloat is double on LP64; Onyx2D's O2Float
 * is float.  Passing a CGFloat* array where an O2Float* is expected reads the
 * low 32 bits of each double (1.0 -> 0.0f), so component arrays, dash arrays
 * and CGAffineTransform fields must be converted element-by-element.  No
 * Apple binary was inspected: only public headers and observed behavior. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

static void print_color(const char *tag, CGColorRef c) {
    size_t n = CGColorGetNumberOfComponents(c);
    const CGFloat *p = CGColorGetComponents(c);
    printf("COLOR %s n=%lu alpha=%.17g", tag, (unsigned long)n,
           (double)CGColorGetAlpha(c));
    for (size_t i = 0; i < n && i < 5; i++)
        printf(" c%lu=%.17g", (unsigned long)i, (double)p[i]);
    printf("\n");
}

static void color_tests(void) {
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef cmyk = CGColorSpaceCreateDeviceCMYK();
    /* Not float-representable values: a pointer cast reports them as 0. */
    CGFloat comp[5] = {0.1, 1.0/3.0, 0.7, 0.25, 0.5};
    CGColorRef c;

    c = CGColorCreate(rgb, comp);       print_color("create_rgb", c);   CGColorRelease(c);
    c = CGColorCreate(gray, comp);      print_color("create_gray", c);  CGColorRelease(c);
    c = CGColorCreate(cmyk, comp);      print_color("create_cmyk", c);  CGColorRelease(c);
    c = CGColorCreateGenericRGB(0.1, 1.0/3.0, 0.7, 0.25);
    print_color("generic_rgb", c); CGColorRelease(c);
    c = CGColorCreateGenericGray(0.3, 0.9);
    print_color("generic_gray", c); CGColorRelease(c);
    c = CGColorCreateGenericCMYK(0.1, 0.2, 0.3, 0.4, 0.5);
    print_color("generic_cmyk", c); CGColorRelease(c);
    c = CGColorCreateCopyWithAlpha(CGColorCreate(rgb, comp), 0.625);
    print_color("copy_alpha", c); CGColorRelease(c);

    CGColorSpaceRelease(rgb);
    CGColorSpaceRelease(gray);
    CGColorSpaceRelease(cmyk);
}

static void xform_tests(void) {
    CGMutablePathRef p = CGPathCreateMutable();
    CGAffineTransform t = CGAffineTransformMake(2.0, 0.0, 0.0, 2.0, 10.0, 20.0);
    CGRect b;
    CGPathAddRect(p, &t, CGRectMake(0, 0, 10, 10));
    b = CGPathGetBoundingBox(p);
    printf("XFORM bbox=%.17g,%.17g,%.17g,%.17g\n",
           (double)b.origin.x, (double)b.origin.y,
           (double)b.size.width, (double)b.size.height);
    CGPathRelease(p);
}

#define W 128
#define H 8
static int scan_runs(unsigned char *px) {
    int runs = 0, ink = 0, prev = 0, x;
    for (x = 0; x < W; x++) {
        unsigned char *q = &px[((H - 1 - 4) * W + x) * 4];
        int on = q[2] < 200;   /* BGRA: red channel */
        if (on && !prev) runs++;
        if (on) ink++;
        prev = on;
    }
    printf("DASH runs=%d ink=%d\n", runs, ink);
    return ink;
}

static void dash_tests(void) {
    unsigned char px[W * H * 4];
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    memset(px, 0xff, sizeof(px));
    CGContextRef c = CGBitmapContextCreate(px, W, H, 8, W * 4, cs,
        kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGFloat lens[2] = {4.0, 4.0};

    CGContextSetRGBFillColor(c, 1, 1, 1, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    CGContextSetRGBStrokeColor(c, 0, 0, 0, 1);
    CGContextSetLineWidth(c, 2.0);
    /* solid control */
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 0, 4);
    CGContextAddLineToPoint(c, W, 4);
    CGContextStrokePath(c);
    CGContextFlush(c);
    printf("SOLID ");
    scan_runs(px);

    /* white background again, then a dashed stroke */
    CGContextSetRGBFillColor(c, 1, 1, 1, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    CGContextSetLineDash(c, 0.0, lens, 2);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 0, 4);
    CGContextAddLineToPoint(c, W, 4);
    CGContextStrokePath(c);
    CGContextFlush(c);
    scan_runs(px);

    CGContextRelease(c);
    CGColorSpaceRelease(cs);
}

static void gradient_tests(void) {
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGFloat comp[8] = {0.1, 0.2, 0.3, 1.0, 0.4, 0.5, 0.6, 1.0};
    CGFloat loc[2] = {0.0, 1.0};
    CGGradientRef g = CGGradientCreateWithColorComponents(rgb, comp, loc, 2);
    CGColorRef colors[2];
    CFArrayRef arr;
    CGGradientRef g2;
    printf("GRAD created=%d\n", g != NULL);
    CGGradientRetain(g);
    CGGradientRelease(g);
    CGGradientRelease(g);

    colors[0] = CGColorCreateGenericRGB(0.1, 0.2, 0.3, 1.0);
    colors[1] = CGColorCreateGenericRGB(0.4, 0.5, 0.6, 1.0);
    arr = CFArrayCreate(NULL, (const void **)colors, 2, &kCFTypeArrayCallBacks);
    g2 = CGGradientCreateWithColors(rgb, arr, NULL);
    printf("GRAD_COLORS created=%d\n", g2 != NULL);
    CGGradientRelease(g2);
    CFRelease(arr);
    CGColorRelease(colors[0]);
    CGColorRelease(colors[1]);
    CGColorSpaceRelease(rgb);
}

int main(void) {
    printf("A3ARR-BEGIN\n");
    color_tests();
    xform_tests();
    dash_tests();
    gradient_tests();
    printf("A3ARR-END\n");
    return 0;
}
