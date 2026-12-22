/* SPDX-License-Identifier: MPL-2.0 */
/* F20: CoreGraphics High-interpolation sampling probes. The host run writes
   the golden; the guest run with the golden as argv[1] reports per-line
   MATCH/DIFF, so req-run can gate on the verdict lines. */
#include <CoreGraphics/CoreGraphics.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char outbuf[1 << 17];
static size_t outlen;

static void emit(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(outbuf + outlen, sizeof outbuf - outlen, fmt, ap);
    va_end(ap);
    if (n > 0) outlen += (size_t)n;
}

static unsigned long fnv(const unsigned char *p, size_t n) {
    unsigned long h = 1469598103934665603UL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211UL; }
    return h;
}

static CGContextRef make_ctx(CGColorSpaceRef cs, int w, int h, CGBitmapInfo info) {
    CGContextRef ctx = CGBitmapContextCreate(NULL, w, h, 8, 0, cs, info);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        fprintf(stderr, "f20-cgprobe: CGBitmapContextCreate(%dx%d, info=0x%x) returned NULL\n",
                w, h, (unsigned)info);
        exit(2);
    }
    return ctx;
}

static CGContextRef gray_ctx(int w, int h) {
    return make_ctx(CGColorSpaceCreateDeviceGray(), w, h, kCGImageAlphaNone);
}

static CGContextRef rgb_ctx(int w, int h) {
    return make_ctx(CGColorSpaceCreateDeviceRGB(), w, h,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
}

static CGImageRef gray_image(const unsigned char *src, int w, int h) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, w * h, NULL);
    CGImageRef im = CGImageCreate(w, h, 8, 8, w, cs, kCGImageAlphaNone, dp,
                                 NULL, true, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return im;
}

static void draw(CGContextRef ctx, CGImageRef im, int w, int h) {
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), im);
}

static void probe_impulse(int s) {
    unsigned char src[16];
    memset(src, 0, sizeof src);
    src[8] = 200;
    CGImageRef im = gray_image(src, 16, 1);
    int w = 16 * s;
    CGContextRef ctx = gray_ctx(w, 1);
    draw(ctx, im, w, 1);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    emit("imp %d", s);
    for (int x = 0; x < w; x++) if (b[x]) emit(" %d:%d", x, b[x]);
    emit("\n");
    CGContextRelease(ctx);
    CGImageRelease(im);
}

static void probe_step(int s) {
    unsigned char src[8] = {0, 0, 0, 0, 200, 200, 200, 200};
    CGImageRef im = gray_image(src, 8, 1);
    int w = 8 * s;
    CGContextRef ctx = gray_ctx(w, 1);
    draw(ctx, im, w, 1);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    int first = -1, last = -1;
    for (int x = 0; x < w; x++)
        if (b[x] != 0 && b[x] != 200) { if (first < 0) first = x; last = x; }
    emit("step %d %d %d:", s, first, last);
    for (int x = first; x <= last; x++) emit(" %d", b[x]);
    emit("\n");
    CGContextRelease(ctx);
    CGImageRelease(im);
}

static void probe_checker(int s) {
    unsigned char raw[8 * 8 * 4];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            unsigned char *p = raw + (y * 8 + x) * 4;
            int c = (x + y) & 1;
            p[0] = c ? 255 : 0; p[1] = c ? 0 : 255; p[2] = c ? 128 : 64; p[3] = 255;
        }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, sizeof raw, NULL);
    CGImageRef im = CGImageCreate(8, 8, 8, 32, 32, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, dp, NULL, true,
        kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    int w = 8 * s;
    CGContextRef ctx = rgb_ctx(w, w);
    draw(ctx, im, w, w);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    size_t stride = CGBitmapContextGetBytesPerRow(ctx);
    emit("chk %d %016lx", s, fnv(b, stride * w));
    int y = w / 2;
    for (int x = 0; x < 12; x++)
        emit(" %d,%d,%d", b[y * stride + x * 4], b[y * stride + x * 4 + 1], b[y * stride + x * 4 + 2]);
    emit("\n");
    CGContextRelease(ctx);
    CGImageRelease(im);
}

static void probe_2d(int s) {
    unsigned char raw[4 * 4] = {10, 20, 30, 255, 40, 50, 60, 255, 70, 80, 90, 255, 100, 110, 120, 255};
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, sizeof raw, NULL);
    CGImageRef im = CGImageCreate(2, 2, 8, 32, 8, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, dp, NULL, true,
        kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    CGContextRef ctx = rgb_ctx(2 * s, 2 * s);
    draw(ctx, im, 2 * s, 2 * s);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    size_t stride = CGBitmapContextGetBytesPerRow(ctx);
    emit("g2d %d %016lx\n", s, fnv(b, stride * 2 * s));
    CGContextRelease(ctx);
    CGImageRelease(im);
}

static void run_all(void) {
    int scales[] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 16, 20, 24, 32, 40};
    for (unsigned i = 0; i < sizeof scales / sizeof *scales; i++) probe_impulse(scales[i]);
    for (unsigned i = 0; i < sizeof scales / sizeof *scales; i++) probe_step(scales[i]);
    int rgb_scales[] = {4, 8, 12, 24};
    for (unsigned i = 0; i < sizeof rgb_scales / sizeof *rgb_scales; i++) probe_checker(rgb_scales[i]);
    probe_2d(24);
}

static int compare(const char *golden_path) {
    FILE *f = fopen(golden_path, "r");
    if (!f) { printf("F20-CGPROBE cannot open %s\n", golden_path); return 2; }
    static char golden[1 << 17];
    size_t glen = fread(golden, 1, sizeof golden - 1, f);
    golden[glen] = 0;
    fclose(f);
    char *gl = golden;
    char *pl = outbuf;
    int matches = 0, total = 0;
    while (*pl && *gl) {
        char *pe = strchr(pl, '\n');
        char *ge = strchr(gl, '\n');
        if (!pe || !ge) break;
        *pe = 0; *ge = 0;
        total++;
        if (strcmp(pl, gl) == 0) { matches++; printf("MATCH %s\n", pl); }
        else printf("DIFF got[%s] want[%s]\n", pl, gl);
        pl = pe + 1;
        gl = ge + 1;
    }
    printf("F20-CGPROBE matches=%d total=%d\n", matches, total);
    printf("F20-CGPROBE END\n");
    return 0;
}

int main(int argc, char **argv) {
    run_all();
    if (argc > 1) return compare(argv[1]);
    fwrite(outbuf, 1, outlen, stdout);
    printf("F20-CGPROBE END\n");
    return 0;
}
