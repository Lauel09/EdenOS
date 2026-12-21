/* SPDX-License-Identifier: MPL-2.0 */
#import "IIOCodecs.h"
#import "IIOExifParser.h"
#import "CGImageProperties.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <setjmp.h>

/* Fast hidden bzero/__bzero for statically linked libjpeg.a (_jzero_far).
 * Avoids -O0 byte-by-byte libsystem_platform __platform_bzero overhead (~53ms
 * per 12MP JPEG MCU zeroing) without exporting symbols outside ImageIO. */
#undef bzero
#undef __bzero
__attribute__((visibility("hidden"), noinline))
static void _iio_fast_zero(void *s, size_t n) {
    uint8_t *p = (uint8_t *)s;
    while (n >= 64) {
        uint64_t *q = (uint64_t *)p;
        q[0] = 0; q[1] = 0; q[2] = 0; q[3] = 0;
        q[4] = 0; q[5] = 0; q[6] = 0; q[7] = 0;
        p += 64;
        n -= 64;
        __asm__ volatile("" : "+r"(p) : : "memory");
    }
    while (n >= 8) {
        *(uint64_t *)p = 0;
        p += 8;
        n -= 8;
        __asm__ volatile("" : "+r"(p) : : "memory");
    }
    while (n > 0) {
        *p++ = 0;
        n--;
        __asm__ volatile("" : "+r"(p) : : "memory");
    }
}

__attribute__((visibility("hidden"), noinline))
void bzero(void *s, size_t n) {
    _iio_fast_zero(s, n);
}

__attribute__((visibility("hidden"), noinline))
void __bzero(void *s, size_t n) {
    _iio_fast_zero(s, n);
}

#include <webp/decode.h>
#include <webp/encode.h>
#include <webp/demux.h>
#include <webp/mux.h>
#include <avif/avif.h>
#define TINYEXR_USE_MINIZ 0
#define TINYEXR_USE_STB_ZLIB 0
#include <tinyexr.h>
#include <tiffio.h>
#include <jpeglib.h>

/* ==================== Helpers ==================== */

static void free_data_release(void *info, const void *data, size_t size) {
    (void)info; (void)size;
    free((void *)data);
}

static void dict_set_int(CFMutableDictionaryRef d, CFStringRef k, int v) {
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberIntType, &v);
    if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); }
}

static void dict_set_double(CFMutableDictionaryRef d, CFStringRef k, double v) {
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &v);
    if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); }
}

static CGColorSpaceRef make_srgb_space(void) {
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    return cs ? cs : CGColorSpaceCreateDeviceRGB();
}

static CGColorSpaceRef make_space_from_icc_or_cicp(const uint8_t *icc, size_t iccLen,
                                                   uint16_t primaries, uint16_t transfer,
                                                   BOOL isHDR) {
    if (icc && iccLen > 0) {
        CFDataRef iccData = CFDataCreate(NULL, icc, (CFIndex)iccLen);
        if (iccData) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithICCData(iccData);
            CFRelease(iccData);
            if (cs) return cs;
        }
    }
    /* Map ISO/IEC 23091-2 (cICP) primaries & transfer to named CGColorSpace */
    if (primaries == 9) { /* BT.2020 */
        if (transfer == 16) { /* PQ */
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceITUR_2100_PQ);
            if (cs) return cs;
        } else if (transfer == 18) { /* HLG */
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceITUR_2100_HLG);
            if (cs) return cs;
        }
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceITUR_2020);
        if (cs) return cs;
    } else if (primaries == 12) { /* Display P3 */
        if (transfer == 16) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3_PQ);
            if (cs) return cs;
        } else if (transfer == 18) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3_HLG);
            if (cs) return cs;
        } else if (transfer == 8) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceLinearDisplayP3);
            if (cs) return cs;
        }
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
        if (cs) return cs;
    } else if (primaries == 1) { /* BT.709 / sRGB */
        if (transfer == 8) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceLinearSRGB);
            if (cs) return cs;
        } else if (transfer == 1) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceITUR_709);
            if (cs) return cs;
        }
    }
    (void)isHDR;
    return make_srgb_space();
}

/* Render any CGImageRef into tightly packed 8-bit unpremultiplied RGBA bytes. */
static uint8_t *copy_cgimage_rgba8(CGImageRef img, size_t *outW, size_t *outH) {
    if (!img) return NULL;
    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (w == 0 || h == 0) return NULL;
    size_t stride = w * 4;
    uint8_t *buf = (uint8_t *)calloc(h, stride);
    if (!buf) return NULL;
    CGColorSpaceRef cs = make_srgb_space();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, stride, cs,
                                             kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
    CGContextRelease(ctx);
    /* Unpremultiply for encoders expecting straight RGBA */
    for (size_t i = 0; i < w * h; i++) {
        uint8_t a = buf[i * 4 + 3];
        if (a > 0 && a < 255) {
            buf[i * 4 + 0] = (uint8_t)((buf[i * 4 + 0] * 255u + a / 2u) / a);
            buf[i * 4 + 1] = (uint8_t)((buf[i * 4 + 1] * 255u + a / 2u) / a);
            buf[i * 4 + 2] = (uint8_t)((buf[i * 4 + 2] * 255u + a / 2u) / a);
        }
    }
    if (outW) *outW = w;
    if (outH) *outH = h;
    return buf;
}

/* ==================== Sniffers ==================== */

BOOL _iio_is_webp(const uint8_t *p, size_t len) {
    return (p && len >= 12 && memcmp(p, "RIFF", 4) == 0 && memcmp(p + 8, "WEBP", 4) == 0);
}

BOOL _iio_is_avif(const uint8_t *p, size_t len) {
    if (!p || len < 12) return NO;
    if (memcmp(p + 4, "ftyp", 4) != 0) return NO;
    uint32_t boxSize = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                       ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
    if (boxSize < 12) return NO;
    if (boxSize > len) boxSize = (uint32_t)len;
    /* Check major brand */
    if (memcmp(p + 8, "avif", 4) == 0 || memcmp(p + 8, "avis", 4) == 0) return YES;
    /* Check compatible brands starting at offset 16 */
    for (uint32_t off = 16; off + 4 <= boxSize; off += 4) {
        if (memcmp(p + off, "avif", 4) == 0 || memcmp(p + off, "avis", 4) == 0) return YES;
    }
    return NO;
}

BOOL _iio_is_exr(const uint8_t *p, size_t len) {
    return (p && len >= 4 && p[0] == 0x76 && p[1] == 0x2F && p[2] == 0x31 && p[3] == 0x01);
}

