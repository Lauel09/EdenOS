#!/bin/sh
# E1 stretch gate: QEMU -smp 4 with multi-threaded TCG must still boot
# multi-user to login: with all four APs online, and the observed FW->login
# time is recorded beside the single-threaded -smp 1 floor from
# E1-smp-login.sh.  Times depend on host load, so the comparison is recorded,
# not gated on a speed threshold.
# Usage: sh tools/tests/E1-multi-gate.sh [out/E1-multi]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/E1-multi}
HOST=$OUT.host
cd "$ROOT" || exit 2
fail() { echo "E1-multi FAIL: $*"; exit 1; }
mkdir -p "$HOST" "$OUT"

SLOT=
release() {
    [ -n "$SLOT" ] && { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null; SLOT=; }
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" "$OUT"/*.qcow2 2>/dev/null
    return 0
}
trap release EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'E1 %s %s multi-tcg\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"

A4_QEMU_EXTRA='-accel tcg,thread=multi' tools/xnu-boot.sh --laptop --no-build \
    --fast --secs 300 --serial-expect 'login: ' \
    --serial-input "$ROOT/tools/tests/E1-smp-login-serial.txt" \
    --stop-on "E1-SMP-LOGIN-STOP-$((6*7))" --out "$OUT" > "$HOST/run.log" 2>&1 || true
S="$OUT/serial.log"
[ -s "$S" ] || fail "no serial log (see $HOST/run.log)"
grep -a '^login: ' "$S" > /dev/null || fail "never reached login: (see $S)"
grep -a '^E1-SMP-LOGIN-STOP-42' "$S" > /dev/null || fail "probe never completed (see $S)"
grep -a 'killed by signal' "$S" > /dev/null &&
    fail "a process crashed during multi-threaded TCG boot (see $S)"
ck() { grep -aF "$1" "$S" > /dev/null || fail "missing '$1' in $S"; }
ck 'D3-NCPU=4'
ck 'D3-ACTIVECPU=4'
ck 'D3-THREADS=4'
ids=$(grep -a '^D3-CPUS=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
nids=$(printf '%s\n' "$ids" | tr ',' '\n' | grep -c '^[0-9][0-9]*$')
[ "$nids" -ge 4 ] || fail "CPU id list '$ids' has only $nids ids"

login_s=$(awk '$1=="LOGIN-PROMPT" {print $4}' "$OUT/phase.table" 2>/dev/null | tail -1)
[ -n "$login_s" ] || fail "no LOGIN-PROMPT timing in $OUT/phase.table"
echo "E1-multi PASS: -smp 4 -accel tcg,thread=multi reached login: in ${login_s}s with CPUs=$ids; -smp 1 single-threaded floor timing: see E1-smp-login floor phase.table"
