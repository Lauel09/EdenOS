// SPDX-License-Identifier: MPL-2.0
// kawase_down.frag -- Pass 2a (Opt-In Blur ON only): 5-tap Dual-Kawase downsample.
#version 450

layout(binding = 0) uniform sampler2D u_tex;

layout(push_constant) uniform QuadPC {
    vec4 rect;      // dst x, y, w, h
    vec4 fb_uv;     // dst_w, dst_h, uv_scale_x, uv_scale_y
    vec4 uv_off;    // uv_off_x, uv_off_y, half_texel_x, half_texel_y
    vec4 color;     // offset_scale, unused, unused, unused
    vec4 extra;     // unused
    vec4 rim;
    vec4 colors;
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local;

layout(location = 0) out vec4 out_color;

void main() {
    vec2 hp = pc.uv_off.zw * max(pc.color.x, 1.0);
    vec4 sum = texture(u_tex, v_uv) * 4.0;
    sum += texture(u_tex, v_uv + vec2(-hp.x, -hp.y));
    sum += texture(u_tex, v_uv + vec2( hp.x, -hp.y));
    sum += texture(u_tex, v_uv + vec2(-hp.x,  hp.y));
    sum += texture(u_tex, v_uv + vec2( hp.x,  hp.y));
    out_color = sum * 0.125;
}
