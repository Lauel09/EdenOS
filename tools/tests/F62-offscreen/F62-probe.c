/* SPDX-License-Identifier: MPL-2.0 */
/* F62 IOSurface offscreen differential probe (CANON Phase 3, arm64).
   Breadth 2 after F60: cross-process sharing through the kernel registry
   (fork/exec child looks the surface up by ID), remaining pixel formats and
   plane layouts (10-bit, 420v/420f, sRGB vs linear, odd rowbytes), CGImage
   interop round-trips, seed/ID/use-count edges, purgeable-with-contents
   transitions and public-API breadth.  Same source runs on the macOS host
   (system IOSurface + CoreGraphics) and in the guest (Eden IOSurface +
   Onyx2D).  Every line is "F62 <group> <key>=<value>" and deterministic: no
   addresses, IDs or port names, only relations and fixed layout numbers.
   Usage: F62-probe [golden]   (with golden: per-line MATCH/DIFF report)
*/
#import <IOSurface/IOSurface.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/wait.h>
#include <mach-o/dyld.h>

extern const CFStringRef kIOSurfaceIsGlobal;
extern const CFStringRef kIOSurfaceName;
extern size_t IOSurfaceGetOffsetOfPlane(IOSurfaceRef, size_t);
extern size_t IOSurfaceGetSizeOfPlane(IOSurfaceRef, size_t);
extern void IOSurfaceGetExtendedPixelsOfPlane(IOSurfaceRef, size_t, uint32_t *, uint32_t *, uint32_t *, uint32_t *);
extern int IOSurfaceGetCacheMode(IOSurfaceRef);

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
static void sha_hex(const void *p, size_t n, char hex[65]) {
    Sha s; sha_init(&s); sha_update(&s, p, n); unsigned char d[32]; sha_final(&s, d);
    for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", d[i]);
    hex[64] = 0;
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
static void png_sha(const unsigned char *rows, size_t rowBytes, int width, int height, int colorType, int channels, char hex[65]) {
    Buf b = {0};
    png_build(&b, width, height, colorType, channels, rows, rowBytes);
    sha_hex(b.p, b.n, hex);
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
static void dict_arr_int(CFMutableDictionaryRef d, CFStringRef k, const long long *v, size_t n) {
    CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    for (size_t i = 0; i < n; i++) {
        CFNumberRef x = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v[i]);
        if (x) { CFArrayAppendValue(a, x); CFRelease(x); }
    }
    CFDictionarySetValue(d, k, a);
    CFRelease(a);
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
static IOSurfaceRef mk_surface(int w, int h, uint32_t fmt, int bpe, int planes, int global) {
    CFMutableDictionaryRef d = dict_new();
    dict_int(d, kIOSurfaceWidth, w);
    dict_int(d, kIOSurfaceHeight, h);
    dict_int(d, kIOSurfacePixelFormat, fmt);
    dict_int(d, kIOSurfaceBytesPerElement, bpe);
    dict_bool(d, kIOSurfaceIsGlobal, global);
    dict_str(d, kIOSurfaceName, "F62");
    if (planes) {
        CFMutableArrayRef a = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < planes; i++) {
            CFMutableDictionaryRef p = plane_dict(i == 0 ? (size_t)w : (size_t)((w + 1) / 2),
                i == 0 ? (size_t)h : (size_t)((h + 1) / 2), i == 0 ? 1 : 2, -1, -1, -1);
            CFArrayAppendValue(a, p);
            CFRelease(p);
        }
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, a);
        CFRelease(a);
    }
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    return s;
}
static void dump_top(const char *tag, IOSurfaceRef s) {
    uint32_t pf = IOSurfaceGetPixelFormat(s);
    emit("F62 %s w=%zu h=%zu bpe=%zu bpr=%zu fmt=%c%c%c%c planes=%zu alloc=%zu sub=%d\n", tag,
         IOSurfaceGetWidth(s), IOSurfaceGetHeight(s), IOSurfaceGetBytesPerElement(s), IOSurfaceGetBytesPerRow(s),
         (int)(pf >> 24) & 0xff, (int)(pf >> 16) & 0xff, (int)(pf >> 8) & 0xff, (int)pf & 0xff,
         IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s), (int)IOSurfaceGetSubsampling(s));
}
static void dump_planes(const char *tag, IOSurfaceRef s) {
    unsigned char *b0 = IOSurfaceGetBaseAddressOfPlane(s, 0);
    size_t n = IOSurfaceGetPlaneCount(s);
    for (size_t i = 0; i < n; i++) {
        unsigned char *bp = IOSurfaceGetBaseAddressOfPlane(s, i);
        emit("F62 %s pl%zu w=%zu h=%zu bpe=%zu bpr=%zu off=%zu sz=%zu rel=%ld nz=%d\n", tag, i,
             IOSurfaceGetWidthOfPlane(s, i), IOSurfaceGetHeightOfPlane(s, i), IOSurfaceGetBytesPerElementOfPlane(s, i),
             IOSurfaceGetBytesPerRowOfPlane(s, i), IOSurfaceGetOffsetOfPlane(s, i), IOSurfaceGetSizeOfPlane(s, i),
             b0 && bp ? (long)(bp - b0) : -1, bp != NULL);
    }
}
static void dump_components(const char *tag, IOSurfaceRef s) {
    for (size_t i = 0; i < IOSurfaceGetPlaneCount(s); i++) {
        size_t nc = IOSurfaceGetNumberOfComponentsOfPlane(s, i);
        emit("F62 %s pl%zu comps=%zu\n", tag, i, nc);
        for (size_t c = 0; c < nc; c++)
            emit("F62 %s pl%zu c%zu name=%d type=%d range=%d depth=%zu bitoff=%zu\n", tag, i, c,
                 (int)IOSurfaceGetNameOfComponentOfPlane(s, i, c), (int)IOSurfaceGetTypeOfComponentOfPlane(s, i, c),
                 (int)IOSurfaceGetRangeOfComponentOfPlane(s, i, c), IOSurfaceGetBitDepthOfComponentOfPlane(s, i, c),
                 IOSurfaceGetBitOffsetOfComponentOfPlane(s, i, c));
    }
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

/* ---- cross-process child: fork/exec helper, output piped back ---- */
static int exe_path(char *buf, size_t n) {
    uint32_t sz = (uint32_t)n;
    if (_NSGetExecutablePath(buf, &sz) != 0) return -1;
    char real[1024];
    if (!realpath(buf, real)) return -1;
    snprintf(buf, n, "%s", real);
    return 0;
}
static int run_child(const char *cse, IOSurfaceID sid) {
    int fds[2];
    if (pipe(fds) != 0) return -1;
    char idbuf[32];
    snprintf(idbuf, sizeof idbuf, "%u", (unsigned)sid);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fds[1], 1);
        close(fds[0]); close(fds[1]);
        char exe[1024];
        if (exe_path(exe, sizeof exe) != 0) _exit(127);
        execl(exe, exe, "child", cse, idbuf, (char *)NULL);
        _exit(127);
    }
    close(fds[1]);
    FILE *f = fdopen(fds[0], "r");
    char line[512];
    while (f && fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        if (n && line[n-1] == '\n') line[n-1] = 0;
        emit("F62 x child %s\n", line);
    }
    if (f) fclose(f);
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
static int child_main(const char *cse, const char *idstr) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    IOSurfaceID id = (IOSurfaceID)strtoul(idstr, NULL, 10);
    IOSurfaceRef s = IOSurfaceLookup(id);
    printf("%s lookup=%d\n", cse, s != NULL);
    if (!s) return 0;
    printf("%s id-eq=%d\n", cse, IOSurfaceGetID(s) == id);
    printf("%s w=%zu h=%zu bpe=%zu bpr=%zu planes=%zu alloc=%zu\n", cse,
           IOSurfaceGetWidth(s), IOSurfaceGetHeight(s), IOSurfaceGetBytesPerElement(s),
           IOSurfaceGetBytesPerRow(s), IOSurfaceGetPlaneCount(s), IOSurfaceGetAllocSize(s));
    unsigned char *b0 = IOSurfaceGetBaseAddressOfPlane(s, 0);
    for (size_t i = 0; i < IOSurfaceGetPlaneCount(s); i++) {
        unsigned char *bp = IOSurfaceGetBaseAddressOfPlane(s, i);
        printf("%s pl%zu w=%zu h=%zu bpe=%zu bpr=%zu off=%zu sz=%zu rel=%ld nz=%d\n", cse, i,
               IOSurfaceGetWidthOfPlane(s, i), IOSurfaceGetHeightOfPlane(s, i), IOSurfaceGetBytesPerElementOfPlane(s, i),
               IOSurfaceGetBytesPerRowOfPlane(s, i), IOSurfaceGetOffsetOfPlane(s, i), IOSurfaceGetSizeOfPlane(s, i),
               b0 && bp ? (long)(bp - b0) : -1, bp != NULL);
    }
    CFTypeRef v = IOSurfaceCopyValue(s, CFSTR("xk"));
    printf("%s attach=%d\n", cse, v && CFEqual(v, CFSTR("xv")));
    if (v) CFRelease(v);
    printf("%s seed=%u\n", cse, IOSurfaceGetSeed(s));
    uint32_t sd = 0;
    kern_return_t kr = IOSurfaceLock(s, 0, &sd);
    printf("%s lock=%d seed=%u\n", cse, kr == 0, sd);
    if (kr == 0) {
        unsigned char *b = IOSurfaceGetBaseAddress(s);
        printf("%s fnv=%016llx\n", cse, fnv(b, IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s)));
        b[0] ^= 0xff;
        uint32_t us = 0;
        IOSurfaceUnlock(s, 0, &us);
        printf("%s unlock-seed=%u\n", cse, us);
    }
    IOSurfaceSetValue(s, CFSTR("ck"), CFSTR("cv"));
    CFRelease(s);
    return 0;
}