BOOL _iio_tiff_uses_webp(const uint8_t *p, size_t len) {
    if (!p || len < 8) return NO;
    BOOL le = NO;
    if (p[0] == 'I' && p[1] == 'I' && p[2] == 42 && p[3] == 0) le = YES;
    else if (p[0] == 'M' && p[1] == 'M' && p[2] == 0 && p[3] == 42) le = NO;
    else return NO;

    uint32_t ifd0 = le ? ((uint32_t)p[4] | ((uint32_t)p[5] << 8) | ((uint32_t)p[6] << 16) | ((uint32_t)p[7] << 24))
                       : (((uint32_t)p[4] << 24) | ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | (uint32_t)p[7]);
    if ((size_t)ifd0 + 2 > len) return NO;
    uint16_t count = le ? (uint16_t)(p[ifd0] | ((uint16_t)p[ifd0 + 1] << 8))
                        : (uint16_t)(((uint16_t)p[ifd0] << 8) | p[ifd0 + 1]);
    for (uint16_t i = 0; i < count; i++) {
        size_t off = (size_t)ifd0 + 2 + (size_t)i * 12;
        if (off + 12 > len) break;
        uint16_t tag = le ? (uint16_t)(p[off] | ((uint16_t)p[off + 1] << 8))
                          : (uint16_t)(((uint16_t)p[off] << 8) | p[off + 1]);
        if (tag == 259) { /* Compression */
            uint16_t comp = le ? (uint16_t)(p[off + 8] | ((uint16_t)p[off + 9] << 8))
                               : (uint16_t)(((uint16_t)p[off + 8] << 8) | p[off + 9]);
            return (comp == 50001 || comp == 34927);
        }
    }
    return NO;
}

/* ==================== WebP (libwebp 1.6.0) ==================== */

size_t _iio_webp_count(const uint8_t *data, size_t len) {
    if (!_iio_is_webp(data, len)) return 0;
    WebPData wp = { data, len };
    WebPDemuxer *demux = WebPDemux(&wp);
    if (!demux) return 0;
    uint32_t n = WebPDemuxGetI(demux, WEBP_FF_FRAME_COUNT);
    WebPDemuxDelete(demux);
    return (n > 0) ? (size_t)n : 1;
}

CFDataRef _iio_webp_copy_xmp(const uint8_t *data, size_t len) {
    if (!_iio_is_webp(data, len)) return NULL;
    WebPData wp = { data, len };
    WebPDemuxer *demux = WebPDemux(&wp);
    if (!demux) return NULL;
    WebPChunkIterator chunk;
    CFDataRef out = NULL;
    if (WebPDemuxGetChunk(demux, "XMP ", 1, &chunk)) {
        if (chunk.chunk.bytes && chunk.chunk.size > 0) {
            out = CFDataCreate(NULL, chunk.chunk.bytes, (CFIndex)chunk.chunk.size);
        }
        WebPDemuxReleaseChunkIterator(&chunk);
    }
    WebPDemuxDelete(demux);
    return out;
}

CFDictionaryRef _iio_webp_copy_properties(const uint8_t *data, size_t len, size_t index, BOOL fileLevel) {
    if (!_iio_is_webp(data, len)) return NULL;
    WebPData wp = { data, len };
    WebPDemuxer *demux = WebPDemux(&wp);
    if (!demux) return NULL;

    uint32_t w = WebPDemuxGetI(demux, WEBP_FF_CANVAS_WIDTH);
    uint32_t h = WebPDemuxGetI(demux, WEBP_FF_CANVAS_HEIGHT);
    uint32_t flags = WebPDemuxGetI(demux, WEBP_FF_FORMAT_FLAGS);
    uint32_t loopCount = WebPDemuxGetI(demux, WEBP_FF_LOOP_COUNT);
    uint32_t frameCount = WebPDemuxGetI(demux, WEBP_FF_FRAME_COUNT);

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(
        NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!fileLevel) {
        dict_set_int(d, CFSTR("PixelWidth"), (int)w);
        dict_set_int(d, CFSTR("PixelHeight"), (int)h);
        dict_set_int(d, CFSTR("Depth"), 8);
        CFDictionarySetValue(d, CFSTR("ColorModel"), CFSTR("RGB"));
        if (flags & ALPHA_FLAG) CFDictionarySetValue(d, CFSTR("HasAlpha"), kCFBooleanTrue);
    }

    CFMutableDictionaryRef webpDict = CFDictionaryCreateMutable(
        NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    dict_set_int(webpDict, CFSTR("LoopCount"), (int)loopCount);
    dict_set_int(webpDict, CFSTR("CanvasPixelWidth"), (int)w);
    dict_set_int(webpDict, CFSTR("CanvasPixelHeight"), (int)h);

    if (!fileLevel && frameCount > 0) {
        WebPIterator iter;
        if (WebPDemuxGetFrame(demux, (int)(index + 1), &iter)) {
            double delaySec = (double)iter.duration / 1000.0;
            dict_set_double(webpDict, CFSTR("UnclampedDelayTime"), delaySec);
            dict_set_double(webpDict, CFSTR("DelayTime"), delaySec < 0.011 ? 0.1 : delaySec);
            WebPDemuxReleaseIterator(&iter);
        }
    }
    CFDictionarySetValue(d, CFSTR("{WebP}"), webpDict);
    CFRelease(webpDict);

    /* Extract embedded EXIF chunk */
    if (!fileLevel) {
        WebPChunkIterator exifChunk;
        if (WebPDemuxGetChunk(demux, "EXIF", 1, &exifChunk)) {
            const uint8_t *eb = exifChunk.chunk.bytes;
            size_t elen = exifChunk.chunk.size;
            if (eb && elen >= 6 && memcmp(eb, "Exif\0\0", 6) == 0) { eb += 6; elen -= 6; }
            if (eb && elen >= 8) _iio_merge_exif_into_properties(eb, elen, d);
            WebPDemuxReleaseChunkIterator(&exifChunk);
        }
    }

    WebPDemuxDelete(demux);
    return d;
}

CGImageRef _iio_webp_create_image(const uint8_t *data, size_t len, size_t index) {
    if (!_iio_is_webp(data, len)) return NULL;
    WebPData wp = { data, len };

    /* Check embedded ICC profile via demuxer */
    CGColorSpaceRef cs = NULL;
    WebPDemuxer *demux = WebPDemux(&wp);
    if (demux) {
        WebPChunkIterator iccChunk;
        if (WebPDemuxGetChunk(demux, "ICCP", 1, &iccChunk)) {
            if (iccChunk.chunk.bytes && iccChunk.chunk.size > 0) {
                cs = make_space_from_icc_or_cicp(iccChunk.chunk.bytes, iccChunk.chunk.size, 0, 0, NO);
            }
            WebPDemuxReleaseChunkIterator(&iccChunk);
        }
        WebPDemuxDelete(demux);
    }
    if (!cs) cs = make_srgb_space();

    WebPAnimDecoderOptions decOpts;
    WebPAnimDecoderOptionsInit(&decOpts);
    decOpts.color_mode = MODE_rgbA; /* premultiplied RGBA */
    decOpts.use_threads = 0;

    WebPAnimDecoder *dec = WebPAnimDecoderNew(&wp, &decOpts);
    if (!dec) { CGColorSpaceRelease(cs); return NULL; }

    WebPAnimInfo info;
    if (!WebPAnimDecoderGetInfo(dec, &info) || index >= info.frame_count) {
        WebPAnimDecoderDelete(dec);
        CGColorSpaceRelease(cs);
        return NULL;
    }

    uint8_t *frameBuf = NULL;
    int timestamp = 0;
    BOOL ok = NO;
    for (size_t i = 0; i <= index; i++) {
        if (!WebPAnimDecoderHasMoreFrames(dec)) break;
        if (!WebPAnimDecoderGetNext(dec, &frameBuf, &timestamp)) break;
        if (i == index) ok = YES;
    }

    CGImageRef img = NULL;
    if (ok && frameBuf && info.canvas_width > 0 && info.canvas_height > 0) {
        size_t stride = (size_t)info.canvas_width * 4;
        size_t total = stride * (size_t)info.canvas_height;
        uint8_t *copy = (uint8_t *)malloc(total);
        if (copy) {
            memcpy(copy, frameBuf, total);
            CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, copy, total, free_data_release);
            if (prov) {
                img = CGImageCreate(info.canvas_width, info.canvas_height, 8, 32, stride, cs,
                                    kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                    prov, NULL, false, kCGRenderingIntentDefault);
                CGDataProviderRelease(prov);
            } else {
                free(copy);
            }
        }
    }

    WebPAnimDecoderDelete(dec);
    CGColorSpaceRelease(cs);
    return img;
}

