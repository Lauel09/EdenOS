#!/bin/sh
# A6 helper: take a shared QEMU bootslot, boot the combined A6 probes,
# always release.  Usage: A6-boot.sh <out-dir> [extra xnu-boot.sh args...]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/A6-final}; shift || true
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord

slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
        elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
        elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
        [ -n "$slot" ]; } do sleep 20; done
printf 'A6 %s %s\n' "$(date +%s)" "$$" > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM
echo "A6 boot: slot $slot, out $OUT"

RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
df -g "$RT" | awk 'NR==2{print "free="$4" GB"}'
free=$(df -g "$RT" | awk 'NR==2{print $4}')
if [ "${free:-99}" -lt 10 ]; then
    echo "A6 boot: disk under 10 GB, waiting 300s"; sleep 300
fi
mkdir -p "$OUT"
boot() {
    sh tools/xnu-boot.sh --boot-args -s \
        --serial-input tools/tests/A6-probe-serial.txt \
        --stop-on 'A6-PROBE-DONE=42' \
        --secs 600 --out "$OUT" "$@" > "$OUT/boot.log" 2>&1
}
boot "$@"
rc=$?
if [ "$rc" -ne 0 ] && ! grep -a -q 'BSD root:' "$OUT/serial.log" 2>/dev/null; then
    echo "A6 boot: flake (no BSD root:), retrying once"
    rm -f "$OUT/serial.log" "$OUT/boot.log"
    boot "$@"
    rc=$?
fi
echo "A6 boot: rc=$rc"
exit "$rc"
