/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * metal_pacing_sync_test.m - Targeted verification for Issue #540:
 *   1. CAMetalLayer displaySyncEnabled (paced vs uncapped + stale-vblank clamp)
 *   2. CAMetalLayer presentsWithTransaction (CATransaction + GPU completion sync)
 *   3. Tessellation pipeline push-constant range deduplication
 *   4. Cross-process MTLSharedEvent (newSharedEventHandle / newSharedEventWithHandle:)
 *      including GPU encodeSignalEvent: wakeup and creator-exit refcount safety.
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>
#import <IOSurface/IOSurface.h>

#include <eden/EdenDisplayVBlank.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static uint64_t now_ns(void) {
    static mach_timebase_info_data_t tb = { 0, 0 };
    if (tb.denom == 0) {
        mach_timebase_info(&tb);
        if (tb.numer == 0) tb.numer = 1;
        if (tb.denom == 0) tb.denom = 1;
    }
    return (uint64_t)(((__uint128_t)mach_absolute_time() * (__uint128_t)tb.numer) /
                      (__uint128_t)tb.denom);
}

static int g_fails = 0;

static void check(const char *name, BOOL ok, const char *detail) {
    printf("CHECK %s: %s%s%s\n",
           name,
           ok ? "PASS" : "FAIL",
           detail && detail[0] ? " " : "",
           detail ? detail : "");
    fflush(stdout);
    if (!ok) g_fails++;
}

static void testDisplaySyncPacing(id<MTLDevice> dev) {
    /* Set up a fresh 120 Hz (8.333 ms) vblank page if none exists, or publish into it. */
    BOOL createdPage = NO;
    struct stat st;
    if (stat(EDEN_DISPLAY_VBLANK_PATH, &st) != 0) {
        createdPage = YES;
    }
    int fd = open(EDEN_DISPLAY_VBLANK_PATH, O_RDWR | O_CREAT, 0644);
    eden_vblank_page_t *page = NULL;
    if (fd >= 0) {
        if (ftruncate(fd, (off_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE) == 0) {
            void *m = mmap(NULL, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE,
                           PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (m != MAP_FAILED) {
                page = (eden_vblank_page_t *)m;
                eden_vblank_page_init(page, 8333333ULL); /* 120 Hz */
                eden_vblank_page_publish(page, mach_absolute_time(), 8333333ULL);
            }
        }
        close(fd);
    }

    CAMetalLayer *layer = [[CAMetalLayer alloc] init];
    layer.device = dev;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.drawableSize = CGSizeMake(16, 16);

    /* 1a. Paced (displaySyncEnabled = YES) */
    layer.displaySyncEnabled = YES;
    uint64_t t0 = now_ns();
    for (int i = 0; i < 6; i++) {
        @autoreleasepool {
            if (page) eden_vblank_page_publish(page, mach_absolute_time(), 8333333ULL);
            id<CAMetalDrawable> d = [layer nextDrawable];
            [d present];
        }
    }
    uint64_t pacedMs = (now_ns() - t0) / 1000000ULL;

    /* 1b. Uncapped (displaySyncEnabled = NO) */
    layer.displaySyncEnabled = NO;
    uint64_t t1 = now_ns();
    for (int i = 0; i < 6; i++) {
        @autoreleasepool {
            id<CAMetalDrawable> d = [layer nextDrawable];
            [d present];
        }
    }
    uint64_t uncappedMs = (now_ns() - t1) / 1000000ULL;

    /* 1c. Stale vblank clamp (displaySyncEnabled = YES with old timestamp) */
    layer.displaySyncEnabled = YES;
    if (page) {
        eden_vblank_page_publish(page, 1ULL, 8333333ULL);
    }
    uint64_t t2 = now_ns();
    @autoreleasepool {
        id<CAMetalDrawable> d = [layer nextDrawable];
        [d present];
    }
    uint64_t staleMs = (now_ns() - t2) / 1000000ULL;

    char buf[128];
    snprintf(buf, sizeof(buf), "(paced=%llums uncapped=%llums)",
             (unsigned long long)pacedMs, (unsigned long long)uncappedMs);
    check("cametallayer_display_sync_paced_vs_uncapped",
          pacedMs >= 30 && pacedMs <= 250 && uncappedMs < pacedMs, buf);

    snprintf(buf, sizeof(buf), "(stale=%llums)", (unsigned long long)staleMs);
    check("cametallayer_stale_vblank_clamped", staleMs <= 40, buf);

    [layer release];
    if (page) {
        munmap(page, (size_t)EDEN_DISPLAY_VBLANK_PAGE_SIZE);
    }
    if (createdPage) {
        unlink(EDEN_DISPLAY_VBLANK_PATH);
    }
}

static void testPresentsWithTransaction(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    CAMetalLayer *layer = [[CAMetalLayer alloc] init];
    layer.device = dev;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.drawableSize = CGSizeMake(16, 16);
    layer.displaySyncEnabled = NO;
    layer.presentsWithTransaction = YES;

    id initialContents = layer.contents;
    [CATransaction begin];
    id<CAMetalDrawable> drawable = [layer nextDrawable];
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = drawable.texture;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
    rpd.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 1.0, 0.0, 1.0);

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc endEncoding];
    [cb presentDrawable:drawable];
    [cb commit];

    BOOL deferredBeforeCommit = (layer.contents == initialContents);
    [CATransaction commit];

    id committedContents = layer.contents;
    BOOL updatedAfterCommit = (committedContents != nil && committedContents != initialContents);

    BOOL pixelGreen = NO;
    if (updatedAfterCommit) {
        IOSurfaceRef surf = (IOSurfaceRef)committedContents;
        IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL);
        const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t bpr = IOSurfaceGetBytesPerRow(surf);
        if (base && bpr >= 64) {
            const uint8_t *px = base + 8 * bpr + 8 * 4;
            /* BGRA8Unorm green: B=0, G=255, R=0, A=255 */
            pixelGreen = (px[0] == 0 && px[1] == 255 && px[2] == 0 && px[3] == 255);
        }
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
    }

    check("cametallayer_presents_with_transaction_deferred", deferredBeforeCommit, "");
    check("cametallayer_presents_with_transaction_committed_gpu_pixels",
          updatedAfterCommit && pixelGreen, "");
    [layer release];
}

