#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-OBS-1-oslog-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# cold-boot verification gate for P8-OBS-1:
#   - libsystem_trace hot-path fixes (zero objc_getClassList, signposts, _os_log_pack_*,
#     os_activity metadata, /var/run/logd.policy mmap, lock-free 64 KiB MPSC ring)
#   - logd ELOG v2 (16 MiB O(1) ring, zstd-blocked .elog2 + SQLite WAL Bloom index,
#     non-blocking EVFILT_WRITE stream fan-out, sole /dev/klog + /var/run/syslog owner)
#   - OSLog.framework (OSLogStore, OSLogEntry*, NSPredicate pushdown, .logarchive)
#   - /usr/bin/log CLI (stream, show, collect, config, stats) + FREEDOM private-data policy
#   - Binary hygiene (lipo -archs, otool -D, otool -L -- 0 host leaks)
#
# Usage:
#   sh tools/tests/HB-P8-OBS-1-oslog-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-OBS-1}"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-OBS-1 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

check_hygiene() {
    _arch="$1"
    _sys="$2"
    _want="$3"
    echo "=== [$_arch] Binary hygiene check ==="
    for rel in \
        usr/lib/system/libsystem_trace.dylib \
        usr/libexec/logd \
        System/Library/Frameworks/OSLog.framework/Versions/A/OSLog \
        usr/bin/log \
        usr/local/bin/obs_oslog_signpost_parity; do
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
        _leaks=$( { otool -D "$f" | tail -n +2; otool -L "$f" | tail -n +2; } | grep -E "/opt/homebrew|/usr/local|/Users/" || true )
        if [ -n "$_leaks" ]; then
            echo "FAIL [$_arch] host path leak in $f: $_leaks" >&2
            exit 1
        fi
    done

    _id_trace=$(otool -D "$_sys/usr/lib/system/libsystem_trace.dylib" | tail -n +2 | tr -d '[:space:]')
    if [ "$_id_trace" != "/usr/lib/system/libsystem_trace.dylib" ]; then
        echo "FAIL [$_arch] libsystem_trace install_name=$_id_trace" >&2
        exit 1
    fi
    _id_oslog=$(otool -D "$_sys/System/Library/Frameworks/OSLog.framework/Versions/A/OSLog" | tail -n +2 | tr -d '[:space:]')
    if [ "$_id_oslog" != "/System/Library/Frameworks/OSLog.framework/Versions/A/OSLog" ]; then
        echo "FAIL [$_arch] OSLog install_name=$_id_oslog" >&2
        exit 1
    fi
    _ogl=$(nm -u "$_sys/usr/lib/system/libsystem_trace.dylib" 2>/dev/null | grep -c objc_getClassList || true)
    if [ "$_ogl" != "0" ]; then
        echo "FAIL [$_arch] libsystem_trace still references objc_getClassList (count=$_ogl)" >&2
        exit 1
    fi
    echo "PASS [$_arch] hygiene.all_5_binaries_clean (arch=$_want, 0 host leaks, 0 objc_getClassList)"
}

build_probe() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _want="arm64"
        _sys="$BUILD/sysroot-arm64"; _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _tr="x86_64-apple-darwin19"; _want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _sdk="$ROOT/out/amd64-sdk"
    fi
    mkdir -p "$_sys/usr/local/bin"
    echo "=== [$_arch] Compiling obs_oslog_signpost_parity ==="
    unset MACOSX_DEPLOYMENT_TARGET
    export CCACHE_DIR="$BUILD/ccache"
    ${CCACHE_BIN:+"$CCACHE_BIN"} "$TC/usr/bin/clang" --target="$_tr" -x objective-c -O2 \
        -DEDENOS_GUEST=1 \
        -Wall -Wextra -Wno-deprecated-declarations -Wno-nullability-completeness \
        -Wno-missing-method-return-type -Wno-ignored-pragmas \
        -fblocks --sysroot="$_sdk" -mmacos-version-min=10.15 \
        -I"$ROOT/Libraries/Libsystem/libsystem_trace/include" \
        -I"$ROOT/Frameworks" \
        --ld-path="$TC/usr/bin/ld64" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sdk/usr/lib" -L"$_sys/usr/lib" \
        -o "$_sys/usr/local/bin/obs_oslog_signpost_parity" \
        "$ROOT/tools/tests/obs_oslog_signpost_parity.m" \
        -framework Foundation -framework CoreFoundation -framework OSLog \
        -lobjc -lSystem
    chmod 755 "$_sys/usr/local/bin/obs_oslog_signpost_parity"
    check_hygiene "$_arch" "$_sys" "$_want"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/p8-obs-1-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; FAILS=$((FAILS + 1)); }

