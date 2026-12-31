// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// Offscreen Metal shader compiler parity test: compares exact RGBA8 pixels and
// compile-error acceptance/rejection between macOS host and EdenOS arm64.

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static id<MTLTexture> makeColorTex(id<MTLDevice> dev, NSUInteger w, NSUInteger h) {
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                 width:w height:h mipmapped:NO];
    d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModeShared;
    return [dev newTextureWithDescriptor:d];
}

static id<MTLTexture> makeDepthTex(id<MTLDevice> dev, NSUInteger w, NSUInteger h) {
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                                                 width:w height:h mipmapped:NO];
    d.usage = MTLTextureUsageRenderTarget;
    d.storageMode = MTLStorageModePrivate;
    return [dev newTextureWithDescriptor:d];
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

static void printPixel(const char *name, const uint8_t rgba[4]) {
    printf("CHECK %s: %u,%u,%u,%u\n", name, rgba[0], rgba[1], rgba[2], rgba[3]);
}

static void checkErrorCase(id<MTLDevice> dev, const char *name, NSString *src) {
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (lib == nil && err != nil) {
        printf("CHECK %s: REJECTED\n", name);
    } else if (lib == nil) {
        printf("CHECK %s: NIL_NO_ERROR\n", name);
    } else {
        printf("CHECK %s: ACCEPTED\n", name);
    }
}

static void testSolidQuad(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "vertex float4 vs_main(uint vid [[vertex_id]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    return float4(pos[vid], 0.0, 1.0);\n"
        "}\n"
        "fragment float4 fs_main() {\n"
        "    return float4(64.0/255.0, 128.0/255.0, 192.0/255.0, 1.0);\n"
        "}\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) { printf("CHECK msl_solid_quad: COMPILE_FAIL\n"); return; }
    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [lib newFunctionWithName:@"vs_main"];
    pd.fragmentFunction = [lib newFunctionWithName:@"fs_main"];
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!pso) { printf("CHECK msl_solid_quad: PSO_FAIL\n"); return; }

    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = tex;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
    rpd.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t rgba[4];
    readCenterRGBA(tex, rgba);
    printPixel("msl_solid_quad", rgba);
}

static void testHelperStructSwitch(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "struct Uniforms { uint mode; uint mask; };\n"
        "struct State { float3 rgb; };\n"
        "static void applyMode(thread State *st, constant Uniforms &u) {\n"
        "    switch (u.mode & u.mask) {\n"
        "        case 2u: st->rgb = float3(192.0/255.0, 64.0/255.0, 128.0/255.0); break;\n"
        "        default: st->rgb = float3(1.0, 0.0, 0.0); break;\n"
        "    }\n"
        "}\n"
        "vertex float4 vs_sw(uint vid [[vertex_id]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    return float4(pos[vid], 0.0, 1.0);\n"
        "}\n"
        "fragment float4 fs_sw(constant Uniforms &u [[buffer(0)]]) {\n"
        "    State st = { float3(0.0) };\n"
        "    applyMode(&st, u);\n"
        "    return float4(st.rgb, 1.0);\n"
        "}\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) { printf("CHECK msl_helper_struct_switch: COMPILE_FAIL\n"); return; }
    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [lib newFunctionWithName:@"vs_sw"];
    pd.fragmentFunction = [lib newFunctionWithName:@"fs_sw"];
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!pso) { printf("CHECK msl_helper_struct_switch: PSO_FAIL\n"); return; }

    uint32_t udata[2] = { 6u, 3u }; // 6 & 3 == 2
    id<MTLBuffer> ubuf = [dev newBufferWithBytes:udata length:sizeof(udata) options:MTLResourceStorageModeShared];
    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = tex;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc setFragmentBuffer:ubuf offset:0 atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t rgba[4];
    readCenterRGBA(tex, rgba);
    printPixel("msl_helper_struct_switch", rgba);
}

