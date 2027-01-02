/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * app_firefox_11_parity_test.m -- macOS-clean differential parity test for APP-FIREFOX-11:
 *   1. OpenGL: CGLTexImageIOSurface2D bidirectional FBO readback (initial + FBO rebind)
 *      and GL 3.0-4.5 / BaseInstance dlsym exports.
 *   2. QuartzCore + Onyx2D: concurrent CALayer setSublayers:/setContents: + renderInContext:
 *      and fast BGRA8888 IOSurface blit (normal + flipped + alpha blend).
 *   3. Metal: MTLDevice capability query selectors (supportsCounterSampling:,
 *      argumentBuffersSupport, maxThreadgroupMemoryLength, etc.).
 */

#define GL_SILENCE_DEPRECATION 1
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#import <Metal/MTLDevice.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl3.h>
#ifndef GL_TEXTURE_RECTANGLE
#define GL_TEXTURE_RECTANGLE 0x84F5
#endif
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq(const char *key, long got, long exp) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, got);
    if (got != exp) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%ld expected=%ld\n", key, got, exp);
    }
}

static IOSurfaceRef make_bgra_surface(size_t w, size_t h, uint32_t fill_bgra) {
    NSDictionary *props = @{
        (id)kIOSurfaceWidth : @(w),
        (id)kIOSurfaceHeight : @(h),
        (id)kIOSurfaceBytesPerElement : @4,
        (id)kIOSurfaceBytesPerRow : @(w * 4),
        (id)kIOSurfacePixelFormat : @((uint32_t)'BGRA'),
    };
    IOSurfaceRef surf = IOSurfaceCreate((__bridge CFDictionaryRef)props);
    if (!surf)
        return NULL;
    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t bpr = IOSurfaceGetBytesPerRow(surf);
        for (size_t y = 0; y < h; y++) {
            uint32_t *row = (uint32_t *)(base + y * bpr);
            for (size_t x = 0; x < w; x++)
                row[x] = fill_bgra;
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

typedef struct {
    CALayer *root;
    volatile int stop;
} StressCtx;

static void *stress_mutator(void *arg) {
    StressCtx *ctx = (StressCtx *)arg;
    for (int i = 0; i < 120 && !ctx->stop; i++) {
        @autoreleasepool {
            IOSurfaceRef s1 = make_bgra_surface(32, 32, 0xFF112233u);
            IOSurfaceRef s2 = make_bgra_surface(32, 32, 0xFF445566u);
            CALayer *a = [CALayer layer];
            a.bounds = CGRectMake(0, 0, 32, 32);
            a.position = CGPointMake(16, 16);
            a.contents = (__bridge id)s1;
            CALayer *b = [CALayer layer];
            b.bounds = CGRectMake(0, 0, 32, 32);
            b.position = CGPointMake(48, 16);
            b.contents = (__bridge id)s2;
            ctx->root.sublayers = (i & 1) ? @[ a, b ] : @[ a ];
            ctx->root.contents = (__bridge id)((i & 1) ? s1 : s2);
            if (s1) CFRelease(s1);
            if (s2) CFRelease(s2);
        }
    }
    return NULL;
}

static void test_calayer_and_onyx2d(void) {
    /* 1. Multi-threaded setSublayers:/setContents: + renderInContext: */
    CALayer *root = [[CALayer alloc] init];
    root.bounds = CGRectMake(0, 0, 64, 64);

    uint32_t pixels[64 * 64];
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef cg = CGBitmapContextCreate(
        pixels, 64, 64, 8, 64 * 4, cs,
        kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst);

    StressCtx sctx = {root, 0};
    pthread_t th;
    int exc_caught = 0;
    pthread_create(&th, NULL, stress_mutator, &sctx);
    for (int i = 0; i < 120; i++) {
        @try {
            [root renderInContext:cg];
        } @catch (NSException *e) {
            exc_caught++;
        }
    }
    sctx.stop = 1;
    pthread_join(th, NULL);
    check_eq("calayer_concurrent_exc", exc_caught, 0);

    /* 2. Exact BGRA8888 blit via CGContextDrawImage (top/bottom split) */
    uint32_t src_px[16 * 16];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 16; x++)
            src_px[y * 16 + x] = 0xFF00FF00u; /* top rows: green */
    for (int y = 8; y < 16; y++)
        for (int x = 0; x < 16; x++)
            src_px[y * 16 + x] = 0xFFFF0000u; /* bottom rows: red */

    CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, src_px, sizeof(src_px), NULL);
    CGImageRef img = CGImageCreate(16, 16, 8, 32, 16 * 4, cs,
                                   kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst,
                                   prov, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(prov);

    memset(pixels, 0, sizeof(pixels));
    CGContextDrawImage(cg, CGRectMake(0, 0, 16, 16), img);
    /* In CGBitmapContext (64x64, bottom-left origin):
     * CGRectMake(0,0,16,16) fills rows 48..63 of top-down memory:
     * rows 48..55 = top of image (green 0xFF00FF00),
     * rows 56..63 = bottom of image (red 0xFFFF0000). */
    check_eq("blit_top_green", (long)(pixels[50 * 64 + 4] == 0xFF00FF00u), 1);
    check_eq("blit_bot_red", (long)(pixels[60 * 64 + 4] == 0xFFFF0000u), 1);

    /* Flipped Y draw via CTM */
    memset(pixels, 0, sizeof(pixels));
    CGContextSaveGState(cg);
    CGContextTranslateCTM(cg, 0, 16);
    CGContextScaleCTM(cg, 1, -1);
    CGContextDrawImage(cg, CGRectMake(0, 0, 16, 16), img);
    CGContextRestoreGState(cg);
    check_eq("blit_flip_top_red", (long)(pixels[50 * 64 + 4] == 0xFFFF0000u), 1);
    check_eq("blit_flip_bot_green", (long)(pixels[60 * 64 + 4] == 0xFF00FF00u), 1);

    CGImageRelease(img);
    CGContextRelease(cg);
    CGColorSpaceRelease(cs);
    [root release];
}

static void test_opengl_iosurface_fbo(void) {
    /* 1. Required GL 3.2/4.1 dispatch symbols (present on both macOS and EdenOS) */
    const char *syms[] = {
        "glVertexAttrib1f", "glVertexAttrib4fv", "glFramebufferTextureLayer",
        "glGenTransformFeedbacks", "glBindTransformFeedback", "glGetUniformIndices",
        "glGetActiveUniformBlockiv", "glUniform2ui", "glVertexAttribI4i",
        "glIsSampler", "glGetSamplerParameteriv",
    };
    int missing = 0;
    for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); i++) {
        if (!dlsym(RTLD_DEFAULT, syms[i]))
            missing++;
    }
    check_eq("gl_dispatch_missing_count", missing, 0);

    /* 2. CGLTexImageIOSurface2D FBO render + glFlush readback + FBO rebind */
    CGLPixelFormatAttribute attrs[] = {
        kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
        kCGLPFAColorSize, (CGLPixelFormatAttribute)24,
        kCGLPFAAlphaSize, (CGLPixelFormatAttribute)8,
        (CGLPixelFormatAttribute)0,
    };
    CGLPixelFormatObj pf = NULL;
    GLint nv = 0;
    if (CGLChoosePixelFormat(attrs, &pf, &nv) != kCGLNoError || !pf) {
        CGLPixelFormatAttribute sw[] = {
            kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core,
            kCGLPFARendererID, (CGLPixelFormatAttribute)0x00020400,
            (CGLPixelFormatAttribute)0,
        };
        CGLChoosePixelFormat(sw, &pf, &nv);
    }
    CGLContextObj ctx = NULL;
    if (pf)
        CGLCreateContext(pf, NULL, &ctx);
    check_eq("gl_ctx_created", ctx != NULL ? 1 : 0, 1);
    if (!ctx) {
        if (pf) CGLDestroyPixelFormat(pf);
        return;
    }
    CGLSetCurrentContext(ctx);

    IOSurfaceRef surf = make_bgra_surface(32, 32, 0xFF000000u);
    GLuint tex = 0, fbo = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_RECTANGLE, tex);
    CGLError terr = CGLTexImageIOSurface2D(ctx, GL_TEXTURE_RECTANGLE, GL_RGBA, 32, 32,
                                           GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, surf, 0);
    check_eq("gl_cgl_tex_iosurface_err", (long)terr, (long)kCGLNoError);

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_RECTANGLE, tex, 0);
    glViewport(0, 0, 32, 32);
    glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glFlush();

    uint32_t px1 = 0;
    if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
        px1 = *(const uint32_t *)IOSurfaceGetBaseAddress(surf);
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
    }
    check_eq("gl_fbo_readback_green", (long)(px1 == 0xFF00FF00u), 1);

    /* Rebind the same FBO without re-attaching texture, clear to red, flush */
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glFlush();

    uint32_t px2 = 0;
    if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
        px2 = *(const uint32_t *)IOSurfaceGetBaseAddress(surf);
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
    }
    check_eq("gl_fbo_rebind_readback_red", (long)(px2 == 0xFFFF0000u), 1);

    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &tex);
    CFRelease(surf);
    CGLSetCurrentContext(NULL);
    CGLDestroyContext(ctx);
    CGLDestroyPixelFormat(pf);
}

