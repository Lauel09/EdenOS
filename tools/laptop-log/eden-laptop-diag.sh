#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# eden-laptop-diag: Crisp laptop diagnostic & app limit-test runner.
# Run from Alacritty on the laptop booted from USB (no root needed).
# Saves a self-contained bundle to ~/eden-laptop-diag-<timestamp>/ (readable
# on macOS at /Volumes/EdenOS/Users/eden/eden-laptop-diag-<timestamp>/).
set -u

PATH="/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:${PATH:-}"
export PATH

TS=$(date +%Y%m%d-%H%M%S 2>/dev/null || echo "boot")
OUT="${HOME:-/tmp}/eden-laptop-diag-$TS"
mkdir -p "$OUT/apptrace" "$OUT/crashes" "$OUT/spindump" || {
    OUT="/tmp/eden-laptop-diag-$TS"
    mkdir -p "$OUT/apptrace" "$OUT/crashes" "$OUT/spindump"
}
SUM="$OUT/SUMMARY.txt"
: > "$SUM"

say() { printf -- '%s\n' "$*" | tee -a "$SUM"; }
sec_now() { date +%s 2>/dev/null || echo 0; }

say "=== EdenOS Laptop Diag ($TS) ==="
say "Host: $(uname -a)"
say "User: $(id)"
say "Out:  $OUT"
say ""

# 1. Hardware, kernel, WindowServer, and service logs
say "[1/6] Capturing hardware, kernel, WindowServer, and service logs..."
sysctl hw.model hw.ncpu hw.memsize kern.boottime vm.loadavg > "$OUT/sysctl.txt" 2>&1 || true
command -v vm_stat >/dev/null 2>&1 && vm_stat > "$OUT/vm_stat_before.txt" 2>&1 || true
command -v kextstat >/dev/null 2>&1 && kextstat > "$OUT/kextstat.txt" 2>&1 || true
if command -v ioreg >/dev/null 2>&1; then
    ioreg -w 0 -r -c EdenUSBController > "$OUT/ioreg-xhci.txt" 2>&1 || true
    ioreg -w 0 -r -c IOGOPFramebuffer > "$OUT/ioreg-gop.txt" 2>&1 || true
    ioreg -w 0 -r -c EdenI2CHIDDevice > "$OUT/ioreg-i2c.txt" 2>&1 || true
fi
command -v dmesg >/dev/null 2>&1 && dmesg > "$OUT/dmesg.log" 2>&1 || true
command -v log >/dev/null 2>&1 && log show --last 5m > "$OUT/log-show.txt" 2>&1 || true
for f in /var/log/WindowServer.log /tmp/dock.log /tmp/systemuiserver.log /var/log/system.log; do
    [ -r "$f" ] && tail -n 400 "$f" > "$OUT/$(basename "$f")" 2>/dev/null || true
done
cat "$OUT/dmesg.log" "$OUT/WindowServer.log" "$OUT/log-show.txt" 2>/dev/null \
    | grep -E "NEON-CA perf|W7SKY|IOUSBFamily:|uhub|umass|timeout|STALL|polling-only|hfs:|EdenI2C|EdenDesignWareI2C|ihidev" \
    | tail -n 200 > "$OUT/perf-and-usb.log" || true
