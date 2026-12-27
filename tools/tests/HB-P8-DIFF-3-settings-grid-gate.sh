#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-P8-DIFF-3-settings-grid-gate.sh -- Spatial grid + navigation gate for
# System Settings (P8-DIFF-3, grid part): fixed four-band grid default in
# Harmony Modern & Classic, page resize-to-fit, Back/Forward/Show All, live
# search dimming + Return best-match, full keyboard use, accessibility labels,
# own vector icons, and the 540pt page-height floor removed (windows fit).
#
# Host lane: static checks, dual-arch build + verify-bin, the full
# SS_GUI_SMOKE_* suite (grid hit-test, page fit, nav history, keyboard, a11y)
# and the HB-P7 system-settings probe (GRID_8TILE_HITTEST).
# Guest lane (arm64 HVF): delegated to HB-P7-system-settings-gate.sh, which
# boots the staged app and runs the same smoke + probe in the guest.
# amd64: cross-compile + verify-bin only (no local TCG boots).
#
# Usage: sh tools/tests/HB-P8-DIFF-3-settings-grid-gate.sh --arch arm64|--host-only

set -u

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-p8-diff-3-settings-grid"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "P8-DIFF-3-SETTINGS-GRID" "$@"

SS_DIR="$GATE_ROOT/CoreServices/SystemSettings"
APP_FILES="$SS_DIR/SSAppController.h $SS_DIR/SSAppController.m $SS_DIR/SSGridView.h \
$SS_DIR/SSGridView.m $SS_DIR/SSPaneViews.h $SS_DIR/SSPaneViews.m $SS_DIR/SSTheme.m \
$SS_DIR/SSBackend.m $GATE_ROOT/include/eden/HarmonyMetrics.h"
PROBE_SRC="$GATE_ROOT/tools/tests/HB-P7-system-settings-probe.m"
WALLPAPERS_DIR="$GATE_ROOT/Resources/Wallpapers"
OUT="$GATE_OUT"
mkdir -p "$OUT"

fails=0
check() {
    if [ "$2" = "PASS" ] || [ "$2" = "1" ]; then
        echo "CHECK $1: PASS"
    else
        echo "CHECK $1: FAIL ($2)"
        fails=$((fails + 1))
    fi
}

# ---- 1. Static analysis on the exact committed blobs ----
gate_info "Static analysis (verify-code + verify-bin both arches)"
gate_verify_code $APP_FILES > "$OUT/verify-code.log" 2>&1 || {
    tail -n 5 "$OUT/verify-code.log" >&2
    gate_die "verify-code failed"
}

# ---- 2. Dual-arch build + binary hygiene ----
gate_info "Building System Settings (arm64 + amd64)"
make -C "$SS_DIR" wallpapers all OUT_DIR="$OUT/build" > "$OUT/build.log" 2>&1 ||
    gate_die "app build failed (see $OUT/build.log)"
gate_verify_bin arm64 "$OUT/build/arm64/System Settings.app/Contents/MacOS/System Settings" ||
    gate_die "verify-bin arm64 failed"
gate_verify_bin amd64 "$OUT/build/amd64/System Settings.app/Contents/MacOS/System Settings" ||
    gate_die "verify-bin amd64 failed"
check dual_arch_binaries PASS

# ---- 3. Host smoke: every grid behaviour, FAILS must be 0 ----
gate_info "Host smoke suite (grid, navigation, fit, keyboard, a11y)"
EDEN_WALLPAPERS_DIR="$WALLPAPERS_DIR" \
    "$OUT/build/arm64/System Settings.app/Contents/MacOS/System Settings" \
    --smoke-test-headless > "$OUT/host-smoke.log" 2>&1
