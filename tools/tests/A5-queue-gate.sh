#!/bin/sh
# A5: QueueDirectories fires its job only when the watched directory becomes
# non-empty.  One multi-user boot proves the trigger.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/A5-queue}
sh "$HERE/Y5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --test-job "$HERE/A5-queue.plist" \
    --serial-input "$HERE/A5-queue.serial.txt" \
    --stop-on 'A5END-42' > "$OUT-run.log" 2>&1 || {
        echo "A5-queue: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
lines = [l.strip() for l in s.splitlines()]
start = next((i for i,l in enumerate(lines) if l.startswith("A5BEG-")), None)
stop  = next((i for i,l in enumerate(lines) if l.startswith("A5END-")), None)
if start is None or stop is None:
    print("A5-queue: markers missing"); sys.exit(1)
seg = lines[start:stop+1]
def value(p):
    return next((l[len(p):] for l in seg if l.startswith(p)), None)
before = value("A5-BEFORE=")
after = value("A5-AFTER=")
b_ok = not before or "A5QUEUEFIRED" not in before
a_ok = bool(after) and "A5QUEUEFIRED" in after
print("result before item :", repr(before), "|", "PASS" if b_ok else "FAIL")
print("result after item  :", repr(after), "|", "PASS" if a_ok else "FAIL")
ok = b_ok and a_ok
print("A5-QUEUE-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
