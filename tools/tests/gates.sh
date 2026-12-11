#!/bin/sh
# One-command regression suite for the ravynOS boot gates.
#
# Usage: tools/tests/gates.sh [floor] [--list] [--only NAME[,NAME...]]
#                             [--out PREFIX] [--recheck] [--keep-going]
#   floor        run the 4-leg regression floor (draw, wsdraw, mu, appkitwin):
#                take a shared QEMU bootslot itself, run each leg, print one
#                PASS/FAIL table.  Default out prefix: out/Y8-floor.
#   --list       print gate names and what each proves
#   --only NAME  run just those gates (comma list or repeated)
#   --out PREFIX output prefix; gate NAME boots into PREFIX-NAME (default out/gates)
#   --recheck    boot nothing: re-evaluate markers on existing PREFIX-NAME/serial.log
#   Env GATES_BOOT_WRAP="cmd args"  command prefix for each boot (e.g. a lock script).
#
# Gates (each: own --out dir, own timeout, expected markers):
#   d12   single-user: launchctl, syslogd, notifyd, XPC, entropy, libm, Foundation
#   d15   non-`-s` boot: fsck/mount, launchd up, syslogd/notifyd running
#   mu    multi-user: getty login on /dev/console, console survives launchctl.System
#   draw  d14drawtest draws via CoreGraphics and exits 0 (the /dev/fb mmap
#         iocount leak that hung close() is fixed)
# FAIL if a marker is missing or the log has `panic` / `crashed:`.
# `assertion failed` is only a warning.  Exit status: 0 all pass, 1 any FAIL.
# Inputs live in tools/tests/gates/.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
G=$HERE/gates
cd "$ROOT"
ALL="d12 d15 mu draw"
PREFIX=out/gates; ONLY=""; RECHECK=0; LIST=0; FLOOR=0
if [ "${1:-}" = floor ]; then FLOOR=1; PREFIX=out/Y8-floor; shift; fi
while [ $# -gt 0 ]; do
    case $1 in
        --list) LIST=1 ;;
        --only) ONLY="$ONLY ${2:-}"; shift ;;
        --out) PREFIX=${2:-}; shift ;;
        --recheck) RECHECK=1 ;;
        --keep-going) ;;
        -h|--help) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "gates.sh: unknown option $1" >&2; exit 2 ;;
    esac
    shift
done
ONLY=$(echo "$ONLY" | tr ',' ' ')

# ---- regression floor ----------------------------------------------------
# Each floor_check_<name> prints one short note and returns 0 (PASS) or 1
# (FAIL with a *specific* reason, never a guessed cause).  The generic gates
# below are intentionally separate: the floor legs use their own standalone
# scripts/serial files and must share a single bootslot for the whole run.
floor_check_draw() {
    o=$1
    [ -s "$o/serial.log" ] || { echo "no serial.log"; return 1; }
    grep -a -q '^DRAW-EXIT=0' "$o/serial.log" || { echo "DRAW-EXIT=0 missing"; return 1; }
    grep -a -q 'drawshot: PASS' "$o.gate.log" 2>/dev/null || { echo "fbcheck pixel assertion failed"; return 1; }
    echo "CoreGraphics pixels"
}
floor_check_wsdraw() {
    o=$1
    [ -s "$o/serial.log" ] || { echo "no serial.log"; return 1; }
    grep -a -q 'D16WS-DRAW-OK' "$o/serial.log" || { echo "D16WS-DRAW-OK missing (WS SIGBUS?)"; return 1; }
    grep -a -q 'wsdrawshot: PASS' "$o.gate.log" 2>/dev/null || { echo "compositor pixel assertion failed"; return 1; }
    echo "WS compositor pixels"
}
floor_check_mu() {
    o=$1
    [ -s "$o/serial.log" ] || { echo "no serial.log"; return 1; }
    grep -a -q '^MU-LOGIN-OK' "$o/serial.log" || { echo "MU-LOGIN-OK missing"; return 1; }
    grep -a -q '^MU-SHELL-LATE-56' "$o/serial.log" || { echo "MU-SHELL-LATE-56 missing"; return 1; }
    echo "login + late shell"
}
floor_check_appkitwin() {
    o=$1
    [ -s "$o/serial.log" ] || { echo "no serial.log"; return 1; }
    grep -a -q '^W1-APPKIT-WIN-OK' "$o/serial.log" || { echo "W1-APPKIT-WIN-OK missing"; return 1; }
    grep -a -q '^W1AK-EXIT=0' "$o/serial.log" || { echo "W1AK-EXIT=0 missing"; return 1; }
    grep -a -q 'w1-check-appkitwin: PASS' "$o.gate.log" 2>/dev/null || { echo "green window pixel check failed"; return 1; }
    echo "AppKit window + green pixels"
}

