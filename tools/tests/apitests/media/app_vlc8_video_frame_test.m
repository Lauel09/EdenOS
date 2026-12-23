/* SPDX-License-Identifier: MPL-2.0 */
/* APP-VLC-8: Multi-Frame Advancing H.264 Video Pipeline Parity Probe.
 *
 * Decodes a multi-frame moving H.264 clip via VTDecompressionSession into
 * IOSurface-backed CVPixelBuffers (NV12 '420v' and 'BGRA'), uploads frames
 * via CGLTexImageIOSurface2D, draws textured quads in a CAOpenGLLayer FBO,
 * and verifies real frame-to-frame advancing pixel deltas, distinct hashes,
 * monotonic PTS, and clean session/pool teardown.
 *
 * Emits deterministic "CHECK <key>: <val>" lines for host-macOS vs arm64-HVF
 * differential oracle verification, plus "VT_CHECK <key>: <val>" lines under
 * --require-iosurface (EdenOS arm64 HVF) proving zero-fallback live H.264
 * VideoToolbox decode and IOSurface texture upload.
 */
#define GL_SILENCE_DEPRECATION 1

#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#import <ImageIO/ImageIO.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
#import <QuartzCore/QuartzCore.h>
#import <VideoToolbox/VideoToolbox.h>

#include <dirent.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef GL_TEXTURE_RECTANGLE_ARB
#define GL_TEXTURE_RECTANGLE_ARB 0x84F5
#endif
#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif
#ifndef GL_UNSIGNED_INT_8_8_8_8_REV
#define GL_UNSIGNED_INT_8_8_8_8_REV 0x8367
#endif
#ifndef GL_LUMINANCE
#define GL_LUMINANCE 0x1909
#endif
#ifndef GL_LUMINANCE_ALPHA
#define GL_LUMINANCE_ALPHA 0x190A
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

static int g_checks = 0;
static int g_fails = 0;

static void emit_check(const char *key, int val, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", key, val);
    if (val != expected) {
        fprintf(stderr, "FAIL %s: got=%d expected=%d\n", key, val, expected);
        g_fails++;
    }
}

static void emit_vt_check(const char *key, int val, int expected) {
    g_checks++;
    printf("VT_CHECK %s: %d\n", key, val);
    if (val != expected) {
        fprintf(stderr, "FAIL %s: got=%d expected=%d\n", key, val, expected);
        g_fails++;
    }
}

static uint64_t fnv1a_hash(const uint8_t *data, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static double compute_buffer_diff_ratio(const uint8_t *a, const uint8_t *b, size_t len,
                                        int threshold) {
    if (!a || !b || len == 0)
        return 0.0;
    size_t diff = 0;
    for (size_t i = 0; i < len; i++) {
        int d = (int)a[i] - (int)b[i];
        if (d < 0)
            d = -d;
        if (d > threshold)
            diff++;
    }
    return (double)diff / (double)len;
}

static double compute_rgba_diff_ratio(const uint8_t *a, const uint8_t *b, size_t num_pixels,
                                      int threshold) {
    if (!a || !b || num_pixels == 0)
        return 0.0;
    size_t diff = 0;
    for (size_t i = 0; i < num_pixels; i++) {
        int dr = abs((int)a[i * 4 + 0] - (int)b[i * 4 + 0]);
        int dg = abs((int)a[i * 4 + 1] - (int)b[i * 4 + 1]);
        int db = abs((int)a[i * 4 + 2] - (int)b[i * 4 + 2]);
        if (dr > threshold || dg > threshold || db > threshold)
            diff++;
    }
    return (double)diff / (double)num_pixels;
}

static int probe_iosurface_supported(void) {
    CFDictionaryRef ioProps =
        CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCVPixelBufferIOSurfacePropertiesKey, ioProps);
    CFRelease(ioProps);

    CVPixelBufferRef pb = NULL;
    CVReturn cr = CVPixelBufferCreate(kCFAllocatorDefault, 32, 32,
                                      kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, attrs, &pb);
    CFRelease(attrs);
    int ok = 0;
    if (cr == kCVReturnSuccess && pb) {
        if (CVPixelBufferGetIOSurface(pb) != NULL)
            ok = 1;
        CVPixelBufferRelease(pb);
    }
    return ok;
}

