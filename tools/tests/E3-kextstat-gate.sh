#!/bin/bash
# E3 step 4 gate: the real Apple kextstat tool (Kernel/kext_tools/kextstat_main.c)
# prints every loaded kext in Apple's column format in the guest.
#
# Checks: host kextstat header (Apple SDK/source format, host probe on the
# Apple Silicon Mac), exact guest header, per-row Apple field widths and
# UUID/version columns, and the set of loaded bundle IDs+versions against the
# D2 KextManagerCopyLoadedKextInfo probe in the same boot.  __kernel__ is
# skipped by Apple's kextstat (kextstat_main.c loadTag 0), so the D2 probe's
# __kernel__ row is excluded from the name-set comparison with that cause.
#
# Takes one bootslot, runs the boot in the foreground, always releases it.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
COORD=${E3_COORD:-}
if [ -z "$COORD" ]; then
  for c in "$ROOT/../coord" "$RT/coord" "$ROOT/../../coord"; do
    [ -d "$c" ] && { COORD=$c; break; }
  done
  COORD=${COORD:-$ROOT/../coord}
fi
OUT=${E3_OUT:-out/E3-kextstat}
EXPECT=$ROOT/tools/tests/E3-kextstat.host.txt
SLOT_WAIT=${E3_SLOT_WAIT:-1800}
BOOT_TIMEOUT=${E3_BOOT_TIMEOUT:-900}
MARKER="E3KS-GATE-$((7*8))"

fail() { echo "E3-kextstat: FAIL $*"; exit 1; }
run_capped() {
  cap=$1; shift
  if command -v timeout >/dev/null 2>&1; then
    timeout -k 10 "$cap" "$@"
    return $?
  fi
  python3 - "$cap" "$@" <<'PY'
import subprocess, sys
cap = int(sys.argv[1])
try:
    sys.exit(subprocess.run(sys.argv[2:], timeout=cap).returncode)
except subprocess.TimeoutExpired:
    sys.stderr.write("host command exceeded %ss\n" % cap)
    sys.exit(124)
PY
}
case $SLOT_WAIT in ''|*[!0-9]*) fail "bad E3_SLOT_WAIT=$SLOT_WAIT";; esac
cd "$ROOT" || exit 2
[ -f "$EXPECT" ] || fail "no expected file $EXPECT"
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || fail "disk low (${free} GB)"

# --- Lane A8 arm64 path (default): build both probes for aarch64 into ---
# sysroot-arm64, boot via A64-gate-boot (mode e3kextstat drives the real
# kextstat, cats its output, runs the D2 probe), then the same per-check
# analysis as the x86_64 path below (shared tools/tests/E3-kextstat-check.py).
# GATE_ARCH=x86_64 selects the original path unchanged.
if [ "${GATE_ARCH:-arm64}" = arm64 ]; then
  mkdir -p "$OUT"
  _bl="$COORD/buildlock"; _bl_deadline=$(( $(date +%s) + 600 ))
  until mkdir "$_bl" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_bl_deadline" ] || fail "buildlock busy >600s (owner: $(cat "$_bl/owner" 2>/dev/null))"
    sleep 5
  done
  printf 'A8 %s E3-kextstat arm64 probe builds\n' "$$" > "$_bl/owner"
  GATE_ARCH=arm64 run_capped 300 sh tools/tests/D2-build-kpi-kextstat.sh > "$OUT/build-d2.log" 2>&1
  _rc1=$?
  GATE_ARCH=arm64 run_capped 300 sh tools/tests/E3-build-kextstat.sh > "$OUT/build-e3.log" 2>&1
  _rc2=$?
  rm -rf "$_bl"
  [ "$_rc1" -eq 0 ] || fail "D2 probe build arm64 (see $OUT/build-d2.log)"
  [ "$_rc2" -eq 0 ] || fail "kextstat build arm64 (see $OUT/build-e3.log)"
  GATE_OUT="$OUT" GATE_MODE=e3kextstat GATE_DRIVER_TIMEOUT_S=${E3_DRIVER_TIMEOUT:-600} \
    sh "$ROOT/tools/tests/A64-gate-boot.sh" > "$OUT-run.log" 2>&1
  _rc=$?
  [ -f "$OUT/serial.log" ] || fail "no serial log (see $OUT-run.log)"
  grep -aq 'E3KS-RC-0' "$OUT/serial.log" || fail "kextstat did not exit 0 (see $OUT/driver.log)"
  grep -aq "$MARKER" "$OUT/serial.log" || fail "no gate marker (see $OUT/driver.log)"
  [ "$_rc" -eq 0 ] || fail "driver session rc=$_rc (see $OUT/driver.log)"
  tmp=$(mktemp -d "${TMPDIR:-/tmp}/E3ksgate.XXXXXX") || fail "mktemp"
  tr -d '\r' < "$OUT/serial.log" > "$tmp/serial"
  grep -a -m1 '^Index Refs ' "$tmp/serial" > "$tmp/header"
  awk '/^Index Refs /{on=1; next} /^D2K /{on=0} on && /^[ ]*[0-9?]/{print}' "$tmp/serial" > "$tmp/rows"
  grep -a '^D2K ' "$tmp/serial" > "$tmp/d2k"
  python3 "$ROOT/tools/tests/E3-kextstat-check.py" "$EXPECT" "$tmp/header" "$tmp/rows" "$tmp/d2k"
  _rc=$?
  rm -rf "$tmp" "$OUT/gate.img" "$OUT/gate.esp.img" "$OUT/gate.hfs.img"
  [ "$_rc" -eq 0 ] || { echo "E3-kextstat: FAIL per-check (out=$OUT)" >&2; exit "$_rc"; }
  echo "E3-kextstat: PASS (arm64, out=$OUT)"
  exit 0
