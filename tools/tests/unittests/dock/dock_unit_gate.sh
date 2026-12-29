#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Tier-0 host ASan/UBSan unit test gate for CoreServices/Dock (Part 1).
# Compiles and executes all 8 Dock host unit tests:
#   1. dock_launch_guard_test       (P2-LIVE-76 per-attempt launch guard)
#   2. dock_process_watcher_test    (kqueue NOTE_EXIT for non-child surviving apps)
#   3. dock_event_idle_test         (event-driven coalescing, zero idle SkyLight/disk)
#   4. dock_layout_hit_test         (content-sized pill, hit parity, input rect)
#   5. dock_overlay_grab_test       (modal input grab, lock screen, outside-click dismiss)
#   6. dock_minimized_meta_test     (P2-LIVE-74 minimized window icon & title resolution)
#   7. dock_reliability_lock_test   (retry backoff, dead-pid dedup/reuse, 1.5s hover, lock)
#   8. dock_render_surface_test     (1x/1.5x/2x light/dark Modern/Classic surface draws)

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../../.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD_DIR="${EDEN_BUILD_DIR:-$PARENT/build}"
OUT_DIR="${DOCK_GATE_OUT_DIR:-$BUILD_DIR/host-tests/dock-gate}"
PLUTO_OBJ="$OUT_DIR/plutosvg-obj"
mkdir -p "$OUT_DIR" "$PLUTO_OBJ"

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

DOCK_DIR="$ROOT/CoreServices/Dock"
HSUI_DIR="$ROOT/CoreServices/HarmonyShellUI"
TEST_DIR="$ROOT/tools/tests/unittests/dock"
COREUI_DIR="$ROOT/PrivateFrameworks/CoreUI"
LZFSE_DIR="$ROOT/contrib/lzfse/src"
PLUTOVG_DIR="$ROOT/Libraries/PlutoSVG/plutovg"
PLUTOSVG_DIR="$ROOT/Libraries/PlutoSVG/plutosvg"

COMMON_C_FLAGS="-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror"
COMMON_OBJC_FLAGS="-g -O1 -fno-objc-arc -fsanitize=address,undefined -fno-omit-frame-pointer -DHSUI_HOST_TEST=1 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare"
COMMON_INCS="-I$OUT_DIR -I$ROOT/include -I$ROOT/CoreServices -I$DOCK_DIR -I$HSUI_DIR -I$ROOT/PrivateFrameworks -I$COREUI_DIR"