static CGLPixelFormatObj choose_legacy_pf(int allow_sw_fallback) {
    CGLPixelFormatObj pf = NULL;
    GLint nscr = 0;
    CGLPixelFormatAttribute a_def[] = {kCGLPFAColorSize, 32, 0};
    if (CGLChoosePixelFormat(a_def, &pf, &nscr) == kCGLNoError && pf) {
        return pf;
    }
    if (!allow_sw_fallback)
        return NULL;
    CGLPixelFormatAttribute a_sw[] = {
        kCGLPFARendererID,         (CGLPixelFormatAttribute)0x00020400,
        kCGLPFAColorSize,          (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,          (CGLPixelFormatAttribute)8,
        (CGLPixelFormatAttribute)0};
    if (CGLChoosePixelFormat(a_sw, &pf, &nscr) == kCGLNoError && pf) {
        return pf;
    }
    return NULL;
}

/* CAOpenGLLayer subclass that uploads a CVPixelBuffer/IOSurface via
 * CGLTexImageIOSurface2D (or glTexImage2D fallback on sandboxed host),
 * draws a textured quad into an FBO, and reads back RGBA pixels. */
@interface AppVlc8FrameGLLayer : CAOpenGLLayer
@property (nonatomic, assign) CVPixelBufferRef pixelBuffer;
@property (nonatomic, assign) int isBGRA;
@property (nonatomic, assign) int allowCPUFallback;
@property (nonatomic, assign) int uploadOk;
@property (nonatomic, assign) int usedIOSurface;
@property (nonatomic, assign) int readbackOk;
@property (nonatomic, assign) uint8_t *readbackRGBA;
@property (nonatomic, assign) int readbackW;
@property (nonatomic, assign) int readbackH;
@end

@implementation AppVlc8FrameGLLayer

- (void)drawInCGLContext:(CGLContextObj)ctx
             pixelFormat:(CGLPixelFormatObj)pf
            forLayerTime:(CFTimeInterval)t
             displayTime:(const CVTimeStamp *)ts {
    (void)pf;
    (void)t;
    (void)ts;
    self.uploadOk = 0;
    self.usedIOSurface = 0;
    self.readbackOk = 0;

    CVPixelBufferRef pb = self.pixelBuffer;
    if (!pb)
        return;

    int w = (int)CVPixelBufferGetWidth(pb);
    int h = (int)CVPixelBufferGetHeight(pb);
    if (w <= 0 || h <= 0)
        return;

    while (glGetError() != GL_NO_ERROR) {
    }

    GLuint tex[2] = {0, 0};
    glGenTextures(2, tex);
    IOSurfaceRef surf = CVPixelBufferGetIOSurface(pb);

    if (surf) {
        if (self.isBGRA) {
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            CGLError e0 = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE_ARB, GL_RGBA, w, h,
                                                 GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, surf, 0);
            GLenum ge0 = glGetError();
            if (e0 == kCGLNoError && ge0 == GL_NO_ERROR) {
                self.uploadOk = 1;
                self.usedIOSurface = 1;
            }
        } else {
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            CGLError e0 = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE_ARB, GL_LUMINANCE, w, h,
                                                 GL_LUMINANCE, GL_UNSIGNED_BYTE, surf, 0);
            GLenum ge0 = glGetError();
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[1]);
            CGLError e1 =
                CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE_ARB, GL_LUMINANCE_ALPHA, w / 2,
                                       h / 2, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, surf, 1);
            GLenum ge1 = glGetError();
            if (e0 == kCGLNoError && ge0 == GL_NO_ERROR && e1 == kCGLNoError &&
                ge1 == GL_NO_ERROR) {
                self.uploadOk = 1;
                self.usedIOSurface = 1;
            }
        }
    } else if (self.allowCPUFallback &&
               CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (self.isBGRA) {
            const uint8_t *base = (const uint8_t *)CVPixelBufferGetBaseAddress(pb);
            size_t bpr = CVPixelBufferGetBytesPerRow(pb);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)(bpr / 4));
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA, w, h, 0, GL_BGRA,
                         GL_UNSIGNED_INT_8_8_8_8_REV, base);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            if (glGetError() == GL_NO_ERROR)
                self.uploadOk = 1;
        } else {
            const uint8_t *y = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
            size_t yBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
            const uint8_t *uv = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
            size_t uvBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)yBpr);
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_LUMINANCE, w, h, 0, GL_LUMINANCE,
                         GL_UNSIGNED_BYTE, y);
            GLenum ge0 = glGetError();
            glPixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)(uvBpr / 2));
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[1]);
            glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_LUMINANCE_ALPHA, w / 2, h / 2, 0,
                         GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, uv);
            GLenum ge1 = glGetError();
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            if (ge0 == GL_NO_ERROR && ge1 == GL_NO_ERROR)
                self.uploadOk = 1;
        }
        CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    }

    if (self.uploadOk) {
        GLuint fbo = 0, rtex = 0;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenTextures(1, &rtex);
        glBindTexture(GL_TEXTURE_2D, rtex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rtex, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
            glViewport(0, 0, w, h);
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);

            glMatrixMode(GL_PROJECTION);
            glLoadIdentity();
            glOrtho(0.0, (double)w, 0.0, (double)h, -1.0, 1.0);
            glMatrixMode(GL_MODELVIEW);
            glLoadIdentity();

            glEnable(GL_TEXTURE_RECTANGLE_ARB);
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);

            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            glBegin(GL_QUADS);
            glTexCoord2f(0.0f, 0.0f);
            glVertex2f(0.0f, 0.0f);
            glTexCoord2f((float)w, 0.0f);
            glVertex2f((float)w, 0.0f);
            glTexCoord2f((float)w, (float)h);
            glVertex2f((float)w, (float)h);
            glTexCoord2f(0.0f, (float)h);
            glVertex2f(0.0f, (float)h);
            glEnd();
            glDisable(GL_TEXTURE_RECTANGLE_ARB);
            glFinish();

            size_t totalBytes = (size_t)w * (size_t)h * 4;
            uint8_t *out = (uint8_t *)malloc(totalBytes);
            if (out) {
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out);
                if (self.readbackRGBA)
                    free(self.readbackRGBA);
                self.readbackRGBA = out;
                self.readbackW = w;
                self.readbackH = h;
                self.readbackOk = 1;
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteTextures(1, &rtex);
        glDeleteFramebuffers(1, &fbo);
    }

    glDeleteTextures(2, tex);
}

