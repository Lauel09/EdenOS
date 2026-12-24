#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-63-pulse-beacon-idle-gate.sh -- P2-LIVE-63(j) Pulse & Beacon
# idle polling timer elimination gate.
#
# Modes:
#   --host-only | --self-test:
#       Zero-VM host verification. Checks production wiring in Pulse and
#       Beacon, runs verify-code.sh --asan on the host unit test (using real
#       PLIdlePolicy.h & BCThemeCache.h, zero shadow mocks), runs host
#       Pulse --self-test & Beacon --self-test on Darwin, and verifies
#       staged arm64 + amd64 Pulse.app & Beacon.app binaries via verify-bin.sh.
#   --arch arm64 [--duration 30]:
#       Nightly / VM-Check arm64 HVF headless desktop verification.
#       Boots EdenOS desktop via tools/qemu/eden-desktop.sh, launches Pulse
#       and Beacon, verifies both stay alive with 0 crashes and bounded idle
#       context switches (csw), and asserts FAILS=0 and 0 panics/crashes.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
DURATION=30
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --host-only|--self-test)
            SELF_TEST=1
            shift
            ;;
        --duration)
            [ "$#" -ge 2 ] || gate_die "--duration requires seconds"
            DURATION="$2"
            shift 2
            ;;
        --duration=*)
            DURATION="${1#--duration=}"
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64|amd64|both"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--host-only|--self-test] [--arch arm64] [--duration <sec>]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P2-LIVE-63-pulse-beacon-idle" --arch both --host-only
else
    gate_init "P2-LIVE-63-pulse-beacon-idle" --arch "$ARCH_ARG"
fi

PULSE_HDR="$GATE_ROOT/Applications/Pulse/PLIdlePolicy.h"
PULSE_SRC="$GATE_ROOT/Applications/Pulse/PLAppController.m"
BEACON_HDR="$GATE_ROOT/Applications/Beacon/BCThemeCache.h"
BEACON_SRC="$GATE_ROOT/Applications/Beacon/BCAppController.m"
UNIT_TEST="$GATE_ROOT/tools/tests/unittests/desktop/p2_live63_pulse_beacon_idle_test.c"
LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"

[ -f "$PULSE_HDR" ] || gate_die "missing Pulse idle header: $PULSE_HDR"
[ -f "$PULSE_SRC" ] || gate_die "missing Pulse controller: $PULSE_SRC"
[ -f "$BEACON_HDR" ] || gate_die "missing Beacon cache header: $BEACON_HDR"
[ -f "$BEACON_SRC" ] || gate_die "missing Beacon controller: $BEACON_SRC"
[ -f "$UNIT_TEST" ] || gate_die "missing unit test: $UNIT_TEST"

FAILS=0
record_check() {
    _name="$1"
    _ok="$2"
    _detail="${3:-}"
    if [ "$_ok" -eq 1 ]; then
        if [ -n "$_detail" ]; then
            echo "CHECK ${_name}: PASS (${_detail})"
        else
            echo "CHECK ${_name}: PASS"
        fi
    else
        FAILS=$((FAILS + 1))
        if [ -n "$_detail" ]; then
            echo "CHECK ${_name}: FAIL (${_detail})"
        else
            echo "CHECK ${_name}: FAIL"
        fi
    fi
}

build_guest_csw_probe() {
    _out_dir="$1"
    _out_bin="$2"
    _probe_src="$_out_dir/p2_live63_pulse_beacon_probe.c"
    cat > "$_probe_src" <<'PROBE_C'
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>

extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);

int
main(int argc, char **argv)
{
    if (argc < 3 || strcmp(argv[1], "--csw") != 0)
        return 2;
    int pid = atoi(argv[2]);
    struct proc_taskinfo pti;
    memset(&pti, 0, sizeof(pti));
    int ret = proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &pti, (int)sizeof(pti));
    if (ret != (int)sizeof(pti))
        return 1;
    printf("%d\n", pti.pti_csw);
    return 0;
}
PROBE_C
    "$GATE_TC/usr/bin/clang" -target "$EDEN_TRIPLE" -arch "$EDEN_ARCH" \
        -mmacosx-version-min=10.15 -isysroot "$EDEN_SDK" \
        -L"$EDEN_SYSROOT/usr/lib" -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -O2 -Wall -Wextra "$_probe_src" -o "$_out_bin"
}

