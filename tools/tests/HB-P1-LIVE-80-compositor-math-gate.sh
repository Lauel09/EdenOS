#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-P1-LIVE-80-compositor-math-gate.sh -- P1-LIVE-80 slice 1 host + arm64 HVF
# gate for exact compositor arithmetic (div255, 8.8 opacity, 2/3-layer kernels)
# and the reference nine-part shadow model.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P1-LIVE-80-compositor-math" "$@"

ROOT="$GATE_ROOT"
BUILD="$GATE_BUILD"
TC="$GATE_TC"
OUT_BASE="$GATE_OUT"
mkdir -p "$OUT_BASE"

run_host_tests() {
    _cc=$(command -v clang)
    _common="-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -I$ROOT/include -I$ROOT/CoreServices/SkyLightServer -std=c11 -Wall -Wextra"
    echo "=== [host] P1-LIVE-80 compositor arithmetic + shadow model ASan/UBSan ==="
    # shellcheck disable=SC2086
    "$_cc" $_common "$ROOT/tools/tests/unittests/skylight/p1_live80_compositor_math_test.c" -lm -o "$OUT_BASE/math-host"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 "$OUT_BASE/math-host" | tee "$OUT_BASE/math-host.log"
    # shellcheck disable=SC2086
    "$_cc" $_common "$ROOT/tools/tests/unittests/skylight/p1_live80_shadow_model_test.c" -framework IOSurface -framework CoreFoundation -lm -o "$OUT_BASE/shadow-host"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 "$OUT_BASE/shadow-host" | tee "$OUT_BASE/shadow-host.log"
    # shellcheck disable=SC2086
    "$_cc" $_common "$ROOT/tools/tests/unittests/skylight/p1_live67_perf_reset_test.c" -lm -o "$OUT_BASE/live67-host"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 "$OUT_BASE/live67-host" | tee "$OUT_BASE/live67-host.log"
    # shellcheck disable=SC2086
    "$_cc" $_common "$ROOT/tools/tests/unittests/skylight/p1_live44_zorder_bleed_test.c" -lm -o "$OUT_BASE/live44-host"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 "$OUT_BASE/live44-host" | tee "$OUT_BASE/live44-host.log"
    echo "CHECK host-p1-live80-compositor-math: PASS"
}

build_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _tr="$EDEN_TRIPLE"
    _sys="$EDEN_SYSROOT"
    _sdk="$EDEN_SDK"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _extra_cflags=""
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _ta="x86_64"
        _extra_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _sdk="$ROOT/out/amd64-sdk"
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
    fi
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share"
    _common="$_extra_cflags --sysroot=$_sdk -mmacosx-version-min=10.15 -O2 -std=c11 -Wall -Wextra -I$ROOT/include -I$ROOT/CoreServices/SkyLightServer --ld-path=$TC/usr/bin/ld64 -L$_sdk/usr/lib/system -L$_sys/usr/lib -F$_sys/System/Library/Frameworks -F$_sys/System/Library/PrivateFrameworks"
    echo "=== [$_arch] Building P1-LIVE-80 probes ==="
    # shellcheck disable=SC2086
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" $_common \
        -o "$_sys/usr/local/bin/HB-P1-LIVE-80-math-probe" \
        "$ROOT/tools/tests/unittests/skylight/p1_live80_compositor_math_test.c" -lSystem -lm
    # shellcheck disable=SC2086
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" $_common \
        -o "$_sys/usr/local/bin/HB-P1-LIVE-80-shadow-probe" \
        "$ROOT/tools/tests/unittests/skylight/p1_live80_shadow_model_test.c" \
        -framework IOSurface -framework CoreFoundation -lSystem -lm
    # shellcheck disable=SC2086
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" $_common \
        -o "$_sys/usr/local/bin/HB-P1-LIVE-80-live67-probe" \
        "$ROOT/tools/tests/unittests/skylight/p1_live67_perf_reset_test.c" -lSystem -lm
    chmod 755 "$_sys/usr/local/bin/HB-P1-LIVE-80-"*"-probe"
    gate_verify_bin "$_arch" "$_sys/usr/local/bin/HB-P1-LIVE-80-math-probe"
    gate_verify_bin "$_arch" "$_sys/usr/local/bin/HB-P1-LIVE-80-shadow-probe"
    gate_verify_bin "$_arch" "$_sys/usr/local/bin/HB-P1-LIVE-80-live67-probe"
    echo "CHECK $_arch-build-verify: PASS"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0
echo "=== P1-LIVE-80-GUEST: compositor math + shadow model ==="
for probe in HB-P1-LIVE-80-math-probe HB-P1-LIVE-80-shadow-probe HB-P1-LIVE-80-live67-probe; do
    /usr/local/bin/$probe
    RC=$?
    echo "P1-LIVE-80-GUEST $probe rc=$RC"
    [ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))
done
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P1-LIVE-80-GUEST diag_reports=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))
echo "P1-LIVE-80-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P1-LIVE-80-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    for _dir in /opt/homebrew/bin /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    for _dir in /opt/homebrew/share/qemu /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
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
    stage_guest_cmds "$_sys"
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
    argv = [qemu_bin, "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf", "-cpu", "host",
            "-m", "2G", "-smp", "2", "-bios", edk2_fw,
            "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
            "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
            "-device", "ahci,id=ahci0",
            "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
            "-device", "ide-hd,drive=root,bus=ahci0.0",
            "-device", "virtio-gpu-pci,xres=1280,yres=800"]
else:
    argv = [qemu_bin, "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
            "-device", "virtio-rng-pci",
            "-drive", f"file={esp},format=raw,file.locking=off",
            "-drive", f"file={hfs},format=raw,file.locking=off",
            "-drive", f"if=pflash,format=raw,readonly=on,file={edk2_fw}",
            "-device", "virtio-gpu-pci,xres=1280,yres=800"]
argv += ["-device", "virtio-keyboard-pci,id=vkbd", "-device", "virtio-tablet-pci,id=vtab",
         "-device", "virtio-mouse-pci,id=vmouse", "-snapshot", "-display", "none",
         "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio"]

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
            if "GATE-OK" in txt or "FAIL: P1-LIVE-80-GUEST" in txt or "panic(" in txt:
                break
finally:
    try:
        p.terminate(); p.wait(timeout=5)
    except Exception:
        try:
            p.kill(); p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
PYEOF

    gate_assert_serial_clean "$_out/serial.log"
    grep -E "^(PASS |FAIL |SUMMARY |P1-LIVE-80-GUEST)" "$_out/serial.log" || true
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        gate_die "guest gate failed on $_arch"
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "CHECK $_arch-live-gate: PASS"
}

run_host_tests
if [ "$GATE_HOST_ONLY" = "1" ]; then
    echo "P1-LIVE-80-COMPOSITOR-MATH-GATE-HOST-PASS"
    exit 0
fi
for _a in $GATE_ARCHES; do
    build_arch "$_a"
done
if [ "${BUILD_ONLY:-0}" = "1" ]; then
    echo "P1-LIVE-80-COMPOSITOR-MATH-GATE-BUILD-PASS"
    exit 0
fi
for _a in $GATE_ARCHES; do
    run_gate "$_a"
done
echo "P1-LIVE-80-COMPOSITOR-MATH-GATE-ALL-PASS"
