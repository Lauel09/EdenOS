/* SPDX-License-Identifier: MPL-2.0 */
/* F60 IOSurface offscreen differential probe (CANON Phase 3, arm64).
   Same source runs on the macOS host (system IOSurface + CoreGraphics) and in
   the guest (Eden IOSurface + Onyx2D).  Each case creates a surface, renders
   through CoreGraphics straight into its locked memory, and emits a PNG
   SHA-256 of the rendered pixels plus layout/lock/seed/lookup/purgeable/
   attachment facts.  Every line is "F60 <group> <key>=<value>" and must be
   deterministic: no addresses, IDs or port names, only relations.
   Usage: F60-probe [golden]   (with golden: per-line MATCH/DIFF report)
*/
#import <IOSurface/IOSurface.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>

extern const CFStringRef kIOSurfaceIsGlobal;
extern const CFStringRef kIOSurfaceName;
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);
static char outbuf[1 << 20];
static size_t outlen;
static size_t flushed;
static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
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
    /* Unbuffered: the guest serial log must show the last line before a crash. */
    fwrite(outbuf + flushed, 1, outlen - flushed, stdout);
    fflush(stdout);
    flushed = outlen;
}

static unsigned long long fnv(const unsigned char *p, size_t n) {
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

/* F60_DEBUG builds print step markers on stderr; the gate echoes them to
   serial so the last marker before a crash names the crashing call. */
#ifdef F60_DEBUG
#define DBG(...) do { fprintf(stderr, "DBG " __VA_ARGS__); fputc('\n', stderr); fflush(stderr); } while (0)
#else
#define DBG(...) do {} while (0)
#endif

/* ---- SHA-256 ---- */
typedef struct { uint32_t h[8]; uint64_t len; unsigned char buf[64]; size_t n; } Sha;
static const uint32_t sha_k[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define ROR(x,n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha_block(Sha *s, const unsigned char *p) {
    uint32_t w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16) | ((uint32_t)p[i*4+2] << 8) | p[i*4+3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i-15],7) ^ ROR(w[i-15],18) ^ (w[i-15] >> 3);
        uint32_t s1 = ROR(w[i-2],17) ^ ROR(w[i-2],19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    a=s->h[0]; b=s->h[1]; c=s->h[2]; d=s->h[3]; e=s->h[4]; f=s->h[5]; g=s->h[6]; h=s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ROR(e,6) ^ ROR(e,11) ^ ROR(e,25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + S1 + ch + sha_k[i] + w[i];
        uint32_t S0 = ROR(a,2) ^ ROR(a,13) ^ ROR(a,22);
        uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + mj;
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    s->h[0]+=a; s->h[1]+=b; s->h[2]+=c; s->h[3]+=d;
    s->h[4]+=e; s->h[5]+=f; s->h[6]+=g; s->h[7]+=h;
}
static void sha_init(Sha *s) {
    static const uint32_t iv[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(s->h, iv, sizeof iv); s->len = 0; s->n = 0;
}
static void sha_update(Sha *s, const void *data, size_t len) {
    const unsigned char *p = data;
    s->len += len;
    while (len) {
        size_t take = 64 - s->n;
        if (take > len) take = len;
        memcpy(s->buf + s->n, p, take);
        s->n += take; p += take; len -= take;
        if (s->n == 64) { sha_block(s, s->buf); s->n = 0; }
    }
}
static void sha_final(Sha *s, unsigned char out[32]) {
    uint64_t bits = s->len * 8;
    unsigned char pad = 0x80;
    sha_update(s, &pad, 1);
    unsigned char z = 0;
    while (s->n != 56) sha_update(s, &z, 1);
    unsigned char lb[8];
    for (int i = 0; i < 8; i++) lb[i] = (unsigned char)(bits >> (56 - i * 8));
    sha_update(s, lb, 8);
    for (int i = 0; i < 8; i++) {
        out[i*4] = (unsigned char)(s->h[i] >> 24); out[i*4+1] = (unsigned char)(s->h[i] >> 16);
        out[i*4+2] = (unsigned char)(s->h[i] >> 8); out[i*4+3] = (unsigned char)s->h[i];
    }
}

/* ---- minimal deterministic PNG (filter 0, stored deflate) ---- */
typedef struct { unsigned char *p; size_t n, cap; } Buf;
static void buf_put(Buf *b, const void *d, size_t n) {
    if (b->n + n > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 4096;
        while (nc < b->n + n) nc *= 2;
        b->p = realloc(b->p, nc); b->cap = nc;
    }
    memcpy(b->p + b->n, d, n); b->n += n;
}
static void buf_be32(Buf *b, uint32_t v) {
    unsigned char x[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v};
    buf_put(b, x, 4);
}
static uint32_t crc32(const unsigned char *p, size_t n) {
    static uint32_t tab[256]; static int init = 0;
    if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1; tab[i] = c; } init = 1; }
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; i++) c = tab[(c ^ p[i]) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}
static void png_chunk(Buf *b, const char *type, const unsigned char *data, size_t n) {
    buf_be32(b, (uint32_t)n);
    size_t start = b->n;
    buf_put(b, type, 4);
    if (n) buf_put(b, data, n);
    buf_be32(b, crc32(b->p + start, n + 4));
}
static uint32_t adler32(const unsigned char *p, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; i++) { a = (a + p[i]) % 65521; b = (b + a) % 65521; }
    return (b << 16) | a;
}
/* rows: height rows of width*channels bytes, tightly packed */
static void png_build(Buf *out, int width, int height, int colorType, int channels, const unsigned char *rows, size_t rowBytes) {
    static const unsigned char sig[8] = {137,80,78,71,13,10,26,10};
    buf_put(out, sig, 8);
    unsigned char ihdr[13];
    ihdr[0] = (unsigned char)(width >> 24); ihdr[1] = (unsigned char)(width >> 16); ihdr[2] = (unsigned char)(width >> 8); ihdr[3] = (unsigned char)width;
    ihdr[4] = (unsigned char)(height >> 24); ihdr[5] = (unsigned char)(height >> 16); ihdr[6] = (unsigned char)(height >> 8); ihdr[7] = (unsigned char)height;
    ihdr[8] = 8; ihdr[9] = (unsigned char)colorType; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    png_chunk(out, "IHDR", ihdr, sizeof ihdr);
    size_t rawLen = (size_t)height * (1 + (size_t)width * channels);
    unsigned char *raw = malloc(rawLen);
    for (int y = 0; y < height; y++) {
        raw[(size_t)y * (1 + (size_t)width * channels)] = 0;
        memcpy(raw + (size_t)y * (1 + (size_t)width * channels) + 1, rows + (size_t)y * rowBytes, (size_t)width * channels);
    }
    Buf z = {0};
    unsigned char zh[2] = {0x78, 0x01};
    buf_put(&z, zh, 2);
    size_t off = 0;
    do {
        size_t take = rawLen - off > 65535 ? 65535 : rawLen - off;
        unsigned char hdr[5] = {off + take == rawLen ? 1 : 0, (unsigned char)take, (unsigned char)(take >> 8),
                               (unsigned char)~take, (unsigned char)(~take >> 8)};
        buf_put(&z, hdr, 5);
        buf_put(&z, raw + off, take);
        off += take;
    } while (off < rawLen);
    uint32_t ad = adler32(raw, rawLen);
    unsigned char ab[4] = {(unsigned char)(ad >> 24), (unsigned char)(ad >> 16), (unsigned char)(ad >> 8), (unsigned char)ad};
    buf_put(&z, ab, 4);
    png_chunk(out, "IDAT", z.p, z.n);
    png_chunk(out, "IEND", NULL, 0);
    free(z.p); free(raw);
}
/* SHA-256 of a valid PNG holding the pixels */
static void png_sha(const unsigned char *rows, size_t rowBytes, int width, int height, int colorType, int channels, char hex[65]) {
    Buf b = {0};
    png_build(&b, width, height, colorType, channels, rows, rowBytes);
    Sha s; sha_init(&s); sha_update(&s, b.p, b.n); unsigned char d[32]; sha_final(&s, d);
    for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", d[i]);
    hex[64] = 0;
    free(b.p);
}

/* ---- IOSurface helpers ---- */
static CFMutableDictionaryRef dict_new(void) {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static void dict_int(CFMutableDictionaryRef d, CFStringRef k, long long v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
    if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); }
}
static void dict_bool(CFMutableDictionaryRef d, CFStringRef k, int v) {
    CFDictionarySetValue(d, k, v ? kCFBooleanTrue : kCFBooleanFalse);
}
static void dict_str(CFMutableDictionaryRef d, CFStringRef k, const char *v) {
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, v, kCFStringEncodingUTF8);
    if (s) { CFDictionarySetValue(d, k, s); CFRelease(s); }
}
static CFMutableDictionaryRef plane_dict(size_t w, size_t h, size_t bpe, long long bpr, long long off, long long size) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfacePlaneWidth, (long long)w);
    dict_int(d, kIOSurfacePlaneHeight, (long long)h);
    dict_int(d, kIOSurfacePlaneBytesPerElement, (long long)bpe);
    if (bpr >= 0) dict_int(d, kIOSurfacePlaneBytesPerRow, bpr);
    if (off >= 0) dict_int(d, kIOSurfacePlaneOffset, off);
    if (size >= 0) dict_int(d, kIOSurfacePlaneSize, size);
    return d;
}

