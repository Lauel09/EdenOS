#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-GUI-probes-host-gate.sh -- The parts of HB-GUI-interact-gate.sh's test tooling that need no
# VM: the guest programs build for both arches, the NSEvent reference runs on macOS, and the
# comparison and the panic detector each report a planted fault.
#
# Usage: HB-GUI-probes-host-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu
. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init HB-GUI-probes-host "$@"
T=$(mktemp -d /tmp/eden-gui-probes.XXXXXX)
trap 'rm -rf "${T:?}"' EXIT INT TERM
E2E="$GATE_ROOT/tools/tests/desktop-e2e"
SRC="$GATE_ROOT/tools/tests/apitests/appkit/mouse_event_order_test.m"

if [ "$GATE_HOST_ONLY" = 0 ]; then
    for a in $GATE_ARCHES; do
        sdk="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        [ "$a" = arm64 ] || sdk="$GATE_ROOT/out/amd64-sdk"
        sh "$E2E/build-gui-probes.sh" "$a" "$sdk" "$GATE_BUILD/sysroot-$a" "$T/$a" > "$T/build-$a.log" 2>&1 || {
            grep -aE 'error:|Undefined|FAIL' "$T/build-$a.log" | head -8
            gate_die "guest test programs do not build for $a"
        }
        echo "CHECK guest-programs-$a: PASS"
    done
fi

sh "$GATE_ROOT/tools/tests/diff-oracle.sh" run-host "$SRC" "$T/host.log" \
    -- -fobjc-arc -Wno-unused-parameter -framework AppKit || gate_die "the macOS reference does not run"
n=$(grep -c '^CHECK ns-' "$T/host.log" || true)
[ "$n" -ge 18 ] || gate_die "the macOS reference printed only $n checks"
sed 's/window=(210.50,110.25)/window=(210.50,111.25)/' "$T/host.log" > "$T/wrong.log"
sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare "$T/host.log" "$T/host.log" self > "$T/same.out" ||
    gate_die "identical logs compare as different"
if sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare "$T/host.log" "$T/wrong.log" planted > "$T/wrong.out"; then
    gate_die "the comparison missed a planted wrong coordinate"
fi
echo "CHECK nsevent-comparison-detects-fault: PASS $(grep -c '^MISMATCH' "$T/wrong.out") mismatches reported"

GATE="$GATE_ROOT/tools/tests/HB-GUI-interact-gate.sh"
sed -n '/^gate_scales() {/,/^}/p' "$GATE" > "$T/gate-scales.sh"
[ -s "$T/gate-scales.sh" ] || gate_die "gate_scales() is missing from HB-GUI-interact-gate.sh"
s_default=$(sh -c '. "$1"; ALL_SCALES=0; gate_scales' sh "$T/gate-scales.sh")
s_all=$(sh -c '. "$1"; ALL_SCALES=1; gate_scales' sh "$T/gate-scales.sh")
[ "$s_default" = "2" ] || gate_die "default gate scales are '$s_default', expected '2'"
[ "$s_all" = "2 1" ] || gate_die "--all-scales gate scales are '$s_all', expected '2 1'"
if sh "$GATE" --arch arm64 --all-scales --bogus > "$T/opts.log" 2>&1; then
    gate_die "gate accepted --bogus"
fi
grep -q 'unknown option --bogus' "$T/opts.log" ||
    gate_die "gate did not parse --all-scales before --bogus: $(cat "$T/opts.log")"
echo "CHECK gate-scale-options: PASS"

python3 -B - "$E2E" "$T" <<'PY' || gate_die "panic detector self-test"
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from panic_capture import panic_line
log = Path(sys.argv[2]) / "serial.log"
log.write_text("W6SKY ready\nthread 'main' panicked at src/main.rs\n")
assert panic_line(log) is None, "a userland message was taken for a kernel panic"
log.write_text('ok\npanic(cpu 1 caller 0x1): "Spinlock timeout"\n')
assert panic_line(log) == 'panic(cpu 1 caller 0x1): "Spinlock timeout"'
print("CHECK panic-detector: PASS")
PY

