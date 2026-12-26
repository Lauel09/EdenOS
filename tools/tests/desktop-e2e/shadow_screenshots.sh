#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# shadow_screenshots.sh -- Stage ShadowDemo.app into a private copy of a built
# arm64 sysroot, boot 2x software and Vulkan desktops, save the shadow-parity
# PNGs, and compare the same windows within 2 8-bit levels.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SRC=${1:-"$BUILD/gui-gate/sysroot-arm64"}
OUT=${2:-"$BUILD/evidence"}
WORK=$(mktemp -d /tmp/shadow-evidence.XXXXXX)
VM_PID=""
MNT=""
cleanup() {
    [ -z "$VM_PID" ] || kill "$VM_PID" 2>/dev/null || true
    [ -z "$VM_PID" ] || wait "$VM_PID" 2>/dev/null || true
    [ -z "$MNT" ] || hdiutil detach -force "$MNT" >/dev/null 2>&1 || true
    rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

echo "=== [1/5] Build stock-SDK ShadowDemo.app"
mkdir -p "$WORK/ShadowDemo.app/Contents/MacOS"
xcrun clang -arch arm64 -O2 -Wall -Wextra -isysroot "$(xcrun --sdk macosx --show-sdk-path)" \
    -mmacosx-version-min=11.0 -fobjc-arc -framework Cocoa \
    -o "$WORK/ShadowDemo.app/Contents/MacOS/ShadowDemo" \
    "$ROOT/tools/tests/desktop-e2e/shadow_parity_demo.m"
cat > "$WORK/ShadowDemo.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>ShadowDemo</string>
<key>CFBundleIdentifier</key><string>org.edenos.shadowdemo</string>
<key>CFBundleName</key><string>ShadowDemo</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>LSMinimumSystemVersion</key><string>11.0</string>
<key>NSHighResolutionCapable</key><true/>
<key>NSPrincipalClass</key><string>NSApplication</string>
</dict></plist>
PLIST
codesign -s - --force "$WORK/ShadowDemo.app" >/dev/null 2>&1 || true

echo "=== [2/5] Stage private sysroot and build 2x image"
cp -cR "$SRC" "$WORK/sysroot"
# Keep the Alacritty Dock tile/bundle, but make its executable non-executable
# only in this private test image so loginwindow does not auto-start it.
# On slow Vulkan boots its window maps after ShadowDemo and covers the scene;
# these screenshots do not need a terminal.
chmod 0644 "$WORK/sysroot/Applications/Alacritty.app/Contents/MacOS/alacritty"
cp -R "$WORK/ShadowDemo.app" "$WORK/sysroot/Applications/ShadowDemo.app"
mkdir -p "$WORK/sysroot/usr/local/bin"
cat > "$WORK/sysroot/usr/local/bin/shadowdemo-run" <<'RUN'
#!/bin/sh
while ! /bin/ps -axo command 2>/dev/null | /usr/bin/grep -q '/Dock.app/'; do sleep 1; done
exec /Applications/ShadowDemo.app/Contents/MacOS/ShadowDemo
RUN
chmod 755 "$WORK/sysroot/usr/local/bin/shadowdemo-run"
cat > "$WORK/sysroot/System/Library/LaunchDaemons/org.edenos.shadowdemo.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>org.edenos.shadowdemo</string>
<key>ProgramArguments</key><array>
<string>/bin/sh</string><string>/usr/local/bin/shadowdemo-run</string>
</array>
<key>RunAtLoad</key><true/>
<key>StandardOutPath</key><string>/dev/console</string>
<key>StandardErrorPath</key><string>/dev/console</string>
</dict></plist>
PLIST
EDEN_SYSROOT_ARM64="$WORK/sysroot" sh "$ROOT/tools/qemu/eden-desktop.sh" --arch arm64 \
    --autologin --headless --preset 2560x1600 --hidpi 2 --img-dir "$WORK/img" --prepare-img \
    > "$WORK/prepare.log" 2>&1

start_vm() { # IMG_DIR TAG
    EDEN_SYSROOT_ARM64="$WORK/sysroot" EDEN_QEMU_REL_MOUSE=1 EDEN_QEMU_HOLD_ON_RESET=1 \
        sh "$ROOT/tools/qemu/eden-desktop.sh" --arch arm64 --autologin --headless --reuse-img \
        --preset 2560x1600 --hidpi 2 --img-dir "$1" --qmp "$WORK/qmp-$2" \
        --serial-log "$WORK/serial-$2.log" > "$WORK/qemu-$2.log" 2>&1 &
    VM_PID=$!
}
stop_vm() {
    [ -z "$VM_PID" ] || kill "$VM_PID" 2>/dev/null || true
    [ -z "$VM_PID" ] || wait "$VM_PID" 2>/dev/null || true
    VM_PID=""
    sleep 1
}

echo "=== [3/5] Boot software 2x desktop and capture screenshots"
start_vm "$WORK/img" sw
python3 "$ROOT/tools/tests/desktop-e2e/shadow_capture.py" \
    --qmp "$WORK/qmp-sw" --serial "$WORK/serial-sw.log" --out "$OUT" --raw "$WORK/raw-sw"
for f in "$WORK/raw-sw"/*.ppm; do
    [ -f "$f" ] || continue
    cp "$f" "$OUT/$(basename "$f")"
done
stop_vm

echo "=== [4/5] Boot Vulkan 2x desktop and capture the same window scene"
cp -cR "$WORK/img" "$WORK/img-vk"
MNT="$WORK/mnt"
mkdir -p "$MNT"
hdiutil attach -imagekey diskimage-class=CRawDiskImage -nobrowse -mountpoint "$MNT" \
    "$WORK/img-vk/desktop.hfs.img" >/dev/null
/usr/bin/python3 - "$MNT/System/Library/LaunchDaemons/com.apple.WindowServer.plist" <<'PY'
import plistlib, sys
p = sys.argv[1]
with open(p, "rb") as f:
    d = plistlib.load(f)
d.setdefault("EnvironmentVariables", {})["EDEN_COMP_BACKEND"] = "vulkan"
with open(p, "wb") as f:
    plistlib.dump(d, f)
PY
hdiutil detach "$MNT" >/dev/null
MNT=""
start_vm "$WORK/img-vk" vk
python3 "$ROOT/tools/tests/desktop-e2e/shadow_capture.py" \
    --qmp "$WORK/qmp-vk" --serial "$WORK/serial-vk.log" --out "$WORK/vk-shots" --raw "$WORK/raw-vk"
for f in "$WORK/vk-shots"/*.png; do
    [ -f "$f" ] || continue
    cp "$f" "$OUT/shadow-2x-vulkan-$(basename "$f" | sed 's/^shadow-2x-//')"
done
for f in "$WORK/raw-vk"/*.ppm; do
    [ -f "$f" ] || continue
    cp "$f" "$OUT/shadow-2x-vulkan-$(basename "$f" | sed 's/^shadow-2x-//')"
done
grep -q "SLCompositor: backend=vulkan-" "$WORK/serial-vk.log" || {
    echo "FAIL Vulkan backend did not start" >&2
    grep "SLCompositor:" "$WORK/serial-vk.log" | head -3 >&2 || true
    exit 1
}
grep "SLCompositor:" "$WORK/serial-vk.log" | head -1
stop_vm

echo "=== [5/5] Compare software and Vulkan same-scene output"
python3 "$ROOT/tools/tests/desktop-e2e/shadow_compare.py" --scene windows \
    "$OUT/shadow-2x-active-inactive.ppm" "$OUT/shadow-2x-vulkan-active-inactive.ppm"
python3 "$ROOT/tools/tests/desktop-e2e/shadow_compare.py" --scene dock \
    "$OUT/shadow-2x-active-inactive.ppm" "$OUT/shadow-2x-vulkan-active-inactive.ppm"
python3 "$ROOT/tools/tests/desktop-e2e/shadow_compare.py" --scene menu \
    "$OUT/shadow-2x-context-menu.ppm" "$OUT/shadow-2x-vulkan-context-menu.ppm"
python3 "$ROOT/tools/tests/desktop-e2e/shadow_compare.py" --scene popup \
    "$OUT/shadow-2x-sound-popover.ppm" "$OUT/shadow-2x-vulkan-sound-popover.ppm"
echo "SHADOW SCREENSHOTS PASS $OUT"