/* ---- deterministic scenes ---- */
static CGImageRef test_image(void) {
    static const unsigned char px[4 * 4 * 4] = {
        255,0,0,255,   0,255,0,255,   0,0,255,255,   255,255,255,255,
        0,0,0,255,    128,64,32,255, 32,64,128,255, 200,200,0,255,
        255,0,255,255, 0,255,255,255, 64,0,64,255,   0,128,0,255,
        10,20,30,255,  40,50,60,255,  70,80,90,255,  250,240,230,255};
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, px, sizeof px, NULL);
    CGImageRef im = CGImageCreate(4, 4, 8, 32, 16, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                 dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return im;
}
static void draw_rgb(CGContextRef ctx, int w, int h) {
    CGContextSetRGBFillColor(ctx, 0.10, 0.20, 0.30, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
    CGContextSetRGBFillColor(ctx, 0.90, 0.20, 0.10, 0.75);
    CGContextFillRect(ctx, CGRectMake(1, 2, w / 2, h / 3));
    CGContextSetRGBFillColor(ctx, 0.10, 0.80, 0.40, 0.50);
    CGContextFillRect(ctx, CGRectMake(w / 3, h / 4, w / 2, h / 2));
    CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, 1));
    CGContextFillRect(ctx, CGRectMake(0, h - 1, w, 1));
    CGContextFillRect(ctx, CGRectMake(0, 0, 1, h));
    CGContextFillRect(ctx, CGRectMake(w - 1, 0, 1, h));
    CGImageRef im = test_image();
    CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
    CGContextDrawImage(ctx, CGRectMake(2, 2, 4, 4), im);
    CGContextDrawImage(ctx, CGRectMake(w / 2, h / 2, 8, 8), im);
    CGImageRelease(im);
}
static void draw_gray(CGContextRef ctx, int w, int h) {
    CGContextSetGrayFillColor(ctx, 0.15, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
    CGContextSetGrayFillColor(ctx, 0.85, 1.0);
    CGContextFillRect(ctx, CGRectMake(1, 1, w / 2, h / 2));
    CGContextSetGrayFillColor(ctx, 0.40, 1.0);
    CGContextFillRect(ctx, CGRectMake(w / 3, h / 3, w / 2, h / 2));
    CGContextSetGrayFillColor(ctx, 1.0, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, 1));
    CGContextFillRect(ctx, CGRectMake(0, h - 1, w, 1));
    CGContextSetGrayFillColor(ctx, 0.7, 1.0);
    for (int x = 0; x < w; x += 3) CGContextFillRect(ctx, CGRectMake(x, h / 2, 1, h / 2));
}

