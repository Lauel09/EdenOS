#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-icon-assets-gate.sh -- Phase 7 P7-T5 Dual-Arch .icns + Assets.car + LaunchServices Icon Cache Gate
#
# Usage:
#   tools/tests/HB-P7-icon-assets-gate.sh [--arch arm64|amd64|both]
#
set -euo pipefail

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="${2:-both}"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_ROOT="$(cd "$ROOT/../build" && pwd)"
PROBE_SRC="$SCRIPT_DIR/HB-P7-icon-assets-probe.m"
HOST_SDK="$(xcrun --sdk macosx --show-sdk-path)"
FLEET_X86_ALLOW="$(cd "$ROOT/.." && pwd)/fleet/x86-boot-allowed"
CREATED_X86_ALLOW=0

CAR_FIXTURE="/System/Applications/Utilities/Boot Camp Assistant.app/Contents/Resources/Assets.car"
if [ ! -f "$CAR_FIXTURE" ]; then
    echo "ERROR: Real compiled Assets.car fixture not found at $CAR_FIXTURE" >&2
    exit 1
fi

WORK="$(mktemp -d /tmp/hb-p7-icon-assets-gate.XXXXXX)"
cleanup() {
    if [ "$CREATED_X86_ALLOW" = "1" ]; then
        rm -f "$FLEET_X86_ALLOW"
    fi
    rm -rf "$WORK"
}
trap cleanup EXIT

PASSES=0
FAILS=0
pass() { echo "  PASS: $*"; PASSES=$((PASSES + 1)); }
fail() { echo "  FAIL: $*"; FAILS=$((FAILS + 1)); }

# ---------------------------------------------------------------------------
# Generate synthetic multi-representation .icns fixture (ic07..ic14 + it32+t8mk + TOC/info)
# ---------------------------------------------------------------------------
FIXTURES="$WORK/fixtures"
mkdir -p "$FIXTURES"
SYNTH_ICNS="$FIXTURES/synth-multi.icns"
REF_FILE="$WORK/host-golden.ref"

generate_fixtures() {
    python3 - "$SYNTH_ICNS" <<'PY'
import struct, sys, zlib

out_path = sys.argv[1]

def make_png(w, h, rgba):
    # Solid RGBA PNG with distinct top-left corner accent so every rep has unique CRC
    r, g, b, a = rgba
    raw = bytearray()
    for y in range(h):
        raw.append(0) # filter None
        for x in range(w):
            if x < w // 4 and y < h // 4:
                raw.extend((255 - r, 255 - g, 255 - b, 255))
            else:
                raw.extend((r, g, b, a))
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), 6)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")

def packbits_icns(channel_bytes):
    out = bytearray()
    n = len(channel_bytes)
    i = 0
    while i < n:
        # Check for run of >= 3 identical bytes
        run = 1
        while i + run < n and run < 130 and channel_bytes[i + run] == channel_bytes[i]:
            run += 1
        if run >= 3:
            out.append(run + 125)
            out.append(channel_bytes[i])
            i += run
        else:
            start = i
            lit = 0
            while i < n and lit < 128:
                if i + 2 < n and channel_bytes[i] == channel_bytes[i+1] == channel_bytes[i+2]:
                    break
                i += 1
                lit += 1
            out.append(lit - 1)
            out.extend(channel_bytes[start:start+lit])
    return bytes(out)

chunks = []
def add_chunk(tag, payload):
    chunks.append(tag + struct.pack(">I", len(payload) + 8) + payload)

# Metadata chunks that must be gracefully ignored
add_chunk(b"TOC ", b"\x00\x00\x00\x00")
add_chunk(b"info", b"bplist00")

# PNG-backed ic07..ic14 (same pixel-size @1x/@2x pairs share color to match macOS ImageIO ICNS aliasing)
specs = [
    (b"ic07", 128,  (220,  40,  40, 255)),
    (b"ic08", 256,  ( 40, 180,  60, 255)),
    (b"ic09", 512,  ( 40,  90, 220, 255)),
    (b"ic10", 1024, (200, 140,  20, 255)),
    (b"ic11", 32,   (180,  40, 200, 255)),
    (b"ic12", 64,   ( 30, 190, 190, 255)),
    (b"ic13", 256,  ( 40, 180,  60, 255)),
    (b"ic14", 512,  ( 40,  90, 220, 255)),
]
for tag, dim, col in specs:
    add_chunk(tag, make_png(dim, dim, col))

