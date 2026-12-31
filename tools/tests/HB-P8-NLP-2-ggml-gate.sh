#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-NLP-2-ggml-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) verification gate for P8-NLP-2:
#   - Shared /usr/lib/libggml-base.dylib + /usr/lib/libggml.dylib
#   - Dynamic backend plugins in single canonical /usr/lib/ggml/:
#       libggml-cpu.dylib, libggml-blas.dylib, libggml-vulkan.dylib
#   - Strict binary hygiene: lipo -archs, otool -D, otool -L (zero host/Homebrew/@rpath leaks),
#     and amd64 objdump -d check (0 AVX/AVX2/FMA instructions)
#   - Host macOS reference probe run (CPU + BLAS)
#   - EdenOS arm64 (QEMU HVF) and amd64 (QEMU TCG) guest boot & probe runs (FAILS=0, 0 panics, 0 corpses, 0 SIGILL)
#
# Usage:
#   sh tools/tests/HB-P8-NLP-2-ggml-gate.sh [--arch arm64|amd64|both] [--rebuild]
set -eu
export PATH="$PATH:/opt/homebrew/bin:/usr/local/bin"

ARCH_MODE="both"
REBUILD=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --rebuild) REBUILD=1; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--rebuild]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-nlp2}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-NLP-2-ggml-probe.c"
GGML_SRC="$ROOT/Libraries/ggml/upstream"
mkdir -p "$OUT_BASE" "$COORD"

export CCACHE_DIR="$BUILD/ccache"
mkdir -p "$CCACHE_DIR"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-nlp2 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

# AI build/test artifacts go into a private copy-on-write sysroot slot, never
# the shared sysroot, so running this gate cannot leak ggml into a later image.
SLOT_ID="${GATE_SLOT_ID:-p8-nlp2}"
SLOT_SYSROOT_ARM64=""
SLOT_SYSROOT_AMD64=""

slot_sysroot() {
    _arch="$1"
    case "$_arch" in
        arm64) [ -z "$SLOT_SYSROOT_ARM64" ] || { echo "$SLOT_SYSROOT_ARM64"; return 0; } ;;
        amd64) [ -z "$SLOT_SYSROOT_AMD64" ] || { echo "$SLOT_SYSROOT_AMD64"; return 0; } ;;
    esac
    sh "$ROOT/tools/fleet/slot-sysroot.sh" create "$SLOT_ID-$_arch" "$_arch" >/dev/null
    _p=$(sh "$ROOT/tools/fleet/slot-sysroot.sh" path "$SLOT_ID-$_arch" "$_arch")
    case "$_arch" in
        arm64) SLOT_SYSROOT_ARM64="$_p" ;;
        amd64) SLOT_SYSROOT_AMD64="$_p" ;;
    esac
    echo "$_p"
}

cleanup_slots() {
    for _arch in arm64 amd64; do
        sh "$ROOT/tools/fleet/slot-sysroot.sh" clean "$SLOT_ID-$_arch" "$_arch" >/dev/null 2>&1 || true
    done
}