static void testDrawParameters(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "struct VOut { float4 pos [[position]]; float4 col; };\n"
        "vertex VOut vs_dp(uint vid [[vertex_id]], uint bv [[base_vertex]], uint bi [[base_instance]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    VOut o;\n"
        "    o.pos = float4(pos[vid - bv], 0.0, 1.0);\n"
        "    o.col = float4(float(bv * 20u) / 255.0, float(bi * 20u) / 255.0, 128.0 / 255.0, 1.0);\n"
        "    return o;\n"
        "}\n"
        "fragment float4 fs_dp(VOut in [[stage_in]]) { return in.col; }\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) { printf("CHECK msl_draw_parameters: COMPILE_FAIL\n"); return; }
    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [lib newFunctionWithName:@"vs_dp"];
    pd.fragmentFunction = [lib newFunctionWithName:@"fs_dp"];
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!pso) { printf("CHECK msl_draw_parameters: PSO_FAIL\n"); return; }

    uint16_t idx[3] = { 0, 1, 2 };
    id<MTLBuffer> ibuf = [dev newBufferWithBytes:idx length:sizeof(idx) options:MTLResourceStorageModeShared];
    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = tex;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                    indexCount:3
                     indexType:MTLIndexTypeUInt16
                   indexBuffer:ibuf
             indexBufferOffset:0
                 instanceCount:1
                    baseVertex:3
                  baseInstance:5];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t rgba[4];
    readCenterRGBA(tex, rgba);
    printPixel("msl_draw_parameters", rgba);
}

static void testDrawParamsWithNullTexture(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "struct VOut { float4 pos [[position]]; uint bv; };\n"
        "vertex VOut vs_dp_nt(uint vid [[vertex_id]], uint bv [[base_vertex]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    VOut o;\n"
        "    o.pos = float4(pos[vid - bv], 0.0, 1.0);\n"
        "    o.bv = bv;\n"
        "    return o;\n"
        "}\n"
        "fragment float4 fs_dp_nt(VOut in [[stage_in]], texture2d<float> t [[texture(0)]]) {\n"
        "    float g = is_null_texture(t) ? 1.0 : 0.0;\n"
        "    return float4(float(in.bv * 30u) / 255.0, g, 64.0 / 255.0, 1.0);\n"
        "}\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) { printf("CHECK msl_draw_params_with_null_tex: COMPILE_FAIL\n"); return; }
    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [lib newFunctionWithName:@"vs_dp_nt"];
    pd.fragmentFunction = [lib newFunctionWithName:@"fs_dp_nt"];
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!pso) { printf("CHECK msl_draw_params_with_null_tex: PSO_FAIL\n"); return; }

    uint16_t idx[3] = { 0, 1, 2 };
    id<MTLBuffer> ibuf = [dev newBufferWithBytes:idx length:sizeof(idx) options:MTLResourceStorageModeShared];
    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = tex;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc setFragmentTexture:nil atIndex:0];
    [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                    indexCount:3
                     indexType:MTLIndexTypeUInt16
                   indexBuffer:ibuf
             indexBufferOffset:0
                 instanceCount:1
                    baseVertex:4
                  baseInstance:0];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t rgba[4];
    readCenterRGBA(tex, rgba);
    printPixel("msl_draw_params_with_null_tex", rgba);
}

