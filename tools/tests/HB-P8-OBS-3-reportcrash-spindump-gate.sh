#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-OBS-3-reportcrash-spindump-gate.sh -- Host-first + dual-arch
# (arm64 HVF + amd64 TCG) cold-boot verification gate for P8-OBS-3:
#   - CoreServices/ReportCrash (.ips JSON v2 + CoreSymbolication + os_log Fault)
#   - BSD/include/CrashReporterClient.h (ABI v5 + __DATA,__crash_info)
#   - /usr/bin/spindump (call-tree + -flamegraph + CoreSymbolication)
#   - Crashpad task_set_exception_ports coexistence
#
# Usage:
#   sh tools/tests/HB-P8-OBS-3-reportcrash-spindump-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ARCH_MODE="both"
HOST_ONLY=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --host-only) HOST_ONLY=1; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--host-only]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "Unknown --arch: $ARCH_MODE" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-OBS-3}"
HOST_REF="$ROOT/tools/tests/obs_reportcrash_symbolication_parity.host-ref.txt"
mkdir -p "$OUT_BASE/host" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-OBS-3 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

# ------------------------------------------------------------------------------
# 1. Host macOS Reference
# ------------------------------------------------------------------------------
run_host_reference() {
    echo "=== [host] Building & running obs_reportcrash_symbolication_parity ==="
    _hbin="$OUT_BASE/host/obs_reportcrash_symbolication_parity"
    /usr/bin/clang -std=c11 -g -O0 -fno-omit-frame-pointer \
        -Wall -Wextra -Wno-nullability-completeness \
        -I"$ROOT/PrivateFrameworks/CoreSymbolication" \
        -F/System/Library/PrivateFrameworks \
        -framework CoreSymbolication -framework CoreFoundation \
        -o "$_hbin" \
        "$ROOT/tools/tests/obs_reportcrash_symbolication_parity.c"
    /usr/bin/dsymutil "$_hbin" -o "${_hbin}.dSYM" >/dev/null 2>&1 || true

    "$_hbin" > "$HOST_REF" || true
    cat "$HOST_REF"
    if grep -q "^FAIL:" "$HOST_REF" || ! grep -q "FAIL=0" "$HOST_REF"; then
        echo "FAIL [host] Host-first reference check failed!" >&2
        exit 1
    fi
    echo "=== [host] Reference saved to $HOST_REF ==="
}

# ------------------------------------------------------------------------------
# 2. Binary Hygiene Check (per arch)
# ------------------------------------------------------------------------------
check_hygiene() {
    _arch="$1"
    _sys="$2"
    _want="$3"
    echo "=== [$_arch] Binary hygiene check ==="
    for rel in \
        System/Library/CoreServices/ReportCrash \
        usr/bin/spindump \
        usr/local/bin/obs_reportcrash_symbolication_parity; do
        f="$_sys/$rel"
        if [ ! -f "$f" ]; then
            echo "FAIL [$_arch] missing $f" >&2
            exit 1
        fi
        _la=$(lipo -archs "$f")
        if [ "$_la" != "$_want" ]; then
            echo "FAIL [$_arch] lipo -archs $f = $_la (want $_want)" >&2
            exit 1
        fi
        _leaks=$( { otool -D "$f" | tail -n +2; otool -L "$f" | tail -n +2; } | grep -E "/opt/homebrew|/usr/local|/Users/|@rpath" || true )
        if [ -n "$_leaks" ]; then
            echo "FAIL [$_arch] host/rpath leak in $f: $_leaks" >&2
            exit 1
        fi
        if ! otool -L "$f" | grep -q "/System/Library/PrivateFrameworks/CoreSymbolication.framework/Versions/A/CoreSymbolication"; then
            echo "FAIL [$_arch] $f does not link CoreSymbolication.framework" >&2
            exit 1
        fi
    done
    echo "PASS [$_arch] hygiene.reportcrash_spindump_parity_clean (arch=$_want, CoreSymbolication linked, 0 host/rpath leaks)"
}

