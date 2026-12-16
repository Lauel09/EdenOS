/* SPDX-License-Identifier: MPL-2.0 */
/* F151 survey: CGColorSpaceCopyICCData for device/named/variant spaces and
   the ICC payload each encoder writes (PNG iCCP, JPEG APP2, TIFF 8773).
   Same source on host Mac and guest; lines start with "F151S ". */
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
#include "F80-fixtures.h"

#define RUN_CASE(label, ...) do { \
    emit("MARK %s", label); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

static void emit(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F151S ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void emitvar(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F151S var ");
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

static void sig4(char *dst, const unsigned char *p)
{
    for (int i = 0; i < 4; i++) {
        unsigned char c = p[i];
        dst[i] = (c >= 32 && c < 127 && c != '/') ? (char)c : '_';
    }
    dst[4] = 0;
}

typedef struct { const char *label; CGColorSpaceRef cs; int gray; } space_case;

/* ICC header: size/class/color-space/PCS signatures (offsets 0/12/16/20). */
static void iccd_dump(const char *label, CGColorSpaceRef cs)
{
    char name[128] = "-";
    int model = -1;
    size_t ncomp = 0;
    if (cs) {
        model = (int)CGColorSpaceGetModel(cs);
        ncomp = CGColorSpaceGetNumberOfComponents(cs);
        CFStringRef nm = CGColorSpaceCopyName(cs);
        if (nm) {
            CFStringGetCString(nm, name, sizeof name, kCFStringEncodingUTF8);
            CFRelease(nm);
        } else snprintf(name, sizeof name, "(unnamed)");
    }
    CFDataRef icc = cs ? CGColorSpaceCopyICCData(cs) : NULL;
    long len = icc ? (long)CFDataGetLength(icc) : -1L;
    unsigned long long hash = 0;
    char hdr[64] = "-";
    if (icc && len >= 36) {
        const unsigned char *b = CFDataGetBytePtr(icc);
        hash = fnv(b, (size_t)len);
        /* Host stamps the current date/time (header bytes 24..35) into
           the generated GenericLab profile; gate every other byte. */
        if (strcmp(label, "lab") == 0) {
            unsigned char *tmp = malloc((size_t)len);
            if (tmp) {
                memcpy(tmp, b, (size_t)len);
                memset(tmp + 24, 0, 12);
                hash = fnv(tmp, (size_t)len);
                free(tmp);
            }
        }
        char cls[5], spc[5], pcs[5];
        sig4(cls, b + 12); sig4(spc, b + 16); sig4(pcs, b + 20);
        snprintf(hdr, sizeof hdr, "%ld/%s/%s/%s", len, cls, spc, pcs);
    }
    emit("ICCD.%s name=%s model=%d ncomp=%zu icclen=%ld hash=%016llx hdr=%s",
         label, name, model, ncomp, len, hash, hdr);
    if (icc) CFRelease(icc);
}

static void png_struct(const char *label, CFDataRef d)
{
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    printf("F151S %s png len=%ld chunks=", label, (long)len);
    uint32_t iccpLen = 0;
    const unsigned char *iccpPtr = NULL;
    if (len >= 8 && !memcmp(p, "\x89PNG", 4)) {
        int first = 1;
        for (CFIndex pos = 8; pos + 12 <= len; ) {
            uint32_t clen = ((uint32_t)p[pos] << 24) | (p[pos + 1] << 16) | (p[pos + 2] << 8) | p[pos + 3];
            printf("%s%.4s=%u", first ? "" : ",", p + pos + 4, clen);
            first = 0;
            if (!memcmp(p + pos + 4, "iCCP", 4)) { iccpLen = clen; iccpPtr = p + pos + 8; }
            pos += 12 + clen;
        }
    }
    printf("\n"); fflush(stdout);
    if (iccpPtr && iccpLen > 2) {
        char nm[64]; size_t ni = 0;
        while (ni < iccpLen && ni + 1 < sizeof nm && iccpPtr[ni]) { nm[ni] = (char)iccpPtr[ni]; ni++; }
        nm[ni] = 0;
        emitvar("%s png iccpname=%s iccphash=%016llx", label, nm, fnv(iccpPtr, iccpLen));
    } else {
        emitvar("%s png iccp=none", label);
    }
}

static void jpeg_struct(const char *label, CFDataRef d)
{
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    unsigned dw = 0, dh = 0, nc = 0;
    unsigned app2 = 0;
    char mbuf[768]; size_t mlen = 0;
    mbuf[0] = 0;
    if (len >= 2 && p[0] == 0xFF && p[1] == 0xD8) {
        for (CFIndex i = 2; i + 4 <= len; ) {
            if (p[i] != 0xFF) break;
            unsigned m = p[i + 1];
            unsigned sl = ((unsigned)p[i + 2] << 8) | p[i + 3];
            if (mlen + 16 < sizeof mbuf)
                mlen += (size_t)snprintf(mbuf + mlen, sizeof mbuf - mlen, "%s%02X=%u", mlen ? "," : "", m, sl);
            if (m >= 0xC0 && m <= 0xC2 && i + 9 < len) {
                dh = ((unsigned)p[i + 5] << 8) | p[i + 6];
                dw = ((unsigned)p[i + 7] << 8) | p[i + 8];
                nc = p[i + 9];
            }
            if (m == 0xE2) app2 += sl;
            if (m == 0xDA) break;
            i += 2 + sl;
        }
    }
    emit("%s jpg dw=%u dh=%u nc=%u app2=%u", label, dw, dh, nc, app2);
    emitvar("%s jpg len=%ld markers=%s", label, (long)len, mbuf);
}

/* Full IFD0 in file order: tag/type/count, plus the inline value except for
   StripOffsets (0111) whose value is layout-dependent. */
static void tiff_struct(const char *label, CFDataRef d)
{
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    if (len < 8) { emit("%s tiff len=%ld ifd=bad", label, (long)len); return; }
    int le = p[0] == 'I';
    #define TRD16(z) (le ? ((unsigned)(z)[1]<<8|(z)[0]) : ((unsigned)(z)[0]<<8|(z)[1]))
    #define TRD32(z) (le ? ((uint32_t)(z)[3]<<24|(uint32_t)(z)[2]<<16|(uint32_t)(z)[1]<<8|(z)[0]) : ((uint32_t)(z)[0]<<24|(uint32_t)(z)[1]<<16|(uint32_t)(z)[2]<<8|(z)[3]))
    uint32_t off = TRD32(p + 4);
    if (off + 2 > (uint32_t)len) { emit("%s tiff len=%ld ifd=bad", label, (long)len); return; }
    unsigned n = TRD16(p + off);
    printf("F151S %s tiff len=%ld ifd=%u:", label, (long)len, n);
    for (unsigned i = 0; i < n && off + 2 + 12 * i + 12 <= (uint32_t)len; i++) {
        const unsigned char *e = p + off + 2 + 12 * i;
        unsigned tag = TRD16(e), type = TRD16(e + 2);
        uint32_t count = TRD32(e + 4);
        static const unsigned char tsz[13] = {0,1,1,2,4,8,1,1,2,4,8,4,8};
        uint32_t total = (type <= 12) ? tsz[type] * count : 0;
        if (total <= 4 && tag != 0x0111)
            printf(" %04x/%u/%u:%u", tag, type, count, TRD32(e + 8));
        else
            printf(" %04x/%u/%u", tag, type, count);
    }
    printf("\n"); fflush(stdout);
    #undef TRD16
    #undef TRD32
}

/* GIF header facts: global/local colour table sizes and LZW minimum code. */
static void gif_struct(const char *label, CFDataRef d)
{
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    int gct = -1, gctEntries = 0, lct = -1, mincode = -1, frames = 0;
    if (len >= 13 && !memcmp(p, "GIF8", 4)) {
        gct = (p[10] & 0x80) != 0;
        gctEntries = gct ? (1 << ((p[10] & 7) + 1)) : 0;
        CFIndex pos = 13 + gctEntries * 3;
        while (pos < len && frames < 4) {
            unsigned char blk = p[pos];
            if (blk == 0x21 && pos + 1 < len) {
                pos += 2;
                while (pos < len && p[pos]) pos += 1 + p[pos];
                pos++;
            } else if (blk == 0x2C && pos + 10 <= len) {
                lct = (p[pos + 9] & 0x80) != 0;
                pos += 10 + (lct ? 3 * (1 << ((p[pos + 9] & 7) + 1)) : 0);
                if (pos < len) mincode = p[pos];
                frames++;
                break;
            } else break;
        }
    }
    emitvar("%s gif gct=%d gctn=%d lct=%d mincode=%d len=%ld", label, gct, gctEntries, lct, mincode, (long)len);
}

static void encode_one(const char *name, CGImageRef im)
{
    if (!im) { emit("ENC.%s img=null", name); return; }
    static const struct { const char *sn; CFStringRef type; } kEnc[4] = {
        {"png", CFSTR("public.png")}, {"jpg", CFSTR("public.jpeg")},
        {"gif", CFSTR("com.compuserve.gif")}, {"tiff", CFSTR("public.tiff")},
    };
    for (int t = 0; t < 4; t++) {
        CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, kEnc[t].type, 1, NULL);
        char lab[128];
        snprintf(lab, sizeof lab, "ENC.%s.%s", name, kEnc[t].sn);
        if (!dst) { emit("%s dst=null", lab); CFRelease(out); continue; }
        CGImageDestinationAddImage(dst, im, NULL);
        bool ok = CGImageDestinationFinalize(dst);
        CFRelease(dst);
        emit("%s ok=%d", lab, ok ? 1 : 0);
        if (ok) {
            if (t == 0) png_struct(lab, out);
            else if (t == 1) jpeg_struct(lab, out);
            else if (t == 2) gif_struct(lab, out);
            else tiff_struct(lab, out);
        }
        CFRelease(out);
    }
}

static CGImageRef rgbsynth(const char *label, CGColorSpaceRef cs)
{
    static unsigned char buf[8 * 6 * 3];
    for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 37 + 11);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, sizeof buf, NULL);
    CGImageRef im = CGImageCreate(8, 6, 8, 24, 24, cs, kCGImageAlphaNone,
                                  dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    if (!im) emit("SYNTH.%s img=null", label);
    return im;
}

