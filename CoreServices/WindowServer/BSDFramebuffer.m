/*
 * Copyright (C) 2024 Zoe Knox <zoe@ravynsoft.com>
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#import "BSDFramebuffer.h"
#include "a14trace.h"
#include "wsrawlog.h"
#include "WSCompat.h"
#import <sys/types.h>
#import <sys/ipc.h>
#import <sys/shm.h>
#import "rpc.h" // for mode definitions

@implementation BSDFramebuffer

- (id)init
{
    self = [super init];
    _flags = kWSDisplayActive | kWSDisplayOnline | kWSDisplayPrimary | kWSDisplayMain;
    _openGLMask = 0;
    fbfd = -1;
    stride = -1;
    data = NULL;
    size = 0;
    mapSize = 0;
    ctx = NULL;
    ctx2 = NULL;
    return self;
}

- (int)openFramebuffer: (const char *)device
{
    struct fbtype fb;
    A14TRACE("A14WS F1 openFramebuffer %s", device);

    fbfd = open(device, O_RDWR);
    A14TRACE("A14WS F2 open fd=%d errno=%d", fbfd, errno);
    if(fbfd < 0) {
        perror(device);
        return -1;
    }

    if(ioctl(fbfd, FBIOGTYPE, &fb) < 0) {
        perror("FBIOGTYPE");
        close(fbfd);
        return -1;
    }
    A14TRACE("A14WS F3 FBIOGTYPE %dx%d depth %d", fb.fb_width, fb.fb_height, fb.fb_depth);

    /* Geometry is discovered via FBIOGTYPE/FBIO_GETLINEWIDTH; refuse nonsense
     * instead of guessing a fallback size. GOP handoff is always 32bpp. */
    if(fb.fb_width <= 0 || fb.fb_height <= 0 || fb.fb_depth != 32) {
        A14TRACE("A14WS F3bad geometry %dx%d depth %d", fb.fb_width, fb.fb_height, fb.fb_depth);
        close(fbfd);
        return -1;
    }

    if(ioctl(fbfd, FBIO_GETLINEWIDTH, &stride) < 0) {
        perror("FBIO_GETLINEWIDTH");
        close(fbfd);
        return -1;
    }
    A14TRACE("A14WS F4 stride=%d", stride);

    if(stride < fb.fb_width * 4 ||
       (long long)stride * fb.fb_height > 0x3fffffffLL) {
        A14TRACE("A14WS F4bad stride=%d width=%d height=%d", stride, fb.fb_width, fb.fb_height);
        close(fbfd);
        return -1;
    }

    depth = fb.fb_depth;
    width = fb.fb_width;
    height = fb.fb_height;

    _currentMode->width = width;
    _currentMode->height = height;
    _currentMode->depth = depth;
    _currentMode->refresh = 0; // FIXME: can we get this?
    _currentMode->flags = 0;

    CFArrayAppendValue(_allModes, CGDisplayModeRetain(_currentMode));

    size_t pagemask = getpagesize() - 1;
    size = stride * height;
    mapSize = (size + pagemask) & ~pagemask;
    data = mmap(NULL, mapSize, PROT_READ|PROT_WRITE, MAP_SHARED|MAP_NOCORE|MAP_NOSYNC, fbfd, 0);

    if(data == MAP_FAILED) {
        perror("mmap");
        return -1;
    }
    A14TRACE("A14WS F5 mmap ok size=%zu", size);

    /* A14 bring-up: NSLog's date banner crashes in arm64 Foundation, so the
     * draw path reports through the trace helper until that is fixed. */
    A14TRACE("fb geometry: %dx%d depth %d stride %d size %zu", width, height,
             depth, stride, size);

    cs = CGColorSpaceCreateDeviceRGB();
    ctx = [O2Context createWithBytes:NULL width:width height:height 
                bitsPerComponent:8 bytesPerRow:stride colorSpace:(__bridge O2ColorSpaceRef)cs
                bitmapInfo:[self format] releaseCallback:NULL releaseInfo:NULL];
    A14TRACE("A14WS F6 ctx=%p", (__bridge void *)ctx);
    ctxPixels = [[ctx surface] pixelBytes];
    ctx2 = [O2Context createWithBytes:NULL width:width height:height 
            bitsPerComponent:8 bytesPerRow:stride colorSpace:(__bridge O2ColorSpaceRef)cs
            bitmapInfo:[self format] releaseCallback:NULL releaseInfo:NULL];
    A14TRACE("A14WS F7 ctx2=%p", (__bridge void *)ctx2);
    ctx2Pixels = [[ctx2 surface] pixelBytes];
    activeCtx = ctx;
    return 0;
}