/* ---- groups ---- */
static void group_xproc(void) {
    /* x0: planar global surface shared with an exec'd child */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 32);
        dict_int(d, kIOSurfaceHeight, 16);
        dict_int(d, kIOSurfacePixelFormat, '420f');
        dict_bool(d, kIOSurfaceIsGlobal, 1);
        CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = plane_dict(32, 16, 1, -1, -1, -1);
        CFMutableDictionaryRef p1 = plane_dict(16, 8, 2, -1, -1, -1);
        CFArrayAppendValue(planes, p0); CFArrayAppendValue(planes, p1);
        CFRelease(p0); CFRelease(p1);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        CFRelease(planes);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 x x0 created=%d\n", s != NULL);
        if (s) {
            dump_top("x x0 top", s);
            dump_planes("x x0", s);
            unsigned char *b = IOSurfaceGetBaseAddressOfPlane(s, 0);
            size_t n = IOSurfaceGetBytesPerRowOfPlane(s, 0) * 16;
            for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(i * 3 + 1);
            unsigned char *b1 = IOSurfaceGetBaseAddressOfPlane(s, 1);
            n = IOSurfaceGetBytesPerRowOfPlane(s, 1) * 8;
            for (size_t i = 0; i < n; i++) b1[i] = (unsigned char)(i * 5 + 2);
            IOSurfaceSetValue(s, CFSTR("xk"), CFSTR("xv"));
            uint32_t sd = 0;
            kern_return_t lk = IOSurfaceLock(s, 0, &sd);
            emit("F62 x x0 lock=%d seed=%u\n", lk == 0, sd);
            int rc = run_child("x0", IOSurfaceGetID(s));
            emit("F62 x x0 childrc=%d\n", rc);
            emit("F62 x x0 parent-seed=%u b0=%02x\n", IOSurfaceGetSeed(s), b[0]);
            CFTypeRef cv = IOSurfaceCopyValue(s, CFSTR("ck"));
            emit("F62 x x0 parent-ck=%d\n", cv && CFEqual(cv, CFSTR("cv")));
            if (cv) CFRelease(cv);
            uint32_t us = 0;
            IOSurfaceUnlock(s, 0, &us);
            emit("F62 x x0 unlock-seed=%u\n", us);
            CFRelease(s);
        }
    }
    /* x1: non-planar global surface with an explicit offset and attachment */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 33);
        dict_int(d, kIOSurfaceHeight, 17);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        dict_int(d, kIOSurfaceBytesPerRow, 256);
        dict_int(d, kIOSurfaceOffset, 128);
        dict_bool(d, kIOSurfaceIsGlobal, 1);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 x x1 created=%d\n", s != NULL);
        if (s) {
            dump_top("x x1 top", s);
            emit("F62 x x1 pl0 off=%zu bpr=%zu base-rel=%ld\n", IOSurfaceGetOffsetOfPlane(s, 0),
                 IOSurfaceGetBytesPerRowOfPlane(s, 0),
                 IOSurfaceGetBaseAddressOfPlane(s, 0) && IOSurfaceGetBaseAddress(s)
                     ? (long)(IOSurfaceGetBaseAddressOfPlane(s, 0) - IOSurfaceGetBaseAddress(s)) : -1);
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            size_t n = IOSurfaceGetBytesPerRow(s) * IOSurfaceGetHeight(s);
            for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(i * 11 + 7);
            IOSurfaceSetValue(s, CFSTR("xk"), CFSTR("xv"));
            int rc = run_child("x1", IOSurfaceGetID(s));
            emit("F62 x x1 childrc=%d\n", rc);
            emit("F62 x x1 parent-seed=%u b0=%02x\n", IOSurfaceGetSeed(s), b[0]);
            CFTypeRef cv = IOSurfaceCopyValue(s, CFSTR("ck"));
            emit("F62 x x1 parent-ck=%d\n", cv && CFEqual(cv, CFSTR("cv")));
            if (cv) CFRelease(cv);
            CFRelease(s);
        }
    }
    /* x2: a non-global surface is not visible to another process */
    {
        IOSurfaceRef s = mk_surface(8, 8, 'BGRA', 4, 0, 0);
        emit("F62 x x2 created=%d\n", s != NULL);
        if (s) {
            int rc = run_child("ng", IOSurfaceGetID(s));
            emit("F62 x x2 childrc=%d\n", rc);
            CFRelease(s);
        }
    }
}