static CGImageRef graysynth(const char *label, CGColorSpaceRef cs)
{
    static unsigned char buf[8 * 6];
    for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 29 + 5);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, sizeof buf, NULL);
    CGImageRef im = CGImageCreate(8, 6, 8, 8, 8, cs, kCGImageAlphaNone,
                                  dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    if (!im) emit("SYNTH.%s img=null", label);
    return im;
}

static CGColorSpaceRef named_cs(CFStringRef name)
{
    return CGColorSpaceCreateWithName(name);
}

static void iccd_case(void)
{
    struct { const char *label; CGColorSpaceRef cs; } cases[32];
    int n = 0;
    cases[n++] = (typeof(cases[0])){"devgray", CGColorSpaceCreateDeviceGray()};
    cases[n++] = (typeof(cases[0])){"devrgb", CGColorSpaceCreateDeviceRGB()};
    cases[n++] = (typeof(cases[0])){"devcmyk", CGColorSpaceCreateDeviceCMYK()};
    cases[n++] = (typeof(cases[0])){"srgb", named_cs(kCGColorSpaceSRGB)};
    cases[n++] = (typeof(cases[0])){"gray22", named_cs(kCGColorSpaceGenericGrayGamma2_2)};
    cases[n++] = (typeof(cases[0])){"genericgray", named_cs(kCGColorSpaceGenericGray)};
    cases[n++] = (typeof(cases[0])){"genericrgb", named_cs(kCGColorSpaceGenericRGB)};
    cases[n++] = (typeof(cases[0])){"p3", named_cs(kCGColorSpaceDisplayP3)};
    cases[n++] = (typeof(cases[0])){"adobe", named_cs(kCGColorSpaceAdobeRGB1998)};
    cases[n++] = (typeof(cases[0])){"linearsrgb", named_cs(kCGColorSpaceLinearSRGB)};
    cases[n++] = (typeof(cases[0])){"extsrgb", named_cs(kCGColorSpaceExtendedSRGB)};
    cases[n++] = (typeof(cases[0])){"extgray", named_cs(kCGColorSpaceExtendedGray)};
    cases[n++] = (typeof(cases[0])){"lineargray", named_cs(kCGColorSpaceLinearGray)};
    cases[n++] = (typeof(cases[0])){"itur2020", named_cs(kCGColorSpaceITUR_2020)};
    cases[n++] = (typeof(cases[0])){"itur709", named_cs(kCGColorSpaceITUR_709)};
    cases[n++] = (typeof(cases[0])){"genericcmyk", named_cs(kCGColorSpaceGenericCMYK)};
    cases[n++] = (typeof(cases[0])){"perceptual", named_cs(CFSTR("kCGColorSpacePerceptualStandardRGB"))};
    cases[n++] = (typeof(cases[0])){"romm", named_cs(kCGColorSpaceROMMRGB)};
    cases[n++] = (typeof(cases[0])){"lab", named_cs(kCGColorSpaceGenericLab)};
    cases[n++] = (typeof(cases[0])){"xyz", named_cs(kCGColorSpaceGenericXYZ)};
    cases[n++] = (typeof(cases[0])){"dcip3", named_cs(kCGColorSpaceDCIP3)};
    cases[n++] = (typeof(cases[0])){"generichdr", named_cs(CFSTR("kCGColorSpaceGenericHDR"))};
    CGColorSpaceRef srgb = named_cs(kCGColorSpaceSRGB);
    CGColorSpaceRef gray22 = named_cs(kCGColorSpaceGenericGrayGamma2_2);
    cases[n++] = (typeof(cases[0])){"api-ext-srgb", srgb ? CGColorSpaceCreateExtended(srgb) : NULL};
    cases[n++] = (typeof(cases[0])){"api-lin-srgb", srgb ? CGColorSpaceCreateLinearized(srgb) : NULL};
    cases[n++] = (typeof(cases[0])){"api-extlin-srgb", srgb ? CGColorSpaceCreateExtendedLinearized(srgb) : NULL};
    cases[n++] = (typeof(cases[0])){"api-ext-gray22", gray22 ? CGColorSpaceCreateExtended(gray22) : NULL};
    cases[n++] = (typeof(cases[0])){"api-lin-gray22", gray22 ? CGColorSpaceCreateLinearized(gray22) : NULL};
    cases[n++] = (typeof(cases[0])){"api-stdrange-srgb", srgb ? CGColorSpaceCreateCopyWithStandardRange(srgb) : NULL};
    if (srgb) CGColorSpaceRelease(srgb);
    if (gray22) CGColorSpaceRelease(gray22);
    for (int i = 0; i < n; i++) {
        iccd_dump(cases[i].label, cases[i].cs);
        if (cases[i].cs) CGColorSpaceRelease(cases[i].cs);
    }
    iccd_dump("null", NULL);
}

