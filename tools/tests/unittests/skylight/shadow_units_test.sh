#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Shadow API units: SLSSetWindowShadowAndRimParameters takes points; server scales.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../../.." && pwd -P)
H="$ROOT/Frameworks/SkyLight/SkyLight.h"
grep -q 'stdDev, offsetX and offsetY are in points; the server scales them' "$H"
grep -q 'Callers must pass points, never pixels' "$H"
# Packed 24-bit RGB floats must be converted without +0.5: 0xffffff + 0.5
# rounds to 2^24 and drops every byte through the 8-bit masks in the shader.
F="$ROOT/CoreServices/SkyLightServer/shaders/blit_sdf.frag"
grep -q 'int outer_packed = int(pc.colors.x);' "$F"
grep -q 'int inner_packed = int(pc.colors.y);' "$F"
if grep -qE 'int (outer|inner)_packed = int\(pc\.colors\.[xy] \+ 0\.5\)' "$F"; then
    echo "FAIL shadow_units_test: packed colors rounded with +0.5" >&2
    exit 1
fi
# Item 4: real Gaussian blur of the rounded rectangle in software and shader.
grep -q 'float gaussian_rrect(vec2 p, vec2 half_sz, float r, float s)' "$F"
grep -q 'shadow = gaussian_rrect(shifted_p, win_h, win_cr, pc.extra.y);' "$F"
# Software/Vulkan parity: linear rounded-corner AA ramp, 1:1 alpha-shape fetch,
# and menus advertised as rounded shell surfaces in both renderers.
grep -q 'float cov = clamp(0.5 - d, 0.0, 1.0);' "$F"
grep -qF 'float mask88 = floor(cov * op88 + 0.5);' "$F"
grep -qF 'float pa = floor(a_u8 * cov + 0.5);' "$F"
grep -q 'vec4 s = texelFetch(u_tex, tp, 0);' "$F"
grep -q '_setShellBackdropMaterial:SLBackdropMaterialMenu' "$ROOT/Frameworks/AppKit/NSMenu.subproj/NSMenuView.m"
grep -q '_shellBackdropMaterial > 0' "$ROOT/Frameworks/AppKit/NSWindow.m"
grep -q 'sl_shadow_gaussian_rrect' "$ROOT/CoreServices/SkyLightServer/SLBackdropBlur.c"
if grep -q '0.5 \* erfc_approx(ds' "$F" ||
   grep -q '0.5f \* erfcf(z)' "$ROOT/CoreServices/SkyLightServer/SLBackdropBlur.c"; then
    echo "FAIL shadow_units_test: erfc(distance to edge) shadow formula still present" >&2
    exit 1
fi
# Item 2: shadow stays visible during drag; drag damage keeps old+new shadow bounds.
CR="$ROOT/CoreServices/SkyLightServer/CARenderServerCore.c"
SS="$ROOT/CoreServices/SkyLightServer/SkyLightServer.c"
if grep -q 'if (win->dragging)' "$CR" || grep -q 'has_shadow = 0' "$CR" ||
   grep -q 'external shadow is cleared' "$SS" || grep -q 's->wid != g_drag_wid' "$SS"; then
    echo "FAIL shadow_units_test: drag shadow suppression still present" >&2
    exit 1
fi
grep -q 'sl_shadow_uses_alpha_shape' "$CR"
# Item 3: alpha-shape shadow path for transparent borderless windows.
SB="$ROOT/CoreServices/SkyLightServer/SLBackdropBlur.c"
BH="$ROOT/CoreServices/SkyLightServer/SLBackdropBlur.h"
VK="$ROOT/CoreServices/SkyLightServer/SLVulkanCompositor.c"
grep -q 'sl_draw_window_shadow_alpha_bgra' "$CR"
grep -q 'mode 5: premultiplied alpha-shape layer' "$VK"
grep -q 'static inline int sl_shadow_uses_alpha_shape' "$BH"
# Review fix: surface dimensions are explicit, bounded, and cached.
grep -q 'uint64_t sl_alpha_shape_hash' "$SB"
grep -q 'sl_alpha_shape_hash' "$BH"
grep -q 'a->surf_w == b->surf_w && a->surf_h == b->surf_h' "$SB"
grep -q 'key.surf_w = surface_w;' "$SB"
grep -q 'key.surf_h = surface_h;' "$SB"
grep -q '(uint32_t)sbpr, (int32_t)sw, (int32_t)sh, win->wid' "$CR"
grep -q '(int32_t)sw, (int32_t)sh, shape_hash,' "$VK"
grep -q 'fields\[1\] = (int64_t)shape_hash;' "$VK"
grep -q 'fields\[4\] = surf_w;' "$VK"
grep -q 'fields\[5\] = surf_h;' "$VK"
if grep -q 'fields\[1\] = w->content_rev;' "$VK"; then
    echo "FAIL shadow_units_test: Vulkan alpha shadow hash still keyed by content_rev" >&2
    exit 1
