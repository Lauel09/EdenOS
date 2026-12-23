/* SPDX-License-Identifier: MPL-2.0 */

#import <QuartzCore/CALayer.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreVideo/CVBase.h>
#import <OpenGL/OpenGL.h>
#include <pthread.h>

@interface CAOpenGLLayer : CALayer {
@private
    pthread_mutex_t _glLock;
    BOOL _asynchronous;
    BOOL _wantsExtendedDynamicRangeContent;
    BOOL _inDisplay;
    CGColorSpaceRef _colorspace;
    CGLPixelFormatObj _pixelFormat;
    CGLContextObj _cglContext;
    CGLContextObj _fboContext;
    GLuint _fbo;
    GLuint _colorRbo;
    GLuint _depthRbo;
    GLsizei _fboWidth;
    GLsizei _fboHeight;
    CFRunLoopTimerRef _asyncTimer;
}

@property(getter=isAsynchronous) BOOL asynchronous;
@property CGColorSpaceRef colorspace;
@property BOOL wantsExtendedDynamicRangeContent;

- (BOOL)canDrawInCGLContext:(CGLContextObj)ctx
                pixelFormat:(CGLPixelFormatObj)pf
               forLayerTime:(CFTimeInterval)t
                displayTime:(const CVTimeStamp *)ts;

- (void)drawInCGLContext:(CGLContextObj)ctx
             pixelFormat:(CGLPixelFormatObj)pf
            forLayerTime:(CFTimeInterval)t
             displayTime:(const CVTimeStamp *)ts;

- (CGLPixelFormatObj)copyCGLPixelFormatForDisplayMask:(uint32_t)mask;
- (void)releaseCGLPixelFormat:(CGLPixelFormatObj)pf;

- (CGLContextObj)copyCGLContextForPixelFormat:(CGLPixelFormatObj)pf;
- (void)releaseCGLContext:(CGLContextObj)ctx;

@end
