#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-63-usernoted-idle-gate.sh -- P2-LIVE-63(f) CoreServices/usernoted
# 10 Hz idle SQLite polling elimination gate.
#
# Modes:
#   --host-only | --self-test:
#       Zero-VM host verification. Checks production demand-driven timer wiring
#       in CoreServices/usernoted/{store.h,store.c,main.c}, runs verify-code.sh
#       (cppcheck + host ASan/UBSan unit test), and runs verify-bin.sh on staged
#       arm64 + amd64 usernoted binaries.
#   --arch arm64 [--duration 15]:
#       Live arm64 HVF headless desktop verification. Boots EdenOS desktop via
#       tools/qemu/eden-desktop.sh in an isolated staged sysroot, verifies:
#         1. usernoted stays idle with 0 SQLite/timer wakeups when pending is empty
#            and negligible CPU delta over the idle window.
#         2. Scheduled one-shot notifications promote on time and disarm afterward.
#         3. Repeating notifications re-arm across multiple fires.
#         4. remove_pending disarms the timer back to 0 idle wakeups.
#         5. 0 panics / SIGSEGV / .ips crashes.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
DURATION=15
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
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64"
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
    gate_init "P2-LIVE-63-usernoted-idle" --arch both --host-only
else
    gate_init "P2-LIVE-63-usernoted-idle" --arch "$ARCH_ARG"
fi

STORE_H="$GATE_ROOT/CoreServices/usernoted/store.h"
STORE_C="$GATE_ROOT/CoreServices/usernoted/store.c"
MAIN_C="$GATE_ROOT/CoreServices/usernoted/main.c"
UNIT_TEST="$GATE_ROOT/tools/tests/unittests/usernoted/p2_live63_usernoted_idle_test.c"
LAUNCHER="$GATE_ROOT/tools/qemu/eden-desktop.sh"

[ -f "$STORE_H" ] || gate_die "missing store.h: $STORE_H"
[ -f "$STORE_C" ] || gate_die "missing store.c: $STORE_C"
[ -f "$MAIN_C" ] || gate_die "missing main.c: $MAIN_C"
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
    gate_info "Step 1: Verify demand-driven timer wiring in CoreServices/usernoted"
    if grep -q 'un_store_next_fire_at' "$STORE_H" \
        && grep -q 'SELECT MIN(fire_at) FROM pending;' "$STORE_C" \
        && grep -q 'un_timer_compute_delay_ns' "$STORE_C" \
        && grep -q 'rearm_pending_timer' "$MAIN_C" \
        && grep -q 'DISPATCH_TIME_FOREVER' "$MAIN_C" \
        && ! grep -q '100 \* NSEC_PER_MSEC' "$MAIN_C"; then
        record_check "usernoted-demand-timer-wiring" 1 "one-shot MIN(fire_at) + DISPATCH_TIME_FOREVER wired, 100ms poll removed"
    else
        record_check "usernoted-demand-timer-wiring" 0 "missing demand-driven timer wiring or 100ms poll still present"
    fi

    gate_info "Step 2: Run cppcheck + host ASan/UBSan unit test"
    if sh "$GATE_ROOT/tools/fleet/verify-code.sh" "$STORE_H" "$STORE_C" "$MAIN_C" \
        && sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_TEST" -- -lsqlite3; then
        record_check "verify-code-asan-unit-test" 1 "cppcheck + ASan/UBSan clean"
    else
        record_check "verify-code-asan-unit-test" 0 "verify-code.sh failed"
    fi

    gate_info "Step 3: Verify staged dual-arch usernoted binaries"
    for _arch in $GATE_ARCHES; do
        gate_arch_vars "$_arch"
        _bin="$EDEN_SYSROOT/System/Library/CoreServices/usernoted"
        if [ -f "$_bin" ] && sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_bin"; then
            record_check "verify-bin-usernoted-${_arch}" 1 "staged binary clean"
        else
            record_check "verify-bin-usernoted-${_arch}" 0 "missing or failed verify-bin.sh"
        fi
    done

    echo "FAILS=$FAILS"
    echo "P2-LIVE-63-USERNOTED-IDLE-HOST-DONE"
    if [ "$FAILS" -ne 0 ]; then
        gate_die "P2-LIVE-63 usernoted idle host gate failed (FAILS=$FAILS)"
    fi
    gate_info "PASS"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "live usernoted idle gate runs on --arch arm64 only (got: $GATE_ARCHES)"