run_host_reference() {
    echo "=== [host] Building native macOS reference ggml (CPU + BLAS) & running probe ==="
    _hbuild="$OUT_BASE/host-ggml-build"
    if [ "$REBUILD" -eq 1 ] || [ ! -f "$_hbuild/src/libggml.dylib" ]; then
        /opt/homebrew/bin/cmake -S "$GGML_SRC" -B "$_hbuild" -G Ninja \
            -DCMAKE_MAKE_PROGRAM=/opt/homebrew/bin/ninja \
            -DCMAKE_C_COMPILER=/usr/bin/clang \
            -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
            -DCMAKE_C_COMPILER_LAUNCHER=/opt/homebrew/bin/ccache \
            -DCMAKE_CXX_COMPILER_LAUNCHER=/opt/homebrew/bin/ccache \
            -DCMAKE_BUILD_TYPE=Release \
            -DBUILD_SHARED_LIBS=ON \
            -DGGML_BACKEND_DL=ON \
            -DGGML_CPU=ON \
            -DGGML_ACCELERATE=OFF \
            -DGGML_BLAS=ON \
            -DGGML_BLAS_VENDOR=Apple \
            -DGGML_VULKAN=OFF \
            -DGGML_METAL=OFF \
            -DGGML_OPENMP=OFF \
            -DGGML_CCACHE=OFF \
            -DGGML_BUILD_TESTS=OFF \
            -DGGML_BUILD_EXAMPLES=OFF > "$OUT_BASE/host-cmake.log" 2>&1
        /opt/homebrew/bin/cmake --build "$_hbuild" -j "$(sysctl -n hw.ncpu 2>/dev/null || echo 8)" > "$OUT_BASE/host-build.log" 2>&1
    fi

    /usr/bin/clang -O2 -Wall -Wextra \
        -I"$GGML_SRC/include" \
        "$PROBE_SRC" \
        -L"$_hbuild/src" -lggml -lggml-base -lm \
        -Wl,-rpath,"$_hbuild/src" \
        -o "$OUT_BASE/host-probe"

    GGML_PROBE_BACKEND_DIR="$_hbuild/bin" "$OUT_BASE/host-probe" | tee "$OUT_BASE/host-probe.log"
    if ! grep -q "FAILS=0" "$OUT_BASE/host-probe.log"; then
        echo "FAIL [host] reference probe failed" >&2
        exit 1
    fi
    echo "=== [host] Reference probe PASS ==="
}

audit_and_compile_probe() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="arm64-apple-darwin21"; _lipo_want="arm64"
        _sys="$(slot_sysroot arm64)"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin21"; _lipo_want="x86_64"
        _sys="$(slot_sysroot amd64)"
        _sdk="$ROOT/out/amd64-sdk"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -Wno-incompatible-sysroot"
    fi

    if [ "$REBUILD" -eq 1 ] \
        || [ ! -f "$_sys/usr/lib/libggml.dylib" ] \
        || [ ! -f "$_sys/usr/lib/libggml-base.dylib" ] \
        || [ ! -f "$_sys/usr/lib/ggml/libggml-cpu.dylib" ] \
        || [ ! -f "$_sys/usr/lib/ggml/libggml-blas.dylib" ] \
        || [ ! -f "$_sys/usr/lib/ggml/libggml-vulkan.dylib" ]; then
        echo "=== [$_arch] Building & staging ggml via tools/build-ggml.sh ==="
        bash "$ROOT/tools/build-ggml.sh" --arch "$_arch" --sysroot "$_sys"
    fi

    echo "=== [$_arch] Auditing staged ggml dylibs + headers + CMake/pkg-config ==="
    for pair in \
        "$_sys/usr/lib/libggml-base.dylib:/usr/lib/libggml-base.dylib" \
        "$_sys/usr/lib/libggml.dylib:/usr/lib/libggml.dylib" \
        "$_sys/usr/lib/ggml/libggml-cpu.dylib:/usr/lib/ggml/libggml-cpu.dylib" \
        "$_sys/usr/lib/ggml/libggml-blas.dylib:/usr/lib/ggml/libggml-blas.dylib" \
        "$_sys/usr/lib/ggml/libggml-vulkan.dylib:/usr/lib/ggml/libggml-vulkan.dylib"; do
        _f="${pair%%:*}"
        _want="${pair#*:}"
        if [ ! -f "$_f" ]; then
            echo "FAIL [$_arch] missing $_f" >&2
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
        if otool -L "$_f" | tail -n +2 | grep -Eq '(/opt/homebrew|/usr/local|/Users/|@rpath|[[:space:]]/Library/)'; then
            echo "FAIL [$_arch] host/Homebrew/@rpath leak in $_f:" >&2
            otool -L "$_f" >&2
            exit 1
        fi
    done

    for req in \
        "$_sys/usr/include/ggml.h" \
        "$_sys/usr/include/ggml-backend.h" \
        "$_sys/usr/include/ggml-alloc.h" \
        "$_sys/usr/include/ggml-cpu.h" \
        "$_sys/usr/include/ggml-blas.h" \
        "$_sys/usr/include/ggml-vulkan.h" \
        "$_sys/usr/lib/cmake/ggml/ggml-config.cmake" \
        "$_sys/usr/lib/cmake/ggml/ggml-targets.cmake" \
        "$_sys/usr/lib/pkgconfig/ggml.pc"; do
        if [ ! -f "$req" ]; then
            echo "FAIL [$_arch] missing required file: $req" >&2
            exit 1
        fi
    done

    if [ "$_arch" = "amd64" ]; then
        _objdump="$TC/usr/bin/llvm-objdump"
        [ -x "$_objdump" ] || _objdump="/usr/bin/objdump"
        _avx=$("$_objdump" -d "$_sys/usr/lib/ggml/libggml-cpu.dylib" | grep -Eic '(%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|fnmadd|fnmsub|mova|movu|movd|movq|broadcast|zeroupper|insert|extract|perm|shuf|cvt|pxor|por|pand|padd|pmul|dp|sqrt|max|min|cmp|blend|gather|maskmov))' || true)
        echo "OK [amd64] libggml-cpu.dylib AVX/AVX2/FMA instruction count: $_avx"
        if [ "$_avx" -ne 0 ]; then
            echo "FAIL [amd64] found $_avx AVX/AVX2/FMA instructions in libggml-cpu.dylib!" >&2
            exit 1
        fi
    fi

    echo "=== [$_arch] Cross-compiling HB-P8-NLP-2-ggml-probe ==="
    _probe_out="$OUT_BASE/HB-P8-NLP-2-ggml-probe-$_arch"
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wextra \
        $_extra_cflags \
        --sysroot="$_sdk" -isysroot "$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -isystem "$_sys/usr/include" -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -Wl,-syslibroot,"$_sdk" -Wl,-L"$_sys/usr/lib" -Wl,-search_paths_first \
        "$PROBE_SRC" -lggml -lggml-base -lm -lSystem \
        -o "$_probe_out"
    chmod 755 "$_probe_out"

    _pla=$(lipo -archs "$_probe_out")
    if [ "$_pla" != "$_lipo_want" ]; then
        echo "FAIL [$_arch] probe arch=$_pla (want $_lipo_want)" >&2
        exit 1
    fi
    if otool -L "$_probe_out" | tail -n +2 | grep -Eq '(/opt/homebrew|/usr/local|/Users/|@rpath|[[:space:]]/Library/)'; then
        echo "FAIL [$_arch] host/@rpath leak in probe:" >&2
        otool -L "$_probe_out" >&2
        exit 1
    fi
    echo "OK [$_arch] probe compiled cleanly (arch=$_pla)"
}