# ------------------------------------------------------------------------------
# 3. Build & Stage ReportCrash, spindump, and parity helper
# ------------------------------------------------------------------------------
build_and_stage_target() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _want="arm64"
        _sys="$BUILD/sysroot-arm64"; _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _arch_flags=""
    else
        _tr="x86_64-apple-darwin19"; _want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _sdk="$ROOT/out/amd64-sdk"
        _arch_flags="-mno-avx -mno-avx2"
    fi

    echo "=== [$_arch] Building ReportCrash ==="
    make -C "$ROOT/CoreServices/ReportCrash" ARCH="$_arch" install
    make -C "$ROOT/CoreServices/ReportCrash" clean

    echo "=== [$_arch] Building /usr/bin/spindump ==="
    mkdir -p "$_sys/usr/bin" "$_sys/usr/local/bin"
    MACOSX_DEPLOYMENT_TARGET= "$TC/usr/bin/clang" \
        --target="$_tr" --sysroot="$_sdk" -mmacos-version-min=10.15 $_arch_flags \
        -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
        -I"$ROOT/PrivateFrameworks/CoreSymbolication" -I"$_sdk/usr/include" \
        --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sdk/usr/lib" -L"$_sys/usr/lib" \
        -o "$_sys/usr/bin/spindump" \
        "$ROOT/BSD/usr.bin/spindump/spindump.c" \
        -framework CoreSymbolication -framework CoreFoundation -lSystem
    chmod 0755 "$_sys/usr/bin/spindump"

    echo "=== [$_arch] Building obs_reportcrash_symbolication_parity (-g -O0 -fno-omit-frame-pointer) ==="
    _pbin="$_sys/usr/local/bin/obs_reportcrash_symbolication_parity"
    _pobj="$OUT_BASE/obs_parity_${_arch}.o"
    MACOSX_DEPLOYMENT_TARGET= "$TC/usr/bin/clang" \
        --target="$_tr" --sysroot="$_sdk" -mmacos-version-min=10.15 $_arch_flags \
        -std=c11 -g -O0 -fno-omit-frame-pointer \
        -Wall -Wextra -Wno-nullability-completeness \
        -I"$ROOT/PrivateFrameworks/CoreSymbolication" -I"$_sdk/usr/include" \
        -c "$ROOT/tools/tests/obs_reportcrash_symbolication_parity.c" -o "$_pobj"
    MACOSX_DEPLOYMENT_TARGET= "$TC/usr/bin/clang" \
        --target="$_tr" --sysroot="$_sdk" -mmacos-version-min=10.15 $_arch_flags \
        -g -O0 --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sdk/usr/lib" -L"$_sys/usr/lib" \
        -o "$_pbin" "$_pobj" \
        -framework CoreSymbolication -framework CoreFoundation -lSystem
    chmod 0755 "$_pbin"
    /usr/bin/dsymutil "$_pbin" -o "${_pbin}.dSYM" >/dev/null 2>&1 || true
    rm -f "$_pobj"

    check_hygiene "$_arch" "$_sys" "$_want"
}

# ------------------------------------------------------------------------------
# 4. Stage Guest Gate Script
# ------------------------------------------------------------------------------
stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p8-obs-3-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; FAILS=$((FAILS + 1)); }

echo "=== P8-OBS-3-GUEST: Waiting for ReportCrash and logd ==="
w=0
while [ "$w" -lt 40 ]; do
    if ps -axo args | grep -v grep | grep -q "/System/Library/CoreServices/ReportCrash" && [ -S /var/run/logd.sock ]; then
        break
    fi
    sleep 0.5
    w=$((w + 1))
done

if ps -axo args | grep -v grep | grep -q "/System/Library/CoreServices/ReportCrash"; then
    pass "daemon.reportcrash_running"
else
    fail "daemon.reportcrash_running"
fi

# 1. ABI + CoreSymbolication contract check (must match host-ref)
echo "=== P8-OBS-3-GUEST: Contract parity check ==="
/usr/local/bin/obs_reportcrash_symbolication_parity
if [ $? -eq 0 ]; then
    pass "guest.contract_parity_exit0"
else
    fail "guest.contract_parity_exit0"
fi

# 2. Controlled Multi-Thread Crash + __crash_info + .ips v2 + os_log Fault
echo "=== P8-OBS-3-GUEST: Controlled multi-thread crash test ==="
rm -f /Library/Logs/DiagnosticReports/obs_reportcrash*.ips
/usr/local/bin/obs_reportcrash_symbolication_parity --crash >/dev/null 2>&1 || true

IPS_FILE=""
w=0
while [ "$w" -lt 24 ]; do
    IPS_FILE=$(ls -t /Library/Logs/DiagnosticReports/obs_reportcrash*.ips 2>/dev/null | head -n 1 || true)
    if [ -n "$IPS_FILE" ] && [ -s "$IPS_FILE" ]; then
        break
    fi
    sleep 0.5
    w=$((w + 1))
done

if [ -n "$IPS_FILE" ] && [ -s "$IPS_FILE" ]; then
    pass "reportcrash.ips_file_created"
    echo "IPS_FILE=$IPS_FILE"
    /usr/local/bin/obs_reportcrash_symbolication_parity --verify-ips "$IPS_FILE"
    if [ $? -eq 0 ]; then
        pass "reportcrash.ips_v2_schema_and_symbolication_valid"
    else
        echo "DEBUG IPS HEAD:"
        head -n 60 "$IPS_FILE"
        fail "reportcrash.ips_v2_schema_and_symbolication_valid"
    fi

    # Verify os_log Fault correlation via /usr/bin/log show
    sleep 0.5
    LOG_RC=$(/usr/bin/log show --subsystem com.apple.ReportCrash --style json 2>/dev/null || true)
    if echo "$LOG_RC" | grep -q "$IPS_FILE" && echo "$LOG_RC" | grep -qi "Fault"; then
        pass "reportcrash.oslog_fault_correlation"
    else
        echo "DEBUG LOG_RC: $(echo "$LOG_RC" | tail -c 600)"
        fail "reportcrash.oslog_fault_correlation"
    fi

    # Clean up intentional test crash report
    rm -f "$IPS_FILE"
