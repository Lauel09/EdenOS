#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-WEB-2b-wpe-engine-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-WEB-2b (Upstream WPE WebKit 2.54.5 + WPEPlatform-Eden
# IOSurface backend + headless wpe-smoke probe).
#
# Usage:
#   sh tools/tests/HB-P8-WEB-2b-wpe-engine-gate.sh [--arch arm64|amd64|both]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P8-WEB-2b-wpe-engine" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/webkit/p8_web_2b_wpe_smoke.c"
BUILDER="$GATE_ROOT/tools/build-wpewebkit.sh"
EDEN_DIR="$GATE_ROOT/Libraries/WebKitEngine/WPEPlatformEden"

gate_info "Static hygiene checks (sh -n + verify-code.sh)"
sh -n "$BUILDER" || gate_die "sh -n failed on $BUILDER"
sh -n "$0" || gate_die "sh -n failed on $0"
gate_verify_code "$EDEN_DIR/WPEBufferIOSurface.c" "$EDEN_DIR/WPEViewEden.c" \
    "$EDEN_DIR/WPEDisplayEden.c" "$PROBE_SRC"

build_and_verify_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    if [ "${SKIP_WPE_BUILD:-0}" != "1" ]; then
        gate_info "[$_arch] Running build-wpewebkit.sh --arch $_arch"
        bash "$BUILDER" --arch "$_arch" || gate_die "build-wpewebkit.sh failed for $_arch"
    fi

    _stage="$GATE_BUILD/wpe-deps-$_arch"
    _sys="$EDEN_SYSROOT"
    _host_sdk=$(xcrun --show-sdk-path)

    [ -d "$_stage/lib/pkgconfig" ] || gate_die "[$_arch] missing $_stage/lib/pkgconfig"

    if grep -rn "/opt/homebrew" "$_stage/lib/pkgconfig" >/dev/null 2>&1; then
        gate_die "[$_arch] /opt/homebrew leak detected in $_stage/lib/pkgconfig"
    fi

    gate_info "[$_arch] Verifying staged WPE WebKit binaries via verify-bin.sh"
    for _bin in \
        usr/lib/libWPEWebKit-2.0.dylib \
        usr/lib/libWPEPlatformEden.dylib \
        usr/libexec/wpe-webkit-2.0/WPEWebProcess \
        usr/libexec/wpe-webkit-2.0/WPENetworkProcess; do
        [ -f "$_sys/$_bin" ] || gate_die "[$_arch] missing $_sys/$_bin"
        gate_verify_bin "$_arch" "$_sys/$_bin"
    done

    gate_info "[$_arch] Compiling p8_web_2b_wpe_smoke"
    mkdir -p "$_sys/usr/local/bin"
    _probe_bin="$_sys/usr/local/bin/p8_web_2b_wpe_smoke"

    if [ "$_arch" = "arm64" ]; then
        _ca="arm64"
        _min="11.0"
        _extra=""
    else
        _ca="x86_64"
        _min="10.15"
        _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    /usr/bin/clang -arch "$_ca" $_extra -mmacosx-version-min="$_min" \
        -isysroot "$_host_sdk" -O2 -Wall -Wextra \
        -I"$_stage/include/wpe-webkit-2.0" \
        -I"$_stage/include/wpe-platform-2.0" \
        -I"$_stage/include/glib-2.0" \
        -I"$_stage/lib/glib-2.0/include" \
        -I"$_stage/include/gio-unix-2.0" \
        -I"$_stage/include/libsoup-3.0" \
        -I"$_stage/include" \
        -I"$GATE_ROOT/Frameworks" \
        -o "$_probe_bin" \
        "$PROBE_SRC" \
        "$_sys/usr/lib/libWPEWebKit-2.0.dylib" \
        "$_sys/usr/lib/libWPEPlatformEden.dylib" \
        "$_sys/usr/lib/libgio-2.0.0.dylib" \
        "$_sys/usr/lib/libgobject-2.0.0.dylib" \
        "$_sys/usr/lib/libglib-2.0.0.dylib" \
        -framework IOSurface -framework CoreFoundation
    chmod 755 "$_probe_bin"
    codesign -s - -f "$_probe_bin" >/dev/null 2>&1 || true

    gate_verify_bin "$_arch" "$_probe_bin"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
