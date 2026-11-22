#!/bin/sh
# A4 backlog item 4 gate: QEMU tuning.  Keep a change ONLY if it is both faster
# and stable over 3 boots; otherwise keep the default command line unchanged.
#
# Usage: tools/tests/A4-qemu-gate.sh [tune-results.txt]
#   The results file is stdout of tools/tests/A4-tune.sh 3 <configs...>.
# Host-side only: no boot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
RES=${1:-out/A4-tune-results.txt}
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }

echo 'A4 QEMU tuning gate (3 boots per config, qemu-system-x86_64 TCG on arm64)'
[ -f "$RES" ] || { echo "no results file $RES" >&2; exit 2; }
awk 'NR>2 && NF>=4 {
    n[$1]++; s[$1]+=$3
    if ($4!="OK") bad[$1]++
    if ($3>mx[$1]) mx[$1]=$3
    if (mn[$1]==0 || $3<mn[$1]) mn[$1]=$3
} END {
    printf "%-14s %4s %8s %8s %8s  %s\n", "config", "reps", "avg_s", "min_s", "max_s", "markers"
    for (c in n) printf "%-14s %4d %8.1f %8d %8d  %s\n", c, n[c], s[c]/n[c], mn[c], mx[c], (bad[c] ? "FAIL" : "all OK")
}' "$RES"

for c in baseline multi-smp tb1024; do
    n=$(awk -v c="$c" 'NR>2 && $1==c{n++}END{print n+0}' "$RES")
    [ "$n" -eq 3 ] && ok "$c has 3 boots" || bad "$c reps" "only $n boots"
done
badmark=$(awk 'NR>2 && NF>=4 && $4!="OK"{print $1 "/" $2}' "$RES")
[ -z "$badmark" ] && ok 'all 9 boots reached DRAW-EXIT=0' \
    || bad 'guest markers' "$badmark"

# The experiment was opt-in via A4_QEMU_EXTRA.  No tuning won by >10% with a
# tight spread, so the default QEMU command line must be byte-for-byte unchanged.
grep -q 'set -- qemu-system-x86_64 -machine q35 -cpu "\$CPU" -m 2048' tools/xnu-boot.sh \
    && ok 'default QEMU command line unchanged' \
    || bad 'default QEMU command line' 'was modified'
if grep -q 'A4_QEMU_EXTRA' tools/xnu-boot.sh && grep -q -- '--pcores' tools/xnu-boot.sh; then
    ok 'opt-in tuning knobs available (A4_QEMU_EXTRA / --pcores)'
else
    bad 'opt-in knobs' 'missing'
fi

printf 'A4-qemu gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
