#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-WEB-4a-media-plugins-gate.sh -- Verification gate for P8-WEB-4a
# (LGPL-2.1 GStreamer 1.24.12 + gst-libav linked to sysroot FFmpeg n7.1.2 +
# MPL-2.0 gst-edenaudio / gst-edenvideo plugins).
#
# In-guest runtime verification runs on arm64 HVF ONLY.
#
# Usage:
#   sh tools/tests/HB-P8-WEB-4a-media-plugins-gate.sh --arch arm64
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P8-WEB-4a-media-plugins" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/webkit/p8_web_4a_media_probe.c"
PLUGIN_AUDIO_SRC="$GATE_ROOT/Libraries/WebKitEngine/media-plugins/gst_edenaudio.c"
PLUGIN_VIDEO_SRC="$GATE_ROOT/Libraries/WebKitEngine/media-plugins/gst_edenvideo.c"
BUILDER="$GATE_ROOT/tools/build-wpewebkit-media.sh"

gate_info "Static hygiene checks (sh -n + macbuild-audit.py + verify-code.sh)"
sh -n "$BUILDER" || gate_die "sh -n failed on $BUILDER"
sh -n "$0" || gate_die "sh -n failed on $0"
python3 "$GATE_ROOT/tools/macbuild-audit.py" --path tools/build-wpewebkit-media.sh || \
    gate_die "macbuild-audit.py failed on $BUILDER"
gate_verify_code "$PLUGIN_AUDIO_SRC" "$PLUGIN_VIDEO_SRC" "$PROBE_SRC"

build_and_verify_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    gate_acquire_lock
    if [ "${SKIP_MEDIA_BUILD:-0}" != "1" ]; then
        gate_info "[$_arch] Running build-wpewebkit-media.sh --arch $_arch"
        bash "$BUILDER" --arch "$_arch" || gate_die "build-wpewebkit-media.sh failed for $_arch"
    fi

    _stage="$GATE_BUILD/wpe-deps-$_arch"
    _sys="$EDEN_SYSROOT"
    _host_sdk=$(xcrun --show-sdk-path)

    [ -d "$_stage/lib/pkgconfig" ] || gate_die "[$_arch] missing $_stage/lib/pkgconfig"

    # Verify zero /opt/homebrew leaks in relocatable gstreamer .pc files
    if grep -rn "/opt/homebrew" "$_stage/lib/pkgconfig"/gstreamer*.pc >/dev/null 2>&1; then
        gate_die "[$_arch] /opt/homebrew leak detected in $_stage/lib/pkgconfig/gstreamer*.pc"
    fi

    # Verify required GStreamer libraries & plugins via verify-bin.sh
    gate_info "[$_arch] Verifying staged libgst*.dylib and gstreamer-1.0/*.dylib via verify-bin.sh"
    for _req in \
        libgstreamer-1.0.0.dylib \
        libgstbase-1.0.0.dylib \
        libgstaudio-1.0.0.dylib \
        libgstvideo-1.0.0.dylib \
        libgstpbutils-1.0.0.dylib \
        gstreamer-1.0/libgstcoreelements.dylib \
        gstreamer-1.0/libgstvideotestsrc.dylib \
        gstreamer-1.0/libgstaudiotestsrc.dylib \
        gstreamer-1.0/libgstlibav.dylib \
        gstreamer-1.0/libgstedenaudio.dylib \
        gstreamer-1.0/libgstedenvideo.dylib; do
        [ -f "$_sys/usr/lib/$_req" ] || gate_die "[$_arch] missing $_sys/usr/lib/$_req"
    done

    for _lib in "$_sys"/usr/lib/libgst*.dylib "$_sys"/usr/lib/gstreamer-1.0/*.dylib; do
        [ -f "$_lib" ] && [ ! -L "$_lib" ] || continue
        gate_verify_bin "$_arch" "$_lib"
    done

    # Confirm gst-libav links directly against sysroot /usr/lib/libavcodec.61.dylib
    if ! otool -L "$_sys/usr/lib/gstreamer-1.0/libgstlibav.dylib" | grep -q "/usr/lib/libavcodec.61.dylib"; then
        gate_die "[$_arch] libgstlibav.dylib does not link /usr/lib/libavcodec.61.dylib"
    fi

    # Compile p8_web_4a_media_probe against staged headers & sysroot dylibs
    gate_info "[$_arch] Compiling p8_web_4a_media_probe"
    mkdir -p "$_sys/usr/local/bin"
    _probe_bin="$_sys/usr/local/bin/p8_web_4a_media_probe"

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
        -I"$_stage/include/gstreamer-1.0" \
        -I"$_stage/lib/gstreamer-1.0/include" \
        -I"$_stage/include/glib-2.0" \
        -I"$_stage/lib/glib-2.0/include" \
        -I"$_stage/include" \
        -o "$_probe_bin" \
        "$PROBE_SRC" \
        "$_sys/usr/lib/libgstreamer-1.0.0.dylib" \
        "$_sys/usr/lib/libgobject-2.0.0.dylib" \
        "$_sys/usr/lib/libglib-2.0.0.dylib" \
        -framework IOSurface -framework CoreFoundation
    chmod 755 "$_probe_bin"
    codesign -s - -f "$_probe_bin" >/dev/null 2>&1 || true

    gate_verify_bin "$_arch" "$_probe_bin"
    gate_release_lock
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
export GST_PLUGIN_SYSTEM_PATH_1_0=/usr/lib/gstreamer-1.0
export GST_REGISTRY_FORK=no
FAILS=0

echo "=== P8-WEB-4a-GUEST: Running LGPL-2.1 GStreamer + gst-edenaudio/gst-edenvideo probe ==="
/usr/local/bin/p8_web_4a_media_probe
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
echo "FAIL: P8-WEB-4a-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

run_qemu_arm64() {
    _arch="arm64"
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

    gate_acquire_lock
    stage_guest_cmds "$EDEN_SYSROOT"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 128 \
        --root "$EDEN_SYSROOT" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[arm64] Cold-booting QEMU HVF guest"
    python3 - "$_out" << 'PYEOF'
import os, select, shutil, subprocess, sys, time

out = sys.argv[1]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
qemu = shutil.which("qemu-system-aarch64") or "/opt/homebrew/bin/qemu-system-aarch64"
bios = os.path.join(os.path.dirname(os.path.dirname(qemu)), "share/qemu/edk2-aarch64-code.fd")

argv = [
    qemu, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", bios,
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
            if "GATE-OK" in txt or "FAIL: P8-WEB-4a-GUEST" in txt or "panic(" in txt:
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
        gate_die "[arm64] missing GATE-OK in $_out/serial.log"
    fi

    tr -d '\r' < "$_out/serial.log" | grep '^CHECK ' > "$_out/checks.txt"
    cat "$_out/checks.txt"

    cleanup_qemu
    trap - INT TERM EXIT
    gate_info "[arm64] P8-WEB-4a-media-plugins PASS"
}

for _a in $GATE_ARCHES; do
    build_and_verify_arch "$_a"
done

if [ "$GATE_HOST_ONLY" -eq 0 ]; then
    for _a in $GATE_ARCHES; do
        if [ "$_a" = "arm64" ]; then
            run_qemu_arm64
        else
            gate_info "[$_a] Compile + verify-bin.sh only (arm64 HVF is the sole runtime gate)"
        fi
    done
fi

echo "HB-P8-WEB-4a-MEDIA-PLUGINS-GATE-PASS"
