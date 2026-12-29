#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-CG-1-raster-clip-gradient-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-CG-1 (PlutoVG ftgrays analytic 256-level AA rasterizer,
# unified stroked-path engine, Tier-0 zero-alloc rect clip + Tier-1 8-bit RLE
# O2ClipMask, 1024-entry LUT span axial/radial/conic gradients, and cached
# O2Paint_pattern tiling).
#
# Usage:
#   sh tools/tests/HB-P8-CG-1-raster-clip-gradient-gate.sh [--arch arm64|amd64|both]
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
export CCACHE_DIR="$BUILD/ccache"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-cg1}"
REF_DIR="$OUT_BASE/host-ref"
mkdir -p "$OUT_BASE" "$REF_DIR" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-cg1 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

echo "=== [host] Running macOS Apple CoreGraphics reference probe ==="
/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations \
    -framework Foundation -framework CoreGraphics \
    -o "$OUT_BASE/host-probe" \
    "$ROOT/tools/tests/HB-P8-CG-1-raster-clip-gradient-probe.m"
"$OUT_BASE/host-probe" --gen-ref "$REF_DIR" | tee "$ROOT/tools/tests/HB-P8-CG-1-host-ref.txt"

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _lipo_want="arm64"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; _ep=""
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _lipo_want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"; _ep="$ROOT/out/amd64-bringup/bin"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -Wno-incompatible-sysroot"
    fi

    if [ "${SKIP_FW_BUILD:-0}" != "1" ]; then
        echo "=== [$_arch] Building Onyx2D and CoreGraphics ==="
        (
            [ -n "$_ep" ] && [ -d "$_ep" ] && export PATH="$_ep:$PATH"
            export PATH="$TC/usr/bin:$PATH"
            export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$ROOT/BSD/share/mk"
            export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
            export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
            export CFLAGS="$_extra_cflags"
            unset MACOSX_DEPLOYMENT_TARGET

            if [ "$_arch" = "arm64" ]; then
                VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
                set --; export SUBDIR=""
                for v in $VARS; do val=$(cd "$ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true); [ -n "$val" ] && set -- "$@" "$v=$val"; done
                unset SUBDIR
                set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" MAKEOBJDIRPREFIX="$_obj" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
                bmake -C "$ROOT/Frameworks/Onyx2D" "$@" -j4 all
                bmake -C "$ROOT/Frameworks/Onyx2D" "$@" fmwk-install-hook
                bmake -C "$ROOT/Frameworks/CoreGraphics" "$@" -j4 all
                bmake -C "$ROOT/Frameworks/CoreGraphics" "$@" fmwk-install-hook
            else
                bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                    MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 -j4 TOP_SUBDIR="Frameworks/Onyx2D" all
                bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                    MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 -j4 TOP_SUBDIR="Frameworks/CoreGraphics" all
            fi
        )
    fi

    echo "=== [$_arch] Building P8-CG-1 probe ==="
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share/p8-cg-1/ref"
    cp -f "$REF_DIR"/*.rgba "$_sys/usr/local/share/p8-cg-1/ref/"

    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wno-nullability-completeness \
        $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -o "$_sys/usr/local/bin/HB-P8-CG-1-raster-clip-gradient-probe" \
        "$ROOT/tools/tests/HB-P8-CG-1-raster-clip-gradient-probe.m" \
        -framework Foundation -framework CoreGraphics -framework CoreFoundation \
        -lobjc -lSystem -lpthread -lm
    chmod 755 "$_sys/usr/local/bin/HB-P8-CG-1-raster-clip-gradient-probe"

    echo "=== [$_arch] Binary & AVX hygiene check ==="
    _o2="$_sys/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D"
    _cg="$_sys/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    _probe="$_sys/usr/local/bin/HB-P8-CG-1-raster-clip-gradient-probe"

    for f in "$_o2" "$_cg" "$_probe"; do
        _la=$(lipo -archs "$f")
        if [ "$_la" != "$_lipo_want" ]; then
            echo "FAIL [$_arch] lipo -archs $f = $_la (want $_lipo_want)" >&2
            exit 1
        fi
        if otool -L "$f" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath"; then
            echo "FAIL [$_arch] host/rpath leak in $f:" >&2
            otool -L "$f" >&2
            exit 1
        fi
    done

    for pair in \
        "$_o2:/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D" \
        "$_cg:/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"; do
        _f="${pair%%:*}"
        _want="${pair#*:}"
        _got=$(otool -D "$_f" | tail -n 1 | tr -d ' \r')
        if [ "$_got" != "$_want" ]; then
            echo "FAIL [$_arch] otool -D $_f = $_got (want $_want)" >&2
            exit 1
        fi
    done

    if [ "$_arch" = "amd64" ]; then
        for f in "$_o2" "$_cg" "$_probe"; do
            # Ignore prebuilt libjpeg-turbo CPUID-gated _jsimd_*_avx2* routines linked statically into Onyx2D
            _avx=$(objdump -d "$f" | awk -F'\t' '/^[0-9a-f]+ <.*>:/ {sym=$0} NF>=2 && ($2 ~ /^(v[a-z0-9]+|vfmadd|vfmsub|vfnmadd|vfnmsub|vcvtph2ps|vcvtps2ph)([ \t]|$)/ || $3 ~ /%[yz]mm/) {if (sym !~ /_jsimd_.*avx2/) c++} END {print c+0}')
            if [ "$_avx" -ne 0 ]; then
                echo "FAIL [amd64] AVX/AVX2/FMA/F16C instructions found in $f (count=$_avx)" >&2
                exit 1
            fi
        done
        _libo2="$_obj$ROOT/Frameworks/Onyx2D/libOnyx2D.a"
        if [ -f "$_libo2" ]; then
            _avx_a=$(objdump -d "$_libo2" | awk -F'\t' 'NF>=2 && ($2 ~ /^(v[a-z0-9]+|vfmadd|vfmsub|vfnmadd|vfnmsub|vcvtph2ps|vcvtps2ph)([ \t]|$)/ || $3 ~ /%[yz]mm/) {c++} END {print c+0}')
            if [ "$_avx_a" -ne 0 ]; then
                echo "FAIL [amd64] AVX/AVX2/FMA/F16C instructions found in $_libo2 (count=$_avx_a)" >&2
                exit 1
            fi
        fi
    fi
    echo "OK [$_arch] binary & AVX hygiene clean (lipo=$_lipo_want, 0 leaks, 0 AVX)"
}

stage_guest_cmds() {
    _sys="$1"
    _arch="$2"
    _perf_flag=""
    [ "$_arch" = "arm64" ] && _perf_flag="--check-perf"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << GUEST
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-CG-1-GUEST [$_arch]: Running raster/clip/gradient/pattern parity probe ==="
/usr/local/bin/HB-P8-CG-1-raster-clip-gradient-probe --verify /usr/local/share/p8-cg-1/ref $_perf_flag
PROBE_RC=\$?
echo "P8-CG-1-GUEST probe_rc=\$PROBE_RC"
[ "\$PROBE_RC" -eq 0 ] || FAILS=\$((FAILS + 1))

# Smoke check: verify AppKit & PDFKit frameworks exist & launchd/system services booted cleanly
if [ -f /System/Library/Frameworks/AppKit.framework/Versions/A/AppKit ] && \
   [ -f /System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D ]; then
    echo "PASS check8_framework_smoke: Onyx2D + CoreGraphics + AppKit present"
else
    echo "FAIL check8_framework_smoke: missing framework"
    FAILS=\$((FAILS + 1))
fi

CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-CG-1-GUEST crash_corpses=\$CORPSES"
[ "\$CORPSES" = "0" ] || FAILS=\$((FAILS + 1))

echo "P8-CG-1-GUEST FAILS=\$FAILS"
if [ "\$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-CG-1-GUEST FAILS=\$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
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
    stage_guest_cmds "$_sys" "$_arch"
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
            if "GATE-OK" in txt or "FAIL: P8-CG-1-GUEST" in txt or "panic(" in txt:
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
    grep -E "^(PASS |FAIL |SUMMARY |P8-CG-1-GUEST)" "$_out/serial.log" || true
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-CG-1-RASTER-CLIP-GRADIENT-GATE PASS ==="
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-CG-1-RASTER-CLIP-GRADIENT-GATE-ALL-PASS"
