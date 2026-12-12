#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/B9
LOG=$OUT/build.log
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "B9-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B9-build: SKIP toolchain missing" >&2; exit 2; }

LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "B9-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'B9 %s B9-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

lock_acquire
: > "$LOG"

"$TC/usr/bin/clang" -w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot="$SDK" \
    -Wl,-no_uuid -o "$OUT/ravyn-ipconfigd" "$ROOT/SysApps/ipconfigd/ravyn-ipconfigd.c" \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B9-build: FAIL ravyn-ipconfigd cross build (log $LOG)" >&2
    exit 1
}
file "$OUT/ravyn-ipconfigd" | grep -q arm64 || { echo "B9-build: FAIL ravyn-ipconfigd not arm64" >&2; exit 1; }

"$TC/usr/bin/clang" -w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot="$SDK" \
    -Wl,-no_uuid -o "$OUT/B9-probe" "$ROOT/tools/tests/B9-probe.c" \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B9-build: FAIL B9-probe cross build (log $LOG)" >&2
    exit 1
}
file "$OUT/B9-probe" | grep -q arm64 || { echo "B9-build: FAIL B9-probe not arm64" >&2; exit 1; }

clang -w -O2 -o "$OUT/B9-probe-host" "$ROOT/tools/tests/B9-probe.c" >>"$LOG" 2>&1 || {
    echo "B9-build: FAIL B9-probe host build (log $LOG)" >&2
    exit 1
}
"$OUT/B9-probe-host" hostcheck > "$ROOT/tools/tests/B9-probe.host.txt" 2>&1 || {
    echo "B9-build: FAIL host reference (see tools/tests/B9-probe.host.txt)" >&2
    exit 1
}

mkdir -p "$SYSROOT/usr/libexec" "$SYSROOT/usr/local/bin" "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$OUT/ravyn-ipconfigd" "$SYSROOT/usr/libexec/ravyn-ipconfigd"
chmod 755 "$SYSROOT/usr/libexec/ravyn-ipconfigd"
cp -f "$ROOT/SysApps/ipconfigd/org.ravyn.ipconfigd.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/org.ravyn.ipconfigd.plist"
cp -f "$OUT/B9-probe" "$SYSROOT/usr/local/bin/B9-probe"
chmod 755 "$SYSROOT/usr/local/bin/B9-probe"

for _p in usr/libexec/ravyn-ipconfigd usr/local/bin/B9-probe \
          System/Library/LaunchDaemons/org.ravyn.ipconfigd.plist; do
    printf 'B9-build: staged %s sha=%s\n' "$_p" \
        "$(shasum -a 256 "$SYSROOT/$_p" | cut -c1-16)"
done
echo "B9-build: PASS"