static void group_formats(void) {
    /* f0: 420v two planes with explicit component metadata */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 48);
        dict_int(d, kIOSurfaceHeight, 24);
        dict_int(d, kIOSurfacePixelFormat, '420v');
        dict_int(d, kIOSurfaceSubsampling, kIOSurfaceSubsampling420);
        CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = plane_dict(48, 24, 1, -1, -1, -1);
        long long comps0[1] = {8}, names0[1] = {5}, types0[1] = {1}, ranges0[1] = {1};
        dict_arr_int(p0, kIOSurfacePlaneComponentBitDepths, comps0, 1);
        dict_arr_int(p0, kIOSurfacePlaneComponentNames, names0, 1);
        dict_arr_int(p0, kIOSurfacePlaneComponentTypes, types0, 1);
        dict_arr_int(p0, kIOSurfacePlaneComponentRanges, ranges0, 1);
        CFMutableDictionaryRef p1 = plane_dict(24, 12, 2, -1, -1, -1);
        long long comps1[2] = {8, 8}, names1[2] = {7, 6}, types1[2] = {1, 1}, ranges1[2] = {1, 1};
        dict_arr_int(p1, kIOSurfacePlaneComponentBitDepths, comps1, 2);
        dict_arr_int(p1, kIOSurfacePlaneComponentNames, names1, 2);
        dict_arr_int(p1, kIOSurfacePlaneComponentTypes, types1, 2);
        dict_arr_int(p1, kIOSurfacePlaneComponentRanges, ranges1, 2);
        CFArrayAppendValue(planes, p0); CFArrayAppendValue(planes, p1);
        CFRelease(p0); CFRelease(p1);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        CFRelease(planes);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 f f0 created=%d\n", s != NULL);
        if (s) {
            dump_top("f f0 top", s);
            dump_planes("f f0", s);
            dump_components("f f0", s);
            uint32_t sd = 0, su = 0;
            kern_return_t lk = IOSurfaceLock(s, 0, &sd);
            unsigned char *b0 = IOSurfaceGetBaseAddressOfPlane(s, 0);
            unsigned char *b1 = IOSurfaceGetBaseAddressOfPlane(s, 1);
            size_t r0 = IOSurfaceGetBytesPerRowOfPlane(s, 0), r1 = IOSurfaceGetBytesPerRowOfPlane(s, 1);
            for (size_t i = 0; i < r0 * 24; i++) b0[i] = (unsigned char)(i * 13 + 3);
            for (size_t i = 0; i < r1 * 12; i++) b1[i] = (unsigned char)(i * 7 + 5);
            CGContextRef c0 = CGBitmapContextCreate(b0, 48, 24, 8, r0, CGColorSpaceCreateDeviceGray(), kCGImageAlphaNone);
            CGContextRef c1 = CGBitmapContextCreate(b1, 24, 12, 8, r1, CGColorSpaceCreateDeviceGray(), kCGImageAlphaNone);
            emit("F62 f f0 lock=%d ctx0=%d ctx1=%d seed=%u\n", lk == 0, c0 != NULL, c1 != NULL, sd);
            if (c0) { draw_gray(c0, 48, 24); CGContextRelease(c0); }
            if (c1) { draw_gray(c1, 24, 12); CGContextRelease(c1); }
            kern_return_t uk = IOSurfaceUnlock(s, 0, &su);
            char h0[65], h1[65];
            png_sha(b0, r0, 48, 24, 0, 1, h0);
            png_sha(b1, r1, 24, 12, 0, 1, h1);
            emit("F62 f f0 unlock=%d seed=%u fnv0=%016llx fnv1=%016llx png0=%s png1=%s\n", uk == 0, su,
                 fnv(b0, r0 * 24), fnv(b1, r1 * 12), h0, h1);
            CFRelease(s);
        }
    }
    /* f1: 420f without plane info (non-planar) */
    {
        IOSurfaceRef s = mk_surface(16, 8, '420f', 1, 0, 0);
        emit("F62 f f1 created=%d\n", s != NULL);
        if (s) {
            dump_top("f f1 top", s);
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            for (size_t i = 0; i < IOSurfaceGetBytesPerRow(s) * 8; i++) b[i] = (unsigned char)(i * 17 + 9);
            emit("F62 f f1 fnv=%016llx\n", fnv(b, IOSurfaceGetBytesPerRow(s) * 8));
            CFRelease(s);
        }
    }
    /* f2: 10-bit 30RGB with component metadata */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 16);
        dict_int(d, kIOSurfaceHeight, 8);
        dict_int(d, kIOSurfacePixelFormat, 'w30r');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = plane_dict(16, 8, 4, -1, -1, -1);
        long long dep[4] = {10, 10, 10, 2}, off[4] = {0, 10, 20, 30}, nm[4] = {4, 3, 2, 1}, ty[4] = {1, 1, 1, 1}, rg[4] = {1, 1, 1, 1};
        dict_arr_int(p0, kIOSurfacePlaneComponentBitDepths, dep, 4);
        dict_arr_int(p0, kIOSurfacePlaneComponentBitOffsets, off, 4);
        dict_arr_int(p0, kIOSurfacePlaneComponentNames, nm, 4);
        dict_arr_int(p0, kIOSurfacePlaneComponentTypes, ty, 4);
        dict_arr_int(p0, kIOSurfacePlaneComponentRanges, rg, 4);
        CFArrayAppendValue(planes, p0);
        CFRelease(p0);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        CFRelease(planes);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 f f2 created=%d\n", s != NULL);
        if (s) {
            dump_top("f f2 top", s);
            dump_planes("f f2", s);
            dump_components("f f2", s);
            unsigned char *b = IOSurfaceGetBaseAddressOfPlane(s, 0);
            size_t n = IOSurfaceGetBytesPerRowOfPlane(s, 0) * 8;
            for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(i * 29 + 11);
            emit("F62 f f2 fnv=%016llx\n", fnv(b, n));
            CFRelease(s);
        }
    }
    /* f3: 10-bit x420 two-plane */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 16);
        dict_int(d, kIOSurfaceHeight, 8);
        dict_int(d, kIOSurfacePixelFormat, 'x420');
        CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        CFMutableDictionaryRef p0 = plane_dict(16, 8, 2, -1, -1, -1);
        CFMutableDictionaryRef p1 = plane_dict(8, 4, 4, -1, -1, -1);
        CFArrayAppendValue(planes, p0); CFArrayAppendValue(planes, p1);
        CFRelease(p0); CFRelease(p1);
        CFDictionarySetValue(d, kIOSurfacePlaneInfo, planes);
        CFRelease(planes);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 f f3 created=%d\n", s != NULL);
        if (s) {
            dump_top("f f3 top", s);
            dump_planes("f f3", s);
            for (size_t i = 0; i < IOSurfaceGetPlaneCount(s); i++) {
                unsigned char *b = IOSurfaceGetBaseAddressOfPlane(s, i);
                size_t n = IOSurfaceGetBytesPerRowOfPlane(s, i) * IOSurfaceGetHeightOfPlane(s, i);
                for (size_t j = 0; j < n; j++) b[j] = (unsigned char)(j * 31 + (i ? 7 : 1));
                emit("F62 f f3 pl%zu fnv=%016llx\n", i, fnv(b, n));
            }
            CFRelease(s);
        }
    }
    /* f4: odd rowbytes and odd offset */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 37);
        dict_int(d, kIOSurfaceHeight, 5);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        dict_int(d, kIOSurfaceBytesPerRow, 151);
        dict_int(d, kIOSurfaceOffset, 17);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 f f4 created=%d\n", s != NULL);
        if (s) {
            dump_top("f f4 top", s);
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            size_t bpr = IOSurfaceGetBytesPerRow(s), h = IOSurfaceGetHeight(s);
            emit("F62 f f4 align=%d room=%d off0=%zu\n",
                 (int)(((uintptr_t)b & 0xfff) == (IOSurfaceGetOffsetOfPlane(s, 0) & 0xfff)),
                 IOSurfaceGetAllocSize(s) >= IOSurfaceGetOffsetOfPlane(s, 0) + bpr * h,
                 IOSurfaceGetOffsetOfPlane(s, 0));
            for (size_t y = 0; y < h; y++)
                for (size_t i = 0; i < bpr; i++) b[y * bpr + i] = (unsigned char)(y * 41 + i * 3 + 1);
            unsigned long long hpix = 1469598103934665603ULL, hpad = 1469598103934665603ULL;
            for (size_t y = 0; y < h; y++) {
                for (size_t i = 0; i < 37 * 4; i++) { hpix ^= b[y * bpr + i]; hpix *= 1099511628211ULL; }
                for (size_t i = 37 * 4; i < bpr; i++) { hpad ^= b[y * bpr + i]; hpad *= 1099511628211ULL; }
            }
            unsigned char *rgba = malloc(37 * h * 4);
            for (size_t y = 0; y < h; y++)
                for (size_t x = 0; x < 37; x++) {
                    unsigned char *q = b + y * bpr + x * 4, *o = rgba + (y * 37 + x) * 4;
                    o[0] = q[2]; o[1] = q[1]; o[2] = q[0]; o[3] = q[3];
                }
            char hex[65];
            png_sha(rgba, 37 * 4, 37, (int)h, 6, 4, hex);
            emit("F62 f f4 fnv-pix=%016llx fnv-pad=%016llx png=%s\n", hpix, hpad, hex);
            free(rgba);
            CFRelease(s);
        }
    }
    /* f5: color space and ICC attachments */
    {
        IOSurfaceRef s = mk_surface(8, 8, 'BGRA', 4, 0, 0);
        emit("F62 f f5 created=%d\n", s != NULL);
        if (s) {
            CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            CGColorSpaceRef lin = CGColorSpaceCreateWithName(kCGColorSpaceLinearSRGB);
            CFStringRef ns = srgb ? CGColorSpaceCopyName(srgb) : NULL;
            CFStringRef nl = lin ? CGColorSpaceCopyName(lin) : NULL;
            emit("F62 f f5 names=%d,%d differ=%d\n", ns != NULL, nl != NULL, ns && nl && !CFEqual(ns, nl));
            if (ns) {
                IOSurfaceSetValue(s, kIOSurfaceColorSpace, ns);
                CFTypeRef got = IOSurfaceCopyValue(s, kIOSurfaceColorSpace);
                emit("F62 f f5 srgb-roundtrip=%d\n", got && CFEqual(got, ns));
                if (got) CFRelease(got);
            }
            if (nl) {
                IOSurfaceSetValue(s, kIOSurfaceColorSpace, nl);
                IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
                CFTypeRef got = w ? IOSurfaceCopyValue(w, kIOSurfaceColorSpace) : NULL;
                emit("F62 f f5 lin-wrap=%d wrap-eq=%d\n", w != NULL, got && CFEqual(got, nl));
                if (got) CFRelease(got);
                if (w) CFRelease(w);
            }
            if (ns) CFRelease(ns);
            if (nl) CFRelease(nl);
            if (srgb) CGColorSpaceRelease(srgb);
            if (lin) CGColorSpaceRelease(lin);
            unsigned char icc[8] = {1, 2, 3, 4, 5, 6, 7, 8};
            CFDataRef iced = CFDataCreate(kCFAllocatorDefault, icc, sizeof icc);
            IOSurfaceSetValue(s, kIOSurfaceICCProfile, iced);
            CFTypeRef got = IOSurfaceCopyValue(s, kIOSurfaceICCProfile);
            emit("F62 f f5 icc-roundtrip=%d\n", got && CFEqual(got, iced));
            if (got) CFRelease(got);
            CFRelease(iced);
            CFRelease(s);
        }
    }
}

