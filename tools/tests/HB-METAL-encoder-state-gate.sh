#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-METAL-encoder-state-gate.sh
# Terminal-only offscreen Metal render/stencil/blit encoder state & CAMetalLayer
# slot retirement parity gate (#449 PR 3): runs the same program on macOS host
# and EdenOS arm64 (HVF) and compares exact CHECK lines.
#
# Usage:
#   sh tools/tests/HB-METAL-encoder-state-gate.sh [--arch arm64] [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_OUT_ENV="${GATE_OUT:-}"
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-METAL-ENCODER-STATE"
GATE_OUT="${GATE_OUT_ENV:-$GATE_OUT_DEFAULT}"
gate_init "METAL-ENCODER-STATE" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/metal/metal_encoder_state_test.m"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_BIN="$GATE_OUT/metal_encoder_state_test"
HOST_OUT="$GATE_OUT/host.out"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -framework Foundation -framework Metal -framework QuartzCore \
    "$PROBE_SRC" -o "$HOST_BIN"

gate_info "Running macOS host reference"
"$HOST_BIN" >"$HOST_OUT" 2>"$GATE_OUT/host.err"
cat "$HOST_OUT"
grep -q '^METAL-ENCODER-STATE-TEST-DONE$' "$HOST_OUT" || gate_die "Host probe missing DONE marker"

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
SYSROOT="${EDEN_SYSROOT_ARM64:-$GATE_BUILD/sysroot-arm64}"
rm -rf "$OUTDIR"
mkdir -p "$OUTDIR"

gate_verify_bin arm64 "$SYSROOT/usr/lib/libeden_vkmetal.dylib"
gate_verify_bin arm64 "$SYSROOT/System/Library/Frameworks/Metal.framework/Versions/A/Metal"
gate_verify_bin arm64 "$SYSROOT/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"
gate_verify_bin arm64 "$HOST_BIN"

gate_vm_image "$OUTDIR/img" \
    "$HOST_BIN:/usr/local/bin/metal_encoder_state_test"

gate_info "[arm64] Running offscreen Metal encoder state probe in headless VM"
/usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUTDIR" "$HOST_OUT" <<'PY' || gate_die "Metal encoder state check failed; see $OUTDIR"
import sys
from pathlib import Path

lib, out_dir, host_out = sys.argv[1:4]
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

with EdenVM(f"{out_dir}/img", out_dir) as vm:
    rc, text = vm.run("HOME=/var/root /usr/local/bin/metal_encoder_state_test 2>&1", 120)
    Path(f"{out_dir}/guest.out").write_text(text)
    print(text)
    ok1 = vm.check("probe_exit", rc == 0 and "METAL-ENCODER-STATE-TEST-DONE" in text, f"rc={rc}")
    host_lines = [ln for ln in Path(host_out).read_text().splitlines() if ln.startswith("CHECK ")]
    guest_lines = [ln for ln in text.splitlines() if ln.startswith("CHECK ")]
    ok2 = vm.check("matches_macos_exact", bool(host_lines) and host_lines == guest_lines,
                   f"host={host_lines} guest={guest_lines}")
    if not (ok1 and ok2):
        sys.exit(1)
PY

gate_info "PASS: all checks matched macOS host exactly"
