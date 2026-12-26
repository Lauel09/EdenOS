// SPDX-License-Identifier: MPL-2.0
// quad.vert -- SkyLightServer Vulkan compositor fullscreen/rect quad vertex shader.
#version 450

layout(push_constant) uniform QuadPC {
    vec4 rect;      // x, y, w, h in framebuffer pixels
    vec4 fb_uv;     // fb_w, fb_h, uv_scale_x, uv_scale_y
    vec4 uv_off;    // uv_off_x, uv_off_y, corner_radius, alpha
    vec4 color;     // r, g, b, a (premultiplied or tint)
    vec4 extra;     // mode, param0, param1, param2
    vec4 rim;       // outer_density, inner_density, outer_width_px, inner_width_px
    vec4 colors;    // packed outer RGB, packed inner RGB, rim flags, 0
} pc;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec2 v_local;

void main() {
    // Two-triangle strip (6 vertices): (0,0),(1,0),(0,1), (0,1),(1,0),(1,1)
    const vec2 kVerts[6] = vec2[6](
        vec2(0.0, 0.0),
        vec2(1.0, 0.0),
        vec2(0.0, 1.0),
        vec2(0.0, 1.0),
        vec2(1.0, 0.0),
        vec2(1.0, 1.0)
    );
    vec2 unit = kVerts[gl_VertexIndex % 6];
    vec2 px = pc.rect.xy + unit * pc.rect.zw;
    vec2 ndc = (px / max(pc.fb_uv.xy, vec2(1.0))) * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_uv = pc.uv_off.xy + unit * pc.fb_uv.zw;
    v_local = unit * pc.rect.zw;
}
