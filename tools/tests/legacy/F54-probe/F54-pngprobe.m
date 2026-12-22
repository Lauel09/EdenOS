/* SPDX-License-Identifier: MPL-2.0 */
/* F54 ImageIO probe: draw known bitmaps with CoreGraphics in a matrix of
   bitmap formats, encode them through CGImageDestination (PNG), decode them
   through CGImageSource, and report encoded bytes, decoded geometry,
   properties, pixel SHA-256 and SSIM against the drawn original.
   Same source on host Mac and guest; all output lines start with "F54 ". */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>

/* Apple declares this in CGColorSpace.h; the ravyn SDK header does not yet. */
extern CGColorSpaceRef CGColorSpaceCreateIndexed(CGColorSpaceRef baseSpace, size_t lastIndex, const unsigned char *colorTable);

/* ---- output ---- */
static char **lines; static int nlines, linescap;
static void emit(const char *fmt, ...)
{
    char buf[4096]; va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("%s\n", buf); fflush(stdout);
    if (nlines == linescap) { linescap = linescap ? linescap * 2 : 256; lines = realloc(lines, linescap * sizeof(char*)); }
    lines[nlines++] = strdup(buf);
}

/* ---- SHA-256 (FIPS 180-4) ---- */
typedef struct { uint32_t h[8]; uint64_t len; unsigned char buf[64]; size_t buflen; } sha256_ctx;
static const uint32_t k256[64] = {
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
 0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
 0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
 0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
 0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x,n) (((x)>>(n))|((x)<<(32-(n))))
