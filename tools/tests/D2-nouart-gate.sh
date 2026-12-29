#!/bin/sh
# D2 gate: --laptop --no-serial (a real laptop, no COM1) boots all the way to
# the graphical console.  The loader must not leave OVMF with pending ConOut
# work at ExitBootServices: that made EBS never return with no UART.
#
#   1. Build the exact USB stick image a laptop would boot (xnu-boot.sh).
#   2. Boot it with -serial none and dump the framebuffer late (after boot),
#      because no marker can arrive on the absent serial line.
#   3. Require the GUI framebuffer (1280x800, >1% non-black), not OVMF's
#      initial "Guest has not initialized the display" VGA banner.
#
# Usage: tools/tests/D2-nouart-gate.sh [--out-prefix out/D2-nouart]
# Prints PASS or a specific failure; exit 0/1.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$ROOT/tools/lib/qemu.sh"
cd "$ROOT"
P=out/D2-nouart
[ "${1:-}" = --out-prefix ] && P=$2
fail() { echo "D2-nouart FAIL: $*"; exit 1; }

mkdir -p "$P"
# --image-only builds fat/, root.img, usb.img and a fresh vars.fd; no QEMU.
sh tools/xnu-boot.sh --arch x86_64 --laptop --no-build --fast --reuse-image --image-only \
    --boot-args eden_ci_probe=1 --out "$P/img" > "$P/image.log" 2>&1 ||
    fail "image build failed (see $P/image.log)"
grep -q 'usbdisk: OK' "$P/image.log" ||
    fail "usb.img did not verify (see $P/image.log)"
if [ ! -f "$P/img/vars.fd" ]; then
    eden_qemu_select amd64 --firmware
    [ -n "$EDEN_QEMU_FW_VARS" ] && [ -f "$EDEN_QEMU_FW_VARS" ] ||
        fail "OVMF variable store not found for $EDEN_QEMU_FW (set EDEN_FW_VARS_AMD64)"
    cp "$EDEN_QEMU_FW_VARS" "$P/img/vars.fd"
fi

python3 tools/tests/legacy/D2-nouart-shot.py "$P/img" "$ROOT/$P/screen.ppm" 90 \
    > "$P/shot.log" 2>&1 ||
    fail "no-serial boot/screendump failed (see $P/shot.log)"
[ -s "$P/screen.ppm" ] || fail "no framebuffer dump (see $P/shot.log)"

size=$(python3 - "$P/screen.ppm" <<'PY'
import sys
with open(sys.argv[1], "rb") as f:
    head = f.read(64).split()
print(head[1].decode() + "x" + head[2].decode() if head[:1] == [b"P6"] else "bad-ppm")
PY
)
case "$size" in
    2048x2048|1280x800) ;;
    *) fail "framebuffer is $size (expected 2048x2048 GUI; OVMF banner is 640x480)" ;;
esac

# The loader publishes boot_args in guest memory; read CommandLine back.
grep -q '^D2-CMDLINE=' "$P/shot.log" ||
    fail "no guest boot-args marker (see $P/shot.log)"
cmdline=$(sed -n 's/^D2-CMDLINE=//p' "$P/shot.log" | tail -1)
case "$cmdline" in
    *serial=3*) fail "no-UART boot still passes serial=3 to XNU: '$cmdline'" ;;
esac

python3 tools/fbcheck.py "$P/screen.ppm" --min-nonblack 0.01 > "$P/fbcheck.txt" 2>&1 ||
    fail "no-serial framebuffer is blank (see $P/fbcheck.txt)"

echo "D2-nouart PASS: no-UART boot reached the GUI ($size), no serial=3 in '$cmdline'; $(grep -o 'non-black [0-9.]*%' "$P/fbcheck.txt" | head -1)"