CFDataRef _iio_webp_encode_frames(CGImageRef const *images, const double *delaysSec, size_t count,
                                  float quality, BOOL lossless, int loopCount,
                                  CFDataRef iccData, CFDataRef exifData, CFDataRef xmpData) {
    if (!images || count == 0) return NULL;
    size_t canvasW = CGImageGetWidth(images[0]);
    size_t canvasH = CGImageGetHeight(images[0]);
    if (canvasW == 0 || canvasH == 0) return NULL;

    WebPAnimEncoderOptions encOpts;
    WebPAnimEncoderOptionsInit(&encOpts);
    encOpts.anim_params.loop_count = loopCount;
    encOpts.minimize_size = 0;

    WebPAnimEncoder *enc = WebPAnimEncoderNew((int)canvasW, (int)canvasH, &encOpts);
    if (!enc) return NULL;

    WebPConfig cfg;
    WebPConfigInit(&cfg);
    if (lossless) {
        cfg.lossless = 1;
        cfg.quality = 75.0f;
    } else {
        cfg.lossless = 0;
        cfg.quality = (quality >= 0.0f && quality <= 1.0f) ? (quality * 100.0f) : 80.0f;
    }
    cfg.method = 4;

    int tsMs = 0;
    BOOL ok = YES;
    for (size_t i = 0; i < count; i++) {
        size_t w = 0, h = 0;
        uint8_t *rgba = copy_cgimage_rgba8(images[i], &w, &h);
        if (!rgba || w != canvasW || h != canvasH) {
            free(rgba);
            ok = NO;
            break;
        }
        WebPPicture pic;
        if (!WebPPictureInit(&pic)) { free(rgba); ok = NO; break; }
        pic.width = (int)w;
        pic.height = (int)h;
        pic.use_argb = 1;
        if (!WebPPictureImportRGBA(&pic, rgba, (int)(w * 4))) {
            WebPPictureFree(&pic);
            free(rgba);
            ok = NO;
            break;
        }
        free(rgba);
        if (!WebPAnimEncoderAdd(enc, &pic, tsMs, &cfg)) {
            WebPPictureFree(&pic);
            ok = NO;
            break;
        }
        WebPPictureFree(&pic);
        double dsec = (delaysSec && delaysSec[i] > 0.0) ? delaysSec[i] : 0.1;
        int dms = (int)lround(dsec * 1000.0);
        if (dms < 10) dms = 100;
        tsMs += dms;
    }

    WebPData webpOut;
    WebPDataInit(&webpOut);
    if (ok) {
        if (!WebPAnimEncoderAdd(enc, NULL, tsMs, NULL) ||
            !WebPAnimEncoderAssemble(enc, &webpOut)) {
            ok = NO;
        }
    }
    WebPAnimEncoderDelete(enc);
    if (!ok || !webpOut.bytes || webpOut.size == 0) {
        WebPDataClear(&webpOut);
        return NULL;
    }

    /* Attach optional ICCP / EXIF / XMP chunks via WebPMux */
    if ((iccData && CFDataGetLength(iccData) > 0) ||
        (exifData && CFDataGetLength(exifData) > 0) ||
        (xmpData && CFDataGetLength(xmpData) > 0)) {
        WebPMux *mux = WebPMuxCreate(&webpOut, 1);
        if (mux) {
            if (iccData && CFDataGetLength(iccData) > 0) {
                WebPData c = { CFDataGetBytePtr(iccData), (size_t)CFDataGetLength(iccData) };
                WebPMuxSetChunk(mux, "ICCP", &c, 1);
            }
            if (exifData && CFDataGetLength(exifData) > 0) {
                WebPData c = { CFDataGetBytePtr(exifData), (size_t)CFDataGetLength(exifData) };
                WebPMuxSetChunk(mux, "EXIF", &c, 1);
            }
            if (xmpData && CFDataGetLength(xmpData) > 0) {
                WebPData c = { CFDataGetBytePtr(xmpData), (size_t)CFDataGetLength(xmpData) };
                WebPMuxSetChunk(mux, "XMP ", &c, 1);
            }
            WebPData muxed;
            WebPDataInit(&muxed);
            if (WebPMuxAssemble(mux, &muxed) == WEBP_MUX_OK && muxed.bytes && muxed.size > 0) {
                WebPDataClear(&webpOut);
                webpOut = muxed;
            } else {
                WebPDataClear(&muxed);
            }
            WebPMuxDelete(mux);
        }
    }

    CFDataRef res = CFDataCreate(NULL, webpOut.bytes, (CFIndex)webpOut.size);
    WebPDataClear(&webpOut);
    return res;
}

/* ==================== AVIF (libavif 1.4.2 -> dav1d) ==================== */

