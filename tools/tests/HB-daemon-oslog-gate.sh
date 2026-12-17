#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-daemon-oslog-gate.sh: In-guest cold-boot verification gate confirming
# every core EdenOS system daemon emits structured os_log records into
# /usr/libexec/logd with zero corrupt or dropped records.
set -u

FAIL=0
fail() {
    echo "HB-DAEMON-OSLOG-CHECK-FAIL: $1"
    FAIL=1
}
pass() {
    echo "HB-DAEMON-OSLOG-CHECK-PASS: $1"
}

# Wait briefly for logd sockets to come up
WAITED=0
while [ ! -S /var/run/logd.sock ] || [ ! -S /var/run/logd.stream.sock ]; do
    sleep 1
    WAITED=$((WAITED + 1))
    [ "$WAITED" -ge 15 ] && break
done

if [ ! -S /var/run/logd.sock ]; then
    fail "/var/run/logd.sock not ready"
    echo "HB-DAEMON-OSLOG-FAIL"
    exit 1
fi

# (a) Verify real XNU kernel boot records in unified journal
KLOG_OUT=/tmp/hb-daemon-oslog-kernel.txt
/usr/bin/log show --source kernel > "$KLOG_OUT" 2>&1
KLOG_LINES=$(wc -l < "$KLOG_OUT" | tr -d ' ')
if [ "$KLOG_LINES" -ge 1 ] && grep -q 'com.apple.xnu' "$KLOG_OUT"; then
    pass "kernel boot records present ($KLOG_LINES lines, com.apple.xnu)"
else
    fail "missing XNU kernel boot records in log show --source kernel"
    head -n 10 "$KLOG_OUT"
fi

# (b) Verify structured startup/ready records from all 8 core daemons
check_subsystem() {
    SUB="$1"
    PAT="$2"
    OUT="/tmp/hb-daemon-oslog-${SUB}.txt"
    TRY=0
    while [ "$TRY" -lt 20 ]; do
        /usr/bin/log show --subsystem "$SUB" > "$OUT" 2>&1
        if grep -Eq "$PAT" "$OUT"; then
            CNT=$(wc -l < "$OUT" | tr -d ' ')
            pass "subsystem=$SUB records=$CNT"
            return 0
        fi
        sleep 1
        TRY=$((TRY + 1))
    done
    fail "subsystem=$SUB missing expected pattern ($PAT)"
    head -n 10 "$OUT"
    return 1
}

check_subsystem "com.apple.cfprefsd"       "cfprefsd listening"
check_subsystem "com.apple.distnoted"      "distnoted listening"
check_subsystem "com.apple.launchservices" "lsd listening"
check_subsystem "com.apple.ReportCrash"    "ReportCrash ready"
check_subsystem "com.apple.loginwindow"    "loginwindow.*ready"
check_subsystem "com.apple.pboard"         "pboard ready"
check_subsystem "com.apple.iohideventsystem" "hidd ready"
check_subsystem "com.apple.SkyLight"       "SkyLightServer ready"

# (c) Verify log stats integrity: corrupt_records=0 and dropped=0
STATS_OUT=/tmp/hb-daemon-oslog-stats.txt
/usr/bin/log stats > "$STATS_OUT" 2>&1
cat "$STATS_OUT"
if grep -q 'corrupt_records=0' "$STATS_OUT" && grep -q 'dropped=0' "$STATS_OUT"; then
    pass "log stats clean (corrupt_records=0 dropped=0)"
else
    fail "log stats reported corrupt or dropped records"
fi

if [ "$FAIL" -eq 0 ]; then
    echo "HB-DAEMON-OSLOG-PASS"
    exit 0
fi
echo "HB-DAEMON-OSLOG-FAIL"
exit 1
