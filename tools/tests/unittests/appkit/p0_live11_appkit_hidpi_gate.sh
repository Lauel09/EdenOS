#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# p0_live11_appkit_hidpi_gate.sh -- Dual-arch (arm64 HVF + amd64 TCG Penryn)
# verification gate for P0-LIVE-11 (AppKit 2x HiDPI Window Geometry, Backing
# Store & Pointer Coordinate Parity) + P1-LIVE-19 OpenGL HiDPI regression guard.
#
# Usage:
#   sh tools/tests/unittests/appkit/p0_live11_appkit_hidpi_gate.sh [--arch arm64|amd64|both]
set -eu

. "$(dirname -- "$0")/../../lib/gate-common.sh"
gate_init "P0-LIVE-11-APPKIT-HIDPI" "$@"

TEST_SRC="$GATE_ROOT/tools/tests/unittests/appkit/p0_live11_appkit_hidpi_test.m"
GL_TEST_SRC="$GATE_ROOT/tools/tests/unittests/appkit/p1_live19_hidpi_opengl_test.m"
BOOTSLOT=""

acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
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

compile_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _ak="$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$_ak" ] || gate_die "Missing AppKit binary: $_ak"

    gate_info "[$_arch] Binary & linkage hygiene audit (AppKit)"
    gate_verify_bin "$_arch" "$_ak"

    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"

    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _tr="aarch64-apple-darwin"
        _sdk="$EDEN_SDK"
        _extra="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"
        _tr="x86_64-apple-darwin"
        _sdk="$GATE_ROOT/out/amd64-sdk"
        [ -d "$_sdk" ] || _sdk="$EDEN_SYSROOT"
        _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma -Wno-incompatible-sysroot"
    fi

    gate_info "[$_arch] Cross-compiling p0_live11_appkit_hidpi_test"
    "$GATE_TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wno-deprecated-declarations \
        -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness $_extra \
        --sysroot="$_sdk" -mmacos-version-min=10.15 \
        --ld-path="$GATE_TC/usr/bin/ld64" \
        -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
        -isystem "$EDEN_SYSROOT/usr/include" \
        -L"$_sdk/usr/lib/system" -L"$EDEN_SYSROOT/usr/lib" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/PrivateFrameworks" \
        "$TEST_SRC" \
        -framework AppKit -framework CoreGraphics -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem \
        -o "$_out/p0_live11_appkit_hidpi_test"
    chmod 755 "$_out/p0_live11_appkit_hidpi_test"
    gate_verify_bin "$_arch" "$_out/p0_live11_appkit_hidpi_test"

    gate_info "[$_arch] Cross-compiling p1_live19_hidpi_opengl_test (regression guard)"
    "$GATE_TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wno-deprecated-declarations \
        -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness $_extra \
        --sysroot="$_sdk" -mmacos-version-min=10.15 \
        --ld-path="$GATE_TC/usr/bin/ld64" \
        -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
        -isystem "$EDEN_SYSROOT/usr/include" \
        -L"$_sdk/usr/lib/system" -L"$EDEN_SYSROOT/usr/lib" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/PrivateFrameworks" \
        "$GL_TEST_SRC" \
        -framework AppKit -framework OpenGL -framework CoreGraphics -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem \
        -o "$_out/p1_live19_hidpi_opengl_test"
    chmod 755 "$_out/p1_live19_hidpi_opengl_test"
    gate_verify_bin "$_arch" "$_out/p1_live19_hidpi_opengl_test"
}

