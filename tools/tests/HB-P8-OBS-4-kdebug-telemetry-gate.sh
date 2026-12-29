#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-OBS-4-kdebug-telemetry-gate.sh -- Host-first + dual-arch
# (arm64 HVF + amd64 TCG) cold-boot verification gate for P8-OBS-4:
#   - XNU KDEBUG_LEVEL_STANDARD + FREEDOM kern.ktrace.allow_wheel (arm64 + amd64)
#   - /usr/share/misc/trace.codes
#   - PrivateFrameworks/ktrace.framework
#   - Libraries/libedentelemetry (/usr/lib/libedentelemetry.dylib)
#   - /usr/bin/{fs_usage,sc_usage,latency,powermetrics,sysdiagnose}
#
# Usage:
#   sh tools/tests/HB-P8-OBS-4-kdebug-telemetry-gate.sh [--arch arm64|amd64|both] [--host-only]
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-OBS-4}"
HOST_REF="$ROOT/tools/tests/HB-P8-OBS-4-host-ref.txt"
mkdir -p "$OUT_BASE/host" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-OBS-4 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

# ------------------------------------------------------------------------------
# 1. Host macOS Reference
# ------------------------------------------------------------------------------
run_host_reference() {
    echo "=== [host] Building & running HB-P8-OBS-4 host reference ==="
    _hbin="$OUT_BASE/host/HB-P8-OBS-4-probe"
    /usr/bin/clang -std=c11 -O2 -fblocks \
        -Wall -Wextra -Wno-nullability-completeness \
        -I"$ROOT/Libraries/libedentelemetry/include" \
        -I"$ROOT/PrivateFrameworks/ktrace" \
        -I"$ROOT/Kernel/xnu/libsyscall/wrappers/libproc" \
        -framework IOKit -framework CoreFoundation \
        -o "$_hbin" \
        "$ROOT/tools/tests/HB-P8-OBS-4-kdebug-telemetry-probe.c" \
        "$ROOT/Libraries/libedentelemetry/src/edentelemetry.c" \
        "$ROOT/PrivateFrameworks/ktrace/src/ktrace_session.c"

    "$_hbin" --host-ref --trace-codes "$ROOT/BSD/share/misc/trace.codes" > "$HOST_REF"
    cat "$HOST_REF"
    if grep -q "^FAIL:" "$HOST_REF" || ! grep -q "FAIL=0" "$HOST_REF"; then
        echo "FAIL [host] Host reference check failed!" >&2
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

    _kt="$_sys/System/Library/PrivateFrameworks/ktrace.framework/Versions/A/ktrace"
    _kt_id=$(otool -D "$_kt" | tail -n +2 | tr -d '[:space:]')
    if [ "$_kt_id" != "/System/Library/PrivateFrameworks/ktrace.framework/Versions/A/ktrace" ]; then
        echo "FAIL [$_arch] ktrace install_name=$_kt_id" >&2
        exit 1
    fi

    _et="$_sys/usr/lib/libedentelemetry.dylib"
    _et_id=$(otool -D "$_et" | tail -n +2 | tr -d '[:space:]')
    if [ "$_et_id" != "/usr/lib/libedentelemetry.dylib" ]; then
        echo "FAIL [$_arch] libedentelemetry install_name=$_et_id" >&2
        exit 1
    fi

    for rel in \
        System/Library/PrivateFrameworks/ktrace.framework/Versions/A/ktrace \
        usr/lib/libedentelemetry.dylib \
        usr/bin/fs_usage \
        usr/bin/sc_usage \
        usr/bin/latency \
        usr/bin/powermetrics \
        usr/bin/sysdiagnose \
        usr/local/bin/HB-P8-OBS-4-kdebug-telemetry-probe; do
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
        if [ "$_arch" = "amd64" ]; then
            _avx=$(otool -tV "$f" | grep -E '\b(vmov|vadd|vsub|vmul|vdiv|vpadd|vpxor|vzeroupper|ymm|zmm)' | head -n 3 || true)
            if [ -n "$_avx" ]; then
                echo "FAIL [$_arch] AVX/AVX2 instruction detected in $f: $_avx" >&2
                exit 1
            fi
        fi
    done
    echo "PASS [$_arch] hygiene.all_binaries_clean (arch=$_want, 0 host/rpath leaks, 0 AVX/AVX2)"
}

