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
next_out() {
    prefix=$1; n=1
    while [ -d "out/$prefix-$n" ] || [ -f "out/$prefix-$n-run.log" ]; do
        n=$((n+1))
    done
    echo "out/$prefix-$n"
}
CLI=$(next_out Y9-m5-cli)
APP=$(next_out Y9-m5-app)

# A QEMU firmware stall under load is a flake, not a ravyn failure: retry that
# ONE boot once.  A genuine gate BLOCKED result never contains these strings,
# so a real AppKit blocker is not retried or hidden.
is_flake() {
    grep -a -q -E 'BOOT FAILED|stalled after nothing|no shell prompt within' \
        "$1-run.log" 2>/dev/null
}

boot_cli() {
    XNU_BOOT_FAST=1 sh "$HERE/Y9-boot.sh" m5-cli \
        tools/xnu-boot.sh --boot-args -s \
        --serial-input "$HERE/Y9-cli-serial.txt" \
        --stop-on 'Y9CLI-ALL-DONE-63' --secs 600 --out "$1" \
        > "$1-run.log" 2>&1 || true
    sh "$HERE/Y9-cli-gate.sh" "$1"
}

echo "Y9-m5: boot 1/2 -- CLI binaries ($CLI)"
boot_cli "$CLI"
cli_rc=$?
if [ "$cli_rc" -ne 0 ] && is_flake "$CLI"; then
    echo "Y9-m5: CLI boot stalled before firmware (QEMU flake); retrying once"
    CLI=$(next_out Y9-m5-cli)
    boot_cli "$CLI"
    cli_rc=$?
fi

boot_app() {
    XNU_BOOT_FAST=1 sh "$HERE/Y9-boot.sh" m5-app \
        tools/xnu-boot.sh --boot-args -s \
        --serial-input "$HERE/Y9-app-serial.txt" \
        --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
        --stop-on 'Y9APP-ALL-DONE-45' \
        --screendump "$1/app.ppm@Y9APP-WINDOW-OK" \
        --secs 600 --out "$1" \
        > "$1-run.log" 2>&1 || true
    sh "$HERE/Y9-app-gate.sh" "$1"
}

echo "Y9-m5: boot 2/2 -- AppKit app ($APP)"
boot_app "$APP"
app_rc=$?
if [ "$app_rc" -ne 0 ] && is_flake "$APP"; then
    echo "Y9-m5: AppKit boot stalled before firmware (QEMU flake); retrying once"
    APP=$(next_out Y9-m5-app)
    boot_app "$APP"
    app_rc=$?
fi

# Per-item results: one failing binary must not mislabel the other binaries.
item_result() {
    grep -F "$2 " "$1/$3" 2>/dev/null | awk 'NR==1{print $2}'
}
r1=$(item_result "$CLI" M5-1 .y9-cli-status); r1=${r1:-FAIL}
r2=$(item_result "$CLI" M5-2 .y9-cli-status); r2=${r2:-FAIL}
r3=$(item_result "$APP" M5-3 .y9-app-status); r3=${r3:-BLOCKED}
r4=$(item_result "$CLI" M5-4 .y9-cli-status); r4=${r4:-FAIL}

echo ""
echo "==================== M5 SCOREBOARD ===================="
printf '%-26s %-8s %s\n' "TEST" "RESULT" "OUT DIR / EVIDENCE"
printf '%-26s %-8s %s\n' "M5-1 plain C CLI"      "$r1" "$CLI"
printf '%-26s %-8s %s\n' "M5-2 CoreFoundation"   "$r2" "$CLI"
printf '%-26s %-8s %s\n' "M5-3 AppKit .app"      "$r3" "$APP"
printf '%-26s %-8s %s\n' "M5-4 third-party lua"  "$r4" "$CLI"
echo "======================================================="

# Gate requires the table *with changes since sprint 4*.
base="$HERE/Y9-s4-baseline.txt"
echo "Changes since sprint 4 (baseline $base):"
for pair in "M5-1 $r1" "M5-2 $r2" "M5-3 $r3" "M5-4 $r4"; do
    set -- $pair
    tag=$1; now=$2
    was=$(grep -F "$tag " "$base" 2>/dev/null | awk 'NR==1{print $2}')
    was=${was:-UNKNOWN}
    if [ "$now" = "$was" ]; then
        printf '  %-6s %s (unchanged)\n' "$tag" "$now"
    else
        printf '  %-6s %s -> %s\n' "$tag" "$was" "$now"
    fi
done

# The scoreboard is informative: it exits 0 if the CLI batch passed, since
# the AppKit blockers are independently routed to their owning lanes.
[ "$cli_rc" -eq 0 ]
