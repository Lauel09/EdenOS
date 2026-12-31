#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-METAL-shader-compiler-gate.sh
# Terminal-only offscreen Metal shader compiler parity gate: runs the same
# program on macOS host and EdenOS arm64 (HVF) and compares exact pixel values
# and compile-error acceptance/rejection line by line.
#
# Usage:
#   sh tools/tests/HB-METAL-shader-compiler-gate.sh [--arch arm64] [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_OUT_ENV="${GATE_OUT:-}"
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-METAL-SHADER-COMPILER"
GATE_OUT="${GATE_OUT_ENV:-$GATE_OUT_DEFAULT}"
gate_init "METAL-SHADER-COMPILER" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/metal/metal_shader_compiler_test.m"
HOST_SDK=$(xcrun --show-sdk-path)
ITERM_METALLIB="/Applications/iTerm.app/Contents/Resources/default.metallib"

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_BIN="$GATE_OUT/metal_shader_compiler_test"
HOST_OUT="$GATE_OUT/host.out"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -framework Foundation -framework Metal \
    "$PROBE_SRC" -o "$HOST_BIN"

HOST_ARGS=""
if [ -f "$ITERM_METALLIB" ]; then
    HOST_ARGS="--metallib $ITERM_METALLIB"
else
    echo "CHECK iterm2_metallib: SKIP (iTerm.app not installed)"
fi

gate_info "Running macOS host reference"
# shellcheck disable=SC2086
"$HOST_BIN" $HOST_ARGS >"$HOST_OUT" 2>"$GATE_OUT/host.err"
cat "$HOST_OUT"
grep -q '^METAL-SHADER-COMPILER-TEST-DONE$' "$HOST_OUT" || gate_die "Host probe missing DONE marker"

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
gate_verify_bin arm64 "$HOST_BIN"

if [ -f "$ITERM_METALLIB" ]; then
    gate_vm_image "$OUTDIR/img" \
        "$HOST_BIN:/usr/local/bin/metal_shader_compiler_test" \
        "$ITERM_METALLIB:/usr/local/share/iterm2-default.metallib"
    GUEST_CMD="/usr/local/bin/metal_shader_compiler_test --metallib /usr/local/share/iterm2-default.metallib"
else
    gate_vm_image "$OUTDIR/img" \
        "$HOST_BIN:/usr/local/bin/metal_shader_compiler_test"
    GUEST_CMD="/usr/local/bin/metal_shader_compiler_test"
fi

gate_info "[arm64] Running offscreen Metal parity probe in headless VM"
/usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUTDIR" "$HOST_OUT" "$GUEST_CMD" <<'PY' || gate_die "Metal parity check failed; see $OUTDIR"
import sys
from pathlib import Path

lib, out_dir, host_out, guest_cmd = sys.argv[1:5]
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

with EdenVM(f"{out_dir}/img", out_dir) as vm:
    rc, text = vm.run(f"HOME=/var/root {guest_cmd} 2>&1", 120)
    Path(f"{out_dir}/guest.out").write_text(text)
    print(text)
    ok1 = vm.check("probe_exit", rc == 0 and "METAL-SHADER-COMPILER-TEST-DONE" in text, f"rc={rc}")
    host_lines = [ln for ln in Path(host_out).read_text().splitlines() if ln.startswith("CHECK ")]
    guest_lines = [ln for ln in text.splitlines() if ln.startswith("CHECK ")]
    ok2 = vm.check("matches_macos_exact", bool(host_lines) and host_lines == guest_lines,
                   f"host={host_lines} guest={guest_lines}")
    if not (ok1 and ok2):
        sys.exit(1)
PY

gate_info "PASS: all checks matched macOS host exactly"
