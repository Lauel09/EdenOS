/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * metal_encoder_state_test.m
 * macOS-first parity probe for Metal render/stencil/blit encoder state and
 * CAMetalLayer swapchain slot retirement. Prints exact CHECK lines so the
 * host (macOS arm64) and EdenOS (arm64 HVF) can be compared line-for-line.
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static NSString *const kShaderSrc = @
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"\n"
"struct VOut {\n"
"    float4 pos [[position]];\n"
"    float4 col;\n"
"};\n"
"\n"
"struct VIn {\n"
"    float4 pos;\n"
"    float4 col;\n"
"};\n"
"\n"
"vertex VOut vs_direct(const device VIn *verts [[buffer(0)]], uint vid [[vertex_id]]) {\n"
"    VOut o;\n"
"    o.pos = verts[vid].pos;\n"
"    o.col = verts[vid].col;\n"
"    return o;\n"
"}\n"
"\n"
"fragment float4 fs_color(VOut in [[stage_in]]) {\n"
"    return in.col;\n"
"}\n"
"\n"
"vertex VOut vs_tex(uint vid [[vertex_id]],\n"
"                   texture2d<float> vtex [[texture(0)]],\n"
"                   sampler vsamp [[sampler(0)]]) {\n"
"    float2 pts[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };\n"
"    VOut o;\n"
"    o.pos = float4(pts[vid], 0.0, 1.0);\n"
"    o.col = vtex.sample(vsamp, float2(0.25, 0.25), level(0.0));\n"
"    return o;\n"
"}\n"
"\n"
"struct TexVOut {\n"
"    float4 pos [[position]];\n"
"    float2 uv;\n"
"};\n"
"\n"
"vertex TexVOut vs_quad(uint vid [[vertex_id]]) {\n"
"    float2 pts[6] = {\n"
"        float2(-1.0, -1.0), float2( 1.0, -1.0), float2(-1.0,  1.0),\n"
"        float2(-1.0,  1.0), float2( 1.0, -1.0), float2( 1.0,  1.0)\n"
"    };\n"
"    float2 uvs[6] = {\n"
"        float2(0.0, 1.0), float2(1.0, 1.0), float2(0.0, 0.0),\n"
"        float2(0.0, 0.0), float2(1.0, 1.0), float2(1.0, 0.0)\n"
"    };\n"
"    TexVOut o;\n"
"    o.pos = float4(pts[vid], 0.0, 1.0);\n"
"    o.uv = uvs[vid];\n"
"    return o;\n"
"}\n"
"\n"
"fragment float4 fs_sample(TexVOut in [[stage_in]],\n"
"                          texture2d<float> ftex [[texture(0)]],\n"
"                          sampler fsamp [[sampler(0)]]) {\n"
"    return ftex.sample(fsamp, in.uv);\n"
"}\n";

typedef struct {
    float pos[4];
    float col[4];
} VertexPC;

static id<MTLTexture> makeColorTex(id<MTLDevice> dev, NSUInteger w, NSUInteger h,
                                   MTLStorageMode sm, MTLTextureUsage usage, BOOL mipmapped) {
    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                  width:w
                                                                                 height:h
                                                                              mipmapped:mipmapped];
    td.storageMode = sm;
    td.resourceOptions = (sm == MTLStorageModePrivate) ? MTLResourceStorageModePrivate
                                                       : MTLResourceStorageModeShared;
    td.usage = usage;
    return [[dev newTextureWithDescriptor:td] autorelease];
}

static id<MTLTexture> makeDepthStencilTex(id<MTLDevice> dev, NSUInteger w, NSUInteger h) {
    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float_Stencil8
                                                                                  width:w
                                                                                 height:h
                                                                              mipmapped:NO];
    td.storageMode = MTLStorageModePrivate;
    td.resourceOptions = MTLResourceStorageModePrivate;
    td.usage = MTLTextureUsageRenderTarget;
    return [[dev newTextureWithDescriptor:td] autorelease];
}

static void readPixel(id<MTLTexture> tex, NSUInteger x, NSUInteger y, uint8_t rgba[4]) {
    memset(rgba, 0, 4);
    [tex getBytes:rgba bytesPerRow:4 fromRegion:MTLRegionMake2D(x, y, 1, 1) mipmapLevel:0];
}

static int nearU8(uint8_t a, uint8_t b, int tol) {
    int d = (int)a - (int)b;
    return d >= -tol && d <= tol;
}

