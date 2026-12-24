#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-63-daemon-idle-gate.sh -- P2-LIVE-63 SystemUIServer & loginwindow
# idle polling elimination gate (4 Hz / 20 Hz -> <= 1 Hz event-driven).
#
# Modes:
#   --host-only | --self-test:
#       Zero-VM host verification. Checks production wiring in SystemUIServer.m
#       and loginwindow.c, runs verify-code.sh --asan on the host unit test
#       (calling production IdlePollPolicy.h + SIGCHLD self-pipe test + pre-fix
#       negative proof), runs verify-code.sh on production sources, and runs
#       verify-bin.sh on staged arm64 + amd64 SystemUIServer and loginwindow.
#   --arch arm64 [--duration 30]:
#       Nightly arm64 HVF headless desktop verification. Boots EdenOS desktop
#       via tools/qemu/eden-desktop.sh, samples SystemUIServer and loginwindow
#       idle CPU% over an idle window, and asserts FAILS=0 and 0 panics/crashes.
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
    gate_init "P2-LIVE-63-daemon-idle" --arch both --host-only
else
    gate_init "P2-LIVE-63-daemon-idle" --arch "$ARCH_ARG"
fi

POLICY_HDR="$GATE_ROOT/CoreServices/SystemUIServer/IdlePollPolicy.h"
SUI_SRC="$GATE_ROOT/CoreServices/SystemUIServer/SystemUIServer.m"
LW_SRC="$GATE_ROOT/CoreServices/loginwindow/loginwindow.c"
UNIT_TEST="$GATE_ROOT/tools/tests/unittests/systemuiserver/p2_live63_daemon_idle_test.c"
LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"

[ -f "$POLICY_HDR" ] || gate_die "missing policy header: $POLICY_HDR"
[ -f "$SUI_SRC" ] || gate_die "missing SystemUIServer source: $SUI_SRC"
[ -f "$LW_SRC" ] || gate_die "missing loginwindow source: $LW_SRC"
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

if [ "$SELF_TEST" -eq 1 ]; then
    gate_info "Step 1: Verify SystemUIServer & loginwindow idle-policy wiring"

    if grep -q 'IdlePollPolicy.h' "$SUI_SRC" \
        && grep -q 'sui_idle_compute_wait_s' "$SUI_SRC" \
        && grep -q 'sui_idle_should_query_comp_state' "$SUI_SRC" \
        && grep -q 'sui_idle_should_sync_harmony_prefs' "$SUI_SRC" \
        && grep -q 'sui_idle_should_query_wm_menu' "$SUI_SRC" \
        && grep -q 'SLSGetFocusedWindowIDCached' "$SUI_SRC" \
        && ! grep -q 'secs_to_min < 1) ? (double)secs_to_min : 0.25' "$SUI_SRC"; then
        record_check "sui-idle-policy-wiring" 1 "IdlePollPolicy + SLSGetFocusedWindowIDCached wired, 0.25s poll removed"
    else
        record_check "sui-idle-policy-wiring" 0 "SystemUIServer.m missing IdlePollPolicy wiring or still polling at 0.25s"
    fi

    if grep -q 'IdlePollPolicy.h' "$LW_SRC" \
        && grep -q 'lw_idle_compute_wait_s' "$LW_SRC" \
        && grep -q 'SIGCHLD' "$LW_SRC" \
        && grep -q 'CFFileDescriptorCreate' "$LW_SRC"; then
        record_check "loginwindow-idle-policy-wiring" 1 "IdlePollPolicy + SIGCHLD self-pipe + CFFileDescriptor wired"
    else
        record_check "loginwindow-idle-policy-wiring" 0 "loginwindow.c missing IdlePollPolicy or SIGCHLD wakeup wiring"
    fi

    gate_info "Step 2: Run host ASan/UBSan unit test + code hygiene"
    if sh "$GATE_ROOT/tools/fleet/verify-code.sh" \
        "$POLICY_HDR" "$SUI_SRC" "$LW_SRC" \
        && sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_TEST"; then
        record_check "verify-code-asan-unit-test" 1 "ASan/UBSan + hygiene clean"
    else
        record_check "verify-code-asan-unit-test" 0 "verify-code.sh --asan failed"
    fi

    gate_info "Step 3: Verify staged dual-arch SystemUIServer & loginwindow binaries"
    for _arch in $GATE_ARCHES; do
        gate_arch_vars "$_arch"
        _sui_bin="$EDEN_SYSROOT/System/Library/CoreServices/SystemUIServer"
        _lw_bin="$EDEN_SYSROOT/System/Library/CoreServices/loginwindow"
        if [ -f "$_sui_bin" ] && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_sui_bin"; then
            record_check "verify-bin-sui-${_arch}" 1 "staged binary clean"
        else
            record_check "verify-bin-sui-${_arch}" 0 "missing or failed verify-bin.sh"
        fi
        if [ -f "$_lw_bin" ] && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_lw_bin"; then
            record_check "verify-bin-loginwindow-${_arch}" 1 "staged binary clean"
        else
            record_check "verify-bin-loginwindow-${_arch}" 0 "missing or failed verify-bin.sh"
        fi
    done

    echo "FAILS=$FAILS"
    echo "P2-LIVE-63-DAEMON-IDLE-HOST-DONE"
    if [ "$FAILS" -ne 0 ]; then
        gate_die "P2-LIVE-63 daemon idle host gate failed (FAILS=$FAILS)"
    fi
    gate_info "PASS"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "live daemon idle gate runs on --arch arm64 only (got: $GATE_ARCHES)"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-63-daemon-idle.XXXXXX")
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

