// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// blur_down.frag -- Pass 2a (Opt-In Blur ON only): exact 4x4 box downsample
// matching SLBackdropBlur.c downsample_4x_rgb (quarter-resolution RGB source).
#version 450

layout(binding = 0) uniform sampler2D u_tex;

layout(push_constant) uniform QuadPC {
    vec4 rect;      // dst x, y, w, h in quarter-target pixels
    vec4 fb_uv;     // quarter target w, h, unused, unused
    vec4 uv_off;    // source rx0, ry0, rx1, ry1 (pixels, exclusive end)
    vec4 color;     // unused
    vec4 extra;     // unused
    vec4 rim;
    vec4 colors;
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local;

layout(location = 0) out vec4 out_color;

void main() {
    if (pc.extra.x > 0.5) {
        // Dual-Kawase 5-tap half-pixel offset downsample
        // uv_off = (src_rx0, src_ry0, src_rx1, src_ry1)
        // color  = (inv_src_tex_w, inv_src_tex_h, scale_factor, offset)
        vec2 inv_src = pc.color.xy;
        float scale = pc.color.z;
        float offset = pc.color.w;
        vec2 uv_min = (pc.uv_off.xy + vec2(0.5)) * inv_src;
        vec2 uv_max = (pc.uv_off.zw - vec2(0.5)) * inv_src;
        vec2 center = (pc.uv_off.xy + v_local * scale) * inv_src;
        center = clamp(center, uv_min, uv_max);
        vec2 hp = inv_src * offset;

        vec3 sum = texture(u_tex, center).rgb * 4.0;
        sum += texture(u_tex, clamp(center - hp, uv_min, uv_max)).rgb;
        sum += texture(u_tex, clamp(center + hp, uv_min, uv_max)).rgb;
        sum += texture(u_tex, clamp(center + vec2(hp.x, -hp.y), uv_min, uv_max)).rgb;
        sum += texture(u_tex, clamp(center - vec2(hp.x, -hp.y), uv_min, uv_max)).rgb;
        out_color = vec4(sum * 0.125, 1.0);
        return;
    }

    ivec2 q = ivec2(floor(v_local));
    int rx0 = int(pc.uv_off.x + 0.5);
    int ry0 = int(pc.uv_off.y + 0.5);
    int max_x = int(pc.uv_off.z + 0.5) - 1;
    int max_y = int(pc.uv_off.w + 0.5) - 1;

    ivec3 sum = ivec3(0);
    for (int ky = 0; ky < 4; ky++) {
        int sy = min(ry0 + q.y * 4 + ky, max_y);
        for (int kx = 0; kx < 4; kx++) {
            int sx = min(rx0 + q.x * 4 + kx, max_x);
            vec3 s = texelFetch(u_tex, ivec2(sx, sy), 0).rgb;
            sum += ivec3(floor(s * 255.0 + 0.5));
        }
    }
    ivec3 avg = (sum + 8) / 16;
    out_color = vec4(vec3(avg) / 255.0, 1.0);
}