/* ---- groups ---- */
struct BCase { const char *name; int w, h, bpr, offset; };

static void group_bgra(void) {
    static const struct BCase cases[] = {
        {"b0", 16, 8, 0, 0}, {"b1", 37, 23, 0, 0}, {"b2", 64, 64, 320, 0},
        {"b3", 1, 1, 256, 0}, {"b4", 33, 17, 256, 128}, {"b5", 8, 8, 0, 64},
    };
    for (unsigned ci = 0; ci < sizeof cases / sizeof *cases; ci++) {
        const struct BCase *c = &cases[ci];
        DBG("bgra %s begin", c->name);
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, c->w);
        dict_int(d, kIOSurfaceHeight, c->h);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        if (c->bpr) dict_int(d, kIOSurfaceBytesPerRow, c->bpr);
        if (c->offset) dict_int(d, kIOSurfaceOffset, c->offset);
        dict_str(d, kIOSurfaceName, "F60");
        DBG("bgra %s props", c->name);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        DBG("bgra %s create=%d", c->name, s != NULL);
        emit("F60 c %s-created=%d\n", c->name, s != NULL);
        if (!s) continue;
        size_t w = IOSurfaceGetWidth(s), h = IOSurfaceGetHeight(s), bpr = IOSurfaceGetBytesPerRow(s);
        emit("F60 c %s-w=%zu h=%zu bpr=%zu bpe=%zu planes=%zu fmt=%c%c%c%c\n", c->name, w, h, bpr,
             IOSurfaceGetBytesPerElement(s), IOSurfaceGetPlaneCount(s),
             (int)(IOSurfaceGetPixelFormat(s) >> 24) & 0xff, (int)(IOSurfaceGetPixelFormat(s) >> 16) & 0xff,
             (int)(IOSurfaceGetPixelFormat(s) >> 8) & 0xff, (int)IOSurfaceGetPixelFormat(s) & 0xff);
        emit("F60 c %s-room=%d base-align=%d pl0off=%zu\n", c->name,
             IOSurfaceGetAllocSize(s) >= (size_t)c->offset + bpr * h,
             (int)(((uintptr_t)IOSurfaceGetBaseAddress(s)) & 0xfff) == (int)(IOSurfaceGetOffsetOfPlane(s, 0) & 0xfff),
             IOSurfaceGetOffsetOfPlane(s, 0));
        unsigned char *base = IOSurfaceGetBaseAddress(s);
        DBG("bgra %s base=%d", c->name, base != NULL);
        if (!base) { emit("F60 c %s-base=0\n", c->name); CFRelease(s); continue; }
        memset(base, 0xa5, bpr * h);
        DBG("bgra %s memset", c->name);
        uint32_t seed0 = IOSurfaceGetSeed(s), seedl = 0, seedu = 0;
        kern_return_t lk = IOSurfaceLock(s, 0, &seedl);
        DBG("bgra %s lock=%d", c->name, lk == 0);
        CGContextRef ctx = CGBitmapContextCreate(base, w, h, 8, bpr, CGColorSpaceCreateDeviceRGB(),
            kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        DBG("bgra %s ctx=%d", c->name, ctx != NULL);
        emit("F60 r %s-lock=%d ctx=%d seed-l=%u\n", c->name, lk == 0, ctx != NULL, seedl - seed0);
        if (ctx) {
            draw_rgb(ctx, (int)w, (int)h);
            CGContextRelease(ctx);
        }
        DBG("bgra %s draw", c->name);
        size_t pad = 0;
        if (bpr > w * 4) pad = fnv(base + w * 4, bpr - w * 4);
        kern_return_t uk = IOSurfaceUnlock(s, 0, &seedu);
        DBG("bgra %s unlock=%d", c->name, uk == 0);
        emit("F60 r %s-unlock=%d seed-u=%u pad=%016llx\n", c->name, uk == 0, seedu - seedl, pad);
        unsigned char *rgba = malloc(w * h * 4);
        for (size_t y = 0; y < h; y++)
            for (size_t x = 0; x < w; x++) {
                unsigned char *q = base + y * bpr + x * 4, *o = rgba + (y * w + x) * 4;
                o[0] = q[2]; o[1] = q[1]; o[2] = q[0]; o[3] = q[3];
            }
        char hex[65];
        png_sha(rgba, w * 4, (int)w, (int)h, 6, 4, hex);
        emit("F60 r %s-png=%s\n", c->name, hex);
        DBG("bgra %s png", c->name);
        free(rgba);
        IOSurfaceID id = IOSurfaceGetID(s);
        IOSurfaceRef w2 = IOSurfaceLookup(id);
        emit("F60 i %s-id-nz=%d wrap=%d same-wh=%d same-fmt=%d base-eq=%d data-eq=%d\n", c->name,
             id != 0, w2 != NULL, w2 && IOSurfaceGetWidth(w2) == w && IOSurfaceGetHeight(w2) == h,
             w2 && IOSurfaceGetPixelFormat(w2) == IOSurfaceGetPixelFormat(s),
             w2 && IOSurfaceGetBaseAddress(w2) == base,
             w2 && memcmp(IOSurfaceGetBaseAddress(w2), base, bpr * h) == 0);
        emit("F60 i %s-lookup0=%d lookup-huge=%d\n", c->name,
             IOSurfaceLookup(0) == NULL, IOSurfaceLookup(0x7ffffff0u) == NULL);
        if (w2) CFRelease(w2);
        DBG("bgra %s lookup", c->name);
        CFRelease(s);
    }
}