static void sha256_block(sha256_ctx *c, const unsigned char *p)
{
    uint32_t w[64]; int i;
    for (i = 0; i < 16; i++) w[i] = (p[i*4]<<24)|(p[i*4+1]<<16)|(p[i*4+2]<<8)|p[i*4+3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i-15],7)^ROR(w[i-15],18)^(w[i-15]>>3);
        uint32_t s1 = ROR(w[i-2],17)^ROR(w[i-2],19)^(w[i-2]>>10);
        w[i] = w[i-16]+s0+w[i-7]+s1;
    }
    uint32_t a=c->h[0],b=c->h[1],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7],cc=c->h[2];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = ROR(e,6)^ROR(e,11)^ROR(e,25);
        uint32_t ch = (e&f)^(~e&g);
        uint32_t t1 = h+S1+ch+k256[i]+w[i];
        uint32_t S0 = ROR(a,2)^ROR(a,13)^ROR(a,22);
        uint32_t mj = (a&b)^(a&cc)^(b&cc);
        uint32_t t2 = S0+mj;
        h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
    }
    c->h[0]+=a;c->h[1]+=b;c->h[2]+=cc;c->h[3]+=d;c->h[4]+=e;c->h[5]+=f;c->h[6]+=g;c->h[7]+=h;
}
static void sha256_hex(const unsigned char *data, size_t len, char out[65])
{
    sha256_ctx c; const uint32_t h0[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(c.h, h0, sizeof h0); c.len = len; c.buflen = 0;
    while (len >= 64) { sha256_block(&c, data); data += 64; len -= 64; }
    unsigned char tail[128]; size_t tl = len;
    memcpy(tail, data, len); tail[tl++] = 0x80;
    while ((tl % 64) != 56) tail[tl++] = 0;
    uint64_t bits = c.len * 8; int i;
    for (i = 7; i >= 0; i--) tail[tl++] = (unsigned char)(bits >> (i*8));
    for (size_t o = 0; o < tl; o += 64) sha256_block(&c, tail + o);
    for (i = 0; i < 8; i++) sprintf(out + i*8, "%08x", c.h[i]);
    out[64] = 0;
}

/* ---- canonical RGBA8 bitmap for a CGImage ---- */
static unsigned char *canonical_rgba(CGImageRef img, size_t *wOut, size_t *hOut)
{
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    if (!w || !h) return NULL;
    unsigned char *buf = calloc(w * h * 4, 1);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
    CGContextRelease(ctx);
    *wOut = w; *hOut = h;
    return buf;
}

/* ---- global SSIM over RGBA samples, exact integer sums ---- */
static double ssim_rgba(const unsigned char *a, const unsigned char *b, size_t npix)
{
    double total = 0;
    for (int ch = 0; ch < 4; ch++) {
        double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
        for (size_t i = 0; i < npix; i++) {
            double x = a[i*4+ch], y = b[i*4+ch];
            sx += x; sy += y; sxx += x*x; syy += y*y; sxy += x*y;
        }
        double n = (double)npix;
        double mx = sx/n, my = sy/n;
        double vx = sxx/n - mx*mx, vy = syy/n - my*my, cv = sxy/n - mx*my;
        double c1 = 6.5025, c2 = 58.5225; /* (0.01*255)^2, (0.03*255)^2 */
        total += ((2*mx*my + c1) * (2*cv + c2)) / ((mx*mx + my*my + c1) * (vx + vy + c2));
    }
    return total / 4.0;
}

/* ---- property dumping (sorted, nested flattened with '.') ---- */
typedef struct { const void *key, *val; } kvpair;
static int cfstr_cmp(const void *a, const void *b)
{
    char ba[512] = "", bb[512] = "";
    CFStringRef sa = (CFStringRef)((const kvpair *)a)->key, sb = (CFStringRef)((const kvpair *)b)->key;
    if (CFGetTypeID(sa) == CFStringGetTypeID()) CFStringGetCString(sa, ba, sizeof ba, kCFStringEncodingUTF8);
    if (CFGetTypeID(sb) == CFStringGetTypeID()) CFStringGetCString(sb, bb, sizeof bb, kCFStringEncodingUTF8);
    return strcmp(ba, bb);
}
static void fmt_value(CFTypeRef v, char *out, size_t cap);
static void fmt_dict(CFDictionaryRef d, const char *prefix, char *out, size_t cap)
{
    CFIndex n = CFDictionaryGetCount(d);
    if (n <= 0) return;
    if (n > 256) n = 256;
    const void **keys = malloc(sizeof(void*) * n), **vals = malloc(sizeof(void*) * n);
    kvpair *pairs = malloc(sizeof(kvpair) * n);
    CFDictionaryGetKeysAndValues(d, keys, vals);
    for (CFIndex i = 0; i < n; i++) { pairs[i].key = keys[i]; pairs[i].val = vals[i]; }
    qsort(pairs, n, sizeof(kvpair), cfstr_cmp);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef k = (CFStringRef)pairs[i].key;
        CFTypeRef v = (CFTypeRef)pairs[i].val;
        char kb[256] = "?";
        CFStringGetCString(k, kb, sizeof kb, kCFStringEncodingUTF8);
        char vb[2048] = "";
        fmt_value(v, vb, sizeof vb);
        size_t off = strlen(out);
        snprintf(out + off, cap - off, " %s%s=%s", prefix, kb, vb);
    }
    free(pairs); free(keys); free(vals);
}
static void fmt_value(CFTypeRef v, char *out, size_t cap)
{
    out[0] = 0;
    if (!v) { snprintf(out, cap, "null"); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) CFStringGetCString((CFStringRef)v, out, cap, kCFStringEncodingUTF8);
    else if (t == CFNumberGetTypeID()) {
        CFNumberRef num = (CFNumberRef)v;
        CFNumberType nt = CFNumberGetType(num);
        if (nt == kCFNumberFloat32Type || nt == kCFNumberFloat64Type || nt == kCFNumberFloatType || nt == kCFNumberDoubleType) {
            double d = 0; CFNumberGetValue(num, kCFNumberDoubleType, &d); snprintf(out, cap, "%.6g", d);
        } else {
            long long ll = 0; CFNumberGetValue(num, kCFNumberLongLongType, &ll); snprintf(out, cap, "%lld", ll);
        }
    } else if (t == CFBooleanGetTypeID()) snprintf(out, cap, "%d", CFBooleanGetValue((CFBooleanRef)v));
    else if (t == CFDictionaryGetTypeID()) { fmt_dict((CFDictionaryRef)v, "", out, cap); if (out[0] == ' ') memmove(out, out + 1, strlen(out)); }
    else if (t == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)v; CFIndex n = CFArrayGetCount(a); size_t off = 0;
        off += snprintf(out + off, cap - off, "[");
        for (CFIndex i = 0; i < n && off < cap; i++) {
            char eb[256] = ""; fmt_value(CFArrayGetValueAtIndex(a, i), eb, sizeof eb);
            off += snprintf(out + off, cap - off, "%s%s", i ? "," : "", eb);
        }
        snprintf(out + off, cap - off, "]");
    } else snprintf(out, cap, "?type%lu", (unsigned long)t);
}

