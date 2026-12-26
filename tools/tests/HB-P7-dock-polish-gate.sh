#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-dock-polish-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) E2E gate for
# P7-T8 macOS-Grade Dock.app Polish (High-Res Icons, Light/Dark Frosted Glass,
# Parabolic Hover Magnification & Tooltips, Live Running Dots & Transient Tiles,
# Launch Bounce, Right-Click Context Menu Persistence, and /Applications Stack).
# Usage: tools/tests/HB-P7-dock-polish-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT=""
CLEAN_OUT=0
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

if [ -z "$OUT" ]; then
    OUT=$(mktemp -d /tmp/hb-p7-dock-polish-gate.XXXXXX)
    CLEAN_OUT=1
else
    mkdir -p "$OUT"
    OUT=$(CDPATH= cd -- "$OUT" && pwd -P)
fi

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
FLEET_DIR="/Users/ariya/eden-os/fleet"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -d "$SDK_ARM64/usr/include" ] || SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/dock-polish/DockProbeApp.m"
QMP_DRIVER="$ROOT/tools/tests/dock-polish/dock-polish-qmp.py"
ARM64_TIMEOUT="${DOCK_GATE_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${DOCK_GATE_AMD64_TIMEOUT:-360}"

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    rm -f "$FLEET_DIR/x86-boot-allowed"
    if [ "$CLEAN_OUT" = 1 ] && [ -n "$OUT" ] && [ -d "$OUT" ]; then
        rm -rf "$OUT"
    fi
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o
        o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"
            continue
        fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-dock-polish %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-dock-polish %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_binary() {
    local bin="$1" want_arch="$2" got_arch
    got_arch=$(lipo -archs "$bin" 2>/dev/null || true)
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: lipo -archs $bin = '$got_arch' (expected '$want_arch')" >&2
        return 1
    fi
    if otool -L "$bin" | tail -n +2 | grep -Eq '/opt/homebrew|/usr/local'; then
        echo "FAIL: forbidden host library link in $bin:" >&2
        otool -L "$bin" >&2
        return 1
    fi
    printf "  OK  [%s] %s\n" "$got_arch" "$bin"
}

generate_probe_icns() {
    local out_icns="$1"
    python3 - "$out_icns" <<'PY'
import struct, sys, zlib

def make_png(w, h):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            r = int(40 + 200 * x / max(1, w - 1))
            g = int(60 + 180 * y / max(1, h - 1))
            b = int(220 - 150 * x / max(1, w - 1))
            raw.extend((r, g, b, 255))
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")

png = make_png(128, 128)
entry = b"ic07" + struct.pack(">I", 8 + len(png)) + png
icns = b"icns" + struct.pack(">I", 8 + len(entry)) + entry
open(sys.argv[1], "wb").write(icns)
PY
}

build_and_stage() {
    local arch_tag="$1" target="$2" sdk="$3" sysroot="$4" lipo_want="$5" dir="$6"

    mkdir -p "$sysroot/System/Library/CoreServices/Dock.app/Contents/MacOS" \
             "$sysroot/System/Library/LaunchAgents" \
             "$sysroot/usr/local/share/DockProbeApp.app/Contents/MacOS" \
             "$sysroot/usr/local/share/DockProbeApp.app/Contents/Resources"

    # 1. Build & stage /System/Library/CoreServices/Dock.app
    local dock_bin="$sysroot/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
    "$TC/usr/bin/clang" --target="$target" --sysroot="$sdk" -mmacos-version-min=10.15 \
        -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-deprecated-declarations \
        -I"$ROOT/CoreServices/Dock" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$ROOT/Frameworks" \
        -I"$ROOT/include" \
        -I"$sysroot/usr/include" \
        -iframework "$sdk/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/PrivateFrameworks" \
        -fuse-ld="$TC/usr/bin/ld64" \
        -L"$sdk/usr/lib/system" -L"$sysroot/usr/lib" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        -o "$dock_bin" \
        "$ROOT/CoreServices/Dock"/*.m \
        "$ROOT/CoreServices/Dock"/*.c \
        -lHarmonyShellUI -lSystem -lobjc -lpthread \
        -framework Foundation -framework CoreFoundation -framework CoreGraphics \
        -framework CoreText -framework CoreUI \
        -framework IOSurface -framework IOKit -framework SkyLight \
        -framework CoreServices -framework LaunchServices \
        > "$dir/build-dock.log" 2>&1 || { echo "FAIL: build Dock ($arch_tag)" >&2; cat "$dir/build-dock.log" >&2; return 1; }
    chmod 755 "$dock_bin"
    cp -f "$ROOT/CoreServices/Dock/Info.plist" "$sysroot/System/Library/CoreServices/Dock.app/Contents/Info.plist"
    cp -f "$ROOT/CoreServices/Dock/com.apple.Dock.agent.plist" "$sysroot/System/Library/LaunchAgents/com.apple.Dock.agent.plist"

    # 2. Build & stage unpinned test app /usr/local/share/DockProbeApp.app
    local probe_app="$sysroot/usr/local/share/DockProbeApp.app"
    local probe_bin="$probe_app/Contents/MacOS/DockProbeApp"
    "$TC/usr/bin/clang" --target="$target" --sysroot="$sdk" -mmacos-version-min=10.15 \
        -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-deprecated-declarations \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$ROOT/Frameworks" \
        -iframework "$sdk/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/PrivateFrameworks" \
        -fuse-ld="$TC/usr/bin/ld64" \
        -L"$sdk/usr/lib/system" -L"$sysroot/usr/lib" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        -o "$probe_bin" \
        "$PROBE_SRC" \
        -lSystem -framework CoreFoundation -framework IOSurface -framework SkyLight \
        > "$dir/build-probeapp.log" 2>&1 || { echo "FAIL: build DockProbeApp ($arch_tag)" >&2; cat "$dir/build-probeapp.log" >&2; return 1; }
    chmod 755 "$probe_bin"
    generate_probe_icns "$probe_app/Contents/Resources/DockProbeApp.icns"
    cat > "$probe_app/Contents/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>DockProbeApp</string>
<key>CFBundleIdentifier</key><string>org.edenos.DockProbeApp</string>
<key>CFBundleName</key><string>DockProbeApp</string>
<key>CFBundleIconFile</key><string>DockProbeApp</string>
<key>CFBundlePackageType</key><string>APPL</string>
</dict></plist>
PLIST

    # 3. Verify strict arch isolation & zero host links
    verify_binary "$dock_bin" "$lipo_want" || return 1
    verify_binary "$probe_bin" "$lipo_want" || return 1
}

