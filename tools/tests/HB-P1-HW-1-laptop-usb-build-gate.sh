#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# P1-HW-1 (Step 1): amd64 kernel, BOOTX64.EFI, and laptop usb.img build +
# verification gate. Compile and image-layout verification ONLY (zero QEMU boot).
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)"
BUILD_DIR="${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/.." && pwd)/build}"
SYSROOT="${XNU_BOOT_AMD64_SYSROOT:-$BUILD_DIR/sysroot-amd64}"
OUT="${P1_HW_1_OUT:-$ROOT/out/p1-hw-1-usb}"
TMPDIR_GATE="$(mktemp -d "${TMPDIR:-/tmp}/p1-hw-1-gate.XXXXXX")"
trap 'rm -rf "$TMPDIR_GATE"' EXIT INT TERM

if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix)"
    if [ -d "$BREW_PREFIX/opt/llvm/bin" ]; then
        PATH="$BREW_PREFIX/opt/llvm/bin:$PATH"
    fi
    if [ -d "$BREW_PREFIX/bin" ]; then
        PATH="$BREW_PREFIX/bin:$PATH"
    fi
    export PATH
fi

fail() {
    printf 'FAIL: %s\n' "$*" >&2
    exit 1
}

pass() {
    printf 'PASS: %s\n' "$*"
}

echo "=== [1/5] Rebuild and verify BOOTX64.EFI (PE32+ x86_64, subsystem 10, zero-AVX, loader.log) ==="
sh "$ROOT/tools/bootloader/build.sh"
LOADER="$ROOT/tools/bootloader/BOOTX64.EFI"
[ -f "$LOADER" ] || fail "missing $LOADER"

python3 - "$LOADER" <<'PY'
import struct, sys

path = sys.argv[1]
data = open(path, "rb").read()
if data[:2] != b"MZ":
    sys.exit("BOOTX64.EFI missing MZ header")
pe_off = struct.unpack_from("<I", data, 0x3C)[0]
if data[pe_off:pe_off + 4] != b"PE\x00\x00":
    sys.exit("BOOTX64.EFI missing PE signature")
machine = struct.unpack_from("<H", data, pe_off + 4)[0]
if machine != 0x8664:
    sys.exit(f"BOOTX64.EFI wrong PE machine: 0x{machine:04x} (expected 0x8664)")
opt_off = pe_off + 24
opt_magic = struct.unpack_from("<H", data, opt_off)[0]
if opt_magic != 0x020B:
    sys.exit(f"BOOTX64.EFI not PE32+: 0x{opt_magic:04x}")
subsystem = struct.unpack_from("<H", data, opt_off + 68)[0]
if subsystem != 10:
    sys.exit(f"BOOTX64.EFI wrong subsystem: {subsystem} (expected 10 EFI_APPLICATION)")
needle = "\\ravyn\\loader.log".encode("utf-16-le")
if needle not in data:
    sys.exit("BOOTX64.EFI missing UTF-16LE \\ravyn\\loader.log path")
print(f"PE32+ OK: {path} ({len(data)} bytes, machine=0x{machine:04x}, subsystem={subsystem}, loader.log=present)")
PY

OBJDUMP=""
if command -v llvm-objdump >/dev/null 2>&1; then
    OBJDUMP="llvm-objdump"
elif command -v objdump >/dev/null 2>&1; then
    OBJDUMP="objdump"
else
    fail "neither llvm-objdump nor objdump found in PATH"
fi

AVX_HITS="$("$OBJDUMP" -d "$LOADER" | grep -E '\b(v[a-z0-9]+|ymm[0-9]+|zmm[0-9]+|k[0-7])\b' | grep -E '\b(vmov|vadd|vsub|vmul|vdiv|vxor|vor|vand|vpxor|vpadd|vpsub|vfmadd|vfmsub|vfnmadd|vfnmsub|vzeroupper|vzeroall|vbroadcast|vperm|vpshuf|vpinsr|vpextr|ymm[0-9]+|zmm[0-9]+)' || true)"
if [ -n "$AVX_HITS" ]; then
    printf '%s\n' "$AVX_HITS" | head -n 20 >&2
    fail "BOOTX64.EFI contains AVX/AVX2/FMA instructions"
fi
pass "BOOTX64.EFI verified (PE32+ x86_64, subsystem 10, zero-AVX, \\ravyn\\loader.log)"

echo "=== [2/5] Verify amd64 kernel and core userland binaries (zero leaks, zero-AVX) ==="
KERNEL="$SYSROOT/System/Library/Kernels/kernel"
[ -f "$KERNEL" ] || fail "missing amd64 kernel at $KERNEL"
KERNEL_FILE_OUT="$(file "$KERNEL")"
printf '%s\n' "$KERNEL_FILE_OUT"
case "$KERNEL_FILE_OUT" in
    *"Mach-O 64-bit"*x86_64*) ;;
    *) fail "kernel is not Mach-O 64-bit x86_64: $KERNEL_FILE_OUT" ;;
