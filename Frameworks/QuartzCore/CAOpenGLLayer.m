/* SPDX-License-Identifier: MPL-2.0 */

#import <QuartzCore/CAOpenGLLayer.h>
#import <QuartzCore/CABase.h>

@implementation CAOpenGLLayer

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        pthread_mutex_init(&_glLock, NULL);
        _asynchronous = NO;
        _wantsExtendedDynamicRangeContent = NO;
        _colorspace = NULL;
        _pixelFormat = NULL;
        _cglContext = NULL;
    }
    return self;
}

- (void)dealloc {
    CGLContextObj ctx = NULL;
    CGLPixelFormatObj pf = NULL;
    CGColorSpaceRef cs = NULL;

    pthread_mutex_lock(&_glLock);
    ctx = _cglContext;
    _cglContext = NULL;
    pf = _pixelFormat;
    _pixelFormat = NULL;
    cs = _colorspace;
    _colorspace = NULL;
    pthread_mutex_unlock(&_glLock);

    if (ctx != NULL) {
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
    pthread_mutex_lock(&_glLock);
    _asynchronous = asynchronous ? YES : NO;
    pthread_mutex_unlock(&_glLock);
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
        CGLReleaseContext(ctx);
    }
}

- (void)display {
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
            return;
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
            return;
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
            CGLReleasePixelFormat(pf);
            return;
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
            CGLReleasePixelFormat(pf);
            return;
        }
    }

    CFTimeInterval layerTime = CACurrentMediaTime();
    CGLContextObj prevCtx = CGLGetCurrentContext();
    if (CGLSetCurrentContext(ctx) == kCGLNoError) {
        if ([self canDrawInCGLContext:ctx pixelFormat:pf forLayerTime:layerTime displayTime:NULL]) {
            [self drawInCGLContext:ctx pixelFormat:pf forLayerTime:layerTime displayTime:NULL];
        }
        CGLSetCurrentContext(prevCtx);
    }

    _needsDisplay = NO;
    CGLReleaseContext(ctx);
    CGLReleasePixelFormat(pf);
}

@end
