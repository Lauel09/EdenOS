/* SPDX-License-Identifier: MPL-2.0 */
/* F29 ImageIO probe: PNG/JPEG/GIF source properties + pixel SHA256,
   incremental source, PNG/JPEG destination round-trips. Same source on
   host Mac and guest; section-selectable; optional golden file arg
   (lines prefixed "F29 ") compared in-probe: matches=/total= summary. */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <zlib.h>
#include "fixtures.h"

/* ---- output collection ---- */
static char **lines; static int nlines, linescap;
static void emit(const char *fmt, ...)
{
    char buf[1024]; va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("%s\n", buf); fflush(stdout);
    if (nlines == linescap) { linescap = linescap ? linescap * 2 : 256; lines = realloc(lines, linescap * sizeof(char*)); }
    lines[nlines++] = strdup(buf);
}
#define E(...) emit(__VA_ARGS__)
#define INFO(...) do { char b_[512]; snprintf(b_, sizeof b_, __VA_ARGS__); printf("INFO %s\n", b_); fflush(stdout); } while (0)

/* ---- SHA256 (FIPS 180-4) ---- */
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

/* ---- PNG fixture builder (own CRC + zlib, filter 0 rows) ---- */
typedef struct { const char *tag; const unsigned char *data; uint32_t len; } chunk_spec;
static void put32(unsigned char *p, uint32_t v) { p[0]=v>>24; p[1]=v>>16; p[2]=v>>8; p[3]=v; }
static CFDataRef make_png(uint32_t w, uint32_t h, int depth, int ctype,
                          const unsigned char *pixels, uint32_t rowbytes,
                          const chunk_spec *extra, int nextra)
{
    static const unsigned char sig[8] = {137,80,78,71,13,10,26,10};
    size_t rawlen = (size_t)h * (rowbytes + 1);
    unsigned char *raw = malloc(rawlen);
    for (uint32_t y = 0; y < h; y++) { raw[y*(rowbytes+1)] = 0; memcpy(raw + y*(rowbytes+1)+1, pixels + y*rowbytes, rowbytes); }
    uLongf clen = compressBound(rawlen);
    unsigned char *comp = malloc(clen);
    compress2(comp, &clen, raw, rawlen, 0); free(raw); /* level 0: stored blocks, byte-identical across zlib versions */
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    CFDataAppendBytes(md, sig, 8);
    unsigned char hdr[13];
    put32(hdr, w); put32(hdr+4, h);
    hdr[8] = depth; hdr[9] = ctype; hdr[10] = 0; hdr[11] = 0; hdr[12] = 0;
    unsigned char tmp[4];
    #define ADDCHUNK(tag4, data_, len_) do { unsigned char tc_[4]; memcpy(tc_, tag4, 4); \
        put32(tmp, (uint32_t)(len_)); CFDataAppendBytes(md, tmp, 4); CFDataAppendBytes(md, tc_, 4); \
        if (len_) CFDataAppendBytes(md, data_, len_); \
        uint32_t crc_ = crc32(crc32(0, tc_, 4), data_ ? data_ : (const unsigned char *)"", len_); put32(tmp, crc_); CFDataAppendBytes(md, tmp, 4); } while (0)
    ADDCHUNK("IHDR", hdr, 13);
    for (int i = 0; i < nextra; i++) ADDCHUNK((const unsigned char*)extra[i].tag, extra[i].data, extra[i].len);
    ADDCHUNK("IDAT", comp, (uint32_t)clen);
    ADDCHUNK("IEND", NULL, 0);
    free(comp);
    return md;
}