size_t _iio_avif_count(const uint8_t *data, size_t len) {
    if (!_iio_is_avif(data, len)) return 0;
    avifDecoder *dec = avifDecoderCreate();
    if (!dec) return 0;
    dec->codecChoice = AVIF_CODEC_CHOICE_DAV1D;
    dec->strictFlags = AVIF_STRICT_DISABLED;
    size_t count = 0;
    if (avifDecoderSetIOMemory(dec, data, len) == AVIF_RESULT_OK &&
        avifDecoderParse(dec) == AVIF_RESULT_OK) {
        count = (dec->imageCount > 0) ? (size_t)dec->imageCount : 1;
    }
    avifDecoderDestroy(dec);
    return count;
}

CFDataRef _iio_avif_copy_xmp(const uint8_t *data, size_t len) {
    if (!_iio_is_avif(data, len)) return NULL;
    avifDecoder *dec = avifDecoderCreate();
    if (!dec) return NULL;
    dec->codecChoice = AVIF_CODEC_CHOICE_DAV1D;
    dec->strictFlags = AVIF_STRICT_DISABLED;
    CFDataRef out = NULL;
    if (avifDecoderSetIOMemory(dec, data, len) == AVIF_RESULT_OK &&
        avifDecoderParse(dec) == AVIF_RESULT_OK) {
        if (dec->image && dec->image->xmp.data && dec->image->xmp.size > 0) {
            out = CFDataCreate(NULL, dec->image->xmp.data, (CFIndex)dec->image->xmp.size);
        }
    }
    avifDecoderDestroy(dec);
    return out;
}

CFDictionaryRef _iio_avif_copy_properties(const uint8_t *data, size_t len, size_t index, BOOL fileLevel) {
    if (!_iio_is_avif(data, len)) return NULL;
    avifDecoder *dec = avifDecoderCreate();
    if (!dec) return NULL;
    dec->codecChoice = AVIF_CODEC_CHOICE_DAV1D;
    dec->strictFlags = AVIF_STRICT_DISABLED;
    if (avifDecoderSetIOMemory(dec, data, len) != AVIF_RESULT_OK ||
        avifDecoderParse(dec) != AVIF_RESULT_OK) {
        avifDecoderDestroy(dec);
        return NULL;
    }

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(
        NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!fileLevel && dec->image) {
        dict_set_int(d, CFSTR("PixelWidth"), (int)dec->image->width);
        dict_set_int(d, CFSTR("PixelHeight"), (int)dec->image->height);
        dict_set_int(d, CFSTR("Depth"), (int)dec->image->depth);
        CFDictionarySetValue(d, CFSTR("ColorModel"), CFSTR("RGB"));
        if (dec->alphaPresent) CFDictionarySetValue(d, CFSTR("HasAlpha"), kCFBooleanTrue);
        if (dec->image->exif.data && dec->image->exif.size >= 8) {
            const uint8_t *eb = dec->image->exif.data;
            size_t elen = dec->image->exif.size;
            if (elen >= 6 && memcmp(eb, "Exif\0\0", 6) == 0) { eb += 6; elen -= 6; }
            _iio_merge_exif_into_properties(eb, elen, d);
        }
    }

    if (dec->imageCount > 1) {
        CFMutableDictionaryRef animDict = CFDictionaryCreateMutable(
            NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        dict_set_int(animDict, CFSTR("LoopCount"), (int)dec->repetitionCount);
        avifImageTiming timing;
        if (!fileLevel && avifDecoderNthImageTiming(dec, (uint32_t)index, &timing) == AVIF_RESULT_OK) {
            double dur = timing.duration;
            dict_set_double(animDict, CFSTR("UnclampedDelayTime"), dur);
            dict_set_double(animDict, CFSTR("DelayTime"), dur < 0.011 ? 0.1 : dur);
        }
        CFDictionarySetValue(d, CFSTR("{HEICS}"), animDict);
        CFDictionarySetValue(d, CFSTR("{AVIF}"), animDict);
        CFRelease(animDict);
    }

    avifDecoderDestroy(dec);
    return d;
}

CGImageRef _iio_avif_create_image(const uint8_t *data, size_t len, size_t index) {
    if (!_iio_is_avif(data, len)) return NULL;
    avifDecoder *dec = avifDecoderCreate();
    if (!dec) return NULL;
    dec->codecChoice = AVIF_CODEC_CHOICE_DAV1D;
    dec->strictFlags = AVIF_STRICT_DISABLED;

    if (avifDecoderSetIOMemory(dec, data, len) != AVIF_RESULT_OK ||
        avifDecoderParse(dec) != AVIF_RESULT_OK) {
        avifDecoderDestroy(dec);
        return NULL;
    }
    if ((int)index >= dec->imageCount) {
        avifDecoderDestroy(dec);
        return NULL;
    }
    if (avifDecoderNthImage(dec, (uint32_t)index) != AVIF_RESULT_OK || !dec->image) {
        avifDecoderDestroy(dec);
        return NULL;
    }

    avifImage *im = dec->image;
    BOOL isHDR = (im->depth > 8);
    avifRGBImage rgb;
    avifRGBImageSetDefaults(&rgb, im);
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.depth = isHDR ? 16 : 8;
    rgb.alphaPremultiplied = AVIF_TRUE;

    size_t bpc = isHDR ? 16 : 8;
    size_t bpp = bpc * 4;
    size_t stride = (size_t)im->width * (bpp / 8);
    size_t total = stride * (size_t)im->height;
    uint8_t *pixels = (uint8_t *)malloc(total);
    if (!pixels) {
        avifDecoderDestroy(dec);
        return NULL;
    }
    rgb.pixels = pixels;
    rgb.rowBytes = (uint32_t)stride;

    if (avifImageYUVToRGB(im, &rgb) != AVIF_RESULT_OK) {
        free(pixels);
        avifDecoderDestroy(dec);
        return NULL;
    }

    CGColorSpaceRef cs = make_space_from_icc_or_cicp(
        im->icc.data, im->icc.size,
        (uint16_t)im->colorPrimaries, (uint16_t)im->transferCharacteristics,
        isHDR);

    CGBitmapInfo bmi = isHDR
        ? (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder16Host)
        : (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);

    CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, pixels, total, free_data_release);
    CGImageRef out = NULL;
    if (prov) {
        out = CGImageCreate(im->width, im->height, bpc, bpp, stride, cs, bmi,
                            prov, NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(prov);
    } else {
        free(pixels);
    }
    CGColorSpaceRelease(cs);
    avifDecoderDestroy(dec);
    return out;
}

/* ==================== OpenEXR (TinyEXR 1.0.13) ==================== */

size_t _iio_exr_count(const uint8_t *data, size_t len) {
    if (!_iio_is_exr(data, len)) return 0;
    EXRVersion ver;
    if (ParseEXRVersionFromMemory(&ver, data, len) != TINYEXR_SUCCESS) return 0;
    return 1;
}

CFDictionaryRef _iio_exr_copy_properties(const uint8_t *data, size_t len, size_t index, BOOL fileLevel) {
    (void)index;
    if (!_iio_is_exr(data, len)) return NULL;
    EXRVersion ver;
    if (ParseEXRVersionFromMemory(&ver, data, len) != TINYEXR_SUCCESS) return NULL;
    EXRHeader hdr;
    InitEXRHeader(&hdr);
    const char *err = NULL;
    if (ParseEXRHeaderFromMemory(&hdr, &ver, data, len, &err) != TINYEXR_SUCCESS) {
        if (err) FreeEXRErrorMessage(err);
        return NULL;
    }
    int w = hdr.data_window.max_x - hdr.data_window.min_x + 1;
    int h = hdr.data_window.max_y - hdr.data_window.min_y + 1;
    FreeEXRHeader(&hdr);

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(
        NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!fileLevel) {
        dict_set_int(d, CFSTR("PixelWidth"), w);
        dict_set_int(d, CFSTR("PixelHeight"), h);
        dict_set_int(d, CFSTR("Depth"), 32);
        CFDictionarySetValue(d, CFSTR("IsFloat"), kCFBooleanTrue);
        CFDictionarySetValue(d, CFSTR("HasAlpha"), kCFBooleanTrue);
        CFDictionarySetValue(d, CFSTR("ColorModel"), CFSTR("RGB"));
    }
    return d;
}

CGImageRef _iio_exr_create_image(const uint8_t *data, size_t len, size_t index) {
    (void)index;
    if (!_iio_is_exr(data, len)) return NULL;
    float *rgba = NULL;
    int w = 0, h = 0;
    const char *err = NULL;
    if (LoadEXRFromMemory(&rgba, &w, &h, data, len, &err) != TINYEXR_SUCCESS || !rgba || w <= 0 || h <= 0) {
        if (err) FreeEXRErrorMessage(err);
        free(rgba);
        return NULL;
    }
    size_t stride = (size_t)w * 4 * sizeof(float);
    size_t total = stride * (size_t)h;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceExtendedLinearSRGB);
    if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceLinearSRGB);
    if (!cs) cs = make_srgb_space();

    CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, rgba, total, free_data_release);
    CGImageRef img = NULL;
    if (prov) {
        img = CGImageCreate((size_t)w, (size_t)h, 32, 128, stride, cs,
                            kCGBitmapFloatComponents | kCGBitmapByteOrder32Host | kCGImageAlphaLast,
                            prov, NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(prov);
    } else {
        free(rgba);
    }
    CGColorSpaceRelease(cs);
    return img;
}

