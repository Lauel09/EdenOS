#!/bin/sh
# Z9-tools-gate.sh -- sprint-5 item 4: score the two extra host-built CLI tools
# (sqlite3 shell, jq) from one batched guest boot by diffing the guest output
# against the host reference runs captured by Z9-build-tools.sh.
#
#   tools/tests/Z9-tools-gate.sh out/Z9-tools-1
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BIN="$HERE/Y9-bin"
OUT=${1:?Z9-tools-gate: need out dir}
LOG="$OUT/serial.log"
STATUS="$OUT/.z9-tools-status"

echo "Z9-tools-gate: out=$OUT"
: > "$STATUS"
if [ ! -f "$LOG" ]; then
    echo "FAIL  boot produced no serial log at $LOG"
    echo "M5-6 FAIL" >> "$STATUS"; echo "M5-7 FAIL" >> "$STATUS"
    exit 1
fi

norm() { tr -d '\r' | sed 's/[[:space:]]*$//'; }
extract() {
    awk -v a="$1" -v b="$2" '
        index($0,a)==1 { f=1 }
        f { print }
        f && index($0,b)==1 { exit }
    ' "$3" | norm
}
failures=0
check() {
    tag=$1; name=$2; start=$3; end=$4; marker=$5
    if [ ! -f "$BIN/$name.host.out" ]; then
        echo "FAIL  $tag  (no host reference $name.host.out; run Z9-build-tools.sh)"
        echo "$tag FAIL" >> "$STATUS"; failures=$((failures+1)); return
    fi
    extract "$start" "$end" "$BIN/$name.host.out" > "$OUT/.z9-host-block"
    extract "$start" "$end" "$LOG" > "$OUT/.z9-guest-block"
    if [ ! -s "$OUT/.z9-host-block" ]; then
        echo "FAIL  $tag  (no '$start' line in host reference)"
        echo "$tag FAIL" >> "$STATUS"; failures=$((failures+1))
    elif [ ! -s "$OUT/.z9-guest-block" ]; then
        echo "FAIL  $tag  ($name produced no '$start' line in the guest)"
        echo "      guest diagnostics:"
        grep -a -E 'dyld:|Library not loaded|image not found|symbol not found|not found|SIG(SEGV|BUS|ABRT)|killed by signal|error' \
            "$LOG" | tail -6 | sed 's/^/        /'
        echo "$tag FAIL" >> "$STATUS"; failures=$((failures+1))
    elif diff -u "$OUT/.z9-host-block" "$OUT/.z9-guest-block" > "$OUT/.z9-diff"; then
        echo "PASS  $tag  ($name guest output byte-identical to host reference)"
        echo "$tag PASS" >> "$STATUS"
    else
        echo "FAIL  $tag  (host vs guest output DIFF)"
        head -20 "$OUT/.z9-diff" | sed 's/^/        /'
        echo "$tag FAIL" >> "$STATUS"; failures=$((failures+1))
    fi
    if norm < "$LOG" | grep -q -F "$marker"; then
        echo "      exit marker $marker present"
    else
        echo "      exit marker $marker MISSING"
        failures=$((failures+1))
    fi
}

check M5-6 y9sqlite3 'Z9S:hello' 'Z9S:done' 'Z9TOOLS-SQL-DONE-32'
check M5-7 y9jq      'Z9J:hello' 'Z9J:done' 'Z9TOOLS-JQ-DONE-45'
check M5-8 y9bc      'Z9B:hello' 'Z9B:done' 'Z9TOOLS-BC-DONE-66'

if norm < "$LOG" | grep -q -F 'Z9TOOLS-ALL-DONE-70'; then
    echo "PASS  batched boot reached Z9TOOLS-ALL-DONE-70"
else
    echo "FAIL  batched boot did not reach Z9TOOLS-ALL-DONE-70"
    failures=$((failures+1))
fi

rm -f "$OUT/.z9-host-block" "$OUT/.z9-guest-block" "$OUT/.z9-diff"
if [ "$failures" -eq 0 ]; then
    echo "Z9-tools-gate: PASS (items M5-6, M5-7, M5-8)"
    exit 0
fi
echo "Z9-tools-gate: FAIL ($failures problem(s))"
exit 1
