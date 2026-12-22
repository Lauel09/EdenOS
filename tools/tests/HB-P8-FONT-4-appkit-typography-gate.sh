#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-FONT-4-appkit-typography-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG Penryn)
# verification gate for P8-FONT-4 + P0-LIVE-2 (AppKit half) + P0-LIVE-9 (QA-04) + P2-LIVE-1:
#   - Verifies legacy O2Font_FT / KTFont_FT / O2Context_builtin_FT files & refs deleted
#   - Verifies AppKit binary hygiene on arm64 & amd64 (0 leaks, 0 AVX, 0 libfontconfig)
#   - Runs strictly macOS-clean NSTextField + NSFont typography probe on host & guest:
#       (a) NSTextField rendering of "0123456789 Kernel 24.1.0 • 16 GB" & every digit '0'..'9'
#           produces non-empty ink at both 1x and 2x backing scale (2x/1x ratio >= 2.2)
#       (b) Normal inter-word spacing (no 2x gap in metrics or rendered pixels)
#       (c) NSFont 13pt system & UI font defaults parity with host via diff-oracle.sh
#       (d) Zero "O2Font: no exact match" warnings, FAILS=0, 0 panics, 0 SIGSEGV/corpses
#
# Usage:
#   sh tools/tests/HB-P8-FONT-4-appkit-typography-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P8-FONT-4-APPKIT-TYPOGRAPHY" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/p8_font4_appkit_typography.m"
HOST_REF="$GATE_OUT/host-ref.txt"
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

gate_info "1. Auditing legacy FT deletion in Frameworks/AppKit"
for _legacy in O2Font_FT.h O2Font_FT.m KTFont_FT.h KTFont_FT.m O2Context_builtin_FT.h O2Context_builtin_FT.m; do
    [ ! -e "$GATE_ROOT/Frameworks/AppKit/$_legacy" ] || gate_die "Legacy file still exists: Frameworks/AppKit/$_legacy"
done
if grep -rnE 'O2Font_FT|KTFont_FT|O2Context_builtin_FT|fontconfig\.h|FcPattern|FcFont' "$GATE_ROOT/Frameworks/AppKit" >/dev/null 2>&1; then
    grep -rnE 'O2Font_FT|KTFont_FT|O2Context_builtin_FT|fontconfig\.h|FcPattern|FcFont' "$GATE_ROOT/Frameworks/AppKit" >&2
    gate_die "Legacy FT / fontconfig references remain in Frameworks/AppKit"
fi
echo "OK [source] 0 legacy FT files and 0 fontconfig references in Frameworks/AppKit"

gate_info "2. Running host macOS differential oracle (isolated from user font prefs)"
_host_bin="$GATE_OUT/host-p8_font4_appkit_typography"
_host_home="$GATE_OUT/host-clean-home"
rm -rf "$_host_home"
mkdir -p "$_host_home"
/usr/bin/clang -O2 -Wall -Wextra -Wno-deprecated-declarations \
    "$PROBE_SRC" -framework AppKit -framework CoreGraphics -framework Foundation \
    -o "$_host_bin"
HOME="$_host_home" "$_host_bin" \
    -AppleMenuBarFontSize regular \
    -NSFontSize 0 \
    -NSFixedPitchFontSize 0 \
    -NSMessageFontSize 0 \
    -NSLabelFontSize 0 \
    -NSToolTipsFontSize 0 \
    -NSControlContentFontSize 0 \
    -NSMenuFontSize 0 \
    -NSMenuBarFontSize 0 \
    > "$HOST_REF"
_host_checks=$(grep -c '^CHECK ' "$HOST_REF" || true)
echo "DIFF-ORACLE [host]: ran $PROBE_SRC -> $HOST_REF ($_host_checks CHECK line(s))"
if ! grep -q "PROBE_DONE FAILS=0" "$HOST_REF"; then
    cat "$HOST_REF" >&2
    gate_die "Host reference probe reported failures"
fi
echo "OK [host] reference probe PASS (PROBE_DONE FAILS=0)"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS [host-only] HB-P8-FONT-4-appkit-typography-gate complete"
    exit 0
fi

