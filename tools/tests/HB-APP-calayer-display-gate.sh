#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-APP-calayer-display-gate.sh
# CALayer on-screen display gate: small-view redraw parity, colour stability
# and two-frame display (red, then green).
#
# A small opaque layer-backed view inside a layer-backed content view changes
# its drawn contents and must redraw only that view; the host macOS run is the
# ground truth.  A non-opaque layer-backed view over an opaque white view must
# keep its on-screen 50%-red colour stable across six redraws.  A layer-backed
# NSWindow then requests two frames solely via -[CALayer setNeedsDisplayInRect:],
# and the host QMP driver samples the real framebuffer requiring red first,
# then green.
#
# Usage:
#   sh tools/tests/HB-APP-calayer-display-gate.sh [--arch arm64|both] [--host-only]
#   EDEN_SYSROOT_ARM64=/path/to/sysroot sh tools/tests/HB-APP-calayer-display-gate.sh

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_OUT_ENV="${GATE_OUT:-}"
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-CALAYER-TWO-FRAME"
GATE_OUT="${GATE_OUT_ENV:-$GATE_OUT_DEFAULT}"
gate_init "APP-CALAYER-TWO-FRAME" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/quartzcore/app_calayer_two_frame_test.m"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

gate_info "Running host macOS small-view redraw reference"
HOST_BIN="$GATE_OUT/host-probe"
HOST_SMALL_OUT="$GATE_OUT/host-small-view.out"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework CoreGraphics -framework Foundation -framework QuartzCore \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" --small-view >"$HOST_SMALL_OUT" 2>"$GATE_OUT/host-small-view.err"
cat "$HOST_SMALL_OUT"
grep -q '^FAILS=0$' "$HOST_SMALL_OUT" || gate_die "Host small-view redraw probe reported FAILS"
grep -q '^HB-APP-CALAYER-SMALL-VIEW-DONE$' "$HOST_SMALL_OUT" || gate_die "Host small-view redraw probe missing DONE marker"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

for _a in $GATE_ARCHES; do
    if [ "$_a" != "arm64" ]; then
        gate_die "arm64 HVF only: refusing to boot non-arm64 VM ($_a)"
    fi
done

OUTDIR="$GATE_OUT/arm64"
PROBE_BIN="$OUTDIR/HB-APP-calayer-two-frame-probe"
SYSROOT="${EDEN_SYSROOT_ARM64:-$GATE_BUILD/sysroot-arm64}"
rm -rf "$OUTDIR"
mkdir -p "$OUTDIR"

gate_info "[arm64] Building the probe and the desktop image"
gate_verify_bin arm64 "$SYSROOT/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework CoreGraphics -framework Foundation -framework QuartzCore \
    "$PROBE_SRC" -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"
gate_vm_image "$OUTDIR/img" "$PROBE_BIN:/usr/local/bin/HB-APP-calayer-two-frame-probe"

gate_info "[arm64] Checking redraws on the real screen"
/usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUTDIR" "$HOST_SMALL_OUT" <<'PY' || gate_die "on-screen checks failed; see $OUTDIR"
import re
import sys
from pathlib import Path

lib, out_dir, host_small_out = sys.argv[1:4]
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

PROBE = "HOME=/var/root /usr/local/bin/HB-APP-calayer-two-frame-probe"


def area(img, x, y, r):
    return img.mean_rgb(bbox=(x - r, y - r, x + r + 1, y + r + 1))


def centre(img):
    return area(img, img.width // 2, img.height // 2, 24)


def is_red(img):
    r, g, b = centre(img)
    return r >= 220 and g <= 40 and b <= 40


def is_green(img):
    r, g, b = centre(img)
    return g >= 220 and r <= 40 and b <= 40


def number(pattern, text):
    found = re.search(pattern, text)
    return int(found.group(1)) if found else 0


with EdenVM(f"{out_dir}/img", out_dir) as vm:
    # A small opaque view redraws alone, as on macOS.
    rc, text = vm.run(f"{PROBE} --small-view 2>&1", 30)
    vm.check("small_view_probe_exit", rc == 0 and "HB-APP-CALAYER-SMALL-VIEW-DONE" in text, f"rc={rc}")
    host, guest = ([ln for ln in t.splitlines() if ln.startswith("CHECK ")]
                   for t in (Path(host_small_out).read_text(), text))
    vm.check("small_view_matches_macos", bool(host) and host == guest, f"macos={host} eden={guest}")

    # A see-through view keeps its colour over six redraws.
    pid = vm.start(f"{PROBE} --color-test", "/tmp/calayer-color.log")
    ready = vm.wait_file("/tmp/calayer-color-initial.ready")
    geom = re.search(r"GEOM (\S+) (\S+)", vm.read("/tmp/calayer-color-geom"))
    before = after = (-1.0, -1.0, -1.0)
    if ready and geom:
        def spot(img):
            return area(img, round(float(geom.group(1))), round(img.height - float(geom.group(2))), 2)

        def is_pink(img):
            global before
            before = r, g, b = spot(img)
            return r >= 200 and 60 <= g <= 210 and 60 <= b <= 210 and r > g + 30

        pink = vm.check("color_initial_pink", vm.wait_screen("color-initial.png", is_pink, 5), before)
        vm.run("touch /tmp/calayer-color-go")
        done = vm.wait_file("/tmp/calayer-color-done.ready", 10)
        vm.serial.pump(0.3)
        after = spot(vm.screenshot("color-final.png"))
        vm.check("color_stable", pink and done and max(abs(a - b) for a, b in zip(before, after)) <= 2,
                 f"before={before} after={after}")
    else:
        vm.check("color_window_ready", False)
    vm.run("touch /tmp/calayer-color-exit")
    exited = vm.wait_exit(pid)
    log = vm.read("/tmp/calayer-color.log")
    redraws = number(r"COLOR_REDRAWS=(\d+)", log)
    vm.check("color_redraws_6", redraws >= 6, f"redraws={redraws}")
    vm.check("color_probe_exit", exited and "FAILS=0" in log and "HB-APP-CALAYER-COLOR-DONE" in log)

    # Two frames requested only through -[CALayer setNeedsDisplayInRect:].
    pid = vm.start(PROBE, "/tmp/calayer-two-frame.log")
    vm.check("red_marker", vm.wait_file("/tmp/calayer-two-frame-red.ready"))
    vm.check("red_frame_on_screen", vm.wait_screen("red.png", is_red))
    vm.run("touch /tmp/calayer-two-frame-go-green")
    vm.check("green_marker", vm.wait_file("/tmp/calayer-two-frame-green.ready"))
    vm.check("green_frame_on_screen", vm.wait_screen("green.png", is_green))
    vm.run("touch /tmp/calayer-two-frame-exit")
    vm.check("probe_exit", vm.wait_exit(pid))
    displays = number(r"DISPLAY_COUNT=(\d+)", vm.read("/tmp/calayer-two-frame.log"))
    vm.check("display_count_ge2", displays >= 2, f"displays={displays}")
sys.exit(vm.finish())
PY
gate_info "HB-APP-CALAYER-TWO-FRAME-PASS"
