#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Tier-0 host ASan/UBSan unit test + offscreen render gate for
# CoreServices/SystemUIServer. Compiles and runs all SystemUIServer host unit
# test suites plus the offscreen render harness (12 variants using real
# CoreUISymbols.m):
#   1. sui_popover_host_test      (popover lifecycle, positioning, input grab, exclusion)
#   2. sui_sound_popover_test     (volume slider drag/scroll/keys, mute, output devices)
#   3. sui_wifi_popover_test      (async CoreWLAN scans, password field wipe, open/secured join)
#   4. sui_clock_appearance_test  (calendar grid, live theme/accent/blur switching)
#   5. sui_status_strip_test      (dynamic width, hit-test/render parity, lock/unlock state)
#   6. sui_clock_timer_test       (minute-boundary re-arm, clock steps, wake, timezone change)
#   7. sui_menu_grab_test         (menu title clicks vs inputGrabDismissed race, both orders)
#   8. sui_session_control_test   (loginwindow socket LOGOUT/RESTART/SHUTDOWN replies and errors)
#   9. sui_confirm_popover_test   (Restart/Shut Down confirmation layout, render, click, keys)
#  10. ls_recent_items_test       (shared Recent Items store: order, dedup, cap, clear, missing)
#  11. sui_render_harness         (12 offscreen PNGs: Modern/Classic x Light/Dark x 1x/1.5x/2x)

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../../.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD_DIR="${EDEN_BUILD_DIR:-$PARENT/build}"
OUT_DIR="${SUI_GATE_OUT_DIR:-$BUILD_DIR/host-tests/sui-gate}"
RENDER_DIR="$OUT_DIR/renders"
mkdir -p "$OUT_DIR" "$RENDER_DIR"

PYTHON="${PYTHON:-/usr/bin/python3}"
if [ ! -x "$PYTHON" ]; then
    PYTHON="python3"
fi

THEME_CAR="${EDEN_HARMONY_THEME_PATH:-$BUILD_DIR/sysroot-arm64/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car}"
"$PYTHON" "$ROOT/tools/build-harmony-theme.py" --fallback-only \
    --emit-fallback-header "$OUT_DIR/HarmonyThemeFallback.h"
if [ ! -f "$THEME_CAR" ]; then
    "$PYTHON" "$ROOT/tools/build-harmony-theme.py" --arch arm64 >/dev/null
    THEME_CAR="$PARENT/build/sysroot-arm64/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car"
fi
if [ ! -f "$THEME_CAR" ]; then
    echo "FAIL: HarmonyTheme.car not found at $THEME_CAR" >&2
    exit 1
fi

COMMON_FLAGS="-g -O1 -fno-objc-arc -fsanitize=address,undefined -fno-omit-frame-pointer -DHSUI_HOST_TEST=1 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare"
COMMON_INCS="-I$OUT_DIR -I$ROOT/include -I$ROOT/CoreServices -I$ROOT/CoreServices/HarmonyShellUI -I$ROOT/CoreServices/SystemUIServer -I$ROOT/PrivateFrameworks -I$ROOT/PrivateFrameworks/CoreUI -I$ROOT/contrib/lzfse/src"

HSUI_DIR="$ROOT/CoreServices/HarmonyShellUI"
SUI_DIR="$ROOT/CoreServices/SystemUIServer"
TEST_DIR="$ROOT/tools/tests/unittests/systemuiserver"
COREUI_DIR="$ROOT/PrivateFrameworks/CoreUI"
LZFSE_DIR="$ROOT/contrib/lzfse/src"

HSUI_CORE_SRCS="
    $HSUI_DIR/HSUITheme.m
    $HSUI_DIR/HSUIStyleModern.c
    $HSUI_DIR/HSUIStyleClassic.c
    $HSUI_DIR/HSUIStyleRegistry.c
    $HSUI_DIR/HSUICanvas.m
    $HSUI_DIR/HSUISurfaceWindow.m
    $HSUI_DIR/HSUIControls.m
    $HSUI_DIR/HSUIOverlayCoordinator.m
"

COREUI_CAR_SRCS="
    $COREUI_DIR/HarmonyTheme.c
    $COREUI_DIR/car.c
    $COREUI_DIR/bom.c
    $COREUI_DIR/lzfse.c
    $COREUI_DIR/deepmap2.c
    $LZFSE_DIR/lzfse_decode.c
    $LZFSE_DIR/lzfse_decode_base.c
    $LZFSE_DIR/lzfse_fse.c
    $LZFSE_DIR/lzvn_decode_base.c
"

run_test() {
    name="$1"
    shift
    echo "--- [sui_unit_gate] building $name ---"
    # shellcheck disable=SC2086
    clang $COMMON_FLAGS $COMMON_INCS "$@" -o "$OUT_DIR/$name"
    echo "--- [sui_unit_gate] running $name ---"
    EDEN_HARMONY_THEME_PATH="$THEME_CAR" "$OUT_DIR/$name"
}

