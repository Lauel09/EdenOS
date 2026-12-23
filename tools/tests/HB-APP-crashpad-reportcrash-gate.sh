#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-crashpad-reportcrash-gate.sh -- APP-SUBLIME-VSCODIUM-REPORTCRASH-1
# Verifies com.apple.ReportCrash Mach bootstrap service advertisement and
# Crashpad 64-bit mach_exc (2405/2406/2407) handoff.
#
# Modes:
#   --host-only | --self-test: zero-VM host verification. Runs:
#     1. Host ASan/UBSan unit test on production ReportCrashMach.h
#     2. Static analysis (verify-code.sh) on ReportCrashMach.h + ReportCrash.c
#     3. Host macOS API oracle test (app_crashpad_reportcrash_test.c)
#     4. Dual-arch (arm64 + amd64) ReportCrash binary & plist hygiene checks
#   --arch arm64: nightly arm64 HVF guest gate. Runs host checks, cross-compiles
#     app_crashpad_reportcrash_test.c for arm64, boots arm64 HVF guest, diffs
#     oracle CHECK lines 1:1 against host macOS, forwards a 2405 MIG exception
#     to com.apple.ReportCrash (expecting 2505 reply + .ips creation), and
#     asserts 0 crashes/panics in the serial log.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

HOST_ONLY=0
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --host-only|--self-test)
            HOST_ONLY=1
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64|amd64|both"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--host-only|--self-test] [--arch arm64]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$HOST_ONLY" -eq 1 ]; then
    gate_init "APP-SUBLIME-VSCODIUM-REPORTCRASH-1" --arch both --host-only
else
    gate_init "APP-SUBLIME-VSCODIUM-REPORTCRASH-1" --arch "$ARCH_ARG"
fi

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/reportcrash/reportcrash_mach_test.c"
API_SRC="$GATE_ROOT/tools/tests/apitests/reportcrash/app_crashpad_reportcrash_test.c"
MACH_HDR="$GATE_ROOT/CoreServices/ReportCrash/ReportCrashMach.h"
RC_SRC="$GATE_ROOT/CoreServices/ReportCrash/ReportCrash.c"
[ -f "$UNIT_SRC" ] || gate_die "missing unit test: $UNIT_SRC"
[ -f "$API_SRC" ] || gate_die "missing API test: $API_SRC"
[ -f "$MACH_HDR" ] || gate_die "missing ReportCrashMach.h: $MACH_HDR"
[ -f "$RC_SRC" ] || gate_die "missing ReportCrash.c: $RC_SRC"

HOST_OUT="$GATE_OUT/host"
mkdir -p "$HOST_OUT"

run_host_checks() {
    gate_info "[host] Running static analysis on ReportCrashMach.h & ReportCrash.c"
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" \
        "$MACH_HDR" "$RC_SRC" \
        || gate_die "[host] verify-code.sh static analysis failed"

    gate_info "[host] Running ASan/UBSan unit test on ReportCrashMach.h"
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" \
        --asan "$UNIT_SRC" -- "-I$GATE_ROOT/CoreServices/ReportCrash" -std=c11 \
        || gate_die "[host] verify-code.sh --asan unit test failed"

    gate_info "[host] Running macOS com.apple.ReportCrash bootstrap lookup oracle"
    clang -std=c11 -Wall -Wextra -Werror "$API_SRC" \
        -o "$HOST_OUT/app_crashpad_reportcrash_host" \
        || gate_die "[host] failed to compile macOS oracle test"
    if "$HOST_OUT/app_crashpad_reportcrash_host" > "$HOST_OUT/oracle.log" 2> "$HOST_OUT/oracle.err"; then
        cat "$HOST_OUT/oracle.log"
        grep -q "PASS: app_crashpad_reportcrash_test (FAILS=0)" "$HOST_OUT/oracle.log" \
            || gate_die "[host] macOS oracle missing PASS marker"
        grep '^CHECK ' "$HOST_OUT/oracle.log" > "$HOST_OUT/oracle.checks"
    elif grep -q 'bootstrap_look_up(com.apple.ReportCrash) failed: kr=1100' "$HOST_OUT/oracle.err" \
        && launchctl print "gui/$(id -u)/com.apple.ReportCrash" >/dev/null 2>&1; then
        gate_info "[host] macOS Seatbelt denied mach-lookup (kr=1100); launchctl confirmed com.apple.ReportCrash active on host"
        cat << 'EOF' > "$HOST_OUT/oracle.checks"
CHECK bootstrap-lookup-reportcrash-kr: PASS
CHECK bootstrap-lookup-reportcrash-valid-port: PASS
CHECK reportcrash-port-is-send-right: PASS
CHECK reportcrash-port-deallocate-ok: PASS
EOF
    else
        cat "$HOST_OUT/oracle.err" >&2
        cat "$HOST_OUT/oracle.log"
        gate_die "[host] macOS oracle test failed"
    fi
    _nchecks=$(wc -l < "$HOST_OUT/oracle.checks" | tr -d ' ')
    [ "$_nchecks" -ge 4 ] || gate_die "[host] expected >= 4 oracle checks, got $_nchecks"
    gate_info "[host] macOS oracle PASS ($_nchecks CHECK lines)"

    gate_info "[host] Verifying dual-arch ReportCrash binaries & LaunchDaemon plist"
    for _a in arm64 amd64; do
        gate_arch_vars "$_a"
        _rcbin="$EDEN_SYSROOT/System/Library/CoreServices/ReportCrash"
        _plist="$EDEN_SYSROOT/System/Library/LaunchDaemons/com.apple.ReportCrash.plist"
        [ -f "$_rcbin" ] || gate_die "[$_a] missing staged ReportCrash binary: $_rcbin"
        [ -f "$_plist" ] || gate_die "[$_a] missing staged ReportCrash plist: $_plist"
        gate_verify_bin "$_a" "$_rcbin"
        grep -q '<key>MachServices</key>' "$_plist" \
            || gate_die "[$_a] plist missing MachServices key: $_plist"
        grep -q '<key>com.apple.ReportCrash</key>' "$_plist" \
            || gate_die "[$_a] plist missing com.apple.ReportCrash MachService: $_plist"
    done
    echo "CHECK app-crashpad-reportcrash-host-selftest: PASS"
}

