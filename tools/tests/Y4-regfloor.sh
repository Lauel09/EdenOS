#!/bin/sh
# Y4 regression floor (COMMON.md section 4):
#   drawshot.sh, wsdrawshot.sh, multi-user login boot.
# Takes/releases a shared bootslot around each boot (COMMON section 2).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 1

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
take_slot() {
    while :; do
        if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
        if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
        if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
        sleep 20
    done
    printf 'Y4 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'Y4-regfloor: took %s\n' "$SLOT"
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/Y4-drawshot > out/Y4-drawshot-run.log 2>&1; then
    echo 'Y4-regfloor: drawshot PASS (out/Y4-drawshot)'
else
    echo 'Y4-regfloor: drawshot FAIL (see out/Y4-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/Y4-wsdrawshot > out/Y4-wsdrawshot-run.log 2>&1; then
    echo 'Y4-regfloor: wsdrawshot PASS (out/Y4-wsdrawshot)'
else
    echo 'Y4-regfloor: wsdrawshot FAIL (see out/Y4-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
# --fast: this boot's phase table feeds B4-phase-gate, so it must measure the
# guest, not host scheduling.  Without it xnu-boot.sh runs QEMU under
# `taskpolicy -b` on an idle host (efficiency cores): same tree, idle M4 host,
# KERNEL-ROOT 116 s default vs 19 s --fast (s8 merge, out/M8-ab-{default,fast}).
if tools/xnu-boot.sh --no-build --fast \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/Y4-mulogin > out/Y4-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/Y4-mulogin/serial.log; then
    echo 'Y4-regfloor: mu-login PASS (out/Y4-mulogin)'
else
    echo 'Y4-regfloor: mu-login FAIL (see out/Y4-mulogin-run.log)' >&2; FAIL=1
fi
release

# C7 backlog item 3: the regression floor also enforces the boot-time phase
# gate.  Under ten-worker load QEMU is starved (Y8 measured 84-149 s boots), so
# select the measured load baseline; a quiet host keeps the strict 24s/29s one.
load1=$(sysctl -n vm.loadavg 2>/dev/null | awk '{print $2}')
case ${load1:-0} in ''|*[!0-9]*) load1=0 ;; esac
if [ "$load1" -ge 6 ]; then
    echo "Y4-regfloor: host load $load1: using measured load baseline"
    B4_PHASE_LOAD_BASELINE=1
    export B4_PHASE_LOAD_BASELINE
fi
# Only the multi-user table has both KERNEL-ROOT and LOGIN-PROMPT rows.
if tools/tests/B4-phase-gate.sh out/Y4-mulogin; then
    echo 'Y4-regfloor: phase gate PASS'
else
    echo 'Y4-regfloor: phase gate FAIL (see B4-phase output above)' >&2
    FAIL=1
fi
trap - EXIT HUP INT TERM

for d in out/Y4-drawshot out/Y4-wsdrawshot out/Y4-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'Y4-regfloor: FAILED' >&2; exit 1; }
echo 'Y4-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