static void testTessellationPushConstants(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    /* 3a. Verify post-tessellation vertex shader with texture_flags compiles via mslc -> Indium */
    NSString *tessSrc = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "struct VOut { float4 pos [[position]]; float4 col; };\n"
        "[[patch(triangle, 3)]]\n"
        "vertex VOut vs_tess(float3 bary [[position_in_patch]], texture2d<float> t [[texture(0)]]) {\n"
        "    VOut o;\n"
        "    o.pos = float4(bary.x * 2.0 - 1.0, bary.y * 2.0 - 1.0, 0.0, 1.0);\n"
        "    o.col = float4(is_null_texture(t) ? 1.0 : 0.0, 0.5, 0.5, 1.0);\n"
        "    return o;\n"
        "}\n"
        "fragment float4 fs_tess(VOut in [[stage_in]]) { return in.col; }\n";
    NSError *err = nil;
    id<MTLLibrary> tessLib = [dev newLibraryWithSource:tessSrc options:nil error:&err];
    id<MTLFunction> tessFn = tessLib ? [tessLib newFunctionWithName:@"vs_tess"] : nil;
    check("tessellation_post_vertex_compile", tessLib != nil && tessFn != nil,
          tessLib ? "" : (err ? [[err localizedDescription] UTF8String] : "COMPILE_FAIL"));

    /* 3b. Verify merged per-stage push constants (texture_flags + storage_mip_counts + drawParameters) */
    NSString *mergedSrc = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "struct VOut { float4 pos [[position]]; float4 col; };\n"
        "vertex VOut vs_merged(uint vid [[vertex_id]], uint bv [[base_vertex]], uint bi [[base_instance]],\n"
        "                      texture2d<float> t0 [[texture(0)]],\n"
        "                      texture2d<float, access::write> t1 [[texture(1)]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    VOut o;\n"
        "    o.pos = float4(pos[vid - bv], 0.0, 1.0);\n"
        "    float r = float(bv * 30u) / 255.0;\n"
        "    float g = is_null_texture(t0) ? 1.0 : 0.0;\n"
        "    float b = float(t1.get_num_mip_levels() * 40u) / 255.0;\n"
        "    o.col = float4(r, g, b, 1.0);\n"
        "    return o;\n"
        "}\n"
        "fragment float4 fs_merged(VOut in [[stage_in]]) { return in.col; }\n";
    id<MTLLibrary> mLib = [dev newLibraryWithSource:mergedSrc options:nil error:&err];
    if (!mLib) {
        check("merged_push_constant_ranges", NO, "COMPILE_FAIL");
        return;
    }
    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [mLib newFunctionWithName:@"vs_merged"];
    pd.fragmentFunction = [mLib newFunctionWithName:@"fs_merged"];
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    [pd release];
    if (!pso) {
        check("merged_push_constant_ranges", NO, "PSO_FAIL");
        return;
    }

    MTLTextureDescriptor *rtDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                      width:8 height:8 mipmapped:NO];
    rtDesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    rtDesc.storageMode = MTLStorageModeShared;
    id<MTLTexture> rt = [dev newTextureWithDescriptor:rtDesc];

    MTLTextureDescriptor *mipDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                       width:8 height:8 mipmapped:YES];
    mipDesc.usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead;
    mipDesc.storageMode = MTLStorageModeShared;
    id<MTLTexture> mipTex = [dev newTextureWithDescriptor:mipDesc];

    uint16_t idx[3] = { 0, 1, 2 };
    id<MTLBuffer> ibuf = [dev newBufferWithBytes:idx length:sizeof(idx) options:MTLResourceStorageModeShared];
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = rt;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc setVertexTexture:nil atIndex:0];
    [enc setVertexTexture:mipTex atIndex:1];
    [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                    indexCount:3
                     indexType:MTLIndexTypeUInt16
                   indexBuffer:ibuf
             indexBufferOffset:0
                 instanceCount:1
                    baseVertex:3
                  baseInstance:2];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t px[4] = {0};
    [rt getBytes:px bytesPerRow:8 * 4 fromRegion:MTLRegionMake2D(4, 4, 1, 1) mipmapLevel:0];
    /* BGRA8Unorm: B=160 (4*40), G=255 (is_null_texture), R=90 (3*30), A=255 */
    BOOL ok = (px[0] == 160 && px[1] == 255 && px[2] == 90 && px[3] == 255);
    char buf[64];
    snprintf(buf, sizeof(buf), "(bgra=%u,%u,%u,%u)", px[0], px[1], px[2], px[3]);
    check("merged_push_constant_ranges", ok, buf);
}