static void group_planar(void) {
    for (int variant = 0; variant < 2; variant++) {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 32);
        dict_int(d, kIOSurfaceHeight, 16);
        dict_int(d, kIOSurfacePixelFormat, '420f');
        CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (variant == 0) {
            CFMutableDictionaryRef p0 = plane_dict(32, 16, 1, -1, -1, -1);
            CFMutableDictionaryRef p1 = plane_dict(16, 8, 2, -1, -1, -1);
            CFArrayAppendValue(planes, p0); CFArrayAppendValue(planes, p1);
            CFRelease(p0); CFRelease(p1);
        } else {
            CFMutableDictionaryRef p0 = plane_dict(32, 16, 1, 64, 0, 64 * 16);
            CFMutableDictionaryRef p1 = plane_dict(16, 8, 2, 64, 4096, 64 * 8);
            CFArrayAppendValue(planes, p0); CFArrayAppendValue(planes, p1);
            CFRelease(p0); CFRelease(p1);
        }
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        CFRelease(planes);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F60 p v%d-created=%d\n", variant, s != NULL);
        if (!s) continue;
        size_t n = IOSurfaceGetPlaneCount(s);
        emit("F60 p v%d-planes=%zu topw=%zu toph=%zu topbpr=%zu\n", variant, n, IOSurfaceGetWidth(s),
             IOSurfaceGetHeight(s), IOSurfaceGetBytesPerRow(s));
        unsigned char *b0 = IOSurfaceGetBaseAddressOfPlane(s, 0);
        for (size_t i = 0; i < n; i++) {
            unsigned char *bp = IOSurfaceGetBaseAddressOfPlane(s, i);
            emit("F60 p v%d-pl%zu-w=%zu h=%zu bpe=%zu bpr=%zu off=%zu sz=%zu base-rel=%ld nz=%d\n", variant, i,
                 IOSurfaceGetWidthOfPlane(s, i), IOSurfaceGetHeightOfPlane(s, i), IOSurfaceGetBytesPerElementOfPlane(s, i),
                 IOSurfaceGetBytesPerRowOfPlane(s, i), IOSurfaceGetOffsetOfPlane(s, i), IOSurfaceGetSizeOfPlane(s, i),
                 (long)(bp - b0), bp != NULL);
        }
        uint32_t seedl = 0, seedu = 0;
        kern_return_t lk = IOSurfaceLock(s, 0, &seedl);
        size_t bpr0 = IOSurfaceGetBytesPerRowOfPlane(s, 0), bpr1 = IOSurfaceGetBytesPerRowOfPlane(s, 1);
        memset(b0, 0xa5, bpr0 * 16);
        unsigned char *b1 = IOSurfaceGetBaseAddressOfPlane(s, 1);
        memset(b1, 0xa5, bpr1 * 8);
        CGContextRef c0 = CGBitmapContextCreate(b0, 32, 16, 8, bpr0, CGColorSpaceCreateDeviceGray(), kCGImageAlphaNone);
        CGContextRef c1 = CGBitmapContextCreate(b1, 32, 8, 8, bpr1, CGColorSpaceCreateDeviceGray(), kCGImageAlphaNone);
        emit("F60 p v%d-lock=%d ctx0=%d ctx1=%d\n", variant, lk == 0, c0 != NULL, c1 != NULL);
        if (c0) { draw_gray(c0, 32, 16); CGContextRelease(c0); }
        if (c1) { draw_gray(c1, 32, 8); CGContextRelease(c1); }
        kern_return_t uk = IOSurfaceUnlock(s, 0, &seedu);
        char hex0[65], hex1[65];
        png_sha(b0, bpr0, 32, 16, 0, 1, hex0);
        png_sha(b1, bpr1, 32, 8, 0, 1, hex1);
        emit("F60 p v%d-unlock=%d seed=%u png0=%s png1=%s\n", variant, uk == 0, seedu - seedl, hex0, hex1);
        IOSurfaceID id = IOSurfaceGetID(s);
        IOSurfaceRef w2 = IOSurfaceLookup(id);
        emit("F60 p v%d-wrap=%d base0-eq=%d base1-eq=%d\n", variant, w2 != NULL,
             w2 && IOSurfaceGetBaseAddressOfPlane(w2, 0) == b0,
             w2 && IOSurfaceGetBaseAddressOfPlane(w2, 1) == b1);
        if (w2) CFRelease(w2);
        CFRelease(s);
    }
}

