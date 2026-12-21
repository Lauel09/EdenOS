/* SPDX-License-Identifier: MPL-2.0 */
/* Stock-SDK probe for P8-IMG-1: PDFium-backed CGPDFDocument/CGPDFPage/CGContextDrawPDFPage
 * and %PDF-1.7 Type0/CIDFontType2/FontFile2/ToUnicode CGPDFContext round-trip.
 *
 * Modes:
 *   --gen-ref <fixture_dir> <ref_dir>   (run on macOS host to save Apple CoreGraphics RGBA references)
 *   --verify  <fixture_dir> <ref_dir>   (run on EdenOS guest or host to verify all checks + PSNR > 45 dB)
 */

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <objc/message.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gFails = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        printf("PASS %s%s%s\n", name, detail ? " : " : "", detail ? detail : "");
    } else {
        printf("FAIL %s%s%s\n", name, detail ? " : " : "", detail ? detail : "");
        gFails++;
    }
    fflush(stdout);
}

static uint64_t fnv1a_64(const uint8_t *data, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static uint8_t *render_page_rgba(CGPDFPageRef page, int scale, int *outW, int *outH) {
    CGRect box = CGPDFPageGetBoxRect(page, kCGPDFMediaBox);
    int w = (int)ceil(box.size.width * scale);
    int h = (int)ceil(box.size.height * scale);
    if (w <= 0 || h <= 0)
        return NULL;
    size_t stride = (size_t)w * 4;
    uint8_t *buf = (uint8_t *)calloc((size_t)h, stride);
    if (!buf)
        return NULL;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, stride, cs,
                                             kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return NULL;
    }

    /* White page backing */
    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));

    if (scale != 1)
        CGContextScaleCTM(ctx, (CGFloat)scale, (CGFloat)scale);
    CGContextDrawPDFPage(ctx, page);
    CGContextRelease(ctx);

    *outW = w;
    *outH = h;
    return buf;
}

static double compute_psnr(const uint8_t *a, const uint8_t *b, size_t nbytes) {
    double mse = 0.0;
    for (size_t i = 0; i < nbytes; i++) {
        double d = (double)a[i] - (double)b[i];
        mse += d * d;
    }
    mse /= (double)nbytes;
    if (mse <= 1e-12)
        return 99.99;
    return 10.0 * log10((255.0 * 255.0) / mse);
}

static int count_nonwhite_pixels(const uint8_t *rgba, int w, int h, int x0, int y0, int x1, int y1) {
    int count = 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            const uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4;
            if (p[0] < 245 || p[1] < 245 || p[2] < 245)
                count++;
        }
    }
    return count;
}

static int write_file(const char *path, const uint8_t *buf, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    size_t nw = fwrite(buf, 1, len, f);
    fclose(f);
    return nw == len;
}

static uint8_t *read_file(const char *path, size_t *outLen) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (nr != (size_t)sz) { free(buf); return NULL; }
    *outLen = (size_t)sz;
    return buf;
}

static int bytes_contain(const uint8_t *hay, size_t hayLen, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0 || hayLen < nlen) return 0;
    for (size_t i = 0; i + nlen <= hayLen; i++) {
        if (memcmp(hay + i, needle, nlen) == 0)
            return 1;
    }
    return 0;
}

typedef struct {
    CGPDFDocumentRef doc;
    uint64_t expectedHash;
    int iters;
    int mismatches;
} StressArgs;

static void *stress_worker(void *arg) {
    StressArgs *sa = (StressArgs *)arg;
    for (int i = 0; i < sa->iters; i++) {
        @autoreleasepool {
            CGPDFPageRef page = CGPDFDocumentGetPage(sa->doc, 1);
            if (!page) {
                sa->mismatches++;
                continue;
            }
            int w = 0, h = 0;
            uint8_t *rgba = render_page_rgba(page, 1, &w, &h);
            if (!rgba || w != 200 || h != 200) {
                sa->mismatches++;
                free(rgba);
                continue;
            }
            uint64_t hash = fnv1a_64(rgba, (size_t)w * (size_t)h * 4);
            free(rgba);
            if (hash != sa->expectedHash)
                sa->mismatches++;
        }
    }
    return NULL;
}

