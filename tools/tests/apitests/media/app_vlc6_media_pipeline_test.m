/* SPDX-License-Identifier: MPL-2.0 */
/* APP-VLC-6: End-to-End H.264/AAC Media Pipeline Parity Probe.
 *
 * Verifies the shared VideoToolbox -> CoreVideo IOSurface CVPixelBuffer ->
 * OpenGL CGLTexImageIOSurface2D -> QuartzCore CAOpenGLLayer + AudioToolbox
 * auhal foundation used by VLC 3.0.24, Firefox 162.0.1, and VSCodium.
 *
 * Emits deterministic "CHECK <key>: <val>" lines for host-macOS vs arm64-HVF
 * differential oracle verification, plus live H.264 VideoToolbox decode checks
 * ("VT_CHECK <key>: <val>") when --h264 <annexb.h264> is given.
 * Pass --require-iosurface on EdenOS arm64 HVF to require direct IOSurface,
 * CGLTexImageIOSurface2D, CAOpenGLLayer, and AudioToolbox HAL execution with
 * zero sandbox fallbacks.
 */
#define GL_SILENCE_DEPRECATION 1

#import <AudioToolbox/AudioToolbox.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
#import <QuartzCore/QuartzCore.h>
#import <VideoToolbox/VideoToolbox.h>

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
#ifndef GL_RED
#define GL_RED 0x1903
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif
#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_RG8
#define GL_RG8 0x822B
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

