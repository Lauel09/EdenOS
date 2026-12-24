/*
 * HB-P8-metal-vulkan-probe.m
 *
 * Host-first + dual-arch EdenOS verification probe for P8-GPU-3:
 *   Metal.framework on upstream Darling Indium + Iridium (0BSD) over Vulkan 1.3
 *
 * Tests:
 *   0. Device discovery, MTLHeap, MTLBlitCommandEncoder, OpenGL/Metal linkage
 *   1. Precompiled Apple .metallib (AIR -> Iridium -> SPIR-V 1.6):
 *      (a) Triangle render (AAPLShaders.metallib) - exact pixel colors
 *      (b) Textured quad (shaders.metallib) - sampled left/right texels
 *      (c) Compute buffer-add (add.metallib) - exact float outputs + cache hit
 *   2. Runtime MSL (newLibraryWithSource:) with [[stage_in]], [[buffer(N)]],
 *      [[texture(N)]], [[sampler(N)]], depth testing (near occludes far),
 *      and async addCompletedHandler: completion
 *   3. CAMetalLayer 120-frame swapchain ring:
 *      allocated_iosurfaces <= 3 (zero growth/leak) + valid final frame pixels
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#if __has_include(<QuartzCore/CAMetalLayer.h>)
#import <QuartzCore/CAMetalLayer.h>
#endif
#import <IOSurface/IOSurface.h>

#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_passes = 0;
static int g_fails  = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        g_passes++;
        printf("PASS: %s (%s)\n", name, detail ? detail : "ok");
    } else {
        g_fails++;
        printf("FAIL: %s (%s)\n", name, detail ? detail : "failed");
    }
    fflush(stdout);
}

/* Optional EdenOS cache stats hook (only present when linked to libeden_vkmetal) */
typedef struct {
    uint64_t memory_hits;
    uint64_t disk_hits;
    uint64_t translations;
} EdenCacheStats;

typedef void (*eden_get_cache_stats_fn)(EdenCacheStats *out);

static int read_eden_cache_stats(EdenCacheStats *out) {
    eden_get_cache_stats_fn fn =
        (eden_get_cache_stats_fn)dlsym(RTLD_DEFAULT, "eden_vkm_get_cache_stats");
    if (!fn) return 0;
    fn(out);
    return 1;
}

/* Matches contrib/indium/test/triangle/shadersrc/AAPLShaderTypes.h */
typedef struct {
    float position[2];
    float _pad[2];
    float color[4];
} ProbeAAPLVertex;

/* Matches contrib/indium/test/texturing/shadersrc/shaders.metal */
typedef struct {
    float position[4];
    float normal[4];
    float texCoords[2];
} ProbeTexturedVertex;

typedef struct {
    float mvp[16];
    float mv[16];
    float normalMat[12]; /* float3x3 = 3 columns x float4 (48 bytes) */
} ProbeTexturedUniforms;

/* Runtime MSL vertex + uniform structs */
typedef struct {
    float pos[4];
    float uv[2];
} ProbeRuntimeVertex;

typedef struct {
    float tint[4];
} ProbeRuntimeUniform;

static void fill_identity_uniforms(ProbeTexturedUniforms *u) {
    memset(u, 0, sizeof(*u));
    u->mvp[0] = 1.0f; u->mvp[5] = 1.0f; u->mvp[10] = 1.0f; u->mvp[15] = 1.0f;
    u->mv[0]  = 1.0f; u->mv[5]  = 1.0f; u->mv[10]  = 1.0f; u->mv[15]  = 1.0f;
    u->normalMat[0] = 1.0f;
    u->normalMat[5] = 1.0f;
    u->normalMat[10] = 1.0f;
}

/* Read BGRA8 pixel at (x, y) into r,g,b,a */
static void read_bgra_pixel(const uint8_t *buf, uint32_t width, uint32_t x, uint32_t y,
                            uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a) {
    const uint8_t *p = buf + ((size_t)y * width + x) * 4;
    *b = p[0];
    *g = p[1];
    *r = p[2];
    *a = p[3];
}

static NSString *join_path(const char *dir, const char *file) {
    return [NSString stringWithFormat:@"%s/%s", dir, file];
}

/* Draws every built-in of HB-P8-metal-air-builtins.metal. macOS compiles the source; EdenOS loads the AIR that macOS
 * made of it. Both have to give the same pixels. */