/* ---- value / dict dumping (sorted keys) ---- */
static void dump_value(const char *prefix, const void *val, int depth);
typedef struct { const void *key; const void *val; } kvpair;
static int keycmp(const void *a, const void *b)
{
    CFStringRef sa = (CFStringRef)((const kvpair*)a)->key, sb = (CFStringRef)((const kvpair*)b)->key;
    char ba[256] = "?", bb[256] = "?";
    if (CFGetTypeID(sa) == CFStringGetTypeID()) CFStringGetCString(sa, ba, sizeof ba, kCFStringEncodingUTF8);
    if (CFGetTypeID(sb) == CFStringGetTypeID()) CFStringGetCString(sb, bb, sizeof bb, kCFStringEncodingUTF8);
    return strcmp(ba, bb);
}
static void dump_dict(const char *prefix, CFDictionaryRef d, int depth)
{
    CFIndex n = CFDictionaryGetCount(d);
    kvpair *pairs = malloc(sizeof(kvpair) * (n ? n : 1));
    const void **keys = malloc(sizeof(void*) * (n ? n : 1));
    const void **vals = malloc(sizeof(void*) * (n ? n : 1));
    CFDictionaryGetKeysAndValues(d, keys, vals);
    for (CFIndex i = 0; i < n; i++) { pairs[i].key = keys[i]; pairs[i].val = vals[i]; }
    qsort(pairs, n, sizeof(kvpair), keycmp);
    for (CFIndex i = 0; i < n; i++) {
        char k[128] = "?";
        if (CFGetTypeID(pairs[i].key) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)pairs[i].key, k, sizeof k, kCFStringEncodingUTF8);
        char p[512]; snprintf(p, sizeof p, "%s.%s", prefix, k);
        dump_value(p, pairs[i].val, depth);
    }
    free(keys); free(vals); free(pairs);
}
static void dump_value(const char *prefix, const void *val, int depth)
{
    char p[512];
    snprintf(p, sizeof p, "%s", prefix);
    CFTypeID t = CFGetTypeID(val);
    if (t == CFStringGetTypeID()) {
        char v[256] = "?"; CFStringGetCString((CFStringRef)val, v, sizeof v, kCFStringEncodingUTF8);
        E("%s=str:%s", p, v);
    } else if (t == CFNumberGetTypeID()) {
        CFNumberType nt = CFNumberGetType((CFNumberRef)val);
        if (nt == kCFNumberFloat32Type || nt == kCFNumberFloat64Type || nt == kCFNumberFloatType || nt == kCFNumberDoubleType) {
            double d = 0; CFNumberGetValue((CFNumberRef)val, kCFNumberDoubleType, &d);
            E("%s=num:%.6g", p, d);
        } else {
            long long v = 0; CFNumberGetValue((CFNumberRef)val, kCFNumberLongLongType, &v);
            E("%s=num:%lld", p, v);
        }
    } else if (t == CFBooleanGetTypeID()) {
        E("%s=bool:%d", p, (int)CFBooleanGetValue((CFBooleanRef)val));
    } else if (t == CFDictionaryGetTypeID()) {
        if (depth < 3) dump_dict(p, (CFDictionaryRef)val, depth + 1);
        else E("%s=dict", p);
    } else if (t == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)val; CFIndex n = CFArrayGetCount(a);
        char buf[512] = ""; size_t off = 0;
        off += snprintf(buf + off, sizeof buf - off, "%s=array[%ld]", p, (long)n);
        for (CFIndex i = 0; i < n && i < 16; i++) {
            const void *e = CFArrayGetValueAtIndex(a, i);
            if (CFGetTypeID(e) == CFNumberGetTypeID()) { double d = 0; CFNumberGetValue((CFNumberRef)e, kCFNumberDoubleType, &d); off += snprintf(buf + off, sizeof buf - off, " %.6g", d); }
            else if (CFGetTypeID(e) == CFStringGetTypeID()) { char s[64] = "?"; CFStringGetCString((CFStringRef)e, s, sizeof s, kCFStringEncodingUTF8); off += snprintf(buf + off, sizeof buf - off, " %s", s); }
            else off += snprintf(buf + off, sizeof buf - off, " t%lu", (unsigned long)CFGetTypeID(e));
        }
        emit("%s", buf);
    } else if (t == CFDataGetTypeID()) {
        E("%s=data[%ld]", p, (long)CFDataGetLength((CFDataRef)val));
    } else {
        E("%s=type:%lu", p, (unsigned long)t);
    }
}
static void dump_props(const char *tag, CFDictionaryRef d)
{
    char p[128]; snprintf(p, sizeof p, "F29 %s.props", tag);
    if (!d) { E("%s=null", p); return; }
    dump_dict(p, d, 0);
}
static const char *cstr(CFStringRef s)
{
    static char bufs[4][128]; static int idx;
    idx = (idx + 1) % 4;
    bufs[idx][0] = 0;
    if (s && CFGetTypeID(s) == CFStringGetTypeID()) CFStringGetCString(s, bufs[idx], 128, kCFStringEncodingUTF8);
    return bufs[idx];
}

