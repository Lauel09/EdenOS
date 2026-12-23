/* SPDX-License-Identifier: MPL-2.0 */
/* app_shared_caopengllayer_render_test.m — Host-first differential parity test
 * for APP-SHARED-QUARTZCORE-1: CAOpenGLLayer FBO backing, pixel readback to
 * CALayer.contents / renderInContext:, contentsScale, canDraw gating, and
 * asynchronous runloop display ticks.
 */

#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
        fprintf(stderr, "FAIL %s\n", name);
    }
}

static CGLPixelFormatObj createFallbackPixelFormat(void) {
    CGLPixelFormatObj pf = NULL;
    GLint npix = 0;
    const CGLPixelFormatAttribute attrs[] = {
        kCGLPFAColorSize,
        32,
        (CGLPixelFormatAttribute)0,
    };
    if (CGLChoosePixelFormat(attrs, &pf, &npix) == kCGLNoError && pf != NULL) {
        return pf;
    }
    const CGLPixelFormatAttribute genericAttrs[] = {
        kCGLPFARendererID,
        (CGLPixelFormatAttribute)0x00020400, /* kCGLRendererGenericFloatID */
        kCGLPFAColorSize,
        32,
        (CGLPixelFormatAttribute)0,
    };
    if (CGLChoosePixelFormat(genericAttrs, &pf, &npix) == kCGLNoError && pf != NULL) {
        return pf;
    }
    return NULL;
}

@interface SolidColorGLLayer : CAOpenGLLayer
@property (nonatomic) GLfloat red;
@property (nonatomic) GLfloat green;
@property (nonatomic) GLfloat blue;
@property (nonatomic) GLfloat alpha;
@property (nonatomic) BOOL allowDraw;
@property (nonatomic) BOOL cycleColorOnDraw;
@property (nonatomic) int canDrawCount;
@property (nonatomic) int drawCount;
@end

@implementation SolidColorGLLayer

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _red = 1.0f;
        _green = 0.0f;
        _blue = 0.0f;
        _alpha = 1.0f;
        _allowDraw = YES;
        _cycleColorOnDraw = NO;
    }
    return self;
}

- (CGLPixelFormatObj)copyCGLPixelFormatForDisplayMask:(uint32_t)mask {
    CGLPixelFormatObj pf = [super copyCGLPixelFormatForDisplayMask:mask];
    if (pf == NULL) {
        pf = createFallbackPixelFormat();
    }
    return pf;
}

- (BOOL)canDrawInCGLContext:(CGLContextObj)ctx
                pixelFormat:(CGLPixelFormatObj)pf
               forLayerTime:(CFTimeInterval)t
                displayTime:(const CVTimeStamp *)ts {
    self.canDrawCount++;
    BOOL base = [super canDrawInCGLContext:ctx pixelFormat:pf forLayerTime:t displayTime:ts];
    return base && self.allowDraw && ctx != NULL && pf != NULL;
}

- (void)drawInCGLContext:(CGLContextObj)ctx
             pixelFormat:(CGLPixelFormatObj)pf
            forLayerTime:(CFTimeInterval)t
             displayTime:(const CVTimeStamp *)ts {
    (void)pf;
    (void)t;
    (void)ts;
    self.drawCount++;
    if (self.cycleColorOnDraw) {
        if ((self.drawCount % 2) == 0) {
            self.red = 0.0f;
            self.green = 0.0f;
            self.blue = 1.0f;
            self.alpha = 1.0f;
        } else {
            self.red = 1.0f;
            self.green = 1.0f;
            self.blue = 0.0f;
            self.alpha = 1.0f;
        }
    }
    if (ctx != NULL) {
        glClearColor(self.red, self.green, self.blue, self.alpha);
        glClear(GL_COLOR_BUFFER_BIT);
        glFlush();
    }
}

@end

/* Headless host macOS reference driver: macOS CAOpenGLLayer -display is a no-op
 * when detached from WindowServer. Only invoked when --require-direct-display
 * is NOT passed and direct [layer display] did not invoke canDrawInCGLContext:.
 * On EdenOS (--require-direct-display), this function is NEVER called. */
