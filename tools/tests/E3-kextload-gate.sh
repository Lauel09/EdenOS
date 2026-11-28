#!/bin/bash
# E3 stretch gate: run the guest kextload probe once and record its observed
# result.  This gate PASSes only when the probe ran to completion and the
# observed numbers match tools/tests/E3-kextload.guest.txt; it does NOT claim
# that runtime kext loading works.  No cause is guessed for a failed load.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
COORD=$RT/coord
OUT=${E3_OUT:-out/E3-kextload-gate}
OBS=$ROOT/tools/tests/E3-kextload.guest.txt
MARKER="E3KL-GATE-$((6*9))"
fail() { echo "E3-kextload: FAIL $*"; exit 1; }
cd "$ROOT" || exit 2
[ -f "$OBS" ] || fail "no observation file $OBS"
sh tools/tests/D2-build-kpi-kextstat.sh >/dev/null 2>&1 || fail "D2 probe build"
sh tools/tests/E3-build-kextload.sh >/dev/null 2>&1 || fail "kextload probe build"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
  cp -f "$RT/ravynos/tools/bootloader/BOOTX64.EFI" \
        "$ROOT/tools/bootloader/BOOTX64.EFI" || fail "no loader"

SLOT=
release() {
  if [ -n "$SLOT" ]; then
    rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
    rmdir "$COORD/$SLOT" 2>/dev/null || true
    SLOT=
  fi
}
trap release EXIT HUP INT TERM
waited=0
while :; do
  for n in 1 2 3; do
    if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break; fi
  done
  [ -n "$SLOT" ] && break
  if [ "$waited" -ge 1800 ]; then fail "no bootslot in 1800s"; fi
  sleep 20; waited=$((waited + 20))
done
printf 'E3 %s %s kextload\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "E3-kextload: took $SLOT"
timeout -k 10 900 tools/xnu-boot.sh --no-build --fast \
  --serial-expect 'login: ' --serial-input tools/tests/E3-kextload-serial.txt \
  --stop-on "$MARKER" --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1 || rc=$?
release
[ "${rc:-0}" -eq 0 ] || fail "boot rc=${rc:-0} (see $OUT-run.log)"
grep -aq "$MARKER" "$OUT/serial.log" || fail "no marker (see $OUT/serial.log)"

gotrc=$(tr -d '\r' < "$OUT/serial.log" | sed -n 's/^E3KL rc=//p' | head -1)
gotloaded=$(tr -d '\r' < "$OUT/serial.log" | sed -n 's/^E3KL-LOADED //p' | head -1)
wantrc=$(sed -n 's/^E3-kextload: rc=\([0-9-]*\).*/\1/p' "$OBS" | head -1)
wantloaded=$(sed -n 's/^E3-kextload: loaded=\([0-9-]*\).*/\1/p' "$OBS" | head -1)
[ -n "$gotrc" ] && [ -n "$gotloaded" ] || fail "probe printed no result (see $OUT/serial.log)"
if [ "$gotrc" = "$wantrc" ] && [ "$gotloaded" = "$wantloaded" ]; then
  echo "E3-kextload: RESULT rc=$gotrc loaded=$gotloaded (observed, not a load success)"
  echo "E3-kextload: PASS (probe completed; result recorded for E4, out=$OUT)"
else
  fail "observation changed: rc=$gotrc (expected $wantrc), loaded=$gotloaded (expected $wantloaded), out=$OUT"
fi
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
