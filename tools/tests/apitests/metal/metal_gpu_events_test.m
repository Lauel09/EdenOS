// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// Offscreen Metal GPU event synchronization parity test (#364):
// Verifies MTLEvent and MTLSharedEvent cross-queue ordering (50/50 runs each),
// CPU-to-GPU shared event wait, mid-command-buffer signaling, and shared event
// listener notification against macOS host.

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

static id<MTLTexture> makeColorTex(id<MTLDevice> dev, NSUInteger w, NSUInteger h) {
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                 width:w height:h mipmapped:NO];
    d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModeShared;
    return [dev newTextureWithDescriptor:d];
}

static void encodeClear(id<MTLCommandBuffer> cb, id<MTLTexture> tex, double r, double g, double b, double a) {
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = tex;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
    rpd.colorAttachments[0].clearColor = MTLClearColorMake(r, g, b, a);
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc endEncoding];
}

static void readCenterRGBA(id<MTLTexture> tex, uint8_t rgba[4]) {
    uint8_t bgra[4] = {0, 0, 0, 0};
    MTLRegion r = MTLRegionMake2D(tex.width / 2, tex.height / 2, 1, 1);
    [tex getBytes:bgra bytesPerRow:4 fromRegion:r mipmapLevel:0];
    rgba[0] = bgra[2];
    rgba[1] = bgra[1];
    rgba[2] = bgra[0];
    rgba[3] = bgra[3];
}

static void testCrossQueueEvent50(id<MTLDevice> dev, id<MTLCommandQueue> q1, id<MTLCommandQueue> q2, BOOL shared) {
    id<MTLEvent> ev = shared ? (id<MTLEvent>)[dev newSharedEvent] : [dev newEvent];
    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    int ok = 0;
    for (int i = 1; i <= 50; i++) {
        uint64_t val = (uint64_t)i;
        // Queue 2 is committed FIRST and must wait for Queue 1 to signal `val`.
        id<MTLCommandBuffer> cb2 = [q2 commandBuffer];
        [cb2 encodeWaitForEvent:ev value:val];
        encodeClear(cb2, tex, 0.0, shared ? 0.0 : 1.0, shared ? 1.0 : 0.0, 1.0);
        [cb2 commit];

        // Delay Queue 1 so an empty encodeWaitForEvent lets Queue 2 run early
        // and then get overwritten by Queue 1's RED clear.
        usleep(2000);

        id<MTLCommandBuffer> cb1 = [q1 commandBuffer];
        encodeClear(cb1, tex, 1.0, 0.0, 0.0, 1.0);
        [cb1 encodeSignalEvent:ev value:val];
        [cb1 commit];

        [cb1 waitUntilCompleted];
        [cb2 waitUntilCompleted];

        uint8_t px[4];
        readCenterRGBA(tex, px);
        if (shared) {
            if (px[0] == 0 && px[1] == 0 && px[2] == 255 && px[3] == 255) ok++;
        } else {
            if (px[0] == 0 && px[1] == 255 && px[2] == 0 && px[3] == 255) ok++;
        }
    }
    printf("CHECK %s: %d/50\n",
           shared ? "shared_event_cross_queue_50" : "event_cross_queue_50", ok);
}

static void testSharedEventCpuToGpu(id<MTLDevice> dev, id<MTLCommandQueue> q1) {
    id<MTLSharedEvent> se = [dev newSharedEvent];
    id<MTLTexture> tex = makeColorTex(dev, 16, 16);

    // Initialize texture to RED first.
    id<MTLCommandBuffer> initCb = [q1 commandBuffer];
    encodeClear(initCb, tex, 1.0, 0.0, 0.0, 1.0);
    [initCb commit];
    [initCb waitUntilCompleted];

    // Queue 1 waits for CPU to set signaledValue = 10, then clears to CYAN.
    id<MTLCommandBuffer> cb = [q1 commandBuffer];
    [cb encodeWaitForEvent:se value:10];
    encodeClear(cb, tex, 0.0, 1.0, 1.0, 1.0);
    [cb commit];

    usleep(10000);
    uint8_t beforePx[4];
    readCenterRGBA(tex, beforePx);
    BOOL heldBeforeSignal = (beforePx[0] == 255 && beforePx[1] == 0 && beforePx[2] == 0 && beforePx[3] == 255);

    se.signaledValue = 10;
    [cb waitUntilCompleted];

    uint8_t afterPx[4];
    readCenterRGBA(tex, afterPx);
    printf("CHECK shared_event_cpu_to_gpu: held=%d pixel=%u,%u,%u,%u\n",
           heldBeforeSignal ? 1 : 0, afterPx[0], afterPx[1], afterPx[2], afterPx[3]);
}

