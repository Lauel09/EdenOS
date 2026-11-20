#!/bin/sh
# Gate 3: QMP-typed keys must reach the key window's app with macOS kVK_*KeyCode
# and characters.  The app logs "KEY code=0x.. chars=.." from keyDown:.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/w2-keygate}
mkdir -p "$OUT"

sh "$ROOT/tools/tests/w2-build-keyapp.sh"

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/w2-key-serial.txt" \
    --input-script "$ROOT/tools/tests/w2-key.qmp" \
    --stop-on 'W2KEY-STOP-42' \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "w2-keygate: no serial log" >&2; exit 1; }
grep -a -q 'W2KEYAPP-READY' "$log" || {
    echo "w2-keygate: key app never became ready" >&2; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "w2-keygate: QMP injector failed:" >&2
    cat "$OUT/qmp-input.log" >&2
    exit 1
fi

# Ground truth: HIToolbox/Events.h kVK_* for a/Return/LeftArrow.
python3 - "$log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
lines = re.findall(r"KEY code=0x([0-9a-fA-F]+) chars=([^\r\n]*)", raw)
if not lines:
    sys.exit("w2-keygate: no KEY lines from the app")
print("w2-keygate: guest KEY lines: %r" % (lines,))
codes = [int(c, 16) for c, _ in lines]
# 'a' = kVK_ANSI_A 0x00, Return 0x24, LeftArrow 0x7b.
for want, desc in ((0x00, "a"), (0x24, "Return"), (0x7b, "LeftArrow")):
    if want not in codes:
        sys.exit("w2-keygate: missing keyCode 0x%02x (%s)" % (want, desc))
PY
echo "w2-keygate: PASS (AppKit keyCodes match HIToolbox kVK_*)"
