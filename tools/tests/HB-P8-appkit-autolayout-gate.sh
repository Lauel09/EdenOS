#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-appkit-autolayout-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-APPKIT-1:
#   - Persistent starwing/amoeba-backed Cassowary Auto Layout (CoreAutoLayout.framework)
#   - Persistent window/subtree-root NSISEngine + 3-pass layout cycle (NSView+AutoLayout, NSWindow)
#   - NSLayoutGuide, Cassowary-backed NSStackView, and NSGridView
#   - Binary hygiene: lipo -archs, otool -D, otool -L (0 host/@rpath leaks, 0 libc++ on CoreAutoLayout)
#   - Zero AVX/AVX2/FMA on amd64 CoreAutoLayout, AppKit AutoLayout objects, and probe
#   - Host-vs-guest numerical parity across 55+ constraint graphs (< 1e-4 pt max error)
#   - 60 Hz 242-constraint live-resize benchmark (< 1.0 ms/step on arm64 HVF)
#
# Usage:
#   sh tools/tests/HB-P8-appkit-autolayout-gate.sh [--arch arm64|amd64|both]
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-appkit-autolayout}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-appkit-autolayout-gate.m"
HOST_REF="$OUT_BASE/host-ref.out"
mkdir -p "$OUT_BASE" "$COORD"

BOOTSLOT=""

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-autolayout %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}
release_lock() {
    rm -rf "$LOCK"
}

