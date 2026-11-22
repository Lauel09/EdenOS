#!/bin/sh
# A5 item 3 gate: a launchd.plist WatchPaths job fires when the watched file
# is modified.  One multi-user boot proves the trigger path end to end.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
sh "$HERE/A5-build-launchd.sh" > /dev/null || exit 2

# The watched path (/private/etc/hosts) is staged by xnu-boot from BSD/etc, so
# it exists when launchd loads the daemon at boot.  Clear any stale result.
rm -f "$ROOT/../build/sysroot/private/tmp/a5-watch-result"

OUT=${1:-out/A5-watch}
sh "$HERE/Y5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --test-job "$HERE/A5-watch.plist" \
    --serial-input "$HERE/A5-watch.serial.txt" \
    --stop-on 'A5END-42' > "$OUT-run.log" 2>&1 || {
        echo "A5-watch: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
start = next((i for i,l in enumerate(lines) if l.startswith("A5BEG-")), None)
stop  = next((i for i,l in enumerate(lines) if l.startswith("A5END-")), None)
if start is None or stop is None:
    print("A5-watch: markers missing (start=%s stop=%s)" % (start, stop))
    sys.exit(1)
seg = lines[start:stop+1]

def value(prefix):
    return next((l[len(prefix):] for l in seg if l.startswith(prefix)), None)

before = value("A5-BEFORE=")
after = value("A5-AFTER=")

before_ok = (not before) or ("A5WATCHFIRED" not in before)
after_ok = bool(after) and "A5WATCHFIRED" in after
print("result before touch :", repr(before), "|", "PASS" if before_ok else "FAIL")
print("result after touch  :", repr(after), "|", "PASS" if after_ok else "FAIL")
ok = before_ok and after_ok
print("A5-WATCH-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