[ -f "$LAUNCHER" ] || gate_die "missing launcher: $LAUNCHER"

TMP_RUN=$(mktemp -d "${TMPDIR:-/tmp}/eden-p2-live-63-usernoted-idle.XXXXXX")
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

gate_info "Step 1: Verify staged arm64 usernoted binary"
gate_arch_vars arm64
gate_verify_bin arm64 "$EDEN_SYSROOT/System/Library/CoreServices/usernoted"

gate_info "Step 2: Cross-compile arm64 usernoted XPC idle/schedule probe"
TC_CLANG="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang"
SDK_ARM64="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -x "$TC_CLANG" ] || gate_die "missing toolchain clang: $TC_CLANG"
[ -d "$SDK_ARM64" ] || gate_die "missing arm64 SDK: $SDK_ARM64"

PROBE_C="$TMP_RUN/p2_live63_usernoted_probe.c"
PROBE_BIN="$TMP_RUN/p2-live63-usernoted-probe"
cat > "$PROBE_C" <<'EOF'
#include <dispatch/dispatch.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include <xpc/xpc.h>

static double now_epoch_sec(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + (double)tv.tv_usec / 1000000.0;
}

static xpc_object_t send_sync(xpc_connection_t conn, xpc_object_t req) {
    xpc_object_t rep = xpc_connection_send_message_with_reply_sync(conn, req);
    if (!rep || xpc_get_type(rep) != XPC_TYPE_DICTIONARY) {
        if (rep) xpc_release(rep);
        return NULL;
    }
    return rep;
}

static bool ping_stats(xpc_connection_t conn, int64_t *out_pid,
                       uint64_t *out_wakeups, bool *out_armed) {
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", "ping");
    xpc_object_t rep = send_sync(conn, req);
    xpc_release(req);
    if (!rep) return false;
    bool ok = xpc_dictionary_get_bool(rep, "ok");
    if (out_pid) *out_pid = xpc_dictionary_get_int64(rep, "pid");
    if (out_wakeups) *out_wakeups = xpc_dictionary_get_uint64(rep, "timer_wakeups");
    if (out_armed) *out_armed = xpc_dictionary_get_bool(rep, "timer_armed");
    xpc_release(rep);
    return ok;
}

static size_t count_items(xpc_connection_t conn, const char *op, const char *bundle_id,
                          const char *match_id, double *out_delivered_at) {
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", op);
    if (bundle_id) xpc_dictionary_set_string(req, "bundle_id", bundle_id);
    xpc_object_t rep = send_sync(conn, req);
    xpc_release(req);
    if (!rep) return 0;
    xpc_object_t items = xpc_dictionary_get_value(rep, "items");
    size_t count = 0;
    if (items && xpc_get_type(items) == XPC_TYPE_ARRAY) {
        size_t n = xpc_array_get_count(items);
        if (!match_id) {
            count = n;
        } else {
            for (size_t i = 0; i < n; i++) {
                xpc_object_t d = xpc_array_get_value(items, i);
                if (d && xpc_get_type(d) == XPC_TYPE_DICTIONARY) {
                    const char *id = xpc_dictionary_get_string(d, "id");
                    if (id && strcmp(id, match_id) == 0) {
                        count++;
                        if (out_delivered_at) {
                            *out_delivered_at = xpc_dictionary_get_double(d, "delivered_at");
                        }
                    }
                }
            }
        }
    }
    xpc_release(rep);
    return count;
}

