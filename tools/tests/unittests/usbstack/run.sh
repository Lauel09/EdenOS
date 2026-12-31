#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Host ASan/UBSan tests of the FreeBSD USB descriptor parser and its glue.
set -eu
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
W=$ROOT/Kernel/Extensions/IOUSBFamily
T=$ROOT/tools/tests/unittests/usbstack
OUT=$(mktemp -d "${TMPDIR:-/tmp}/usbstack.XXXXXX")
trap 'rm -rf "$OUT"' EXIT
CC=${CC:-clang}
SAN="-fsanitize=address,undefined -fno-sanitize-recover=all -g -O1"
KF="-std=gnu11 -ffreestanding -fno-builtin -nostdlibinc -D_KERNEL -DUSB_GLOBAL_INCLUDE_FILE=\"eden_usb_global.h\" -I$W/compat -I$W/freebsd -I$W/freebsd/dev/usb -Wall -Wno-unused-function"
for f in "$W/freebsd/dev/usb/usb_parse.c" "$W/glue/eden_usb_sync.c" "$W/glue/eden_usb_bus.c" "$T/port_test.c"; do
    $CC $SAN $KF -c "$f" -o "$OUT/$(basename "$f" .c).o"
done
$CC $SAN -iquote "$W/compat" -c "$T/host_osdep.c" -o "$OUT/host_osdep.o"
$CC $SAN "$OUT"/*.o -lpthread -o "$OUT/port_test"
"$OUT/port_test"