static void testGatedDepth(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "constant bool use_custom_depth [[function_constant(0)]];\n"
        "struct FOut {\n"
        "    float4 color [[color(0)]];\n"
        "    float depth [[depth(any), function_constant(use_custom_depth)]];\n"
        "};\n"
        "vertex float4 vs_z(uint vid [[vertex_id]], constant float &z [[buffer(0)]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    return float4(pos[vid], z, 1.0);\n"
        "}\n"
        "fragment FOut fs_gd(constant float4 &col [[buffer(0)]]) {\n"
        "    FOut o;\n"
        "    o.color = col;\n"
        "    if (use_custom_depth) { o.depth = 0.2; }\n"
        "    return o;\n"
        "}\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) {
        printf("CHECK msl_gated_depth_on: COMPILE_FAIL\n");
        printf("CHECK msl_gated_depth_off: COMPILE_FAIL\n");
        return;
    }

    id<MTLFunction> vs = [lib newFunctionWithName:@"vs_z"];
    MTLDepthStencilDescriptor *dsd = [[MTLDepthStencilDescriptor alloc] init];
    dsd.depthCompareFunction = MTLCompareFunctionLess;
    dsd.depthWriteEnabled = YES;
    id<MTLDepthStencilState> dss = [dev newDepthStencilStateWithDescriptor:dsd];

    for (int mode = 0; mode < 2; mode++) {
        const char *label = (mode == 0) ? "msl_gated_depth_on" : "msl_gated_depth_off";
        bool flag = (mode == 0);
        MTLFunctionConstantValues *fcv = [[MTLFunctionConstantValues alloc] init];
        [fcv setConstantValue:&flag type:MTLDataTypeBool atIndex:0];
        id<MTLFunction> fs = [lib newFunctionWithName:@"fs_gd" constantValues:fcv error:&err];
        if (!fs) { printf("CHECK %s: FUNC_FAIL\n", label); continue; }

        MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
        pd.vertexFunction = vs;
        pd.fragmentFunction = fs;
        pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
        pd.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
        id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
        if (!pso) { printf("CHECK %s: PSO_FAIL\n", label); continue; }

        id<MTLTexture> ctex = makeColorTex(dev, 16, 16);
        id<MTLTexture> dtex = makeDepthTex(dev, 16, 16);
        MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
        rpd.colorAttachments[0].texture = ctex;
        rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
        rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
        rpd.colorAttachments[0].clearColor = MTLClearColorMake(1, 0, 0, 1);
        rpd.depthAttachment.texture = dtex;
        rpd.depthAttachment.loadAction = MTLLoadActionClear;
        rpd.depthAttachment.storeAction = MTLStoreActionDontCare;
        rpd.depthAttachment.clearDepth = 0.5;

        float z = 0.8f;
        float col[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
        id<MTLBuffer> zbuf = [dev newBufferWithBytes:&z length:sizeof(z) options:MTLResourceStorageModeShared];
        id<MTLBuffer> cbuf = [dev newBufferWithBytes:col length:sizeof(col) options:MTLResourceStorageModeShared];

        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
        [enc setRenderPipelineState:pso];
        [enc setDepthStencilState:dss];
        [enc setVertexBuffer:zbuf offset:0 atIndex:0];
        [enc setFragmentBuffer:cbuf offset:0 atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];

        uint8_t rgba[4];
        readCenterRGBA(ctex, rgba);
        printPixel(label, rgba);
    }
}

static void testVecNumericLimits(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "vertex float4 vs_nl(uint vid [[vertex_id]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    return float4(pos[vid], 0.0, 1.0);\n"
        "}\n"
        "fragment float4 fs_nl() {\n"
        "    int4 imax = numeric_limits<int4>::max();\n"
        "    uint2 umin = numeric_limits<uint2>::min();\n"
        "    bool ok = (imax.x == 2147483647) && (imax.w == 2147483647) && (umin.x == 0u) && (umin.y == 0u);\n"
        "    return ok ? float4(0.0, 1.0, 0.0, 1.0) : float4(1.0, 0.0, 0.0, 1.0);\n"
        "}\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) { printf("CHECK msl_vec_numeric_limits: COMPILE_FAIL\n"); return; }
    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [lib newFunctionWithName:@"vs_nl"];
    pd.fragmentFunction = [lib newFunctionWithName:@"fs_nl"];
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!pso) { printf("CHECK msl_vec_numeric_limits: PSO_FAIL\n"); return; }

    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = tex;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t rgba[4];
    readCenterRGBA(tex, rgba);
    printPixel("msl_vec_numeric_limits", rgba);
}

static void testMRTBlendFConst(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "constant uint kAdd [[function_constant(0)]];\n"
        "struct MRTOut { float4 c0 [[color(0)]]; float4 c1 [[color(1)]]; };\n"
        "vertex float4 vs_mrt(uint vid [[vertex_id]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    return float4(pos[vid], 0.0, 1.0);\n"
        "}\n"
        "fragment MRTOut fs_mrt() {\n"
        "    MRTOut o;\n"
        "    o.c0 = float4(float(kAdd) / 255.0, 64.0/255.0, 64.0/255.0, 1.0);\n"
        "    o.c1 = float4(64.0/255.0, 192.0/255.0, 128.0/255.0, 1.0);\n"
        "    return o;\n"
        "}\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) {
        printf("CHECK msl_mrt_blend_att0: COMPILE_FAIL\n");
        printf("CHECK msl_mrt_blend_att1: COMPILE_FAIL\n");
        return;
    }
    uint32_t kAdd = 96;
    MTLFunctionConstantValues *fcv = [[MTLFunctionConstantValues alloc] init];
    [fcv setConstantValue:&kAdd type:MTLDataTypeUInt atIndex:0];
    id<MTLFunction> fs = [lib newFunctionWithName:@"fs_mrt" constantValues:fcv error:&err];
    if (!fs) {
        printf("CHECK msl_mrt_blend_att0: FUNC_FAIL\n");
        printf("CHECK msl_mrt_blend_att1: FUNC_FAIL\n");
        return;
    }

    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [lib newFunctionWithName:@"vs_mrt"];
    pd.fragmentFunction = fs;
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    pd.colorAttachments[0].blendingEnabled = YES;
    pd.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
    pd.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
    pd.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOne;
    pd.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
    pd.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
    pd.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorZero;
    pd.colorAttachments[1].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!pso) {
        printf("CHECK msl_mrt_blend_att0: PSO_FAIL\n");
        printf("CHECK msl_mrt_blend_att1: PSO_FAIL\n");
        return;
    }

    id<MTLTexture> t0 = makeColorTex(dev, 16, 16);
    id<MTLTexture> t1 = makeColorTex(dev, 16, 16);
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = t0;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
    rpd.colorAttachments[0].clearColor = MTLClearColorMake(64.0/255.0, 64.0/255.0, 0.0, 1.0);
    rpd.colorAttachments[1].texture = t1;
    rpd.colorAttachments[1].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[1].storeAction = MTLStoreActionStore;
    rpd.colorAttachments[1].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t r0[4], r1[4];
    readCenterRGBA(t0, r0);
    readCenterRGBA(t1, r1);
    printPixel("msl_mrt_blend_att0", r0);
    printPixel("msl_mrt_blend_att1", r1);
}

