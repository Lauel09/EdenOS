#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P0-LIVE-2-o2font-gate.sh -- Host + Dual-arch (arm64 HVF + amd64 TCG Penryn)
# verification gate for P0-LIVE-2 (Inter variable-font matching & wght axis),
# P0-LIVE-9 (ASCII digits '0'..'9' glyph/advance/bitmap integrity), and
# P2-LIVE-1 (proportional space ' ' advance).
#
# Usage:
#   sh tools/tests/HB-P0-LIVE-2-o2font-gate.sh [--arch arm64|amd64|both]
set -eu
BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX=$(HOME="${HOME:-/tmp}" brew --prefix 2>/dev/null || true)
elif [ -x /opt/homebrew/bin/brew ]; then # probe
    BREW_PREFIX=$(HOME="${HOME:-/tmp}" /opt/homebrew/bin/brew --prefix 2>/dev/null || true)
elif [ -x /usr/local/bin/brew ]; then # probe
    BREW_PREFIX=$(HOME="${HOME:-/tmp}" /usr/local/bin/brew --prefix 2>/dev/null || true)
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}$PATH:/usr/local/bin"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
export CCACHE_DIR="$BUILD/ccache"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P0-live2}"
mkdir -p "$OUT_BASE" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P0-live2 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

echo "=== [host] Running macOS CoreGraphics sanity probe ==="
/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations \
    -framework Foundation -framework CoreGraphics \
    -o "$OUT_BASE/host-probe" \
    "$ROOT/tools/tests/HB-P0-LIVE-2-o2font-gate.m"
"$OUT_BASE/host-probe"

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; _ep=""
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"
        _sys="$BUILD/sysroot-amd64"; _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"; _ep="$ROOT/out/amd64-bringup/bin"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -Wno-incompatible-sysroot"
    fi

    if [ "${SKIP_FW_BUILD:-0}" != "1" ]; then
        echo "=== [$_arch] Building Onyx2D and CoreGraphics ==="
        mkdir -p "$OUT_BASE/$_arch"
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
        ) > "$OUT_BASE/$_arch/build.log" 2>&1 || { tail -n 60 "$OUT_BASE/$_arch/build.log" >&2; exit 1; }
    fi

    echo "=== [$_arch] Building P0-LIVE-2 O2Font probe ==="
    mkdir -p "$_sys/usr/local/bin"
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall \
        -Wno-nullability-completeness \
        -DP0_LIVE_2_TEST_INTERNALS \
        $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -o "$_sys/usr/local/bin/HB-P0-LIVE-2-o2font-probe" \
        "$ROOT/tools/tests/HB-P0-LIVE-2-o2font-gate.m" \
        -framework Foundation -framework CoreGraphics -framework Onyx2D -framework CoreFoundation \
        -lobjc -lSystem -lpthread -lm
    chmod 755 "$_sys/usr/local/bin/HB-P0-LIVE-2-o2font-probe"

    echo "=== [$_arch] Binary & AVX hygiene check ==="
    _o2="$_sys/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D"
    _cg="$_sys/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    _probe="$_sys/usr/local/bin/HB-P0-LIVE-2-o2font-probe"

    sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_cg"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_probe"
    if [ "$_arch" = "arm64" ]; then
        sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_o2"
    else
        # Check Onyx2D excluding prebuilt CPUID-gated libjpeg-turbo _jsimd_*_avx2* routines
        _avx_o2=$(objdump -d "$_o2" | awk -F'\t' '/^[0-9a-f]+ <.*>:/ {sym=$0} NF>=2 && ($2 ~ /^(v[a-z0-9]+|vfmadd|vfmsub|vfnmadd|vfnmsub|vcvtph2ps|vcvtps2ph)([ \t]|$)/ || $3 ~ /%[yz]mm/) {if (sym !~ /_jsimd_.*avx2/) c++} END {print c+0}')
        if [ "$_avx_o2" -ne 0 ]; then
            echo "FAIL [amd64] non-jsimd AVX/AVX2/FMA instructions in $_o2 (count=$_avx_o2)" >&2
            exit 1
        fi
        echo "OK [amd64] $_o2: 0 non-jsimd AVX/AVX2/FMA instructions"
        for objf in \
            "$_obj$ROOT/Frameworks/Onyx2D/O2Font_freetype.o" \
            "$_obj$ROOT/Frameworks/Onyx2D/O2Font.o"; do
            if [ ! -f "$objf" ]; then
                echo "FAIL [amd64] missing expected object $objf" >&2
                exit 1
            fi
            _avx_o=$(objdump -d "$objf" | awk -F'\t' 'NF>=2 && ($2 ~ /^(v[a-z0-9]+|vfmadd|vfmsub|vfnmadd|vfnmsub|vcvtph2ps|vcvtps2ph)([ \t]|$)/ || $3 ~ /%[yz]mm/) {c++} END {print c+0}')
            if [ "$_avx_o" -ne 0 ]; then
                echo "FAIL [amd64] AVX/AVX2/FMA/F16C instructions found in $objf (count=$_avx_o)" >&2
                exit 1
            fi
            echo "OK [amd64] $objf: 0 AVX/AVX2/FMA instructions"
        done
    fi
}

