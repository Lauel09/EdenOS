/* SPDX-License-Identifier: MPL-2.0 */
/* F36: CoreGraphics High-interpolation probes (superset of F20's cgprobe).
   The host run writes the golden; the guest run with the golden as argv[1]
   reports per-line MATCH/DIFF. Gray samples stay away from the host
   decoder's frozen tail (the last source pixels of the last row). */
#include <CoreGraphics/CoreGraphics.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char outbuf[1 << 20];
static size_t outlen;

static void emit(const char *fmt, ...) {
    if (outlen >= sizeof outbuf - 1) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(outbuf + outlen, sizeof outbuf - outlen, fmt, ap);
    va_end(ap);
    if (n > 0) {
        outlen += (size_t)n;
        if (outlen > sizeof outbuf - 1) outlen = sizeof outbuf - 1;
    }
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
        fprintf(stderr, "f36-cgprobe: CGBitmapContextCreate(%dx%d, info=0x%x) returned NULL\n",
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

static CGImageRef rgba_image(const unsigned char *src, int w, int h) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, src, w * h * 4, NULL);
    CGImageRef im = CGImageCreate(w, h, 8, 32, w * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, dp, NULL, true,
        kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return im;
}

static void draw(CGContextRef ctx, CGImageRef im, int w, int h) {
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), im);
}

/* ---- F20 checks (unchanged shapes, so their golden lines stay identical) ---- */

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
    CGImageRef im = rgba_image(raw, 8, 8);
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
    CGImageRef im = rgba_image(raw, 2, 2);
    CGContextRef ctx = rgb_ctx(2 * s, 2 * s);
    draw(ctx, im, 2 * s, 2 * s);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    size_t stride = CGBitmapContextGetBytesPerRow(ctx);
    emit("g2d %d %016lx\n", s, fnv(b, stride * 2 * s));
    CGContextRelease(ctx);
    CGImageRelease(im);
}

/* ---- F36 checks ---- */

/* A pseudo-random 64-px row at many scales: pins the per-phase weights. */
static unsigned char random_row[64];
static void make_random_row(void) {
    unsigned s = 12345;
    for (int i = 0; i < 64; i++) { s = s * 1664525u + 1013904223u; random_row[i] = (s >> 24) & 255; }
}

static void probe_random_row(int s) {
    CGImageRef im = gray_image(random_row, 64, 1);
    int w = 64 * s;
    CGContextRef ctx = gray_ctx(w, 1);
    draw(ctx, im, w, 1);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    emit("rr %d", s);
    for (int x = 4 * s; x < 56 * s; x++) emit(" %d", b[x]);
    emit("\n");
    CGContextRelease(ctx);
    CGImageRelease(im);
}

/* Two-tone row: exact tent phases from the 8-bin table. */
static void probe_alternating(int s) {
    unsigned char src[32];
    for (int i = 0; i < 32; i++) src[i] = (i & 1) ? 255 : 0;
    CGImageRef im = gray_image(src, 32, 1);
    int w = 32 * s;
    CGContextRef ctx = gray_ctx(w, 1);
    draw(ctx, im, w, 1);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    emit("alt %d", s);
    for (int x = 2 * s; x < 10 * s; x++) emit(" %d", b[x]);
    emit("\n");
    CGContextRelease(ctx);
    CGImageRelease(im);
}

/* Long random row: the fixed-point drift over thousands of pixels pins the
   accumulator width (the short rows only pin it to >= 17 fractional bits). */
static unsigned char long_row[512];
static void probe_long(int s) {
    unsigned r = 777;
    for (int i = 0; i < 512; i++) { r = r * 1664525u + 1013904223u; long_row[i] = (r >> 24) & 255; }
    CGImageRef im = gray_image(long_row, 512, 1);
    int w = 512 * s;
    CGContextRef ctx = gray_ctx(w, 1);
    draw(ctx, im, w, 1);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    emit("lng %d", s);
    for (int x = 0; x < 5500; x++) emit(" %d", b[x]);
    emit("\n");
    CGContextRelease(ctx);
    CGImageRelease(im);
}

/* 8x8 gray at scales 3 and 5, interior block only (rows then columns are
   interpolated in that order). */
static void probe_gray2d(int s) {
    unsigned char src[64];
    unsigned r = 999;
    for (int i = 0; i < 64; i++) { r = r * 1664525u + 1013904223u; src[i] = (r >> 24) & 255; }
    CGImageRef im = gray_image(src, 8, 8);
    int w = 8 * s;
    CGContextRef ctx = gray_ctx(w, w);
    draw(ctx, im, w, w);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    size_t stride = CGBitmapContextGetBytesPerRow(ctx);
    emit("g2dgray %d", s);
    for (int y = 0; y < 6 * s; y++)
        for (int x = 0; x < 6 * s; x++) emit(" %d", b[y * stride + x]);
    emit("\n");
    CGContextRelease(ctx);
    CGImageRelease(im);
}

/* Horizontal flip at 24: the position increment truncates toward zero. */
static void probe_flip(int s) {
    unsigned char src[64];
    for (int i = 0; i < 64; i++) src[i] = i * 4;
    CGImageRef im = gray_image(src, 64, 1);
    int w = 64 * s;
    CGContextRef ctx = gray_ctx(w, 1);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextTranslateCTM(ctx, w, 0);
    CGContextScaleCTM(ctx, -1, 1);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, 1), im);
    const unsigned char *b = CGBitmapContextGetData(ctx);
    emit("flip %d %016lx", s, fnv(b + w / 2 - 12 * s, 24 * s));
    for (int k = 0; k < 8; k++) emit(" %d", b[w / 2 + k * 7]);
    emit("\n");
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
    emit("src");
    make_random_row();
    for (int i = 0; i < 64; i++) emit(" %d", random_row[i]);
    emit("\n");
    int rr_scales[] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 16, 24};
    for (unsigned i = 0; i < sizeof rr_scales / sizeof *rr_scales; i++) probe_random_row(rr_scales[i]);
    int alt_scales[] = {2, 3, 5, 8, 16};
    for (unsigned i = 0; i < sizeof alt_scales / sizeof *alt_scales; i++) probe_alternating(alt_scales[i]);
    probe_long(11);
    probe_gray2d(3);
    probe_gray2d(5);
    probe_flip(24);
}

static int compare(const char *golden_path) {
    FILE *f = fopen(golden_path, "r");
    if (!f) { printf("F36-CGPROBE cannot open %s\n", golden_path); return 2; }
    static char golden[1 << 20];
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
    printf("F36-CGPROBE matches=%d total=%d\n", matches, total);
    printf("F36-CGPROBE END\n");
    return 0;
}

int main(int argc, char **argv) {
    run_all();
    if (argc > 1) return compare(argv[1]);
    fwrite(outbuf, 1, outlen, stdout);
    printf("F36-CGPROBE END\n");
    return 0;
}
