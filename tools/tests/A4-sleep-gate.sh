#!/bin/sh
# A4 backlog item 3 gate: cut fixed sleeps in serial-input scripts.
#
# Usage: tools/tests/A4-sleep-gate.sh BEFORE_PREFIX AFTER_PREFIX
#   e.g. A4-sleep-gate.sh out/A4-before out/A4-after
# Each prefix is a `gates.sh floor --only draw,wsdraw,mu --out PREFIX`
# capture saved to PREFIX.floor.log, with PREFIX-{draw,wsdraw,mu}/host.log.
# Host-side only: no boot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
BEFORE=${1:-out/A4-before}
AFTER=${2:-out/A4-after}
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }

leg_time() { awk -v l="$1" '$1==l{gsub(/s/,"",$3); print $3; exit}' "$2" 2>/dev/null; }
leg_stat() { awk -v l="$1" '$1==l{print $2; exit}' "$2" 2>/dev/null; }

echo 'BOOT-TIME BEFORE/AFTER (s; --reuse-image + --quick-input on after legs)'
printf '%-8s %8s %8s %8s  %s\n' leg before after delta status
tb=0; ta=0
for leg in draw wsdraw mu; do
    b=$(leg_time "$leg" "$BEFORE.floor.log"); a=$(leg_time "$leg" "$AFTER.floor.log")
    bs=$(leg_stat "$leg" "$BEFORE.floor.log"); as=$(leg_stat "$leg" "$AFTER.floor.log")
    [ -n "$b" ] || b=0; [ -n "$a" ] || a=0
    [ -n "$bs" ] || bs='?'; [ -n "$as" ] || as='?'
    tb=$((tb+b)); ta=$((ta+a))
    printf '%-8s %8s %8s %+8d  %s->%s\n' "$leg" "$b" "$a" $((a-b)) "$bs" "$as"
    [ "$as" = PASS ] && ok "$leg after leg PASS" || bad "$leg after leg" "status $as"
done
printf '%-8s %8s %8s %+8d\n' TOTAL "$tb" "$ta" $((ta-tb))
echo

# 1. All three after legs passed and all three before legs are present.
for m in "$BEFORE" "$AFTER"; do
    n=$(awk 'NF>=3 && $2 ~ /^(PASS|FAIL)$/{n++}END{print n+0}' "$m.floor.log" 2>/dev/null)
    [ "${n:-0}" -ge 3 ] && ok "$m.floor.log has 3 legs" \
        || bad "$m.floor.log" "only ${n:-0} legs"
done
# 2. Quick-input flag was actually active on the after boots.
q=0
for leg in draw wsdraw mu; do
    grep -q 'A4 quick input enabled' "$AFTER-$leg/host.log" 2>/dev/null && q=$((q+1))
done
[ "$q" -eq 3 ] && ok 'quick input active on all after legs' \
    || bad 'quick input' "active on $q/3 after legs"
# 3. The implementation replaced the fixed 1 s inter-line sleep with a
#    configurable gap (the mu script's intentional `sleep 100` stays intact).
grep -q 'time.sleep(interval)' tools/xnu-boot.sh && \
    grep -q 'input_interval=${A4_INPUT_INTERVAL:-0.3}' tools/xnu-boot.sh \
    && ok 'fixed 1 s inter-line sleep replaced with configurable gap' \
    || bad 'inter-line sleep' 'code change missing'
grep -q 'sleep 100' tools/tests/mu-login-serial.txt \
    && ok 'mu survival sleep kept (Apple console behaviour)' \
    || bad 'mu survival sleep' 'removed'
# 4. No regression: after total must not be worse by more than 3 s of noise.
[ "$ta" -le $((tb + 3)) ] && ok "total did not regress ($tb s -> $ta s)" \
    || bad 'total time' "regressed $tb s -> $ta s"

printf 'A4-sleep gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
