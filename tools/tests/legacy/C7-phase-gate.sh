#!/bin/sh
# C7 backlog item 3 gate (host-side): B4-phase-gate.sh reports a >20% boot
# regression with specific numbers.  A synthetic table with KERNEL-ROOT 60 s
# and LOGIN-PROMPT 70 s must fail against the strict 24 s / 29 s baseline
# (ceilings 28 s / 34 s), and a table at the baseline must pass.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
TMP=$(mktemp -d "${TMPDIR:-/tmp}/c7-phase.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT HUP INT TERM
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }

mkdir -p "$TMP/slow" "$TMP/good"
printf 'phase                    epoch       d-prev   d-qemu\n' > "$TMP/slow/phase.table"
printf '%-24s %-12s %7s %7s\n' KERNEL-ROOT 100 76 60 >> "$TMP/slow/phase.table"
printf '%-24s %-12s %7s %7s\n' LOGIN-PROMPT 110 10 70 >> "$TMP/slow/phase.table"
printf 'phase                    epoch       d-prev   d-qemu\n' > "$TMP/good/phase.table"
printf '%-24s %-12s %7s %7s\n' KERNEL-ROOT 100 76 24 >> "$TMP/good/phase.table"
printf '%-24s %-12s %7s %7s\n' LOGIN-PROMPT 110 10 29 >> "$TMP/good/phase.table"

echo 'C7 phase-gate wiring gate'
out=$(unset B4_PHASE_LOAD_BASELINE; tools/tests/B4-phase-gate.sh "$TMP/slow" 2>&1) && rc=0 || rc=$?
[ "$rc" -ne 0 ] && ok 'slow table fails the gate' || \
    bad 'slow table' 'gate returned 0'
for needle in 'KERNEL-ROOT=60s' 'LOGIN-PROMPT=70s' 'ceiling 28s' 'ceiling 34s'; do
    case $out in *"$needle"*) ok "specific number $needle" ;;
        *) bad 'specific number' "$needle missing from: $out" ;;
    esac
done

if tools/tests/B4-phase-gate.sh "$TMP/good" > "$TMP/good.log" 2>&1; then
    ok 'baseline table passes the gate'
else
    bad 'baseline table' "$(cat "$TMP/good.log")"
fi

printf 'C7-phase gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