/* ---- pattern drawing ---- */
/* Opaque quadrant/stripe pattern with integer-aligned rects and one
   half-alpha square, so rasterization is deterministic and blend rounding
   is the only arithmetic difference. */
static void draw_pattern(CGContextRef ctx, size_t w, size_t h, int gray, int blend, int alphaOnly)
{
    CGContextSetShouldAntialias(ctx, false);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    if (alphaOnly) {
        for (size_t x = 0; x < w; x++) {
            CGContextSetGrayFillColor(ctx, 1.0, (double)((x * 17 + 5) % 256) / 255.0);
            CGContextFillRect(ctx, CGRectMake(x, 0, 1, h));
        }
        for (size_t y = 0; y < h; y++) {
            CGContextSetGrayFillColor(ctx, 1.0, (double)((y * 31 + 3) % 256) / 255.0);
            CGContextFillRect(ctx, CGRectMake(0, y, w / 2, 1));
        }
        return;
    }
    if (gray) CGContextSetGrayFillColor(ctx, 0.80, 1); else CGContextSetRGBFillColor(ctx, 0.2, 0.4, 0.8, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
    if (gray) CGContextSetGrayFillColor(ctx, 0.25, 1); else CGContextSetRGBFillColor(ctx, 0.9, 0.1, 0.05, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, (w + 1) / 2, (h + 1) / 2));
    for (size_t y = 0; y < h; y += 2) {
        if (gray) CGContextSetGrayFillColor(ctx, (y % 4) ? 0.6 : 0.4, 1);
        else CGContextSetRGBFillColor(ctx, (y % 4) ? 0.1 : 0.7, 0.5, (y % 3) ? 0.2 : 0.9, 1);
        CGContextFillRect(ctx, CGRectMake(0, y, w, 1));
    }
    if (blend) {
        if (gray) CGContextSetGrayFillColor(ctx, 1.0, 0.5); else CGContextSetRGBFillColor(ctx, 1, 1, 1, 0.5);
        CGContextFillRect(ctx, CGRectMake(w / 3, h / 3, (w + 2) / 3, (h + 2) / 3));
    }
    if (gray) CGContextSetGrayFillColor(ctx, 0.05, 1); else CGContextSetRGBFillColor(ctx, 0.05, 0.9, 0.3, 1);
    for (size_t x = 0; x < w; x++) CGContextFillRect(ctx, CGRectMake(x, (x * 3) % h, 1, 1));
}

/* ---- encoded PNG shape ---- */
static void png_shape(const char *name, CFDataRef png)
{
    const unsigned char *p = CFDataGetBytePtr(png);
    CFIndex n = CFDataGetLength(png), i = 8;
    char seq[512] = "";
    unsigned depth = 0, ctype = 0;
    size_t off = 0;
    if (n < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) { emit("F54 %s png notpng len=%ld", name, (long)n); return; }
    while (i + 12 <= n) {
        unsigned len = ((unsigned)p[i]<<24)|(p[i+1]<<16)|(p[i+2]<<8)|p[i+3];
        char t[5] = {(char)p[i+4],(char)p[i+5],(char)p[i+6],(char)p[i+7],0};
        const unsigned char *d = p + i + 8;
        if (!depth && !strcmp(t, "IHDR") && len >= 13) { depth = d[8]; ctype = d[9]; }
        off += snprintf(seq + off, sizeof seq - off, "%s%s", off ? "," : "", t);
        i += 12 + (CFIndex)len;
        if (!strcmp(t, "IEND")) break;
    }
    emit("F54 %s png depth=%u ctype=%u chunks=%s", name, depth, ctype, seq);
}

/* ---- one case ---- */
typedef struct {
    const char *name;
    size_t w, h, bpc, bpp;
    int cs;              /* 0 deviceRGB, 1 deviceGray, 2 sRGB, 3 alpha-only */
    CGBitmapInfo bi;
    int blend;
} case_spec;

static CGColorSpaceRef case_space(const case_spec *c)
{
    switch (c->cs) {
        case 0: return CGColorSpaceCreateDeviceRGB();
        case 1: return CGColorSpaceCreateDeviceGray();
        case 2: return CGColorSpaceCreateDeviceRGB(); /* sRGB via name below */
        default: return NULL;
    }
}