static void testMidCmdBufSignal(id<MTLDevice> dev, id<MTLCommandQueue> q1, id<MTLCommandQueue> q2) {
    // Queue 1: clear tex1=RED -> signal(1) -> wait(2) -> clear tex2=(64,192,128,255)
    // Queue 2: wait(1) -> blit tex1->tex3 -> signal(2)
    // If encodeSignalEvent only signaled at end of cb1, cb1 and cb2 would deadlock.
    id<MTLEvent> ev = [dev newEvent];
    id<MTLTexture> tex1 = makeColorTex(dev, 16, 16);
    id<MTLTexture> tex2 = makeColorTex(dev, 16, 16);
    id<MTLTexture> tex3 = makeColorTex(dev, 16, 16);

    id<MTLCommandBuffer> initCb = [q1 commandBuffer];
    encodeClear(initCb, tex1, 0.0, 0.0, 0.0, 1.0);
    encodeClear(initCb, tex2, 0.0, 0.0, 0.0, 1.0);
    encodeClear(initCb, tex3, 0.0, 0.0, 0.0, 1.0);
    [initCb commit];
    [initCb waitUntilCompleted];

    id<MTLCommandBuffer> cb1 = [q1 commandBuffer];
    encodeClear(cb1, tex1, 1.0, 0.0, 0.0, 1.0);
    [cb1 encodeSignalEvent:ev value:1];
    [cb1 encodeWaitForEvent:ev value:2];
    encodeClear(cb1, tex2, 64.0/255.0, 192.0/255.0, 128.0/255.0, 1.0);

    id<MTLCommandBuffer> cb2 = [q2 commandBuffer];
    [cb2 encodeWaitForEvent:ev value:1];
    id<MTLBlitCommandEncoder> blit = [cb2 blitCommandEncoder];
    [blit copyFromTexture:tex1 sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
               sourceSize:MTLSizeMake(16, 16, 1)
                toTexture:tex3 destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit endEncoding];
    [cb2 encodeSignalEvent:ev value:2];

    [cb1 commit];
    [cb2 commit];
    [cb1 waitUntilCompleted];
    [cb2 waitUntilCompleted];

    uint8_t p2[4], p3[4];
    readCenterRGBA(tex2, p2);
    readCenterRGBA(tex3, p3);
    printf("CHECK event_mid_cmdbuf_signal: tex2=%u,%u,%u,%u tex3=%u,%u,%u,%u\n",
           p2[0], p2[1], p2[2], p2[3], p3[0], p3[1], p3[2], p3[3]);
}

static void testSharedEventNotify(id<MTLDevice> dev, id<MTLCommandQueue> q1) {
    id<MTLSharedEvent> se = [dev newSharedEvent];
    dispatch_queue_t dq = dispatch_queue_create("eden.metal.event.notify", DISPATCH_QUEUE_SERIAL);
    MTLSharedEventListener *listener = [[MTLSharedEventListener alloc] initWithDispatchQueue:dq];
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block uint64_t gotValue = 0;

    [se notifyListener:listener atValue:42 block:^(id<MTLSharedEvent> event, uint64_t value) {
        (void)event;
        gotValue = value;
        dispatch_semaphore_signal(sem);
    }];

    id<MTLCommandBuffer> cb = [q1 commandBuffer];
    [cb encodeSignalEvent:se value:42];
    [cb commit];
    [cb waitUntilCompleted];

    long timedOut = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
    printf("CHECK shared_event_notify: fired=%d value=%llu\n",
           timedOut == 0 ? 1 : 0, (unsigned long long)gotValue);
}

static void testSameQueueOrder(id<MTLDevice> dev, id<MTLCommandQueue> q1) {
    // cbA waits on E=1 then clears T to RED; cbB (on same q1) copies T into T2.
    // CPU signals E=1 after a delay; T2 must be RED (deferring acquire must not reorder queue).
    id<MTLSharedEvent> se = [dev newSharedEvent];
    id<MTLTexture> tex1 = makeColorTex(dev, 16, 16);
    id<MTLTexture> tex2 = makeColorTex(dev, 16, 16);

    id<MTLCommandBuffer> initCb = [q1 commandBuffer];
    encodeClear(initCb, tex1, 0.0, 0.0, 0.0, 1.0);
    encodeClear(initCb, tex2, 0.0, 0.0, 0.0, 1.0);
    [initCb commit];
    [initCb waitUntilCompleted];

    id<MTLCommandBuffer> cbA = [q1 commandBuffer];
    [cbA encodeWaitForEvent:se value:1];
    encodeClear(cbA, tex1, 1.0, 0.0, 0.0, 1.0);
    [cbA commit];

    id<MTLCommandBuffer> cbB = [q1 commandBuffer];
    id<MTLBlitCommandEncoder> blit = [cbB blitCommandEncoder];
    [blit copyFromTexture:tex1 sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
               sourceSize:MTLSizeMake(16, 16, 1)
                toTexture:tex2 destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit endEncoding];
    [cbB commit];

    usleep(30000);
    se.signaledValue = 1;
    [cbA waitUntilCompleted];
    [cbB waitUntilCompleted];

    uint8_t px[4];
    readCenterRGBA(tex2, px);
    printf("CHECK event_same_queue_order: pixel=%u,%u,%u,%u\n", px[0], px[1], px[2], px[3]);
}

