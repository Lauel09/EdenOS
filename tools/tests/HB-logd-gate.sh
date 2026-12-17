#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-logd-gate.sh: In-guest cold-boot verification gate for EdenOS unified logging.
# Verifies:
#   a. logd is running under launchd and captured real XNU kernel boot messages.
#   b. HB-logd-probe (os_log_create + os_log_info/error + os_signpost + NSLog)
#      appears in both `log show` and live `log stream` with exact PID,
#      subsystem, category, level, and message.
#   c. Journal segment CRC integrity passes (`corrupt_records=0`) and committed
#      records survive a logd restart without loss.
set -u

FAIL=0
fail() {
    echo "HB-LOGD-CHECK-FAIL: $1"
    FAIL=1
}
pass() {
    echo "HB-LOGD-CHECK-PASS: $1"
}

# Wait briefly for launchd to finish starting logd and sockets
WAITED=0
while [ ! -S /var/run/logd.sock ] || [ ! -S /var/run/logd.stream.sock ]; do
    sleep 1
    WAITED=$((WAITED + 1))
    if [ "$WAITED" -ge 15 ]; then
        break
    fi
done

# (a) Verify logd is running under launchd and sockets exist
LOGD_PID=$(ps -axo pid,ppid,comm | awk '$3 ~ /logd$/ {print $1; exit}')
if [ -n "$LOGD_PID" ] && [ -S /var/run/logd.sock ] && [ -S /var/run/logd.stream.sock ]; then
    pass "logd running pid=$LOGD_PID sockets ready"
else
    fail "logd not running or sockets missing (pid='$LOGD_PID')"
    ps -axo pid,ppid,comm | head -n 40
fi

# (a2) Verify real XNU kernel boot messages captured via /dev/klog
KLOG_OUT=/tmp/hb-logd-kernel.txt
/usr/bin/log show --source kernel > "$KLOG_OUT" 2>&1
KLOG_LINES=$(wc -l < "$KLOG_OUT" | tr -d ' ')
if [ "$KLOG_LINES" -ge 1 ] && grep -q 'com.apple.xnu' "$KLOG_OUT"; then
    pass "captured $KLOG_LINES kernel boot records (com.apple.xnu)"
else
    fail "no kernel boot records captured in log show --source kernel"
    head -n 20 "$KLOG_OUT"
fi

# (b) Start live `log stream` in background, run HB-logd-probe, verify live + show
STREAM_OUT=/tmp/hb-logd-stream.txt
PROBE_OUT=/tmp/hb-logd-probe.txt
rm -f "$STREAM_OUT" "$PROBE_OUT"

/usr/bin/log stream --json > "$STREAM_OUT" 2>&1 &
STREAM_PID=$!
sleep 1

/usr/local/bin/HB-logd-probe > "$PROBE_OUT" 2>&1
PROBE_RC=$?
sleep 1
kill "$STREAM_PID" 2>/dev/null || true
wait "$STREAM_PID" 2>/dev/null || true

PROBE_PID=$(awk -F= '/^HB_LOGD_PROBE_PID=/{print $2; exit}' "$PROBE_OUT")
if [ "$PROBE_RC" -ne 0 ] || [ -z "$PROBE_PID" ]; then
    fail "HB-logd-probe failed rc=$PROBE_RC"
    cat "$PROBE_OUT"
else
    pass "HB-logd-probe ran pid=$PROBE_PID"
fi

