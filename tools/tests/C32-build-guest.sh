#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../build" ]; then
    BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
else
    BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
fi
COORD=$(CDPATH= cd -- "$BUILD/../coord" && pwd -P)
SDK=$ROOT/out/C32/sdk/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-C32
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
mkdir -p "$ROOT/out/C32/guest" "$SYSROOT/usr/local/bin"
_deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C32-build-guest: FAIL buildlock busy" >&2; exit 1; }
    sleep 2
done
printf 'C32 %s C32-build-guest\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -mmacos-version-min=10.15 \
    --sysroot="$SDK" -O1 -g -fblocks -Wall \
    -o "$ROOT/out/C32/guest/C32-vm" "$ROOT/tools/tests/C32-vm.m" -lobjc
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -mmacos-version-min=10.15 \
    --sysroot="$SDK" -O1 -g -fblocks -fno-objc-arc -Wall \
    -Wno-undeclared-selector -Wno-deprecated-declarations \
    -o "$ROOT/out/C32/guest/C32-probe" "$ROOT/tools/tests/C32-probe.m" -lobjc
install -m 755 "$ROOT/out/C32/guest/C32-vm" "$SYSROOT/usr/local/bin/C32-vm"
install -m 755 "$ROOT/out/C32/guest/C32-probe" "$SYSROOT/usr/local/bin/C32-probe"
install -m 755 "$ROOT/tools/tests/C32-run.sh" "$SYSROOT/usr/local/bin/C32-run.sh"
shasum -a 256 "$SYSROOT/usr/local/bin/C32-vm" "$SYSROOT/usr/local/bin/C32-probe" "$SYSROOT/usr/local/bin/C32-run.sh"
echo "C32-build-guest: PASS"