# ------------------------------------------------------------------------------
# 3. Build & Stage Probe (ktrace, libedentelemetry, trace.codes, 5 CLIs)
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

    echo "=== [$_arch] Building probe ==="
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/share/misc"
    cp "$ROOT/BSD/share/misc/trace.codes" "$_sys/usr/share/misc/trace.codes"

    MACOSX_DEPLOYMENT_TARGET= ccache "$TC/usr/bin/clang" \
        --target="$_tr" --sysroot="$_sdk" -mmacos-version-min=10.15 $_arch_flags \
        -std=c11 -O2 -fblocks -Wall -Wextra -Wno-nullability-completeness \
        -I"$ROOT/Libraries/libedentelemetry/include" \
        -I"$ROOT/PrivateFrameworks/ktrace" \
        -I"$_sdk/usr/include" \
        --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sdk/usr/lib" -L"$_sys/usr/lib" \
        -o "$_sys/usr/local/bin/HB-P8-OBS-4-kdebug-telemetry-probe" \
        "$ROOT/tools/tests/HB-P8-OBS-4-kdebug-telemetry-probe.c" \
        -ledentelemetry -framework ktrace -lSystem
    chmod 0755 "$_sys/usr/local/bin/HB-P8-OBS-4-kdebug-telemetry-probe"

    check_hygiene "$_arch" "$_sys" "$_want"
}

# ------------------------------------------------------------------------------
# 4. Stage Guest Gate Script
# ------------------------------------------------------------------------------
stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p8-obs-4-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; FAILS=$((FAILS + 1)); }

echo "=== P8-OBS-4-GUEST: Running kdebug + ktrace + libedentelemetry probe ==="
/usr/local/bin/HB-P8-OBS-4-kdebug-telemetry-probe
if [ $? -eq 0 ]; then
    pass "guest.probe_exit0"
else
    fail "guest.probe_exit0"
fi

echo "=== P8-OBS-4-GUEST: Testing /usr/bin/fs_usage ==="
rm -f /tmp/fs_usage.out
/usr/bin/fs_usage -t 1 > /tmp/fs_usage.out 2>&1 &
FS_PID=$!
sleep 0.2
ls /usr/share/misc/trace.codes >/dev/null 2>&1 || true
cat /usr/share/misc/trace.codes >/dev/null 2>&1 || true
wait "$FS_PID"
FS_RC=$?
if [ "$FS_RC" -eq 0 ] && [ -s /tmp/fs_usage.out ]; then
    pass "cli.fs_usage_live_output"
else
    echo "DEBUG fs_usage (rc=$FS_RC):"
    head -n 20 /tmp/fs_usage.out 2>/dev/null || true
    fail "cli.fs_usage_live_output"
fi

echo "=== P8-OBS-4-GUEST: Testing /usr/bin/sc_usage ==="
rm -f /tmp/sc_usage.out
/usr/bin/sc_usage -l -t 1 1 > /tmp/sc_usage.out 2>&1
SC_RC=$?
if [ "$SC_RC" -eq 0 ] && [ -s /tmp/sc_usage.out ]; then
    pass "cli.sc_usage_live_output"
else
    echo "DEBUG sc_usage (rc=$SC_RC):"
    head -n 20 /tmp/sc_usage.out 2>/dev/null || true
    fail "cli.sc_usage_live_output"
fi

