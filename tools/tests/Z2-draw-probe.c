/* Z2 drawing-parity probe.  Draw a fixed scene into a CGBitmapContext using
   ONLY Apple CGContext public API, then print per-primitive sampled pixels.
   Compiled unchanged for the macOS host and the ravynOS guest; the Z2 script
   compares the two tables channel-by-channel with a tolerance.  Every colour
   and geometry value is a CGFloat: under the old float ABI a double 1.0
   (0x3ff0000000000000) read as float is 0.0, so this probe also gates the
   CGFloat fallout fix. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <string.h>

#define W 128
#define H 128
static unsigned char pixels[W * H * 4];

static int diagnostic_done = 0;
static CGContextRef fresh(void) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    memset(pixels, 0xff, sizeof(pixels));
    CGContextRef c = CGBitmapContextCreate(pixels, W, H, 8, W * 4, cs,
        kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    if (!diagnostic_done) {
        diagnostic_done = 1;
        printf("CTX ptr=%p cs=%p w=%zu h=%zu bpc=%zu bpr=%zu data=%p same=%d\n",
            (void*)c, (void*)cs,
            c ? CGBitmapContextGetWidth(c) : 0,
            c ? CGBitmapContextGetHeight(c) : 0,
            c ? CGBitmapContextGetBitsPerComponent(c) : 0,
            c ? CGBitmapContextGetBytesPerRow(c) : 0,
            c ? CGBitmapContextGetData(c) : NULL,
            c ? (CGBitmapContextGetData(c) == (void*)pixels) : -1);
    }
    CGColorSpaceRelease(cs);
    return c;
}

static void sample(const char *name, int x, int y) {
    /* BGRA in memory (32Little + AlphaPremultipliedFirst); origin bottom-left */
    unsigned char *p = &pixels[((H - 1 - y) * W + x) * 4];
    printf("PRIM %s %d %d %d %d\n", name, p[2], p[1], p[0], p[3]);
}

static void scan(const char *name) {
    long n = 0; int minx = W, miny = H, maxx = -1, maxy = -1;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        unsigned char *p = &pixels[(y * W + x) * 4];
        if (p[0] != 255 || p[1] != 255 || p[2] != 255) {  /* BGRA: any non-white */
            n++;
            if (x < minx) minx = x; if (x > maxx) maxx = x;
            if (y < miny) miny = y; if (y > maxy) maxy = y;
        }
    }
    printf("SCAN %s n=%ld bbox=%d,%d-%d,%d\n", name, n, minx, miny, maxx, maxy);
}

static void white(CGContextRef c) {
    CGContextSetRGBFillColor(c, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
}

int main(void) {
    printf("Z2DRAW-BEGIN\n");
    CGContextRef c;

    /* fill with an RGB colour whose double bit pattern is not a float 1.0 */
    c = fresh();
    CGContextSetRGBFillColor(c, 0.0, 1.0, 0.0, 1.0);
    CGContextFillRect(c, CGRectMake(10, 10, 40, 40));
    sample("fill_rgb", 30, 30);
    scan("fill_rgb");

    /* gray fill at 0.5 */
    CGContextSetGrayFillColor(c, 0.5, 1.0);
    CGContextFillRect(c, CGRectMake(60, 10, 40, 40));
    sample("fill_gray", 80, 30);

    /* stroke a rect with a 4-point line width */
    CGContextSetRGBStrokeColor(c, 1.0, 0.0, 0.0, 1.0);
    CGContextSetLineWidth(c, 4.0);
    CGContextStrokeRect(c, CGRectMake(10, 60, 40, 40));
    sample("stroke_rect", 10, 80);

    /* triangular path fill */
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 60, 60);
    CGContextAddLineToPoint(c, 100, 60);
    CGContextAddLineToPoint(c, 80, 100);
    CGContextClosePath(c);
    CGContextSetRGBFillColor(c, 0.0, 0.0, 1.0, 1.0);
    CGContextFillPath(c);
    sample("path_triangle", 80, 70);

    /* ellipse / arc-based rounded rect */
    CGContextSetRGBFillColor(c, 1.0, 0.0, 1.0, 1.0);
    CGContextAddEllipseInRect(c, CGRectMake(10, 10, 20, 20));
    CGContextFillPath(c);
    sample("ellipse", 20, 20);

    /* CTM scale: a 10x10 rect at (5,5) scaled 2x covers (10,10)-(30,30) */
    c = fresh();
    CGContextScaleCTM(c, 2.0, 2.0);
    CGContextSetRGBFillColor(c, 1.0, 0.5, 0.0, 1.0);
    CGContextFillRect(c, CGRectMake(5, 5, 10, 10));
    sample("transform_scale", 15, 15);

    /* CTM translate */
    CGContextTranslateCTM(c, 30.0, 40.0);
    CGContextSetRGBFillColor(c, 0.0, 1.0, 1.0, 1.0);
    CGContextFillRect(c, CGRectMake(0, 0, 8, 8));
    /* after scale 2x, device point is (2*(0+30),2*(0+40))=(60,80) */
    sample("transform_translate", 62, 82);

    /* clipping: clip to (20,20)-(40,40), then fill the whole bitmap */
    c = fresh();
    CGContextClipToRect(c, CGRectMake(20, 20, 20, 20));
    CGContextSetRGBFillColor(c, 0.2, 0.4, 0.6, 1.0);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    sample("clip_inside", 30, 30);
    sample("clip_outside", 5, 5);

    /* premultiplied-alpha colour: 0.5 alpha over white (fresh context: the
       clip above is still active on the previous one) */
    c = fresh();
    white(c);
    CGContextSetRGBFillColor(c, 1.0, 0.0, 0.0, 0.5);
    CGContextFillRect(c, CGRectMake(60, 60, 20, 20));
    sample("alpha_blend", 70, 70);

    /* tiny raw image drawn into a rect */
    {
        unsigned char img[4 * 4 * 4];
        CGDataProviderRef dp;
        CGImageRef image;
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        for (int i = 0; i < 16; i++) {
            img[i * 4 + 0] = 100; img[i * 4 + 1] = 200;
            img[i * 4 + 2] = 0; img[i * 4 + 3] = 255;   /* BGRA */
        }
        dp = CGDataProviderCreateWithData(NULL, img, sizeof(img), NULL);
        image = CGImageCreate(4, 4, 8, 32, 16, cs,
            kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little,
            dp, NULL, 0, kCGRenderingIntentDefault);
        white(c);
        CGContextDrawImage(c, CGRectMake(20, 60, 20, 20), image);
        sample("draw_image", 28, 68);
        CGImageRelease(image);
        CGDataProviderRelease(dp);
        CGColorSpaceRelease(cs);
    }

    CGContextFlush(c);
    CGContextRelease(c);
    printf("Z2DRAW-END\n");
    return 0;
}
