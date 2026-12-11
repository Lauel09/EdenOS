#!/bin/sh
# D9D11-arm64-gate (lane A11): DarwinBoot D9a/D9b/D10/D11 on arm64.
#
# x86_64 reference (Docs/archive/DarwinBoot-log.md): D9a cftest parses a
# plist via CoreFoundation+ICU; D9b Apple launchctl loads org.ravyn.d9b;
# D10 rngtest proves real entropy and syslogd/notifyd run from their
# LaunchDaemon plists in a multi-user boot; D11 xpctest client/server
# round-trip over Mach through launchd. This gate proves the same
# markers on arm64 in one interactive multi-user boot (driver mode
# `d9d11` in A64-interactive.py via A64-gate-boot.sh): the arm64 boot is
# not single-user, so launchd's bootstrap has already loaded
# com.apple.syslogd/com.apple.notifyd from their plists before login:.
#
# Preconditions (host): tools/tests/A11-build-d9d11.sh has staged the
# arm64 products into ../build/sysroot-arm64, and lane A3's ICU /
# CoreFoundation / launchctl are present (wA3-build-arm64.sh).
# GATE_ARCH=x86_64 is not run here: the x86_64 proofs are the xnu-boot.sh
# invocations in Docs/DarwinBoot.md / tools/tests/gates.sh (d12 gate).
#
# Usage: tools/tests/D9D11-arm64-gate.sh [OUTDIR]
# Exit: 0 = all checks PASS, 1 = a check FAIL, 2 = prerequisites missing.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
OUT=${1:-$ROOT/out/A11/d9d11-gate-$(date +%Y%m%d%H%M%S)}
cd "$ROOT" || exit 1
mkdir -p "$OUT"

case "${GATE_ARCH:-arm64}" in
    arm64) ;;
    *) echo "D9D11-gate: SKIP GATE_ARCH=${GATE_ARCH} (x86_64 reference: tools/xnu-boot.sh flags in Docs/DarwinBoot.md; arm64-only per AGENTS.md arch policy)" >&2; exit 2 ;;
esac

# --- staged-artifact precheck (exit 2 = run the build helper first) -------
FAIL=0
for p in usr/local/bin/cftest usr/local/bin/rngtest usr/local/bin/xpctest \
         usr/sbin/syslogd usr/sbin/notifyd usr/lib/libbsm.0.dylib \
         usr/lib/libicucore.A.dylib usr/lib/system/liblaunch.dylib \
         sbin/launchd \
         System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation \
         usr/local/share/A11/LaunchDaemons/com.apple.syslogd.plist \
         usr/local/share/A11/LaunchDaemons/com.apple.notifyd.plist \
         bin/launchctl; do
    if [ ! -e "$SYSROOT/$p" ]; then
        echo "D9D11-gate: SKIP missing $SYSROOT/$p (run tools/tests/A11-build-d9d11.sh)" >&2
        exit 2
    fi
done
for p in usr/local/bin/cftest usr/local/bin/rngtest usr/local/bin/xpctest \
         usr/sbin/syslogd usr/sbin/notifyd bin/launchctl \
         usr/lib/system/liblaunch.dylib sbin/launchd; do
    _a=$(lipo -archs "$SYSROOT/$p" 2>/dev/null)
    if [ "$_a" = arm64 ]; then
        echo "arch $p PASS arm64"
    else
        echo "arch $p FAIL archs='$_a' want arm64"; FAIL=1
    fi
done
[ "$FAIL" = 0 ] || { echo "D9D11-gate: FAIL (staged arch)" >&2; exit 1; }

# --- one HVF boot through the shared arm64 gate boot ------------------------
echo "D9D11-gate: booting (GATE_MODE=d9d11) -> $OUT"
GATE_MODE=d9d11 GATE_OUT="$OUT" GATE_SMP=${GATE_SMP:-1} \
    GATE_TIMEOUT_S=${GATE_TIMEOUT_S:-1200} \
    GATE_DRIVER_TIMEOUT_S=${GATE_DRIVER_TIMEOUT_S:-900} \
    sh tools/tests/A64-gate-boot.sh > "$OUT/gate-boot-wrapper.log" 2>&1
_boot_rc=$?
SERIAL="$OUT/serial.log"; DRIVER="$OUT/driver.log"

# --- per-check verdicts (driver A11-CHECK lines + serial markers) ----------
check() { # id driver-regex serial-regex-or-empty
    _id=$1; _d=$2; _s=$3
    if grep -aqE "$_d" "$DRIVER" 2>/dev/null && { [ -z "$_s" ] || grep -aqE "$_s" "$SERIAL" 2>/dev/null; }; then
        echo "D9D11 $_id PASS"
    else
        echo "D9D11 $_id FAIL (driver:/$_d/ serial:/$_s/)"; FAIL=1
    fi
}
check login '^A11-CHECK login PASS' ''
check cftest-d9a '^A11-CHECK cftest-d9a PASS' 'CF-PLIST-OK ravynos-d9a 42'
check rngtest-d10 '^A11-CHECK rngtest-d10 PASS' '^RNG-OK'
check launchctl-load-d9b '^A11-CHECK launchctl-load-d9b PASS' 'D9B-PLIST-OK'
check daemons-from-plists-d10 '^A11-CHECK daemons-from-plists-d10 PASS' 'com\.apple\.notifyd'
check daemons-stayup-d10 '^A11-CHECK daemons-stayup-d10 PASS' '/usr/sbin/syslogd'
check xpctest-d11 '^A11-CHECK xpctest-d11 PASS' '^XPCTEST-OK'
for s in 'xpctest: round-1 sum=42' 'xpctest: round-2 sum=82' 'xpctest: round-3 sum=122'; do
    if grep -aqF "$s" "$SERIAL"; then echo "D9D11 xpc-$s PASS"; else echo "D9D11 xpc-$s FAIL"; FAIL=1; fi
done
if grep -aqE 'panic\(|Debugger called:|Kernel trap|Fatal trap' "$SERIAL" 2>/dev/null; then
    echo "D9D11 no-panic FAIL (panic signature in serial)"; FAIL=1
else
    echo "D9D11 no-panic PASS"
fi

if [ "$FAIL" = 0 ] && [ "$_boot_rc" = 0 ]; then
    echo "D9D11-arm64-gate: PASS (artifacts $OUT)"
    exit 0
fi
echo "D9D11-arm64-gate: FAIL boot_rc=$_boot_rc (artifacts $OUT; see gate-boot-wrapper.log, driver.log, serial.log)" >&2
exit 1