static void group_lock(void) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, 16);
    dict_int(d, kIOSurfaceHeight, 16);
    dict_int(d, kIOSurfacePixelFormat, 'BGRA');
    dict_int(d, kIOSurfaceBytesPerElement, 4);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    emit("F60 k created=%d\n", s != NULL);
    if (!s) return;
    uint32_t a = 0, b = 0, c = 0, e = 0, f = 0, g2 = 0, h = 0;
    uint32_t s0 = IOSurfaceGetSeed(s);
    int r;
    r = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &a);
    emit("F60 k lock-ro=%d d=%u\n", r == 0, a - s0);
    r = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &b);
    emit("F60 k unlock-ro=%d d=%u\n", r == 0, b - a);
    r = IOSurfaceLock(s, 0, &c);
    emit("F60 k lock-rw1=%d d=%u\n", r == 0, c - b);
    r = IOSurfaceLock(s, 0, &e);
    emit("F60 k lock-rw2=%d d=%u\n", r == 0, e - c);
    r = IOSurfaceUnlock(s, 0, &f);
    emit("F60 k unlock-rw2=%d d=%u\n", r == 0, f - e);
    r = IOSurfaceUnlock(s, 0, &g2);
    emit("F60 k unlock-rw1=%d d=%u\n", r == 0, g2 - f);
    r = IOSurfaceUnlock(s, 0, &h);
    emit("F60 k unlock-none=0x%x d=%u\n", (unsigned)r, h - g2);
    r = IOSurfaceLock(s, 0, NULL);
    emit("F60 k lock-nullseed=%d\n", r == 0);
    r = IOSurfaceUnlock(s, 0, NULL);
    emit("F60 k unlock-nullseed=%d\n", r == 0);
    r = IOSurfaceLock(s, kIOSurfaceLockAvoidSync, &a);
    emit("F60 k lock-avoid=%d d=%u\n", r == 0, a - h);
    r = IOSurfaceUnlock(s, kIOSurfaceLockAvoidSync, NULL);
    emit("F60 k unlock-avoid=%d\n", r == 0);
    CFRelease(s);
}