if [ "$SELF_TEST" -eq 1 ]; then
    gate_info "Step 1: Verify Pulse and Beacon idle-timer removal & event wiring"

    if grep -q 'PLIdlePolicy.h' "$PULSE_SRC" \
        && grep -q 'pl_idle_should_redraw_on_sample' "$PULSE_SRC" \
        && grep -q 'windowDidMove:' "$PULSE_SRC" \
        && grep -q 'windowDidDeminiaturize:' "$PULSE_SRC" \
        && ! grep -q 'resizeSyncTimer' "$PULSE_SRC" \
        && ! grep -q '_pollSkyLightWindowSize' "$PULSE_SRC"; then
        record_check "pulse-idle-wiring" 1 "resizeSyncTimer removed; event sync & hidden/miniaturized gating wired"
    else
        record_check "pulse-idle-wiring" 0 "Pulse missing idle gating or still has resizeSyncTimer"
    fi

    if grep -q 'BCThemeCache.h' "$BEACON_SRC" \
        && grep -q 'bc_theme_cache_resolve' "$BEACON_SRC" \
        && grep -q 'org.edenos.harmony.themeChanged' "$BEACON_SRC" \
        && grep -q 'AppleInterfaceThemeChangedNotification' "$BEACON_SRC" \
        && ! grep -q 'themeTimer' "$BEACON_SRC"; then
        record_check "beacon-idle-wiring" 1 "themeTimer removed; stat-cached theme lookup & notifications wired"
    else
        record_check "beacon-idle-wiring" 0 "Beacon missing stat cache or still has themeTimer"
    fi

    gate_info "Step 2: Run static analysis + host ASan/UBSan unit test"
    if (cd "$GATE_ROOT" \
        && sh tools/fleet/verify-code.sh "$PULSE_HDR" "$BEACON_HDR" "$PULSE_SRC" "$BEACON_SRC" \
        && sh tools/fleet/verify-code.sh --asan "$UNIT_TEST"); then
        record_check "verify-code-asan-unit-test" 1 "ASan/UBSan unit test + static analysis clean"
    else
        record_check "verify-code-asan-unit-test" 0 "verify-code.sh failed"
    fi

    gate_info "Step 3: Run host Pulse --self-test & Beacon --self-test (Darwin)"
    if [ "$(uname -s)" = "Darwin" ]; then
        _host_arch=$(uname -m)
        if [ "$_host_arch" = "x86_64" ]; then
            _eden_host_arch="amd64"
        else
            _eden_host_arch="arm64"
        fi
        gate_arch_vars "$_eden_host_arch"
        _pulse_bin="$EDEN_SYSROOT/System/Applications/Pulse.app/Contents/MacOS/Pulse"
        _beacon_bin="$EDEN_SYSROOT/System/Applications/Beacon.app/Contents/MacOS/Beacon"
        if [ -x "$_pulse_bin" ] && "$_pulse_bin" --self-test; then
            record_check "host-pulse-self-test" 1 "Pulse --self-test passed on host ($_eden_host_arch)"
        else
            record_check "host-pulse-self-test" 0 "Pulse --self-test failed or missing ($_pulse_bin)"
        fi
        if [ -x "$_beacon_bin" ] && "$_beacon_bin" --self-test --sysroot "$EDEN_SYSROOT"; then
            record_check "host-beacon-self-test" 1 "Beacon --self-test passed on host ($_eden_host_arch)"
        else
            record_check "host-beacon-self-test" 0 "Beacon --self-test failed or missing ($_beacon_bin)"
        fi
    else
        record_check "host-app-self-tests" 1 "skipped AppKit host --self-test on non-Darwin host"
    fi

    gate_info "Step 4: Verify staged dual-arch Pulse & Beacon binaries"
    for _arch in $GATE_ARCHES; do
        gate_arch_vars "$_arch"
        _pulse="$EDEN_SYSROOT/System/Applications/Pulse.app/Contents/MacOS/Pulse"
        _beacon="$EDEN_SYSROOT/System/Applications/Beacon.app/Contents/MacOS/Beacon"
        if [ -f "$_pulse" ] && [ -f "$_beacon" ] \
            && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_pulse" "$_beacon"; then
            record_check "verify-bin-pulse-beacon-${_arch}" 1 "staged Pulse & Beacon clean on ${_arch}"
        else
            record_check "verify-bin-pulse-beacon-${_arch}" 0 "missing or failed verify-bin.sh on ${_arch}"
        fi
    done

    gate_info "Step 5: Cross-compile & verify arm64 guest csw probe (no VM boot)"
    gate_arch_vars arm64
    _probe_tmp=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-63-probe-host.XXXXXX")
    _probe_bin="$_probe_tmp/p2-live63-pulse-beacon-probe"
    if build_guest_csw_probe "$_probe_tmp" "$_probe_bin" \
        && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" arm64 "$_probe_bin"; then
        record_check "build-guest-csw-probe-arm64" 1 "arm64 guest csw probe compiled against EDEN_SDK and passed verify-bin.sh"
    else
        record_check "build-guest-csw-probe-arm64" 0 "arm64 guest csw probe compile or verify-bin.sh failed"
    fi
    rm -rf "${_probe_tmp:?}"

    echo "FAILS=$FAILS"
    echo "P2-LIVE-63-PULSE-BEACON-IDLE-HOST-DONE"
    if [ "$FAILS" -ne 0 ]; then
        gate_die "P2-LIVE-63 Pulse/Beacon idle host gate failed (FAILS=$FAILS)"
    fi
    gate_info "PASS"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "live Pulse/Beacon idle gate runs on --arch arm64 only (got: $GATE_ARCHES)"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-63-pulse-beacon-idle.XXXXXX")