verify_dock_geometry() {
    local arch_tag="$1" dir="$2"
    python3 - "$arch_tag" "$dir" <<'PY'
import os, re, sys

arch, d = sys.argv[1], sys.argv[2]
ppm_path = os.path.join(d, "probe_dim.ppm")
ser_path = os.path.join(d, "serial.log")

if not os.path.exists(ppm_path) or not os.path.exists(ser_path):
    print(f"  FAIL  [{arch}] DOCK_DISPLAY_GEOMETRY_AND_CENTERING (missing probe_dim.ppm or serial.log)", flush=True)
    sys.exit(1)

data = open(ppm_path, "rb").read(256)
toks = []
i = 2
while len(toks) < 3 and i < len(data):
    while i < len(data) and data[i] in b" \t\r\n":
        i += 1
    if i < len(data) and data[i] == ord("#"):
        while i < len(data) and data[i] != ord("\n"):
            i += 1
        continue
    j = i
    while j < len(data) and data[j] not in b" \t\r\n":
        j += 1
    toks.append(data[i:j].decode("ascii"))
    i = j
fb_w, fb_h = int(toks[0]), int(toks[1])

ser = open(ser_path, "rb").read().decode("utf-8", "replace").replace("\r", "")
timed_out = "DOCK: display geometry wait timed out" in ser

matches = list(re.finditer(
    r"ready=1\s+pid=\d+\s+x=(\d+)\s+y=(\d+)\s+w=(\d+)\s+h=(\d+)\s+disp_w=(\d+)\s+disp_h=(\d+)\s+scale=([0-9.]+)",
    ser,
))
if not matches:
    print(f"  FAIL  [{arch}] DOCK_DISPLAY_GEOMETRY_AND_CENTERING (no ready=1 disp_w/disp_h telemetry in serial.log)", flush=True)
    sys.exit(1)

m = matches[-1]
x, y, w, h, disp_w, disp_h = map(int, m.groups()[:6])
scale = float(m.group(7))
center_err = abs((x + w // 2) - (disp_w // 2))
bottom_gap = disp_h - (y + h)
ok = (
    disp_w == fb_w
    and disp_h == fb_h
    and center_err <= 1
    and x >= 0
    and y >= 0
    and x + w <= disp_w
    and y + h <= disp_h
    and bottom_gap <= 32
)
tag = "PASS" if ok else "FAIL"
print(
    f"  {tag}  [{arch}] DOCK_DISPLAY_GEOMETRY_AND_CENTERING "
    f"(disp={disp_w}x{disp_h} fb={fb_w}x{fb_h} scale={scale:.1f} rect=({x},{y} {w}x{h}) "
    f"center_err={center_err}px bottom_gap={bottom_gap}px timed_out={timed_out})",
    flush=True,
)
sys.exit(0 if ok else 1)
PY
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage arm64 aarch64-apple-darwin "$SDK_ARM64" "$SYSROOT_ARM64" arm64 "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/dock-polish.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage arm64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1; }
    release_buildlock

    acquire_bootslot
    local rc=0
    python3 "$QMP_DRIVER" arm64 "$dir" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/dock-polish.esp.img,file.locking=off" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/dock-polish.hfs.img,file.locking=off" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device ramfb \
        -device virtio-rng-device \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -qmp "pipe:$dir/qmp" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || rc=$?
    release_bootslot
    if [ "$rc" -eq 0 ]; then
        verify_dock_geometry arm64 "$dir" || rc=$?
    fi
    return "$rc"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage amd64 x86_64-apple-darwin "$SDK_AMD64" "$SYSROOT_AMD64" x86_64 "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/dock-polish.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage amd64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1; }
    release_buildlock

    mkdir -p "$FLEET_DIR"
    touch "$FLEET_DIR/x86-boot-allowed"
    acquire_bootslot
    local rc=0
    python3 "$QMP_DRIVER" amd64 "$dir" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -vga none -device virtio-gpu-pci,xres=1440,yres=900 \
        -drive "file=$dir/dock-polish.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/dock-polish.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -qmp "pipe:$dir/qmp" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || rc=$?
    release_bootslot
    rm -f "$FLEET_DIR/x86-boot-allowed"
    if [ "$rc" -eq 0 ]; then
        verify_dock_geometry amd64 "$dir" || rc=$?
    fi
    return "$rc"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-dock-polish-gate: ARM64 (HVF) ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-dock-polish-gate: AMD64 (TCG) ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-DOCK-POLISH-GATE: PASS (FAILS=0)"
    exit 0
fi
echo "HB-P7-DOCK-POLISH-GATE: FAIL (FAILS=$TOTAL_FAILS)"
exit 1
