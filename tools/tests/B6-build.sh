#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/B6
cd "$ROOT" || exit 1
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "B6-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B6-build: SKIP toolchain clang missing" >&2; exit 2; }

xcrun clang -O1 -Wno-deprecated-declarations -I"$ROOT/tools/tests" \
    -o "$OUT/B6-trust-probe.host" "$ROOT/tools/tests/B6-trust-probe.c" \
    -framework Security -framework CoreFoundation \
    || { echo "B6-build: FAIL host probe compile" >&2; exit 1; }
"$OUT/B6-trust-probe.host" > "$OUT/B6-trust-probe.host.txt"
if [ -f "$ROOT/tools/tests/B6-trust-probe.host.txt" ]; then
    diff -u "$ROOT/tools/tests/B6-trust-probe.host.txt" "$OUT/B6-trust-probe.host.txt" \
        || echo "B6-build: WARN host reference changed (out/B6/B6-trust-probe.host.txt)" >&2
else
    cp "$OUT/B6-trust-probe.host.txt" "$ROOT/tools/tests/B6-trust-probe.host.txt"
fi

_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "B6-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'B6 %s B6-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

mkdir -p "$SYSROOT/usr/local/bin"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -Wno-deprecated-declarations \
    --sysroot="$SDK" -F"$SDK/System/Library/Frameworks" -I"$ROOT/tools/tests" \
    -o "$SYSROOT/usr/local/bin/B6-trust-probe" "$ROOT/tools/tests/B6-trust-probe.c" \
    -framework Security -framework CoreFoundation \
    -Wl,-rpath,/System/Library/Frameworks/Security.framework/Versions/A \
    --ld-path="$TC/usr/bin/ld64" || { echo "B6-build: FAIL probe link" >&2; exit 1; }
chmod +x "$SYSROOT/usr/local/bin/B6-trust-probe"
shasum -a 256 "$SYSROOT/usr/local/bin/B6-trust-probe"
echo "B6-build: PASS"
