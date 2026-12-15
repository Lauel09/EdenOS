#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
S=${1:?usage: K13-gate.sh <sysroot>}
R=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
sh "$R/tools/tests/K12-kc-check.sh" "$S"
sh "$R/tools/tests/K12-filter-noop.sh" "$S/System/Library/Kernels/kernel" "$R/Kernel/xnu/config"
H=$S/System/Library/Extensions/IOHIDFamily.kext/Contents/MacOS/IOHIDFamily
echo "K13-gate: IOHIDFamily sha256=$(shasum -a 256 "$H" | cut -c1-16)"
echo "K13-gate: PASS"
