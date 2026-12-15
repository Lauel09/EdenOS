#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# B63 build: stage the real CLT story (Command Line Tools tree, /usr/bin
# developer-tool proxies, make, install) and the gate's bootstrap assets into
# the lane sysroot.  Everything the probe uses at run time lives in the image;
# only the Homebrew bootstrap itself (installer, git, curl, bash) is staged
# test scaffolding, exactly as the earlier Homebrew lanes did.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
case "$ROOT" in
*/wt/*) PARENT=$(dirname "$(dirname "$ROOT")") ;;
*) PARENT=$(dirname "$ROOT") ;;
esac
if [ -d "$PARENT/build/Developer" ]; then
    BUILD=$(CDPATH= cd -- "$PARENT/build" && pwd -P)
else
    BUILD=$(CDPATH= cd -- "$PARENT/../build" && pwd -P)
fi
COORD=$PARENT/../coord
[ -d "$COORD" ] || COORD=$PARENT/coord
if [ -n "${B63_OUT:-}" ]; then OUT=$B63_OUT
elif [ -d "$ROOT/out" ]; then OUT=$ROOT/out/B63
elif [ -d "$PARENT/out" ]; then OUT=$PARENT/out/B63
else OUT=$PARENT/EdenOS/out/B63; fi
LANE=$(basename "$ROOT")
SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-$LANE}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Toolchains/Default.xctoolchain
HOST_SDK=${HOST_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
B34SYS=${B34_SYSROOT:-$BUILD/sysroot-B34}
mkdir -p "$OUT"
cd "$ROOT"

[ -d "$SDK" ] || { echo "B63-build: FAIL no SDK $SDK" >&2; exit 1; }
[ -d "$TC" ] || { echo "B63-build: FAIL no toolchain $TC" >&2; exit 1; }
[ -d "$B34SYS/usr/local/share/B34" ] || { echo "B63-build: FAIL no B34 assets in $B34SYS" >&2; exit 1; }
mkdir -p "$SYSROOT"

echo "B63-build: B63-runas"
clang -arch arm64 -mmacosx-version-min=11.0 -O2 \
    -o "$OUT/B63-runas" "$ROOT/tools/tests/B51-runas.c" \
    || { echo "B63-build: FAIL B63-runas compile" >&2; exit 1; }

echo "B63-build: B63-confstr"
clang -arch arm64 -isysroot "$SDK" -mmacosx-version-min=11.0 -O2 \
    -o "$OUT/B63-confstr" "$ROOT/tools/tests/B63-confstr.c" \
    || { echo "B63-build: FAIL B63-confstr compile" >&2; exit 1; }

echo "B63-build: install(1)"
clang -arch arm64 -isysroot "$SDK" -mmacosx-version-min=10.15 -O2 -Wall -Wextra \
    -o "$OUT/install" "$ROOT/BSD/usr.bin/install/install.c" \
    || { echo "B63-build: FAIL install compile" >&2; exit 1; }

echo "B63-build: gmake"
GNOBJ=$OUT/gmake-obj
if [ ! -x "$GNOBJ/make" ]; then
    mkdir -p "$GNOBJ"
    (
        cd "$GNOBJ" || exit 1
        if [ ! -f Makefile ]; then
            CC="clang -arch arm64 -mmacosx-version-min=11.0" \
                "$ROOT/Developer/Default.xctoolchain/gmake/configure" --disable-nls
        fi
        /usr/bin/make -C lib -j4
        /usr/bin/make -j4 make
    ) > "$OUT/gmake.log" 2>&1 || { echo "B63-build: FAIL gmake (see $OUT/gmake.log)" >&2; exit 1; }
fi
cp -f "$GNOBJ/make" "$OUT/gmake"

echo "B63-build: CLT payload into $SYSROOT"
"$ROOT/tools/clt/clt-install.sh" "$SYSROOT" --toolchain "$TC" --sdk "$SDK" \
    --host-sdk "$HOST_SDK" --gmake "$OUT/gmake" --install "$OUT/install" \
    > "$OUT/clt-install.log" 2>&1 || { cat "$OUT/clt-install.log" >&2; echo "B63-build: FAIL clt-install" >&2; exit 1; }
tail -2 "$OUT/clt-install.log"

echo "B63-build: Homebrew bootstrap assets (test scaffolding)"
LOCK=$COORD/buildlock
lock() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "B63-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 3
    done
    printf 'B63 %s B63-build\n' "$$" > "$LOCK/owner"
}
unlock() { rm -rf "$LOCK"; }
lock
trap unlock EXIT
mkdir -p "$SYSROOT/usr/local/share/B63" "$SYSROOT/usr/local/bin" \
    "$SYSROOT/usr/local/lib" "$SYSROOT/usr/lib" "$SYSROOT/usr/bin" \
    "$SYSROOT/usr/sbin" "$SYSROOT/private/etc/ssl"
copy() {
    _src=$1
    _dst=$2
    if [ ! -e "$_src" ]; then
        [ -e "$_dst" ] && { echo "B63-build: keep existing $_dst"; return 0; }
        echo "B63-build: FAIL missing $_src" >&2
        exit 1
    fi
    mkdir -p "$(dirname "$_dst")"
    cp -f "$_src" "$_dst"
}
copy "$OUT/B63-runas" "$SYSROOT/usr/local/bin/B63-runas"
copy "$OUT/B63-confstr" "$SYSROOT/usr/local/bin/B63-confstr"
copy "$ROOT/tools/tests/B63-probe.sh" "$SYSROOT/usr/local/bin/B63-probe.sh"
copy "$ROOT/tools/tests/B63-host.golden.txt" "$SYSROOT/usr/local/share/B63/B63-host.golden.txt"
copy "$B34SYS/usr/local/share/B34/install.sh" "$SYSROOT/usr/local/share/B63/install.sh"
copy "$B34SYS/usr/local/share/B34/git-stage.tar" "$SYSROOT/usr/local/share/B63/git-stage.tar"
copy "$B34SYS/usr/local/bin/bash" "$SYSROOT/usr/local/bin/bash"
copy "$B34SYS/usr/local/bin/B1-netprobe" "$SYSROOT/usr/local/bin/B1-netprobe"
copy "$B34SYS/usr/local/lib/libcurl.4.dylib" "$SYSROOT/usr/local/lib/libcurl.4.dylib"
copy "$B34SYS/usr/local/lib/libpcre2-8.0.dylib" "$SYSROOT/usr/local/lib/libpcre2-8.0.dylib"
copy "$B34SYS/usr/local/lib/libintl.8.dylib" "$SYSROOT/usr/local/lib/libintl.8.dylib"
copy "$B34SYS/usr/lib/libexpat.1.dylib" "$SYSROOT/usr/lib/libexpat.1.dylib"
copy "$B34SYS/usr/lib/libffi.dylib" "$SYSROOT/usr/lib/libffi.dylib"
copy "$B34SYS/usr/bin/curl" "$SYSROOT/usr/bin/curl"
copy "$B34SYS/usr/sbin/chown" "$SYSROOT/usr/sbin/chown"
copy "$B34SYS/usr/bin/chgrp" "$SYSROOT/usr/bin/chgrp"
copy "$B34SYS/private/etc/ssl/cert.pem" "$SYSROOT/private/etc/ssl/cert.pem"
chmod 755 "$SYSROOT/usr/local/bin/B63-runas" "$SYSROOT/usr/local/bin/B63-confstr" "$SYSROOT/usr/local/bin/B63-probe.sh" \
    "$SYSROOT/usr/local/bin/bash" "$SYSROOT/usr/local/bin/B1-netprobe" \
    "$SYSROOT/usr/bin/curl" "$SYSROOT/usr/sbin/chown" "$SYSROOT/usr/bin/chgrp"
unlock
trap - EXIT

shasum -a 256 "$SYSROOT/usr/local/bin/B63-runas" "$SYSROOT/usr/local/bin/B63-confstr" "$SYSROOT/usr/local/bin/B63-probe.sh" \
    "$SYSROOT/usr/local/share/B63/B63-host.golden.txt" \
    "$SYSROOT/usr/local/share/B63/install.sh" "$SYSROOT/usr/local/share/B63/git-stage.tar" \
    "$SYSROOT/usr/local/bin/bash" "$SYSROOT/usr/local/bin/B1-netprobe" \
    "$SYSROOT/usr/local/lib/libcurl.4.dylib" "$SYSROOT/usr/local/lib/libpcre2-8.0.dylib" \
    "$SYSROOT/usr/local/lib/libintl.8.dylib" "$SYSROOT/usr/lib/libexpat.1.dylib" \
    "$SYSROOT/usr/lib/libffi.dylib" "$SYSROOT/usr/bin/curl" "$SYSROOT/usr/sbin/chown" \
    "$SYSROOT/usr/bin/chgrp" "$SYSROOT/private/etc/ssl/cert.pem"
echo "B63-build: PASS"