stage_guest_cmds() {
    _sys="$1"
    _arch="$2"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << GUEST
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P0-LIVE-2-GUEST [$_arch]: Running O2Font variable-font & digit/space probe ==="
/usr/local/bin/HB-P0-LIVE-2-o2font-probe > /tmp/p0-live-2.log 2>&1
PROBE_RC=\$?
cat /tmp/p0-live-2.log
echo "P0-LIVE-2-GUEST probe_rc=\$PROBE_RC"
[ "\$PROBE_RC" -eq 0 ] || FAILS=\$((FAILS + 1))

WARN_CNT=\$(grep -c "O2Font: no exact match" /tmp/p0-live-2.log 2>/dev/null || true)
echo "P0-LIVE-2-GUEST no_exact_match_warnings=\$WARN_CNT"
[ "\$WARN_CNT" = "0" ] || FAILS=\$((FAILS + 1))

CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P0-LIVE-2-GUEST crash_corpses=\$CORPSES"
[ "\$CORPSES" = "0" ] || FAILS=\$((FAILS + 1))

echo "P0-LIVE-2-GUEST FAILS=\$FAILS"
if [ "\$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P0-LIVE-2-GUEST FAILS=\$FAILS"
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

    if [ "$_arch" = "arm64" ]; then
        _qname="qemu-system-aarch64"; _fwname="edk2-aarch64-code.fd"
    else
        _qname="qemu-system-x86_64"; _fwname="edk2-x86_64-code.fd"
    fi
    _qbin=$(command -v "$_qname" 2>/dev/null || true)
    if [ -z "$_qbin" ]; then
        for _d in ${BREW_PREFIX:+"$BREW_PREFIX/bin"} /usr/local/bin /usr/bin; do
            [ -x "$_d/$_qname" ] && _qbin="$_d/$_qname" && break
        done
    fi
    [ -n "$_qbin" ] || { echo "FAIL: $_qname not found" >&2; exit 1; }
    _edk2_fw=""
    for _d in ${BREW_PREFIX:+"$BREW_PREFIX/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        [ -f "$_d/$_fwname" ] && _edk2_fw="$_d/$_fwname" && break
    done
    [ -n "$_edk2_fw" ] || { echo "FAIL: $_fwname not found" >&2; exit 1; }

    echo "=== [$_arch] Cold-booting QEMU ==="
    python3 - "$_arch" "$_out" "$_qbin" "$_edk2_fw" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out, qbin, edk2_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        qbin, "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", edk2_fw,
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        qbin, "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={edk2_fw}",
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
            if "GATE-OK" in txt or "FAIL: P0-LIVE-2-GUEST" in txt or "panic(" in txt:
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
    grep -E "^(PASS |FAIL |SUMMARY |P0-LIVE-2-GUEST)" "$_out/serial.log" || true
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P0-LIVE-2-O2FONT-GATE PASS ==="
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P0-LIVE-2-O2FONT-GATE-ALL-PASS"