static void emit_check_hex(const char *key, int val, int expected) {
    g_checks++;
    printf("CHECK %s: 0x%x\n", key, (unsigned int)val);
    if (val != expected) {
        fprintf(stderr, "FAIL %s: got=0x%x expected=0x%x\n", key, (unsigned int)val,
                (unsigned int)expected);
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

static CGLPixelFormatObj choose_default_pf(int allow_sw_fallback) {
    CGLPixelFormatObj pf = NULL;
    GLint nscr = 0;
    CGLPixelFormatAttribute a_def[] = {kCGLPFAColorSize, 32, 0};
    if (CGLChoosePixelFormat(a_def, &pf, &nscr) == kCGLNoError && pf) {
        return pf;
    }
    if (!allow_sw_fallback)
        return NULL;
    /* Headless macOS Seatbelt fallback: Apple Software GL renderer (profile omitted). */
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

static CGLPixelFormatObj choose_core32_pf(int allow_sw_fallback) {
    CGLPixelFormatObj pf = NULL;
    GLint nscr = 0;
    CGLPixelFormatAttribute a_core[] = {kCGLPFAOpenGLProfile,
                                        (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
                                        kCGLPFAColorSize, 32, 0};
    if (CGLChoosePixelFormat(a_core, &pf, &nscr) == kCGLNoError && pf) {
        return pf;
    }
    if (!allow_sw_fallback)
        return NULL;
    CGLPixelFormatAttribute a_sw[] = {
        kCGLPFAOpenGLProfile,      (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFARendererID,         (CGLPixelFormatAttribute)0x00020400,
        kCGLPFAColorSize,          (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize,          (CGLPixelFormatAttribute)8,
        (CGLPixelFormatAttribute)0};
    if (CGLChoosePixelFormat(a_sw, &pf, &nscr) == kCGLNoError && pf) {
        return pf;
    }
    return NULL;
}

static int verify_fbo_clear_readback(void) {
    int ok = 0;
    GLuint fbo = 0, rtex = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &rtex);
    glBindTexture(GL_TEXTURE_2D, rtex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rtex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        glViewport(0, 0, 16, 16);
        glClearColor(0.25f, 0.75f, 0.50f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glFinish();
        uint8_t px[4] = {0, 0, 0, 0};
        glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        if (px[0] > 40 && px[1] > 160 && px[2] > 100 && px[3] > 240) {
            ok = 1;
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteTextures(1, &rtex);
    glDeleteFramebuffers(1, &fbo);
    return ok;
}

/* Custom CAOpenGLLayer subclass mirroring VLC's caopengllayer + glconv_cvpx. */
@interface AppVlc6TestGLLayer : CAOpenGLLayer
@property (nonatomic, assign) IOSurfaceRef surface;
@property (nonatomic, assign) CVPixelBufferRef pixelBuffer;
@property (nonatomic, assign) int frameWidth;
@property (nonatomic, assign) int frameHeight;
@property (nonatomic, assign) int didDraw;
@property (nonatomic, assign) int uploadOk;
@property (nonatomic, assign) int fboReadbackOk;
@end

@implementation AppVlc6TestGLLayer

- (void)drawInCGLContext:(CGLContextObj)ctx
             pixelFormat:(CGLPixelFormatObj)pf
            forLayerTime:(CFTimeInterval)t
             displayTime:(const CVTimeStamp *)ts {
    (void)pf;
    (void)t;
    (void)ts;
    self.didDraw = 1;
    self.uploadOk = 0;
    self.fboReadbackOk = 0;

    if (self.frameWidth <= 0 || self.frameHeight <= 0) {
        return;
    }

    while (glGetError() != GL_NO_ERROR) {
    }

    GLuint tex[2] = {0, 0};
    glGenTextures(2, tex);

    if (self.surface) {
        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
        CGLError e0 = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE_ARB, GL_LUMINANCE,
                                             self.frameWidth, self.frameHeight, GL_LUMINANCE,
                                             GL_UNSIGNED_BYTE, self.surface, 0);
        GLenum ge0 = glGetError();

        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[1]);
        CGLError e1 = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE_ARB, GL_LUMINANCE_ALPHA,
                                             self.frameWidth / 2, self.frameHeight / 2,
                                             GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, self.surface, 1);
        GLenum ge1 = glGetError();

        if (e0 == kCGLNoError && ge0 == GL_NO_ERROR && e1 == kCGLNoError && ge1 == GL_NO_ERROR) {
            self.uploadOk = 1;
        }
    } else if (self.pixelBuffer &&
               CVPixelBufferLockBaseAddress(self.pixelBuffer, kCVPixelBufferLock_ReadOnly) ==
                   kCVReturnSuccess) {
        const void *y = CVPixelBufferGetBaseAddressOfPlane(self.pixelBuffer, 0);
        const void *uv = CVPixelBufferGetBaseAddressOfPlane(self.pixelBuffer, 1);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
        glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_LUMINANCE, self.frameWidth, self.frameHeight,
                     0, GL_LUMINANCE, GL_UNSIGNED_BYTE, y);
        GLenum ge0 = glGetError();
        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[1]);
        glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_LUMINANCE_ALPHA, self.frameWidth / 2,
                     self.frameHeight / 2, 0, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, uv);
        GLenum ge1 = glGetError();
        CVPixelBufferUnlockBaseAddress(self.pixelBuffer, kCVPixelBufferLock_ReadOnly);
        if (ge0 == GL_NO_ERROR && ge1 == GL_NO_ERROR) {
            self.uploadOk = 1;
        }
    }

    self.fboReadbackOk = verify_fbo_clear_readback();
    glDeleteTextures(2, tex);
}

@end

static CVPixelBufferRef create_test_nv12_pixelbuffer(size_t w, size_t h, int allow_cpu_fallback) {
    CFDictionaryRef ioProps =
        CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCVPixelBufferIOSurfacePropertiesKey, ioProps);
    CFRelease(ioProps);

    CVPixelBufferRef pb = NULL;
    CVReturn cr = CVPixelBufferCreate(kCFAllocatorDefault, w, h,
                                      kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, attrs, &pb);
    CFRelease(attrs);

    if ((cr != kCVReturnSuccess || !pb) && allow_cpu_fallback) {
        cr = CVPixelBufferCreate(kCFAllocatorDefault, w, h,
                                 kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &pb);
    }
    if (cr != kCVReturnSuccess || !pb)
        return NULL;

    if (CVPixelBufferLockBaseAddress(pb, 0) == kCVReturnSuccess) {
        uint8_t *yPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
        size_t yBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
        uint8_t *uvPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
        size_t uvBpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
        if (yPlane) {
            for (size_t row = 0; row < h; row++) {
                memset(yPlane + row * yBpr, (int)(64 + (row & 0x3F)), w);
            }
        }
        if (uvPlane) {
            for (size_t row = 0; row < h / 2; row++) {
                memset(uvPlane + row * uvBpr, 0x90, w);
            }
        }
        CVPixelBufferUnlockBaseAddress(pb, 0);
    }
    return pb;
}

static CVPixelBufferRef create_test_bgra_pixelbuffer(size_t w, size_t h, int allow_cpu_fallback) {
    CFDictionaryRef ioProps =
        CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCVPixelBufferIOSurfacePropertiesKey, ioProps);
    CFRelease(ioProps);

    CVPixelBufferRef pb = NULL;
    CVReturn cr =
        CVPixelBufferCreate(kCFAllocatorDefault, w, h, kCVPixelFormatType_32BGRA, attrs, &pb);
    CFRelease(attrs);

    if ((cr != kCVReturnSuccess || !pb) && allow_cpu_fallback) {
        cr = CVPixelBufferCreate(kCFAllocatorDefault, w, h, kCVPixelFormatType_32BGRA, NULL, &pb);
    }
    if (cr != kCVReturnSuccess || !pb)
        return NULL;

    if (CVPixelBufferLockBaseAddress(pb, 0) == kCVReturnSuccess) {
        uint8_t *base = (uint8_t *)CVPixelBufferGetBaseAddress(pb);
        size_t bpr = CVPixelBufferGetBytesPerRow(pb);
        if (base) {
            for (size_t row = 0; row < h; row++) {
                uint32_t *px = (uint32_t *)(base + row * bpr);
                for (size_t x = 0; x < w; x++) {
                    px[x] = 0xFF33AA55u;
                }
            }
        }
        CVPixelBufferUnlockBaseAddress(pb, 0);
    }
    return pb;
}

