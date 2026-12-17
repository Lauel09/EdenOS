/*
 * HB-L6-gpu-probe.m - Guest verification binary for HB-L6-virtio-gpu
 *
 * Linked with unmodified -framework Metal -framework MetalKit -framework IOKit -framework Foundation.
 * Verifies:
 *   1. IOVirtIOGPU & IOVirtIOGPUAccelerator attachment, GET_DISPLAY_INFO,
 *      hardware cursor UPDATE_CURSOR/MOVE_CURSOR.
 *   2. /dev/fb ioctl/mmap 4-quadrant test pattern + flush at initial mode.
 *   3. Dynamic resolution switch to 1920x1080 without rebooting + /dev/fb
 *      geometry update + second test pattern + flush.
 *   4. Metal.framework + MetalKit.framework: MTLCreateSystemDefaultDevice,
 *      MTLCopyAllDevices, MTLCommandQueue, MTLBuffer, MTLTexture,
 *      MTLBlitCommandEncoder (buf->buf, fill, buf->tex->buf), commit & verify.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#include <IOKit/IOKitLib.h>
#include <sys/fbio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    kVirtIOGPUSelectorGetDisplayInfo = 0,
    kVirtIOGPUSelectorSetMode        = 1,
    kVirtIOGPUSelectorFlush          = 2,
    kVirtIOGPUSelectorUpdateCursor   = 3,
    kVirtIOGPUSelectorMoveCursor     = 4,
    kVirtIOGPUSelectorAccelInfo      = 5,
};

static int draw_quadrants(uint32_t *fb, uint32_t w, uint32_t h, uint32_t strideBytes) {
    uint32_t stridePx = strideBytes / 4;
    for (uint32_t y = 0; y < h; y++) {
        uint32_t *row = fb + y * stridePx;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t c;
            if (y < h / 2 && x < w / 2)       c = 0xFFFF0000u; /* Red */
            else if (y < h / 2 && x >= w / 2) c = 0xFF00FF00u; /* Green */
            else if (y >= h / 2 && x < w / 2) c = 0xFF0000FFu; /* Blue */
            else                              c = 0xFFFFFF00u; /* Yellow */
            row[x] = c;
        }
    }
    return 0;
}

static int draw_split_magenta_cyan(uint32_t *fb, uint32_t w, uint32_t h, uint32_t strideBytes) {
    uint32_t stridePx = strideBytes / 4;
    for (uint32_t y = 0; y < h; y++) {
        uint32_t *row = fb + y * stridePx;
        for (uint32_t x = 0; x < w; x++) {
            row[x] = (x < w / 2) ? 0xFFFF00FFu : 0xFF00FFFFu; /* Magenta / Cyan */
        }
    }
    return 0;
}

