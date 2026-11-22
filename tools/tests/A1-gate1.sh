#!/bin/sh
# A1 backlog items 1+2: long-running demo app survives to 60 s with its
# window + menu bar, then Cmd+Q quits it through the AppKit event loop.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=A1-demo-$N
REL=out/$OUT
cd "$ROOT"

BOOT_SCRIPT=tools/tests/w2-xnu-boot.sh \
sh tools/tests/A1-runboot.sh "$OUT" \
    --boot-args -s --fast \
    --serial-input "$ROOT/tools/tests/A1-demo-serial.txt" \
    --input-script "$ROOT/tools/tests/A1-demo.qmp" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on '^A1DEMO-STOP-42' \
    --screendump "$REL/ready.ppm@A1DEMO-READY" \
    --screendump "$REL/late.ppm@A1DEMO-SHOT-60" \
    --secs "${A1_SECS:-300}" --out "$REL" > "$REL-run.log" 2>&1 || true

echo "===== serial markers ====="
grep -a -E 'A1DEMO-(BEGIN|PID|MENU|CTL|READY|SHOT|QUIT|SHOULD|EXIT|STOP)|killed by signal|crashed:|SIGSEGV|SIGBUS|No matching app|Failed to check-in' \
    "$REL/serial.log" 2>/dev/null | tail -80 || true
echo "===== qmp injector ====="
cat "$REL/qmp-input.log" 2>/dev/null | tail -20 || true

echo "===== gate check ====="
log="$REL/serial.log"
[ -f "$log" ] || { echo "A1-gate1: FAIL: no serial log" >&2; exit 1; }
fail() { echo "A1-gate1: FAIL: $*" >&2; exit 1; }
grep -a -q '^A1DEMO-READY' "$log" || fail "demo app never displayed its window"
grep -a -q '^A1DEMO-MENU-OK' "$log" || fail "demo app never set its main menu"
for c in push checkbox radio label edit slider progress; do
    grep -a -q "A1DEMO-CTL $c " "$log" || fail "control $c was not added"
done
grep -a -q '^A1DEMO-SHOT-60' "$log" || fail "no 60 s screendump marker"
grep -a -q '^A1DEMO-QUIT-OK' "$log" || fail "Cmd+Q did not terminate the app"
grep -a -q '^A1DEMO-EXIT=0' "$log" || fail "app did not exit 0"
if grep -a -E 'signal (10|11)|SIGBUS|SIGSEGV|crashed:' "$log" | grep -q .; then
    fail "a crash occurred"
fi
python3 "$ROOT/tools/tests/A1-check-demo.py" "$REL/ready.ppm" "$REL/late.ppm"
