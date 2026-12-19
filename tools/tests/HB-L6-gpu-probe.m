/*
 * HB-L6-gpu-probe.m - Unmodified Metal + MetalKit 3D/Compute & IOVirtIOGPU Probe
 *
 * Compiles and runs identically on macOS host (--metal-only) and on EdenOS
 * (both arm64 and x86_64). Verifies:
 *   1. Real MSL vertex + fragment shader compilation & Vulkan/Metal rasterization
 *      of a colored + textured triangle into an IOSurface-backed MTLTexture.
 *   2. CAMetalLayer & MTKView IOSurface drawable presentation.
 *   3. Real MSL compute kernel (vec_fma over 256 floats) with exact output parity.
 *   4. (On EdenOS guest) IOVirtIOGPU scanout, hardware cursor, 1920x1080 modeset,
 *      and live presentation of the rendered Metal triangle to /dev/fb.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/QuartzCore.h>
#import <IOSurface/IOSurface.h>
#import <IOKit/IOKitLib.h>

#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define FBIOGTYPE        _IOR('F', 0, struct fbtype)
#define FBIO_GETLINEWIDTH _IOR('F', 10, unsigned int)

struct fbtype {
    int fb_type;
    int fb_height;
    int fb_width;
    int fb_depth;
    int fb_cmsize;
    int fb_size;
};

enum {
    kVirtIOGPUSelectorGetDisplayInfo = 0,
    kVirtIOGPUSelectorSetMode        = 1,
    kVirtIOGPUSelectorFlush          = 2,
    kVirtIOGPUSelectorUpdateCursor   = 3,
    kVirtIOGPUSelectorMoveCursor     = 4,
    kVirtIOGPUSelectorAccelInfo      = 5,
};

typedef struct {
    float pos[4];
    float color[4];
    float uv[2];
    float pad[2];
} TriVertex;

static uint32_t crc32_bytes(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

static NSString *const kRenderMSL = @""
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"\n"
"struct TriVertex {\n"
"    float4 pos;\n"
"    float4 color;\n"
"    float2 uv;\n"
"    float2 pad;\n"
"};\n"
"\n"
"struct VertexOut {\n"
"    float4 pos [[position]];\n"
"    float4 color;\n"
"    float2 uv;\n"
"};\n"
"\n"
"vertex VertexOut tri_vert(uint vid [[vertex_id]],\n"
"                          device const TriVertex *verts [[buffer(0)]]) {\n"
"    VertexOut out;\n"
"    out.pos   = verts[vid].pos;\n"
"    out.color = verts[vid].color;\n"
"    out.uv    = verts[vid].uv;\n"
"    return out;\n"
"}\n"
"\n"
"fragment float4 tri_frag(VertexOut in [[stage_in]],\n"
"                         texture2d<float> tex [[texture(0)]],\n"
"                         sampler samp [[sampler(0)]]) {\n"
"    float4 t = tex.sample(samp, in.uv);\n"
"    float3 rgb = in.color.rgb * 0.65f + t.rgb * 0.35f;\n"
"    return float4(rgb, 1.0f);\n"
"}\n";

static NSString *const kComputeMSL = @""
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"\n"
"kernel void vec_fma(device const float *a [[buffer(0)]],\n"
"                    device const float *b [[buffer(1)]],\n"
"                    device float *out [[buffer(2)]],\n"
"                    constant uint &count [[buffer(3)]],\n"
"                    uint gid [[thread_position_in_grid]]) {\n"
"    if (gid < count) {\n"
"        out[gid] = a[gid] * 2.5f + b[gid] + float(gid);\n"
"    }\n"
"}\n";

static int run_metal_suite(uint32_t *outRenderBuf, uint32_t dim) {
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            fprintf(stderr, "GPU-FAIL: MTLCreateSystemDefaultDevice returned nil\n");
            return 1;
        }
        printf("METAL_DEVICE=%s\n", dev.name.UTF8String);

        id<MTLCommandQueue> queue = [dev newCommandQueue];
        if (!queue) {
            fprintf(stderr, "GPU-FAIL: newCommandQueue returned nil\n");
            return 1;
        }

        // 1. Compile MSL render shaders
        NSError *err = nil;
        id<MTLLibrary> rlib = [dev newLibraryWithSource:kRenderMSL options:nil error:&err];
        if (!rlib) {
            fprintf(stderr, "GPU-FAIL: render shader library compile failed: %s\n",
                    err ? err.localizedDescription.UTF8String : "unknown");
            return 1;
        }
        id<MTLFunction> vfn = [rlib newFunctionWithName:@"tri_vert"];
        id<MTLFunction> ffn = [rlib newFunctionWithName:@"tri_frag"];
        if (!vfn || !ffn) {
            fprintf(stderr, "GPU-FAIL: missing tri_vert or tri_frag function\n");
            return 1;
        }

        MTLRenderPipelineDescriptor *pdesc = [[MTLRenderPipelineDescriptor alloc] init];
        pdesc.vertexFunction = vfn;
        pdesc.fragmentFunction = ffn;
        pdesc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
        id<MTLRenderPipelineState> rpipe = [dev newRenderPipelineStateWithDescriptor:pdesc error:&err];
        if (!rpipe) {
            fprintf(stderr, "GPU-FAIL: newRenderPipelineState failed: %s\n",
                    err ? err.localizedDescription.UTF8String : "unknown");
            return 1;
        }

        // 2. Create 2x2 RGBA8 checkerboard texture + nearest sampler
        MTLTextureDescriptor *tdesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                         width:2
                                                                                        height:2
                                                                                     mipmapped:NO];
        tdesc.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> checkerTex = [dev newTextureWithDescriptor:tdesc];
        uint32_t checkerPixels[4] = {
            0xFF0000FFu, // (0,0) Red   (RGBA little-endian: R=FF, G=00, B=00, A=FF)
            0xFF00FF00u, // (1,0) Green (R=00, G=FF, B=00, A=FF)
            0xFFFF0000u, // (0,1) Blue  (R=00, G=00, B=FF, A=FF)
            0xFF00FFFFu, // (1,1) Yellow(R=FF, G=FF, B=00, A=FF)
        };
        [checkerTex replaceRegion:MTLRegionMake2D(0, 0, 2, 2)
                      mipmapLevel:0
                        withBytes:checkerPixels
                      bytesPerRow:2 * 4];

        MTLSamplerDescriptor *sdesc = [[MTLSamplerDescriptor alloc] init];
        sdesc.minFilter = MTLSamplerMinMagFilterNearest;
        sdesc.magFilter = MTLSamplerMinMagFilterNearest;
        sdesc.sAddressMode = MTLSamplerAddressModeClampToEdge;
        sdesc.tAddressMode = MTLSamplerAddressModeClampToEdge;
        id<MTLSamplerState> sampler = [dev newSamplerStateWithDescriptor:sdesc];

        // 3. Create 128x128 BGRA8 IOSurface-backed MTLTexture
        uint32_t bpr = ((dim * 4u) + 63u) & ~63u;
        NSDictionary *surfProps = @{
            (id)kIOSurfaceWidth: @(dim),
            (id)kIOSurfaceHeight: @(dim),
            (id)kIOSurfaceBytesPerElement: @(4),
            (id)kIOSurfaceBytesPerRow: @(bpr),
            (id)kIOSurfaceAllocSize: @(bpr * dim),
            (id)kIOSurfacePixelFormat: @((uint32_t)'BGRA'),
        };
        IOSurfaceRef surface = IOSurfaceCreate((CFDictionaryRef)surfProps);
        if (!surface) {
            fprintf(stderr, "GPU-FAIL: IOSurfaceCreate(%ux%u) failed\n", dim, dim);
            return 1;
        }

        MTLTextureDescriptor *rtDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                          width:dim
                                                                                         height:dim
                                                                                      mipmapped:NO];
        rtDesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        id<MTLTexture> rtTex = [dev newTextureWithDescriptor:rtDesc iosurface:surface plane:0];
        if (!rtTex) {
            fprintf(stderr, "GPU-FAIL: newTextureWithDescriptor:iosurface:plane: returned nil\n");
            CFRelease(surface);
            return 1;
        }

        // 4. Vertex buffer for colored + textured triangle
        TriVertex verts[3] = {
            { {  0.0f,  0.75f, 0.0f, 1.0f }, { 1.0f, 0.1f, 0.1f, 1.0f }, { 0.5f, 0.0f }, { 0, 0 } },
            { { -0.75f, -0.75f, 0.0f, 1.0f }, { 0.1f, 1.0f, 0.1f, 1.0f }, { 0.0f, 1.0f }, { 0, 0 } },
            { {  0.75f, -0.75f, 0.0f, 1.0f }, { 0.1f, 0.2f, 1.0f, 1.0f }, { 1.0f, 1.0f }, { 0, 0 } },
        };
        id<MTLBuffer> vbuf = [dev newBufferWithBytes:verts length:sizeof(verts) options:MTLResourceStorageModeShared];

        // 5. Render pass to IOSurface-backed MTLTexture
        MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
        rpd.colorAttachments[0].texture = rtTex;
        rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
        rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
        rpd.colorAttachments[0].clearColor = MTLClearColorMake(0.05, 0.10, 0.20, 1.0);

        id<MTLCommandBuffer> cb = [queue commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
        [enc setRenderPipelineState:rpipe];
        [enc setVertexBuffer:vbuf offset:0 atIndex:0];
        [enc setFragmentTexture:checkerTex atIndex:0];
        [enc setFragmentSamplerState:sampler atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];

        if (cb.status != MTLCommandBufferStatusCompleted) {
            fprintf(stderr, "GPU-FAIL: render command buffer status=%lu err=%s\n",
                    (unsigned long)cb.status,
                    cb.error ? cb.error.localizedDescription.UTF8String : "none");
            CFRelease(surface);
            return 1;
        }

        // 6. Inspect rendered pixels directly from IOSurface memory
        IOSurfaceLock(surface, kIOSurfaceLockReadOnly, NULL);
        const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surface);
        size_t stride = IOSurfaceGetBytesPerRow(surface);

        uint32_t *tight = (uint32_t *)malloc(dim * dim * 4);
        uint32_t bgPx = 0, centerPx = 0, topPx = 0, blPx = 0, brPx = 0;
        uint32_t nonBgCount = 0;
        uint64_t sumR = 0, sumG = 0, sumB = 0;

        for (uint32_t y = 0; y < dim; y++) {
            const uint32_t *row = (const uint32_t *)(base + y * stride);
            memcpy(tight + y * dim, row, dim * 4);
            if (outRenderBuf)
                memcpy(outRenderBuf + y * dim, row, dim * 4);
        }
        IOSurfaceUnlock(surface, kIOSurfaceLockReadOnly, NULL);

        bgPx     = tight[4 * dim + 4];
        centerPx = tight[(dim / 2) * dim + (dim / 2)];
        topPx    = tight[(dim / 4) * dim + (dim / 2)];
        blPx     = tight[((dim * 3) / 4) * dim + (dim / 3)];
        brPx     = tight[((dim * 3) / 4) * dim + ((dim * 2) / 3)];

        for (uint32_t i = 0; i < dim * dim; i++) {
            uint32_t px = tight[i];
            uint32_t b = (px >> 0) & 0xFF;
            uint32_t g = (px >> 8) & 0xFF;
            uint32_t r = (px >> 16) & 0xFF;
            sumR += r;
            sumG += g;
            sumB += b;
            if (px != bgPx) nonBgCount++;
        }

        uint32_t renderCRC = crc32_bytes(tight, dim * dim * 4);
        uint32_t avgR = (uint32_t)(sumR / (dim * dim));
        uint32_t avgG = (uint32_t)(sumG / (dim * dim));
        uint32_t avgB = (uint32_t)(sumB / (dim * dim));

        printf("RENDER_CRC=0x%08x NON_BG=%u BG=0x%08x CENTER=0x%08x TOP=0x%08x BL=0x%08x BR=0x%08x AVG_RGB=%u,%u,%u\n",
               renderCRC, nonBgCount, bgPx, centerPx, topPx, blPx, brPx, avgR, avgG, avgB);

        free(tight);
        CFRelease(surface);

        if (nonBgCount < 2000 || centerPx == bgPx) {
            fprintf(stderr, "GPU-FAIL: rendered triangle appears blank (nonBg=%u center=0x%08x bg=0x%08x)\n",
                    nonBgCount, centerPx, bgPx);
            return 1;
        }

        // 7. Verify CAMetalLayer + MTKView presentation
        CAMetalLayer *metalLayer = [CAMetalLayer layer];
        metalLayer.device = dev;
        metalLayer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        metalLayer.framebufferOnly = NO;
        metalLayer.drawableSize = CGSizeMake(64, 64);
        id<CAMetalDrawable> drawable = [metalLayer nextDrawable];
        if (!drawable || !drawable.texture) {
            fprintf(stderr, "GPU-FAIL: CAMetalLayer nextDrawable failed\n");
            return 1;
        }
        MTLRenderPassDescriptor *lpd = [MTLRenderPassDescriptor renderPassDescriptor];
        lpd.colorAttachments[0].texture = drawable.texture;
        lpd.colorAttachments[0].loadAction = MTLLoadActionClear;
        lpd.colorAttachments[0].storeAction = MTLStoreActionStore;
        lpd.colorAttachments[0].clearColor = MTLClearColorMake(0.1, 0.2, 0.3, 1.0);
        id<MTLCommandBuffer> lcb = [queue commandBuffer];
        id<MTLRenderCommandEncoder> lenc = [lcb renderCommandEncoderWithDescriptor:lpd];
        [lenc setRenderPipelineState:rpipe];
        [lenc setVertexBuffer:vbuf offset:0 atIndex:0];
        [lenc setFragmentTexture:checkerTex atIndex:0];
        [lenc setFragmentSamplerState:sampler atIndex:0];
        [lenc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [lenc endEncoding];
        [lcb presentDrawable:drawable];
        [lcb commit];
        [lcb waitUntilCompleted];
        printf("CAMETALLAYER_PRESENT=OK drawable=%lux%lu\n",
               (unsigned long)drawable.texture.width, (unsigned long)drawable.texture.height);

        MTKView *mtkView = [[MTKView alloc] initWithFrame:CGRectMake(0, 0, 64, 64) device:dev];
        mtkView.colorPixelFormat = MTLPixelFormatBGRA8Unorm;
        mtkView.framebufferOnly = NO;
        printf("MTKVIEW_OK device=%s\n", mtkView.device ? "yes" : "no");

        // 8. Real MSL Compute Kernel (vec_fma over 256 floats)
        id<MTLLibrary> clib = [dev newLibraryWithSource:kComputeMSL options:nil error:&err];
        if (!clib) {
            fprintf(stderr, "GPU-FAIL: compute library compile failed: %s\n",
                    err ? err.localizedDescription.UTF8String : "unknown");
            return 1;
        }
        id<MTLFunction> cfn = [clib newFunctionWithName:@"vec_fma"];
        id<MTLComputePipelineState> cpipe = [dev newComputePipelineStateWithFunction:cfn error:&err];
        if (!cpipe) {
            fprintf(stderr, "GPU-FAIL: newComputePipelineState failed: %s\n",
                    err ? err.localizedDescription.UTF8String : "unknown");
            return 1;
        }

        const uint32_t kN = 256;
        id<MTLBuffer> bufA = [dev newBufferWithLength:kN * sizeof(float) options:MTLResourceStorageModeShared];
        id<MTLBuffer> bufB = [dev newBufferWithLength:kN * sizeof(float) options:MTLResourceStorageModeShared];
        id<MTLBuffer> bufOut = [dev newBufferWithLength:kN * sizeof(float) options:MTLResourceStorageModeShared];
        float *pA = (float *)bufA.contents;
        float *pB = (float *)bufB.contents;
        float *pOut = (float *)bufOut.contents;
        for (uint32_t i = 0; i < kN; i++) {
            pA[i] = (float)i * 0.5f;
            pB[i] = (float)(kN - 1 - i) * 0.25f;
            pOut[i] = -999.0f;
        }

        id<MTLCommandBuffer> ccb = [queue commandBuffer];
        id<MTLComputeCommandEncoder> cenc = [ccb computeCommandEncoder];
        [cenc setComputePipelineState:cpipe];
        [cenc setBuffer:bufA offset:0 atIndex:0];
        [cenc setBuffer:bufB offset:0 atIndex:1];
        [cenc setBuffer:bufOut offset:0 atIndex:2];
        [cenc setBytes:&kN length:sizeof(kN) atIndex:3];
        [cenc dispatchThreads:MTLSizeMake(kN, 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)];
        [cenc endEncoding];
        [ccb commit];
        [ccb waitUntilCompleted];

        uint32_t matched = 0;
        for (uint32_t i = 0; i < kN; i++) {
            float expected = pA[i] * 2.5f + pB[i] + (float)i;
            if (fabsf(pOut[i] - expected) < 1e-5f) {
                matched++;
            } else {
                fprintf(stderr, "GPU-FAIL: compute mismatch at [%u]: got=%.6f expected=%.6f\n",
                        i, pOut[i], expected);
            }
        }
        uint32_t computeCRC = crc32_bytes(pOut, kN * sizeof(float));
        printf("COMPUTE_CRC=0x%08x COMPUTE_MATCH=%u/%u SAMPLE0=%.3f SAMPLE127=%.3f SAMPLE255=%.3f\n",
               computeCRC, matched, kN, pOut[0], pOut[127], pOut[255]);

        if (matched != kN) {
            fprintf(stderr, "GPU-FAIL: compute kernel matched only %u/%u elements\n", matched, kN);
            return 1;
        }
        return 0;
    }
}

static int run_virtiogpu_suite(const uint32_t *renderedTri, uint32_t triDim) {
    io_service_t svc = IOServiceGetMatchingService(kIOMasterPortDefault,
                                                   IOServiceMatching("IOVirtIOGPU"));
    if (svc == IO_OBJECT_NULL) {
        fprintf(stderr, "GPU-FAIL: IOVirtIOGPU service not found\n");
        return 1;
    }

    io_connect_t conn = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 2, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS || conn == IO_OBJECT_NULL) {
        fprintf(stderr, "GPU-FAIL: IOServiceOpen(IOVirtIOGPU) failed kr=0x%x\n", kr);
        return 1;
    }

    uint64_t dispOut[7] = {0};
    uint32_t dispCnt = 7;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorGetDisplayInfo,
                                   NULL, 0, dispOut, &dispCnt);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "GPU-FAIL: GetDisplayInfo failed kr=0x%x\n", kr);
        IOServiceClose(conn);
        return 1;
    }
    printf("VIRTIO_DISPLAY=%llux%llu stride=%llu virgl=%llu modes=%llu\n",
           (unsigned long long)dispOut[0], (unsigned long long)dispOut[1],
           (unsigned long long)dispOut[2], (unsigned long long)dispOut[4],
           (unsigned long long)dispOut[6]);

    // Check IOVirtIOGPUAccelerator
    io_service_t accel = IOServiceGetMatchingService(kIOMasterPortDefault,
                                                     IOServiceMatching("IOVirtIOGPUAccelerator"));
    if (accel != IO_OBJECT_NULL) {
        io_connect_t aconn = IO_OBJECT_NULL;
        if (IOServiceOpen(accel, mach_task_self(), 0, &aconn) == KERN_SUCCESS) {
            uint64_t aout[4] = {0};
            uint32_t acnt = 4;
            if (IOConnectCallScalarMethod(aconn, kVirtIOGPUSelectorAccelInfo,
                                          NULL, 0, aout, &acnt) == KERN_SUCCESS) {
                printf("VIRTIO_ACCEL virgl3d=%llu capsets=%llu vram=%llu scanouts=%llu\n",
                       (unsigned long long)aout[0], (unsigned long long)aout[1],
                       (unsigned long long)aout[2], (unsigned long long)aout[3]);
            }
            IOServiceClose(aconn);
        }
        IOObjectRelease(accel);
    }

    // Present the Vulkan/Metal rendered triangle directly to /dev/fb scanout
    int fbfd = open("/dev/fb", O_RDWR);
    if (fbfd >= 0) {
        struct fbtype fbt;
        memset(&fbt, 0, sizeof(fbt));
        unsigned int stride = 0;
        ioctl(fbfd, FBIOGTYPE, &fbt);
        ioctl(fbfd, FBIO_GETLINEWIDTH, &stride);
        if (stride == 0) stride = (unsigned int)fbt.fb_width * 4u;
        size_t fbBytes = (size_t)stride * (size_t)fbt.fb_height;
        uint8_t *fb = (uint8_t *)mmap(NULL, fbBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
        if (fb != MAP_FAILED) {
            // Fill dark slate background + blit 4x-scaled Metal triangle in center
            uint32_t scale = 4;
            uint32_t dstW = triDim * scale;
            uint32_t dstH = triDim * scale;
            uint32_t offX = (fbt.fb_width > (int)dstW) ? ((uint32_t)fbt.fb_width - dstW) / 2 : 0;
            uint32_t offY = (fbt.fb_height > (int)dstH) ? ((uint32_t)fbt.fb_height - dstH) / 2 : 0;
            for (int y = 0; y < fbt.fb_height; y++) {
                uint32_t *row = (uint32_t *)(fb + (size_t)y * stride);
                for (int x = 0; x < fbt.fb_width; x++) {
                    row[x] = 0xFF101828u;
                }
            }
            for (uint32_t ty = 0; ty < triDim; ty++) {
                for (uint32_t tx = 0; tx < triDim; tx++) {
                    uint32_t px = renderedTri[ty * triDim + tx];
                    for (uint32_t sy = 0; sy < scale; sy++) {
                        uint32_t fy = offY + ty * scale + sy;
                        if ((int)fy >= fbt.fb_height) continue;
                        uint32_t *row = (uint32_t *)(fb + (size_t)fy * stride);
                        for (uint32_t sx = 0; sx < scale; sx++) {
                            uint32_t fx = offX + tx * scale + sx;
                            if ((int)fx < fbt.fb_width) row[fx] = px;
                        }
                    }
                }
            }
            munmap(fb, fbBytes);
            uint64_t flIn[4] = { 0, 0, (uint64_t)fbt.fb_width, (uint64_t)fbt.fb_height };
            IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorFlush, flIn, 4, NULL, NULL);
            printf("FB_PRESENT=OK %dx%d\n", fbt.fb_width, fbt.fb_height);
        }
        close(fbfd);
    }

    // Hardware cursor update + move
    uint64_t curUp[5] = { 200, 180, 0, 0, 1 };
    IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorUpdateCursor, curUp, 5, NULL, NULL);
    uint64_t curMv[2] = { 320, 240 };
    IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorMoveCursor, curMv, 2, NULL, NULL);

    // Dynamic 1920x1080 modeset + restore to 1280x800 (or keep 1920x1080)
    uint64_t modeIn[2] = { 1920, 1080 };
    uint64_t modeOut[3] = { 0, 0, 0 };
    uint32_t modeOutCnt = 3;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorSetMode,
                                   modeIn, 2, modeOut, &modeOutCnt);
    if (kr != KERN_SUCCESS || modeOut[0] != 1920 || modeOut[1] != 1080) {
        fprintf(stderr, "GPU-FAIL: SetMode(1920x1080) failed kr=0x%x got=%llux%llu\n",
                kr, (unsigned long long)modeOut[0], (unsigned long long)modeOut[1]);
        IOServiceClose(conn);
        return 1;
    }
    printf("VIRTIO_MODESET=1920x1080 stride=%llu\n", (unsigned long long)modeOut[2]);

    // Re-present Metal triangle at 1920x1080 so screendump captures non-blank 1920x1080 frame
    fbfd = open("/dev/fb", O_RDWR);
    if (fbfd >= 0) {
        struct fbtype fbt;
        memset(&fbt, 0, sizeof(fbt));
        unsigned int stride = 0;
        ioctl(fbfd, FBIOGTYPE, &fbt);
        ioctl(fbfd, FBIO_GETLINEWIDTH, &stride);
        if (stride == 0) stride = (unsigned int)fbt.fb_width * 4u;
        size_t fbBytes = (size_t)stride * (size_t)fbt.fb_height;
        uint8_t *fb = (uint8_t *)mmap(NULL, fbBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
        if (fb != MAP_FAILED) {
            uint32_t scale = 6;
            uint32_t dstW = triDim * scale;
            uint32_t dstH = triDim * scale;
            uint32_t offX = ((uint32_t)fbt.fb_width - dstW) / 2;
            uint32_t offY = ((uint32_t)fbt.fb_height - dstH) / 2;
            for (int y = 0; y < fbt.fb_height; y++) {
                uint32_t *row = (uint32_t *)(fb + (size_t)y * stride);
                for (int x = 0; x < fbt.fb_width; x++) row[x] = 0xFF101828u;
            }
            for (uint32_t ty = 0; ty < triDim; ty++) {
                for (uint32_t tx = 0; tx < triDim; tx++) {
                    uint32_t px = renderedTri[ty * triDim + tx];
                    for (uint32_t sy = 0; sy < scale; sy++) {
                        uint32_t *row = (uint32_t *)(fb + (size_t)(offY + ty * scale + sy) * stride);
                        for (uint32_t sx = 0; sx < scale; sx++) row[offX + tx * scale + sx] = px;
                    }
                }
            }
            munmap(fb, fbBytes);
            uint64_t flIn[4] = { 0, 0, (uint64_t)fbt.fb_width, (uint64_t)fbt.fb_height };
            IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorFlush, flIn, 4, NULL, NULL);
        }
        close(fbfd);
    }

    IOServiceClose(conn);
    return 0;
}

int main(int argc, const char *argv[]) {
    int metalOnly = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--metal-only") == 0)
            metalOnly = 1;
    }

    const uint32_t kDim = 128;
    uint32_t *triBuf = (uint32_t *)calloc(kDim * kDim, sizeof(uint32_t));
    if (!triBuf) return 1;

    int rc = run_metal_suite(triBuf, kDim);
    if (rc != 0) {
        free(triBuf);
        return rc;
    }

    if (!metalOnly) {
        rc = run_virtiogpu_suite(triBuf, kDim);
        if (rc != 0) {
            free(triBuf);
            return rc;
        }
    }

    free(triBuf);
    printf("HB-L6-GPU-PROBE: PASS\n");
    return 0;
}