run_test sui_popover_host_test \
    $HSUI_CORE_SRCS \
    $COREUI_CAR_SRCS \
    "$SUI_DIR/Popups/SUIPopoverHost.m" \
    "$TEST_DIR/sui_popover_host_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lz -lm -lpthread

run_test sui_sound_popover_test \
    $HSUI_CORE_SRCS \
    $COREUI_CAR_SRCS \
    "$SUI_DIR/Popups/SUIPopoverHost.m" \
    "$SUI_DIR/Popups/SUISoundPopover.m" \
    "$TEST_DIR/sui_sound_popover_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lz -lm -lpthread

run_test sui_wifi_popover_test \
    $HSUI_CORE_SRCS \
    $COREUI_CAR_SRCS \
    "$SUI_DIR/Popups/SUIPopoverHost.m" \
    "$SUI_DIR/Popups/SUIWiFiPopover.m" \
    "$TEST_DIR/sui_wifi_popover_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lz -lm -lpthread

mkdir -p "$OUT_DIR/host-include"
ln -sfn "$ROOT/Frameworks/SkyLight" "$OUT_DIR/host-include/SkyLight"
run_test sui_clock_appearance_test \
    $HSUI_CORE_SRCS \
    $COREUI_CAR_SRCS \
    "$SUI_DIR/Popups/SUIPopoverHost.m" \
    "$SUI_DIR/Popups/SUIHudOSD.m" \
    "$SUI_DIR/Popups/SUIClockPopover.m" \
    "$SUI_DIR/Popups/SUIAppearancePopover.m" \
    "$SUI_DIR/SUIAppMenuStore.c" \
    "$SUI_DIR/SUIAppState.m" \
    "$TEST_DIR/sui_clock_appearance_test.c" \
    -I"$OUT_DIR/host-include" \
    -I"$ROOT/Kernel/Extensions/IOHIDFamily/hidd" \
    -I"$ROOT/Kernel/Extensions/IOGraphics/IOGraphicsFamily" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -framework IOKit -framework CoreAudio -framework SystemConfiguration -lz -lm -lpthread

run_test sui_hud_osd_test \
    $HSUI_CORE_SRCS \
    $COREUI_CAR_SRCS \
    "$SUI_DIR/Popups/SUIHudOSD.m" \
    "$TEST_DIR/sui_hud_osd_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lz -lm -lpthread

run_test sui_status_strip_test \
    $HSUI_CORE_SRCS \
    $COREUI_CAR_SRCS \
    "$SUI_DIR/Popups/SUIPopoverHost.m" \
    "$SUI_DIR/Popups/SUISoundPopover.m" \
    "$SUI_DIR/SUIStatusStrip.m" \
    "$TEST_DIR/sui_status_strip_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lz -lm -lpthread

run_test sui_clock_timer_test \
    "$SUI_DIR/SUIClockTimer.c" \
    "$TEST_DIR/sui_clock_timer_test.c" \
    -lm

run_test sui_menu_grab_test \
    "$SUI_DIR/SUIMenuGrabState.c" \
    "$TEST_DIR/sui_menu_grab_test.c"

run_test sui_session_control_test \
    "$SUI_DIR/SUISessionControl.c" \
    "$TEST_DIR/sui_session_control_test.c"

run_test sui_confirm_popover_test \
    $HSUI_CORE_SRCS \
    $COREUI_CAR_SRCS \
    "$SUI_DIR/Popups/SUIPopoverHost.m" \
    "$SUI_DIR/Popups/SUIConfirmPopover.m" \
    "$TEST_DIR/sui_confirm_popover_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lz -lm -lpthread

run_test ls_recent_items_test \
    "$ROOT/Frameworks/CoreServices/LaunchServices/LSRecentItems.c" \
    "$TEST_DIR/ls_recent_items_test.c" \
    -framework CoreFoundation

echo "--- [sui_unit_gate] building sui_render_harness ---"
PLUTO_DIR="$ROOT/Libraries/PlutoSVG"
PLUTO_OBJ="$OUT_DIR/plutosvg-obj"
mkdir -p "$PLUTO_OBJ"
PLUTO_OBJS=""
for psrc in \
    plutovg/source/plutovg-blend.c \
    plutovg/source/plutovg-canvas.c \
    plutovg/source/plutovg-font.c \
    plutovg/source/plutovg-ft-math.c \
    plutovg/source/plutovg-ft-raster.c \
    plutovg/source/plutovg-ft-stroker.c \
    plutovg/source/plutovg-matrix.c \
    plutovg/source/plutovg-paint.c \
    plutovg/source/plutovg-path.c \
    plutovg/source/plutovg-rasterize.c \
    plutovg/source/plutovg-surface.c \
    plutosvg/source/plutosvg.c