- (void)dealloc
{
    [self releaseCapture];
    if(fbfd >= 0) {
        munmap(data, mapSize);
        close(fbfd);
    }
    if(cs)
        CGColorSpaceRelease(cs);
    ctx = nil;
    activeCtx = nil;
    ctx2 = nil;
}

/* Present an offscreen context to the framebuffer. The uncaptured contexts
 * use the fb stride; a captured context is tightly packed (width*4, the
 * CGDirectDisplay contract), so copy per row when strides differ. */
- (void)presentPixels: (void *)pixels srcStride: (int)srcStride
{
    if(srcStride == stride) {
        memcpy(data, pixels, size);
    } else {
        int rowBytes = width * 4;
        for(int y = 0; y < height; ++y)
            memcpy(data + y * stride, (uint8_t *)pixels + y * srcStride, rowBytes);
    }
}

// clear screen. does not swap active buffer
-(void)clear {
    void *pixels = NULL;
    int srcStride = stride;
    if(_captured) {
        pixels = [[captureCtx surface] pixelBytes];
        srcStride = width * 4;
    }
    else
        pixels = ctxPixels;

    O2ContextSetRGBFillColor(activeCtx, 0, 0, 0, 1);
    O2ContextFillRect(activeCtx, (O2Rect)NSMakeRect(0, 0, width, height));
    [self presentPixels:pixels srcStride:srcStride];
}

- (void)draw
{
    void *pixels = 0;
    int srcStride = stride;
    if(_captured) {
        pixels = [[captureCtx surface] pixelBytes];
        srcStride = width * 4;
    }
    else
        pixels = ctxPixels;
    [self presentPixels:pixels srcStride:srcStride]; // FIXME: this is slooowwww
}

/* A0: stage the captured display into the overlay buffer, let the compositor
 * draw the cursor into it, then present.  Previously this method baked in a
 * scaled PNG cursor; that lost its 1px white outline and left a black arrow on
 * a black desktop.  Drawing the cursor in WindowServer keeps it crisp and
 * identical on captured and uncaptured displays. */
- (O2ContextRef)cursorOverlayContext {
    return ctx2;
}

- (void)beginCursorOverlay {
    O2ContextDrawImage(ctx2, NSMakeRect(0,0,width,height), [captureCtx surface]);
}

- (void)presentCursorOverlay {
    [self presentPixels:ctx2Pixels srcStride:stride]; // FIXME: this is slooowwww
}

// return the context for drawing, i.e. the back buffer
- (O2Context *)context
{
    if(_captured)
        return captureCtx;
    else
        return ctx;
}

-(BOOL)capture:(pid_t)pid withOptions:(uint32_t)options {
    if(_captured != 0)
        return NO;

    pthread_mutex_lock(&renderLock);
    _captured = pid;

    int reserved = 6*sizeof(int); // save space for dimensions info
    shmSize = reserved + width * 4 * height; // captured surface is tightly packed
    shmid = shmget([self getDisplayID] ^ random(), shmSize, IPC_CREAT|0666);
    if(shmid == 0)
        return NO;

    uint8_t *p = shmat(shmid, NULL, 0);
    if(!p) {
        shmctl(shmid, IPC_RMID, NULL);
        shmid = 0;
        return NO;
    }

    uint8_t *bufaddr = (p + reserved);
    captureCtx = [[O2Context_builtin alloc] initWithBytes:(void *)bufaddr
                width:width height:height bitsPerComponent:8 bytesPerRow:width*4
                colorSpace:(__bridge O2ColorSpaceRef)cs
                bitmapInfo:[self format] releaseCallback:NULL releaseInfo:NULL];
    activeCtx = captureCtx;
    pthread_mutex_unlock(&renderLock);
    intptr_t *q = (intptr_t *)p;
    q[0] = width;
    q[1] = height;
    q[2] = [self format];
    
    // we ignore the deprecated options and always fill with black
    [self clear];
    return YES;
}

-(void)releaseCapture {
    pthread_mutex_lock(&renderLock);
    _captured = 0;
    activeCtx = ctx;
    if(captureCtx != nil) {
        shmctl(shmid, IPC_RMID, NULL);
        void *buffer = [[captureCtx surface] pixelBytes];
        buffer -= 6*sizeof(int);
        shmdt(buffer);
        shmid = 0;
        shmSize = 0;
    }
    captureCtx = nil;
    pthread_mutex_unlock(&renderLock);
}

/* The framebuffer's CGDirectDisplayID is assigned once by WSDisplay -init
 * (Apple derives it from the I/O registry; ravynOS has a single framebuffer).
 * Return the inherited value so CGMainDisplayID() and the display-list RPCs
 * all report the same stable, non-zero ID. */
- (uint32_t)getDisplayID {
    return [super getDisplayID];
}

// we can't change resolutions without a drm driver so this will always fail
-(BOOL)setMode:(struct CGDisplayMode *)mode {
    return NO;
}

@end