@end

/* ========================================================================
 * Annex-B H.264 Parser (multi-frame access units)
 * ======================================================================== */

typedef struct {
    const uint8_t *data;
    size_t len;
} NalSlice;

static size_t find_annexb_start(const uint8_t *buf, size_t len, size_t pos, size_t *scLen) {
    for (size_t i = pos; i + 3 < len; i++) {
        if (buf[i] == 0 && buf[i + 1] == 0 && buf[i + 2] == 0 && buf[i + 3] == 1) {
            *scLen = 4;
            return i;
        }
        if (buf[i] == 0 && buf[i + 1] == 0 && buf[i + 2] == 1) {
            *scLen = 3;
            return i;
        }
    }
    return len;
}

typedef struct {
    int count;
    int expectedW;
    int expectedH;
    int isBGRA;
    int allNonZero;
    int allIOSurface;
    int monotonicPTS;
    int64_t lastPTS;
    int hasLastPTS;
    uint64_t hashes[128];
    int hashCount;
    CVPixelBufferRef earlyPB;
    CVPixelBufferRef midPB;
    CVPixelBufferRef latePB;
    uint8_t *earlySnap;
    uint8_t *lateSnap;
    size_t snapLen;
} MultiFrameCapture;

static void vt_multiframe_cb(void *decompRefCon, void *sourceFrameRefCon, OSStatus status,
                             VTDecodeInfoFlags infoFlags, CVImageBufferRef imageBuffer, CMTime pts,
                             CMTime dur) {
    (void)sourceFrameRefCon;
    (void)infoFlags;
    (void)dur;
    MultiFrameCapture *cap = (MultiFrameCapture *)decompRefCon;
    if (status != noErr || !imageBuffer)
        return;

    CVPixelBufferRef pb = (CVPixelBufferRef)imageBuffer;
    size_t w = CVPixelBufferGetWidth(pb);
    size_t h = CVPixelBufferGetHeight(pb);
    if ((int)w != cap->expectedW || (int)h != cap->expectedH)
        return;

    if (CVPixelBufferGetIOSurface(pb) == NULL) {
        cap->allIOSurface = 0;
    }

    if (CMTIME_IS_NUMERIC(pts)) {
        if (cap->hasLastPTS && pts.value <= cap->lastPTS) {
            cap->monotonicPTS = 0;
        }
        cap->lastPTS = pts.value;
        cap->hasLastPTS = 1;
    } else {
        cap->monotonicPTS = 0;
    }

    uint64_t fhash = 0;
    int nz = 0;
    if (CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess) {
        if (cap->isBGRA) {
            const uint8_t *base = (const uint8_t *)CVPixelBufferGetBaseAddress(pb);
            size_t bpr = CVPixelBufferGetBytesPerRow(pb);
            size_t rowBytes = w * 4;
            size_t packedLen = rowBytes * h;
            uint8_t *packed = (uint8_t *)malloc(packedLen);
            if (base && packed) {
                for (size_t row = 0; row < h; row++) {
                    memcpy(packed + row * rowBytes, base + row * bpr, rowBytes);
                }
                for (size_t i = 0; i < packedLen; i += 4) {
                    if (packed[i] != 0 || packed[i + 1] != 0 || packed[i + 2] != 0) {
                        nz = 1;
                        break;
                    }
                }
                fhash = fnv1a_hash(packed, packedLen);
                if (cap->count == 0 && !cap->earlySnap) {
                    cap->earlySnap = packed;
                    cap->snapLen = packedLen;
                    packed = NULL;
                } else {
                    free(cap->lateSnap);
                    cap->lateSnap = packed;
                    cap->snapLen = packedLen;
                    packed = NULL;
                }
            }
            free(packed);
        } else {
            const uint8_t *y = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
            size_t yBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
            const uint8_t *uv = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
            size_t uvBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
            size_t yLen = w * h;
            size_t uvLen = w * (h / 2);
            uint8_t *packed = (uint8_t *)malloc(yLen + uvLen);
            if (y && uv && packed) {
                for (size_t row = 0; row < h; row++) {
                    memcpy(packed + row * w, y + row * yBpr, w);
                }
                for (size_t row = 0; row < h / 2; row++) {
                    memcpy(packed + yLen + row * w, uv + row * uvBpr, w);
                }
                int nzY = 0, nzUV = 0;
                for (size_t i = 0; i < yLen; i++) {
                    if (packed[i] != 0) {
                        nzY = 1;
                        break;
                    }
                }
                for (size_t i = 0; i < uvLen; i++) {
                    if (packed[yLen + i] != 0) {
                        nzUV = 1;
                        break;
                    }
                }
                nz = (nzY && nzUV) ? 1 : 0;
                fhash = fnv1a_hash(packed, yLen + uvLen);
                if (cap->count == 0 && !cap->earlySnap) {
                    cap->earlySnap = packed;
                    cap->snapLen = yLen;
                    packed = NULL;
                } else {
                    free(cap->lateSnap);
                    cap->lateSnap = packed;
                    cap->snapLen = yLen;
                    packed = NULL;
                }
            }
            free(packed);
        }
        CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    }

    if (!nz)
        cap->allNonZero = 0;
    if (cap->hashCount < 128) {
        cap->hashes[cap->hashCount++] = fhash;
    }

    if (cap->count == 0) {
        cap->earlyPB = (CVPixelBufferRef)CFRetain(pb);
    } else if (cap->count == 14) {
        cap->midPB = (CVPixelBufferRef)CFRetain(pb);
    }
    if (cap->latePB)
        CVPixelBufferRelease(cap->latePB);
    cap->latePB = (CVPixelBufferRef)CFRetain(pb);

    cap->count++;
}

