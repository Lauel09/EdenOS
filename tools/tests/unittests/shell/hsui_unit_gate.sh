#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Tier-0 host ASan/UBSan unit test gate for CoreServices/HarmonyShellUI.
# Compiles and executes all 5 HarmonyShellUI unit tests:
#   1. hsui_theme_test          (CoreUI theme, blur default, queue-safe refresh/destroy)
#   2. hsui_canvas_test         (premul blits, clipping, continuous scales, text, LRU cache)
#   3. hsui_surface_window_test (resize atomicity, copy bounds, draw-before-attach, lock safety)
#   4. hsui_controls_test       (layout/hit parity, slider capture/scroll/keys, secure field wipe)
#   5. hsui_overlay_test        (cross-process exclusion, lock order, reentrant open, destroy-in-cb)

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../../.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD_DIR="${EDEN_BUILD_DIR:-$PARENT/build}"
OUT_DIR="${HSUI_GATE_OUT_DIR:-$BUILD_DIR/host-tests/hsui-gate}"
mkdir -p "$OUT_DIR"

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
COMMON_INCS="-I$OUT_DIR -I$ROOT/include -I$ROOT/CoreServices -I$ROOT/CoreServices/HarmonyShellUI -I$ROOT/PrivateFrameworks -I$ROOT/PrivateFrameworks/CoreUI"

HSUI_DIR="$ROOT/CoreServices/HarmonyShellUI"
TEST_DIR="$ROOT/tools/tests/unittests/shell"
COREUI_DIR="$ROOT/PrivateFrameworks/CoreUI"
LZFSE_DIR="$ROOT/contrib/lzfse/src"

run_test() {
    name="$1"
    shift
    echo "--- [hsui_unit_gate] building $name ---"
    clang $COMMON_FLAGS $COMMON_INCS "$@" -o "$OUT_DIR/$name"
    echo "--- [hsui_unit_gate] running $name ---"
    EDEN_HARMONY_THEME_PATH="$THEME_CAR" "$OUT_DIR/$name"
}

run_test hsui_theme_test \
    "-I$LZFSE_DIR" \
    "$HSUI_DIR/HSUITheme.m" \
    "$COREUI_DIR/HarmonyTheme.c" \
    "$COREUI_DIR/car.c" \
    "$COREUI_DIR/bom.c" \
    "$COREUI_DIR/lzfse.c" \
    "$COREUI_DIR/deepmap2.c" \
    "$LZFSE_DIR/lzfse_decode.c" \
    "$LZFSE_DIR/lzfse_decode_base.c" \
    "$LZFSE_DIR/lzfse_fse.c" \
    "$LZFSE_DIR/lzvn_decode_base.c" \
    "$TEST_DIR/hsui_theme_test.c" \
    -framework Foundation -framework CoreFoundation -lz -lm

run_test hsui_canvas_test \
    "$HSUI_DIR/HSUICanvas.m" \
    "$TEST_DIR/hsui_canvas_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lm

run_test hsui_surface_window_test \
    "$HSUI_DIR/HSUICanvas.m" \
    "$HSUI_DIR/HSUISurfaceWindow.m" \
    "$TEST_DIR/hsui_surface_window_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lm

run_test hsui_controls_test \
    "-I$LZFSE_DIR" \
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
    "$TEST_DIR/hsui_controls_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText -framework CoreFoundation -framework IOSurface -lz -lm

run_test hsui_overlay_test \
    "$HSUI_DIR/HSUIOverlayCoordinator.m" \
    "$TEST_DIR/hsui_overlay_test.c" \
    -framework Foundation -framework CoreGraphics -framework CoreFoundation -lm

echo "PASS: hsui_unit_gate (5/5 HarmonyShellUI host ASan/UBSan unit tests)"
