#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Ticket: AMD64-BUILD-4 — Verify a clean from-scratch amd64 cold build via
# tools/cold-build-gate.sh --arch amd64 under a hard timeout, including SDK
# arch-purity and verify-bin.sh hygiene on staged amd64 artifacts.
# Host-only gate: NEVER boots a VM of any architecture.

set -eu

# Reject any boot/QEMU request before sourcing gate_init.
for _arg in "$@"; do
    case "$_arg" in
        --boot|--qemu|--run-vm|--vm|--arch=arm64|--arch=both)
            echo "GATE-FAIL [AMD64-BUILD-4-amd64-cold-build]: host-only amd64 cold-build gate forbids VM boot or non-amd64 arch ($_arg)" >&2
            exit 2
            ;;
    esac
done
if [ "${EDEN_BOOT:-0}" != "0" ] || [ "${EDEN_RUN_QEMU:-0}" != "0" ]; then
    echo "GATE-FAIL [AMD64-BUILD-4-amd64-cold-build]: host-only gate forbids EDEN_BOOT/EDEN_RUN_QEMU" >&2
    exit 2
fi

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "AMD64-BUILD-4-amd64-cold-build" "$@"
gate_arch_vars amd64

PASS=0
FAILS=0

pass() {
    PASS=$((PASS + 1))
    echo "CHECK PASS: $1"
}

fail() {
    FAILS=$((FAILS + 1))
    echo "CHECK FAIL: $1"
}

BUILD="${EDEN_BUILD_DIR:-$GATE_BUILD}"
COLD_GATE="$GATE_ROOT/tools/cold-build-gate.sh"
TIMEOUT_S="${EDEN_COLD_BUILD_TIMEOUT_S:-2700}"

_tmp=$(mktemp -d "${TMPDIR:-/tmp}/hb-amd64-cold-build-XXXXXX")
trap 'rm -rf "$_tmp"' EXIT

gate_info "Host-only amd64 cold-build gate (root=$GATE_ROOT, build=$BUILD, timeout=${TIMEOUT_S}s)"

# (1) Verify cold-build-gate.sh exists and enforces --skip-boot on amd64.
if [ -f "$COLD_GATE" ] && sh -n "$COLD_GATE" 2>/dev/null; then
    pass "tools/cold-build-gate.sh exists and passes sh -n"
else
    fail "tools/cold-build-gate.sh missing or fails sh -n"
fi

if grep -Fq 'enforcing --skip-boot on amd64' "$COLD_GATE" && grep -Fq 'SKIP_BOOT=1' "$COLD_GATE"; then
    pass "tools/cold-build-gate.sh enforces --skip-boot on amd64 (no VM boot)"
else
    fail "tools/cold-build-gate.sh does not enforce --skip-boot on amd64"
fi

# (2) Run tools/cold-build-gate.sh --arch amd64 under a hard timeout.
_run_log="$_tmp/cold-build-amd64.log"
gate_info "Running: sh tools/cold-build-gate.sh --arch amd64 (timeout=${TIMEOUT_S}s)"

set +e
EDEN_BUILD_DIR="$BUILD" python3 - "$COLD_GATE" "$TIMEOUT_S" "$_run_log" <<'PY'
import os
import signal
import subprocess
import sys

cold_gate = sys.argv[1]
timeout_s = int(sys.argv[2])
log_path = sys.argv[3]

with open(log_path, "wb") as lf:
    proc = subprocess.Popen(
        ["sh", cold_gate, "--arch", "amd64"],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        start_new_session=True,
    )
    assert proc.stdout is not None
    try:
        # Stream output to both stdout and the log file while enforcing timeout.
        import selectors
        import time

        sel = selectors.DefaultSelector()
        sel.register(proc.stdout, selectors.EVENT_READ)
        deadline = time.monotonic() + timeout_s
        timed_out = False

        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                timed_out = True
                break
            events = sel.select(timeout=min(1.0, remaining))
            if events:
                chunk = os.read(proc.stdout.fileno(), 65536)
                if not chunk:
                    break
                lf.write(chunk)
                lf.flush()
                sys.stdout.buffer.write(chunk)
                sys.stdout.buffer.flush()
            elif proc.poll() is not None:
                # Drain any remaining buffered bytes.
                while True:
                    chunk = os.read(proc.stdout.fileno(), 65536)
                    if not chunk:
                        break
                    lf.write(chunk)
                    lf.flush()
                    sys.stdout.buffer.write(chunk)
                    sys.stdout.buffer.flush()
                break

        if timed_out:
            msg = f"\nTIMEOUT: cold-build-gate.sh exceeded {timeout_s}s; terminating process group\n".encode()
            lf.write(msg)
            lf.flush()
            sys.stdout.buffer.write(msg)
            sys.stdout.buffer.flush()
            try:
                os.killpg(proc.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(proc.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                proc.wait()
            sys.exit(124)

        sys.exit(proc.wait())
    finally:
        try:
            proc.stdout.close()
        except OSError:
            pass
PY
_rc=$?
set -e

if [ "$_rc" -eq 0 ]; then
    pass "tools/cold-build-gate.sh --arch amd64 exited 0"
elif [ "$_rc" -eq 124 ]; then
    fail "tools/cold-build-gate.sh --arch amd64 timed out after ${TIMEOUT_S}s"
else
    fail "tools/cold-build-gate.sh --arch amd64 failed (exit=$_rc)"
fi

# (3) Confirm no QEMU/VM boot was attempted.
if grep -Fq 'enforcing --skip-boot on amd64' "$_run_log" && ! grep -Fq 'running tools/tests/A64-ladder.sh' "$_run_log"; then
    pass "cold-build-gate.sh skipped VM boot on amd64"
else
    fail "cold-build-gate.sh did not confirm --skip-boot or attempted boot"
fi

# (4) Confirm SDK arch-purity check and completion banner in output.
if grep -Fq 'SDK arch-purity check PASS (--arch=amd64' "$_run_log"; then
    pass "SDK arch-purity check passed for amd64"
else
    fail "SDK arch-purity check did not pass for amd64"
fi

if grep -Fq 'cold-build-gate [amd64]: cold build succeeded' "$_run_log"; then
    pass "cold-build-gate [amd64] reported cold build succeeded"
else
    fail "cold-build-gate [amd64] did not report cold build succeeded"
fi

# (5) Verify staged real SDK dir and spot-check Foundation + AppKit binaries.
if [ -d "$EDEN_SDK" ] && [ ! -L "$EDEN_SDK" ]; then
    pass "EdenOS-amd64.sdk is a real directory after cold build ($EDEN_SDK)"
else
    fail "EdenOS-amd64.sdk missing or is a symlink ($EDEN_SDK)"
fi

_fdn="$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
_appkit="$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
if [ -f "$_fdn" ] && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$_fdn" >/dev/null 2>&1; then
    pass "verify-bin.sh amd64 passed on staged Foundation"
else
    fail "staged Foundation missing or failed verify-bin.sh amd64"
fi

if [ -f "$_appkit" ] && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$_appkit" >/dev/null 2>&1; then
    pass "verify-bin.sh amd64 passed on staged AppKit"
else
    fail "staged AppKit missing or failed verify-bin.sh amd64"
fi

echo "SUMMARY: PASS=$PASS FAILS=$FAILS"
if [ "$FAILS" -ne 0 ]; then
    echo "GATE-FAIL [AMD64-BUILD-4-amd64-cold-build]: $FAILS check(s) failed"
    exit 1
fi
echo "GATE-PASS [AMD64-BUILD-4-amd64-cold-build]: all $PASS checks passed"