static void testSameTexTwoBatches(id<MTLDevice> dev, id<MTLCommandQueue> q1, id<MTLCommandQueue> q2) {
    // One texture T used in two batches of cb1:
    //   batch 0: read T (initially GREEN) via blit T->snap0, signal(1)
    //   batch 1: wait(2), clear T to BLUE
    // Meanwhile cb2 on q2 waits(1), blits T->midSnap (must still be GREEN), signals(2).
    id<MTLEvent> ev = [dev newEvent];
    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    id<MTLTexture> snap0 = makeColorTex(dev, 16, 16);
    id<MTLTexture> midSnap = makeColorTex(dev, 16, 16);

    id<MTLCommandBuffer> initCb = [q1 commandBuffer];
    encodeClear(initCb, tex, 0.0, 1.0, 0.0, 1.0);
    encodeClear(initCb, snap0, 0.0, 0.0, 0.0, 1.0);
    encodeClear(initCb, midSnap, 0.0, 0.0, 0.0, 1.0);
    [initCb commit];
    [initCb waitUntilCompleted];

    id<MTLCommandBuffer> cb1 = [q1 commandBuffer];
    id<MTLBlitCommandEncoder> b0 = [cb1 blitCommandEncoder];
    [b0 copyFromTexture:tex sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
             sourceSize:MTLSizeMake(16, 16, 1)
              toTexture:snap0 destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
    [b0 endEncoding];
    [cb1 encodeSignalEvent:ev value:1];
    [cb1 encodeWaitForEvent:ev value:2];
    encodeClear(cb1, tex, 0.0, 0.0, 1.0, 1.0);

    id<MTLCommandBuffer> cb2 = [q2 commandBuffer];
    [cb2 encodeWaitForEvent:ev value:1];
    id<MTLBlitCommandEncoder> b1 = [cb2 blitCommandEncoder];
    [b1 copyFromTexture:tex sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
             sourceSize:MTLSizeMake(16, 16, 1)
              toTexture:midSnap destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
    [b1 endEncoding];
    [cb2 encodeSignalEvent:ev value:2];

    [cb1 commit];
    [cb2 commit];
    [cb1 waitUntilCompleted];
    [cb2 waitUntilCompleted];

    uint8_t p0[4], pMid[4], pFinal[4];
    readCenterRGBA(snap0, p0);
    readCenterRGBA(midSnap, pMid);
    readCenterRGBA(tex, pFinal);
    printf("CHECK event_same_tex_two_batches: snap0=%u,%u,%u,%u mid=%u,%u,%u,%u final=%u,%u,%u,%u\n",
           p0[0], p0[1], p0[2], p0[3],
           pMid[0], pMid[1], pMid[2], pMid[3],
           pFinal[0], pFinal[1], pFinal[2], pFinal[3]);
}

static void testComputeWriteAcrossEvent(id<MTLDevice> dev, id<MTLCommandQueue> q1, id<MTLCommandQueue> q2) {
    NSString *msl =
        @"#include <metal_stdlib>\n"
        @"using namespace metal;\n"
        @"kernel void fill_tex(texture2d<float, access::write> outTex [[texture(0)]],\n"
        @"                     uint2 gid [[thread_position_in_grid]]) {\n"
        @"    if (gid.x < outTex.get_width() && gid.y < outTex.get_height()) {\n"
        @"        outTex.write(float4(32.0/255.0, 160.0/255.0, 224.0/255.0, 1.0), gid);\n"
        @"    }\n"
        @"}\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:msl options:nil error:&err];
    if (!lib) {
        printf("CHECK event_compute_write: FAIL lib=%s\n",
               err ? [[err localizedDescription] UTF8String] : "nil");
        return;
    }
    id<MTLFunction> fn = [lib newFunctionWithName:@"fill_tex"];
    id<MTLComputePipelineState> pso = [dev newComputePipelineStateWithFunction:fn error:&err];
    if (!pso) {
        printf("CHECK event_compute_write: FAIL pso=%s\n",
               err ? [[err localizedDescription] UTF8String] : "nil");
        return;
    }

    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                  width:16 height:16 mipmapped:NO];
    td.usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead;
    td.storageMode = MTLStorageModeShared;
    id<MTLTexture> compTex = [dev newTextureWithDescriptor:td];
    id<MTLTexture> outTex = makeColorTex(dev, 16, 16);

    id<MTLCommandBuffer> initCb = [q1 commandBuffer];
    encodeClear(initCb, outTex, 0.0, 0.0, 0.0, 1.0);
    [initCb commit];
    [initCb waitUntilCompleted];

    id<MTLEvent> ev = [dev newEvent];

    // Commit consumer (q2) first so it must wait for q1's compute shader write.
    id<MTLCommandBuffer> cb2 = [q2 commandBuffer];
    [cb2 encodeWaitForEvent:ev value:1];
    id<MTLBlitCommandEncoder> blit = [cb2 blitCommandEncoder];
    [blit copyFromTexture:compTex sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
               sourceSize:MTLSizeMake(16, 16, 1)
                toTexture:outTex destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit endEncoding];
    [cb2 commit];

    usleep(5000);

    id<MTLCommandBuffer> cb1 = [q1 commandBuffer];
    id<MTLComputeCommandEncoder> ce = [cb1 computeCommandEncoder];
    [ce setComputePipelineState:pso];
    [ce setTexture:compTex atIndex:0];
    [ce dispatchThreadgroups:MTLSizeMake(2, 2, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
    [ce endEncoding];
    [cb1 encodeSignalEvent:ev value:1];
    [cb1 commit];

    [cb1 waitUntilCompleted];
    [cb2 waitUntilCompleted];

    uint8_t px[4];
    readCenterRGBA(outTex, px);
    printf("CHECK event_compute_write: pixel=%u,%u,%u,%u\n", px[0], px[1], px[2], px[3]);
}

static void testSharedEventEdgeCases(id<MTLDevice> dev) {
    id<MTLSharedEvent> se = [dev newSharedEvent];

    // 1. Timeout returns NO when target value is never reached.
    BOOL timedOutResult = [se waitUntilSignaledValue:100 timeoutMS:20];

    // 2. Setting signaledValue lower is ignored.
    se.signaledValue = 50;
    se.signaledValue = 10;
    uint64_t afterLower = se.signaledValue;

    // 3. notifyListener fires immediately when value is already reached.
    dispatch_queue_t dq = dispatch_queue_create("eden.metal.event.edge", DISPATCH_QUEUE_SERIAL);
    MTLSharedEventListener *listener = [[MTLSharedEventListener alloc] initWithDispatchQueue:dq];
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block uint64_t immediateVal = 0;
    [se notifyListener:listener atValue:50 block:^(id<MTLSharedEvent> event, uint64_t value) {
        (void)event;
        immediateVal = value;
        dispatch_semaphore_signal(sem);
    }];
    long waitRc = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));

    printf("CHECK shared_event_edge_cases: timeout=%d afterLower=%llu immediate=%d immediateVal=%llu\n",
           timedOutResult ? 1 : 0, (unsigned long long)afterLower,
           waitRc == 0 ? 1 : 0, (unsigned long long)immediateVal);
}

static void testSharedEventFallback(id<MTLDevice> dev, id<MTLCommandQueue> q1) {
    id<MTLSharedEvent> se = [dev newSharedEvent];
    // On EdenOS, construct an EdenMTLSharedEvent with device=nil (no _vkm) to exercise the
    // CPU completed-handler fallback in encodeSignalEvent:value:. On macOS host, use the normal event.
    SEL vkmSel = NSSelectorFromString(@"_edenVkmEvent");
    SEL initDevSel = NSSelectorFromString(@"initWithDevice:");
    if ([se respondsToSelector:vkmSel] && [se respondsToSelector:initDevSel]) {
        id (*initFn)(id, SEL, id) = (id (*)(id, SEL, id))[(NSObject *)se methodForSelector:initDevSel];
        se = initFn([[(NSObject *)se class] alloc], initDevSel, nil);
    }

    id<MTLCommandBuffer> cb = [q1 commandBuffer];
    [cb encodeSignalEvent:se value:7];
    [cb commit];
    [cb waitUntilCompleted];
    printf("CHECK shared_event_fallback: value=%llu\n", (unsigned long long)se.signaledValue);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            fprintf(stderr, "No Metal device\n");
            return 1;
        }
        id<MTLCommandQueue> q1 = [dev newCommandQueue];
        id<MTLCommandQueue> q2 = [dev newCommandQueue];

        testCrossQueueEvent50(dev, q1, q2, NO);
        testCrossQueueEvent50(dev, q1, q2, YES);
        testSharedEventCpuToGpu(dev, q1);
        testMidCmdBufSignal(dev, q1, q2);
        testSharedEventNotify(dev, q1);
        testSameQueueOrder(dev, q1);
        testSameTexTwoBatches(dev, q1, q2);
        testComputeWriteAcrossEvent(dev, q1, q2);
        testSharedEventEdgeCases(dev);
        testSharedEventFallback(dev, q1);

        printf("METAL-GPU-EVENTS-TEST-DONE\n");
    }
    return 0;
}
