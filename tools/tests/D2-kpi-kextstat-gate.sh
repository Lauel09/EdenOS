#!/bin/bash
# D2 stretch gate: every kext listed by the guest's kextstat-equivalent probe
# has a bundle id + version identical to its installed Info.plist declaration.
# The probe uses the public KextManagerCopyLoadedKextInfo() API, the same
# source kextstat uses; the standalone kextstat binary is not built in-tree.
# Takes one shared bootslot and runs the boot in the foreground.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
COORD=$RT/coord
OUT=${D2_OUT:-out/D2-kpi-kextstat}
BUILD=${D2_BUILD:-$ROOT/../build}
SYS=$BUILD/sysroot

fail() { echo "D2-kpi-kextstat: FAIL $*"; exit 1; }
cd "$ROOT" || exit 2

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || fail "disk low (${free} GB)"

sh tools/tests/D2-build-kpi-kextstat.sh >/dev/null 2>&1 || fail "probe build"

SLOT=
release() {
  if [ -n "$SLOT" ]; then
    rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
    rmdir "$COORD/$SLOT" 2>/dev/null || true
    SLOT=
  fi
}
trap release EXIT HUP INT TERM
while :; do
  for n in 1 2 3; do
    if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=bootslot.$n; break; fi
  done
  [ -n "$SLOT" ] && break
  sleep 20
done
printf 'D2 %s %s kpi-kextstat\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "D2-kpi-kextstat: took $SLOT"

tools/xnu-boot.sh --no-build --fast --serial-expect 'login: ' \
  --serial-input tools/tests/D2-kpi-kextstat-serial.txt \
  --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
rc=$?
release
[ "$rc" -eq 0 ] || fail "boot rc=$rc (see $OUT-run.log)"
grep -aq 'D2K-GATE-42' "$OUT/serial.log" || fail "no gate marker (see $OUT/serial.log)"

# Canonicalise a version the way IOKit does: drop trailing .0 components.
canon() {
  tr -d '\r' | awk -F. '{ n=NF; while (n>1 && $n=="0") n--; s=$1; for(i=2;i<=n;i++) s=s "." $i; print s }'
}

# Index installed kext bundle id -> CFBundleVersion (numeric canonical form).
idx=$(mktemp "${TMPDIR:-/tmp}/D2ksidx.XXXXXX") || fail "mktemp"
for p in $(find "$SYS/System/Library/Extensions" \
                  "$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Kernel/Extensions" \
                  -name Info.plist 2>/dev/null); do
  bid=$(plutil -extract CFBundleIdentifier raw -o - "$p" 2>/dev/null) || continue
  ver=$(plutil -extract CFBundleVersion raw -o - "$p" 2>/dev/null) || continue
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