run_floor() {
    RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
    COORD=$RT/coord
    export XNU_BOOT_FAST=1   # avoid the ACPICPU::start stall under host load
    SLOT=""
    floor_cleanup() {
        for d in "$PREFIX"-*; do
            [ -d "$d" ] || continue
            rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
        done
        if [ -n "$SLOT" ]; then
            rm -f "$COORD/$SLOT/owner"
            rmdir "$COORD/$SLOT" 2>/dev/null || true
        fi
    }
    if [ "$RECHECK" = 0 ]; then
        free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
        [ "${free:-0}" -ge 10 ] || { echo "gates.sh floor: disk low ($free GB)" >&2; return 2; }
        # Z8: bounded wait with a specific error when coord/ is wrong or all
        # three shared slots are held (the old `until mkdir ...; sleep 20`
        # loop hung forever, so a bad COORD looked like a frozen gate).
        SLOT=$(Z8_BOOTSLOT_TIMEOUT=${Z8_BOOTSLOT_TIMEOUT:-1800} \
               sh "$ROOT/tools/tests/Z8-bootslot.sh" "$COORD" "Y8 $(date +%s)") || {
            echo "gates.sh floor: could not take a bootslot" >&2; return 2; }

        trap floor_cleanup EXIT HUP INT TERM
        echo "gates.sh floor: took $SLOT ($(date +%s))"
    fi
    FLOOR_RUN=${ONLY:-"draw wsdraw mu appkitwin"}
    FLOOR_RESULTS=""; FLOOR_FAILS=0
    for n in $FLOOR_RUN; do
        case $n in draw|wsdraw|mu|appkitwin) ;; *)
            echo "gates.sh floor: unknown gate '$n'" >&2; return 2 ;;
        esac
        out=$PREFIX-$n; status=PASS; notes=""; t0=$(date +%s)
        if [ "$RECHECK" = 0 ]; then
            mkdir -p "$out"
            case $n in
            draw)
                sh tools/tests/drawshot.sh "$out" > "$out.gate.log" 2>&1 \
                    || notes="drawshot rc=$?; "
                ;;
            wsdraw)
                sh tools/tests/wsdrawshot.sh "$out" > "$out.gate.log" 2>&1 \
                    || notes="wsdrawshot rc=$?; "
                ;;
            mu)
                tools/xnu-boot.sh --fast --serial-expect 'login: ' \
                    --serial-input tools/tests/mu-login-serial.txt \
                    --stop-on '^MU-SHELL-LATE-56' --secs 600 \
                    --out "$out" > "$out.run.log" 2>&1 \
                    || notes="mu boot rc=$?; "
                ;;
            appkitwin)
                tools/xnu-boot.sh --fast --boot-args -s \
                    --serial-input "$ROOT/tools/tests/w1-gate5-serial.txt" \
                    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
                    --stop-on '^W1AK-DONE' \
                    --screendump "$out/win.ppm@W1-APPKIT-WIN-OK" \
                    --secs 600 --out "$out" > "$out.run.log" 2>&1 || true
                sh tools/tests/w1-check-appkitwin.sh "$out" > "$out.gate.log" 2>&1 \
                    || notes="appkitwin check rc=$?; "
                ;;
            esac
        fi
        if why=$(floor_check_$n "$out" 2>&1); then
            notes="${notes}$why"
        else
            status=FAIL; notes="${notes}$why"
        fi
        [ "$status" = PASS ] || FLOOR_FAILS=$((FLOOR_FAILS + 1))
        # Z8: free the ~1.3 GiB HFS image as soon as this leg is checked.  The
        # trap below only ran at EXIT, so a 4-leg floor held ~5 GiB while ten
        # workers shared the disk; now at most one leg's image is live.
        rm -rf "$out/root.img" "$out/vars.fd" "$out/fat" "$out/root"
        el=$(( $(date +%s) - t0 ))
        FLOOR_RESULTS="$FLOOR_RESULTS$(printf '%-11s %-5s %5ss  %s' "$n" "$status" "$el" "$notes")
"
        echo "== floor/$n: $status ($el s) $notes"
    done
    echo
    echo "FLOOR GATE  RESULT  TIME  NOTES"
    printf '%s' "$FLOOR_RESULTS"
    echo "$FLOOR_FAILS floor gate(s) failed"
    [ "$FLOOR_FAILS" -eq 0 ]
}

if [ "$FLOOR" = 1 ]; then run_floor; exit $?; fi

# gate_<name>: sets DESC SECS ARGS (extra xnu-boot args) and MARKS (one ERE per
# line, matched against the cleaned serial log).  Line-anchored markers avoid
# matching the shell's echo of the typed command.
gate_define() {
    case $1 in
    d12) DESC="single-user D12: launchctl, syslogd, notifyd, XPC, Foundation"; SECS=400
         ARGS="--boot-args -s --stop-on ^D10-DONE --serial-input $G/d12-serial.txt --test-job $G/org.ravyn.d10.plist --test-job $G/org.ravyn.xpctest.plist"
         MARKS='^D12-SHELL-OK
