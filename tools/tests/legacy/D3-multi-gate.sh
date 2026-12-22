#!/bin/sh
# D3 stretch: --laptop boots and runs the 4-CPU probe with QEMU's
# multi-threaded TCG accelerator.  Reports time-to-shell against the
# single-threaded run in D3-smp-su1/ (same serial script and stop marker).
# Usage: sh tools/tests/D3-multi-gate.sh [out/D3-smp-su-multi]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/D3-smp-su-multi}
SERIAL=/tmp/d3-multi-serial.txt
cd "$ROOT" || exit 2
fail() { echo "D3-multi FAIL: $*"; exit 1; }

cat > "$SERIAL" <<'EOF'
echo D3-SMP-BEGIN
sysctl hw.ncpu hw.activecpu
/usr/local/bin/d3smpprobe; echo D3-SMP-EXIT=$?
echo "D3-SMP-STOP-$((6*7))"
EOF

mkdir -p "$OUT"
SLOT=
release() {
    [ -n "$SLOT" ] && { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null; SLOT=; }
    return 0
}
trap release EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        d="$COORD/bootslot.$n"
        if [ -d "$d" ] && [ ! -e "$d/owner" ] &&
           printf 'D3 %s %s multi\n' "$$" "$(date +%s)" > "$d/owner" 2>/dev/null; then
            SLOT="bootslot.$n"; break
        fi
        mkdir "$d" 2>/dev/null && { SLOT="bootslot.$n"; break; }
    done
    [ -n "$SLOT" ] || sleep 20
done

start=$(date +%s)
A4_QEMU_EXTRA='-accel tcg,thread=multi' tools/xnu-boot.sh --laptop --no-build \
    --fast --secs 180 --boot-args -s --serial-input "$SERIAL" \
    --stop-on 'D3-SMP-STOP-42' --out "$OUT" > "$OUT/host.log" 2>&1 || true
secs=$(( $(date +%s) - start ))
S="$OUT/serial.log"
[ -s "$S" ] || fail "no serial log (see $OUT/host.log)"
grep -a '^D3-SMP-STOP-42' "$S" > /dev/null || fail "probe never completed (see $S)"
for want in 'D3-NCPU=4' 'D3-ACTIVECPU=4' 'D3-CPUS=0,1,2,3' 'D3-CPUS-USED=4' 'D3-THREADS=4'; do
    grep -aF "$want" "$S" > /dev/null || fail "missing '$want' in $S"
done
echo "D3-multi PASS: --laptop -smp 4 -accel tcg,thread=multi reached the 4-CPU probe in ${secs}s (single-threaded run: out/D3-smp-su1, 29s)"
