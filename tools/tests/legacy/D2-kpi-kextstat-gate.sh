#!/bin/bash
# D2 stretch gate: every kext listed by the guest's kextstat-equivalent probe
# has a bundle id + version identical to its installed Info.plist declaration.
# The probe uses the public KextManagerCopyLoadedKextInfo() API, the same
# source kextstat uses; the standalone kextstat binary is not built in-tree.
# Takes one shared bootslot and runs the boot in the foreground.
#
# s11 hang triage: this gate hung for 2 h at the merge.  The unbounded wait
# was the bootslot acquisition loop: a stale owner (or all three slots held)
# blocked forever with no diagnostic.  The boot itself is now bounded twice:
# xnu-boot's --secs and an outer wall-clock timeout.  Both timeouts print the
# observed state (slot owners / run log) and FAIL with a specific reason.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
COORD=${D2_COORD:-}
if [ -z "$COORD" ]; then
  for c in "$ROOT/../coord" "$RT/coord" "$ROOT/../../coord"; do
    [ -d "$c" ] && { COORD=$c; break; }
  done
  COORD=${COORD:-$ROOT/../coord}
fi
OUT=${D2_OUT:-out/D2-kpi-kextstat}
BUILD=${D2_BUILD:-$ROOT/../build}
SYS=$BUILD/sysroot
SLOT_WAIT=${D2_SLOT_WAIT:-1800}       # seconds to wait for a bootslot
BOOT_TIMEOUT=${D2_BOOT_TIMEOUT:-900}  # hard wall clock cap on xnu-boot.sh

fail() { echo "D2-kpi-kextstat: FAIL $*"; exit 1; }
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
case $SLOT_WAIT in ''|*[!0-9]*) fail "bad D2_SLOT_WAIT=$SLOT_WAIT";; esac
cd "$ROOT" || exit 2

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || fail "disk low (${free} GB)"

run_capped 300 sh tools/tests/D2-build-kpi-kextstat.sh >/dev/null 2>&1 || \
  fail "probe build (rc=$?)"

# BOOTX64.EFI is an untracked build artifact: a fresh worktree has none.
# --no-build reuses it, so stage the loader from the main checkout first.
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
  run_capped 120 cp -f "$RT/ravynos/tools/bootloader/BOOTX64.EFI" \
        "$ROOT/tools/bootloader/BOOTX64.EFI" || \
  fail "no loader at $ROOT/tools/bootloader/BOOTX64.EFI (rc=$?)"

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
      if [ -f "$COORD/bootslot.$n/owner" ]; then
        holders="$holders bootslot.$n=$(tr -d '\n' < "$COORD/bootslot.$n/owner")"
      fi
    done
    fail "no bootslot within ${SLOT_WAIT}s (owners:${holders:- none}; dirs still present)"
  fi
  sleep 20
  waited=$((waited + 20))
done
printf 'D2 %s %s kpi-kextstat\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D2-kpi-kextstat: took $SLOT after ${waited}s"

# Outer wall-clock cap: xnu-boot.sh --secs bounds QEMU, this bounds the whole
# script (image staging, loader build, serial driver) as well.
run_boot() {
  if command -v timeout >/dev/null 2>&1; then
    timeout -k 10 "$BOOT_TIMEOUT" tools/xnu-boot.sh "$@"
    return $?
  fi
  python3 - "$BOOT_TIMEOUT" tools/xnu-boot.sh "$@" <<'PY'
import subprocess, sys
cap = int(sys.argv[1])
try:
    sys.exit(subprocess.run(sys.argv[2:], timeout=cap).returncode)
except subprocess.TimeoutExpired:
    sys.stderr.write("xnu-boot.sh exceeded %ds\n" % cap)
    sys.exit(124)
PY
}

# The marker is printed by the guest as D2K-GATE-42; the echoed command line
# contains the arithmetic expression, not "42", so --stop-on cannot match it.
run_boot --no-build --fast --serial-expect 'login: ' \
  --serial-input tools/tests/D2-kpi-kextstat-serial.txt \
  --stop-on "D2K-GATE-$((6*7))" \
  --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
[ "$rc" -ne 124 ] && [ "$rc" -ne 137 ] || \
  fail "boot exceeded ${BOOT_TIMEOUT}s wall clock (see $OUT-run.log)"
[ "$rc" -eq 0 ] || fail "boot rc=$rc (see $OUT-run.log)"
grep -aq 'D2K-GATE-42' "$OUT/serial.log" || fail "no gate marker (see $OUT/serial.log)"

# Canonicalise a version the way IOKit does: drop trailing .0 components.
canon() {
  tr -d '\r' | awk -F. '{ n=NF; while (n>1 && $n=="0") n--; s=$1; for(i=2;i<=n;i++) s=s "." $i; print s }'
}

# Index installed kext bundle id -> CFBundleVersion (numeric canonical form).
idx=$(mktemp "${TMPDIR:-/tmp}/D2ksidx.XXXXXX") || fail "mktemp"
plist_paths=$(run_capped 60 find "$SYS/System/Library/Extensions" \
                  "$BUILD$ROOT/Kernel/Extensions" \
                  -name Info.plist 2>/dev/null) || fail "plist index timed out"
for p in $plist_paths; do
  bid=$(run_capped 30 plutil -extract CFBundleIdentifier raw -o - "$p" 2>/dev/null) || continue
  ver=$(run_capped 30 plutil -extract CFBundleVersion raw -o - "$p" 2>/dev/null) || continue
  case "$bid" in ''|'$('*) continue;; esac
  printf '%s\t%s\n' "$bid" "$(printf '%s' "$ver" | canon)" >> "$idx"
done
# __kernel__ is a pseudo-kext with no Info.plist: its version is MasterVersion.
kver=$(head -1 "$ROOT/Kernel/xnu/config/MasterVersion" | tr -d '[:space:]')
printf '__kernel__\t%s\n' "$(printf '%s' "$kver" | canon)" >> "$idx"
sort -u "$idx" -o "$idx"

tr -d '\r' < "$OUT/serial.log" | grep -a '^D2K ' | awk '{print $2"\t"$3}' | sort -u > "${idx}.guest"
n=$(wc -l < "${idx}.guest" | tr -d ' ')
[ "$n" -gt 0 ] || fail "probe listed no loaded kexts"

bad=0
while IFS=$'\t' read -r bid ver; do
  [ -n "$bid" ] || continue
  want=$(awk -F'\t' -v b="$bid" '$1==b {print $2; exit}' "$idx")
  got=$(printf '%s' "$ver" | canon)
  if [ -z "$want" ]; then
    echo "D2-kpi-kextstat: NO-PLIST $bid $got"
  elif [ "$want" != "$got" ]; then
    echo "D2-kpi-kextstat: VERSION $bid guest=$got plist=$want"
    bad=$((bad + 1))
  else
    echo "D2-kpi-kextstat: OK $bid $got"
  fi
done < "${idx}.guest"
echo "D2-kpi-kextstat: listed=$n version_mismatch=$bad plists_indexed=$(wc -l < "$idx" | tr -d ' ')"

rm -f "$idx" "${idx}.guest"
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
[ "$bad" -eq 0 ] || fail "$bad kext version mismatches"
echo "D2-kpi-kextstat: PASS (out=$OUT)"
