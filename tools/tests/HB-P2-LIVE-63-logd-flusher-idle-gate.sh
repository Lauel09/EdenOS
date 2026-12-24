#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-63-logd-flusher-idle-gate.sh -- P2-LIVE-63(i) libsystem_trace
# idle 100 Hz flusher thread parking gate.
#
# Modes:
#   --host-only | --self-test:
#       Zero-VM host verification. Checks production wiring in
#       Libraries/Libsystem/libsystem_trace/logd_client.c, runs
#       verify-code.sh on production sources + verify-code.sh --asan on the
#       host unit test (using real logd_flusher_wake.h, zero shadow mocks),
#       and runs verify-bin.sh + symbol checks on staged arm64 + amd64
#       libsystem_trace.dylib.
#   --arch arm64 [--duration 30]:
#       Nightly / VM Check Slot #11 arm64 HVF headless desktop verification.
#       Boots EdenOS desktop via tools/qemu/eden-desktop.sh, measures idle
#       context switches (csw) on idle daemons (hidd, ReportCrash, distnoted)
#       over an idle window, verifies os_log delivery to logd, and asserts
#       FAILS=0 and 0 panics/crashes.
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
    gate_init "P2-LIVE-63-logd-flusher-idle" --arch both --host-only
else
    gate_init "P2-LIVE-63-logd-flusher-idle" --arch "$ARCH_ARG"
fi

WAKE_HDR="$GATE_ROOT/Libraries/Libsystem/libsystem_trace/logd_flusher_wake.h"
CLIENT_SRC="$GATE_ROOT/Libraries/Libsystem/libsystem_trace/logd_client.c"
STUBS_SRC="$GATE_ROOT/Libraries/Libsystem/libsystem_trace/trace_stubs.c"
UNIT_TEST="$GATE_ROOT/tools/tests/unittests/libsystem_trace/p2_live63_logd_flusher_idle_test.c"
LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"

[ -f "$WAKE_HDR" ] || gate_die "missing wake header: $WAKE_HDR"
[ -f "$CLIENT_SRC" ] || gate_die "missing logd_client.c: $CLIENT_SRC"
[ -f "$STUBS_SRC" ] || gate_die "missing trace_stubs.c: $STUBS_SRC"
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

build_arm64_guest_probe() {
    _out_src="$1"
    _out_bin="$2"
    gate_arch_vars arm64
    cat > "$_out_src" <<'PROBE_C'
#include <os/log.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <unistd.h>

#if defined(__has_include)
#if __has_include(<libproc.h>)
#include <libproc.h>
#define PROBE_HAS_LIBPROC_H 1
#endif
#endif

#ifndef PROBE_HAS_LIBPROC_H
extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);
#endif

static int
read_csw(pid_t pid, int32_t *out_csw)
{
    struct proc_taskinfo pti;
    memset(&pti, 0, sizeof(pti));
    int ret = proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &pti, (int)sizeof(pti));
    if (ret != (int)sizeof(pti))
        return -1;
    *out_csw = pti.pti_csw;
    return 0;
}

int
main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "--emit-log") == 0) {
        const char *token = (argc >= 3) ? argv[2] : "P2_LIVE63_LOGD_FLUSHER_TOKEN";
        os_log_t lg = os_log_create("org.edenos.test.p2live63", "flusher");
        os_log(lg, "probe_token=%{public}s", token);
        usleep(100000);
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "--csw") == 0) {
        pid_t pid = (pid_t)atoi(argv[2]);
        int32_t csw = 0;
        if (read_csw(pid, &csw) != 0)
            return 1;
        printf("%d\n", csw);
        return 0;
    }
    return 2;
}
PROBE_C

    _sdk="$EDEN_SDK"
    if [ ! -f "$_sdk/usr/include/os/log.h" ]; then
        for _cand in \
            "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
            "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk" \
            "$GATE_ROOT/out/arm64-sdk"; do
            if [ -f "$_cand/usr/include/os/log.h" ]; then
                _sdk="$_cand"
                break
            fi
        done
    fi
    [ -f "$_sdk/usr/include/os/log.h" ] || return 1

    "$GATE_TC/usr/bin/clang" --target=arm64-apple-macos11.0 --sysroot="$_sdk" \
        --ld-path="$GATE_TC/usr/bin/ld64" -O2 -Wall -Wextra \
        "$_out_src" -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" -lSystem \
        -o "$_out_bin"
    sh "$GATE_ROOT/tools/fleet/verify-bin.sh" arm64 "$_out_bin"
}