static int test_metal_stack(void) {
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            fprintf(stderr, "METAL-FAIL: MTLCreateSystemDefaultDevice returned nil\n");
            return 1;
        }
        NSArray<id<MTLDevice>> *all = MTLCopyAllDevices();
        if (!all || [all count] < 1) {
            fprintf(stderr, "METAL-FAIL: MTLCopyAllDevices empty\n");
            return 1;
        }
        printf("GPU-METAL-DEVICE name=\"%s\" count=%lu unified=%d\n",
               [[dev name] UTF8String], (unsigned long)[all count],
               [dev hasUnifiedMemory] ? 1 : 0);

        id<MTLCommandQueue> queue = [dev newCommandQueue];
        if (!queue) {
            fprintf(stderr, "METAL-FAIL: newCommandQueue returned nil\n");
            return 1;
        }

        const NSUInteger bufLen = 64 * 64 * 4;
        id<MTLBuffer> srcBuf = [dev newBufferWithLength:bufLen options:MTLResourceStorageModeShared];
        id<MTLBuffer> dstBuf = [dev newBufferWithLength:bufLen options:MTLResourceStorageModeShared];
        id<MTLBuffer> rbBuf  = [dev newBufferWithLength:bufLen options:MTLResourceStorageModeShared];
        if (!srcBuf || !dstBuf || !rbBuf) {
            fprintf(stderr, "METAL-FAIL: buffer allocation failed\n");
            return 1;
        }

        uint8_t *sp = (uint8_t *)[srcBuf contents];
        for (NSUInteger i = 0; i < bufLen; i++)
            sp[i] = (uint8_t)((i * 37u + 13u) & 0xFFu);

        MTLTextureDescriptor *td =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                               width:64
                                                              height:64
                                                           mipmapped:NO];
        id<MTLTexture> tex = [dev newTextureWithDescriptor:td];
        if (!tex || tex.width != 64 || tex.height != 64) {
            fprintf(stderr, "METAL-FAIL: newTextureWithDescriptor failed\n");
            return 1;
        }

        __block int completedFlag = 0;
        id<MTLCommandBuffer> cb = [queue commandBuffer];
        [cb addCompletedHandler:^(id<MTLCommandBuffer> b) {
            if (b.status == MTLCommandBufferStatusCompleted)
                completedFlag = 1;
        }];

        id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
        [blit copyFromBuffer:srcBuf sourceOffset:0 toBuffer:dstBuf destinationOffset:0 size:bufLen];
        [blit fillBuffer:dstBuf range:NSMakeRange(0, 64) value:0x5A];
        [blit copyFromBuffer:srcBuf
                sourceOffset:0
           sourceBytesPerRow:64 * 4
         sourceBytesPerImage:bufLen
                  sourceSize:MTLSizeMake(64, 64, 1)
                   toTexture:tex
            destinationSlice:0
            destinationLevel:0
           destinationOrigin:MTLOriginMake(0, 0, 0)];
        [blit copyFromTexture:tex
                  sourceSlice:0
                  sourceLevel:0
                 sourceOrigin:MTLOriginMake(0, 0, 0)
                   sourceSize:MTLSizeMake(64, 64, 1)
                     toBuffer:rbBuf
            destinationOffset:0
       destinationBytesPerRow:64 * 4
     destinationBytesPerImage:bufLen];
        [blit endEncoding];

        [cb commit];
        [cb waitUntilCompleted];

        if (!completedFlag || cb.status != MTLCommandBufferStatusCompleted) {
            fprintf(stderr, "METAL-FAIL: command buffer did not complete (status=%lu)\n",
                    (unsigned long)cb.status);
            return 1;
        }

        const uint8_t *dp = (const uint8_t *)[dstBuf contents];
        for (NSUInteger i = 0; i < 64; i++) {
            if (dp[i] != 0x5A) {
                fprintf(stderr, "METAL-FAIL: fillBuffer mismatch at %lu\n", (unsigned long)i);
                return 1;
            }
        }
        if (memcmp(dp + 64, sp + 64, bufLen - 64) != 0) {
            fprintf(stderr, "METAL-FAIL: copyFromBuffer mismatch\n");
            return 1;
        }
        if (memcmp([rbBuf contents], sp, bufLen) != 0) {
            fprintf(stderr, "METAL-FAIL: texture round-trip blit mismatch\n");
            return 1;
        }

        // Verify MetalKit MTKView + MTKTextureLoader
        MTKView *view = [[MTKView alloc] initWithFrame:CGRectMake(0, 0, 128, 128) device:dev];
        MTLRenderPassDescriptor *rpd = [view currentRenderPassDescriptor];
        id<MTLDrawable> drw = [view currentDrawable];
        MTKTextureLoader *loader = [[MTKTextureLoader alloc] initWithDevice:dev];
        NSData *rawData = [NSData dataWithBytes:sp length:16 * 16 * 4];
        id<MTLTexture> loadedTex = [loader newTextureWithData:rawData options:nil error:nil];
        if (!view || !rpd || !drw || !loadedTex || loadedTex.width != 16) {
            fprintf(stderr, "METAL-FAIL: MetalKit MTKView/MTKTextureLoader failed\n");
            return 1;
        }

        [loadedTex release];
        [loader release];
        [view release];
        [tex release];
        [rbBuf release];
        [dstBuf release];
        [srcBuf release];
        [queue release];
        [all release];
        [dev release];

        printf("GPU-METAL-PASS buf_blit=ok tex_roundtrip=ok metalkit=ok\n");
        fflush(stdout);
        return 0;
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);

    // 1. Open IOVirtIOGPU & query display info
    io_service_t gpuSvc = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPU"));
    if (gpuSvc == IO_OBJECT_NULL) {
        fprintf(stderr, "GPU-FAIL: IOVirtIOGPU service not found\n");
        return 1;
    }
    io_connect_t gpuConn = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceOpen(gpuSvc, mach_task_self(), 2, &gpuConn);
    IOObjectRelease(gpuSvc);
    if (kr != KERN_SUCCESS || gpuConn == IO_OBJECT_NULL) {
        fprintf(stderr, "GPU-FAIL: IOServiceOpen(IOVirtIOGPU) failed kr=0x%x\n", kr);
        return 1;
    }

    uint64_t dispOut[7] = {0};
    uint32_t dispCnt = 7;
    kr = IOConnectCallScalarMethod(gpuConn, kVirtIOGPUSelectorGetDisplayInfo,
                                   NULL, 0, dispOut, &dispCnt);
    if (kr != KERN_SUCCESS || dispCnt < 7) {
        fprintf(stderr, "GPU-FAIL: GetDisplayInfo failed kr=0x%x\n", kr);
        return 1;
    }
    printf("GPU-DISP w=%llu h=%llu stride=%llu fmt=%llu virgl=%llu edid=%llu modes=%llu\n",
           dispOut[0], dispOut[1], dispOut[2], dispOut[3],
           dispOut[4], dispOut[5], dispOut[6]);

    // Check IOAccelerator child
    io_service_t accSvc = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPUAccelerator"));
    if (accSvc == IO_OBJECT_NULL) {
        fprintf(stderr, "GPU-FAIL: IOVirtIOGPUAccelerator not found\n");
        return 1;
    }
    io_connect_t accConn = IO_OBJECT_NULL;
    kr = IOServiceOpen(accSvc, mach_task_self(), 0, &accConn);
    IOObjectRelease(accSvc);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "GPU-FAIL: IOServiceOpen(IOVirtIOGPUAccelerator) kr=0x%x\n", kr);
        return 1;
    }
    uint64_t accOut[4] = {0};
    uint32_t accCnt = 4;
    kr = IOConnectCallScalarMethod(accConn, kVirtIOGPUSelectorAccelInfo,
                                   NULL, 0, accOut, &accCnt);
    IOServiceClose(accConn);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "GPU-FAIL: AccelInfo failed kr=0x%x\n", kr);
        return 1;
    }
    printf("GPU-ACCEL virgl=%llu capsets=%llu vram=%llu scanouts=%llu\n",
           accOut[0], accOut[1], accOut[2], accOut[3]);

    // Exercise hardware cursor UPDATE_CURSOR + MOVE_CURSOR on cursorq
    uint64_t curIn[5] = { 100, 100, 0, 0, 1 };
    if (IOConnectCallScalarMethod(gpuConn, kVirtIOGPUSelectorUpdateCursor,
                                  curIn, 5, NULL, NULL) != KERN_SUCCESS) {
        fprintf(stderr, "GPU-FAIL: UpdateCursor failed\n");
        return 1;
    }
    uint64_t movIn[2] = { 240, 180 };
    if (IOConnectCallScalarMethod(gpuConn, kVirtIOGPUSelectorMoveCursor,
                                  movIn, 2, NULL, NULL) != KERN_SUCCESS) {
        fprintf(stderr, "GPU-FAIL: MoveCursor failed\n");
        return 1;
    }
    // Hide cursor before screendump pixel check
    uint64_t hideIn[5] = { 0, 0, 0, 0, 0 };
    IOConnectCallScalarMethod(gpuConn, kVirtIOGPUSelectorUpdateCursor,
                              hideIn, 5, NULL, NULL);
    printf("GPU-CURSOR-OK\n");

    // 2. Open /dev/fb, verify initial geometry, draw 4-quadrant test pattern & flush
    int fbfd = open("/dev/fb", O_RDWR);
    if (fbfd < 0) {
        perror("GPU-FAIL: open(/dev/fb)");
        return 1;
    }
    struct fbtype fb;
    int stride = 0;
    if (ioctl(fbfd, FBIOGTYPE, &fb) != 0 || ioctl(fbfd, FBIO_GETLINEWIDTH, &stride) != 0) {
        perror("GPU-FAIL: /dev/fb ioctl");
        return 1;
    }
    printf("GPU-FB1 w=%d h=%d depth=%d stride=%d size=%d\n",
           fb.fb_width, fb.fb_height, fb.fb_depth, stride, fb.fb_size);

    size_t mapSize = (size_t)fb.fb_size;
    void *fbPtr = mmap(NULL, mapSize, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
    if (fbPtr == MAP_FAILED) {
        perror("GPU-FAIL: mmap(/dev/fb) mode1");
        return 1;
    }
    draw_quadrants((uint32_t *)fbPtr, (uint32_t)fb.fb_width, (uint32_t)fb.fb_height, (uint32_t)stride);
    uint64_t fl1[4] = { 0, 0, (uint64_t)fb.fb_width, (uint64_t)fb.fb_height };
    if (IOConnectCallScalarMethod(gpuConn, kVirtIOGPUSelectorFlush, fl1, 4, NULL, NULL) != KERN_SUCCESS) {
        fprintf(stderr, "GPU-FAIL: flush mode1 failed\n");
        return 1;
    }
    printf("GPU-PATTERN1-READY %dx%d\n", fb.fb_width, fb.fb_height);
    fflush(stdout);
    sleep(4); /* Hold frame for host QMP screendump #1 */

    munmap(fbPtr, mapSize);

    // 3. Dynamic resolution switch to 1920x1080 without rebooting
    uint64_t modeIn[2] = { 1920, 1080 };
    uint64_t modeOut[3] = {0};
    uint32_t modeCnt = 3;
    kr = IOConnectCallScalarMethod(gpuConn, kVirtIOGPUSelectorSetMode,
                                   modeIn, 2, modeOut, &modeCnt);
    if (kr != KERN_SUCCESS || modeOut[0] != 1920 || modeOut[1] != 1080) {
        fprintf(stderr, "GPU-FAIL: SetMode 1920x1080 failed kr=0x%x out=%llux%llu\n",
                kr, modeOut[0], modeOut[1]);
        return 1;
    }
    if (ioctl(fbfd, FBIOGTYPE, &fb) != 0 || ioctl(fbfd, FBIO_GETLINEWIDTH, &stride) != 0) {
        perror("GPU-FAIL: /dev/fb ioctl after modeset");
        return 1;
    }
    printf("GPU-FB2 w=%d h=%d depth=%d stride=%d size=%d\n",
           fb.fb_width, fb.fb_height, fb.fb_depth, stride, fb.fb_size);
    if (fb.fb_width != 1920 || fb.fb_height != 1080 || stride != 1920 * 4) {
        fprintf(stderr, "GPU-FAIL: /dev/fb did not update to 1920x1080\n");
        return 1;
    }

    size_t mapSize2 = (size_t)fb.fb_size;
    void *fbPtr2 = mmap(NULL, mapSize2, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
    if (fbPtr2 == MAP_FAILED) {
        perror("GPU-FAIL: mmap(/dev/fb) mode2");
        return 1;
    }
    draw_split_magenta_cyan((uint32_t *)fbPtr2, 1920, 1080, (uint32_t)stride);
    uint64_t fl2[4] = { 0, 0, 1920, 1080 };
    if (IOConnectCallScalarMethod(gpuConn, kVirtIOGPUSelectorFlush, fl2, 4, NULL, NULL) != KERN_SUCCESS) {
        fprintf(stderr, "GPU-FAIL: flush mode2 failed\n");
        return 1;
    }
    printf("GPU-PATTERN2-READY 1920x1080\n");
    fflush(stdout);
    sleep(4); /* Hold frame for host QMP screendump #2 */

    munmap(fbPtr2, mapSize2);
    close(fbfd);
    IOServiceClose(gpuConn);

    // 4. Verify Metal + MetalKit stack
    if (test_metal_stack() != 0)
        return 1;

    printf("HB-L6-GPU-PROBE-PASS\n");
    fflush(stdout);
    return 0;
}