CFDataRef _iio_exr_encode_image(CGImageRef image) {
    if (!image) return NULL;
    size_t w = CGImageGetWidth(image);
    size_t h = CGImageGetHeight(image);
    if (w == 0 || h == 0) return NULL;

    size_t npix = w * h;
    float *chR = (float *)malloc(npix * sizeof(float));
    float *chG = (float *)malloc(npix * sizeof(float));
    float *chB = (float *)malloc(npix * sizeof(float));
    float *chA = (float *)malloc(npix * sizeof(float));
    if (!chR || !chG || !chB || !chA) {
        free(chR); free(chG); free(chB); free(chA);
        return NULL;
    }

    /* Fast path: source is already 32-bit float RGBA */
    BOOL extracted = NO;
    CGBitmapInfo bmi = CGImageGetBitmapInfo(image);
    if (CGImageGetBitsPerComponent(image) == 32 &&
        CGImageGetBitsPerPixel(image) == 128 &&
        (bmi & kCGBitmapFloatComponents)) {
        CGDataProviderRef prov = CGImageGetDataProvider(image);
        CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
        if (raw) {
            size_t bpr = CGImageGetBytesPerRow(image);
            const uint8_t *base = CFDataGetBytePtr(raw);
            size_t rlen = (size_t)CFDataGetLength(raw);
            if (bpr >= w * 16 && rlen >= bpr * h) {
                for (size_t y = 0; y < h; y++) {
                    const float *row = (const float *)(base + y * bpr);
                    for (size_t x = 0; x < w; x++) {
                        size_t idx = y * w + x;
                        chR[idx] = row[x * 4 + 0];
                        chG[idx] = row[x * 4 + 1];
                        chB[idx] = row[x * 4 + 2];
                        chA[idx] = row[x * 4 + 3];
                    }
                }
                extracted = YES;
            }
            CFRelease(raw);
        }
    }

    if (!extracted) {
        size_t rw = 0, rh = 0;
        uint8_t *rgba8 = copy_cgimage_rgba8(image, &rw, &rh);
        if (!rgba8) {
            free(chR); free(chG); free(chB); free(chA);
            return NULL;
        }
        for (size_t i = 0; i < npix; i++) {
            chR[i] = (float)rgba8[i * 4 + 0] / 255.0f;
            chG[i] = (float)rgba8[i * 4 + 1] / 255.0f;
            chB[i] = (float)rgba8[i * 4 + 2] / 255.0f;
            chA[i] = (float)rgba8[i * 4 + 3] / 255.0f;
        }
        free(rgba8);
    }

    EXRHeader hdr;
    InitEXRHeader(&hdr);
    EXRImage exrImg;
    InitEXRImage(&exrImg);

    exrImg.num_channels = 4;
    float *imagePtrs[4] = { chA, chB, chG, chR }; /* EXR alphabetical order: A, B, G, R */
    exrImg.images = (unsigned char **)imagePtrs;
    exrImg.width = (int)w;
    exrImg.height = (int)h;

    hdr.num_channels = 4;
    hdr.channels = (EXRChannelInfo *)malloc(sizeof(EXRChannelInfo) * 4);
    strncpy(hdr.channels[0].name, "A", 255); hdr.channels[0].name[255] = '\0';
    strncpy(hdr.channels[1].name, "B", 255); hdr.channels[1].name[255] = '\0';
    strncpy(hdr.channels[2].name, "G", 255); hdr.channels[2].name[255] = '\0';
    strncpy(hdr.channels[3].name, "R", 255); hdr.channels[3].name[255] = '\0';

    hdr.pixel_types = (int *)malloc(sizeof(int) * 4);
    hdr.requested_pixel_types = (int *)malloc(sizeof(int) * 4);
    for (int i = 0; i < 4; i++) {
        hdr.pixel_types[i] = TINYEXR_PIXELTYPE_FLOAT;
        hdr.requested_pixel_types[i] = TINYEXR_PIXELTYPE_FLOAT;
    }
    hdr.compression_type = TINYEXR_COMPRESSIONTYPE_ZIP;

    unsigned char *mem = NULL;
    const char *err = NULL;
    size_t memSize = SaveEXRImageToMemory(&exrImg, &hdr, &mem, &err);
    CFDataRef out = NULL;
    if (memSize > 0 && mem) {
        out = CFDataCreate(NULL, mem, (CFIndex)memSize);
    }
    free(mem);
    if (err) FreeEXRErrorMessage(err);
    free(hdr.channels);
    free(hdr.pixel_types);
    free(hdr.requested_pixel_types);
    free(chR); free(chG); free(chB); free(chA);
    return out;
}