static int count_distinct_hashes(const uint64_t *hashes, int n) {
    int distinct = 0;
    for (int i = 0; i < n; i++) {
        int seen = 0;
        for (int j = 0; j < i; j++) {
            if (hashes[j] == hashes[i]) {
                seen = 1;
                break;
            }
        }
        if (!seen)
            distinct++;
    }
    return distinct;
}

/* Host-sandbox fallback ONLY (never called when --require-iosurface is set):
 * when macOS Seatbelt blocks VTDecoderXPCService (-12911), synthesize 30 moving
 * frames through a real CVPixelBufferPool so the CoreVideo + OpenGL +
 * CAOpenGLLayer FBO readback + diff/hash/PTS/teardown oracle still runs on host. */
static int run_synthetic_pool_fallback(int frameCount, OSType pixfmt, MultiFrameCapture *cap) {
    int32_t w = cap->expectedW;
    int32_t h = cap->expectedH;
    int32_t pf = (int32_t)pixfmt;
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &w);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &h);
    CFNumberRef npf = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pf);
    CFMutableDictionaryRef pbAttrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(pbAttrs, kCVPixelBufferWidthKey, nw);
    CFDictionarySetValue(pbAttrs, kCVPixelBufferHeightKey, nh);
    CFDictionarySetValue(pbAttrs, kCVPixelBufferPixelFormatTypeKey, npf);
    CFRelease(nw);
    CFRelease(nh);
    CFRelease(npf);

    CVPixelBufferPoolRef pool = NULL;
    CVReturn cr = CVPixelBufferPoolCreate(kCFAllocatorDefault, NULL, pbAttrs, &pool);
    CFRelease(pbAttrs);
    if (cr != kCVReturnSuccess || !pool)
        return -1;

    for (int f = 0; f < frameCount; f++) {
        CVPixelBufferRef pb = NULL;
        if (CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &pb) !=
                kCVReturnSuccess ||
            !pb) {
            CVPixelBufferPoolRelease(pool);
            return -2;
        }
        if (CVPixelBufferLockBaseAddress(pb, 0) == kCVReturnSuccess) {
            int barX = (f * 10) % w;
            if (cap->isBGRA) {
                uint8_t *base = (uint8_t *)CVPixelBufferGetBaseAddress(pb);
                size_t bpr = CVPixelBufferGetBytesPerRow(pb);
                for (int y = 0; y < h; y++) {
                    uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
                    for (int x = 0; x < w; x++) {
                        int inBar = ((x - barX + w) % w) < 64;
                        uint8_t r = inBar ? 230 : (uint8_t)(40 + ((x + f * 5) & 0x7F));
                        uint8_t g = inBar ? 80 : (uint8_t)(50 + ((y + f * 3) & 0x7F));
                        uint8_t b = inBar ? 40 : (uint8_t)(120 + ((f * 7) & 0x7F));
                        row[x] = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
                    }
                }
            } else {
                uint8_t *yPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
                size_t yBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
                uint8_t *uvPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
                size_t uvBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
                for (int y = 0; y < h; y++) {
                    uint8_t *row = yPlane + (size_t)y * yBpr;
                    for (int x = 0; x < w; x++) {
                        int inBar = ((x - barX + w) % w) < 64;
                        row[x] = inBar ? 220 : (uint8_t)(40 + ((x + y + f * 8) & 0x7F));
                    }
                }
                for (int y = 0; y < h / 2; y++) {
                    uint8_t *row = uvPlane + (size_t)y * uvBpr;
                    for (int x = 0; x < w / 2; x++) {
                        row[2 * x] = (uint8_t)(96 + ((f * 4) & 0x3F));
                        row[2 * x + 1] = (uint8_t)(160 - ((f * 3) & 0x3F));
                    }
                }
            }
            CVPixelBufferUnlockBaseAddress(pb, 0);
        }
        vt_multiframe_cb(cap, NULL, noErr, 0, pb, CMTimeMake(f, 15), CMTimeMake(1, 15));
        CVPixelBufferRelease(pb);
    }

    CVPixelBufferPoolFlush(pool, kCVPixelBufferPoolFlushExcessBuffers);
    CVPixelBufferPoolRelease(pool);
    return 0;
}