acquire_bootslot() {
    while true; do
        for _s in "$COORD/bootslot.1" "$COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf 'HB-P8-autolayout %s %s\n' "$$" "$(date)" > "$BOOTSLOT/owner"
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

echo "=== [host] Compiling & running macOS reference probe ==="
/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$OUT_BASE/host-probe"
"$OUT_BASE/host-probe" > "$HOST_REF" 2>&1
if ! grep -q "PROBE_DONE FAILS=0" "$HOST_REF"; then
    echo "FAIL [host] reference probe failed:" >&2
    cat "$HOST_REF" >&2
    exit 1
fi
_host_checks=$(grep -c '^CHECK ' "$HOST_REF")
_host_ms=$(awk -F= '/^BENCH_LIVE_RESIZE_MS_PER_STEP=/{print $2}' "$HOST_REF")
echo "OK [host] reference probe PASS: $_host_checks CHECK lines, live-resize=${_host_ms} ms/step"

verify_and_build_probe() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _lipo_want="arm64"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _lipo_want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2 -Wno-incompatible-sysroot"
    fi

    echo "=== [$_arch] Binary hygiene audit (CoreAutoLayout + AppKit) ==="
    _cal="$_sys/System/Library/PrivateFrameworks/CoreAutoLayout.framework/Versions/A/CoreAutoLayout"
    _ak="$_sys/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

    for pair in \
        "$_cal:/System/Library/PrivateFrameworks/CoreAutoLayout.framework/Versions/A/CoreAutoLayout" \
        "$_ak:/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"; do
        _f="${pair%%:*}"
        _want="${pair#*:}"
        if [ ! -f "$_f" ]; then
            echo "FAIL [$_arch] missing binary $_f" >&2
            exit 1
        fi
        _la=$(lipo -archs "$_f")
        if [ "$_la" != "$_lipo_want" ]; then
            echo "FAIL [$_arch] lipo -archs $_f = $_la (want $_lipo_want)" >&2
            exit 1
        fi
        _got=$(otool -D "$_f" | tail -n 1 | tr -d ' \r')
        if [ "$_got" != "$_want" ]; then
            echo "FAIL [$_arch] otool -D $_f = $_got (want $_want)" >&2
            exit 1
        fi
        if otool -L "$_f" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath"; then
            echo "FAIL [$_arch] host/@rpath leak in $_f:" >&2
            otool -L "$_f" >&2
            exit 1
        fi
    done

    if otool -L "$_cal" | grep -qiE "libc\+\+|libstdc\+\+"; then
        echo "FAIL [$_arch] CoreAutoLayout links C++ runtime:" >&2
        otool -L "$_cal" >&2
        exit 1
    fi

    if [ "$_arch" = "amd64" ]; then
        _avx_cal=$(objdump -d "$_cal" | grep -cE '\b(vadd|vmul|vmov|vfmadd|ymm|zmm)' || true)
        if [ "$_avx_cal" -ne 0 ]; then
            echo "FAIL [amd64] CoreAutoLayout contains $_avx_cal AVX/AVX2/FMA instructions!" >&2
            exit 1
        fi
        for _objname in NSView+AutoLayout.o NSLayoutGuide.o NSStackView.o NSGridView.o NSWindow.o; do
            _of="$_obj$ROOT/Frameworks/AppKit/$_objname"
            if [ -f "$_of" ]; then
                _avx_o=$(objdump -d "$_of" | grep -cE '\b(vadd|vmul|vmov|vfmadd|ymm|zmm)' || true)
                if [ "$_avx_o" -ne 0 ]; then
                    echo "FAIL [amd64] $_objname contains $_avx_o AVX/AVX2/FMA instructions!" >&2
                    exit 1
                fi
            fi
        done
    fi
    echo "OK [$_arch] framework hygiene PASS (0 leaks, 0 libc++ on CoreAutoLayout, 0 AVX/AVX2/FMA)"

    echo "=== [$_arch] Cross-compiling EdenOS probe ==="
    mkdir -p "$_sys/usr/local/bin"
    _probe_bin="$_sys/usr/local/bin/HB-P8-appkit-autolayout-gate"
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -fblocks \
        -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
        -DEDEN_GUEST_BUILD \
        $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -I"$ROOT" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -isystem "$_sys/usr/include" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        "$PROBE_SRC" -framework AppKit -framework CoreAutoLayout -framework Foundation -framework CoreFoundation -lobjc -lSystem \
        -o "$_probe_bin"
    chmod 755 "$_probe_bin"

    _pla=$(lipo -archs "$_probe_bin")
    if [ "$_pla" != "$_lipo_want" ]; then
        echo "FAIL [$_arch] probe lipo -archs = $_pla (want $_lipo_want)" >&2
        exit 1
    fi
    if otool -L "$_probe_bin" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath"; then
        echo "FAIL [$_arch] host/@rpath leak in probe:" >&2
        otool -L "$_probe_bin" >&2
        exit 1
    fi
    if [ "$_arch" = "amd64" ]; then
        _avx_p=$(objdump -d "$_probe_bin" | grep -cE '\b(vadd|vmul|vmov|vfmadd|ymm|zmm)' || true)
        if [ "$_avx_p" -ne 0 ]; then
            echo "FAIL [amd64] probe contains $_avx_p AVX/AVX2/FMA instructions!" >&2
            exit 1
        fi
    fi
    echo "OK [$_arch] probe compiled & hygiene PASS"
}

stage_guest_cmds() {
    _root="$1"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-APPKIT-1-GUEST: Running HB-P8-appkit-autolayout-gate ==="
/usr/local/bin/HB-P8-appkit-autolayout-gate
RC=$?
echo "P8-APPKIT-1-GUEST probe_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-APPKIT-1-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-APPKIT-1-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-APPKIT-1-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
        release_bootslot
    }
    trap cleanup_gate INT TERM EXIT
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    # Remove stale pre-built dyld_shared_cache so dyld loads fresh CoreAutoLayout & AppKit
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    release_lock

    acquire_bootslot
    echo "=== [$_arch] Cold-booting QEMU (slot=$BOOTSLOT) ==="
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
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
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
            if "GATE-OK" in txt or "FAIL: P8-APPKIT-1-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    release_bootslot

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if grep -qE "Illegal instruction|SIGILL" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] illegal instruction detected in $_out/serial.log" >&2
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

    echo "=== [$_arch] Host-vs-Guest numerical parity diff (< 1e-4 pt tolerance) ==="
    python3 - "$_arch" "$HOST_REF" "$_out/serial.log" << 'PYEOF'