static void group_cgimage(void) {
    /* j0: CGImage created over a rendered BGRA surface round-trips */
    {
        IOSurfaceRef s = mk_surface(16, 12, 'BGRA', 4, 0, 0);
        emit("F62 j j0 created=%d\n", s != NULL);
        if (s) {
            size_t bpr = IOSurfaceGetBytesPerRow(s), w = IOSurfaceGetWidth(s), h = IOSurfaceGetHeight(s);
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            uint32_t sd = 0;
            IOSurfaceLock(s, 0, &sd);
            CGContextRef ctx = CGBitmapContextCreate(b, w, h, 8, bpr, CGColorSpaceCreateDeviceRGB(),
                kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
            emit("F62 j j0 ctx=%d\n", ctx != NULL);
            if (ctx) { draw_rgb(ctx, (int)w, (int)h); CGContextRelease(ctx); }
            IOSurfaceUnlock(s, 0, NULL);
            char hd[65];
            png_sha(b, bpr, (int)w, (int)h, 6, 4, hd);
            emit("F62 j j0 png-direct=%s\n", hd);
            CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, b, bpr * h, NULL);
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
            CGImageRef im = CGImageCreate(w, h, 8, 32, bpr, cs,
                kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little, dp, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(dp);
            CGColorSpaceRelease(cs);
            emit("F62 j j0 image=%d\n", im != NULL);
            if (im) {
                unsigned char *out = calloc(1, w * h * 4);
                CGContextRef c2 = CGBitmapContextCreate(out, w, h, 8, w * 4, CGColorSpaceCreateDeviceRGB(),
                    kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
                if (c2) { CGContextDrawImage(c2, CGRectMake(0, 0, w, h), im); CGContextRelease(c2); }
                int eq = 1;
                for (size_t y = 0; y < h; y++)
                    if (memcmp(b + y * bpr, out + y * w * 4, w * 4) != 0) eq = 0;
                char hr[65];
                png_sha(out, w * 4, (int)w, (int)h, 6, 4, hr);
                emit("F62 j j0 roundtrip-ctx=%d eq=%d png-round=%s\n", c2 != NULL, eq, hr);
                free(out);
                CGImageRelease(im);
            }
            CFRelease(s);
        }
    }
    /* j1: gray CGImage over a plane-less surface */
    {
        IOSurfaceRef s = mk_surface(32, 16, 'L008', 1, 0, 0);
        emit("F62 j j1 created=%d\n", s != NULL);
        if (s) {
            size_t bpr = IOSurfaceGetBytesPerRow(s), w = IOSurfaceGetWidth(s), h = IOSurfaceGetHeight(s);
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            IOSurfaceLock(s, 0, NULL);
            CGContextRef ctx = CGBitmapContextCreate(b, w, h, 8, bpr, CGColorSpaceCreateDeviceGray(), kCGImageAlphaNone);
            emit("F62 j j1 ctx=%d\n", ctx != NULL);
            if (ctx) { draw_gray(ctx, (int)w, (int)h); CGContextRelease(ctx); }
            IOSurfaceUnlock(s, 0, NULL);
            char hd[65];
            png_sha(b, bpr, (int)w, (int)h, 0, 1, hd);
            emit("F62 j j1 png-direct=%s\n", hd);
            CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, b, bpr * h, NULL);
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
            CGImageRef im = CGImageCreate(w, h, 8, 8, bpr, cs, kCGImageAlphaNone, dp, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(dp);
            CGColorSpaceRelease(cs);
            emit("F62 j j1 image=%d\n", im != NULL);
            if (im) {
                unsigned char *out = calloc(1, w * h);
                CGContextRef c2 = CGBitmapContextCreate(out, w, h, 8, w, CGColorSpaceCreateDeviceGray(), kCGImageAlphaNone);
                if (c2) { CGContextDrawImage(c2, CGRectMake(0, 0, w, h), im); CGContextRelease(c2); }
                int eq = 1;
                for (size_t y = 0; y < h; y++)
                    if (memcmp(b + y * bpr, out + y * w, w) != 0) eq = 0;
                char hr[65];
                png_sha(out, w, (int)w, (int)h, 0, 1, hr);
                emit("F62 j j1 roundtrip-ctx=%d eq=%d png-round=%s\n", c2 != NULL, eq, hr);
                free(out);
                CGImageRelease(im);
            }
            CFRelease(s);
        }
    }
    /* j2: CGImage over an odd-rowbytes surface */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 37);
        dict_int(d, kIOSurfaceHeight, 5);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        dict_int(d, kIOSurfaceBytesPerRow, 151);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 j j2 created=%d\n", s != NULL);
        if (s) {
            size_t bpr = IOSurfaceGetBytesPerRow(s), w = IOSurfaceGetWidth(s), h = IOSurfaceGetHeight(s);
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            for (size_t y = 0; y < h; y++)
                for (size_t i = 0; i < bpr; i++) b[y * bpr + i] = (unsigned char)(y * 23 + i * 5 + 2);
            CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, b, bpr * h, NULL);
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
            CGImageRef im = CGImageCreate(w, h, 8, 32, bpr, cs,
                kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little, dp, NULL, false, kCGRenderingIntentDefault);
            CGDataProviderRelease(dp);
            CGColorSpaceRelease(cs);
            emit("F62 j j2 image=%d\n", im != NULL);
            if (im) {
                unsigned char *out = calloc(1, w * h * 4);
                CGContextRef c2 = CGBitmapContextCreate(out, w, h, 8, w * 4, CGColorSpaceCreateDeviceRGB(),
                    kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
                if (c2) { CGContextDrawImage(c2, CGRectMake(0, 0, w, h), im); CGContextRelease(c2); }
                int eq = 1;
                for (size_t y = 0; y < h; y++)
                    if (memcmp(b + y * bpr, out + y * w * 4, w * 4) != 0) eq = 0;
                emit("F62 j j2 roundtrip-ctx=%d eq=%d\n", c2 != NULL, eq);
                free(out);
                CGImageRelease(im);
            }
            CFRelease(s);
        }
    }
}

