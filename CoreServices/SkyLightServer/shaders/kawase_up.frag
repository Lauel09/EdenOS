// SPDX-License-Identifier: MPL-2.0
// kawase_up.frag -- Pass 2b (Opt-In Blur ON only): 8-tap Dual-Kawase tent
// upsample with fused vibrancy saturation, Light/Dark tint, and SDF corner clip.
#version 450

layout(binding = 0) uniform sampler2D u_tex;

layout(push_constant) uniform QuadPC {
    vec4 rect;      // dst x, y, w, h
    vec4 fb_uv;     // dst_w, dst_h, uv_scale_x, uv_scale_y
    vec4 uv_off;    // uv_off_x, uv_off_y, corner_radius, alpha
    vec4 color;     // tint_r, tint_g, tint_b, tint_a
    vec4 extra;     // half_texel_x, half_texel_y, saturation, apply_tint_sdf
    vec4 rim;
    vec4 colors;
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local;

layout(location = 0) out vec4 out_color;

float rounded_box_sdf(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    vec2 hp = pc.extra.xy;
    vec4 sum = vec4(0.0);
    sum += texture(u_tex, v_uv + vec2(-hp.x * 2.0,  0.0));
    sum += texture(u_tex, v_uv + vec2(-hp.x,        hp.y)) * 2.0;
    sum += texture(u_tex, v_uv + vec2( 0.0,         hp.y * 2.0));
    sum += texture(u_tex, v_uv + vec2( hp.x,        hp.y)) * 2.0;
    sum += texture(u_tex, v_uv + vec2( hp.x * 2.0,  0.0));
    sum += texture(u_tex, v_uv + vec2( hp.x,       -hp.y)) * 2.0;
    sum += texture(u_tex, v_uv + vec2( 0.0,        -hp.y * 2.0));
    sum += texture(u_tex, v_uv + vec2(-hp.x,       -hp.y)) * 2.0;
    vec4 blurred = sum / 12.0;

    if (pc.extra.w < 0.5) {
        out_color = blurred;
        return;
    }

    // Fused vibrancy saturation boost + Light/Dark translucent tint + SDF clip
    vec2 half_sz = pc.rect.zw * 0.5;
    vec2 p = v_local - half_sz;
    float cr = min(pc.uv_off.z, min(half_sz.x, half_sz.y));
    float d = rounded_box_sdf(p, half_sz, cr);
    float cov = smoothstep(0.5, -0.5, d);
    if (cov <= 0.001) discard;

    float luma = dot(blurred.rgb, vec3(0.2126, 0.7152, 0.0722));
    vec3 vibrant = clamp(mix(vec3(luma), blurred.rgb, pc.extra.z), 0.0, 1.0);
    vec3 tinted = mix(vibrant, pc.color.rgb, pc.color.a);
    float a = cov * pc.uv_off.w;
    out_color = vec4(tinted * a, a);
}
