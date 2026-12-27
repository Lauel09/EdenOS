#!/bin/sh
# W5 clean-boot gate: boot multi-user, then fail on any ERROR line that is not
# in the allowlist.  Each allowlist entry carries an Apple citation explaining
# why the line is faithful.  Usage: w5-cleanboot.sh [OUT_DIR]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/W5-cleanboot}
ALLOW="$HERE/w5-cleanboot.allow"
COMMENT='#'
[ -f "$ALLOW" ] || { echo "w5-cleanboot: missing $ALLOW" >&2; exit 2; }

rm -rf "$OUT"
tools/xnu-boot.sh --fast --serial-expect 'login: ' \
    --serial-input "$HERE/gates/mu-serial.txt" \
    --test-job "$HERE/gates/org.eden.cn.plist" \
    --test-job "$HERE/gates/org.eden.mu.plist" \
    --stop-on '^MU-SHELL-LATE-56' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1 || {
        echo "w5-cleanboot: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 tools/bootlog.py "$OUT/serial.log" > "$OUT/bootlog.txt" 2>&1 || exit 1
# Extract ERROR-level message text (strip layer tag and L#### prefix).
grep '^L[0-9].* ERROR ' "$OUT/bootlog.txt" \
    | sed -E 's/^L[0-9]+ ERROR +[A-Za-z]+ +//; s/  \(x[0-9]+\)$//' \
    | sort -u > "$OUT/errors.txt"

bad=0
while IFS= read -r line; do
    [ -z "$line" ] && continue
    ok=0
    while IFS= read -r pattern; do
        case "$pattern" in
            ''|"$COMMENT"*) continue ;;
        esac
        # Allowlist entries are fixed strings; strip the reason after '|' and
        # the whitespace around it (otherwise a trailing space prevents match).
        pat=${pattern%%|*}
        pat=${pat%"${pat##*[![:space:]]}"}
        case "$line" in
            *"$pat"*) ok=1; break ;;
        esac
    done < "$ALLOW"
    if [ "$ok" -eq 0 ]; then
        echo "w5-cleanboot: unexpected ERROR: $line" >&2
        bad=1
    fi
done < "$OUT/errors.txt"

[ "$bad" -eq 0 ] || exit 1
echo "w5-cleanboot: PASS (no unexpected ERROR lines; see $OUT/bootlog.txt)"
