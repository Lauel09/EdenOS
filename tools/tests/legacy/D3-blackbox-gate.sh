#!/bin/sh
# D3 step 1 gate: a --laptop --no-serial boot leaves a readable loader log on
# the stick's ESP, written through UEFI SimpleFileSystem before EBS.
#
#   1. Build the exact USB stick image (usbdisk.py verify).
#   2. Boot it with -serial none; nothing can be checked over a UART.
#   3. Read \\ravyn\\loader.log back from usb.img on the host with mtools and
#      check every expected line individually (tools/tests/D3-blackbox.host.txt).
#
# Usage: tools/tests/D3-blackbox-gate.sh [--out-prefix out/D3-blackbox]
# Prints PASS or the first specific failure; exit 0/1.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
P=out/D3-blackbox
[ "${1:-}" = --out-prefix ] && P=$2
fail() { echo "D3-blackbox FAIL: $*"; exit 1; }

mkdir -p "$P/img"
tools/xnu-boot.sh --laptop --no-build --fast --reuse-image --image-only \
    --out "$P/img" > "$P/image.log" 2>&1 ||
    fail "image build failed (see $P/image.log)"
grep -q 'usbdisk: OK' "$P/image.log" ||
    fail "usb.img did not verify (see $P/image.log)"

python3 tools/tests/D3-blackbox-boot.py "$ROOT/$P/img" 45 > "$P/boot.log" 2>&1 ||
    fail "no-serial boot failed (see $P/boot.log)"

python3 tools/image/usbdisk.py read "$P/img/usb.img" ravyn/loader.log \
    > "$P/loader.log" 2> "$P/read.err" ||
    fail "cannot read ravyn/loader.log from the ESP (see $P/read.err)"
[ -s "$P/loader.log" ] || fail "ravyn/loader.log is empty (see $P/loader.log)"

# Per-check: each expected line from the host-run fixture must be present.
while IFS= read -r want; do
    [ -n "$want" ] || continue
    case "$want" in \#*) continue ;; esac
    grep -aF "$want" "$P/loader.log" > /dev/null ||
        fail "missing '$want' in $P/loader.log"
done < tools/tests/D3-blackbox.host.txt

# The no-UART marker must not reach the kernel command line.
if grep -a '^\[loader\] INFO: kernel command line:' "$P/loader.log" |
   grep -q 'serial=3'; then
    fail "no-UART boot still passed serial=3"
fi

echo "D3-blackbox PASS: no-serial boot left $(wc -l < "$P/loader.log") lines on the ESP ($P/img/usb.img)"
