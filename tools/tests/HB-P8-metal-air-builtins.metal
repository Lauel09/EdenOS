// SPDX-License-Identifier: MPL-2.0
// Shader built-ins that Iridium has to map to Vulkan. Compiled on macOS by HB-P8-metal-air-builtins-fixture.mm.
#include <metal_stdlib>
using namespace metal;

constant bool writeMask [[function_constant(0)]];

struct Varying {
    float4 position [[position]];
    float size [[point_size]];
    bool odd;
    int base [[flat]];
};

struct Addresses {
    constant float4 *first [[id(0)]];
    constant float4 *second [[id(1)]];
};

struct Targets {
    float4 a [[color(0)]];
    float4 b [[color(1)]];
    float depth [[depth(any)]];
};

struct Masked {
    float4 a [[color(0)]];
    uint mask [[sample_mask, function_constant(writeMask)]];
};

// A full-target triangle. The colour tells the fragment function which base values the draw had.
vertex Varying air_vertex(uint vid [[vertex_id]], uint iid [[instance_id]],
                          uint baseInstance [[base_instance]], uint baseVertex [[base_vertex]]) {
    float2 p = float2((vid - baseVertex) == 1 ? 3 : -1, (vid - baseVertex) == 2 ? 3 : -1);
    Varying v;
    v.position = float4(p, 0.5, 1);
    v.size = 1;
    v.odd = (iid - baseInstance) == 0;
    v.base = int(baseInstance * 10 + baseVertex);
    return v;
}

// One point in the middle of the target, 16 pixels wide.
vertex Varying air_point_vertex(uint vid [[vertex_id]]) {
    Varying v;
    v.position = float4(0, 0, 0.5, 1);
    v.size = 16;
    v.odd = true;
    v.base = 0;
    return v;
}

// color(0): samples, base values, bool varying. color(1): through the argument buffer. depth: 0.25.
fragment Targets air_fragment(Varying in [[stage_in]], constant Addresses &addresses [[buffer(0)]]) {
    Targets out;
    out.a = float4(get_num_samples() * 51, in.base, in.odd ? 255 : 0, 255) / 255;
    out.b = *addresses.first + *addresses.second;
    out.depth = 0.25;
    return out;
}

fragment float4 air_point_fragment(Varying in [[stage_in]], float2 at [[point_coord]]) {
    return float4(at.x < 0.5 ? 1 : 0, at.y < 0.5 ? 1 : 0, 0, 1);
}

// The mask leaves nothing when the constant is true; when it is false there is no mask and the draw shows.
fragment Masked air_masked_fragment(Varying in [[stage_in]]) {
    Masked out;
    out.a = float4(1, 1, 0, 1);
    out.mask = 0;
    return out;
}

fragment float4 air_switch_fragment(Varying in [[stage_in]]) {
    switch (int(in.position.x) & 3) {
        case 0: return float4(1, 0, 0, 1);
        case 1: return float4(0, 1, 0, 1);
        case 2: return float4(0, 0, 1, 1);
        default: return float4(1, 1, 1, 1);
    }
}