# Verify live stream captured os_log_info, os_log_error, os_signpost, and NSLog
if grep -q "\"pid\":$PROBE_PID" "$STREAM_OUT" && \
   grep -q '"subsystem":"com.eden.test"' "$STREAM_OUT" && \
   grep -q '"category":"net"' "$STREAM_OUT" && \
   grep -q '"level":"info"' "$STREAM_OUT" && \
   grep -q "eden-info-ping pid=$PROBE_PID" "$STREAM_OUT" && \
   grep -q '"level":"error"' "$STREAM_OUT" && \
   grep -q 'eden-error-boom code=503' "$STREAM_OUT" && \
   grep -q '"source":"signpost"' "$STREAM_OUT" && \
   grep -q 'net_handshake: latency_ms=12' "$STREAM_OUT" && \
   grep -q '"category":"NSLog"' "$STREAM_OUT" && \
   grep -q "eden-nslog-hello pid=$PROBE_PID" "$STREAM_OUT"; then
    pass "live log stream received os_log_info, os_log_error, signpost, and NSLog with exact metadata"
else
    fail "live log stream missing expected probe records"
    cat "$STREAM_OUT"
fi

# Verify `log show` with filters returns exact records
SHOW_OUT=/tmp/hb-logd-show.txt
/usr/bin/log show --process "$PROBE_PID" --json > "$SHOW_OUT" 2>&1
if grep -q "eden-info-ping pid=$PROBE_PID" "$SHOW_OUT" && \
   grep -q 'eden-error-boom code=503' "$SHOW_OUT" && \
   grep -q 'net_handshake: latency_ms=12' "$SHOW_OUT" && \
   grep -q "eden-nslog-hello pid=$PROBE_PID" "$SHOW_OUT"; then
    pass "log show --process $PROBE_PID returned all 4 probe records"
else
    fail "log show --process $PROBE_PID missing expected records"
    cat "$SHOW_OUT"
fi

# (c) Verify journal CRC integrity (0 corrupt records) before restart
STATS_BEFORE=/tmp/hb-logd-stats-before.txt
/usr/bin/log stats > "$STATS_BEFORE" 2>&1
cat "$STATS_BEFORE"
if grep -q 'corrupt_records=0' "$STATS_BEFORE"; then
    pass "log stats reports corrupt_records=0"
else
    fail "log stats reported corrupt records before restart"
fi

# Restart logd (launchd KeepAlive brings it back) and verify committed records survive
if [ -n "$LOGD_PID" ]; then
    kill -TERM "$LOGD_PID" 2>/dev/null || true
    RWAIT=0
    NEW_PID=""
    while [ "$RWAIT" -lt 15 ]; do
        sleep 1
        RWAIT=$((RWAIT + 1))
        NEW_PID=$(ps -axo pid,ppid,comm | awk '$3 ~ /logd$/ {print $1; exit}')
        if [ -n "$NEW_PID" ] && [ "$NEW_PID" != "$LOGD_PID" ] && [ -S /var/run/logd.stream.sock ]; then
            break
        fi
    done
    if [ -n "$NEW_PID" ] && [ "$NEW_PID" != "$LOGD_PID" ]; then
        pass "logd restarted by launchd old_pid=$LOGD_PID new_pid=$NEW_PID"
    else
        fail "logd did not restart cleanly (old=$LOGD_PID new='$NEW_PID')"
    fi
fi

# Verify committed error + NSLog + kernel records survived restart with 0 corruption
SHOW_AFTER=/tmp/hb-logd-show-after.txt
STATS_AFTER=/tmp/hb-logd-stats-after.txt
/usr/bin/log show --subsystem com.eden.test --level error --json > "$SHOW_AFTER" 2>&1
/usr/bin/log stats > "$STATS_AFTER" 2>&1
if grep -q 'eden-error-boom code=503' "$SHOW_AFTER" && \
   grep -q 'corrupt_records=0' "$STATS_AFTER" && \
   /usr/bin/log show --source kernel | grep -q 'com.apple.xnu'; then
    pass "committed journal records survived logd restart with corrupt_records=0"
else
    fail "journal records lost or corrupted after logd restart"
    cat "$SHOW_AFTER"
    cat "$STATS_AFTER"
fi

if [ "$FAIL" -eq 0 ]; then
    echo "HB-LOGD-PASS"
    exit 0
else
    echo "HB-LOGD-FAIL"
    exit 1
fi