static CGPDFDocumentRef open_pdf_file(const char *path, int viaProvider) {
    if (viaProvider) {
        size_t len = 0;
        uint8_t *bytes = read_file(path, &len);
        if (!bytes) return NULL;
        CFDataRef data = CFDataCreate(NULL, bytes, (CFIndex)len);
        free(bytes);
        CGDataProviderRef dp = CGDataProviderCreateWithCFData(data);
        CFRelease(data);
        CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(dp);
        CGDataProviderRelease(dp);
        return doc;
    } else {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
        CGPDFDocumentRef doc = CGPDFDocumentCreateWithURL(url);
        CFRelease(url);
        return doc;
    }
}

static void verify_fixture(const char *name, const char *pdfPath, const char *refDir,
                           const char *password, int expMajor, int expMinor,
                           int checkPSNR, int genRefMode) {
    char label[128];
    char msg[256];

    CGPDFDocumentRef doc = open_pdf_file(pdfPath, password != NULL ? 1 : 0);
    snprintf(label, sizeof(label), "%s.open", name);
    check(doc != NULL, label, pdfPath);
    if (!doc) return;

    if (password != NULL) {
        snprintf(label, sizeof(label), "%s.encrypted", name);
        check(CGPDFDocumentIsEncrypted(doc) && !CGPDFDocumentIsUnlocked(doc), label, "locked before unlock");

        snprintf(label, sizeof(label), "%s.wrong_pw_rejected", name);
        check(!CGPDFDocumentUnlockWithPassword(doc, "WrongPassword!"), label, "rejected bad password");

        snprintf(label, sizeof(label), "%s.aes256_unlock", name);
        bool unlocked = CGPDFDocumentUnlockWithPassword(doc, password);
        check(unlocked && CGPDFDocumentIsUnlocked(doc), label, "AES-256 V5/R6 unlocked");
    }

    int maj = 0, min = 0;
    CGPDFDocumentGetVersion(doc, &maj, &min);
    snprintf(label, sizeof(label), "%s.version", name);
    snprintf(msg, sizeof(msg), "got %d.%d expected %d.%d", maj, min, expMajor, expMinor);
    check(maj == expMajor && min == expMinor, label, msg);

    size_t nPages = CGPDFDocumentGetNumberOfPages(doc);
    snprintf(label, sizeof(label), "%s.page_count", name);
    snprintf(msg, sizeof(msg), "pages=%zu", nPages);
    check(nPages == 1, label, msg);

    CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
    snprintf(label, sizeof(label), "%s.get_page", name);
    check(page != NULL, label, NULL);
    if (!page) { CGPDFDocumentRelease(doc); return; }

    CGRect media = CGPDFPageGetBoxRect(page, kCGPDFMediaBox);
    int rot = CGPDFPageGetRotationAngle(page);
    CGAffineTransform xf = CGPDFPageGetDrawingTransform(page, kCGPDFCropBox, CGRectMake(0, 0, 200, 200), 0, true);
    snprintf(label, sizeof(label), "%s.geometry", name);
    snprintf(msg, sizeof(msg), "media=(%.0f,%.0f) rot=%d xf.a=%.2f", media.size.width, media.size.height, rot, xf.a);
    check(fabs(media.size.width - 200.0) < 0.5 && fabs(media.size.height - 200.0) < 0.5 && rot == 0 && fabs(xf.a - 1.0) < 0.01, label, msg);

    for (int scale = 1; scale <= 2; scale++) {
        int w = 0, h = 0;
        uint8_t *rgba = render_page_rgba(page, scale, &w, &h);
        size_t nbytes = (size_t)w * (size_t)h * 4;
        int nonwhite = rgba ? count_nonwhite_pixels(rgba, w, h, 0, 0, w, h) : 0;
        uint64_t hash = rgba ? fnv1a_64(rgba, nbytes) : 0;

        snprintf(label, sizeof(label), "%s.render_%dx", name, scale);
        snprintf(msg, sizeof(msg), "%dx%d nonwhite=%d fnv1a=%016llx", w, h, nonwhite, (unsigned long long)hash);
        check(rgba != NULL && w == 200 * scale && h == 200 * scale && nonwhite > 100 * scale * scale, label, msg);

        char refPath[512];
        snprintf(refPath, sizeof(refPath), "%s/%s_%dx.rgba", refDir, name, scale);
        if (genRefMode && rgba) {
            write_file(refPath, rgba, nbytes);
        } else if (!genRefMode && rgba && checkPSNR) {
            size_t refLen = 0;
            uint8_t *refBuf = read_file(refPath, &refLen);
            snprintf(label, sizeof(label), "%s.psnr_%dx", name, scale);
            if (refBuf && refLen == nbytes) {
                double psnr = compute_psnr(rgba, refBuf, nbytes);
                snprintf(msg, sizeof(msg), "PSNR=%.2f dB (threshold > 45.0 dB)", psnr);
                check(psnr > 45.0, label, msg);
                free(refBuf);
            } else {
                check(0, label, "missing or mismatched reference file");
                free(refBuf);
            }
        }
        free(rgba);
    }

    CGPDFDocumentRelease(doc);
}