smoke_rc=$?
check host_smoke_exit_0 "$([ "$smoke_rc" = 0 ] && echo PASS || echo "rc=$smoke_rc")"
for key in WINDOW PANES SEARCH REVERT_TIMER GRID_HITTEST THEME DISPLAY_SCALE \
           PRIVACY_POSTURE RAPID_THEME IDLE_CLICK_FLUSH NAV_HISTORY HEADER \
           COLD_DARK_PAINT PAGE_FIT MIN_SIZE KEYBOARD A11Y FIRST_CLICK ROW_CENTER UI_FONT RESULT; do
    line=$(grep "^SS_GUI_SMOKE_${key}=" "$OUT/host-smoke.log" | tail -n 1)
    val=$(printf '%s' "$line" | sed -n "s/^SS_GUI_SMOKE_${key}=//p")
    case "$val" in
        PASS*) check "smoke_${key}" PASS ;;
        "") check "smoke_${key}" "missing" ;;
        *) check "smoke_${key}" "$val" ;;
    esac
done
grep -q "SS_GUI_SMOKE_PAGE_HEIGHT_" "$OUT/host-smoke.log" &&
    check page_heights_reported PASS || check page_heights_reported "missing"

# ---- 4. Host probe: backend round-trips + grid 8-tile hit-test ----
gate_info "Host probe (panes + GRID_8TILE_HITTEST)"
/usr/bin/clang -arch arm64 -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
    -mmacosx-version-min=11.0 -isysroot "$(xcrun --sdk macosx --show-sdk-path)" \
    -I"$SS_DIR" -I"$GATE_ROOT/include" \
    "$PROBE_SRC" "$SS_DIR/SSTheme.m" "$SS_DIR/SSBackend.m" "$SS_DIR/SSPaneViews.m" \
    "$SS_DIR/SSGridView.m" "$SS_DIR/SSAppController.m" \
    -framework Cocoa -framework CoreFoundation -framework CoreGraphics \
    -framework CoreAudio -framework SystemConfiguration -framework CoreWLAN \
    -framework IOKit -framework Security -framework ImageIO -framework QuartzCore \
    -o "$OUT/host-probe" >> "$OUT/build.log" 2>&1 || gate_die "probe build failed"
EDEN_WALLPAPERS_DIR="$WALLPAPERS_DIR" "$OUT/host-probe" > "$OUT/host-probe.log" 2>&1
probe_rc=$?
check host_probe_exit_0 "$([ "$probe_rc" = 0 ] && echo PASS || echo "rc=$probe_rc")"
grep -q "PASS  GRID_8TILE_HITTEST" "$OUT/host-probe.log" &&
    check probe_grid_8tile_hittest PASS || check probe_grid_8tile_hittest FAIL
grep -q "HB-P7-SYSTEM-SETTINGS-PROBE: FAILS=0 (ALL PASS)" "$OUT/host-probe.log" &&
    check probe_all_backend_roundtrips PASS || check probe_all_backend_roundtrips FAIL

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    echo "P8-DIFF-3-SETTINGS-GRID: HOST-ONLY fails=$fails"
    [ "$fails" = 0 ] || exit 1
    exit 0
fi

# ---- 5. Guest lane (arm64 HVF): the updated settings gate boots the staged
#         app and runs the same smoke + probe + crash checks in the guest. ----
if [ "$GATE_ARCH_MODE" = "arm64" ] || [ "$GATE_ARCH_MODE" = "both" ]; then
    gate_info "Guest lane: delegating boot to HB-P7-system-settings-gate.sh --arch arm64"
    if sh "$GATE_ROOT/tools/tests/HB-P7-system-settings-gate.sh" --arch arm64 \
        > "$OUT/guest-p7-gate.log" 2>&1; then
        check guest_arm64_settings_gate PASS
    else
        tail -n 25 "$OUT/guest-p7-gate.log" >&2
        check guest_arm64_settings_gate FAIL
    fi
else
    gate_info "Guest lane skipped for amd64 (cross-compile + verify-bin only)"
fi

echo "P8-DIFF-3-SETTINGS-GRID: $([ "$fails" = 0 ] && echo PASS || echo FAIL) fails=$fails"
[ "$fails" = 0 ] || exit 1
exit 0
