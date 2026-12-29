#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: EdenOS Contributors
# Contributor email: contributors@edenos.org
# Year: 2026
#
# HB-CG-text-render-gate.sh -- Host macOS + arm64 guest parity gate for
# Onyx2D text rendering (sizes, 1x/2x, light/dark, fractional positions,
# glyph layout, baseline, weight and edge sharpness) against recorded Inter.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "HB-CG-text-render" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/coregraphics/coregraphics_text_render_test.m"
FONT_HOST="$GATE_ROOT/SystemLibrary/Fonts/TTF/InterVariable.ttf"
HOST_REF="$GATE_OUT/host-ref.txt"
BOOTSLOT=""

gate_info "1. Host macOS CoreGraphics/CoreText reference check"
/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations \
    "$PROBE_SRC" -framework CoreGraphics -framework CoreText -framework CoreFoundation \
    -o "$GATE_OUT/text_render_host"
"$GATE_OUT/text_render_host" "$FONT_HOST" > "$HOST_REF" 2>&1 || {
    cat "$HOST_REF" >&2
    gate_die "host probe failed"
}
grep -q "PROBE_DONE FAILS=0" "$HOST_REF" || { cat "$HOST_REF" >&2; gate_die "host probe FAILS"; }
echo "PASS [host] $(grep RENDER_SUMMARY "$HOST_REF")"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS [host-only] HB-CG-text-render-gate complete"
    exit 0
fi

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
    if [ -n "$BOOTSLOT" ]; then rm -rf "$BOOTSLOT"; BOOTSLOT=""; fi
}

compile_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    if [ "$_arch" = "arm64" ]; then
        _target="arm64-apple-darwin"
        _extra=""
    else
        _target="x86_64-apple-darwin"
        _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    "$GATE_TC/usr/bin/clang" -target "$_target" $_extra -O2 -Wno-deprecated-declarations \
        -mmacosx-version-min=10.15 --sysroot="$EDEN_SDK" --ld-path="$GATE_TC/usr/bin/ld64" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/PrivateFrameworks" \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" \
        "$PROBE_SRC" \
        -framework CoreText -framework CoreGraphics -framework Foundation -framework CoreFoundation -lobjc \
        -o "$_out/text_render_test"
    chmod 755 "$_out/text_render_test"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D" >/dev/null
    echo "OK [$_arch] compiled text render test; Onyx2D hygiene PASS"
}

stage_guest_cmds() {
    _stage="$1"
    mkdir -p "$_stage/usr/local/bin" "$_stage/usr/local/share"
    cp -f "$GATE_OUT/arm64/text_render_test" "$_stage/usr/local/bin/text_render_test"
    chmod 755 "$_stage/usr/local/bin/text_render_test"
    cat > "$_stage/usr/local/share/gate-cmds.sh" <<'EOF'
#!/bin/sh
echo "=== TR-TEST-GUEST START ==="
/usr/local/bin/text_render_test /System/Library/Fonts/InterVariable.ttf
RC=$?
echo "TR-TEST-GUEST rc=$RC"
if [ "$RC" = "0" ]; then echo "GATE-OK"; else echo "FAIL: TR-TEST-GUEST"; fi
EOF
    chmod 755 "$_stage/usr/local/share/gate-cmds.sh"
}

run_guest_arch() {
    _arch="$1"
    _out="$GATE_OUT/$_arch"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img" \
              "$_out/gate.manifest.txt" "$_out/gate.img.sha256" "$_out/gate.build.json"
        release_bootslot
    }
    trap cleanup_gate INT TERM EXIT
    rm -f "$_out/qemu.pid" "$_out/serial.log" "$_out/qemu.log"

    gate_acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$GATE_BUILD/sysroot-arm64" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    gate_release_lock

    acquire_bootslot
    gate_info "[arm64] Cold-booting QEMU (slot=$BOOTSLOT)"
    eden_qemu_select arm64 --firmware
    /usr/bin/python3 - "$_out" << 'PYEOF'
import os, select, subprocess, sys, time
out = sys.argv[1]
esp = os.path.join(out, "gate.esp.img")
hfs = os.path.join(out, "gate.hfs.img")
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
    "-device", "virtio-keyboard-pci,id=vkbd", "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
    "-serial", "stdio",
]
ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))
buf = bytearray(); sent_login = False; shell_ready = False; sent_cmd = False
t0 = time.time()
try:
    while time.time() - t0 < 420:
        if p.poll() is not None: break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch: break
            ser.write(ch); buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: TR-TEST-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF
    release_bootslot
    gate_assert_serial_clean "$_out/serial.log"
    tr -d '\r' < "$_out/serial.log" > "$_out/serial-clean.log"
    if ! grep -q "PROBE_DONE FAILS=0" "$_out/serial-clean.log" || ! grep -q "GATE-OK" "$_out/serial-clean.log"; then
        grep -E "^(CHECK|FAIL_DETAIL|RENDER_SUMMARY|PROBE_DONE)|error|fail|Fail" "$_out/serial-clean.log" | tail -n 90 >&2 || true
        cleanup_gate
        gate_die "[arm64] text render test failed"
    fi
    grep -E "^(RENDER_SUMMARY|PROBE_DONE)" "$_out/serial-clean.log"
    cleanup_gate
    trap - INT TERM EXIT
    echo "PASS [arm64] HB-CG-text-render-gate complete"
}

for _a in $GATE_ARCHES; do
    compile_arch "$_a"
    [ "$_a" = "arm64" ] || { echo "OK [$_a] compile-only per arm64 HVF rule"; continue; }
    run_guest_arch arm64
done
echo "=== HB-CG-TEXT-RENDER-GATE ALL PASS ($GATE_ARCH_MODE) ==="
