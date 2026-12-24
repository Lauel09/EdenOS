#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-CG-2-blend-shadow-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG Penryn)
# verification gate for P8-CG-2 (all 28 CGBlendModes in 8u + 32f, dual-arch
# NEON/SSE2 zero-AVX span blenders, bounded nested transparency layers, and
# zero-leak tight alpha-only separable Gaussian shadow blur).
#
# Usage:
#   sh tools/tests/HB-P8-CG-2-blend-shadow-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P8-CG-2-blend-simd" "$@"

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
    "$ROOT/tools/tests/HB-P8-CG-2-blend-shadow-probe.m"
"$OUT_BASE/host-probe" --gen-ref "$REF_DIR" | tee "$OUT_BASE/host-ref.txt"

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

build_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _tr="$EDEN_TRIPLE"
    _sys="$EDEN_SYSROOT"
    _sdk="$EDEN_SDK"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _preset="arm64"
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"
        _preset="x86_64"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -Wno-incompatible-sysroot"
    fi

    if [ "${SKIP_FW_BUILD:-0}" != "1" ]; then
        echo "=== [$_arch] Building Onyx2D and CoreGraphics via cmake preset $_preset ==="
        gate_acquire_lock
        (cd "$ROOT" && cmake --build --preset "$_preset" --target Onyx2D CoreGraphics) || {
            gate_release_lock
            gate_die "Onyx2D/CoreGraphics build failed for $_arch (preset=$_preset)"
        }
        gate_release_lock
    fi

    echo "=== [$_arch] Building P8-CG-2 probe ==="
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share/p8-cg-2/ref"
    cp -f "$REF_DIR"/*.bin "$REF_DIR"/*.rgba "$_sys/usr/local/share/p8-cg-2/ref/"

    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall \
        -Wno-nullability-completeness -Wno-enum-conversion \
        -DP8_CG_2_TEST_INTERNALS \
        $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -o "$_sys/usr/local/bin/HB-P8-CG-2-blend-shadow-probe" \
        "$ROOT/tools/tests/HB-P8-CG-2-blend-shadow-probe.m" \
        -framework Foundation -framework CoreGraphics -framework Onyx2D -framework CoreFoundation \
        -lobjc -lSystem -lpthread -lm
    chmod 755 "$_sys/usr/local/bin/HB-P8-CG-2-blend-shadow-probe"

    echo "=== [$_arch] Binary & AVX hygiene check ==="
    _o2="$_sys/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D"
    _cg="$_sys/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
    _probe="$_sys/usr/local/bin/HB-P8-CG-2-blend-shadow-probe"

    gate_verify_bin "$_arch" "$_o2"
    gate_verify_bin "$_arch" "$_cg"
    gate_verify_bin "$_arch" "$_probe"
    echo "OK [$_arch] binary & AVX hygiene clean"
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

echo "=== P8-CG-2-GUEST [$_arch]: Running blend/SIMD/layer/shadow parity probe ==="
/usr/local/bin/HB-P8-CG-2-blend-shadow-probe --verify /usr/local/share/p8-cg-2/ref
PROBE_RC=\$?
echo "P8-CG-2-GUEST probe_rc=\$PROBE_RC"
[ "\$PROBE_RC" -eq 0 ] || FAILS=\$((FAILS + 1))

CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-CG-2-GUEST diag_reports=\$CORPSES"
[ "\$CORPSES" = "0" ] || FAILS=\$((FAILS + 1))

echo "P8-CG-2-GUEST FAILS=\$FAILS"
if [ "\$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-CG-2-GUEST FAILS=\$FAILS"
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

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    echo "=== [$_arch] Cold-booting QEMU ==="
    python3 - "$_arch" "$_out" "$_qemu" "$_bios" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out, qemu_bin, edk2_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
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
    ]
else:
    argv = [
        qemu_bin, "-M", "q35", "-cpu", "Penryn",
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
            if "GATE-OK" in txt or "FAIL: P8-CG-2-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    gate_assert_serial_clean "$_out/serial.log"
    grep -E "^(PASS |FAIL |SUMMARY |P8-CG-2-GUEST)" "$_out/serial.log" || true
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-CG-2-BLEND-SHADOW-GATE PASS ==="
}

for _a in $GATE_ARCHES; do
    if [ "${SKIP_BUILD:-0}" != "1" ]; then
        build_arch "$_a"
    fi
    if [ "$GATE_HOST_ONLY" != "1" ]; then
        run_gate "$_a"
    fi
done
echo "HB-P8-CG-2-BLEND-SHADOW-GATE-ALL-PASS"