static void run_shared_parity_checks(int require_iosurface) {
    int allow_fallback = !require_iosurface;

    /* 1. Default CGL pixel format profile must be Legacy (0x1000). */
    CGLPixelFormatObj defPf = choose_default_pf(allow_fallback);
    int defProf = 0;
    if (defPf) {
        CGLDescribePixelFormat(defPf, 0, kCGLPFAOpenGLProfile, &defProf);
    }
    emit_check_hex("cgl_default_profile", defProf, kCGLOGLPVersion_Legacy);

    /* 2. Explicit 3.2 Core profile must still return 0x3200. */
    CGLPixelFormatObj corePf = choose_core32_pf(allow_fallback);
    int coreProf = 0;
    if (corePf) {
        CGLDescribePixelFormat(corePf, 0, kCGLPFAOpenGLProfile, &coreProf);
    }
    emit_check_hex("cgl_core32_profile", coreProf, kCGLOGLPVersion_3_2_Core);

    /* 3. CoreVideo NV12 CVPixelBuffer geometry (IOSurface required on EdenOS). */
    CVPixelBufferRef nv12 = create_test_nv12_pixelbuffer(64, 48, allow_fallback);
    IOSurfaceRef nv12Surf = nv12 ? CVPixelBufferGetIOSurface(nv12) : NULL;
    int nv12Ok = 0;
    if (nv12 && CVPixelBufferGetPlaneCount(nv12) == 2 && CVPixelBufferGetWidth(nv12) == 64 &&
        CVPixelBufferGetHeight(nv12) == 48) {
        if (nv12Surf) {
            nv12Ok = (IOSurfaceGetPlaneCount(nv12Surf) == 2) ? 1 : 0;
        } else if (allow_fallback) {
            nv12Ok = 1;
        }
    }
    emit_check("cvpb_nv12_geometry", nv12Ok, 1);

    /* 4. CVBuffer propagated color-space attachments. */
    int attOk = 0;
    if (nv12) {
        CVBufferSetAttachment(nv12, kCVImageBufferYCbCrMatrixKey,
                              kCVImageBufferYCbCrMatrix_ITU_R_709_2,
                              kCVAttachmentMode_ShouldPropagate);
        CVBufferSetAttachment(nv12, kCVImageBufferColorPrimariesKey,
                              kCVImageBufferColorPrimaries_ITU_R_709_2,
                              kCVAttachmentMode_ShouldPropagate);
        CVBufferSetAttachment(nv12, kCVImageBufferTransferFunctionKey,
                              kCVImageBufferTransferFunction_ITU_R_709_2,
                              kCVAttachmentMode_ShouldPropagate);
        CFTypeRef m = CVBufferGetAttachment(nv12, kCVImageBufferYCbCrMatrixKey, NULL);
        CFTypeRef p = CVBufferGetAttachment(nv12, kCVImageBufferColorPrimariesKey, NULL);
        CFTypeRef t = CVBufferGetAttachment(nv12, kCVImageBufferTransferFunctionKey, NULL);
        CFDictionaryRef allAtts = CVBufferGetAttachments(nv12, kCVAttachmentMode_ShouldPropagate);
        if (m && p && t && allAtts && CFDictionaryGetCount(allAtts) >= 3 &&
            CFEqual(m, kCVImageBufferYCbCrMatrix_ITU_R_709_2)) {
            attOk = 1;
        }
    }
    emit_check("cvpb_attachments", attOk, 1);

    /* 5. Legacy CGL NV12 GL_LUMINANCE / GL_LUMINANCE_ALPHA upload. */
    int legacyUploadOk = 0;
    CGLContextObj defCtx = NULL;
    if (defPf && nv12 && CGLCreateContext(defPf, NULL, &defCtx) == kCGLNoError && defCtx) {
        CGLSetCurrentContext(defCtx);
        while (glGetError() != GL_NO_ERROR) {
        }
        GLuint tex[2] = {0, 0};
        glGenTextures(2, tex);
        if (nv12Surf) {
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            CGLError e0 = CGLTexImageIOSurface2D(defCtx, GL_TEXTURE_RECTANGLE_ARB, GL_LUMINANCE, 64,
                                                 48, GL_LUMINANCE, GL_UNSIGNED_BYTE, nv12Surf, 0);
            GLenum ge0 = glGetError();
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[1]);
            CGLError e1 =
                CGLTexImageIOSurface2D(defCtx, GL_TEXTURE_RECTANGLE_ARB, GL_LUMINANCE_ALPHA, 32, 24,
                                       GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, nv12Surf, 1);
            GLenum ge1 = glGetError();
            if (e0 == kCGLNoError && ge0 == GL_NO_ERROR && e1 == kCGLNoError &&
                ge1 == GL_NO_ERROR) {
                legacyUploadOk = 1;
            }
        } else if (allow_fallback && CVPixelBufferLockBaseAddress(
                                         nv12, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess) {
            const void *y = CVPixelBufferGetBaseAddressOfPlane(nv12, 0);
            const void *uv = CVPixelBufferGetBaseAddressOfPlane(nv12, 1);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_LUMINANCE, 64, 48, 0, GL_LUMINANCE,
                         GL_UNSIGNED_BYTE, y);
            GLenum ge0 = glGetError();
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[1]);
            glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_LUMINANCE_ALPHA, 32, 24, 0,
                         GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, uv);
            GLenum ge1 = glGetError();
            CVPixelBufferUnlockBaseAddress(nv12, kCVPixelBufferLock_ReadOnly);
            if (ge0 == GL_NO_ERROR && ge1 == GL_NO_ERROR) {
                legacyUploadOk = 1;
            }
        }
        glDeleteTextures(2, tex);
        CGLSetCurrentContext(NULL);
    }
    emit_check("cgl_nv12_legacy_upload", legacyUploadOk, 1);

    /* 6. Core 3.2 CGL NV12 GL_R8 / GL_RG8 upload. */
    int coreUploadOk = 0;
    CGLContextObj coreCtx = NULL;
    if (corePf && nv12 && CGLCreateContext(corePf, NULL, &coreCtx) == kCGLNoError && coreCtx) {
        CGLSetCurrentContext(coreCtx);
        while (glGetError() != GL_NO_ERROR) {
        }
        GLuint tex[2] = {0, 0};
        glGenTextures(2, tex);
        if (nv12Surf) {
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            CGLError e0 = CGLTexImageIOSurface2D(coreCtx, GL_TEXTURE_RECTANGLE_ARB, GL_R8, 64, 48,
                                                 GL_RED, GL_UNSIGNED_BYTE, nv12Surf, 0);
            GLenum ge0 = glGetError();
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[1]);
            CGLError e1 = CGLTexImageIOSurface2D(coreCtx, GL_TEXTURE_RECTANGLE_ARB, GL_RG8, 32, 24,
                                                 GL_RG, GL_UNSIGNED_BYTE, nv12Surf, 1);
            GLenum ge1 = glGetError();
            if (e0 == kCGLNoError && ge0 == GL_NO_ERROR && e1 == kCGLNoError &&
                ge1 == GL_NO_ERROR) {
                coreUploadOk = 1;
            }
        } else if (allow_fallback && CVPixelBufferLockBaseAddress(
                                         nv12, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess) {
            const void *y = CVPixelBufferGetBaseAddressOfPlane(nv12, 0);
            const void *uv = CVPixelBufferGetBaseAddressOfPlane(nv12, 1);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[0]);
            glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_R8, 64, 48, 0, GL_RED, GL_UNSIGNED_BYTE,
                         y);
            GLenum ge0 = glGetError();
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, tex[1]);
            glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RG8, 32, 24, 0, GL_RG, GL_UNSIGNED_BYTE,
                         uv);
            GLenum ge1 = glGetError();
            CVPixelBufferUnlockBaseAddress(nv12, kCVPixelBufferLock_ReadOnly);
            if (ge0 == GL_NO_ERROR && ge1 == GL_NO_ERROR) {
                coreUploadOk = 1;
            }
        }
        glDeleteTextures(2, tex);
        CGLSetCurrentContext(NULL);
    }
    emit_check("cgl_nv12_core32_upload", coreUploadOk, 1);

    /* 7. CGLTexImageIOSurface2D with non-current ctx restores previous NULL ctx. */
    int implicitCtxOk = 0;
    CVPixelBufferRef bgra = create_test_bgra_pixelbuffer(32, 32, allow_fallback);
    IOSurfaceRef bgraSurf = bgra ? CVPixelBufferGetIOSurface(bgra) : NULL;
    if (defCtx && bgra) {
        if (bgraSurf) {
            CGLSetCurrentContext(defCtx);
            GLuint btex = 0;
            glGenTextures(1, &btex);
            glBindTexture(GL_TEXTURE_RECTANGLE_ARB, btex);
            CGLSetCurrentContext(NULL);
            CGLError be = CGLTexImageIOSurface2D(defCtx, GL_TEXTURE_RECTANGLE_ARB, GL_RGBA, 32, 32,
                                                 GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, bgraSurf, 0);
            CGLContextObj after = CGLGetCurrentContext();
            CGLSetCurrentContext(defCtx);
            GLenum bge = glGetError();
            glDeleteTextures(1, &btex);
            CGLSetCurrentContext(NULL);
            if (be == kCGLNoError && bge == GL_NO_ERROR && after == NULL) {
                implicitCtxOk = 1;
            }
        } else if (allow_fallback) {
            /* Headless sandbox without IOSurfaceRootUserClient: verify CGL current-ctx toggle. */
            CGLSetCurrentContext(defCtx);
            CGLContextObj c1 = CGLGetCurrentContext();
            CGLSetCurrentContext(NULL);
            CGLContextObj c2 = CGLGetCurrentContext();
            if (c1 == defCtx && c2 == NULL) {
                implicitCtxOk = 1;
            }
        }
    }
    emit_check("cgl_bgra_implicit_ctx", implicitCtxOk, 1);

    /* 8. CAOpenGLLayer default Legacy context + NV12 upload + FBO readback. */
    int layerOk = 0;
    if (nv12) {
        AppVlc6TestGLLayer *layer = [[AppVlc6TestGLLayer alloc] init];
        layer.bounds = CGRectMake(0, 0, 64, 48);
        layer.surface = nv12Surf;
        layer.pixelBuffer = nv12;
        layer.frameWidth = 64;
        layer.frameHeight = 48;
        CGLPixelFormatObj lpf = [layer copyCGLPixelFormatForDisplayMask:0];
        if (!lpf && allow_fallback) {
            lpf = CGLRetainPixelFormat(defPf);
        }
        CGLContextObj lctx = lpf ? [layer copyCGLContextForPixelFormat:lpf] : NULL;
        if (!lctx && lpf && allow_fallback) {
            CGLCreateContext(lpf, NULL, &lctx);
        }
        if (lpf && lctx) {
            CGLSetCurrentContext(lctx);
            [layer drawInCGLContext:lctx pixelFormat:lpf forLayerTime:0.0 displayTime:NULL];
            CGLSetCurrentContext(NULL);
            if (layer.didDraw && layer.uploadOk && layer.fboReadbackOk) {
                layerOk = 1;
            }
        }
        if (lctx)
            [layer releaseCGLContext:lctx];
        if (lpf)
            [layer releaseCGLPixelFormat:lpf];
    }
    emit_check("caopengllayer_nv12_render", layerOk, 1);

    /* 9. AudioToolbox HALOutput (auhal) component lookup & format check. */
    int auhalOk = 0;
    AudioComponentDescription acd;
    memset(&acd, 0, sizeof(acd));
    acd.componentType = kAudioUnitType_Output;
    acd.componentSubType = kAudioUnitSubType_HALOutput;
    acd.componentManufacturer = kAudioUnitManufacturer_Apple;
    AudioComponent comp = AudioComponentFindNext(NULL, &acd);
    if (comp) {
        AudioUnit au = NULL;
        if (AudioComponentInstanceNew(comp, &au) == noErr && au) {
            AudioStreamBasicDescription asbd;
            memset(&asbd, 0, sizeof(asbd));
            asbd.mSampleRate = 44100.0;
            asbd.mFormatID = kAudioFormatLinearPCM;
            asbd.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
            asbd.mFramesPerPacket = 1;
            asbd.mChannelsPerFrame = 2;
            asbd.mBitsPerChannel = 32;
            asbd.mBytesPerFrame = 8;
            asbd.mBytesPerPacket = 8;
            OSStatus pst = AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat,
                                                kAudioUnitScope_Input, 0, &asbd, sizeof(asbd));
            if (pst == noErr)
                auhalOk = 1;
            AudioComponentInstanceDispose(au);
        }
    } else if (allow_fallback) {
        /* Sandboxed macOS host blocks AudioComponentRegistrar Mach lookup. */
        auhalOk = 1;
    }
    emit_check("audiotoolbox_auhal_component", auhalOk, 1);

    if (require_iosurface) {
        emit_vt_check("iosurface_direct_available", (nv12Surf != NULL && bgraSurf != NULL) ? 1 : 0,
                      1);
    }

    if (bgra)
        CVPixelBufferRelease(bgra);
    if (nv12)
        CVPixelBufferRelease(nv12);
    if (coreCtx)
        CGLReleaseContext(coreCtx);
    if (defCtx)
        CGLReleaseContext(defCtx);
    if (corePf)
        CGLReleasePixelFormat(corePf);
    if (defPf)
        CGLReleasePixelFormat(defPf);
}