audit_and_compile_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _ak="$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    [ -f "$_ak" ] || gate_die "Missing AppKit binary: $_ak"

    gate_info "[$_arch] Binary & linkage hygiene audit (AppKit)"
    gate_verify_bin "$_arch" "$_ak"
    if otool -L "$_ak" | tail -n +2 | grep -qiE 'fontconfig|libxml2'; then
        otool -L "$_ak" >&2
        gate_die "[$_arch] AppKit still links libfontconfig/libxml2"
    fi
    if nm -u "$_ak" 2>/dev/null | grep -qiE 'fontconfig|FcPattern|FcFont|O2Font_FT|KTFont_FT|O2Context_builtin_FT'; then
        gate_die "[$_arch] AppKit still references legacy FT/fontconfig symbols"
    fi
    echo "OK [$_arch] AppKit hygiene PASS (0 leaks, 0 AVX, 0 libfontconfig)"

    gate_info "[$_arch] Cross-compiling macOS-clean typography probe"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    _probe_bin="$_out/p8_font4_appkit_typography"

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

    "$GATE_TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wno-deprecated-declarations \
        -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness $_extra \
        --sysroot="$_sdk" -mmacos-version-min=10.15 \
        --ld-path="$GATE_TC/usr/bin/ld64" \
        -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
        -isystem "$EDEN_SYSROOT/usr/include" \
        -L"$_sdk/usr/lib/system" -L"$EDEN_SYSROOT/usr/lib" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/PrivateFrameworks" \
        "$PROBE_SRC" \
        -framework AppKit -framework CoreGraphics -framework CoreText -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem \
        -o "$_probe_bin"
    chmod 755 "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"
    echo "OK [$_arch] probe compiled & verified: $_probe_bin"
}

stage_guest_cmds() {
    _stage="$1"
    _arch="$2"
    mkdir -p "$_stage/usr/local/bin" "$_stage/usr/local/share"
    cp -f "$GATE_OUT/$_arch/p8_font4_appkit_typography" "$_stage/usr/local/bin/p8_font4_appkit_typography"
    chmod 755 "$_stage/usr/local/bin/p8_font4_appkit_typography"
    cat > "$_stage/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
echo "=== P8-FONT-4-GUEST START ==="
/usr/local/bin/p8_font4_appkit_typography
RC=$?
echo "P8-FONT-4-GUEST probe_rc=$RC"
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-FONT-4-GUEST CORPSES=$CORPSES"
if [ "$RC" -eq 0 ] && [ "$CORPSES" = "0" ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-FONT-4-GUEST rc=$RC corpses=$CORPSES"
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
import os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        "/opt/homebrew/bin/qemu-system-aarch64", "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", "/opt/homebrew/share/qemu/edk2-aarch64-code.fd",
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        "/opt/homebrew/bin/qemu-system-x86_64", "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=/opt/homebrew/share/qemu/edk2-x86_64-code.fd",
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
            if "GATE-OK" in txt or "FAIL: P8-FONT-4-GUEST" in txt or "panic(" in txt:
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

    if grep -q "O2Font: no exact match" "$_out/serial.log" 2>/dev/null; then
        grep -n "O2Font: no exact match" "$_out/serial.log" | head -n 10 >&2
        cleanup_gate
        gate_die "[$_arch] 'O2Font: no exact match' warning detected in serial log"
    fi
    if ! grep -q "PROBE_DONE FAILS=0" "$_out/serial.log" 2>/dev/null || ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        gate_die "[$_arch] probe failed or missing GATE-OK"
    fi

    gate_info "[$_arch] Comparing guest output against host macOS oracle"
    tr -d '\r' < "$_out/serial.log" > "$_out/serial-clean.log"
    gate_diff_compare "$HOST_REF" "$_out/serial-clean.log" "$_arch"

    grep -E '^(INFO|PROBE_DONE)' "$_out/serial-clean.log" || true
    cleanup_gate
    trap - INT TERM EXIT
    echo "PASS [$_arch] HB-P8-FONT-4-appkit-typography-gate complete (FAILS=0, 0 no-exact-match, 0 panics)"
}

for _a in $GATE_ARCHES; do
    audit_and_compile_arch "$_a"
    run_guest_gate "$_a"
done

echo "=== HB-P8-FONT-4-APPKIT-TYPOGRAPHY-GATE ALL PASS ($GATE_ARCH_MODE) ==="