static bool remove_all(xpc_connection_t conn, const char *op, const char *bundle_id) {
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(req, "op", op);
    if (bundle_id) xpc_dictionary_set_string(req, "bundle_id", bundle_id);
    xpc_object_t rep = send_sync(conn, req);
    xpc_release(req);
    if (!rep) return false;
    bool ok = xpc_dictionary_get_bool(rep, "ok");
    xpc_release(rep);
    return ok;
}

int main(int argc, char **argv) {
    int idle_sec = (argc >= 2) ? atoi(argv[1]) : 15;
    if (idle_sec < 3) idle_sec = 3;

    int fails = 0;
    const char *bundle = "org.edenos.p2live63";

    xpc_connection_t conn = xpc_connection_create_mach_service(
        "com.apple.usernoted.client", NULL, 0);
    if (!conn) {
        printf("CHECK usernoted-xpc-connect: FAIL (null conn)\n");
        return 1;
    }
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
        (void)ev;
    });
    xpc_connection_resume(conn);

    /* Wait up to 15s for usernoted to respond to ping. */
    int64_t pid = 0;
    uint64_t w0 = 0;
    bool armed0 = true;
    bool ping_ok = false;
    for (int i = 0; i < 30; i++) {
        if (ping_stats(conn, &pid, &w0, &armed0) && pid > 0) {
            ping_ok = true;
            break;
        }
        usleep(500000);
    }
    if (ping_ok) {
        printf("CHECK usernoted-ping: PASS (pid=%lld wakeups=%llu armed=%d)\n",
               (long long)pid, (unsigned long long)w0, armed0 ? 1 : 0);
    } else {
        printf("CHECK usernoted-ping: FAIL (no reply from com.apple.usernoted.client)\n");
        xpc_connection_cancel(conn);
        xpc_release(conn);
        return 1;
    }

    /* Clean any leftover test rows and verify pending queue is empty. */
    remove_all(conn, "remove_pending", bundle);
    remove_all(conn, "remove_delivered", bundle);
    size_t pending_init = count_items(conn, "get_pending", NULL, NULL, NULL);
    if (pending_init > 0) {
        remove_all(conn, "remove_pending", NULL);
        usleep(100000);
    }

    /* 1. Idle window: strictly 0 timer wakeups and timer_armed == false. */
    uint64_t w_idle0 = 0, w_idle1 = 0;
    bool a_idle0 = true, a_idle1 = true;
    ping_stats(conn, NULL, &w_idle0, &a_idle0);
    sleep((unsigned int)idle_sec);
    ping_stats(conn, NULL, &w_idle1, &a_idle1);
    if (!a_idle0 && !a_idle1 && w_idle1 == w_idle0) {
        printf("CHECK usernoted-idle-zero-wakeups: PASS (delta=%llu over %ds armed=%d)\n",
               (unsigned long long)(w_idle1 - w_idle0), idle_sec, a_idle1 ? 1 : 0);
    } else {
        printf("CHECK usernoted-idle-zero-wakeups: FAIL (delta=%llu over %ds armed0=%d armed1=%d)\n",
               (unsigned long long)(w_idle1 - w_idle0), idle_sec, a_idle0 ? 1 : 0, a_idle1 ? 1 : 0);
        fails++;
    }

    /* 2. Scheduled one-shot notification promotes on time and disarms. */
    double now = now_epoch_sec();
    xpc_object_t add1 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(add1, "op", "add_request");
    xpc_dictionary_set_string(add1, "id", "p2-live63-oneshot");
    xpc_dictionary_set_string(add1, "bundle_id", bundle);
    xpc_dictionary_set_string(add1, "title", "P2-LIVE-63 One-shot");
    xpc_dictionary_set_string(add1, "body", "Scheduled promotion test");
    xpc_dictionary_set_int64(add1, "trigger_type", 1);
    xpc_dictionary_set_double(add1, "fire_at", now + 1.0);
    xpc_dictionary_set_double(add1, "interval", 0.0);
    xpc_dictionary_set_bool(add1, "repeats", false);
    xpc_object_t rep1 = send_sync(conn, add1);
    xpc_release(add1);
    bool add1_ok = rep1 && xpc_dictionary_get_bool(rep1, "ok") && !xpc_dictionary_get_bool(rep1, "delivered");
    if (rep1) xpc_release(rep1);

    uint64_t w_before_os = 0, w_after_os = 0;
    bool armed_during_os = false, armed_after_os = true;
    ping_stats(conn, NULL, &w_before_os, &armed_during_os);

    size_t deliv_os = 0;
    for (int i = 0; i < 40; i++) {
        deliv_os = count_items(conn, "get_delivered", bundle, "p2-live63-oneshot", NULL);
        if (deliv_os == 1) break;
        usleep(100000);
    }
    usleep(150000);
    ping_stats(conn, NULL, &w_after_os, &armed_after_os);
    size_t pend_os = count_items(conn, "get_pending", bundle, NULL, NULL);
    if (add1_ok && armed_during_os && deliv_os == 1 && pend_os == 0 && !armed_after_os &&
        w_after_os > w_before_os) {
        printf("CHECK usernoted-scheduled-oneshot: PASS (wakeups_delta=%llu armed_after=%d)\n",
               (unsigned long long)(w_after_os - w_before_os), armed_after_os ? 1 : 0);
    } else {
        printf("CHECK usernoted-scheduled-oneshot: FAIL (add=%d armed_during=%d deliv=%zu pend=%zu armed_after=%d dw=%llu)\n",
               add1_ok ? 1 : 0, armed_during_os ? 1 : 0, deliv_os, pend_os, armed_after_os ? 1 : 0,
               (unsigned long long)(w_after_os - w_before_os));
        fails++;
    }

    /* 3. Repeating notification re-arms across multiple fires. */
    uint64_t w_rep0 = w_after_os;
    now = now_epoch_sec();
    xpc_object_t add2 = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(add2, "op", "add_request");
    xpc_dictionary_set_string(add2, "id", "p2-live63-repeat");
    xpc_dictionary_set_string(add2, "bundle_id", bundle);
    xpc_dictionary_set_string(add2, "title", "P2-LIVE-63 Repeat");
    xpc_dictionary_set_string(add2, "body", "Repeating re-arm test");
    xpc_dictionary_set_int64(add2, "trigger_type", 1);
    xpc_dictionary_set_double(add2, "fire_at", now + 0.6);
    xpc_dictionary_set_double(add2, "interval", 0.6);
    xpc_dictionary_set_bool(add2, "repeats", true);
    xpc_object_t rep2 = send_sync(conn, add2);
    xpc_release(add2);
    bool add2_ok = rep2 && xpc_dictionary_get_bool(rep2, "ok");
    if (rep2) xpc_release(rep2);

    uint64_t w_rep1 = w_rep0;
    bool armed_rep = false;
    double first_deliv_at = 0.0, latest_deliv_at = 0.0;
    for (int i = 0; i < 40; i++) {
        double ts = 0.0;
        if (count_items(conn, "get_delivered", bundle, "p2-live63-repeat", &ts) == 1) {
            if (first_deliv_at == 0.0) first_deliv_at = ts;
            latest_deliv_at = ts;
        }
        ping_stats(conn, NULL, &w_rep1, &armed_rep);
        if (w_rep1 >= w_rep0 + 2ULL && latest_deliv_at > first_deliv_at) break;
        usleep(100000);
    }
    size_t pend_rep = count_items(conn, "get_pending", bundle, "p2-live63-repeat", NULL);
    if (add2_ok && w_rep1 >= w_rep0 + 2ULL && latest_deliv_at > first_deliv_at &&
        pend_rep == 1 && armed_rep) {
        printf("CHECK usernoted-repeating-rearm: PASS (wakeups_delta=%llu dt=%.2fs armed=%d)\n",
               (unsigned long long)(w_rep1 - w_rep0), latest_deliv_at - first_deliv_at, armed_rep ? 1 : 0);
    } else {
        printf("CHECK usernoted-repeating-rearm: FAIL (add=%d dw=%llu dt=%.2f pend=%zu armed=%d)\n",
               add2_ok ? 1 : 0, (unsigned long long)(w_rep1 - w_rep0),
               latest_deliv_at - first_deliv_at, pend_rep, armed_rep ? 1 : 0);
        fails++;
    }

    /* 4. remove_pending disarms timer back to strictly 0 idle wakeups. */
    bool rm_ok = remove_all(conn, "remove_pending", bundle);
    usleep(100000);
    uint64_t w_dis0 = 0, w_dis1 = 0;
    bool armed_dis0 = true, armed_dis1 = true;
    ping_stats(conn, NULL, &w_dis0, &armed_dis0);
    sleep(2);
    ping_stats(conn, NULL, &w_dis1, &armed_dis1);
    if (rm_ok && !armed_dis0 && !armed_dis1 && w_dis1 == w_dis0) {
        printf("CHECK usernoted-remove-pending-disarm: PASS (delta=%llu over 2s armed=%d)\n",
               (unsigned long long)(w_dis1 - w_dis0), armed_dis1 ? 1 : 0);
    } else {
        printf("CHECK usernoted-remove-pending-disarm: FAIL (rm=%d dw=%llu armed0=%d armed1=%d)\n",
               rm_ok ? 1 : 0, (unsigned long long)(w_dis1 - w_dis0),
               armed_dis0 ? 1 : 0, armed_dis1 ? 1 : 0);
        fails++;
    }

    remove_all(conn, "remove_delivered", bundle);
    xpc_connection_cancel(conn);
    xpc_release(conn);
    return fails;
}
EOF

