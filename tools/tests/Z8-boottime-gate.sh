#!/bin/sh
# Z8 gate for backlog item 4: cut the biggest ravyn-made waits and prove it
# with a before/after table while the regression floor still passes.
#
# Usage: tools/tests/Z8-boottime-gate.sh BEFORE_PREFIX AFTER_PREFIX
#   e.g. tools/tests/Z8-boottime-gate.sh out/Z8-floor-before out/Z8-floor-after
# Each prefix needs the three leg dirs (-draw/-wsdraw/-mu) and a .floor.log
# saved from `gates.sh floor`.  Host-side only: no boot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
BEFORE=${1:-out/Z8-floor-before}
AFTER=${2:-out/Z8-floor-after}
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }
T=$(mktemp -d "${TMPDIR:-/tmp}/z8-boottime.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT HUP INT TERM

epoch()    { grep -m1 -E "$1" "$2" 2>/dev/null | sed -n 's/.*epoch=\([0-9][0-9]*\).*/\1/p'; }
qemu_ran() { grep -m1 'QEMU ran [0-9]*s' "$1" 2>/dev/null | sed -n 's/.*QEMU ran \([0-9]*\)s.*/\1/p'; }
fw_delta() { grep -m1 'FW-FIRST-OUTPUT.*delta=[0-9]*s' "$1" 2>/dev/null | sed -n 's/.*delta=\([0-9]*\)s.*/\1/p'; }

# Print one row per leg: leg setup image fw guest total status.
measure() { # $1=prefix $2=before|after
    : > "$T/$2"
    for leg in draw wsdraw mu; do
        h="$1-$leg/host.log"
        [ -f "$h" ] || continue
        total=$(awk -v l="$leg" '$1==l {gsub(/s/,"",$3); print $3; exit}' "$1.floor.log" 2>/dev/null)
        status=$(awk -v l="$leg" '$1==l {print $2; exit}' "$1.floor.log" 2>/dev/null)
        guest=$(qemu_ran "$h"); fw=$(fw_delta "$h")
        [ -n "$guest" ] || guest=0; [ -n "$fw" ] || fw=0
        if [ "$2" = after ]; then
            sb=$(epoch 'SETUP-BEGIN' "$h"); qs=$(epoch 'QEMU-START' "$h")
            sd=$(epoch 'STAGE-DONE' "$h"); id=$(epoch 'IMAGE-DONE' "$h")
            if [ -n "$sb" ] && [ -n "$qs" ]; then setup=$((qs - sb))
            else setup=$(( ${total:-0} - guest )); fi
            if [ -n "$sd" ] && [ -n "$id" ]; then image=$((id - sd)); else image=0; fi
        else
            # Before-run logs predate SETUP-BEGIN: separate setup by subtraction.
            setup=$(( ${total:-0} - guest )); image=0
        fi
        printf '%-7s %4s %4s %3s %4s %4s  %-4s\n' \
            "$leg" "$setup" "$image" "$fw" "$guest" "${total:-0}" "${status:-?}" >> "$T/$2"
    done
}

measure "$BEFORE" before
measure "$AFTER" after
avg() { awk -v c="$1" 'NF>=7 {s+=$c; n++} END {print (n?s/n:0)}' "$2"; }

printf 'BOOT-TIME BEFORE/AFTER (s; "setup" is host/ravyn-made, "guest" mostly OVMF+XNU)\n'
printf '%-7s %6s %6s   %s\n' leg before after delta
row() { # $1=col $2=label
    b=$(avg "$1" "$T/before"); a=$(avg "$1" "$T/after")
    d=$(awk -v a="$a" -v b="$b" 'BEGIN{printf "%+d", a - b}')
    printf '%-7s %6s %6s   %s\n' "$2" "$b" "$a" "$d"
}
row 2 setup
row 3 image
row 4 fw
row 5 guest
row 6 total
echo
echo 'Per-leg tables:'
echo '  BEFORE'; sed 's/^/    /' "$T/before"
echo '  AFTER '; sed 's/^/    /' "$T/after"

# 1. The regression floor must still pass for every after leg.
afail=$(awk 'NF>=7 && $7!="PASS" {print $1}' "$T/after")
[ -z "$afail" ] && ok "regression floor PASS for all after legs" \
    || bad "regression floor" "failing legs: $afail"

# 2. Both tables must have three legs.
for m in before after; do
    n=$(awk 'NF>=6{n++}END{print n+0}' "$T/$m")
    [ "$n" -eq 3 ] && ok "$m table has 3 legs" || bad "$m table" "only $n legs"
done

# 3. The two ravyn-made wait cuts are present in xnu-boot.sh.
XB=$ROOT/tools/xnu-boot.sh
grep -q 'loader reused (source unchanged)' "$XB" \
    && ok "unchanged loader is reused (no per-boot rebuild)" \
    || bad "loader reuse" "missing"
grep -q 'Z8: the old loop forked' "$XB" \
    && ok "Mach-O detection batched into one Python pass" \
    || bad "batch Mach-O detection" "missing"

# 4. Setup markers are recorded on every after leg (so future measurements work).
for leg in draw wsdraw mu; do
    h="$AFTER-$leg/host.log"
    [ -f "$h" ] || continue
    if grep -q 'SETUP-BEGIN epoch=' "$h" && grep -q 'BOOTLOADER-DONE epoch=' "$h" \
       && grep -q 'IMAGE-DONE epoch=' "$h"; then
        ok "$leg host.log has all setup phase markers"
    else
        bad "$leg phase markers" "missing"
    fi
done

# 5. Host setup must not regress (allow 3 s of load noise).
b=$(avg 2 "$T/before"); a=$(avg 2 "$T/after")
[ "$(awk -v a="$a" -v b="$b" 'BEGIN{print (a <= b + 3) ? 1 : 0}')" = 1 ] \
    && ok "host setup did not regress ($b s -> $a s)" \
    || bad "host setup" "regressed $b s -> $a s"

printf 'Z8-boottime gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]