static void testDrawParamsWithVertexTexFlags(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "struct VOut { float4 pos [[position]]; float4 col; };\n"
        "vertex VOut vs_dp_vtf(uint vid [[vertex_id]], uint bv [[base_vertex]],\n"
        "                      uint bi [[base_instance]], texture2d<float> t [[texture(0)]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    VOut o;\n"
        "    o.pos = float4(pos[vid - bv], 0.0, 1.0);\n"
        "    float isNull = is_null_texture(t) ? 1.0 : 0.0;\n"
        "    o.col = float4(float(bv * 25u) / 255.0, float(bi * 25u) / 255.0, isNull, 1.0);\n"
        "    return o;\n"
        "}\n"
        "fragment float4 fs_dp_vtf(VOut in [[stage_in]]) { return in.col; }\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) { printf("CHECK msl_draw_params_vertex_tex_flags: COMPILE_FAIL\n"); return; }
    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [lib newFunctionWithName:@"vs_dp_vtf"];
    pd.fragmentFunction = [lib newFunctionWithName:@"fs_dp_vtf"];
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!pso) { printf("CHECK msl_draw_params_vertex_tex_flags: PSO_FAIL\n"); return; }

    uint16_t idx[3] = { 0, 1, 2 };
    id<MTLBuffer> ibuf = [dev newBufferWithBytes:idx length:sizeof(idx) options:MTLResourceStorageModeShared];
    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = tex;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc setVertexTexture:nil atIndex:0];
    [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                    indexCount:3
                     indexType:MTLIndexTypeUInt16
                   indexBuffer:ibuf
             indexBufferOffset:0
                 instanceCount:1
                    baseVertex:4
                  baseInstance:6];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t rgba[4];
    readCenterRGBA(tex, rgba);
    printPixel("msl_draw_params_vertex_tex_flags", rgba);
}

static void testDrawParamsIndirect(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "struct VOut { float4 pos [[position]]; float4 col; };\n"
        "vertex VOut vs_dp_ind(uint vid [[vertex_id]], uint bv [[base_vertex]], uint bi [[base_instance]]) {\n"
        "    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
        "    VOut o;\n"
        "    o.pos = float4(pos[vid - bv], 0.0, 1.0);\n"
        "    o.col = float4(float(bv * 30u) / 255.0, float(bi * 20u) / 255.0, 192.0 / 255.0, 1.0);\n"
        "    return o;\n"
        "}\n"
        "fragment float4 fs_dp_ind(VOut in [[stage_in]]) { return in.col; }\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) { printf("CHECK msl_draw_params_indirect: COMPILE_FAIL\n"); return; }
    MTLRenderPipelineDescriptor *pd = [[MTLRenderPipelineDescriptor alloc] init];
    pd.vertexFunction = [lib newFunctionWithName:@"vs_dp_ind"];
    pd.fragmentFunction = [lib newFunctionWithName:@"fs_dp_ind"];
    pd.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!pso) { printf("CHECK msl_draw_params_indirect: PSO_FAIL\n"); return; }

    uint16_t idx[3] = { 0, 1, 2 };
    id<MTLBuffer> ibuf = [dev newBufferWithBytes:idx length:sizeof(idx) options:MTLResourceStorageModeShared];
    MTLDrawIndexedPrimitivesIndirectArguments args = { 3, 1, 0, 4, 7 };
    id<MTLBuffer> argBuf = [dev newBufferWithBytes:&args length:sizeof(args) options:MTLResourceStorageModeShared];
    id<MTLTexture> tex = makeColorTex(dev, 16, 16);
    MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = tex;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    [enc setRenderPipelineState:pso];
    [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                     indexType:MTLIndexTypeUInt16
                   indexBuffer:ibuf
             indexBufferOffset:0
                indirectBuffer:argBuf
          indirectBufferOffset:0];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t rgba[4];
    readCenterRGBA(tex, rgba);
    printPixel("msl_draw_params_indirect", rgba);
}