/* ==================== libtiff (with WebP compression) ==================== */

typedef struct {
    const uint8_t *ro;
    uint8_t *rw;
    size_t len;
    size_t cap;
    size_t pos;
    BOOL writable;
} iio_tiff_mem_t;

static tsize_t tiff_mem_read(thandle_t h, tdata_t buf, tsize_t size) {
    iio_tiff_mem_t *m = (iio_tiff_mem_t *)h;
    if (m->pos >= m->len) return 0;
    size_t avail = m->len - m->pos;
    size_t n = ((size_t)size < avail) ? (size_t)size : avail;
    memcpy(buf, (m->writable ? m->rw : m->ro) + m->pos, n);
    m->pos += n;
    return (tsize_t)n;
}

static tsize_t tiff_mem_write(thandle_t h, tdata_t buf, tsize_t size) {
    iio_tiff_mem_t *m = (iio_tiff_mem_t *)h;
    if (!m->writable) return -1;
    size_t need = m->pos + (size_t)size;
    if (need > m->cap) {
        size_t ncap = m->cap ? m->cap * 2 : 4096;
        while (ncap < need) ncap *= 2;
        uint8_t *nb = (uint8_t *)realloc(m->rw, ncap);
        if (!nb) return -1;
        m->rw = nb;
        m->cap = ncap;
    }
    memcpy(m->rw + m->pos, buf, (size_t)size);
    m->pos += (size_t)size;
    if (m->pos > m->len) m->len = m->pos;
    return size;
}

static toff_t tiff_mem_seek(thandle_t h, toff_t off, int whence) {
    iio_tiff_mem_t *m = (iio_tiff_mem_t *)h;
    int64_t np = 0;
    if (whence == SEEK_SET) np = (int64_t)off;
    else if (whence == SEEK_CUR) np = (int64_t)m->pos + (int64_t)off;
    else if (whence == SEEK_END) np = (int64_t)m->len + (int64_t)off;
    else return (toff_t)-1;
    if (np < 0) return (toff_t)-1;
    m->pos = (size_t)np;
    return (toff_t)m->pos;
}

static int tiff_mem_close(thandle_t h) { (void)h; return 0; }
static toff_t tiff_mem_size(thandle_t h) { return (toff_t)((iio_tiff_mem_t *)h)->len; }
static int tiff_mem_map(thandle_t h, tdata_t *base, toff_t *size) { (void)h; (void)base; (void)size; return 0; }
static void tiff_mem_unmap(thandle_t h, tdata_t base, toff_t size) { (void)h; (void)base; (void)size; }

static void tiff_silent_handler(const char *mod, const char *fmt, va_list ap) {
    (void)mod; (void)fmt; (void)ap;
}

size_t _iio_tiff_count(const uint8_t *data, size_t len) {
    if (!data || len < 8) return 0;
    TIFFSetErrorHandler(tiff_silent_handler);
    TIFFSetWarningHandler(tiff_silent_handler);
    iio_tiff_mem_t m = { data, NULL, len, len, 0, NO };
    TIFF *tif = TIFFClientOpen("mem.tiff", "r", &m, tiff_mem_read, tiff_mem_write,
                               tiff_mem_seek, tiff_mem_close, tiff_mem_size, tiff_mem_map, tiff_mem_unmap);
    if (!tif) return 0;
    size_t n = 0;
    do { n++; } while (TIFFReadDirectory(tif));
    TIFFClose(tif);
    return n;
}

CFDictionaryRef _iio_tiff_copy_properties(const uint8_t *data, size_t len, size_t index, BOOL fileLevel) {
    if (!data || len < 8) return NULL;
    TIFFSetErrorHandler(tiff_silent_handler);
    TIFFSetWarningHandler(tiff_silent_handler);
    iio_tiff_mem_t m = { data, NULL, len, len, 0, NO };
    TIFF *tif = TIFFClientOpen("mem.tiff", "r", &m, tiff_mem_read, tiff_mem_write,
                               tiff_mem_seek, tiff_mem_close, tiff_mem_size, tiff_mem_map, tiff_mem_unmap);
    if (!tif) return NULL;
    if (index > 0 && !TIFFSetDirectory(tif, (tdir_t)index)) {
        TIFFClose(tif);
        return NULL;
    }
    uint32_t w = 0, h = 0;
    uint16_t bps = 8, comp = 1, spp = 3;
    TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &w);
    TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &h);
    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bps);
    TIFFGetFieldDefaulted(tif, TIFFTAG_COMPRESSION, &comp);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLESPERPIXEL, &spp);
    TIFFClose(tif);

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(
        NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!fileLevel) {
        dict_set_int(d, CFSTR("PixelWidth"), (int)w);
        dict_set_int(d, CFSTR("PixelHeight"), (int)h);
        dict_set_int(d, CFSTR("Depth"), (int)bps);
        CFDictionarySetValue(d, CFSTR("ColorModel"), CFSTR("RGB"));
        if (spp >= 4) CFDictionarySetValue(d, CFSTR("HasAlpha"), kCFBooleanTrue);
        CFMutableDictionaryRef td = CFDictionaryCreateMutable(
            NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        dict_set_int(td, CFSTR("Compression"), (int)comp);
        CFDictionarySetValue(d, CFSTR("{TIFF}"), td);
        CFRelease(td);
        _iio_merge_exif_into_properties(data, len, d);
    }
    return d;
}