cp -f /Library/Logs/DiagnosticReports/*.ips "$OUT/crashes/" 2>/dev/null || true
cp -f "$HOME/Library/Logs/DiagnosticReports/"*.ips "$OUT/crashes/" 2>/dev/null || true
CRASH_N=$(ls "$OUT/crashes" 2>/dev/null | wc -l | tr -d ' ')
XHCI_WARN=$(grep -cE "BOT .*failed|STALL|timeout|polling-only" "$OUT/perf-and-usb.log" 2>/dev/null || echo 0)
LAST_PERF=$(grep "NEON-CA perf" "$OUT/perf-and-usb.log" 2>/dev/null | tail -n 1 || true)
say "  crashes=$CRASH_N  xhci_warnings=$XHCI_WARN"
[ -n "$LAST_PERF" ] && say "  last_perf: $LAST_PERF"

# 2. Idle CPU & RAM baseline (3 samples, 2s apart)
say "[2/6] Sampling idle CPU & RAM (3 samples, 2s apart)..."
: > "$OUT/ps-before.txt"
for i in 1 2 3; do
    printf -- '--- sample %s (%s) ---\n' "$i" "$(date +%H:%M:%S)" >> "$OUT/ps-before.txt"
    ps -axo pid,ppid,user,%cpu,%mem,rss,vsz,time,comm >> "$OUT/ps-before.txt" 2>&1 || \
        ps aux >> "$OUT/ps-before.txt" 2>&1 || true
    [ "$i" -lt 3 ] && sleep 2
done
say "  Top CPU (idle):"
awk '/^--- sample 3/{f=1;next} f && NR>1' "$OUT/ps-before.txt" \
    | sort -k4 -rn | head -n 6 | sed 's/^/    /' | tee -a "$SUM"
say "  Top RSS KB (idle):"
awk '/^--- sample 3/{f=1;next} f && NR>1' "$OUT/ps-before.txt" \
    | sort -k6 -rn | head -n 6 | sed 's/^/    /' | tee -a "$SUM"

# 3. USB root I/O latency (4 MiB sequential + 50 small file metadata/read ops)
say "[3/6] Measuring USB root I/O latency..."
IOFILE="$OUT/.iotest.bin"
T0=$(sec_now)
dd if=/dev/zero of="$IOFILE" bs=65536 count=64 >/dev/null 2>&1 || true
sync
T1=$(sec_now)
dd if="$IOFILE" of=/dev/null bs=65536 count=64 >/dev/null 2>&1 || true
T2=$(sec_now)
rm -f "$IOFILE"
M0=$(sec_now)
i=0
while [ "$i" -lt 50 ]; do
    stat /System/Library/Frameworks/AppKit.framework/Versions/C/AppKit >/dev/null 2>&1 || true
    i=$((i + 1))
done
M1=$(sec_now)
say "  usb_write_sync_4MB=$((T1 - T0))s  usb_read_4MB=$((T2 - T1))s  50x_stat=$((M1 - M0))s"

# 4. Alacritty live render/scroll burst + spindump call-stack profiling (by PID)
say "[4/6] Profiling Alacritty, Dock, SkyLightServer, and Atlas (spindump 3s @ 10ms)..."
if command -v spindump >/dev/null 2>&1; then
    APID=$(pgrep -x alacritty 2>/dev/null | head -n 1 || true)
    if [ -n "$APID" ]; then
        spindump "$APID" 3 10 -heavy -o "$OUT/spindump/alacritty.spin.txt" \
            > "$OUT/spindump/alacritty.err" 2>&1 &
        SPID=$!
        B0=$(sec_now)
        seq 1 400 | while read -r n; do
            printf -- 'diag-scroll-line-%04d: abcdefghijklmnopqrstuvwxyz0123456789\n' "$n"
        done >/dev/tty 2>/dev/null || true
        B1=$(sec_now)
        wait "$SPID" 2>/dev/null || true
        say "  alacritty_400_lines=$((B1 - B0))s  spindump_bytes=$(wc -c < "$OUT/spindump/alacritty.spin.txt" 2>/dev/null | tr -d ' ' || echo 0)"
    fi
    for proc in Dock SkyLightServer Atlas; do
        PPID_T=$(pgrep -x "$proc" 2>/dev/null | head -n 1 || true)
        if [ -n "$PPID_T" ]; then
            spindump "$PPID_T" 3 10 -heavy -o "$OUT/spindump/${proc}.spin.txt" \
                > "$OUT/spindump/${proc}.err" 2>&1 || true
            sz=$(wc -c < "$OUT/spindump/${proc}.spin.txt" 2>/dev/null | tr -d ' ' || echo 0)
            say "  spindump_${proc}_pid=${PPID_T}_bytes=${sz}"
        fi
    done
else
    say "  spindump not available"
fi

# 5. App launch & hang/crash test via apptrace (8s each)
say "[5/6] Testing core apps with apptrace (8s each)..."
APPS="/System/Library/CoreServices/Atlas.app
/System/Applications/Pulse.app
/System/Applications/System Settings.app
/System/Applications/Utilities/System Information.app
/System/Applications/Beacon.app"

OLD_IFS=$IFS
IFS='
'
for app in $APPS; do
    name=$(basename "$app" .app)
    if [ ! -d "$app" ]; then
        say "  $name: MISSING ($app)"
        continue
    fi
    A0=$(sec_now)
    if command -v apptrace >/dev/null 2>&1; then
        apptrace run --timeout 8 --out "$OUT/apptrace" "$app" \
            > "$OUT/apptrace/${name}.stdout.log" 2>&1
        rc=$?
    else
        open -W "$app" >/dev/null 2>&1 &
        apid=$!; sleep 6; kill "$apid" 2>/dev/null || true; rc=0
    fi
    A1=$(sec_now)
    say "  $name: rc=$rc elapsed=$((A1 - A0))s"
done
IFS=$OLD_IFS

# 6. Post-test CPU/RAM snapshot to catch SkyLightServer leaks or runaway threads
say "[6/6] Capturing post-test CPU/RAM & flushing to USB..."
command -v vm_stat >/dev/null 2>&1 && vm_stat > "$OUT/vm_stat_after.txt" 2>&1 || true
ps -axo pid,ppid,user,%cpu,%mem,rss,vsz,time,comm > "$OUT/ps-after.txt" 2>&1 || true
say "  Top RSS KB (after):"
tail -n +2 "$OUT/ps-after.txt" | sort -k6 -rn | head -n 6 | sed 's/^/    /' | tee -a "$SUM"
sync

say ""
say "Done. Shut down cleanly, plug USB into Mac, and share:"
say "  /Volumes/EdenOS$OUT/SUMMARY.txt"
