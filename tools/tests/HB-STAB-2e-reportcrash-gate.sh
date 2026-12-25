#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-STAB-2e-reportcrash-gate.sh -- STAB-2e / APP-SUBLIME-VSCODIUM-REPORTCRASH-1
# Verifies:
#   (a) Static analysis (verify-code.sh / cppcheck) clean on CoreServices/ReportCrash/ReportCrash.c
#   (b) Staged EdenOS com.apple.ReportCrash.plist parses cleanly and contains MachServices
#       matching macOS host daemon/agent service keys (with FREEDOM entries where intentional),
#       compared via tools/tests/diff-oracle.sh (FAILS=0).
#   (c) On --arch arm64 (non-host-only): verify-bin.sh on ReportCrash, cold-boot arm64 HVF VM,
#       verify ReportCrash daemon lifecycle & 2405->2505 exception handoff + .ips generation
#       with 0 panics / 0 SIGSEGV in the serial log.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "STAB-2e-reportcrash" "$@"

RC_SRC="$GATE_ROOT/CoreServices/ReportCrash/ReportCrash.c"
RC_MACH_HDR="$GATE_ROOT/CoreServices/ReportCrash/ReportCrashMach.h"
RC_SRC_PLIST="$GATE_ROOT/CoreServices/ReportCrash/com.apple.ReportCrash.plist"
API_SRC="$GATE_ROOT/tools/tests/apitests/reportcrash/app_crashpad_reportcrash_test.c"

[ -f "$RC_SRC" ] || gate_die "missing ReportCrash.c: $RC_SRC"
[ -f "$RC_MACH_HDR" ] || gate_die "missing ReportCrashMach.h: $RC_MACH_HDR"
[ -f "$RC_SRC_PLIST" ] || gate_die "missing com.apple.ReportCrash.plist: $RC_SRC_PLIST"

HOST_OUT="$GATE_OUT/host"
mkdir -p "$HOST_OUT"

# Resolve macOS host oracle plist (Sequoia+ splits LaunchAgents/com.apple.ReportCrash.plist
# and LaunchDaemons/com.apple.ReportCrash.Root.plist; older macOS had LaunchDaemons/com.apple.ReportCrash.plist).
HOST_PLIST=""
for _cand in \
    "/System/Library/LaunchAgents/com.apple.ReportCrash.plist" \
    "/System/Library/LaunchDaemons/com.apple.ReportCrash.plist"; do
    if [ -r "$_cand" ]; then
        HOST_PLIST="$_cand"
        break
    fi
done
[ -n "$HOST_PLIST" ] || gate_die "macOS host ReportCrash plist not found in /System/Library/Launch{Agents,Daemons}"

gate_info "[host] Capturing macOS host ReportCrash plist oracle ($HOST_PLIST)"
python3 - "$HOST_PLIST" > "$HOST_OUT/host-checks.log" << 'PYEOF'
import json, shutil, subprocess, sys

plist_path = sys.argv[1]
if shutil.which("plutil"):
    raw = subprocess.check_output(["plutil", "-convert", "json", "-o", "-", plist_path])
    data = json.loads(raw.decode("utf-8"))
else:
    import plistlib
    with open(plist_path, "rb") as f:
        data = plistlib.load(f)

label = data.get("Label", "")
ms = data.get("MachServices", {})
keys = sorted(ms.keys()) if isinstance(ms, dict) else []
has_ms = isinstance(ms, dict) and len(keys) > 0
has_rc = "com.apple.ReportCrash" in keys

print("CHECK verify_code_reportcrash_c: PASS")
print("CHECK plist_parse: PASS")
print(f"CHECK plist_label: {label}")
print(f"CHECK plist_has_mach_services: {'true' if has_ms else 'false'}")
print(f"CHECK plist_mach_service_com_apple_ReportCrash: {'present' if has_rc else 'missing'}")
print(f"CHECK plist_mach_services_keys: {','.join(keys)}")
PYEOF
cat "$HOST_OUT/host-checks.log"

check_eden_static_and_plist() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _staged_plist="$EDEN_SYSROOT/System/Library/LaunchDaemons/com.apple.ReportCrash.plist"
    _out_log="$GATE_OUT/eden-${_arch}-checks.log"

    gate_info "[$_arch] Running verify-code.sh on ReportCrash.c"
    _vc_status="PASS"
    if ! sh "$GATE_ROOT/tools/fleet/verify-code.sh" "$RC_SRC"; then
        _vc_status="FAIL"
    fi

    [ -f "$_staged_plist" ] || gate_die "[$_arch] missing staged plist: $_staged_plist"
    _pl_status="PASS"
    if command -v plutil >/dev/null 2>&1; then
        if ! plutil -lint "$_staged_plist" >/dev/null 2>&1; then
            _pl_status="FAIL"
        fi
    fi

    python3 - "$_staged_plist" "$_vc_status" "$_pl_status" > "$_out_log" << 'PYEOF'
