#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
_find_build() {
    for c in "$ROOT/../../build" "$ROOT/../build"; do
        [ -x "$c/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ] && { echo "$c"; return 0; }
    done
    return 1
}
BUILD=$(_find_build) || { echo "F23-probe: SKIP no toolchain build dir" >&2; exit 2; }
BASE=$(dirname "$BUILD")
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=${F23_SYSROOT:-$BUILD/sysroot-F23}
COORD=$BASE/coord
OUT=$ROOT/out/F23
GOLD=$ROOT/tools/tests/F23-probe.host.txt
HOSTBIN=$OUT/F23-probe-host
GUESTBIN=$OUT/F23-probe-guest
SHAREGOLD=usr/local/share/F23-probe.host.txt
BINDIR=usr/local/bin/F23-probe
mkdir -p "$OUT"

HOSTCC=$(xcrun --find clang)
HOSTSDK=$(xcrun --show-sdk-path)
"$HOSTCC" -arch arm64 -isysroot "$HOSTSDK" -O1 -mmacosx-version-min=11.0 -Wno-deprecated-declarations \
    -o "$HOSTBIN" "$ROOT/tools/tests/F23-probe.m" \
    -framework CoreData -framework Foundation || { echo "F23-probe: FAIL host compile" >&2; exit 1; }
"$HOSTBIN" > "$GOLD" 2>&1 || true
grep -q '^F23-RESULT PASS$' "$GOLD" || { echo "F23-probe: FAIL host golden" >&2; tail -40 "$GOLD"; exit 1; }

"$TC/usr/bin/clang" --target=aarch64-apple-darwin -isysroot "$SDK" -O1 -Wno-incompatible-sysroot \
    -I "$ROOT/Frameworks" \
    -F "$SYSROOT/System/Library/Frameworks" -F "$SDK/System/Library/Frameworks" \
    -o "$GUESTBIN" "$ROOT/tools/tests/F23-probe.m" \
    -framework CoreData -framework Foundation || { echo "F23-probe: FAIL guest compile" >&2; exit 1; }

_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "F23-probe: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
printf 'F23 %s F23-probe\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
mkdir -p "$SYSROOT/$(dirname "$BINDIR")" "$SYSROOT/$(dirname "$SHAREGOLD")"
cp -f "$GUESTBIN" "$SYSROOT/$BINDIR"
cp -f "$GOLD" "$SYSROOT/$SHAREGOLD"
chmod +x "$SYSROOT/$BINDIR"
rm -rf "$COORD/buildlock"
trap - EXIT INT TERM
shasum -a 256 "$SYSROOT/$BINDIR" "$SYSROOT/$SHAREGOLD"
echo "F23-probe: PASS"
