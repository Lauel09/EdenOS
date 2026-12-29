#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-ACCEL-3-vimage-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-ACCEL-3:
#   - Upstream libyuv (BSD-3-Clause) out-of-tree static build (arm64 NEON + amd64 SSE2/SSSE3)
#   - Modular vImage.framework/Versions/A/vImage (cur 627.1.1, compat 1.0.0)
#   - Binary/symbol/ISA hygiene (0 host/@rpath leaks, 0 libyuv symbol leaks, 0 AVX/AVX2/FMA/F16C on amd64)
#   - Host-vs-Guest differential parity (Mode 1 EdenOS native + Mode 2 unmodified host-compiled Mach-O)
#   - F176 compatibility preserved
#
# Usage:
#   sh tools/tests/HB-P8-ACCEL-3-vimage-gate.sh [--arch arm64|amd64|both]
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-accel3}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-ACCEL-3-vimage-probe.c"
HOST_REF="$ROOT/tools/tests/HB-P8-ACCEL-3-host-ref.txt"
mkdir -p "$OUT_BASE" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-accel3 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

echo "=== [host] Compiling & running macOS Apple vImage reference probe ==="
/usr/bin/clang -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -framework Accelerate "$PROBE_SRC" -o "$OUT_BASE/host-probe"

{
    echo "# Host macOS Accelerate/vImage.framework P8-ACCEL-3 reference output"
    echo "# Host: $(uname -srm) / $(sw_vers -productName) $(sw_vers -productVersion)"
    echo ""
    "$OUT_BASE/host-probe"
} > "$HOST_REF"

grep -E "^(PASS |FAIL |SUMMARY )" "$HOST_REF"

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _lipo_want="arm64"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; _ep=""
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _lipo_want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"; _ep="$ROOT/out/amd64-bringup/bin"
        _extra_cflags="-mno-avx -mno-avx2 -Wno-incompatible-sysroot"
    fi

    _deps_dir="$BUILD/third_party/vimage-deps-$_arch"
    if [ "${FORCE_UPSTREAM:-0}" = "1" ] || [ ! -f "$_deps_dir/lib/libyuv.a" ]; then
        echo "=== [$_arch] Building upstream libyuv ==="
        bash "$ROOT/tools/build-vimage-deps.sh" --arch "$_arch"
    fi

    echo "=== [$_arch] Building Accelerate.framework (vImage.framework P8-ACCEL-3) ==="
    (
        [ -n "$_ep" ] && [ -d "$_ep" ] && export PATH="$_ep:$PATH"
        export PATH="$TC/usr/bin:$PATH"
        export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$ROOT/BSD/share/mk"
        export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
        export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
        unset MACOSX_DEPLOYMENT_TARGET

        bmake -C "$ROOT/Frameworks/Accelerate" \
            TOOLCHAIN="$TC" \
            TARGET_ARCH="$_ta" SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" \
            RAVYN_SDKROOT="$_sdk" MAKEOBJDIRPREFIX="$_obj" \
            HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
            all
    )

    echo "=== [$_arch] Compiling Mode 1 (native) & Mode 2 (unmodified host Mach-O) probes ==="
    mkdir -p "$_sys/usr/local/bin"
    _common_flags="-arch $_ta --target=$_tr -O2 -Wall -Wextra -Werror $_extra_cflags --sysroot=$_sdk -mmacos-version-min=11.0 --ld-path=$TC/usr/bin/ld64 -L$_sdk/usr/lib/system -L$_sys/usr/lib -F$_sys/System/Library/Frameworks"

    "$TC/usr/bin/clang" $_common_flags -Wno-deprecated-declarations \
        -o "$_sys/usr/local/bin/HB-P8-ACCEL-3-probe" "$PROBE_SRC" \
        -framework Accelerate -lSystem -lm

    /usr/bin/clang -arch "$_ta" -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
        -mmacosx-version-min=11.0 \
        -framework Accelerate "$PROBE_SRC" \
        -o "$_sys/usr/local/bin/HB-P8-ACCEL-3-host-macho"

    chmod 755 \
        "$_sys/usr/local/bin/HB-P8-ACCEL-3-probe" \
        "$_sys/usr/local/bin/HB-P8-ACCEL-3-host-macho"

    echo "=== [$_arch] Binary, symbol, and ISA hygiene audit ==="
    _vimg="$_sys/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vImage.framework/Versions/A/vImage"
    _accel="$_sys/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate"
    _want_id="/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vImage.framework/Versions/A/vImage"

    [ -f "$_vimg" ] || { echo "FAIL [$_arch] missing $_vimg" >&2; exit 1; }

    _la=$(lipo -archs "$_vimg")
    [ "$_la" = "$_lipo_want" ] || { echo "FAIL [$_arch] lipo -archs $_vimg = $_la (want $_lipo_want)" >&2; exit 1; }

    _got_id=$(otool -D "$_vimg" | tail -n 1 | tr -d ' \r')
    [ "$_got_id" = "$_want_id" ] || { echo "FAIL [$_arch] otool -D = $_got_id (want $_want_id)" >&2; exit 1; }

    if otool -L "$_vimg" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath|third_party"; then
        echo "FAIL [$_arch] host/build/@rpath leak in $_vimg:" >&2
        otool -L "$_vimg" >&2
        exit 1
    fi

    # Verify Accelerate re-exports vImage with cur 627.1.1
    if ! otool -L "$_accel" | grep -q "vImage.framework/Versions/A/vImage.*current version 627.1.1"; then
        echo "FAIL [$_arch] Accelerate does not re-export vImage cur 627.1.1:" >&2
        otool -L "$_accel" >&2
        exit 1
    fi

    # Verify 0 leaked libyuv / internal symbols in nm -gU
    _non_vimg=$(nm -gU "$_vimg" 2>/dev/null | awk '{print $NF}' | grep -cvE '^_(vImage|kvImage_)' || true)
    if [ "$_non_vimg" != "0" ]; then
        echo "FAIL [$_arch] leaked non-vImage symbols in $_vimg ($_non_vimg):" >&2
        nm -gU "$_vimg" | awk '{print $NF}' | grep -vE '^_(vImage|kvImage_)' | head -n 20 >&2
        exit 1
    fi

    if [ "$_arch" = "amd64" ]; then
        if objdump -d "$_vimg" 2>/dev/null | grep -qE '%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|mov|xor|and|or|broadcast|perm|pshuf|cvtph2ps|cvtps2ph)'; then
            echo "FAIL [$_arch] AVX/AVX2/FMA/F16C instruction detected in $_vimg!" >&2
            exit 1
        fi
    fi

    _sym_cnt=$(nm -gU "$_vimg" 2>/dev/null | wc -l | tr -d ' ')
    echo "OK [$_arch] hygiene PASS: arch=$_la syms=$_sym_cnt non_vImage_leaks=0 otool_L_leaks=0"
}