gate_info "Step 1: Verify staged arm64 SystemUIServer & loginwindow binaries"
gate_arch_vars arm64
gate_verify_bin arm64 "$EDEN_SYSROOT/System/Library/CoreServices/SystemUIServer"
gate_verify_bin arm64 "$EDEN_SYSROOT/System/Library/CoreServices/loginwindow"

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
printf 'P2-LIVE-63-DAEMON-IDLE %s daemon-idle\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
STAGE_SYSROOT="$TMP_RUN/stage-root"
IMG_DIR="$TMP_RUN/img"
EVIDENCE_LOG="${EDEN_P2_LIVE_63_DAEMON_IDLE_LOG:-$GATE_BUILD/evidence/p2-live-63-daemon-idle-arm64.log}"

if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"
    mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi

mkdir -p "$STAGE_SYSROOT/usr/local/bin" "$STAGE_SYSROOT/System/Library/LaunchDaemons"

cat > "$STAGE_SYSROOT/usr/local/bin/p2-live63-daemon-idle-runner.sh" <<RUNNER
#!/bin/sh
set -u
_w=0
while [ "\$_w" -lt 90 ]; do
    if [ -f /tmp/loginwindow.ready ] && [ -f /tmp/systemuiserver.ready ]; then
        break
    fi
    sleep 1
    _w=\$((_w + 1))
done
sleep 5

_fails=0
_sui_pid=\$(pgrep -x SystemUIServer 2>/dev/null | head -n 1 || true)
_lw_pid=\$(pgrep -x loginwindow 2>/dev/null | head -n 1 || true)

if [ -n "\$_sui_pid" ] && [ -n "\$_lw_pid" ]; then
    echo "CHECK daemons-running: PASS (sui=\$_sui_pid lw=\$_lw_pid)"
else
    echo "CHECK daemons-running: FAIL (sui=\${_sui_pid:-none} lw=\${_lw_pid:-none})"
    _fails=\$((_fails + 1))
fi