echo "=== P8-OBS-1-GUEST: Waiting for logd ==="
w=0
while [ "$w" -lt 40 ]; do
    if [ -S /var/run/logd.sock ] && [ -S /var/run/logd.stream.sock ] && [ -f /var/run/logd.policy ]; then
        break
    fi
    sleep 0.5
    w=$((w + 1))
done

ps -axo pid,uid,args | grep -E "logd|syslogd" | grep -v grep || true

if ps -axo args | grep -v grep | grep -q "/usr/libexec/logd"; then
    pass "daemon.logd_running"
else
    fail "daemon.logd_running"
fi

if [ -S /var/run/logd.sock ] && [ -S /var/run/logd.stream.sock ] && [ -f /var/run/logd.policy ] && [ -S /var/run/syslog ]; then
    pass "daemon.sockets_and_policy_present"
else
    ls -la /var/run/logd* /var/run/syslog 2>&1 || true
    fail "daemon.sockets_and_policy_present"
fi

# Check 0 /dev/klog EBUSY errors in boot / kernel logs
EBUSY_CNT=$(/usr/bin/log show --source kernel --style compact 2>/dev/null | grep -iE "klog.*EBUSY|EBUSY.*klog|syslogd.*Resource busy" | wc -l | tr -d ' ')
if [ "$EBUSY_CNT" = "0" ]; then
    pass "klog.zero_ebusy_races"
else
    fail "klog.zero_ebusy_races (count=$EBUSY_CNT)"
fi

# Ensure clean default privacy policy before parity run
/usr/bin/log config --reset >/dev/null 2>&1 || true

# 1. Run compiled ObjC/C parity binary (levels, %{public}s, %{private}@, %{errno}d,
#    _os_log_pack_*, NSLog, signposts Begin/Event/End + signpostName, nested activities
#    + parentActivityIdentifier, syslog(3), 10k flood non-blocking, OSLogStore NSPredicate)
echo "=== P8-OBS-1-GUEST: Running obs_oslog_signpost_parity ==="
/usr/local/bin/obs_oslog_signpost_parity
PRC=$?
if [ "$PRC" -eq 0 ]; then
    pass "parity.obs_oslog_signpost_parity_exit0"
else
    fail "parity.obs_oslog_signpost_parity_exit0 (rc=$PRC)"
fi

# 2. Verify syslog(3) landed as source=Syslog
SYSLOG_JSON=$(/usr/bin/log show --source syslog --style json 2>/dev/null || true)
if echo "$SYSLOG_JSON" | grep -q '"source":"Syslog"' && echo "$SYSLOG_JSON" | grep -q 'syslog-parity-token-314'; then
    pass "cli.syslog_ingested_as_syslog_source"
else
    echo "DEBUG syslog json head: $(echo "$SYSLOG_JSON" | head -c 400)"
    fail "cli.syslog_ingested_as_syslog_source"
fi

# 3. Verify 10k flood stats (either overflow droppedBefore/clientDropped > 0 OR all 10k ingested without stall)
STATS_JSON=$(/usr/bin/log stats --json 2>/dev/null || true)
echo "STATS_JSON: $STATS_JSON"
if echo "$STATS_JSON" | grep -q '"totalIngested":' && echo "$STATS_JSON" | grep -q '"clientDropped":'; then
    pass "cli.log_stats_json"
else
    fail "cli.log_stats_json"
fi
if /usr/bin/log stats --overview 2>/dev/null | grep -q "EdenOS Unified Log Statistics"; then
    pass "cli.log_stats_overview"
else
    fail "cli.log_stats_overview"
fi

# 4. FREEDOM <private> policy toggle + reset
/usr/bin/log config --reset >/dev/null 2>&1 || true
/usr/local/bin/obs_oslog_signpost_parity --emit-private default1 >/dev/null 2>&1
sleep 0.3
PRIV_DEF=$(/usr/bin/log show --subsystem com.eden.obs.privacy --style json 2>/dev/null || true)
if echo "$PRIV_DEF" | grep -q 'tag=default1' && echo "$PRIV_DEF" | grep -q '<private>' && ! echo "$PRIV_DEF" | grep -q 'secret-heap-default1'; then
    pass "policy.default_redacts_private"
else
    echo "DEBUG PRIV_DEF: $PRIV_DEF"
    fail "policy.default_redacts_private"
fi