fi
# Review fix: alpha shape changes (not colour changes) rebuild; downsampled blur,
# full-resolution rims, cached large layers, and visibility skip.
if grep -q 'SL_ALPHA_SHADOW_MAX_PIXELS' "$SB"; then
    echo "FAIL shadow_units_test: large alpha shadow layers still uncached" >&2
    exit 1
fi
grep -q 'sl_alpha_shadow_layer_get' "$SB"
grep -q 'active_opaque' "$SB"
grep -q 'inner_r == 2' "$SB"
grep -q 'vk_shadow_rect_visible' "$VK"
grep -q 'no shadow pixel visible on screen' "$SB"
# Review fix: full high-bit mixing after every hash word in both lanes.
grep -qF 'h1 ^= h1 >> 32;' "$SB"
grep -qF 'h2 ^= h2 >> 32;' "$SB"
grep -qF 'h ^= h >> 27;' "$SB"
# Review fix: alpha-shadow cache lifetime and 96 MB budget.
grep -q 'SL_ALPHA_SHADOW_CACHE_LIMIT_BYTES' "$BH"
grep -q 'g_alpha_shadow_limit_bytes' "$SB"
grep -q 'sl_alpha_shadow_cache_evict_except' "$SB"
grep -q 'sl_alpha_shadow_cache_evict_except' "$CR"
grep -q 'sl_alpha_shadow_cache_evict_except' "$VK"
grep -q 'sl_alpha_shadow_cache_drop_layer' "$BH"
grep -q 'sl_alpha_shadow_cache_drop_layer' "$VK"
grep -q 'e->key.shape_id == key->shape_id' "$SB"
grep -q 'sl_render_window_shadow_alpha_layer_transient' "$VK"
grep -q 'sl_render_window_shadow_alpha_layer_transient' "$BH"
# Item 5: callers pass points, never scale-multiplied pixels.
DOCK="$ROOT/CoreServices/Dock/DockRenderer.m"
SUI="$ROOT/CoreServices/SystemUIServer/SystemUIServer.m"
HSUI="$ROOT/CoreServices/HarmonyShellUI/HSUISurfaceWindow.m"
grep -qF 'dock_ops_chrome_set_shadow(void *ctx, uint32_t wid, double stdDevPt' "$DOCK"
grep -qF 'SLSSetWindowShadowAndRimParameters(cid, (CGSWindowID)wid, (CGFloat)stdDevPt,' "$DOCK"
grep -qF 'SLSSetWindowShadowAndRimParameters(g_sui.cid, g_menu_wid, 16.0, 0.38, 0, 6, 0);' "$SUI"
grep -qF 'SLSSetWindowShadowAndRimParameters(g_sui.cid, g_submenu_wid, 16.0, 0.38, 0, 6, 0);' "$SUI"
grep -qF 'stdDevPt, offsetXPt and offsetYPt are points; SkyLight scales them.' "$ROOT/CoreServices/HarmonyShellUI/HSUISurfaceWindow.h"
grep -qF 'setShadowAndRim(win->ops.ctx, win->wid, stdDevPt, density, 0,' "$HSUI"
grep -qF 'SLSSetWindowShadowAndRimParameters(cid, (CGSWindowID)wid, (CGFloat)stdDevPt,' "$HSUI"
if grep -qE '(stdDevPt \*|offsetYPt \*|16\.0 \* sf, 0\.38|6 \* g_sui\.scale_i, 0\)|stdDevPx|offsetXPx|offsetYPx)' "$DOCK" "$HSUI" "$SUI"; then
    echo "FAIL shadow_units_test: shadow caller still multiplies points by backing scale" >&2
    exit 1
fi
echo "PASS shadow_units_test"
