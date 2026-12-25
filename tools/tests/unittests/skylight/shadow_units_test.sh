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
grep -q 'sl_draw_window_shadow_alpha_bgra' "$CR"
grep -q 'mode 5: premultiplied alpha-shape layer' "$ROOT/CoreServices/SkyLightServer/SLVulkanCompositor.c"
grep -q 'static inline int sl_shadow_uses_alpha_shape' "$ROOT/CoreServices/SkyLightServer/SLBackdropBlur.h"
# Item 5: callers pass points, never scale-multiplied pixels.
DOCK="$ROOT/CoreServices/Dock/main.m"
SUI="$ROOT/CoreServices/SystemUIServer/SystemUIServer.m"
grep -q 'SLSSetWindowShadowAndRimParameters(g_cid, g_tip_wid, 10.0, 0.28, 0, 3, 1);' "$DOCK"
grep -q 'g_cid, g_pill_wid, is_classic ? 10.0 : 18.0,' "$DOCK"
grep -q 'SLSSetWindowShadowAndRimParameters(g_cid, g_ctx_wid, 14.0, 0.32, 0, 5, 1);' "$DOCK"
grep -q 'SLSSetWindowShadowAndRimParameters(g_cid, g_stack_wid, 18.0, 0.36, 0, 6, 1);' "$DOCK"
grep -q 'SLSSetWindowShadowAndRimParameters(g_cid, g_pop_wid, 18.0, 0.42, 0, 8, 0);' "$SUI"
grep -q 'SLSSetWindowShadowAndRimParameters(g_cid, g_menu_wid, 16.0, 0.38, 0, 6, 0);' "$SUI"
grep -q 'SLSSetWindowShadowAndRimParameters(g_cid, g_submenu_wid, 16.0, 0.38, 0, 6, 0);' "$SUI"
if grep -qE '(10\.0 \* sc, 0\.28|14\.0 \* sc, 0\.32|18\.0 \* sc_mat, 0\.36|is_classic \? 10\.0 : 18\.0\) \* sc|18\.0 \* sf, 0\.42|16\.0 \* sf, 0\.38|8 \* g_scale_i, 0\)|6 \* g_scale_i, 0\))' "$DOCK" "$SUI"; then
    echo "FAIL shadow_units_test: shadow caller still multiplies points by backing scale" >&2
    exit 1
fi
echo "PASS shadow_units_test"