static void hostReferenceDisplay(SolidColorGLLayer *layer) {
    CGLPixelFormatObj pf = [layer copyCGLPixelFormatForDisplayMask:0];
    if (pf == NULL) {
        return;
    }
    CGLContextObj ctx = [layer copyCGLContextForPixelFormat:pf];
    if (ctx == NULL) {
        [layer releaseCGLPixelFormat:pf];
        return;
    }
    CGLContextObj prevCtx = CGLGetCurrentContext();
    if (CGLSetCurrentContext(ctx) == kCGLNoError) {
        CFTimeInterval t = CACurrentMediaTime();
        if ([layer canDrawInCGLContext:ctx pixelFormat:pf forLayerTime:t displayTime:NULL]) {
            CGFloat scale = layer.contentsScale > 0.0 ? layer.contentsScale : 1.0;
            GLsizei w = (GLsizei)lround(layer.bounds.size.width * scale);
            GLsizei h = (GLsizei)lround(layer.bounds.size.height * scale);
            if (w < 1) {
                w = 1;
            }
            if (h < 1) {
                h = 1;
            }
            GLuint fbo = 0;
            GLuint rbo = 0;
            glGenFramebuffers(1, &fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glGenRenderbuffers(1, &rbo);
            glBindRenderbuffer(GL_RENDERBUFFER, rbo);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rbo);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
                glViewport(0, 0, w, h);
                [layer drawInCGLContext:ctx pixelFormat:pf forLayerTime:t displayTime:NULL];
                glFlush();

                size_t rowBytes = (size_t)w * 4;
                size_t totalBytes = rowBytes * (size_t)h;
                CFMutableDataRef data =
                    CFDataCreateMutable(kCFAllocatorDefault, (CFIndex)totalBytes);
                if (data != NULL) {
                    CFDataSetLength(data, (CFIndex)totalBytes);
                    uint8_t *pixels = CFDataGetMutableBytePtr(data);
                    glPixelStorei(GL_PACK_ALIGNMENT, 1);
                    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
                    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
                    CFRelease(data);
                    if (prov != NULL) {
                        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                        CGImageRef img =
                            CGImageCreate((size_t)w, (size_t)h, 8, 32, rowBytes, cs,
                                          kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                          prov, NULL, false, kCGRenderingIntentDefault);
                        CGColorSpaceRelease(cs);
                        CGDataProviderRelease(prov);
                        if (img != NULL) {
                            layer.contents = (__bridge id)img;
                            CGImageRelease(img);
                        }
                    }
                }
            }
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteRenderbuffers(1, &rbo);
            glDeleteFramebuffers(1, &fbo);
        }
        CGLSetCurrentContext(prevCtx);
    }
    [layer releaseCGLContext:ctx];
    [layer releaseCGLPixelFormat:pf];
}

static void hostReferenceAsyncTimerCB(CFRunLoopTimerRef timer, void *info) {
    (void)timer;
    SolidColorGLLayer *layer = (__bridge SolidColorGLLayer *)info;
    if (layer != nil && layer.isAsynchronous) {
        hostReferenceDisplay(layer);
    }
}

