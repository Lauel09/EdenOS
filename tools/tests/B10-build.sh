#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/B10
SRC=$ROOT/BSD/usr.sbin/mDNSResponder
LOG=$OUT/build.log
CC=$TC/usr/bin/clang

mkdir -p "$OUT/obj"
[ -d "$SDK" ] || { echo "B10-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B10-build: SKIP toolchain missing" >&2; exit 2; }

LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "B10-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'B10 %s B10-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

MDNS_CFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK -D__RAVYNOS__ -DHAVE_IPV6=1 -DMDNS_UDS_SERVERPATH=\"/var/run/mDNSResponder\" -DPID_FILE=\"/var/run/mDNSResponder.pid\" -I$SRC/mDNSCore -I$SRC/mDNSShared -I$SRC/mDNSPosix"

lock_acquire
: > "$LOG"
rm -f "$OUT"/obj/*.o "$OUT/mDNSResponder" "$OUT/B10-probe" "$OUT/B10-probe-host"

for f in mDNSCore/mDNS.c mDNSCore/DNSCommon.c mDNSCore/uDNS.c \
         mDNSCore/CryptoAlg.c mDNSCore/DNSDigest.c \
         mDNSPosix/mDNSPosix.c mDNSPosix/mDNSUNP.c mDNSPosix/PosixDaemon.c \
         mDNSPosix/posix_utilities.c \
         mDNSShared/uds_daemon.c mDNSShared/dnssd_ipc.c mDNSShared/mDNSDebug.c \
         mDNSShared/ClientRequests.c \
         mDNSShared/PlatformCommon.c mDNSShared/GenLinkedList.c; do
    $CC $MDNS_CFLAGS -c -o "$OUT/obj/$(basename "$f" .c).o" "$SRC/$f" >>"$LOG" 2>&1 || {
        echo "B10-build: FAIL compile $f (log $LOG)" >&2
        exit 1
    }
done

$CC $MDNS_CFLAGS -Wl,-no_uuid -o "$OUT/mDNSResponder" "$OUT"/obj/*.o \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B10-build: FAIL mDNSResponder link (log $LOG)" >&2
    exit 1
}
file "$OUT/mDNSResponder" | grep -q arm64 || { echo "B10-build: FAIL mDNSResponder not arm64" >&2; exit 1; }

$CC -w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot="$SDK" \
    -Wl,-no_uuid -I"$SRC/mDNSShared" -o "$OUT/B10-probe" "$ROOT/tools/tests/B10-probe.c" \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B10-build: FAIL B10-probe cross build (log $LOG)" >&2
    exit 1
}
file "$OUT/B10-probe" | grep -q arm64 || { echo "B10-build: FAIL B10-probe not arm64" >&2; exit 1; }

clang -w -O2 -o "$OUT/B10-probe-host" "$ROOT/tools/tests/B10-probe.c" >>"$LOG" 2>&1 || {
    echo "B10-build: FAIL B10-probe host build (log $LOG)" >&2
    exit 1
}
"$OUT/B10-probe-host" hostcheck > "$ROOT/tools/tests/B10-probe.host.txt" 2>&1 || {
    echo "B10-build: FAIL host reference (see tools/tests/B10-probe.host.txt)" >&2
    exit 1
}

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" \
    "$SYSROOT/System/Library/LaunchDaemons" "$SDK/usr/include"
cp -f "$OUT/mDNSResponder" "$SYSROOT/usr/sbin/mDNSResponder"
chmod 755 "$SYSROOT/usr/sbin/mDNSResponder"
cp -f "$ROOT/SysApps/mDNSResponder/com.apple.mDNSResponder.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.mDNSResponder.plist"
cp -f "$SRC/mDNSShared/dns_sd.h" "$SDK/usr/include/dns_sd.h"
cp -f "$OUT/B10-probe" "$SYSROOT/usr/local/bin/B10-probe"
chmod 755 "$SYSROOT/usr/local/bin/B10-probe"

for _p in usr/sbin/mDNSResponder \
          System/Library/LaunchDaemons/com.apple.mDNSResponder.plist \
          usr/local/bin/B10-probe; do
    printf 'B10-build: staged %s sha=%s\n' "$_p" \
        "$(shasum -a 256 "$SYSROOT/$_p" | cut -c1-16)"
done
echo "B10-build: PASS"