static size_t consumer_put_bytes(void *info, const void *buffer, size_t count) {
    CFMutableDataRef data = (CFMutableDataRef)info;
    CFDataAppendBytes(data, (const UInt8 *)buffer, (CFIndex)count);
    return count;
}

static void verify_cgpdfcontext_roundtrip(void) {
    CFMutableDataRef pdfData = CFDataCreateMutable(NULL, 0);
    CGDataConsumerCallbacks cbs = { consumer_put_bytes, NULL };
    CGDataConsumerRef consumer = CGDataConsumerCreate(pdfData, &cbs);
    CGRect media = CGRectMake(0, 0, 240, 200);
    CGContextRef pdfCtx = CGPDFContextCreate(consumer, &media, NULL);
    CGDataConsumerRelease(consumer);

    check(pdfCtx != NULL, "cgpdfcontext.create", "CGPDFContextCreate succeeded");
    if (!pdfCtx) { CFRelease(pdfData); return; }

    CGPDFContextBeginPage(pdfCtx, NULL);

    /* 1. White background + vector shapes */
    CGContextSetRGBFillColor(pdfCtx, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(pdfCtx, media);
    CGContextSetRGBFillColor(pdfCtx, 0.15, 0.40, 0.85, 1.0);
    CGContextFillRect(pdfCtx, CGRectMake(16, 16, 90, 50));
    CGContextSetRGBStrokeColor(pdfCtx, 0.85, 0.15, 0.15, 1.0);
    CGContextSetLineWidth(pdfCtx, 3.0);
    CGContextStrokeRect(pdfCtx, CGRectMake(16, 16, 90, 50));

    /* 2. Embedded 16x16 RGB image */
    uint8_t imgPx[16 * 16 * 4];
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            size_t idx = (size_t)(y * 16 + x) * 4;
            imgPx[idx + 0] = (x < 8) ? 30 : 220;
            imgPx[idx + 1] = (y < 8) ? 190 : 40;
            imgPx[idx + 2] = 120;
            imgPx[idx + 3] = 255;
        }
    }
    CFDataRef imgData = CFDataCreate(NULL, imgPx, sizeof(imgPx));
    CGDataProviderRef imgDP = CGDataProviderCreateWithCFData(imgData);
    CFRelease(imgData);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef cgImg = CGImageCreate(16, 16, 8, 32, 16 * 4, cs,
                                     kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                     imgDP, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(cs);
    CGDataProviderRelease(imgDP);
    if (cgImg) {
        CGContextDrawImage(pdfCtx, CGRectMake(130, 16, 90, 50), cgImg);
        CGImageRelease(cgImg);
    }

    /* 3. Unicode text (Latin + accented + Greek + Euro) via TrueType font */
    CGFontRef font = NULL;
    size_t fontLen = 0;
    uint8_t *fontBytes = read_file("/System/Library/Fonts/DejaVuSans.ttf", &fontLen);
    if (!fontBytes)
        fontBytes = read_file("/System/Library/Fonts/Inter-Regular.ttf", &fontLen);
    if (fontBytes) {
        CFDataRef fd = CFDataCreate(NULL, fontBytes, (CFIndex)fontLen);
        free(fontBytes);
        CGDataProviderRef fdp = CGDataProviderCreateWithCFData(fd);
        CFRelease(fd);
        font = CGFontCreateWithDataProvider(fdp);
        CGDataProviderRelease(fdp);
    }
    if (!font)
        font = CGFontCreateWithFontName(CFSTR("DejaVuSans"));
    check(font != NULL, "cgpdfcontext.load_ttf", "loaded TrueType font for Type0 emission");

    if (font) {
        CGContextSetFont(pdfCtx, font);
        CGContextSetFontSize(pdfCtx, 18.0);
        CGContextSetRGBFillColor(pdfCtx, 0.05, 0.05, 0.10, 1.0);
        /* Build glyphs for "EdenOS Café αβγ €" via O2Font / CGFont glyph mapping */
        const uint16_t codepoints[] = {
            'E','d','e','n','O','S',' ','C','a','f',0x00E9,' ',0x03B1,0x03B2,0x03B3,' ',0x20AC
        };
        size_t count = sizeof(codepoints) / sizeof(codepoints[0]);
        CGGlyph glyphs[32];
        CGPoint positions[32];
        /* Use CGFontGetGlyphWithGlyphName / O2Font glyphForUnicode if available;
           on EdenOS CGFont is O2Font so we can query glyphForUnicode: directly! */
        CGFloat penX = 16.0;
        size_t validGlyphs = 0;
        for (size_t i = 0; i < count; i++) {
            CGGlyph g = 0;
            if ([(id)font respondsToSelector:@selector(glyphForUnicode:)]) {
                g = ((uint16_t (*)(id, SEL, uint16_t))objc_msgSend)((id)font, @selector(glyphForUnicode:), codepoints[i]);
            }
            if (g == 0) {
                /* Fallback for standard ASCII on macOS host */
                char nameBuf[16];
                if (codepoints[i] >= 'A' && codepoints[i] <= 'Z') {
                    snprintf(nameBuf, sizeof(nameBuf), "%c", (char)codepoints[i]);
                    CFStringRef gn = CFStringCreateWithCString(NULL, nameBuf, kCFStringEncodingASCII);
                    g = CGFontGetGlyphWithGlyphName(font, gn);
                    CFRelease(gn);
                }
            }
            if (g != 0) {
                glyphs[validGlyphs] = g;
                positions[validGlyphs] = CGPointMake(penX, 120.0);
                penX += 11.5;
                validGlyphs++;
            }
        }
        /* Actually use direct ObjC msgSend for uint16_t arg cleanly */
        CGContextSetTextMatrix(pdfCtx, CGAffineTransformIdentity);
        if (validGlyphs > 0) {
            CGContextShowGlyphsAtPositions(pdfCtx, glyphs, positions, validGlyphs);
        }
        CGFontRelease(font);
    }

    CGPDFContextEndPage(pdfCtx);
    CGPDFContextClose(pdfCtx);
    CGContextRelease(pdfCtx);

    const uint8_t *raw = CFDataGetBytePtr(pdfData);
    size_t rawLen = (size_t)CFDataGetLength(pdfData);
    char msg[256];
    snprintf(msg, sizeof(msg), "bytes=%zu", rawLen);
    check(rawLen > 500 && memcmp(raw, "%PDF-1.7", 8) == 0, "cgpdfcontext.header_1_7", msg);
    check(bytes_contain(raw, rawLen, "/Type0") && bytes_contain(raw, rawLen, "/CIDFontType2"),
          "cgpdfcontext.type0_cidfont2", "contains /Type0 and /CIDFontType2");
    check(bytes_contain(raw, rawLen, "/FontFile2") && bytes_contain(raw, rawLen, "/ToUnicode"),
          "cgpdfcontext.fontfile2_tounicode", "contains /FontFile2 and /ToUnicode");

    /* Re-open generated %PDF-1.7 via CGPDFDocumentCreateWithProvider (PDFium) */
    CGDataProviderRef roundDP = CGDataProviderCreateWithCFData(pdfData);
    CGPDFDocumentRef roundDoc = CGPDFDocumentCreateWithProvider(roundDP);
    CGDataProviderRelease(roundDP);
    check(roundDoc != NULL, "cgpdfcontext.reopen", "CGPDFDocumentCreateWithProvider succeeded");

    if (roundDoc) {
        int maj = 0, min = 0;
        CGPDFDocumentGetVersion(roundDoc, &maj, &min);
        snprintf(msg, sizeof(msg), "version=%d.%d pages=%zu", maj, min, CGPDFDocumentGetNumberOfPages(roundDoc));
        check(maj == 1 && min == 7 && CGPDFDocumentGetNumberOfPages(roundDoc) == 1, "cgpdfcontext.reopen_version", msg);

        CGPDFPageRef page = CGPDFDocumentGetPage(roundDoc, 1);
        int w = 0, h = 0;
        uint8_t *rgba = page ? render_page_rgba(page, 1, &w, &h) : NULL;
        if (rgba && w == 240 && h == 200) {
            /* Note: RGBA buffer is top-down (y=0 is PDF top y=200; PDF y=16..66 is buf y=134..184; PDF y=120..140 is buf y=60..80) */
            int vecInk = count_nonwhite_pixels(rgba, w, h, 16, 134, 106, 184);
            int imgInk = count_nonwhite_pixels(rgba, w, h, 130, 134, 220, 184);
            int txtInk = count_nonwhite_pixels(rgba, w, h, 10, 40, 230, 100);
            snprintf(msg, sizeof(msg), "vecInk=%d imgInk=%d txtInk=%d", vecInk, imgInk, txtInk);
            check(vecInk > 2000 && imgInk > 2000 && txtInk > 100, "cgpdfcontext.roundtrip_render", msg);
        } else {
            check(0, "cgpdfcontext.roundtrip_render", "failed to render round-trip page");
        }
        free(rgba);
        CGPDFDocumentRelease(roundDoc);
    }

    CFRelease(pdfData);
}