static CGImageRef make_case_image(const case_spec *c, CGContextRef *ctxOut, void **bufOut)
{
    CGColorSpaceRef cs = case_space(c);
    if (c->cs == 2) { CGColorSpaceRelease(cs); cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); }
    size_t bpr = c->w * c->bpp / 8;
    unsigned char *buf = calloc(bpr * c->h, 1);
    CGContextRef ctx = NULL;
    if (buf) {
        if (c->cs == 3)
            ctx = CGBitmapContextCreate(buf, c->w, c->h, c->bpc, bpr, NULL, c->bi);
        else if (cs)
            ctx = CGBitmapContextCreate(buf, c->w, c->h, c->bpc, bpr, cs, c->bi);
    }
    if (cs) CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
    draw_pattern(ctx, c->w, c->h, c->cs == 1, c->blend, c->cs == 3);
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    *ctxOut = ctx; *bufOut = buf;
    return img;
}

/* ---- image facts: geometry + raw provider bytes ---- */
static void image_facts(const char *name, CGImageRef img)
{
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    int model = cs ? (int)CGColorSpaceGetModel(cs) : -1;
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    CFDataRef raw = CGImageGetDataProvider(img) ? CGDataProviderCopyData(CGImageGetDataProvider(img)) : NULL;
    char sha[65] = "-";
    long rawlen = -1;
    if (raw) {
        rawlen = (long)CFDataGetLength(raw);
        sha256_hex(CFDataGetBytePtr(raw), (size_t)rawlen, sha);
        CFRelease(raw);
    }
    emit("F54 %s img ctx=ok w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u model=%d rawlen=%ld rawsha=%s",
         name, CGImageGetWidth(img), CGImageGetHeight(img),
         CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
         (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
         model, rawlen, sha);
}

static void pixels_hex(const unsigned char *p, size_t w, size_t h, char out[65])
{
    size_t y = h / 2;
    for (int i = 0; i < 8; i++) {
        size_t x = (size_t)i < w ? (size_t)i : w - 1;
        const unsigned char *px = p + (y * w + x) * 4;
        snprintf(out + i * 8, 9, "%02x%02x%02x%02x", px[0], px[1], px[2], px[3]);
    }
}

static void emit_placeholder(const char *name)
{
    emit("F54 %s img ctx=null", name);
    emit("F54 %s enc fin=- len=- sha=-", name);
    emit("F54 %s png depth=- ctype=- chunks=-", name);
    emit("F54 %s props -", name);
    emit("F54 %s geom -", name);
    emit("F54 %s pix -", name);
}

static void dump_png(const char *name, CFDataRef png)
{
    const char *dir = getenv("F54_DUMP");
    if (!dir) return;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.png", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(CFDataGetBytePtr(png), 1, CFDataGetLength(png), f);
    fclose(f);
}

static void probe_image(const char *name, CGImageRef img)
{
    image_facts(name, img);
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
    if (!dst) { emit("F54 %s enc fin=- len=- sha=-", name); emit("F54 %s png depth=- ctype=- chunks=-", name); emit("F54 %s props -", name); emit("F54 %s geom -", name); emit("F54 %s pix -", name); CFRelease(md); return; }
    CGImageDestinationAddImage(dst, img, NULL);
    int fin = CGImageDestinationFinalize(dst) ? 1 : 0;
    {
        char sha[65];
        sha256_hex((const unsigned char *)CFDataGetBytePtr(md), (size_t)CFDataGetLength(md), sha);
        emit("F54 %s enc fin=%d len=%ld sha=%s", name, fin, (long)CFDataGetLength(md), sha);
    }
    dump_png(name, md);
    png_shape(name, md);
    CGImageSourceRef src = CGImageSourceCreateWithData(md, NULL);
    if (!src) { emit("F54 %s props -", name); emit("F54 %s geom -", name); emit("F54 %s pix -", name); }
    else {
        CFDictionaryRef props = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
        if (!props) emit("F54 %s props -", name);
        else {
            char line[4096] = "";
            fmt_dict(props, "", line, sizeof line);
            if (line[0] == ' ') memmove(line, line + 1, strlen(line));
            emit("F54 %s props %s", name, line);
            CFRelease(props);
        }
        CGImageRef dec = CGImageSourceCreateImageAtIndex(src, 0, NULL);
        if (!dec) { emit("F54 %s geom -", name); emit("F54 %s pix -", name); }
        else {
            CGColorSpaceRef dcs = CGImageGetColorSpace(dec);
            int model = dcs ? (int)CGColorSpaceGetModel(dcs) : -1;
            CGBitmapInfo bi = CGImageGetBitmapInfo(dec);
            emit("F54 %s geom w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u model=%d",
                 name, CGImageGetWidth(dec), CGImageGetHeight(dec),
                 CGImageGetBitsPerComponent(dec), CGImageGetBitsPerPixel(dec),
                 (unsigned)(bi & kCGBitmapAlphaInfoMask),
                 (unsigned)(bi & kCGBitmapByteOrderMask), model);
            size_t w1 = 0, h1 = 0, w2 = 0, h2 = 0;
            unsigned char *a = canonical_rgba(img, &w1, &h1);
            unsigned char *b = canonical_rgba(dec, &w2, &h2);
            if (a && b && w1 == w2 && h1 == h2) {
                char sha[65], spx[65], dpx[65];
                sha256_hex(b, w2 * h2 * 4, sha);
                pixels_hex(a, w1, h1, spx);
                pixels_hex(b, w2, h2, dpx);
                emit("F54 %s pix sha=%s ssim=%.6f same=%d srcpx=%s decpx=%s", name, sha, ssim_rgba(a, b, w2 * h2), memcmp(a, b, w2 * h2 * 4) == 0, spx, dpx);
            } else {
                emit("F54 %s pix canon=null a=%d b=%d", name, a != NULL, b != NULL);
            }
            free(a); free(b);
            CGImageRelease(dec);
        }
        CFRelease(src);
    }
    CFRelease(dst); CFRelease(md);
}

/* ---- per-case fork: a crash costs one case, never the run ---- */
#include <unistd.h>
#include <sys/wait.h>

typedef void (*case_fn)(void *);

static void run_forked(const char *name, case_fn fn, void *arg, int bodyLines)
{
    int fds[2];
    fflush(stdout);
    if (pipe(fds) != 0) { fn(arg); return; }
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], 1);
        dup2(fds[1], 2);
        close(fds[1]);
        fn(arg);
        fflush(stdout);
        _exit(0);
    }
    close(fds[1]);
    char buf[65536];
    size_t n = 0;
    ssize_t r;
    while (n < sizeof buf - 1 && (r = read(fds[0], buf + n, sizeof buf - 1 - n)) > 0) n += (size_t)r;
    buf[n] = 0;
    close(fds[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    int body = 0, nerr = 0;
    char *p = buf;
    while (p && *p) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (!strncmp(p, "F54 ", 4)) { printf("%s\n", p); body++; }
        else if (nerr < 2) { printf("F54 %s err%d=%s\n", name, nerr++, p); }
        p = nl ? nl + 1 : NULL;
    }
    for (; body < bodyLines; body++) printf("F54 %s pad=-\n", name);
    printf("F54 %s rc=%d\n", name, WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st));
    while (nerr < 2) printf("F54 %s err%d=-\n", name, nerr++);
    fflush(stdout);
}

