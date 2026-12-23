/* SPDX-License-Identifier: MPL-2.0 */

#import <QuartzCore/CAOpenGLLayer.h>
#import <QuartzCore/CABase.h>
#import <OpenGL/gl.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_DEPTH_COMPONENT16
#define GL_DEPTH_COMPONENT16 0x81A5
#endif
#ifndef GL_DEPTH_COMPONENT24
#define GL_DEPTH_COMPONENT24 0x81A6
#endif
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_RENDERBUFFER_BINDING
#define GL_RENDERBUFFER_BINDING 0x8CA7
#endif

static void _caOpenGLLayerAsyncTimerCallback(CFRunLoopTimerRef timer, void *info) {
    (void)timer;
    CAOpenGLLayer *layer = (CAOpenGLLayer *)info;
    if (layer == nil || ![layer isAsynchronous]) {
        return;
    }
    [layer retain];
    [layer display];
    [layer release];
}

@implementation CAOpenGLLayer

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        pthread_mutex_init(&_glLock, NULL);
        _asynchronous = NO;
        _wantsExtendedDynamicRangeContent = NO;
        _inDisplay = NO;
        _colorspace = NULL;
        _pixelFormat = NULL;
        _cglContext = NULL;
        _fboContext = NULL;
        _fbo = 0;
        _colorRbo = 0;
        _depthRbo = 0;
        _fboWidth = 0;
        _fboHeight = 0;
        _asyncTimer = NULL;
    }
    return self;
}

- (void)_destroyFBOInContext:(CGLContextObj)ctx {
    if (ctx == NULL) {
        return;
    }

    GLuint fbo = 0;
    GLuint colorRbo = 0;
    GLuint depthRbo = 0;

    pthread_mutex_lock(&_glLock);
    if (_fboContext == ctx) {
        fbo = _fbo;
        colorRbo = _colorRbo;
        depthRbo = _depthRbo;
        _fbo = 0;
        _colorRbo = 0;
        _depthRbo = 0;
        _fboWidth = 0;
        _fboHeight = 0;
        _fboContext = NULL;
    }
    pthread_mutex_unlock(&_glLock);

    if (fbo == 0 && colorRbo == 0 && depthRbo == 0) {
        return;
    }

    CGLContextObj prevCtx = CGLGetCurrentContext();
    if (CGLSetCurrentContext(ctx) == kCGLNoError) {
        if (fbo != 0) {
            glDeleteFramebuffers(1, &fbo);
        }
        if (colorRbo != 0) {
            glDeleteRenderbuffers(1, &colorRbo);
        }
        if (depthRbo != 0) {
            glDeleteRenderbuffers(1, &depthRbo);
        }
        CGLSetCurrentContext(prevCtx == ctx ? NULL : prevCtx);
    }
}

- (BOOL)_ensureFBOForContext:(CGLContextObj)ctx width:(GLsizei)w height:(GLsizei)h {
    GLuint existingFbo = 0;
    GLuint oldFbo = 0;
    GLuint oldColorRbo = 0;
    GLuint oldDepthRbo = 0;

    pthread_mutex_lock(&_glLock);
    if (_fbo != 0 && _fboContext == ctx && _fboWidth == w && _fboHeight == h) {
        existingFbo = _fbo;
    } else if (_fboContext == ctx) {
        oldFbo = _fbo;
        oldColorRbo = _colorRbo;
        oldDepthRbo = _depthRbo;
        _fbo = 0;
        _colorRbo = 0;
        _depthRbo = 0;
        _fboWidth = 0;
        _fboHeight = 0;
        _fboContext = NULL;
    }
    pthread_mutex_unlock(&_glLock);

    if (existingFbo != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, existingFbo);
        return YES;
    }

    if (oldFbo != 0) {
        glDeleteFramebuffers(1, &oldFbo);
    }
    if (oldColorRbo != 0) {
        glDeleteRenderbuffers(1, &oldColorRbo);
    }
    if (oldDepthRbo != 0) {
        glDeleteRenderbuffers(1, &oldDepthRbo);
    }

    GLint prevRbo = 0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &prevRbo);

    GLuint fbo = 0;
    GLuint colorRbo = 0;
    GLuint depthRbo = 0;

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    glGenRenderbuffers(1, &colorRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, colorRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colorRbo);

    glGenRenderbuffers(1, &depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
    while (glGetError() != GL_NO_ERROR) {
    }
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    if (glGetError() != GL_NO_ERROR) {
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);
        glDeleteRenderbuffers(1, &depthRbo);
        depthRbo = 0;
        status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    }

    glBindRenderbuffer(GL_RENDERBUFFER, (GLuint)prevRbo);

    if (status != GL_FRAMEBUFFER_COMPLETE || fbo == 0 || colorRbo == 0) {
        if (depthRbo != 0) {
            glDeleteRenderbuffers(1, &depthRbo);
        }
        if (colorRbo != 0) {
            glDeleteRenderbuffers(1, &colorRbo);
        }
        if (fbo != 0) {
            glDeleteFramebuffers(1, &fbo);
        }
        return NO;
    }

    pthread_mutex_lock(&_glLock);
    _fbo = fbo;
    _colorRbo = colorRbo;
    _depthRbo = depthRbo;
    _fboWidth = w;
    _fboHeight = h;
    _fboContext = ctx;
    pthread_mutex_unlock(&_glLock);

    return YES;
}

