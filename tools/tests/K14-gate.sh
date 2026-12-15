#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
S=${1:?usage: K14-gate.sh <sysroot>}
R=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
sh "$R/tools/tests/K12-kc-check.sh" "$S"
sh "$R/tools/tests/K12-filter-noop.sh" "$S/System/Library/Kernels/kernel" "$R/Kernel/xnu/config"
K=$S/System/Library/Kernels/kernel
echo "K14-gate: kernel sha256=$(shasum -a 256 "$K" | cut -c1-16)"
P=$S/usr/local/bin/K14-kprobe
if [ -f "$P" ]; then
  echo "K14-gate: probe sha256=$(shasum -a 256 "$P" | cut -c1-16)"
fi
echo "K14-gate: PASS"