stage_guest_cmds() {
    _stage="$1"
    _arch="$2"
    mkdir -p "$_stage/usr/local/bin" "$_stage/usr/local/share"
    cp -f "$GATE_OUT/$_arch/p0_live11_appkit_hidpi_test" "$_stage/usr/local/bin/p0_live11_appkit_hidpi_test"
    cp -f "$GATE_OUT/$_arch/p1_live19_hidpi_opengl_test" "$_stage/usr/local/bin/p1_live19_hidpi_opengl_test"
    chmod 755 "$_stage/usr/local/bin/p0_live11_appkit_hidpi_test" "$_stage/usr/local/bin/p1_live19_hidpi_opengl_test"
    cat > "$_stage/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
echo "=== P0-LIVE-11-GUEST START ==="
/usr/local/bin/p0_live11_appkit_hidpi_test
RC1=$?
echo "P0-LIVE-11-GUEST hidpi_rc=$RC1"
/usr/local/bin/p1_live19_hidpi_opengl_test
RC2=$?
echo "P0-LIVE-11-GUEST gl_rc=$RC2"
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P0-LIVE-11-GUEST CORPSES=$CORPSES"
if [ "$RC1" -eq 0 ] && [ "$RC2" -eq 0 ] && [ "$CORPSES" = "0" ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P0-LIVE-11-GUEST rc1=$RC1 rc2=$RC2 corpses=$CORPSES"
exit 1
GUEST
    chmod 755 "$_stage/usr/local/share/gate-cmds.sh"
}

run_guest_gate() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _out="$GATE_OUT/$_arch"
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
        _mka="arm64"
    else
        _mka="x86_64"
    fi

    gate_acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$EDEN_SYSROOT" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage" "$_arch"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    gate_release_lock

    acquire_bootslot
    gate_info "[$_arch] Cold-booting QEMU (slot=$BOOTSLOT)"
    /usr/bin/python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, shutil, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

def find_qemu(name):
    p = shutil.which(name)
    if p:
        return p
    brew = shutil.which("brew")
    if brew:
        try:
            bp = subprocess.check_output([brew, "--prefix"], text=True).strip()
            cand = os.path.join(bp, "bin", name)
            if os.path.exists(cand):
                return cand
        except Exception:
            pass
    raise SystemExit(f"missing {name} in PATH")

def find_edk2(filename):
    candidates = []
    brew = shutil.which("brew")
    if brew:
        try:
            bp = subprocess.check_output([brew, "--prefix"], text=True).strip()
            candidates.append(os.path.join(bp, "share", "qemu", filename))
        except Exception:
            pass
    qbin = shutil.which("qemu-system-aarch64") or shutil.which("qemu-system-x86_64")
    if qbin:
        candidates.append(os.path.join(os.path.dirname(os.path.dirname(os.path.realpath(qbin))), "share", "qemu", filename))
    for cand in candidates:
        if os.path.exists(cand):
            return cand
    raise SystemExit(f"missing {filename}")

if arch == "arm64":
    argv = [
        find_qemu("qemu-system-aarch64"), "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", find_edk2("edk2-aarch64-code.fd"),
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        find_qemu("qemu-system-x86_64"), "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={find_edk2('edk2-x86_64-code.fd')}",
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
            if "GATE-OK" in txt or "FAIL: P0-LIVE-11-GUEST" in txt or "panic(" in txt:
                break
finally:
    try:
        p.terminate()
        p.wait(timeout=5)
    except Exception:
        try:
            p.kill()
            p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
PYEOF

    release_bootslot

    gate_assert_serial_clean "$_out/serial.log"

    if ! grep -q "PROBE_DONE FAILS=0" "$_out/serial.log" 2>/dev/null || ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        gate_die "[$_arch] test failed or missing GATE-OK"
    fi

    grep -E '^(CHECK|PROBE_DONE|P0-LIVE-11-GUEST)' "$_out/serial.log" || true
    cleanup_gate
    trap - INT TERM EXIT
    echo "PASS [$_arch] p0_live11_appkit_hidpi_gate complete (FAILS=0, 0 panics)"
}

for _a in $GATE_ARCHES; do
    compile_arch "$_a"
    run_guest_gate "$_a"
done

echo "=== P0-LIVE-11-APPKIT-HIDPI-GATE ALL PASS ($GATE_ARCH_MODE) ==="
