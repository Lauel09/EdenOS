#!/bin/sh
# Y9-build.sh -- build the M5 "real Mac programs" test binaries on the HOST
# with Apple's SDK and toolchain (never with the ravyn SDK), for x86_64.
#
#   clang -arch x86_64 -isysroot $SDK -mmacos-version-min=10.15
#
# The resulting binaries in tools/tests/Y9-bin/ are copied into the guest
# UNCHANGED by Y9-stage.sh.  Host reference runs are recorded in the same
# directory as *.host.out so a gate can diff host vs guest output.
#
# This script is a source/tooling file owned by worker Y9.  It never touches
# build products inside the git tree: Y9-bin/ is a scratch output directory
# and its contents are deliberately NOT committed.
set -u

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BIN="$HERE/Y9-bin"
SDK=${Y9_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
CFLAGS="-arch x86_64 -isysroot $SDK -mmacos-version-min=10.15 -O2 -w"
HASH='Y9_MARK=ok'

mkdir -p "$BIN"
[ -d "$SDK" ] || { echo "Y9-build: no Apple SDK at $SDK" >&2; exit 1; }

echo "Y9-build: SDK=$SDK arch=x86_64 (Apple toolchain, not ravyn SDK)"
echo "Y9-build: clang=$(clang --version | head -1)"

built=0
# ---- 1. plain C CLI -------------------------------------------------------
if [ -f "$HERE/Y9-host-c.c" ]; then
    clang $CFLAGS -o "$BIN/y9hostc" "$HERE/Y9-host-c.c" || {
        echo "Y9-build: FAIL building y9hostc" >&2; exit 1; }
    env $HASH "$BIN/y9hostc" > "$BIN/y9hostc.host.out" 2>&1 || true
    echo "Y9-build: built y9hostc ($(file -b "$BIN/y9hostc"))"
    built=$((built+1))
fi

# ---- 2. CoreFoundation / Foundation CLI ----------------------------------
if [ -f "$HERE/Y9-host-cf.m" ]; then
    clang $CFLAGS -fobjc-arc -o "$BIN/y9hostcf" "$HERE/Y9-host-cf.m" \
        -framework Foundation -framework CoreFoundation -lobjc || {
        echo "Y9-build: FAIL building y9hostcf" >&2; exit 1; }
    env $HASH "$BIN/y9hostcf" > "$BIN/y9hostcf.host.out" 2>&1 || true
    echo "Y9-build: built y9hostcf ($(file -b "$BIN/y9hostcf"))"
    built=$((built+1))
fi

if [ -f "$HERE/Y9-host-cf-runtime.m" ]; then
    clang $CFLAGS -fobjc-arc -o "$BIN/y9hostcfr" "$HERE/Y9-host-cf-runtime.m" \
        -framework Foundation -framework CoreFoundation -lobjc || {
        echo "Y9-build: FAIL building y9hostcfr" >&2; exit 1; }
    env $HASH "$BIN/y9hostcfr" > "$BIN/y9hostcfr.host.out" 2>&1 || true
    echo "Y9-build: built y9hostcfr ($(file -b "$BIN/y9hostcfr"))"
    built=$((built+1))
fi

# ---- 3. minimal Cocoa app -------------------------------------------------
if [ -f "$HERE/Y9-host-appkit.m" ]; then
    clang $CFLAGS -fobjc-arc -o "$BIN/Y9HostApp" "$HERE/Y9-host-appkit.m" \
        -framework AppKit -framework Foundation -lobjc || {
        echo "Y9-build: FAIL building Y9HostApp" >&2; exit 1; }
    echo "Y9-build: built Y9HostApp ($(file -b "$BIN/Y9HostApp"))"
    # Package it as a real .app (Info.plist), as Apple would ship it.
    mkdir -p "$BIN/Y9HostApp.app/Contents/MacOS"
    cp -f "$BIN/Y9HostApp" "$BIN/Y9HostApp.app/Contents/MacOS/Y9HostApp"
    cp -f "$ROOT/Applications/Y9-HostApp.app/Contents/Info.plist" \
        "$BIN/Y9HostApp.app/Contents/Info.plist"
    built=$((built+1))
fi

# ---- 4. third-party program built from source (lua) ----------------------
# Y9-build-lua.sh extracts the vendored official tarball into Y9-lua-5.4.6/
# itself; guarding on a stale "Y9-lua-src/Makefile" silently skipped lua in
# sprint 5, so y9lua was never staged and the scoreboard mis-scored items 1/2.
if [ -f "$HERE/Y9-lua-5.4.6.tar.gz" ]; then
    sh "$HERE/Y9-build-lua.sh" || { echo "Y9-build: FAIL building lua" >&2; exit 1; }
    built=$((built+1))
fi

echo "Y9-build: $built binary/binary-set(s) built into $BIN"
[ "$built" -gt 0 ] || { echo "Y9-build: no sources found" >&2; exit 1; }
echo "Y9-build: PASS"