python3 -B - "$E2E" <<'PY' || gate_die "dock layout parser self-test"
import sys
sys.path.insert(0, sys.argv[1])
from gui_probes import (
    WINDOW_MIN_FRAMES,
    dock_box, dock_hover_boxes, dock_hover_tile_pos, dock_span,
    dock_speed_tiles, dock_tile_pos, evaluate_window_drag_cost,
    parse_dock_layout,
)

# 0. cost-window-drag must reject low frame counts (e.g. 35/120) and accept healthy ones.
assert WINDOW_MIN_FRAMES >= 60
assert not evaluate_window_drag_cost(35, 35 * 200_000, 0, 1.0, moves=120), "35 frames must fail"
assert not evaluate_window_drag_cost(59, 59 * 200_000, 0, 2.0, moves=120), "59 frames must fail"
assert evaluate_window_drag_cost(120, 120 * 500_000, 0, 1.0, moves=120), "120 frames@1x must pass"
assert evaluate_window_drag_cost(120, 120 * 2_000_000, 0, 2.0, moves=120), "120 frames@2x must pass"
assert not evaluate_window_drag_cost(120, 120 * 500_000, 1, 1.0, moves=120), "full repaint must fail"
assert not evaluate_window_drag_cost(200, 200 * 500_000, 0, 1.0, moves=120), "excess frames must fail"

# 1. Missing or malformed layout MUST fail clearly (never fall back to fixed positions).
for bad in ("", "W6SKY ready\nDOCK: started\n", "DOCK-LAYOUT {not-json\n",
            'DOCK-LAYOUT {"scale":1.0,"tile_w":48,"tile_cy":756,"pill":[0,0,10,10],"tiles":[]}\n'):
    try:
        parse_dock_layout(bad)
        raise AssertionError(f"expected RuntimeError for {bad!r}")
    except RuntimeError:
        pass

# 2. 7-tile layout (System Settings shifted from 604 to 575) + subsequent minimized update.
sample = (
    'W6SKY ready\n'
    'DOCK-LAYOUT {"scale":1.0,"tile_w":48,"tile_cy":756,"pill":[404,726,472,68],"tiles":['
    '{"name":"Alacritty","kind":"pinned","cx":459,"min":0},'
    '{"name":"Atlas","kind":"pinned","cx":517,"min":0},'
    '{"name":"System Settings","kind":"pinned","cx":575,"min":0},'
    '{"name":"Hex Fiend","kind":"pinned","cx":633,"min":0},'
    '{"name":"VLC","kind":"pinned","cx":691,"min":0},'
    '{"name":"Applications","kind":"stack_apps","cx":761,"min":0},'
    '{"name":"Downloads","kind":"stack_downloads","cx":819,"min":0}]}\n'
)
lay = parse_dock_layout(sample)
assert dock_tile_pos(lay, "System Settings") == (575, 756)
assert dock_tile_pos(lay, "Alacritty") == (459, 756)
assert dock_hover_tile_pos(lay) == (517, 756)
assert dock_span(lay) == (459, 691, 756)
assert dock_box(lay) == (384, 658, 896, 798)
assert dock_hover_boxes(lay) == ((493, 680, 541, 712), (491, 728, 543, 772))
assert dock_speed_tiles(lay)[0] == (575, 756) and len(dock_speed_tiles(lay)) == 4

# 3. Latest line wins when Settings minimizes and shifts tiles left.
sample_min = sample + (
    'DOCK-LAYOUT {"scale":2.0,"tile_w":48,"tile_cy":756,"pill":[375,726,530,68],"tiles":['
    '{"name":"Alacritty","kind":"pinned","cx":430,"min":0},'
    '{"name":"Atlas","kind":"pinned","cx":488,"min":0},'
    '{"name":"System Settings","kind":"pinned","cx":546,"min":0},'
    '{"name":"System Settings","kind":"minimized","cx":732,"min":1},'
    '{"name":"Applications","kind":"stack_apps","cx":790,"min":0}]}\n'
)
lay2 = parse_dock_layout(sample_min)
assert dock_tile_pos(lay2, "System Settings") == (546, 756)
assert dock_tile_pos(lay2, "System Settings", kind="minimized") == (732, 756)
try:
    dock_tile_pos(lay2, "Nonexistent App")
    raise AssertionError("expected RuntimeError for missing tile")
except RuntimeError:
    pass
print("CHECK dock-layout-parser: PASS")
PY
gate_info "PASS"
