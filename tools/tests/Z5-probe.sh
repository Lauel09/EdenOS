#!/bin/sh
# Z5 batched probe: one multi-user boot for launch-domain + os_log + syslog.
# Prints the captured serial markers; full log left in out/Z5-probe/serial.log.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/Z5-probe}
sh "$HERE/Z5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --serial-input "$HERE/Z5-probe.serial.txt" \
    --stop-on 'Z5END-42' > "$OUT-run.log" 2>&1 || {
        echo "Z5-probe: boot failed (see $OUT-run.log)" >&2; exit 1; }
python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
start = next((i for i,l in enumerate(lines) if l.startswith("Z5BEG-")), None)
stop  = next((i for i,l in enumerate(lines) if l.startswith("Z5END-")), None)
if start is None or stop is None:
    print("Z5-probe: markers missing (start=%s stop=%s)" % (start, stop))
    sys.exit(1)
for l in lines[start:stop+1]:
    if (l and "root@localhost" not in l and not l.startswith(
            ("echo ","cat ","launchctl ","sleep ","logger ","grep ","z5oslog "))):
        print(l)
PY