SLOT=""
QEMU_PID=""

cleanup() {
    _rc=$?
    if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
        kill -TERM "$QEMU_PID" 2>/dev/null || true
        _w=0
        while [ "$_w" -lt 20 ] && kill -0 "$QEMU_PID" 2>/dev/null; do
            sleep 0.2
            _w=$((_w + 1))
        done
        kill -KILL "$QEMU_PID" 2>/dev/null || true
        wait "$QEMU_PID" 2>/dev/null || true
    fi
    [ -z "$SLOT" ] || rm -rf "${GATE_COORD:?}/bootslot.${SLOT:?}"
    rm -rf "${TMP_RUN:?}"
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

gate_info "Step 1: Verify staged arm64 Pulse & Beacon and build guest csw probe"
gate_arch_vars arm64
gate_verify_bin arm64 "$EDEN_SYSROOT/System/Applications/Pulse.app/Contents/MacOS/Pulse"
gate_verify_bin arm64 "$EDEN_SYSROOT/System/Applications/Beacon.app/Contents/MacOS/Beacon"

PROBE_BIN="$TMP_RUN/p2-live63-pulse-beacon-probe"
build_guest_csw_probe "$TMP_RUN" "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

gate_info "Step 2: Acquire boot slot and stage isolated arm64 desktop root"
_tries=0
while [ -z "$SLOT" ]; do
    for _i in ${BOOT_SLOTS:-1 2}; do
        if mkdir "$GATE_COORD/bootslot.$_i" 2>/dev/null; then
            SLOT="$_i"
            break
        fi
    done
    [ -n "$SLOT" ] || {
        _tries=$((_tries + 1))
        [ "$_tries" -lt 300 ] || gate_die "timed out waiting for boot slot"
        sleep 2
    }
done
printf 'P2-LIVE-63-PULSE-BEACON-IDLE %s pulse-beacon\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
STAGE_SYSROOT="$TMP_RUN/stage-root"
IMG_DIR="$TMP_RUN/img"
EVIDENCE_LOG="${EDEN_P2_LIVE_63_PULSE_BEACON_IDLE_LOG:-$GATE_BUILD/evidence/p2-live-63-pulse-beacon-idle-arm64.log}"

if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"
    mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi

mkdir -p "$STAGE_SYSROOT/usr/local/bin" "$STAGE_SYSROOT/System/Library/LaunchDaemons"
cp -f "$PROBE_BIN" "$STAGE_SYSROOT/usr/local/bin/p2-live63-pulse-beacon-probe"
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-pulse-beacon-probe"

cat > "$STAGE_SYSROOT/usr/local/bin/p2-live63-pulse-beacon-runner.sh" <<RUNNER
#!/bin/sh
set -u
_w=0
while [ "\$_w" -lt 90 ]; do
    if [ -f /tmp/loginwindow.ready ]; then
        break
    fi
    sleep 1
    _w=\$((_w + 1))
done
sleep 5

_fails=0
_probe="/usr/local/bin/p2-live63-pulse-beacon-probe"

# 1. Run guest self-tests for Pulse & Beacon
if /System/Applications/Pulse.app/Contents/MacOS/Pulse --self-test; then
    echo "CHECK guest-pulse-self-test: PASS"
else
    echo "CHECK guest-pulse-self-test: FAIL"
    _fails=\$((_fails + 1))
fi

if /System/Applications/Beacon.app/Contents/MacOS/Beacon --self-test; then
    echo "CHECK guest-beacon-self-test: PASS"
else
    echo "CHECK guest-beacon-self-test: FAIL"
    _fails=\$((_fails + 1))
fi

# 2. Launch Pulse (visible & miniaturized) + Beacon and measure idle wakeups over ${DURATION}s
# Tight budgets reject reintroduction of 0.25s Pulse resizeSyncTimer (~120+/30s)
# or 0.8s Beacon themeTimer (~38+/30s).
/System/Applications/Pulse.app/Contents/MacOS/Pulse >/dev/null 2>&1 &
_pulse_pid=\$!
PULSE_START_MINIATURIZED=1 /System/Applications/Pulse.app/Contents/MacOS/Pulse >/dev/null 2>&1 &
_pulse_mini_pid=\$!
/System/Applications/Beacon.app/Contents/MacOS/Beacon >/dev/null 2>&1 &
_beacon_pid=\$!
sleep 4

_pulse_c0=\$("\$_probe" --csw "\$_pulse_pid" 2>/dev/null || echo "")
_pulse_mini_c0=\$("\$_probe" --csw "\$_pulse_mini_pid" 2>/dev/null || echo "")
_beacon_c0=\$("\$_probe" --csw "\$_beacon_pid" 2>/dev/null || echo "")
sleep ${DURATION}

_pulse_alive=0
if kill -0 "\$_pulse_pid" 2>/dev/null; then
    _pulse_alive=1
fi
_pulse_mini_alive=0
if kill -0 "\$_pulse_mini_pid" 2>/dev/null; then
    _pulse_mini_alive=1
fi
_beacon_alive=0
if kill -0 "\$_beacon_pid" 2>/dev/null; then
    _beacon_alive=1
fi

if [ "\$_pulse_alive" -eq 1 ]; then
    _pulse_c1=\$("\$_probe" --csw "\$_pulse_pid" 2>/dev/null || echo "")
    _pulse_budget=\$((${DURATION} * 3))
    if [ -n "\$_pulse_c0" ] && [ -n "\$_pulse_c1" ]; then
        _dcsw=\$((_pulse_c1 - _pulse_c0))
        if [ "\$_dcsw" -le "\$_pulse_budget" ]; then
            echo "CHECK idle-csw-Pulse: PASS (pid=\$_pulse_pid dcsw=\$_dcsw budget=\$_pulse_budget over ${DURATION}s)"
        else
            echo "CHECK idle-csw-Pulse: FAIL (pid=\$_pulse_pid dcsw=\$_dcsw budget=\$_pulse_budget over ${DURATION}s)"
            _fails=\$((_fails + 1))
        fi
    else
        echo "CHECK idle-csw-Pulse: FAIL (proc_pidinfo failed on pid=\$_pulse_pid)"
        _fails=\$((_fails + 1))
    fi
else
    echo "CHECK idle-csw-Pulse: FAIL (Pulse exited prematurely)"
    _fails=\$((_fails + 1))
fi

if [ "\$_pulse_mini_alive" -eq 1 ]; then
    _pulse_mini_c1=\$("\$_probe" --csw "\$_pulse_mini_pid" 2>/dev/null || echo "")
    _pulse_mini_budget=\$((${DURATION} * 2))
    if [ -n "\$_pulse_mini_c0" ] && [ -n "\$_pulse_mini_c1" ]; then
        _dcsw=\$((_pulse_mini_c1 - _pulse_mini_c0))
        if [ "\$_dcsw" -le "\$_pulse_mini_budget" ]; then
            echo "CHECK idle-csw-Pulse-miniaturized: PASS (pid=\$_pulse_mini_pid dcsw=\$_dcsw budget=\$_pulse_mini_budget over ${DURATION}s)"
        else
            echo "CHECK idle-csw-Pulse-miniaturized: FAIL (pid=\$_pulse_mini_pid dcsw=\$_dcsw budget=\$_pulse_mini_budget over ${DURATION}s)"
            _fails=\$((_fails + 1))
        fi
    else
        echo "CHECK idle-csw-Pulse-miniaturized: FAIL (proc_pidinfo failed on pid=\$_pulse_mini_pid)"
        _fails=\$((_fails + 1))
    fi
else
    echo "CHECK idle-csw-Pulse-miniaturized: FAIL (miniaturized Pulse exited prematurely)"
    _fails=\$((_fails + 1))
fi

if [ "\$_beacon_alive" -eq 1 ]; then
    _beacon_c1=\$("\$_probe" --csw "\$_beacon_pid" 2>/dev/null || echo "")
    _beacon_budget=\$((${DURATION} * 1))
    if [ -n "\$_beacon_c0" ] && [ -n "\$_beacon_c1" ]; then
        _dcsw=\$((_beacon_c1 - _beacon_c0))
        if [ "\$_dcsw" -le "\$_beacon_budget" ]; then
            echo "CHECK idle-csw-Beacon: PASS (pid=\$_beacon_pid dcsw=\$_dcsw budget=\$_beacon_budget over ${DURATION}s)"
        else
            echo "CHECK idle-csw-Beacon: FAIL (pid=\$_beacon_pid dcsw=\$_dcsw budget=\$_beacon_budget over ${DURATION}s)"
            _fails=\$((_fails + 1))
        fi
    else
        echo "CHECK idle-csw-Beacon: FAIL (proc_pidinfo failed on pid=\$_beacon_pid)"
        _fails=\$((_fails + 1))
    fi
else
    echo "CHECK idle-csw-Beacon: FAIL (Beacon exited prematurely)"
    _fails=\$((_fails + 1))
fi

kill -TERM "\$_pulse_pid" "\$_pulse_mini_pid" "\$_beacon_pid" 2>/dev/null || true

echo "FAILS=\$_fails"
echo "P2-LIVE-63-PULSE-BEACON-IDLE-DONE"
echo "P2_LIVE63_PULSE_BEACON_RC=\$_fails"
exit "\$_fails"
RUNNER
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-pulse-beacon-runner.sh"

cat > "$STAGE_SYSROOT/System/Library/LaunchDaemons/org.edenos.p2-live63-pulse-beacon-idle.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.edenos.p2-live63-pulse-beacon-idle</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>/usr/local/bin/p2-live63-pulse-beacon-runner.sh</string>
	</array>
	<key>StandardOutPath</key>
	<string>/dev/console</string>
	<key>StandardErrorPath</key>
	<string>/dev/console</string>
	<key>RunAtLoad</key>
	<true/>
</dict>
</plist>
PLIST

gate_info "Step 3: Boot arm64 HVF desktop and measure Pulse/Beacon idle wakeups over ${DURATION}s"
EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" \
sh "$LAUNCHER" --arch arm64 --autologin --headless --preset 1280x800 --hidpi 1 \
    --img-dir "$IMG_DIR" --serial-log "$SERIAL_LOG" \
    > "$QEMU_LOG" 2>&1 </dev/null &
QEMU_PID=$!

TIMEOUT_S=$((DURATION + 240))
ELAPSED=0
DONE=0
while [ "$ELAPSED" -lt "$TIMEOUT_S" ]; do
    if [ -f "$SERIAL_LOG" ] && grep -q "P2_LIVE63_PULSE_BEACON_RC=" "$SERIAL_LOG"; then
        DONE=1
        break
    fi
    if ! kill -0 "$QEMU_PID" 2>/dev/null; then
        break
    fi
    sleep 2
    ELAPSED=$((ELAPSED + 2))
done

if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
    kill -TERM "$QEMU_PID" 2>/dev/null || true
    wait "$QEMU_PID" 2>/dev/null || true
fi
QEMU_PID=""

mkdir -p "$(dirname "$EVIDENCE_LOG")"
if [ -f "$SERIAL_LOG" ]; then
    cp "$SERIAL_LOG" "$EVIDENCE_LOG"
fi

[ "$DONE" -eq 1 ] || gate_die "guest Pulse/Beacon idle check timed out after ${TIMEOUT_S}s (log=$EVIDENCE_LOG)"
grep -q "P2-LIVE-63-PULSE-BEACON-IDLE-DONE" "$SERIAL_LOG" \
    || gate_die "missing P2-LIVE-63-PULSE-BEACON-IDLE-DONE marker (log=$EVIDENCE_LOG)"
grep -q "FAILS=0" "$SERIAL_LOG" \
    || gate_die "Pulse/Beacon idle check reported FAILS!=0 (log=$EVIDENCE_LOG)"
grep -q "P2_LIVE63_PULSE_BEACON_RC=0" "$SERIAL_LOG" \
    || gate_die "guest runner exited non-zero (log=$EVIDENCE_LOG)"

gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK zero-panics-and-crashes: PASS"
echo "CHECK p2-live-63-pulse-beacon-idle-arm64: PASS"
gate_info "PASS"