"$TC_CLANG" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
    --sysroot="$SDK_ARM64" -isysroot "$SDK_ARM64" \
    -std=c11 -O2 -Wall -Wextra -fblocks \
    -I"$EDEN_SYSROOT/usr/include" -L"$EDEN_SYSROOT/usr/lib" \
    "$PROBE_C" -lSystem -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

gate_info "Step 3: Acquire boot slot and stage isolated arm64 desktop root"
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
printf 'P2-LIVE-63-USERNOTED-IDLE %s usernoted-idle\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"

SERIAL_LOG="$TMP_RUN/serial.log"
QEMU_LOG="$TMP_RUN/qemu.log"
STAGE_SYSROOT="$TMP_RUN/stage-root"
IMG_DIR="$TMP_RUN/img"
EVIDENCE_LOG="${EDEN_P2_LIVE_63_USERNOTED_IDLE_LOG:-$GATE_BUILD/evidence/p2-live-63-usernoted-idle-arm64.serial.log}"

if ! cp -cR "$EDEN_SYSROOT" "$STAGE_SYSROOT" 2>/dev/null; then
    rm -rf "$STAGE_SYSROOT"
    mkdir -p "$STAGE_SYSROOT"
    cp -a "$EDEN_SYSROOT/." "$STAGE_SYSROOT/"
