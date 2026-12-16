/* SPDX-License-Identifier: MPL-2.0 */
/* F153 survey: GIF palette/LZW/GCE structure, JPEG markers/quant/sampling/
   restart/APP13/APP14, PNG iCCP decompressed-profile roundtrip, TIFF CMYK
   IFD layout. Same source on host Mac and guest; lines start "F153S ". */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>
#include <zlib.h>

/* In CoreGraphics, but the SDK umbrella does not declare it. */
extern CFDataRef CGColorSpaceCopyICCData(CGColorSpaceRef space);

#define RUN_CASE(label, ...) do { \
    emit("MARK %s", label); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WTERMSIG(_st) : 0); \
} while (0)

static void emit(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F153S ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void emitvar(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F153S var ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static unsigned long long fnv(const unsigned char *p, size_t n)
{
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

static unsigned long long fnv_masked(const unsigned char *p, size_t n)
{
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) {
        unsigned char b = (i >= 24 && i < 36) ? 0 : p[i];
        h ^= b; h *= 1099511628211ULL;
    }
    return h;
}

static CGImageRef mkimg(unsigned w, unsigned h, int spp, CGColorSpaceRef cs, CGImageAlphaInfo alpha, const unsigned char *buf)
{
    CFDataRef cf = CFDataCreate(NULL, buf, (size_t)w * h * spp);
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(cf);
    CFRelease(cf);
    CGImageRef im = CGImageCreate(w, h, 8, spp * 8, w * spp, cs, alpha, dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    return im;
}

static CFDataRef enc_data(CGImageRef im, CFStringRef type, CFDictionaryRef props)
{
    if (!im) return NULL;
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, type, 1, NULL);
    if (!dst) { CFRelease(out); return NULL; }
    CGImageDestinationAddImage(dst, im, props);
    BOOL ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
    if (!ok) { CFRelease(out); return NULL; }
    return out;
}

static CFDictionaryRef quality_props(double q)
{
    CFNumberRef qn = CFNumberCreate(NULL, kCFNumberDoubleType, &q);
    CFStringRef keys[1] = {kCGImageDestinationLossyCompressionQuality};
    CFTypeRef vals[1] = {qn};
    CFDictionaryRef d = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(qn);
    return d;
}

/* ---------- GIF ---------- */
static void gif_dump(const char *label, CFDataRef d, BOOL varOnly, BOOL grayVar)
{
    if (!d) { emit("%s.gif FAIL", label); return; }
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    char hdr[7] = {0};
    if (len >= 6) memcpy(hdr, p, 6);
    int gn = (len > 10 && (p[10] & 0x80)) ? (1 << ((p[10] & 7) + 1)) : 0;
    if (varOnly || grayVar) {
        emitvar("%s.gif len=%ld hash=%016llx hdr=%s packed=%02x gn=%d", label, (long)len, fnv(p, len), hdr, len > 10 ? p[10] : 0, gn);
        if (grayVar) {
            printf("F153S var %s.gif gct=", label);
            for (int i = 0; i < gn; i++)
                printf("%02x%02x%02x,", p[13 + i * 3], p[14 + i * 3], p[15 + i * 3]);
            printf("\n");
            fflush(stdout);
        }
        if (varOnly) return;
        goto frames;
    }
    /* Palette order follows an Apple quantizer rule we do not reproduce
       exactly; gate the sorted multiset (content) and keep the file
       hash var. */
    emit("%s.gif len=%ld hdr=%s lsd=%u,%u packed=%02x bg=%u", label, (long)len, hdr,
         len > 11 ? p[4] | (p[5] << 8) : 0, len > 11 ? p[6] | (p[7] << 8) : 0, len > 10 ? p[10] : 0, len > 11 ? p[11] : 0);
    unsigned char ent[256][3];
    int en = gn > 256 ? 256 : gn;
    for (int i = 0; i < en; i++) {
        ent[i][0] = p[13 + i * 3]; ent[i][1] = p[14 + i * 3]; ent[i][2] = p[15 + i * 3];
    }
    for (int i = 1; i < en; i++) {
        unsigned char t[3] = {ent[i][0], ent[i][1], ent[i][2]};
        int j = i - 1;
        while (j >= 0 && (ent[j][0] > t[0] || (ent[j][0] == t[0] &&
               (ent[j][1] > t[1] || (ent[j][1] == t[1] && ent[j][2] > t[2]))))) {
            ent[j + 1][0] = ent[j][0]; ent[j + 1][1] = ent[j][1]; ent[j + 1][2] = ent[j][2];
            j--;
        }
        ent[j + 1][0] = t[0]; ent[j + 1][1] = t[1]; ent[j + 1][2] = t[2];
    }
    printf("F153S %s.gif gct=", label);
    for (int i = 0; i < en; i++)
        printf("%02x%02x%02x,", ent[i][0], ent[i][1], ent[i][2]);
    printf("\n");
    emitvar("%s.gif hash=%016llx", label, fnv(p, len));
    fflush(stdout);
frames:;
    CFIndex pos = 13 + gn * 3;
    int frame = 0;
    while (pos + 2 <= len) {
        unsigned char b = p[pos];
        if (b == 0x21 && pos + 2 < len && p[pos + 1] == 0xF9) {
            emit("%s.gif gce%d packed=%02x delay=%u trans=%u", label, frame, p[pos + 3], p[pos + 4] | (p[pos + 5] << 8), p[pos + 6]);
            pos += 2;
            while (pos < len && p[pos]) pos += 1 + p[pos];
            pos += 1;
        } else if (b == 0x21) {
            emit("%s.gif ext=%02x", label, p[pos + 1]);
            pos += 2;
            while (pos < len && p[pos]) pos += 1 + p[pos];
            pos += 1;
        } else if (b == 0x2C) {
            int lct = (p[pos + 9] & 0x80) ? (1 << ((p[pos + 9] & 7) + 1)) : 0;
            emit("%s.gif img%d %u,%u %ux%u packed=%02x lct=%d mincode=%u", label, frame,
                 p[pos + 1] | (p[pos + 2] << 8), p[pos + 3] | (p[pos + 4] << 8),
                 p[pos + 5] | (p[pos + 6] << 8), p[pos + 7] | (p[pos + 8] << 8), p[pos + 9], lct, p[pos + 10 + lct * 3]);
            pos += 10 + lct * 3 + 1;
            while (pos < len && p[pos]) pos += 1 + p[pos];
            pos += 1;
            frame++;
        } else break;
    }
}

/* ---------- JPEG ---------- */
static void jpg_dump(const char *label, CFDataRef d)
{
    if (!d) { emit("%s.jpg FAIL", label); return; }
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    printf("F153S %s.jpg markers=", label);
    CFIndex i = 2;
    CFIndex scanStart = len;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) break;
        unsigned m = p[i + 1];
        unsigned sl = (p[i + 2] << 8) | p[i + 3];
        printf("%s%02X=%u", i > 2 ? "," : "", m, sl);
        if (m == 0xDB) {
            printf("(tq%u:", p[i + 4] & 15);
            for (int k = 0; k < 64; k++) printf("%u,", p[i + 5 + k]);
            printf(")");
        } else if (m == 0xC0) {
            printf("(h=%u,w=%u,nc=%u", (p[i + 5] << 8) | p[i + 6], (p[i + 7] << 8) | p[i + 8], p[i + 9]);
            for (unsigned c = 0; c < p[i + 9]; c++)
                printf(" [%u samp=%02x tq=%u]", p[i + 10 + c * 3], p[i + 11 + c * 3], p[i + 12 + c * 3]);
            printf(")");
        } else if (m == 0xDD) {
            printf("(dri=%u)", (p[i + 4] << 8) | p[i + 5]);
        } else if (m == 0xEE) {
            printf("(app14=");
            for (unsigned k = 0; k + 2 < sl && k < 12; k++) printf("%02x", p[i + 4 + k]);
            printf(")");
        } else if (m == 0xED) {
            unsigned long long h = fnv(p + i + 4, sl - 2);
            printf("(app13hash=%016llx)", h);
        } else if (m == 0xDA) {
            printf("(nc=%u hdr=", p[i + 4]);
            for (unsigned k = 0; k + 2 < sl && k < 10; k++) printf("%02x", p[i + 4 + k]);
            printf(")");
            scanStart = i;
            break;
        }
        i += 2 + sl;
    }
    printf("\n");
    if (scanStart < len) {
        /* Entropy-stream structure: restart markers follow DRI, so their
           count and D0..D7 sequence are deterministic; the stuffing count
           depends on the entropy coder and stays var. */
        int rst = 0, seqbad = 0, stuffed = 0;
        for (CFIndex k = scanStart; k + 1 < len; k++) {
            if (p[k] != 0xFF) continue;
            unsigned m = p[k + 1];
            if (m >= 0xD0 && m <= 0xD7) { if ((int)(m - 0xD0) != (rst & 7)) seqbad = 1; rst++; k++; }
            else if (m == 0x00) { stuffed++; k++; }
        }
        emit("%s.jpg scan rst=%d seqbad=%d eoi=%d", label, rst, seqbad,
             (len >= 2 && p[len - 2] == 0xFF && p[len - 1] == 0xD9));
        emitvar("%s.jpg stuffed=%d", label, stuffed);
    }
    emitvar("%s.jpg len=%ld scanlen=%ld scanhash=%016llx", label, (long)len,
            scanStart < len ? (long)(len - scanStart) : 0,
            scanStart < len ? fnv(p + scanStart, len - scanStart) : 0ULL);
    fflush(stdout);
}