static void thunk_draw(void *arg)
{
    const case_spec *c = arg;
    CGContextRef ctx = NULL; void *buf = NULL;
    CGImageRef img = make_case_image(c, &ctx, &buf);
    if (!img) { emit_placeholder(c->name); if (ctx) CGContextRelease(ctx); free(buf); return; }
    probe_image(c->name, img);
    CGImageRelease(img); CGContextRelease(ctx); free(buf);
}

static void thunk_ga8(void *arg)
{
    (void)arg;
    size_t w = 13, h = 7;
    unsigned char *d = malloc(w * h * 2);
    for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) {
        d[(y*w+x)*2] = (unsigned char)(x * 17 + y * 29);
        d[(y*w+x)*2+1] = (unsigned char)(x * 31 + y * 11);
    }
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, d, w * h * 2, NULL);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
    CGImageRef img = CGImageCreate(w, h, 8, 16, w * 2, cs, (CGBitmapInfo)kCGImageAlphaLast, dp, NULL, false, kCGRenderingIntentDefault);
    if (!img) emit_placeholder("ga8_img");
    else { probe_image("ga8_img", img); CGImageRelease(img); }
    CGColorSpaceRelease(cs); CGDataProviderRelease(dp);
}

static void thunk_rgba8_last(void *arg)
{
    (void)arg;
    size_t w = 13, h = 7;
    unsigned char *d = malloc(w * h * 4);
    for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) {
        d[(y*w+x)*4] = (unsigned char)(x * 17 + y * 29);
        d[(y*w+x)*4+1] = (unsigned char)(x * 31 + y * 11);
        d[(y*w+x)*4+2] = (unsigned char)(x * 7 + y * 41);
        d[(y*w+x)*4+3] = (unsigned char)(x * 13 + y * 23);
    }
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, d, w * h * 4, NULL);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef img = CGImageCreate(w, h, 8, 32, w * 4, cs, (CGBitmapInfo)kCGImageAlphaLast, dp, NULL, false, kCGRenderingIntentDefault);
    if (!img) emit_placeholder("rgba8_last_img");
    else { probe_image("rgba8_last_img", img); CGImageRelease(img); }
    CGColorSpaceRelease(cs); CGDataProviderRelease(dp);
}