static id<MTLRenderPipelineState> makePipeline(id<MTLDevice> dev, id<MTLLibrary> lib,
                                               NSString *vsName, NSString *fsName,
                                               MTLPixelFormat depthFmt, MTLPixelFormat stencilFmt,
                                               BOOL blendConst) {
    MTLRenderPipelineDescriptor *rpd = [[[MTLRenderPipelineDescriptor alloc] init] autorelease];
    rpd.vertexFunction = [[lib newFunctionWithName:vsName] autorelease];
    rpd.fragmentFunction = [[lib newFunctionWithName:fsName] autorelease];
    rpd.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
    if (blendConst) {
        rpd.colorAttachments[0].blendingEnabled = YES;
        rpd.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorBlendColor;
        rpd.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusBlendColor;
        rpd.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
        rpd.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorBlendAlpha;
        rpd.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorZero;
        rpd.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
    }
    rpd.depthAttachmentPixelFormat = depthFmt;
    rpd.stencilAttachmentPixelFormat = stencilFmt;
    NSError *err = nil;
    id<MTLRenderPipelineState> pso = [[dev newRenderPipelineStateWithDescriptor:rpd error:&err] autorelease];
    if (!pso) {
        fprintf(stderr, "pipeline(%s/%s) failed: %s\n",
                [vsName UTF8String], [fsName UTF8String],
                err ? [[err localizedDescription] UTF8String] : "unknown");
    }
    return pso;
}

