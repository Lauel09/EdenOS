#!/bin/sh
# Y9-cli-gate.sh -- score M5 items 1, 2 and 4 from one batched guest boot.
#
#   tools/tests/Y9-cli-gate.sh out/Y9-cli-1
#
# For each host-built (Apple SDK, x86_64) binary the gate extracts the exact
# program-output block from the guest serial.log and diffs it against the
# host reference run captured by Y9-build.sh.  A missing block is reported
# with the real dyld/diagnostic lines from the guest, never a guessed cause.
set -u

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BIN="$HERE/Y9-bin"
OUT=${1:-out/Y9-cli-1}
LOG="$OUT/serial.log"

if [ ! -f "$LOG" ]; then
    echo "Y9-cli-gate: FAIL no serial log at $LOG (boot never started)" >&2
    exit 1
fi

# Normalise CR and trailing whitespace so serial-console noise is ignored.
norm() { tr -d '\r' | sed 's/[[:space:]]*$//'; }

# Machine-readable per-item result, consumed by Y9-m5.sh.  A single failing
# binary must not be reported as a failure of the other, passing binaries.
status="$OUT/.y9-cli-status"
: > "$status"

# extract START END FILE : the block of lines from START to END inclusive.
extract() {
    awk -v a="$1" -v b="$2" '
        index($0,a)==1 { f=1 }
        f { print }
        f && index($0,b)==1 { exit }
    ' "$3" | norm
}

failures=0
check() {
    item=$1; name=$2; start=$3; end=$4; marker=$5
    tag=${item%% *}          # e.g. M5-1
    extract "$start" "$end" "$BIN/$name.host.out" > "$OUT/.y9-host-block"
    extract "$start" "$end" "$LOG" > "$OUT/.y9-guest-block"
    if [ ! -s "$OUT/.y9-host-block" ]; then
        echo "FAIL  $item  (no '$start' line in the HOST reference $name.host.out)"
        echo "$tag FAIL" >> "$status"
        failures=$((failures+1))
    elif [ ! -s "$OUT/.y9-guest-block" ]; then
        echo "FAIL  $item  ($name produced no '$start' line in the guest)"
        echo "      guest diagnostics:"
        grep -a -E 'dyld:|Library not loaded|image not found|symbol not found|abort\(|SIG(SEGV|BUS|ABRT|ILL|FPE)|crashed|killed by signal' \
            "$LOG" | tail -5 | sed 's/^/        /'
        echo "$tag FAIL" >> "$status"
        failures=$((failures+1))
    elif diff -u "$OUT/.y9-host-block" "$OUT/.y9-guest-block" > "$OUT/.y9-diff"; then
        echo "PASS  $item  (guest output byte-identical to host reference)"
        echo "$tag PASS" >> "$status"
    else
        echo "FAIL  $item  (host vs guest output DIFF)"
        head -20 "$OUT/.y9-diff" | sed 's/^/        /'
        echo "$tag FAIL" >> "$status"
        failures=$((failures+1))
    fi
    if [ -n "$marker" ]; then
        if norm < "$LOG" | grep -q -F "$marker"; then
            echo "      exit marker $marker present"
        else
            echo "      exit marker $marker MISSING"
            failures=$((failures+1))
        fi
    fi
}

echo "Y9-cli-gate: out=$OUT"
check "M5-1 C CLI"          y9hostc   'Y9C:hello='     'Y9C:ptr='       'Y9CLI-C-DONE-32'
check "M5-2 CF/Foundation"  y9hostcfr 'Y9F:cfstring='  'Y9F:filemgr='   'Y9CLI-CF-DONE-45'
check "M5-4 third-party lua" y9lua    'Y9L:hello'      'Y9L:ver'       'Y9CLI-LUA-DONE-48'

if norm < "$LOG" | grep -q -F 'Y9CLI-ALL-DONE-63'; then
    echo "PASS  batched boot reached Y9CLI-ALL-DONE-63"
else
    echo "FAIL  batched boot did not reach Y9CLI-ALL-DONE-63"
    failures=$((failures+1))
fi

rm -f "$OUT/.y9-host-block" "$OUT/.y9-guest-block" "$OUT/.y9-diff"
if [ "$failures" -eq 0 ]; then
    echo "Y9-cli-gate: PASS (items 1, 2, 4)"
    exit 0
fi
echo "Y9-cli-gate: FAIL ($failures problem(s))"
exit 1