esac
KERNEL_DYLIBS="$(otool -L "$KERNEL" 2>/dev/null | tail -n +2 | sed '/^[[:space:]]*$/d' || true)"
if [ -n "$KERNEL_DYLIBS" ]; then
    printf '%s\n' "$KERNEL_DYLIBS" >&2
    fail "amd64 kernel unexpectedly references shared libraries"
fi

sh "$ROOT/tools/fleet/verify-bin.sh" amd64 \
    "$SYSROOT/bin/sh" \
    "$SYSROOT/sbin/launchd" \
    "$SYSROOT/usr/lib/dyld"
pass "amd64 kernel + core userland verified"

echo "=== [3/5] Build laptop usb.img via xnu-boot.sh --arch x86_64 --laptop --build-only (no QEMU) ==="
sh "$ROOT/tools/xnu-boot.sh" --arch x86_64 --laptop --build-only --out "$OUT"
USB_IMG="$OUT/usb.img"
[ -f "$USB_IMG" ] || fail "expected $USB_IMG after build"
pass "xnu-boot.sh --arch x86_64 --laptop --build-only completed without QEMU"

echo "=== [4/5] Positive verification of usb.img (usbdisk.py verify + mtools FAT32 inspection) ==="
USB_VERIFY="$(python3 "$ROOT/tools/image/usbdisk.py" verify "$USB_IMG")"
printf '%s\n' "$USB_VERIFY"
case "$USB_VERIFY" in
    *"Apple_HFS root partition"*"unique partition UUID"*"no rd=md0"*) ;;
    *) fail "default usb.img is not a partition-root image: $USB_VERIFY" ;;
esac

command -v minfo >/dev/null 2>&1 || fail "mtools (minfo) not found in PATH"
command -v mdir >/dev/null 2>&1 || fail "mtools (mdir) not found in PATH"
command -v mtype >/dev/null 2>&1 || fail "mtools (mtype) not found in PATH"

ESP_IMG="${USB_IMG}@@1048576"
MINFO_OUT="$(minfo -i "$ESP_IMG")"
printf '%s\n' "$MINFO_OUT" | grep -q 'FAT32' || fail "ESP is not FAT32"
printf '%s\n' "$MINFO_OUT" | grep -q 'RAVYNUSB' || fail "ESP missing RAVYNUSB volume label"

mdir -i "$ESP_IMG" ::/EFI/BOOT | grep -qi 'BOOTX64' || fail "ESP missing /EFI/BOOT/BOOTX64.EFI"
mdir -i "$ESP_IMG" ::/System/Library/Kernels | grep -qi 'kernel' || fail "ESP missing /System/Library/Kernels/kernel"
if mdir -i "$ESP_IMG" ::/ravyn 2>/dev/null | grep -qi 'root.img'; then
    fail "default partition-root ESP still contains /ravyn/root.img"
fi
if mtype -i "$ESP_IMG" ::/boot-args 2>/dev/null | grep -q 'rd=md0'; then
    fail "default partition-root ESP /boot-args still asks for rd=md0"
fi

USB_BYTES="$(stat -f '%z' "$USB_IMG" 2>/dev/null || stat -c '%s' "$USB_IMG")"
USB_SHA256="$(shasum -a 256 "$USB_IMG" | awk '{print $1}')"
printf 'USB_IMAGE_PATH=%s\n' "$USB_IMG"
printf 'USB_IMAGE_BYTES=%s\n' "$USB_BYTES"
printf 'USB_IMAGE_SHA256=%s\n' "$USB_SHA256"
pass "positive usb.img verification passed"

echo "=== [5/5] Negative verification: usbdisk.py verify must reject truncated and GPT-corrupted copies ==="
TRUNC_IMG="$TMPDIR_GATE/usb-truncated.img"
dd if="$USB_IMG" of="$TRUNC_IMG" bs=1048576 count=2 2>/dev/null
if python3 "$ROOT/tools/image/usbdisk.py" verify "$TRUNC_IMG" >/dev/null 2>&1; then
    fail "usbdisk.py verify unexpectedly accepted truncated usb.img"
fi
pass "negative test 1: truncated usb.img rejected"

CORRUPT_IMG="$TMPDIR_GATE/usb-corrupt-gpt.img"
if cp -c "$USB_IMG" "$CORRUPT_IMG" 2>/dev/null; then
    :
else
    cp "$USB_IMG" "$CORRUPT_IMG"
fi
python3 - "$CORRUPT_IMG" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(512)
    f.write(b"BADGPT!!")
PY
if python3 "$ROOT/tools/image/usbdisk.py" verify "$CORRUPT_IMG" >/dev/null 2>&1; then
    fail "usbdisk.py verify unexpectedly accepted GPT-corrupted usb.img"
fi
pass "negative test 2: GPT-corrupted usb.img rejected"

echo "ALL CHECKS PASSED: P1-HW-1 laptop usb.img build & verification gate"