if [ "$SELF_TEST" -eq 1 ]; then
    gate_info "Step 1: Verify logd_client.c Mach semaphore park/wake, backoff & _libtrace_fork_child wiring"

    if grep -q 'logd_flusher_wake.h' "$CLIENT_SRC" \
        && grep -q 'logd_flusher_wake_init' "$CLIENT_SRC" \
        && grep -q 'logd_flusher_wake_park_if_idle' "$CLIENT_SRC" \
        && grep -q 'logd_flusher_wake_notify' "$CLIENT_SRC" \
        && grep -q 'logd_flusher_wake_reset_after_fork' "$CLIENT_SRC" \
        && grep -q 'logd_flusher_backoff_sleep' "$CLIENT_SRC" \
        && grep -q '_libtrace_fork_child' "$CLIENT_SRC" \
        && ! grep -q 'pthread_atfork' "$CLIENT_SRC" \
        && ! grep -q '_libtrace_fork_child' "$STUBS_SRC" \
        && ! grep -q '100000L' "$CLIENT_SRC" \
        && ! grep -q '10000000L' "$CLIENT_SRC"; then
        record_check "logd-client-wake-wiring" 1 "_libtrace_fork_child + backoff + Mach sem wired; pthread_atfork & spin loops removed"
    else
        record_check "logd-client-wake-wiring" 0 "logd_client.c/trace_stubs.c missing wake/backoff/_libtrace_fork_child wiring or still has spin/atfork"
    fi

    gate_info "Step 2: Run static analysis + host ASan/UBSan unit test"
    if sh "$GATE_ROOT/tools/fleet/verify-code.sh" "$WAKE_HDR" "$CLIENT_SRC" "$STUBS_SRC" \
        && sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_TEST"; then
        record_check "verify-code-asan-unit-test" 1 "ASan/UBSan + static analysis clean"
    else
        record_check "verify-code-asan-unit-test" 0 "verify-code.sh failed"
    fi

    gate_info "Step 3: Verify staged dual-arch libsystem_trace.dylib binaries & symbols"
    for _arch in $GATE_ARCHES; do
        gate_arch_vars "$_arch"
        _dylib="$EDEN_SYSROOT/usr/lib/system/libsystem_trace.dylib"
        if [ -f "$_dylib" ] \
            && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_dylib" \
            && nm -u "$_dylib" | grep -q '_semaphore_wait' \
            && nm -u "$_dylib" | grep -q '_semaphore_signal' \
            && nm -gU "$_dylib" | grep -q '_libtrace_fork_child' \
            && ! nm -u "$_dylib" | grep -q '_pthread_atfork'; then
            record_check "verify-bin-libsystem-trace-${_arch}" 1 "staged dylib clean with Mach sem + exported _libtrace_fork_child (0 pthread_atfork)"
        else
            record_check "verify-bin-libsystem-trace-${_arch}" 0 "missing, failed verify-bin.sh, missing _libtrace_fork_child/sem, or still imports pthread_atfork"
        fi
    done

    gate_info "Step 4: Compile & verify arm64 guest probe (no QEMU)"
    _host_tmp=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-63-probe-check.XXXXXX")
    if build_arm64_guest_probe "$_host_tmp/p2_live63_logd_flusher_probe.c" "$_host_tmp/p2-live63-logd-flusher-probe"; then
        record_check "arm64-guest-probe-compile" 1 "arm64 guest probe compiled & verify-bin.sh PASS"
    else
        record_check "arm64-guest-probe-compile" 0 "arm64 guest probe compile or verify-bin.sh failed"
    fi
    rm -rf "${_host_tmp:?}"

    echo "FAILS=$FAILS"
    echo "P2-LIVE-63-LOGD-FLUSHER-IDLE-HOST-DONE"
    if [ "$FAILS" -ne 0 ]; then
        gate_die "P2-LIVE-63 logd flusher idle host gate failed (FAILS=$FAILS)"
    fi
    gate_info "PASS"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "live logd flusher idle gate runs on --arch arm64 only (got: $GATE_ARCHES)"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-63-logd-flusher-idle.XXXXXX")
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

