#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# B46: build the differential DNS/mDNS probe, the in-tree libresolv, and
# optionally mDNSResponder for arm64; produce the host golden; stage into
# $SYSROOT (default <rt>/build/sysroot-B46).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
RT=$(git -C "$ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null | xargs dirname | xargs dirname)
[ -n "$RT" ] && [ -d "$RT/coord" ] || RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
[ -d "$RT/build/Developer" ] || { echo "B46-build: FAIL no $RT/build/Developer (RT=$RT)"; exit 1; }
REALBASE=$RT/build
SYSROOT=${SYSROOT:-$REALBASE/sysroot-B46}
SDK=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$REALBASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
LOCK=$RT/coord/buildlock
OUT=$RT/out/B46
SRC=$ROOT/BSD/usr.sbin/mDNSResponder
RESOLV=$ROOT/Libraries/Libsystem/libresolv
GOLDEN=$ROOT/tools/tests/B46-probe.host.txt
UPDATE=${B46_UPDATE_GOLDEN:-0}
DAEMON=${B46_DAEMON:-0}
CC=$TC/usr/bin/clang
mkdir -p "$OUT/obj" "$OUT/resolv-obj"
INC="-I$ROOT/tools/tests -I$ROOT/BSD/usr.sbin/configd/dnsinfo -I$RESOLV -I$SRC/mDNSShared"

clang -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=11.0 \
    $INC "$ROOT/tools/tests/B46-probe.c" -o "$OUT/B46-probe-host" -lresolv
timeout 120 "$OUT/B46-probe-host" > "$OUT/host1.txt" 2> "$OUT/host1.err" || {
    echo "B46-build: FAIL probe rc=$? on host"; cat "$OUT/host1.err"; exit 1; }
timeout 120 "$OUT/B46-probe-host" > "$OUT/host2.txt" 2> "$OUT/host2.err" || exit 1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
    echo "B46-build: FAIL host output not deterministic"; cat "$OUT/host.diff"; exit 1
fi
if [ "$UPDATE" = 1 ] || [ ! -f "$GOLDEN" ]; then
    cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
    echo "B46-build: FAIL host output differs from committed golden"
    cat "$OUT/golden.diff"; exit 1
fi

$CC --target=aarch64-apple-darwin --sysroot="$SDK" \
    -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacos-version-min=10.15 \
    $INC -I"$SDK/usr/include" -I"$SDK/usr/include/arpa" \
    "$ROOT/tools/tests/B46-probe.c" -o "$OUT/B46-probe" \
    -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lresolv -lsystem_configuration -lSystem \
    > "$OUT/guest-build.log" 2>&1 || {
        echo "B46-build: FAIL guest probe compile"; tail -30 "$OUT/guest-build.log"; exit 1; }
file "$OUT/B46-probe" | grep -q arm64 || { echo "B46-build: FAIL probe not arm64" >&2; exit 1; }

RESOLV_FLAGS="--target=aarch64-apple-darwin --sysroot=$SDK -mmacos-version-min=10.15 -O2 -g -D__APPLE__ -D__RAVYNOS__ -fno-common -Wno-int-conversion -Wno-implicit-int -Wno-implicit-function-declaration -Wno-deprecated-declarations -I$RESOLV -I$ROOT/Libraries/Libsystem/libsystem_c/fbsdcompat -I$ROOT/Libraries/Libsystem/libsystem_info/lookup.subproj -I$SRC/mDNSShared -I$ROOT/BSD/usr.sbin/configd/dnsinfo -I$SDK/usr/include -I$SDK/usr/include/arpa"
RESOLV_SRCS="base64 dns dns_async dns_util dst_api dst_hmac_link dst_support ns_date ns_name ns_netint ns_parse ns_print ns_samedomain ns_sign ns_ttl ns_verify res_comp res_data res_debug res_findzonecut res_init res_mkquery res_mkupdate res_query res_send res_sendsigned res_update"
cd "$OUT/resolv-obj"
rm -f ./*.o libresolv.a libresolv.9.dylib
i=0
for s in $RESOLV_SRCS; do
    $CC $RESOLV_FLAGS -c -o "$s.o" "$RESOLV/$s.c" >> "$OUT/resolv-build.log" 2>&1 &
    i=$((i + 1))
    if [ $((i % 4)) -eq 0 ]; then wait; fi
done
wait
nobj=$(ls ./*.o 2>/dev/null | wc -l | tr -d ' ')
nsrc=$(printf '%s\n' $RESOLV_SRCS | wc -l | tr -d ' ')
[ "$nobj" = "$nsrc" ] || { echo "B46-build: FAIL libresolv objects $nobj/$nsrc (log $OUT/resolv-build.log)"; exit 1; }
ar cq libresolv.a ./*.o
$CC --target=aarch64-apple-darwin --sysroot="$SDK" -mmacos-version-min=10.15 \
    -shared -dylib -o libresolv.9.dylib \
    -Wl,-install_name,/usr/lib/libresolv.9.dylib \
    -Wl,-current_version,9.0.0 -Wl,-compatibility_version,1.0.0 \
    -Wl,-force_load,libresolv.a -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" \
    -lSystem -lsystem_configuration >> "$OUT/resolv-build.log" 2>&1 || {
        echo "B46-build: FAIL libresolv link (log $OUT/resolv-build.log)"; exit 1; }
codesign -s - libresolv.9.dylib
file libresolv.9.dylib | grep -q arm64 || { echo "B46-build: FAIL libresolv not arm64" >&2; exit 1; }
cd "$OUT"
DYLD_LIBRARY_PATH="$OUT/resolv-obj" "$OUT/B46-probe-host" > "$OUT/host-resolv.txt" 2>&1
grep -v '^B46-INFO ' "$GOLDEN" > "$OUT/host-resolv.golden"
grep -v '^B46-INFO ' "$OUT/host-resolv.txt" > "$OUT/host-resolv.parity"
if ! diff -u "$OUT/host-resolv.golden" "$OUT/host-resolv.parity" > "$OUT/host-resolv.diff"; then
    echo "B46-build: FAIL in-tree libresolv differs from the host"
    head -40 "$OUT/host-resolv.diff"; exit 1
fi

if [ "$DAEMON" = 1 ]; then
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
            echo "B46-build: FAIL compile $f (log $OUT/daemon-build.log)" >&2
            exit 1
        }
    done
    $CC $MDNS_CFLAGS -Wl,-no_uuid -o "$OUT/mDNSResponder" "$OUT"/obj/*.o \
        -L"$SDK/usr/lib" -lSystem >> "$OUT/daemon-build.log" 2>&1 || {
            echo "B46-build: FAIL mDNSResponder link (log $OUT/daemon-build.log)"; exit 1; }
    file "$OUT/mDNSResponder" | grep -q arm64 || { echo "B46-build: FAIL mDNSResponder not arm64" >&2; exit 1; }
fi

deadline=$(( $(date +%s) + 900 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "B46-build: FAIL buildlock busy >900s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT INT TERM
printf 'B46 %s B46-build\n' "$$" > "$LOCK/owner"

if [ ! -d "$SYSROOT" ]; then
    cp -cR "$REALBASE/sysroot-arm64-good" "$SYSROOT"
fi
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B46" "$SYSROOT/usr/sbin" "$SYSROOT/usr/lib"
cp -f "$OUT/B46-probe" "$SYSROOT/usr/local/bin/B46-probe"
cp -f "$ROOT/tools/tests/B46-gate.sh" "$SYSROOT/usr/local/bin/B46-gate"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B46/B46-probe.host.txt"
cp -f "$OUT/resolv-obj/libresolv.9.dylib" "$SYSROOT/usr/lib/libresolv.9.dylib"
chmod +x "$SYSROOT/usr/local/bin/B46-probe" "$SYSROOT/usr/local/bin/B46-gate"
if [ "$DAEMON" = 1 ]; then
    cp -f "$OUT/mDNSResponder" "$SYSROOT/usr/sbin/mDNSResponder"
    chmod +x "$SYSROOT/usr/sbin/mDNSResponder"
fi
rm -rf "$LOCK"
trap - EXIT INT TERM

echo "B46-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/local/bin/B46-probe usr/local/bin/B46-gate \
    usr/local/share/B46/B46-probe.host.txt usr/lib/libresolv.9.dylib; do
    echo "  $f $(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
if [ "$DAEMON" = 1 ]; then
    echo "  usr/sbin/mDNSResponder $(shasum -a 256 "$SYSROOT/usr/sbin/mDNSResponder" | cut -d' ' -f1)"
fi
