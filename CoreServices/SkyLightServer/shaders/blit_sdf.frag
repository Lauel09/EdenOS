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
        // Analytical two-layer soft drop shadow (ambient + contact) masked outside window
        // color = (win_rel_cx, win_rel_cy, win_half_w, win_half_h)
        // extra.y = ambient_sigma, extra.z = contact_sigma, extra.w = density
        vec2 win_p = v_local - pc.color.xy;
        vec2 win_h = pc.color.zw;
        float d_win = rounded_box_sdf(win_p, win_h, cr);
        if (d_win <= -0.5) discard; // strictly outside window interior

        float mask_out = smoothstep(-0.5, 0.5, d_win);
        float amb_sig = max(pc.extra.y, 1.0);
        float con_sig = max(pc.extra.z, 1.0);
        float density = pc.extra.w;

        // Ambient shadow shifted slightly down (offset encoded in uv_off.xy)
        vec2 amb_p = win_p - pc.uv_off.xy;
        float d_amb = max(rounded_box_sdf(amb_p, win_h, cr), 0.0);
        float amb = exp(-(d_amb * d_amb) / (2.0 * amb_sig * amb_sig));

        // Tight contact shadow
        vec2 con_p = win_p - vec2(0.0, pc.uv_off.y * 0.25);
        float d_con = max(rounded_box_sdf(con_p, win_h, cr), 0.0);
        float con = exp(-(d_con * d_con) / (2.0 * con_sig * con_sig));

        float shadow_a = clamp((amb * 0.34 + con * 0.22) * density * pc.uv_off.w * mask_out, 0.0, 0.72);
        if (shadow_a <= 0.002) discard;
        out_color = vec4(0.0, 0.0, 0.0, shadow_a);
        return;
    }

    if (mode == 4) {
        // Analytical 1px outer hairline + 1px inner specular rim (drawn after content & titlebar)
        // extra.y = dark_mode (0 or 1), extra.z = focused (0 or 1), extra.w = scale
        float sc = max(pc.extra.w, 1.0);
        float d = rounded_box_sdf(p, half_sz, cr);
        if (d < -2.4 * sc || d > 1.0 * sc) discard;

        float cov = smoothstep(0.65 * sc, -0.35 * sc, d);
        if (cov <= 0.001) discard;

        float dark = pc.extra.y;
        float focused = pc.extra.z;

        // 1px inner specular rim (d in [-1.8*sc, -0.35*sc])
        float inner_band = smoothstep(-2.0 * sc, -1.0 * sc, d) * smoothstep(-0.15 * sc, -0.65 * sc, d);
        float inner_a = mix(focused > 0.5 ? 0.36 : 0.20, focused > 0.5 ? 0.24 : 0.14, dark);
        vec3 inner_col = mix(vec3(1.0, 0.99, 0.97), vec3(0.96, 0.95, 0.92), dark);
        float top_boost = mix(1.0, 1.40, clamp(-p.y / max(half_sz.y, 1.0), 0.0, 1.0));
        inner_a = clamp(inner_a * top_boost, 0.0, 0.55);

        // 1px outer hairline (d in [-0.65*sc, 0.55*sc])
        float outer_band = smoothstep(-0.85 * sc, -0.1 * sc, d) * smoothstep(0.65 * sc, -0.1 * sc, d);
        float outer_a = mix(focused > 0.5 ? 0.22 : 0.14, focused > 0.5 ? 0.48 : 0.32, dark);
        vec3 outer_col = mix(vec3(0.08, 0.07, 0.06), vec3(0.0, 0.0, 0.0), dark);

        float ia = inner_band * inner_a * pc.uv_off.w;
        float oa = outer_band * outer_a * pc.uv_off.w;
        vec3 out_rgb = inner_col * ia;
        float out_a = ia;
        out_rgb = outer_col * oa + out_rgb * (1.0 - oa);
        out_a = oa + out_a * (1.0 - oa);
        if (out_a <= 0.002) discard;
        out_color = vec4(out_rgb * cov, out_a * cov);
        return;
    }

    out_color = vec4(0.0);
}
