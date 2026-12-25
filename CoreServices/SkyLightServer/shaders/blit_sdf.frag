// SPDX-License-Identifier: MPL-2.0
// blit_sdf.frag -- Analytical SDF rounded-corner window blit, fast Blur-OFF
// tinted surface + 1px hairline/specular rim, and two-layer soft drop shadow.
#version 450

layout(binding = 0) uniform sampler2D u_tex;

layout(push_constant) uniform QuadPC {
    vec4 rect;      // x, y, w, h in framebuffer pixels
    vec4 fb_uv;     // fb_w, fb_h, uv_scale_x, uv_scale_y
    vec4 uv_off;    // uv_off_x, uv_off_y, corner_radius, alpha
    vec4 color;     // r, g, b, a
    vec4 extra;     // mode (0=tex, 1=sdf_tex, 2=tint_rim, 3=shadow), param0, param1, param2
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local;

layout(location = 0) out vec4 out_color;

float rounded_box_sdf(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}

/* Abramowitz-Stegun 7.1.26 complementary error function (max error ~1.5e-7). */
float erfc_approx(float x) {
    float ax = abs(x);
    float t = 1.0 / (1.0 + 0.3275911 * ax);
    float y = t * (0.254829592 + t * (-0.284496736 + t * (1.421413741 +
              t * (-1.453152027 + t * 1.061405429)))) * exp(-ax * ax);
    return x >= 0.0 ? y : 2.0 - y;
}

void main() {
    int mode = int(pc.extra.x + 0.5);
    vec2 half_sz = pc.rect.zw * 0.5;
    vec2 p = v_local - half_sz;
    float cr = min(pc.uv_off.z, min(half_sz.x, half_sz.y));

    if (mode == 0) {
        // Straight textured blit (wallpaper / opaque)
        vec4 s = texture(u_tex, v_uv);
        out_color = vec4(s.rgb * pc.uv_off.w, s.a * pc.uv_off.w);
        return;
    }

    if (mode == 1) {
        // Textured window content clipped with analytical AA rounded-corner SDF
        float r_eff = cr;
        // extra.y: bit0=clip_top, bit1=clip_bottom
        int clip_flags = int(pc.extra.y + 0.5);
        if ((clip_flags & 1) == 0 && p.y < 0.0) r_eff = 0.0;
        if ((clip_flags & 2) == 0 && p.y > 0.0) r_eff = 0.0;
        float d = rounded_box_sdf(p, half_sz, r_eff);
        float cov = smoothstep(0.5, -0.5, d);
        if (cov <= 0.001) discard;
        vec4 s = texture(u_tex, v_uv);
        // Premultiplied SrcOver
        float a = cov * pc.uv_off.w;
        out_color = vec4(s.rgb * a, s.a * a);
        return;
    }

    if (mode == 2) {
        // Fast Blur-OFF tinted rounded surface (rim is drawn in mode 4 on top of content)
        float d = rounded_box_sdf(p, half_sz, cr);
        float cov = smoothstep(0.5, -0.5, d);
        if (cov <= 0.001) discard;

        vec3 col = pc.color.rgb;
        float a = pc.color.a * pc.uv_off.w;
        out_color = vec4(col * (a * cov), a * cov);
        return;
    }

    if (mode == 3) {
        // Gaussian-sigma shadow: 0.5*erfc(ds / (sigma*sqrt(2))) * density * alpha.
        // color = (win_rel_cx, win_rel_cy, win_half_w, win_half_h)
        // uv_off.xy = offset px, uv_off.w = window alpha
        // extra.y = sigma px, extra.z = density
        vec2 win_p = v_local - pc.color.xy;
        vec2 win_h = pc.color.zw;
        float win_cr = min(cr, min(win_h.x, win_h.y));
        float d_win = rounded_box_sdf(win_p, win_h, win_cr);
        if (d_win <= -0.5) discard; // never darken fully inside the window

        float mask_out = smoothstep(-0.5, 0.5, d_win);
        vec2 shifted_p = win_p - pc.uv_off.xy;
        float ds = rounded_box_sdf(shifted_p, win_h, win_cr);
        float sigma = max(pc.extra.y, 0.001);
        float shadow = 0.5 * erfc_approx(ds / (sigma * 1.4142135623730951));
        float density = pc.extra.z;
        float shadow_a = clamp(shadow * density * pc.uv_off.w * mask_out, 0.0, 1.0);
        if (shadow_a <= 0.0005) discard;
        out_color = vec4(0.0, 0.0, 0.0, shadow_a);
        return;
    }

    if (mode == 4) {
        // 1-pixel dark outer line + inner bright line (2 px at 2x).
        // Quad is expanded by outer_w on each side; color = (outer_density,
        // inner_density, outer_width_px, inner_width_px).
        float outer_w = max(pc.color.z, 0.0);
        float inner_w = max(pc.color.w, 0.0);
        vec2 win_half = max(half_sz - vec2(outer_w), vec2(0.0));
        float win_cr = min(pc.uv_off.z, min(win_half.x, win_half.y));
        float d = rounded_box_sdf(v_local - half_sz, win_half, win_cr);
        float cov = clamp(0.5 - d, 0.0, 1.0);
        float outer_cov = clamp(0.5 - (d - outer_w), 0.0, 1.0) - cov;
        float inner_cov = cov - clamp(0.5 - (d + inner_w), 0.0, 1.0);
        outer_cov = max(outer_cov, 0.0);
        inner_cov = max(inner_cov, 0.0);
        float oa = clamp(outer_cov * pc.color.x * pc.uv_off.w, 0.0, 1.0);
        float ia = clamp(inner_cov * pc.color.y * pc.uv_off.w, 0.0, 1.0);
        if (oa <= 0.001 && ia <= 0.001) discard;
        vec3 rgb = vec3(ia) * (1.0 - oa); // outer is black, inner is white (premul)
        float out_a = oa + ia * (1.0 - oa);
        out_color = vec4(rgb, out_a);
        return;
    }

    out_color = vec4(0.0);
}