fi

mkdir -p "$STAGE_SYSROOT/usr/local/bin" "$STAGE_SYSROOT/System/Library/LaunchDaemons"
cp -f "$PROBE_BIN" "$STAGE_SYSROOT/usr/local/bin/p2-live63-usernoted-probe"
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-usernoted-probe"

cat > "$STAGE_SYSROOT/usr/local/bin/p2-live63-usernoted-idle-runner.sh" <<RUNNER
#!/bin/sh
set -u
_w=0
while [ "\$_w" -lt 90 ]; do
    if [ -f /tmp/loginwindow.ready ] && pgrep -x usernoted >/dev/null 2>&1; then
        break
    fi
    sleep 1
    _w=\$((_w + 1))
done
sleep 3

_fails=0
_un_pid=\$(pgrep -x usernoted 2>/dev/null | head -n 1 || true)
if [ -n "\$_un_pid" ]; then
    echo "CHECK usernoted-running: PASS (pid=\$_un_pid)"
else
    echo "CHECK usernoted-running: FAIL (usernoted not running)"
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
    _t0=\$(_read_cpu_ms "\$_un_pid")
    _probe_rc=0
    /usr/local/bin/p2-live63-usernoted-probe "${DURATION}" || _probe_rc=\$?
    _t1=\$(_read_cpu_ms "\$_un_pid")
    _delta_ms=\$((_t1 - _t0))
    _budget_ms=\$((${DURATION} * 15))
    if [ "\$_probe_rc" -eq 0 ]; then
        echo "CHECK usernoted-xpc-probe: PASS (rc=0)"
    else
        echo "CHECK usernoted-xpc-probe: FAIL (rc=\$_probe_rc)"
        _fails=\$((_fails + 1))
    fi
    if [ "\$_delta_ms" -le "\$_budget_ms" ]; then
        echo "CHECK usernoted-idle-cpu: PASS (cpu_ms=\$_delta_ms budget_ms=\$_budget_ms)"
    else
        echo "CHECK usernoted-idle-cpu: FAIL (cpu_ms=\$_delta_ms budget_ms=\$_budget_ms)"
        _fails=\$((_fails + 1))
    fi
