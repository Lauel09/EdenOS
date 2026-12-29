#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-GUI-probes-host-gate.sh -- The parts of HB-GUI-interact-gate.sh's test tooling that need no
# VM: the guest test programs build for both arches, the panic detector reports a planted fault,
# and the gate parses its own options.
#
# Usage: HB-GUI-probes-host-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu
. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init HB-GUI-probes-host "$@"
T=$(mktemp -d /tmp/eden-gui-probes.XXXXXX)
trap 'rm -rf "${T:?}"' EXIT INT TERM
GUIGATE="$GATE_ROOT/tools/tests/unittests/gui"

if [ "$GATE_HOST_ONLY" = 0 ]; then
    for a in $GATE_ARCHES; do
        gate_arch_vars "$a"
        mkdir -p "$T/$a"
        case "$a" in
            arm64) archflags="--target=aarch64-apple-darwin" ;;
            amd64) archflags="--target=x86_64-apple-darwin -march=penryn -mno-avx" ;;
        esac
        for prog in guigate_idle guigate_app guigate_panic; do
            # shellcheck disable=SC2086
            "$GATE_TC/usr/bin/clang" $archflags --sysroot="$EDEN_SDK" \
                -mmacosx-version-min=10.15 -O2 -Wno-incompatible-sysroot \
                -o "$T/$a/$prog" "$GUIGATE/$prog.c" -lSystem \
                > "$T/build-$a-$prog.log" 2>&1 || {
                grep -aE 'error:|Undefined|FAIL' "$T/build-$a-$prog.log" | head -8 || true
                gate_die "guest test program $prog does not build for $a"
            }
        done
        gate_verify_bin "$a" "$T/$a/guigate_idle"
        gate_verify_bin "$a" "$T/$a/guigate_app"
        gate_verify_bin "$a" "$T/$a/guigate_panic"
        echo "CHECK guest-programs-$a: PASS"
    done
fi

E2E="$GATE_ROOT/tools/tests/desktop-e2e"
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

GATE="$GATE_ROOT/tools/tests/HB-GUI-interact-gate.sh"
if sh "$GATE" --arch arm64 --bogus > "$T/opts.log" 2>&1; then
    gate_die "gate accepted --bogus"
fi
grep -q 'unknown option' "$T/opts.log" || gate_die "gate did not reject --bogus: $(cat "$T/opts.log")"
echo "CHECK gate-options: PASS"

gate_info "PASS"