else
    ls -la /Library/Logs/DiagnosticReports/ 2>&1 || true
    fail "reportcrash.ips_file_created"
fi

# 3. Crashpad task_set_exception_ports coexistence
echo "=== P8-OBS-3-GUEST: Crashpad task-port coexistence test ==="
BEFORE_IPS=$(ls /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' ')
/usr/local/bin/obs_reportcrash_symbolication_parity --crashpad-coexist
CP_RC=$?
sleep 0.8
AFTER_IPS=$(ls /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' ')
if [ "$CP_RC" -eq 0 ] && [ "$BEFORE_IPS" = "$AFTER_IPS" ]; then
    pass "crashpad.coexistence_no_spurious_ips"
else
    fail "crashpad.coexistence_no_spurious_ips (rc=$CP_RC before=$BEFORE_IPS after=$AFTER_IPS)"
fi

# 4. /usr/bin/spindump live sampling (call-tree + -flamegraph)
echo "=== P8-OBS-3-GUEST: /usr/bin/spindump live sampling test ==="
rm -f /tmp/test.spin /tmp/test.folded
/usr/local/bin/obs_reportcrash_symbolication_parity --spin 20 &
SPIN_PID=$!
sleep 0.3

/usr/bin/spindump "$SPIN_PID" 2 10 -o /tmp/test.spin
SD1_RC=$?
/usr/bin/spindump "$SPIN_PID" 1 10 -flamegraph -o /tmp/test.folded
SD2_RC=$?

kill -TERM "$SPIN_PID" 2>/dev/null || true
wait "$SPIN_PID" 2>/dev/null || true

if [ "$SD1_RC" -eq 0 ] && [ -s /tmp/test.spin ] && grep -q "eden_obs3_spin_hot" /tmp/test.spin; then
    pass "spindump.calltree_symbolicated_spin_hot"
else
    echo "DEBUG /tmp/test.spin:"
    head -n 40 /tmp/test.spin 2>/dev/null || true
    fail "spindump.calltree_symbolicated_spin_hot (rc=$SD1_RC)"
fi

if [ "$SD2_RC" -eq 0 ] && [ -s /tmp/test.folded ] && grep -q "eden_obs3_spin_hot" /tmp/test.folded; then
    pass "spindump.flamegraph_symbolicated_spin_hot"
else
    echo "DEBUG /tmp/test.folded:"
    head -n 20 /tmp/test.folded 2>/dev/null || true
    fail "spindump.flamegraph_symbolicated_spin_hot (rc=$SD2_RC)"
fi

rm -f /tmp/test.spin /tmp/test.folded

# 5. Zero unexpected crash corpses
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.ips /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-OBS-3-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" = "0" ]; then
    pass "guest.zero_unexpected_crash_corpses"
else
    ls -la /Library/Logs/DiagnosticReports/ 2>&1 || true
    fail "guest.zero_unexpected_crash_corpses (count=$CORPSES)"
fi

echo "P8-OBS-3-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-OBS-3-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-obs-3-gate.sh"
}

# ------------------------------------------------------------------------------
# 5. Cold-Boot QEMU Gate (arm64 HVF + amd64 TCG)
# ------------------------------------------------------------------------------
run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    acquire_lock
    stage_guest_cmds "$_sys"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    release_lock

    echo "=== [$_arch] Cold-booting QEMU ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
    ]

argv += [
    "-netdev", "user,id=net0",
    "-device", "virtio-net-pci,netdev=net0",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
timeout_s = 240 if arch == "arm64" else 480
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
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
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/p8-obs-3-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-OBS-3-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    tr -d '\r' < "$_out/serial.log" | grep -E "^(PASS:|FAIL:|PARITY_SUMMARY|IPS_VERIFY_SUMMARY|IPS_FILE=|P8-OBS-3-GUEST|GATE-OK)" || true

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 100 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi

    # Verify contract parity matches host-ref
    tr -d '\r' < "$_out/serial.log" | grep -E "^(PASS: (abi|macho|cs)\.|FAIL: (abi|macho|cs)\.|PARITY_SUMMARY)" > "$_out/guest-contract.txt"
    if ! diff -u "$HOST_REF" "$_out/guest-contract.txt"; then
        echo "FAIL [$_arch] Guest contract output differs from host reference $HOST_REF" >&2
        cleanup_gate
        exit 1
    fi
    echo "PASS [$_arch] parity.matches_host_ref_100pct"

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-OBS-3-REPORTCRASH-SPINDUMP-GATE PASS ==="
}

run_host_reference

if [ "$HOST_ONLY" = "1" ]; then
    echo "HB-P8-OBS-3-HOST-REF-PASS"
    exit 0
fi

for a in $ARCHES; do
    build_and_stage_target "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-OBS-3-REPORTCRASH-SPINDUMP-GATE-ALL-PASS"