gate_info "Step 1: Verify staged arm64 libsystem_trace.dylib and build guest probe"
gate_arch_vars arm64
gate_verify_bin arm64 "$EDEN_SYSROOT/usr/lib/system/libsystem_trace.dylib"

PROBE_SRC="$TMP_RUN/p2_live63_logd_flusher_probe.c"
PROBE_BIN="$TMP_RUN/p2-live63-logd-flusher-probe"
build_arm64_guest_probe "$PROBE_SRC" "$PROBE_BIN" || gate_die "failed to build arm64 guest probe"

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
printf 'P2-LIVE-63-LOGD-FLUSHER-IDLE %s logd-flusher\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
STAGE_SYSROOT="$TMP_RUN/stage-root"
IMG_DIR="$TMP_RUN/img"
EVIDENCE_LOG="${EDEN_P2_LIVE_63_LOGD_FLUSHER_IDLE_LOG:-$GATE_BUILD/evidence/p2-live-63-logd-flusher-idle-arm64.log}"

if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"
    mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi

mkdir -p "$STAGE_SYSROOT/usr/local/bin" "$STAGE_SYSROOT/System/Library/LaunchDaemons"
cp -f "$PROBE_BIN" "$STAGE_SYSROOT/usr/local/bin/p2-live63-logd-flusher-probe"
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-logd-flusher-probe"

cat > "$STAGE_SYSROOT/usr/local/bin/p2-live63-logd-flusher-runner.sh" <<RUNNER
#!/bin/sh
set -u
_w=0
while [ "\$_w" -lt 90 ]; do
    if [ -f /tmp/loginwindow.ready ] && pgrep -x logd >/dev/null 2>&1; then
        break
    fi
    sleep 1
    _w=\$((_w + 1))
done
sleep 5

_fails=0
_probe="/usr/local/bin/p2-live63-logd-flusher-probe"

# 1. Verify os_log delivery to logd via the parked flusher
_token="P2_LIVE63_FLUSHER_OK_\$\$"
"\$_probe" --emit-log "\$_token"
sleep 1
if /usr/bin/log show --last 2m 2>/dev/null | grep -Fq "\$_token"; then
    echo "CHECK os-log-delivery: PASS (token=\$_token)"
else
    echo "CHECK os-log-delivery: FAIL (token=\$_token not found in log show)"
    _fails=\$((_fails + 1))
fi

# 2. Measure idle context switches (csw) on idle daemons over ${DURATION}s
# Pre-fix 100 Hz flusher burned ~2,550 csw / 30s (~85 Hz) per daemon.
_budget_csw=\$((${DURATION} * 15))
_running=0
_sampled=0
_completed=0
for _name in hidd ReportCrash distnoted; do
    _pid=\$(pgrep -x "\$_name" 2>/dev/null | head -n 1 || true)
    if [ -n "\$_pid" ]; then
        _running=\$((_running + 1))
        _c0=\$("\$_probe" --csw "\$_pid" 2>/dev/null || echo "")
        case "\$_c0" in
            ''|*[!0-9]*)
                echo "CHECK idle-csw-\${_name}: FAIL (initial --csw failed on pid=\$_pid val='\$_c0')"
                _fails=\$((_fails + 1))
                ;;
            *)
                eval "c0_\${_name}=\$_c0"
                eval "pid_\${_name}=\$_pid"
                _sampled=\$((_sampled + 1))
                ;;
        esac
    fi
done