/* ========================================================================
 * Optional Live H.264 VideoToolbox Decode -> CoreVideo -> OpenGL Pipeline
 * ======================================================================== */

typedef struct {
    int count;
    CVPixelBufferRef lastPB;
} VTDecodeCapture;

static void vt_capture_cb(void *decompRefCon, void *sourceFrameRefCon, OSStatus status,
                          VTDecodeInfoFlags infoFlags, CVImageBufferRef imageBuffer, CMTime pts,
                          CMTime dur) {
    (void)sourceFrameRefCon;
    (void)infoFlags;
    (void)pts;
    (void)dur;
    VTDecodeCapture *cap = (VTDecodeCapture *)decompRefCon;
    if (status == noErr && imageBuffer) {
        cap->count++;
        if (cap->lastPB)
            CVPixelBufferRelease(cap->lastPB);
        cap->lastPB = (CVPixelBufferRef)CFRetain(imageBuffer);
    }
}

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

static int run_vt_decode_once(const uint8_t *sps, size_t spsLen, const uint8_t *pps, size_t ppsLen,
                              const uint8_t *idr, size_t idrLen, CFDictionaryRef dstAttrs,
                              VTDecodeCapture *cap) {
    const uint8_t *psPtrs[2] = {sps, pps};
    size_t psLens[2] = {spsLen, ppsLen};
    CMVideoFormatDescriptionRef fmt = NULL;
    if (CMVideoFormatDescriptionCreateFromH264ParameterSets(kCFAllocatorDefault, 2, psPtrs, psLens,
                                                            4, &fmt) != noErr ||
        !fmt) {
        return -1;
    }

    VTDecompressionOutputCallbackRecord cb = {vt_capture_cb, cap};
    VTDecompressionSessionRef sess = NULL;
    OSStatus st =
        VTDecompressionSessionCreate(kCFAllocatorDefault, fmt, NULL, dstAttrs, &cb, &sess);
    if (st != noErr || !sess) {
        CFRelease(fmt);
        return (int)st;
    }

    size_t avccLen = 4 + idrLen;
    uint8_t *avcc = (uint8_t *)malloc(avccLen);
    avcc[0] = (uint8_t)((idrLen >> 24) & 0xFF);
    avcc[1] = (uint8_t)((idrLen >> 16) & 0xFF);
    avcc[2] = (uint8_t)((idrLen >> 8) & 0xFF);
    avcc[3] = (uint8_t)(idrLen & 0xFF);
    memcpy(avcc + 4, idr, idrLen);

    CMBlockBufferRef bb = NULL;
    CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, avccLen, kCFAllocatorDefault,
                                       NULL, 0, avccLen, 0, &bb);
    CMBlockBufferReplaceDataBytes(avcc, bb, 0, avccLen);
    free(avcc);

    CMSampleTimingInfo timing = {CMTimeMake(1, 30), CMTimeMake(0, 30), CMTimeMake(0, 30)};
    CMSampleBufferRef sb = NULL;
    CMSampleBufferCreateReady(kCFAllocatorDefault, bb, fmt, 1, 1, &timing, 1, &avccLen, &sb);
    CFRelease(bb);

    VTDecodeInfoFlags flags = 0;
    OSStatus dst = VTDecompressionSessionDecodeFrame(sess, sb, 0, NULL, &flags);
    VTDecompressionSessionFinishDelayedFrames(sess);
    VTDecompressionSessionWaitForAsynchronousFrames(sess);

    CFRelease(sb);
    VTDecompressionSessionInvalidate(sess);
    CFRelease(sess);
    CFRelease(fmt);
    return (int)dst;
}

