#!/bin/sh
# D3 partial gate for the verified part of step 3: the ravyn ACPICPU regression
# fix makes hw.ncpu match the ACPI CPU count.  AP bring-up (hw.activecpu) is
# still open; D3-smp-gate.sh without D3_SMP_NCPU_ONLY is the full gate.
# Usage: sh tools/tests/D3-ncpu-gate.sh [out/D3-smp]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
D3_SMP_NCPU_ONLY=1 sh "$ROOT/tools/tests/D3-smp-gate.sh" "${1:-out/D3-smp}"