/* ---------- PNG ---------- */
static uint16_t rd16be(const unsigned char *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t rd32be(const unsigned char *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static void exif_dump(const char *label, const unsigned char *p, unsigned clen)
{
    if (clen < 8) return;
    BOOL be = p[0] == 'M';
    uint32_t ifd = be ? rd32be(p + 4) : (p[4] | (p[5] << 8) | (p[6] << 16) | ((uint32_t)p[7] << 24));
    for (int level = 0; level < 2 && ifd + 2 <= clen; level++) {
        unsigned n = be ? rd16be(p + ifd) : (p[ifd] | (p[ifd + 1] << 8));
        uint32_t sub = 0;
        printf("F153S %s.png exif%d@", label, level);
        for (unsigned i = 0; i < n && ifd + 2 + (i + 1) * 12 + 4 <= clen; i++) {
            const unsigned char *e = p + ifd + 2 + i * 12;
            unsigned tag = be ? rd16be(e) : (e[0] | (e[1] << 8));
            unsigned type = be ? rd16be(e + 2) : (e[2] | (e[3] << 8));
            uint32_t cnt = be ? rd32be(e + 4) : (e[4] | (e[5] << 8) | (e[6] << 16) | ((uint32_t)e[7] << 24));
            uint32_t val = be ? rd32be(e + 8) : (e[8] | (e[9] << 8) | (e[10] << 16) | ((uint32_t)e[11] << 24));
            printf(" %04x:t%u:c%u=v%u", tag, type, cnt, val);
            if (tag == 0x8769) sub = val;
        }
        printf("\n");
        if (!sub) break;
        ifd = sub;
    }
}

static void png_dump(const char *label, CFDataRef d, BOOL roundtrip, BOOL pixelVar)
{
    if (!d) { emit("%s.png FAIL", label); return; }
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    /* The iCCP zlib stream length depends on the host zlib version, so the
       chunk length is masked and the file length is gated without it. */
    CFIndex iccpChunk = 0;
    if (len >= 8 && !memcmp(p, "\x89PNG", 4)) {
        for (CFIndex pos = 8; pos + 12 <= len; ) {
            uint32_t clen = ((uint32_t)p[pos] << 24) | (p[pos + 1] << 16) | (p[pos + 2] << 8) | p[pos + 3];
            if (!memcmp(p + pos + 4, "iCCP", 4)) { iccpChunk = clen; break; }
            pos += 12 + clen;
        }
    }
    if (pixelVar) printf("F153S %s.png chunks=", label);
    else if (iccpChunk) printf("F153S %s.png lenx=%ld chunks=", label, (long)(len - iccpChunk));
    else printf("F153S %s.png len=%ld chunks=", label, (long)len);
    char varbuf[512] = {0};
    uint32_t idatLen = 0;
    const unsigned char *exifp = NULL;
    uint32_t exiflen = 0;
    if (len >= 8 && !memcmp(p, "\x89PNG", 4)) {
        int first = 1;
        for (CFIndex pos = 8; pos + 12 <= len; ) {
            uint32_t clen = ((uint32_t)p[pos] << 24) | (p[pos + 1] << 16) | (p[pos + 2] << 8) | p[pos + 3];
            if (pixelVar && !memcmp(p + pos + 4, "IDAT", 4)) {
                printf("%sIDAT", first ? "" : ",");
                idatLen = clen;
            } else if (!memcmp(p + pos + 4, "iCCP", 4)) {
                printf("%siCCP=*", first ? "" : ",");
            } else {
                printf("%s%.4s=%u", first ? "" : ",", p + pos + 4, clen);
            }
            if (!memcmp(p + pos + 4, "eXIf", 4)) { exifp = p + pos + 8; exiflen = clen; }
            if (!memcmp(p + pos + 4, "iCCP", 4)) {
                const unsigned char *ip = p + pos + 8;
                unsigned nl = 0;
                while (nl < clen && ip[nl]) nl++;
                printf("[name=%.*s,cm=%u", (int)nl, ip, nl + 1 < clen ? ip[nl + 1] : 0);
                if (nl + 2 < clen) {
                    const unsigned char *zp = ip + nl + 2;
                    uLongf zlen = clen - nl - 2;
                    unsigned char *prof = malloc(1 << 20);
                    if (prof) {
                        zlen = 1 << 20;
                        if (uncompress(prof, &zlen, zp, clen - nl - 2) == Z_OK)
                            printf(",plen=%lu,pmhash=%016llx", (unsigned long)zlen, fnv_masked(prof, zlen));
                        else
                            printf(",pbad");
                        free(prof);
                    }
                }
                printf("]");
                snprintf(varbuf, sizeof varbuf, "iCCP.%s chash=%016llx", label, fnv(ip + nl + 2, clen - nl - 2));
            }
            first = 0;
            pos += 12 + clen;
        }
    }
    printf("\n");
    if (exifp) exif_dump(label, exifp, exiflen);
    if (varbuf[0]) emitvar("%s", varbuf);
    if (pixelVar) emitvar("%s.png len=%ld idatlen=%u", label, (long)len, idatLen);
    fflush(stdout);
    if (roundtrip) {
        CGImageSourceRef src = CGImageSourceCreateWithData(d, NULL);
        CGImageRef im = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
        CGColorSpaceRef cs = im ? CGImageGetColorSpace(im) : NULL;
        CFDataRef icc = cs ? CGColorSpaceCopyICCData(cs) : NULL;
        long ilen = icc ? (long)CFDataGetLength(icc) : -1L;
        unsigned long long ih = icc ? fnv_masked(CFDataGetBytePtr(icc), ilen) : 0;
        emit("%s.png.rt icclen=%ld maskedhash=%016llx", label, ilen, ih);
        {
            CFStringRef cn = cs ? CGColorSpaceCopyName(cs) : NULL;
            char nb[128] = "-";
            if (cn) CFStringGetCString(cn, nb, sizeof nb, kCFStringEncodingUTF8);
            emitvar("%s.png.rtdbg src=%d im=%d cs=%d name=%s", label, src != NULL, im != NULL, cs != NULL, nb);
            if (cn) CFRelease(cn);
        }
        if (icc) CFRelease(icc);
        if (im) CGImageRelease(im);
        if (src) CFRelease(src);
    }
    emitvar("%s.png hash=%016llx", label, fnv(p, len));
    if (iccpChunk) emitvar("%s.png filelen=%ld zlen=%ld", label, (long)len, (long)iccpChunk);
}

/* ---------- TIFF ---------- */
static void tiff_dump(const char *label, CFDataRef d)
{
    if (!d) { emit("%s.tif FAIL", label); return; }
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    emit("%s.tif len=%ld hash=%016llx", label, (long)len, fnv(p, len));
    if (len < 8) return;
    BOOL be = p[0] == 'M';
    uint32_t ifd = be ? rd32be(p + 4) : (p[4] | (p[5] << 8) | (p[6] << 16) | ((uint32_t)p[7] << 24));
    if (ifd + 2 > (uint32_t)len) return;
    unsigned n = be ? rd16be(p + ifd) : (p[ifd] | (p[ifd + 1] << 8));
    printf("F153S %s.tif ifd@", label);
    for (unsigned i = 0; i < n; i++) {
        const unsigned char *e = p + ifd + 2 + i * 12;
        unsigned tag = be ? rd16be(e) : (e[0] | (e[1] << 8));
        unsigned type = be ? rd16be(e + 2) : (e[2] | (e[3] << 8));
        uint32_t cnt = be ? rd32be(e + 4) : (e[4] | (e[5] << 8) | (e[6] << 16) | ((uint32_t)e[7] << 24));
        uint32_t val = be ? rd32be(e + 8) : (e[8] | (e[9] << 8) | (e[10] << 16) | ((uint32_t)e[11] << 24));
        printf(" %04x:t%u:c%u=v%u", tag, type, cnt, val);
        if (tag == 0x8773 && (uint64_t)val + cnt <= (uint64_t)len) {
            printf("[icc hash=%016llx]", fnv_masked(p + val, cnt));
        }
    }
    printf("\n");
    fflush(stdout);
}

static CFStringRef const PNGT = CFSTR("public.png");
static CFStringRef const JPGT = CFSTR("public.jpeg");
static CFStringRef const GIFT = CFSTR("com.compuserve.gif");
static CFStringRef const TIFFT = CFSTR("public.tiff");

static BOOL gray_img(CGImageRef im)
{
    CGColorSpaceRef cs = im ? CGImageGetColorSpace(im) : NULL;
    return cs != NULL && CGColorSpaceGetModel(cs) == kCGColorSpaceModelMonochrome;
}

static void enc1(const char *label, CGImageRef im, CFStringRef type, CFDictionaryRef props)
{
    CFDataRef d = enc_data(im, type, props);
    if (type == PNGT) png_dump(label, d, YES, NO);
    else if (type == JPGT) jpg_dump(label, d);
    else if (type == GIFT) gif_dump(label, d, NO, gray_img(im));
    else if (type == TIFFT) tiff_dump(label, d);
    if (d) CFRelease(d);
}

static void case_gif_multi(BOOL withLoop)
{
    unsigned char b1[8 * 6 * 3], b2[8 * 6 * 3];
    for (size_t i = 0; i < sizeof b1; i++) b1[i] = (unsigned char)(i * 37 + 11);
    for (size_t i = 0; i < sizeof b2; i++) b2[i] = (unsigned char)(200 - i * 3);
    CGColorSpaceRef devrgb = CGColorSpaceCreateDeviceRGB();
    CGImageRef im1 = mkimg(8, 6, 3, devrgb, kCGImageAlphaNone, b1);
    CGImageRef im2 = mkimg(8, 6, 3, devrgb, kCGImageAlphaNone, b2);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, GIFT, 2, NULL);
    CFDictionaryRef propsd = NULL;
    CFDictionaryRef gifd = NULL;
    CFNumberRef lcn = NULL;
    if (dst && withLoop) {
        double lc = 0;
        lcn = CFNumberCreate(NULL, kCFNumberDoubleType, &lc);
        CFStringRef keys[1] = {kCGImagePropertyGIFLoopCount};
        CFTypeRef vals[1] = {lcn};
        gifd = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 1, NULL, NULL);
        CFStringRef dk[1] = {kCGImagePropertyGIFDictionary};
        CFTypeRef dv[1] = {gifd};
        propsd = CFDictionaryCreate(NULL, (const void **)dk, (const void **)dv, 1, NULL, NULL);
        CGImageDestinationSetProperties(dst, propsd);
    }
    double d1 = 0.5, d2 = 1.25;
    CFNumberRef n1 = CFNumberCreate(NULL, kCFNumberDoubleType, &d1);
    CFNumberRef n2 = CFNumberCreate(NULL, kCFNumberDoubleType, &d2);
    CFStringRef gk[1] = {kCGImagePropertyGIFDelayTime};
    CFTypeRef gv1[1] = {n1}; CFDictionaryRef gd1 = CFDictionaryCreate(NULL, (const void **)gk, (const void **)gv1, 1, NULL, NULL);
    CFTypeRef gv2[1] = {n2}; CFDictionaryRef gd2 = CFDictionaryCreate(NULL, (const void **)gk, (const void **)gv2, 1, NULL, NULL);
    CFStringRef pk[1] = {kCGImagePropertyGIFDictionary};
    CFTypeRef pv1[1] = {gd1}; CFDictionaryRef p1 = CFDictionaryCreate(NULL, (const void **)pk, (const void **)pv1, 1, NULL, NULL);
    CFTypeRef pv2[1] = {gd2}; CFDictionaryRef p2 = CFDictionaryCreate(NULL, (const void **)pk, (const void **)pv2, 1, NULL, NULL);
    CGImageDestinationAddImage(dst, im1, p1);
    CGImageDestinationAddImage(dst, im2, p2);
    BOOL ok = CGImageDestinationFinalize(dst);
    char lab[64];
    snprintf(lab, sizeof lab, "%s", withLoop ? "gif.multiloop" : "gif.multi");
    emit("%s ok=%d", lab, ok ? 1 : 0);
    if (ok) gif_dump(lab, out, NO, NO);
    if (propsd) CFRelease(propsd);
    if (gifd) CFRelease(gifd);
    if (lcn) CFRelease(lcn);
    CFRelease(p1); CFRelease(p2); CFRelease(gd1); CFRelease(gd2); CFRelease(n1); CFRelease(n2);
    CFRelease(dst); CFRelease(out);
    if (im1) CGImageRelease(im1);
    if (im2) CGImageRelease(im2);
    CGColorSpaceRelease(devrgb);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    CGColorSpaceRef devrgb = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef devgray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef devcmyk = CGColorSpaceCreateDeviceCMYK();
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorSpaceRef adobe = CGColorSpaceCreateWithName(kCGColorSpaceAdobeRGB1998);
    CGColorSpaceRef gencmyk = CGColorSpaceCreateWithName(kCGColorSpaceGenericCMYK);
    CGColorSpaceRef gray22 = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);

    RUN_CASE("A", {
        unsigned char buf[8 * 6 * 3];
        for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 37 + 11);
        CGImageRef im = mkimg(8, 6, 3, devrgb, kCGImageAlphaNone, buf);
        enc1("A.rgb", im, PNGT, NULL); enc1("A.rgb", im, JPGT, NULL);
        enc1("A.rgb", im, GIFT, NULL); enc1("A.rgb", im, TIFFT, NULL);
        if (im) CGImageRelease(im);
    });
    RUN_CASE("B", {
        unsigned char *buf = malloc(64 * 64 * 3);
        for (unsigned y = 0; y < 64; y++) for (unsigned x = 0; x < 64; x++) {
            unsigned char *p = buf + (y * 64 + x) * 3;
            p[0] = (unsigned char)(x * 4); p[1] = (unsigned char)(y * 4); p[2] = (unsigned char)((x + y) * 2);
        }
        CGImageRef im = mkimg(64, 64, 3, devrgb, kCGImageAlphaNone, buf);
        free(buf);
        enc1("B.grad", im, JPGT, NULL);
        double qs[5] = {0.0, 0.1, 0.5, 0.9, 1.0};
        const char *ql[5] = {"q0", "q10", "q50", "q90", "q100"};
        for (int i = 0; i < 5; i++) {
            CFDictionaryRef pr = quality_props(qs[i]);
            char lab[64]; snprintf(lab, sizeof lab, "B.grad.%s", ql[i]);
            enc1(lab, im, JPGT, pr);
            CFRelease(pr);
        }
        { CFDictionaryRef pr = quality_props(0.999); enc1("B.grad.q999", im, JPGT, pr); CFRelease(pr); }
        if (im) CGImageRelease(im);
    });
    RUN_CASE("C", {
        struct { const char *n; unsigned char c[3]; } solids[3] = {{"red", {255, 0, 0}}, {"black", {0, 0, 0}}, {"white", {255, 255, 255}}};
        for (int s = 0; s < 3; s++) {
            unsigned char buf[8 * 6 * 3];
            for (int i = 0; i < 48; i++) memcpy(buf + i * 3, solids[s].c, 3);
            CGImageRef im = mkimg(8, 6, 3, devrgb, kCGImageAlphaNone, buf);
            char lab[64]; snprintf(lab, sizeof lab, "C.%s", solids[s].n);
            enc1(lab, im, GIFT, NULL);
            if (im) CGImageRelease(im);
        }
        unsigned char buf[8 * 6 * 3];
        for (int y = 0; y < 6; y++) for (int x = 0; x < 8; x++) {
            unsigned char *p = buf + (y * 8 + x) * 3;
            unsigned char v = ((x + y) % 2) ? 255 : 0;
            p[0] = p[1] = p[2] = v;
        }
        CGImageRef im = mkimg(8, 6, 3, devrgb, kCGImageAlphaNone, buf);
        enc1("C.checker", im, GIFT, NULL);
        enc1("C.checker", im, JPGT, NULL);
        if (im) CGImageRelease(im);
    });
    RUN_CASE("D", {
        unsigned char cols[5][3] = {{200, 10, 30}, {10, 20, 30}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
        unsigned char buf[16 * 8 * 3];
        int order[5] = {3, 1, 4, 0, 2};
        for (int i = 0; i < 128; i++) memcpy(buf + i * 3, cols[order[i % 5]], 3);
        CGImageRef im = mkimg(16, 8, 3, srgb, kCGImageAlphaNone, buf);
        enc1("D.palette", im, GIFT, NULL);
        if (im) CGImageRelease(im);
    });
    RUN_CASE("E", {
        unsigned char buf[8 * 6];
        for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 29 + 5);
        CGImageRef im = mkimg(8, 6, 1, devgray, kCGImageAlphaNone, buf);
        enc1("E.gray", im, GIFT, NULL); enc1("E.gray", im, JPGT, NULL); enc1("E.gray", im, TIFFT, NULL);
        if (im) CGImageRelease(im);
        unsigned char buf2[8 * 6 * 2];
        for (int i = 0; i < 48; i++) { buf2[i * 2] = (unsigned char)(i * 5 + 10); buf2[i * 2 + 1] = (i % 3 == 0) ? 0 : 255; }
        CGImageRef im2 = mkimg(8, 6, 2, devgray, kCGImageAlphaLast, buf2);
        enc1("E.graya", im2, GIFT, NULL);
        if (im2) CGImageRelease(im2);
        CGImageRef im3 = mkimg(8, 6, 1, gray22, kCGImageAlphaNone, buf);
        enc1("E.gray22", im3, PNGT, NULL);
        if (im3) CGImageRelease(im3);
    });
    RUN_CASE("F", {
        unsigned char buf[8 * 6 * 4];
        for (int i = 0; i < 48; i++) {
            buf[i * 4] = (unsigned char)(i * 13); buf[i * 4 + 1] = (unsigned char)(i * 29);
            buf[i * 4 + 2] = (unsigned char)(i * 7 + 3);
            buf[i * 4 + 3] = (i % 3 == 0) ? 0 : ((i % 3 == 1) ? 100 : 255);
        }
        CGImageRef im = mkimg(8, 6, 4, srgb, kCGImageAlphaPremultipliedLast, buf);
        enc1("F.rgba", im, GIFT, NULL);
        if (im) CGImageRelease(im);
    });
    RUN_CASE("G", {
        unsigned char buf[8 * 6 * 4];
        for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 17 + 3);
        CGImageRef im = mkimg(8, 6, 4, devcmyk, kCGImageAlphaNone, buf);
        enc1("G.devcmyk", im, TIFFT, NULL); enc1("G.devcmyk", im, JPGT, NULL);
        {
            CFDataRef d = enc_data(im, PNGT, NULL);
            png_dump("G.devcmyk", d, NO, YES);
            if (d) CFRelease(d);
        }
        {
            CFDataRef d = enc_data(im, GIFT, NULL);
            gif_dump("G.devcmyk", d, YES, NO);
            if (d) CFRelease(d);
        }
        if (im) CGImageRelease(im);
        CGImageRef im2 = mkimg(8, 6, 4, gencmyk, kCGImageAlphaNone, buf);
        enc1("G.gencmyk", im2, TIFFT, NULL); enc1("G.gencmyk", im2, JPGT, NULL);
        if (im2) CGImageRelease(im2);
    });
    RUN_CASE("G2", {
        unsigned char *buf = malloc(64 * 64 * 4);
        for (size_t i = 0; i < 64 * 64 * 4; i++) buf[i] = (unsigned char)(i * 3 + 1);
        CGImageRef im = mkimg(64, 64, 4, devcmyk, kCGImageAlphaNone, buf);
        free(buf);
        enc1("G2.cmyk64", im, JPGT, NULL); enc1("G2.cmyk64", im, TIFFT, NULL);
        if (im) CGImageRelease(im);
    });
    RUN_CASE("G16", {
        unsigned short *buf = malloc(8 * 6 * 4 * 2);
        for (int i = 0; i < 8 * 6 * 4; i++) buf[i] = (unsigned short)(i * 1000 + 100);
        CFDataRef cf = CFDataCreate(NULL, buf, 8 * 6 * 4 * 2);
        CGDataProviderRef dp = CGDataProviderCreateWithCFData(cf);
        CFRelease(cf);
        CGImageRef im = CGImageCreate(8, 6, 16, 64, 64, devcmyk, kCGImageAlphaNone, dp, NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(dp); free(buf);
        enc1("G16.cmyk", im, TIFFT, NULL);
        if (im) CGImageRelease(im);
    });
    RUN_CASE("H", {
        unsigned char buf[8 * 6 * 3];
        for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 37 + 11);
        CGImageRef im = mkimg(8, 6, 3, adobe, kCGImageAlphaNone, buf);
        enc1("H.adobe", im, PNGT, NULL);
        { CFDictionaryRef pr = quality_props(0.5); enc1("H.adobe.q50", im, JPGT, pr); CFRelease(pr); }
        enc1("H.adobe", im, TIFFT, NULL);
        if (im) CGImageRelease(im);
        CGImageRef im2 = mkimg(8, 6, 3, srgb, kCGImageAlphaNone, buf);
        { CFDictionaryRef pr = quality_props(0.5); enc1("H.srgb.q50", im2, JPGT, pr); CFRelease(pr); }
        if (im2) CGImageRelease(im2);
    });
    RUN_CASE("I", {
        unsigned char buf[7 * 5 * 3];
        for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 41 + 7);
        CGImageRef im = mkimg(7, 5, 3, devrgb, kCGImageAlphaNone, buf);
        enc1("I.7x5", im, GIFT, NULL);
        if (im) CGImageRelease(im);
        unsigned char one[3] = {0, 0, 0};
        CGImageRef im1 = mkimg(1, 1, 3, devrgb, kCGImageAlphaNone, one);
        enc1("I.1x1", im1, GIFT, NULL);
        if (im1) CGImageRelease(im1);
        unsigned char *lbuf = malloc(33 * 17 * 3);
        for (size_t i = 0; i < 33 * 17 * 3; i++) lbuf[i] = (unsigned char)(i * 7 + 1);
        CGImageRef im3 = mkimg(33, 17, 3, devrgb, kCGImageAlphaNone, lbuf);
        free(lbuf);
        enc1("L.33x17", im3, JPGT, NULL);
        if (im3) CGImageRelease(im3);
    });
    RUN_CASE("GIFMULTI", case_gif_multi(NO));
    RUN_CASE("GIFLOOP", case_gif_multi(YES));
    RUN_CASE("GIF256", {
        unsigned char buf[16 * 16 * 3];
        for (int i = 0; i < 256; i++) {
            buf[i * 3] = (unsigned char)((i % 16) * 16);
            buf[i * 3 + 1] = (unsigned char)((i / 16) * 16);
            buf[i * 3 + 2] = 128;
        }
        CGImageRef im = mkimg(16, 16, 3, devrgb, kCGImageAlphaNone, buf);
        CFDataRef d = enc_data(im, GIFT, NULL);
        gif_dump("K.bins256", d, YES, NO);
        if (d) CFRelease(d);
        if (im) CGImageRelease(im);
    });
    CGColorSpaceRelease(devrgb); CGColorSpaceRelease(devgray); CGColorSpaceRelease(devcmyk);
    CGColorSpaceRelease(srgb); CGColorSpaceRelease(adobe); CGColorSpaceRelease(gencmyk); CGColorSpaceRelease(gray22);
    return 0;
}