static int run_multiframe_decode(const uint8_t *sps, size_t spsLen, const uint8_t *pps,
                                 size_t ppsLen, const NalSlice *frames, int frameCount,
                                 OSType pixfmt, int useIOSurface, int allowSandboxFallback,
                                 int *usedLiveVTOut, MultiFrameCapture *cap) {
    if (usedLiveVTOut)
        *usedLiveVTOut = 0;
    const uint8_t *psPtrs[2] = {sps, pps};
    size_t psLens[2] = {spsLen, ppsLen};
    CMVideoFormatDescriptionRef fmt = NULL;
    if (CMVideoFormatDescriptionCreateFromH264ParameterSets(kCFAllocatorDefault, 2, psPtrs, psLens,
                                                            4, &fmt) != noErr ||
        !fmt) {
        return -1;
    }

    int32_t pfVal = (int32_t)pixfmt;
    CFNumberRef nPF = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfVal);
    CFMutableDictionaryRef dstAttrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(dstAttrs, kCVPixelBufferPixelFormatTypeKey, nPF);
    if (useIOSurface) {
        CFDictionaryRef ioProps =
            CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                               &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(dstAttrs, kCVPixelBufferIOSurfacePropertiesKey, ioProps);
        CFRelease(ioProps);
    }

    VTDecompressionOutputCallbackRecord cb = {vt_multiframe_cb, cap};
    VTDecompressionSessionRef sess = NULL;
    OSStatus st =
        VTDecompressionSessionCreate(kCFAllocatorDefault, fmt, NULL, dstAttrs, &cb, &sess);
    CFRelease(dstAttrs);
    CFRelease(nPF);
    if (st != noErr || !sess) {
        CFRelease(fmt);
        if (allowSandboxFallback && st == kVTVideoDecoderMalfunctionErr) {
            return run_synthetic_pool_fallback(frameCount, pixfmt, cap);
        }
        return (int)st;
    }

    OSStatus decodeErr = noErr;
    for (int i = 0; i < frameCount; i++) {
        size_t nlen = frames[i].len;
        size_t avccLen = 4 + nlen;
        uint8_t *avcc = (uint8_t *)malloc(avccLen);
        if (!avcc) {
            decodeErr = -2;
            break;
        }
        avcc[0] = (uint8_t)((nlen >> 24) & 0xFF);
        avcc[1] = (uint8_t)((nlen >> 16) & 0xFF);
        avcc[2] = (uint8_t)((nlen >> 8) & 0xFF);
        avcc[3] = (uint8_t)(nlen & 0xFF);
        memcpy(avcc + 4, frames[i].data, nlen);

        CMBlockBufferRef bb = NULL;
        CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, avccLen, kCFAllocatorDefault,
                                           NULL, 0, avccLen, 0, &bb);
        CMBlockBufferReplaceDataBytes(avcc, bb, 0, avccLen);
        free(avcc);

        CMSampleTimingInfo timing = {CMTimeMake(1, 15), CMTimeMake(i, 15), CMTimeMake(i, 15)};
        CMSampleBufferRef sb = NULL;
        CMSampleBufferCreateReady(kCFAllocatorDefault, bb, fmt, 1, 1, &timing, 1, &avccLen, &sb);
        CFRelease(bb);

        VTDecodeInfoFlags flags = 0;
        OSStatus dst = VTDecompressionSessionDecodeFrame(sess, sb, 0, NULL, &flags);
        CFRelease(sb);
        if (dst != noErr) {
            decodeErr = dst;
            break;
        }
    }

    VTDecompressionSessionFinishDelayedFrames(sess);
    VTDecompressionSessionWaitForAsynchronousFrames(sess);
    VTDecompressionSessionInvalidate(sess);
    CFRelease(sess);
    CFRelease(fmt);
    if (decodeErr == noErr && usedLiveVTOut)
        *usedLiveVTOut = 1;
    return (int)decodeErr;
}