static int runChildWaiter(const char *handlePath, const char *readyPath, const char *donePath) {
    @autoreleasepool {
        NSData *data = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:handlePath]];
        if (!data) {
            fprintf(stderr, "child: failed to read handle file\n");
            return 2;
        }
        NSError *err = nil;
        MTLSharedEventHandle *handle = [NSKeyedUnarchiver unarchivedObjectOfClass:[MTLSharedEventHandle class]
                                                                         fromData:data
                                                                            error:&err];
        if (!handle) {
            fprintf(stderr, "child: failed to unarchive MTLSharedEventHandle\n");
            return 3;
        }
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) return 4;
        id<MTLSharedEvent> ev = [dev newSharedEventWithHandle:handle];
        if (!ev) {
            fprintf(stderr, "child: newSharedEventWithHandle returned nil\n");
            return 5;
        }

        /* Signal readiness to parent so parent can encode GPU signal */
        int rfd = open(readyPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (rfd >= 0) {
            (void)write(rfd, "R", 1);
            close(rfd);
        }

        /* Wait for GPU signal value=2 from parent without polling */
        BOOL ok2 = [ev waitUntilSignaledValue:2 timeoutMS:5000];
        if (!ok2 || ev.signaledValue < 2) {
            fprintf(stderr, "child: wait for value=2 failed (ok=%d val=%llu)\n",
                    ok2, (unsigned long long)ev.signaledValue);
            return 6;
        }

        /* Signal value=3 back to parent */
        ev.signaledValue = 3;

        /* Wait for creator-exit signal value=4 (proving refcount survives creator exit or signal) */
        BOOL ok4 = [ev waitUntilSignaledValue:4 timeoutMS:5000];
        if (!ok4 || ev.signaledValue < 4) {
            fprintf(stderr, "child: wait for value=4 failed\n");
            return 7;
        }

        int dfd = open(donePath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (dfd >= 0) {
            (void)write(dfd, "D", 1);
            close(dfd);
        }
        return 0;
    }
}

