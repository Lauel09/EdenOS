#!/bin/sh
# One-command regression suite for the ravynOS boot gates.
#
# Usage: tools/tests/gates.sh [--list] [--only NAME[,NAME...]] [--out PREFIX]
#                             [--recheck] [--keep-going]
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
PREFIX=out/gates; ONLY=""; RECHECK=0; LIST=0
while [ $# -gt 0 ]; do
    case $1 in
        --list) LIST=1 ;;
        --only) ONLY="$ONLY ${2:-}"; shift ;;
        --out) PREFIX=${2:-}; shift ;;
        --recheck) RECHECK=1 ;;
        -h|--help) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "gates.sh: unknown option $1" >&2; exit 2 ;;
    esac
    shift
done
ONLY=$(echo "$ONLY" | tr ',' ' ')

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