CGImageRef _iio_tiff_create_image(const uint8_t *data, size_t len, size_t index) {
    if (!data || len < 8) return NULL;
    TIFFSetErrorHandler(tiff_silent_handler);
    TIFFSetWarningHandler(tiff_silent_handler);
    iio_tiff_mem_t m = { data, NULL, len, len, 0, NO };
    TIFF *tif = TIFFClientOpen("mem.tiff", "r", &m, tiff_mem_read, tiff_mem_write,
                               tiff_mem_seek, tiff_mem_close, tiff_mem_size, tiff_mem_map, tiff_mem_unmap);
    if (!tif) return NULL;
    if (index > 0 && !TIFFSetDirectory(tif, (tdir_t)index)) {
        TIFFClose(tif);
        return NULL;
    }
    uint32_t w = 0, h = 0;
    TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &w);
    TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &h);
    if (w == 0 || h == 0) { TIFFClose(tif); return NULL; }

    uint32_t iccLen = 0;
    void *iccPtr = NULL;
    CGColorSpaceRef cs = NULL;
    if (TIFFGetField(tif, TIFFTAG_ICCPROFILE, &iccLen, &iccPtr) && iccPtr && iccLen > 0) {
        cs = make_space_from_icc_or_cicp((const uint8_t *)iccPtr, iccLen, 0, 0, NO);
    }
    if (!cs) cs = make_srgb_space();

    size_t npix = (size_t)w * (size_t)h;
    uint32_t *raster = (uint32_t *)malloc(npix * sizeof(uint32_t));
    if (!raster) { CGColorSpaceRelease(cs); TIFFClose(tif); return NULL; }

    BOOL ok = TIFFReadRGBAImageOriented(tif, w, h, raster, ORIENTATION_TOPLEFT, 0) != 0;
    TIFFClose(tif);
    if (!ok) {
        free(raster);
        CGColorSpaceRelease(cs);
        return NULL;
    }

    /* Convert packed ABGR (TIFFGetR/G/B/A) -> premultiplied RGBA bytes */
    uint8_t *rgba = (uint8_t *)malloc(npix * 4);
    if (!rgba) { free(raster); CGColorSpaceRelease(cs); return NULL; }
    for (size_t i = 0; i < npix; i++) {
        uint32_t px = raster[i];
        uint8_t r = (uint8_t)TIFFGetR(px);
        uint8_t g = (uint8_t)TIFFGetG(px);
        uint8_t b = (uint8_t)TIFFGetB(px);
        uint8_t a = (uint8_t)TIFFGetA(px);
        if (a < 255) {
            r = (uint8_t)((r * a + 127) / 255);
            g = (uint8_t)((g * a + 127) / 255);
            b = (uint8_t)((b * a + 127) / 255);
        }
        rgba[i * 4 + 0] = r;
        rgba[i * 4 + 1] = g;
        rgba[i * 4 + 2] = b;
        rgba[i * 4 + 3] = a;
    }
    free(raster);

    CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, rgba, npix * 4, free_data_release);
    CGImageRef img = NULL;
    if (prov) {
        img = CGImageCreate(w, h, 8, 32, (size_t)w * 4, cs,
                            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                            prov, NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(prov);
    } else {
        free(rgba);
    }
    CGColorSpaceRelease(cs);
    return img;
}

CFDataRef _iio_tiff_encode_webp(CGImageRef image, float quality, CFDataRef iccData) {
    if (!image) return NULL;
    size_t w = 0, h = 0;
    uint8_t *rgba = copy_cgimage_rgba8(image, &w, &h);
    if (!rgba) return NULL;

    TIFFSetErrorHandler(tiff_silent_handler);
    TIFFSetWarningHandler(tiff_silent_handler);
    iio_tiff_mem_t m = { NULL, NULL, 0, 0, 0, YES };
    TIFF *tif = TIFFClientOpen("out.tiff", "w", &m, tiff_mem_read, tiff_mem_write,
                               tiff_mem_seek, tiff_mem_close, tiff_mem_size, tiff_mem_map, tiff_mem_unmap);
    if (!tif) { free(rgba); return NULL; }

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, (uint32_t)w);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, (uint32_t)h);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 4);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 8);
    TIFFSetField(tif, TIFFTAG_ORIENTATION, ORIENTATION_TOPLEFT);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    uint16_t extra = EXTRASAMPLE_UNASSALPHA;
    TIFFSetField(tif, TIFFTAG_EXTRASAMPLES, 1, &extra);
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_WEBP);
    int level = (quality >= 0.0f && quality <= 1.0f) ? (int)lroundf(quality * 100.0f) : 85;
    if (level < 1) level = 1;
    if (level > 100) level = 100;
    TIFFSetField(tif, TIFFTAG_WEBP_LEVEL, level);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, (uint32_t)h);
    if (iccData && CFDataGetLength(iccData) > 0) {
        TIFFSetField(tif, TIFFTAG_ICCPROFILE, (uint32_t)CFDataGetLength(iccData),
                     CFDataGetBytePtr(iccData));
    }

    BOOL ok = YES;
    for (size_t y = 0; y < h; y++) {
        if (TIFFWriteScanline(tif, rgba + y * w * 4, (uint32_t)y, 0) < 0) {
            ok = NO;
            break;
        }
    }
    TIFFClose(tif);
    free(rgba);

    CFDataRef out = NULL;
    if (ok && m.rw && m.len > 0) {
        out = CFDataCreate(NULL, m.rw, (CFIndex)m.len);
    }
    free(m.rw);
    return out;
}

/* ==================== Fast libjpeg-turbo IDCT Subsampled Decode ==================== */

typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf env;
} iio_jpeg_err_t;

static void iio_jpeg_error_exit(j_common_ptr cinfo) {
    iio_jpeg_err_t *err = (iio_jpeg_err_t *)cinfo->err;
    longjmp(err->env, 1);
}