stage_guest_cmds() {
    _root="$1"
    mkdir -p "$_root/usr/local/share"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-ACCEL-3-GUEST: Mode 1 -- EdenOS-compiled probe ==="
/usr/local/bin/HB-P8-ACCEL-3-probe
RC1=$?
echo "P8-ACCEL-3-GUEST native_rc=$RC1"
[ "$RC1" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P8-ACCEL-3-GUEST: Mode 2 -- UNMODIFIED HOST-COMPILED MACOS MACH-O ==="
/usr/local/bin/HB-P8-ACCEL-3-host-macho
RC2=$?
echo "P8-ACCEL-3-GUEST host_macho_rc=$RC2"
[ "$RC2" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-ACCEL-3-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-ACCEL-3-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-ACCEL-3-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

compare_guest_vs_host() {
    _arch="$1"
    _serial="$2"
    python3 - "$_arch" "$HOST_REF" "$_serial" << 'PYEOF'
import sys

arch, host_path, guest_path = sys.argv[1], sys.argv[2], sys.argv[3]

def parse_refs(path):
    runs = []
    cur = {}
    with open(path, "r", errors="replace") as f:
        for line in f:
            line = line.strip()
            if line.startswith("=== P8-ACCEL-3-GUEST: Mode "):
                if cur:
                    runs.append(cur)
                cur = {"_mode": line}
            elif line.startswith("REF "):
                parts = line.split()
                if len(parts) >= 4:
                    tol, name, cnt = parts[1], parts[2], int(parts[3])
                    vals = parts[4:4 + cnt]
                    cur[name] = (tol, vals)
    if cur:
        runs.append(cur)
    return runs

host_runs = parse_refs(host_path)
guest_runs = parse_refs(guest_path)
if not host_runs:
    print(f"FAIL [{arch}] no host REF lines found")
    sys.exit(1)
host = host_runs[0]

if len(guest_runs) < 2:
    print(f"FAIL [{arch}] expected 2 guest runs (Mode 1 + Mode 2), got {len(guest_runs)}")
    sys.exit(1)

fails = 0
for idx, grun in enumerate(guest_runs[:2], 1):
    mode_lbl = f"Mode{idx}"
    for name, (tol, hvals) in host.items():
        if name.startswith("_"):
            continue
        if name not in grun:
            print(f"FAIL [{arch} {mode_lbl}] missing check {name}")
            fails += 1
            continue
        _, gvals = grun[name]
        if len(gvals) != len(hvals):
            print(f"FAIL [{arch} {mode_lbl}] {name} length mismatch {len(gvals)} vs {len(hvals)}")
            fails += 1
            continue
        if tol == "FLT3":
            max_err = max(abs(float(a) - float(b)) for a, b in zip(hvals, gvals))
            if max_err > 1e-3:
                print(f"FAIL [{arch} {mode_lbl}] {name} max_err={max_err:.6f} > 1e-3")
                fails += 1
            else:
                print(f"PARITY-OK [{arch} {mode_lbl}] {name} max_err={max_err:.6f}")
        else:
            limit = 0 if tol == "EXACT" else int(tol.replace("LSB", ""))
            max_diff = max(abs(int(a) - int(b)) for a, b in zip(hvals, gvals))
            if max_diff > limit:
                print(f"FAIL [{arch} {mode_lbl}] {name} max_diff={max_diff} LSB > {limit} LSB")
                fails += 1
            else:
                print(f"PARITY-OK [{arch} {mode_lbl}] {name} max_diff={max_diff} LSB (<= {limit})")

if fails > 0:
    print(f"FAIL [{arch}] host-vs-guest parity failures={fails}")
    sys.exit(1)
print(f"OK [{arch}] ALL host-vs-guest parity checks passed (Mode 1 + Mode 2)")
PYEOF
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
            if "GATE-OK" in txt or "FAIL: P8-ACCEL-3-GUEST" in txt or "panic(" in txt:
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
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    grep -E "^(=== P8-ACCEL-3-GUEST|PASS |FAIL |SUMMARY |P8-ACCEL-3-GUEST)" "$_out/serial.log" || true
    compare_guest_vs_host "$_arch" "$_out/serial.log"
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-ACCEL-3-VIMAGE-GATE PASS ==="
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-ACCEL-3-VIMAGE-GATE-ALL-PASS"
