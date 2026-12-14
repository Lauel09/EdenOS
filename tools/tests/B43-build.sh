#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# B43: build mDNSResponder (mDNSPosix) and the B43 differential probe for
# arm64, stage into $SYSROOT (default <rt>/build/sysroot-B43), and produce the
# host golden tools/tests/B43-probe.host.txt.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
RT=$(git -C "$ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null | xargs dirname | xargs dirname)
[ -n "$RT" ] && [ -d "$RT/coord" ] || RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
[ -d "$RT/build/Developer" ] || { echo "B43-build: FAIL no $RT/build/Developer (RT=$RT)"; exit 1; }
REALBASE=$RT/build
SYSROOT=${SYSROOT:-$REALBASE/sysroot-B43}
SDK=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
LOCK=$RT/coord/buildlock
OUT=$ROOT/out/B43
SRC=$ROOT/BSD/usr.sbin/mDNSResponder
GOLDEN=$ROOT/tools/tests/B43-probe.host.txt
UPDATE=${B43_UPDATE_GOLDEN:-0}
CC=$TC/usr/bin/clang
mkdir -p "$OUT/obj"
INC="-I$ROOT/tools/tests -I$ROOT/BSD/usr.sbin/configd/dnsinfo -I$ROOT/Libraries/Libsystem/libresolv"

clang -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=11.0 \
    $INC "$ROOT/tools/tests/B43-probe.c" -o "$OUT/B43-probe-host" -lresolv
timeout 120 "$OUT/B43-probe-host" > "$OUT/host1.txt" 2> "$OUT/host1.err" || {
    echo "B43-build: FAIL probe rc=$? on host"; cat "$OUT/host1.err"; exit 1; }
timeout 120 "$OUT/B43-probe-host" > "$OUT/host2.txt" 2> "$OUT/host2.err" || exit 1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
    echo "B43-build: FAIL host output not deterministic"; cat "$OUT/host.diff"; exit 1
fi
if [ "$UPDATE" = 1 ] || [ ! -f "$GOLDEN" ]; then
    cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
    echo "B43-build: FAIL host output differs from committed golden"
    cat "$OUT/golden.diff"; exit 1
fi

$CC --target=aarch64-apple-darwin --sysroot="$SDK" \
    -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacos-version-min=10.15 \
    $INC -I"$SDK/usr/include" -I"$SDK/usr/include/arpa" \
    "$ROOT/tools/tests/B43-probe.c" -o "$OUT/B43-probe" \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lresolv -lsystem_configuration \
    > "$OUT/guest-build.log" 2>&1 || {
        echo "B43-build: FAIL guest probe compile"; tail -30 "$OUT/guest-build.log"; exit 1; }
file "$OUT/B43-probe" | grep -q arm64 || { echo "B43-build: FAIL probe not arm64" >&2; exit 1; }

MDNS_CFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK -D__RAVYNOS__ -DHAVE_IPV6=1 -DMDNS_UDS_SERVERPATH=\"/var/run/mDNSResponder\" -DPID_FILE=\"/var/run/mDNSResponder.pid\" -I$SRC/mDNSCore -I$SRC/mDNSShared -I$SRC/mDNSPosix"
rm -f "$OUT"/obj/*.o "$OUT/mDNSResponder"
for f in mDNSCore/mDNS.c mDNSCore/DNSCommon.c mDNSCore/uDNS.c \
         mDNSCore/CryptoAlg.c mDNSCore/DNSDigest.c \
         mDNSPosix/mDNSPosix.c mDNSPosix/mDNSUNP.c mDNSPosix/PosixDaemon.c \
         mDNSPosix/posix_utilities.c \
         mDNSShared/uds_daemon.c mDNSShared/dnssd_ipc.c mDNSShared/mDNSDebug.c \
         mDNSShared/ClientRequests.c \
         mDNSShared/PlatformCommon.c mDNSShared/GenLinkedList.c; do
    $CC $MDNS_CFLAGS -c -o "$OUT/obj/$(basename "$f" .c).o" "$SRC/$f" >> "$OUT/daemon-build.log" 2>&1 || {
        echo "B43-build: FAIL compile $f (log $OUT/daemon-build.log)" >&2
        exit 1
    }
done
$CC $MDNS_CFLAGS -Wl,-no_uuid -o "$OUT/mDNSResponder" "$OUT"/obj/*.o \
    -L"$SDK/usr/lib" -lSystem >> "$OUT/daemon-build.log" 2>&1 || {
        echo "B43-build: FAIL mDNSResponder link (log $OUT/daemon-build.log)" >&2
        exit 1
    }
file "$OUT/mDNSResponder" | grep -q arm64 || { echo "B43-build: FAIL mDNSResponder not arm64" >&2; exit 1; }

deadline=$(( $(date +%s) + 900 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "B43-build: FAIL buildlock busy >900s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT INT TERM
printf 'B43 %s B43-build\n' "$$" > "$LOCK/owner"

if [ ! -d "$SYSROOT" ]; then
    cp -cR "$REALBASE/sysroot-arm64-good" "$SYSROOT"
fi
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B43" "$SYSROOT/usr/sbin"
cp -f "$OUT/B43-probe" "$SYSROOT/usr/local/bin/B43-probe"
cp -f "$ROOT/tools/tests/B43-gate.sh" "$SYSROOT/usr/local/bin/B43-gate"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B43/B43-probe.host.txt"
cp -f "$OUT/mDNSResponder" "$SYSROOT/usr/sbin/mDNSResponder"
chmod +x "$SYSROOT/usr/local/bin/B43-probe" "$SYSROOT/usr/local/bin/B43-gate" "$SYSROOT/usr/sbin/mDNSResponder"
rm -rf "$LOCK"
trap - EXIT INT TERM

echo "B43-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/local/bin/B43-probe usr/local/bin/B43-gate \
    usr/local/share/B43/B43-probe.host.txt usr/sbin/mDNSResponder; do
    echo "  $f $(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