import re, sys

arch, host_path, guest_path = sys.argv[1], sys.argv[2], sys.argv[3]

def parse_checks(path):
    checks = {}
    guest_checks = {}
    bench = {}
    txt = open(path, "r", errors="replace").read().replace("\r\n", "\n").replace("\r", "")
    for line in txt.splitlines():
        s = line.strip()
        m = re.match(r"^CHECK\s+(\S+)\s+([-0-9.eE]+)\s+([-0-9.eE]+)\s+([-0-9.eE]+)\s+([-0-9.eE]+)$", s)
        if m:
            checks[m.group(1)] = tuple(float(m.group(i)) for i in range(2, 6))
            continue
        mg = re.match(r"^GUEST_CHECK\s+(\S+)\s+(PASS|FAIL)\b(.*)$", s)
        if mg:
            guest_checks[mg.group(1)] = (mg.group(2), mg.group(3).strip())
            continue
        mb = re.match(r"^(BENCH_[A-Z0-9_]+)=(.+)$", s)
        if mb:
            bench[mb.group(1)] = mb.group(2).strip()
    return checks, guest_checks, bench

host_checks, _, host_bench = parse_checks(host_path)
guest_checks_map, guest_only, guest_bench = parse_checks(guest_path)

fails = 0
max_err = 0.0
max_tag = ""

for tag, hvals in sorted(host_checks.items()):
    if tag not in guest_checks_map:
        print(f"FAIL [{arch}] MISSING tag {tag} in guest output")
        fails += 1
        continue
    gvals = guest_checks_map[tag]
    err = max(abs(a - b) for a, b in zip(hvals, gvals))
    if err > max_err:
        max_err = err
        max_tag = tag
    if err >= 1e-4:
        print(f"DIFF [{arch}] {tag}: host={hvals} guest={gvals} err={err:.6f}")
        fails += 1

for gtag, (status, detail) in sorted(guest_only.items()):
    print(f"GUEST_CHECK [{arch}] {gtag}: {status} {detail}")
    if status != "PASS":
        fails += 1

if len(guest_only) < 2:
    print(f"FAIL [{arch}] expected >= 2 GUEST_CHECK lines, got {len(guest_only)}")
    fails += 1

ms_str = guest_bench.get("BENCH_LIVE_RESIZE_MS_PER_STEP", "")
if not ms_str:
    print(f"FAIL [{arch}] missing BENCH_LIVE_RESIZE_MS_PER_STEP")
    fails += 1
else:
    ms_val = float(ms_str)
    c_cnt = guest_bench.get("BENCH_LIVE_RESIZE_CONSTRAINTS", "?")
    steps = guest_bench.get("BENCH_LIVE_RESIZE_STEPS", "?")
    print(f"BENCH [{arch}] {c_cnt} constraints x {steps} steps: {ms_val:.4f} ms/step (host={host_bench.get('BENCH_LIVE_RESIZE_MS_PER_STEP', '?')} ms/step)")
    if arch == "arm64" and ms_val >= 1.0:
        print(f"FAIL [arm64] live-resize latency {ms_val:.4f} ms/step >= 1.0 ms/step bar!")
        fails += 1

print(f"PARITY [{arch}] total_checks={len(host_checks)} guest_checks={len(guest_only)} max_err={max_err:.6f} ({max_tag}) FAILS={fails}")
sys.exit(0 if fails == 0 else 1)
PYEOF

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-APPKIT-AUTOLAYOUT-GATE PASS ==="
}

acquire_lock
[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && verify_and_build_probe arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && verify_and_build_probe amd64
release_lock

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-APPKIT-AUTOLAYOUT-GATE-ALL-PASS"
