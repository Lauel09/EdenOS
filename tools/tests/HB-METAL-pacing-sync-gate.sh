#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-METAL-pacing-sync-gate.sh
# Issue #540 verification gate: tests CAMetalLayer displaySyncEnabled pacing
# (paced vs uncapped + stale clamp), presentsWithTransaction (CATransaction +
# GPU completion), tessellation push-constant layout, and cross-process
# MTLSharedEvent (EdenSyncObj) in headless arm64 HVF VM.
#
# Usage:
#   sh tools/tests/HB-METAL-pacing-sync-gate.sh [--arch arm64]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_OUT_ENV="${GATE_OUT:-}"
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-METAL-PACING-SYNC"
GATE_OUT="${GATE_OUT_ENV:-$GATE_OUT_DEFAULT}"
gate_init "METAL-PACING-SYNC" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/metal/metal_pacing_sync_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

for _a in $GATE_ARCHES; do
    if [ "$_a" != "arm64" ]; then
        gate_die "arm64 HVF only: refusing to boot non-arm64 VM ($_a)"
    fi
done

OUTDIR="$GATE_OUT/arm64"
SYSROOT="${EDEN_SYSROOT_ARM64:-$GATE_BUILD/sysroot-arm64}"
HOST_SDK=$(xcrun --show-sdk-path)
rm -rf "$OUTDIR"
mkdir -p "$OUTDIR"

BIN="$OUTDIR/metal_pacing_sync_test"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 \
    -isysroot "$HOST_SDK" -O2 -Wall -Wextra -Wno-deprecated-declarations -fblocks \
    -I"$GATE_ROOT/include" \
    -framework Foundation -framework Metal -framework QuartzCore -framework IOSurface \
    "$PROBE_SRC" -o "$BIN"

gate_verify_bin arm64 "$SYSROOT/usr/lib/libvulkan.1.dylib"
gate_verify_bin arm64 "$SYSROOT/usr/lib/libeden_vkmetal.dylib"
gate_verify_bin arm64 "$SYSROOT/System/Library/Frameworks/Metal.framework/Versions/A/Metal"
gate_verify_bin arm64 "$SYSROOT/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"
gate_verify_bin arm64 "$BIN"

gate_vm_image "$OUTDIR/img" \
    "$BIN:/usr/local/bin/metal_pacing_sync_test"

gate_info "[arm64] Running Metal pacing & cross-process sync probe in headless VM"
/usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUTDIR" <<'PY' || gate_die "Metal pacing/sync gate failed; see $OUTDIR"
import sys
from pathlib import Path

lib, out_dir = sys.argv[1:3]
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

with EdenVM(f"{out_dir}/img", out_dir) as vm:
    rc, text = vm.run("HOME=/var/root /usr/local/bin/metal_pacing_sync_test 2>&1", 120)
    Path(f"{out_dir}/guest.out").write_text(text)
    print(text)
    ok = vm.check("probe_exit", rc == 0 and "METAL-PACING-SYNC-TEST-DONE fails=0" in text, f"rc={rc}")
    if not ok:
        sys.exit(1)
PY

gate_info "PASS: all Metal pacing, transaction, tessellation, and cross-process SharedEvent checks passed"