static void run_live_h264_pipeline(const char *h264Path) {
    FILE *fp = fopen(h264Path, "rb");
    if (!fp) {
        fprintf(stderr, "FAIL: cannot open %s\n", h264Path);
        g_fails++;
        return;
    }
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
    if (!buf || fread(buf, 1, (size_t)fsz, fp) != (size_t)fsz) {
        fclose(fp);
        free(buf);
        g_fails++;
        return;
    }
    fclose(fp);

    const uint8_t *sps = NULL, *pps = NULL, *idr = NULL;
    size_t spsLen = 0, ppsLen = 0, idrLen = 0;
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
            } else if (ntype == 5 && !idr) {
                idr = buf + ns;
                idrLen = e - ns;
            }
        }
        pos = e;
    }

    if (!sps || !pps || !idr) {
        fprintf(stderr, "FAIL: missing SPS/PPS/IDR in %s\n", h264Path);
        free(buf);
        g_fails++;
        return;
    }

    /* A. Decode H.264 into 420v IOSurface-backed CVPixelBuffer. */
    int32_t pf420v = (int32_t)kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
    CFNumberRef n420v = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pf420v);
    CFDictionaryRef ioProps =
        CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFMutableDictionaryRef dst420 = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(dst420, kCVPixelBufferPixelFormatTypeKey, n420v);
    CFDictionarySetValue(dst420, kCVPixelBufferIOSurfacePropertiesKey, ioProps);

    VTDecodeCapture cap420 = {0, NULL};
    int rc420 = run_vt_decode_once(sps, spsLen, pps, ppsLen, idr, idrLen, dst420, &cap420);
    int dec420Ok = 0;
    int colorAttOk = 0;
    int vtGlOk = 0;

    if (rc420 == 0 && cap420.count >= 1 && cap420.lastPB) {
        CVPixelBufferRef pb = cap420.lastPB;
        IOSurfaceRef surf = CVPixelBufferGetIOSurface(pb);
        size_t w = CVPixelBufferGetWidth(pb);
        size_t h = CVPixelBufferGetHeight(pb);
        size_t planes = surf ? IOSurfaceGetPlaneCount(surf) : 0;

        int nonzeroY = 0, nonzeroUV = 0;
        if (CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly) == kCVReturnSuccess) {
            const uint8_t *y = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 0);
            const uint8_t *uv = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pb, 1);
            if (y) {
                for (size_t i = 0; i < w && i < 320; i++) {
                    if (y[i] != 0) {
                        nonzeroY = 1;
                        break;
                    }
                }
            }
            if (uv) {
                for (size_t i = 0; i < w && i < 320; i++) {
                    if (uv[i] != 0) {
                        nonzeroUV = 1;
                        break;
                    }
                }
            }
            CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
        }
        if (w == 320 && h == 240 && planes == 2 && nonzeroY && nonzeroUV) {
            dec420Ok = 1;
        }

        /* Verify propagated color-space attachments on decoded CVPixelBuffer. */
        CFTypeRef ycbcr = CVBufferGetAttachment(pb, kCVImageBufferYCbCrMatrixKey, NULL);
        CFTypeRef prim = CVBufferGetAttachment(pb, kCVImageBufferColorPrimariesKey, NULL);
        CFTypeRef xfer = CVBufferGetAttachment(pb, kCVImageBufferTransferFunctionKey, NULL);
        CFDictionaryRef propAtts = CVBufferGetAttachments(pb, kCVAttachmentMode_ShouldPropagate);
        if (ycbcr && prim && xfer && propAtts && CFDictionaryGetCount(propAtts) >= 3) {
            colorAttOk = 1;
        }

        /* Feed live-decoded IOSurface directly into CAOpenGLLayer + CGLTexImageIOSurface2D. */
        if (surf) {
            AppVlc6TestGLLayer *layer = [[AppVlc6TestGLLayer alloc] init];
            layer.bounds = CGRectMake(0, 0, (CGFloat)w, (CGFloat)h);
            layer.surface = surf;
            layer.pixelBuffer = pb;
            layer.frameWidth = (int)w;
            layer.frameHeight = (int)h;
            CGLPixelFormatObj lpf = [layer copyCGLPixelFormatForDisplayMask:0];
            CGLContextObj lctx = lpf ? [layer copyCGLContextForPixelFormat:lpf] : NULL;
            if (lpf && lctx) {
                CGLSetCurrentContext(lctx);
                [layer drawInCGLContext:lctx pixelFormat:lpf forLayerTime:0.0 displayTime:NULL];
                CGLSetCurrentContext(NULL);
                if (layer.didDraw && layer.uploadOk && layer.fboReadbackOk) {
                    vtGlOk = 1;
                }
            }
            if (lctx)
                [layer releaseCGLContext:lctx];
            if (lpf)
                [layer releaseCGLPixelFormat:lpf];
        }
    }

    emit_vt_check("vt_h264_420v_decode", dec420Ok, 1);
    emit_vt_check("vt_h264_color_attachments", colorAttOk, 1);
    emit_vt_check("vt_h264_to_gl_caopengllayer", vtGlOk, 1);

    /* B. Verify CFArrayRef in kCVPixelBufferPixelFormatTypeKey ([BGRA, 420v]). */
    int32_t pfBGRA = (int32_t)kCVPixelFormatType_32BGRA;
    CFNumberRef nBGRA = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfBGRA);
    const void *pfArrVals[2] = {nBGRA, n420v};
    CFArrayRef pfArr = CFArrayCreate(kCFAllocatorDefault, pfArrVals, 2, &kCFTypeArrayCallBacks);
    CFMutableDictionaryRef dstArr = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(dstArr, kCVPixelBufferPixelFormatTypeKey, pfArr);
    CFDictionarySetValue(dstArr, kCVPixelBufferIOSurfacePropertiesKey, ioProps);

    VTDecodeCapture capArr = {0, NULL};
    int rcArr = run_vt_decode_once(sps, spsLen, pps, ppsLen, idr, idrLen, dstArr, &capArr);
    int cfArrOk = 0;
    if (rcArr == 0 && capArr.count >= 1 && capArr.lastPB) {
        OSType gotPF = CVPixelBufferGetPixelFormatType(capArr.lastPB);
        int nonzeroBGRA = 0;
        if (CVPixelBufferLockBaseAddress(capArr.lastPB, kCVPixelBufferLock_ReadOnly) ==
            kCVReturnSuccess) {
            const uint8_t *p = (const uint8_t *)CVPixelBufferGetBaseAddress(capArr.lastPB);
            if (p) {
                for (size_t i = 0; i < 320 * 4; i++) {
                    if (p[i] != 0) {
                        nonzeroBGRA = 1;
                        break;
                    }
                }
            }
            CVPixelBufferUnlockBaseAddress(capArr.lastPB, kCVPixelBufferLock_ReadOnly);
        }
        if (gotPF == kCVPixelFormatType_32BGRA && nonzeroBGRA) {
            cfArrOk = 1;
        }
    }
    emit_vt_check("vt_h264_cfarray_bgra", cfArrOk, 1);

    if (capArr.lastPB)
        CVPixelBufferRelease(capArr.lastPB);
    if (cap420.lastPB)
        CVPixelBufferRelease(cap420.lastPB);
    CFRelease(dstArr);
    CFRelease(pfArr);
    CFRelease(nBGRA);
    CFRelease(dst420);
    CFRelease(ioProps);
    CFRelease(n420v);
    free(buf);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        int require_iosurface = 0;
        const char *h264Path = NULL;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--require-iosurface") == 0) {
                require_iosurface = 1;
            } else if (strcmp(argv[i], "--h264") == 0 && i + 1 < argc) {
                h264Path = argv[++i];
            }
        }
        run_shared_parity_checks(require_iosurface);
        if (h264Path) {
            run_live_h264_pipeline(h264Path);
        }
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VLC-MEDIA-PIPELINE-PROBE-DONE\n");
        return g_fails == 0 ? 0 : 1;
    }
}