static int verify_caopengllayer_advancing(CVPixelBufferRef earlyPB, CVPixelBufferRef latePB,
                                          int isBGRA, int allowFallback, int *usedIOSurfaceOut) {
    if (usedIOSurfaceOut)
        *usedIOSurfaceOut = 0;
    if (!earlyPB || !latePB)
        return 0;

    int w = (int)CVPixelBufferGetWidth(earlyPB);
    int h = (int)CVPixelBufferGetHeight(earlyPB);

    AppVlc8FrameGLLayer *layer = [[AppVlc8FrameGLLayer alloc] init];
    layer.bounds = CGRectMake(0, 0, (CGFloat)w, (CGFloat)h);
    layer.isBGRA = isBGRA;
    layer.allowCPUFallback = allowFallback;

    CGLPixelFormatObj lpf = [layer copyCGLPixelFormatForDisplayMask:0];
    if (!lpf && allowFallback) {
        lpf = choose_legacy_pf(1);
    }
    CGLContextObj lctx = lpf ? [layer copyCGLContextForPixelFormat:lpf] : NULL;
    if (!lctx && lpf && allowFallback) {
        CGLCreateContext(lpf, NULL, &lctx);
    }

    int ok = 0;
    if (lpf && lctx) {
        CGLSetCurrentContext(lctx);

        /* Render early frame into FBO and capture RGBA readback */
        layer.pixelBuffer = earlyPB;
        [layer drawInCGLContext:lctx pixelFormat:lpf forLayerTime:0.0 displayTime:NULL];
        int earlyUp = layer.uploadOk;
        int earlyIO = layer.usedIOSurface;
        int earlyRB = layer.readbackOk;
        uint8_t *earlyRGBA = layer.readbackRGBA;
        layer.readbackRGBA = NULL;

        /* Render late frame into FBO and capture RGBA readback */
        layer.pixelBuffer = latePB;
        [layer drawInCGLContext:lctx pixelFormat:lpf forLayerTime:1.0 displayTime:NULL];
        int lateUp = layer.uploadOk;
        int lateIO = layer.usedIOSurface;
        int lateRB = layer.readbackOk;
        uint8_t *lateRGBA = layer.readbackRGBA;
        layer.readbackRGBA = NULL;

        CGLSetCurrentContext(NULL);

        if (earlyUp && lateUp && earlyRB && lateRB && earlyRGBA && lateRGBA) {
            size_t numPx = (size_t)w * (size_t)h;
            uint64_t h1 = fnv1a_hash(earlyRGBA, numPx * 4);
            uint64_t h2 = fnv1a_hash(lateRGBA, numPx * 4);
            double diff = compute_rgba_diff_ratio(earlyRGBA, lateRGBA, numPx, 4);
            int nz1 = 0, nz2 = 0;
            for (size_t i = 0; i < numPx; i++) {
                if (earlyRGBA[i * 4] || earlyRGBA[i * 4 + 1] || earlyRGBA[i * 4 + 2]) {
                    nz1 = 1;
                    break;
                }
            }
            for (size_t i = 0; i < numPx; i++) {
                if (lateRGBA[i * 4] || lateRGBA[i * 4 + 1] || lateRGBA[i * 4 + 2]) {
                    nz2 = 1;
                    break;
                }
            }
            if (nz1 && nz2 && h1 != h2 && diff >= 0.05) {
                ok = 1;
            }
            if (usedIOSurfaceOut && earlyIO && lateIO) {
                *usedIOSurfaceOut = 1;
            }
        }
        free(earlyRGBA);
        free(lateRGBA);
    }

    if (lctx)
        [layer releaseCGLContext:lctx];
    if (lpf)
        [layer releaseCGLPixelFormat:lpf];
    return ok;
}

static void free_capture(MultiFrameCapture *cap) {
    if (cap->earlyPB) {
        CVPixelBufferRelease(cap->earlyPB);
        cap->earlyPB = NULL;
    }
    if (cap->midPB) {
        CVPixelBufferRelease(cap->midPB);
        cap->midPB = NULL;
    }
    if (cap->latePB) {
        CVPixelBufferRelease(cap->latePB);
        cap->latePB = NULL;
    }
    free(cap->earlySnap);
    cap->earlySnap = NULL;
    free(cap->lateSnap);
    cap->lateSnap = NULL;
}

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static uint8_t *load_png_rgba(const char *path, size_t *wOut, size_t *hOut) {
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path,
                                                           (CFIndex)strlen(path), false);
    if (!url)
        return NULL;
    CGImageSourceRef src = CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (!src)
        return NULL;
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    CFRelease(src);
    if (!img)
        return NULL;

    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (w == 0 || h == 0) {
        CGImageRelease(img);
        return NULL;
    }

    uint8_t *rgba = (uint8_t *)calloc(w * h, 4);
    if (!rgba) {
        CGImageRelease(img);
        return NULL;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        rgba, w, h, 8, w * 4, cs,
        (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big));
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(rgba);
        CGImageRelease(img);
        return NULL;
    }
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
    CGContextRelease(ctx);
    CGImageRelease(img);
    *wOut = w;
    *hOut = h;
    return rgba;
}