/* ---- image info + pixel SHA via bitmap context ---- */
static void image_info(const char *tag, CGImageRef img, int dosha)
{
    if (!img) { E("F29 %s.img=null", tag); return; }
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    E("F29 %s.img %lux%lu bpc=%lu bpp=%lu alpha=%lu bitmapInfo=%lu csmodel=%lu",
      tag, (unsigned long)w, (unsigned long)h,
      (unsigned long)CGImageGetBitsPerComponent(img),
      (unsigned long)CGImageGetBitsPerPixel(img),
      (unsigned long)CGImageGetAlphaInfo(img),
      (unsigned long)CGImageGetBitmapInfo(img),
      (unsigned long)(cs ? CGColorSpaceGetModel(cs) : 9999));
    if (dosha && w && h && w < 4096 && h < 4096) {
        unsigned char *buf = calloc((size_t)w * h * 4, 1);
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, rgb,
            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        if (ctx) {
            CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
            char hex[65]; sha256_hex(buf, (size_t)w * h * 4, hex);
            E("F29 %s.pixels sha256:%s", tag, hex);
            CGContextRelease(ctx);
        } else E("F29 %s.pixels ctx=null", tag);
        CGColorSpaceRelease(rgb); free(buf);
    }
}
static void source_report(const char *tag, CGImageSourceRef src, int dosha)
{
    if (!src) { E("F29 %s.src=null", tag); return; }
    E("F29 %s.type=%s", tag, src ? cstr(CGImageSourceGetType(src)) : "(null)");
    E("F29 %s.count=%lu", tag, (unsigned long)CGImageSourceGetCount(src));
    CFDictionaryRef props = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
    dump_props(tag, props); if (props) CFRelease(props);
    char itag[128]; snprintf(itag, sizeof itag, "%s", tag);
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    image_info(itag, img, dosha);
    if (img) CGImageRelease(img);
    CGImageRef bad = CGImageSourceCreateImageAtIndex(src, 9, NULL);
    E("F29 %s.badindex.isnull=%d", tag, bad == NULL);
    if (bad) CGImageRelease(bad);
    CFDictionaryRef badp = CGImageSourceCopyPropertiesAtIndex(src, 9, NULL);
    E("F29 %s.badprops.isnull=%d", tag, badp == NULL);
    if (badp) CFRelease(badp);
}

/* ---- sections ---- */
static void sec_types(void)
{
    CFArrayRef sids = CGImageSourceCopyTypeIdentifiers();
    E("F29 srcids.count=%ld", sids ? (long)CFArrayGetCount(sids) : -1L);
    if (sids) { for (CFIndex i = 0; i < CFArrayGetCount(sids); i++) E("F29 srcid %s", cstr((CFStringRef)CFArrayGetValueAtIndex(sids, i))); CFRelease(sids); }
    CFArrayRef dids = CGImageDestinationCopyTypeIdentifiers();
    E("F29 dstids.count=%ld", dids ? (long)CFArrayGetCount(dids) : -1L);
    if (dids) { for (CFIndex i = 0; i < CFArrayGetCount(dids); i++) E("F29 dstid %s", cstr((CFStringRef)CFArrayGetValueAtIndex(dids, i))); CFRelease(dids); }
    INFO("src.typeid=%lu dst.typeid=%lu", (unsigned long)CGImageSourceGetTypeID(), (unsigned long)CGImageDestinationGetTypeID());
}

static CFDataRef fixture_rgba(void)
{
    static const unsigned char px[16] = {255,0,0,255, 0,255,0,255, 0,0,255,255, 255,255,0,255};
    return make_png(2, 2, 8, 6, px, 8, NULL, 0);
}
static CFDataRef fixture_rgb_phys(void)
{
    static const unsigned char px[18] = {10,20,30, 40,50,60, 70,80,90, 100,110,120, 130,140,150, 160,170,180};
    static const unsigned char phys[9] = {0,0,0x0b,0x13, 0,0,0x0b,0x13, 1};
    static const unsigned char gama[4] = {0,0,0xb1,0x8f};
    chunk_spec ex[2] = {{"gAMA", gama, 4}, {"pHYs", phys, 9}};
    return make_png(3, 2, 8, 2, px, 9, ex, 2);
}
static CFDataRef fixture_gray(void)
{
    static const unsigned char px[4] = {0, 85, 170, 255};
    return make_png(4, 1, 8, 0, px, 4, NULL, 0);
}
static CFDataRef fixture_la(void)
{
    static const unsigned char px[4] = {200,255, 100,128};
    return make_png(2, 1, 8, 4, px, 4, NULL, 0);
}
static CFDataRef fixture_palette(void)
{
    static const unsigned char px[2] = {0, 1};
    static const unsigned char plte[6] = {255,0,0, 0,0,255};
    chunk_spec ex[1] = {{"PLTE", plte, 6}};
    return make_png(2, 1, 8, 3, px, 2, ex, 1);
}

