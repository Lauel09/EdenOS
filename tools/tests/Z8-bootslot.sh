#!/bin/sh
# Z8: time-bounded shared QEMU bootslot acquisition.
#
# Every gate script used to spin `until mkdir "$COORD/bootslot.N"; do sleep 20;
# done` forever.  When COORD is wrong (a typo, or coord/s5/ instead of the
# workspace coord/) mkdir never succeeds, so the gate hung until the sprint
# watchdog killed it -- with no diagnostic beyond the echo of the loop.  This
# helper fails fast on a bad path and times out with a specific reason on a
# genuinely busy host.
#
# Usage: SLOT=$(Z8_BOOTSLOT_TIMEOUT=900 sh tools/tests/Z8-bootslot.sh COORD OWNER)
#        || exit $?
#   COORD  must be the workspace coord/ (the one holding throttle.py).
#   OWNER  text written to $COORD/$SLOT/owner (e.g. "Z8 1795265704").
#   Env Z8_BOOTSLOT_TIMEOUT  seconds to wait for a free slot (default 1800).
#   Env Z8_BOOTSLOT_SLEEP    poll interval (default 20).
# On success prints exactly one line: the slot name (bootslot.1..3).
# On failure prints "Z8-bootslot: <specific reason>" to stderr, exits 2 for a
# bad path or 3 for a timeout (never hangs, never guesses a cause).
set -u

COORD=${1:-}
OWNER=${2:-}
TIMEOUT=${Z8_BOOTSLOT_TIMEOUT:-1800}
SLEEP_INT=${Z8_BOOTSLOT_SLEEP:-20}

die() { printf 'Z8-bootslot: %s\n' "$*" >&2; exit "${2:-2}"; }

[ -n "$COORD" ] || die "no coord/ path given (usage: Z8-bootslot.sh COORD OWNER)"
[ -d "$COORD" ] || die "coord/ does not exist: $COORD (want the workspace coord/, not coord/s5/)"
[ -w "$COORD" ] || die "coord/ is not writable: $COORD"
# The shared coord/ is the one with the throttle coordinator.  coord/s5/ and
# other subdirectories exist and are writable, so a bare -d/-w check is not
# enough: mkdir would succeed there and the "lock" would serialise nothing.
[ -f "$COORD/throttle.py" ] || die "not the shared coord/: $COORD has no throttle.py (did you pass coord/s5/ or a worktree coord/?)"
case $TIMEOUT in ''|*[!0-9]*) die "bad Z8_BOOTSLOT_TIMEOUT '$TIMEOUT' (want integer seconds)";; esac
case $SLEEP_INT in ''|*[!0-9]*) die "bad Z8_BOOTSLOT_SLEEP '$SLEEP_INT' (want integer seconds)";; esac
[ "$SLEEP_INT" -ge 1 ] || die "Z8_BOOTSLOT_SLEEP must be >= 1"

start=$(date +%s)
while :; do
    for n in 1 2 3; do
        d="$COORD/bootslot.$n"
        if mkdir "$d" 2>/dev/null; then
            if [ -n "$OWNER" ]; then
                printf '%s\n' "$OWNER" > "$d/owner" 2>/dev/null || {
                    rmdir "$d" 2>/dev/null || true
                    die "cannot write owner file in $d (permission denied?)"
                }
            fi
            printf 'bootslot.%s\n' "$n"
            exit 0
        fi
        # If the directory exists but has no owner, a previous holder died
        # without cleanup, or another worker is between mkdir and echo.  Reclaim
        # only after it has been ownerless for a full timeout window is unsafe;
        # instead let the busy-host timeout report it with the owner list.
    done
    now=$(date +%s)
    elapsed=$((now - start))
    if [ "$elapsed" -ge "$TIMEOUT" ]; then
        held=""
        for n in 1 2 3; do
            [ -d "$COORD/bootslot.$n" ] || continue
            o=$(cat "$COORD/bootslot.$n/owner" 2>/dev/null || echo '?')
            held="$held slot$n=$o"
        done
        die "timed out after ${elapsed}s waiting for a bootslot in $COORD (${held:-no slots present}; 3 QEMU boot slots are shared by 10 workers -- retry later)" 3
    fi
    sleep "$SLEEP_INT"
done