static void thunk_rgb8(void *arg)
{
    (void)arg;
    size_t w = 13, h = 7;
    unsigned char *d = malloc(w * h * 3);
    for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) {
        d[(y*w+x)*3] = (unsigned char)(x * 17 + y * 29);
        d[(y*w+x)*3+1] = (unsigned char)(x * 31 + y * 11);
        d[(y*w+x)*3+2] = (unsigned char)(x * 7 + y * 41);
    }
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, d, w * h * 3, NULL);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef img = CGImageCreate(w, h, 8, 24, w * 3, cs, (CGBitmapInfo)kCGImageAlphaNone, dp, NULL, false, kCGRenderingIntentDefault);
    if (!img) emit_placeholder("rgb8_img");
    else { probe_image("rgb8_img", img); CGImageRelease(img); }
    CGColorSpaceRelease(cs); CGDataProviderRelease(dp);
}

static void thunk_rgb16(void *arg)
{
    (void)arg;
    size_t w = 13, h = 7;
    unsigned char *d = malloc(w * h * 6);
    for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) {
        for (int c = 0; c < 3; c++) {
            unsigned v = (unsigned)((x * (17 + c * 7) + y * (29 + c * 5)) & 0xffff);
            d[(y*w+x)*6+c*2] = (unsigned char)(v >> 8);
            d[(y*w+x)*6+c*2+1] = (unsigned char)v;
        }
    }
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, d, w * h * 6, NULL);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef img = CGImageCreate(w, h, 16, 48, w * 6, cs, (CGBitmapInfo)(kCGImageAlphaNone | kCGBitmapByteOrder16Big), dp, NULL, false, kCGRenderingIntentDefault);
    if (!img) emit_placeholder("rgb16_img");
    else { probe_image("rgb16_img", img); CGImageRelease(img); }
    CGColorSpaceRelease(cs); CGDataProviderRelease(dp);
}

static void thunk_indexed(void *arg)
{
    (void)arg;
    static const unsigned char pal[12] = {255,0,0, 0,255,0, 0,0,255, 255,255,0};
    static const unsigned char idx[12] = {0,1,2,3, 3,2,1,0, 0,2,1,3};
    CGColorSpaceRef base = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef cs = CGColorSpaceCreateIndexed(base, 3, pal);
    CGColorSpaceRelease(base);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, idx, sizeof idx, NULL);
    CGImageRef img = CGImageCreate(4, 3, 8, 8, 4, cs, (CGBitmapInfo)kCGImageAlphaNone, dp, NULL, false, kCGRenderingIntentDefault);
    if (!img) emit_placeholder("indexed");
    else { probe_image("indexed", img); CGImageRelease(img); }
    CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
}

static void thunk_dpi300(void *arg);
static void thunk_dpi72(void *arg);

/* Apple-encoded PNGs captured from the host ImageIO encoder, so the guest
   decoder is tested independently of the guest encoder. */
