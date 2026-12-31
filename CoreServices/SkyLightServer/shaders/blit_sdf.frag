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
    vec4 rim;
    vec4 colors;
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_local;

layout(location = 0) out vec4 out_color;

/* The software compositor blends with truncating div255 (`ca_div255_u32`),
 * while fixed-function Vulkan UNORM blending rounds to nearest.  Bias a
 * non-opaque premultiplied color down by just under half an 8-bit LSB so the
 * hardware blend rounds down to the same integer as software (opaque pixels
 * are written exact, no bias needed). */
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

/* Abramowitz-Stegun 7.1.26 complementary error function (max error ~1.5e-7). */
float erfc_approx(float x) {
    float ax = abs(x);
    float t = 1.0 / (1.0 + 0.3275911 * ax);
    float y = t * (0.254829592 + t * (-0.284496736 + t * (1.421413741 +
              t * (-1.453152027 + t * 1.061405429)))) * exp(-ax * ax);
    return x >= 0.0 ? y : 2.0 - y;
}

float norm_cdf(float z) {
    if (z >= 0.0) return 1.0 - 0.5 * erfc_approx(z * 0.7071067811865475);
    return 0.5 * erfc_approx(-z * 0.7071067811865475);
}

float interval_cov(float x, float l, float r, float inv_s) {
    return norm_cdf((x - l) * inv_s) - norm_cdf((x - r) * inv_s);
}

/* True separable Gaussian blur of a rounded rectangle, matching
 * sl_shadow_gaussian_rrect: exact middle band plus 12-point
 * Gauss-Legendre quadrature over the top and bottom corner bands. */
float gaussian_rrect(vec2 p, vec2 half_sz, float r, float s) {
    if (s <= 0.001) return clamp(0.5 - rounded_box_sdf(p, half_sz, r), 0.0, 1.0);
    r = clamp(r, 0.0, min(half_sz.x, half_sz.y));
    float inv_s = 1.0 / s;
    float y0 = -half_sz.y;
    float y1 = half_sz.y;
    float y0c = y0 + r;
    float y1c = y1 - r;
    float val = 0.0;
    if (y1c > y0c) {
        float fx = interval_cov(p.x, -half_sz.x, half_sz.x, inv_s);
        val += fx * (norm_cdf((p.y - y0c) * inv_s) - norm_cdf((p.y - y1c) * inv_s));
    }
    if (r > 0.001) {
        const float nodes[12] = float[12](
            0.981560634, 0.904117256, 0.769902674, 0.587317954,
            0.367831499, 0.125233409, -0.125233409, -0.367831499,
            -0.587317954, -0.769902674, -0.904117256, -0.981560634);
        const float weights[12] = float[12](
            0.047175336, 0.106939326, 0.160078329, 0.203167427,
            0.233492537, 0.249147046, 0.249147046, 0.233492537,
            0.203167427, 0.160078329, 0.106939326, 0.047175336);
        float inv_norm = 0.3989422804014327 * inv_s;
        for (int band = 0; band < 2; band++) {
            float t0 = (band == 0) ? y0 : y1c;
            float t1 = (band == 0) ? y0c : y1;
            float lo = max(t0, p.y - 6.0 * s);
            float hi = min(t1, p.y + 6.0 * s);
            if (hi <= lo) continue;
            float mid = 0.5 * (lo + hi);
            float half_w = 0.5 * (hi - lo);
            float acc = 0.0;
            for (int i = 0; i < 12; i++) {
                float t = mid + half_w * nodes[i];
                float dz = (p.y - t) * inv_s;
                float g = inv_norm * exp(-0.5 * dz * dz);
                float dy = (band == 0) ? (y0c - t) : (t - y1c);
                float q = max(r * r - dy * dy, 0.0);
                float inset = r - sqrt(q);
                float f = interval_cov(p.x, -half_sz.x + inset, half_sz.x - inset, inv_s);
                acc += weights[i] * g * f;
            }
            val += acc * half_w;
        }
    }
    return clamp(val, 0.0, 1.0);
}