static void enc_one_space(const char *label, CGColorSpaceRef cs, int gray)
{
    if (!cs) { emit("ENC.%s cs=null", label); return; }
    CGImageRef im = gray ? graysynth(label, cs) : rgbsynth(label, cs);
    if (im) { encode_one(label, im); CGImageRelease(im); }
    else emit("ENC.%s img=null", label);
}

static void enc_case(void)
{
    CGColorSpaceRef cs;
    cs = CGColorSpaceCreateDeviceRGB(); enc_one_space("devrgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = CGColorSpaceCreateDeviceGray(); enc_one_space("devgray", cs, 1); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(kCGColorSpaceSRGB); enc_one_space("srgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(kCGColorSpaceGenericGrayGamma2_2); enc_one_space("gray22", cs, 1); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(kCGColorSpaceGenericGray); enc_one_space("genericgray", cs, 1); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(kCGColorSpaceDisplayP3); enc_one_space("p3", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(kCGColorSpaceAdobeRGB1998); enc_one_space("adobe", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(kCGColorSpaceLinearSRGB); enc_one_space("linearsrgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(kCGColorSpaceITUR_2020); enc_one_space("bt2020", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(kCGColorSpaceGenericRGB); enc_one_space("genericrgb", cs, 0); if (cs) CGColorSpaceRelease(cs);
    cs = named_cs(CFSTR("kCGColorSpacePerceptualStandardRGB")); enc_one_space("perceptual", cs, 0); if (cs) CGColorSpaceRelease(cs);
}

static CGImageRef bigsynth(CGColorSpaceRef cs, unsigned w, unsigned h, unsigned spp)
{
    size_t n = (size_t)w * h * spp;
    unsigned char *buf = malloc(n ? n : 1);
    if (!buf) return NULL;
    for (size_t i = 0; i < n; i++) buf[i] = (unsigned char)(i * 37 + 11);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, n, NULL);
    CGImageRef im = CGImageCreate(w, h, 8, spp * 8, w * spp, cs, kCGImageAlphaNone,
                                  dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    free(buf);
    return im;
}

static void big_tiff_one(const char *label, CGColorSpaceRef cs, unsigned w, unsigned h, unsigned spp)
{
    CGImageRef im = bigsynth(cs, w, h, spp);
    if (!im) { emit("%s img=null", label); return; }
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, CFSTR("public.tiff"), 1, NULL);
    if (!dst) { emit("%s dst=null", label); CFRelease(out); CGImageRelease(im); return; }
    CGImageDestinationAddImage(dst, im, NULL);
    bool ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
    emit("%s ok=%d", label, ok ? 1 : 0);
    if (ok) tiff_struct(label, out);
    CFRelease(out);
    CGImageRelease(im);
}

static void big_case(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    big_tiff_one("BIG.rgb256x256", rgb, 256, 256, 3);
    big_tiff_one("BIG.rgb2048x64", rgb, 2048, 64, 3);
    if (rgb) CGColorSpaceRelease(rgb);
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    big_tiff_one("BIG.gray512x512", gray, 512, 512, 1);
    if (gray) CGColorSpaceRelease(gray);
}

static void tiffbe_case(void)
{
    CFDataRef d = CFDataCreate(NULL, kFxTiffBeGray, kFxTiffBeGrayLen);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
    if (s) CFRelease(s);
    CFRelease(d);
    encode_one("tiffbe", im);
    if (im) CGImageRelease(im);
}

int main(int argc, char **argv)
{
    const char *only = argc > 1 ? argv[1] : NULL;
    if (!only || strstr("iccd", only)) RUN_CASE("iccd", iccd_case());
    if (!only || strstr("enc", only)) RUN_CASE("enc", enc_case());
    if (!only || strstr("big", only)) RUN_CASE("big", big_case());
    if (!only || strstr("tiffbe", only)) RUN_CASE("tiffbe", tiffbe_case());
    return 0;
}