do
    pobj="$PLUTO_OBJ/$(basename "$psrc" .c).o"
    if [ ! -f "$pobj" ] || [ "$PLUTO_DIR/$psrc" -nt "$pobj" ]; then
        clang -O2 -std=c99 -DPLUTOVG_BUILD -DPLUTOVG_BUILD_STATIC \
            -DPLUTOSVG_BUILD -DPLUTOSVG_BUILD_STATIC \
            -I"$PLUTO_DIR/plutovg/include" \
            -I"$PLUTO_DIR/plutovg/source" \
            -I"$PLUTO_DIR/plutosvg/source" \
            -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -Wno-unused-function \
            -c "$PLUTO_DIR/$psrc" -o "$pobj"
    fi
    PLUTO_OBJS="$PLUTO_OBJS $pobj"
done

if [ -n "${EDEN_COREGLYPHS_BUNDLE:-}" ]; then
    COREGLYPHS_BUNDLE="$EDEN_COREGLYPHS_BUNDLE"
else
    COREGLYPHS_BUNDLE="$BUILD_DIR/sysroot-arm64/System/Library/CoreServices/CoreGlyphs.bundle"
    if [ ! -f "$COREGLYPHS_BUNDLE/Contents/Resources/HarmonySymbols.pack" ] || \
       [ ! -f "$COREGLYPHS_BUNDLE/Contents/Resources/SymbolMap.plist" ]; then
        if ! EDEN_BUILD_DIR="$BUILD_DIR" "$PYTHON" "$ROOT/tools/stage-system-symbols.py" --arch arm64 >/dev/null; then
            echo "FAIL: failed to stage CoreGlyphs.bundle via tools/stage-system-symbols.py" >&2
            exit 1
        fi
    fi
fi
if [ ! -f "$COREGLYPHS_BUNDLE/Contents/Resources/HarmonySymbols.pack" ] || \
   [ ! -f "$COREGLYPHS_BUNDLE/Contents/Resources/SymbolMap.plist" ]; then
    echo "FAIL: CoreGlyphs.bundle symbol bundle missing or incomplete at $COREGLYPHS_BUNDLE (expected HarmonySymbols.pack and SymbolMap.plist)" >&2
    exit 1
fi

# CoreUISymbols.m requires ARC (-fobjc-arc) to retain its SymbolMap dictionary.
COREUI_SYM_OBJ="$OUT_DIR/CoreUISymbols.o"
clang -g -O1 -fobjc-arc -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"$ROOT/include" -I"$ROOT/PrivateFrameworks" -I"$ROOT/PrivateFrameworks/CoreUI" \
    -I"$PLUTO_DIR/plutovg/include" -I"$PLUTO_DIR/plutosvg/source" \
    -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare \
    -c "$COREUI_DIR/CoreUISymbols.m" -o "$COREUI_SYM_OBJ"

# shellcheck disable=SC2086
clang $COMMON_FLAGS $COMMON_INCS \
    -I"$PLUTO_DIR/plutovg/include" \
    -I"$PLUTO_DIR/plutosvg/source" \
    $HSUI_CORE_SRCS \
    $COREUI_CAR_SRCS \
    "$COREUI_SYM_OBJ" \
    "$SUI_DIR/Popups/SUIPopoverHost.m" \
    "$SUI_DIR/Popups/SUISoundPopover.m" \
    "$SUI_DIR/Popups/SUIWiFiPopover.m" \
    "$SUI_DIR/Popups/SUIClockPopover.m" \
    "$SUI_DIR/Popups/SUIAppearancePopover.m" \
    "$SUI_DIR/SUIStatusStrip.m" \
    "$TEST_DIR/sui_render_harness.m" \
    $PLUTO_OBJS \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -framework ImageIO -lz -lm -lpthread \
    -o "$OUT_DIR/sui_render_harness"

echo "--- [sui_unit_gate] running sui_render_harness ---"
rm -f "$RENDER_DIR"/*.png
EDEN_HARMONY_THEME_PATH="$THEME_CAR" EDEN_COREGLYPHS_BUNDLE="$COREGLYPHS_BUNDLE" \
    "$OUT_DIR/sui_render_harness" "$RENDER_DIR"

RENDER_COUNT=$(find "$RENDER_DIR" -maxdepth 1 -name '*.png' -size +0c | wc -l | tr -d ' ')
if [ "$RENDER_COUNT" -ne 12 ]; then
    echo "FAIL: sui_render_harness produced $RENDER_COUNT non-empty PNGs (expected 12)" >&2
    exit 1
fi

echo "PASS: sui_unit_gate (10/10 SystemUIServer host ASan/UBSan unit tests + 12/12 offscreen renders)"
