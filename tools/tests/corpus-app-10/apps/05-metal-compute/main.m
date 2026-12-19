/* SPDX-License-Identifier: MPL-2.0
 * 05-metal-compute: Unmodified stock-SDK Metal 3D/Compute .app bundle.
 * Compiles MSL vertex/fragment + compute shaders, renders a colored triangle
 * into an IOSurface-backed BGRA8 MTLTexture, and runs a 256-float vec_fma
 * compute kernel with exact CRC parity vs macOS host.
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <IOSurface/IOSurface.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    float pos[4];
    float color[4];
} Vertex;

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
"struct Vertex { float4 pos; float4 color; };\n"
"struct VOut { float4 pos [[position]]; float4 color; };\n"
"vertex VOut vmain(uint vid [[vertex_id]], device const Vertex *v [[buffer(0)]]) {\n"
"    VOut o; o.pos = v[vid].pos; o.color = v[vid].color; return o;\n"
"}\n"
"fragment float4 fmain(VOut in [[stage_in]]) { return in.color; }\n";

static NSString *const kComputeMSL = @""
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"kernel void vec_fma(device const float *a [[buffer(0)]],\n"
"                    device const float *b [[buffer(1)]],\n"
"                    device float *out [[buffer(2)]],\n"
"                    constant uint &n [[buffer(3)]],\n"
"                    uint gid [[thread_position_in_grid]]) {\n"
"    if (gid < n) out[gid] = a[gid] * 2.5f + b[gid] + float(gid);\n"
"}\n";

int main(void) {
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            fprintf(stderr, "METAL_ERR: no default device\n");
            return 1;
        }
        id<MTLCommandQueue> queue = [dev newCommandQueue];
        if (!queue) return 1;

        NSError *err = nil;
        id<MTLLibrary> rlib = [dev newLibraryWithSource:kRenderMSL options:nil error:&err];
        if (!rlib) {
            fprintf(stderr, "METAL_ERR: render lib: %s\n", err.localizedDescription.UTF8String);
            return 1;
        }
        MTLRenderPipelineDescriptor *rpd = [[MTLRenderPipelineDescriptor alloc] init];
        rpd.vertexFunction = [rlib newFunctionWithName:@"vmain"];
        rpd.fragmentFunction = [rlib newFunctionWithName:@"fmain"];
        rpd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
        id<MTLRenderPipelineState> rpipe = [dev newRenderPipelineStateWithDescriptor:rpd error:&err];
        if (!rpipe) return 1;

        const uint32_t dim = 64;
        uint32_t bpr = ((dim * 4u) + 63u) & ~63u;
        NSDictionary *props = @{
            (id)kIOSurfaceWidth: @(dim),
            (id)kIOSurfaceHeight: @(dim),
            (id)kIOSurfaceBytesPerElement: @(4),
            (id)kIOSurfaceBytesPerRow: @(bpr),
            (id)kIOSurfaceAllocSize: @(bpr * dim),
            (id)kIOSurfacePixelFormat: @((uint32_t)'BGRA'),
        };
        IOSurfaceRef surf = IOSurfaceCreate((CFDictionaryRef)props);
        if (!surf) return 1;

        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                      width:dim
                                                                                     height:dim
                                                                                  mipmapped:NO];
        td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        id<MTLTexture> rt = [dev newTextureWithDescriptor:td iosurface:surf plane:0];
        if (!rt) { CFRelease(surf); return 1; }

        Vertex verts[3] = {
            { {  0.0f,  0.75f, 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
            { { -0.75f, -0.75f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
            { {  0.75f, -0.75f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } },
        };
        id<MTLBuffer> vbuf = [dev newBufferWithBytes:verts length:sizeof(verts) options:MTLResourceStorageModeShared];

        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture = rt;
        pass.colorAttachments[0].loadAction = MTLLoadActionClear;
        pass.colorAttachments[0].storeAction = MTLStoreActionStore;
        pass.colorAttachments[0].clearColor = MTLClearColorMake(0.05, 0.10, 0.20, 1.0);

        id<MTLCommandBuffer> cb = [queue commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:pass];
        [enc setRenderPipelineState:rpipe];
        [enc setVertexBuffer:vbuf offset:0 atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];

        IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL);
        const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t stride = IOSurfaceGetBytesPerRow(surf);
        uint32_t bg = ((const uint32_t *)(base + 2 * stride))[2];
        uint32_t center = ((const uint32_t *)(base + (dim / 2) * stride))[dim / 2];
        uint32_t nonBg = 0;
        for (uint32_t y = 0; y < dim; y++) {
            const uint32_t *row = (const uint32_t *)(base + y * stride);
            for (uint32_t x = 0; x < dim; x++) {
                if (row[x] != bg) nonBg++;
            }
        }
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        CFRelease(surf);
        int renderOK = (nonBg > 400 && center != bg) ? 1 : 0;

        /* Compute kernel */
        id<MTLLibrary> clib = [dev newLibraryWithSource:kComputeMSL options:nil error:&err];
        if (!clib) return 1;
        id<MTLComputePipelineState> cpipe = [dev newComputePipelineStateWithFunction:[clib newFunctionWithName:@"vec_fma"] error:&err];
        if (!cpipe) return 1;

        const uint32_t kN = 256;
        id<MTLBuffer> bA = [dev newBufferWithLength:kN * sizeof(float) options:MTLResourceStorageModeShared];
        id<MTLBuffer> bB = [dev newBufferWithLength:kN * sizeof(float) options:MTLResourceStorageModeShared];
        id<MTLBuffer> bO = [dev newBufferWithLength:kN * sizeof(float) options:MTLResourceStorageModeShared];
        float *pA = (float *)bA.contents, *pB = (float *)bB.contents, *pO = (float *)bO.contents;
        for (uint32_t i = 0; i < kN; i++) {
            pA[i] = (float)i * 0.5f;
            pB[i] = (float)(kN - 1 - i) * 0.25f;
            pO[i] = -1.0f;
        }
        id<MTLCommandBuffer> ccb = [queue commandBuffer];
        id<MTLComputeCommandEncoder> cenc = [ccb computeCommandEncoder];
        [cenc setComputePipelineState:cpipe];
        [cenc setBuffer:bA offset:0 atIndex:0];
        [cenc setBuffer:bB offset:0 atIndex:1];
        [cenc setBuffer:bO offset:0 atIndex:2];
        [cenc setBytes:&kN length:sizeof(kN) atIndex:3];
        [cenc dispatchThreads:MTLSizeMake(kN, 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)];
        [cenc endEncoding];
        [ccb commit];
        [ccb waitUntilCompleted];

        uint32_t matched = 0;
        for (uint32_t i = 0; i < kN; i++) {
            float exp = pA[i] * 2.5f + pB[i] + (float)i;
            if (fabsf(pO[i] - exp) < 1e-5f) matched++;
        }
        uint32_t computeCRC = crc32_bytes(pO, kN * sizeof(float));

        printf("APP_RESULT 05-metal-compute render=%d match=%u/%u compute_crc=0x%08x\n",
               renderOK, matched, kN, computeCRC);
        fflush(stdout);
        return (renderOK && matched == kN) ? 0 : 1;
    }
}
