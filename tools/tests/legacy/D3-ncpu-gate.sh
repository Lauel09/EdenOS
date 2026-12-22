#!/bin/sh
# D3 partial gate for the verified part of step 3: hw.ncpu matches the CPU
# count.  D3-smp-gate.sh without D3_SMP_NCPU_ONLY is the full gate.
# Arch-neutral (lane A10): default arm64 via D3-smp-gate.sh's dispatch
# (DT /cpus count, Docs/arm64/A2g.md); GATE_ARCH=x86_64 selects the legacy
# ACPI path. Usage: sh tools/tests/D3-ncpu-gate.sh [out-dir]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
D3_SMP_NCPU_ONLY=1 sh "$ROOT/tools/tests/D3-smp-gate.sh" "${1:-out/D3-smp}"
