#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-GUI-probes-host-gate.sh -- The parts of HB-GUI-interact-gate.sh's test tooling that need no
# VM: the guest programs build for both arches, the NSEvent reference runs on macOS, and the
# comparison and the panic detector each report a planted fault.
#
# Usage: HB-GUI-probes-host-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu
. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init HB-GUI-probes-host "$@"
T=$(mktemp -d /tmp/eden-gui-probes.XXXXXX)
trap 'rm -rf "${T:?}"' EXIT INT TERM
E2E="$GATE_ROOT/tools/tests/desktop-e2e"
SRC="$GATE_ROOT/tools/tests/apitests/appkit/mouse_event_order_test.m"

if [ "$GATE_HOST_ONLY" = 0 ]; then
    for a in $GATE_ARCHES; do
        sdk="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        [ "$a" = arm64 ] || sdk="$GATE_ROOT/out/amd64-sdk"
        sh "$E2E/build-gui-probes.sh" "$a" "$sdk" "$GATE_BUILD/sysroot-$a" "$T/$a" > "$T/build-$a.log" 2>&1 || {
            grep -aE 'error:|Undefined|FAIL' "$T/build-$a.log" | head -8
            gate_die "guest test programs do not build for $a"
        }
        echo "CHECK guest-programs-$a: PASS"
    done
fi

sh "$GATE_ROOT/tools/tests/diff-oracle.sh" run-host "$SRC" "$T/host.log" \
    -- -fobjc-arc -Wno-unused-parameter -framework AppKit || gate_die "the macOS reference does not run"
n=$(grep -c '^CHECK ns-' "$T/host.log" || true)
[ "$n" -ge 18 ] || gate_die "the macOS reference printed only $n checks"
sed 's/window=(210.50,110.25)/window=(210.50,111.25)/' "$T/host.log" > "$T/wrong.log"
sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare "$T/host.log" "$T/host.log" self > "$T/same.out" ||
    gate_die "identical logs compare as different"
if sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare "$T/host.log" "$T/wrong.log" planted > "$T/wrong.out"; then
    gate_die "the comparison missed a planted wrong coordinate"
fi
echo "CHECK nsevent-comparison-detects-fault: PASS $(grep -c '^MISMATCH' "$T/wrong.out") mismatches reported"

python3 -B - "$E2E" "$T" <<'PY' || gate_die "panic detector self-test"
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from panic_capture import panic_line
log = Path(sys.argv[2]) / "serial.log"
log.write_text("W6SKY ready\nthread 'main' panicked at src/main.rs\n")
assert panic_line(log) is None, "a userland message was taken for a kernel panic"
log.write_text('ok\npanic(cpu 1 caller 0x1): "Spinlock timeout"\n')
assert panic_line(log) == 'panic(cpu 1 caller 0x1): "Spinlock timeout"'
print("CHECK panic-detector: PASS")
PY
gate_info "PASS"
