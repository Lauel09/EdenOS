#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Lauel09
# Contributor email: 19989996+Lauel09@users.noreply.github.com
# Year: 2026
#
# HB-L6-NVME-stuck-cmd: stuck NVMe commands must complete within 30 s, the
# bounce buffer must not be reused while the drive can still DMA into it,
# and a read must succeed after a controller reset. Host-only simulation
# (see tools/tests/unittests/nvme/nvme_stuck_cmd_test.c); no hardware.
#
# Usage: sh tools/tests/HB-L6-nvme-stuck-cmd-gate.sh [--host-only]
set -eu
. "$(dirname -- "$0")/lib/gate-common.sh"
GATE_REQUIRE_TC=0
gate_init "HB-L6-NVME-stuck-cmd" --host-only "$@"

SRC="$GATE_ROOT/tools/tests/unittests/nvme/nvme_stuck_cmd_test.c"
PORT="$GATE_ROOT/Kernel/Extensions/IONVMEFamily/NVMeRecovery.c"
INC="$GATE_ROOT/Kernel/Extensions/IONVMEFamily"
CFLAGS="-std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined"

gate_info "ported recovery logic"
cc $CFLAGS -I"$INC" -o "$GATE_OUT/nvme-stuck-ported" "$SRC" "$PORT"
"$GATE_OUT/nvme-stuck-ported" > "$GATE_OUT/nvme-stuck-ported.out" || \
    { cat "$GATE_OUT/nvme-stuck-ported.out"; gate_die "ported run failed"; }
cat "$GATE_OUT/nvme-stuck-ported.out"
grep -q '^FAILS=0$' "$GATE_OUT/nvme-stuck-ported.out" || gate_die "ported FAILS != 0"

# The present-behaviour model must still fail: the test has to detect the defect.
gate_info "present model must fail"
cc $CFLAGS -DNVME_TEST_PRESENT -o "$GATE_OUT/nvme-stuck-present" "$SRC"
if "$GATE_OUT/nvme-stuck-present" > "$GATE_OUT/nvme-stuck-present.out"; then
    cat "$GATE_OUT/nvme-stuck-present.out"
    gate_die "present model passed; the test no longer detects the stuck-command defect"
fi
cat "$GATE_OUT/nvme-stuck-present.out"
echo "PASS: HB-L6-nvme-stuck-cmd (ported FAILS=0, present model detected)"
