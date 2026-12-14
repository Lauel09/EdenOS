#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# B32 build: stage the Homebrew breadth probe assets into the lane sysroot.
# Heavy guest tooling (bash, git stage, libcurl, ...) is reused from the B11
# sysroot instead of rebuilt; only the B32-owned pieces are built here.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
case "$ROOT" in
*/wt/*) PARENT=$(dirname "$(dirname "$ROOT")") ;;
*) PARENT=$(dirname "$ROOT") ;;
esac
BUILD=$(CDPATH= cd -- "$PARENT/build" && pwd -P)
COORD=$PARENT/coord
OUT=$ROOT/out/B32
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE=$(basename "$ROOT")
SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-$LANE}
B11SYS=${B11_SYSROOT:-$BUILD/sysroot-B11}
mkdir -p "$OUT"
cd "$ROOT"

[ -d "$SDK" ] || { echo "B32-build: FAIL no SDK $SDK" >&2; exit 1; }
[ -d "$SYSROOT" ] || { echo "B32-build: FAIL no sysroot $SYSROOT" >&2; exit 1; }
[ -d "$B11SYS" ] || { echo "B32-build: FAIL no B11 sysroot $B11SYS (run B11-build.sh first)" >&2; exit 1; }

LOCK=$COORD/buildlock
lock() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "B32-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 3
    done
    printf 'B32 %s B32-build\n' "$$" > "$LOCK/owner"
}
unlock() { rm -rf "$LOCK"; }

echo "B32-build: host golden"
sh "$ROOT/tools/tests/B32-probe.sh" host | grep -vE '^B32-DONE$' > "$OUT/B32-probe.host.txt"
if [ -f "$ROOT/tools/tests/B32-probe.host.txt" ] && ! cmp -s "$OUT/B32-probe.host.txt" "$ROOT/tools/tests/B32-probe.host.txt"; then
    echo "B32-build: NOTE host golden changed:" >&2
    diff -u "$ROOT/tools/tests/B32-probe.host.txt" "$OUT/B32-probe.host.txt" >&2 || true
fi
cp "$OUT/B32-probe.host.txt" "$ROOT/tools/tests/B32-probe.host.txt"

echo "B32-build: B32-runas"
clang --sysroot="$SDK" -arch arm64 -mmacosx-version-min=11.0 -O2 \
    -o "$OUT/B32-runas" "$ROOT/tools/tests/B32-runas.c" \
    || { echo "B32-build: FAIL B32-runas compile" >&2; exit 1; }

echo "B32-build: stage into $SYSROOT"
lock
trap unlock EXIT
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B32" "$SYSROOT/usr/local/lib" \
    "$SYSROOT/usr/bin" "$SYSROOT/usr/sbin" "$SYSROOT/usr/lib" "$SYSROOT/private/etc/ssl"
copy() {
    _src=$1
    _dst=$2
    [ -e "$_src" ] || { echo "B32-build: FAIL missing $_src" >&2; exit 1; }
    mkdir -p "$(dirname "$_dst")"
    cp -f "$_src" "$_dst"
}
copy "$OUT/B32-runas" "$SYSROOT/usr/local/bin/B32-runas"
copy "$ROOT/tools/tests/B32-probe.sh" "$SYSROOT/usr/local/bin/B32-probe.sh"
copy "$ROOT/tools/tests/B32-probe.host.txt" "$SYSROOT/usr/local/share/B32/B32-probe.host.txt"
copy "$B11SYS/usr/local/share/B11/install.sh" "$SYSROOT/usr/local/share/B32/install.sh"
copy "$B11SYS/usr/local/share/B11/git-stage.tar" "$SYSROOT/usr/local/share/B32/git-stage.tar"
copy "$B11SYS/usr/local/bin/bash" "$SYSROOT/usr/local/bin/bash"
copy "$B11SYS/usr/local/bin/B1-netprobe" "$SYSROOT/usr/local/bin/B1-netprobe"
copy "$B11SYS/usr/local/lib/libcurl.4.dylib" "$SYSROOT/usr/local/lib/libcurl.4.dylib"
copy "$B11SYS/usr/local/lib/libpcre2-8.0.dylib" "$SYSROOT/usr/local/lib/libpcre2-8.0.dylib"
copy "$B11SYS/usr/local/lib/libintl.8.dylib" "$SYSROOT/usr/local/lib/libintl.8.dylib"
copy "$B11SYS/usr/lib/libexpat.1.dylib" "$SYSROOT/usr/lib/libexpat.1.dylib"
copy "$B11SYS/usr/lib/libffi.dylib" "$SYSROOT/usr/lib/libffi.dylib"
copy "$B11SYS/usr/bin/curl" "$SYSROOT/usr/bin/curl"
copy "$B11SYS/usr/sbin/chown" "$SYSROOT/usr/sbin/chown"
copy "$B11SYS/usr/bin/chgrp" "$SYSROOT/usr/bin/chgrp"
copy "$ROOT/tools/tests/B32-git-shim.sh" "$SYSROOT/usr/bin/git"
copy "$B11SYS/private/etc/ssl/cert.pem" "$SYSROOT/private/etc/ssl/cert.pem"
chmod 755 "$SYSROOT/usr/local/bin/B32-runas" "$SYSROOT/usr/local/bin/B32-probe.sh" \
    "$SYSROOT/usr/local/bin/bash" "$SYSROOT/usr/local/bin/B1-netprobe" \
    "$SYSROOT/usr/bin/git" "$SYSROOT/usr/bin/curl" "$SYSROOT/usr/sbin/chown" "$SYSROOT/usr/bin/chgrp"
unlock
trap - EXIT

shasum -a 256 "$SYSROOT/usr/local/bin/B32-runas" "$SYSROOT/usr/local/bin/B32-probe.sh" \
    "$SYSROOT/usr/local/share/B32/B32-probe.host.txt" "$SYSROOT/usr/local/share/B32/install.sh" \
    "$SYSROOT/usr/local/share/B32/git-stage.tar" "$SYSROOT/usr/local/bin/bash" \
    "$SYSROOT/usr/local/bin/B1-netprobe" "$SYSROOT/usr/local/lib/libcurl.4.dylib" \
    "$SYSROOT/usr/local/lib/libpcre2-8.0.dylib" "$SYSROOT/usr/local/lib/libintl.8.dylib" \
    "$SYSROOT/usr/lib/libexpat.1.dylib" "$SYSROOT/usr/lib/libffi.dylib" \
    "$SYSROOT/usr/bin/curl" "$SYSROOT/usr/sbin/chown" "$SYSROOT/usr/bin/chgrp" \
    "$SYSROOT/usr/bin/git" "$SYSROOT/private/etc/ssl/cert.pem"
echo "B32-build: PASS"