import json, shutil, subprocess, sys

plist_path, vc_status, pl_status = sys.argv[1], sys.argv[2], sys.argv[3]
try:
    if shutil.which("plutil"):
        raw = subprocess.check_output(["plutil", "-convert", "json", "-o", "-", plist_path])
        data = json.loads(raw.decode("utf-8"))
    else:
        import plistlib
        with open(plist_path, "rb") as f:
            data = plistlib.load(f)
except Exception:
    data = {}
    pl_status = "FAIL"

label = data.get("Label", "")
ms = data.get("MachServices", {})
keys = sorted(ms.keys()) if isinstance(ms, dict) else []
has_ms = isinstance(ms, dict) and len(keys) > 0
has_rc = "com.apple.ReportCrash" in keys

print(f"CHECK verify_code_reportcrash_c: {vc_status}")
print(f"CHECK plist_parse: {pl_status}")
print(f"CHECK plist_label: {label}")
print(f"CHECK plist_has_mach_services: {'true' if has_ms else 'false'}")
print(f"CHECK plist_mach_service_com_apple_ReportCrash: {'present' if has_rc else 'missing'}")
print(f"CHECK plist_mach_services_keys: {','.join(keys)}")
print("FREEDOM plist_mach_service_value_shape: EdenOS launchd advertises MachServices com.apple.ReportCrash as boolean true rather than Sequoia DrainMessagesOnCrash/ExceptionServer dict")
print("FREEDOM plist_single_daemon_role: EdenOS stages a single LaunchDaemons/com.apple.ReportCrash.plist without splitting LaunchDaemons/com.apple.ReportCrash.Root.plist")
PYEOF
    cat "$_out_log"
    gate_diff_compare "$HOST_OUT/host-checks.log" "$_out_log" "STAB-2e-reportcrash-${_arch}"
}

for _a in $GATE_ARCHES; do
    check_eden_static_and_plist "$_a"
done

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS: HB-STAB-2e-reportcrash-gate --host-only (FAILS=0)"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"
[ -f "$API_SRC" ] || gate_die "missing API test: $API_SRC"

_out="$GATE_OUT/arm64"
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"
_rcbin="$_sys/System/Library/CoreServices/ReportCrash"
[ -f "$_rcbin" ] || gate_die "[arm64] missing staged ReportCrash binary: $_rcbin"
gate_verify_bin "arm64" "$_rcbin"

_host_sdk=$(xcrun --show-sdk-path)
_guest_bin="$_out/app_crashpad_reportcrash_arm64"

gate_info "[arm64] Cross-compiling Crashpad/ReportCrash guest probe for EdenOS arm64"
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
    if [ -n "${EDEN_EDK2_FD:-}" ] && [ -r "$EDEN_EDK2_FD" ]; then
        echo "$EDEN_EDK2_FD"
        return 0
    fi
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

_qbin="${EDEN_QEMU_BIN:-$(command -v qemu-system-aarch64 2>/dev/null || true)}"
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
sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 64 \
    --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 60 "$_out/mkimage.log" >&2
    rm -rf "$_stage" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock
trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Cold-booting QEMU HVF to verify ReportCrash daemon + 2405 handoff (slot=$BOOTSLOT)"
python3 - "$_out" "$_qbin" "$_edk2" << 'PYEOF'
import os, re, select, subprocess, sys, time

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
login_t = 0.0
nudged = False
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
    while time.time() - t0 < 180:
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
            if not sent_login and re.search(r"login:\s*", txt):
                p.stdin.write(b"root\n")
                p.stdin.flush()
                sent_login = True
                login_t = time.time()
            if sent_login and not ran_test and ("#" in txt[-256:] or "$" in txt[-256:]):
                p.stdin.write(guest_cmd)
                p.stdin.flush()
                ran_test = True
            if "\nGATE-OK" in txt.replace("\r", "") or "panic(" in txt or "cannot mount root" in txt:
                break
        elif sent_login and not ran_test and not nudged and (time.time() - login_t) > 5.0:
            p.stdin.write(b"\n")
            p.stdin.flush()
            nudged = True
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

echo "PASS: HB-STAB-2e-reportcrash-gate (arm64, ips=$_ips_cnt, FAILS=0)"
