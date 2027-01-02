#!/bin/sh
# Y1 gate (item 5): public CGEvent surface must match the host Mac.
# Compiles Y1-cgprobe.c for the host (ApplicationServices) and for the guest
# (ravyn CoreGraphics) and compares the deterministic lines.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
SYSROOT=$BUILD/sysroot
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# Host ground truth (deterministic lines only).
clang -framework ApplicationServices -o "$T/host" "$ROOT/tools/tests/Y1-cgprobe.c"
"$T/host" > "$T/host.out"

# Build the guest probe by compiling our CGEvent.m directly into it.  Linking
# against the sysroot CoreGraphics dylib is not enough: its absolute install
# name resolves to the HOST framework on this Mac (SIP ignores
# DYLD_LIBRARY_PATH), so the probe would not exercise our code.
sh "$ROOT/tools/tests/Y1-build-cgevent.sh" >/dev/null
CG_SRC=$ROOT/Frameworks/CoreGraphics
CGOBJ=$(mktemp -d)
"$TOOLS/clang" -c -g -D__edenos__ -D__ravynos__ -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
  -fblocks -I"$CG_SRC" -Wno-implicit-function-declaration \
  -o "$CGOBJ/CGEvent.o" "$CG_SRC/CGEvent.m"
"$TOOLS/clang" -D__edenos__ -D__ravynos__ -mmacos-version-min=10.15 --sysroot=$SDK \
  -I"$CG_SRC" -F"$SYSROOT/System/Library/Frameworks" -o "$T/guest" \
  "$ROOT/tools/tests/Y1-cgprobe.c" "$CGOBJ/CGEvent.o" \
  -framework CoreFoundation -lSystem
"$T/guest" > "$T/guest.out"
rm -rf "$CGOBJ"

echo "---- host ----"; cat "$T/host.out"
echo "---- guest ----"; cat "$T/guest.out"

# Compare deterministic lines.  CG_KBD_FLAGS_DOWN (device-dependent) and
# CG_SRC_STATE_ID (private-source internal id) are printed for reference but
# excluded from the comparison.
grep -v -E '^CG_KBD_FLAGS_DOWN=|^CG_SRC_STATE_ID=' "$T/host.out" > "$T/host.cmp"
grep -v -E '^CG_KBD_FLAGS_DOWN=|^CG_SRC_STATE_ID=' "$T/guest.out" > "$T/guest.cmp"
if diff -u "$T/host.cmp" "$T/guest.cmp"; then
    echo "Y1-cggate: PASS (deterministic CGEvent probe lines match host)"
else
    echo "Y1-cggate: FAIL (guest CGEvent lines differ from host)"
    exit 1
fi
