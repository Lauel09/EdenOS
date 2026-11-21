#!/bin/sh
# Z9-probe-build.sh -- build the diagnostic Z9-probe.m on the HOST with Apple's
# SDK for x86_64 and record its host reference output.  Stage into the sysroot
# for a foreground guest boot.  Diagnostic only: it is NOT the unmodified app.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BIN="$HERE/Y9-bin"
SYSROOT="$ROOT/../build/sysroot"
SDK=${Y9_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
CFLAGS="-arch x86_64 -isysroot $SDK -mmacos-version-min=10.15 -O2 -w"

[ -d "$SDK" ] || { echo "Z9-probe-build: no Apple SDK at $SDK" >&2; exit 1; }
mkdir -p "$BIN"
clang $CFLAGS -fobjc-arc -o "$BIN/y9probe" "$HERE/Z9-probe.m" \
    -framework AppKit -framework Foundation -lobjc || {
    echo "Z9-probe-build: FAIL building y9probe" >&2; exit 1; }
"$BIN/y9probe" runtime > "$BIN/y9probe-runtime.host.out" 2>&1 || true
cp -f "$BIN/y9probe" "$SYSROOT/usr/local/bin/y9probe"
chmod 755 "$SYSROOT/usr/local/bin/y9probe"
echo "Z9-probe-build: built y9probe ($(file -b "$BIN/y9probe"))"
echo "--- host runtime metadata ---"
cat "$BIN/y9probe-runtime.host.out"
echo "Z9-probe-build: PASS"