if [ "\$_running" -eq 0 ]; then
    echo "CHECK idle-daemons-present: FAIL (none of hidd/ReportCrash/distnoted running)"
    _fails=\$((_fails + 1))
elif [ "\$_sampled" -gt 0 ]; then
    sleep ${DURATION}
    for _name in hidd ReportCrash distnoted; do
        eval "_pid=\\\${pid_\${_name}:-}"
        eval "_c0=\\\${c0_\${_name}:-}"
        if [ -n "\$_pid" ] && [ -n "\$_c0" ]; then
            _c1=\$("\$_probe" --csw "\$_pid" 2>/dev/null || echo "")
            case "\$_c1" in
                ''|*[!0-9]*)
                    echo "CHECK idle-csw-\${_name}: FAIL (post-sleep --csw failed on pid=\$_pid val='\$_c1')"
                    _fails=\$((_fails + 1))
                    ;;
                *)
                    _completed=\$((_completed + 1))
                    _dcsw=\$((_c1 - _c0))
                    if [ "\$_dcsw" -le "\$_budget_csw" ]; then
                        echo "CHECK idle-csw-\${_name}: PASS (pid=\$_pid dcsw=\$_dcsw budget=\$_budget_csw over ${DURATION}s)"
                    else
                        echo "CHECK idle-csw-\${_name}: FAIL (pid=\$_pid dcsw=\$_dcsw budget=\$_budget_csw over ${DURATION}s)"
                        _fails=\$((_fails + 1))
                    fi
                    ;;
            esac
        fi
    done
fi

if [ "\$_completed" -eq 0 ]; then
    echo "CHECK idle-csw-samples-completed: FAIL (0 daemons completed both before/after --csw samples)"
    _fails=\$((_fails + 1))
fi

echo "FAILS=\$_fails"
echo "P2-LIVE-63-LOGD-FLUSHER-IDLE-DONE"
echo "P2_LIVE63_LOGD_FLUSHER_RC=\$_fails"
exit "\$_fails"
RUNNER
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-logd-flusher-runner.sh"

cat > "$STAGE_SYSROOT/System/Library/LaunchDaemons/org.edenos.p2-live63-logd-flusher-idle.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.edenos.p2-live63-logd-flusher-idle</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>/usr/local/bin/p2-live63-logd-flusher-runner.sh</string>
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

gate_info "Step 3: Boot arm64 HVF desktop and measure idle daemon csw over ${DURATION}s"
EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" \
sh "$LAUNCHER" --arch arm64 --autologin --headless --preset 1280x800 --hidpi 1 \
    --img-dir "$IMG_DIR" --serial-log "$SERIAL_LOG" \
    > "$QEMU_LOG" 2>&1 </dev/null &
QEMU_PID=$!

TIMEOUT_S=$((DURATION + 240))
ELAPSED=0
DONE=0
while [ "$ELAPSED" -lt "$TIMEOUT_S" ]; do
    if [ -f "$SERIAL_LOG" ] && grep -q "P2_LIVE63_LOGD_FLUSHER_RC=" "$SERIAL_LOG"; then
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

[ "$DONE" -eq 1 ] || gate_die "guest logd flusher idle check timed out after ${TIMEOUT_S}s (log=$EVIDENCE_LOG)"
grep -q "P2-LIVE-63-LOGD-FLUSHER-IDLE-DONE" "$SERIAL_LOG" \
    || gate_die "missing P2-LIVE-63-LOGD-FLUSHER-IDLE-DONE marker (log=$EVIDENCE_LOG)"
grep -q "FAILS=0" "$SERIAL_LOG" \
    || gate_die "logd flusher idle check reported FAILS!=0 (log=$EVIDENCE_LOG)"
grep -q "P2_LIVE63_LOGD_FLUSHER_RC=0" "$SERIAL_LOG" \
    || gate_die "guest runner exited non-zero (log=$EVIDENCE_LOG)"

gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK zero-panics-and-crashes: PASS"
echo "CHECK p2-live-63-logd-flusher-idle-arm64: PASS"
gate_info "PASS"
