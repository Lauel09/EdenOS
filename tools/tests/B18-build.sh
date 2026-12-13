#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# Build the B18 parity assets and stage the guest side into the lane sysroot.
#
#   B18-build.sh host     arm64 test binaries + host tool copies under out/B18
#   B18-build.sh guest    arm64 Eden codesign + everything staged into sysroot-B18
#
# The host golden is produced after "host" by running tools/tests/B18-parity.sh
# host > tools/tests/B18-parity.host.txt; "guest" ships it to the guest.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
EDEN_TOP=$ROOT/..
[ -d "$EDEN_TOP/build" ] || EDEN_TOP=$ROOT/../..
BUILD=$(CDPATH= cd -- "$EDEN_TOP/build" && pwd -P)
COORD=$(CDPATH= cd -- "$EDEN_TOP/coord" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/B18
SYSROOT_DIR=${SYSROOT_DIR:-$BUILD/sysroot-B18}
CLT=/Library/Developer/CommandLineTools/usr
MODE=${1:-all}
mkdir -p "$OUT/bin" "$OUT/lib" "$OUT/prefix/bin" "$OUT/prefix/lib" "$OUT/tmp"

host() {
    clang -arch arm64 -o "$OUT/prefix/lib/libhello.dylib" "$ROOT/tools/tests/B18-libhello.c" \
        -dynamiclib -install_name @rpath/libhello.dylib
    clang -arch arm64 -o "$OUT/prefix/bin/hello" "$ROOT/tools/tests/B18-hello.c" \
        -L"$OUT/prefix/lib" -lhello -Wl,-rpath,@loader_path/../lib
    /usr/bin/codesign -f -s - "$OUT/prefix/bin/hello" 2>/dev/null
    /usr/bin/codesign -f -s - "$OUT/prefix/lib/libhello.dylib" 2>/dev/null
    cp "$OUT/prefix/bin/hello" "$OUT/prefix/bin/hello-unsigned"
    /usr/bin/codesign --remove-signature "$OUT/prefix/bin/hello-unsigned"
    cat "$CLT/bin/otool-classic" > "$OUT/bin/otool"
    cat "$CLT/bin/install_name_tool" > "$OUT/bin/install_name_tool"
    cat "$CLT/lib/libcodedirectory.dylib" > "$OUT/lib/libcodedirectory.dylib"
    chmod 755 "$OUT/bin/otool" "$OUT/bin/install_name_tool" "$OUT/lib/libcodedirectory.dylib"
    "$CLT/bin/install_name_tool" -change @rpath/libcodedirectory.dylib \
        @loader_path/../lib/libcodedirectory.dylib "$OUT/bin/install_name_tool" 2>/dev/null || true
    clang -O2 -Wall -Wextra -o "$OUT/bin/codesign-host" "$ROOT/BSD/usr.bin/codesign/codesign.c"
    echo "B18-build: host assets under $OUT"
}

guest() {
    mkdir -p "$OUT/bin"
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O2 -Wall \
        -o "$OUT/bin/codesign" "$ROOT/BSD/usr.bin/codesign/codesign.c"
    LOCK=$COORD/buildlock
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "B18-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 3
    done
    printf 'B18 %s B18-build\n' "$$" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT INT TERM
    D=$SYSROOT_DIR/usr/local/share/B18
    mkdir -p "$D/bin" "$D/lib" "$D/prefix/bin" "$D/prefix/lib" "$SYSROOT_DIR/usr/local/bin"
    cp -f "$OUT/bin/otool" "$D/bin/otool"
    cp -f "$OUT/bin/install_name_tool" "$D/bin/install_name_tool"
    cp -f "$OUT/bin/codesign" "$D/bin/codesign"
    cp -f "$OUT/lib/libcodedirectory.dylib" "$D/lib/libcodedirectory.dylib"
    cp -f "$OUT/prefix/bin/hello" "$D/prefix/bin/hello"
    cp -f "$OUT/prefix/bin/hello-unsigned" "$D/prefix/bin/hello-unsigned"
    cp -f "$OUT/prefix/lib/libhello.dylib" "$D/prefix/lib/libhello.dylib"
    cp -f "$ROOT/tools/tests/B18-parity.sh" "$SYSROOT_DIR/usr/local/bin/B18-parity.sh"
    chmod +x "$SYSROOT_DIR/usr/local/bin/B18-parity.sh"
    if [ -f "$ROOT/tools/tests/B18-parity.host.txt" ]; then
        cp -f "$ROOT/tools/tests/B18-parity.host.txt" "$D/parity.host.txt"
    fi
    chmod +x "$D/bin/otool" "$D/bin/install_name_tool" "$D/bin/codesign"
    trap - EXIT INT TERM
    rm -rf "$LOCK"
    echo "B18-build: staged into $SYSROOT_DIR"
    files="$D/bin/otool $D/bin/install_name_tool $D/bin/codesign $D/lib/libcodedirectory.dylib"
    files="$files $D/prefix/bin/hello $D/prefix/bin/hello-unsigned $D/prefix/lib/libhello.dylib"
    files="$files $SYSROOT_DIR/usr/local/bin/B18-parity.sh"
    [ -f "$D/parity.host.txt" ] && files="$files $D/parity.host.txt"
    shasum -a 256 $files
}

case "$MODE" in
host) host ;;
guest) guest ;;
all) host; guest ;;
*) echo "usage: B18-build.sh [host|guest|all]" >&2; exit 2 ;;
esac
