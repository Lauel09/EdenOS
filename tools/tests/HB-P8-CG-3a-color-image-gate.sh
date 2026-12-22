#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-CG-3a-color-image-gate.sh -- Differential parity verification gate for
# P8-CG-3a (O2ColorTransformCache 3-tier lcms2 + sRGB<->Display P3 + ICC/CMYK
# deltaE2000 < 1.0, and 6 O2Image pixel & bounds bug fixes).
#
# Usage:
#   sh tools/tests/HB-P8-CG-3a-color-image-gate.sh [--arch arm64|amd64|both]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P8-CG-3a-color-image" "$@"

ROOT="$GATE_ROOT"
BUILD="$GATE_BUILD"
TC="$GATE_TC"
OUT_BASE="$GATE_OUT"
REF_DIR="$OUT_BASE/host-ref"
mkdir -p "$OUT_BASE" "$REF_DIR"

echo "=== [host] Running macOS Apple CoreGraphics reference probe ==="
/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations -Wno-enum-conversion \
    -framework Foundation -framework CoreGraphics \
    -o "$OUT_BASE/host-probe" \
    "$ROOT/tools/tests/HB-P8-CG-3a-color-image-gate.m"
"$OUT_BASE/host-probe" --gen-ref "$REF_DIR" | tee "$OUT_BASE/host-ref.txt"

build_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _tr="$EDEN_TRIPLE"
    _sys="$EDEN_SYSROOT"
    _sdk="$EDEN_SDK"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _obj="$BUILD/out/arm64-obj"
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _ep=""
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"
        _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"
        _ep="$ROOT/out/amd64-bringup/bin"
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

    echo "=== [$_arch] Building P8-CG-3a probe ==="
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share/p8-cg-3a/ref"
    cp -f "$REF_DIR"/*.rgba "$REF_DIR"/*.icc "$_sys/usr/local/share/p8-cg-3a/ref/"

    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall \
        -Wno-nullability-completeness -Wno-enum-conversion \
        -DP8_CG_3A_TEST_INTERNALS \
        $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -o "$_sys/usr/local/bin/HB-P8-CG-3a-color-image-probe" \
        "$ROOT/tools/tests/HB-P8-CG-3a-color-image-gate.m" \
        -framework Foundation -framework CoreGraphics -framework Onyx2D -framework CoreFoundation \
        -lobjc -lSystem -lpthread -lm
    chmod 755 "$_sys/usr/local/bin/HB-P8-CG-3a-color-image-probe"

    echo "=== [$_arch] Binary & AVX hygiene check ==="
    _cg="$_sys/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    _probe="$_sys/usr/local/bin/HB-P8-CG-3a-color-image-probe"
    gate_verify_bin "$_arch" "$_cg"
    gate_verify_bin "$_arch" "$_probe"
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

echo "=== P8-CG-3a-GUEST [$_arch]: Running color transform & image parity probe ==="
/usr/local/bin/HB-P8-CG-3a-color-image-probe --verify /usr/local/share/p8-cg-3a/ref
PROBE_RC=\$?
echo "P8-CG-3a-GUEST probe_rc=\$PROBE_RC"
[ "\$PROBE_RC" -eq 0 ] || FAILS=\$((FAILS + 1))

CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-CG-3a-GUEST diag_reports=\$CORPSES"
[ "\$CORPSES" = "0" ] || FAILS=\$((FAILS + 1))

echo "P8-CG-3a-GUEST FAILS=\$FAILS"
if [ "\$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-CG-3a-GUEST FAILS=\$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _sys="$EDEN_SYSROOT"
    _mka="arm64"
    [ "$_arch" = "arm64" ] || _mka="x86_64"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"

    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    gate_acquire_lock
    stage_guest_cmds "$_sys" "$_arch"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    gate_release_lock

    QEMU_BIN="$(command -v qemu-system-aarch64 || true)"
    [ -n "$QEMU_BIN" ] || gate_die "qemu-system-aarch64 not found in PATH"
    QEMU_SHARE="$(dirname -- "$QEMU_BIN")/../share/qemu"
    EDK2_FW="$QEMU_SHARE/edk2-aarch64-code.fd"
    [ -f "$EDK2_FW" ] || gate_die "edk2-aarch64-code.fd not found at $EDK2_FW"

    echo "=== [$_arch] Cold-booting QEMU ==="
    python3 - "$_arch" "$_out" "$QEMU_BIN" "$EDK2_FW" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out, qemu_bin, edk2_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

argv = [
    qemu_bin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2_fw,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-gpu-pci,xres=1280,yres=800",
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
timeout_s = 240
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
            if "GATE-OK" in txt or "FAIL: P8-CG-3a-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    gate_assert_serial_clean "$_out/serial.log"
    grep -E "^(PASS |FAIL |SUMMARY |DIFF-ORACLE |P8-CG-3a-GUEST)" "$_out/serial.log" || true
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    echo "=== [$_arch] P8-CG-3a GATE PASS ==="
}

for _a in $GATE_ARCHES; do
    build_arch "$_a"
    if [ "$_a" = "arm64" ] && [ "$GATE_HOST_ONLY" != "1" ]; then
        run_gate "$_a"
    fi
done

echo "P8-CG-3a-GATE OVERALL: PASS ($GATE_ARCH_MODE)"
