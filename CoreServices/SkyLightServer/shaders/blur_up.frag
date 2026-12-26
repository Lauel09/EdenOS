// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// blur_up.frag -- Pass 2c (Opt-In Blur ON only): fixed-point bilinear 4x
// upsample with fused vibrancy saturation, appearance calibration, Light/Dark
// translucent tint, and AA SDF corner clip matching SLBackdropBlur.c.
#version 450

layout(binding = 0) uniform sampler2D u_tex;

layout(push_constant) uniform QuadPC {
    vec4 rect;      // dst x, y, w, h in framebuffer pixels
    vec4 fb_uv;     // fb_w, fb_h, uv_scale_x, uv_scale_y
    vec4 uv_off;    // uv_off_x, uv_off_y, corner_radius, alpha
    vec4 color;     // tint_r, tint_g, tint_b, tint_a
    vec4 extra;     // saturation, dark_mode, roi_rx0, roi_ry0
    vec4 rim;       // roi_dw, roi_dh, unused, unused
    vec4 colors;
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local;

layout(location = 0) out vec4 out_color;

/* Match the software compositor's truncating div255 blend on non-opaque
 * backdrop corners (see the same helper in blit_sdf.frag). */
vec4 sw_blend_floor(vec4 c) {
    if (c.a > 0.0 && c.a < 0.999999) {
        c.rgb = max(c.rgb - vec3(0.499 / 255.0), vec3(0.0));
    }
    return c;
}

float rounded_box_sdf(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    vec3 c = vec3(0.0);
    vec2 half_sz = pc.rect.zw * 0.5;
    vec2 p = v_local - half_sz;
    float cr = min(pc.uv_off.z, min(half_sz.x, half_sz.y));
    float d = rounded_box_sdf(p, half_sz, cr);
    float cov = clamp(0.5 - d, 0.0, 1.0);
    if (cov <= 0.002) discard;

    float sat = pc.extra.x;
    int dark_mode = int(pc.extra.y + 0.5);
    float rx0 = pc.extra.z;
    float ry0 = pc.extra.w;
    float dw = pc.rim.x;
    float dh = pc.rim.y;

    vec2 gp = pc.rect.xy + floor(v_local);
    float fx = (gp.x - rx0) * 0.25 - 0.375;
    float fy = (gp.y - ry0) * 0.25 - 0.375;
    fx = clamp(fx, 0.0, dw - 1.0);
    fy = clamp(fy, 0.0, dh - 1.0);
    int ix0 = int(fx);
    int iy0 = int(fy);
    int ix1 = min(ix0 + 1, int(dw) - 1);
    int iy1 = min(iy0 + 1, int(dh) - 1);
    float wx_i = floor((fx - float(ix0)) * 256.0 + 0.5);
    float wy_i = floor((fy - float(iy0)) * 256.0 + 0.5);
    float wx_inv = 256.0 - wx_i;
    float wy_inv = 256.0 - wy_i;

    vec3 p00 = floor(texelFetch(u_tex, ivec2(ix0, iy0), 0).rgb * 255.0 + 0.5);
    vec3 p10 = floor(texelFetch(u_tex, ivec2(ix1, iy0), 0).rgb * 255.0 + 0.5);
    vec3 p01 = floor(texelFetch(u_tex, ivec2(ix0, iy1), 0).rgb * 255.0 + 0.5);
    vec3 p11 = floor(texelFetch(u_tex, ivec2(ix1, iy1), 0).rgb * 255.0 + 0.5);

    vec3 top = p00 * wx_inv + p10 * wx_i;
    vec3 bot = p01 * wx_inv + p11 * wx_i;
    c = floor((top * wy_inv + bot * wy_i + 32768.0) / 65536.0);

    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = vec3(luma) + (c - vec3(luma)) * sat;

    if (dark_mode != 0) {
        c.r *= 0.90;
        c.g *= 0.90;
        c.b *= 0.92;
    } else {
        c = c * 0.95 + vec3(12.0, 12.0, 13.0);
    }
    c = clamp(c, vec3(0.0), vec3(255.0));

    vec3 out8 = floor(c * (1.0 - pc.color.a) + pc.color.rgb * 255.0 * pc.color.a + 0.5);
    out8 = clamp(out8, vec3(0.0), vec3(255.0));

    float win_a = pc.uv_off.w;
    float a8f = floor(clamp(cov * win_a * 255.0 + 0.5, 0.0, 255.0));
    if (a8f <= 0.0) discard;
    if (a8f >= 255.0) {
        out_color = vec4(out8 / 255.0, 1.0);
    } else {
        vec3 prem = floor(out8 * a8f / 255.0);
        out_color = sw_blend_floor(vec4(prem / 255.0, a8f / 255.0));
    }
}
