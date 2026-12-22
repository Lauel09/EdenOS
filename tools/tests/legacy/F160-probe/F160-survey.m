/* SPDX-License-Identifier: MPL-2.0 */
/* F160 survey: named color space ICC payload structure and ICCData
   roundtrip, encoder lengths (PNG/TIFF/GIF/JPEG) over a size/type matrix,
   APNG chunk framing and decode properties. Same source on host Mac and
   guest; lines start "F160S ". */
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
extern CGColorSpaceRef CGColorSpaceCreateWithICCData(CFTypeRef data);

#define RUN_CASE(label, ...) do { \
    emit("MARK %s", label); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : 0); \
} while (0)

static void emit(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F160S ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void emitvar(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F160S var ");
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

/* ICC header bytes 24..35 are a timestamp the host stamps at creation. */
static unsigned long long fnv_masked(const unsigned char *p, size_t n)
{
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) {
        unsigned char b = (i >= 24 && i < 36) ? 0 : p[i];
        h ^= b; h *= 1099511628211ULL;
    }
    return h;
}

static uint16_t rd16be(const unsigned char *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t rd32be(const unsigned char *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static void sig4(char out[5], const unsigned char *p)
{
    for (int i = 0; i < 4; i++) out[i] = (p[i] >= 32 && p[i] < 127) ? (char)p[i] : '.';
    out[4] = 0;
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

static CGImageRef mkimg16(unsigned w, unsigned h, int spp, CGColorSpaceRef cs, CGImageAlphaInfo alpha, const unsigned short *buf)
{
    CFDataRef cf = CFDataCreate(NULL, (const unsigned char *)buf, (size_t)w * h * spp * 2);
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(cf);
    CFRelease(cf);
    CGImageRef im = CGImageCreate(w, h, 16, spp * 16, w * spp * 2, cs, alpha, dp, NULL, false, kCGRenderingIntentDefault);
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

/* ---------- ICC payload structure ---------- */
static void icc_dump(const char *label, const char *spaceName)
{
    CFStringRef nm = CFStringCreateWithCString(NULL, spaceName, kCFStringEncodingUTF8);
    CGColorSpaceRef cs = nm ? CGColorSpaceCreateWithName(nm) : NULL;
    if (nm) CFRelease(nm);
    char name[128] = "-";
    int model = -1;
    size_t ncomp = 0;
    if (cs) {
        model = (int)CGColorSpaceGetModel(cs);
        ncomp = CGColorSpaceGetNumberOfComponents(cs);
        CFStringRef n2 = CGColorSpaceCopyName(cs);
        if (n2) { CFStringGetCString(n2, name, sizeof name, kCFStringEncodingUTF8); CFRelease(n2); }
        else snprintf(name, sizeof name, "(unnamed)");
    }
    CFDataRef icc = cs ? CGColorSpaceCopyICCData(cs) : NULL;
    long len = icc ? (long)CFDataGetLength(icc) : -1L;
    unsigned long long ph = 0;
    char hdr[1200] = "-";
    if (icc && len >= 132) {
        const unsigned char *b = CFDataGetBytePtr(icc);
        ph = fnv_masked(b, (size_t)len);
        char cls[5], spc[5], pcs[5];
        sig4(cls, b + 12); sig4(spc, b + 16); sig4(pcs, b + 20);
        uint32_t ver = rd32be(b + 8), intent = rd32be(b + 64), nt = rd32be(b + 128);
        size_t off = 0;
        off += snprintf(hdr + off, sizeof hdr - off, "ver=%08x cls=%s spc=%s pcs=%s intent=%u tags=%u[",
                        ver, cls, spc, pcs, intent, nt);
        for (uint32_t i = 0; i < nt && i < 48; i++) {
            if ((long)(132 + (i + 1) * 12) > len) { off += snprintf(hdr + off, sizeof hdr - off, "%sTRUNC", i ? "," : ""); break; }
            const unsigned char *e = b + 132 + i * 12;
            char ts[5]; sig4(ts, e);
            off += snprintf(hdr + off, sizeof hdr - off, "%s%s:%u:%u", i ? "," : "", ts, rd32be(e + 4), rd32be(e + 8));
        }
        snprintf(hdr + off, sizeof hdr - off, "]");
    }
    emit("SPACE.%s name=%s model=%d ncomp=%zu icclen=%ld phash=%016llx %s", label, name, model, ncomp, len, ph, hdr);
    if (icc) {
        CGColorSpaceRef rt = CGColorSpaceCreateWithICCData((CFTypeRef)icc);
        char rn[128] = "-"; int rm = -1; size_t rc = 0; long rl = -1; int same = 0;
        if (rt) {
            rm = (int)CGColorSpaceGetModel(rt);
            rc = CGColorSpaceGetNumberOfComponents(rt);
            CFStringRef n3 = CGColorSpaceCopyName(rt);
            if (n3) { CFStringGetCString(n3, rn, sizeof rn, kCFStringEncodingUTF8); CFRelease(n3); }
            CFDataRef icc2 = CGColorSpaceCopyICCData(rt);
            if (icc2) { rl = (long)CFDataGetLength(icc2); same = CFEqual(icc, icc2) ? 1 : 0; CFRelease(icc2); }
            CGColorSpaceRelease(rt);
        }
        emit("SPACE.%s.rt ok=%d model=%d ncomp=%zu len=%ld same=%d", label, rt != NULL, rm, rc, rl, same);
        emitvar("SPACE.%s.rt name=%s", label, rn);
        CFRelease(icc);
    }
    if (cs) CGColorSpaceRelease(cs);
}

/* ---------- property value formatting ---------- */
static void fmt_value(CFTypeRef v, char *buf, size_t n)
{
    if (!v) { snprintf(buf, n, "null"); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFNumberGetTypeID()) {
        double d = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
        snprintf(buf, n, "%.6g", d);
    } else if (t == CFStringGetTypeID()) {
        char s[160] = "?";
        CFStringGetCString((CFStringRef)v, s, sizeof s, kCFStringEncodingUTF8);
        snprintf(buf, n, "'%s'", s);
    } else if (t == CFBooleanGetTypeID()) {
        snprintf(buf, n, "%d", CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0);
    } else if (t == CFArrayGetTypeID()) {
        snprintf(buf, n, "arr[%ld]", (long)CFArrayGetCount((CFArrayRef)v));
    } else if (t == CFDictionaryGetTypeID()) {
        snprintf(buf, n, "dict[%ld]", (long)CFDictionaryGetCount((CFDictionaryRef)v));
    } else if (t == CFDataGetTypeID()) {
        snprintf(buf, n, "data[%ld]", (long)CFDataGetLength((CFDataRef)v));
    } else {
        snprintf(buf, n, "type%lu", (unsigned long)t);
    }
}

static int cmp_cfstr(const void *a, const void *b)
{
    char sa[160] = "", sb[160] = "";
    CFStringGetCString(*(CFStringRef *)a, sa, sizeof sa, kCFStringEncodingUTF8);
    CFStringGetCString(*(CFStringRef *)b, sb, sizeof sb, kCFStringEncodingUTF8);
    return strcmp(sa, sb);
}

static const char *const dict_keys[] = {
    "CanvasPixelWidth", "CanvasPixelHeight", "LoopCount", "DelayTime",
    "UnclampedDelayTime", "FrameInfo", "Gamma", "InterlaceType", "sRGBIntent",
    "Chromaticities", "ColorModel", "ProfileName", "PixelWidth", "PixelHeight",
    "Depth", "HasAlpha", "Orientation", "DPIWidth", "DPIHeight",
    NULL,
};

/* Enumerates by known key instead of CFDictionaryGetKeysAndValues: the
   latter crashes on the APNG property dictionaries in the guest. */
static void dict_dump(const char *label, const char *tag, CFDictionaryRef d)
{
    if (!d) { emit("%s.%s dict=null", label, tag); return; }
    CFIndex n = CFDictionaryGetCount(d);
    emit("%s.%s dictn=%ld", label, tag, (long)n);
    for (int k = 0; dict_keys[k] != NULL; k++) {
        CFStringRef key = CFStringCreateWithCString(NULL, dict_keys[k], kCFStringEncodingUTF8);
        if (!key) continue;
        CFTypeRef v = CFDictionaryGetValue(d, key);
        CFRelease(key);
        if (!v) continue;
        char vs[200];
        fmt_value(v, vs, sizeof vs);
        emit("%s.%s %s=%s", label, tag, dict_keys[k], vs);
    }
}

/* ---------- GIF ---------- */
static void gif_dump(const char *label, CFDataRef d, BOOL varOnly)
{
    if (!d) { emit("%s.gif FAIL", label); return; }
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    char hdr[7] = {0};
    if (len >= 6) memcpy(hdr, p, 6);
    int gn = (len > 10 && (p[10] & 0x80)) ? (1 << ((p[10] & 7) + 1)) : 0;
    if (varOnly) {
        emitvar("%s.gif len=%ld hash=%016llx hdr=%s packed=%02x gn=%d", label, (long)len, fnv(p, len), hdr, len > 10 ? p[10] : 0, gn);
        return;
    }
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
    printf("F160S %s.gif gct=", label);
    for (int i = 0; i < en; i++)
        printf("%02x%02x%02x,", ent[i][0], ent[i][1], ent[i][2]);
    printf("\n");
    emitvar("%s.gif hash=%016llx", label, fnv(p, len));
    fflush(stdout);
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
    printf("F160S %s.jpg markers=", label);
    CFIndex i = 2;
    CFIndex scanStart = len;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) break;
        unsigned m = p[i + 1];
        unsigned sl = (p[i + 2] << 8) | p[i + 3];
        printf("%s%02X=%u", i > 2 ? "," : "", m, sl);
        if (m == 0xC0) {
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
        int rst = 0, seqbad = 0;
        for (CFIndex k = scanStart; k + 1 < len; k++) {
            if (p[k] != 0xFF) continue;
            unsigned m = p[k + 1];
            if (m >= 0xD0 && m <= 0xD7) { if ((int)(m - 0xD0) != (rst & 7)) seqbad = 1; rst++; k++; }
            else if (m == 0x00) { k++; }
        }
        emit("%s.jpg scan rst=%d seqbad=%d eoi=%d", label, rst, seqbad,
             (len >= 2 && p[len - 2] == 0xFF && p[len - 1] == 0xD9));
    }
    emitvar("%s.jpg len=%ld scanhash=%016llx", label, (long)len,
            scanStart < len ? fnv(p + scanStart, len - scanStart) : 0ULL);
    fflush(stdout);
}

/* ---------- PNG ---------- */
static void png_dump(const char *label, CFDataRef d, BOOL roundtrip)
{
    if (!d) { emit("%s.png FAIL", label); return; }
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    CFIndex iccpChunk = 0;
    if (len >= 8 && !memcmp(p, "\x89PNG", 4)) {
        for (CFIndex pos = 8; pos + 12 <= len; ) {
            uint32_t clen = rd32be(p + pos);
            if (!memcmp(p + pos + 4, "iCCP", 4)) { iccpChunk = clen; break; }
            pos += 12 + clen;
        }
    }
    if (iccpChunk) emit("%s.png lenx=%ld chunks:", label, (long)(len - iccpChunk));
    else emit("%s.png len=%ld chunks:", label, (long)len);
    char varbuf[512] = {0};
    if (len >= 8 && !memcmp(p, "\x89PNG", 4)) {
        int first = 1;
        for (CFIndex pos = 8; pos + 12 <= len; ) {
            uint32_t clen = rd32be(p + pos);
            if (!memcmp(p + pos + 4, "iCCP", 4)) {
                printf("%siCCP=*", first ? "" : ",");
            } else {
                printf("%s%.4s=%u", first ? "" : ",", p + pos + 4, clen);
            }
            if (!memcmp(p + pos + 4, "iCCP", 4)) {
                const unsigned char *ip = p + pos + 8;
                unsigned nl = 0;
                while (nl < clen && ip[nl]) nl++;
                printf("[name=%.*s,cm=%u", (int)nl, ip, nl + 1 < clen ? ip[nl + 1] : 0);
                if (nl + 2 < clen) {
                    const unsigned char *zp = ip + nl + 2;
                    uLongf zlen = 1 << 20;
                    unsigned char *prof = malloc(1 << 20);
                    if (prof) {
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
    if (varbuf[0]) emitvar("%s", varbuf);
    fflush(stdout);
    if (roundtrip) {
        CGImageSourceRef src = CGImageSourceCreateWithData(d, NULL);
        CGImageRef im = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
        CGColorSpaceRef cs = im ? CGImageGetColorSpace(im) : NULL;
        CFDataRef icc = cs ? CGColorSpaceCopyICCData(cs) : NULL;
        long ilen = icc ? (long)CFDataGetLength(icc) : -1L;
        unsigned long long ih = icc ? fnv_masked(CFDataGetBytePtr(icc), ilen) : 0;
        emit("%s.png.rt img=%d cs=%d icclen=%ld phash=%016llx", label, im != NULL, cs != NULL, ilen, ih);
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
    printf("F160S %s.tif ifd@", label);
    for (unsigned i = 0; i < n; i++) {
        const unsigned char *e = p + ifd + 2 + i * 12;
        unsigned tag = be ? rd16be(e) : (e[0] | (e[1] << 8));
        unsigned type = be ? rd16be(e + 2) : (e[2] | (e[3] << 8));
        uint32_t cnt = be ? rd32be(e + 4) : (e[4] | (e[5] << 8) | (e[6] << 16) | ((uint32_t)e[7] << 24));
        uint32_t val = be ? rd32be(e + 8) : (e[8] | (e[9] << 8) | (e[10] << 16) | ((uint32_t)e[11] << 24));
        printf(" %04x:t%u:c%u=v%u", tag, type, cnt, val);
        if (tag == 0x8773 && (uint64_t)val + cnt <= (uint64_t)len)
            printf("[icc phash=%016llx]", fnv_masked(p + val, cnt));
    }
    printf("\n");
    fflush(stdout);
}

/* ---------- APNG ---------- */
static void apng_dump(const char *label, CFDataRef d)
{
    if (!d) { emit("%s.apng FAIL", label); return; }
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    printf("F160S %s.apng chunks=", label);
    if (len >= 8 && !memcmp(p, "\x89PNG", 4)) {
        int first = 1;
        for (CFIndex pos = 8; pos + 12 <= len; ) {
            uint32_t clen = rd32be(p + pos);
            const unsigned char *t = p + pos + 4;
            const unsigned char *b = p + pos + 8;
            printf("%s", first ? "" : ",");
            first = 0;
            if (!memcmp(t, "IHDR", 4) && clen >= 13) {
                printf("IHDR=%u(w=%u,h=%u,depth=%u,ctype=%u)", clen, rd32be(b), rd32be(b + 4), b[8], b[9]);
            } else if (!memcmp(t, "acTL", 4) && clen >= 8) {
                printf("acTL=%u(frames=%u,plays=%u)", clen, rd32be(b), rd32be(b + 4));
            } else if (!memcmp(t, "fcTL", 4) && clen >= 26) {
                printf("fcTL=%u(seq=%u w=%u h=%u x=%u y=%u num=%u den=%u disp=%u blend=%u)", clen,
                       rd32be(b), rd32be(b + 4), rd32be(b + 8), rd32be(b + 12), rd32be(b + 16),
                       rd16be(b + 20), rd16be(b + 22), b[24], b[25]);
            } else if (!memcmp(t, "fdAT", 4) && clen >= 4) {
                printf("fdAT=%u(seq=%u)", clen, rd32be(b));
            } else if (!memcmp(t, "iCCP", 4)) {
                printf("iCCP=*");
            } else {
                printf("%.4s=%u", t, clen);
            }
            pos += 12 + clen;
        }
    }
    printf("\n");
    emitvar("%s.apng len=%ld hash=%016llx", label, (long)len, fnv(p, len));
    fflush(stdout);
}

static void apng_decode(const char *label, CFDataRef d)
{
    CGImageSourceRef s = d ? CGImageSourceCreateWithData(d, NULL) : NULL;
    size_t count = s ? CGImageSourceGetCount(s) : 0;
    emit("%s.apng.dec count=%zu", label, count);
    if (!s) return;
    for (size_t i = 0; i < count; i++) {
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, i, NULL);
        emit("%s.apng.dec%zu img=%ux%u", label, i, im ? (unsigned)CGImageGetWidth(im) : 0, im ? (unsigned)CGImageGetHeight(im) : 0);
        if (im) CGImageRelease(im);
        CFDictionaryRef pr = CGImageSourceCopyPropertiesAtIndex(s, i, NULL);
        if (pr) {
            CFDictionaryRef sub = (CFDictionaryRef)CFDictionaryGetValue(pr, kCGImagePropertyPNGDictionary);
            char tag[64]; snprintf(tag, sizeof tag, "dec%zu.png", i);
            dict_dump(label, tag, sub);
            CFRelease(pr);
        }
    }
    CFDictionaryRef cp = CGImageSourceCopyProperties(s, NULL);
    if (cp) {
        CFDictionaryRef sub = (CFDictionaryRef)CFDictionaryGetValue(cp, kCGImagePropertyPNGDictionary);
        dict_dump(label, "dec.png", sub);
        CFRelease(cp);
    }
    CFRelease(s);
}

static CFDictionaryRef sub_props(CFStringRef key, CFTypeRef val)
{
    CFStringRef keys[1] = {key};
    CFTypeRef vals[1] = {val};
    return CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 1,
                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static CFDictionaryRef num_props(CFStringRef key, double v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &v);
    CFDictionaryRef d = n ? sub_props(key, n) : NULL;
    if (n) CFRelease(n);
    return d;
}

static void case_apng(const char *label, int plays, double d1, double d2, double d3, BOOL diffSize)
{
    unsigned char b1[8 * 6 * 3], b2[8 * 6 * 3], b3[8 * 6 * 3];
    for (size_t i = 0; i < sizeof b1; i++) b1[i] = (unsigned char)(i * 37 + 11);
    for (size_t i = 0; i < sizeof b2; i++) b2[i] = (unsigned char)(200 - i * 3);
    for (size_t i = 0; i < sizeof b3; i++) b3[i] = (unsigned char)(i * 5 + 100);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGImageRef i1 = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b1);
    CGImageRef i2 = diffSize ? mkimg(4, 3, 3, rgb, kCGImageAlphaNone, b2) : mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b2);
    CGImageRef i3 = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b3);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, CFSTR("public.png"), 3, NULL);
    CFDictionaryRef g1 = num_props(CFSTR("DelayTime"), d1);
    CFDictionaryRef g2 = num_props(CFSTR("DelayTime"), d2);
    CFDictionaryRef g3 = num_props(CFSTR("DelayTime"), d3);
    CFDictionaryRef p1 = sub_props(kCGImagePropertyPNGDictionary, g1);
    CFDictionaryRef p2 = sub_props(kCGImagePropertyPNGDictionary, g2);
    CFDictionaryRef p3 = sub_props(kCGImagePropertyPNGDictionary, g3);
    if (dst) {
        double lv = plays;
        CFNumberRef ln = CFNumberCreate(NULL, kCFNumberDoubleType, &lv);
        CFDictionaryRef ld = sub_props(CFSTR("LoopCount"), ln);
        CFDictionaryRef lp = sub_props(kCGImagePropertyPNGDictionary, ld);
        CGImageDestinationSetProperties(dst, lp);
        CFRelease(lp); CFRelease(ld); CFRelease(ln);
        CGImageDestinationAddImage(dst, i1, p1);
        CGImageDestinationAddImage(dst, i2, p2);
        CGImageDestinationAddImage(dst, i3, p3);
    }
    BOOL ok = dst ? CGImageDestinationFinalize(dst) : NO;
    emit("%s.apng.enc ok=%d", label, ok ? 1 : 0);
    if (ok) { apng_dump(label, out); apng_decode(label, out); }
    if (dst) CFRelease(dst);
    CFRelease(out);
    CFRelease(p1); CFRelease(p2); CFRelease(p3);
    CFRelease(g1); CFRelease(g2); CFRelease(g3);
    CGImageRelease(i1); CGImageRelease(i2); CGImageRelease(i3);
    CGColorSpaceRelease(rgb);
}

/* No per-frame delay and no loop properties: pins the encoder defaults. */
static void case_apng_nodelay(const char *label)
{
    unsigned char b1[8 * 6 * 3], b2[8 * 6 * 3];
    for (size_t i = 0; i < sizeof b1; i++) b1[i] = (unsigned char)(i * 37 + 11);
    for (size_t i = 0; i < sizeof b2; i++) b2[i] = (unsigned char)(200 - i * 3);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGImageRef i1 = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b1);
    CGImageRef i2 = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b2);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, CFSTR("public.png"), 2, NULL);
    if (dst) {
        CGImageDestinationAddImage(dst, i1, NULL);
        CGImageDestinationAddImage(dst, i2, NULL);
    }
    BOOL ok = dst ? CGImageDestinationFinalize(dst) : NO;
    emit("%s.apng.enc ok=%d", label, ok ? 1 : 0);
    if (ok) { apng_dump(label, out); apng_decode(label, out); }
    if (dst) CFRelease(dst);
    CFRelease(out);
    CGImageRelease(i1); CGImageRelease(i2);
    CGColorSpaceRelease(rgb);
}

/* ---------- encode dispatch ---------- */
static CFStringRef const PNGT = CFSTR("public.png");
static CFStringRef const JPGT = CFSTR("public.jpeg");
static CFStringRef const GIFT = CFSTR("com.compuserve.gif");
static CFStringRef const TIFFT = CFSTR("public.tiff");

static void enc1(const char *label, CGImageRef im, CFStringRef type)
{
    CFDataRef d = enc_data(im, type, NULL);
    if (type == PNGT) png_dump(label, d, YES);
    else if (type == JPGT) jpg_dump(label, d);
    else if (type == GIFT) gif_dump(label, d, NO);
    else if (type == TIFFT) tiff_dump(label, d);
    if (d) CFRelease(d);
}

/* Host quantizes gray+alpha GIFs through its RGBA path (palette/mincode
   differ from any exact-gray scheme): recorded, not gated. */
static void enc1_gif_var(const char *label, CGImageRef im)
{
    CFDataRef d = enc_data(im, GIFT, NULL);
    gif_dump(label, d, YES);
    if (d) CFRelease(d);
}

static void case_len(const char *label, unsigned w, unsigned h, int spp, CGColorSpaceRef cs, CGImageAlphaInfo alpha)
{
    size_t n = (size_t)w * h * spp;
    unsigned char *buf = malloc(n ? n : 1);
    if (!buf) { emit("%s oom", label); return; }
    for (size_t i = 0; i < n; i++) buf[i] = (unsigned char)(i * 37 + 11);
    CGImageRef im = mkimg(w, h, spp, cs, alpha, buf);
    free(buf);
    if (!im) { emit("%s img=null", label); return; }
    enc1(label, im, PNGT);
    enc1(label, im, TIFFT);
    if (spp <= 4) {
        if (CGColorSpaceGetModel(cs) == kCGColorSpaceModelMonochrome && alpha != kCGImageAlphaNone)
            enc1_gif_var(label, im);
        else
            enc1(label, im, GIFT);
        enc1(label, im, JPGT);
    }
    CGImageRelease(im);
}

static void case_len16(const char *label, unsigned w, unsigned h, int spp, CGColorSpaceRef cs, CGImageAlphaInfo alpha)
{
    size_t n = (size_t)w * h * spp;
    unsigned short *buf = malloc(n * 2 ? n * 2 : 1);
    if (!buf) { emit("%s oom", label); return; }
    for (size_t i = 0; i < n; i++) buf[i] = (unsigned short)(i * 1000 + 100);
    CGImageRef im = mkimg16(w, h, spp, cs, alpha, buf);
    free(buf);
    if (!im) { emit("%s img=null", label); return; }
    enc1(label, im, PNGT);
    enc1(label, im, TIFFT);
    CGImageRelease(im);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    RUN_CASE("SPACES", {
        static const char *spaces[] = {
            "kCGColorSpaceSRGB", "kCGColorSpaceDisplayP3", "kCGColorSpaceDisplayP3_PQ",
            "kCGColorSpaceDisplayP3_HLG",
            "kCGColorSpaceAdobeRGB1998", "kCGColorSpaceGenericRGB", "kCGColorSpaceGenericRGBLinear",
            "kCGColorSpaceLinearSRGB", "kCGColorSpaceExtendedSRGB", "kCGColorSpaceExtendedLinearSRGB",
            "kCGColorSpaceLinearDisplayP3", "kCGColorSpaceExtendedDisplayP3",
            "kCGColorSpaceExtendedLinearDisplayP3",
            "kCGColorSpaceITUR_2020",
            "kCGColorSpaceITUR_2020_sRGBGamma", "kCGColorSpaceITUR_2100_PQ", "kCGColorSpaceITUR_2100_HLG",
            "kCGColorSpaceITUR_709", "kCGColorSpaceITUR_709_PQ", "kCGColorSpaceITUR_709_HLG",
            "kCGColorSpaceLinearITUR_2020",
            "kCGColorSpaceExtendedLinearITUR_2020",
            "kCGColorSpaceDCIP3", "kCGColorSpaceROMMRGB", "kCGColorSpaceACESCGLinear",
            "kCGColorSpaceCoreMedia709",
            "kCGColorSpaceGenericGrayGamma2_2", "kCGColorSpaceGenericGray", "kCGColorSpaceLinearGray",
            "kCGColorSpaceExtendedGray", "kCGColorSpaceExtendedLinearGray",
            "kCGColorSpaceGenericCMYK", "kCGColorSpaceGenericLab", "kCGColorSpaceGenericXYZ",
            "kCGColorSpacePerceptualStandardRGB", "kCGColorSpaceGenericHDR",
        };
        for (size_t i = 0; i < sizeof spaces / sizeof spaces[0]; i++) {
            char label[64];
            snprintf(label, sizeof label, "s%zu", i);
            icc_dump(label, spaces[i]);
        }
    });
    RUN_CASE("CONST", {
        CFStringRef keys[6] = {
            kCGImagePropertyAPNGLoopCount, kCGImagePropertyAPNGDelayTime,
            kCGImagePropertyAPNGUnclampedDelayTime, kCGImagePropertyAPNGFrameInfoArray,
            kCGImagePropertyAPNGCanvasPixelWidth, kCGImagePropertyAPNGCanvasPixelHeight,
        };
        const char *names[6] = {"loop", "delay", "unclamped", "frameinfo", "canvasw", "canvash"};
        for (int i = 0; i < 6; i++) {
            char b[128] = "?";
            if (keys[i]) CFStringGetCString(keys[i], b, sizeof b, kCFStringEncodingUTF8);
            emit("CONST.apng.%s=%s", names[i], b);
        }
        char b[128] = "?";
        CFStringGetCString(kCGImagePropertyPNGDictionary, b, sizeof b, kCFStringEncodingUTF8);
        emit("CONST.pngdict=%s", b);
        CFStringGetCString(kCGImagePropertyTIFFDictionary, b, sizeof b, kCFStringEncodingUTF8);
        emit("CONST.tiffdict=%s", b);
    });
    RUN_CASE("LEN8", {
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
        case_len("M.1x1", 1, 1, 3, rgb, kCGImageAlphaNone);
        case_len("M.7x5", 7, 5, 3, rgb, kCGImageAlphaNone);
        case_len("M.33x17", 33, 17, 3, rgb, kCGImageAlphaNone);
        case_len("M.64x64", 64, 64, 3, rgb, kCGImageAlphaNone);
        case_len("M.256x16", 256, 16, 3, rgb, kCGImageAlphaNone);
        case_len("M.gray8x6", 8, 6, 1, gray, kCGImageAlphaNone);
        case_len("M.gray64", 64, 64, 1, gray, kCGImageAlphaNone);
        case_len("M.1x1gray", 1, 1, 1, gray, kCGImageAlphaNone);
        case_len("M.rgba", 8, 6, 4, rgb, kCGImageAlphaPremultipliedLast);
        case_len("M.graya", 8, 6, 2, gray, kCGImageAlphaLast);
        CGColorSpaceRelease(rgb); CGColorSpaceRelease(gray);
    });
    RUN_CASE("LEN16", {
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
        case_len16("N.rgb16", 8, 6, 3, rgb, kCGImageAlphaNone);
        case_len16("N.gray16", 8, 6, 1, gray, kCGImageAlphaNone);
        case_len16("N.rgba16", 8, 6, 4, rgb, kCGImageAlphaPremultipliedLast);
        case_len16("N.rgb16w", 33, 17, 3, rgb, kCGImageAlphaNone);
        CGColorSpaceRelease(rgb); CGColorSpaceRelease(gray);
    });
    RUN_CASE("LENSPACE", {
        struct { const char *l; const char *n; int gray; } sp[] = {
            {"p3", "kCGColorSpaceDisplayP3", 0},
            {"linear", "kCGColorSpaceLinearSRGB", 0},
            {"extgray", "kCGColorSpaceExtendedGray", 1},
            {"lineargray", "kCGColorSpaceLinearGray", 1},
            {"itur2020", "kCGColorSpaceITUR_2020", 0},
            {"genericrgb", "kCGColorSpaceGenericRGB", 0},
        };
        for (size_t i = 0; i < sizeof sp / sizeof sp[0]; i++) {
            CFStringRef n = CFStringCreateWithCString(NULL, sp[i].n, kCFStringEncodingUTF8);
            CGColorSpaceRef cs = n ? CGColorSpaceCreateWithName(n) : NULL;
            if (n) CFRelease(n);
            if (!cs) { emit("S.%s cs=null", sp[i].l); continue; }
            char label[64]; snprintf(label, sizeof label, "S.%s", sp[i].l);
            if (sp[i].gray) {
                unsigned char g[8 * 6];
                for (size_t k = 0; k < sizeof g; k++) g[k] = (unsigned char)(k * 29 + 5);
                CGImageRef im = mkimg(8, 6, 1, cs, kCGImageAlphaNone, g);
                if (im) { enc1(label, im, PNGT); enc1(label, im, TIFFT); CGImageRelease(im); }
            } else {
                unsigned char b[8 * 6 * 3];
                for (size_t k = 0; k < sizeof b; k++) b[k] = (unsigned char)(k * 37 + 11);
                CGImageRef im = mkimg(8, 6, 3, cs, kCGImageAlphaNone, b);
                if (im) { enc1(label, im, PNGT); enc1(label, im, TIFFT); enc1(label, im, JPGT); CGImageRelease(im); }
            }
            CGColorSpaceRelease(cs);
        }
    });
    RUN_CASE("APNG1", case_apng("A1", 0, 0.5, 1.25, 0.0, NO));
    RUN_CASE("APNG2", case_apng("A2", 2, 0.1, 0.1, 0.1, NO));
    RUN_CASE("APNG3", case_apng("A3", 0, 0.5, 1.25, 0.0, YES));
    RUN_CASE("APNG4", case_apng_nodelay("A4"));
    return 0;
}