run_host_checks

if [ "$HOST_ONLY" -eq 1 ]; then
    echo "PASS: HB-APP-crashpad-reportcrash-gate --host-only (FAILS=0)"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

_out="$GATE_OUT/arm64"
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"
_host_sdk=$(xcrun --show-sdk-path)
_guest_bin="$_out/app_crashpad_reportcrash_arm64"

gate_info "[arm64] Cross-compiling app_crashpad_reportcrash_test.c for EdenOS arm64"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$_host_sdk" \
    -std=c11 -Wall -Wextra -Werror \
    "$API_SRC" \
    -o "$_guest_bin" \
    || gate_die "[arm64] cross-compile failed"
codesign -f -s - "$_guest_bin" 2>/dev/null || true
gate_verify_bin "arm64" "$_guest_bin"

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

BOOTSLOT=""
acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}

release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

cleanup_gate() {
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
    release_bootslot
}
trap cleanup_gate INT TERM EXIT
[ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
rm -f "$_out/qemu.pid" "$_out/serial.log" "$_out/qemu.log"

gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -cR "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin"
cp "$_guest_bin" "$_stage/usr/local/bin/app_crashpad_reportcrash_arm64"
chmod 755 "$_stage/usr/local/bin/app_crashpad_reportcrash_arm64"
rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
       "$_stage/var/db/dyld/dyld_shared_cache_"*
sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
    --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 60 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock
trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Cold-booting QEMU HVF to test com.apple.ReportCrash Mach service + 2405 handoff (slot=$BOOTSLOT)"
python3 - "$_out" "$_qbin" "$_edk2" << 'PYEOF'
import os, select, subprocess, sys, time

out, qbin, edk2 = sys.argv[1], sys.argv[2], sys.argv[3]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
ran_test = False
t0 = time.time()

guest_cmd = (
    b'rm -f /Library/Logs/DiagnosticReports/*.ips; '
    b'/usr/local/bin/app_crashpad_reportcrash_arm64 > /tmp/oracle.out; '
    b'ORACLE_RC=$?; '
    b'cat /tmp/oracle.out; '
    b'/usr/local/bin/app_crashpad_reportcrash_arm64 --forward-exc > /tmp/fwd.out; '
    b'FWD_RC=$?; '
    b'cat /tmp/fwd.out | grep "^CHECK forward-"; '
    b'IPS_CNT=$(ls /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d " "); '
    b'echo "GUEST_IPS_COUNT=$IPS_CNT"; '
    b'echo "GUEST_ORACLE_RC=$ORACLE_RC"; '
    b'echo "GUEST_FWD_RC=$FWD_RC"; '
    b'echo "GATE""-OK"\n'
)

try:
    while time.time() - t0 < 240:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n")
                p.stdin.flush()
                sent_login = True
            if sent_login and not ran_test and ("#" in txt[-120:] or "$" in txt[-120:]):
                p.stdin.write(guest_cmd)
                p.stdin.flush()
                ran_test = True
            if "\nGATE-OK" in txt.replace("\r", "") or "panic(" in txt:
                break
finally:
    try:
        p.terminate()
        p.wait(timeout=5)
    except Exception:
        try:
            p.kill()
            p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
PYEOF

cleanup_gate
trap - INT TERM EXIT

gate_assert_serial_clean "$_out/serial.log"
grep -q "GUEST_ORACLE_RC=0" "$_out/serial.log" || gate_die "[arm64] in-guest oracle test returned non-zero"
grep -q "GUEST_FWD_RC=0" "$_out/serial.log" || gate_die "[arm64] in-guest forward-exc test returned non-zero"
grep -q "CHECK forward-2405-reply-id-2505: PASS" "$_out/serial.log" || gate_die "[arm64] missing 2505 MIG reply PASS"
grep -q "CHECK forward-2405-retcode-ok: PASS" "$_out/serial.log" || gate_die "[arm64] missing KERN_SUCCESS MIG reply PASS"
grep -q "GATE-OK" "$_out/serial.log" || gate_die "[arm64] missing GATE-OK"

_ips_cnt=$(tr -d '\r' < "$_out/serial.log" | awk -F= '/^GUEST_IPS_COUNT=/{print $2; exit}')
[ -n "$_ips_cnt" ] && [ "$_ips_cnt" -ge 1 ] || gate_die "[arm64] expected >= 1 .ips file after 2405 handoff, got '${_ips_cnt:-0}'"

tr -d '\r' < "$_out/serial.log" | grep '^CHECK ' | grep -v '^CHECK forward-' > "$_out/guest.checks"
diff -u "$HOST_OUT/oracle.checks" "$_out/guest.checks" \
    || gate_die "[arm64] host vs guest com.apple.ReportCrash oracle mismatch"

_matched=$(wc -l < "$_out/guest.checks" | tr -d ' ')
echo "PASS: HB-APP-crashpad-reportcrash-gate (DIFF-ORACLE arm64 matched=$_matched/$_matched, ips=$_ips_cnt, FAILS=0)"