build_plutosvg_and_symbols() {
    for src in "$PLUTOVG_DIR/source"/*.c; do
        base=$(basename "$src" .c)
        obj="$PLUTO_OBJ/$base.o"
        if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
            clang -O1 -g -c "$src" \
                -I"$PLUTOVG_DIR/include" -I"$PLUTOVG_DIR/source" \
                -Wno-unused-parameter -Wno-sign-compare \
                -o "$obj"
        fi
    done

    psvg_src="$PLUTOSVG_DIR/source/plutosvg.c"
    psvg_obj="$PLUTO_OBJ/plutosvg.o"
    if [ ! -f "$psvg_obj" ] || [ "$psvg_src" -nt "$psvg_obj" ]; then
        clang -O1 -g -c "$psvg_src" \
            -I"$PLUTOVG_DIR/include" -I"$PLUTOSVG_DIR/source" \
            -Wno-unused-parameter -Wno-sign-compare \
            -o "$psvg_obj"
    fi

    sym_src="$COREUI_DIR/CoreUISymbols.m"
    sym_obj="$OUT_DIR/CoreUISymbols.o"
    if [ ! -f "$sym_obj" ] || [ "$sym_src" -nt "$sym_obj" ]; then
        clang -O1 -g -fobjc-arc -c "$sym_src" \
            -I"$COREUI_DIR" -I"$PLUTOVG_DIR/include" -I"$PLUTOSVG_DIR/source" \
            -Wno-unused-parameter -Wno-sign-compare \
            -o "$sym_obj"
    fi
}

run_c_test() {
    name="$1"
    shift
    echo "--- [dock_unit_gate] building $name ---"
    clang $COMMON_C_FLAGS -I"$ROOT/include" -I"$DOCK_DIR" "$@" -o "$OUT_DIR/$name"
    echo "--- [dock_unit_gate] running $name ---"
    "$OUT_DIR/$name"
}

run_c_test dock_launch_guard_test \
    "$DOCK_DIR/DockLaunchGuard.c" \
    "$TEST_DIR/dock_launch_guard_test.c"

run_c_test dock_process_watcher_test \
    "$DOCK_DIR/DockProcessWatcher.c" \
    "$TEST_DIR/dock_process_watcher_test.c"

run_c_test dock_event_idle_test \
    "$DOCK_DIR/DockEventLoop.c" \
    "$TEST_DIR/dock_event_idle_test.c" \
    -lm

run_c_test dock_layout_hit_test \
    "$DOCK_DIR/DockLayoutMath.c" \
    "$TEST_DIR/dock_layout_hit_test.c" \
    -lm

run_c_test dock_minimized_meta_test \
    "$DOCK_DIR/DockMinimizedMeta.c" \
    "$TEST_DIR/dock_minimized_meta_test.c"

run_c_test dock_reliability_lock_test \
    "$DOCK_DIR/DockEventLoop.c" \
    "$DOCK_DIR/DockProcessWatcher.c" \
    "$DOCK_DIR/DockSessionPolicy.c" \
    "$TEST_DIR/dock_reliability_lock_test.c" \
    -lm

echo "--- [dock_unit_gate] building dock_overlay_grab_test ---"
clang $COMMON_OBJC_FLAGS $COMMON_INCS \
    "$DOCK_DIR/DockOverlayBridge.m" \
    "$HSUI_DIR/HSUIOverlayCoordinator.m" \
    "$TEST_DIR/dock_overlay_grab_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreFoundation -lm \
    -o "$OUT_DIR/dock_overlay_grab_test"
echo "--- [dock_unit_gate] running dock_overlay_grab_test ---"
"$OUT_DIR/dock_overlay_grab_test"

build_plutosvg_and_symbols
echo "--- [dock_unit_gate] building dock_render_surface_test ---"
clang $COMMON_OBJC_FLAGS $COMMON_INCS \
    "-I$LZFSE_DIR" \
    "$DOCK_DIR/DockLayoutMath.c" \
    "$DOCK_DIR/DockStylePill.c" \
    "$DOCK_DIR/DockStyleShelf.c" \
    "$DOCK_DIR/DockStyleRegistry.c" \
    "$DOCK_DIR/DockSurfaceDraw.c" \
    "$HSUI_DIR/HSUITheme.m" \
    "$HSUI_DIR/HSUIStyleModern.c" \
    "$HSUI_DIR/HSUIStyleClassic.c" \
    "$HSUI_DIR/HSUIStyleRegistry.c" \
    "$HSUI_DIR/HSUICanvas.m" \
    "$HSUI_DIR/HSUIControls.m" \
    "$COREUI_DIR/HarmonyTheme.c" \
    "$COREUI_DIR/car.c" \
    "$COREUI_DIR/bom.c" \
    "$COREUI_DIR/lzfse.c" \
    "$COREUI_DIR/deepmap2.c" \
    "$LZFSE_DIR/lzfse_decode.c" \
    "$LZFSE_DIR/lzfse_decode_base.c" \
    "$LZFSE_DIR/lzfse_fse.c" \
    "$LZFSE_DIR/lzvn_decode_base.c" \
    "$OUT_DIR/CoreUISymbols.o" \
    "$PLUTO_OBJ"/*.o \
    "$TEST_DIR/dock_render_surface_test.m" \
    -framework Foundation -framework CoreGraphics -framework CoreText \
    -framework CoreFoundation -framework IOSurface -lz -lm \
    -o "$OUT_DIR/dock_render_surface_test"
COREGLYPHS_BUNDLE="${EDEN_COREGLYPHS_BUNDLE:-$BUILD_DIR/sysroot-arm64/System/Library/CoreServices/CoreGlyphs.bundle}"
if [ ! -d "$COREGLYPHS_BUNDLE" ] && [ -d "$PARENT/build/sysroot-arm64/System/Library/CoreServices/CoreGlyphs.bundle" ]; then
    COREGLYPHS_BUNDLE="$PARENT/build/sysroot-arm64/System/Library/CoreServices/CoreGlyphs.bundle"
fi
echo "--- [dock_unit_gate] running dock_render_surface_test ---"
EDEN_HARMONY_THEME_PATH="$THEME_CAR" EDEN_COREGLYPHS_BUNDLE="$COREGLYPHS_BUNDLE" \
    "$OUT_DIR/dock_render_surface_test"

run_c_test dock_core_pr1_test \
    "$DOCK_DIR/DockAnim.c" \
    "$DOCK_DIR/DockLayoutMath.c" \
    "$DOCK_DIR/DockState.c" \
    "$TEST_DIR/dock_core_pr1_test.c" \
    -lm

echo "--- [dock_unit_gate] building dock_drag_pr2_test ---"
clang $COMMON_OBJC_FLAGS -I"$ROOT/include" -I"$DOCK_DIR" \
    "$DOCK_DIR/DockDrag.c" \
    "$DOCK_DIR/DockTrash.m" \
    "$DOCK_DIR/DockLayoutMath.c" \
    "$DOCK_DIR/DockState.c" \
    "$TEST_DIR/dock_drag_pr2_test.c" \
    -framework Foundation -lm \
    -o "$OUT_DIR/dock_drag_pr2_test"
echo "--- [dock_unit_gate] running dock_drag_pr2_test ---"
"$OUT_DIR/dock_drag_pr2_test"

run_c_test dock_layout_pr3_test \
    "$DOCK_DIR/DockPrefs.c" \
    "$DOCK_DIR/DockLayoutMath.c" \
    "$TEST_DIR/dock_layout_pr3_test.c" \
    -lm

echo "PASS: dock_unit_gate (11/11 Dock host ASan/UBSan unit tests)"