static void group_purge(void) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, 16);
    dict_int(d, kIOSurfaceHeight, 8);
    dict_int(d, kIOSurfacePixelFormat, 'BGRA');
    dict_int(d, kIOSurfaceBytesPerElement, 4);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    emit("F60 u created=%d\n", s != NULL);
    if (!s) return;
    size_t bpr = IOSurfaceGetBytesPerRow(s), h = IOSurfaceGetHeight(s);
    unsigned char *b = IOSurfaceGetBaseAddress(s);
    for (size_t i = 0; i < bpr * h; i++) b[i] = (unsigned char)(i * 7 + 1);
    char hex[65];
    png_sha(b, 16 * 4, 16, (int)h, 6, 4, hex);
    emit("F60 u before=%s\n", hex);
    uint32_t old = 99;
    kern_return_t r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
    emit("F60 u vol=%d old=%u\n", r == 0, old);
    old = 99;
    r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F60 u empty=%d old=%u\n", r == 0, old);
    png_sha(b, 16 * 4, 16, (int)h, 6, 4, hex);
    emit("F60 u after-empty=%s\n", hex);
    old = 99;
    r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, &old);
    emit("F60 u nonvol=%d old=%u\n", r == 0, old);
    png_sha(b, 16 * 4, 16, (int)h, 6, 4, hex);
    emit("F60 u after-nonvol=%s\n", hex);
    IOSurfaceIncrementUseCount(s);
    old = 99;
    r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
    emit("F60 u empty-inuse=%d old=%u\n", r == 0, old);
    png_sha(b, 16 * 4, 16, (int)h, 6, 4, hex);
    emit("F60 u after-inuse=%s\n", hex);
    IOSurfaceDecrementUseCount(s);
    old = 99;
    r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
    emit("F60 u keep=%d old=%u\n", r == 0, old);
    old = 77;
    r = IOSurfaceSetPurgeable(s, 9, &old);
    emit("F60 u bad=0x%x old=%u\n", (unsigned)r, old);
    CFRelease(s);
}

