#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-ACCEL-2-vdsp-vforce-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-ACCEL-2:
#   - libvDSP.dylib (thread-safe zero-malloc FFT, DFT non-pow2, biquad/biquadm, conv, windows, vector ops)
#   - libvMisc.dylib (vForce backed by SLEEF BSL-1.0, <= 1.5 ULP, Fortran aliases, 0 leaked _Sleef_* syms)
#   - libLinearAlgebra.dylib (OpenBLAS-backed la_* APIs)
#   - libSparse.dylib & libSparseBLAS.dylib (Eigen 3.4.0 MPL-2.0, 0 leaked Eigen syms)
#   - libQuadrature.dylib (adaptive Gauss-Kronrod QNG/QAG/QAGS)
#   - Unmodified host-compiled macOS Mach-O binary (-framework Accelerate) running in both guests
#
# Usage:
#   sh tools/tests/HB-P8-ACCEL-2-vdsp-vforce-gate.sh [--arch arm64|amd64|both]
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-accel2}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-ACCEL-2-vdsp-vforce-probe.c"
HOST_REF="$ROOT/tools/tests/HB-P8-ACCEL-2-host-ref.txt"
mkdir -p "$OUT_BASE" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-accel2 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

echo "=== [host] Compiling & running macOS Apple Accelerate reference probe ==="
/usr/bin/clang -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -framework Accelerate -lpthread "$PROBE_SRC" -o "$OUT_BASE/host-probe"

{
    echo "# Host macOS Accelerate.framework P8-ACCEL-2 reference output"
    echo "# Host: $(uname -srm) / $(sw_vers -productName) $(sw_vers -productVersion)"
    echo ""
    "$OUT_BASE/host-probe"
} | tee "$HOST_REF"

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

    _deps_dir="$BUILD/third_party/accelerate-deps-$_arch"
    if [ "${FORCE_UPSTREAM:-0}" = "1" ] || [ ! -f "$_deps_dir/lib/libsleef.a" ] || [ ! -d "$_deps_dir/include/eigen3/Eigen" ]; then
        echo "=== [$_arch] Building SLEEF + staging Eigen 3.4.0 ==="
        bash "$ROOT/tools/build-accelerate-deps.sh" --arch "$_arch"
    fi

    echo "=== [$_arch] Building Accelerate.framework (P8-ACCEL-2 sub-libraries) ==="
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

    echo "=== [$_arch] Compiling EdenOS-native probe & unmodified host-compiled Mach-O ==="
    mkdir -p "$_sys/usr/local/bin"
    _common_flags="-arch $_ta --target=$_tr -O2 -Wall -Wextra -Werror $_extra_cflags --sysroot=$_sdk -mmacos-version-min=11.0 --ld-path=$TC/usr/bin/ld64 -L$_sdk/usr/lib/system -L$_sys/usr/lib -F$_sys/System/Library/Frameworks"

    "$TC/usr/bin/clang" $_common_flags -Wno-deprecated-declarations \
        -o "$_sys/usr/local/bin/HB-P8-ACCEL-2-probe" "$PROBE_SRC" \
        -framework Accelerate -lpthread -lSystem -lm

    /usr/bin/clang -arch "$_ta" -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
        -mmacosx-version-min=11.0 \
        -framework Accelerate -lpthread "$PROBE_SRC" \
        -o "$_sys/usr/local/bin/HB-P8-ACCEL-2-host-macho"

    chmod 755 \
        "$_sys/usr/local/bin/HB-P8-ACCEL-2-probe" \
        "$_sys/usr/local/bin/HB-P8-ACCEL-2-host-macho"

    echo "=== [$_arch] Binary, symbol, and ISA hygiene audit ==="
    _veclib_base="$_sys/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A"

    for lib in libvDSP.dylib libvMisc.dylib libLinearAlgebra.dylib libSparse.dylib libSparseBLAS.dylib libQuadrature.dylib; do
        _f="$_veclib_base/$lib"
        _want="/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A/$lib"
        [ -f "$_f" ] || { echo "FAIL [$_arch] missing $_f" >&2; exit 1; }

        _la=$(lipo -archs "$_f")
        [ "$_la" = "$_lipo_want" ] || { echo "FAIL [$_arch] lipo -archs $_f = $_la (want $_lipo_want)" >&2; exit 1; }

        _got=$(otool -D "$_f" | tail -n 1 | tr -d ' \r')
        [ "$_got" = "$_want" ] || { echo "FAIL [$_arch] otool -D $_f = $_got (want $_want)" >&2; exit 1; }

        if otool -L "$_f" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath|third_party"; then
            echo "FAIL [$_arch] host/build/@rpath leak in $_f:" >&2
            otool -L "$_f" >&2
            exit 1
        fi

        if [ "$_arch" = "amd64" ]; then
            if otool -tV "$_f" 2>/dev/null | grep -qE '%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|mov|xor|and|or|broadcast|perm|pshuf)'; then
                echo "FAIL [$_arch] AVX/AVX2/FMA instruction detected in $_f!" >&2
                exit 1
            fi
        fi
    done

    # Zero leaked _Sleef_* symbols in libvMisc.dylib
    _sleef_leaks=$(nm -gU "$_veclib_base/libvMisc.dylib" 2>/dev/null | grep -cE 'Sleef_' || true)
    if [ "$_sleef_leaks" != "0" ]; then
        echo "FAIL [$_arch] leaked Sleef symbols in libvMisc.dylib: $_sleef_leaks" >&2
        exit 1
    fi

    # Zero leaked Eigen symbols in libSparse.dylib and libSparseBLAS.dylib
    for slib in libSparse.dylib libSparseBLAS.dylib; do
        _eigen_leaks=$(nm -gU "$_veclib_base/$slib" 2>/dev/null | grep -cE 'Eigen' || true)
        if [ "$_eigen_leaks" != "0" ]; then
            echo "FAIL [$_arch] leaked Eigen symbols in $slib: $_eigen_leaks" >&2
            exit 1
        fi
    done

    echo "OK [$_arch] binary/symbol/ISA hygiene verified (6 dylibs, 0 leaks, 0 Sleef/Eigen leaks)"
}

stage_guest_cmds() {
    _root="$1"
    mkdir -p "$_root/usr/local/share"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-ACCEL-2-GUEST: Mode 1 -- EdenOS-compiled probe ==="
/usr/local/bin/HB-P8-ACCEL-2-probe
RC1=$?
echo "P8-ACCEL-2-GUEST native_rc=$RC1"
[ "$RC1" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P8-ACCEL-2-GUEST: Mode 2 -- UNMODIFIED HOST-COMPILED MACOS MACH-O ==="
/usr/local/bin/HB-P8-ACCEL-2-host-macho
RC2=$?
echo "P8-ACCEL-2-GUEST host_macho_rc=$RC2"
[ "$RC2" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-ACCEL-2-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-ACCEL-2-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-ACCEL-2-GUEST FAILS=$FAILS"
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
            if "GATE-OK" in txt or "FAIL: P8-ACCEL-2-GUEST" in txt or "panic(" in txt:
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
    grep -E "^(=== P8-ACCEL-2-GUEST|PASS |FAIL |SUMMARY |P8-ACCEL-2-GUEST)" "$_out/serial.log" || true
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-ACCEL-2-VDSP-VFORCE-GATE PASS ==="
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-ACCEL-2-VDSP-VFORCE-GATE-ALL-PASS"