static void sec_src(void)
{
    struct { const char *tag; CFDataRef data; int sha; } cases[6];
    cases[0] = (typeof(cases[0])){"pngrgba", fixture_rgba(), 1};
    cases[1] = (typeof(cases[0])){"pngrgbphys", fixture_rgb_phys(), 1};
    cases[2] = (typeof(cases[0])){"pnggray", fixture_gray(), 1};
    cases[3] = (typeof(cases[0])){"pngla", fixture_la(), 0};
    cases[4] = (typeof(cases[0])){"pngpal", fixture_palette(), 1};
    cases[5] = (typeof(cases[0])){"jpeg", CFDataCreate(NULL, kF29Jpeg, sizeof kF29Jpeg), 0};
    for (int i = 0; i < 6; i++) {
        CGImageSourceRef s = CGImageSourceCreateWithData(cases[i].data, NULL);
        source_report(cases[i].tag, s, cases[i].sha);
        if (s) CFRelease(s);
        CFRelease(cases[i].data);
    }
    /* GIF source */
    {
        CFDataRef d = CFDataCreate(NULL, kF29Gif, sizeof kF29Gif);
        CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
        source_report("gif", s, 1);
        if (s) CFRelease(s);
        CFRelease(d);
    }
    /* garbage data */
    {
        static const char junk[] = "not an image at all........";
        CFDataRef d = CFDataCreate(NULL, junk, sizeof junk - 1);
        CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
        E("F29 garbage.srcnull=%d", s == NULL);
        if (s) {
            E("F29 garbage.type=%s", cstr(CGImageSourceGetType(s)));
            E("F29 garbage.count=%lu status=%d", (unsigned long)CGImageSourceGetCount(s), (int)CGImageSourceGetStatus(s));
            CFRelease(s);
        }
        CFRelease(d);
    }
    /* data provider source */
    {
        CFDataRef d = fixture_rgba();
        CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, CFDataGetBytePtr(d), CFDataGetLength(d), NULL);
        CGImageSourceRef s = dp ? CGImageSourceCreateWithDataProvider(dp, NULL) : NULL;
        source_report("pngprovider", s, 1);
        if (s) CFRelease(s);
        if (dp) CGDataProviderRelease(dp);
        CFRelease(d);
    }
    /* CopyProperties (primary) */
    {
        CFDataRef d = fixture_gray();
        CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
        if (s) {
            CFDictionaryRef p = CGImageSourceCopyProperties(s, NULL);
            dump_props("pngprimary", p); if (p) CFRelease(p);
            E("F29 pngprimary.primaryindex=%lu", (unsigned long)CGImageSourceGetPrimaryImageIndex(s));
            CFRelease(s);
        } else E("F29 pngprimary.src=null");
        CFRelease(d);
    }
}

static void sec_incr(void)
{
    CFDataRef d = fixture_rgba();
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex n = CFDataGetLength(d);
    /* single update, final: Complete */
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    E("F29 incr.createnull=%d status0=%d", s == NULL, s ? (int)CGImageSourceGetStatus(s) : 9999);
    if (s) {
        CGImageSourceUpdateData(s, d, true);
        E("F29 incr.status=%d statusAt=%d", (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0));
        source_report("incrpng", s, 1);
        CFRelease(s);
    }
    /* split after complete IDAT (all but trailing IEND chunk), then IEND final */
    CGImageSourceRef t = CGImageSourceCreateIncremental(NULL);
    if (t) {
        CFDataRef c1 = CFDataCreate(NULL, p, n - 12);
        CGImageSourceUpdateData(t, c1, false); CFRelease(c1);
        E("F29 incrsplit.status1=%d", (int)CGImageSourceGetStatus(t));
        source_report("incrsplit", t, 1);
        CFDataRef c2 = CFDataCreate(NULL, p + (n - 12), 12);
        CGImageSourceUpdateData(t, c2, true); CFRelease(c2);
        E("F29 incrsplit.status2=%d", (int)CGImageSourceGetStatus(t));
        CFRelease(t);
    }
    /* truncated single final update */
    CGImageSourceRef u = CGImageSourceCreateIncremental(NULL);
    if (u) {
        CFDataRef c1 = CFDataCreate(NULL, p, 20);
        CGImageSourceUpdateData(u, c1, true); CFRelease(c1);
        CFDictionaryRef props = CGImageSourceCopyPropertiesAtIndex(u, 0, NULL);
        CGImageRef img = CGImageSourceCreateImageAtIndex(u, 0, NULL);
        E("F29 incrtrunc.status=%d count=%lu propsnull=%d imgnull=%d",
          (int)CGImageSourceGetStatus(u), (unsigned long)CGImageSourceGetCount(u), props == NULL, img == NULL);
        if (props) CFRelease(props);
        if (img) CGImageRelease(img);
        CFRelease(u);
    }
    CFRelease(d);
}