static void testStorageMipCounts(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    NSString *src = @
        "#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "kernel void cs_mip(texture2d<float, access::write> dst [[texture(0)]],\n"
        "                   uint2 gid [[thread_position_in_grid]]) {\n"
        "    uint mips = dst.get_num_mip_levels();\n"
        "    float r = float(mips * 40u) / 255.0;\n"
        "    dst.write(float4(r, 0.25, 0.75, 1.0), gid);\n"
        "}\n";
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:src options:nil error:&err];
    if (!lib) { printf("CHECK msl_storage_mip_counts: COMPILE_FAIL\n"); return; }
    id<MTLFunction> fn = [lib newFunctionWithName:@"cs_mip"];
    id<MTLComputePipelineState> pso = [dev newComputePipelineStateWithFunction:fn error:&err];
    if (!pso) { printf("CHECK msl_storage_mip_counts: PSO_FAIL\n"); return; }

    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                 width:8 height:8 mipmapped:YES];
    d.usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModeShared;
    id<MTLTexture> tex = [dev newTextureWithDescriptor:d];

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
    [enc setComputePipelineState:pso];
    [enc setTexture:tex atIndex:0];
    [enc dispatchThreads:MTLSizeMake(8, 8, 1) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t rgba[4];
    readCenterRGBA(tex, rgba);
    printPixel("msl_storage_mip_counts", rgba);
}

static void testMetallib(id<MTLDevice> dev, const char *path) {
    NSData *data = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:path]];
    if (!data) { printf("CHECK iterm2_metallib: READ_FAIL\n"); return; }
    dispatch_data_t dd = dispatch_data_create(data.bytes, data.length, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithData:dd error:&err];
    if (!lib) {
        printf("CHECK iterm2_metallib: LOAD_FAIL\n");
        return;
    }
    NSArray<NSString *> *names = [lib functionNames];
    NSUInteger loaded = 0;
    for (NSString *n in names) {
        if ([lib newFunctionWithName:n] != nil) loaded++;
    }
    printf("CHECK iterm2_metallib: functions=%lu loaded=%lu\n",
           (unsigned long)names.count, (unsigned long)loaded);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        const char *metallibPath = NULL;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--metallib") == 0 && i + 1 < argc) {
                metallibPath = argv[++i];
            }
        }
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            fprintf(stderr, "No Metal device\n");
            return 1;
        }
        id<MTLCommandQueue> q = [dev newCommandQueue];
        testSolidQuad(dev, q);
        testHelperStructSwitch(dev, q);
        testDrawParameters(dev, q);
        testDrawParamsWithNullTexture(dev, q);
        testDrawParamsWithVertexTexFlags(dev, q);
        testDrawParamsIndirect(dev, q);
        testGatedDepth(dev, q);
        testVecNumericLimits(dev, q);
        testMRTBlendFConst(dev, q);
        testStorageMipCounts(dev, q);

        checkErrorCase(dev, "msl_err_syntax",
            @"#include <metal_stdlib>\nusing namespace metal;\nfragment float4 bad( { return float4(1); }\n");
        checkErrorCase(dev, "msl_err_type",
            @"#include <metal_stdlib>\nusing namespace metal;\nfragment float4 bad() { float4 x = 1; int *p = x; return float4(1); }\n");
        checkErrorCase(dev, "msl_err_undeclared",
            @"#include <metal_stdlib>\nusing namespace metal;\nfragment float4 bad() { return nonexistent_var; }\n");

        if (metallibPath) {
            testMetallib(dev, metallibPath);
        }
        printf("METAL-SHADER-COMPILER-TEST-DONE\n");
    }
    return 0;
}