- (void)_readbackFBOAndUpdateContentsWidth:(GLsizei)w height:(GLsizei)h {
    size_t rowBytes = (size_t)w * 4;
    if (h <= 0 || rowBytes / 4 != (size_t)w || (size_t)h > SIZE_MAX / rowBytes) {
        return;
    }
    size_t totalBytes = rowBytes * (size_t)h;

    CFMutableDataRef data = CFDataCreateMutable(kCFAllocatorDefault, (CFIndex)totalBytes);
    if (data == NULL) {
        return;
    }
    CFDataSetLength(data, (CFIndex)totalBytes);
    uint8_t *pixels = CFDataGetMutableBytePtr(data);
    if (pixels == NULL) {
        CFRelease(data);
        return;
    }

    GLint prevPackAlign = 4;
    glGetIntegerv(GL_PACK_ALIGNMENT, &prevPackAlign);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glPixelStorei(GL_PACK_ALIGNMENT, prevPackAlign);

    if (h > 1) {
        uint8_t *tmpRow = (uint8_t *)malloc(rowBytes);
        if (tmpRow == NULL) {
            CFRelease(data);
            return;
        }
        for (size_t y = 0; y < (size_t)h / 2; y++) {
            uint8_t *top = pixels + y * rowBytes;
            uint8_t *bot = pixels + ((size_t)h - 1 - y) * rowBytes;
            memcpy(tmpRow, top, rowBytes);
            memcpy(top, bot, rowBytes);
            memcpy(bot, tmpRow, rowBytes);
        }
        free(tmpRow);
    }

    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    CFRelease(data);
    if (provider == NULL) {
        return;
    }

    CGColorSpaceRef cs = NULL;
    pthread_mutex_lock(&_glLock);
    if (_colorspace != NULL) {
        cs = CGColorSpaceRetain(_colorspace);
    }
    pthread_mutex_unlock(&_glLock);
    if (cs == NULL) {
        cs = CGColorSpaceCreateDeviceRGB();
    }
    if (cs == NULL) {
        CGDataProviderRelease(provider);
        return;
    }

    CGImageRef img = CGImageCreate((size_t)w, (size_t)h, 8, 32, rowBytes, cs,
                                   kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big,
                                   provider, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(cs);
    CGDataProviderRelease(provider);

    if (img != NULL) {
        [self setContents:(id)img];
        CGImageRelease(img);
    }
}

- (void)dealloc {
    CFRunLoopTimerRef timer = NULL;
    CGLContextObj ctx = NULL;
    CGLPixelFormatObj pf = NULL;
    CGColorSpaceRef cs = NULL;

    pthread_mutex_lock(&_glLock);
    _asynchronous = NO;
    timer = _asyncTimer;
    _asyncTimer = NULL;
    ctx = _cglContext;
    _cglContext = NULL;
    pf = _pixelFormat;
    _pixelFormat = NULL;
    cs = _colorspace;
    _colorspace = NULL;
    pthread_mutex_unlock(&_glLock);

    if (timer != NULL) {
        CFRunLoopRemoveTimer(CFRunLoopGetMain(), timer, kCFRunLoopCommonModes);
        CFRunLoopTimerInvalidate(timer);
        CFRelease(timer);
    }

    if (ctx != NULL) {
        [self _destroyFBOInContext:ctx];
        [self releaseCGLContext:ctx];
    }
    if (pf != NULL) {
        [self releaseCGLPixelFormat:pf];
    }
    if (cs != NULL) {
        CGColorSpaceRelease(cs);
    }

    pthread_mutex_destroy(&_glLock);
    [super dealloc];
}

- (BOOL)isAsynchronous {
    pthread_mutex_lock(&_glLock);
    BOOL value = _asynchronous;
    pthread_mutex_unlock(&_glLock);
    return value;
}

- (void)setAsynchronous:(BOOL)asynchronous {
    BOOL flag = asynchronous ? YES : NO;
    CFRunLoopTimerRef timerToSchedule = NULL;
    CFRunLoopTimerRef timerToInvalidate = NULL;

    pthread_mutex_lock(&_glLock);
    if (_asynchronous == flag) {
        pthread_mutex_unlock(&_glLock);
        return;
    }
    _asynchronous = flag;
    if (flag) {
        if (_asyncTimer == NULL) {
            CFRunLoopTimerContext timerCtx = {0, self, NULL, NULL, NULL};
            CFTimeInterval interval = 1.0 / 60.0;
            _asyncTimer = CFRunLoopTimerCreate(kCFAllocatorDefault,
                                               CFAbsoluteTimeGetCurrent() + interval,
                                               interval,
                                               0,
                                               0,
                                               _caOpenGLLayerAsyncTimerCallback,
                                               &timerCtx);
            if (_asyncTimer != NULL) {
                timerToSchedule = (CFRunLoopTimerRef)CFRetain(_asyncTimer);
            }
        }
    } else {
        timerToInvalidate = _asyncTimer;
        _asyncTimer = NULL;
    }
    pthread_mutex_unlock(&_glLock);

    if (timerToSchedule != NULL) {
        CFRunLoopAddTimer(CFRunLoopGetMain(), timerToSchedule, kCFRunLoopCommonModes);
        CFRelease(timerToSchedule);
    }
    if (timerToInvalidate != NULL) {
        CFRunLoopRemoveTimer(CFRunLoopGetMain(), timerToInvalidate, kCFRunLoopCommonModes);
        CFRunLoopTimerInvalidate(timerToInvalidate);
        CFRelease(timerToInvalidate);
    }
}

- (CGColorSpaceRef)colorspace {
    pthread_mutex_lock(&_glLock);
    CGColorSpaceRef value = _colorspace;
    pthread_mutex_unlock(&_glLock);
    return value;
}

- (void)setColorspace:(CGColorSpaceRef)colorspace {
    CGColorSpaceRef oldColorspace = NULL;
    pthread_mutex_lock(&_glLock);
    if (_colorspace != colorspace) {
        if (colorspace != NULL) {
            CGColorSpaceRetain(colorspace);
        }
        oldColorspace = _colorspace;
        _colorspace = colorspace;
    }
    pthread_mutex_unlock(&_glLock);
    if (oldColorspace != NULL) {
        CGColorSpaceRelease(oldColorspace);
    }
}

- (BOOL)wantsExtendedDynamicRangeContent {
    pthread_mutex_lock(&_glLock);
    BOOL value = _wantsExtendedDynamicRangeContent;
    pthread_mutex_unlock(&_glLock);
    return value;
}

- (void)setWantsExtendedDynamicRangeContent:(BOOL)wantsEDR {
    pthread_mutex_lock(&_glLock);
    _wantsExtendedDynamicRangeContent = wantsEDR ? YES : NO;
    pthread_mutex_unlock(&_glLock);
}

- (BOOL)canDrawInCGLContext:(CGLContextObj)ctx
                pixelFormat:(CGLPixelFormatObj)pf
               forLayerTime:(CFTimeInterval)t
                displayTime:(const CVTimeStamp *)ts {
    (void)ctx;
    (void)pf;
    (void)t;
    (void)ts;
    return YES;
}

- (void)drawInCGLContext:(CGLContextObj)ctx
             pixelFormat:(CGLPixelFormatObj)pf
            forLayerTime:(CFTimeInterval)t
             displayTime:(const CVTimeStamp *)ts {
    (void)pf;
    (void)t;
    (void)ts;
    if (ctx != NULL) {
        glFlush();
    }
}

- (CGLPixelFormatObj)copyCGLPixelFormatForDisplayMask:(uint32_t)mask {
    CGLPixelFormatObj pf = NULL;
    GLint npix = 0;

    CGLPixelFormatAttribute attrs[10];
    int idx = 0;
    attrs[idx++] = kCGLPFAAccelerated;
    attrs[idx++] = kCGLPFANoRecovery;
    attrs[idx++] = kCGLPFAColorSize;
    attrs[idx++] = 32;
    if (mask != 0) {
        attrs[idx++] = kCGLPFADisplayMask;
        attrs[idx++] = (CGLPixelFormatAttribute)mask;
    }
    attrs[idx++] = (CGLPixelFormatAttribute)0;

    if (CGLChoosePixelFormat(attrs, &pf, &npix) == kCGLNoError && pf != NULL) {
        return pf;
    }

    const CGLPixelFormatAttribute fallbackAttrs[] = {
        kCGLPFAColorSize, 32,
        (CGLPixelFormatAttribute)0,
    };
    pf = NULL;
    npix = 0;
    if (CGLChoosePixelFormat(fallbackAttrs, &pf, &npix) == kCGLNoError && pf != NULL) {
        return pf;
    }

    return NULL;
}

- (void)releaseCGLPixelFormat:(CGLPixelFormatObj)pf {
    if (pf != NULL) {
        CGLReleasePixelFormat(pf);
    }
}

- (CGLContextObj)copyCGLContextForPixelFormat:(CGLPixelFormatObj)pf {
    if (pf == NULL) {
        return NULL;
    }
    CGLContextObj ctx = NULL;
    if (CGLCreateContext(pf, NULL, &ctx) != kCGLNoError) {
        return NULL;
    }
    return ctx;
}

- (void)releaseCGLContext:(CGLContextObj)ctx {
    if (ctx != NULL) {
        [self _destroyFBOInContext:ctx];
        CGLReleaseContext(ctx);
    }
}

- (void)display {
    pthread_mutex_lock(&_glLock);
    if (_inDisplay) {
        pthread_mutex_unlock(&_glLock);
        return;
    }
    _inDisplay = YES;
    pthread_mutex_unlock(&_glLock);

    CGLPixelFormatObj pf = NULL;
    CGLContextObj ctx = NULL;

    pthread_mutex_lock(&_glLock);
    pf = _pixelFormat;
    if (pf != NULL) {
        CGLRetainPixelFormat(pf);
    }
    pthread_mutex_unlock(&_glLock);

    if (pf == NULL) {
        CGLPixelFormatObj createdPF = [self copyCGLPixelFormatForDisplayMask:0];
        if (createdPF == NULL) {
            goto done;
        }
        CGLPixelFormatObj discardPF = NULL;
        pthread_mutex_lock(&_glLock);
        if (_pixelFormat == NULL) {
            _pixelFormat = createdPF;
        } else {
            discardPF = createdPF;
        }
        pf = _pixelFormat;
        if (pf != NULL) {
            CGLRetainPixelFormat(pf);
        }
        pthread_mutex_unlock(&_glLock);

        if (discardPF != NULL) {
            [self releaseCGLPixelFormat:discardPF];
        }
        if (pf == NULL) {
            goto done;
        }
    }

    pthread_mutex_lock(&_glLock);
    ctx = _cglContext;
    if (ctx != NULL) {
        CGLRetainContext(ctx);
    }
    pthread_mutex_unlock(&_glLock);

    if (ctx == NULL) {
        CGLContextObj createdCtx = [self copyCGLContextForPixelFormat:pf];
        if (createdCtx == NULL) {
            goto done;
        }
        CGLContextObj discardCtx = NULL;
        pthread_mutex_lock(&_glLock);
        if (_cglContext == NULL) {
            _cglContext = createdCtx;
        } else {
            discardCtx = createdCtx;
        }
        ctx = _cglContext;
        if (ctx != NULL) {
            CGLRetainContext(ctx);
        }
        pthread_mutex_unlock(&_glLock);

        if (discardCtx != NULL) {
            [self releaseCGLContext:discardCtx];
        }
        if (ctx == NULL) {
            goto done;
        }
    }

    {
        CFTimeInterval layerTime = CACurrentMediaTime();
        CGLContextObj prevCtx = CGLGetCurrentContext();
        if (CGLSetCurrentContext(ctx) == kCGLNoError) {
            if ([self canDrawInCGLContext:ctx pixelFormat:pf forLayerTime:layerTime displayTime:NULL]) {
                CGFloat scale = [self contentsScale];
                if (scale <= 0.0 || !isfinite(scale)) {
                    scale = 1.0;
                }
                CGRect bounds = [self bounds];
                double sw = isfinite(bounds.size.width) ? bounds.size.width * scale : 0.0;
                double sh = isfinite(bounds.size.height) ? bounds.size.height * scale : 0.0;
                long rawW = lround(sw);
                long rawH = lround(sh);
                GLsizei w = (rawW > 0) ? (GLsizei)rawW : 1;
                GLsizei h = (rawH > 0) ? (GLsizei)rawH : 1;

                GLint prevFbo = 0;
                glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);

                if ([self _ensureFBOForContext:ctx width:w height:h]) {
                    glViewport(0, 0, w, h);
                    [self drawInCGLContext:ctx pixelFormat:pf forLayerTime:layerTime displayTime:NULL];
                    glFlush();

                    GLuint fbo = 0;
                    pthread_mutex_lock(&_glLock);
                    if (_fboContext == ctx) {
                        fbo = _fbo;
                    }
                    pthread_mutex_unlock(&_glLock);

                    if (fbo != 0) {
                        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                        [self _readbackFBOAndUpdateContentsWidth:w height:h];
                    }
                }
                glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
            }
            CGLSetCurrentContext(prevCtx);
        }
    }

    _needsDisplay = NO;

done:
    if (ctx != NULL) {
        CGLReleaseContext(ctx);
    }
    if (pf != NULL) {
        CGLReleasePixelFormat(pf);
    }
    pthread_mutex_lock(&_glLock);
    _inDisplay = NO;
    pthread_mutex_unlock(&_glLock);
}

@end
