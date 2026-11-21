#!/bin/sh
# Y8: boot-flake triage.  Run N multi-user boots under a shared bootslot and
# classify each one: firmware/socket timing, TCG slowness / ACPICPU stall, or
# a real login.  --stale seeds a stale serial.sock + serial.log (a prior run's
# leftovers) to reproduce the xnu-boot.sh chardev race deterministically.
#
# Usage: tools/tests/Y8-flake.sh [--stale] [--runs N] [--out PREFIX] [--fast]
# Exit 0 only when every run reached 'login:'.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
COORD=$RT/coord
cd "$ROOT" || exit 2

STALE=0; SLOW=0; RUNS=5; PREFIX=out/Y8-flake
while [ $# -gt 0 ]; do
    case $1 in
        --stale) STALE=1 ;;
        --slow) SLOW=1 ;;   # don't set XNU_BOOT_FAST: exercise xnu-boot's default path
        --runs) RUNS=${2:-5}; shift ;;
        --out) PREFIX=${2:-out/Y8-flake}; shift ;;
        --fast) ;;
        -h|--help) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "Y8-flake: unknown option $1" >&2; exit 2 ;;
    esac
    shift
done

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "Y8-flake: disk low ($free GB)" >&2; exit 2; }
if [ "$SLOW" = 1 ]; then
    unset XNU_BOOT_FAST   # default: xnu-boot.sh wraps QEMU in taskpolicy -b
    FASTARG=""
else
    export XNU_BOOT_FAST=1
    FASTARG="--fast"
fi

SLOT=""
cleanup() {
    for d in "$PREFIX"-*; do
        [ -d "$d" ] || continue
        rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
    done
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null \
   || mkdir "$COORD/bootslot.2" 2>/dev/null \
   || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do
    [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }
done
echo "Y8 $(date +%s)" > "$COORD/$SLOT/owner"
echo "Y8-flake: took $SLOT (stale=$STALE runs=$RUNS)"

# classify OUT -> print one reason, return 0 for a real login, 1 otherwise.
classify() {
    o=$1
    if [ ! -s "$o/serial.log" ]; then
        if grep -a -q -i 'already in use\|bind: \|cannot bind\|Failed to create' "$o.run.log" 2>/dev/null; then
            echo "QEMU chardev socket bind failed -> no firmware output"
        else
            echo "no firmware output (QEMU start / TCG timing under load)"
        fi
        return 1
    fi
    if grep -a -q 'ACPICPU::start' "$o/serial.log" \
       && ! grep -a -q -E 'BSD root:|login:' "$o/serial.log"; then
        echo "stalled at ACPICPU::start (TCG slowness or real guest hang; needs kstacks.py)"
        return 1
    fi
    if grep -a -q 'login:' "$o/serial.log" \
       && grep -a -q '^MU-SHELL-LATE-56' "$o/serial.log"; then
        echo "login: + late shell reached"
        return 0
    fi
    echo "other: last serial line = $(tail -1 "$o/serial.log" | LC_ALL=C tr -cd '\11\12\15\40-\176' | cut -c1-80)"
    return 1
}

pass=0; fail=0
i=1
while [ "$i" -le "$RUNS" ]; do
    out=$PREFIX-$i
    mkdir -p "$out"
    if [ "$STALE" = 1 ]; then
        # Leftovers from a previous boot into the same --out dir.  A regular
        # file at serial.sock makes QEMU's server=on bind fail; stale serial.log
        # makes the input reader match an old '# ' prompt before QEMU truncates.
        printf 'stale\n' > "$out/serial.sock"
        printf '# stale prompt from a prior run\n' > "$out/serial.log"
    fi
    tools/xnu-boot.sh $FASTARG --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --stop-on '^MU-SHELL-LATE-56' --secs 600 \
        --out "$out" > "$out.run.log" 2>&1 || true
    if why=$(classify "$out"); then
        status=PASS; pass=$((pass + 1))
    else
        status=FAIL; fail=$((fail + 1))
    fi
    printf '%-6s %s\n' "$status" "$why"
    i=$((i + 1))
done
echo "Y8-flake: $pass/$RUNS reached login:, $fail failed"
[ "$fail" -eq 0 ]