static void testCrossProcessSharedEvent(const char *selfPath, id<MTLDevice> dev, id<MTLCommandQueue> q) {
    id<MTLSharedEvent> ev = [dev newSharedEvent];
    ev.label = @"eden-xproc-test";
    MTLSharedEventHandle *handle = [ev newSharedEventHandle];
    if (!handle) {
        check("xproc_shared_event_handle", NO, "newSharedEventHandle=nil");
        return;
    }
    check("xproc_shared_event_handle", [handle.label isEqualToString:@"eden-xproc-test"], "");

    NSError *err = nil;
    NSData *archived = [NSKeyedArchiver archivedDataWithRootObject:handle
                                             requiringSecureCoding:YES
                                                             error:&err];
    if (!archived) {
        check("xproc_shared_event_archive", NO, "archive_failed");
        return;
    }

    char handlePath[128], readyPath[128], donePath[128];
    snprintf(handlePath, sizeof(handlePath), "/tmp/eden_se_handle_%d.bin", (int)getpid());
    snprintf(readyPath, sizeof(readyPath), "/tmp/eden_se_ready_%d.flag", (int)getpid());
    snprintf(donePath, sizeof(donePath), "/tmp/eden_se_done_%d.flag", (int)getpid());
    unlink(readyPath);
    unlink(donePath);

    [archived writeToFile:[NSString stringWithUTF8String:handlePath] atomically:YES];

    pid_t pid = 0;
    char *argv[] = { (char *)selfPath, (char *)"--child", handlePath, readyPath, donePath, NULL };
    int rc = posix_spawn(&pid, selfPath, NULL, NULL, argv, environ);
    if (rc != 0) {
        check("xproc_shared_event_spawn", NO, "posix_spawn_failed");
        unlink(handlePath);
        return;
    }

    /* Wait up to 5s for child to import handle */
    BOOL ready = NO;
    for (int i = 0; i < 500; i++) {
        if (access(readyPath, F_OK) == 0) { ready = YES; break; }
        usleep(10000);
    }
    if (!ready) {
        int st = 0;
        waitpid(pid, &st, 0);
        check("xproc_shared_event_import", NO, "child_not_ready");
        unlink(handlePath);
        return;
    }

    /* Encode GPU signal to value=2 on a command buffer */
    id<MTLCommandBuffer> cb = [q commandBuffer];
    [cb encodeSignalEvent:ev value:2];
    [cb commit];
    [cb waitUntilCompleted];

    /* Wait for child to acknowledge with value=3 */
    BOOL ok3 = [ev waitUntilSignaledValue:3 timeoutMS:5000];
    check("xproc_shared_event_gpu_signal_and_roundtrip", ok3 && ev.signaledValue >= 3, "");

    /* Signal value=4 and immediately release creator's event (creator-release refcount safety) */
    ev.signaledValue = 4;
    ev = nil;

    int status = 0;
    waitpid(pid, &status, 0);
    BOOL childOk = WIFEXITED(status) && WEXITSTATUS(status) == 0 && access(donePath, F_OK) == 0;
    check("xproc_shared_event_creator_release_safe", childOk, "");

    unlink(handlePath);
    unlink(readyPath);
    unlink(donePath);
}

int main(int argc, char **argv) {
    if (argc == 5 && strcmp(argv[1], "--child") == 0) {
        return runChildWaiter(argv[2], argv[3], argv[4]);
    }
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            fprintf(stderr, "No Metal device\n");
            return 1;
        }
        id<MTLCommandQueue> q = [dev newCommandQueue];
        testDisplaySyncPacing(dev);
        testPresentsWithTransaction(dev, q);
        testTessellationPushConstants(dev, q);
        testCrossProcessSharedEvent(argv[0], dev, q);
        printf("METAL-PACING-SYNC-TEST-DONE fails=%d\n", g_fails);
    }
    return g_fails == 0 ? 0 : 1;
}