typedef struct { const char *name; const char *hex; } fixed_spec;
static const fixed_spec fixed_pngs[] = {
    { "fixed_rgba",
    "89504e470d0a1a0a0000000d494844520000000d000000070806000000d370c71a000000017352474200"
    "aece1ce900000038655849664d4d002a00000008000187690004000000010000001a000000000002a00200"
    "04000000010000000da0030004000000010000000700000000c0b222350000009d49444154181963946a78"
    "f69f01083ea7a533f0ce9a09626200743946e3b433604d3095b71a1a19d41aea615c141a26c7b8b9c11845"
    "934ffd9946904abee77ef59f243781d95b1a4d504c617c26c5fb5ffd8c03c34d93036053259f7e022b0473"
    "a09ad16d669442b2e9739a1403cc749826102d0db40924c73beb1958186c13b202101b66b3afcf7e742906"
    "90bf18799ff9fe5f8623d4a280218a4d0e00ca923ed7c54ab9c90000000049454e44ae426082" },
    { "fixed_gray",
    "89504e470d0a1a0a0000000d494844520000000d000000070800000000f61b98c600000038655849664d4d"
    "002a00000008000187690004000000010000001a000000000002a0020004000000010000000da003000400"
    "0000010000000700000000c0b222350000004249444154081d639cc950d2c30002208af10c90e1b81fcc77"
    "dccf9806662c8f04538c0e678d418c1eb03ce34c880ea0005023a30348e6ac31d82447465e880e88460042"
    "020fabed81c3610000000049454e44ae426082" },
    { "fixed_indexed",
    "89504e470d0a1a0a0000000d4948445200000004000000030803000000832a5ef40000000c504c5445ff00"
    "0000ff000000ffffff00d6028f7b00000038655849664d4d002a0000000800018769000400000001000000"
    "1a000000000002a00200040000000100000004a00300040000000100000003000000005484002800000017"
    "49444154081d6360606462666066626460606062640600009200131d121a9f0000000049454e44ae426082" },
};
static void thunk_fixedpng(void *arg)
{
    const fixed_spec *fs = arg;
    size_t n = strlen(fs->hex) / 2;
    unsigned char *b = malloc(n);
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        sscanf(fs->hex + i * 2, "%2x", &v);
        b[i] = (unsigned char)v;
    }
    CFDataRef data = CFDataCreate(NULL, b, (CFIndex)n);
    free(b);
    CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
    CGImageRef img = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
    if (!img) emit("F54 %s dec=null", fs->name);
    else {
        CGColorSpaceRef cs = CGImageGetColorSpace(img);
        CGBitmapInfo bi = CGImageGetBitmapInfo(img);
        CFDataRef raw = CGImageGetDataProvider(img) ? CGDataProviderCopyData(CGImageGetDataProvider(img)) : NULL;
        char rsha[65] = "-";
        long rlen = -1;
        if (raw) { rlen = (long)CFDataGetLength(raw); sha256_hex(CFDataGetBytePtr(raw), (size_t)rlen, rsha); CFRelease(raw); }
        size_t w = 0, h = 0;
        unsigned char *canon = canonical_rgba(img, &w, &h);
        char csha[65] = "-";
        if (canon) { sha256_hex(canon, w * h * 4, csha); free(canon); }
        emit("F54 %s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u model=%d rawlen=%ld rawsha=%s cansha=%s",
             fs->name, CGImageGetWidth(img), CGImageGetHeight(img), CGImageGetBitsPerComponent(img),
             CGImageGetBitsPerPixel(img), (unsigned)(bi & kCGBitmapAlphaInfoMask),
             (unsigned)(bi & kCGBitmapByteOrderMask), cs ? (int)CGColorSpaceGetModel(cs) : -1,
             rlen, rsha, csha);
        CGImageRelease(img);
    }
    if (src) CFRelease(src);
    CFRelease(data);
}

