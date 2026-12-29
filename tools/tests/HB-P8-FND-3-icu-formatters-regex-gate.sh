#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-FND-3-icu-formatters-regex-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# headless serial QEMU parity gate for P8-FND-3 (ICU Formatters, Calendar,
# Thread-Safe NSRegularExpression & Structured NSDataDetector).
#
# Usage:
#   sh tools/tests/HB-P8-FND-3-icu-formatters-regex-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="$PATH:/opt/homebrew/bin:/usr/local/bin"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-fnd3}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-FND-3-icu-formatters-regex-probe.m"
HOST_REF="$ROOT/tools/tests/HB-P8-FND-3-host-ref.txt"
mkdir -p "$OUT_BASE" "$COORD"

[ -f "$HOST_REF" ] || { echo "FAIL missing host reference: $HOST_REF" >&2; exit 1; }
HOST_LINES=$(wc -l < "$HOST_REF" | tr -d ' ')
echo "=== [host-ref] Loaded $HOST_REF ($HOST_LINES checks) ==="

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-fnd3 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

audit_and_compile_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _lipo_want="arm64"
        _sys="$BUILD/sysroot-arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _lipo_want="x86_64"
        _sys="$BUILD/sysroot-amd64"
        _sdk="$ROOT/out/amd64-sdk"
        _extra_cflags="-mno-avx -mno-avx2 -mno-fma -Wno-incompatible-sysroot"
    fi

    echo "=== [$_arch] Hygiene audit of staged Foundation.framework ==="
    _fnd="$_sys/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    [ -f "$_fnd" ] || { echo "FAIL [$_arch] missing $_fnd" >&2; exit 1; }

    _la=$(lipo -archs "$_fnd")
    [ "$_la" = "$_lipo_want" ] || { echo "FAIL [$_arch] lipo -archs $_fnd = $_la (want $_lipo_want)" >&2; exit 1; }

    _got_id=$(otool -D "$_fnd" | tail -n 1 | tr -d ' \r')
    [ "$_got_id" = "/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" ] || {
        echo "FAIL [$_arch] otool -D = $_got_id" >&2; exit 1;
    }

    if otool -L "$_fnd" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath"; then
        echo "FAIL [$_arch] host/@rpath leak in $_fnd:" >&2
        otool -L "$_fnd" >&2
        exit 1
    fi

    if [ "$_arch" = "amd64" ]; then
        _avx=$("$TC/usr/bin/llvm-objdump" -d --no-show-raw-insn "$_fnd" | { grep -E '^\s*[0-9a-f]+:\s+v[a-z]|%ymm|%zmm' || true; } | wc -l | tr -d ' ')
        [ "$_avx" = "0" ] || { echo "FAIL [$_arch] AVX/AVX2/FMA instructions detected in $_fnd: $_avx" >&2; exit 1; }
    fi
    echo "OK [$_arch] Foundation.framework hygiene PASS (arch=$_la, 0 leaks, 0 AVX)"

    echo "=== [$_arch] Cross-compiling HB-P8-FND-3 probe ==="
    mkdir -p "$_sys/usr/local/bin"
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -fblocks \
        -DEDENOS_PROBE_BUILD $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -I"$ROOT/Frameworks/Foundation/Headers" \
        -I"$ROOT/Frameworks" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -Wno-deprecated-declarations \
        "$PROBE_SRC" -framework Foundation -framework CoreFoundation -lobjc -lSystem \
        -o "$_sys/usr/local/bin/HB-P8-FND-3-probe"
    chmod 755 "$_sys/usr/local/bin/HB-P8-FND-3-probe"
    echo "OK [$_arch] Compiled $_sys/usr/local/bin/HB-P8-FND-3-probe"
}

stage_guest_cmds() {
    _root="$1"
    mkdir -p "$_root/usr/local/share"
    cp -f "$HOST_REF" "$_root/usr/local/share/HB-P8-FND-3-host-ref.txt"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-FND-3-GUEST: Running ICU Formatters, Calendar, Regex & DataDetector probe ==="
/usr/local/bin/HB-P8-FND-3-probe > /tmp/p8-fnd-3-guest.txt 2> /tmp/p8-fnd-3-guest.err
RC=$?
echo "P8-FND-3-GUEST probe_rc=$RC"
if [ -s /tmp/p8-fnd-3-guest.err ]; then
    echo "--- probe stderr (first 30 lines) ---"
    head -n 30 /tmp/p8-fnd-3-guest.err
fi
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

HOST_CNT=$(wc -l < /usr/local/share/HB-P8-FND-3-host-ref.txt | tr -d ' ')
GUEST_CNT=$(wc -l < /tmp/p8-fnd-3-guest.txt | tr -d ' ')
echo "P8-FND-3-GUEST host_checks=$HOST_CNT guest_checks=$GUEST_CNT"

grep -E '^regex\.|^dd\.|^iso\.' /tmp/p8-fnd-3-guest.txt || true

if diff -u /usr/local/share/HB-P8-FND-3-host-ref.txt /tmp/p8-fnd-3-guest.txt > /tmp/p8-fnd-3.diff; then
    echo "P8-FND-3-GUEST parity_diff=0"
else
    DIFF_LINES=$(grep -cE '^[+-][^+-]' /tmp/p8-fnd-3.diff || true)
    echo "P8-FND-3-GUEST parity_diff_lines=$DIFF_LINES"
    echo "--- DIFF BEGIN (first 120 lines) ---"
    head -n 120 /tmp/p8-fnd-3.diff
    echo "--- DIFF END ---"
    FAILS=$((FAILS + 1))
fi

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-FND-3-GUEST CORPSES=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-FND-3-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-FND-3-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"; mkdir -p "$_out"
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
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    release_lock

    echo "=== [$_arch] Cold-booting headless serial QEMU ==="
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
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-FND-3-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] GATE-OK not reached in $_out/serial.log" >&2
        tail -n 140 "$_out/serial.log" >&2
        exit 1
    fi
    grep -E "P8-FND-3-GUEST|regex\.|dd\.|iso\.|GATE-OK" "$_out/serial.log" || true
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] P8-FND-3 GATE PASS ==="
}

case "$ARCH_MODE" in
    arm64)
        audit_and_compile_arch arm64
        run_gate arm64
        ;;
    amd64)
        audit_and_compile_arch amd64
        run_gate amd64
        ;;
    both)
        audit_and_compile_arch arm64
        run_gate arm64
        audit_and_compile_arch amd64
        run_gate amd64
        ;;
    *)
        echo "Invalid --arch: $ARCH_MODE" >&2
        exit 2
        ;;
esac

echo "=== HB-P8-FND-3-icu-formatters-regex-gate: ALL REQUESTED ARCHES PASSED ($ARCH_MODE) ==="