export WEBKIT_EXEC_PATH=/usr/libexec/wpe-webkit-2.0
export WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1
export WEBKIT_DISABLE_DMABUF_RENDERER=1
export WEBKIT_DISABLE_COMPOSITING_MODE=1
export WEBKIT_SKIA_ENABLE_CPU_RENDERING=1
export WPE_DISPLAY=eden
FAILS=0

echo "=== P8-WEB-2b-GUEST: Running WPE WebKit 2.54.5 + WPEPlatform-Eden smoke probe ==="
/usr/local/bin/p8_web_2b_wpe_smoke
PROBE_RC=$?
echo "CHECK guest_probe_rc: $PROBE_RC"
[ "$PROBE_RC" -eq 0 ] || FAILS=$((FAILS + 1))

CRASHES=$(ls /Library/Logs/DiagnosticReports/*.ips /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "CHECK guest_crashes: $CRASHES"
[ "$CRASHES" = "0" ] || FAILS=$((FAILS + 1))

echo "CHECK guest_fails: $FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-WEB-2b-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

run_qemu_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"

    cleanup_qemu() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_qemu INT TERM EXIT
    cleanup_qemu
    rm -f "$_out/serial.log" "$_out/qemu.log" "$_out/checks.txt"

    if [ "$_arch" = "arm64" ]; then
        _mka="arm64"
    else
        _mka="x86_64"
    fi

    gate_acquire_lock
    stage_guest_cmds "$EDEN_SYSROOT"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 768 \
        --root "$EDEN_SYSROOT" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Cold-booting QEMU guest"
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, shutil, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

def find_qemu_and_bios(qemu_name, bios_name):
    qemu = shutil.which(qemu_name)
    brew_prefix = ""
    try:
        brew_prefix = subprocess.check_output(["brew", "--prefix"], text=True, stderr=subprocess.DEVNULL).strip()
    except Exception:
        pass
    if not qemu and brew_prefix:
        cand = os.path.join(brew_prefix, "bin", qemu_name)
        if os.path.isfile(cand):
            qemu = cand
    if not qemu:
        raise SystemExit(f"error: {qemu_name} not found in PATH")
    qemu_prefix = os.path.dirname(os.path.dirname(os.path.realpath(qemu)))
    bios_cands = [os.path.join(qemu_prefix, "share", "qemu", bios_name)]
    if brew_prefix:
        bios_cands.append(os.path.join(brew_prefix, "share", "qemu", bios_name))
    bios_cands.append(os.path.join("/usr/local/share/qemu", bios_name))
    bios = next((p for p in bios_cands if os.path.isfile(p)), None)
    if not bios:
        raise SystemExit(f"error: {bios_name} not found")
    return qemu, bios

if arch == "arm64":
    qemu_bin, bios_fd = find_qemu_and_bios("qemu-system-aarch64", "edk2-aarch64-code.fd")
    argv = [
        qemu_bin, "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "3G", "-smp", "2",
        "-bios", bios_fd,
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    qemu_bin, bios_fd = find_qemu_and_bios("qemu-system-x86_64", "edk2-x86_64-code.fd")
    argv = [
        qemu_bin, "-M", "q35", "-cpu", "Penryn",
        "-m", "3G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios_fd}",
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
timeout_s = 300 if arch == "arm64" else 600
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
            if "GATE-OK" in txt or "FAIL: P8-WEB-2b-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    gate_assert_serial_clean "$_out/serial.log"
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        tail -n 60 "$_out/serial.log" >&2
        gate_die "[$_arch] missing GATE-OK in $_out/serial.log"
    fi

    tr -d '\r' < "$_out/serial.log" | grep '^CHECK ' > "$_out/checks.txt"
    cat "$_out/checks.txt"

    cleanup_qemu
    trap - INT TERM EXIT
    gate_info "[$_arch] P8-WEB-2b-wpe-engine PASS"
}

for _a in $GATE_ARCHES; do
    build_and_verify_arch "$_a"
done

if [ "$GATE_HOST_ONLY" -eq 0 ]; then
    for _a in $GATE_ARCHES; do
        run_qemu_arch "$_a"
    done

    if [ "$GATE_ARCH_MODE" = "both" ]; then
        gate_info "Verifying arm64 vs amd64 CHECK parity"
        diff -u "$GATE_OUT/arm64/checks.txt" "$GATE_OUT/amd64/checks.txt" || \
            gate_die "arm64 vs amd64 CHECK parity mismatch"
        echo "CHECK dual_arch_parity: PASS"
    fi
fi

echo "HB-P8-WEB-2b-WPE-ENGINE-GATE-PASS"