fi

_crashes=0
if [ -d /Library/Logs/DiagnosticReports ]; then
    _crashes=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'usernoted|p2-live63-usernoted|\.crash\$|\.ips\$' || true)
fi
if [ "\$_crashes" -eq 0 ]; then
    echo "CHECK usernoted-diagnostic-reports: PASS (crashes=0)"
else
    echo "CHECK usernoted-diagnostic-reports: FAIL (crashes=\$_crashes)"
    _fails=\$((_fails + 1))
fi

echo "FAILS=\$_fails"
echo "P2-LIVE-63-USERNOTED-IDLE-DONE"
echo "P2_LIVE63_USERNOTED_RC=\$_fails"
exit "\$_fails"
RUNNER
chmod 755 "$STAGE_SYSROOT/usr/local/bin/p2-live63-usernoted-idle-runner.sh"

cat > "$STAGE_SYSROOT/System/Library/LaunchDaemons/org.edenos.p2-live63-usernoted-idle.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>org.edenos.p2-live63-usernoted-idle</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>/usr/local/bin/p2-live63-usernoted-idle-runner.sh</string>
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

gate_info "Step 4: Boot arm64 HVF desktop and run usernoted idle + scheduling gate (${DURATION}s idle window)"
EDEN_SYSROOT_ARM64="$STAGE_SYSROOT" \
sh "$LAUNCHER" --arch arm64 --autologin --headless --preset 1280x800 --hidpi 1 \
    --img-dir "$IMG_DIR" --serial-log "$SERIAL_LOG" \
    > "$QEMU_LOG" 2>&1 </dev/null &
QEMU_PID=$!

TIMEOUT_S=$((DURATION + 240))
ELAPSED=0
DONE=0
while [ "$ELAPSED" -lt "$TIMEOUT_S" ]; do
    if [ -f "$SERIAL_LOG" ] && grep -q "P2_LIVE63_USERNOTED_RC=" "$SERIAL_LOG"; then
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

[ "$DONE" -eq 1 ] || gate_die "guest usernoted idle check timed out after ${TIMEOUT_S}s (log=$EVIDENCE_LOG)"
grep -q "P2-LIVE-63-USERNOTED-IDLE-DONE" "$SERIAL_LOG" \
    || gate_die "missing P2-LIVE-63-USERNOTED-IDLE-DONE marker (log=$EVIDENCE_LOG)"
grep -q "FAILS=0" "$SERIAL_LOG" \
    || gate_die "usernoted idle check reported FAILS!=0 (log=$EVIDENCE_LOG)"
grep -q "P2_LIVE63_USERNOTED_RC=0" "$SERIAL_LOG" \
    || gate_die "guest runner exited non-zero (log=$EVIDENCE_LOG)"

gate_assert_serial_clean "$SERIAL_LOG"
echo "CHECK zero-panics-and-crashes: PASS"
echo "CHECK p2-live-63-usernoted-idle-arm64: PASS"
gate_info "PASS"
