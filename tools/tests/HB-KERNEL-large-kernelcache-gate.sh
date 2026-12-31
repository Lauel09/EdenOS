#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-KERNEL-large-kernelcache-gate.sh
# Boots an arm64 kernelcache whose __PRELINK_INFO ends past 0xfffffff008000000
# (one Info.plist is padded by 8 MiB) and runs a command in the guest.
#
# Usage:
#   sh tools/tests/HB-KERNEL-large-kernelcache-gate.sh [--arch arm64]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_OUT_ENV="${GATE_OUT:-}"
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT="${GATE_OUT_ENV:-/tmp/eden-gate-KERNEL-LARGE-KC}"
gate_init "KERNEL-LARGE-KC" "$@"
[ "$GATE_ARCH_MODE" != "amd64" ] || gate_die "arm64 only: the kernelcache is arm64"

OUT="$GATE_OUT/arm64"
ROOT_COPY="$OUT/sysroot"
rm -rf "$OUT"
mkdir -p "$OUT"
cp -cR "${EDEN_SYSROOT_ARM64:-$GATE_BUILD/sysroot-arm64}" "$ROOT_COPY" 2>/dev/null ||
    cp -R "${EDEN_SYSROOT_ARM64:-$GATE_BUILD/sysroot-arm64}" "$ROOT_COPY"
/usr/bin/python3 -I -c '
import plistlib, sys
path = sys.argv[1]
with open(path, "rb") as f:
    info = plistlib.load(f)
# Many short strings: the kernel rejects one very long OSString.
info["EdenGatePadding"] = ["x" * 65536] * 128
with open(path, "wb") as f:
    plistlib.dump(info, f)' "$ROOT_COPY/System/Library/Extensions/IOStorageFamily.kext/Contents/Info.plist"
sh "$GATE_ROOT/tools/tests/B1-kc.sh" "$ROOT_COPY" >"$OUT/kcgen.log" 2>&1 ||
    gate_die "kcgen failed; see $OUT/kcgen.log"

EDEN_SYSROOT_ARM64="$ROOT_COPY" gate_vm_image "$OUT/img"

/usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUT" <<'PY' || gate_die "boot check failed; see $OUT"
import struct
import sys

sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

out = sys.argv[2]
with open(f"{out}/sysroot/System/Library/Kernels/kernelcache", "rb") as f:
    data = f.read()
end, off = 0, 32
for _ in range(struct.unpack_from("<I", data, 16)[0]):
    cmd, size = struct.unpack_from("<II", data, off)
    if cmd == 0x19 and data[off + 8:off + 24].rstrip(b"\0") == b"__PRELINK_INFO":
        va, vmsize = struct.unpack_from("<QQ", data, off + 24)
        end = va + vmsize
    off += size
print(f"CHECK prelink_info_end: {end:#x}")
if end <= 0xfffffff008000000:
    sys.exit("the padding did not move __PRELINK_INFO past 0xfffffff008000000")

with EdenVM(f"{out}/img", out) as vm:
    code, text = vm.run("uname -m")
    print(f"CHECK guest_uname: {text}")
    if code != 0 or text != "arm64":
        sys.exit("no command result from the guest")
PY

gate_info "PASS"