/* 1. Cull mode + front-facing winding */
static int testCullWinding(id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLRenderPipelineState> pso) {
    id<MTLTexture> rt = makeColorTex(dev, 32, 32, MTLStorageModeShared, MTLTextureUsageRenderTarget, NO);
    /* Left half: CCW triangle in NDC (y-up -> screen CW? Metal NDC: CCW=(-1,-1),(0,-1),(-1,1)) */
    /* Right half: CW triangle in NDC: (0,-1),(0,1),(1,-1) */
    VertexPC verts[6] = {
        /* Left (x in [-1, 0], CCW in NDC -> front when CCW) - RED */
        {{-0.9f, -0.9f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        {{-0.1f, -0.9f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        {{-0.5f,  0.9f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        /* Right (x in [0, 1], CW in NDC -> front when CW) - GREEN */
        {{ 0.1f, -0.9f, 0.5f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}},
        {{ 0.5f,  0.9f, 0.5f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}},
        {{ 0.9f, -0.9f, 0.5f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}},
    };

    uint8_t leftCCW[4], rightCCW[4], leftCW[4], rightCW[4];
    for (int pass = 0; pass < 2; pass++) {
        MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
        rp.colorAttachments[0].texture = rt;
        rp.colorAttachments[0].loadAction = MTLLoadActionClear;
        rp.colorAttachments[0].storeAction = MTLStoreActionStore;
        rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
        [enc setRenderPipelineState:pso];
        [enc setCullMode:MTLCullModeBack];
        [enc setFrontFacingWinding:(pass == 0) ? MTLWindingCounterClockwise : MTLWindingClockwise];
        [enc setVertexBytes:verts length:sizeof(verts) atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        if (pass == 0) {
            readPixel(rt, 8, 16, leftCCW);
            readPixel(rt, 24, 16, rightCCW);
        } else {
            readPixel(rt, 8, 16, leftCW);
            readPixel(rt, 24, 16, rightCW);
        }
    }
    int ok = (leftCCW[0] > 200 && rightCCW[1] == 0) &&
             (leftCW[0] == 0 && rightCW[1] > 200);
    printf("CHECK cull_winding: %s\n", ok ? "PASS" : "FAIL");
    if (!ok) {
        fprintf(stderr, "cull_winding: ccw=(%u,%u) cw=(%u,%u)\n",
                leftCCW[0], rightCCW[1], leftCW[0], rightCW[1]);
    }
    return ok;
}

/* 2. Triangle fill mode (Lines vs Fill) */
static int testTriangleFillMode(id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLRenderPipelineState> pso) {
    id<MTLTexture> rt = makeColorTex(dev, 32, 32, MTLStorageModeShared, MTLTextureUsageRenderTarget, NO);
    VertexPC tri[3] = {
        {{-0.9f, -0.9f, 0.5f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
        {{ 0.9f, -0.9f, 0.5f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
        {{ 0.0f,  0.9f, 0.5f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    };
    uint8_t centerLines[4], centerFill[4];
    for (int pass = 0; pass < 2; pass++) {
        MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
        rp.colorAttachments[0].texture = rt;
        rp.colorAttachments[0].loadAction = MTLLoadActionClear;
        rp.colorAttachments[0].storeAction = MTLStoreActionStore;
        rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
        [enc setRenderPipelineState:pso];
        [enc setTriangleFillMode:(pass == 0) ? MTLTriangleFillModeLines : MTLTriangleFillModeFill];
        [enc setVertexBytes:tri length:sizeof(tri) atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        if (pass == 0) readPixel(rt, 16, 20, centerLines);
        else readPixel(rt, 16, 20, centerFill);
    }
    int ok = (centerLines[2] == 0) && (centerFill[2] > 200);
    printf("CHECK triangle_fill_lines: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 3. Depth clip mode (Clip vs Clamp) */
static int testDepthClipMode(id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLRenderPipelineState> psoDS) {
    id<MTLTexture> rt = makeColorTex(dev, 16, 16, MTLStorageModeShared, MTLTextureUsageRenderTarget, NO);
    id<MTLTexture> dsTex = makeDepthStencilTex(dev, 16, 16);
    MTLDepthStencilDescriptor *dsd = [[[MTLDepthStencilDescriptor alloc] init] autorelease];
    dsd.depthCompareFunction = MTLCompareFunctionLessEqual;
    dsd.depthWriteEnabled = YES;
    id<MTLDepthStencilState> dss = [[dev newDepthStencilStateWithDescriptor:dsd] autorelease];

    /* z = 1.5 is beyond far plane (1.0): clipped in Clip mode, clamped to 1.0 in Clamp mode */
    VertexPC tri[3] = {
        {{-1.0f, -1.0f, 1.5f, 1.0f}, {1.0f, 1.0f, 0.0f, 1.0f}},
        {{ 3.0f, -1.0f, 1.5f, 1.0f}, {1.0f, 1.0f, 0.0f, 1.0f}},
        {{-1.0f,  3.0f, 1.5f, 1.0f}, {1.0f, 1.0f, 0.0f, 1.0f}},
    };
    uint8_t pxClip[4], pxClamp[4];
    for (int pass = 0; pass < 2; pass++) {
        MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
        rp.colorAttachments[0].texture = rt;
        rp.colorAttachments[0].loadAction = MTLLoadActionClear;
        rp.colorAttachments[0].storeAction = MTLStoreActionStore;
        rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
        rp.depthAttachment.texture = dsTex;
        rp.depthAttachment.loadAction = MTLLoadActionClear;
        rp.depthAttachment.storeAction = MTLStoreActionDontCare;
        rp.depthAttachment.clearDepth = 1.0;
        rp.stencilAttachment.texture = dsTex;
        rp.stencilAttachment.loadAction = MTLLoadActionClear;
        rp.stencilAttachment.storeAction = MTLStoreActionDontCare;
        rp.stencilAttachment.clearStencil = 0;

        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
        [enc setRenderPipelineState:psoDS];
        [enc setDepthStencilState:dss];
        [enc setDepthClipMode:(pass == 0) ? MTLDepthClipModeClip : MTLDepthClipModeClamp];
        [enc setVertexBytes:tri length:sizeof(tri) atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        if (pass == 0) readPixel(rt, 8, 8, pxClip);
        else readPixel(rt, 8, 8, pxClamp);
    }
    int ok = (pxClip[0] == 0 && pxClip[1] == 0) && (pxClamp[0] > 200 && pxClamp[1] > 200);
    printf("CHECK depth_clip_clamp: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 4. Depth bias */
static int testDepthBias(id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLRenderPipelineState> psoDS) {
    id<MTLTexture> rt = makeColorTex(dev, 16, 16, MTLStorageModeShared, MTLTextureUsageRenderTarget, NO);
    id<MTLTexture> dsTex = makeDepthStencilTex(dev, 16, 16);
    MTLDepthStencilDescriptor *dsd = [[[MTLDepthStencilDescriptor alloc] init] autorelease];
    dsd.depthCompareFunction = MTLCompareFunctionLess;
    dsd.depthWriteEnabled = YES;
    id<MTLDepthStencilState> dss = [[dev newDepthStencilStateWithDescriptor:dsd] autorelease];

    VertexPC red[3] = {
        {{-1.0f, -1.0f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        {{ 3.0f, -1.0f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        {{-1.0f,  3.0f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
    };
    VertexPC green[3] = {
        {{-1.0f, -1.0f, 0.5f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}},
        {{ 3.0f, -1.0f, 0.5f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}},
        {{-1.0f,  3.0f, 0.5f, 1.0f}, {0.0f, 1.0f, 0.0f, 1.0f}},
    };
    uint8_t pxNoBias[4], pxBiased[4];
    for (int pass = 0; pass < 2; pass++) {
        MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
        rp.colorAttachments[0].texture = rt;
        rp.colorAttachments[0].loadAction = MTLLoadActionClear;
        rp.colorAttachments[0].storeAction = MTLStoreActionStore;
        rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
        rp.depthAttachment.texture = dsTex;
        rp.depthAttachment.loadAction = MTLLoadActionClear;
        rp.depthAttachment.storeAction = MTLStoreActionDontCare;
        rp.depthAttachment.clearDepth = 1.0;
        rp.stencilAttachment.texture = dsTex;
        rp.stencilAttachment.loadAction = MTLLoadActionClear;
        rp.stencilAttachment.storeAction = MTLStoreActionDontCare;
        rp.stencilAttachment.clearStencil = 0;

        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
        [enc setRenderPipelineState:psoDS];
        [enc setDepthStencilState:dss];
        [enc setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
        [enc setVertexBytes:red length:sizeof(red) atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        if (pass == 1) {
            [enc setDepthBias:-100.0f slopeScale:0.0f clamp:0.0f];
        }
        [enc setVertexBytes:green length:sizeof(green) atIndex:0];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        if (pass == 0) readPixel(rt, 8, 8, pxNoBias);
        else readPixel(rt, 8, 8, pxBiased);
    }
    int ok = (pxNoBias[0] > 200 && pxNoBias[1] == 0) &&
             (pxBiased[0] == 0 && pxBiased[1] > 200);
    printf("CHECK depth_bias: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 5. Blend color */
static int testBlendColor(id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLRenderPipelineState> psoBlend) {
    id<MTLTexture> rt = makeColorTex(dev, 16, 16, MTLStorageModeShared, MTLTextureUsageRenderTarget, NO);
    VertexPC white[3] = {
        {{-1.0f, -1.0f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
        {{ 3.0f, -1.0f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
        {{-1.0f,  3.0f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    };
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = rt;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
    [enc setRenderPipelineState:psoBlend];
    [enc setBlendColorRed:0.25f green:0.50f blue:0.75f alpha:1.0f];
    [enc setVertexBytes:white length:sizeof(white) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t px[4];
    readPixel(rt, 8, 8, px);
    int ok = nearU8(px[0], 64, 2) && nearU8(px[1], 128, 2) && nearU8(px[2], 191, 2) && nearU8(px[3], 255, 2);
    printf("CHECK blend_color: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 6. Stencil front/back descriptors + front/back reference values */
static int testStencilFrontBack(id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLRenderPipelineState> psoDS) {
    id<MTLTexture> rt = makeColorTex(dev, 32, 32, MTLStorageModeShared, MTLTextureUsageRenderTarget, NO);
    id<MTLTexture> dsTex = makeDepthStencilTex(dev, 32, 32);

    /* Write stencil: front (CCW) writes 7, back (CW) writes 3 */
    MTLStencilDescriptor *sWrite = [[[MTLStencilDescriptor alloc] init] autorelease];
    sWrite.stencilCompareFunction = MTLCompareFunctionAlways;
    sWrite.stencilFailureOperation = MTLStencilOperationKeep;
    sWrite.depthFailureOperation = MTLStencilOperationKeep;
    sWrite.depthStencilPassOperation = MTLStencilOperationReplace;
    sWrite.readMask = 0xFF;
    sWrite.writeMask = 0xFF;

    MTLDepthStencilDescriptor *dsWriteDesc = [[[MTLDepthStencilDescriptor alloc] init] autorelease];
    dsWriteDesc.depthCompareFunction = MTLCompareFunctionAlways;
    dsWriteDesc.depthWriteEnabled = NO;
    dsWriteDesc.frontFaceStencil = sWrite;
    dsWriteDesc.backFaceStencil = sWrite;
    id<MTLDepthStencilState> dsWrite = [[dev newDepthStencilStateWithDescriptor:dsWriteDesc] autorelease];

    /* Test stencil == ref */
    MTLStencilDescriptor *sTest = [[[MTLStencilDescriptor alloc] init] autorelease];
    sTest.stencilCompareFunction = MTLCompareFunctionEqual;
    sTest.stencilFailureOperation = MTLStencilOperationKeep;
    sTest.depthFailureOperation = MTLStencilOperationKeep;
    sTest.depthStencilPassOperation = MTLStencilOperationKeep;
    sTest.readMask = 0xFF;
    sTest.writeMask = 0x00;

    MTLDepthStencilDescriptor *dsTestDesc = [[[MTLDepthStencilDescriptor alloc] init] autorelease];
    dsTestDesc.depthCompareFunction = MTLCompareFunctionAlways;
    dsTestDesc.depthWriteEnabled = NO;
    dsTestDesc.frontFaceStencil = sTest;
    dsTestDesc.backFaceStencil = sTest;
    id<MTLDepthStencilState> dsTest = [[dev newDepthStencilStateWithDescriptor:dsTestDesc] autorelease];

    VertexPC halves[6] = {
        /* Left: CCW (front) */
        {{-0.95f, -0.95f, 0.5f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
        {{-0.05f, -0.95f, 0.5f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
        {{-0.50f,  0.95f, 0.5f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
        /* Right: CW (back) */
        {{ 0.05f, -0.95f, 0.5f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
        {{ 0.50f,  0.95f, 0.5f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
        {{ 0.95f, -0.95f, 0.5f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}},
    };
    VertexPC fullRed[3] = {
        {{-1.0f, -1.0f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        {{ 3.0f, -1.0f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
        {{-1.0f,  3.0f, 0.5f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},
    };
    VertexPC fullBlue[3] = {
        {{-1.0f, -1.0f, 0.5f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
        {{ 3.0f, -1.0f, 0.5f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
        {{-1.0f,  3.0f, 0.5f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    };

    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = rt;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    rp.depthAttachment.texture = dsTex;
    rp.depthAttachment.loadAction = MTLLoadActionClear;
    rp.depthAttachment.storeAction = MTLStoreActionDontCare;
    rp.depthAttachment.clearDepth = 1.0;
    rp.stencilAttachment.texture = dsTex;
    rp.stencilAttachment.loadAction = MTLLoadActionClear;
    rp.stencilAttachment.storeAction = MTLStoreActionStore;
    rp.stencilAttachment.clearStencil = 0;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
    [enc setRenderPipelineState:psoDS];
    [enc setCullMode:MTLCullModeNone];
    [enc setFrontFacingWinding:MTLWindingCounterClockwise];
    [enc setDepthStencilState:dsWrite];
    [enc setStencilFrontReferenceValue:7 backReferenceValue:3];
    [enc setVertexBytes:halves length:sizeof(halves) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];

    [enc setDepthStencilState:dsTest];
    [enc setStencilReferenceValue:7];
    [enc setVertexBytes:fullRed length:sizeof(fullRed) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

    [enc setStencilReferenceValue:3];
    [enc setVertexBytes:fullBlue length:sizeof(fullBlue) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t leftPx[4], rightPx[4];
    readPixel(rt, 8, 16, leftPx);
    readPixel(rt, 24, 16, rightPx);
    int ok = (leftPx[0] > 200 && leftPx[2] == 0) && (rightPx[0] == 0 && rightPx[2] > 200);
    printf("CHECK stencil_front_back: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 7. Visibility result mode */
static int testVisibilityResult(id<MTLDevice> dev, id<MTLCommandQueue> q, id<MTLRenderPipelineState> pso) {
    id<MTLTexture> rt = makeColorTex(dev, 16, 16, MTLStorageModeShared, MTLTextureUsageRenderTarget, NO);
    id<MTLBuffer> visBuf = [[dev newBufferWithLength:16 options:MTLResourceStorageModeShared] autorelease];
    memset([visBuf contents], 0xAA, 16);

    VertexPC visible[3] = {
        {{-0.5f, -0.5f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
        {{ 0.5f, -0.5f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
        {{ 0.0f,  0.5f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    };
    VertexPC offscreen[3] = {
        {{ 2.0f,  2.0f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
        {{ 3.0f,  2.0f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
        {{ 2.5f,  3.0f, 0.5f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    };

    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = rt;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    rp.visibilityResultBuffer = visBuf;

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
    [enc setRenderPipelineState:pso];
    [enc setVisibilityResultMode:MTLVisibilityResultModeBoolean offset:0];
    [enc setVertexBytes:visible length:sizeof(visible) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

    [enc setVisibilityResultMode:MTLVisibilityResultModeBoolean offset:8];
    [enc setVertexBytes:offscreen length:sizeof(offscreen) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

    [enc setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    const uint64_t *res = (const uint64_t *)[visBuf contents];
    int ok = (res[0] != 0) && (res[1] == 0);
    printf("CHECK visibility_result: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 8. Vertex texture + vertex sampler + useResource:usage:stages: */
static int testVertexTextureAndUseResource(id<MTLDevice> dev, id<MTLCommandQueue> q,
                                           id<MTLRenderPipelineState> psoVTex) {
    id<MTLTexture> rt = makeColorTex(dev, 8, 8, MTLStorageModeShared, MTLTextureUsageRenderTarget, NO);
    id<MTLTexture> vtex = makeColorTex(dev, 2, 2, MTLStorageModeShared, MTLTextureUsageShaderRead, NO);
    uint8_t src[16];
    for (int i = 0; i < 4; i++) {
        src[i * 4 + 0] = 40;
        src[i * 4 + 1] = 180;
        src[i * 4 + 2] = 220;
        src[i * 4 + 3] = 255;
    }
    [vtex replaceRegion:MTLRegionMake2D(0, 0, 2, 2) mipmapLevel:0 withBytes:src bytesPerRow:8];

    MTLSamplerDescriptor *sd = [[[MTLSamplerDescriptor alloc] init] autorelease];
    sd.minFilter = MTLSamplerMinMagFilterNearest;
    sd.magFilter = MTLSamplerMinMagFilterNearest;
    id<MTLSamplerState> samp = [[dev newSamplerStateWithDescriptor:sd] autorelease];

    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = rt;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
    [enc setRenderPipelineState:psoVTex];
    [enc useResource:vtex usage:MTLResourceUsageRead stages:MTLRenderStageVertex];
    [enc setVertexTexture:vtex atIndex:0];
    [enc setVertexSamplerState:samp lodMinClamp:0.0f lodMaxClamp:0.0f atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t px[4];
    readPixel(rt, 4, 4, px);
    int ok = nearU8(px[0], 40, 2) && nearU8(px[1], 180, 2) && nearU8(px[2], 220, 2) && nearU8(px[3], 255, 2);
    printf("CHECK vertex_tex_use_resource: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 9. GPU Buffer <-> Texture round-trips (CPU->buf->blit->tex->render AND render->tex->blit->shared buf->CPU) */
static int testBlitBufferTextureRoundtrip(id<MTLDevice> dev, id<MTLCommandQueue> q,
                                          id<MTLRenderPipelineState> psoSample) {
    const NSUInteger W = 4, H = 4;
    const NSUInteger bpr = W * 4;
    const NSUInteger totalBytes = bpr * H;

    /* Path A: CPU -> shared buffer -> GPU blit -> private texture -> render -> private RT */
    /* Path B (same command buffer!): private RT -> GPU blit -> shared readback buffer -> CPU */
    id<MTLBuffer> uploadBuf = [[dev newBufferWithLength:totalBytes options:MTLResourceStorageModeShared] autorelease];
    id<MTLBuffer> readbackBuf = [[dev newBufferWithLength:totalBytes options:MTLResourceStorageModeShared] autorelease];
    uint8_t *up = (uint8_t *)[uploadBuf contents];
    for (NSUInteger y = 0; y < H; y++) {
        for (NSUInteger x = 0; x < W; x++) {
            NSUInteger off = (y * W + x) * 4;
            up[off + 0] = (uint8_t)(20 + x * 50);
            up[off + 1] = (uint8_t)(30 + y * 50);
            up[off + 2] = (uint8_t)(100 + (x + y) * 20);
            up[off + 3] = 255;
        }
    }
    memset([readbackBuf contents], 0, totalBytes);

    id<MTLTexture> privSrcTex = makeColorTex(dev, W, H, MTLStorageModePrivate, MTLTextureUsageShaderRead, NO);
    id<MTLTexture> privRT = makeColorTex(dev, W, H, MTLStorageModePrivate, MTLTextureUsageRenderTarget, NO);

    MTLSamplerDescriptor *sd = [[[MTLSamplerDescriptor alloc] init] autorelease];
    sd.minFilter = MTLSamplerMinMagFilterNearest;
    sd.magFilter = MTLSamplerMinMagFilterNearest;
    id<MTLSamplerState> samp = [[dev newSamplerStateWithDescriptor:sd] autorelease];

    id<MTLCommandBuffer> cb = [q commandBuffer];

    /* Step 1: Blit shared buffer -> private texture */
    id<MTLBlitCommandEncoder> b1 = [cb blitCommandEncoder];
    [b1 copyFromBuffer:uploadBuf
          sourceOffset:0
     sourceBytesPerRow:bpr
   sourceBytesPerImage:totalBytes
            sourceSize:MTLSizeMake(W, H, 1)
             toTexture:privSrcTex
      destinationSlice:0
      destinationLevel:0
     destinationOrigin:MTLOriginMake(0, 0, 0)
               options:MTLBlitOptionNone];
    [b1 endEncoding];

    /* Step 2: Render sampling private texture -> private render target */
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = privRT;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
    id<MTLRenderCommandEncoder> ren = [cb renderCommandEncoderWithDescriptor:rp];
    [ren setRenderPipelineState:psoSample];
    [ren setFragmentTexture:privSrcTex atIndex:0];
    [ren setFragmentSamplerState:samp atIndex:0];
    [ren drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
    [ren endEncoding];

    /* Step 3: Blit private render target -> shared readback buffer */
    id<MTLBlitCommandEncoder> b2 = [cb blitCommandEncoder];
    [b2 copyFromTexture:privRT
            sourceSlice:0
            sourceLevel:0
           sourceOrigin:MTLOriginMake(0, 0, 0)
             sourceSize:MTLSizeMake(W, H, 1)
               toBuffer:readbackBuf
      destinationOffset:0
 destinationBytesPerRow:bpr
destinationBytesPerImage:totalBytes
                options:MTLBlitOptionNone];
    [b2 endEncoding];

    [cb commit];
    [cb waitUntilCompleted];

    const uint8_t *rb = (const uint8_t *)[readbackBuf contents];
    int ok = 1;
    for (NSUInteger i = 0; i < totalBytes; i++) {
        if (!nearU8(rb[i], up[i], 2)) {
            ok = 0;
            fprintf(stderr, "roundtrip mismatch at byte %lu: got=%u exp=%u\n",
                    (unsigned long)i, rb[i], up[i]);
            break;
        }
    }
    printf("CHECK blit_buf_tex_roundtrip: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 10. generateMipmapsForTexture + copyFromTexture with non-zero sourceLevel */
static int testBlitMipmapsAndLevelCopy(id<MTLDevice> dev, id<MTLCommandQueue> q) {
    id<MTLTexture> mipTex = makeColorTex(dev, 16, 16, MTLStorageModeShared,
                                         MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget, YES);
    id<MTLTexture> dstTex = makeColorTex(dev, 4, 4, MTLStorageModeShared, MTLTextureUsageShaderRead, NO);
    uint8_t lvl0[16 * 16 * 4];
    for (int i = 0; i < 16 * 16; i++) {
        lvl0[i * 4 + 0] = 80;
        lvl0[i * 4 + 1] = 160;
        lvl0[i * 4 + 2] = 240;
        lvl0[i * 4 + 3] = 255;
    }
    [mipTex replaceRegion:MTLRegionMake2D(0, 0, 16, 16) mipmapLevel:0 withBytes:lvl0 bytesPerRow:16 * 4];

    id<MTLCommandBuffer> cb = [q commandBuffer];
    id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
    [blit generateMipmapsForTexture:mipTex];
    /* Mip level 2 of 16x16 is 4x4 */
    [blit copyFromTexture:mipTex
              sourceSlice:0
              sourceLevel:2
             sourceOrigin:MTLOriginMake(0, 0, 0)
               sourceSize:MTLSizeMake(4, 4, 1)
                toTexture:dstTex
         destinationSlice:0
         destinationLevel:0
        destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit endEncoding];
    [cb commit];
    [cb waitUntilCompleted];

    uint8_t px[4];
    readPixel(dstTex, 2, 2, px);
    int ok = nearU8(px[0], 80, 2) && nearU8(px[1], 160, 2) && nearU8(px[2], 240, 2) && nearU8(px[3], 255, 2);
    printf("CHECK blit_mipmaps_level_copy: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

/* 11. CAMetalLayer slot retirement: maximumDrawableCount 2 & 3, resize, allowsNextDrawableTimeout */
static int testCAMetalLayerSlots(id<MTLDevice> dev) {
    int ok = 1;

    /* Part A: maximumDrawableCount = 2 and 3 — 8 presented frames each without deadlock */
    NSUInteger counts[2] = { 2, 3 };
    for (int ci = 0; ci < 2; ci++) {
        CAMetalLayer *layer = [[[CAMetalLayer alloc] init] autorelease];
        layer.device = dev;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer.drawableSize = CGSizeMake(64, 64);
        layer.maximumDrawableCount = counts[ci];
        layer.allowsNextDrawableTimeout = YES;

        id<MTLTexture> prevTex = nil;
        for (int f = 0; f < 8; f++) {
            @autoreleasepool {
                id<CAMetalDrawable> d = [layer nextDrawable];
                if (!d || !d.texture) {
                    fprintf(stderr, "CAMetalLayer count=%lu frame=%d returned nil\n",
                            (unsigned long)counts[ci], f);
                    ok = 0;
                    break;
                }
                if (prevTex && d.texture == prevTex) {
                    fprintf(stderr, "CAMetalLayer count=%lu frame=%d reused still-displayed slot!\n",
                            (unsigned long)counts[ci], f);
                    ok = 0;
                    break;
                }
                prevTex = d.texture;
                [d present];
            }
        }
    }

    /* Part B: resize while holding an unpresented old drawable + stale present/dealloc */
    {
        CAMetalLayer *layer = [[[CAMetalLayer alloc] init] autorelease];
        layer.device = dev;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer.drawableSize = CGSizeMake(64, 64);
        layer.maximumDrawableCount = 2;
        layer.allowsNextDrawableTimeout = YES;

        id<CAMetalDrawable> stale = nil;
        @autoreleasepool {
            stale = [[layer nextDrawable] retain];
        }
        if (!stale || stale.texture.width != 64 || stale.texture.height != 64) {
            ok = 0;
        }
        layer.drawableSize = CGSizeMake(128, 96);
        id<CAMetalDrawable> fresh1 = nil;
        @autoreleasepool {
            fresh1 = [[layer nextDrawable] retain];
        }
        if (!fresh1 || fresh1.texture.width != 128 || fresh1.texture.height != 96) {
            ok = 0;
        }
        [fresh1 present];
        /* Releasing stale drawable from old generation must not corrupt new ring */
        [stale release];
        [fresh1 release];

        @autoreleasepool {
            id<CAMetalDrawable> fresh2 = [layer nextDrawable];
            if (!fresh2 || fresh2.texture.width != 128 || fresh2.texture.height != 96) {
                ok = 0;
            } else {
                [fresh2 present];
            }
        }
    }

    /* Part C: allowsNextDrawableTimeout must never deadlock when maximumDrawableCount
     * drawables are held; releasing a held drawable must allow subsequent acquisition. */
    {
        CAMetalLayer *layer = [[[CAMetalLayer alloc] init] autorelease];
        layer.device = dev;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer.drawableSize = CGSizeMake(32, 32);
        layer.maximumDrawableCount = 2;
        layer.allowsNextDrawableTimeout = YES;

        id<CAMetalDrawable> d1 = nil;
        id<CAMetalDrawable> d2 = nil;
        id<CAMetalDrawable> d3 = nil;
        @autoreleasepool {
            d1 = [[layer nextDrawable] retain];
            d2 = [[layer nextDrawable] retain];
            d3 = [[layer nextDrawable] retain]; /* returns nil on timeout or fresh drawable; must not hang */
        }
        if (!d1 || !d2) {
            fprintf(stderr, "CAMetalLayer timeout check failed: d1=%p d2=%p\n", d1, d2);
            ok = 0;
        }
        [d3 release];
        [d1 release];
        @autoreleasepool {
            id<CAMetalDrawable> d4 = [layer nextDrawable];
            if (!d4) {
                fprintf(stderr, "CAMetalLayer failed to recover after releasing held drawable\n");
                ok = 0;
            } else {
                [d4 present];
            }
        }
        [d2 release];
    }

    printf("CHECK cametallayer_slots: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

int main(void) {
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            fprintf(stderr, "MTLCreateSystemDefaultDevice returned nil\n");
            return 1;
        }
        id<MTLCommandQueue> q = [[dev newCommandQueue] autorelease];
        NSError *err = nil;
        id<MTLLibrary> lib = [[dev newLibraryWithSource:kShaderSrc options:nil error:&err] autorelease];
        if (!lib) {
            fprintf(stderr, "newLibraryWithSource failed: %s\n",
                    err ? [[err localizedDescription] UTF8String] : "unknown");
            return 1;
        }

        id<MTLRenderPipelineState> psoBasic =
            makePipeline(dev, lib, @"vs_direct", @"fs_color", MTLPixelFormatInvalid, MTLPixelFormatInvalid, NO);
        id<MTLRenderPipelineState> psoDS =
            makePipeline(dev, lib, @"vs_direct", @"fs_color",
                         MTLPixelFormatDepth32Float_Stencil8, MTLPixelFormatDepth32Float_Stencil8, NO);
        id<MTLRenderPipelineState> psoBlend =
            makePipeline(dev, lib, @"vs_direct", @"fs_color", MTLPixelFormatInvalid, MTLPixelFormatInvalid, YES);
        id<MTLRenderPipelineState> psoVTex =
            makePipeline(dev, lib, @"vs_tex", @"fs_color", MTLPixelFormatInvalid, MTLPixelFormatInvalid, NO);
        id<MTLRenderPipelineState> psoSample =
            makePipeline(dev, lib, @"vs_quad", @"fs_sample", MTLPixelFormatInvalid, MTLPixelFormatInvalid, NO);
        if (!psoBasic || !psoDS || !psoBlend || !psoVTex || !psoSample) {
            return 1;
        }

        int allOk = 1;
        allOk &= testCullWinding(dev, q, psoBasic);
        allOk &= testTriangleFillMode(dev, q, psoBasic);
        allOk &= testDepthClipMode(dev, q, psoDS);
        allOk &= testDepthBias(dev, q, psoDS);
        allOk &= testBlendColor(dev, q, psoBlend);
        allOk &= testStencilFrontBack(dev, q, psoDS);
        allOk &= testVisibilityResult(dev, q, psoBasic);
        allOk &= testVertexTextureAndUseResource(dev, q, psoVTex);
        allOk &= testBlitBufferTextureRoundtrip(dev, q, psoSample);
        allOk &= testBlitMipmapsAndLevelCopy(dev, q);
        allOk &= testCAMetalLayerSlots(dev);

        printf("METAL-ENCODER-STATE-TEST-DONE\n");
        fflush(stdout);
        return allOk ? 0 : 1;
    }
}
