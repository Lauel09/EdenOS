// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// blur_box.frag -- Pass 2b (Opt-In Blur ON only): edge-clamped separable box
// blur pass with fixed-point rounding matching SLBackdropBlur.c box_blur_*_rgb.
#version 450

layout(binding = 0) uniform sampler2D u_tex;

layout(push_constant) uniform QuadPC {
    vec4 rect;      // dst x, y, w, h in quarter-target pixels
    vec4 fb_uv;     // quarter target w, h, unused, unused
    vec4 uv_off;    // source w, h, radius, direction (0=horizontal, 1=vertical)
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
        // Dual-Kawase 8-tap tent upsample
        // uv_off = (src_w, src_h, inv_src_tex_w, inv_src_tex_h)
        // color  = (inv_dst_roi_w, inv_dst_roi_h, offset, 0)
        vec2 inv_tex = pc.uv_off.zw;
        vec2 uv_min = vec2(0.5) * inv_tex;
        vec2 uv_max = (pc.uv_off.xy - vec2(0.5)) * inv_tex;
        vec2 uv = (v_local * pc.color.xy) * (pc.uv_off.xy * inv_tex);
        uv = clamp(uv, uv_min, uv_max);
        vec2 hp = inv_tex * pc.color.z;

        vec3 sum = texture(u_tex, clamp(uv + vec2(-hp.x * 2.0, 0.0), uv_min, uv_max)).rgb;
        sum += texture(u_tex, clamp(uv + vec2(-hp.x, hp.y), uv_min, uv_max)).rgb * 2.0;
        sum += texture(u_tex, clamp(uv + vec2(0.0, hp.y * 2.0), uv_min, uv_max)).rgb;
        sum += texture(u_tex, clamp(uv + vec2(hp.x, hp.y), uv_min, uv_max)).rgb * 2.0;
        sum += texture(u_tex, clamp(uv + vec2(hp.x * 2.0, 0.0), uv_min, uv_max)).rgb;
        sum += texture(u_tex, clamp(uv + vec2(hp.x, -hp.y), uv_min, uv_max)).rgb * 2.0;
        sum += texture(u_tex, clamp(uv + vec2(0.0, -hp.y * 2.0), uv_min, uv_max)).rgb;
        sum += texture(u_tex, clamp(uv + vec2(-hp.x, -hp.y), uv_min, uv_max)).rgb * 2.0;
        out_color = vec4(sum / 12.0, 1.0);
        return;
    }

    ivec2 p = ivec2(floor(v_local));
    int w = int(pc.uv_off.x + 0.5);
    int h = int(pc.uv_off.y + 0.5);
    int rad = int(pc.uv_off.z + 0.5);
    int dir = int(pc.uv_off.w + 0.5);
    int diam = 2 * rad + 1;
    int inv = 65536 / diam;

    ivec3 sum = ivec3(0);
    for (int k = -rad; k <= rad; k++) {
        ivec2 c = p + ((dir == 0) ? ivec2(k, 0) : ivec2(0, k));
        c = clamp(c, ivec2(0, 0), ivec2(w - 1, h - 1));
        vec3 s = texelFetch(u_tex, c, 0).rgb;
        sum += ivec3(floor(s * 255.0 + 0.5));
    }
    ivec3 o = (sum * inv + 32768) / 65536;
    out_color = vec4(vec3(o) / 255.0, 1.0);
}