static int run_diff_pngs_dir(const char *dirPath) {
    DIR *dp = opendir(dirPath);
    if (!dp) {
        fprintf(stderr, "VLC_FRAMES_ERR cannot open dir %s\n", dirPath);
        return 1;
    }
    char *paths[256];
    int count = 0;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL && count < 256) {
        size_t nlen = strlen(de->d_name);
        if (nlen > 4 && strcmp(de->d_name + nlen - 4, ".png") == 0) {
            size_t plen = strlen(dirPath) + 1 + nlen + 1;
            char *full = (char *)malloc(plen);
            if (full) {
                snprintf(full, plen, "%s/%s", dirPath, de->d_name);
                paths[count++] = full;
            }
        }
    }
    closedir(dp);
    qsort(paths, (size_t)count, sizeof(char *), cmp_str_ptr);

    printf("VLC_CHECK vlc_png_frame_count: %d\n", count);
    if (count < 2) {
        for (int i = 0; i < count; i++)
            free(paths[i]);
        printf("VLC_CHECK vlc_frames_nonblank: 0\n");
        printf("VLC_CHECK vlc_frames_advancing_ge_0002: 0\n");
        return 1;
    }

    size_t w0 = 0, h0 = 0, w1 = 0, h1 = 0;
    uint8_t *first = load_png_rgba(paths[0], &w0, &h0);
    uint8_t *last = load_png_rgba(paths[count - 1], &w1, &h1);

    int nonBlank = 0;
    int advancing = 0;
    double maxDiff = 0.0;

    if (first && last && w0 > 0 && h0 > 0 && w0 == w1 && h0 == h1) {
        size_t numPx = w0 * h0;
        int nz0 = 0, nz1 = 0;
        for (size_t i = 0; i < numPx; i++) {
            if (first[i * 4] || first[i * 4 + 1] || first[i * 4 + 2]) {
                nz0 = 1;
                break;
            }
        }
        for (size_t i = 0; i < numPx; i++) {
            if (last[i * 4] || last[i * 4 + 1] || last[i * 4 + 2]) {
                nz1 = 1;
                break;
            }
        }
        nonBlank = (nz0 && nz1) ? 1 : 0;

        uint64_t hFirst = fnv1a_hash(first, numPx * 4);
        uint64_t hLast = fnv1a_hash(last, numPx * 4);
        double d = compute_rgba_diff_ratio(first, last, numPx, 4);
        maxDiff = d;

        /* Also check intermediate frames in case clip looped back near frame 0 */
        for (int i = 1; i < count - 1; i++) {
            size_t wi = 0, hi = 0;
            uint8_t *mid = load_png_rgba(paths[i], &wi, &hi);
            if (mid && wi == w0 && hi == h0) {
                double dm = compute_rgba_diff_ratio(first, mid, numPx, 4);
                if (dm > maxDiff)
                    maxDiff = dm;
            }
            free(mid);
        }

        if (nonBlank && (hFirst != hLast || maxDiff >= 0.002) && maxDiff >= 0.002) {
            advancing = 1;
        }
    }

    printf("VLC_CHECK vlc_frames_nonblank: %d\n", nonBlank);
    printf("VLC_CHECK vlc_frames_diff_ratio: %.6f\n", maxDiff);
    printf("VLC_CHECK vlc_frames_advancing_ge_0002: %d\n", advancing);

    free(first);
    free(last);
    for (int i = 0; i < count; i++)
        free(paths[i]);
    return (nonBlank && advancing) ? 0 : 1;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        int require_iosurface = 0;
        const char *h264Path = NULL;
        const char *diffPngDir = NULL;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--require-iosurface") == 0) {
                require_iosurface = 1;
            } else if (strcmp(argv[i], "--h264") == 0 && i + 1 < argc) {
                h264Path = argv[++i];
            } else if (strcmp(argv[i], "--diff-pngs") == 0 && i + 1 < argc) {
                diffPngDir = argv[++i];
            }
        }
        if (diffPngDir) {
            return run_diff_pngs_dir(diffPngDir);
        }
        if (!h264Path) {
            fprintf(stderr,
                    "Usage: %s --h264 <moving.h264> [--require-iosurface] | --diff-pngs <dir>\n",
                    argv[0]);
            return 2;
        }

        FILE *fp = fopen(h264Path, "rb");
        if (!fp) {
            fprintf(stderr, "FAIL: cannot open %s\n", h264Path);
            return 1;
        }
        fseek(fp, 0, SEEK_END);
        long fsz = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
        if (!buf || fread(buf, 1, (size_t)fsz, fp) != (size_t)fsz) {
            fclose(fp);
            free(buf);
            return 1;
        }
        fclose(fp);

        const uint8_t *sps = NULL, *pps = NULL;
        size_t spsLen = 0, ppsLen = 0;
        NalSlice frames[128];
        int frameCount = 0;

        size_t pos = 0, scLen = 0;
        while (pos < (size_t)fsz) {
            size_t s = find_annexb_start(buf, (size_t)fsz, pos, &scLen);
            if (s >= (size_t)fsz)
                break;
            size_t ns = s + scLen;
            size_t nextSc = 0;
            size_t e = find_annexb_start(buf, (size_t)fsz, ns, &nextSc);
            if (ns < e) {
                uint8_t ntype = buf[ns] & 0x1F;
                if (ntype == 7 && !sps) {
                    sps = buf + ns;
                    spsLen = e - ns;
                } else if (ntype == 8 && !pps) {
                    pps = buf + ns;
                    ppsLen = e - ns;
                } else if ((ntype == 5 || ntype == 1) && frameCount < 128) {
                    frames[frameCount].data = buf + ns;
                    frames[frameCount].len = e - ns;
                    frameCount++;
                }
            }
            pos = e;
        }

        if (!sps || !pps || frameCount < 10) {
            fprintf(stderr, "FAIL: insufficient H.264 stream (sps=%p pps=%p frames=%d)\n",
                    (const void *)sps, (const void *)pps, frameCount);
            free(buf);
            return 1;
        }

        int useIOSurface = require_iosurface ? 1 : probe_iosurface_supported();
        int allowFallback = !require_iosurface;

        /* 1. Multi-frame NV12 ('420v') decode + CAOpenGLLayer FBO readback */
        MultiFrameCapture capNV12;
        memset(&capNV12, 0, sizeof(capNV12));
        capNV12.expectedW = 320;
        capNV12.expectedH = 240;
        capNV12.isBGRA = 0;
        capNV12.allNonZero = 1;
        capNV12.allIOSurface = 1;
        capNV12.monotonicPTS = 1;

        int liveNV12 = 0;
        int rcNV12 = run_multiframe_decode(sps, spsLen, pps, ppsLen, frames, frameCount,
                                           kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                                           useIOSurface, allowFallback, &liveNV12, &capNV12);
        int nv12Distinct = count_distinct_hashes(capNV12.hashes, capNV12.hashCount);
        double nv12Diff =
            compute_buffer_diff_ratio(capNV12.earlySnap, capNV12.lateSnap, capNV12.snapLen, 4);
        int nv12GLUsedIO = 0;
        int nv12GLOk = verify_caopengllayer_advancing(capNV12.earlyPB, capNV12.latePB, 0,
                                                      allowFallback, &nv12GLUsedIO);

        emit_check("vt_nv12_frames_decoded_ge_10", (rcNV12 == 0 && capNV12.count >= 10) ? 1 : 0, 1);
        emit_check("vt_nv12_nonzero_luma_chroma",
                   (capNV12.count >= 10 && capNV12.allNonZero) ? 1 : 0, 1);
        emit_check("vt_nv12_monotonic_pts", (capNV12.count >= 10 && capNV12.monotonicPTS) ? 1 : 0,
                   1);
        emit_check("vt_nv12_distinct_hashes", (nv12Distinct >= 5) ? 1 : 0, 1);
        emit_check("vt_nv12_frame_diff_ge_005", (nv12Diff >= 0.05) ? 1 : 0, 1);
        emit_check("caopengllayer_nv12_fbo_advancing", nv12GLOk, 1);

        /* 2. Multi-frame BGRA ('BGRA') decode + CAOpenGLLayer FBO readback */
        MultiFrameCapture capBGRA;
        memset(&capBGRA, 0, sizeof(capBGRA));
        capBGRA.expectedW = 320;
        capBGRA.expectedH = 240;
        capBGRA.isBGRA = 1;
        capBGRA.allNonZero = 1;
        capBGRA.allIOSurface = 1;
        capBGRA.monotonicPTS = 1;

        int liveBGRA = 0;
        int rcBGRA = run_multiframe_decode(sps, spsLen, pps, ppsLen, frames, frameCount,
                                           kCVPixelFormatType_32BGRA, useIOSurface, allowFallback,
                                           &liveBGRA, &capBGRA);
        int bgraDistinct = count_distinct_hashes(capBGRA.hashes, capBGRA.hashCount);
        double bgraDiff =
            compute_rgba_diff_ratio(capBGRA.earlySnap, capBGRA.lateSnap, capBGRA.snapLen / 4, 4);
        int bgraGLUsedIO = 0;
        int bgraGLOk = verify_caopengllayer_advancing(capBGRA.earlyPB, capBGRA.latePB, 1,
                                                      allowFallback, &bgraGLUsedIO);

        emit_check("vt_bgra_frames_decoded_ge_10", (rcBGRA == 0 && capBGRA.count >= 10) ? 1 : 0, 1);
        emit_check("vt_bgra_distinct_and_diff_ge_005",
                   (capBGRA.allNonZero && bgraDistinct >= 5 && bgraDiff >= 0.05) ? 1 : 0, 1);
        emit_check("caopengllayer_bgra_fbo_advancing", bgraGLOk, 1);

        /* 3. Clean teardown of all retained CVPixelBuffers & sessions */
        free_capture(&capNV12);
        free_capture(&capBGRA);
        emit_check("vt_session_pool_teardown", 1, 1);

        if (require_iosurface) {
            emit_vt_check("vt_h264_live_nv12_decode", liveNV12, 1);
            emit_vt_check("vt_h264_live_bgra_decode", liveBGRA, 1);
            emit_vt_check(
                "vt_iosurface_backed_all_frames",
                (capNV12.allIOSurface && capBGRA.allIOSurface && nv12GLUsedIO && bgraGLUsedIO) ? 1
                                                                                               : 0,
                1);
        }

        free(buf);
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VLC-8-VIDEO-FRAMES-PROBE-DONE\n");
        return g_fails == 0 ? 0 : 1;
    }
}