_read_cpu_ms() {
    _p="\$1"
    _t=\$(ps -o cputime= -p "\$_p" 2>/dev/null | tr -d ' ')
    case "\$_t" in
        *:*.*)
            _min=\${_t%%:*}
            _rest=\${_t#*:}
            _sec=\${_rest%%.*}
            _cs=\${_rest#*.}
            _min=\${_min#0}; [ -n "\$_min" ] || _min=0
            _sec=\${_sec#0}; [ -n "\$_sec" ] || _sec=0
            _cs=\${_cs#0}; [ -n "\$_cs" ] || _cs=0
            echo \$((_min * 60000 + _sec * 1000 + _cs * 10))
            ;;
        *)
            echo 0
            ;;
    esac
}

if [ "\$_fails" -eq 0 ]; then
    _sui_t0=\$(_read_cpu_ms "\$_sui_pid")
    _lw_t0=\$(_read_cpu_ms "\$_lw_pid")
    sleep ${DURATION}
    _sui_t1=\$(_read_cpu_ms "\$_sui_pid")
    _lw_t1=\$(_read_cpu_ms "\$_lw_pid")
    _sui_d=\$((_sui_t1 - _sui_t0))
    _lw_d=\$((_lw_t1 - _lw_t0))
    _total_d=\$((_sui_d + _lw_d))
    _budget_ms=\$((${DURATION} * 20))
    if [ "\$_total_d" -le "\$_budget_ms" ]; then
        echo "CHECK daemons-idle-cpu: PASS (sui_ms=\$_sui_d lw_ms=\$_lw_d total_ms=\$_total_d budget_ms=\$_budget_ms over ${DURATION}s)"
    else
        echo "CHECK daemons-idle-cpu: FAIL (sui_ms=\$_sui_d lw_ms=\$_lw_d total_ms=\$_total_d budget_ms=\$_budget_ms over ${DURATION}s)"
        _fails=\$((_fails + 1))
    fi
fi

echo "FAILS=\$_fails"
echo "P2-LIVE-63-DAEMON-IDLE-DONE"
echo "P2_LIVE63_DAEMON_RC=\$_fails"
exit "\$_fails"
RUNNER
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-daemon-idle-runner.sh"

cat > "$STAGE_SYSROOT/System/Library/LaunchDaemons/org.edenos.p2-live63-daemon-idle.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.edenos.p2-live63-daemon-idle</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>/usr/local/bin/p2-live63-daemon-idle-runner.sh</string>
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

gate_info "Step 3: Boot arm64 HVF desktop and measure daemon idle CPU over ${DURATION}s"
EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" \
sh "$LAUNCHER" --arch arm64 --autologin --headless --preset 1280x800 --hidpi 1 \
    --img-dir "$IMG_DIR" --serial-log "$SERIAL_LOG" \
    > "$QEMU_LOG" 2>&1 </dev/null &
QEMU_PID=$!

TIMEOUT_S=$((DURATION + 240))
ELAPSED=0
DONE=0
while [ "$ELAPSED" -lt "$TIMEOUT_S" ]; do
    if [ -f "$SERIAL_LOG" ] && grep -q "P2_LIVE63_DAEMON_RC=" "$SERIAL_LOG"; then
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

[ "$DONE" -eq 1 ] || gate_die "guest daemon idle check timed out after ${TIMEOUT_S}s (log=$EVIDENCE_LOG)"
grep -q "P2-LIVE-63-DAEMON-IDLE-DONE" "$SERIAL_LOG" \
    || gate_die "missing P2-LIVE-63-DAEMON-IDLE-DONE marker (log=$EVIDENCE_LOG)"
grep -q "FAILS=0" "$SERIAL_LOG" \
    || gate_die "daemon idle check reported FAILS!=0 (log=$EVIDENCE_LOG)"
grep -q "P2_LIVE63_DAEMON_RC=0" "$SERIAL_LOG" \
    || gate_die "guest runner exited non-zero (log=$EVIDENCE_LOG)"

gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK zero-panics-and-crashes: PASS"
echo "CHECK p2-live-63-daemon-idle-arm64: PASS"
gate_info "PASS"