static void group_edges(void) {
    /* e0: IDs and lookup lifetimes */
    {
        IOSurfaceRef a = mk_surface(8, 8, 'BGRA', 4, 0, 0);
        IOSurfaceRef c = mk_surface(8, 8, 'BGRA', 4, 0, 0);
        emit("F62 e e0 created=%d,%d\n", a != NULL, c != NULL);
        if (a && c) {
            IOSurfaceID ia = IOSurfaceGetID(a), ic = IOSurfaceGetID(c);
            emit("F62 e e0 id-nz=%d,%d id-diff=%d\n", ia != 0, ic != 0, ia != ic);
            IOSurfaceRef w = IOSurfaceLookup(ia);
            emit("F62 e e0 wrap=%d id-eq=%d type-eq=%d cf-eq=%d\n", w != NULL,
                 w && IOSurfaceGetID(w) == ia,
                 w && CFGetTypeID(w) == CFGetTypeID(a),
                 w && CFEqual(w, a));
            if (w) CFRelease(w);
            CFRelease(a);
            a = NULL;
            IOSurfaceRef late = IOSurfaceLookup(ia);
            emit("F62 e e0 late-lookup=%d\n", late != NULL);
            if (late) CFRelease(late);
        }
        if (a) CFRelease(a);
        if (c) CFRelease(c);
    }
    /* e1: seed across refs, read-only locks do not change it */
    {
        IOSurfaceRef s = mk_surface(8, 8, 'BGRA', 4, 0, 0);
        emit("F62 e e1 created=%d\n", s != NULL);
        if (s) {
            uint32_t s0 = IOSurfaceGetSeed(s), a = 0, b = 0, c = 0, d = 0;
            int r1 = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &a);
            int r2 = IOSurfaceLock(s, kIOSurfaceLockReadOnly, &b);
            int r3 = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &c);
            int r4 = IOSurfaceUnlock(s, kIOSurfaceLockReadOnly, &d);
            emit("F62 e e1 ro=%d,%d,%d,%d delta=%u,%u,%u,%u\n", r1 == 0, r2 == 0, r3 == 0, r4 == 0,
                 a - s0, b - a, c - b, d - c);
            IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
            emit("F62 e e1 wrap=%d seed-eq=%d\n", w != NULL, w && IOSurfaceGetSeed(w) == IOSurfaceGetSeed(s));
            uint32_t e = 0, f = 0, g = 0;
            int r5 = IOSurfaceLock(s, 0, &e);
            uint32_t ws = w ? IOSurfaceGetSeed(w) : 0;
            int r6 = IOSurfaceUnlock(s, 0, &f);
            int r7 = w ? IOSurfaceLock(w, 0, &g) : -1;
            uint32_t os = IOSurfaceGetSeed(s);
            int r8 = w ? IOSurfaceUnlock(w, 0, &g) : -1;
            emit("F62 e e1 rw=%d,%d,%d,%d seed=%u wrap-seen=%u owner-after=%u final=%u\n",
                 r5 == 0, r6 == 0, r7 == 0, r8 == 0, e, ws, os, g);
            if (w) CFRelease(w);
            CFRelease(s);
        }
    }
    /* e2: per-process use count */
    {
        IOSurfaceRef s = mk_surface(8, 8, 'BGRA', 4, 0, 0);
        emit("F62 e e2 created=%d\n", s != NULL);
        if (s) {
            IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
            emit("F62 e e2 start=%d wrap=%d inuse=%d\n", IOSurfaceGetUseCount(s), w ? IOSurfaceGetUseCount(w) : -1,
                 (int)IOSurfaceIsInUse(s));
            IOSurfaceIncrementUseCount(s);
            emit("F62 e e2 inc1=%d wrap=%d inuse=%d\n", IOSurfaceGetUseCount(s), w ? IOSurfaceGetUseCount(w) : -1,
                 (int)IOSurfaceIsInUse(s));
            IOSurfaceIncrementUseCount(w);
            emit("F62 e e2 inc2=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
            IOSurfaceDecrementUseCount(s);
            IOSurfaceDecrementUseCount(s);
            emit("F62 e e2 zero=%d inuse=%d\n", IOSurfaceGetUseCount(s), (int)IOSurfaceIsInUse(s));
            if (w) CFRelease(w);
            CFRelease(s);
        }
    }
    /* e3: NULL and invalid refs */
    {
        uint32_t seed = 99;
        emit("F62 e e3 id=%u seed=%u use=%d inuse=%d width=%zu\n", (unsigned)IOSurfaceGetID(NULL),
             IOSurfaceGetSeed(NULL), IOSurfaceGetUseCount(NULL), (int)IOSurfaceIsInUse(NULL), IOSurfaceGetWidth(NULL));
        emit("F62 e e3 lock=0x%x unlock=0x%x purge=0x%x\n", (unsigned)IOSurfaceLock(NULL, 0, &seed),
             (unsigned)IOSurfaceUnlock(NULL, 0, &seed), (unsigned)IOSurfaceSetPurgeable(NULL, 0, &seed));
    }
}