static CGImageRef make_test_image(int gray)
{
    unsigned char *raw = malloc(32 * 24 * (gray ? 1 : 4));
    if (gray) {
        for (int i = 0; i < 32 * 24; i++) raw[i] = (unsigned char)((i * 37) % 256);
    } else {
        for (int y = 0; y < 24; y++) for (int x = 0; x < 32; x++) {
            unsigned char *q = raw + (y * 32 + x) * 4;
            q[0] = (unsigned char)(x * 8); q[1] = (unsigned char)(y * 10); q[2] = (unsigned char)(x + y); q[3] = 255;
        }
    }
    CGColorSpaceRef cs = gray ? CGColorSpaceCreateDeviceGray() : CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, raw, 32 * 24 * (gray ? 1 : 4), NULL);
    CGImageRef img = CGImageCreate(32, 24, 8, gray ? 8 : 32, 32 * (gray ? 1 : 4), cs,
        gray ? (CGBitmapInfo)kCGImageAlphaNone : (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big),
        dp, NULL, false, kCGRenderingIntentDefault);
    if (dp) CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return img; /* raw intentionally leaked: provider references it */
}

static void png_chunks(const char *tag, CFDataRef png)
{
    const unsigned char *p = CFDataGetBytePtr(png);
    CFIndex n = CFDataGetLength(png), i = 8;
    char seq[256] = ""; size_t off = 0;
    if (n < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) { INFO("%s notpng len=%ld", tag, (long)n); return; }
    while (i + 12 <= n) {
        unsigned len = (p[i]<<24)|(p[i+1]<<16)|(p[i+2]<<8)|p[i+3];
        char t[5] = {(char)p[i+4],(char)p[i+5],(char)p[i+6],(char)p[i+7],0};
        off += snprintf(seq + off, sizeof seq - off, "%s%s", off ? "," : "", t);
        if (len <= 32 && i + 12 + len <= (unsigned)n) {
            char hex[80] = ""; for (unsigned j = 0; j < len && j < 24; j++) snprintf(hex + j*3, 4, "%02x ", p[i+8+j]);
            E("F29 %s.chunk.%s %s", tag, t, hex);
        } else if (strcmp(t, "IDAT") == 0) {
            INFO("%s idatlen=%u pnglen=%ld", tag, len, (long)n);
        }
        i += 12 + len;
        if (!strcmp(t, "IEND")) break;
    }
    E("F29 %s.chunks=%s", tag, seq);
}

static void encode_roundtrip(const char *tag, CFStringRef uti, CGImageRef img, CFDictionaryRef props, int sha)
{
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(md, uti, 1, NULL);
    E("F29 %s.dstnull=%d", tag, dst == NULL);
    if (!dst) { CFRelease(md); return; }
    CGImageDestinationAddImage(dst, img, props);
    int ok = CGImageDestinationFinalize(dst);
    if (CFEqual(uti, CFSTR("public.png"))) E("F29 %s.finalize=%d datalen=%ld", tag, ok, (long)CFDataGetLength(md));
    else { E("F29 %s.finalize=%d", tag, ok); INFO("%s datalen=%ld", tag, (long)CFDataGetLength(md)); }
    if (CFDataGetLength(md) > 8) png_chunks(tag, md);
    CGImageSourceRef s = CGImageSourceCreateWithData(md, NULL);
    source_report(tag, s, sha);
    if (s) CFRelease(s);
    CFRelease(dst); CFRelease(md);
}