echo "=== P8-OBS-4-GUEST: Testing /usr/bin/latency ==="
rm -f /tmp/latency.out
/usr/bin/latency -m -t 1 > /tmp/latency.out 2>&1
LAT_RC=$?
if [ "$LAT_RC" -eq 0 ] && [ -s /tmp/latency.out ]; then
    pass "cli.latency_live_output"
else
    echo "DEBUG latency (rc=$LAT_RC):"
    head -n 20 /tmp/latency.out 2>/dev/null || true
    fail "cli.latency_live_output"
fi

echo "=== P8-OBS-4-GUEST: Testing /usr/bin/powermetrics ==="
rm -f /tmp/pm.json
/usr/bin/powermetrics -n 1 -i 150 -f json --samplers cpu_power,tasks,disk,network -o /tmp/pm.json
PM_RC=$?
if [ "$PM_RC" -eq 0 ] && [ -s /tmp/pm.json ] && \
   grep -q '"cpu_power"' /tmp/pm.json && \
   grep -q '"tasks"' /tmp/pm.json && \
   grep -q '"network"' /tmp/pm.json && \
   grep -q '"cpu_count": [1-9]' /tmp/pm.json && \
   grep -q '"count": [1-9]' /tmp/pm.json; then
    pass "cli.powermetrics_json_nonzero"
else
    echo "DEBUG pm.json (rc=$PM_RC):"
    head -n 40 /tmp/pm.json 2>/dev/null || true
    fail "cli.powermetrics_json_nonzero"
fi

echo "=== P8-OBS-4-GUEST: Testing /usr/bin/sysdiagnose ==="
rm -rf /tmp/sd_test
mkdir -p /tmp/sd_test
SD_ARC=$(/usr/bin/sysdiagnose -b -f /tmp/sd_test 2>/tmp/sd.err | tail -n 1 || true)
SD_RC=$?
echo "SD_ARC=$SD_ARC"
if [ "$SD_RC" -eq 0 ] && [ -n "$SD_ARC" ] && [ -s "$SD_ARC" ]; then
    TAR_LIST=$(/usr/bin/tar -tzf "$SD_ARC" 2>/dev/null || true)
    if echo "$TAR_LIST" | grep -q "system_logs.logarchive" && \
       echo "$TAR_LIST" | grep -q "spindump.txt" && \
       echo "$TAR_LIST" | grep -q "powermetrics.json"; then
        pass "cli.sysdiagnose_archive_valid"
    else
        echo "DEBUG TAR_LIST:"
        echo "$TAR_LIST" | head -n 40
        fail "cli.sysdiagnose_archive_valid"
    fi
else
    echo "DEBUG sysdiagnose stderr:"
    cat /tmp/sd.err 2>/dev/null || true
    fail "cli.sysdiagnose_archive_valid"
fi

rm -rf /tmp/sd_test /tmp/fs_usage.out /tmp/sc_usage.out /tmp/latency.out /tmp/pm.json /tmp/sd.err

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.ips /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-OBS-4-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" = "0" ]; then
    pass "guest.zero_crash_corpses"
else
    ls -la /Library/Logs/DiagnosticReports/ 2>&1 || true
    fail "guest.zero_crash_corpses (count=$CORPSES)"
fi

echo "P8-OBS-4-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-OBS-4-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-obs-4-gate.sh"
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
                p.stdin.write(b"sh /usr/local/share/p8-obs-4-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-OBS-4-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    tr -d '\r' < "$_out/serial.log" | grep -E "^(PASS:|FAIL:|PROBE_SUMMARY|SD_ARC=|P8-OBS-4-GUEST|GATE-OK)" || true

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

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-OBS-4-KDEBUG-TELEMETRY-GATE PASS ==="
}

run_host_reference

if [ "$HOST_ONLY" = "1" ]; then
    echo "HB-P8-OBS-4-HOST-REF-PASS"
    exit 0
fi

for a in $ARCHES; do
    build_and_stage_target "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-OBS-4-KDEBUG-TELEMETRY-GATE-ALL-PASS"