# Classic PackBits RLE it32 + t8mk (128x128)
w = 128
npix = w * w
r_ch = bytearray(npix)
g_ch = bytearray(npix)
b_ch = bytearray(npix)
a_ch = bytearray(npix)
for y in range(w):
    for x in range(w):
        idx = y * w + x
        if 16 <= x < 112 and 16 <= y < 112:
            r_ch[idx] = 240
            g_ch[idx] = 160
            b_ch[idx] = 32
            a_ch[idx] = 255
        else:
            r_ch[idx] = 0
            g_ch[idx] = 0
            b_ch[idx] = 0
            a_ch[idx] = 0

it32_pay = b"\x00\x00\x00\x00" + packbits_icns(r_ch) + packbits_icns(g_ch) + packbits_icns(b_ch)
add_chunk(b"it32", it32_pay)
add_chunk(b"t8mk", bytes(a_ch))

body = b"".join(chunks)
icns = b"icns" + struct.pack(">I", len(body) + 8) + body
with open(out_path, "wb") as f:
    f.write(icns)
PY

    # Create Assets.car-based test app bundle
    mkdir -p "$FIXTURES/TestCarApp.app/Contents/Resources"
    cp -f "$CAR_FIXTURE" "$FIXTURES/TestCarApp.app/Contents/Resources/Assets.car"
    cat > "$FIXTURES/TestCarApp.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key>
    <string>org.edenos.TestCarApp</string>
    <key>CFBundleName</key>
    <string>TestCarApp</string>
    <key>CFBundleIconName</key>
    <string>AppIcon</string>
</dict>
</plist>
PLIST

    # Create generic-fallback test app bundle (no icon)
    mkdir -p "$FIXTURES/TestGenericApp.app/Contents/Resources"
    cat > "$FIXTURES/TestGenericApp.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key>
    <string>org.edenos.TestGenericApp</string>
    <key>CFBundleName</key>
    <string>TestGenericApp</string>
</dict>
</plist>
PLIST
}

