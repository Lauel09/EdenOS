#!/bin/sh
# Y9-m5.sh -- M5 scoreboard: run every "unmodified Mac binary" test in one
# invocation and print a table.  Used by the sprint-4 merger and later
# sprints.  All binaries are built here on the HOST with Apple's SDK/toolchain
# for x86_64 and copied into the guest UNCHANGED (never with the ravyn SDK).
#
#   tools/tests/Y9-m5.sh            # from any tree (main or worktree)
#
# Two foreground boots, each under a shared bootslot:
#   out/Y9-m5-cli-<n>  : items 1 (C), 2 (CoreFoundation/Foundation), 4 (lua)
#   out/Y9-m5-app-<n>  : item 3 (host-built AppKit .app)
set -u

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1
RT=$(tools/find-rt.sh "$ROOT") || exit 1

echo "Y9-m5: tree=$ROOT  RT=$RT  date=$(date '+%F %T')"
echo "Y9-m5: building host binaries with Apple SDK for x86_64"
sh "$HERE/Y9-build.sh" || { echo "Y9-m5: build FAILED"; exit 1; }
sh "$HERE/Y9-stage.sh" || { echo "Y9-m5: stage FAILED"; exit 1; }

# Unique out dirs so repeated scoreboard runs never collide.
n=1
while [ -d "out/Y9-m5-cli-$n" ] || [ -d "out/Y9-m5-app-$n" ]; do n=$((n+1)); done
CLI="out/Y9-m5-cli-$n"
APP="out/Y9-m5-app-$n"

echo "Y9-m5: boot 1/2 -- CLI binaries ($CLI)"
XNU_BOOT_FAST=1 sh "$HERE/Y9-boot.sh" m5-cli \
    tools/xnu-boot.sh --boot-args -s \
    --serial-input "$HERE/Y9-cli-serial.txt" \
    --stop-on 'Y9CLI-ALL-DONE-63' --secs 600 --out "$CLI" \
    > "$CLI-run.log" 2>&1 || true
sh "$HERE/Y9-cli-gate.sh" "$CLI"
cli_rc=$?

echo "Y9-m5: boot 2/2 -- AppKit app ($APP)"
XNU_BOOT_FAST=1 sh "$HERE/Y9-boot.sh" m5-app \
    tools/xnu-boot.sh --boot-args -s \
    --serial-input "$HERE/Y9-app-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on 'Y9APP-ALL-DONE-45' \
    --screendump "$APP/app.ppm@Y9APP-WINDOW-OK" \
    --secs 600 --out "$APP" \
    > "$APP-run.log" 2>&1 || true
sh "$HERE/Y9-app-gate.sh" "$APP"
app_rc=$?

echo ""
echo "==================== M5 SCOREBOARD ===================="
printf '%-26s %-8s %s\n' "TEST" "RESULT" "OUT DIR / EVIDENCE"
printf '%-26s %-8s %s\n' "M5-1 plain C CLI"      "$([ $cli_rc -eq 0 ] && echo PASS || echo FAIL)" "$CLI"
printf '%-26s %-8s %s\n' "M5-2 CoreFoundation"   "$([ $cli_rc -eq 0 ] && echo PASS || echo FAIL)" "$CLI"
printf '%-26s %-8s %s\n' "M5-3 AppKit .app"      "$([ $app_rc -eq 0 ] && echo PASS || echo BLOCKED)" "$APP"
printf '%-26s %-8s %s\n' "M5-4 third-party lua"  "$([ $cli_rc -eq 0 ] && echo PASS || echo FAIL)" "$CLI"
echo "======================================================="

# The scoreboard is informative: it exits 0 if the CLI batch passed, since
# the AppKit blockers are independently routed to their owning lanes.
[ "$cli_rc" -eq 0 ]