CGImageRef _iio_jpeg_decode_idct_scaled(const uint8_t *data, size_t len, int maxpx,
                                        size_t *outOrigW, size_t *outOrigH) {
    if (!data || len < 4 || data[0] != 0xFF || data[1] != 0xD8 || maxpx <= 0) return NULL;

    struct jpeg_decompress_struct cinfo;
    iio_jpeg_err_t jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = iio_jpeg_error_exit;

    uint8_t *rgba = NULL;
    uint8_t *rowBuf = NULL;

    if (setjmp(jerr.env)) {
        free(rowBuf);
        free(rgba);
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, data, (unsigned long)len);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    size_t origW = (size_t)cinfo.image_width;
    size_t origH = (size_t)cinfo.image_height;
    if (outOrigW) *outOrigW = origW;
    if (outOrigH) *outOrigH = origH;

    size_t maxDim = (origW > origH) ? origW : origH;
    /* Pick largest IDCT divisor (1/8, 1/4, 1/2) whose output still covers maxpx */
    unsigned int denom = 1;
    if (maxDim / 8 >= (size_t)maxpx) denom = 8;
    else if (maxDim / 4 >= (size_t)maxpx) denom = 4;
    else if (maxDim / 2 >= (size_t)maxpx) denom = 2;

    if (denom == 1) {
        jpeg_destroy_decompress(&cinfo);
        return NULL; /* caller uses normal full-res path */
    }

    cinfo.scale_num = 1;
    cinfo.scale_denom = denom;
    cinfo.out_color_space = JCS_RGB;
    cinfo.dct_method = JDCT_IFAST;
    cinfo.do_fancy_upsampling = FALSE;

    jpeg_start_decompress(&cinfo);
    size_t sw = (size_t)cinfo.output_width;
    size_t sh = (size_t)cinfo.output_height;
    if (sw == 0 || sh == 0) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    size_t stride = sw * 4;
    rgba = (uint8_t *)malloc(stride * sh);
    rowBuf = (uint8_t *)malloc(sw * 3);
    if (!rgba || !rowBuf) {
        free(rowBuf);
        free(rgba);
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    while (cinfo.output_scanline < cinfo.output_height) {
        size_t y = (size_t)cinfo.output_scanline;
        JSAMPROW ptr = rowBuf;
        jpeg_read_scanlines(&cinfo, &ptr, 1);
        uint8_t *dst = rgba + y * stride;
        const uint8_t *src = rowBuf;
        for (size_t x = 0; x < sw; x++) {
            dst[x * 4 + 0] = 255;
            dst[x * 4 + 1] = src[x * 3 + 0];
            dst[x * 4 + 2] = src[x * 3 + 1];
            dst[x * 4 + 3] = src[x * 3 + 2];
        }
    }

    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    free(rowBuf);

    CGColorSpaceRef cs = make_srgb_space();
    CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, rgba, stride * sh, free_data_release);
    CGImageRef img = NULL;
    if (prov) {
        img = CGImageCreate(sw, sh, 8, 32, stride, cs,
                            kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Big,
                            prov, NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(prov);
    } else {
        free(rgba);
    }
    CGColorSpaceRelease(cs);
    return img;
}

CGImageRef _iio_jpeg_decode_idct_thumbnail(const uint8_t *data, size_t len, int maxpx,
                                           int orient) {
    if (!data || len < 4 || data[0] != 0xFF || data[1] != 0xD8 || maxpx <= 0) return NULL;

    struct jpeg_decompress_struct cinfo;
    iio_jpeg_err_t jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = iio_jpeg_error_exit;

    uint8_t *rgb = NULL;
    uint8_t *outBuf = NULL;

    if (setjmp(jerr.env)) {
        free(outBuf);
        free(rgb);
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, data, (unsigned long)len);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    size_t origW = (size_t)cinfo.image_width;
    size_t origH = (size_t)cinfo.image_height;
    size_t maxDim = (origW > origH) ? origW : origH;
    unsigned int denom = 1;
    if (maxDim / 8 >= (size_t)maxpx) denom = 8;
    else if (maxDim / 4 >= (size_t)maxpx) denom = 4;
    else if (maxDim / 2 >= (size_t)maxpx) denom = 2;
    if (denom == 1) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    cinfo.scale_num = 1;
    cinfo.scale_denom = denom;
    cinfo.out_color_space = JCS_RGB;
    cinfo.dct_method = JDCT_IFAST;
    cinfo.do_fancy_upsampling = FALSE;

    jpeg_start_decompress(&cinfo);
    size_t sw = (size_t)cinfo.output_width;
    size_t sh = (size_t)cinfo.output_height;
    if (sw == 0 || sh == 0) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    size_t rgbStride = sw * 3;
    rgb = (uint8_t *)malloc(rgbStride * sh);
    if (!rgb) {
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }

    while (cinfo.output_scanline < cinfo.output_height) {
        JSAMPROW ptr = rgb + (size_t)cinfo.output_scanline * rgbStride;
        jpeg_read_scanlines(&cinfo, &ptr, 1);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);

    if (orient < 1 || orient > 8) orient = 1;
    BOOL swap = (orient >= 5 && orient <= 8);
    size_t dw = swap ? sh : sw;
    size_t dh = swap ? sw : sh;
    double scale = (double)maxpx / (double)(dw > dh ? dw : dh);
    if (scale > 1.0) scale = 1.0;
    size_t tw = (size_t)llround((double)dw * scale);
    size_t th = (size_t)llround((double)dh * scale);
    if (tw == 0) tw = 1;
    if (th == 0) th = 1;

    size_t outStride = tw * 4;
    outBuf = (uint8_t *)malloc(outStride * th);
    if (!outBuf) {
        free(rgb);
        return NULL;
    }

    double stepX = (double)dw / (double)tw;
    double stepY = (double)dh / (double)th;
    double maxSx = (double)(sw - 1);
    double maxSy = (double)(sh - 1);

    for (size_t dy = 0; dy < th; dy++) {
        double fy = ((double)dy + 0.5) * stepY - 0.5;
        if (fy < 0.0) fy = 0.0;
        if (fy > (double)(dh - 1)) fy = (double)(dh - 1);
        uint8_t *dstRow = outBuf + dy * outStride;
        for (size_t dx = 0; dx < tw; dx++) {
            double fx = ((double)dx + 0.5) * stepX - 0.5;
            if (fx < 0.0) fx = 0.0;
            if (fx > (double)(dw - 1)) fx = (double)(dw - 1);

            double sx, sy;
            switch (orient) {
                case 2: sx = maxSx - fx; sy = fy; break;
                case 3: sx = maxSx - fx; sy = maxSy - fy; break;
                case 4: sx = fx;         sy = maxSy - fy; break;
                case 5: sx = fy;         sy = fx; break;
                case 6: sx = fy;         sy = maxSy - fx; break;
                case 7: sx = maxSx - fy; sy = maxSy - fx; break;
                case 8: sx = maxSx - fy; sy = fx; break;
                default: sx = fx;        sy = fy; break;
            }
            if (sx < 0.0) sx = 0.0; else if (sx > maxSx) sx = maxSx;
            if (sy < 0.0) sy = 0.0; else if (sy > maxSy) sy = maxSy;

            size_t x0 = (size_t)sx;
            size_t y0 = (size_t)sy;
            size_t x1 = (x0 + 1 < sw) ? (x0 + 1) : x0;
            size_t y1 = (y0 + 1 < sh) ? (y0 + 1) : y0;
            double wx = sx - (double)x0;
            double wy = sy - (double)y0;
            double w00 = (1.0 - wx) * (1.0 - wy);
            double w10 = wx * (1.0 - wy);
            double w01 = (1.0 - wx) * wy;
            double w11 = wx * wy;

            const uint8_t *p00 = rgb + y0 * rgbStride + x0 * 3;
            const uint8_t *p10 = rgb + y0 * rgbStride + x1 * 3;
            const uint8_t *p01 = rgb + y1 * rgbStride + x0 * 3;
            const uint8_t *p11 = rgb + y1 * rgbStride + x1 * 3;

            dstRow[dx * 4 + 0] = 255;
            dstRow[dx * 4 + 1] = (uint8_t)(p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 0.5);
            dstRow[dx * 4 + 2] = (uint8_t)(p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 0.5);
            dstRow[dx * 4 + 3] = (uint8_t)(p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 0.5);
        }
    }

    free(rgb);
    CGColorSpaceRef cs = make_srgb_space();
    CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, outBuf, outStride * th, free_data_release);
    CGImageRef img = NULL;
    if (prov) {
        img = CGImageCreate(tw, th, 8, 32, outStride, cs,
                            kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Big,
                            prov, NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(prov);
    } else {
        free(outBuf);
    }
    CGColorSpaceRelease(cs);
    return img;
}