static void group_attach(void) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, 8);
    dict_int(d, kIOSurfaceHeight, 8);
    dict_int(d, kIOSurfacePixelFormat, 'BGRA');
    dict_int(d, kIOSurfaceBytesPerElement, 4);
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    emit("F60 a created=%d\n", s != NULL);
    if (!s) return;
    IOSurfaceSetValue(s, CFSTR("k1"), CFSTR("v1"));
    CFTypeRef v = IOSurfaceCopyValue(s, CFSTR("k1"));
    emit("F60 a get-eq=%d missing=%d\n", v && CFEqual(v, CFSTR("v1")),
         IOSurfaceCopyValue(s, CFSTR("nope")) == NULL);
    if (v) CFRelease(v);
    CFDictionaryRef all = IOSurfaceCopyAllValues(s);
    emit("F60 a all-count=%lld\n", all ? (long long)CFDictionaryGetCount(all) : -1);
    if (all) CFRelease(all);
    IOSurfaceRemoveValue(s, CFSTR("k1"));
    emit("F60 a removed=%d\n", IOSurfaceCopyValue(s, CFSTR("k1")) == NULL);
    IOSurfaceID sid = IOSurfaceGetID(s);
    IOSurfaceRef w = IOSurfaceLookup(sid);
    emit("F60 a wrap=%d\n", w != NULL);
    if (w) {
        IOSurfaceSetValue(s, CFSTR("k2"), CFSTR("v2"));
        CFTypeRef cv = IOSurfaceCopyValue(w, CFSTR("k2"));
        emit("F60 a wrap-value=%d\n", cv && CFEqual(cv, CFSTR("v2")));
        if (cv) CFRelease(cv);
        IOSurfaceRemoveValue(s, CFSTR("k2"));
        cv = IOSurfaceCopyValue(w, CFSTR("k2"));
        emit("F60 a wrap-value-removed=%d\n", cv == NULL);
        if (cv) CFRelease(cv);
        CFRelease(w);
    }
    CFRelease(s);
}

static void group_global(void) {
    for (int g = 0; g < 2; g++) {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 12);
        dict_int(d, kIOSurfaceHeight, 6);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        dict_bool(d, kIOSurfaceIsGlobal, g);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F60 g g%d-created=%d\n", g, s != NULL);
        if (!s) continue;
        size_t bpr = IOSurfaceGetBytesPerRow(s);
        unsigned char *b = IOSurfaceGetBaseAddress(s);
        memset(b, g ? 0x11 : 0x22, bpr * 6);
        IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
        emit("F60 g g%d-lookup=%d data-eq=%d\n", g, w != NULL,
             w && memcmp(IOSurfaceGetBaseAddress(w), b, bpr * 6) == 0);
        if (w) {
            unsigned char *wb = IOSurfaceGetBaseAddress(w);
            wb[0] = 0x77;
            emit("F60 g g%d-shared-write=%d\n", g, b[0] == 0x77);
            CFRelease(w);
        }
        CFRelease(s);
    }
}

static int compare(const char *golden_path) {
    FILE *f = fopen(golden_path, "r");
    if (!f) { printf("F60-PROBE cannot open %s\n", golden_path); return 2; }
    static char golden[1 << 20];
    size_t glen = fread(golden, 1, sizeof golden - 1, f);
    golden[glen] = 0;
    fclose(f);
    char *gl = golden, *pl = outbuf;
    int matches = 0, total = 0;
    while (*pl && *gl) {
        char *pe = strchr(pl, '\n'), *ge = strchr(gl, '\n');
        if (!pe || !ge) break;
        *pe = 0; *ge = 0;
        total++;
        if (strcmp(pl, gl) == 0) { matches++; printf("MATCH %s\n", pl); }
        else printf("DIFF got[%s] want[%s]\n", pl, gl);
        pl = pe + 1; gl = ge + 1;
    }
    printf("F60-PROBE matches=%d total=%d\n", matches, total);
    return 0;
}

static size_t flushed;
int main(int argc, char **argv) {
    DBG("main");
    emit("F60 s begin=1\n");
    group_bgra();
    group_planar();
    group_lock();
    group_purge();
    group_attach();
    group_global();
    if (argc > 1) return compare(argv[1]);
    return 0;
}
