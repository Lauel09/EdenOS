#!/bin/sh
# Gate 4: multi-user console still accepts keyboard input with no WS.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/w2-consolegate}
mkdir -p "$OUT"

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --no-build --fast \
    --serial-expect 'login: ' \
    --input-script "$ROOT/tools/tests/w2-console.qmp" \
    --stop-on 'uid=0(root)' \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "w2-consolegate: no serial log" >&2; exit 1; }
grep -a -q 'login:' "$log" || {
    echo "w2-consolegate: no login prompt" >&2; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "w2-consolegate: QMP injector failed:" >&2
    cat "$OUT/qmp-input.log" >&2
    exit 1
fi
grep -a -q 'uid=0(root)' "$log" || {
    echo "w2-consolegate: QMP-typed 'id' did not run in the shell" >&2
    exit 1
}
echo "w2-consolegate: PASS (QMP keyboard input reaches getty/zsh without WS)"