static void verify_multithread_stress(const char *pdfPath) {
    CGPDFDocumentRef doc = open_pdf_file(pdfPath, 1);
    if (!doc) {
        check(0, "mt_stress.open", "failed to open fixture");
        return;
    }
    CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
    int w = 0, h = 0;
    uint8_t *base = render_page_rgba(page, 1, &w, &h);
    uint64_t baseHash = base ? fnv1a_64(base, (size_t)w * (size_t)h * 4) : 0;
    free(base);

    const int kThreads = 4;
    const int kIters = 16;
    pthread_t tids[kThreads];
    StressArgs args[kThreads];
    for (int i = 0; i < kThreads; i++) {
        args[i].doc = doc;
        args[i].expectedHash = baseHash;
        args[i].iters = kIters;
        args[i].mismatches = 0;
        pthread_create(&tids[i], NULL, stress_worker, &args[i]);
    }
    int totalMismatches = 0;
    for (int i = 0; i < kThreads; i++) {
        pthread_join(tids[i], NULL);
        totalMismatches += args[i].mismatches;
    }
    char msg[128];
    snprintf(msg, sizeof(msg), "%d threads x %d renders = %d total, mismatches=%d",
             kThreads, kIters, kThreads * kIters, totalMismatches);
    check(totalMismatches == 0 && baseHash != 0, "mt_stress.concurrent_render", msg);
    CGPDFDocumentRelease(doc);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 4) {
            fprintf(stderr, "Usage: %s <--gen-ref|--verify> <fixture_dir> <ref_dir>\n", argv[0]);
            return 2;
        }
        int genRef = (strcmp(argv[1], "--gen-ref") == 0);
        const char *fixDir = argv[2];
        const char *refDir = argv[3];

        char p1[512], p2[512], p3[512], p4[512], p5[512], p6[512];
        snprintf(p1, sizeof(p1), "%s/xref_objstm.pdf", fixDir);
        snprintf(p2, sizeof(p2), "%s/aes256_v5r6.pdf", fixDir);
        snprintf(p3, sizeof(p3), "%s/jpx_openjpeg.pdf", fixDir);
        snprintf(p4, sizeof(p4), "%s/jbig2_decode.pdf", fixDir);
        snprintf(p5, sizeof(p5), "%s/smask_transparency.pdf", fixDir);
        snprintf(p6, sizeof(p6), "%s/unicode_type0.pdf", fixDir);

        verify_fixture("xref_objstm",        p1, refDir, NULL,                1, 5, 1, genRef);
        verify_fixture("aes256_v5r6",        p2, refDir, "EdenOS-AES256-R6!", 1, 7, 1, genRef);
        verify_fixture("jpx_openjpeg",       p3, refDir, NULL,                1, 7, 1, genRef);
        verify_fixture("jbig2_decode",       p4, refDir, NULL,                1, 7, 1, genRef);
        verify_fixture("smask_transparency", p5, refDir, NULL,                1, 7, 1, genRef);
        verify_fixture("unicode_type0",      p6, refDir, NULL,                1, 7, 0, genRef);

        if (!genRef) {
            verify_cgpdfcontext_roundtrip();
            verify_multithread_stress(p1);
        }

        printf("SUMMARY FAILS=%d\n", gFails);
        fflush(stdout);
        return gFails == 0 ? 0 : 1;
    }
}
