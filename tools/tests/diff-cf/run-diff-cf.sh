#!/bin/bash
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd)
MODE=${1:-}
PROBES=$(cd "$HERE/probes" && ls *.m | sed 's/\.m$//')
loadvars() {
    export TARGET_ARCH=arm64
    export SYSROOT_DIR="$ROOT/../build/sysroot-arm64"
    export RAVYN_SDKROOT="$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    export SUBDIR=""
    for v in ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH RAVYN_SDKROOT SYSROOT_DIR TOOLS MACOS_VERSION_MIN SRCTOP OBJTOP; do
        val=$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)
        [ -n "$val" ] && export "$v=$val"
    done
    unset SUBDIR
    export TARGET_ARCH=arm64
    export SYSROOT_DIR="$ROOT/../build/sysroot-arm64"
    export RAVYN_SDKROOT="$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
}
case "$MODE" in
host)
    mkdir -p "$HERE/expected" "$ROOT/out/F2/hostbins"
    fail=0
    for p in $PROBES; do
        if ! clang -arch arm64 -mmacos-version-min=11.0 -framework Foundation -framework CoreFoundation -o "$ROOT/out/F2/hostbins/$p" "$HERE/probes/$p.m" 2> "$ROOT/out/F2/$p.hostbuild.err"; then
            echo "HOSTBUILD-FAIL $p"; fail=1; continue
        fi
        if "$ROOT/out/F2/hostbins/$p" > "$HERE/expected/$p.txt" 2> "$ROOT/out/F2/$p.host.err"; then
            echo "HOSTOK $p"
        else
            echo "HOSTRUN-FAIL $p"; fail=1
        fi
    done
    exit $fail
    ;;
build-guest)
    loadvars
    mkdir -p "$SYSROOT_DIR/usr/local/bin"
    rm -f "$SYSROOT_DIR"/usr/local/bin/diffcf-*
    fail=0
    for p in $PROBES; do
        if ! "$TOOLS/clang" -arch arm64 -mmacos-version-min="$MACOS_VERSION_MIN" --sysroot="$RAVYN_SDKROOT" -F"$RAVYN_SDKROOT/System/Library/Frameworks" -o "$SYSROOT_DIR/usr/local/bin/$p" "$HERE/probes/$p.m" -framework Foundation -framework CoreFoundation -lSystem 2> "$ROOT/out/F2/$p.guestbuild.err"; then
            echo "GUESTBUILD-FAIL $p"; head -20 "$ROOT/out/F2/$p.guestbuild.err"; fail=1; continue
        fi
        echo "GUESTBUILT $p"
    done
    exit $fail
    ;;
check)
    GDIR=${2:?usage: run-diff-cf.sh check <guestoutdir>}
    pass=0; fail=0
    for p in $PROBES; do
        if [ ! -f "$GDIR/$p.txt" ]; then echo "FAIL $p (missing guest output)"; fail=$((fail+1)); continue; fi
        if diff -q "$HERE/expected/$p.txt" "$GDIR/$p.txt" >/dev/null 2>&1; then
            echo "PASS $p"; pass=$((pass+1))
        else
            echo "FAIL $p"; fail=$((fail+1))
            diff "$HERE/expected/$p.txt" "$GDIR/$p.txt" | head -20
        fi
    done
    echo "RESULT pass=$pass fail=$fail"
    [ "$fail" -eq 0 ]
    ;;
*)
    echo "usage: $0 host|build-guest|check <dir>" >&2; exit 2 ;;
esac