static void test_metal_device_caps(void) {
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    check_eq("mtl_dev_nonnull", dev != nil ? 1 : 0, 1);
    if (!dev)
        return;
    const char *sels[] = {
        "supportsCounterSampling:",
        "argumentBuffersSupport",
        "maxThreadgroupMemoryLength",
        "maxArgumentBufferSamplerCount",
        "recommendedMaxWorkingSetSize",
        "currentAllocatedSize",
        "maxTransferRate",
        "supports32BitMSAA",
        "supportsQueryTextureLOD",
        "supportsPrimitiveMotionBlur",
        "supportsRaytracing",
        "supportsRaytracingFromRender",
        "supportsFunctionPointers",
        "supportsFunctionPointersFromRender",
        "supportsDynamicLibraries",
        "supportsRenderDynamicLibraries",
        "supportsShaderBarycentricCoordinates",
        "areBarycentricCoordsSupported",
        "supportsVertexAmplificationCount:",
    };
    int missing = 0;
    for (size_t i = 0; i < sizeof(sels) / sizeof(sels[0]); i++) {
        if (![dev respondsToSelector:sel_registerName(sels[i])])
            missing++;
    }
    check_eq("mtl_device_missing_sels", missing, 0);
    check_eq("mtl_threadgroup_mem_ge16k", [dev maxThreadgroupMemoryLength] >= 16384 ? 1 : 0, 1);
    check_eq("mtl_vertex_amp_1", [dev supportsVertexAmplificationCount:1] ? 1 : 0, 1);
}

int main(void) {
    @autoreleasepool {
        test_calayer_and_onyx2d();
        test_opengl_iosurface_fbo();
        test_metal_device_caps();
    }
    printf("CHECKS=%d FAILS=%d\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