static void group_purge2(void) {
    /* q0: full state machine with contents */
    {
        IOSurfaceRef s = mk_surface(8, 4, 'BGRA', 4, 0, 0);
        emit("F62 q q0 created=%d\n", s != NULL);
        if (s) {
            size_t bpr = IOSurfaceGetBytesPerRow(s);
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            for (size_t i = 0; i < bpr * 4; i++) b[i] = (unsigned char)(i * 19 + 4);
            char hex[65];
            sha_hex(b, 8 * 4 * 4, hex);
            emit("F62 q q0 before=%s\n", hex);
            uint32_t old = 99;
            kern_return_t r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
            sha_hex(b, 8 * 4 * 4, hex);
            emit("F62 q q0 vol=%d old=%u sha=%s\n", r == 0, old, hex);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
            emit("F62 q q0 vol2=%d old=%u\n", r == 0, old);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, &old);
            sha_hex(b, 8 * 4 * 4, hex);
            emit("F62 q q0 nonvol=%d old=%u sha=%s\n", r == 0, old, hex);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
            sha_hex(b, 8 * 4 * 4, hex);
            emit("F62 q q0 empty=%d old=%u sha=%s\n", r == 0, old, hex);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
            emit("F62 q q0 vol3=%d old=%u\n", r == 0, old);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
            emit("F62 q q0 keep=%d old=%u\n", r == 0, old);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableNonVolatile, &old);
            emit("F62 q q0 nonvol2=%d old=%u\n", r == 0, old);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
            emit("F62 q q0 keep2=%d old=%u\n", r == 0, old);
            old = 77;
            r = IOSurfaceSetPurgeable(s, 9, &old);
            emit("F62 q q0 bad=0x%x old=%u\n", (unsigned)r, old);
            CFRelease(s);
        }
    }
    /* q1: purge state is surface state, visible through a lookup wrapper */
    {
        IOSurfaceRef s = mk_surface(8, 4, 'BGRA', 4, 0, 0);
        emit("F62 q q1 created=%d\n", s != NULL);
        if (s) {
            IOSurfaceRef w = IOSurfaceLookup(IOSurfaceGetID(s));
            uint32_t old = 99;
            kern_return_t r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableVolatile, &old);
            emit("F62 q q1 owner-vol=%d old=%u wrap=%d\n", r == 0, old, w != NULL);
            old = 99;
            r = IOSurfaceSetPurgeable(w, kIOSurfacePurgeableKeepCurrent, &old);
            emit("F62 q q1 wrap-keep=%d old=%u\n", r == 0, old);
            old = 99;
            r = IOSurfaceSetPurgeable(w, kIOSurfacePurgeableNonVolatile, &old);
            emit("F62 q q1 wrap-nonvol=%d old=%u\n", r == 0, old);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
            emit("F62 q q1 owner-keep=%d old=%u\n", r == 0, old);
            if (w) CFRelease(w);
            CFRelease(s);
        }
    }
    /* q2: Empty while locked */
    {
        IOSurfaceRef s = mk_surface(8, 4, 'BGRA', 4, 0, 0);
        emit("F62 q q2 created=%d\n", s != NULL);
        if (s) {
            unsigned char *b = IOSurfaceGetBaseAddress(s);
            memset(b, 0x5a, IOSurfaceGetBytesPerRow(s) * 4);
            uint32_t sd = 0, old = 99;
            int lk = IOSurfaceLock(s, 0, &sd);
            kern_return_t r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableEmpty, &old);
            emit("F62 q q2 lock=%d empty=0x%x old=%u first=%02x\n", lk == 0, (unsigned)r, old, b[0]);
            IOSurfaceUnlock(s, 0, NULL);
            old = 99;
            r = IOSurfaceSetPurgeable(s, kIOSurfacePurgeableKeepCurrent, &old);
            emit("F62 q q2 keep=0x%x old=%u first=%02x\n", (unsigned)r, old, b[0]);
            CFRelease(s);
        }
    }
}