static void run_air_builtins(id<MTLDevice> device, id<MTLCommandQueue> queue, const char *dir) {
    enum { N = 32 };
    NSError *err = nil;
    NSString *source = [NSString stringWithContentsOfFile:join_path(dir, "HB-P8-metal-air-builtins.metal")
                                                 encoding:NSUTF8StringEncoding error:NULL];
    id<MTLLibrary> lib = source
        ? [device newLibraryWithSource:source options:nil error:&err]
        : [device newLibraryWithURL:[NSURL fileURLWithPath:join_path(dir, "air-builtins.metallib")] error:&err];
    check(lib != nil, "air_builtins.load", lib ? (source ? "source" : "metallib") : [[err localizedDescription] UTF8String]);
    if (!lib) return;

    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                  width:N height:N mipmapped:NO];
    td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    td.storageMode = MTLStorageModeShared;
    MTLTextureDescriptor *dd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                                                  width:N height:N mipmapped:NO];
    dd.usage = MTLTextureUsageRenderTarget;
    dd.storageMode = MTLStorageModePrivate;
    MTLDepthStencilDescriptor *dsd = [[MTLDepthStencilDescriptor alloc] init];
    dsd.depthCompareFunction = MTLCompareFunctionLess;
    dsd.depthWriteEnabled = YES;
    id<MTLDepthStencilState> depthLess = [device newDepthStencilStateWithDescriptor:dsd];

    const float first[4] = { 1, 0, 0, 0.5f }, second[4] = { 0, 0, 1, 0.5f };
    id<MTLBuffer> bufs[2] = {
        [device newBufferWithBytes:first length:sizeof(first) options:MTLResourceStorageModeShared],
        [device newBufferWithBytes:second length:sizeof(second) options:MTLResourceStorageModeShared],
    };

    static const struct {
        const char *name, *vs, *fs;
        int constant;              /* function constant 0: -1 none */
        int targets, points, addresses, blend;
        float clearDepth;          /* 0: no depth attachment */
        struct { uint8_t x, y, target, rgba[4]; } px[4];
        int pixels;
    } cases[] = {
        { "builtins", "air_vertex", "air_fragment", -1, 2, 0, 1, 0, 0.3f,
          { { 16, 16, 0, { 51, 27, 255, 255 } }, { 16, 16, 1, { 255, 0, 255, 255 } } }, 2 },
        /* the function writes depth 0.25, which is not less than 0.2: nothing is drawn */
        { "depth_output", "air_vertex", "air_fragment", -1, 2, 0, 1, 0, 0.2f,
          { { 16, 16, 0, { 0, 0, 0, 255 } }, { 16, 16, 1, { 0, 0, 0, 255 } } }, 2 },
        { "point", "air_point_vertex", "air_point_fragment", -1, 1, 1, 0, 0, 0,
          { { 12, 12, 0, { 255, 255, 0, 255 } }, { 20, 12, 0, { 0, 255, 0, 255 } },
            { 12, 20, 0, { 255, 0, 0, 255 } }, { 4, 4, 0, { 0, 0, 0, 255 } } }, 4 },
        { "sample_mask_on", "air_vertex", "air_masked_fragment", 1, 1, 0, 0, 0, 0, { { 16, 16, 0, { 0, 0, 0, 255 } } }, 1 },
        { "sample_mask_off", "air_vertex", "air_masked_fragment", 0, 1, 0, 0, 0, 0, { { 16, 16, 0, { 255, 255, 0, 255 } } }, 1 },
        { "switch", "air_vertex", "air_switch_fragment", -1, 1, 0, 0, 0, 0,
          { { 16, 16, 0, { 255, 0, 0, 255 } }, { 17, 16, 0, { 0, 255, 0, 255 } },
            { 18, 16, 0, { 0, 0, 255, 255 } }, { 19, 16, 0, { 255, 255, 255, 255 } } }, 4 },
        /* one + one with green masked off, over a clear colour of black */
        { "blend_and_write_mask", "air_vertex", "air_masked_fragment", 0, 1, 0, 0, 1, 0, { { 16, 16, 0, { 255, 0, 0, 255 } } }, 1 },
    };

    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        char name[64], msg[256] = "";
        snprintf(name, sizeof(name), "air_builtins.%s", cases[c].name);
        id<MTLFunction> vs = [lib newFunctionWithName:@(cases[c].vs)], fs = nil;
        if (cases[c].constant >= 0) {
            MTLFunctionConstantValues *values = [[MTLFunctionConstantValues alloc] init];
            BOOL value = cases[c].constant != 0;
            [values setConstantValue:&value type:MTLDataTypeBool withName:@"writeMask"];
            fs = [lib newFunctionWithName:@(cases[c].fs) constantValues:values error:&err];
        } else {
            fs = [lib newFunctionWithName:@(cases[c].fs)];
        }
        MTLRenderPipelineDescriptor *rpd = [[MTLRenderPipelineDescriptor alloc] init];
        rpd.vertexFunction = vs;
        rpd.fragmentFunction = fs;
        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        id<MTLTexture> targets[2] = { nil, nil };
        for (int t = 0; t < cases[c].targets; t++) {
            targets[t] = [device newTextureWithDescriptor:td];
            rpd.colorAttachments[t].pixelFormat = MTLPixelFormatRGBA8Unorm;
            pass.colorAttachments[t].texture = targets[t];
            pass.colorAttachments[t].loadAction = MTLLoadActionClear;
            pass.colorAttachments[t].storeAction = MTLStoreActionStore;
            pass.colorAttachments[t].clearColor = MTLClearColorMake(0, 0, 0, 1);
        }
        if (cases[c].blend) {
            rpd.colorAttachments[0].blendingEnabled = YES;
            rpd.colorAttachments[0].sourceRGBBlendFactor = 1;      /* One */
            rpd.colorAttachments[0].destinationRGBBlendFactor = 1;
            rpd.colorAttachments[0].writeMask = 8 | 2 | 1;         /* red, blue, alpha */
        }
        if (cases[c].clearDepth > 0) {
            rpd.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
            pass.depthAttachment.texture = [device newTextureWithDescriptor:dd];
            pass.depthAttachment.loadAction = MTLLoadActionClear;
            pass.depthAttachment.storeAction = MTLStoreActionDontCare;
            pass.depthAttachment.clearDepth = cases[c].clearDepth;
        }
        err = nil;
        id<MTLRenderPipelineState> pso = vs && fs ? [device newRenderPipelineStateWithDescriptor:rpd error:&err] : nil;
        if (!pso) {
            check(0, name, err ? [[err localizedDescription] UTF8String] : "missing function");
            continue;
        }
        id<MTLCommandBuffer> cb = [queue commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:pass];
        [enc setRenderPipelineState:pso];
        if (cases[c].clearDepth > 0) [enc setDepthStencilState:depthLess];
        if (cases[c].addresses) {
            id<MTLArgumentEncoder> args = [fs newArgumentEncoderWithBufferIndex:0];
            id<MTLBuffer> table = [device newBufferWithLength:args ? args.encodedLength : 16 options:MTLResourceStorageModeShared];
            [args setArgumentBuffer:table offset:0];
            for (int i = 0; i < 2; i++) {
                [args setBuffer:bufs[i] offset:0 atIndex:i];
                if ([enc respondsToSelector:@selector(useResource:usage:stages:)])
                    [enc useResource:bufs[i] usage:MTLResourceUsageRead stages:MTLRenderStageFragment];
            }
            [enc setFragmentBuffer:table offset:0 atIndex:0];
        }
        if (cases[c].points)
            [enc drawPrimitives:MTLPrimitiveTypePoint vertexStart:0 vertexCount:1];
        else
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:7 vertexCount:3 instanceCount:1 baseInstance:2];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];

        int ok = 1;
        for (int i = 0; i < cases[c].pixels; i++) {
            uint8_t rgba[4] = { 0, 0, 0, 0 };
            const uint8_t *want = cases[c].px[i].rgba;
            [targets[cases[c].px[i].target] getBytes:rgba bytesPerRow:N * 4
                                          fromRegion:MTLRegionMake2D(cases[c].px[i].x, cases[c].px[i].y, 1, 1) mipmapLevel:0];
            for (int k = 0; k < 4; k++) ok &= abs((int)rgba[k] - (int)want[k]) <= 1;
            size_t used = strlen(msg);
            snprintf(msg + used, sizeof(msg) - used, "%s(%u,%u,%u,%u)", i ? " " : "", rgba[0], rgba[1], rgba[2], rgba[3]);
        }
        check(ok, name, msg);
    }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        const char *fixture_dir = (argc > 1) ? argv[1] : "/usr/local/share/eden-metal-test";
        printf("=== HB-P8-metal-vulkan-probe (fixtures=%s) ===\n", fixture_dir);
        fflush(stdout);

        /* ================================================================
         * 0. Device Discovery, Heap, Blit, & OpenGL linkage regression check
         * ================================================================ */
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        check(device != nil, "device.create_default",
              device ? [[device name] UTF8String] : "nil");
        if (!device) {
            printf("SUMMARY: passes=%d fails=%d\n", g_passes, g_fails);
            return 1;
        }

        NSArray<id<MTLDevice>> *allDevices = MTLCopyAllDevices();
        char devBuf[128];
        snprintf(devBuf, sizeof(devBuf), "count=%lu", (unsigned long)[allDevices count]);
        check(allDevices != nil && [allDevices count] >= 1, "device.copy_all", devBuf);

        id<MTLCommandQueue> queue = [device newCommandQueue];
        check(queue != nil, "queue.create", "newCommandQueue");

        /* Heap + Blit copy test */
        {
            MTLHeapDescriptor *hd = [[MTLHeapDescriptor alloc] init];
            hd.size = 4096;
            hd.storageMode = MTLStorageModeShared;
            id<MTLHeap> heap = [device newHeapWithDescriptor:hd];
            check(heap != nil, "heap.create", "4096 bytes");

            id<MTLBuffer> srcBuf = [device newBufferWithLength:256 options:MTLResourceStorageModeShared];
            id<MTLBuffer> dstBuf = heap ? [heap newBufferWithLength:256 options:MTLResourceStorageModeShared]
                                        : [device newBufferWithLength:256 options:MTLResourceStorageModeShared];
            uint32_t *srcPtr = (uint32_t *)[srcBuf contents];
            uint32_t *dstPtr = (uint32_t *)[dstBuf contents];
            for (uint32_t i = 0; i < 64; i++) {
                srcPtr[i] = 0xA5000000u | i;
                dstPtr[i] = 0;
            }
            id<MTLCommandBuffer> cb = [queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
            [blit copyFromBuffer:srcBuf sourceOffset:0 toBuffer:dstBuf destinationOffset:0 size:256];
            [blit endEncoding];
            [cb commit];
            [cb waitUntilCompleted];
            int blitOk = 1;
            for (uint32_t i = 0; i < 64; i++) {
                if (dstPtr[i] != (0xA5000000u | i)) { blitOk = 0; break; }
            }
            check(blitOk, "blit.buffer_copy", "256 bytes exact");
        }

        /* OpenGL framework linkage check */
        {
            void *glHandle = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY);
            check(glHandle != NULL, "regression.opengl_linkage",
                  glHandle ? "OpenGL.framework loaded" : dlerror());
            if (glHandle) dlclose(glHandle);
        }

        run_air_builtins(device, queue, fixture_dir);

        /* ================================================================
         * 1a. Precompiled Apple .metallib: Triangle (AAPLShaders.metallib)
         * ================================================================ */
        {
            NSString *path = join_path(fixture_dir, "AAPLShaders.metallib");
            NSURL *url = [NSURL fileURLWithPath:path];
            NSError *err = nil;
            id<MTLLibrary> lib = [device newLibraryWithURL:url error:&err];
            check(lib != nil, "metallib.triangle.load",
                  lib ? "loaded AAPLShaders.metallib" : [[err localizedDescription] UTF8String]);

            if (lib) {
                id<MTLFunction> vs = [lib newFunctionWithName:@"vertexShader"];
                id<MTLFunction> fs = [lib newFunctionWithName:@"fragmentShader"];
                check(vs != nil && fs != nil, "metallib.triangle.functions", "vertexShader+fragmentShader");

                MTLRenderPipelineDescriptor *rpd = [[MTLRenderPipelineDescriptor alloc] init];
                rpd.vertexFunction = vs;
                rpd.fragmentFunction = fs;
                rpd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
                id<MTLRenderPipelineState> pso = [device newRenderPipelineStateWithDescriptor:rpd error:&err];
                check(pso != nil, "metallib.triangle.pipeline",
                      pso ? "PSO created" : [[err localizedDescription] UTF8String]);

                const uint32_t W = 64, H = 64;
                MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                              width:W
                                                                                             height:H
                                                                                          mipmapped:NO];
                td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
                td.storageMode = MTLStorageModeShared;
                id<MTLTexture> target = [device newTextureWithDescriptor:td];

                ProbeAAPLVertex verts[3] = {
                    { { -28.0f, -24.0f }, {0, 0}, { 1.0f, 0.0f, 0.0f, 1.0f } },
                    { {  28.0f, -24.0f }, {0, 0}, { 1.0f, 0.0f, 0.0f, 1.0f } },
                    { {   0.0f,  28.0f }, {0, 0}, { 1.0f, 0.0f, 0.0f, 1.0f } },
                };
                uint32_t vpSize[2] = { W, H };

                id<MTLBuffer> vbuf = [device newBufferWithBytes:verts length:sizeof(verts) options:MTLResourceStorageModeShared];
                id<MTLBuffer> ubuf = [device newBufferWithBytes:vpSize length:sizeof(vpSize) options:MTLResourceStorageModeShared];

                MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
                pass.colorAttachments[0].texture = target;
                pass.colorAttachments[0].loadAction = MTLLoadActionClear;
                pass.colorAttachments[0].storeAction = MTLStoreActionStore;
                pass.colorAttachments[0].clearColor = MTLClearColorMake(0.1, 0.1, 0.2, 1.0);

                id<MTLCommandBuffer> cb = [queue commandBuffer];
                id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:pass];
                [enc setViewport:(MTLViewport){0.0, 0.0, (double)W, (double)H, 0.0, 1.0}];
                [enc setRenderPipelineState:pso];
                [enc setVertexBuffer:vbuf offset:0 atIndex:0];
                [enc setVertexBuffer:ubuf offset:0 atIndex:1];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                [enc endEncoding];
                [cb commit];
                [cb waitUntilCompleted];

                uint8_t pixels[64 * 64 * 4];
                memset(pixels, 0, sizeof(pixels));
                [target getBytes:pixels bytesPerRow:W * 4 fromRegion:MTLRegionMake2D(0, 0, W, H) mipmapLevel:0];

                uint8_t cr, cg, cb_, ca, br, bg, bb, ba;
                read_bgra_pixel(pixels, W, 32, 32, &cr, &cg, &cb_, &ca);
                read_bgra_pixel(pixels, W, 2, 2, &br, &bg, &bb, &ba);

                char msg[128];
                snprintf(msg, sizeof(msg), "center=(%u,%u,%u,%u) corner=(%u,%u,%u,%u)",
                         cr, cg, cb_, ca, br, bg, bb, ba);
                check(cr > 220 && cg < 30 && cb_ < 30 && br < 50 && bg < 50 && bb > 30 && bb < 80,
                      "metallib.triangle.pixels", msg);
            }
        }

        /* ================================================================
         * 1b. Precompiled Apple .metallib: Textured Quad (shaders.metallib)
         * ================================================================ */
        {
            NSString *path = join_path(fixture_dir, "shaders.metallib");
            NSData *nsData = [NSData dataWithContentsOfFile:path];
            dispatch_data_t ddata = nsData
                ? dispatch_data_create([nsData bytes], [nsData length], NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT)
                : NULL;
            NSError *err = nil;
            id<MTLLibrary> lib = ddata ? [device newLibraryWithData:ddata error:&err] : nil;
            check(lib != nil, "metallib.textured.load",
                  lib ? "loaded shaders.metallib via newLibraryWithData:" : [[err localizedDescription] UTF8String]);

            if (lib) {
                id<MTLFunction> vs = [lib newFunctionWithName:@"vertex_project"];
                id<MTLFunction> fs = [lib newFunctionWithName:@"fragment_texture"];
                check(vs != nil && fs != nil, "metallib.textured.functions", "vertex_project+fragment_texture");

                MTLRenderPipelineDescriptor *rpd = [[MTLRenderPipelineDescriptor alloc] init];
                rpd.vertexFunction = vs;
                rpd.fragmentFunction = fs;
                rpd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
                id<MTLRenderPipelineState> pso = [device newRenderPipelineStateWithDescriptor:rpd error:&err];
                check(pso != nil, "metallib.textured.pipeline",
                      pso ? "PSO created" : [[err localizedDescription] UTF8String]);

                /* 4x4 RGBA8 source texture: left half green (0,240,0,255), right half blue (0,0,240,255) */
                MTLTextureDescriptor *srcTd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                                 width:4
                                                                                                height:4
                                                                                             mipmapped:NO];
                srcTd.usage = MTLTextureUsageShaderRead;
                srcTd.storageMode = MTLStorageModeShared;
                id<MTLTexture> srcTex = [device newTextureWithDescriptor:srcTd];
                uint8_t texData[4 * 4 * 4];
                for (int y = 0; y < 4; y++) {
                    for (int x = 0; x < 4; x++) {
                        uint8_t *p = &texData[(y * 4 + x) * 4];
                        if (x < 2) { p[0] = 0; p[1] = 240; p[2] = 0; p[3] = 255; }
                        else       { p[0] = 0; p[1] = 0; p[2] = 240; p[3] = 255; }
                    }
                }
                [srcTex replaceRegion:MTLRegionMake2D(0, 0, 4, 4) mipmapLevel:0 withBytes:texData bytesPerRow:4 * 4];

                MTLSamplerDescriptor *sd = [[MTLSamplerDescriptor alloc] init];
                sd.minFilter = MTLSamplerMinMagFilterNearest;
                sd.magFilter = MTLSamplerMinMagFilterNearest;
                sd.sAddressMode = MTLSamplerAddressModeClampToEdge;
                sd.tAddressMode = MTLSamplerAddressModeClampToEdge;
                id<MTLSamplerState> sampler = [device newSamplerStateWithDescriptor:sd];

                const uint32_t W = 64, H = 64;
                MTLTextureDescriptor *dstTd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                                 width:W
                                                                                                height:H
                                                                                             mipmapped:NO];
                dstTd.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
                dstTd.storageMode = MTLStorageModeShared;
                id<MTLTexture> target = [device newTextureWithDescriptor:dstTd];

                /* Fullscreen quad (2 triangles) with normal aligned to light direction (0.13, 0.72, 0.68) */
                const float nx = 0.13f, ny = 0.72f, nz = 0.68f;
                ProbeTexturedVertex quad[6] = {
                    { { -1.0f, -1.0f, 0.0f, 1.0f }, { nx, ny, nz, 0.0f }, { 0.0f, 1.0f } },
                    { {  1.0f, -1.0f, 0.0f, 1.0f }, { nx, ny, nz, 0.0f }, { 1.0f, 1.0f } },
                    { { -1.0f,  1.0f, 0.0f, 1.0f }, { nx, ny, nz, 0.0f }, { 0.0f, 0.0f } },
                    { {  1.0f, -1.0f, 0.0f, 1.0f }, { nx, ny, nz, 0.0f }, { 1.0f, 1.0f } },
                    { {  1.0f,  1.0f, 0.0f, 1.0f }, { nx, ny, nz, 0.0f }, { 1.0f, 0.0f } },
                    { { -1.0f,  1.0f, 0.0f, 1.0f }, { nx, ny, nz, 0.0f }, { 0.0f, 0.0f } },
                };
                ProbeTexturedUniforms uniforms;
                fill_identity_uniforms(&uniforms);

                id<MTLBuffer> vbuf = [device newBufferWithBytes:quad length:sizeof(quad) options:MTLResourceStorageModeShared];
                id<MTLBuffer> ubuf = [device newBufferWithBytes:&uniforms length:sizeof(uniforms) options:MTLResourceStorageModeShared];

                MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
                pass.colorAttachments[0].texture = target;
                pass.colorAttachments[0].loadAction = MTLLoadActionClear;
                pass.colorAttachments[0].storeAction = MTLStoreActionStore;
                pass.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);

                id<MTLCommandBuffer> cb = [queue commandBuffer];
                id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:pass];
                [enc setViewport:(MTLViewport){0.0, 0.0, (double)W, (double)H, 0.0, 1.0}];
                [enc setRenderPipelineState:pso];
                [enc setVertexBuffer:vbuf offset:0 atIndex:0];
                [enc setVertexBuffer:ubuf offset:0 atIndex:1];
                [enc setFragmentBuffer:ubuf offset:0 atIndex:0];
                [enc setFragmentTexture:srcTex atIndex:0];
                [enc setFragmentSamplerState:sampler atIndex:0];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
                [enc endEncoding];
                [cb commit];
                [cb waitUntilCompleted];

                uint8_t pixels[64 * 64 * 4];
                memset(pixels, 0, sizeof(pixels));
                [target getBytes:pixels bytesPerRow:W * 4 fromRegion:MTLRegionMake2D(0, 0, W, H) mipmapLevel:0];

                uint8_t lr, lg, lb, la, rr, rg, rb, ra;
                read_bgra_pixel(pixels, W, 16, 32, &lr, &lg, &lb, &la);
                read_bgra_pixel(pixels, W, 48, 32, &rr, &rg, &rb, &ra);
                char msg[128];
                snprintf(msg, sizeof(msg), "left=(%u,%u,%u) right=(%u,%u,%u)", lr, lg, lb, rr, rg, rb);
                check(lg > 180 && lb < 80 && rb > 180 && rg < 80,
                      "metallib.textured.pixels", msg);
            }
        }

        /* ================================================================
         * 1c. Precompiled Apple .metallib: Compute (add.metallib) + Cache Hit
         * ================================================================ */
        {
            NSString *path = join_path(fixture_dir, "add.metallib");
            NSError *err = nil;
            EdenCacheStats beforeStats = {0, 0, 0};
            int hasEdenStats = read_eden_cache_stats(&beforeStats);

            id<MTLLibrary> lib1 = [device newLibraryWithFile:path error:&err];
            check(lib1 != nil, "metallib.compute.load",
                  lib1 ? "loaded add.metallib" : [[err localizedDescription] UTF8String]);

            if (lib1) {
                id<MTLFunction> fn = [lib1 newFunctionWithName:@"add_arrays"];
                id<MTLComputePipelineState> cps = fn ? [device newComputePipelineStateWithFunction:fn error:&err] : nil;
                check(cps != nil, "metallib.compute.pipeline",
                      cps ? "compute PSO created" : [[err localizedDescription] UTF8String]);

                const NSUInteger N = 256;
                id<MTLBuffer> bufA = [device newBufferWithLength:N * sizeof(float) options:MTLResourceStorageModeShared];
                id<MTLBuffer> bufB = [device newBufferWithLength:N * sizeof(float) options:MTLResourceStorageModeShared];
                id<MTLBuffer> bufOut = [device newBufferWithLength:N * sizeof(float) options:MTLResourceStorageModeShared];
                float *a = (float *)[bufA contents];
                float *b = (float *)[bufB contents];
                float *r = (float *)[bufOut contents];
                for (NSUInteger i = 0; i < N; i++) {
                    a[i] = (float)i * 1.5f;
                    b[i] = 100.0f - (float)i * 0.5f;
                    r[i] = -999.0f;
                }

                id<MTLCommandBuffer> cb = [queue commandBuffer];
                id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
                [enc setComputePipelineState:cps];
                [enc setBuffer:bufA offset:0 atIndex:0];
                [enc setBuffer:bufB offset:0 atIndex:1];
                [enc setBuffer:bufOut offset:0 atIndex:2];
                [enc dispatchThreads:MTLSizeMake(N, 1, 1)
               threadsPerThreadgroup:MTLSizeMake(32, 1, 1)];
                [enc endEncoding];
                [cb commit];
                [cb waitUntilCompleted];

                int mismatches = 0;
                for (NSUInteger i = 0; i < N; i++) {
                    float expected = 100.0f + (float)i;
                    if (fabsf(r[i] - expected) > 1e-3f) mismatches++;
                }
                char msg[128];
                snprintf(msg, sizeof(msg), "N=%lu mismatches=%d r[0]=%.2f r[255]=%.2f",
                         (unsigned long)N, mismatches, r[0], r[N - 1]);
                check(mismatches == 0, "metallib.compute.output", msg);

                /* 2nd load of same metallib to confirm translation cache hit */
                id<MTLLibrary> lib2 = [device newLibraryWithURL:[NSURL fileURLWithPath:path] error:&err];
                check(lib2 != nil, "metallib.compute.reload", "2nd load succeeded");
                if (hasEdenStats) {
                    EdenCacheStats afterStats = {0, 0, 0};
                    read_eden_cache_stats(&afterStats);
                    uint64_t deltaHits = (afterStats.memory_hits + afterStats.disk_hits)
                                       - (beforeStats.memory_hits + beforeStats.disk_hits);
                    snprintf(msg, sizeof(msg), "mem_hits=%llu disk_hits=%llu delta=%llu",
                             (unsigned long long)afterStats.memory_hits,
                             (unsigned long long)afterStats.disk_hits,
                             (unsigned long long)deltaHits);
                    check(deltaHits >= 1, "metallib.compute.cache_hit", msg);
                } else {
                    check(1, "metallib.compute.cache_hit", "host macOS (cache stats EdenOS-only)");
                }
            }
        }

        /* ================================================================
         * 2. Runtime MSL (newLibraryWithSource:) + [[stage_in]] + [[buffer]]
         *    + [[texture]] + [[sampler]] + Depth Test + Async CompletedHandler
         * ================================================================ */
        {
            NSString *mslSource =
                @"#include <metal_stdlib>\n"
                 "using namespace metal;\n"
                 "struct VertexIn {\n"
                 "    float4 pos [[attribute(0)]];\n"
                 "    float2 uv  [[attribute(1)]];\n"
                 "};\n"
                 "struct VertexOut {\n"
                 "    float4 position [[position]];\n"
                 "    float2 uv;\n"
                 "};\n"
                 "struct UniformTint {\n"
                 "    float4 tint;\n"
                 "};\n"
                 "vertex VertexOut rt_vert(VertexIn in [[stage_in]]) {\n"
                 "    VertexOut out;\n"
                 "    out.position = in.pos;\n"
                 "    out.uv = in.uv;\n"
                 "    return out;\n"
                 "}\n"
                 "fragment float4 rt_frag(VertexOut in [[stage_in]],\n"
                 "                        constant UniformTint &u [[buffer(1)]],\n"
                 "                        texture2d<float> tex [[texture(0)]],\n"
                 "                        sampler samp [[sampler(0)]]) {\n"
                 "    float4 s = tex.sample(samp, in.uv);\n"
                 "    return s * u.tint;\n"
                 "}\n";

            NSError *err = nil;
            id<MTLLibrary> rtLib = [device newLibraryWithSource:mslSource options:nil error:&err];
            check(rtLib != nil, "runtime_msl.compile",
                  rtLib ? "compiled runtime MSL" : [[err localizedDescription] UTF8String]);

            if (rtLib) {
                id<MTLFunction> vs = [rtLib newFunctionWithName:@"rt_vert"];
                id<MTLFunction> fs = [rtLib newFunctionWithName:@"rt_frag"];
                check(vs != nil && fs != nil, "runtime_msl.functions", "rt_vert+rt_frag");

                MTLVertexDescriptor *vd = [MTLVertexDescriptor vertexDescriptor];
                vd.attributes[0].format = MTLVertexFormatFloat4;
                vd.attributes[0].offset = 0;
                vd.attributes[0].bufferIndex = 0;
                vd.attributes[1].format = MTLVertexFormatFloat2;
                vd.attributes[1].offset = 16;
                vd.attributes[1].bufferIndex = 0;
                vd.layouts[0].stride = sizeof(ProbeRuntimeVertex);
                vd.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;

                MTLRenderPipelineDescriptor *rpd = [[MTLRenderPipelineDescriptor alloc] init];
                rpd.vertexFunction = vs;
                rpd.fragmentFunction = fs;
                rpd.vertexDescriptor = vd;
                rpd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
                rpd.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
                id<MTLRenderPipelineState> pso = [device newRenderPipelineStateWithDescriptor:rpd error:&err];
                check(pso != nil, "runtime_msl.pipeline",
                      pso ? "PSO with stage_in + depth created" : [[err localizedDescription] UTF8String]);

                MTLDepthStencilDescriptor *dsd = [[MTLDepthStencilDescriptor alloc] init];
                dsd.depthCompareFunction = MTLCompareFunctionLess;
                dsd.depthWriteEnabled = YES;
                id<MTLDepthStencilState> dss = [device newDepthStencilStateWithDescriptor:dsd];
                check(dss != nil, "runtime_msl.depth_state", "MTLCompareFunctionLess + depthWrite");

                /* White 2x2 texture so sampled color = u.tint */
                MTLTextureDescriptor *wtd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                               width:2
                                                                                              height:2
                                                                                           mipmapped:NO];
                wtd.usage = MTLTextureUsageShaderRead;
                wtd.storageMode = MTLStorageModeShared;
                id<MTLTexture> whiteTex = [device newTextureWithDescriptor:wtd];
                uint8_t whitePixels[2 * 2 * 4];
                memset(whitePixels, 255, sizeof(whitePixels));
                [whiteTex replaceRegion:MTLRegionMake2D(0, 0, 2, 2) mipmapLevel:0 withBytes:whitePixels bytesPerRow:8];

                MTLSamplerDescriptor *sd = [[MTLSamplerDescriptor alloc] init];
                sd.minFilter = MTLSamplerMinMagFilterNearest;
                sd.magFilter = MTLSamplerMinMagFilterNearest;
                id<MTLSamplerState> samp = [device newSamplerStateWithDescriptor:sd];

                const uint32_t W = 64, H = 64;
                MTLTextureDescriptor *ctd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                               width:W
                                                                                              height:H
                                                                                           mipmapped:NO];
                ctd.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
                ctd.storageMode = MTLStorageModeShared;
                id<MTLTexture> colorTarget = [device newTextureWithDescriptor:ctd];

                MTLTextureDescriptor *dtd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                                                               width:W
                                                                                              height:H
                                                                                           mipmapped:NO];
                dtd.usage = MTLTextureUsageRenderTarget;
                dtd.storageMode = MTLStorageModePrivate;
                id<MTLTexture> depthTarget = [device newTextureWithDescriptor:dtd];

                /* Near green quad at z=0.25, then far red quad at z=0.75 */
                ProbeRuntimeVertex nearQuad[6] = {
                    { { -0.8f, -0.8f, 0.25f, 1.0f }, { 0.0f, 1.0f } },
                    { {  0.8f, -0.8f, 0.25f, 1.0f }, { 1.0f, 1.0f } },
                    { { -0.8f,  0.8f, 0.25f, 1.0f }, { 0.0f, 0.0f } },
                    { {  0.8f, -0.8f, 0.25f, 1.0f }, { 1.0f, 1.0f } },
                    { {  0.8f,  0.8f, 0.25f, 1.0f }, { 1.0f, 0.0f } },
                    { { -0.8f,  0.8f, 0.25f, 1.0f }, { 0.0f, 0.0f } },
                };
                ProbeRuntimeVertex farQuad[6] = {
                    { { -0.8f, -0.8f, 0.75f, 1.0f }, { 0.0f, 1.0f } },
                    { {  0.8f, -0.8f, 0.75f, 1.0f }, { 1.0f, 1.0f } },
                    { { -0.8f,  0.8f, 0.75f, 1.0f }, { 0.0f, 0.0f } },
                    { {  0.8f, -0.8f, 0.75f, 1.0f }, { 1.0f, 1.0f } },
                    { {  0.8f,  0.8f, 0.75f, 1.0f }, { 1.0f, 0.0f } },
                    { { -0.8f,  0.8f, 0.75f, 1.0f }, { 0.0f, 0.0f } },
                };
                ProbeRuntimeUniform greenTint = { { 0.0f, 1.0f, 0.0f, 1.0f } };
                ProbeRuntimeUniform redTint   = { { 1.0f, 0.0f, 0.0f, 1.0f } };

                id<MTLBuffer> nearVB = [device newBufferWithBytes:nearQuad length:sizeof(nearQuad) options:MTLResourceStorageModeShared];
                id<MTLBuffer> farVB  = [device newBufferWithBytes:farQuad length:sizeof(farQuad) options:MTLResourceStorageModeShared];
                id<MTLBuffer> greenUB = [device newBufferWithBytes:&greenTint length:sizeof(greenTint) options:MTLResourceStorageModeShared];
                id<MTLBuffer> redUB   = [device newBufferWithBytes:&redTint length:sizeof(redTint) options:MTLResourceStorageModeShared];

                MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
                pass.colorAttachments[0].texture = colorTarget;
                pass.colorAttachments[0].loadAction = MTLLoadActionClear;
                pass.colorAttachments[0].storeAction = MTLStoreActionStore;
                pass.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
                pass.depthAttachment.texture = depthTarget;
                pass.depthAttachment.loadAction = MTLLoadActionClear;
                pass.depthAttachment.storeAction = MTLStoreActionDontCare;
                pass.depthAttachment.clearDepth = 1.0;

                dispatch_semaphore_t sem = dispatch_semaphore_create(0);
                __block int handlerFired = 0;

                id<MTLCommandBuffer> cb = [queue commandBuffer];
                [cb addCompletedHandler:^(id<MTLCommandBuffer> completedBuf) {
                    (void)completedBuf;
                    handlerFired = 1;
                    dispatch_semaphore_signal(sem);
                }];

                id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:pass];
                [enc setViewport:(MTLViewport){0.0, 0.0, (double)W, (double)H, 0.0, 1.0}];
                [enc setRenderPipelineState:pso];
                [enc setDepthStencilState:dss];
                [enc setFragmentTexture:whiteTex atIndex:0];
                [enc setFragmentSamplerState:samp atIndex:0];

                /* Draw near green quad first */
                [enc setVertexBuffer:nearVB offset:0 atIndex:0];
                [enc setFragmentBuffer:greenUB offset:0 atIndex:1];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];

                /* Draw far red quad second (must be occluded by depth test!) */
                [enc setVertexBuffer:farVB offset:0 atIndex:0];
                [enc setFragmentBuffer:redUB offset:0 atIndex:1];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];

                [enc endEncoding];
                [cb commit];

                long waitRes = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 60LL * NSEC_PER_SEC));
                check(waitRes == 0 && handlerFired == 1, "runtime_msl.async_completed_handler",
                      handlerFired ? "fired via timeline semaphore" : "timed out");

                uint8_t pixels[64 * 64 * 4];
                memset(pixels, 0, sizeof(pixels));
                [colorTarget getBytes:pixels bytesPerRow:W * 4 fromRegion:MTLRegionMake2D(0, 0, W, H) mipmapLevel:0];

                uint8_t cr, cg, cb_, ca;
                read_bgra_pixel(pixels, W, 32, 32, &cr, &cg, &cb_, &ca);
                char msg[128];
                snprintf(msg, sizeof(msg), "center=(%u,%u,%u,%u) expected green (near occludes far)",
                         cr, cg, cb_, ca);
                check(cg > 220 && cr < 30 && cb_ < 30, "runtime_msl.depth_occlusion", msg);
            }
        }

        /* ================================================================
         * 3. CAMetalLayer 120-frame 3-surface swapchain ring
         * ================================================================ */
        {
            CAMetalLayer *layer = [CAMetalLayer layer];
            layer.device = device;
            layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
            layer.drawableSize = CGSizeMake(64, 64);
            layer.framebufferOnly = NO;
            layer.maximumDrawableCount = 3;

            uint64_t seenIDs[32];
            int seenCount = 0;
            int framesCompleted = 0;
            id<MTLTexture> finalTex = nil;
            id<MTLCommandBuffer> finalCB = nil;

            for (int f = 0; f < 120; f++) {
                @autoreleasepool {
                    id<CAMetalDrawable> drawable = [layer nextDrawable];
                    if (!drawable || !drawable.texture) break;

                    IOSurfaceRef surf = drawable.texture.iosurface;
                    uint64_t sid = surf ? (uint64_t)IOSurfaceGetID(surf) : (uint64_t)(uintptr_t)drawable.texture;
                    int found = 0;
                    for (int k = 0; k < seenCount; k++) {
                        if (seenIDs[k] == sid) { found = 1; break; }
                    }
                    if (!found && seenCount < 32) {
                        seenIDs[seenCount++] = sid;
                    }

                    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
                    pass.colorAttachments[0].texture = drawable.texture;
                    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
                    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
                    if (f == 119) {
                        pass.colorAttachments[0].clearColor = MTLClearColorMake(1.0, 0.0, 1.0, 1.0);
                    } else {
                        double t = (double)(f % 10) / 10.0;
                        pass.colorAttachments[0].clearColor = MTLClearColorMake(t, 0.2, 1.0 - t, 1.0);
                    }

                    id<MTLCommandBuffer> cb = [queue commandBuffer];
                    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:pass];
                    [enc endEncoding];
                    [cb presentDrawable:drawable];
                    [cb commit];
                    framesCompleted++;

                    if (f == 119) {
                        finalTex = [drawable.texture retain];
                        finalCB = [cb retain];
                    }
                }
            }

            if (finalCB) {
                [finalCB waitUntilCompleted];
            }

            char msg[128];
            snprintf(msg, sizeof(msg), "frames=%d unique_iosurfaces=%d", framesCompleted, seenCount);
            /* macOS itself uses 3 or 4 surfaces from run to run; EdenOS has a fixed ring of 3. */
            const int maxSurfaces = dlsym(RTLD_DEFAULT, "eden_vkm_get_cache_stats") ? 3 : 4;
            check(framesCompleted == 120 && seenCount >= 1 && seenCount <= maxSurfaces,
                  "swapchain.120_frames_bounded_ring", msg);

            if (finalTex) {
                uint8_t pixels[64 * 64 * 4];
                memset(pixels, 0, sizeof(pixels));
                [finalTex getBytes:pixels bytesPerRow:64 * 4 fromRegion:MTLRegionMake2D(0, 0, 64, 64) mipmapLevel:0];
                uint8_t r, g, b, a;
                read_bgra_pixel(pixels, 64, 32, 32, &r, &g, &b, &a);
                snprintf(msg, sizeof(msg), "final_frame_center=(%u,%u,%u,%u)", r, g, b, a);
                check(r > 220 && g < 30 && b > 220, "swapchain.final_frame_pixels", msg);
                [finalTex release];
            } else {
                check(0, "swapchain.final_frame_pixels", "no final texture");
            }
            if (finalCB) [finalCB release];
        }

        printf("SUMMARY: passes=%d fails=%d\n", g_passes, g_fails);
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