fi

run_capped 300 sh tools/tests/D2-build-kpi-kextstat.sh >/dev/null 2>&1 || \
  fail "D2 probe build (rc=$?)"
run_capped 300 sh tools/tests/E3-build-kextstat.sh >/dev/null 2>&1 || \
  fail "kextstat build (rc=$?)"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
  run_capped 120 cp -f "$RT/ravynos/tools/bootloader/BOOTX64.EFI" \
        "$ROOT/tools/bootloader/BOOTX64.EFI" || fail "no loader (rc=$?)"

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
  if [ "$waited" -ge "$SLOT_WAIT" ]; then
    holders=""
    for n in 1 2 3; do
      [ -f "$COORD/bootslot.$n/owner" ] && \
        holders="$holders bootslot.$n=$(tr -d '\n' < "$COORD/bootslot.$n/owner")"
    done
    fail "no bootslot within ${SLOT_WAIT}s (owners:${holders:- none})"
  fi
  sleep 20; waited=$((waited + 20))
done
printf 'E3 %s %s kextstat\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "E3-kextstat: took $SLOT after ${waited}s"

run_boot() {
  if command -v timeout >/dev/null 2>&1; then
    timeout -k 10 "$BOOT_TIMEOUT" tools/xnu-boot.sh "$@"
    return $?
  fi
  python3 - "$BOOT_TIMEOUT" tools/xnu-boot.sh "$@" <<'PY'
import subprocess, sys
try:
    sys.exit(subprocess.run(sys.argv[2:], timeout=int(sys.argv[1])).returncode)
except subprocess.TimeoutExpired:
    sys.stderr.write("xnu-boot.sh exceeded %ss\n" % sys.argv[1]); sys.exit(124)
PY
}
run_boot --no-build --fast --serial-expect 'login: ' \
  --serial-input tools/tests/E3-kextstat-serial.txt \
  --stop-on "$MARKER" --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
[ "$rc" -ne 124 ] && [ "$rc" -ne 137 ] || fail "boot exceeded ${BOOT_TIMEOUT}s (see $OUT-run.log)"
[ "$rc" -eq 0 ] || fail "boot rc=$rc (see $OUT-run.log)"
grep -aq 'E3KS-RC-0' "$OUT/serial.log" || fail "kextstat did not exit 0 (see $OUT/serial.log)"
grep -aq "$MARKER" "$OUT/serial.log" || fail "no gate marker (see $OUT/serial.log)"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/E3ksgate.XXXXXX") || fail "mktemp"
trap 'release; rm -rf "$tmp"' EXIT HUP INT TERM
tr -d '\r' < "$OUT/serial.log" > "$tmp/serial"
grep -a -m1 '^Index Refs ' "$tmp/serial" > "$tmp/header"
awk '/^Index Refs /{on=1; next} /^D2K /{on=0} on && /^[ ]*[0-9?]/{print}' "$tmp/serial" > "$tmp/rows"
grep -a '^D2K ' "$tmp/serial" > "$tmp/d2k"

python3 "$ROOT/tools/tests/E3-kextstat-check.py" "$EXPECT" "$tmp/header" "$tmp/rows" "$tmp/d2k"
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
[ "$rc" -eq 0 ] || { echo "E3-kextstat: FAIL per-check (out=$OUT)" >&2; exit "$rc"; }
echo "E3-kextstat: PASS (out=$OUT)"
