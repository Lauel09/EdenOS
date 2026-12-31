#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Host ASan/UBSan tests of the FreeBSD USB descriptor parser and its glue,
# and of the whole stack on a simulated xHCI controller.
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

mkdir "$OUT/stack"
for f in "$W"/freebsd/dev/usb/*.c "$W"/freebsd/dev/usb/controller/*.c "$W"/freebsd/dev/usb/quirk/*.c \
    "$W"/freebsd/dev/usb/input/*.c "$W"/freebsd/dev/hid/*.c \
    "$W"/glue/*.c "$T/stack_test.c" "$T/hid_test.c"; do
    # Upstream adds offsets to null pointers (usbd_get_iface); nothing reads them.
    # Its HID sign extension shifts into the sign bit (hid.c, hid_get_data).
    case $f in
    */freebsd/dev/hid/hid.c) X=-fno-sanitize=shift ;;
    */freebsd/*) X=-fno-sanitize=pointer-overflow ;;
    *) X= ;;
    esac
    $CC $SAN $X $KF -Wno-unused-variable -iquote "$T" -iquote "$W/glue" -c "$f" -o "$OUT/stack/$(basename "$f" .c).o"
done
$CC $SAN -iquote "$T" -c "$T/sim_xhci.c" -o "$OUT/stack/sim_xhci.o"
$CC $SAN "$OUT"/stack/*.o "$OUT/host_osdep.o" -lpthread -o "$OUT/stack_test"
"$OUT/stack_test" 2>"$OUT/stack.log" || { cat "$OUT/stack.log" >&2; exit 1; }
# The root hub must reach the configured-device hook.
grep -q 'IOUSBFamily: usbus0 addr 1 ' "$OUT/stack.log" || {
    cat "$OUT/stack.log" >&2
    echo "CHECK root_hub_configured: FAIL"
    exit 1
}
# The sources print through the glue, to stderr.
grep "^CHECK" "$OUT/stack.log"