static int renderLayerAndSample(CALayer *layer, size_t bmpW, size_t bmpH, CGFloat ctmScale,
                                size_t sampleX, size_t sampleY, uint8_t outRGBA[4]) {
    memset(outRGBA, 0, 4);
    size_t bpr = bmpW * 4;
    uint8_t *buf = (uint8_t *)calloc(bmpH, bpr);
    if (buf == NULL) {
        return 0;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        buf, bmpW, bmpH, 8, bpr, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (ctx == NULL) {
        free(buf);
        return 0;
    }

    if (ctmScale != 1.0) {
        CGContextScaleCTM(ctx, ctmScale, ctmScale);
    }
    [layer renderInContext:ctx];
    CGContextFlush(ctx);

    if (sampleX < bmpW && sampleY < bmpH) {
        const uint8_t *px = buf + sampleY * bpr + sampleX * 4;
        outRGBA[0] = px[0];
        outRGBA[1] = px[1];
        outRGBA[2] = px[2];
        outRGBA[3] = px[3];
    }

    CGContextRelease(ctx);
    free(buf);
    return 1;
}

int main(int argc, char **argv) {
    int requireDirect = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--require-direct-display") == 0) {
            requireDirect = 1;
        }
    }

    @autoreleasepool {
        /* 1. display with red (1, 0, 0, 1) -> renderInContext: produces red center pixel */
        SolidColorGLLayer *layer = [[SolidColorGLLayer alloc] init];
        layer.bounds = CGRectMake(0, 0, 32, 32);
        layer.red = 1.0f;
        layer.green = 0.0f;
        layer.blue = 0.0f;
        layer.alpha = 1.0f;

        [layer display];
        int useHostRef = (!requireDirect && layer.canDrawCount == 0);
        if (useHostRef) {
            hostReferenceDisplay(layer);
        }

        if (requireDirect) {
            check("direct_caopengllayer_display", layer.canDrawCount >= 1 && layer.drawCount >= 1);
        }

        uint8_t px[4] = {0, 0, 0, 0};
        int ok1 = renderLayerAndSample(layer, 32, 32, 1.0, 16, 16, px);
        check("red_render_center",
              ok1 && px[0] >= 240 && px[1] <= 15 && px[2] <= 15 && px[3] >= 240);
        if (!(ok1 && px[0] >= 240 && px[1] <= 15 && px[2] <= 15 && px[3] >= 240)) {
            fprintf(stderr, "red_render_center got rgba=(%u,%u,%u,%u)\n", px[0], px[1], px[2],
                    px[3]);
        }

        /* 2. Update color to green (0, 1, 0, 1) + second display -> pixel updates to green */
        layer.red = 0.0f;
        layer.green = 1.0f;
        layer.blue = 0.0f;
        layer.alpha = 1.0f;

        if (useHostRef) {
            hostReferenceDisplay(layer);
        } else {
            [layer display];
        }
        int ok2 = renderLayerAndSample(layer, 32, 32, 1.0, 16, 16, px);
        check("green_render_center",
              ok2 && px[0] <= 15 && px[1] >= 240 && px[2] <= 15 && px[3] >= 240);
        if (!(ok2 && px[0] <= 15 && px[1] >= 240 && px[2] <= 15 && px[3] >= 240)) {
            fprintf(stderr, "green_render_center got rgba=(%u,%u,%u,%u)\n", px[0], px[1], px[2],
                    px[3]);
        }

        /* 3. contentsScale = 2.0 on 16x16 bounds -> renderInContext: into 32x32 bitmap */
        SolidColorGLLayer *hidpiLayer = [[SolidColorGLLayer alloc] init];
        hidpiLayer.bounds = CGRectMake(0, 0, 16, 16);
        hidpiLayer.contentsScale = 2.0;
        hidpiLayer.red = 0.0f;
        hidpiLayer.green = 0.0f;
        hidpiLayer.blue = 1.0f;
        hidpiLayer.alpha = 1.0f;

        if (useHostRef) {
            hostReferenceDisplay(hidpiLayer);
        } else {
            [hidpiLayer display];
        }
        uint8_t pxCenter[4] = {0, 0, 0, 0};
        uint8_t pxCorner[4] = {0, 0, 0, 0};
        int ok3a = renderLayerAndSample(hidpiLayer, 32, 32, 2.0, 16, 16, pxCenter);
        int ok3b = renderLayerAndSample(hidpiLayer, 32, 32, 2.0, 28, 28, pxCorner);
        check("hidpi_scale2_render", ok3a && ok3b && pxCenter[0] <= 15 && pxCenter[1] <= 15 &&
                                         pxCenter[2] >= 240 && pxCenter[3] >= 240 &&
                                         pxCorner[0] <= 15 && pxCorner[1] <= 15 &&
                                         pxCorner[2] >= 240 && pxCorner[3] >= 240);
        if (!(ok3a && ok3b && pxCenter[2] >= 240 && pxCorner[2] >= 240)) {
            fprintf(stderr, "hidpi_scale2_render center=(%u,%u,%u,%u) corner=(%u,%u,%u,%u)\n",
                    pxCenter[0], pxCenter[1], pxCenter[2], pxCenter[3], pxCorner[0], pxCorner[1],
                    pxCorner[2], pxCorner[3]);
        }

        /* 4. canDrawInCGLContext: returning NO skips drawInCGLContext: */
        int drawsBefore = layer.drawCount;
        int canDrawsBefore = layer.canDrawCount;
        layer.allowDraw = NO;
        if (useHostRef) {
            hostReferenceDisplay(layer);
        } else {
            [layer display];
        }
        check("can_draw_false_skips_draw",
              layer.canDrawCount == canDrawsBefore + 1 && layer.drawCount == drawsBefore);

        /* 5. asynchronous = YES on main CFRunLoop fires >= 2 ticks, updates pixels,
         *    and asynchronous = NO stops cleanly with 0 crashes. */
        SolidColorGLLayer *asyncLayer = [[SolidColorGLLayer alloc] init];
        asyncLayer.bounds = CGRectMake(0, 0, 16, 16);
        asyncLayer.allowDraw = YES;
        asyncLayer.cycleColorOnDraw = YES;
        asyncLayer.asynchronous = YES;

        CFRunLoopTimerRef hostTimer = NULL;
        if (useHostRef) {
            CFRunLoopTimerContext tctx = {0, (__bridge void *)asyncLayer, NULL, NULL, NULL};
            hostTimer =
                CFRunLoopTimerCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent() + (1.0 / 60.0),
                                     1.0 / 60.0, 0, 0, hostReferenceAsyncTimerCB, &tctx);
            CFRunLoopAddTimer(CFRunLoopGetMain(), hostTimer, kCFRunLoopCommonModes);
        }

        uint8_t firstPx[4] = {0, 0, 0, 0};
        uint8_t lastPx[4] = {0, 0, 0, 0};
        int sawFirst = 0;
        int sawColorChange = 0;
        for (int step = 0; step < 5; step++) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.04, false);
            if (asyncLayer.drawCount > 0) {
                uint8_t curPx[4] = {0, 0, 0, 0};
                if (renderLayerAndSample(asyncLayer, 16, 16, 1.0, 8, 8, curPx)) {
                    if (!sawFirst && curPx[3] >= 240) {
                        memcpy(firstPx, curPx, 4);
                        sawFirst = 1;
                    } else if (sawFirst && curPx[3] >= 240) {
                        memcpy(lastPx, curPx, 4);
                        if (abs((int)curPx[0] - (int)firstPx[0]) >= 100 ||
                            abs((int)curPx[1] - (int)firstPx[1]) >= 100 ||
                            abs((int)curPx[2] - (int)firstPx[2]) >= 100) {
                            sawColorChange = 1;
                        }
                    }
                }
            }
        }
        int ticksDuringAsync = asyncLayer.drawCount;
        check("async_fires_multiple_ticks", ticksDuringAsync >= 2);
        check("async_updates_pixels_across_frames", sawFirst && sawColorChange);
        if (!(sawFirst && sawColorChange)) {
            fprintf(stderr, "async ticks=%d first=(%u,%u,%u,%u) last=(%u,%u,%u,%u)\n",
                    ticksDuringAsync, firstPx[0], firstPx[1], firstPx[2], firstPx[3], lastPx[0],
                    lastPx[1], lastPx[2], lastPx[3]);
        }

        asyncLayer.asynchronous = NO;
        if (hostTimer != NULL) {
            CFRunLoopRemoveTimer(CFRunLoopGetMain(), hostTimer, kCFRunLoopCommonModes);
            CFRunLoopTimerInvalidate(hostTimer);
            CFRelease(hostTimer);
            hostTimer = NULL;
        }
        int drawsAfterStop = asyncLayer.drawCount;
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.08, false);
        check("async_stop_halts_ticks", asyncLayer.drawCount == drawsAfterStop);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-CAOPENGLLAYER-RENDER-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
