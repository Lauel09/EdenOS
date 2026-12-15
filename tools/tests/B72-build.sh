#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B72}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B72}
MIG=$OUT/mig
DNSINFO=$ROOT/BSD/usr.sbin/configd/dnsinfo
GOLDEN=$ROOT/tools/tests/B72-probe.golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/build.log

mkdir -p "$OUT/shim/SystemConfiguration" "$MIG"
: > "$OUT/shim/SystemConfiguration/SCPrivate.h"
[ -d "$SDK" ] || { echo "B72-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B72-build: SKIP toolchain missing" >&2; exit 2; }
: > "$LOG"

grep -v "UseSpecialReplyPort" "$ROOT/Frameworks/SystemConfiguration/config.defs" > "$MIG/config.defs"
mig -I"$ROOT/Frameworks/SystemConfiguration" \
    -user "$MIG/configUser.c" \
    -header "$MIG/config.h" \
    -server "$MIG/configServer.c" \
    -sheader "$MIG/configServer.h" \
    "$MIG/config.defs" >>"$LOG" 2>&1 || {
    echo "B72-build: FAIL mig config.defs (log $LOG)" >&2; exit 1; }

clang -Wall -Wextra -Wno-format -Wno-unused-parameter -O1 \
    -I "$DNSINFO" -I "$ROOT/Frameworks/SystemConfiguration" -I "$OUT/shim" \
    "$ROOT/tools/tests/B72-probe.c" -o "$OUT/B72-probe-host" \
    -framework CoreFoundation >>"$LOG" 2>&1 || {
    echo "B72-build: FAIL host probe build (log $LOG)" >&2; exit 1; }
timeout 120 "$OUT/B72-probe-host" hostcheck > "$OUT/host1.txt" 2>&1 || {
    echo "B72-build: FAIL host probe run (see $OUT/host1.txt)" >&2; exit 1; }
timeout 120 "$OUT/B72-probe-host" hostcheck > "$OUT/host2.txt" 2>&1 || exit 1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
    echo "B72-build: FAIL host output not deterministic" >&2
    cat "$OUT/host.diff" >&2
    exit 1
fi
if [ "${B72_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
    cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
    echo "B72-build: FAIL host output differs from committed golden" >&2
    cat "$OUT/golden.diff" >&2
    exit 1
fi

clang -Wall -Wextra -Wno-format -Wno-unused-parameter -O1 \
    -I "$DNSINFO" -I "$ROOT/Frameworks/SystemConfiguration" -I "$OUT/shim" -I "$MIG" \
    "$ROOT/SysApps/scutil/scutil.c" "$MIG/configUser.c" -o "$OUT/scutil-host" \
    -framework CoreFoundation >>"$LOG" 2>&1 || {
    echo "B72-build: FAIL host scutil build (log $LOG)" >&2; exit 1; }
for p in ComputerName LocalHostName; do
    "$OUT/scutil-host" --get "$p" > "$OUT/get-$p.ours" 2>&1 || true
    scutil --get "$p" > "$OUT/get-$p.host" 2>&1 || true
    if ! diff -u "$OUT/get-$p.host" "$OUT/get-$p.ours" > "$OUT/get-$p.diff"; then
        echo "B72-build: FAIL --get $p differs from host scutil" >&2
        cat "$OUT/get-$p.diff" >&2
        exit 1
    fi
done

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK"
$CC $TCFLAGS -I "$ROOT/Frameworks/SystemConfiguration" -I "$MIG" \
    -o "$OUT/configd" "$ROOT/SysApps/configd/configd.c" "$MIG/configServer.c" \
    -L"$SDK/usr/lib" -framework CoreFoundation -lSystem >>"$LOG" 2>&1 || {
    echo "B72-build: FAIL configd cross build (log $LOG)" >&2; exit 1; }
file "$OUT/configd" | grep -q arm64 || {
    echo "B72-build: FAIL configd not arm64" >&2; exit 1; }

$CC $TCFLAGS -I "$DNSINFO" -I "$ROOT/Frameworks" -I "$ROOT/Frameworks/SystemConfiguration" -I "$MIG" \
    -o "$OUT/scutil" "$ROOT/SysApps/scutil/scutil.c" "$MIG/configUser.c" \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lsystem_configuration \
    -framework CoreFoundation -lSystem >>"$LOG" 2>&1 || {
    echo "B72-build: FAIL scutil cross build (log $LOG)" >&2; exit 1; }
file "$OUT/scutil" | grep -q arm64 || {
    echo "B72-build: FAIL scutil not arm64" >&2; exit 1; }

$CC $TCFLAGS -I "$DNSINFO" -I "$ROOT/Frameworks" -I "$ROOT/Frameworks/SystemConfiguration" \
    -o "$OUT/B72-probe" "$ROOT/tools/tests/B72-probe.c" \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lsystem_configuration \
    -framework CoreFoundation -lSystem >>"$LOG" 2>&1 || {
    echo "B72-build: FAIL B72-probe cross build (log $LOG)" >&2; exit 1; }
file "$OUT/B72-probe" | grep -q arm64 || {
    echo "B72-build: FAIL B72-probe not arm64" >&2; exit 1; }

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "B72-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B72 %s B72-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/libexec" "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" \
    "$SYSROOT/usr/local/share/B72" "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$OUT/configd" "$SYSROOT/usr/libexec/configd"
chmod 755 "$SYSROOT/usr/libexec/configd"
cp -f "$ROOT/SysApps/configd/com.apple.SystemConfiguration.configd.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.SystemConfiguration.configd.plist"
cp -f "$OUT/scutil" "$SYSROOT/usr/sbin/scutil"
chmod 755 "$SYSROOT/usr/sbin/scutil"
cp -f "$OUT/B72-probe" "$SYSROOT/usr/local/bin/B72-probe"
chmod 755 "$SYSROOT/usr/local/bin/B72-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B72/B72-probe.host.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B72-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/libexec/configd \
    System/Library/LaunchDaemons/com.apple.SystemConfiguration.configd.plist \
    usr/sbin/scutil usr/local/bin/B72-probe \
    usr/local/share/B72/B72-probe.host.txt; do
    printf 'B72-build: staged %s sha=%s\n' "$f" \
        "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
