#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B69: build the DHCP client (ravyn-ipconfigd) and the B69 differential
# name-resolution probe for arm64, stage them into $SYSROOT (default
# <eden>/build/sysroot-B69), and produce tools/tests/B69-probe.host.txt.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B69}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=$ROOT/out/B69
MDNS=$ROOT/BSD/usr.sbin/mDNSResponder
DNSINFO=$ROOT/BSD/usr.sbin/configd/dnsinfo
GOLDEN=$ROOT/tools/tests/B69-probe.golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B69-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B69-build: SKIP toolchain missing" >&2; exit 2; }
: > "$LOG"

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK"

clang -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=11.0 \
    -I "$DNSINFO" -I "$MDNS/mDNSShared" \
    "$ROOT/tools/tests/B69-probe.c" -o "$OUT/B69-probe-host" -lresolv >>"$LOG" 2>&1 || {
    echo "B69-build: FAIL host probe build (log $LOG)" >&2; exit 1; }
timeout 120 "$OUT/B69-probe-host" hostcheck > "$OUT/host1.txt" 2>&1 || {
    echo "B69-build: FAIL host probe run (see $OUT/host1.txt)" >&2; exit 1; }
timeout 120 "$OUT/B69-probe-host" hostcheck > "$OUT/host2.txt" 2>&1 || exit 1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
    echo "B69-build: FAIL host output not deterministic" >&2
    cat "$OUT/host.diff" >&2
    exit 1
fi
if [ "${B69_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
    cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
    echo "B69-build: FAIL host output differs from committed golden" >&2
    cat "$OUT/golden.diff" >&2
    exit 1
fi

$CC $TCFLAGS -o "$OUT/ravyn-ipconfigd" \
    "$ROOT/SysApps/ipconfigd/ravyn-ipconfigd.c" \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B69-build: FAIL ravyn-ipconfigd cross build (log $LOG)" >&2; exit 1; }
file "$OUT/ravyn-ipconfigd" | grep -q arm64 || {
    echo "B69-build: FAIL ravyn-ipconfigd not arm64" >&2; exit 1; }

$CC $TCFLAGS -I "$MDNS/mDNSShared" -I "$DNSINFO" \
    -I "$SDK/usr/include/arpa" \
    -o "$OUT/B69-probe" "$ROOT/tools/tests/B69-probe.c" \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lresolv -lsystem_configuration \
    -lSystem >>"$LOG" 2>&1 || {
    echo "B69-build: FAIL B69-probe cross build (log $LOG)" >&2; exit 1; }
file "$OUT/B69-probe" | grep -q arm64 || {
    echo "B69-build: FAIL B69-probe not arm64" >&2; exit 1; }

MDNS_CFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK -D__RAVYNOS__ -DHAVE_IPV6=1 -DMDNS_UDS_SERVERPATH=\"/var/run/mDNSResponder\" -DPID_FILE=\"/var/run/mDNSResponder.pid\" -I$MDNS/mDNSCore -I$MDNS/mDNSShared -I$MDNS/mDNSPosix"
mkdir -p "$OUT/mdns-obj"
rm -f "$OUT"/mdns-obj/*.o "$OUT/mDNSResponder"
for f in mDNSCore/mDNS.c mDNSCore/DNSCommon.c mDNSCore/uDNS.c \
         mDNSCore/CryptoAlg.c mDNSCore/DNSDigest.c \
         mDNSPosix/mDNSPosix.c mDNSPosix/mDNSUNP.c mDNSPosix/PosixDaemon.c \
         mDNSPosix/posix_utilities.c \
         mDNSShared/uds_daemon.c mDNSShared/dnssd_ipc.c mDNSShared/mDNSDebug.c \
         mDNSShared/ClientRequests.c \
         mDNSShared/PlatformCommon.c mDNSShared/GenLinkedList.c; do
    $CC $MDNS_CFLAGS -c -o "$OUT/mdns-obj/$(basename "$f" .c).o" "$MDNS/$f" >>"$LOG" 2>&1 || {
        echo "B69-build: FAIL compile $f (log $LOG)" >&2; exit 1; }
done
$CC $MDNS_CFLAGS -Wl,-no_uuid -o "$OUT/mDNSResponder" "$OUT"/mdns-obj/*.o \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B69-build: FAIL mDNSResponder link (log $LOG)" >&2; exit 1; }
file "$OUT/mDNSResponder" | grep -q arm64 || {
    echo "B69-build: FAIL mDNSResponder not arm64" >&2; exit 1; }

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "B69-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B69 %s B69-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/libexec" "$SYSROOT/usr/local/bin" \
    "$SYSROOT/usr/local/share/B69" "$SYSROOT/System/Library/LaunchDaemons" \
    "$SYSROOT/usr/sbin"
cp -f "$OUT/ravyn-ipconfigd" "$SYSROOT/usr/libexec/ravyn-ipconfigd"
chmod 755 "$SYSROOT/usr/libexec/ravyn-ipconfigd"
cp -f "$OUT/mDNSResponder" "$SYSROOT/usr/sbin/mDNSResponder"
chmod 755 "$SYSROOT/usr/sbin/mDNSResponder"
cp -f "$ROOT/SysApps/ipconfigd/org.ravyn.ipconfigd.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/org.ravyn.ipconfigd.plist"
cp -f "$OUT/B69-probe" "$SYSROOT/usr/local/bin/B69-probe"
chmod 755 "$SYSROOT/usr/local/bin/B69-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B69/B69-probe.host.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B69-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/libexec/ravyn-ipconfigd \
    System/Library/LaunchDaemons/org.ravyn.ipconfigd.plist \
    usr/local/bin/B69-probe usr/local/share/B69/B69-probe.host.txt \
    usr/sbin/mDNSResponder; do
    printf 'B69-build: staged %s sha=%s\n' "$f" \
        "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