static void group_api(void) {
    /* y0: element width/height */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 8);
        dict_int(d, kIOSurfaceHeight, 8);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        dict_int(d, kIOSurfaceElementWidth, 2);
        dict_int(d, kIOSurfaceElementHeight, 2);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 y y0 created=%d ew=%zu eh=%zu bpr=%zu\n", s != NULL,
             s ? IOSurfaceGetElementWidth(s) : 0, s ? IOSurfaceGetElementHeight(s) : 0,
             s ? IOSurfaceGetBytesPerRow(s) : 0);
        if (s) CFRelease(s);
    }
    /* y1: cache mode */
    {
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 8);
        dict_int(d, kIOSurfaceHeight, 8);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        dict_int(d, kIOSurfaceCacheMode, 0x300);
        IOSurfaceRef s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 y y1 ok300=%d mode=%d\n", s != NULL, s ? IOSurfaceGetCacheMode(s) : -1);
        if (s) CFRelease(s);
        d = dict_new();
        dict_int(d, kIOSurfaceWidth, 8);
        dict_int(d, kIOSurfaceHeight, 8);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        dict_int(d, kIOSurfaceCacheMode, 0xA00);
        s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 y y1 okA00=%d\n", s != NULL);
        if (s) CFRelease(s);
    }
    /* y2: pixel size casting */
    {
        IOSurfaceRef s = mk_surface(8, 8, 'BGRA', 4, 0, 0);
        emit("F62 y y2 default=%d\n", s ? (int)IOSurfaceAllowsPixelSizeCasting(s) : -1);
        if (s) CFRelease(s);
        CFMutableDictionaryRef d = dict_new();
        dict_int(d, kIOSurfaceWidth, 8);
        dict_int(d, kIOSurfaceHeight, 8);
        dict_int(d, kIOSurfacePixelFormat, 'BGRA');
        dict_int(d, kIOSurfaceBytesPerElement, 4);
        dict_bool(d, kIOSurfacePixelSizeCastingAllowed, 0);
        s = IOSurfaceCreate(d);
        CFRelease(d);
        emit("F62 y y2 false=%d\n", s ? (int)IOSurfaceAllowsPixelSizeCasting(s) : -1);
        if (s) CFRelease(s);
    }
    /* y3: mach port round-trip in-process */
    {
        IOSurfaceRef s = mk_surface(8, 8, 'BGRA', 4, 0, 0);
        emit("F62 y y3 created=%d\n", s != NULL);
        if (s) {
            mach_port_t p = IOSurfaceCreateMachPort(s);
            IOSurfaceRef w = p ? IOSurfaceLookupFromMachPort(p) : NULL;
            emit("F62 y y3 port-nz=%d wrap=%d id-eq=%d null=%d\n", p != MACH_PORT_NULL, w != NULL,
                 w && IOSurfaceGetID(w) == IOSurfaceGetID(s),
                 IOSurfaceLookupFromMachPort(MACH_PORT_NULL) == NULL);
            if (w) CFRelease(w);
            if (p) mach_port_deallocate(mach_task_self(), p);
            CFRelease(s);
        }
    }
    /* y4: alignment relations, not machine values */
    {
        CFStringRef keys[3] = {kIOSurfaceBytesPerRow, kIOSurfaceOffset, kIOSurfaceWidth};
        for (int i = 0; i < 3; i++) {
            size_t a = IOSurfaceGetPropertyAlignment(keys[i]);
            size_t v = IOSurfaceAlignProperty(keys[i], 123);
            emit("F62 y y4 k%d pow2=%d ge=%d mult=%d maxnz=%d\n", i,
                 a && !(a & (a - 1)), v >= 123, a ? v % a == 0 : 1,
                 IOSurfaceGetPropertyMaximum(keys[i]) != 0);
        }
    }
    /* y5: extended pixels default to zero */
    {
        IOSurfaceRef s = mk_surface(16, 8, 'BGRA', 4, 0, 0);
        if (s) {
            uint32_t l = 99, r = 99, t = 99, b = 99;
            IOSurfaceGetExtendedPixelsOfPlane(s, 0, &l, &r, &t, &b);
            emit("F62 y y5 ext=%u,%u,%u,%u\n", l, r, t, b);
            CFRelease(s);
        } else emit("F62 y y5 ext=skip\n");
    }
}

static int compare(const char *golden_path) {
    FILE *f = fopen(golden_path, "r");
    if (!f) { printf("F62-PROBE cannot open %s\n", golden_path); return 2; }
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
    printf("F62-PROBE matches=%d total=%d\n", matches, total);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "child")) return child_main(argv[2], argv[3]);
    emit("F62 s begin=1\n");
    group_xproc();
    group_formats();
    group_cgimage();
    group_edges();
    group_purge2();
    group_api();
    if (argc > 1) return compare(argv[1]);
    return 0;
}
