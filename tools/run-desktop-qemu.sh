#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# run-desktop-qemu.sh -- Launch EdenOS interactively in QEMU (-display cocoa)
# without gate-cmds.sh interfering, using the staged sysroot for arm64 or amd64.
# Usage: sh tools/run-desktop-qemu.sh [--arch arm64|amd64] [--reuse-img]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH="arm64"
REUSE=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH="$2"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --reuse-img) REUSE=1; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64] [--reuse-img]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
OUT="/tmp/eden-desktop-live/$ARCH"
mkdir -p "$OUT"

if [ "$ARCH" = "arm64" ]; then
    SYS="$BUILD/sysroot-arm64"; MKA="arm64"
elif [ "$ARCH" = "amd64" ]; then
    SYS="$BUILD/sysroot-amd64"; MKA="x86_64"
else
    echo "Invalid --arch: $ARCH (use arm64 or amd64)" >&2; exit 2
fi

if [ "$REUSE" != "1" ] || [ ! -f "$OUT/desktop.hfs.img" ]; then
    # Ensure interactive login (password: eden) and remove any leftover gate-cmds.sh
    rm -f "$SYS/etc/eden-autologin" "$SYS/usr/local/share/gate-cmds.sh"
    mkdir -p "$SYS/etc"
    printf 'eden\n' > "$SYS/etc/eden-login-user"
    [ -f "$SYS/etc/eden-passwd" ] || printf 'eden:edUX.Y0I3hXPQ:501:20::0:0:Eden User:/var/root:/bin/zsh\n' > "$SYS/etc/eden-passwd"
    echo "=== [$ARCH] Building interactive disk image at $OUT/desktop.img ==="
    sh "$ROOT/tools/mkimage.sh" --arch "$MKA" --format real --hfs-free-mb 128 \
        --root "$SYS" -o "$OUT/desktop.img"
fi

ESP="$OUT/desktop.esp.img"
HFS="$OUT/desktop.hfs.img"

echo "=== [$ARCH] Booting EdenOS interactively in QEMU (-display cocoa) ==="
echo "    Login user: eden  |  password: eden"
if [ "$ARCH" = "arm64" ]; then
    exec /opt/homebrew/bin/qemu-system-aarch64 \
        -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 2 \
        -bios /opt/homebrew/share/qemu/edk2-aarch64-code.fd \
        -drive "if=none,id=esp,format=raw,file=$ESP,file.locking=off" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$HFS,file.locking=off" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device virtio-gpu-pci \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -snapshot -display cocoa -serial stdio
else
    exec /opt/homebrew/bin/qemu-system-x86_64 \
        -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$ESP,format=raw,file.locking=off" \
        -drive "file=$HFS,format=raw,file.locking=off" \
        -drive if=pflash,format=raw,readonly=on,file=/opt/homebrew/share/qemu/edk2-x86_64-code.fd \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -snapshot -display cocoa -serial stdio
fi