^XPCTEST-OK
^RNG-OK
pow=1448\.154688
^FDN-OK
^FDNTEST-EXIT=0
^A17-GUEST-EPOCH-[0-9]+
^D10-REPORT-1
^[0-9]+[[:space:]]+-[[:space:]]+com\.apple\.syslogd
^[0-9]+[[:space:]]+-[[:space:]]+com\.apple\.notifyd
^D10-DONE' ;;
    d15) DESC="non-s boot: fsck/mount, launchd, syslogd + notifyd"; SECS=240
         ARGS="--stop-on ^D10-DONE --test-job $G/org.ravyn.d15.plist"
         MARKS='hfs: mounted
Executing fsck_hfs
launchd\[1\] has started up\. \*\*\*
^D10-REPORT-1
^[0-9]+[[:space:]]+-[[:space:]]+com\.apple\.syslogd
^[0-9]+[[:space:]]+-[[:space:]]+com\.apple\.notifyd
^D10-REPORT-2
^D10-DONE' ;;
    mu) DESC="multi-user login gate (mu-7): getty, root login, console survives"; SECS=420
         ARGS="--serial-expect login:[[:space:]] --stop-on ^MU-SHELL-LATE-56 --serial-input $G/mu-serial.txt --test-job $G/org.ravyn.cn.plist --test-job $G/org.ravyn.mu.plist"
         MARKS='^CN-REPORT-1
login: root
^CN-REPORT-2
^MU-STAY-UP
^MU-LATE-UP
^MU-LOGIN-OK
/dev/disk0s1 on / \(hfs, read-write\)
^[0-9]+[[:space:]]+-[[:space:]]+com\.apple\.getty
^[0-9]+[[:space:]]+-[[:space:]]+com\.apple\.syslogd
^[0-9]+[[:space:]]+-[[:space:]]+com\.apple\.notifyd
^MU-SHELL-LATE-56' ;;
    draw) DESC="d14drawtest draws into /dev/fb and exits 0"; SECS=240
         ARGS="--boot-args -s --stop-on ^DRAW-EXIT --serial-input $G/d14draw-serial.txt"
         MARKS='^DRAW-BEGIN
^D14-DRAW-MEM-OK
^D14-DRAW-FB-OK
^DRAW-EXIT=0' ;;
    *) return 1 ;;
    esac
}

if [ "$LIST" = 1 ]; then
    for n in $ALL; do gate_define $n; printf '%-6s %4ss  %s\n' "$n" "$SECS" "$DESC"; done
    exit 0
fi
RUN=${ONLY:-$ALL}
for n in $RUN; do gate_define $n || { echo "gates.sh: unknown gate '$n' (try --list)" >&2; exit 2; }; done

ESC=$(printf '\033')
clean() { LC_ALL=C tr -d '\r' < "$1" | LC_ALL=C sed "s/${ESC}\[[0-9;=?]*[a-zA-Z]//g"; }

RESULTS=""; FAILS=0
for n in $RUN; do
    gate_define $n
    out=$PREFIX-$n; status=PASS; notes=""
    t0=$(date +%s)
    if [ "$RECHECK" = 0 ]; then
        mkdir -p "$out"
        echo "== $n: $DESC (timeout ${SECS}s, out $out)"
        # shellcheck disable=SC2086
        ${GATES_BOOT_WRAP:-} tools/xnu-boot.sh --no-verdict-exit --secs "$SECS" $ARGS --out "$out" > "$out.run.log" 2>&1
        rc=$?
        [ $rc -eq 0 ] || notes="xnu-boot rc=$rc; "
    fi
    if [ ! -s "$out/serial.log" ]; then
        status=FAIL; notes="${notes}no serial.log; "
    else
        clean "$out/serial.log" > "$out/serial.clean"
        miss=""
        while IFS= read -r m; do
            grep -a -q -E -- "$m" "$out/serial.clean" || miss="$miss [$m]"
        done <<EOM
$MARKS
EOM
        [ -z "$miss" ] || { status=FAIL; notes="${notes}missing:$miss; "; }
        grep -a -q -i 'panic' "$out/serial.clean" && { status=FAIL; notes="${notes}panic; "; }
        grep -a -q 'crashed:' "$out/serial.clean" && { status=FAIL; notes="${notes}crashed:; "; }
        grep -a -q 'assertion failed' "$out/serial.clean" && notes="${notes}WARN assertion failed; "
        v=$(python3 -I tools/bootlog.py "$out" 2>/dev/null | tail -1)
        [ -z "$v" ] || notes="${notes}bootlog: $v"
    fi
    [ "$status" = PASS ] || FAILS=$((FAILS + 1))
    el=$(( $(date +%s) - t0 ))
    RESULTS="$RESULTS$(printf '%-6s %-5s %5ss  %s' "$n" "$status" "$el" "$notes")
"
done
echo
echo "GATE   RESULT  TIME  NOTES"
printf '%s' "$RESULTS"
echo "$FAILS gate(s) failed"
[ "$FAILS" -eq 0 ]