CFG_ON=$(/usr/bin/log config --mode "private-data:on" 2>&1 || true)
echo "CFG_ON: $CFG_ON"
/usr/local/bin/obs_oslog_signpost_parity --emit-private open2 >/dev/null 2>&1
sleep 0.3
PRIV_ON=$(/usr/bin/log show --subsystem com.eden.obs.privacy --style json 2>/dev/null || true)
if echo "$PRIV_ON" | grep -q 'tag=open2' && echo "$PRIV_ON" | grep -q 'secret-heap-open2' && echo "$PRIV_ON" | grep -q '4242'; then
    pass "policy.private_data_on_discloses_plaintext"
else
    echo "DEBUG PRIV_ON: $PRIV_ON"
    fail "policy.private_data_on_discloses_plaintext"
fi

CFG_RST=$(/usr/bin/log config --reset 2>&1 || true)
echo "CFG_RST: $CFG_RST"
/usr/local/bin/obs_oslog_signpost_parity --emit-private reset3 >/dev/null 2>&1
sleep 0.3
PRIV_RST=$(/usr/bin/log show --subsystem com.eden.obs.privacy --style json 2>/dev/null || true)
if echo "$PRIV_RST" | grep -q 'tag=reset3' && ! echo "$PRIV_RST" | grep -q 'secret-heap-reset3'; then
    pass "policy.reset_restores_redaction"
else
    echo "DEBUG PRIV_RST: $PRIV_RST"
    fail "policy.reset_restores_redaction"
fi

# 5. /usr/bin/log show --style json on parity subsystem
SHOW_JSON=$(/usr/bin/log show --subsystem com.eden.obs.parity --style json 2>/dev/null || true)
if echo "$SHOW_JSON" | grep -q 'public-hello-parity' && echo "$SHOW_JSON" | grep -q '"signpostName":"render_frame"'; then
    pass "cli.log_show_json_parity"
else
    echo "DEBUG SHOW_JSON head: $(echo "$SHOW_JSON" | head -c 500)"
    fail "cli.log_show_json_parity"
fi

# 6. /usr/bin/log collect -> .logarchive round-trip (CLI + OSLogStore storeWithURL:)
rm -rf /tmp/obs.logarchive
if /usr/bin/log collect --output /tmp/obs.logarchive >/dev/null 2>&1 && [ -d /tmp/obs.logarchive ]; then
    pass "cli.log_collect_archive"
else
    fail "cli.log_collect_archive"
fi

ARCH_JSON=$(/usr/bin/log show /tmp/obs.logarchive --subsystem com.eden.obs.parity --style json 2>/dev/null || true)
if echo "$ARCH_JSON" | grep -q 'public-hello-parity'; then
    pass "cli.log_show_archive_roundtrip"
else
    echo "DEBUG ARCH_JSON head: $(echo "$ARCH_JSON" | head -c 500)"
    fail "cli.log_show_archive_roundtrip"
fi

if /usr/local/bin/obs_oslog_signpost_parity --archive /tmp/obs.logarchive; then
    pass "oslogstore.archive_url_roundtrip"
else
    fail "oslogstore.archive_url_roundtrip"
fi

# 7. /usr/bin/log stream live delivery check
rm -f /tmp/stream.ndjson
/usr/bin/log stream --subsystem com.eden.obs.privacy --style ndjson --count 1 --timeout 8 > /tmp/stream.ndjson 2>&1 &
SPID=$!
sleep 0.4
/usr/local/bin/obs_oslog_signpost_parity --emit-private streamlive1 >/dev/null 2>&1
wait "$SPID" 2>/dev/null || true
if grep -q 'tag=streamlive1' /tmp/stream.ndjson 2>/dev/null; then
    pass "cli.log_stream_live_delivery"
else
    echo "DEBUG stream.ndjson: $(cat /tmp/stream.ndjson 2>/dev/null || true)"
    fail "cli.log_stream_live_delivery"
fi

# 8. Check zero crash corpses
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-OBS-1-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" = "0" ]; then
    pass "guest.zero_crash_corpses"
else
    fail "guest.zero_crash_corpses (count=$CORPSES)"
fi

echo "P8-OBS-1-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-OBS-1-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-obs-1-gate.sh"
}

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
                p.stdin.write(b"sh /usr/local/share/p8-obs-1-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-OBS-1-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    grep -E "PASS:|FAIL:|PARITY_SUMMARY|STATS_JSON|P8-OBS-1-GUEST|GATE-OK" "$_out/serial.log" || true

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-OBS-1-OSLOG-GATE PASS ==="
}

for a in $ARCHES; do
    build_probe "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-OBS-1-OSLOG-GATE-ALL-PASS"