static void sec_dst(void)
{
    CGImageRef img = make_test_image(0);
    /* plain PNG */
    encode_roundtrip("dstpng", CFSTR("public.png"), img, NULL, 1);
    /* PNG with DPI properties */
    {
        const void *k[2] = { CFSTR("DPIWidth"), CFSTR("DPIHeight") };
        long long v[2] = {144, 144};
        CFNumberRef nv[2] = { CFNumberCreate(NULL, kCFNumberLongLongType, &v[0]), CFNumberCreate(NULL, kCFNumberLongLongType, &v[1]) };
        const void *vv[2] = { nv[0], nv[1] };
        CFDictionaryRef props = CFDictionaryCreate(NULL, k, vv, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        encode_roundtrip("dstpngdpi", CFSTR("public.png"), img, props, 1);
        CFRelease(props); CFRelease(nv[0]); CFRelease(nv[1]);
    }
    /* JPEG */
    encode_roundtrip("dstjpeg", CFSTR("public.jpeg"), img, NULL, 0);
    /* gray PNG */
    CGImageRef gimg = make_test_image(1);
    if (gimg) encode_roundtrip("dstpnggray", CFSTR("public.png"), gimg, NULL, 1);
    else E("F29 dstpnggray.img=null");
    if (gimg) CGImageRelease(gimg);
    /* AddImageFromSource PNG->PNG */
    {
        CFDataRef d = fixture_rgba();
        CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef dst = s ? CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL) : NULL;
        E("F29 dstfromsrc.dstnull=%d", dst == NULL);
        if (dst) {
            CGImageDestinationAddImageFromSource(dst, s, 0, NULL);
            E("F29 dstfromsrc.finalize=%d", CGImageDestinationFinalize(dst));
            CGImageSourceRef rs = CGImageSourceCreateWithData(md, NULL);
            source_report("dstfromsrc", rs, 1);
            if (rs) CFRelease(rs);
            CFRelease(dst);
        }
        if (s) CFRelease(s);
        CFRelease(md); CFRelease(d);
    }
    /* bogus UTI */
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef dst = CGImageDestinationCreateWithData(md, CFSTR("com.example.f29bogus"), 1, NULL);
        E("F29 dstbogus.dstnull=%d", dst == NULL);
        if (dst) {
            CGImageDestinationAddImage(dst, img, NULL);
            E("F29 dstbogus.finalize=%d len=%ld", CGImageDestinationFinalize(dst), (long)CFDataGetLength(md));
            CFRelease(dst);
        }
        CFRelease(md);
    }
    /* GIF destination create/finalize */
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef dst = CGImageDestinationCreateWithData(md, CFSTR("com.compuserve.gif"), 1, NULL);
        E("F29 dstgif.dstnull=%d", dst == NULL);
        if (dst) {
            CGImageDestinationAddImage(dst, img, NULL);
            int ok = CGImageDestinationFinalize(dst);
            const unsigned char *p = CFDataGetBytePtr(md);
            E("F29 dstgif.finalize=%d sig=%.6s", ok, CFDataGetLength(md) >= 6 ? (const char*)p : "");
            CGImageSourceRef rs = CGImageSourceCreateWithData(md, NULL);
            source_report("dstgif", rs, 0);
            if (rs) CFRelease(rs);
            CFRelease(dst);
        }
        CFRelease(md);
    }
    /* data consumer destination */
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGDataConsumerRef cons = CGDataConsumerCreateWithCFData(md);
        CGImageDestinationRef dst = cons ? CGImageDestinationCreateWithDataConsumer(cons, CFSTR("public.png"), 1, NULL) : NULL;
        E("F29 dstconsumer.dstnull=%d", dst == NULL);
        if (dst) {
            CGImageDestinationAddImage(dst, img, NULL);
            E("F29 dstconsumer.finalize=%d", CGImageDestinationFinalize(dst));
            CFRelease(dst);
        }
        if (cons) CGDataConsumerRelease(cons);
        CFRelease(md);
    }
    if (img) CGImageRelease(img);
}