stage_guest_cmds() {
    _root="$1"
    _arch="$2"
    mkdir -p "$_root/usr/local/bin" "$_root/usr/local/share"
    cp -f "$OUT_BASE/HB-P8-NLP-2-ggml-probe-$_arch" "$_root/usr/local/bin/HB-P8-NLP-2-ggml-probe"
    chmod 755 "$_root/usr/local/bin/HB-P8-NLP-2-ggml-probe"

    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-NLP-2-GUEST: Running /usr/local/bin/HB-P8-NLP-2-ggml-probe ==="
/usr/local/bin/HB-P8-NLP-2-ggml-probe
RC=$?
echo "P8-NLP-2-GUEST probe_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-NLP-2-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-NLP-2-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-NLP-2-GUEST FAILS=$FAILS"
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
        _sys="$(slot_sysroot arm64)"; _mka="arm64"
    else
        _sys="$(slot_sysroot amd64)"; _mka="x86_64"
    fi

    acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage" "$_arch"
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
            if "GATE-OK" in txt or "FAIL: P8-NLP-2-GUEST" in txt or "panic(" in txt:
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
    if grep -qiE "Illegal instruction|SIGILL" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] SIGILL detected in $_out/serial.log" >&2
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

    echo "=== [$_arch] Guest Probe Output ==="
    grep -E "^(=== |ggml version:|Registered |  backend\[|  device\[|PASS:|FAIL:|INFO:|FAILS=|P8-NLP-2-GUEST|GATE-OK)" "$_out/serial.log" || true

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-NLP-2-GGML-GATE PASS ==="
}

run_host_reference
[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && audit_and_compile_probe arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && audit_and_compile_probe amd64
[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
cleanup_slots
echo "HB-P8-NLP-2-GGML-GATE-ALL-PASS"