/* DPI metadata case: draw 5x4 RGBA8, encode with DPI props, report props. */
static void dpi_case(const char *name, double dpi)
{
    case_spec c = { name, 5, 4, 8, 32, 0, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, 0 };
    CGContextRef ctx = NULL; void *buf = NULL;
    CGImageRef img = make_case_image(&c, &ctx, &buf);
    if (!img) { emit("F54 %s img ctx=null", name); emit("F54 %s finalize=0", name); emit("F54 %s props -", name); if (ctx) CGContextRelease(ctx); free(buf); return; }
    image_facts(name, img);
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
    if (!dst) { emit("F54 %s finalize=0", name); emit("F54 %s props -", name); CGImageRelease(img); CGContextRelease(ctx); free(buf); CFRelease(md); return; }
    const void *keys[2] = { CFSTR("DPIWidth"), CFSTR("DPIHeight") };
    CFNumberRef nx = CFNumberCreate(NULL, kCFNumberDoubleType, &dpi);
    CFNumberRef ny = CFNumberCreate(NULL, kCFNumberDoubleType, &dpi);
    const void *vals[2] = { nx, ny };
    CFDictionaryRef props = CFDictionaryCreate(NULL, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CGImageDestinationAddImage(dst, img, props);
    emit("F54 %s finalize=%d", name, (int)CGImageDestinationFinalize(dst));
    CGImageSourceRef src = CGImageSourceCreateWithData(md, NULL);
    if (src) {
        CFDictionaryRef rp = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
        if (rp) {
            char line[4096] = "";
            fmt_dict(rp, "", line, sizeof line);
            if (line[0] == ' ') memmove(line, line + 1, strlen(line));
            emit("F54 %s props %s", name, line);
            CFRelease(rp);
        } else emit("F54 %s props -", name);
        CFRelease(src);
    } else emit("F54 %s props -", name);
    CFRelease(props); CFRelease(nx); CFRelease(ny);
    CFRelease(dst); CFRelease(md);
    CGImageRelease(img); CGContextRelease(ctx); free(buf);
}

static void thunk_dpi300(void *arg) { (void)arg; dpi_case("dpi300", 300); }
static void thunk_dpi72(void *arg) { (void)arg; dpi_case("dpi72", 72); }

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    emit("F54 BEGIN");
    case_spec cases[] = {
        /* 8-bit RGB/RGBA family */
        { "rgba8_pml_big",   13, 7, 8, 32, 0, kCGImageAlphaPremultipliedLast  | kCGBitmapByteOrder32Big,    1 },
        { "rgba8_pmf_big",   13, 7, 8, 32, 0, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Big,    1 },
        { "rgba8_nsl_big",   13, 7, 8, 32, 0, kCGImageAlphaNoneSkipLast       | kCGBitmapByteOrder32Big,    0 },
        { "rgba8_nsf_big",   13, 7, 8, 32, 0, kCGImageAlphaNoneSkipFirst      | kCGBitmapByteOrder32Big,    0 },
        { "bgra8_pmf_little",13, 7, 8, 32, 0, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little, 1 },
        { "rgba8_pml_def",  13, 7, 8, 32, 0, kCGImageAlphaPremultipliedLast  | kCGBitmapByteOrderDefault, 1 },
        { "srgb8_pml_big",   13, 7, 8, 32, 2, kCGImageAlphaPremultipliedLast  | kCGBitmapByteOrder32Big,    1 },
        /* gray family */
        { "gray8",           13, 7, 8,  8, 1, kCGImageAlphaNone,                                         0 },
        /* alpha only */
        { "alpha8",          13, 7, 8,  8, 3, kCGImageAlphaOnly,                                         1 },
        /* 16-bit family */
        { "gray16",          13, 7, 16, 16, 1, kCGImageAlphaNone,                                        0 },
        { "rgba16_pml_big",  13, 7, 16, 64, 0, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder16Big,   0 },
        /* sizes for the main RGBA8 format */
        { "size_1x1",         1, 1, 8, 32, 0, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,   0 },
        { "size_3x2",         3, 2, 8, 32, 0, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,   1 },
        { "size_7x5",         7, 5, 8, 32, 0, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,   1 },
        { "size_64x33",      64,33, 8, 32, 0, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,   1 },
    };
    int ncases = (int)(sizeof cases / sizeof cases[0]);
    for (int i = 0; i < ncases; i++) run_forked(cases[i].name, thunk_draw, &cases[i], 6);
    run_forked("ga8_img", thunk_ga8, NULL, 6);
    run_forked("rgba8_last_img", thunk_rgba8_last, NULL, 6);
    run_forked("rgb8_img", thunk_rgb8, NULL, 6);
    run_forked("rgb16_img", thunk_rgb16, NULL, 6);
    run_forked("indexed", thunk_indexed, NULL, 6);
    for (size_t i = 0; i < sizeof fixed_pngs / sizeof fixed_pngs[0]; i++)
        run_forked(fixed_pngs[i].name, thunk_fixedpng, (void *)&fixed_pngs[i], 1);
    run_forked("dpi300", thunk_dpi300, NULL, 3);
    run_forked("dpi72", thunk_dpi72, NULL, 3);
    emit("F54 END cases=%d", ncases + 10);
    return 0;
}
