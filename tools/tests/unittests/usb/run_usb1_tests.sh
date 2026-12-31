#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../../../.." && pwd)
OUT_DIR="${USB1_TEST_OUT:-/tmp/usb1-xhci-test}"
mkdir -p "$OUT_DIR"
BIN="$OUT_DIR/usb1_xhci_test"

USB_SRC="$REPO_ROOT/Kernel/Extensions/IOUSBFamily/src"
USB_INC="$REPO_ROOT/Kernel/Extensions/IOUSBFamily/include"
XHCI_DIR="$REPO_ROOT/Kernel/Extensions/EdenXHCIPort"

echo "Building usb1_xhci_test with ASan + UBSan against REAL IOUSBFamily + EdenXHCIPort..."
clang++ -std=c++17 -g -O1 \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -Wno-deprecated-declarations -Wno-unused-parameter -Wno-sign-conversion \
    -Wno-inconsistent-missing-override -Wno-shadow -Wno-writable-strings \
    -I"$SCRIPT_DIR/host_iokit" \
    -I"$USB_INC" \
    -I"$USB_INC/IOKit/usb" \
    -I"$XHCI_DIR" \
    -I"$SCRIPT_DIR" \
    "$USB_SRC/IOUSBBus.cpp" \
    "$USB_SRC/IOUSBNub.cpp" \
    "$USB_SRC/IOUSBController.cpp" \
    "$USB_SRC/IOUSBControllerV2.cpp" \
    "$USB_SRC/IOUSBDevice.cpp" \
    "$USB_SRC/IOUSBInterface.cpp" \
    "$USB_SRC/IOUSBPipe.cpp" \
    "$USB_SRC/IOUSBPipeV2.cpp" \
    "$XHCI_DIR/EdenXHCIPort.cpp" \
    "$XHCI_DIR/EdenXHCIUSBBus.cpp" \
    "$XHCI_DIR/EdenXHCIMassStorageDisk.cpp" \
    "$SCRIPT_DIR/host_iokit_runtime.cpp" \
    "$SCRIPT_DIR/xhci_sim.cpp" \
    "$SCRIPT_DIR/usb1_xhci_test.cpp" \
    -lpthread -o "$BIN"

export ASAN_OPTIONS="detect_leaks=0:abort_on_error=0:halt_on_error=1:print_stacktrace=1"
export UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1"

if [ $# -gt 0 ]; then
    exec "$BIN" "$@"
fi

TOTAL_FAIL=0
TOTAL_CASES=29
for t in f1 f2 f3 f4 f5 f6 r1 r2 r3 r4 r5 r6 r7 r8 r9 r10 r11 r12 r13 r14 r15 r16 r17 r18 r19 r20 r21 r22 r23; do
    echo ""
    echo "--------------------------------------------------------------------"
    echo "Running case: $t"
    echo "--------------------------------------------------------------------"
    if "$BIN" "$t"; then
        echo "CASE $t: PASS"
    else
        RC=$?
        echo "CASE $t: FAIL (exit=$RC)"
        TOTAL_FAIL=$((TOTAL_FAIL + 1))
    fi
done

echo ""
echo "===================================================================="
if [ "$TOTAL_FAIL" -eq 0 ]; then
    echo "ALL $TOTAL_CASES CASES PASSED (ASan + UBSan clean)"
    exit 0
else
    echo "FAILED CASES: $TOTAL_FAIL / $TOTAL_CASES"
    exit 1
fi