void main() {
    int mode = int(pc.extra.x + 0.5);
    vec2 half_sz = pc.rect.zw * 0.5;
    vec2 p = v_local - half_sz;
    float cr = min(pc.uv_off.z, min(half_sz.x, half_sz.y));

    if (mode == 0) {
        // Straight textured blit (wallpaper / opaque)
        vec4 s = texture(u_tex, v_uv);
        out_color = sw_blend_floor(vec4(s.rgb * pc.uv_off.w, s.a * pc.uv_off.w));
        return;
    }

    if (mode == 1) {
        // Textured window content clipped with analytical AA rounded-corner SDF
        float r_eff = cr;
        // extra.y: bit0=clip_top, bit1=clip_bottom, bit2=force_opaque
        int clip_flags = int(pc.extra.y + 0.5);
        if ((clip_flags & 1) == 0 && p.y < 0.0) r_eff = 0.0;
        if ((clip_flags & 2) == 0 && p.y > 0.0) r_eff = 0.0;
        float d = rounded_box_sdf(p, half_sz, r_eff);
        /* Linear AA ramp: matches software clamp(0.5 - d, 0, 1). */
        float cov = clamp(0.5 - d, 0.0, 1.0);
        if (cov <= 0.001) discard;
        vec4 s = texture(u_tex, v_uv);
        if ((clip_flags & 4) != 0) s.a = 1.0;
        /* Match the software rounded blit's 8-bit mask quantization so both
         * compositors produce the same premultiplied source for hardware SrcOver. */
        float op88 = (pc.uv_off.w >= 1.0) ? 256.0 : floor(pc.uv_off.w * 256.0 + 0.5);
        float mask88 = floor(cov * op88 + 0.5);
        if (mask88 > op88) mask88 = op88;
        if (mask88 <= 0.0) discard;
        vec3 s8 = floor(s.rgb * 255.0 + 0.5);
        float sa8 = floor(s.a * 255.0 + 0.5);
        vec3 prem8 = floor(s8 * mask88 / 256.0);
        float a8 = floor(sa8 * mask88 / 256.0);
        out_color = sw_blend_floor(vec4(prem8 / 255.0, a8 / 255.0));
        return;
    }

    if (mode == 2) {
        // Fast Blur-OFF tinted rounded surface (rim is drawn in mode 4 on top of content)
        float d = rounded_box_sdf(p, half_sz, cr);
        /* Linear AA ramp: matches software clamp(0.5 - d, 0, 1). */
        float cov = clamp(0.5 - d, 0.0, 1.0);
        if (cov <= 0.001) discard;

        /* Match software straight-alpha tint quantization: effective opacity
         * -> 8-bit, then per-pixel coverage -> 8-bit, then floor(color*pa/255). */
        float eff_a = clamp(pc.color.a * pc.uv_off.w, 0.0, 1.0);
        float a_u8 = floor(eff_a * 255.0 + 0.5);
        float pa = floor(a_u8 * cov + 0.5);
        if (pa <= 0.0) discard;
        vec3 col8 = floor(pc.color.rgb * 255.0 + 0.5);
        vec3 prem8 = floor(col8 * pa / 255.0 + 0.0001);
        out_color = sw_blend_floor(vec4(prem8 / 255.0, pa / 255.0));
        return;
    }

    if (mode == 3) {
        // Combined Gaussian-sigma shadow + outer/inner rims, matching the
        // software compositor's sl_shadow_eval_sample + sl_shadow_blend_pixel.
        vec2 win_p = v_local - pc.color.xy;
        vec2 win_h = pc.color.zw;
        float win_cr = min(cr, min(win_h.x, win_h.y));
        float d_win = rounded_box_sdf(win_p, win_h, win_cr);
        float cov_cont = clamp(0.5 - d_win, 0.0, 1.0);
        float cov_q = floor(cov_cont * 255.0 + 0.5) / 255.0;

        vec2 shifted_p = win_p - pc.uv_off.xy;
        float ds = rounded_box_sdf(shifted_p, win_h, win_cr);
        float shadow;
        if (pc.extra.y <= 0.001) {
            shadow = clamp(0.5 - ds, 0.0, 1.0);
        } else {
            shadow = gaussian_rrect(shifted_p, win_h, win_cr, pc.extra.y);
        }
        float outer_w = max(pc.rim.z, 0.0);
        float inner_w = max(pc.rim.w, 0.0);
        float rim = 0.0;
        if (outer_w > 0.001) {
            rim = clamp(0.5 - (d_win - outer_w), 0.0, 1.0) - cov_cont;
            rim = max(rim, 0.0);
        }
        float inner = 0.0;
        if (inner_w > 0.001) {
            inner = cov_cont - clamp(0.5 - (d_win + inner_w), 0.0, 1.0);
            inner = max(inner, 0.0);
        }
        float shadow_q = floor(shadow * 65535.0 + 0.5) / 65535.0;
        float rim_q = floor(rim * 65535.0 + 0.5) / 65535.0;
        float inner_q = floor(inner * 65535.0 + 0.5) / 65535.0;

        int flags = int(pc.colors.z + 0.5);
        float rim_density = (flags & 1) != 0 ? 0.0 : pc.rim.x;
        float inner_density = (flags & 2) != 0 ? 0.0 : pc.rim.y;
        float win_a = clamp(pc.uv_off.w, 0.0, 1.0);
        float W = win_a * cov_q;
        float rim_a = rim_q * rim_density * win_a * (1.0 - W);
        float diff = shadow_q * pc.extra.z * win_a * (1.0 - W) * (1.0 - rim_a);
        float inner_a = inner_q * inner_density * W;
        float alpha = clamp(rim_a + diff + inner_a, 0.0, 1.0);
        if (alpha <= 0.0005) discard;

        /* Packed RGB values are exact floats <= 0xffffff; adding 0.5 would
         * round 0xffffff up to 2^24 and drop the white inner rim to black. */
        int outer_packed = int(pc.colors.x);
        int inner_packed = int(pc.colors.y);
        vec3 rc = vec3(float((outer_packed >> 16) & 255),
                       float((outer_packed >> 8) & 255),
                       float(outer_packed & 255)) / 255.0;
        vec3 ic = vec3(float((inner_packed >> 16) & 255),
                       float((inner_packed >> 8) & 255),
                       float(inner_packed & 255)) / 255.0;
        float sa = floor(alpha * 255.0 + 0.5);
        if (sa <= 0.0) discard;
        if (sa > 255.0) sa = 255.0;
        vec3 rgb = clamp(rc * rim_a + ic * inner_a, 0.0, 1.0);
        rgb = floor(rgb * 255.0 + 0.5) / 255.0;
        out_color = sw_blend_floor(vec4(rgb, sa / 255.0));
        return;
    }

    if (mode == 5) {
        // Premultiplied alpha-shape shadow+rim layer (transparent borderless
        // windows: NSPopover arrows and other content-shaped shells). The
        // layer is 1:1 with its quad; texelFetch avoids bilinear edge bleed
        // at the right/bottom boundary and matches the CPU layer exactly.
        ivec2 tp = ivec2(floor(v_local));
        ivec2 ts = textureSize(u_tex, 0);
        if (tp.x < 0 || tp.y < 0 || tp.x >= ts.x || tp.y >= ts.y) discard;
        vec4 s = texelFetch(u_tex, tp, 0);
        if (s.a <= 0.001) discard;
        out_color = sw_blend_floor(s);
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
        out_color = sw_blend_floor(vec4(rgb, out_a));
        return;
    }

    out_color = vec4(0.0);
}