build_guest_probe() {
    local arch="$1"
    local clang_arch sysroot out_bin
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        sysroot="$BUILD_ROOT/sysroot-arm64"
    else
        clang_arch="x86_64"
        sysroot="$BUILD_ROOT/sysroot-amd64"
    fi
    out_bin="$WORK/HB-P7-icon-assets-probe-$arch"
    clang -arch "$clang_arch" -fno-objc-arc -O2 -fno-autolink -mmacosx-version-min=11.0 \
        -isysroot "$HOST_SDK" \
        -Wl,-syslibroot,"$sysroot" \
        -I"$ROOT/Frameworks/CoreServices/LaunchServices" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        -F"$sysroot/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -framework ImageIO -framework Foundation -framework CoreFoundation \
        -framework CoreGraphics -framework CoreUI -framework LaunchServices \
        -lobjc -lz -lSystem \
        "$PROBE_SRC" -o "$out_bin"
    echo "$out_bin"
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmds="$3" timeout_s="$4" done_marker="$5"
    shift 5
    python3 - "$serial" "$qerr" "$cmds" "$timeout_s" "$done_marker" "$@" <<'PY'
import os, re, select, subprocess, sys, time

serial_path, qerr_path, cmd_path, timeout_s, done_marker = sys.argv[1:6]
argv = sys.argv[6:]
timeout = float(timeout_s)

cmds = [ln.rstrip("\r\n") for ln in open(cmd_path, encoding="utf-8") if ln.strip()]
logf = open(serial_path, "wb", buffering=0)
errf = open(qerr_path, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)

def clean(b):
    s = b.decode("utf-8", "replace").replace("\r", "")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

buf = bytearray()
sent_login = False
cmd_idx = 0
last_send = 0.0
t0 = time.time()
rc = 1
reason = "timeout"

try:
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None:
            reason = f"qemu exited ({proc.returncode})"
            break
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            chunk = os.read(fd, 4096)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = clean(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            reason = "kernel panic detected"
            break
        if re.search(rf"^{re.escape(done_marker)}$", txt, re.M):
            rc = 0
            reason = "gate commands completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode())
            proc.stdin.flush()
            cmd_idx = 1
            last_send = time.time()
        elif sent_login and cmd_idx < len(cmds):
            prev = cmds[cmd_idx - 1]
            if "HB-P7-icon-assets-probe" in prev and "=== SUMMARY:" not in txt:
                if (time.time() - last_send) < 120.0:
                    continue
            tail = txt[-120:]
            if (time.time() - last_send) >= 2.5 and (re.search(r"[#$]\s*$", tail) or (time.time() - last_send) >= 15.0):
                proc.stdin.write((cmds[cmd_idx] + "\n").encode())
                proc.stdin.flush()
                cmd_idx += 1
                last_send = time.time()
finally:
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except Exception:
        try:
            proc.kill()
            proc.wait(timeout=2)
        except Exception:
            pass
    logf.close()
    errf.close()

print(f"  QEMU_RUN rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
}

check_sysroot_hygiene() {
    local arch="$1"
    local expected_arch sysroot
    if [ "$arch" = "arm64" ]; then
        expected_arch="arm64"
        sysroot="$BUILD_ROOT/sysroot-arm64"
    else
        expected_arch="x86_64"
        sysroot="$BUILD_ROOT/sysroot-amd64"
    fi

    local bins=(
        "$sysroot/System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO|/System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO"
        "$sysroot/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI|/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI"
        "$sysroot/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices|/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices"
    )
    for entry in "${bins[@]}"; do
        local bin="${entry%%|*}"
        local expected_id="${entry##*|}"
        local name
        name="$(basename "$bin")"
        if [ ! -f "$bin" ]; then
            fail "[$arch] missing $name binary"
            continue
        fi
        local got_arch got_id
        got_arch="$(lipo -archs "$bin")"
        got_id="$(otool -D "$bin" | tail -n 1)"
        if [ "$got_arch" = "$expected_arch" ]; then
            pass "[$arch] $name lipo -archs = $got_arch"
        else
            fail "[$arch] $name lipo -archs = $got_arch (expected $expected_arch)"
        fi
        if [ "$got_id" = "$expected_id" ]; then
            pass "[$arch] $name install_name = $got_id"
        else
            fail "[$arch] $name install_name = $got_id (expected $expected_id)"
        fi
        if otool -L "$bin" | grep -Eq '/opt/homebrew|/usr/local'; then
            fail "[$arch] $name has forbidden /opt/homebrew or /usr/local link"
        else
            pass "[$arch] $name linkage clean (zero homebrew/usr/local)"
        fi
    done
}

check_probe_log() {
    local arch="$1" clean_log="$2"
    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] Kernel panic detected"
    else
        pass "[$arch] Zero kernel panics"
    fi

    if grep -Eq "CRASH_CORPSES=0" "$clean_log"; then
        pass "[$arch] Zero crash corpses"
    else
        fail "[$arch] Crash corpses detected or not reported"
    fi

    for chk in ICNS_SYNTHETIC_MULTI_REP ICNS_ALACRITTY_REAL COREUI_ASSETS_CAR_APPICON LAUNCHSERVICES_ICON_CACHE; do
        if grep -q "^CHECK $chk: PASS" "$clean_log"; then
            pass "[$arch] $chk"
        else
            fail "[$arch] $chk"
        fi
    done

    if grep -q "^=== SUMMARY: FAILS=0 PASS ===$" "$clean_log"; then
        pass "[$arch] probe summary FAILS=0 PASS"
    else
        fail "[$arch] probe summary != FAILS=0 PASS"
    fi
}

run_host_baseline() {
    echo "=== [1/4] macOS host baseline verification ==="
    local host_bin="$WORK/HB-P7-icon-assets-probe-host"
    clang -DHOST_MODE=1 -fno-objc-arc -O2 \
        -framework Foundation -framework CoreFoundation \
        -framework CoreGraphics -framework ImageIO -lz \
        "$PROBE_SRC" -o "$host_bin"

    local host_alacritty="$BUILD_ROOT/sysroot-arm64/Applications/Alacritty.app/Contents/Resources/alacritty.icns"
    local host_log="$WORK/host.log"
    "$host_bin" --host-mode \
        --icns "$SYNTH_ICNS" \
        --alacritty "$host_alacritty" \
        --car "$CAR_FIXTURE" \
        --ref-out "$REF_FILE" \
        | tee "$host_log" | sed 's/^/  [host] /'

    if grep -q "^=== SUMMARY: FAILS=0 PASS ===$" "$host_log"; then
        pass "[host] macOS host baseline FAILS=0 PASS"
    else
        fail "[host] macOS host baseline failed"
    fi
}

overlay_sysroot_to_clone() {
    local src_sysroot="$1" clone="$2" probe_bin="$3"
    rm -rf "$clone/System/Library/Frameworks/ImageIO.framework"
    cp -R "$src_sysroot/System/Library/Frameworks/ImageIO.framework" \
          "$clone/System/Library/Frameworks/ImageIO.framework"

    mkdir -p "$clone/System/Library/PrivateFrameworks"
    rm -rf "$clone/System/Library/PrivateFrameworks/CoreUI.framework"
    cp -R "$src_sysroot/System/Library/PrivateFrameworks/CoreUI.framework" \
          "$clone/System/Library/PrivateFrameworks/CoreUI.framework"

    mkdir -p "$clone/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks"
    rm -rf "$clone/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework"
    cp -R "$src_sysroot/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework" \
          "$clone/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework"

    if [ ! -d "$clone/Applications/Alacritty.app" ] && [ -d "$src_sysroot/Applications/Alacritty.app" ]; then
        mkdir -p "$clone/Applications"
        cp -R "$src_sysroot/Applications/Alacritty.app" "$clone/Applications/Alacritty.app"
    fi

    mkdir -p "$clone/usr/local/bin" "$clone/usr/local/share/p7-icon-fixtures"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-P7-icon-assets-probe"
    chmod 755 "$clone/usr/local/bin/HB-P7-icon-assets-probe"
    cp -R "$FIXTURES/"* "$clone/usr/local/share/p7-icon-fixtures/"
    cp -f "$REF_FILE" "$clone/usr/local/share/p7-icon-fixtures/host-golden.ref"
}

run_guest_arm64() {
    echo "=== [3/4] Live arm64 cold-boot guest verification (qemu-system-aarch64 HVF) ==="
    local sysroot="$BUILD_ROOT/sysroot-arm64"
    local base="$BUILD_ROOT/sysroot-arm64-good"
    [ -d "$base" ] || base="$sysroot"
    local probe_bin
    probe_bin=$(build_guest_probe arm64)
    local probe_arch
    probe_arch=$(lipo -archs "$probe_bin")
    [ "$probe_arch" = "arm64" ] || { fail "[arm64] probe arch=$probe_arch"; return 1; }

    local clone="$WORK/sysroot-arm64-clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"
    overlay_sysroot_to_clone "$sysroot" "$clone" "$probe_bin"

    local img_base="$WORK/eden-arm64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [arm64] Building temp arm64 image..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --root "$clone" --boot-args "serial=3" -o "${img_base}.img" ) > "$WORK/mkimage-arm64.log" 2>&1 || {
        fail "[arm64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-arm64.log"
        return 1
    }

    local qemu="${QEMU_AARCH64:-/opt/homebrew/bin/qemu-system-aarch64}"
    local fw="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/arm64-serial.log"
    local qerr="$WORK/arm64-qemu.stderr"
    local cmds="$WORK/arm64-cmds.txt"

    cat > "$cmds" <<EOF
root
uname -a
/usr/local/bin/HB-P7-icon-assets-probe --icns /usr/local/share/p7-icon-fixtures/synth-multi.icns --alacritty /Applications/Alacritty.app/Contents/Resources/alacritty.icns --car /usr/local/share/p7-icon-fixtures/TestCarApp.app/Contents/Resources/Assets.car --app-icns /Applications/Alacritty.app --app-car /usr/local/share/p7-icon-fixtures/TestCarApp.app --app-generic /usr/local/share/p7-icon-fixtures/TestGenericApp.app --ref-in /usr/local/share/p7-icon-fixtures/host-golden.ref
C_CNT=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=\$C_CNT"
if [ "\$C_CNT" != "0" ]; then head -n 40 /Library/Logs/DiagnosticReports/* 2>/dev/null || true; fi
echo "HB_P7_ICON_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "HB_P7_ICON_ARM64_GATE_DONE" \
        "$qemu" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 1 \
        -bios "$fw" \
        -drive "if=none,id=esp,format=raw,file=$esp" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device \
        -display none -monitor none -no-reboot -no-shutdown \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$hfs" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -serial stdio || true

    local clean_log="$WORK/arm64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(=== |  SYNTH|  ALACRITTY|  CAR |  LS |CHECK |CRASH_CORPSES=|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Segmentation|Bus error|Illegal|Abort|Trap)" "$clean_log" | head -n 120 | sed 's/^/  [arm64-guest] /' || true
    check_probe_log arm64 "$clean_log"
}

run_guest_amd64() {
    echo "=== [4/4] Live amd64 cold-boot guest verification (qemu-system-x86_64 TCG) ==="
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    local sysroot="$BUILD_ROOT/sysroot-amd64"
    local probe_bin
    probe_bin=$(build_guest_probe amd64)
    local probe_arch
    probe_arch=$(lipo -archs "$probe_bin")
    [ "$probe_arch" = "x86_64" ] || { fail "[amd64] probe arch=$probe_arch"; return 1; }

    local clone="$WORK/sysroot-amd64-clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    overlay_sysroot_to_clone "$sysroot" "$clone" "$probe_bin"

    local img_base="$WORK/eden-amd64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [amd64] Building temp x86_64 image from sysroot-amd64..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch x86_64 --format real --root "$clone" -o "${img_base}.img" ) > "$WORK/mkimage-amd64.log" 2>&1 || {
        fail "[amd64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-amd64.log"
        return 1
    }

    local qemu="${QEMU:-/opt/homebrew/bin/qemu-system-x86_64}"
    local fw="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/amd64-serial.log"
    local qerr="$WORK/amd64-qemu.stderr"
    local cmds="$WORK/amd64-cmds.txt"

    cat > "$cmds" <<EOF
root
uname -a
/usr/local/bin/HB-P7-icon-assets-probe --icns /usr/local/share/p7-icon-fixtures/synth-multi.icns --alacritty /Applications/Alacritty.app/Contents/Resources/alacritty.icns --car /usr/local/share/p7-icon-fixtures/TestCarApp.app/Contents/Resources/Assets.car --app-icns /Applications/Alacritty.app --app-car /usr/local/share/p7-icon-fixtures/TestCarApp.app --app-generic /usr/local/share/p7-icon-fixtures/TestGenericApp.app --ref-in /usr/local/share/p7-icon-fixtures/host-golden.ref
C_CNT=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=\$C_CNT"
if [ "\$C_CNT" != "0" ]; then head -n 40 /Library/Logs/DiagnosticReports/* 2>/dev/null || true; fi
echo "HB_P7_ICON_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-360}" "HB_P7_ICON_AMD64_GATE_DONE" \
        "$qemu" -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$esp,format=raw,file.locking=off" \
        -drive "file=$hfs,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$fw" \
        -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio || true

    local clean_log="$WORK/amd64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(=== |  SYNTH|  ALACRITTY|  CAR |  LS |CHECK |CRASH_CORPSES=|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Segmentation|Bus error|Illegal|Abort|Trap)" "$clean_log" | head -n 120 | sed 's/^/  [amd64-guest] /' || true
    check_probe_log amd64 "$clean_log"
}

generate_fixtures
run_host_baseline

echo "=== [2/4] Static dual-arch sysroot hygiene ==="
case "$ARCH_MODE" in
    arm64) check_sysroot_hygiene arm64 ;;
    amd64) check_sysroot_hygiene amd64 ;;
    both)  check_sysroot_hygiene arm64; check_sysroot_hygiene amd64 ;;
    *)     echo "Unknown --arch: $ARCH_MODE" >&2; exit 2 ;;
esac

case "$ARCH_MODE" in
    arm64) run_guest_arm64 ;;
    amd64) run_guest_amd64 ;;
    both)  run_guest_arm64; run_guest_amd64 ;;
esac

echo "HB-P7-ICON-ASSETS-GATE: $( [ "$FAILS" = "0" ] && echo PASS || echo FAIL ) (FAILS=$FAILS PASSES=$PASSES ARCH=$ARCH_MODE)"
[ "$FAILS" = "0" ]