static const char *tmpdir(void)
{
    const char *e = getenv("F29_TMP");
    return e ? e : "/tmp";
}
static void sec_url(void)
{
    char path[512]; snprintf(path, sizeof path, "%s/f29-src.png", tmpdir());
    CFDataRef d = fixture_rgb_phys();
    FILE *f = fopen(path, "wb");
    E("F29 url.writeok=%d", f != NULL);
    if (f) { fwrite(CFDataGetBytePtr(d), 1, CFDataGetLength(d), f); fclose(f); }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8*)path, strlen(path), false);
    CGImageSourceRef s = url ? CGImageSourceCreateWithURL(url, NULL) : NULL;
    source_report("urlpng", s, 1);
    if (s) CFRelease(s);
    if (url) CFRelease(url);
    CFRelease(d);
    /* destination to URL */
    char dpath[512]; snprintf(dpath, sizeof dpath, "%s/f29-dst.png", tmpdir());
    CFURLRef durl = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8*)dpath, strlen(dpath), false);
    CGImageRef img = make_test_image(0);
    CGImageDestinationRef dst = (durl && img) ? CGImageDestinationCreateWithURL(durl, CFSTR("public.png"), 1, NULL) : NULL;
    E("F29 url.dstnull=%d", dst == NULL);
    if (dst) {
        CGImageDestinationAddImage(dst, img, NULL);
        E("F29 url.finalize=%d", CGImageDestinationFinalize(dst));
        CGImageSourceRef rs = CGImageSourceCreateWithURL(durl, NULL);
        source_report("urldstpng", rs, 1);
        if (rs) CFRelease(rs);
        CFRelease(dst);
    }
    if (img) CGImageRelease(img);
    if (durl) CFRelease(durl);
}

int main(int argc, char **argv)
{
    const char *section = argc > 1 ? argv[1] : "all";
    const char *golden = argc > 2 ? argv[2] : NULL;
    int want_types = !strcmp(section, "all") || !strcmp(section, "types");
    int want_src = !strcmp(section, "all") || !strcmp(section, "src");
    int want_incr = !strcmp(section, "all") || !strcmp(section, "incr");
    int want_dst = !strcmp(section, "all") || !strcmp(section, "dst");
    int want_url = !strcmp(section, "all") || !strcmp(section, "url");
    E("F29 BEGIN section=%s", section);
    if (want_types) sec_types();
    if (want_src) sec_src();
    if (want_incr) sec_incr();
    if (want_dst) sec_dst();
    if (want_url) sec_url();

    int total = 0, matches = 0;
    if (golden && strcmp(golden, "-")) {
        FILE *gf = fopen(golden, "r");
        if (!gf) { printf("DIFF golden-unreadable %s\n", golden); }
        else {
            char **gold = NULL; int ng = 0, cap = 0; char buf[1024];
            while (fgets(buf, sizeof buf, gf)) {
                buf[strcspn(buf, "\n")] = 0;
                if (strncmp(buf, "F29 ", 4) && strcmp(buf, "F29-END")) continue;
                if (!strcmp(buf, "F29 matches=0 total=0") || !strncmp(buf, "F29 matches=", 12)) continue;
                if (ng == cap) { cap = cap ? cap * 2 : 256; gold = realloc(gold, cap * sizeof(char*)); }
                gold[ng++] = strdup(buf);
            }
            fclose(gf);
            /* our comparable lines: all F29 lines except BEGIN and the matches line (not yet emitted) */
            char **mine = NULL; int nm = 0, mcap = 0;
            for (int i = 0; i < nlines; i++) {
                if (strncmp(lines[i], "F29 ", 4)) continue;
                if (!strncmp(lines[i], "F29 BEGIN", 9)) continue;
                if (nm == mcap) { mcap = mcap ? mcap * 2 : 256; mine = realloc(mine, mcap * sizeof(char*)); }
                mine[nm++] = lines[i];
            }
            total = ng;
            int lim = ng < nm ? ng : nm;
            for (int i = 0; i < lim; i++) {
                if (!strcmp(mine[i], gold[i])) matches++;
                else printf("DIFF got[%s] want[%s]\n", mine[i], gold[i]);
            }
            for (int i = lim; i < ng; i++) printf("DIFF missing[%s]\n", gold[i]);
            for (int i = lim; i < nm; i++) printf("DIFF extra[%s]\n", mine[i]);
            fflush(stdout);
        }
    } else {
        for (int i = 0; i < nlines; i++) if (!strncmp(lines[i], "F29 ", 4) && strncmp(lines[i], "F29 BEGIN", 9)) total++;
        matches = total;
    }
    printf("F29 matches=%d total=%d\n", matches, total); fflush(stdout);
    printf("F29-END\n"); fflush(stdout);
    return matches == total ? 0 : 1;
}
